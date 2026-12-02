// Camera -> person detector -> closest person -> distance/zone/side -> listener, on its own thread
// (CLAUDE.md 5.1-5.2). Frames live in memory only and are dropped after each loop (D-12): nothing is
// saved, logged or sent. If the camera stops, the thread keeps trying to restart it.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

#include "vision/obstacle_logic.h"
#include "vision/person_detector.h"

class VisionPipeline {
public:
    using Listener = std::function<void(const Obstacle&)>;  // called when zone or side changes

    VisionPipeline(VisionConfig v, DetectorConfig d, uint32_t spi_hz, Listener on_change)
        : v_(v), d_(d), spi_hz_(spi_hz), on_change_(std::move(on_change)) {}
    ~VisionPipeline() { stop(); }

    bool start();  // false if the detector can't load (bad config); camera problems are retried instead
    void stop();
    uint64_t last_frame_ms() const { return last_frame_ms_.load(); }  // heartbeat for the fault monitor
    const std::string& error() const { return detector_.error(); }

private:
    void run();

    VisionConfig v_;
    DetectorConfig d_;
    uint32_t spi_hz_;
    Listener on_change_;
    PersonDetector detector_;
    std::atomic<bool> stop_{false};
    std::atomic<uint64_t> last_frame_ms_{0};
    std::thread thread_;
};
