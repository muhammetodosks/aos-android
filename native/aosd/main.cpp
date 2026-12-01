/*
 * AOS aosd — main entry point.
 *
 * Modes:
 *   (default)              run the daemon: policy loop + binder service
 *   --once                 collect and print one metrics JSON document, exit
 *   --print-thermal        print the thermal JSON document, exit
 *   --validate-config      parse the config file and report warnings/errors
 *   --write-default        emit the example config (to --config or stdout)
 *   --dry-run              never write to sysfs (reads and binder still work)
 *   --no-binder            skip binder registration (host testing, recovery)
 *
 * Privilege model: the process runs as `system` per init.aos.rc. Kernel knobs
 * that require stronger DAC (cpufreq scaling_governor, zram reset) are only
 * writable when the device grants them; aosd reports a clear error instead of
 * attempting privilege escalation. See README.md ("Privileges").
 */
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#include "binder_service.h"
#include "config.h"
#include "controller.h"
#include "log.h"
#include "metrics.h"

namespace {

constexpr const char* kVersion = "0.1.0";
constexpr int kDefaultIntervalMs = 1000;
constexpr int kConfigPollMs = 2000;

std::atomic<bool> g_stop{false};

void OnSignal(int signum) {
    (void)signum;
    g_stop.store(true, std::memory_order_relaxed);
}

void InstallSignalHandlers() {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_handler = OnSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;  // no SA_RESTART: let blocking sleeps wake up
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    // A crashed parent must not leave a zombie daemon behind.
    signal(SIGPIPE, SIG_IGN);
}

struct Options {
    std::string config_path = aos::config::kDefaultPath;
    std::string proc_root = aos::config::kDefaultProcRoot;
    std::string sys_root = aos::config::kDefaultSysRoot;
    int interval_ms = kDefaultIntervalMs;
    bool dry_run = false;
    bool no_binder = false;
    bool once = false;
    bool print_thermal = false;
    bool validate_config = false;
    bool write_default = false;
    bool help = false;
    bool version = false;
    std::string log_level = "info";
};

void PrintUsage(const char* argv0) {
    std::fprintf(stderr,
                 "usage: %s [options]\n"
                 "\n"
                 "  --config PATH        config file (default %s)\n"
                 "  --proc-root PATH     /proc prefix (testing)\n"
                 "  --sys-root PATH      /sys prefix (testing)\n"
                 "  --interval-ms N      policy/thermal loop period (default %d)\n"
                 "  --dry-run            never write to sysfs\n"
                 "  --no-binder          do not register the AIDL service\n"
                 "  --once               print one metrics JSON document and exit\n"
                 "  --print-thermal      print the thermal JSON document and exit\n"
                 "  --validate-config    parse the config and report problems\n"
                 "  --write-default      write the example config to PATH (or stdout)\n"
                 "  --log-level LEVEL    debug|info|warn|error (default info)\n"
                 "  --version            print version\n"
                 "  --help               this text\n",
                 argv0, aos::config::kDefaultPath, kDefaultIntervalMs);
}

bool MatchOption(const char* arg, const char* name, const char** value) {
    const std::size_t len = std::strlen(name);
    if (std::strncmp(arg, name, len) != 0) return false;
    if (arg[len] == '\0') {
        *value = nullptr;
        return true;
    }
    if (arg[len] == '=') {
        *value = arg + len + 1;
        return true;
    }
    return false;
}

bool ParseOptions(int argc, char** argv, Options* options, std::string* error) {
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        const char* value = nullptr;
        auto need_value = [&](const char* name, const char** out) -> bool {
            if (value != nullptr && *value != '\0') {
                *out = value;
                return true;
            }
            if (i + 1 >= argc) {
                *error = std::string(name) + " requires a value";
                return false;
            }
            *out = argv[++i];
            return true;
        };

        if (MatchOption(arg, "--config", &value)) {
            const char* v = nullptr;
            if (!need_value("--config", &v)) return false;
            options->config_path = v;
        } else if (MatchOption(arg, "--proc-root", &value)) {
            const char* v = nullptr;
            if (!need_value("--proc-root", &v)) return false;
            options->proc_root = v;
        } else if (MatchOption(arg, "--sys-root", &value)) {
            const char* v = nullptr;
            if (!need_value("--sys-root", &v)) return false;
            options->sys_root = v;
        } else if (MatchOption(arg, "--interval-ms", &value)) {
            const char* v = nullptr;
            if (!need_value("--interval-ms", &v)) return false;
            char* end = nullptr;
            const long parsed = std::strtol(v, &end, 10);
            if (end == v || *end != '\0' || parsed < 100 || parsed > 60000) {
                *error = "--interval-ms must be 100..60000";
                return false;
            }
            options->interval_ms = static_cast<int>(parsed);
        } else if (MatchOption(arg, "--log-level", &value)) {
            const char* v = nullptr;
            if (!need_value("--log-level", &v)) return false;
            options->log_level = v;
        } else if (std::strcmp(arg, "--dry-run") == 0) {
            options->dry_run = true;
        } else if (std::strcmp(arg, "--no-binder") == 0) {
            options->no_binder = true;
        } else if (std::strcmp(arg, "--once") == 0) {
            options->once = true;
        } else if (std::strcmp(arg, "--print-thermal") == 0) {
            options->print_thermal = true;
        } else if (std::strcmp(arg, "--validate-config") == 0) {
            options->validate_config = true;
        } else if (std::strcmp(arg, "--write-default") == 0) {
            options->write_default = true;
        } else if (std::strcmp(arg, "--version") == 0) {
            options->version = true;
        } else if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
            options->help = true;
        } else {
            *error = std::string("unknown option '") + arg + "'";
            return false;
        }
    }
    return true;
}

