// AOS aosd — host-side unit and integration tests.
//
// These tests run on the build machine with no Android tree, no binder and no
// real sysfs. Fixtures are regular files under a temporary directory, which is
// exactly what system_io::Writer expects (it only needs existing files to
// open for writing). Verified behaviour covers:
//   * JSON/config parsing incl. hostile input
//   * /proc and sysfs parsers used by the daemon
//   * the sysfs write allowlist and governor/frequency/zram guard rails
//   * end-to-end Controller reload + applyProfile against a fixture tree
//   * the metrics JSON contract (schema keys, balanced braces)
//
// Build: make test  (see ../Makefile)
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "config.h"
#include "controller.h"
#include "metrics.h"
#include "system_io.h"

namespace fs = std::filesystem;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        ++g_checks;                                                        \
        if (!(cond)) {                                                     \
            ++g_failures;                                                  \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                  \
    } while (0)

#define CHECK_EQ(actual, expected)                                         \
    do {                                                                   \
        ++g_checks;                                                        \
        const auto _a = (actual);                                          \
        const auto _e = (expected);                                       \
        if (!(_a == _e)) {                                                 \
            ++g_failures;                                                  \
            std::fprintf(stderr, "FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, \
                         #actual, #expected);                              \
        }                                                                  \
    } while (0)

#define CHECK_CONTAINS(haystack, needle)                                   \
    do {                                                                   \
        ++g_checks;                                                        \
        const std::string _h = (haystack);                                 \
        const std::string _n = (needle);                                   \
        if (_h.find(_n) == std::string::npos) {                            \
            ++g_failures;                                                  \
            std::fprintf(stderr, "FAIL %s:%d: output does not contain '%s'\n", \
                         __FILE__, __LINE__, _n.c_str());                   \
        }                                                                  \
    } while (0)

class TempTree {
  public:
    TempTree() {
        root_ = fs::temp_directory_path() /
                ("aosd-host-test-" + std::to_string(static_cast<long>(::getpid())));
        std::error_code ec;
        fs::remove_all(root_, ec);
        fs::create_directories(root_);
    }
    ~TempTree() {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    const fs::path& root() const { return root_; }
    std::string path(const std::string& rel) const { return (root_ / rel).string(); }

    void Write(const std::string& rel, const std::string& content) const {
        const fs::path target = root_ / rel;
        fs::create_directories(target.parent_path());
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        out << content;
        out.close();
    }

    std::string Read(const std::string& rel) const {
        std::ifstream in(root_ / rel, std::ios::binary);
        std::ostringstream buf;
        buf << in.rdbuf();
        return buf.str();
    }

  private:
    fs::path root_;
};

// A sysfs/proc snapshot with one cpufreq policy, one thermal zone and zram0.
// Mirrors an x86_64 Android emulator closely enough to exercise every reader.
void PopulateMachine(TempTree* tree, bool zram_swap_active = false) {
    tree->Write("proc/meminfo",
                "MemTotal:        8107924 kB\n"
                "MemFree:          402288 kB\n"
                "MemAvailable:    3249104 kB\n"
                "Buffers:           96112 kB\n"
                "Cached:          2684312 kB\n"
                "SwapCached:        10240 kB\n"
                "SwapTotal:       6142976 kB\n"
                "SwapFree:        4096000 kB\n");
    tree->Write("proc/stat",
                "cpu  1000 0 500 8000 100 0 0 0 0 0\n"
                "cpu0 500 0 250 4000 50 0 0 0 0 0\n"
                "cpu1 500 0 250 4000 50 0 0 0 0 0\n"
                "intr 12345\n");
    tree->Write("proc/loadavg", "1.25 0.80 0.42 3/812 4242\n");
    tree->Write("proc/uptime", "12345.67 98765.43\n");
    tree->Write("proc/swaps",
                zram_swap_active
                    ? "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
                      "/dev/block/zram0                        partition\t2097148\t\t123456\t\t-3\n"
                    : "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n");

    tree->Write("sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "performance\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/scaling_available_governors",
                "conservative ondemand userspace powersave performance schedutil\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq", "400000\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq", "2600000\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq", "1800000\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/cpuinfo_min_freq", "400000\n");
    tree->Write("sys/devices/system/cpu/cpufreq/policy0/cpuinfo_max_freq", "2600000\n");

    tree->Write("sys/class/thermal/thermal_zone0/type", "x86_pkg_temp\n");
    tree->Write("sys/class/thermal/thermal_zone0/temp", "41000\n");

    tree->Write("sys/block/zram0/disksize", "0\n");
    tree->Write("sys/block/zram0/reset", "0\n");
    tree->Write("sys/block/zram0/orig_data_size", "0\n");
    tree->Write("sys/block/zram0/mem_used_total", "0\n");
    tree->Write("sys/block/zram0/compr_data_size", "0\n");
}

std::string ReadFileOrEmpty(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::string();
    std::ostringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

bool JsonLooksBalanced(const std::string& json) {
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (const char c : json) {
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            if (--depth < 0) return false;
        }
    }
    return depth == 0 && !in_string;
}

// ---------------------------------------------------------------------------
// Config / JSON
// ---------------------------------------------------------------------------
void TestConfigParsing() {
    const std::string example = aos::config::ExampleConfigJson();
    const aos::config::LoadResult parsed = aos::config::ParseConfig(example);
    CHECK(parsed.ok);
    CHECK(parsed.ok && parsed.config.version == 1);
    CHECK_EQ(parsed.config.profiles.size(), static_cast<std::size_t>(3));
    const aos::config::Profile* balanced = parsed.config.FindProfile("balanced");
    CHECK(balanced != nullptr);
    if (balanced != nullptr) {
        CHECK_EQ(balanced->cpu.governor, std::string("schedutil"));
        CHECK_EQ(balanced->zram.size_mb, static_cast<int64_t>(2048));
    }
    const aos::config::Profile* powersave = parsed.config.FindProfile("powersave");
    CHECK(powersave != nullptr);
    if (powersave != nullptr) {
        CHECK_EQ(powersave->cpu.max_freq_khz, static_cast<int64_t>(1200000));
    }

    // Round-trip through ParseConfig must be stable (idempotent JSON contract).
    const aos::config::LoadResult again = aos::config::ParseConfig(example);
    CHECK(again.ok && again.warnings.empty());

    // Structural failures.
    CHECK(!aos::config::ParseConfig("").ok);
    CHECK(!aos::config::ParseConfig("{").ok);
    CHECK(!aos::config::ParseConfig("{} trailing").ok);
    CHECK(!aos::config::ParseConfig("[]").ok);  // top level must be an object
    CHECK(!aos::config::ParseConfig("{\"version\":2}").ok);
    CHECK(!aos::config::ParseConfig(
               "{\"cpu\":{\"governor\":\"SCHED; reboot\"}}")
               .ok);
    CHECK(!aos::config::ParseConfig(
               "{\"cpu\":{\"min_freq_khz\":2000000,\"max_freq_khz\":800000}}")
               .ok);
    CHECK(!aos::config::ParseConfig("{\"zram\":{\"size_mb\":1}}").ok);
    CHECK(!aos::config::ParseConfig(
               "{\"thermal\":{\"warn_mc\":90000,\"critical_mc\":80000}}")
               .ok);

    // Nesting limit: 100 nested arrays must be rejected, not recurse forever.
    std::string deep = "{\"x\":";
    for (int i = 0; i < 100; ++i) deep += "[";
    for (int i = 0; i < 100; ++i) deep += "]";
    deep += "}";
    const aos::config::LoadResult deep_result = aos::config::ParseConfig(deep);
    CHECK(!deep_result.ok);
    CHECK_CONTAINS(deep_result.error, "nesting");

    // Size limit.
    const std::string oversized =
        "{" + std::string(aos::config::kMaxJsonBytes, ' ') + "}";
    CHECK(!aos::config::ParseConfig(oversized).ok);

    // Unknown keys are warnings, not errors, and bad types are ignored.
    const aos::config::LoadResult loose = aos::config::ParseConfig(
        "{\"version\":1,\"surprise\":true,\"cpu\":{\"governor\":7}}");
    CHECK(loose.ok);
    CHECK(!loose.warnings.empty());
    CHECK_EQ(loose.config.cpu.governor, std::string());

    CHECK(aos::config::IsValidGovernorToken("schedutil"));
    CHECK(aos::config::IsValidGovernorToken("performance"));
    CHECK(!aos::config::IsValidGovernorToken(""));
    CHECK(!aos::config::IsValidGovernorToken("sched util"));
    CHECK(!aos::config::IsValidGovernorToken("../etc/passwd"));
    CHECK(!aos::config::IsValidGovernorToken("SCHEDUTIL"));

    // Missing file is a clean error, not a crash.
    const aos::config::LoadResult missing =
        aos::config::LoadConfigFile("/nonexistent/aos/config.json");
    CHECK(!missing.ok);
    CHECK_CONTAINS(missing.error, "cannot open");
}

// ---------------------------------------------------------------------------
// /proc and sysfs parsers
// ---------------------------------------------------------------------------
void TestMetricParsers() {
    aos::metrics::MemInfo mem;
    std::string error;
    CHECK(aos::metrics::ParseMemInfo(
        "MemTotal:        8107924 kB\n"
        "MemFree:          402288 kB\n"
        "MemAvailable:    3249104 kB\n"
        "Buffers:           96112 kB\n"
        "Cached:          2684312 kB\n"
        "SwapTotal:       6142976 kB\n"
        "SwapFree:        4096000 kB\n"
        "Dirty:               128 kB\n",
        &mem, &error));
    if (mem.total_kb == 8107924) {  // only meaningful if parsing succeeded
        CHECK_EQ(mem.available_kb, static_cast<uint64_t>(3249104));
        CHECK_EQ(mem.cached_kb, static_cast<uint64_t>(2684312));
        CHECK_EQ(mem.swap_total_kb, static_cast<uint64_t>(6142976));
    }
    CHECK(!aos::metrics::ParseMemInfo("MemFree: 1 kB\n", &mem, &error));

    uint64_t total = 0;
    uint64_t idle = 0;
    CHECK(aos::metrics::ParseProcStat(
        "cpu  1000 0 500 8000 100 0 0 0 0 0\n"
        "cpu0 500 0 250 4000 50 0 0 0 0 0\n",
        &total, &idle, &error));
    CHECK_EQ(total, static_cast<uint64_t>(9600));  // first 8 columns
    CHECK_EQ(idle, static_cast<uint64_t>(8100));   // idle + iowait
    CHECK(!aos::metrics::ParseProcStat("intr 1 2 3\n", &total, &idle, &error));

    int temp = 0;
    CHECK(aos::metrics::ParseThermalTemp("48200\n", &temp, &error));
    CHECK_EQ(temp, 48200);
    CHECK(aos::metrics::ParseThermalTemp("-5000", &temp, &error));
    CHECK_EQ(temp, -5000);
    CHECK(!aos::metrics::ParseThermalTemp("hot", &temp, &error));
    CHECK(!aos::metrics::ParseThermalTemp("400000", &temp, &error));  // 400 C

    uint64_t used = 0;
    bool found = false;
    CHECK(aos::metrics::ParseSwapUsedForZram(
        "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
        "/dev/block/zram0                        partition\t2097148\t\t123456\t\t-3\n"
        "/dev/block/mmcblk0p5                    partition\t2097148\t\t0\t\t-2\n",
        &used, &found));
    CHECK(found);
    CHECK_EQ(used, static_cast<uint64_t>(123456));
    CHECK(aos::metrics::ParseSwapUsedForZram(
              "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n", &used, &found));
    CHECK(!found);

    double l1 = 0, l5 = 0, l15 = 0;
    CHECK(aos::metrics::ParseLoadAvg("1.25 0.80 0.42 3/812 4242\n", &l1, &l5, &l15,
                                     &error));
    CHECK(std::fabs(l1 - 1.25) < 1e-9);
    CHECK(!aos::metrics::ParseLoadAvg("nope", &l1, &l5, &l15, &error));

    CHECK_EQ(aos::metrics::JsonEscape("a\"b\\c\nd"), std::string("\"a\\\"b\\\\c\\nd\""));
    CHECK_EQ(aos::metrics::JsonEscape(std::string("a\x01")), std::string("\"a\\u0001\""));
}

void TestCollector() {
    TempTree tree;
    PopulateMachine(&tree);
    aos::metrics::Collector collector({tree.path("proc"), tree.path("sys")});

    const aos::metrics::Metrics first = collector.Collect();
    CHECK(first.has_meminfo);
    CHECK_EQ(first.mem.total_kb, static_cast<uint64_t>(8107924));
    CHECK_EQ(first.policies.size(), static_cast<std::size_t>(1));
    CHECK(first.policies.size() == 1 &&
          first.policies[0].governor == "performance");
    CHECK(first.policies.size() == 1 && first.policies[0].cur_khz == 1800000);
    CHECK_EQ(first.thermal.size(), static_cast<std::size_t>(1));
    CHECK(first.thermal.size() == 1 && first.thermal[0].type == "x86_pkg_temp");
    CHECK(first.thermal.size() == 1 && first.thermal[0].temp_mc == 41000);
    // A readable disksize node means the device exists, even when it is 0.
    CHECK(first.zram.present);
    CHECK_EQ(first.zram.disksize_bytes, static_cast<uint64_t>(0));
    CHECK(first.cpu_busy_pct < 0);  // first sample has no delta
    CHECK(std::fabs(first.load1 - 1.25) < 1e-9);
    CHECK(std::fabs(first.uptime_s - 12345.67) < 1e-6);

    // Simulate 100 more jiffies busy, 100 idle -> 50% busy.
    tree.Write("proc/stat",
               "cpu  1100 0 500 8100 100 0 0 0 0 0\n"
               "cpu0 550 0 250 4050 50 0 0 0 0 0\n"
               "cpu1 550 0 250 4050 50 0 0 0 0 0\n");
    const aos::metrics::Metrics second = collector.Collect();
    CHECK(second.cpu_busy_pct > 49.0 && second.cpu_busy_pct < 51.0);

    const std::string json = aos::metrics::FormatMetricsJson(second);
    CHECK(JsonLooksBalanced(json));
    CHECK_CONTAINS(json, "\"schema\":1");
    CHECK_CONTAINS(json, "\"governor\":\"performance\"");
    CHECK_CONTAINS(json, "\"busy_pct\":50.00");
    CHECK_CONTAINS(json, "\"thermal\":{\"zones\":[{\"zone\":0");

    const std::string thermal = aos::metrics::FormatThermalJson(second);
    CHECK(JsonLooksBalanced(thermal));
    CHECK_CONTAINS(thermal, "\"max_c_mc\":41000");
}

// ---------------------------------------------------------------------------
// sysfs write guard rails
// ---------------------------------------------------------------------------
void TestAllowlist() {
    aos::system_io::Writer writer("/sys", "/proc", true);
    CHECK(writer.IsAllowlistedPath("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor"));
    CHECK(writer.IsAllowlistedPath("/sys/devices/system/cpu/cpufreq/policy3/scaling_max_freq"));
    CHECK(writer.IsAllowlistedPath("/sys/devices/system/cpu/cpu7/cpufreq/scaling_min_freq"));
    CHECK(writer.IsAllowlistedPath("/sys/block/zram0/disksize"));
    CHECK(writer.IsAllowlistedPath("/sys/block/zram0/reset"));
    CHECK(writer.IsAllowlistedPath("/sys/kernel/aos/profile"));

    CHECK(!writer.IsAllowlistedPath("/sys/block/zram1/disksize"));
    CHECK(!writer.IsAllowlistedPath("/sys/devices/system/cpu/cpufreq/policy0/../policy0/scaling_governor"));
    CHECK(!writer.IsAllowlistedPath("/sys/devices/system/cpu/cpufreq/policy16/scaling_governor"));  // out of range
    CHECK(!writer.IsAllowlistedPath("/sys/kernel/aos/Profile"));  // uppercase
    CHECK(!writer.IsAllowlistedPath("/sys/kernel/aos/../zram0/disksize"));
    CHECK(!writer.IsAllowlistedPath("/etc/hosts"));
    CHECK(!writer.IsAllowlistedPath("/sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed"));
}

void TestGovernorAndFreqWrites() {
    TempTree tree;
    PopulateMachine(&tree);
    aos::system_io::Writer writer(tree.path("sys"), tree.path("proc"), false);

    const aos::system_io::Result unknown =
        writer.SetGovernor("policy0", "bogus");
    CHECK(!unknown.ok());
    CHECK(unknown.status == aos::system_io::Status::kRejected);

    const aos::system_io::Result based =
        writer.SetGovernor("policy0", "SCHEDUTIL");
    CHECK(!based.ok());
    CHECK(based.status == aos::system_io::Status::kNotAllowed);

    const aos::system_io::Result to_powersave =
        writer.SetGovernor("policy0", "powersave");
    CHECK(to_powersave.ok());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_governor")),
             std::string("powersave\n"));

    // Unchanged governor is a no-op success, not a write.
    const aos::system_io::Result again = writer.SetGovernor("cpu0", "powersave");
    CHECK(again.ok());
    CHECK_CONTAINS(again.message, "already");

    const aos::system_io::Result limits = writer.SetFreqLimits("policy0", 800000, 2000000);
    CHECK(limits.ok());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq")),
             std::string("800000\n"));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq")),
             std::string("2000000\n"));

    // Clamped to hardware bounds instead of being rejected.
    const aos::system_io::Result clamped =
        writer.SetFreqLimits("policy0", 100000, 9999999);
    CHECK(clamped.ok());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq")),
             std::string("400000\n"));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq")),
             std::string("2600000\n"));

    // Inverted explicit range is rejected before any write happens.
    CHECK(!writer.SetFreqLimits("policy0", 2000000, 1000000).ok());
    CHECK(!writer.SetGovernor("policy99", "powersave").ok());
    CHECK(!writer.SetGovernor("policy0", "perf ormance").ok());

    // dry-run must not touch the file.
    aos::system_io::Writer dry(tree.path("sys"), tree.path("proc"), true);
    const aos::system_io::Result dry_result = dry.SetGovernor("policy0", "schedutil");
    CHECK(dry_result.ok());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_governor")),
             std::string("powersave\n"));
}

