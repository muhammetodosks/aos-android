// AOS aosd — metric collection and JSON formatting.
#include "metrics.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace aos {
namespace metrics {
namespace {

std::string Trim(const std::string& in) {
    std::size_t begin = 0;
    std::size_t end = in.size();
    while (begin < end && (in[begin] == ' ' || in[begin] == '\t' || in[begin] == '\r' ||
                           in[begin] == '\n')) {
        ++begin;
    }
    while (end > begin && (in[end - 1] == ' ' || in[end - 1] == '\t' ||
                           in[end - 1] == '\r' || in[end - 1] == '\n')) {
        --end;
    }
    return in.substr(begin, end - begin);
}

bool ParseU64Token(const char* token, uint64_t* value) {
    if (token == nullptr || *token == '\0') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(token, &end, 10);
    if (errno == ERANGE || end == token || *end != '\0') return false;
    *value = v;
    return true;
}

std::string JsonNumber(double value, int precision) {
    if (!std::isfinite(value)) return "null";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", precision, value);
    return buf;
}

}  // namespace

// ---------------------------------------------------------------------------
// Parsers
// ---------------------------------------------------------------------------

bool ParseMemInfo(const std::string& text, MemInfo* out, std::string* error) {
    struct Field {
        const char* key;
        uint64_t MemInfo::*member;
    };
    static const Field kFields[] = {
        {"MemTotal", &MemInfo::total_kb},       {"MemFree", &MemInfo::free_kb},
        {"MemAvailable", &MemInfo::available_kb}, {"Buffers", &MemInfo::buffers_kb},
        {"Cached", &MemInfo::cached_kb},        {"SwapTotal", &MemInfo::swap_total_kb},
        {"SwapFree", &MemInfo::swap_free_kb},
    };

    *out = MemInfo{};
    std::istringstream lines(text);
    std::string line;
    bool saw_total = false;
    while (std::getline(lines, line)) {
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = line.substr(0, colon);
        // Values are "12345 kB"; parse only the numeric part.
        std::istringstream value_stream(line.substr(colon + 1));
        std::string token;
        if (!(value_stream >> token)) continue;
        uint64_t value = 0;
        if (!ParseU64Token(token.c_str(), &value)) continue;
        for (const Field& f : kFields) {
            if (key == f.key) {
                out->*(f.member) = value;
                if (f.member == &MemInfo::total_kb) saw_total = true;
                break;
            }
        }
    }
    if (!saw_total) {
        if (error != nullptr) *error = "meminfo: MemTotal not found";
        return false;
    }
    if (out->available_kb == 0) out->available_kb = out->free_kb;
    return true;
}

bool ParseProcStat(const std::string& text, uint64_t* total_jiffies,
                   uint64_t* idle_jiffies, std::string* error) {
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.compare(0, 3, "cpu") != 0) continue;
        // Aggregate line is exactly "cpu" followed by 10 numeric columns.
        if (line.size() > 3 && (line[3] >= '0' && line[3] <= '9')) continue;
        std::istringstream fields(line.substr(3));
        uint64_t values[10] = {};
        std::size_t count = 0;
        while (count < 10 && (fields >> values[count])) ++count;
        if (count < 5) {
            if (error != nullptr) *error = "stat: aggregate cpu line too short";
            return false;
        }
        uint64_t total = 0;
        for (std::size_t i = 0; i < count && i < 8; ++i) total += values[i];
        *total_jiffies = total;
        *idle_jiffies = values[3] + values[4];  // idle + iowait
        return true;
    }
    if (error != nullptr) *error = "stat: aggregate cpu line missing";
    return false;
}

bool ParseLoadAvg(const std::string& text, double* load1, double* load5,
                  double* load15, std::string* error) {
    std::istringstream fields(text);
    double a = 0, b = 0, c = 0;
    if (!(fields >> a >> b >> c)) {
        if (error != nullptr) *error = "loadavg: expected three numbers";
        return false;
    }
    if (a < 0 || b < 0 || c < 0 || !std::isfinite(a) || !std::isfinite(b) ||
        !std::isfinite(c)) {
        if (error != nullptr) *error = "loadavg: negative or non-finite value";
        return false;
    }
    *load1 = a;
    *load5 = b;
    *load15 = c;
    return true;
}

bool ParseThermalTemp(const std::string& text, int* temp_mc, std::string* error) {
    const std::string trimmed = Trim(text);
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(trimmed.c_str(), &end, 10);
    if (errno == ERANGE || end == trimmed.c_str() || *end != '\0' || v < -100000 ||
        v > 300000) {
        if (error != nullptr) *error = "thermal: invalid temperature '" + trimmed + "'";
        return false;
    }
    *temp_mc = static_cast<int>(v);
    return true;
}

bool ParseUint64(const std::string& text, uint64_t* value, std::string* error) {
    const std::string trimmed = Trim(text);
    if (!ParseU64Token(trimmed.c_str(), value)) {
        if (error != nullptr) *error = "invalid unsigned integer '" + trimmed + "'";
        return false;
    }
    return true;
}

