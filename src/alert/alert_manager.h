// The one owner of the buzzer (CLAUDE.md 5.5). Subsystems switch alerts on and off; a thread plays the
// highest-priority one, repeating its pattern, and switches the moment something higher comes in.
#pragma once
#include <array>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "alert/tones.h"

class BuzzerPwm;

// In priority order, highest first (CLAUDE.md 5.5).
enum class Alert { FallAlarm, FallPrompt, Fault, LowBattery, ObstacleNear, ObstacleMid, ObstacleFar, Count };

using AlertFlags = std::array<bool, static_cast<int>(Alert::Count)>;

// What to sound now. Pure, so the arbitration is unit-tested off the Pi. One-shots (ready, cancelled,
// no network) beat everything except the fall prompt and alarm, so they never hide a fall.
struct Choice {
    bool one_shot = false;
    int alert = -1;  // index into Alert, or -1 for silence
};
inline Choice choose_sound(const AlertFlags& on, bool one_shot_pending) {
    const bool fall = on[static_cast<int>(Alert::FallAlarm)] || on[static_cast<int>(Alert::FallPrompt)];
    if (one_shot_pending && !fall) return {true, -1};
    for (int i = 0; i < static_cast<int>(Alert::Count); ++i)
        if (on[i]) return {false, i};
    return {};
}

class AlertManager {
public:
    AlertManager(BuzzerPwm& buzzer, TonePitches pitches) : bz_(buzzer), p_(pitches) {}
    ~AlertManager() { stop(); }

    void start();
    void stop();
    void set(Alert a, bool on);
    // At most one obstacle zone at a time; zone is ObstacleNear/Mid/Far, or Count for none. side_hz = pitch.
    void set_obstacle(Alert zone, int side_hz);
    void play_once(TonePattern t);  // replaces any one-shot still waiting

private:
    void run();
    TonePattern pattern_for(int alert) const;

    BuzzerPwm& bz_;
    TonePitches p_;
    std::mutex m_;
    std::condition_variable cv_;
    AlertFlags on_{};
    TonePattern one_shot_;
    int obstacle_hz_ = 0;
    unsigned version_ = 0;  // bumped on every change so a playing pattern knows to give way
    bool stop_ = false;
    std::thread thread_;
};
