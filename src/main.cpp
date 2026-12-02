// ELEC 290 Group 16 - smart walking cane: the full runtime.
//   ./build/smartcane                         uses config/cane.toml (defaults if it's missing)
//   ./build/smartcane --config /path/to.toml
//
// One 100 Hz loop reads the IMU and the button and drives the fall state machine. The buzzer and Telegram
// each have their own thread, so a slow network or a long tone never delays fall detection.
// Faults never stop the program (CLAUDE.md 5.7): a missing part plays the fault tone and the rest keeps working.
#include <signal.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "alert/alert_manager.h"
#include "alert/tones.h"
#include "drivers/buzzer_pwm.h"
#include "drivers/button.h"
#include "drivers/imu_mpu6050.h"
#include "fall/fall_state_machine.h"
#include "net/telegram_notifier.h"
#include "util/config.h"
#include "util/log.h"
#ifdef HAVE_OPENCV
#include <memory>

#include "vision/pipeline.h"
#endif

namespace {

volatile std::sig_atomic_t g_stop = 0;

FallConfig fall_config(const Config& c) {
    FallConfig f;
    f.evaluation_ms = c.integer("fall.evaluation_ms", f.evaluation_ms);
    f.filter_size = c.integer("fall.filter_size", f.filter_size);
    f.stationary_window_ms = c.integer("fall.stationary_window_ms", f.stationary_window_ms);
    f.stationary_range_g = c.num("fall.stationary_range_g", f.stationary_range_g);
    f.midfall_margin_g = c.num("fall.midfall_margin_g", f.midfall_margin_g);
    f.freefall_g = c.num("fall.freefall_g", f.freefall_g);
    f.midfall_timeout_ms = c.integer("fall.midfall_timeout_ms", f.midfall_timeout_ms);
    f.impact_g = c.num("fall.impact_g", f.impact_g);
    f.impact_settle_ms = c.integer("fall.impact_settle_ms", f.impact_settle_ms);
    f.still_ms = c.integer("fall.still_ms", f.still_ms);
    f.still_range_g = c.num("fall.still_range_g", f.still_range_g);
    f.still_gyro_dps = c.num("fall.still_gyro_dps", f.still_gyro_dps);
    f.prompt_window_ms = c.integer("fall.prompt_window_ms", f.prompt_window_ms);
    f.cancel_presses = c.integer("fall.cancel_presses", f.cancel_presses);
    return f;
}

std::vector<std::string> split_list(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ','))
        if (item.find_first_not_of(' ') != std::string::npos) out.push_back(item.substr(item.find_first_not_of(' ')));
    return out;
}

// vcgencmd get_throttled bit 0 = under-voltage right now (CLAUDE.md 5.7). -1 if it can't be read.
int under_voltage_now() {
    FILE* p = popen("vcgencmd get_throttled 2>/dev/null", "r");
    if (!p) return -1;
    char buf[64] = {0};
    const bool got = std::fgets(buf, sizeof buf, p) != nullptr;
    pclose(p);
    const char* eq = got ? std::strchr(buf, '=') : nullptr;
    if (!eq) return -1;
    return static_cast<int>(std::strtoul(eq + 1, nullptr, 16) & 0x1);
}

std::string clock_hhmm() {
    std::time_t t = std::time(nullptr);
    char buf[8];
    std::strftime(buf, sizeof buf, "%H:%M", std::localtime(&t));
    return buf;
}

}  // namespace

