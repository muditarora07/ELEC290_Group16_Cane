// Reads the MPU-6050 at 100 Hz until Ctrl+C (CLAUDE.md 8, for Inv-2 threshold tuning).
//   ./build/imu_logger > imu.csv   every sample as CSV (diagnostics go to stderr so the CSV stays clean)
//   ./build/imu_logger --live      one line that updates 10x a second, for moving it around by hand
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#include "drivers/imu_mpu6050.h"

int main(int argc, char** argv) {
    using Clock = std::chrono::steady_clock;
    const bool live = argc > 1 && std::strcmp(argv[1], "--live") == 0;

    Mpu6050 imu;
    if (!imu.init()) {
        std::fprintf(stderr, "imu_logger: IMU init failed (check wiring, then run: i2cdetect -y 6)\n");
        return 1;
    }
    if (live) {
        std::puts("accel in g, gyro in deg/s. |a| = total acceleration (1.0 at rest).");
        std::puts("peak = highest |a| / gyro in the last second, so short knocks still show. Ctrl+C to stop.");
    } else {
        std::setvbuf(stdout, nullptr, _IOLBF, 0);
        std::puts("t_ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps");
    }

    const auto start = Clock::now();
    auto next = start;
    ImuSample s;
    long n = 0;
    float peak_a = 0, peak_g = 0, shown_peak_a = 0, shown_peak_g = 0;
    while (true) {
        next += std::chrono::milliseconds(10);
        if (imu.read(s)) {
            if (live) {
                const float a = std::sqrt(s.accel_g.x * s.accel_g.x + s.accel_g.y * s.accel_g.y + s.accel_g.z * s.accel_g.z);
                const float g = std::sqrt(s.gyro_dps.x * s.gyro_dps.x + s.gyro_dps.y * s.gyro_dps.y + s.gyro_dps.z * s.gyro_dps.z);
                peak_a = std::fmax(peak_a, a);
                peak_g = std::fmax(peak_g, g);
                if (++n % 100 == 0) {  // roll the 1-second peak window
                    shown_peak_a = peak_a;
                    shown_peak_g = peak_g;
                    peak_a = peak_g = 0;
                }
                if (n % 10 == 0) {
                    std::printf("\r a x%+6.2f y%+6.2f z%+6.2f |a|%5.2f  gyro x%+7.1f y%+7.1f z%+7.1f  peak |a|%5.2f gyro%6.0f ",
                                s.accel_g.x, s.accel_g.y, s.accel_g.z, a, s.gyro_dps.x, s.gyro_dps.y, s.gyro_dps.z,
                                std::fmax(shown_peak_a, peak_a), std::fmax(shown_peak_g, peak_g));
                    std::fflush(stdout);
                }
            } else {
                long long t = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
                std::printf("%lld,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f\n", t, s.accel_g.x, s.accel_g.y, s.accel_g.z,
                            s.gyro_dps.x, s.gyro_dps.y, s.gyro_dps.z);
            }
        } else if (imu.faulted()) {
            std::fprintf(stderr, "\nimu_logger: IMU lost (3 failed reads in a row)\n");
            return 1;
        }
        std::this_thread::sleep_until(next);
    }
}
