#include "button.h"

#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

Button::~Button() {
    if (fd_ >= 0) close(fd_);
}

bool Button::init() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    const int chip = open("/dev/gpiochip0", O_RDONLY | O_CLOEXEC);
    if (chip < 0) {
        std::perror("button: /dev/gpiochip0");
        return false;
    }
    gpio_v2_line_request req{};
    req.offsets[0] = gpio_;
    req.num_lines = 1;
    std::strncpy(req.consumer, "smartcane", sizeof(req.consumer) - 1);
    req.config.flags = GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_BIAS_PULL_UP | GPIO_V2_LINE_FLAG_EDGE_RISING |
                       GPIO_V2_LINE_FLAG_EDGE_FALLING;
    req.config.num_attrs = 1;
    req.config.attrs[0].mask = 1;  // applies to line 0
    req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_DEBOUNCE;
    req.config.attrs[0].attr.debounce_period_us = static_cast<uint32_t>(debounce_ms_) * 1000;
    const int rc = ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &req);
    close(chip);
    if (rc < 0) {
        std::perror("button: line request (pin in use by gpiomon or another program?)");
        return false;
    }
    fd_ = req.fd;
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
    return true;
}

std::optional<bool> Button::next_edge() {
    gpio_v2_line_event ev;
    if (fd_ < 0 || read(fd_, &ev, sizeof ev) != static_cast<ssize_t>(sizeof ev)) return std::nullopt;
    return ev.id == GPIO_V2_LINE_EVENT_FALLING_EDGE;  // button shorts the pin to GND
}
