#include "IMU.h"
#include <fcntl.h> //gives access to functions open() and O_RDWR
//open() asks linux to open a file
//There are 2 types of files | Regular file and Device file: Provides access hardware
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
// RED underlines are because I am writing Linux C code on Windows


int IMU_init(void) {

    int fd = open("/dev/i2c-1",O_RDWR);
    //open() opens the devide file to access the hardware
    //O_DRWR read and write 

    //check whether open succeeded 
    if(fd == -1){ //-1 means fails | any other number means success
        printf("Initialization failed");
        return -1;
    }
    //after opening the device file we need to select the IMU (MPU-6050) on I2C BUS
    ioctl(fd, I2C_SLAVE, 0x68)
    

    



    
}

void IMU_filter_data(void) {




    
}

void IMU_retreive_data(void) {




    IMU_filter_data();
}

int IMU_detect_fall(void) {




}