void TestZramWrites() {
    TempTree tree;
    PopulateMachine(&tree, /*zram_swap_active=*/false);
    aos::system_io::Writer writer(tree.path("sys"), tree.path("proc"), false);

    CHECK(!writer.ResizeZram(32, false).ok());   // below 64 MiB
    CHECK(!writer.ResizeZram(20000, false).ok());  // above 16 GiB

    const aos::system_io::Result resized = writer.ResizeZram(2048, false);
    CHECK(resized.ok());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/block/zram0/disksize")),
             std::string("2147483648\n"));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/block/zram0/reset")), std::string("1\n"));

    // Now pretend zram0 carries live swap: resizing must be refused.
    tree.Write("proc/swaps",
               "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
               "/dev/block/zram0                        partition\t2097148\t\t123456\t\t-3\n");
    const aos::system_io::Result busy = writer.ResizeZram(1024, false);
    CHECK(!busy.ok());
    CHECK(busy.status == aos::system_io::Status::kBusy);
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/block/zram0/disksize")),
             std::string("2147483648\n"));  // untouched

    // Missing kernel knob is not an error (patches/kernel optional).
    const aos::system_io::Result knob = writer.WriteAosProfile("balanced");
    CHECK(knob.ok());
    CHECK_CONTAINS(knob.message, "absent");
}

