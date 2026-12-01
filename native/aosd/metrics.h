/*
 * AOS aosd — system metric collection.
 *
 * Read-only. Every source path is built from a fixed prefix plus a validated
 * index; no user-supplied string ever becomes a path component here.
 *
 * Sources:
 *   /proc/meminfo, /proc/stat, /proc/loadavg, /proc/uptime
 *   /sys/devices/system/cpu/cpufreq/policyN/{scaling_governor,scaling_cur_freq,
 *                                            cpuinfo_min_freq,cpuinfo_max_freq}
 *   /sys/class/thermal/thermal_zoneN/{type,temp}
 *   /sys/block/zram0/{disksize,orig_data_size,mem_used_total,compr_data_size}
 *
 * The pure Parse* helpers are unit-tested on the host with fixtures
 * (see tests/host and `make test`), so parsing behavior is verified without
 * an Android device.
 */
#ifndef AOS_AOSD_METRICS_H_
#define AOS_AOSD_METRICS_H_

#include <cstdint>
#include <string>
#include <vector>

namespace aos {
namespace metrics {

// Bounds that keep enumeration cheap and deterministic.
constexpr int kMaxCpuPolicies = 16;
constexpr int kMaxThermalZones = 32;

struct Roots {
    std::string proc = "/proc";
    std::string sys = "/sys";
};

struct MemInfo {
    uint64_t total_kb = 0;
    uint64_t free_kb = 0;
    uint64_t available_kb = 0;
    uint64_t buffers_kb = 0;
    uint64_t cached_kb = 0;
    uint64_t swap_total_kb = 0;
    uint64_t swap_free_kb = 0;
    uint64_t zram_swap_used_kb = 0;  // derived from /proc/swaps, 0 if none
};

struct CpuPolicy {
    int policy = 0;
    uint64_t cur_khz = 0;
    uint64_t min_khz = 0;
    uint64_t max_khz = 0;
    std::string governor;
    std::string available_governors;
};

struct ThermalZone {
    int zone = 0;
    int temp_mc = 0;  // millidegrees Celsius
    std::string type;
};

struct ZramStats {
    bool present = false;
    uint64_t disksize_bytes = 0;
    uint64_t orig_data_bytes = 0;
    uint64_t mem_used_bytes = 0;
    uint64_t compr_data_bytes = 0;
    double ratio = 0.0;  // orig / mem_used, 0 when mem_used == 0
};

struct Metrics {
    bool has_meminfo = false;
    MemInfo mem;
    std::vector<CpuPolicy> policies;
    std::vector<ThermalZone> thermal;
    ZramStats zram;
    double load1 = 0.0;
    double load5 = 0.0;
    double load15 = 0.0;
    double uptime_s = 0.0;
    // -1.0 until two /proc/stat samples exist (first collect after start).
    double cpu_busy_pct = -1.0;
    uint64_t cpu_total_jiffies = 0;
    uint64_t cpu_idle_jiffies = 0;
};

// ---------------------------------------------------------------------------
// Pure parsers (unit-tested on the host).
// ---------------------------------------------------------------------------
bool ParseMemInfo(const std::string& text, MemInfo* out, std::string* error);
bool ParseProcStat(const std::string& text, uint64_t* total_jiffies,
                   uint64_t* idle_jiffies, std::string* error);
bool ParseLoadAvg(const std::string& text, double* load1, double* load5,
                  double* load15, std::string* error);
bool ParseThermalTemp(const std::string& text, int* temp_mc, std::string* error);
bool ParseUint64(const std::string& text, uint64_t* value, std::string* error);
// Returns bytes actually swapped on zram0 as reported by /proc/swaps
// (column 4 is KiB in /proc/swaps; we return KiB).
bool ParseSwapUsedForZram(const std::string& swaps_text, uint64_t* used_kb,
                          bool* found);

// ---------------------------------------------------------------------------
// File helpers. Fixed-root prefix; never called with user input.
// ---------------------------------------------------------------------------
bool ReadFile(const std::string& path, std::string* out, std::string* error);
bool ReadUint64File(const std::string& path, uint64_t* value);
bool ReadStringFile(const std::string& path, std::string* value);

// ---------------------------------------------------------------------------
// Collector: reads all sources, keeps the previous /proc/stat sample for a
// delta-based busy percentage.
// ---------------------------------------------------------------------------
class Collector {
  public:
    explicit Collector(Roots roots) : roots_(std::move(roots)) {}

    Metrics Collect();

    const Roots& roots() const { return roots_; }

  private:
    Roots roots_;
    bool have_prev_cpu_ = false;
    uint64_t prev_total_jiffies_ = 0;
    uint64_t prev_idle_jiffies_ = 0;
};

// Stable JSON (single object) for IAosService.getMetrics(); numbers only,
// strings escaped. Thermal-only payload for IAosService.getThermal().
std::string FormatMetricsJson(const Metrics& metrics);
std::string FormatThermalJson(const Metrics& metrics);

// JSON-escapes |in| including quotes; used for policy/thermal names.
std::string JsonEscape(const std::string& in);

}  // namespace metrics
}  // namespace aos

#endif  // AOS_AOSD_METRICS_H_
