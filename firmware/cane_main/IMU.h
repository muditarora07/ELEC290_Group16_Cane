void IMU_init (void);
void IMU_retreive_data (void);
void IMU_filter_data (void);
int IMU_detect_fall (void);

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