// ---------------------------------------------------------------------------
// End-to-end Controller behaviour on a fixture tree
// ---------------------------------------------------------------------------
void TestController() {
    TempTree tree;
    PopulateMachine(&tree);
    tree.Write("data/system/aos/config.json",
               "{\n"
               "  \"version\": 1,\n"
               "  \"cpu\": { \"governor\": \"schedutil\" },\n"
               "  \"zram\": { \"size_mb\": 2048 },\n"
               "  \"thermal\": { \"warn_mc\": 75000, \"critical_mc\": 95000 },\n"
               "  \"applied_profile\": \"balanced\",\n"
               "  \"profiles\": {\n"
               "    \"powersave\": { \"cpu\": { \"governor\": \"powersave\", \"max_freq_khz\": 1200000 },"
               " \"zram\": { \"size_mb\": 1536 } },\n"
               "    \"balanced\": { \"cpu\": { \"governor\": \"schedutil\" },"
               " \"zram\": { \"size_mb\": 2048 } },\n"
               "    \"performance\": { \"cpu\": { \"governor\": \"performance\" } }\n"
               "  }\n"
               "}\n");

    aos::ControllerOptions options;
    options.config_path = tree.path("data/system/aos/config.json");
    options.roots.proc = tree.path("proc");
    options.roots.sys = tree.path("sys");
    options.dry_run = false;
    aos::Controller controller(options);

    std::vector<std::string> messages;
    CHECK(controller.ReloadAndApply(&messages));
    CHECK(controller.config_loaded());
    CHECK(controller.config_error().empty());
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_governor")),
             std::string("schedutil\n"));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/block/zram0/disksize")),
             std::string("2147483648\n"));

    std::string message;
    CHECK(controller.ApplyProfile("powersave", &message));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_governor")),
             std::string("powersave\n"));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq")),
             std::string("1200000\n"));
    CHECK_EQ(controller.ConfigCopy().applied_profile, std::string("powersave"));

    CHECK(!controller.ApplyProfile("turbo", &message));
    CHECK_CONTAINS(message, "unknown profile");

    CHECK(controller.SetGovernor("all", "performance", &message));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/devices/system/cpu/cpufreq/policy0/scaling_governor")),
             std::string("performance\n"));

    CHECK(controller.SetZramSize(1024, &message));
    CHECK_EQ(ReadFileOrEmpty(tree.path("sys/block/zram0/disksize")),
             std::string("1073741824\n"));

    // Metrics contract as seen by IAosService.getMetrics().
    const std::string metrics_json = controller.MetricsJson();
    CHECK(JsonLooksBalanced(metrics_json));
    CHECK_CONTAINS(metrics_json, "\"mem\":{\"total_kb\":8107924");
    CHECK_CONTAINS(metrics_json, "\"governor\":\"performance\"");

    int max_temp = 0;
    std::string hottest;
    CHECK(controller.EvaluateThermal(&max_temp, &hottest) == aos::ThermalState::kNormal);
    CHECK_EQ(max_temp, 41000);
    CHECK_EQ(hottest, std::string("x86_pkg_temp"));

    // Broken config must not replace the last known-good configuration.
    tree.Write("data/system/aos/config.json", "{\"cpu\":");
    CHECK(!controller.ReloadAndApply(&messages));
    CHECK(!controller.config_error().empty());
    CHECK_EQ(controller.ConfigCopy().applied_profile, std::string("powersave"));
}

}  // namespace

int main() {
    std::printf("aosd host tests\n");
    std::printf("----------------\n");
    TestConfigParsing();
    TestMetricParsers();
    TestCollector();
    TestAllowlist();
    TestGovernorAndFreqWrites();
    TestZramWrites();
    TestController();
    std::printf("----------------\n");
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) std::printf("ALL TESTS PASSED\n");
    return g_failures == 0 ? 0 : 1;
}
