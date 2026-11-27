#include "fall_state_machine.h"

#include <algorithm>
#include <cmath>

namespace {
float mag(const Vector& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
constexpr float RAD_TO_DEG = 57.29578f;
}  // namespace

const char* to_string(SystemState s) {
    switch (s) {
        case SystemState::INITIALIZATION: return "INITIALIZATION";
        case SystemState::EVALUATION_PERIOD: return "EVALUATION_PERIOD";
        case SystemState::NORMAL_WALKING: return "NORMAL_WALKING";
        case SystemState::STATIONARY: return "STATIONARY";
        case SystemState::MID_FALL: return "MID_FALL";
        case SystemState::IMPACT: return "IMPACT";
        case SystemState::STATIONARY_POST_IMPACT: return "STATIONARY_POST_IMPACT";
        case SystemState::EMERGENCY_TIMEOUT: return "EMERGENCY_TIMEOUT";
        case SystemState::EMERGENCY: return "EMERGENCY";
    }
    return "?";
}

void FallStateMachine::go(SystemState to, uint64_t now_ms, const char* why) {
    const SystemState from = state_;
    state_ = to;
    entered_ms_ = now_ms;
    // Fresh accumulators for the state we just entered.
    win_start_ms_ = now_ms;
    win_min_ = 1e9f;
    win_max_ = -1e9f;
    win_gyro_max_ = 0;
    if (to == SystemState::EVALUATION_PERIOD) {
        sum_pitch_ = sum_roll_ = 0;
        eval_samples_ = 0;
        baseline_ = Baseline{};
        baseline_.peak_g = 0;
    }
    if (to == SystemState::EMERGENCY_TIMEOUT) presses_ = 0;
    if (on_change_ && from != to) on_change_(from, to, why);
}

void FallStateMachine::resume(uint64_t now_ms, const char* why) {
    if (!imu_ok_) go(SystemState::INITIALIZATION, now_ms, why);
    else if (!baseline_.valid) go(SystemState::EVALUATION_PERIOD, now_ms, why);
    else go(SystemState::NORMAL_WALKING, now_ms, why);
}

void FallStateMachine::start(uint64_t now_ms) {
    imu_ok_ = true;
    ring_next_ = ring_count_ = 0;
    if (alerting()) baseline_.valid = false;  // finish the prompt/alarm first, then re-learn the baseline
    else go(SystemState::EVALUATION_PERIOD, now_ms, "imu started");
}

void FallStateMachine::imu_lost(uint64_t now_ms) {
    imu_ok_ = false;
    if (!alerting()) go(SystemState::INITIALIZATION, now_ms, "imu lost, fall detection off");
}

void FallStateMachine::on_imu(const ImuSample& s, uint64_t now_ms) {
    if (!imu_ok_) return;

    // Moving average of the accel vector, as in IMU.c. Raw |a| is kept for the impact spike,
    // which the filter would smooth away (impact_switch.cpp uses raw for the same reason).
    const int n = std::clamp(cfg_.filter_size, 1, MAX_FILTER);
    ring_[ring_next_] = s.accel_g;
    ring_next_ = (ring_next_ + 1) % n;
    ring_count_ = std::min(ring_count_ + 1, n);
    Vector f;
    for (int i = 0; i < ring_count_; ++i) {
        f.x += ring_[i].x;
        f.y += ring_[i].y;
        f.z += ring_[i].z;
    }
    f.x /= ring_count_;
    f.y /= ring_count_;
    f.z /= ring_count_;

    const float raw = mag(s.accel_g);
    const float filt = mag(f);
    const float gyro = mag(s.gyro_dps);
    const uint64_t in_state = now_ms - entered_ms_;

    switch (state_) {
        case SystemState::INITIALIZATION:
        case SystemState::EMERGENCY_TIMEOUT:
        case SystemState::EMERGENCY:
            return;  // driven by the button and the clock, not by motion

        case SystemState::EVALUATION_PERIOD:
            sum_pitch_ += std::atan2(-f.x, std::sqrt(f.y * f.y + f.z * f.z)) * RAD_TO_DEG;
            sum_roll_ += std::atan2(f.y, f.z) * RAD_TO_DEG;
            ++eval_samples_;
            baseline_.peak_g = std::max(baseline_.peak_g, filt);
            if (in_state >= static_cast<uint64_t>(cfg_.evaluation_ms) && eval_samples_ > 0) {
                baseline_.pitch_deg = static_cast<float>(sum_pitch_ / eval_samples_);
                baseline_.roll_deg = static_cast<float>(sum_roll_ / eval_samples_);
                baseline_.valid = true;
                go(SystemState::NORMAL_WALKING, now_ms, "baseline ready");
            }
            return;

        case SystemState::NORMAL_WALKING:
        case SystemState::STATIONARY:
            if (raw > cfg_.impact_g) {
                go(SystemState::IMPACT, now_ms, "impact");
                return;
            }
            if (raw < cfg_.freefall_g) {
                go(SystemState::MID_FALL, now_ms, "free fall");
                return;
            }
            if (filt > baseline_.peak_g + cfg_.midfall_margin_g) {
                go(SystemState::MID_FALL, now_ms, "accel above baseline");
                return;
            }
            // Stationary_Check.cpp: compare the |a| range over each window.
            win_min_ = std::min(win_min_, filt);
            win_max_ = std::max(win_max_, filt);
            if (now_ms - win_start_ms_ >= static_cast<uint64_t>(cfg_.stationary_window_ms)) {
                const float range = win_max_ - win_min_;
                if (state_ == SystemState::NORMAL_WALKING && range < cfg_.stationary_range_g) {
                    go(SystemState::STATIONARY, now_ms, "still for a window");
                } else if (state_ == SystemState::STATIONARY && range >= cfg_.stationary_range_g) {
                    go(SystemState::NORMAL_WALKING, now_ms, "moving again");
                } else {
                    win_start_ms_ = now_ms;
                    win_min_ = 1e9f;
                    win_max_ = -1e9f;
                }
            }
            return;

        case SystemState::MID_FALL:
            if (raw > cfg_.impact_g) go(SystemState::IMPACT, now_ms, "impact");
            else if (in_state >= static_cast<uint64_t>(cfg_.midfall_timeout_ms))
                go(SystemState::NORMAL_WALKING, now_ms, "no impact, false trigger");
            return;

        case SystemState::IMPACT:
            if (raw > cfg_.impact_g) entered_ms_ = now_ms;  // still bouncing: restart the settle time
            else if (in_state >= static_cast<uint64_t>(cfg_.impact_settle_ms))
                go(SystemState::STATIONARY_POST_IMPACT, now_ms, "settled");
            return;

        case SystemState::STATIONARY_POST_IMPACT:
            win_min_ = std::min(win_min_, filt);
            win_max_ = std::max(win_max_, filt);
            win_gyro_max_ = std::max(win_gyro_max_, gyro);
            if (win_max_ - win_min_ > cfg_.still_range_g || win_gyro_max_ > cfg_.still_gyro_dps)
                go(SystemState::NORMAL_WALKING, now_ms, "motion resumed, false trigger");
            else if (in_state >= static_cast<uint64_t>(cfg_.still_ms))
                go(SystemState::EMERGENCY_TIMEOUT, now_ms, "still after impact");
            return;
    }
}

void FallStateMachine::on_button(ButtonEvent e, uint64_t now_ms) {
    if (state_ == SystemState::EMERGENCY_TIMEOUT) {
        // D-7: presses count anywhere in the window; a hold is a press too.
        if (++presses_ >= cfg_.cancel_presses) resume(now_ms, "cancelled by user");
    } else if (state_ == SystemState::EMERGENCY && e == ButtonEvent::Hold) {
        resume(now_ms, "alarm acknowledged");
    }
}

void FallStateMachine::tick(uint64_t now_ms) {
    if (state_ == SystemState::EMERGENCY_TIMEOUT &&
        now_ms - entered_ms_ >= static_cast<uint64_t>(cfg_.prompt_window_ms))
        go(SystemState::EMERGENCY, now_ms, "cancel window expired");
}
