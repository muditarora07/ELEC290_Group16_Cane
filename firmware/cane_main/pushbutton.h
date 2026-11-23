#include <stdbool.h>
#include <pigpio.h>
#include <wiringPi.h>

#define DEBOUNCE_MS 50
#define LONG_MS 3000
#define INTERVAL_MS 400

#define NO_PRESS 0
#define ONE_PRESS 1
#define HOLD_PRESS 2
#define TRIPLE_PRESS 3

int checkButton(int pin);