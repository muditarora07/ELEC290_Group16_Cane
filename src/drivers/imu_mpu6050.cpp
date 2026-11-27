#include "imu_mpu6050.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <thread>

namespace {
constexpr uint8_t REG_SMPLRT_DIV = 0x19;
constexpr uint8_t REG_CONFIG = 0x1A;
constexpr uint8_t REG_GYRO_CONFIG = 0x1B;
constexpr uint8_t REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t REG_WHO_AM_I = 0x75;
}  // namespace

Mpu6050::~Mpu6050() {
    if (fd_ >= 0) close(fd_);
}

bool Mpu6050::write_reg(uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    return ::write(fd_, buf, 2) == 2;
}

bool Mpu6050::read_regs(uint8_t reg, uint8_t* buf, int len) {
    return ::write(fd_, &reg, 1) == 1 && ::read(fd_, buf, len) == len;
}

bool Mpu6050::init() {
    if (fd_ >= 0) close(fd_);  // init() is also the retry after an IMU fault
    consecutive_failures_ = 0;
    fd_ = open(bus_, O_RDWR);
    if (fd_ < 0 || ioctl(fd_, I2C_SLAVE, addr_) < 0) {
        perror("imu: open/ioctl");
        return false;
    }
    uint8_t who = 0;
    if (!read_regs(REG_WHO_AM_I, &who, 1)) return false;
    std::fprintf(stderr, "imu: WHO_AM_I=0x%02X\n", who);  // 0x68 on genuine parts; some clones differ. stderr keeps CSV output clean

    bool ok = write_reg(REG_PWR_MGMT_1, 0x01)   // wake, PLL on gyro X clock
        && write_reg(REG_CONFIG, 0x03)          // DLPF ~44 Hz, gives 1 kHz internal rate
        && write_reg(REG_SMPLRT_DIV, 9)         // 1 kHz / (1+9) = 100 Hz
        && write_reg(REG_GYRO_CONFIG, 0x08)     // +-500 dps
        && write_reg(REG_ACCEL_CONFIG, 0x18);   // +-16 g
    // Right after wake the data registers read all zeros (0 g looks like free fall) and the gyro
    // PLL is still settling, so wait before the first read. Measured on the Pi: sample 1 was 0,0,0.
    if (ok) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    return ok;
}

bool Mpu6050::read(ImuSample& out) {
    uint8_t raw[14];
    if (fd_ < 0 || !read_regs(REG_ACCEL_XOUT_H, raw, 14)) {
        ++consecutive_failures_;
        return false;
    }
    consecutive_failures_ = 0;
    out = imu_convert(raw);
    return true;
}
