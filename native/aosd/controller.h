/*
 * AOS aosd — orchestration layer.
 *
 * Keeps the daemon's three concerns separate and testable:
 *   config::Config      — what the user asked for (/data/system/aos/config.json)
 *   metrics::Collector  — what the machine is doing (read-only)
 *   system_io::Writer   — how we change it (allowlisted sysfs)
 *
 * The Controller is the only object the binder service and the periodic loop
 * share; all mutable state is guarded by a mutex because binder calls arrive
 * on a thread pool while the policy loop runs on its own thread.
 */
#ifndef AOS_AOSD_CONTROLLER_H_
#define AOS_AOSD_CONTROLLER_H_

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "metrics.h"
#include "system_io.h"

namespace aos {

struct ControllerOptions {
    std::string config_path = config::kDefaultPath;
    metrics::Roots roots;
    bool dry_run = false;
};

enum class ThermalState { kUnknown = 0, kNormal, kWarn, kCritical };

const char* ThermalStateName(ThermalState state);

class Controller {
  public:
    explicit Controller(ControllerOptions options);

    // Loads config.json; on success applies cpu+zram settings. On failure the
    // previous configuration keeps running (we never apply a half-parsed file).
    bool ReloadAndApply(std::vector<std::string>* messages);

    bool SetGovernor(const std::string& target, const std::string& governor,
                     std::string* message);
    bool SetZramSize(int64_t size_mb, std::string* message);
    bool ApplyProfile(const std::string& name, std::string* message);

    std::string MetricsJson();
    std::string ThermalJson();
    ThermalState EvaluateThermal(int* max_temp_mc, std::string* hottest_type);

    config::Config ConfigCopy() const;
    bool config_loaded() const;
    std::string config_error() const;
    const ControllerOptions& options() const { return options_; }

  private:
    void ApplyCurrentLocked(std::vector<std::string>* messages);

    ControllerOptions options_;
    mutable std::mutex mutex_;
    config::Config config_;
    bool config_loaded_ = false;
    std::string config_error_;
    system_io::Writer writer_;
    metrics::Collector collector_;
    std::mutex collector_mutex_;
};

}  // namespace aos

#endif  // AOS_AOSD_CONTROLLER_H_
