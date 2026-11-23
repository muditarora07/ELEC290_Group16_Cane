#include "Stationary_check.h"
#include <cmath>

float win_min = 1e9f;
float win_max = -1e9f;
uint64_t win_start = millis();

void stationary_Check(){ // Call this function in the normal walking and in stationary states, this checks and updates states to walking or stationary
    IMU_retreive_data();
    Vector a = system.IMU.acceleration_filtered;
    float mag = sqrtf(a.x*a.x + a.y*a.y + a.z*a.z);
    if (mag < win_min){
        win_min = mag;
    } 
    if (mag > win_max){ 
        win_max = mag;
    }
    if ((millis() - win_start) >= STATIONARY_WINDOW_MS) {
        float range = win_max - win_min;
        if (system.state == NORMAL_WALKING && range < STATIONARY_RANGE_THRESHOLD) {
            system.state = STATIONARY;
        } else if (system.state == STATIONARY && range >= STATIONARY_RANGE_THRESHOLD) {
            system.state = NORMAL_WALKING;
        }
    win_min = 1e9f;       // start a fresh window
    win_max = -1e9f;
    win_start = millis();
    }
}
