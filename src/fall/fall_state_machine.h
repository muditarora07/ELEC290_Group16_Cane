// Fall state machine (CLAUDE.md 5.4, EDR-4). Pure logic: feed it IMU samples, button events and the
// time, and it moves between states. No hardware, so tests/test_fall_state_machine.cpp runs it on a laptop.
//
// States and the teammates' logic they come from (firmware/cane_main/):
//   INITIALIZATION          IMU not running, fall detection off
//   EVALUATION_PERIOD       Averages.cpp: learn the baseline (pitch, roll, peak |a|) for evaluation_ms
//   NORMAL_WALKING  <-> STATIONARY       Stationary_Check.cpp: |a| range over a 2 s window
//   -> MID_FALL             Fall_check.cpp: filtered |a| above the baseline peak (+ margin), or free fall
//   -> IMPACT               impact_switch.cpp: raw |a| above impact_g (also straight from walking/stationary)
//   -> STATIONARY_POST_IMPACT  cane must stay still for still_ms (CLAUDE.md "stillness for STILL_S")
//   -> EMERGENCY_TIMEOUT    15 s cancel window, cancel_presses presses anywhere in it cancel (D-7)
//   -> EMERGENCY            local alarm + Telegram until a hold press acknowledges it
// Every step backs out when its evidence goes away: no impact after MID_FALL, motion after IMPACT,
// a cancel in the window, or an acknowledge in EMERGENCY all return to NORMAL_WALKING.
#pragma once
#include <cstdint>
#include <functional>

#include "drivers/button.h"
#include "drivers/imu_mpu6050.h"

enum class SystemState {
    INITIALIZATION,
    EVALUATION_PERIOD,
    NORMAL_WALKING,
    STATIONARY,
    MID_FALL,
    IMPACT,
    STATIONARY_POST_IMPACT,
    EMERGENCY_TIMEOUT,
    EMERGENCY,
};

const char* to_string(SystemState s);

// Starting values only: Inv-2 sets the real ones. All of them can be overridden in config/cane.toml [fall].
struct FallConfig {
    int evaluation_ms = 1000;          // Cane.h EVALUATION_PERIOD_TIMEOUT
    int filter_size = 5;               // IMU.c FILTER_SIZE, moving average of the accel vector
    int stationary_window_ms = 2000;   // Stationary_check.h STATIONARY_WINDOW_MS
    float stationary_range_g = 0.05f;  // Stationary_check.h STATIONARY_RANGE_THRESHOLD
    float midfall_margin_g = 0.5f;     // filtered |a| must beat the baseline peak by this much
    float freefall_g = 0.4f;           // raw |a| below this is free fall
    int midfall_timeout_ms = 1000;     // no impact this long after MID_FALL = false trigger
    float impact_g = 2.5f;             // impact_switch.cpp IMPACT_THRESHOLD (2.5 g)
    int impact_settle_ms = 500;        // let the cane stop bouncing before judging stillness
    int still_ms = 2000;               // STILL_S
    float still_range_g = 0.05f;       // |a| range allowed while "still"
    float still_gyro_dps = 15.0f;      // gyro magnitude allowed while "still" (bias is ~4 dps)
    int prompt_window_ms = 15000;      // D-7
    int cancel_presses = 3;            // D-7
};

struct Baseline {
    bool valid = false;
    float pitch_deg = 0, roll_deg = 0;  // Averages.cpp: logged now, for tilt checks later
    float peak_g = 1.0f;                // Averages.cpp accel_magnitude: max filtered |a| while evaluating
};

class FallStateMachine {
public:
    using Listener = std::function<void(SystemState from, SystemState to, const char* why)>;

    FallStateMachine(FallConfig cfg, Listener on_change) : cfg_(cfg), on_change_(std::move(on_change)) {}

    void start(uint64_t now_ms);     // IMU is (back) up: learn a new baseline
    void imu_lost(uint64_t now_ms);  // fall detection off; an open prompt or alarm keeps going
    void on_imu(const ImuSample& s, uint64_t now_ms);
    void on_button(ButtonEvent e, uint64_t now_ms);
    void tick(uint64_t now_ms);      // timeouts that must run even without IMU data

    SystemState state() const { return state_; }
    const Baseline& baseline() const { return baseline_; }
    int presses() const { return presses_; }

private:
    void go(SystemState to, uint64_t now_ms, const char* why);
    void resume(uint64_t now_ms, const char* why);  // leave the prompt/alarm to the right state
    bool alerting() const { return state_ == SystemState::EMERGENCY_TIMEOUT || state_ == SystemState::EMERGENCY; }

    FallConfig cfg_;
    Listener on_change_;
    SystemState state_ = SystemState::INITIALIZATION;
    uint64_t entered_ms_ = 0;
    bool imu_ok_ = false;
    Baseline baseline_;

    // moving average (IMU.c ring buffer)
    static constexpr int MAX_FILTER = 32;
    Vector ring_[MAX_FILTER];
    int ring_next_ = 0, ring_count_ = 0;

    // per-state accumulators, reset on entry
    double sum_pitch_ = 0, sum_roll_ = 0;
    long eval_samples_ = 0;
    float win_min_ = 0, win_max_ = 0, win_gyro_max_ = 0;
    uint64_t win_start_ms_ = 0;
    int presses_ = 0;
};
