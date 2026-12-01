/*
 * AOS aosd — minimal logging facade.
 *
 * On device this uses liblog (android/log.h); on the host it degrades to
 * stderr so that the daemon can be syntax-checked and unit-tested without
 * an Android tree (see Makefile). No third-party dependency.
 */
#ifndef AOS_AOSD_LOG_H_
#define AOS_AOSD_LOG_H_

#include <cstdarg>
#include <cstdio>

#if defined(AOS_HOST_BUILD)
#define AOS_LOG_STDERR 1
#else
#include <android/log.h>
#endif

namespace aos {
namespace log {

enum class Level { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };

// Global threshold, set once from main() (default: info).
void SetMinLevel(Level level);
Level MinLevel();

inline Level ParseLevel(const char* s) {
    if (s == nullptr) return Level::kInfo;
    switch (s[0]) {
        case 'd': return Level::kDebug;
        case 'i': return Level::kInfo;
        case 'w': return Level::kWarn;
        case 'e': return Level::kError;
        default: return Level::kInfo;
    }
}

// Not called directly; use the AOS_LOG* macros.
void Write(Level level, const char* fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

}  // namespace log
}  // namespace aos

#define AOS_LOGD(...)                                                     \
    do {                                                                  \
        if (::aos::log::MinLevel() <= ::aos::log::Level::kDebug) {         \
            ::aos::log::Write(::aos::log::Level::kDebug, __VA_ARGS__);     \
        }                                                                 \
    } while (0)
#define AOS_LOGI(...)                                                     \
    do {                                                                  \
        if (::aos::log::MinLevel() <= ::aos::log::Level::kInfo) {          \
            ::aos::log::Write(::aos::log::Level::kInfo, __VA_ARGS__);      \
        }                                                                 \
    } while (0)
#define AOS_LOGW(...)                                                     \
    do {                                                                  \
        if (::aos::log::MinLevel() <= ::aos::log::Level::kWarn) {          \
            ::aos::log::Write(::aos::log::Level::kWarn, __VA_ARGS__);      \
        }                                                                 \
    } while (0)
#define AOS_LOGE(...)                                                     \
    do {                                                                  \
        ::aos::log::Write(::aos::log::Level::kError, __VA_ARGS__);         \
    } while (0)

#endif  // AOS_AOSD_LOG_H_
