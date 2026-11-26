// ArduCAM Mini 2MP (OV2640) driver: sensor setup over I2C, JPEG frames out of the FIFO over SPI.
// Sequence follows ArduCAM's own library (InitCAM / start_capture / read_fifo), without wiringPi.
#pragma once
#include <cstdint>
#include <vector>

class ArduCam {
public:
    ~ArduCam();

    // vga=false gives 320x240 (what the vision pipeline uses), true gives 640x480 for viewing.
    bool init(uint32_t spi_hz = 4000000, bool vga = false);

    // Takes one picture. On success `jpeg` holds one complete JPEG (FFD8 ... FFD9), in memory only.
    bool capture(std::vector<uint8_t>& jpeg);

private:
    bool sensor_write(uint8_t reg, uint8_t val);
    int spi_xfer(uint8_t b0, uint8_t b1);  // returns the second byte read back, or -1
    bool reg_write(uint8_t addr, uint8_t val) { return spi_xfer(addr | 0x80, val) >= 0; }
    int reg_read(uint8_t addr) { return spi_xfer(addr & 0x7F, 0x00); }

    int i2c_fd_ = -1;
    int spi_fd_ = -1;
    uint32_t spi_hz_ = 4000000;
};
