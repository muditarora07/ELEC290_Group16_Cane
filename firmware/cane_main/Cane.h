#include <stdio.h>
#include <stdint.h>
#include <chrono>
#include <iostream>
#include "IMU.h"

#define EVALUATION_PERIOD_TIMEOUT 1000

typedef enum {
    INITIILIZATION,
    EVALUATION_PERIOD,
    NORMAL_WALKING,
    STATIONARY,
    MID_FALL,
    IMPACT,
    STATIONARY_POST_IMPACT,
    EMERGENCY_TIMEOUT,
    EMERGENCY,
} system_state;

typedef struct {
    IMU_Data IMU;
    system_state state;
} System;

