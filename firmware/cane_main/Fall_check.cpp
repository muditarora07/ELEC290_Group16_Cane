#include <cmath>
#include "Fall_check.h"

 

void Fall_test(){
    IMU_retreive_data();
    Vector current_accel = system.IMU.acceleration_filtered; 
    float current_mag_accel = sqrtf(current_accel.x*current_accel.x + current_accel.y*current_accel.y + current_accel.z*current_accel.z);
        if(current_accel > system.averages.accel_magnitude){ // this may need to change to a range after testing.
            system.state = MID_FALL;
        }
}