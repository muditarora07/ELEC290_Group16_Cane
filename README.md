# ELEC290_Group16_Cane

Team 16 - smart walking cane (ELEC 290, Queen's). Warns of obstacles and detects
falls, alerting an emergency contact if the user doesn't cancel.

## Hardware

* Raspberry Pi 4 Model B (starter kit)
* MPU-6050 / GY-521 IMU (I2C) for fall detection
* Buzzer, push button (cancel)
* Certified USB-C power bank
* Obstacle sensor: TBD (HC-SR04 and/or camera, pending testing)

## Layout

| File | Purpose |
|---|---|
| `cane_main.cpp` | Startup, evaluation period, main loop |
| `Cane.h` | `system_state` enum, `System` struct |
| `IMU.h` / `IMU.cpp` | IMU init, data retrieval, filtering |
| `Averages.h` / `Averages.cpp` | Baseline averages (pitch, roll, acceleration) |
| `Stationary_check.h` / `Stationary_Check.cpp` | Stationary detection |
| `Fall_check.h` / `Fall_check.cpp` | TODO: describe |
| `impact_switch.h` / `impact_switch.cpp` | MID_FALL to IMPACT check |
| `pushbutton.h` / `pushbutton.cpp` | Cancel button input |

## System states

`INITIILIZATION` > `EVALUATION_PERIOD` > `NORMAL_WALKING` <> `STATIONARY`

Fall path: `MID_FALL` > `IMPACT` > `STATIONARY_POST_IMPACT` > `EMERGENCY_TIMEOUT` > `EMERGENCY`

| State | Meaning |
|---|---|
| EVALUATION_PERIOD | First 1 s after boot. Averages filtered pitch, roll and acceleration as the resting baseline. |
| NORMAL_WALKING | Default operating state. |
| STATIONARY | Acceleration magnitude stays nearly constant over a short window. |
| MID_FALL | Free fall: magnitude drops well below 1 g. |
| IMPACT | Raw acceleration magnitude spikes above the impact threshold. |
| STATIONARY_POST_IMPACT | Cane stays still after impact, so the fall is confirmed. |
| EMERGENCY_TIMEOUT | 15 s window for the user to cancel (3 button presses). |
| EMERGENCY | Local alarm plus alert to the emergency contact. |

## Detection notes

* Acceleration is in m/s² (1 g = 9.81 m/s²). Thresholds are written as multiples of `GRAVITY`.
* Impact uses **raw** acceleration, since filtering smooths out the short spike. Stillness and baselines use **filtered** values.
* Yaw is not used: without a magnetometer it drifts and has no absolute reference.
* The IMU accelerometer range must be set to ±16 g, or impacts saturate below the threshold.
* Thresholds are starting guesses (free fall 0.6 g, impact 2.5 g). Tune them with logged data.


Compiles every `.cpp` in the folder. Run it from the folder containing the source files.


## Workflow

1. `git pull`
2. `git switch -c
