#ifndef STATIONARY_CHECK_H
#define STATIONARY_CHECK_H

#include "IMU.h"
#include "Cane.h"

#define STATIONARY_WINDOW_MS 2000 // might need to be lower tests are the only way to see, but this just says how often it checks for stationary
#define STATIONARY_RANGE_THRESHOLD 0.05f // just the range for stationary, will need tuning too 

uint64_t millis();

extern System system;


#endif