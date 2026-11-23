// Prints raw MPU-6050 samples as CSV at 100 Hz until Ctrl+C (CLAUDE.md 8, for Inv-2 threshold tuning).
// Usage: ./build/imu_logger > imu.csv     Diagnostics go to stderr so the CSV stays clean.
#include <chrono>
#include <cstdio>
#include <thread>

#include "drivers/imu_mpu6050.h"

int main() {
    using Clock = std::chrono::steady_clock;
    Mpu6050 imu;
    if (!imu.init()) {
        std::fprintf(stderr, "imu_logger: IMU init failed (check wiring, then run: i2cdetect -y 1)\n");
        return 1;
    }
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::puts("t_ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps");

    const auto start = Clock::now();
    auto next = start;
    ImuSample s;
    while (true) {
        next += std::chrono::milliseconds(10);
        if (imu.read(s)) {
            long long t = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
            std::printf("%lld,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f\n", t, s.accel_g.x, s.accel_g.y, s.accel_g.z,
                        s.gyro_dps.x, s.gyro_dps.y, s.gyro_dps.z);
        } else if (imu.faulted()) {
            std::fprintf(stderr, "imu_logger: IMU lost (3 failed reads in a row)\n");
            return 1;
        }
        std::this_thread::sleep_until(next);
    }
}
