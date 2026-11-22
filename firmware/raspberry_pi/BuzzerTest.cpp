
#include "Buzzer.h"
#include <iostream>
#include <thread>
#include <chrono>

int main() {

    // Initialize the buzzer
    if (!Buzzer_init()) {
        std::cerr << "Buzzer initialization failed\n";
        return 1;
    }

    // Test the buzzer 3 times
    for (int i = 0; i < 3; i++) {

        Buzzer_on();

        std::this_thread::sleep_for(
            std::chrono::milliseconds(500)
        );

        Buzzer_off();

        std::this_thread::sleep_for(
            std::chrono::seconds(1)
        );
    }

    // Release GPIO
    Buzzer_cleanup();

    return 0;
}

