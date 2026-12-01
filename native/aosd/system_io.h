/*
 * AOS aosd — the only component allowed to write kernel tunables.
 *
 * Least privilege:
 *   - Paths are never taken from user input. They are assembled from a fixed
 *     root + a validated integer index + a compiled-in file name.
 *   - Every write goes through IsAllowlistedPath(), a hard-coded allowlist of
 *     (prefix, index, suffix) triples. Anything else is refused before open().
 *   - Governor names must be present verbatim in the kernel's
 *     scaling_available_governors list.
 *   - Frequency limits are clamped to cpuinfo_min/max_freq and ordered so the
 *     kernel never observes min > max.
 *   - zram resizing refuses to act while zram0 is in use unless the caller
 *     explicitly asked to re-create the swap area.
 *
 * See sepolicy/aosd.te for the matching SELinux allow rules; the two lists
 * must stay in sync (documented in README.md).
 */
#ifndef AOS_AOSD_SYSTEM_IO_H_
#define AOS_AOSD_SYSTEM_IO_H_

#include <cstdint>
#include <string>

#include "config.h"

namespace aos {
namespace system_io {

enum class Status {
    kOk = 0,
    kNotAllowed,    // path outside the allowlist / bad target
    kUnavailable,   // control file missing (feature absent on this kernel)
    kIoError,
    kBusy,          // e.g. zram0 is in use and swapoff was not requested
    kRejected,      // kernel refused the value (e.g. unknown governor)
};

struct Result {
    Status status = Status::kIoError;
    std::string message;

    bool ok() const { return status == Status::kOk; }
};

const char* StatusName(Status status);

class Writer {
  public:
    // |sys_root| is normally "/sys"; tests point it at a fixture tree.
    Writer(std::string sys_root, std::string proc_root, bool dry_run);

    // target: "all", "policy0", "policy:0", "cpu3" or just "0".
    Result SetGovernor(const std::string& target, const std::string& governor);
    Result SetFreqLimits(const std::string& target, int64_t min_khz, int64_t max_khz);
    Result ApplyCpu(const config::CpuSettings& settings);
    Result ResizeZram(int64_t size_mb, bool swapon);
    Result ApplyZram(const config::ZramSettings& settings);

    // Best-effort mirror of the effective profile into the kernel-side AOS
    // knobs (/sys/kernel/aos/*). Missing files are not an error: the knob
    // only exists when patches/kernel has been applied.
    Result WriteAosProfile(const std::string& profile_name);

    bool dry_run() const { return dry_run_; }

    // Exposed for tests: true if |path| is inside the compiled-in allowlist.
    bool IsAllowlistedPath(const std::string& path) const;

    // Number of cpufreq policies discovered under |sys_root| (>=1).
    int PolicyCount() const;

  private:
    std::string PolicyDir(int policy) const;
    Result WriteFile(const std::string& path, const std::string& value,
                     bool verify_readback);
    Result WriteGovernorForPolicy(int policy, const std::string& governor);
    Result ReadStringFile(const std::string& path, std::string* value) const;
    Result ReadUint64File(const std::string& path, uint64_t* value) const;

    std::string sys_root_;
    std::string proc_root_;
    bool dry_run_ = false;
};

// Runs /system/bin/{swapoff,mkswap,swapon} with a fixed argv (no shell, no
// user data). Kept separate so its SELinux impact is easy to audit.
bool RunZramSwapHelper(const std::string& program, const std::string& device,
                       std::string* error);

}  // namespace system_io
}  // namespace aos

#endif  // AOS_AOSD_SYSTEM_IO_H_
