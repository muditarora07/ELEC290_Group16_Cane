#include "camera_arducam.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#include "ov2640_regs.h"

namespace {
constexpr uint8_t OV2640_ADDR = 0x30;

// ArduCAM SPI-side registers (ArduCAM.h)
constexpr uint8_t ARDUCHIP_TEST1 = 0x00;
constexpr uint8_t ARDUCHIP_FIFO = 0x04;
constexpr uint8_t FIFO_CLEAR_MASK = 0x01;
constexpr uint8_t FIFO_START_MASK = 0x02;
constexpr uint8_t ARDUCHIP_GPIO = 0x07;  // bit 7 resets the CPLD
constexpr uint8_t BURST_FIFO_READ = 0x3C;
constexpr uint32_t BURST_CHUNK = 4095;  // + 1 command byte = spidev's default 4096-byte buffer
constexpr uint8_t ARDUCHIP_TRIG = 0x41;
constexpr uint8_t CAP_DONE_MASK = 0x08;
constexpr uint8_t FIFO_SIZE1 = 0x42, FIFO_SIZE2 = 0x43, FIFO_SIZE3 = 0x44;
constexpr uint32_t MAX_FIFO_SIZE = 0x5FFFF;  // 384 KB on the Mini 2MP

void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
}  // namespace

ArduCam::~ArduCam() {
    if (i2c_fd_ >= 0) close(i2c_fd_);
    if (spi_fd_ >= 0) close(spi_fd_);
}

bool ArduCam::sensor_write(uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    return write(i2c_fd_, buf, 2) == 2;
}

int ArduCam::spi_xfer(uint8_t b0, uint8_t b1) {
    uint8_t tx[2] = {b0, b1}, rx[2] = {0, 0};
    spi_ioc_transfer t{};
    t.tx_buf = reinterpret_cast<uintptr_t>(tx);
    t.rx_buf = reinterpret_cast<uintptr_t>(rx);
    t.len = 2;
    t.speed_hz = spi_hz_;
    t.bits_per_word = 8;
    return ioctl(spi_fd_, SPI_IOC_MESSAGE(1), &t) < 0 ? -1 : rx[1];
}

bool ArduCam::init(uint32_t spi_hz, bool vga) {
    spi_hz_ = spi_hz;
    i2c_fd_ = open("/dev/i2c-1", O_RDWR);
    if (i2c_fd_ < 0 || ioctl(i2c_fd_, I2C_SLAVE, OV2640_ADDR) < 0) {
        perror("camera: /dev/i2c-1");
        return false;
    }
    spi_fd_ = open("/dev/spidev0.0", O_RDWR);
    uint8_t mode = SPI_MODE_0;
    if (spi_fd_ < 0 || ioctl(spi_fd_, SPI_IOC_WR_MODE, &mode) < 0) {
        perror("camera: /dev/spidev0.0");
        return false;
    }

    // Reset the ArduCAM's CPLD, then make sure SPI answers.
    reg_write(ARDUCHIP_GPIO, 0x80);
    sleep_ms(100);
    reg_write(ARDUCHIP_GPIO, 0x00);
    sleep_ms(100);
    reg_write(ARDUCHIP_TEST1, 0x55);
    if (reg_read(ARDUCHIP_TEST1) != 0x55) {
        std::fprintf(stderr, "camera: SPI test failed (run ./build/cam_check)\n");
        return false;
    }

    // Sensor setup, same order as ArduCAM::InitCAM for OV2640 in JPEG mode.
    if (!sensor_write(0xFF, 0x01) || !sensor_write(0x12, 0x80)) {
        std::fprintf(stderr, "camera: no I2C answer from OV2640\n");
        return false;
    }
    sleep_ms(100);
    auto write_table = [&](const SensorReg* t) {
        for (; !(t->reg == 0xFF && t->val == 0xFF); ++t)
            if (!sensor_write(t->reg, t->val)) return false;
        return true;
    };
    bool ok = write_table(OV2640_JPEG_INIT) && write_table(OV2640_YUV422) && write_table(OV2640_JPEG) &&
              sensor_write(0xFF, 0x01) && sensor_write(0x15, 0x00) &&
              write_table(vga ? OV2640_640x480_JPEG : OV2640_320x240_JPEG);
    if (!ok) {
        std::fprintf(stderr, "camera: I2C error while loading sensor registers\n");
        return false;
    }
    sleep_ms(1000);  // let auto-exposure settle, as ArduCAM's examples do
    return true;
}

bool ArduCam::capture(std::vector<uint8_t>& jpeg) {
    reg_write(ARDUCHIP_FIFO, FIFO_CLEAR_MASK);
    reg_write(ARDUCHIP_FIFO, FIFO_START_MASK);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!(reg_read(ARDUCHIP_TRIG) & CAP_DONE_MASK)) {
        if (std::chrono::steady_clock::now() > deadline) {
            std::fprintf(stderr, "camera: capture timed out\n");
            return false;
        }
        sleep_ms(1);
    }

    uint32_t len = (reg_read(FIFO_SIZE1) & 0xFF) | ((reg_read(FIFO_SIZE2) & 0xFF) << 8) |
                   ((reg_read(FIFO_SIZE3) & 0x7F) << 16);
    if (len == 0 || len > MAX_FIFO_SIZE) {
        std::fprintf(stderr, "camera: bad FIFO length %u\n", len);
        return false;
    }

    // Burst reads: one command byte, then up to 4095 data bytes per transfer. A new burst command carries on
    // from the FIFO read pointer, and this board sends no dummy byte (checked on Dec 2, 2026 against
    // byte-by-byte reads of the same frame, across chunk boundaries). ~3 ms for a 320x240 frame at 8 MHz.
    std::vector<uint8_t> raw(len);
    std::vector<uint8_t> tx(BURST_CHUNK + 1, 0x00), rx(BURST_CHUNK + 1);
    tx[0] = BURST_FIFO_READ;
    for (uint32_t got = 0; got < len;) {
        const uint32_t n = std::min(BURST_CHUNK, len - got);
        spi_ioc_transfer t{};
        t.tx_buf = reinterpret_cast<uintptr_t>(tx.data());
        t.rx_buf = reinterpret_cast<uintptr_t>(rx.data());
        t.len = n + 1;
        t.speed_hz = spi_hz_;
        t.bits_per_word = 8;
        if (ioctl(spi_fd_, SPI_IOC_MESSAGE(1), &t) < 0) return false;
        std::copy(rx.begin() + 1, rx.begin() + 1 + n, raw.begin() + got);
        got += n;
    }
    reg_write(ARDUCHIP_FIFO, FIFO_CLEAR_MASK);

    // The FIFO can hold padding around the image, so keep only FFD8 ... FFD9.
    size_t start = 0, end = 0;
    while (start + 1 < raw.size() && !(raw[start] == 0xFF && raw[start + 1] == 0xD8)) ++start;
    for (size_t i = start + 2; i + 1 < raw.size(); ++i)
        if (raw[i] == 0xFF && raw[i + 1] == 0xD9) { end = i + 2; break; }
    if (start + 1 >= raw.size() || end == 0) {
        std::fprintf(stderr, "camera: no complete JPEG in %u bytes (SPI bit errors? run ./build/cam_check)\n", len);
        return false;
    }
    jpeg.assign(raw.begin() + start, raw.begin() + end);
    return true;
}