bool ParseSwapUsedForZram(const std::string& swaps_text, uint64_t* used_kb,
                          bool* found) {
    *used_kb = 0;
    *found = false;
    std::istringstream lines(swaps_text);
    std::string line;
    bool header = true;
    while (std::getline(lines, line)) {
        if (header) {  // "Filename Type Size Used Priority"
            header = false;
            continue;
        }
        std::istringstream fields(line);
        std::string filename;
        std::string type;
        uint64_t size = 0;
        uint64_t used = 0;
        long priority = 0;
        if (!(fields >> filename >> type >> size >> used >> priority)) continue;
        // Match the exact device name, not "zram01" or a path fragment.
        static const std::string kZram0 = "zram0";
        if (filename.size() < kZram0.size() ||
            filename.compare(filename.size() - kZram0.size(), kZram0.size(), kZram0) != 0) {
            continue;
        }
        *used_kb = used;
        *found = true;
        return true;
    }
    return true;
}

// ---------------------------------------------------------------------------
// File helpers
// ---------------------------------------------------------------------------

bool ReadFile(const std::string& path, std::string* out, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error != nullptr) {
            *error = "cannot open " + path + ": " + std::strerror(errno);
        }
        return false;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    if (in.bad()) {
        if (error != nullptr) *error = "cannot read " + path;
        return false;
    }
    *out = buf.str();
    return true;
}

bool ReadUint64File(const std::string& path, uint64_t* value) {
    std::string text;
    if (!ReadFile(path, &text, nullptr)) return false;
    return ParseUint64(text, value, nullptr);
}

bool ReadStringFile(const std::string& path, std::string* value) {
    std::string text;
    if (!ReadFile(path, &text, nullptr)) return false;
    *value = Trim(text);
    return true;
}

// ---------------------------------------------------------------------------
// Collector
// ---------------------------------------------------------------------------

Metrics Collector::Collect() {
    Metrics m;

    std::string text;
    if (ReadFile(roots_.proc + "/meminfo", &text, nullptr)) {
        m.has_meminfo = ParseMemInfo(text, &m.mem, nullptr);
    }
    if (ReadFile(roots_.proc + "/stat", &text, nullptr)) {
        uint64_t total = 0;
        uint64_t idle = 0;
        if (ParseProcStat(text, &total, &idle, nullptr)) {
            m.cpu_total_jiffies = total;
            m.cpu_idle_jiffies = idle;
            if (have_prev_cpu_ && total > prev_total_jiffies_) {
                const uint64_t d_total = total - prev_total_jiffies_;
                const uint64_t d_idle = idle >= prev_idle_jiffies_
                                            ? idle - prev_idle_jiffies_
                                            : 0;
                const uint64_t d_busy = d_total > d_idle ? d_total - d_idle : 0;
                m.cpu_busy_pct = 100.0 * static_cast<double>(d_busy) /
                                 static_cast<double>(d_total);
            }
            prev_total_jiffies_ = total;
            prev_idle_jiffies_ = idle;
            have_prev_cpu_ = true;
        }
    }
    if (ReadFile(roots_.proc + "/loadavg", &text, nullptr)) {
        ParseLoadAvg(text, &m.load1, &m.load5, &m.load15, nullptr);
    }
    if (ReadFile(roots_.proc + "/uptime", &text, nullptr)) {
        std::istringstream fields(text);
        double up = 0;
        if (fields >> up && std::isfinite(up) && up >= 0) m.uptime_s = up;
    }
    if (ReadFile(roots_.proc + "/swaps", &text, nullptr)) {
        uint64_t used = 0;
        bool found = false;
        ParseSwapUsedForZram(text, &used, &found);
        if (found) m.mem.zram_swap_used_kb = used;
    }

    // CPU policies. Prefer the unified cpufreq/policyN layout (5.4+); fall
    // back to the legacy per-cpu layout for older kernels (e.g. 4.14).
    for (int i = 0; i < kMaxCpuPolicies; ++i) {
        const std::string policy_dir =
            roots_.sys + "/devices/system/cpu/cpufreq/policy" + std::to_string(i);
        const std::string legacy_dir =
            roots_.sys + "/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq";
        std::string governor;
        std::string base;
        if (ReadStringFile(policy_dir + "/scaling_governor", &governor)) {
            base = policy_dir;
        } else if (ReadStringFile(legacy_dir + "/scaling_governor", &governor)) {
            base = legacy_dir;
        } else {
            if (i > 0) break;  // dense numbering: first gap ends enumeration
            continue;
        }
        CpuPolicy policy;
        policy.policy = i;
        policy.governor = governor;
        ReadUint64File(base + "/scaling_cur_freq", &policy.cur_khz);
        ReadUint64File(base + "/cpuinfo_min_freq", &policy.min_khz);
        ReadUint64File(base + "/cpuinfo_max_freq", &policy.max_khz);
        ReadStringFile(base + "/scaling_available_governors",
                       &policy.available_governors);
        m.policies.push_back(std::move(policy));
    }

    // Thermal zones: dense in practice; tolerate up to 8 consecutive holes.
    int misses = 0;
    for (int i = 0; i < kMaxThermalZones; ++i) {
        const std::string zone_dir =
            roots_.sys + "/class/thermal/thermal_zone" + std::to_string(i);
        std::string temp_text;
        if (!ReadFile(zone_dir + "/temp", &temp_text, nullptr)) {
            if (m.thermal.empty()) continue;  // allow a late first zone
            if (++misses >= 8) break;
            continue;
        }
        misses = 0;
        ThermalZone zone;
        zone.zone = i;
        if (!ParseThermalTemp(temp_text, &zone.temp_mc, nullptr)) continue;
        ReadStringFile(zone_dir + "/type", &zone.type);
        m.thermal.push_back(std::move(zone));
    }

    // zram0 (the only zram device aosd manages).
    const std::string zram_dir = roots_.sys + "/block/zram0";
    if (ReadUint64File(zram_dir + "/disksize", &m.zram.disksize_bytes)) {
        m.zram.present = true;
        ReadUint64File(zram_dir + "/orig_data_size", &m.zram.orig_data_bytes);
        ReadUint64File(zram_dir + "/mem_used_total", &m.zram.mem_used_bytes);
        ReadUint64File(zram_dir + "/compr_data_size", &m.zram.compr_data_bytes);
        if (m.zram.mem_used_bytes > 0) {
            m.zram.ratio = static_cast<double>(m.zram.orig_data_bytes) /
                           static_cast<double>(m.zram.mem_used_bytes);
        }
    }

    return m;
}

