/*
 * AOS aosd — configuration model and a small, dependency-free JSON parser.
 *
 * Schema (all keys optional; defaults shown by DefaultConfig()):
 *
 * {
 *   "version": 1,
 *   "cpu":       { "governor": "schedutil", "min_freq_khz": 0, "max_freq_khz": 0 },
 *   "zram":      { "size_mb": 0, "swapon": false },
 *   "thermal":   { "warn_mc": 75000, "critical_mc": 95000 },
 *   "applied_profile": "balanced",
 *   "profiles": {
 *      "balanced":    { "cpu": { "governor": "schedutil" },  "zram": { "size_mb": 2048 } },
 *      "powersave":   { "cpu": { "governor": "powersave", "max_freq_khz": 1200000 } },
 *      "performance": { "cpu": { "governor": "performance" }, "zram": { "size_mb": 1024 } }
 *   }
 * }
 *
 * The parser is intentionally hand-written: invariant/exploit surface stays
 * small, the daemon keeps zero third-party dependencies, and hostile input
 * (deep nesting, huge numbers) is rejected by explicit limits.
 */
#ifndef AOS_AOSD_CONFIG_H_
#define AOS_AOSD_CONFIG_H_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace aos {
namespace config {

constexpr const char* kDefaultPath = "/data/system/aos/config.json";
constexpr const char* kDefaultProcRoot = "/proc";
constexpr const char* kDefaultSysRoot = "/sys";

// Hard limits that keep the JSON parser and the config model bounded.
constexpr int kMaxJsonDepth = 16;
constexpr std::size_t kMaxJsonBytes = 256 * 1024;

struct CpuSettings {
    // Empty = "leave untouched".
    std::string governor;
    // 0 = "leave untouched".
    int64_t min_freq_khz = 0;
    int64_t max_freq_khz = 0;
};

struct ZramSettings {
    // 0 = "leave untouched".
    int64_t size_mb = 0;
    // Re-activate swap on zram0 after a resize (needs CAP_SYS_ADMIN helpers
    // mkswap/swapon; disabled by default and documented in README.md).
    bool swapon = false;
};

struct ThermalSettings {
    int64_t warn_mc = 75000;      // 75.0 C
    int64_t critical_mc = 95000;  // 95.0 C
};

struct Profile {
    std::string name;
    CpuSettings cpu;
    ZramSettings zram;
};

struct Config {
    int version = 1;
    CpuSettings cpu;
    ZramSettings zram;
    ThermalSettings thermal;
    // Informational: last profile recorded by applyProfile().
    std::string applied_profile;
    std::map<std::string, Profile> profiles;

    const Profile* FindProfile(const std::string& name) const;
};

// Parsing result. On failure |error| is a human-readable, file:line-free
// message safe to log; |warnings| may still be populated on success.
struct LoadResult {
    bool ok = false;
    Config config;
    std::vector<std::string> warnings;
    std::string error;
};

// Parses |json| (must be a single object). Depth/size limits enforced.
LoadResult ParseConfig(const std::string& json);

// Reads and parses |path|. Missing file is reported as ok=false with a
// descriptive error; callers usually fall back to defaults.
LoadResult LoadConfigFile(const std::string& path);

// Canonical example document, used by --write-default and by the host tests.
std::string ExampleConfigJson();

// Validates a settings bundle independently of JSON formatting. Returns
// false and fills |error| when a value is out of the accepted range.
bool Validate(const Config& config, std::string* error);

// A governor token is [a-z0-9_-]{1,24} and must be present in the kernel's
// scaling_available_governors list before it is ever written to sysfs.
bool IsValidGovernorToken(const std::string& token);

}  // namespace config
}  // namespace aos

#endif  // AOS_AOSD_CONFIG_H_
