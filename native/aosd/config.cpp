// AOS aosd — configuration parsing (hand-written JSON, bounded).
#include "config.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <utility>

namespace aos {
namespace config {
namespace {

// ---------------------------------------------------------------------------
// Minimal JSON value + recursive-descent parser.
// ---------------------------------------------------------------------------

class JsonValue {
  public:
    enum class Type { kNull, kBool, kNumber, kString, kArray, kObject };

    Type type = Type::kNull;
    bool boolean = false;
    bool is_integer = true;
    double number = 0.0;
    int64_t integer = 0;
    std::string str;
    std::vector<JsonValue> array;
    std::map<std::string, JsonValue> object;

    const JsonValue* Find(const std::string& key) const {
        if (type != Type::kObject) return nullptr;
        const auto it = object.find(key);
        return it == object.end() ? nullptr : &it->second;
    }
};

class JsonParser {
  public:
    JsonParser(const std::string& text, std::string* error)
        : text_(text), error_(error) {}

    bool Parse(JsonValue* out) {
        SkipWhitespace();
        if (!ParseValue(out, 0)) return false;
        SkipWhitespace();
        if (pos_ != text_.size()) return Fail("trailing data after JSON value");
        return true;
    }

  private:
    bool Fail(const std::string& msg) {
        if (error_ != nullptr) {
            std::ostringstream oss;
            oss << msg << " at byte " << pos_;
            *error_ = oss.str();
        }
        return false;
    }

    void SkipWhitespace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
            ++pos_;
        }
    }

    bool ParseValue(JsonValue* out, int depth) {
        if (depth > kMaxJsonDepth) return Fail("JSON nesting too deep");
        if (pos_ >= text_.size()) return Fail("unexpected end of input");
        switch (text_[pos_]) {
            case '{': return ParseObject(out, depth);
            case '[': return ParseArray(out, depth);
            case '"':
                out->type = JsonValue::Type::kString;
                return ParseString(&out->str);
            case 't':
            case 'f': {
                const bool want_true = text_[pos_] == 't';
                const char* lit = want_true ? "true" : "false";
                const std::size_t len = want_true ? 4 : 5;
                if (text_.compare(pos_, len, lit) != 0) {
                    return Fail("invalid literal");
                }
                pos_ += len;
                out->type = JsonValue::Type::kBool;
                out->boolean = want_true;
                return true;
            }
            case 'n':
                if (text_.compare(pos_, 4, "null") != 0) return Fail("invalid literal");
                pos_ += 4;
                out->type = JsonValue::Type::kNull;
                return true;
            default: return ParseNumber(out);
        }
    }