aos::ControllerOptions MakeControllerOptions(const Options& options) {
    aos::ControllerOptions controller_options;
    controller_options.config_path = options.config_path;
    controller_options.roots.proc = options.proc_root;
    controller_options.roots.sys = options.sys_root;
    controller_options.dry_run = options.dry_run;
    return controller_options;
}

int RunOnce(const Options& options) {
    aos::metrics::Roots roots{options.proc_root, options.sys_root};
    aos::metrics::Collector collector(roots);
    const aos::metrics::Metrics metrics = collector.Collect();
    std::printf("%s\n", aos::metrics::FormatMetricsJson(metrics).c_str());
    // A failure to read meminfo means we are not on a usable Linux /proc, which
    // is a real error; missing cpufreq/thermal/zram is normal on some kernels.
    return metrics.has_meminfo ? 0 : 1;
}

int PrintThermal(const Options& options) {
    aos::metrics::Roots roots{options.proc_root, options.sys_root};
    aos::metrics::Collector collector(roots);
    const aos::metrics::Metrics metrics = collector.Collect();
    std::printf("%s\n", aos::metrics::FormatThermalJson(metrics).c_str());
    return metrics.thermal.empty() ? 1 : 0;
}

int ValidateConfig(const Options& options) {
    const aos::config::LoadResult result = aos::config::LoadConfigFile(options.config_path);
    for (const auto& warning : result.warnings) {
        std::fprintf(stderr, "warning: %s\n", warning.c_str());
    }
    if (!result.ok) {
        std::fprintf(stderr, "invalid config: %s\n", result.error.c_str());
        return 1;
    }
    std::printf("config ok: %zu profiles, version %d\n", result.config.profiles.size(),
                result.config.version);
    return 0;
}

int WriteDefaultConfig(const Options& options) {
    const std::string json = aos::config::ExampleConfigJson();
    if (options.config_path.empty()) {
        std::fputs(json.c_str(), stdout);
        return 0;
    }
    FILE* file = std::fopen(options.config_path.c_str(), "w");
    if (file == nullptr) {
        std::fprintf(stderr, "cannot write %s: %s\n", options.config_path.c_str(),
                     std::strerror(errno));
        return 1;
    }
    const std::size_t written = std::fwrite(json.data(), 1, json.size(), file);
    const bool ok = written == json.size() && std::fclose(file) == 0;
    if (!ok) {
        std::fprintf(stderr, "short write to %s\n", options.config_path.c_str());
        return 1;
    }
    std::printf("wrote example config to %s\n", options.config_path.c_str());
    return 0;
}

