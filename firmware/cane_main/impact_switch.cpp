#include "impact_switch.h"
#include <stdio.h>
#include <cmath>

#define GRAVITY 9.81f                        // m/s^2
#define IMPACT_THRESHOLD (2.5f * GRAVITY)    // about 24.5 m/s^2, tune with data

void check_impact() {
    Vector a = system.IMU.IMU_raw_acceleration;   // raw, so the short spike isn't smoothed away
    float mag = sqrtf(a.x*a.x + a.y*a.y + a.z*a.z);

    if (mag > IMPACT_THRESHOLD) {
        system.state = IMPACT;
        printf("IMPACT\n");
    }
}