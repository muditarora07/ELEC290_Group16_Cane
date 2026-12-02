#include "pipeline.h"

#include <chrono>
#include <optional>
#include <vector>

#include <opencv2/imgcodecs.hpp>

#include "drivers/camera_arducam.h"
#include "util/log.h"

bool VisionPipeline::start() {
    if (!detector_.init(d_)) return false;
    stop_ = false;
    thread_ = std::thread(&VisionPipeline::run, this);
    return true;
}

void VisionPipeline::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

void VisionPipeline::run() {
    std::optional<ArduCam> cam;
    ObstacleTracker tracker(v_);
    Obstacle last;
    std::vector<uint8_t> jpeg;
    long frames = 0;

    while (!stop_) {
        if (!cam) {
            cam.emplace();
            if (!cam->init(spi_hz_, false)) {  // 320x240
                cam.reset();
                log_line("CAMERA init failed, retrying in 1 s");
                for (int i = 0; i < 10 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            log_line("CAMERA ready");
        }

        const uint64_t t0 = mono_ms();
        if (!cam->capture(jpeg)) {
            log_line("CAMERA capture failed, restarting camera");
            cam.reset();
            continue;
        }
        const uint64_t t1 = mono_ms();
        cv::Mat gray = cv::imdecode(jpeg, cv::IMREAD_COLOR);  // colour for NanoDet; cascades convert
        if (gray.empty()) {
            log_line("CAMERA bad JPEG (%zu bytes), skipped", jpeg.size());
            continue;
        }
        const std::vector<Box> boxes = detector_.detect(gray);

        // Report the closest person only (CLAUDE.md 5.2 step 7).
        std::optional<Obstacle> closest;
        const std::optional<Side> prev_side = last.zone != Zone::None ? std::optional<Side>(last.side) : std::nullopt;
        for (const Box& b : boxes) {
            const float d = person_distance_m(b, gray.cols, gray.rows, v_);
            if (!closest || d < closest->distance_m)
                closest = Obstacle{Zone::None, side_of(b, gray.cols, prev_side, v_.side_band), d};
        }
        const Obstacle now = tracker.update(closest);
        const uint64_t t2 = mono_ms();
        last_frame_ms_ = t2;
        ++frames;

        // P = decode + detect + distance (CLAUDE.md 6 budget: < 89 ms). Logged every frame for Inv-6/T-05.
        log_line("FRAME n=%ld capture=%llums P=%llums people=%zu closest=%.2fm", frames,
                 (unsigned long long)(t1 - t0), (unsigned long long)(t2 - t1), boxes.size(),
                 closest ? closest->distance_m : 0.0f);
        if (now.zone != last.zone || (now.zone != Zone::None && now.side != last.side)) {
            log_line("OBSTACLE %s %s %.2fm", to_string(now.zone), to_string(now.side), now.distance_m);
            if (on_change_) on_change_(now);
        }
        last = now;
    }
}