int main(int argc, char** argv) {
    std::string config_path = "config/cane.toml";
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--config") == 0 && i + 1 < argc) config_path = argv[++i];

    struct sigaction sa {};
    sa.sa_handler = [](int) { g_stop = 1; };
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);  // systemctl stop
    std::signal(SIGPIPE, SIG_IGN);     // a curl that exits early must not kill us

    log_line("BOOT smartcane starting");
    Config cfg;
    if (cfg.load(config_path)) log_line("CONFIG loaded %s", config_path.c_str());
    else log_line("CONFIG %s not found, using built-in defaults (copy config/cane.example.toml)", config_path.c_str());
    for (const auto& e : cfg.errors) log_line("CONFIG error %s", e.c_str());

    // ---- buzzer + alerts
    TonePitches pitches;
    pitches.left = cfg.integer("buzzer.left_hz", pitches.left);
    pitches.centre = cfg.integer("buzzer.centre_hz", pitches.centre);
    pitches.right = cfg.integer("buzzer.right_hz", pitches.right);
    pitches.fault = cfg.integer("buzzer.fault_hz", pitches.fault);
    BuzzerPwm buzzer(cfg.flag("buzzer.active_low", true));
    const bool buzzer_ok = buzzer.init();
    if (!buzzer_ok) log_line("FAULT buzzer init failed (is dtoverlay=pwm,pin=18,func=2 in config.txt?)");
    AlertManager alerts(buzzer, pitches);
    alerts.start();

    // ---- Telegram
    const std::string user_name = cfg.str("telegram.user_name", "the cane user");
    TelegramNotifier telegram(cfg.str("telegram.token"), split_list(cfg.str("telegram.chat_ids")),
                              cfg.integer("network.check_s", 60), [&](bool ok) {
                                  static int last = -1;
                                  if (ok != last) log_line("NETWORK %s", ok ? "ok" : "down");
                                  last = ok;
                                  if (!ok) alerts.play_once(tones::no_network(pitches));
                              });
    if (!telegram.configured()) log_line("TELEGRAM not configured: alarms will sound locally only");
    telegram.start();

    // ---- fall state machine
    const FallConfig fall_cfg = fall_config(cfg);
    FallStateMachine fsm(fall_cfg, [&](SystemState from, SystemState to, const char* why) {
        log_line("STATE %s -> %s (%s)", to_string(from), to_string(to), why);
        alerts.set(Alert::FallPrompt, to == SystemState::EMERGENCY_TIMEOUT);
        alerts.set(Alert::FallAlarm, to == SystemState::EMERGENCY);
        if (to == SystemState::EMERGENCY)
            telegram.send("Smart cane: possible fall detected at " + clock_hhmm() + ", not cancelled. Please check on " +
                          user_name + ".");
        if (from == SystemState::EMERGENCY_TIMEOUT && to != SystemState::EMERGENCY)
            alerts.play_once(tones::cancelled(pitches));
        if (from == SystemState::EMERGENCY) {
            alerts.play_once(tones::cancelled(pitches));
            telegram.send("Smart cane: the fall alarm from earlier was acknowledged on the cane at " + clock_hhmm() + ".");
        }
    });

    // ---- button
    Button button(static_cast<unsigned>(cfg.integer("button.gpio", 26)), cfg.integer("button.debounce_ms", 30));
    ButtonClassifier classifier(cfg.integer("button.hold_ms", 3000));
    const bool button_ok = button.init();
    if (!button_ok) log_line("FAULT button init failed on GPIO%d: falls cannot be cancelled", cfg.integer("button.gpio", 26));

    // ---- IMU
    // Mpu6050 keeps the char*, so the string must outlive it.
    const std::string imu_bus = cfg.str("imu.bus", "/dev/i2c-6");
    Mpu6050 imu_dev(imu_bus.c_str());
    bool imu_ok = imu_dev.init();
    if (imu_ok) fsm.start(mono_ms());
    else log_line("FAULT imu init failed on %s, fall detection off, retrying every 1 s", imu_bus.c_str());

    // ---- camera + vision (obstacle warning). Without the camera the cane still works as a plain cane.
    bool camera_fault = false;
    auto update_fault = [&] { alerts.set(Alert::Fault, !buzzer_ok || !button_ok || !imu_ok || camera_fault); };
    const int frame_timeout_ms = cfg.integer("vision.frame_timeout_ms", 1000);  // RTM-12: fault tone within 2 s
#ifdef HAVE_OPENCV
    std::unique_ptr<VisionPipeline> vision;
    if (cfg.flag("vision.enabled", true)) {
        VisionConfig v;
        v.f_px = cfg.num("vision.f_px", v.f_px);
        v.person_height_m = cfg.num("vision.person_height_m", v.person_height_m);
        v.person_width_m = cfg.num("vision.person_width_m", v.person_width_m);
        v.far_m = cfg.num("vision.far_m", v.far_m);
        v.mid_m = cfg.num("vision.mid_m", v.mid_m);
        v.near_m = cfg.num("vision.near_m", v.near_m);
        v.hysteresis_m = cfg.num("vision.hysteresis_m", v.hysteresis_m);
        v.side_band = cfg.num("vision.side_band", v.side_band);
        v.persist_frames = cfg.integer("vision.persist_frames", v.persist_frames);
        v.clear_frames = cfg.integer("vision.clear_frames", v.clear_frames);
        DetectorConfig d;
        d.type = cfg.str("vision.detector", d.type);
        d.cascade = cfg.str("vision.cascade", d.cascade);
        d.model = cfg.str("vision.model", d.model);
        d.min_score = cfg.num("vision.min_score", d.min_score);
        v.object_size_m = cfg.num("vision.object_size_m", v.object_size_m);
        d.scale = cfg.num("vision.scale", d.scale);
        d.min_neighbors = cfg.integer("vision.min_neighbors", d.min_neighbors);
        d.min_size_px = cfg.integer("vision.min_size_px", d.min_size_px);
        // A face or upper-body box's height is not the person's height, so those use width only.
        v.width_only = d.type == "face" || d.type == "upperbody" || d.type == "cascade";
        vision = std::make_unique<VisionPipeline>(
            v, d, static_cast<uint32_t>(cfg.integer("vision.spi_hz", 8000000)), [&](const Obstacle& o) {
                const int hz = o.side == Side::Left ? pitches.left : o.side == Side::Right ? pitches.right : pitches.centre;
                const Alert a = o.zone == Zone::Near ? Alert::ObstacleNear
                              : o.zone == Zone::Mid  ? Alert::ObstacleMid
                              : o.zone == Zone::Far  ? Alert::ObstacleFar
                                                     : Alert::Count;
                alerts.set_obstacle(a, hz);
            });
        if (!vision->start()) {
            log_line("FAULT vision: %s", vision->error().c_str());
            vision.reset();
            camera_fault = true;
        }
    } else {
        log_line("VISION disabled in config");
    }
