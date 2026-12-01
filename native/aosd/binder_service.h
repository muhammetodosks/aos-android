/*
 * AOS aosd — binder service exposing IAosService over libbinder_ndk.
 *
 * Threading: the binder thread pool owns this object's lifetime; Controller is
 * injected and outlives the service (main() joins the pool before teardown).
 */
#ifndef AOS_AOSD_BINDER_SERVICE_H_
#define AOS_AOSD_BINDER_SERVICE_H_

#include <aidl/com/aos/IAosService.h>

#include <cstdint>
#include <string>

#include "controller.h"

namespace aos {

// Instance name used with AServiceManager_addService()/ServiceManager.
// ServiceManager.getService("com.aos.IAosService/aos") on the client side.
constexpr const char* kAosServiceInstance = "com.aos.IAosService/aos";
constexpr int kAosBinderThreads = 4;

class AosService : public aidl::com::aos::BnAosService {
  public:
    explicit AosService(Controller* controller) : controller_(controller) {}

    ndk::ScopedAStatus getMetrics(std::string* out_metrics) override;
    ndk::ScopedAStatus getThermal(std::string* out_thermal) override;
    ndk::ScopedAStatus setGovernor(const std::string& target,
                                   const std::string& governor,
                                   bool* out_ok) override;
    ndk::ScopedAStatus setZramSize(int32_t size_mb, bool* out_ok) override;
    ndk::ScopedAStatus applyProfile(const std::string& profile, bool* out_ok) override;

  private:
    // Privileged methods are only callable by root/system. Returns false for
    // app UIDs; the framework must proxy and check AOS_CONTROL itself.
    static bool CallerMayConfigure();

    Controller* controller_;
};

// Registers |controller| as |kAosServiceInstance| and blocks in the binder
// thread pool. Returns false if registration fails (caller should exit 1).
bool RegisterAndRunBinderService(Controller* controller);

}  // namespace aos

#endif  // AOS_AOSD_BINDER_SERVICE_H_
