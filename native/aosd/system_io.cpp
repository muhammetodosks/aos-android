// AOS aosd — allowlisted sysfs writes.
#include "system_io.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <sstream>
#include <vector>

#include "log.h"
#include "metrics.h"

namespace aos {
namespace system_io {
namespace {

constexpr int kMaxPolicyIndex = metrics::kMaxCpuPolicies - 1;
// zram0 bounds. 64 MiB is the smallest useful swap area on Android;
// 16 GiB is beyond any 8 GB device and catches unit mistakes (MiB vs bytes).
constexpr int64_t kMinZramMb = 64;
constexpr int64_t kMaxZramMb = 16384;

bool ParseIndexToken(const std::string& token, int max_value, int* index) {
    if (token.empty() || token.size() > 3) return false;
    int value = 0;
    for (const char c : token) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
        if (value > max_value) return false;
    }
    *index = value;
    return true;
}

// Matches "<prefix><digits><suffix>" and returns the index.
bool MatchIndexed(const std::string& rel, const std::string& prefix,
                  const std::string& suffix, int* index) {
    if (rel.size() <= prefix.size() + suffix.size()) return false;
    if (rel.compare(0, prefix.size(), prefix) != 0) return false;
    if (rel.compare(rel.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return false;
    }
    const std::string digits =
        rel.substr(prefix.size(), rel.size() - prefix.size() - suffix.size());
    return ParseIndexToken(digits, kMaxPolicyIndex, index);
}

bool IsKnobToken(const std::string& token) {
    if (token.empty() || token.size() > 32) return false;
    for (const char c : token) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

std::string Trim(const std::string& in) {
    const std::size_t begin = in.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return std::string();
    const std::size_t end = in.find_last_not_of(" \t\r\n");
    return in.substr(begin, end - begin + 1);
}

bool ContainsToken(const std::string& haystack, const std::string& needle) {
    std::istringstream fields(haystack);
    std::string token;
    while (fields >> token) {
        if (token == needle) return true;
    }
    return false;
}

}  // namespace

const char* StatusName(Status status) {
    switch (status) {
        case Status::kOk: return "ok";
        case Status::kNotAllowed: return "not_allowed";
        case Status::kUnavailable: return "unavailable";
        case Status::kIoError: return "io_error";
        case Status::kBusy: return "busy";
        case Status::kRejected: return "rejected";
    }
    return "unknown";
}

Writer::Writer(std::string sys_root, std::string proc_root, bool dry_run)
    : sys_root_(std::move(sys_root)), proc_root_(std::move(proc_root)),
      dry_run_(dry_run) {}

bool Writer::IsAllowlistedPath(const std::string& path) const {
    if (path.find("..") != std::string::npos) return false;
    if (path.compare(0, sys_root_.size(), sys_root_) != 0) return false;
    const std::string rel = path.substr(sys_root_.size());
    int index = -1;

    // cpufreq: unified policyN layout and legacy per-cpu layout.
    if (MatchIndexed(rel, "/devices/system/cpu/cpufreq/policy", "/scaling_governor", &index)) return true;
    if (MatchIndexed(rel, "/devices/system/cpu/cpufreq/policy", "/scaling_min_freq", &index)) return true;
    if (MatchIndexed(rel, "/devices/system/cpu/cpufreq/policy", "/scaling_max_freq", &index)) return true;
    if (MatchIndexed(rel, "/devices/system/cpu/cpu", "/cpufreq/scaling_governor", &index)) return true;
    if (MatchIndexed(rel, "/devices/system/cpu/cpu", "/cpufreq/scaling_min_freq", &index)) return true;
    if (MatchIndexed(rel, "/devices/system/cpu/cpu", "/cpufreq/scaling_max_freq", &index)) return true;

    // zram0 only — never another zram device (shared with other features).
    if (rel == "/block/zram0/disksize") return true;
    if (rel == "/block/zram0/reset") return true;

    // AOS kernel knobs created by patches/kernel (drivers/aos).
    const std::string knob_prefix = "/kernel/aos/";
    if (rel.compare(0, knob_prefix.size(), knob_prefix) == 0) {
        return IsKnobToken(rel.substr(knob_prefix.size()));
    }
    return false;
}

int Writer::PolicyCount() const {
    for (int i = 1; i < metrics::kMaxCpuPolicies; ++i) {
        if (access(PolicyDir(i).c_str(), F_OK) != 0) return i;
    }
    return metrics::kMaxCpuPolicies;
}

std::string Writer::PolicyDir(int policy) const {
    const std::string unified = sys_root_ + "/devices/system/cpu/cpufreq/policy" +
                                std::to_string(policy);
    if (access((unified + "/scaling_governor").c_str(), F_OK) == 0) return unified;
    // Legacy layout (<= 4.14 kernels, some vendor trees).
    return sys_root_ + "/devices/system/cpu/cpu" + std::to_string(policy) + "/cpufreq";
}

Result Writer::ReadStringFile(const std::string& path, std::string* value) const {
    std::string text;
    std::string error;
    if (!metrics::ReadFile(path, &text, &error)) {
        const bool missing = access(path.c_str(), F_OK) != 0;
        return {missing ? Status::kUnavailable : Status::kIoError, error};
    }
    *value = Trim(text);
    return {Status::kOk, std::string()};
}

Result Writer::ReadUint64File(const std::string& path, uint64_t* value) const {
    std::string text;
    std::string error;
    if (!metrics::ReadFile(path, &text, &error)) {
        return {access(path.c_str(), F_OK) != 0 ? Status::kUnavailable : Status::kIoError,
                error};
    }
    if (!metrics::ParseUint64(text, value, &error)) return {Status::kIoError, error};
    return {Status::kOk, std::string()};
}

Result Writer::WriteFile(const std::string& path, const std::string& value,
                         bool verify_readback) {
    if (!IsAllowlistedPath(path)) {
        return {Status::kNotAllowed, "path outside aosd allowlist: " + path};
    }
    if (dry_run_) {
        return {Status::kOk, "dry-run: would write '" + Trim(value) + "' to " + path};
    }
    // O_TRUNC keeps file-backed attributes (debugfs tunables, host fixtures)
    // from retaining the tail of a previously longer value. sysfs ignores it.
    const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC | O_TRUNC);
    if (fd < 0) {
        const int err = errno;
        const Status status =
            (err == ENOENT || err == ENODEV) ? Status::kUnavailable : Status::kIoError;
        return {status, "open " + path + ": " + std::strerror(err)};
    }
    const char* data = value.data();
    std::size_t remaining = value.size();
    while (remaining > 0) {
        const ssize_t written = ::write(fd, data, remaining);
        if (written < 0) {
            if (errno == EINTR) continue;
            const int err = errno;
            ::close(fd);
            // EINVAL / EOPNOTSUPP: kernel rejected the value itself.
            const Status status =
                (err == EINVAL || err == EOPNOTSUPP || err == ERANGE)
                    ? Status::kRejected
                    : Status::kIoError;
            return {status, "write " + path + ": " + std::strerror(err)};
        }
        data += written;
        remaining -= static_cast<std::size_t>(written);
    }
    ::close(fd);
    if (!verify_readback) return {Status::kOk, std::string()};

    std::string actual;
    const Result read = ReadStringFile(path, &actual);
    if (!read.ok()) return {Status::kOk, "written (read-back failed)"};
    if (actual != Trim(value)) {
        return {Status::kRejected,
                "kernel returned '" + actual + "' for requested '" + Trim(value) + "'"};
    }
    return {Status::kOk, std::string()};
}

Result Writer::WriteGovernorForPolicy(int policy, const std::string& governor) {
    const std::string dir = PolicyDir(policy);
    std::string available;
    const Result read = ReadStringFile(dir + "/scaling_available_governors", &available);
    if (!read.ok()) {
        return {read.status, "policy" + std::to_string(policy) + ": " +
                                 (read.status == Status::kUnavailable
                                      ? std::string("kernel has no scaling_available_governors")
                                      : read.message)};
    }
    if (!ContainsToken(available, governor)) {
        return {Status::kRejected, "governor '" + governor + "' not available on policy" +
                                       std::to_string(policy) + " (have: " + available + ")"};
    }
    std::string current;
    if (ReadStringFile(dir + "/scaling_governor", &current).ok() && current == governor) {
        return {Status::kOk, "policy" + std::to_string(policy) + " already " + governor};
    }
    const Result write = WriteFile(dir + "/scaling_governor", governor + "\n", true);
    if (!write.ok()) return {write.status, "policy" + std::to_string(policy) + ": " + write.message};
    return {Status::kOk, "policy" + std::to_string(policy) + " -> " + governor};
}

Result Writer::SetGovernor(const std::string& target, const std::string& governor) {
    if (!config::IsValidGovernorToken(governor)) {
        return {Status::kNotAllowed, "invalid governor token '" + governor + "'"};
    }

    std::vector<int> policies;
    if (target == "all") {
        const int count = PolicyCount();
        for (int i = 0; i < count; ++i) policies.push_back(i);
    } else {
        std::string digits = target;
        for (const char* prefix : {"policy:", "policy", "cpu"}) {
            const std::size_t len = std::strlen(prefix);
            if (digits.compare(0, len, prefix) == 0) {
                digits = digits.substr(len);
                break;
            }
        }
        int index = -1;
        if (!ParseIndexToken(digits, kMaxPolicyIndex, &index)) {
            return {Status::kNotAllowed, "invalid CPU target '" + target + "'"};
        }
        policies.push_back(index);
    }

    std::ostringstream messages;
    Status worst = Status::kOk;
    for (const int policy : policies) {
        const Result result = WriteGovernorForPolicy(policy, governor);
        if (!result.ok() && worst == Status::kOk) worst = result.status;
        if (!messages.str().empty()) messages << "; ";
        messages << result.message;
        if (result.ok()) AOS_LOGI("governor: %s", result.message.c_str());
        else AOS_LOGW("governor: %s", result.message.c_str());
    }
    return {worst, messages.str()};
}

Result Writer::SetFreqLimits(const std::string& target, int64_t min_khz,
                             int64_t max_khz) {
    if (min_khz < 0 || max_khz < 0 || (min_khz > 0 && max_khz > 0 && min_khz > max_khz)) {
        return {Status::kNotAllowed, "invalid frequency limits"};
    }
    std::vector<int> policies;
    if (target == "all") {
        const int count = PolicyCount();
        for (int i = 0; i < count; ++i) policies.push_back(i);
    } else {
        std::string digits = target;
        for (const char* prefix : {"policy:", "policy", "cpu"}) {
            const std::size_t len = std::strlen(prefix);
            if (digits.compare(0, len, prefix) == 0) {
                digits = digits.substr(len);
                break;
            }
        }
        int index = -1;
        if (!ParseIndexToken(digits, kMaxPolicyIndex, &index)) {
            return {Status::kNotAllowed, "invalid CPU target '" + target + "'"};
        }
        policies.push_back(index);
    }

    std::ostringstream messages;
    Status worst = Status::kOk;
    for (const int policy : policies) {
        const std::string dir = PolicyDir(policy);
        uint64_t hw_min = 0;
        uint64_t hw_max = 0;
        uint64_t cur_min = 0;
        uint64_t cur_max = 0;
        ReadUint64File(dir + "/cpuinfo_min_freq", &hw_min);
        ReadUint64File(dir + "/cpuinfo_max_freq", &hw_max);
        if (!ReadUint64File(dir + "/scaling_min_freq", &cur_min).ok() ||
            !ReadUint64File(dir + "/scaling_max_freq", &cur_max).ok()) {
            if (worst == Status::kOk) worst = Status::kUnavailable;
            messages << "policy" << policy << ": scaling_{min,max}_freq unavailable";
            continue;
        }
        int64_t want_min = min_khz > 0 ? min_khz : static_cast<int64_t>(cur_min);
        int64_t want_max = max_khz > 0 ? max_khz : static_cast<int64_t>(cur_max);
        if (hw_min > 0 && want_min < static_cast<int64_t>(hw_min)) want_min = hw_min;
        if (hw_max > 0 && want_max > static_cast<int64_t>(hw_max)) want_max = hw_max;
        if (want_min > want_max) {
            if (worst == Status::kOk) worst = Status::kNotAllowed;
            messages << "policy" << policy << ": clamped range would invert";
            continue;
        }
        // Order writes so the kernel never sees min > max.
        Result first;
        Result second;
        if (want_min > static_cast<int64_t>(cur_max)) {
            first = WriteFile(dir + "/scaling_max_freq", std::to_string(want_max) + "\n", false);
            second = WriteFile(dir + "/scaling_min_freq", std::to_string(want_min) + "\n", false);
        } else {
            first = WriteFile(dir + "/scaling_min_freq", std::to_string(want_min) + "\n", false);
            second = WriteFile(dir + "/scaling_max_freq", std::to_string(want_max) + "\n", false);
        }
        const Result& failure = first.ok() ? second : first;
        if (!failure.ok() && worst == Status::kOk) worst = failure.status;
        messages << "policy" << policy << ": " << want_min << ".." << want_max
                 << " kHz " << (failure.ok() ? "ok" : failure.message);
    }
    return {worst, messages.str()};
}

Result Writer::ApplyCpu(const config::CpuSettings& settings) {
    Status worst = Status::kOk;
    std::string message;
    if (!settings.governor.empty()) {
        const Result result = SetGovernor("all", settings.governor);
        message += result.message;
        if (!result.ok()) worst = result.status;
    }
    if (settings.min_freq_khz > 0 || settings.max_freq_khz > 0) {
        const Result result =
            SetFreqLimits("all", settings.min_freq_khz, settings.max_freq_khz);
        if (!message.empty()) message += "; ";
        message += result.message;
        if (!result.ok() && worst == Status::kOk) worst = result.status;
    }
    if (worst == Status::kOk) return {Status::kOk, message.empty() ? "cpu: nothing to do" : message};
    return {worst, message};
}

Result Writer::ResizeZram(int64_t size_mb, bool swapon) {
    if (size_mb < kMinZramMb || size_mb > kMaxZramMb) {
        return {Status::kNotAllowed, "zram size out of range (64..16384 MiB)"};
    }
    const std::string disksize_path = sys_root_ + "/block/zram0/disksize";
    const std::string reset_path = sys_root_ + "/block/zram0/reset";
    const std::string device = "/dev/block/zram0";

    // Is zram0 currently used as swap?
    std::string swaps;
    uint64_t used_kb = 0;
    bool swap_active = false;
    if (metrics::ReadFile(proc_root_ + "/swaps", &swaps, nullptr)) {
        metrics::ParseSwapUsedForZram(swaps, &used_kb, &swap_active);
    }

    if (swap_active && !swapon) {
        return {Status::kBusy,
                "zram0 carries " + std::to_string(used_kb) +
                    " KiB of active swap; set zram.swapon=true to re-create it"};
    }
    if (swap_active) {
        std::string error;
        if (!dry_run_ && !RunZramSwapHelper("/system/bin/swapoff", device, &error)) {
            return {Status::kUnavailable, "swapoff failed, zram left untouched: " + error};
        }
    }

    // Reset first: the kernel requires the device to be unused to change
    // disksize. On kernels without a reset node, only a zero disksize can be
    // grown, so we report a clear error instead of writing garbage.
    const Result reset = WriteFile(reset_path, "1\n", false);
    if (!reset.ok() && reset.status != Status::kUnavailable) {
        return {reset.status, "zram reset failed: " + reset.message};
    }
    const uint64_t bytes = static_cast<uint64_t>(size_mb) * 1024ULL * 1024ULL;
    const Result wrote = WriteFile(disksize_path, std::to_string(bytes) + "\n", true);
    if (!wrote.ok()) return {wrote.status, "zram disksize: " + wrote.message};

    std::string message = "zram0 -> " + std::to_string(size_mb) + " MiB";
    if (swapon) {
        std::string error;
        if (dry_run_) {
            message += " (dry-run: mkswap/swapon skipped)";
        } else if (!RunZramSwapHelper("/system/bin/mkswap", device, &error)) {
            return {Status::kUnavailable,
                    message + " but mkswap failed: " + error +
                        "; device resized but not swapped on"};
        } else if (!RunZramSwapHelper("/system/bin/swapon", device, &error)) {
            return {Status::kUnavailable, message + " but swapon failed: " + error};
        } else {
            message += " (swap re-created)";
        }
    }
    return {Status::kOk, message};
}

Result Writer::ApplyZram(const config::ZramSettings& settings) {
    if (settings.size_mb == 0) return {Status::kOk, "zram: nothing to do"};
    return ResizeZram(settings.size_mb, settings.swapon);
}

Result Writer::WriteAosProfile(const std::string& profile_name) {
    if (!config::IsValidGovernorToken(profile_name)) {
        return {Status::kNotAllowed, "invalid profile name"};
    }
    const Result result =
        WriteFile(sys_root_ + "/kernel/aos/profile", profile_name + "\n", false);
    if (result.status == Status::kUnavailable) {
        return {Status::kOk, "kernel aos knobs absent (patches/kernel not applied)"};
    }
    return result;
}

bool RunZramSwapHelper(const std::string& program, const std::string& device,
                       std::string* error) {
    const pid_t pid = ::fork();
    if (pid < 0) {
        if (error != nullptr) *error = std::string("fork: ") + std::strerror(errno);
        return false;
    }
    if (pid == 0) {
        // Child: fixed argv only, no shell, no user-controlled strings.
        char* const argv[] = {const_cast<char*>(program.c_str()),
                              const_cast<char*>(device.c_str()), nullptr};
        ::execv(program.c_str(), argv);
        ::_exit(127);
    }
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            if (error != nullptr) *error = std::string("waitpid: ") + std::strerror(errno);
            return false;
        }
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::ostringstream oss;
        oss << program << " exited with " << (WIFEXITED(status) ? WEXITSTATUS(status) : -1);
        if (error != nullptr) *error = oss.str();
        return false;
    }
    return true;
}

}  // namespace system_io
}  // namespace aos
