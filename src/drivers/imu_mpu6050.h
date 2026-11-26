// MPU-6050 (GY-521) driver over Linux i2c-dev. Ported from firmware/cane_main/IMU.h.
#pragma once
#include <cstdint>

struct Vector {
    float x = 0, y = 0, z = 0;
};

struct ImuSample {
    Vector accel_g;    // acceleration in g
    Vector gyro_dps;   // angular rate in degrees/s (pitch/roll/yaw rates)
};

// Config chosen in init(): accel +-16 g, gyro +-500 dps (CLAUDE.md 5.3).
constexpr float ACCEL_LSB_PER_G = 2048.0f;
constexpr float GYRO_LSB_PER_DPS = 65.5f;

// Turns the 14-byte burst read from ACCEL_XOUT_H (0x3B) into units. Pure, so it is unit-tested off the Pi.
inline ImuSample imu_convert(const uint8_t raw[14]) {
    auto be16 = [&](int i) { return static_cast<int16_t>((raw[i] << 8) | raw[i + 1]); };
    ImuSample s;
    s.accel_g = {be16(0) / ACCEL_LSB_PER_G, be16(2) / ACCEL_LSB_PER_G, be16(4) / ACCEL_LSB_PER_G};
    // bytes 6-7 are temperature, unused
    s.gyro_dps = {be16(8) / GYRO_LSB_PER_DPS, be16(10) / GYRO_LSB_PER_DPS, be16(12) / GYRO_LSB_PER_DPS};
    return s;
}

// The IMU has its own bus (dtoverlay=i2c6, GPIO22/23) so it never shares wires with the camera on bus 1.
class Mpu6050 {
public:
    explicit Mpu6050(const char* bus = "/dev/i2c-6", uint8_t addr = 0x68) : bus_(bus), addr_(addr) {}
    ~Mpu6050();

    bool init();                // wake the chip and set ranges; false on any I2C error
    bool read(ImuSample& out);  // one burst read; false on I2C error
    bool faulted() const { return consecutive_failures_ >= 3; }  // CLAUDE.md 5.3: 3 failed reads = IMU fault

private:
    bool write_reg(uint8_t reg, uint8_t val);
    bool read_regs(uint8_t reg, uint8_t* buf, int len);

    const char* bus_;
    uint8_t addr_;
    int fd_ = -1;
    int consecutive_failures_ = 0;
};
