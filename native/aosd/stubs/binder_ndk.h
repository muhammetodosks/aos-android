/*
 * HOST-ONLY STUB — not shipped, not part of Android.bp sources.
 *
 * Declares the subset of libbinder_ndk that aosd uses, so that
 *   g++ -std=c++17 -fsyntax-only -DAOS_HOST_BUILD -Istubs
 * can type-check binder_service.cpp on a machine without an AOSP tree.
 *
 * The signatures mirror the real NDK headers (binder_ndk.h,
 * android/binder_auto_utils.h) as of android-13/14:
 *   ndk::ScopedAStatus, ndk::SpAIBinder, ndk::ICInterface,
 *   ndk::BnCInterface<T>, ndk::SharedRefBase::make<T>(...),
 *   AServiceManager_addService(), ABinderProcess_{setThreadPoolMaxThreadCount,
 *   joinThreadPool}(), AIBinder_getCallingUid().
 */
#ifndef AOS_HOST_STUB_BINDER_NDK_H_
#define AOS_HOST_STUB_BINDER_NDK_H_

#include <sys/types.h>
#include <unistd.h>

#include <cstdint>
#include <memory>
#include <utility>

using binder_status_t = int32_t;

constexpr binder_status_t STATUS_OK = 0;
constexpr binder_status_t STATUS_BAD_VALUE = -1;
constexpr binder_status_t STATUS_UNKNOWN_ERROR = -2;

// binder_exception_t values from <binder/Status.h>; the NDK re-exports them
// through the generated AIDL headers.
enum binder_exception_t : int32_t {
    EX_NONE = 0,
    EX_SECURITY = -1,
    EX_BAD_PARCELABLE = -2,
    EX_ILLEGAL_ARGUMENT = -3,
    EX_NULL_POINTER = -4,
    EX_ILLEGAL_STATE = -5,
    EX_UNSUPPORTED_OPERATION = -7,
    EX_SERVICE_SPECIFIC = -8,
};

class AIBinder;

namespace ndk {

class ScopedAStatus {
  public:
    static ScopedAStatus ok() { return ScopedAStatus(EX_NONE); }
    static ScopedAStatus fromExceptionCode(int32_t code) {
        return ScopedAStatus(code);
    }
    bool isOk() const { return code_ == EX_NONE; }
    int32_t getExceptionCode() const { return code_; }

  private:
    explicit ScopedAStatus(int32_t code) : code_(code) {}
    int32_t code_;
};

class SpAIBinder {
  public:
    SpAIBinder() = default;
    explicit SpAIBinder(AIBinder* binder) : binder_(binder) {}
    AIBinder* get() const { return binder_; }

  private:
    AIBinder* binder_ = nullptr;
};

class ICInterface {
  public:
    virtual ~ICInterface() = default;
    virtual SpAIBinder asBinder() = 0;
};

// Real BnCInterface<T> implements onTransact() and forwards to T's virtuals.
template <typename T>
class BnCInterface : public T {
  public:
    SpAIBinder asBinder() override { return SpAIBinder(nullptr); }
};

class SharedRefBase {
  public:
    virtual ~SharedRefBase() = default;

    template <typename T, typename... Args>
    static std::shared_ptr<T> make(Args&&... args) {
        return std::make_shared<T>(std::forward<Args>(args)...);
    }
};

}  // namespace ndk

binder_status_t AServiceManager_addService(AIBinder* binder, const char* instance);
void ABinderProcess_setThreadPoolMaxThreadCount(uint32_t num_threads);
void ABinderProcess_joinThreadPool();
uid_t AIBinder_getCallingUid();

#endif  // AOS_HOST_STUB_BINDER_NDK_H_
