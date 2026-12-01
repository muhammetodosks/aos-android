/*
 * HOST-ONLY STUB — models the header AIDL generates for
 * aidl/com/aos/IAosService.aidl (ndk backend).
 *
 * Real generated path on device: aidl/com/aos/IAosService.h (include as
 * <aidl/com/aos/IAosService.h>), same as this stub, so binder_service.cpp
 * compiles unchanged against both.
 */
#ifndef AOS_HOST_STUB_AIDL_COM_AOS_IAOSSERVICE_H_
#define AOS_HOST_STUB_AIDL_COM_AOS_IAOSSERVICE_H_

#include <binder_ndk.h>

#include <cstdint>
#include <string>

namespace aidl {
namespace com {
namespace aos {

class IAosService : public ::ndk::ICInterface {
  public:
    static const char* descriptor;
    static constexpr int32_t VERSION = 1;

    virtual ::ndk::ScopedAStatus getMetrics(std::string* out_metrics) = 0;
    virtual ::ndk::ScopedAStatus getThermal(std::string* out_thermal) = 0;
    virtual ::ndk::ScopedAStatus setGovernor(const std::string& target,
                                             const std::string& governor,
                                             bool* out_ok) = 0;
    virtual ::ndk::ScopedAStatus setZramSize(int32_t size_mb, bool* out_ok) = 0;
    virtual ::ndk::ScopedAStatus applyProfile(const std::string& profile,
                                              bool* out_ok) = 0;
};

// Generated code also provides IAosService::fromBinder(); unused by aosd.
class BnAosService : public ::ndk::BnCInterface<IAosService> {
  public:
    ~BnAosService() override = default;
};

}  // namespace aos
}  // namespace com
}  // namespace aidl

#endif  // AOS_HOST_STUB_AIDL_COM_AOS_IAOSSERVICE_H_
