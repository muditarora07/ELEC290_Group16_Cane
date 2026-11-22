#include <cassert>
#include <cmath>
#include <cstdio>

#include "drivers/imu_mpu6050.h"

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
    // az = +1 g (2048 = 0x0800), ax = -1 g (0xF800), gx = +500 dps (32750 = 0x7FEE)
    const uint8_t raw[14] = {0xF8, 0x00, 0x00, 0x00, 0x08, 0x00, 0x12, 0x34,
                             0x7F, 0xEE, 0x00, 0x00, 0x00, 0x00};
    ImuSample s = imu_convert(raw);
    assert(near(s.accel_g.x, -1.0f));
    assert(near(s.accel_g.y, 0.0f));
    assert(near(s.accel_g.z, 1.0f));
    assert(near(s.gyro_dps.x, 500.0f));
    assert(near(s.gyro_dps.z, 0.0f));
    std::puts("test_imu_convert OK");
}
