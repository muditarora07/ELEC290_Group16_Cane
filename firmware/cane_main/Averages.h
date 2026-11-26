#ifndef AVERAGES_H
#define AVERAGES_H

#include <stdint.h>
#include "IMU.h"
#include "Cane.h"

extern System system;

int accumalate_avg();
int averages_calc();

#define AVERAGE_DATA_TIMEOUT 5

typedef struct {
    float pitch;
    float roll;
    float yaw;
    Vector acceleration;
    float accel_magnitude;
} Averages;


#endif  // AVERAGES_H