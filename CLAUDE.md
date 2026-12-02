# CLAUDE.md — Smart Walking Cane (ELEC 290 Team 16)

Context file for Claude Code. It sums up the design decisions from the CP2 Engineering Design Portfolio (Nov 2026) plus the team's final decisions after CP2. **This file wins over the CP2 PDF wherever they disagree** (the PDF's Sections 4 and 7 are out of date).

---

## 1. What we're building

A white-cane attachment for blind and low-vision users that:
1. **Warns of obstacles ahead** (up to 2 m) with buzzer patterns. Beep rate gives the distance zone and pitch gives the side.
2. **Detects falls.** Impact followed by stillness triggers a 15 s cancel window. If nobody cancels, it sounds a local alarm and sends a **Telegram** message to a saved contact.
3. **Never fails silently.** Every fault plays a distinct fault tone within 2 s.

It does not do navigation, GPS, or emergency-services calls, and it is not a medical device. It is a student prototype for the **Dec 3, 2026 demo** (prototype target: Dec 1).

---

## 2. Final decisions (locked)

| # | Decision | Notes / source |
|---|---|---|
| D-1 | **Controller:** Raspberry Pi 4 Model B, Raspberry Pi OS | TA approved (EDR-2) |
| D-2 | **Language:** C/C++ (C++17), built with CMake | Team decision. The portfolio says Python; ignore that |
| D-3 | **Obstacle sensing:** **camera only**, an **ArduCAM Mini 2MP (OV2640, SPI + I2C)** | No HC-SR04. The OV7670 is dropped (no Pi capture interface, EDR-8) |
| D-4 | **Distance estimate:** **bounding-box size** (pinhole model, see §5.2) | Known-size classes only. See open issues |
| D-5 | **Detection priority:** ① People → ② generic obstacles → ③ stairs / curbs / crosswalks | ① is required for the demo. ② and ③ are stretch goals |
| D-6 | **Fall detection:** IMU impact + stillness confirms a fall (EDR-4) | GY-521 / MPU-6050 |
| D-7 | **Cancel window:** **15 s**. **3 presses** of one large tactile button, counted anywhere in the window, cancel the alert | Button is in hand. Works with gloves or limited dexterity |
| D-8 | **User alerts:** **passive buzzer** driven by PWM through an NPN transistor (EDR-5) | No vibration motor. As built (Nov 25, 2026): a 3-pin buzzer module with its own transistor, see §3 |
| D-9 | **Contact alert:** Pi on-board Wi-Fi → user's phone hotspot → **Telegram Bot API** (HTTPS) | Replaces "SMS" in RTM-11 |
| D-10 | **Power:** certified USB-C power bank, ≥10,000 mAh, 5 V / 3 A (EDR-6) | No ADC, so battery state comes from a run-time counter plus the under-voltage flag |
| D-11 | **Fault monitor:** every subsystem checked ≥1×/s. Fault tone within 2 s. Working parts keep running (EDR-9) | |
| D-12 | **Privacy:** frames are processed **in memory only** and never saved, logged, or sent. Messages contain text only | RTM-15, PIPEDA |

---

## 3. Hardware and interfaces

> ⚠️ **The pin map below is PROPOSED.** Verify it against the real wiring and do Inv-9 (multimeter check: every Pi input < 3.3 V) before first power-up. Pi GPIO is **3.3 V only** and gives about 16 mA per pin.

| Part | Bus | Pi pins (BCM / physical) | Address / notes |
|---|---|---|---|
| ArduCAM Mini 2MP | SPI0 (data) + I2C1 (sensor config) | MOSI GPIO10/19, MISO GPIO9/21, SCLK GPIO11/23, CS = CE0 GPIO8/24. SDA GPIO2/3, SCL GPIO3/5. VCC pin 17 (3.3 V), GND pin 9 | OV2640 at I2C **0x30**. Runs on 3.3 V as wired. SPI tested OK at 1.5–8 MHz (fails at exactly 1 MHz, not investigated) |
| GY-521 (MPU-6050) | **I2C6** (own bus, `dtoverlay=i2c6` in config.txt) | SDA GPIO22/15, SCL GPIO23/16. VCC pin 1 (3.3 V), GND pin 6 | **0x68** (AD0 low), `/dev/i2c-6`. Relies on the breakout's own pull-ups (3.3 V). Moved off I2C1 on Nov 25, 2026 so it never shares wires with the camera |
| Passive buzzer **module** (3 pins: VCC / I/O / GND) | Hardware PWM0 | I/O → GPIO18 / pin 12. VCC 3.3 V, GND pin 14 | The module has its own transistor and sounds when I/O is **low** (active-low). On 5 V it was quiet; 3.3 V is loudest. Loudest near 4.5 kHz. Needs `dtoverlay=pwm,pin=18,func=2` |
| Cancel button | GPIO input | GPIO26 / pin 37 to GND (pin 39), internal pull-up. Moved from GPIO17 / pin 11 on Nov 26, 2026 | Debounce in software (~30 ms) |
| Power bank | USB-C into the Pi | — | Must supply 5.1 V at 3 A |