// ---------------------------------------------------------------------------
// JSON formatting
// ---------------------------------------------------------------------------

std::string JsonEscape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 2);
    out.push_back('"');
    for (const char c : in) {
        const unsigned char uc = static_cast<unsigned char>(c);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (uc < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", uc);
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
    return out;
}

std::string FormatThermalJson(const Metrics& metrics) {
    std::ostringstream out;
    out << "{\"zones\":[";
    bool first = true;
    int max_c = -1000000;
    for (const ThermalZone& zone : metrics.thermal) {
        if (!first) out << ',';
        first = false;
        out << "{\"zone\":" << zone.zone << ",\"type\":" << JsonEscape(zone.type)
            << ",\"temp_mc\":" << zone.temp_mc << '}';
        if (zone.temp_mc > max_c) max_c = zone.temp_mc;
    }
    out << "],\"max_c_mc\":" << (max_c == -1000000 ? 0 : max_c) << '}';
    return out.str();
}

std::string FormatMetricsJson(const Metrics& metrics) {
    std::ostringstream out;
    out << '{';

    out << "\"schema\":1";
    if (metrics.has_meminfo) {
        const MemInfo& m = metrics.mem;
        out << ",\"mem\":{\"total_kb\":" << m.total_kb << ",\"free_kb\":" << m.free_kb
            << ",\"available_kb\":" << m.available_kb << ",\"buffers_kb\":"
            << m.buffers_kb << ",\"cached_kb\":" << m.cached_kb
            << ",\"swap_total_kb\":" << m.swap_total_kb << ",\"swap_free_kb\":"
            << m.swap_free_kb << ",\"zram_swap_used_kb\":" << m.zram_swap_used_kb
            << '}';
    }

    out << ",\"cpu\":{\"busy_pct\":"
        << (metrics.cpu_busy_pct < 0 ? std::string("null")
                                     : JsonNumber(metrics.cpu_busy_pct, 2))
        << ",\"total_jiffies\":" << metrics.cpu_total_jiffies
        << ",\"idle_jiffies\":" << metrics.cpu_idle_jiffies << ",\"policies\":[";
    bool first = true;
    for (const CpuPolicy& policy : metrics.policies) {
        if (!first) out << ',';
        first = false;
        out << "{\"policy\":" << policy.policy << ",\"governor\":"
            << JsonEscape(policy.governor) << ",\"cur_khz\":" << policy.cur_khz
            << ",\"min_khz\":" << policy.min_khz << ",\"max_khz\":" << policy.max_khz
            << ",\"available_governors\":" << JsonEscape(policy.available_governors)
            << '}';
    }
    out << "]}";

    out << ",\"zram\":{\"present\":" << (metrics.zram.present ? "true" : "false")
        << ",\"disksize_bytes\":" << metrics.zram.disksize_bytes
        << ",\"orig_data_bytes\":" << metrics.zram.orig_data_bytes
        << ",\"mem_used_bytes\":" << metrics.zram.mem_used_bytes
        << ",\"compr_data_bytes\":" << metrics.zram.compr_data_bytes
        << ",\"ratio\":" << JsonNumber(metrics.zram.ratio, 3) << '}';

    out << ",\"thermal\":" << FormatThermalJson(metrics);
    out << ",\"load\":{\"one\":" << JsonNumber(metrics.load1, 2)
        << ",\"five\":" << JsonNumber(metrics.load5, 2)
        << ",\"fifteen\":" << JsonNumber(metrics.load15, 2) << '}';
    out << ",\"uptime_s\":" << JsonNumber(metrics.uptime_s, 1);
    out << '}';
    return out.str();
}

}  // namespace metrics
}  // namespace aos
