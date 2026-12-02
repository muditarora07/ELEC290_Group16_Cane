#include "alert_manager.h"

#include <chrono>

#include "drivers/buzzer_pwm.h"

void AlertManager::start() {
    std::lock_guard<std::mutex> lock(m_);
    if (thread_.joinable()) return;
    stop_ = false;
    thread_ = std::thread(&AlertManager::run, this);
}

void AlertManager::stop() {
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    bz_.play(0);
}

void AlertManager::set(Alert a, bool on) {
    {
        std::lock_guard<std::mutex> lock(m_);
        bool& slot = on_[static_cast<int>(a)];
        if (slot == on) return;
        slot = on;
        ++version_;
    }
    cv_.notify_all();
}

void AlertManager::set_obstacle(Alert zone, int side_hz) {
    {
        std::lock_guard<std::mutex> lock(m_);
        bool changed = obstacle_hz_ != side_hz;
        for (Alert a : {Alert::ObstacleNear, Alert::ObstacleMid, Alert::ObstacleFar}) {
            bool& slot = on_[static_cast<int>(a)];
            changed |= slot != (a == zone);
            slot = a == zone;
        }
        if (!changed) return;
        obstacle_hz_ = side_hz;
        ++version_;
    }
    cv_.notify_all();
}

void AlertManager::play_once(TonePattern t) {
    {
        std::lock_guard<std::mutex> lock(m_);
        one_shot_ = std::move(t);
        ++version_;
    }
    cv_.notify_all();
}

TonePattern AlertManager::pattern_for(int alert) const {
    switch (static_cast<Alert>(alert)) {
        case Alert::FallAlarm: return tones::fall_alarm(p_);
        case Alert::FallPrompt: return tones::fall_prompt(p_);
        case Alert::Fault: return tones::fault(p_);
        case Alert::LowBattery: return tones::low_battery(p_);
        case Alert::ObstacleNear: return tones::obstacle_near(obstacle_hz_);
        case Alert::ObstacleMid: return tones::obstacle_mid(obstacle_hz_);
        case Alert::ObstacleFar: return tones::obstacle_far(obstacle_hz_);
        case Alert::Count: break;
    }
    return {};
}

void AlertManager::run() {
    using Clock = std::chrono::steady_clock;
    std::unique_lock<std::mutex> lock(m_);
    while (!stop_) {
        const Choice c = choose_sound(on_, !one_shot_.empty());
        if (!c.one_shot && c.alert < 0) {
            bz_.play(0);
            const unsigned v = version_;
            cv_.wait(lock, [&] { return stop_ || version_ != v; });
            continue;
        }
        TonePattern pattern;
        if (c.one_shot) pattern.swap(one_shot_);
        else pattern = pattern_for(c.alert);

        const unsigned v = version_;
        // A one-shot plays to the end unless the fall prompt or alarm starts; a repeating alert gives
        // way to any change, so a new higher-priority alert starts within one step (no waiting for a cycle).
        auto interrupted = [&] {
            if (stop_) return true;
            if (c.one_shot) return on_[static_cast<int>(Alert::FallAlarm)] || on_[static_cast<int>(Alert::FallPrompt)];
            return version_ != v;
        };
        auto deadline = Clock::now();
        for (const ToneStep& step : pattern) {
            bz_.play(step.hz);
            deadline += std::chrono::milliseconds(step.ms);
            if (cv_.wait_until(lock, deadline, interrupted)) break;
        }
    }
    bz_.play(0);
}