The camera (0x30) has I2C1 to itself; the IMU (0x68) is on I2C6.

---

## 4. Software architecture

```
                ┌────────────┐   frames    ┌──────────────┐  Detection{cls,box,zone,side}
 ArduCAM (SPI) ─► CameraDrv  ├────────────►  VisionPipe   ├──────────┐
                └─────┬──────┘             └──────────────┘          │
                      │ heartbeat                                    ▼
 MPU-6050 (I2C)─► ImuDrv ──► FallStateMachine ──── events ──►  AlertManager ──► Buzzer (PWM)
                      │                  ▲                            │
 Button (GPIO) ─► ButtonDrv ─ presses ───┘                            ├──► Notifier (Telegram)
                      │                                               │
                      └──────── heartbeats ──► FaultMonitor ──────────┘
                                                 (+ battery/runtime, network)
                                    Logger (stdout/journald, timestamps for tests)
```

**Suggested repo layout:**
```
/CMakeLists.txt
/config/cane.example.toml      # committed template
/config/cane.toml              # real secrets — in .gitignore, NEVER commit
/src/main.cpp
/src/drivers/{camera_arducam, imu_mpu6050, buzzer_pwm, button}.{h,cpp}
/src/vision/{pipeline, person_detector, distance}.{h,cpp}
/src/fall/fall_state_machine.{h,cpp}
/src/alert/{alert_manager, tones}.{h,cpp}
/src/net/telegram_notifier.{h,cpp}
/src/monitor/{fault_monitor, battery}.{h,cpp}
/src/util/{logger, config, clock}.{h,cpp}
/tests/                        # unit tests (state machine, zone logic, tone arbitration)
/tools/                        # calibration + test-harness programs (see §8)
/systemd/smartcane.service
```

