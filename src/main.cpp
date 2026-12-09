// ELEC 290 Group 16 - smart walking cane. Ported from firmware/cane_main/cane_main.ino.
#include <chrono>
#include <cstdio>
#include <thread>

#include "cane.h"

using Clock = std::chrono::steady_clock;  // monotonic, for test timestamps (CLAUDE.md 8)

static uint64_t millis() {
    static const auto start = Clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
}

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // line-buffered so journald gets lines promptly
    std::printf("[%llu] Cane booting...\n", (unsigned long long)millis());

    System sys;
    Mpu6050 imu;
    sys.imu_ok = imu.init();
    if (!sys.imu_ok) {
        // CLAUDE.md 5.7: keep running with fall detection off rather than exiting
        std::printf("[%llu] FAULT imu init failed, fall detection off\n", (unsigned long long)millis());
    }

    sys.state = SystemState::EVALUATION_PERIOD;
    const uint64_t eval_begin = millis();
    auto next = Clock::now();

    while (true) {
        next += std::chrono::milliseconds(10);  // 100 Hz

        if (sys.imu_ok) {
            imu.read(sys.imu);
            if (imu.faulted()) {
                sys.imu_ok = false;
                std::printf("[%llu] FAULT imu lost (3 failed reads), fall detection off\n",
                            (unsigned long long)millis());
            }
        }

        if (sys.state == SystemState::EVALUATION_PERIOD && millis() - eval_begin > EVALUATION_PERIOD_TIMEOUT_MS) {
            sys.state = SystemState::NORMAL_WALKING;
            std::printf("[%llu] state NORMAL_WALKING\n", (unsigned long long)millis());
        }

        // TODO fall state machine (CLAUDE.md 5.4), thresholds wait on Inv-2

        std::this_thread::sleep_until(next);
    }
}
