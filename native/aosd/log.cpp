// AOS aosd — logging facade implementation.
#include "log.h"

#include <atomic>
#include <cstring>

namespace aos {
namespace log {
namespace {

std::atomic<int> g_min_level{static_cast<int>(Level::kInfo)};

}  // namespace

void SetMinLevel(Level level) {
    g_min_level.store(static_cast<int>(level), std::memory_order_relaxed);
}

Level MinLevel() {
    return static_cast<Level>(g_min_level.load(std::memory_order_relaxed));
}

void Write(Level level, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;

#if defined(AOS_LOG_STDERR)
    static const char kTag[] = {'d', 'i', 'w', 'e'};
    const std::size_t idx = static_cast<std::size_t>(level);
    std::fprintf(stderr, "[aosd/%c] %s\n", kTag[idx < 4 ? idx : 1], buf);
    std::fflush(stderr);
#else
    static const int kPrio[] = {ANDROID_LOG_DEBUG, ANDROID_LOG_INFO,
                                ANDROID_LOG_WARN, ANDROID_LOG_ERROR};
    const std::size_t idx = static_cast<std::size_t>(level);
    __android_log_write(kPrio[idx < 4 ? idx : 1], "aosd", buf);
#endif
}

}  // namespace log
}  // namespace aos
