// Runs the fall state machine on synthetic IMU streams (100 Hz) and checks every forward and backward
// transition. No hardware needed.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

#include "fall/fall_state_machine.h"

using S = SystemState;

namespace {

struct Rig {
    FallConfig cfg;
    std::vector<S> seen;
    FallStateMachine fsm{cfg, [this](S, S to, const char*) { seen.push_back(to); }};
    uint64_t t = 0;

    // Feeds `ms` of samples from f(i) at 100 Hz and ticks the clock.
    template <class F>
    void feed(int ms, F f) {
        for (int i = 0; i < ms / 10; ++i) {
            t += 10;
            fsm.on_imu(f(i), t);
            fsm.tick(t);
        }
    }
    void still(int ms) { feed(ms, [](int) { return sample(0, 0, 1.0f); }); }
    void walk(int ms) {  // |a| swings 0.75..1.25 g, gyro busy
        feed(ms, [](int i) { return sample(0, 0, 1.0f + 0.25f * std::sin(i * 0.6f), 40); });
    }
    void spike(float g) { feed(10, [g](int) { return sample(0, 0, g); }); }
    void idle(int ms) {  // time passes with no IMU data (IMU lost)
        for (int i = 0; i < ms / 10; ++i) fsm.tick(t += 10);
    }
    void press(int n) {
        for (int i = 0; i < n; ++i) fsm.on_button(ButtonEvent::Press, t);
    }
    static ImuSample sample(float x, float y, float z, float gyro = 0) {
        ImuSample s;
        s.accel_g = {x, y, z};
        s.gyro_dps = {gyro, 0, 0};
        return s;
    }
};

// Boot, evaluate, land in NORMAL_WALKING.
void boot(Rig& r) {
    r.fsm.start(r.t);
    assert(r.fsm.state() == S::EVALUATION_PERIOD);
    r.walk(1100);
    assert(r.fsm.state() == S::NORMAL_WALKING);
}

// A real fall: free fall, impact, lies still, nobody cancels.
void fall_to_prompt(Rig& r) {
    r.feed(100, [](int) { return Rig::sample(0, 0, 0.2f); });
    assert(r.fsm.state() == S::MID_FALL);
    r.spike(4.0f);
    assert(r.fsm.state() == S::IMPACT);
    r.still(600);
    assert(r.fsm.state() == S::STATIONARY_POST_IMPACT);
    r.still(2100);
    assert(r.fsm.state() == S::EMERGENCY_TIMEOUT);
}

}  // namespace

