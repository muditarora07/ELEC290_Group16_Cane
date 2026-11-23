// ArduCAM Mini 2MP bring-up check: reads the OV2640 chip ID over I2C and tests the SPI link.
// It never captures an image (CLAUDE.md D-12). Usage: ./build/cam_check
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>

namespace {

constexpr uint8_t OV2640_ADDR = 0x30;
constexpr uint8_t ARDUCHIP_TEST1 = 0x00;  // scratch register on the ArduCAM's SPI chip
constexpr uint32_t SPI_HZ = 4000000;      // well under the 8 MHz limit in CLAUDE.md 3

// OV2640 uses SCCB, which dislikes repeated-start reads, so write the register and read it as two transfers.
bool sccb_read(int fd, uint8_t reg, uint8_t& val) {
    return write(fd, &reg, 1) == 1 && read(fd, &val, 1) == 1;
}

bool check_i2c() {
    int fd = open("/dev/i2c-1", O_RDWR);
    if (fd < 0 || ioctl(fd, I2C_SLAVE, OV2640_ADDR) < 0) {
        perror("cam_check: open /dev/i2c-1");
        if (fd >= 0) close(fd);
        return false;
    }
    const uint8_t select_sensor_bank[2] = {0xFF, 0x01};
    uint8_t pid = 0, ver = 0;
    bool ok = write(fd, select_sensor_bank, 2) == 2 && sccb_read(fd, 0x0A, pid) && sccb_read(fd, 0x0B, ver);
    close(fd);
    if (!ok) {
        std::printf("I2C: FAIL, no answer from 0x30 (check SDA/SCL/VCC/GND, then: i2cdetect -y 1)\n");
        return false;
    }
    bool id_ok = pid == 0x26 && (ver == 0x41 || ver == 0x42);
    std::printf("I2C: chip ID 0x%02X%02X -> %s\n", pid, ver, id_ok ? "PASS (OV2640)" : "FAIL (expected 0x2641 or 0x2642)");
    return id_ok;
}

// One 2-byte SPI transfer; returns the second byte clocked back, or -1 on error.
int spi_xfer(int fd, uint8_t b0, uint8_t b1) {
    uint8_t tx[2] = {b0, b1}, rx[2] = {0, 0};
    spi_ioc_transfer t{};
    t.tx_buf = reinterpret_cast<uintptr_t>(tx);
    t.rx_buf = reinterpret_cast<uintptr_t>(rx);
    t.len = 2;
    t.speed_hz = SPI_HZ;
    t.bits_per_word = 8;
    return ioctl(fd, SPI_IOC_MESSAGE(1), &t) < 0 ? -1 : rx[1];
}

bool check_spi() {
    int fd = open("/dev/spidev0.0", O_RDWR);
    uint8_t mode = SPI_MODE_0;
    if (fd < 0 || ioctl(fd, SPI_IOC_WR_MODE, &mode) < 0) {
        perror("cam_check: open /dev/spidev0.0 (is SPI enabled in raspi-config?)");
        if (fd >= 0) close(fd);
        return false;
    }
    const uint8_t patterns[] = {0x55, 0xAA, 0x00, 0xFF, 0x3C, 0xC3};
    int passed = 0;
    for (uint8_t p : patterns) {
        spi_xfer(fd, ARDUCHIP_TEST1 | 0x80, p);  // bit 7 set = write
        int got = spi_xfer(fd, ARDUCHIP_TEST1, 0x00);
        if (got == p) ++passed;
        else std::printf("SPI: wrote 0x%02X, read back 0x%02X\n", p, got < 0 ? 0 : got);
    }
    close(fd);
    const int total = sizeof(patterns);
    std::printf("SPI: %d/%d test writes read back -> %s\n", passed, total,
                passed == total ? "PASS" : "FAIL (check CS/MOSI/MISO/SCK wiring)");
    return passed == total;
}

}  // namespace

int main() {
    bool i2c_ok = check_i2c();
    bool spi_ok = check_spi();
    std::printf("%s\n", i2c_ok && spi_ok ? "Camera link OK" : "Camera link has problems, see above");
    return i2c_ok && spi_ok ? 0 : 1;
}
