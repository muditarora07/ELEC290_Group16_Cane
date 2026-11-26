// Passive buzzer on hardware PWM0 (GPIO18), via the kernel's sysfs PWM interface.
// Needs dtoverlay=pwm,pin=18,func=2 in /boot/firmware/config.txt and root (or a udev rule) to write sysfs.
#pragma once
#include <string>

class BuzzerPwm {
public:
    ~BuzzerPwm() { play(0); }

    bool init();          // exports pwm0 if needed; false if the PWM device is missing
    bool play(int hz);    // square wave at hz with 50% duty (loudest); hz <= 0 means silence

private:
    bool write_value(const char* file, long value);

    std::string dir_ = "/sys/class/pwm/pwmchip0/pwm0";
    int current_hz_ = -1;
};
