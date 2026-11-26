int IMU_init (void);
void IMU_retreive_data (void);
int IMU_detect_fall (void);

/* Accelerometer ranges */
#define ACCEL_RANGE_2G   0x00
#define ACCEL_RANGE_4G   0x08
#define ACCEL_RANGE_8G   0x10
#define ACCEL_RANGE_16G  0x18

/* Gyroscope ranges */
#define GYRO_RANGE_250   0x00
#define GYRO_RANGE_500   0x08
#define GYRO_RANGE_1000  0x10
#define GYRO_RANGE_2000  0x18

typedef struct {
    float x;
    float y;
    float z;
} Vector;

typedef struct {
    float IMU_raw__pitch;
    float IMU_raw__roll;
    float IMU_raw__yaw;
    Vector IMU_raw_acceleration;
    float filtered_pitch;
    float filtered_roll;
    float filtered_yaw;
    Vector acceleration_filtered;
 } IMU_Data;


 typedef struct{
    float ax, ay, az; //Acceleration in m/s^2
    float gx, gy, gz;//rotation in degrees / seconds
 }IMU_Readings;
void IMU_filter_data ((IMU_Readings reading);

