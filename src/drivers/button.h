// Cancel button: one large tactile button from a GPIO pin to GND with the internal pull-up (CLAUDE.md 3).
// ButtonClassifier is the logic from firmware/cane_main/pushbutton.cpp (press vs 3 s hold), fixed and
// made pure so it is unit-tested on a laptop. Counting 3 presses is the fall state machine's job (D-7:
// presses count anywhere in the 15 s window, not just in a quick burst).
#pragma once
#include <cstdint>
#include <optional>

enum class ButtonEvent {
    Press,  // released before hold_ms
    Hold,   // held for hold_ms (fires once, while still held)
};

class ButtonClassifier {
public:
    explicit ButtonClassifier(int hold_ms = 3000) : hold_ms_(hold_ms) {}

    // pressed = true on the press edge, false on release. Edges arrive already debounced.
    std::optional<ButtonEvent> on_edge(bool pressed, uint64_t now_ms) {
        if (pressed && !down_) {
            down_ = true;
            hold_fired_ = false;
            down_since_ms_ = now_ms;
        } else if (!pressed && down_) {
            down_ = false;
            if (!hold_fired_) return ButtonEvent::Press;
        }
        return std::nullopt;
    }

    // Call often (every loop) so a hold fires without waiting for the release.
    std::optional<ButtonEvent> tick(uint64_t now_ms) {
        if (down_ && !hold_fired_ && now_ms - down_since_ms_ >= static_cast<uint64_t>(hold_ms_)) {
            hold_fired_ = true;
            return ButtonEvent::Hold;
        }
        return std::nullopt;
    }

private:
    int hold_ms_;
    bool down_ = false;
    bool hold_fired_ = false;
    uint64_t down_since_ms_ = 0;
};

// Linux GPIO character device (the kernel API libgpiod wraps), so there is no extra library to install.
class Button {
public:
    explicit Button(unsigned gpio, int debounce_ms = 30) : gpio_(gpio), debounce_ms_(debounce_ms) {}
    ~Button();

    bool init();                     // request the line: input, pull-up, both edges, kernel debounce
    std::optional<bool> next_edge();  // non-blocking; true = pressed (pin pulled low)

private:
    unsigned gpio_;
    int debounce_ms_;
    int fd_ = -1;
};