**Libraries (suggested, confirm availability on the Pi's OS version):**
- I2C / SPI: Linux `i2c-dev` and `spidev` directly. ArduCAM's own RPi C examples depend on **wiringPi (deprecated)**, so port their register sequences instead of linking wiringPi.
- GPIO / PWM: `libgpiod` for the button, `lgpio` or the sysfs/`pwmchip` interface for hardware PWM on GPIO18.
- Vision: OpenCV 4 (C++). Use `cv::imdecode` for the ArduCAM JPEGs and `cv::dnn` or OpenCV's HOG people detector.
- HTTPS: `libcurl`.
- Config: any small TOML/INI parser (e.g. toml++), or a simple key=value reader.
- Threads: `std::thread` with one thread per driver and lock-protected queues or atomics into the AlertManager.

---

## 5. Module specs

### 5.1 Camera driver (ArduCAM Mini 2MP)
- Init the OV2640 over I2C (0x30), configure for **JPEG at 320×240**, and read FIFO frames over SPI.
- Target ≥ 5 fps sustained for 10 min without a hang (Inv-7 pass criterion). Log fps.
- Publish a **heartbeat** per frame. Treat no frame for 1 s as a fault (see §5.7).

### 5.2 Vision pipeline
1. Decode JPEG → `cv::Mat` (grayscale is fine for HOG).
2. **People detector first (required).** It must leave the alert path inside the latency budget (§6). Log the processing time **P** for every frame.
3. **Distance from bounding-box height** (pinhole model):

   d ≈ f_px · H_real / h_px

   - `H_real` = assumed real height per class (person ≈ 1.7 m, config value).
   - `f_px` = focal length in pixels, **calibrated** with `tools/calibrate_distance` (person at a tape-measured 1.0 m and 2.0 m).
4. **Zone** from d: **Far 1.5–2.0 m**, **Mid 0.75–1.5 m**, **Near < 0.75 m**. Ignore anything beyond 2.0 m. Add ~10 cm hysteresis so zones don't flicker.
5. **Side** from the box's horizontal centre: left third = LEFT, right third = RIGHT, middle = CENTRE.
6. **False-alert filter (RTM-3):** only raise an obstacle event after the detection persists for N consecutive frames (start with N = 2) and keep the latency budget.
7. Report the **closest** detection only.
8. Stretch goals (after people work): generic obstacles (no known size, so distance is unreliable; see open issues), then stairs, curbs and crosswalks.

### 5.3 IMU driver (MPU-6050)
- Wake the chip, set the accel range to **±16 g** and a suitable gyro range, and sample at about 100 Hz.
- Three failed I2C reads in a row = IMU fault.
- Note: the team already has initial IMU code on GitHub. Reuse or port it rather than starting over.

### 5.4 Fall state machine (EDR-4)
```
NORMAL ──(|a| > IMPACT_G)──► IMPACT ──(stillness for STILL_S)──► PROMPT (15 s window, prompt tone)
   ▲                           │                                     │            │
   │                    (motion resumes → false trigger)      3 presses in window  window expires
   └───────────────────────────┘                                     │            ▼
   ▲                                                               CANCELLED     ALARM (local alarm + Telegram)
   └──────────────────────────────────────────────────────────────────┘           │
                                                    user acknowledges / reset ────┘
```
- `IMPACT_G`, `STILL_S` and the stillness thresholds (accel ≈ 1 g, low gyro rate) are **placeholders set by Inv-2**. Put them in config, not in the code.
- Presses are counted **anywhere** in the 15 s window. 3 or more cancel.
- In ALARM: keep the local alarm going, send the Telegram message, and **retry every 5 s** until it's delivered (RTM-11: delivered within 30 s of the window ending when a network is available).

### 5.5 Alert manager and tone vocabulary
One owner of the buzzer. It arbitrates by **priority** (highest wins):

| Priority | Event | Pattern (starting values, tune in Inv-5) |
|---|---|---|
| 1 | Fall ALARM | Loud alternating two-tone siren, continuous |
| 2 | Fall PROMPT (window open) | Distinct slow repeating chirp |
| 3 | Fault (any) | Distinct fault pattern (e.g. 3 low beeps, repeat every few s) |
| 4 | Low battery | Distinct pattern, at least 15 min before shutdown |
| 5 | Obstacle **Near** | Continuous tone |
| 6 | Obstacle **Mid** | 5 beeps/s |
| 7 | Obstacle **Far** | 2 beeps/s |
| — | Side | Pitch: LEFT 1.5 kHz, CENTRE 4.5 kHz, RIGHT 5.5 kHz (picked by ear on Nov 25, 2026; the current buzzer module is loudest near 4.5 kHz and faint at 2–2.5 kHz). Still to be confirmed in Inv-5: high pitches fade first with age-related hearing loss |
| — | Ready | Rising tune when boot checks pass |
| — | No network | Short tone at each failed connectivity check |

The first obstacle beep must start within **200 ms** of the obstacle entering range (RTM-5).

### 5.6 Telegram notifier
- `POST https://api.telegram.org/bot<TOKEN>/sendMessage` with `chat_id` and text via libcurl, with a timeout of about 5 s.
- The token, chat ID(s), and Wi-Fi details live **only** in `config/cane.toml` (gitignored).
- Message text only. **No images, ever.** Example: `"Smart cane: possible fall detected at 14:32, not cancelled. Please check on <name>."`
- Check connectivity every 60 s and again when an alert is due.

### 5.7 Fault monitor (EDR-9, RTM-12)
| Fault | Detection | Action |
|---|---|---|
| Camera hang / unplugged | No frame for 1 s | **Fault tone within 2 s** (RTM-12). Keep trying to restart the camera. Obstacle warning is off, so the cane is a plain cane |
| IMU lost | 3 failed I2C reads in a row | Fault tone. Fall detection off |
| No network | Connectivity check fails | Short no-network tone. Alerts queue and retry every 5 s |
| Low battery | Run-time counter reaches 80% of the shortest measured runtime (Inv-4) | Low-battery pattern |
| Under-voltage | `vcgencmd get_throttled` bit 0 (or read the firmware mailbox) | Low-battery pattern, then **safe shutdown** |
| Crash / freeze | systemd `Restart=always` plus a watchdog | Ready tone when the program is back |
| Booting (~30 s) | — | Ready tone only after all self-checks pass |

> Note: EDR-9 said "fault tone if the camera isn't back within 5 s", but RTM-12 requires 2 s. With no HC-SR04 fallback, **use 2 s**.

### 5.8 Battery and runtime
- Persist the run-time counter to disk (write rarely, say once a minute, to spare the SD card).
- The user resets the counter after charging. **The reset gesture is not decided yet** (e.g. long-press the button at boot; see open issues).
- Treat SD corruption on sudden power loss as a real risk. Do a safe shutdown on under-voltage, and consider a read-only root filesystem later.

---

## 6. Timing budget (RTM-5: alert within 200 ms)

| Step | Budget |
|---|---|
| Wait for the next frame at 10 fps | 0–100 ms |
| SPI transfer (~10 kB JPEG at 8 MHz) | ~10 ms |
| Decode + detect + distance (**P**) | **must be < 89 ms** |
| Buzzer start | ~1 ms |
| **Worst case** | **111 ms + P ≤ 200 ms** |

⚠️ Person detection on a Pi 4 CPU can easily exceed 89 ms. Measure P from day one. Ways to cut it: lower the detector input size, skip frames for detection while tracking in between, or use a lighter model. If P can't fit, raise it with the team, because RTM-5 then needs revisiting.

---

## 7. Requirements quick reference

| RTM | Requirement | Test |
|---|---|---|
| 1 | Detect obstacle at ≥ 2 m in ≥ 90% of trials (27/30) | T-01 |
| 2 | Reported zone within ~20 cm at 0.5/1.0/1.5/2.0 m | T-02 |
| 3 | ≤ 1 false obstacle alert per 5 min of walking | T-03 |
| 4 | RTM-1 holds across 3 obstacle types × 2 lighting levels | T-04 |
| 5 | Alert within 200 ms in ≥ 95% of 30 trials | T-05 |
| 6 | 3 distance zones distinguishable (≥ 80%) | T-06 |
| 7 | Side identifiable (≥ 17/20) | T-07 |
| 8 | ≥ 18/20 staged falls detected (forward/back/sideways) | T-08 |
| 9 | ≤ 1 false fall alarm per hour of normal activity | T-09 |
| 10 | Cancel works in all trials (15 s, 3 presses) | T-10 |
| 11 | Contact message within 30 s after the window ends | T-11 |
| 12 | Camera failure indicated within 2 s | T-12 |
| 13 | Device and manual state it's a student prototype with limits | T-13 (no code) |
| 14 | Battery runtime (**target is an open issue: 2 h or 4 h**) | T-14 |
| 15 | Safe and private: no image storage, no secrets in git | T-15 |

---

## 8. Test support Claude Code should build

Every requirement needs evidence, so the code must make testing easy:
- **Structured logs** (stdout → journald) with monotonic timestamps for: frame captured, detection done (P), zone/side decided, tone started, fall state changes, button presses, Telegram send/ack, faults.
- `tools/latency_probe`: logs obstacle-in-range → tone-start deltas (T-05 / Inv-6).
- `tools/imu_logger`: logs raw accel/gyro to CSV for Inv-2 threshold tuning.
- `tools/calibrate_distance`: computes `f_px` from a person at known distances.
- `tools/tone_demo`: plays every pattern for Inv-5 blindfold trials.
- A `--simulate` flag or fake drivers (fake IMU stream, fake detections) so the state machine and alert logic can be unit-tested off the Pi.

---

## 9. Open issues (don't silently decide these; flag them)

1. **Battery runtime target:** 4 h (RTM-14) or 2 h (EDR-6 / Inv-4)? The team hasn't decided.
2. **Generic-obstacle distance:** bounding-box size needs a known real height. Unknown objects have none, so RTM-2's ±20 cm only holds for people for now.
3. **RTM-5 rationale conflict:** it says alerts shouldn't depend on hearing, but the only actuator is a buzzer. Document this as a residual risk. Deafblind users aren't served.
4. **Detection compute budget** (P < 89 ms) has not been measured yet.
5. **Run-time counter reset gesture** has not been designed yet.
6. **Fall thresholds** wait on Inv-2 data.
7. **Pin map** has not been verified against the real wiring.
8. Portfolio Sections 4 and 7 still describe a vibration motor, a Li-ion pack with an ADC, and crosswalk validation. Update them for CP3.

---

## 10. Rules for Claude Code
- Write C++17 that builds with `cmake` on Raspberry Pi OS (64-bit). Keep hardware access behind driver interfaces so the logic can be unit-tested on a laptop.
- **Never** write camera frames to disk or the network. **Never** commit `config/cane.toml`, tokens, or Wi-Fi passwords.
  - Exception (Nov 23, 2026): `tools/cam_view` may save or stream frames for **bench testing only**. It must stay a separate tool, never linked into `smartcane`, and images must never be committed (`*.jpg` is gitignored).
- Put every tunable (thresholds, zone edges, pitches, timings, `H_real`, `f_px`) in config, not in the code.
- Don't add new hardware or change a locked decision (§2) without asking.
- The team is new to git workflows. Use small commits with clear messages, and a feature branch per module.

---

## 11. Current state (updated Dec 2, 2026)

So a teammate (or their Claude) can pick up where we left off. Wi-Fi names, passwords and SSH keys are deliberately **not** here.

**Done and tested on the Pi** (branch `feature/vision`, on top of `feature/runtime`, which includes `main` and `feature/test-tools`):
| Part | Code | How to test |
|---|---|---|
| Camera | `src/drivers/camera_arducam.*`, `ov2640_regs.h` (ArduCAM MIT tables) | `./build/cam_check` (I2C chip ID 0x2642 + SPI read-back), `./build/cam_view` (bench MJPEG on :8080) |
| IMU | `src/drivers/imu_mpu6050.*` on `/dev/i2c-6` | `/usr/sbin/i2cdetect -y 6` shows 68, then `./build/imu_logger --live` (or `> imu.csv`) |
| Buzzer + tones | `src/drivers/buzzer_pwm.*`, `src/alert/tones.*` | `./build/tone_demo` (or `tone_demo sides far mid near`) |
| Button | `src/drivers/button.*` (GPIO char device, kernel debounce; press vs 3 s hold from `pushbutton.cpp`) | `gpiomon --bias=pull-up --debounce-period=30ms --edges=both GPIO26` (stop `smartcane` first) |
| **Full runtime** | `src/main.cpp`, `src/fall/fall_state_machine.*`, `src/alert/alert_manager.*`, `src/net/telegram_notifier.*`, `src/util/{config,log}.*` | `./build/smartcane` (reads `config/cane.toml`; defaults if missing). One log line per event: `STATE`, `BUTTON`, `FAULT`, `TELEGRAM`, `NETWORK`, `POWER` |
| **Obstacle vision** | `src/vision/{pipeline,person_detector,obstacle_logic}.*`, burst FIFO reads in `camera_arducam.cpp` | `./build/calibrate_distance` (live boxes, distance, side, P; numbers only). `./build/smartcane` logs `FRAME` (P per frame) and `OBSTACLE zone side distance` |
| Unit tests | `tests/` | `ctest --test-dir build` (also runs on a laptop) |

**Build on the Pi:** `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4`

**Pi setup** (fresh Raspberry Pi OS Trixie): enable I2C and SPI (`sudo raspi-config nonint do_i2c 0`, `do_spi 0`), and add to `/boot/firmware/config.txt`:
```
dtoverlay=pwm,pin=18,func=2
dtoverlay=i2c6
```
Packages: `cmake g++ i2c-tools gpiod curl libopencv-dev opencv-data` (OpenCV is big: ~1 GB over a hotspot is slow, use home Wi-Fi). Without OpenCV, `smartcane` still builds, minus obstacle warning.

**Obstacle model** (not in git, `models/` is gitignored): download OpenCV's official NanoDet-Plus file (3,800,954 bytes) on the Pi:
```
mkdir -p ~/smartcane/models && curl -L -o ~/smartcane/models/nanodet_2022nov.onnx https://github.com/opencv/opencv_zoo/raw/main/models/object_detection_nanodet/object_detection_nanodet_2022nov.onnx
```
 Copy `config/cane.example.toml` to `config/cane.toml` (gitignored) and fill in Telegram. The Pi's hostname is `smartcane`.

**How the runtime works:** one 100 Hz loop reads the IMU and button and drives `FallStateMachine`. `AlertManager` (own thread) owns the buzzer and plays the highest-priority alert. `TelegramNotifier` (own thread) sends through the `curl` program with the token on stdin (no libcurl needed), retrying every 5 s. The teammates' Arduino-style logic in `firmware/cane_main/` (evaluation-period averages, stationary window, fall test, impact switch, push button) was ported into `FallStateMachine` and `ButtonClassifier`; `firmware/` is kept as their reference.

**State flow** (`src/fall/fall_state_machine.h`): INITIALIZATION → EVALUATION_PERIOD (baseline pitch/roll/peak |a|, 1 s) → NORMAL_WALKING ⇄ STATIONARY → MID_FALL (free fall or |a| above baseline peak + margin) → IMPACT (raw |a| > impact_g; also directly from walking/stationary) → STATIONARY_POST_IMPACT (still for still_ms) → EMERGENCY_TIMEOUT (15 s prompt, 3 presses anywhere cancel) → EMERGENCY (siren + Telegram, **3 s hold acknowledges**). Backward steps: MID_FALL with no impact in 1 s, motion after impact, cancel and acknowledge all return to NORMAL_WALKING. IMU lost → INITIALIZATION (fall detection off, retried every 1 s, then a new EVALUATION_PERIOD); an open prompt or alarm keeps running without the IMU.

**Decisions made in the runtime, for the team to confirm:**
- A **3 s hold** acknowledges a running alarm (CLAUDE.md §5.4 only says "user acknowledges / reset"). A short "acknowledged" Telegram follows.
- D-7 is implemented as written: presses count anywhere in the 15 s window. `pushbutton.cpp`'s quick-triple (400 ms gaps) is not used for cancelling.
- `stationary_range_g = 0.05` assumes the teammates' 0.05 was in g (their impact threshold was in m/s²).
- Under-voltage plays the low-battery pattern but does **not** shut down yet (needs root).

**How obstacle vision works:** a camera thread captures 320×240 JPEGs (burst reads, ~3 ms per frame), decodes them in memory (D-12), and runs the detector (`vision.detector`). Every detection is an obstacle; the closest one gives zone (Far/Mid/Near with 10 cm hysteresis) and side (thirds with a 6% dead band so the pitch doesn't flicker). An alert starts after 2 frames in a row and stops after 3 empty frames. No frame for 1 s = camera fault. Distance: people use the closer of height (1.7 m) and width (0.45 m) estimates; other objects assume `object_size_m` (0.5 m), so their distance is rough (open issue 2).

**Vision measurements (Dec 2, 2026):**
- The lens is narrow: **f_px = 606** at 320×240 (face 97 px wide at 1.0 m), about 30° across. At 1–2 m a person fills the frame, so whole-body/upper-body detectors fail: HOG 0/83 frames, upper body 0/83, face 66/83 (facing the camera only).
- **NanoDet** (default) found a plant/chair at ~1.3 m in 95/99 frames, from any angle, but takes **~174 ms per frame (~4.7 fps)**, over the 89 ms budget in §6. Alerts lag ~0.3–0.45 s, so **RTM-5 (200 ms) fails: raise with the team.** Its fixed 416×416 input can't be shrunk. `detector = "face"` is the fast fallback (15–40 ms) but only sees faces.
- **Team decision needed:** the team asked for obstacles in general, not people first. That changes D-5's order (people required, generic obstacles stretch).

**Not started yet (in rough order):** fix the IMU hang (a stuck I2C read on bus 6 freezes the main loop: no fall detection and no fault tone; move IMU reads to their own thread), Inv-2 tuning of `[fall]` (a cane tap above 2.5 g followed by standing still for 2 s will currently prompt), confirm side pitch stability by ear, run-time battery counter, `tools/latency_probe`, install `systemd/smartcane.service` on the Pi.

**Gotchas found on the bench:**
- The first IMU read after wake was all zeros (looks like free fall). `init()` now waits 100 ms.
- At rest |a| reads 0.87–1.02 g depending on orientation, and gyro bias is about +1.4/−1.5/−3.4 °/s. Per-axis offset calibration is needed before Inv-2 thresholds mean anything.
- The OV2640 talks SCCB: register reads are a write then a separate read (no repeated start).
- Burst FIFO reads (0x3C) work on this board with **no dummy byte**, in 4095-byte chunks (spidev's 4096-byte buffer), checked against byte-by-byte reads of the same frame. A 320×240 frame is ~3 KB and reads in ~3 ms at 8 MHz.
- The buzzer module is active-low, and GPIO18 rests low after boot. `BuzzerPwm` now holds the pin high (100% duty) when silent; until a program has run once after boot, the pin is low.
- `vcgencmd get_throttled` must read `0x0`. `0x50000` means it was under-voltage at some point since boot. Laptop USB and 3×AA packs can't power the Pi 4; use a wall charger or a 5 V / 3 A power bank.
- `i2cdetect` is at `/usr/sbin/i2cdetect` (not on a plain SSH PATH).
