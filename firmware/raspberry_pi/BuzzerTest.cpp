#include "Buzzer.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

// On a Mac, MOCK_BUZZER prints ON/OFF instead of using Raspberry Pi GPIO.
#ifdef MOCK_BUZZER
bool Buzzer_init() { return true; }
void Buzzer_on() { std::cout << "[TEST] BUZZER ON\n"; }
void Buzzer_off() { std::cout << "[TEST] BUZZER OFF\n"; }
void Buzzer_cleanup() {}
#endif

enum class Mode { Silent, Startup, Shutdown, TripleAck, Alarm, Intersection };
using Clock = std::chrono::steady_clock;

int main() {
    if (!Buzzer_init()) {
        std::cerr << "Could not initialize buzzer GPIO.\n";
        return 1;
    }

    std::atomic<Mode> mode{Mode::Startup}; // Play power-on pattern on launch.
    std::atomic<int> closeness{20};       // Simulated camera value: 0 (far) to 100 (near).
    std::atomic<bool> running{true};

    std::thread soundThread([&] {
        Mode previous = Mode::Silent;
        auto start = Clock::now();
        bool buzzerIsOn = false;

        while (running.load()) {
            Mode current = mode.load();
            if (current != previous) {
                start = Clock::now();
                previous = current;
            }

            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                Clock::now() - start).count();
            bool sound = false;

            switch (current) {
                case Mode::Startup:
                case Mode::Shutdown:
                    // B, B, pause, B: 110ms beeps, with a longer gap before beep 3.
                    sound = (elapsed < 110) ||
                            (elapsed >= 200 && elapsed < 310) ||
                            (elapsed >= 570 && elapsed < 710);
                    if (elapsed >= 720) {
                        Mode expected = current;
                        if (mode.compare_exchange_strong(expected, Mode::Silent) &&
                            current == Mode::Shutdown) {
                            running = false;
                        }
                    }
                    break;

                case Mode::TripleAck:
                    // B, B, B after emergency cancellation.
                    sound = (elapsed < 110) ||
                            (elapsed >= 200 && elapsed < 310) ||
                            (elapsed >= 400 && elapsed < 510);
                    if (elapsed >= 520) {
                        Mode expected = Mode::TripleAck;
                        mode.compare_exchange_strong(expected, Mode::Silent);
                    }
                    break;

                case Mode::Alarm:
                    // Continuous, rapid repeating alarm until 'triple'.
                    sound = (elapsed % 220) < 110;
                    break;

                case Mode::Intersection: {
                    // Higher closeness => shorter time between beeps, not higher pitch.
                    int intervalMs = 1400 - (closeness.load() * 11);
                    sound = (elapsed % intervalMs) < 120;
                    break;
                }

                case Mode::Silent:
                    break;
            }

            // Write GPIO only when its state actually changes.
            if (sound != buzzerIsOn) {
                if (sound) Buzzer_on();
                else Buzzer_off();
                buzzerIsOn = sound;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        Buzzer_off();
    });

    std::cout << "Power-on: beep, beep, pause, beep\n"
              << "Commands:\n"
              << "  on        = startup pattern\n"
              << "  fall      = start emergency alarm\n"
              << "  triple    = cancel alarm and beep 3 times\n"
              << "  near 20   = intersection far away (slow)\n"
              << "  near 60   = intersection closer\n"
              << "  near 100  = intersection very close (fast)\n"
              << "  clear     = stop intersection warning\n"
              << "  off       = shutdown pattern and exit\n";

    std::string input;
    while (running.load() && std::getline(std::cin, input)) {
        if (input == "off") {
            mode = Mode::Shutdown;
            break;  // Wait for shutdown sound to finish before exiting.
        } else if (input == "fall") {
            mode = Mode::Alarm;
            std::cout << "EMERGENCY ALARM: type 'triple' to cancel.\n";
        } else if (input == "triple") {
            if (mode.load() == Mode::Alarm) {
                mode = Mode::TripleAck;
                std::cout << "Emergency cancelled: beep beep beep.\n";
            } else {
                std::cout << "No emergency to cancel.\n";
            }
        } else if (mode.load() == Mode::Alarm) {
            std::cout << "Alarm active. Use 'triple' or 'off'.\n";
        } else if (input == "on") {
            mode = Mode::Startup;
        } else if (input == "clear") {
            mode = Mode::Silent;
        } else if (input.rfind("near ", 0) == 0) {
            std::istringstream parser(input.substr(5));
            int value;
            char extra;
            if (!(parser >> value) || (parser >> extra) || value < 0 || value > 100) {
                std::cout << "Enter near 0 through near 100.\n";
            } else {
                closeness = value;
                mode = Mode::Intersection;
                std::cout << "Simulated intersection closeness: " << value << "%\n";
            }
        } else {
            std::cout << "Unknown command. Try on, fall, triple, near 20, clear, off.\n";
        }
    }

    // On EOF, end without trying to play a shutdown pattern.
    if (mode.load() != Mode::Shutdown) running = false;
    soundThread.join();
    Buzzer_cleanup();
    return 0;
}