// Policy loop: thermal state transitions are reported, never acted on
// silently. aosd must not override the user's profile on its own; it only
// publishes the state so the framework/SystemUI can ask for a profile change.
void PolicyLoop(aos::Controller* controller, int interval_ms,
                const std::string& config_path) {
    aos::ThermalState last_state = aos::ThermalState::kUnknown;
    time_t last_mtime = 0;
    time_t last_check = 0;
    int last_seen_size = -1;
    {
        // Seed the reload watermark so the config applied by the caller is not
        // re-applied on the first iteration.
        struct stat st;
        if (stat(config_path.c_str(), &st) == 0) {
            last_mtime = st.st_mtime;
            last_seen_size = static_cast<int>(st.st_size);
        }
    }

    while (!g_stop.load(std::memory_order_relaxed)) {
        const auto started = std::chrono::steady_clock::now();

        int max_temp_mc = 0;
        std::string hottest;
        const aos::ThermalState state =
            controller->EvaluateThermal(&max_temp_mc, &hottest);
        if (state != last_state) {
            if (state == aos::ThermalState::kCritical) {
                AOS_LOGW("thermal: CRITICAL %.1f C on %s — user profile left untouched; "
                         "framework should select a lower power profile",
                         static_cast<double>(max_temp_mc) / 1000.0, hottest.c_str());
            } else if (state == aos::ThermalState::kWarn) {
                AOS_LOGI("thermal: warn  %.1f C on %s",
                         static_cast<double>(max_temp_mc) / 1000.0, hottest.c_str());
            } else if (state == aos::ThermalState::kNormal) {
                AOS_LOGI("thermal: normal (%.1f C)", static_cast<double>(max_temp_mc) / 1000.0);
            }
            last_state = state;
        }

        // Reload config.json when it changes (Control Center writes atomically).
        const time_t now = std::time(nullptr);
        if (now - last_check >= (kConfigPollMs / 1000)) {
            last_check = now;
            struct stat st;
            if (stat(config_path.c_str(), &st) == 0) {
                const int size = static_cast<int>(st.st_size);
                if (st.st_mtime != last_mtime || size != last_seen_size) {
                    last_mtime = st.st_mtime;
                    last_seen_size = size;
                    std::vector<std::string> messages;
                    controller->ReloadAndApply(&messages);
                }
            }
        }

        // Sleep in 100 ms slices so SIGTERM is honoured promptly.
        const int slice_ms = 100;
        for (int slept = 0; slept < interval_ms && !g_stop.load();
             slept += slice_ms) {
            std::this_thread::sleep_for(std::chrono::milliseconds(slice_ms));
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
        if (elapsed.count() > interval_ms * 4) {
            AOS_LOGW("policy loop is slow: %lld ms for a %d ms interval",
                     static_cast<long long>(elapsed.count()), interval_ms);
        }
    }
}

int RunDaemon(const Options& options) {
    aos::Controller controller(MakeControllerOptions(options));
    std::vector<std::string> messages;
    if (!controller.ReloadAndApply(&messages)) {
        AOS_LOGW("starting with defaults: %s", controller.config_error().c_str());
    }

    InstallSignalHandlers();
    AOS_LOGI("aosd %s starting (config=%s dry_run=%d binder=%d)", kVersion,
             options.config_path.c_str(), options.dry_run ? 1 : 0,
             options.no_binder ? 0 : 1);

    std::thread policy(PolicyLoop, &controller, options.interval_ms,
                       options.config_path);

    if (options.no_binder) {
        while (!g_stop.load(std::memory_order_relaxed)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        policy.join();
        AOS_LOGI("aosd stopped");
        return 0;
    }

    // Binder registration owns a thread pool; run it on a detached thread and
    // let the main thread supervise shutdown. There is no persistent state to
    // flush, so _exit() after the signal is safe and avoids destructor races
    // with the binder pool (documented in README.md).
    std::thread binder_thread([&controller]() {
        if (!aos::RegisterAndRunBinderService(&controller)) {
            AOS_LOGE("binder registration failed; daemon cannot serve AIDL");
            g_stop.store(true);
        }
    });
    binder_thread.detach();

    while (!g_stop.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    AOS_LOGI("aosd stopping");
    policy.join();
    std::fflush(nullptr);
    ::_exit(0);
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    std::string error;
    if (!ParseOptions(argc, argv, &options, &error)) {
        std::fprintf(stderr, "aosd: %s\n", error.c_str());
        PrintUsage(argv[0]);
        return 2;
    }
    if (options.help) {
        PrintUsage(argv[0]);
        return 0;
    }
    if (options.version) {
        std::printf("aosd %s (AOS)\n", kVersion);
        return 0;
    }
    aos::log::SetMinLevel(aos::log::ParseLevel(options.log_level.c_str()));

    if (options.validate_config) return ValidateConfig(options);
    if (options.write_default) return WriteDefaultConfig(options);
    if (options.print_thermal) return PrintThermal(options);
    if (options.once) return RunOnce(options);
    return RunDaemon(options);
}
