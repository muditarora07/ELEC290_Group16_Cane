#include "log.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>

uint64_t mono_ms() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}

void log_line(const char* fmt, ...) {
    static std::mutex m;  // several threads log; keep lines whole
    std::lock_guard<std::mutex> lock(m);
    const uint64_t t = mono_ms();
    std::printf("[%6llu.%03llu] ", (unsigned long long)(t / 1000), (unsigned long long)(t % 1000));
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::putchar('\n');
    std::fflush(stdout);
}
