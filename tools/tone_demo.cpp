// Plays every buzzer pattern from CLAUDE.md 5.5, for listening tests and Inv-5 blindfold trials.
//   sudo ./build/tone_demo                      all patterns, in priority order
//   sudo ./build/tone_demo far mid near         only the named ones
//   sudo ./build/tone_demo --centre 4000 sides  try other pitches without rebuilding
// Names: ready alarm prompt fault battery sides far mid near network
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "alert/tones.h"
#include "drivers/buzzer_pwm.h"

namespace {

volatile std::sig_atomic_t stop = 0;

// Repeats one pattern cycle for `seconds`, with drift-free timing.
void play_for(BuzzerPwm& bz, const TonePattern& pattern, double seconds) {
    using Clock = std::chrono::steady_clock;
    const auto end = Clock::now() + std::chrono::milliseconds(static_cast<int>(seconds * 1000));
    auto next = Clock::now();
    while (!stop && Clock::now() < end) {
        for (const auto& step : pattern) {
            if (stop) break;
            bz.play(step.hz);
            next += std::chrono::milliseconds(step.ms);
            std::this_thread::sleep_until(next);
        }
    }
    bz.play(0);
    std::this_thread::sleep_for(std::chrono::milliseconds(700));  // gap so patterns don't blur together
}

}  // namespace

int main(int argc, char** argv) {
    TonePitches p;
    std::vector<std::string> names;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--left" || a == "--centre" || a == "--right") && i + 1 < argc) {
            int hz = std::atoi(argv[++i]);
            (a == "--left" ? p.left : a == "--centre" ? p.centre : p.right) = hz;
        } else {
            names.push_back(a);
        }
    }
    if (names.empty()) names = {"ready", "sides", "far", "mid", "near", "fault", "battery", "network", "prompt", "alarm"};

    std::signal(SIGINT, [](int) { stop = 1; });  // Ctrl+C must not leave the buzzer stuck on
    BuzzerPwm bz;
    if (!bz.init()) return 1;
    std::printf("Pitches: LEFT %d Hz, CENTRE %d Hz, RIGHT %d Hz\n", p.left, p.centre, p.right);

    const struct { const char* label; int hz; } sides[] = {{"LEFT", p.left}, {"CENTRE", p.centre}, {"RIGHT", p.right}};
    for (const auto& n : names) {
        if (stop) break;
        if (n == "ready") { std::puts("Ready (boot checks passed)"); play_for(bz, tones::ready(p), 1.0); }
        else if (n == "sides") {
            for (const auto& s : sides) { std::printf("Side: %s\n", s.label); play_for(bz, tones::obstacle_near(s.hz), 0.6); }
        }
        else if (n == "far" || n == "mid" || n == "near") {
            for (const auto& s : sides) {
                std::printf("Obstacle %s (%s), %s\n", n == "far" ? "FAR 1.5-2 m" : n == "mid" ? "MID 0.75-1.5 m" : "NEAR < 0.75 m",
                            n == "far" ? "2 beeps/s" : n == "mid" ? "5 beeps/s" : "continuous", s.label);
                TonePattern t = n == "far" ? tones::obstacle_far(s.hz) : n == "mid" ? tones::obstacle_mid(s.hz) : tones::obstacle_near(s.hz);
                play_for(bz, t, 2.0);
            }
        }
        else if (n == "fault") { std::puts("Fault (3 low beeps)"); play_for(bz, tones::fault(p), 4.0); }
        else if (n == "battery") { std::puts("Low battery"); play_for(bz, tones::low_battery(p), 4.0); }
        else if (n == "network") { std::puts("No network (one short tone per failed check)"); play_for(bz, tones::no_network(p), 3.0); }
        else if (n == "prompt") { std::puts("Fall PROMPT (cancel window open)"); play_for(bz, tones::fall_prompt(p), 4.0); }
        else if (n == "alarm") { std::puts("Fall ALARM (siren)"); play_for(bz, tones::fall_alarm(p), 3.0); }
        else std::fprintf(stderr, "Unknown pattern '%s' (names: ready sides far mid near fault battery network prompt alarm)\n", n.c_str());
    }
    bz.play(0);
    return 0;
}
