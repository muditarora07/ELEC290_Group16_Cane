
#include "Buzzer.h"
#include <gpiod.h>
#include <cstdio>

// Raspberry Pi GPIO17 (physical pin 11)
const unsigned int BUZZER_PIN = 17;

static gpiod_line_request* buzzer = nullptr;

// Initialize the buzzer
bool Buzzer_init() {
    gpiod_chip* chip = gpiod_chip_open("/dev/gpiochip0");

    if (!chip) {
        return false;
    }

    gpiod_line_settings* settings = gpiod_line_settings_new();
    gpiod_line_config* config = gpiod_line_config_new();

    if (!settings || !config) {
        gpiod_line_settings_free(settings);
        gpiod_line_config_free(config);
        gpiod_chip_close(chip);
        return false;
    }

    gpiod_line_settings_set_direction(
        settings, GPIOD_LINE_DIRECTION_OUTPUT
    );

    // HIGH = OFF for low-trigger buzzer
    gpiod_line_settings_set_output_value(
        settings, GPIOD_LINE_VALUE_ACTIVE
    );

    if (gpiod_line_config_add_line_settings(
            config, &BUZZER_PIN, 1, settings) == 0) {
        buzzer = gpiod_chip_request_lines(
            chip, nullptr, config
        );
    }

    gpiod_line_settings_free(settings);
    gpiod_line_config_free(config);
    gpiod_chip_close(chip);

    return buzzer != nullptr;
}

// Turn buzzer ON (LOW)
void Buzzer_on() {
    if (buzzer) {
        gpiod_line_request_set_value(
            buzzer, BUZZER_PIN, GPIOD_LINE_VALUE_INACTIVE
        );
    }
}

// Turn buzzer OFF (HIGH)
void Buzzer_off() {
    if (buzzer) {
        gpiod_line_request_set_value(
            buzzer, BUZZER_PIN, GPIOD_LINE_VALUE_ACTIVE
        );
    }
}

// Release GPIO
void Buzzer_cleanup() {
    if (buzzer) {
        Buzzer_off();
        gpiod_line_request_release(buzzer);
        buzzer = nullptr;
    }
}
