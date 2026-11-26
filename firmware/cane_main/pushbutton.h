#include <stdbool.h>
#include <pigpio.h>
#include <wiringPi.h>
#include <stdio.h>

#define DEBOUNCE_MS 50
#define LONG_MS 3000
#define INTERVAL_MS 400

typedef enum {
    NO_PRESS,
    ONE_PRESS,
    HOLD_PRESS,
    TRIPLE_PRESS,
} button_state;


int checkButton(int pin);