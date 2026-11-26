// Checks the tone patterns match the rates and priorities CLAUDE.md 5.5 promises.
#include <cassert>
#include <cstdio>

#include "alert/tones.h"

int main() {
    TonePitches p;
    // Beep rates: Far 2/s, Mid 5/s, each pattern is one beep cycle.
    assert(tones::cycle_ms(tones::obstacle_far(p.left)) == 500);
    assert(tones::cycle_ms(tones::obstacle_mid(p.left)) == 200);
    // Near is one continuous tone, no silence.
    for (const auto& s : tones::obstacle_near(p.right)) assert(s.hz == p.right);
    // Side pitch is carried through.
    assert(tones::obstacle_far(p.centre).front().hz == p.centre);
    // Fault is exactly 3 beeps at the fault pitch.
    int beeps = 0;
    for (const auto& s : tones::fault(p)) beeps += s.hz == p.fault;
    assert(beeps == 3);
    // Side pitches must be distinct or RTM-7 (identify the side) cannot pass.
    assert(p.left != p.centre && p.centre != p.right && p.left != p.right);
    std::puts("test_tones OK");
}
