#ifndef CANE_H
#define CANE_H

#include <stdio.h>
#include <stdint.h>
#include <chrono>
#include <iostream>
#include "IMU.h"
#include "Averages.h"
#include "pushbutton.h"
#include "Stationary_check.h"
#include "Fall_check.h"
#include "impact_switch.h"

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
    Averages averages;
    button_state button;
} System;
#endif
