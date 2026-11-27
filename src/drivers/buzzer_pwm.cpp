#include "buzzer_pwm.h"

#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <thread>

bool BuzzerPwm::write_value(const char* file, long value) {
    std::string path = dir_ + "/" + file;
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    bool ok = std::fprintf(f, "%ld", value) > 0;
    return std::fclose(f) == 0 && ok;  // sysfs reports bad values when the write is flushed, i.e. at fclose
}

bool BuzzerPwm::init() {
    if (access(dir_.c_str(), F_OK) != 0) {
        FILE* f = std::fopen("/sys/class/pwm/pwmchip0/export", "w");
        if (!f) {
            std::perror("buzzer: /sys/class/pwm/pwmchip0/export (PWM overlay missing, or not run as root?)");
            return false;
        }
        std::fprintf(f, "0");
        std::fclose(f);
        // The pwm0 folder appears a moment after export.
        for (int i = 0; i < 50 && access((dir_ + "/enable").c_str(), W_OK) != 0; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    current_hz_ = -1;
    return play(0);
}

bool BuzzerPwm::play(int hz) {
    if (hz == current_hz_) return true;
    if (hz <= 0 && !active_low_) {
        current_hz_ = 0;
        return write_value("enable", 0);
    }
    // Silence on an active-low module: 100% duty holds the pin high. Otherwise a 50% square wave.
    const long period_ns = hz > 0 ? 1000000000L / hz : 1000000L;
    const long duty_ns = hz > 0 ? period_ns / 2 : period_ns;
    // Duty must never exceed the period, so zero it before changing the period.
    bool ok = write_value("enable", 0) && write_value("duty_cycle", 0) && write_value("period", period_ns) &&
              write_value("duty_cycle", duty_ns) && write_value("enable", 1);
    current_hz_ = ok ? (hz > 0 ? hz : 0) : -1;
    return ok;
}
