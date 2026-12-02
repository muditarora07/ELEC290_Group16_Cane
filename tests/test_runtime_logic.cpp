// Config parsing and buzzer arbitration: the runtime pieces that don't need the Pi.
#include <cassert>
#include <cstdio>

#include "alert/alert_manager.h"
#include "util/config.h"

int main() {
    {   // Config: sections, comments, quotes, typo detection, bad numbers fall back to the default.
        Config c;
        c.parse("top = 1\n[fall]\nimpact_g = 3.0   # tuned\n[telegram]\ntoken = \"ab#c\"\nbad line\nimpact_gg = 9\n"
                "[x]\nn = abc\n");
        assert(c.num("top", 0) == 1);
        assert(c.num("fall.impact_g", 2.5) == 3.0);
        assert(c.str("telegram.token") == "ab#c");  // # inside quotes is not a comment
        assert(c.num("fall.missing", 7) == 7);
        assert(c.num("x.n", 5) == 5);
        assert(c.errors.size() == 1);
        auto unused = c.unused_keys();
        assert(unused.size() == 1 && unused[0] == "telegram.impact_gg");
    }
    {   // Arbitration follows CLAUDE.md 5.5 priority order.
        AlertFlags on{};
        assert(choose_sound(on, false).alert == -1);
        on[static_cast<int>(Alert::ObstacleFar)] = true;
        assert(choose_sound(on, false).alert == static_cast<int>(Alert::ObstacleFar));
        on[static_cast<int>(Alert::ObstacleNear)] = true;
        assert(choose_sound(on, false).alert == static_cast<int>(Alert::ObstacleNear));
        on[static_cast<int>(Alert::LowBattery)] = true;
        on[static_cast<int>(Alert::Fault)] = true;
        assert(choose_sound(on, false).alert == static_cast<int>(Alert::Fault));
        on[static_cast<int>(Alert::FallPrompt)] = true;
        assert(choose_sound(on, false).alert == static_cast<int>(Alert::FallPrompt));
        on[static_cast<int>(Alert::FallAlarm)] = true;
        assert(choose_sound(on, false).alert == static_cast<int>(Alert::FallAlarm));
        // A one-shot never hides a fall prompt or alarm...
        assert(!choose_sound(on, true).one_shot);
        // ...but does play over a fault tone.
        on[static_cast<int>(Alert::FallAlarm)] = on[static_cast<int>(Alert::FallPrompt)] = false;
        assert(choose_sound(on, true).one_shot);
    }
    std::puts("test_runtime_logic OK");
}
