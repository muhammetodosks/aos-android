// AOS aosd — orchestration layer implementation.
#include "controller.h"

#include <utility>

#include "log.h"

namespace aos {

const char* ThermalStateName(ThermalState state) {
    switch (state) {
        case ThermalState::kUnknown: return "unknown";
        case ThermalState::kNormal: return "normal";
        case ThermalState::kWarn: return "warn";
        case ThermalState::kCritical: return "critical";
    }
    return "unknown";
}

Controller::Controller(ControllerOptions options)
    : options_(std::move(options)),
      writer_(options_.roots.sys, options_.roots.proc, options_.dry_run),
      collector_(options_.roots) {}

bool Controller::ReloadAndApply(std::vector<std::string>* messages) {
    const config::LoadResult loaded = config::LoadConfigFile(options_.config_path);
    if (!loaded.ok) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            config_error_ = loaded.error;
        }
        AOS_LOGW("config: %s (keeping previous configuration)", loaded.error.c_str());
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& warning : loaded.warnings) {
        AOS_LOGW("config: %s", warning.c_str());
        if (messages != nullptr) messages->push_back("warning: " + warning);
    }
    config_ = loaded.config;
    config_loaded_ = true;
    config_error_.clear();
    AOS_LOGI("config: loaded %s (version %d, %zu profiles)", options_.config_path.c_str(),
             config_.version, config_.profiles.size());
    ApplyCurrentLocked(messages);
    return true;
}

void Controller::ApplyCurrentLocked(std::vector<std::string>* messages) {
    auto record = [messages](const system_io::Result& result, const char* what) {
        if (result.ok()) {
            AOS_LOGI("%s: %s", what, result.message.c_str());
        } else {
            AOS_LOGW("%s: %s (%s)", what, result.message.c_str(),
                     system_io::StatusName(result.status));
        }
        if (messages != nullptr) {
            messages->push_back(std::string(what) + ": " + result.message);
        }
    };

    if (!config_.cpu.governor.empty() || config_.cpu.min_freq_khz > 0 ||
        config_.cpu.max_freq_khz > 0) {
        record(writer_.ApplyCpu(config_.cpu), "cpu");
    }
    if (config_.zram.size_mb > 0) {
        record(writer_.ApplyZram(config_.zram), "zram");
    }
    if (!config_.applied_profile.empty()) {
        record(writer_.WriteAosProfile(config_.applied_profile), "kernel-profile");
    }
}

bool Controller::SetGovernor(const std::string& target, const std::string& governor,
                             std::string* message) {
    // Validate against the schema before touching sysfs: an invalid token is a
    // caller bug, not an I/O failure.
    if (!config::IsValidGovernorToken(governor)) {
        if (message != nullptr) *message = "invalid governor token";
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const system_io::Result result = writer_.SetGovernor(target, governor);
    if (message != nullptr) *message = result.message;
    if (!result.ok()) {
        AOS_LOGW("setGovernor(%s, %s): %s", target.c_str(), governor.c_str(),
                 result.message.c_str());
        return false;
    }
    // Only mirror into memory for the cluster-wide case; per-policy changes
    // are intentionally not persisted to config.json (the Control Center owns
    // the file and is the source of truth).
    if (target == "all") config_.cpu.governor = governor;
    AOS_LOGI("setGovernor(%s, %s): %s", target.c_str(), governor.c_str(),
             result.message.c_str());
    return true;
}

bool Controller::SetZramSize(int64_t size_mb, std::string* message) {
    std::lock_guard<std::mutex> lock(mutex_);
    const system_io::Result result =
        writer_.ResizeZram(size_mb, config_.zram.swapon);
    if (message != nullptr) *message = result.message;
    if (result.ok()) {
        config_.zram.size_mb = size_mb;
        AOS_LOGI("setZramSize(%lld): %s", static_cast<long long>(size_mb),
                 result.message.c_str());
        return true;
    }
    AOS_LOGW("setZramSize(%lld): %s (%s)", static_cast<long long>(size_mb),
             result.message.c_str(), system_io::StatusName(result.status));
    return false;
}

bool Controller::ApplyProfile(const std::string& name, std::string* message) {
    std::lock_guard<std::mutex> lock(mutex_);
    const config::Profile* profile = config_.FindProfile(name);
    if (profile == nullptr) {
        if (message != nullptr) *message = "unknown profile '" + name + "'";
        return false;
    }
    std::vector<std::string> messages;
    const system_io::Result cpu = writer_.ApplyCpu(profile->cpu);
    messages.push_back(cpu.message);
    bool ok = cpu.ok();
    if (profile->zram.size_mb > 0) {
        const system_io::Result zram = writer_.ApplyZram(profile->zram);
        messages.push_back(zram.message);
        ok = ok && zram.ok();
    }
    const system_io::Result knob = writer_.WriteAosProfile(name);
    if (!knob.ok()) messages.push_back(knob.message);

    std::string joined;
    for (const auto& m : messages) {
        if (!joined.empty()) joined += "; ";
        joined += m;
    }
    if (message != nullptr) *message = joined;
    if (ok) {
        config_.applied_profile = name;
        AOS_LOGI("applyProfile(%s): %s", name.c_str(), joined.c_str());
    } else {
        AOS_LOGW("applyProfile(%s): %s", name.c_str(), joined.c_str());
    }
    return ok;
}

std::string Controller::MetricsJson() {
    std::lock_guard<std::mutex> lock(collector_mutex_);
    return metrics::FormatMetricsJson(collector_.Collect());
}

std::string Controller::ThermalJson() {
    std::lock_guard<std::mutex> lock(collector_mutex_);
    return metrics::FormatThermalJson(collector_.Collect());
}

ThermalState Controller::EvaluateThermal(int* max_temp_mc,
                                         std::string* hottest_type) {
    metrics::Metrics m;
    {
        std::lock_guard<std::mutex> lock(collector_mutex_);
        m = collector_.Collect();
    }
    int hottest = -1000000;
    std::string type;
    for (const auto& zone : m.thermal) {
        if (zone.temp_mc > hottest) {
            hottest = zone.temp_mc;
            type = zone.type;
        }
    }
    if (max_temp_mc != nullptr) *max_temp_mc = hottest == -1000000 ? 0 : hottest;
    if (hottest_type != nullptr) *hottest_type = type;
    if (hottest == -1000000) return ThermalState::kUnknown;

    config::ThermalSettings thermal;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        thermal = config_.thermal;
    }
    if (hottest >= thermal.critical_mc) return ThermalState::kCritical;
    if (hottest >= thermal.warn_mc) return ThermalState::kWarn;
    return ThermalState::kNormal;
}

config::Config Controller::ConfigCopy() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

bool Controller::config_loaded() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_loaded_;
}

std::string Controller::config_error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_error_;
}

}  // namespace aos
