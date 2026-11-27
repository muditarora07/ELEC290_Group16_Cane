#include "tones.h"

namespace tones {

TonePattern ready(const TonePitches& p) {
    return {{p.left, 120}, {0, 40}, {p.centre, 120}, {0, 40}, {p.right, 200}, {0, 480}};
}

TonePattern fall_alarm(const TonePitches& p) { return {{p.left, 250}, {p.right, 250}}; }

TonePattern fall_prompt(const TonePitches& p) { return {{p.left, 60}, {p.centre, 60}, {0, 880}}; }

TonePattern fault(const TonePitches& p) {
    return {{p.fault, 150}, {0, 150}, {p.fault, 150}, {0, 150}, {p.fault, 150}, {0, 1250}};
}

TonePattern low_battery(const TonePitches& p) { return {{p.centre, 400}, {p.left, 400}, {0, 1200}}; }

TonePattern obstacle_near(int side_hz) { return {{side_hz, 1000}}; }

TonePattern obstacle_mid(int side_hz) { return {{side_hz, 100}, {0, 100}}; }

TonePattern obstacle_far(int side_hz) { return {{side_hz, 100}, {0, 400}}; }

TonePattern no_network(const TonePitches& p) { return {{p.centre, 80}, {0, 920}}; }

TonePattern cancelled(const TonePitches& p) {
    return {{p.centre, 110}, {0, 90}, {p.centre, 110}, {0, 90}, {p.centre, 110}, {0, 300}};
}

int cycle_ms(const TonePattern& t) {
    int total = 0;
    for (const auto& s : t) total += s.ms;
    return total;
}

}  // namespace tones
