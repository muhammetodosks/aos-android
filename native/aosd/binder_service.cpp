// AOS aosd — binder service implementation (libbinder_ndk).
#include "binder_service.h"

#include <binder_ndk.h>

#include <unistd.h>

#include "log.h"

namespace aos {
namespace {

constexpr uid_t kUidRoot = 0;
constexpr uid_t kUidSystem = 1000;

}  // namespace

bool AosService::CallerMayConfigure() {
    const uid_t uid = AIBinder_getCallingUid();
    if (uid == kUidRoot || uid == kUidSystem) return true;
    AOS_LOGW("rejecting privileged AIDL call from uid %d", static_cast<int>(uid));
    return false;
}

ndk::ScopedAStatus AosService::getMetrics(std::string* out_metrics) {
    if (out_metrics == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_NULL_POINTER);
    }
    *out_metrics = controller_->MetricsJson();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus AosService::getThermal(std::string* out_thermal) {
    if (out_thermal == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_NULL_POINTER);
    }
    *out_thermal = controller_->ThermalJson();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus AosService::setGovernor(const std::string& target,
                                           const std::string& governor,
                                           bool* out_ok) {
    if (out_ok == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_NULL_POINTER);
    }
    if (!CallerMayConfigure()) {
        *out_ok = false;
        return ndk::ScopedAStatus::fromExceptionCode(EX_SECURITY);
    }
    std::string message;
    *out_ok = controller_->SetGovernor(target, governor, &message);
    if (!*out_ok) AOS_LOGW("setGovernor failed: %s", message.c_str());
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus AosService::setZramSize(int32_t size_mb, bool* out_ok) {
    if (out_ok == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_NULL_POINTER);
    }
    if (!CallerMayConfigure()) {
        *out_ok = false;
        return ndk::ScopedAStatus::fromExceptionCode(EX_SECURITY);
    }
    std::string message;
    *out_ok = controller_->SetZramSize(static_cast<int64_t>(size_mb), &message);
    if (!*out_ok) AOS_LOGW("setZramSize failed: %s", message.c_str());
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus AosService::applyProfile(const std::string& profile, bool* out_ok) {
    if (out_ok == nullptr) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_NULL_POINTER);
    }
    if (!CallerMayConfigure()) {
        *out_ok = false;
        return ndk::ScopedAStatus::fromExceptionCode(EX_SECURITY);
    }
    std::string message;
    *out_ok = controller_->ApplyProfile(profile, &message);
    if (!*out_ok) AOS_LOGW("applyProfile failed: %s", message.c_str());
    return ndk::ScopedAStatus::ok();
}

bool RegisterAndRunBinderService(Controller* controller) {
    ABinderProcess_setThreadPoolMaxThreadCount(kAosBinderThreads);
    const std::shared_ptr<AosService> service =
        ndk::SharedRefBase::make<AosService>(controller);
    if (service == nullptr) {
        AOS_LOGE("cannot allocate AosService");
        return false;
    }
    const binder_status_t status =
        AServiceManager_addService(service->asBinder().get(), kAosServiceInstance);
    if (status != STATUS_OK) {
        AOS_LOGE("AServiceManager_addService(%s) failed: %d", kAosServiceInstance,
                 static_cast<int>(status));
        return false;
    }
    AOS_LOGI("registered binder service %s", kAosServiceInstance);
    ABinderProcess_joinThreadPool();
    AOS_LOGI("binder thread pool exited");
    return true;
}

}  // namespace aos