    bool ParseObject(JsonValue* out, int depth) {
        out->type = JsonValue::Type::kObject;
        ++pos_;  // '{'
        SkipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            SkipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"') return Fail("expected object key");
            std::string key;
            if (!ParseString(&key)) return false;
            SkipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != ':') return Fail("expected ':'");
            ++pos_;
            SkipWhitespace();
            JsonValue value;
            if (!ParseValue(&value, depth + 1)) return false;
            out->object[std::move(key)] = std::move(value);
            SkipWhitespace();
            if (pos_ >= text_.size()) return Fail("unterminated object");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return Fail("expected ',' or '}'");
        }
    }

    bool ParseArray(JsonValue* out, int depth) {
        out->type = JsonValue::Type::kArray;
        ++pos_;  // '['
        SkipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            JsonValue value;
            if (!ParseValue(&value, depth + 1)) return false;
            out->array.push_back(std::move(value));
            SkipWhitespace();
            if (pos_ >= text_.size()) return Fail("unterminated array");
            if (text_[pos_] == ',') {
                ++pos_;
                SkipWhitespace();
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return Fail("expected ',' or ']'");
        }
    }

    static void AppendUtf8(std::string* out, uint32_t cp) {
        if (cp < 0x80) {
            out->push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool ParseHex4(uint32_t* out) {
        if (pos_ + 4 > text_.size()) return Fail("truncated \\u escape");
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_ + static_cast<std::size_t>(i)];
            value <<= 4;
            if (c >= '0' && c <= '9') {
                value |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return Fail("invalid \\u escape");
            }
        }
        pos_ += 4;
        *out = value;
        return true;
    }

    bool ParseString(std::string* out) {
        ++pos_;  // opening quote
        out->clear();
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return Fail("control character in string");
            if (c != '\\') {
                out->push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) return Fail("truncated escape");
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!ParseHex4(&cp)) return false;
                    AppendUtf8(out, cp);  // surrogate pairs are not needed here
                    break;
                }
                default: return Fail("unknown escape sequence");
            }
        }
        return Fail("unterminated string");
    }

    bool ParseNumber(JsonValue* out) {
        const std::size_t start = pos_;
        if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
        bool digits = false;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            ++pos_;
            digits = true;
        }
        bool integral = true;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            integral = false;
            ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            integral = false;
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (!digits) return Fail("invalid number");
        const std::string token = text_.substr(start, pos_ - start);
        errno = 0;
        if (integral) {
            char* end = nullptr;
            const long long v = std::strtoll(token.c_str(), &end, 10);
            if (errno == ERANGE || end == token.c_str()) return Fail("integer out of range");
            out->integer = v;
        } else {
            char* end = nullptr;
            const double v = std::strtod(token.c_str(), &end);
            if (end == token.c_str() || !std::isfinite(v)) return Fail("invalid number");
            if (std::fabs(v) > 9.0e18) return Fail("number out of range");
            out->integer = static_cast<int64_t>(v);
            out->is_integer = false;
        }
        out->number = static_cast<double>(out->integer);
        out->type = JsonValue::Type::kNumber;
        return true;
    }

    const std::string& text_;
    std::string* error_;
    std::size_t pos_ = 0;
};

// ---------------------------------------------------------------------------
// Typed extraction helpers. Unknown keys produce warnings, not failures, so a
// newer Control Center can write a superset of the schema aosd understands.
// ---------------------------------------------------------------------------

bool GetInt64(const JsonValue& obj, const char* key, int64_t* out,
              std::vector<std::string>* warnings, const std::string& ctx) {
    const JsonValue* v = obj.Find(key);
    if (v == nullptr) return false;
    if (v->type != JsonValue::Type::kNumber) {
        warnings->push_back(ctx + "." + key + ": expected a number, ignored");
        return false;
    }
    *out = v->integer;
    return true;
}

bool GetBool(const JsonValue& obj, const char* key, bool* out,
             std::vector<std::string>* warnings, const std::string& ctx) {
    const JsonValue* v = obj.Find(key);
    if (v == nullptr) return false;
    if (v->type != JsonValue::Type::kBool) {
        warnings->push_back(ctx + "." + key + ": expected true/false, ignored");
        return false;
    }
    *out = v->boolean;
    return true;
}

bool GetString(const JsonValue& obj, const char* key, std::string* out,
               std::vector<std::string>* warnings, const std::string& ctx) {
    const JsonValue* v = obj.Find(key);
    if (v == nullptr) return false;
    if (v->type != JsonValue::Type::kString) {
        warnings->push_back(ctx + "." + key + ": expected a string, ignored");
        return false;
    }
    *out = v->str;
    return true;
}

void ParseCpu(const JsonValue& obj, CpuSettings* cpu,
              std::vector<std::string>* warnings, const std::string& ctx) {
    GetString(obj, "governor", &cpu->governor, warnings, ctx);
    GetInt64(obj, "min_freq_khz", &cpu->min_freq_khz, warnings, ctx);
    GetInt64(obj, "max_freq_khz", &cpu->max_freq_khz, warnings, ctx);
}

void ParseZram(const JsonValue& obj, ZramSettings* zram,
               std::vector<std::string>* warnings, const std::string& ctx) {
    GetInt64(obj, "size_mb", &zram->size_mb, warnings, ctx);
    GetBool(obj, "swapon", &zram->swapon, warnings, ctx);
}

