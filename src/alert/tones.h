// Tone vocabulary from CLAUDE.md 5.5. Each pattern is ONE cycle; the alert manager repeats it.
// Pure data, no hardware, so it is unit-tested on a laptop.
#pragma once
#include <vector>

struct ToneStep {
    int hz;  // 0 = silence
    int ms;
};
using TonePattern = std::vector<ToneStep>;

// shortcut: starting values from the Nov 25 bench test (buzzer module loudest near 4.5 kHz);
// move to config/cane.toml once the config reader exists, then tune in Inv-5.
struct TonePitches {
    int left = 1500;
    int centre = 4500;
    int right = 5500;
    int fault = 1000;  // "3 low beeps"
};

namespace tones {
TonePattern ready(const TonePitches& p);          // rising tune when boot checks pass
TonePattern fall_alarm(const TonePitches& p);     // priority 1: alternating two-tone siren
TonePattern fall_prompt(const TonePitches& p);    // priority 2: slow repeating chirp
TonePattern fault(const TonePitches& p);          // priority 3: 3 low beeps
TonePattern low_battery(const TonePitches& p);    // priority 4: two falling tones
TonePattern obstacle_near(int side_hz);           // priority 5: continuous
TonePattern obstacle_mid(int side_hz);            // priority 6: 5 beeps/s
TonePattern obstacle_far(int side_hz);            // priority 7: 2 beeps/s
TonePattern no_network(const TonePitches& p);     // one short tone per failed check
TonePattern cancelled(const TonePitches& p);      // B,B,B: fall alert cancelled or acknowledged (feature/pi-buzzer TripleAck)

int cycle_ms(const TonePattern& t);
}  // namespace tones