#else
    log_line("VISION not built: install libopencv-dev on the Pi and rebuild. Obstacle warning is off");
#endif
    const uint64_t vision_started = mono_ms();

    for (const auto& k : cfg.unused_keys()) log_line("CONFIG unknown key '%s' ignored (typo?)", k.c_str());
    update_fault();
    bool ready_played = false;

    using Clock = std::chrono::steady_clock;
    auto next = Clock::now();
    uint64_t last_imu_retry = mono_ms(), last_power_check = 0;
    int under_voltage = 0;
    ImuSample s;

    while (!g_stop) {
        next += std::chrono::milliseconds(10);  // 100 Hz, matches the IMU sample rate
        const uint64_t now = mono_ms();

        // IMU: read, or retry after a fault (CLAUDE.md 5.7: keep trying, fall detection off meanwhile).
        if (imu_ok) {
            if (imu_dev.read(s)) fsm.on_imu(s, now);
            else if (imu_dev.faulted()) {
                imu_ok = false;
                log_line("FAULT imu lost (3 failed reads in a row), fall detection off");
                fsm.imu_lost(now);
                update_fault();
            }
        } else if (now - last_imu_retry >= 1000) {
            last_imu_retry = now;
            if (imu_dev.init()) {
                imu_ok = true;
                log_line("RECOVERED imu back");
                fsm.start(now);
                update_fault();
                if (ready_played) alerts.play_once(tones::ready(pitches));
            }
        }

        // Button: debounced edges -> press / hold -> state machine.
        if (button_ok) {
            while (auto edge = button.next_edge()) {
                if (*edge) log_line("BUTTON down");
                if (auto e = classifier.on_edge(*edge, now)) {
                    fsm.on_button(*e, now);
                    if (fsm.state() == SystemState::EMERGENCY_TIMEOUT)
                        log_line("BUTTON press, cancel %d of %d", fsm.presses(), fall_cfg.cancel_presses);
                    else log_line("BUTTON press");
                }
            }
            if (auto e = classifier.tick(now)) {
                log_line("BUTTON hold");
                fsm.on_button(*e, now);
            }
        }

        fsm.tick(now);

#ifdef HAVE_OPENCV
        // Camera heartbeat (CLAUDE.md 5.7): no frame for frame_timeout_ms = fault, obstacle warning off.
        // The first frame gets a few seconds, since the camera needs ~1.2 s to start.
        if (vision) {
            const uint64_t last = vision->last_frame_ms();
            // `last` is stamped by the vision thread and can be a few ms newer than `now`: compare, don't subtract.
            const bool stale = last == 0 ? now > vision_started + 5000 : now > last + static_cast<uint64_t>(frame_timeout_ms);
            if (stale != camera_fault) {
                camera_fault = stale;
                if (stale) {
                    log_line("FAULT camera: no frame for %d ms, obstacle warning off (plain cane)", frame_timeout_ms);
                    alerts.set_obstacle(Alert::Count, 0);
                } else {
                    log_line("RECOVERED camera frames again");
                }
                update_fault();
            }
        }
        const bool vision_ready = !vision || vision->last_frame_ms() > 0;
#else
        const bool vision_ready = true;
        (void)vision_started;
        (void)frame_timeout_ms;
#endif

        // Ready tone once, only after every self-check passes (CLAUDE.md 5.7).
        if (!ready_played && buzzer_ok && button_ok && imu_ok && !camera_fault && vision_ready) {
            ready_played = true;
            alerts.play_once(tones::ready(pitches));
            log_line("READY all self-checks passed");
        }

        // Power: under-voltage now -> low-battery pattern. Every 5 s; vcgencmd is too slow for every loop.
        if (now - last_power_check >= 5000) {
            last_power_check = now;
            const int uv = under_voltage_now();
            if (uv >= 0 && uv != under_voltage) {
                log_line(uv ? "POWER under-voltage (use a 5 V / 3 A supply)" : "POWER ok");
                alerts.set(Alert::LowBattery, uv == 1);
                under_voltage = uv;
            }
        }

        std::this_thread::sleep_until(next);
        if (Clock::now() > next + std::chrono::milliseconds(100)) next = Clock::now();  // don't burst-catch-up after a stall
    }

    log_line("STOP shutting down");
#ifdef HAVE_OPENCV
    if (vision) vision->stop();  // before the alert manager, which it feeds
#endif
    telegram.stop();
    alerts.stop();  // leaves the buzzer silent
    return 0;
}