void WarnUnknownKeys(const JsonValue& obj, const std::vector<const char*>& known,
                     std::vector<std::string>* warnings, const std::string& ctx) {
    if (obj.type != JsonValue::Type::kObject) return;
    for (const auto& kv : obj.object) {
        bool found = false;
        for (const char* k : known) {
            if (kv.first == k) {
                found = true;
                break;
            }
        }
        if (!found) warnings->push_back(ctx + "." + kv.first + ": unknown key, ignored");
    }
}

}  // namespace

const Profile* Config::FindProfile(const std::string& name) const {
    const auto it = profiles.find(name);
    return it == profiles.end() ? nullptr : &it->second;
}

bool IsValidGovernorToken(const std::string& token) {
    if (token.empty() || token.size() > 24) return false;
    for (const char c : token) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

LoadResult ParseConfig(const std::string& json) {
    LoadResult result;
    if (json.size() > kMaxJsonBytes) {
        result.error = "configuration larger than 256 KiB, refusing";
        return result;
    }
    JsonValue root;
    std::string parse_error;
    JsonParser parser(json, &parse_error);
    if (!parser.Parse(&root)) {
        result.error = parse_error;
        return result;
    }
    if (root.type != JsonValue::Type::kObject) {
        result.error = "top-level JSON value must be an object";
        return result;
    }

    Config& cfg = result.config;
    auto& warnings = result.warnings;

    int64_t version = cfg.version;
    if (GetInt64(root, "version", &version, &warnings, "config")) cfg.version = static_cast<int>(version);
    if (cfg.version != 1) {
        result.error = "unsupported config version (expected 1)";
        return result;
    }

    if (const JsonValue* cpu = root.Find("cpu")) {
        if (cpu->type == JsonValue::Type::kObject) {
            ParseCpu(*cpu, &cfg.cpu, &warnings, "cpu");
            WarnUnknownKeys(*cpu, {"governor", "min_freq_khz", "max_freq_khz"}, &warnings, "cpu");
        } else {
            warnings.push_back("cpu: expected an object, ignored");
        }
    }
    if (const JsonValue* zram = root.Find("zram")) {
        if (zram->type == JsonValue::Type::kObject) {
            ParseZram(*zram, &cfg.zram, &warnings, "zram");
            WarnUnknownKeys(*zram, {"size_mb", "swapon"}, &warnings, "zram");
        } else {
            warnings.push_back("zram: expected an object, ignored");
        }
    }
    if (const JsonValue* thermal = root.Find("thermal")) {
        if (thermal->type == JsonValue::Type::kObject) {
            GetInt64(*thermal, "warn_mc", &cfg.thermal.warn_mc, &warnings, "thermal");
            GetInt64(*thermal, "critical_mc", &cfg.thermal.critical_mc, &warnings, "thermal");
            WarnUnknownKeys(*thermal, {"warn_mc", "critical_mc"}, &warnings, "thermal");
        } else {
            warnings.push_back("thermal: expected an object, ignored");
        }
    }
    GetString(root, "applied_profile", &cfg.applied_profile, &warnings, "config");

    if (const JsonValue* profiles = root.Find("profiles")) {
        if (profiles->type == JsonValue::Type::kObject) {
            for (const auto& kv : profiles->object) {
                if (kv.second.type != JsonValue::Type::kObject) {
                    warnings.push_back("profiles." + kv.first + ": expected an object, ignored");
                    continue;
                }
                Profile profile;
                profile.name = kv.first;
                const std::string ctx = "profiles." + kv.first;
                if (const JsonValue* pcpu = kv.second.Find("cpu")) {
                    if (pcpu->type == JsonValue::Type::kObject) {
                        ParseCpu(*pcpu, &profile.cpu, &warnings, ctx + ".cpu");
                    }
                }
                if (const JsonValue* pzram = kv.second.Find("zram")) {
                    if (pzram->type == JsonValue::Type::kObject) {
                        ParseZram(*pzram, &profile.zram, &warnings, ctx + ".zram");
                    }
                }
                cfg.profiles[kv.first] = profile;
            }
        } else {
            warnings.push_back("profiles: expected an object, ignored");
        }
    }

    WarnUnknownKeys(root, {"version", "cpu", "zram", "thermal", "profiles", "applied_profile"},
                    &warnings, "config");

    std::string validation_error;
    if (!Validate(cfg, &validation_error)) {
        result.error = validation_error;
        return result;
    }
    result.ok = true;
    return result;
}

LoadResult LoadConfigFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        LoadResult result;
        result.error = "cannot open " + path + ": " + std::strerror(errno);
        return result;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    if (in.bad()) {
        LoadResult result;
        result.error = "cannot read " + path;
        return result;
    }
    return ParseConfig(buf.str());
}

