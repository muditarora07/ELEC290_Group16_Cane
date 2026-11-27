// One log line per event, "[seconds since boot] TAG key=value", to stdout (journald under systemd).
// Monotonic timestamps so test runs (T-05, T-11, T-12) can measure deltas from the log alone.
#pragma once
#include <cstdint>

uint64_t mono_ms();  // ms since the program started, steady clock

#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
void log_line(const char* fmt, ...);
