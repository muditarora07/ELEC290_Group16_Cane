#include "Averages.h"
#include <cmath>

float sum_pitch = 0;
float sum_roll = 0; //ignore YAW, as it does not give an absolute reference,like pitch and roll 
float max_accel = 0;
float test_accel = 0;

uint32_t num_data_points = 0;
int data_point_reseted = 0; //this int just resets every 5 so it takes every 5 data points

int accumalate_avg(){
    data_point_reseted++;
    
    float accel_x_sqr = system.IMU.acceleration_filtered.x * system.IMU.acceleration_filtered.x;
    float accel_y_sqr = system.IMU.acceleration_filtered.y * system.IMU.acceleration_filtered.y;
    float accel_z_sqr = system.IMU.acceleration_filtered.z * system.IMU.acceleration_filtered.z;

    test_accel = sqrtf(accel_x_sqr + accel_y_sqr + accel_z_sqr);

    if (test_accel > max_accel){
        max_accel = test_accel;
    }

    if (data_point_reseted ==  5){
        sum_pitch += system.IMU.filtered_pitch;
        sum_roll += system.IMU.filtered_roll;
        num_data_points++;
        data_point_reseted = 0;
    }
    
}

int averages_calc(){ // call this as soon as System.state gets set to Normal walking or right before to set the averages
    system.averages.pitch = sum_pitch/num_data_points;
    system.averages.roll = sum_roll/num_data_points;   
    system.averages.accel_magnitude = max_accel; 
}
