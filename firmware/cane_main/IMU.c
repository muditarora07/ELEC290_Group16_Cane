#include "IMU.h"
#include <stdio.h>
#include <fcntl.h> //gives access to functions open() and O_RDWR
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <unistd.h> // for delaying usleep(micro)
#define FILTER_SIZE 5
static IMU_Readings Ring_Buffer[FILTER_SIZE];
static int next_slot = 0; //Tracks which index to write (0 through 4)
static int count = 0; // counts the measurements to divide and get the average
static IMU_Readings filtered;
static int fd = -1;
int IMU_init(void) {

    fd = open("/dev/i2c-1",O_RDWR);
    //open() gives the C program access to to pi I2C BUS 1

    //check whether open succeeded 
    if(fd == -1){ //-1 means fails | any positive number means success
        printf("Initialization failed\n");
        return -1;
    }
    //successful opening of I2C controller on Pi
    //ioctl(fd, I2C_SLAVE, 0x68) A function that tells linux which I2C device we want to communicate with
    //0x68 is address of the sensor
    if(ioctl(fd,I2C_SLAVE,0x68)==-1){
        printf("sensor selection failed\n");
        close(fd);
        fd = -1;
        return fd;
    }

    //Inside the snesor, there is a register called WHO_I_AM located at 0x75
    unsigned char reg = 0x75; //hexadecimal to decimal converts automatically
    //we use unsigned char because it is 1 byte and registers are 1 byte
    
    //write: sends 0x75 to the sensor , the sensor understands the next register we want to access is 0x75
    if(write(fd, &reg, 1) != 1){ //-1 fail | 0 incomplete | 1 success
        printf("faild to select the register\n");
        close(fd);
        fd = -1;
        return fd;
    }

    //now I can read WHO_AM_I
    unsigned char sensor_id;
    //the value inside the WHO_AM_I register is 0x68 -> if we get this value, this is a good sign for communication
    if(read(fd, &sensor_id, 1)!=1){
        printf("sensor read failed\n");
        close(fd);
        fd = -1;
        return fd;
    }

    if(sensor_id != 0x68){
        printf("communication with sensor/MPU failed\n");
        close(fd);
        fd = -1;
        return fd;
    }

    //When communication is correctly set up, we need to wake up the sensor -> 0x6B power management register
    unsigned char wake_up[2] = {0x6B, 0x00}; //0x00 is the number we want to store in the registor
    if(write(fd, wake_up, 2) !=2){
        printf("failed to wake up sensor/MPU\n");
        close(fd);
        fd = -1;
        return fd;
    }
    usleep(100000); //delay for 0.1 s so the sensor is fully awake

    //Configure the accelerometer range
    unsigned char accel_config[2] = {0x1C, ACCEL_RANGE_4G}; //0x1c is the address of accelerometer register
    if(write(fd, accel_config, 2) != 2){
        printf("Accelerometer configuration failed\n");
        close(fd);
        fd = -1;
        return fd;
    }
    
    //config for gyro
    unsigned char gyro_config[2] = {0x1B, GYRO_RANGE_250}; //0x1B is the address of gyro configuration registor
    if(write(fd,gyro_config, 2)!= 2){
        printf("Gyro configuration failed\n");
        close(fd);
        fd = -1;
        return fd;
    }
    return fd;
}

void IMU_filter_data(IMU_Readings reading) { //This function assumes that "reading" arrive with 6 numbers in it
    
    Ring_Buffer[next_slot] = reading;
    next_slot++;
    //puts each reading struct in the ring buffer slots

    // Once it is full, we want to reset it
    if(next_slot == FILTER_SIZE){
        next_slot = 0;
    }

    if(count < FILTER_SIZE){
        count++;
    }
    
    IMU_Reading sum = {0}; //Single Struct where all the values are added
    //Add all the values in the struct
    for(int i = 0; i<count ; i++){
        sum.ax = sum.ax + Ring_Buffer[i].ax;
        sum.ay = sum.ay + Ring_Buffer[i].ay;
        sum.az = sum.az + Ring_Buffer[i].az;

        sum.gx = sum.gx + Ring_Buffer[i].gx;
        sum.gy = sum.gy + Ring_Buffer[i].gy;
        sum.gz = sum.gz + Ring_Buffer[i].gz;
    }

    //Take the average of the values inside the struct
    filtered.ax = sum.ax / count;
    filtered.ay = sum.ay/ count;
    filtered.az = sum.az / count;

    filtered.gx = sum.gx / count;
    filtered.gy = sum.gy / count;
    filtered.gz = sum.gz / count;
}

void IMU_retreive_data(void) {




    IMU_filter_data();
}

int IMU_detect_fall(void) {




}