bool Validate(const Config& config, std::string* error) {
    auto fail = [error](const std::string& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };

    auto validate_cpu = [&](const CpuSettings& cpu, const std::string& ctx) -> bool {
        if (!cpu.governor.empty() && !IsValidGovernorToken(cpu.governor)) {
            return fail(ctx + ".governor: invalid token (want [a-z0-9_-], max 24 chars)");
        }
        if (cpu.min_freq_khz < 0 || cpu.max_freq_khz < 0) {
            return fail(ctx + ": frequencies must be non-negative");
        }
        if (cpu.min_freq_khz > 0 && cpu.max_freq_khz > 0 &&
            cpu.min_freq_khz > cpu.max_freq_khz) {
            return fail(ctx + ": min_freq_khz is greater than max_freq_khz");
        }
        if (cpu.max_freq_khz > 6000000 || cpu.min_freq_khz > 6000000) {
            return fail(ctx + ": frequency above 6 GHz, refusing");
        }
        return true;
    };

    auto validate_zram = [&](const ZramSettings& zram, const std::string& ctx) -> bool {
        if (zram.size_mb != 0 && (zram.size_mb < 64 || zram.size_mb > 16384)) {
            return fail(ctx + ".size_mb: must be 0 (untouched) or 64..16384");
        }
        return true;
    };

    if (!validate_cpu(config.cpu, "cpu")) return false;
    if (!validate_zram(config.zram, "zram")) return false;
    if (config.thermal.warn_mc < -40000 || config.thermal.warn_mc > 200000) {
        return fail("thermal.warn_mc: outside -40.0 C .. 200.0 C");
    }
    if (config.thermal.critical_mc <= config.thermal.warn_mc) {
        return fail("thermal.critical_mc: must be greater than thermal.warn_mc");
    }
    for (const auto& kv : config.profiles) {
        if (!IsValidGovernorToken(kv.first)) {
            return fail("profiles." + kv.first + ": invalid profile name");
        }
        if (!validate_cpu(kv.second.cpu, "profiles." + kv.first + ".cpu")) return false;
        if (!validate_zram(kv.second.zram, "profiles." + kv.first + ".zram")) return false;
    }
    // A stale "applied_profile" is not an error: the profile may have been
    // renamed or removed since it was recorded. applyProfile() re-creates it
    // on the next successful call.
    return true;
}

std::string ExampleConfigJson() {
    return R"JSON({
  "version": 1,
  "cpu": {
    "governor": "schedutil"
  },
  "zram": {
    "size_mb": 2048,
    "swapon": false
  },
  "thermal": {
    "warn_mc": 75000,
    "critical_mc": 95000
  },
  "applied_profile": "balanced",
  "profiles": {
    "powersave": {
      "cpu": { "governor": "powersave", "max_freq_khz": 1200000 },
      "zram": { "size_mb": 3072 }
    },
    "balanced": {
      "cpu": { "governor": "schedutil" },
      "zram": { "size_mb": 2048 }
    },
    "performance": {
      "cpu": { "governor": "performance" },
      "zram": { "size_mb": 1024 }
    }
  }
}
)JSON";
}

}  // namespace config
}  // namespace aos
