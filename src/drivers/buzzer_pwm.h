// Passive buzzer on hardware PWM0 (GPIO18), via the kernel's sysfs PWM interface.
// Needs dtoverlay=pwm,pin=18,func=2 in /boot/firmware/config.txt; the gpio group can write sysfs PWM.
// Our 3-pin module has its own transistor and sounds when I/O is LOW (active-low), so silence must hold
// the pin HIGH. A disabled PWM rests low, which leaves the module's transistor on.
#pragma once
#include <string>

class BuzzerPwm {
public:
    explicit BuzzerPwm(bool active_low = true) : active_low_(active_low) {}
    ~BuzzerPwm() { play(0); }

    bool init();          // exports pwm0 if needed; false if the PWM device is missing
    bool play(int hz);    // square wave at hz with 50% duty (loudest); hz <= 0 means silence

private:
    bool write_value(const char* file, long value);

    std::string dir_ = "/sys/class/pwm/pwmchip0/pwm0";
    bool active_low_;
    int current_hz_ = -1;
};