int main() {
    {   // Evaluation period learns the baseline.
        Rig r;
        r.fsm.start(r.t);
        r.still(1100);
        assert(r.fsm.state() == S::NORMAL_WALKING);
        assert(r.fsm.baseline().valid);
        assert(std::fabs(r.fsm.baseline().peak_g - 1.0f) < 0.01f);
        assert(std::fabs(r.fsm.baseline().pitch_deg) < 1 && std::fabs(r.fsm.baseline().roll_deg) < 1);
    }
    {   // Walking <-> stationary, both ways.
        Rig r;
        boot(r);
        r.walk(3000);
        assert(r.fsm.state() == S::NORMAL_WALKING);
        r.still(4100);
        assert(r.fsm.state() == S::STATIONARY);
        r.walk(2100);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // Full fall, window expires -> EMERGENCY, hold acknowledges -> back to walking.
        Rig r;
        boot(r);
        fall_to_prompt(r);
        r.press(2);  // not enough
        r.idle(14000);
        assert(r.fsm.state() == S::EMERGENCY_TIMEOUT);
        r.idle(1100);
        assert(r.fsm.state() == S::EMERGENCY);
        r.press(5);  // short presses don't stop the alarm
        assert(r.fsm.state() == S::EMERGENCY);
        r.fsm.on_button(ButtonEvent::Hold, r.t);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // 3 presses spread across the window cancel it.
        Rig r;
        boot(r);
        fall_to_prompt(r);
        r.press(1);
        r.idle(6000);
        r.press(1);
        r.idle(6000);
        r.press(1);
        assert(r.fsm.state() == S::NORMAL_WALKING);
        // and it can detect the next fall
        fall_to_prompt(r);
    }
    {   // Impact straight from walking (no free fall first), then the user walks on: false trigger.
        Rig r;
        boot(r);
        r.spike(3.0f);
        assert(r.fsm.state() == S::IMPACT);
        r.still(600);
        assert(r.fsm.state() == S::STATIONARY_POST_IMPACT);
        r.walk(200);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // Impact from STATIONARY works too (user collapses while standing).
        Rig r;
        boot(r);
        r.still(4100);
        assert(r.fsm.state() == S::STATIONARY);
        r.spike(3.0f);
        assert(r.fsm.state() == S::IMPACT);
    }
    {   // Bouncing keeps it in IMPACT until it settles.
        Rig r;
        boot(r);
        r.spike(3.0f);
        r.still(300);
        r.spike(3.0f);
        r.still(300);
        assert(r.fsm.state() == S::IMPACT);
        r.still(300);
        assert(r.fsm.state() == S::STATIONARY_POST_IMPACT);
    }
    {   // MID_FALL with no impact times out back to walking.
        Rig r;
        boot(r);
        r.feed(50, [](int) { return Rig::sample(0, 0, 0.2f); });
        assert(r.fsm.state() == S::MID_FALL);
        r.walk(1100);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // A hard swing above the baseline peak enters MID_FALL (Fall_check.cpp).
        Rig r;
        boot(r);
        r.feed(100, [](int) { return Rig::sample(0, 0, 2.0f); });
        assert(r.fsm.state() == S::MID_FALL);
    }
    {   // IMU lost while walking: fall detection off. Back again: re-learn the baseline.
        Rig r;
        boot(r);
        r.fsm.imu_lost(r.t);
        assert(r.fsm.state() == S::INITIALIZATION);
        r.spike(5.0f);  // ignored
        assert(r.fsm.state() == S::INITIALIZATION);
        r.fsm.start(r.t);
        assert(r.fsm.state() == S::EVALUATION_PERIOD);
        r.still(1100);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // IMU lost during the prompt: the window still runs out and the alarm still sounds.
        Rig r;
        boot(r);
        fall_to_prompt(r);
        r.fsm.imu_lost(r.t);
        assert(r.fsm.state() == S::EMERGENCY_TIMEOUT);
        r.idle(15100);
        assert(r.fsm.state() == S::EMERGENCY);
        r.fsm.on_button(ButtonEvent::Hold, r.t);
        assert(r.fsm.state() == S::INITIALIZATION);  // no IMU, so fall detection stays off
        r.fsm.start(r.t);
        assert(r.fsm.state() == S::EVALUATION_PERIOD);
    }
    {   // IMU comes back during the alarm: after the acknowledge it re-learns the baseline.
        Rig r;
        boot(r);
        fall_to_prompt(r);
        r.fsm.imu_lost(r.t);
        r.fsm.start(r.t);
        assert(r.fsm.state() == S::EMERGENCY_TIMEOUT);
        r.press(3);
        assert(r.fsm.state() == S::EVALUATION_PERIOD);
    }
    {   // Buttons do nothing outside the prompt and the alarm.
        Rig r;
        boot(r);
        r.press(3);
        r.fsm.on_button(ButtonEvent::Hold, r.t);
        assert(r.fsm.state() == S::NORMAL_WALKING);
    }
    {   // Button classifier: short press, and a hold that fires once with no extra press on release.
        ButtonClassifier b(3000);
        assert(!b.on_edge(true, 0));
        assert(!b.tick(100));
        assert(b.on_edge(false, 150) == ButtonEvent::Press);
        assert(!b.on_edge(true, 1000));
        assert(!b.tick(3999));
        assert(b.tick(4000) == ButtonEvent::Hold);
        assert(!b.tick(5000));
        assert(!b.on_edge(false, 5100));
        assert(!b.on_edge(false, 5200));  // stray release ignored
    }
    std::puts("test_fall_state_machine OK");
}
