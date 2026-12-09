// System state. Ported from firmware/cane_main/Cane.h.
#pragma once
#include "drivers/imu_mpu6050.h"

// shortcut: hard-coded, move to config/cane.toml once the config reader exists (CLAUDE.md 10)
constexpr int EVALUATION_PERIOD_TIMEOUT_MS = 1000;

enum class SystemState {
    INITIALIZATION,
    EVALUATION_PERIOD,
    NORMAL_WALKING,
    STATIONARY,
    MID_FALL,
    IMPACT,
    STATIONARY_POST_IMPACT,
    EMERGENCY_TIMEOUT,
    EMERGENCY,
};

struct System {
    ImuSample imu;
    SystemState state = SystemState::INITIALIZATION;
    bool imu_ok = false;
};
