// Finds obstacles in a colour frame. Detector types (vision.detector in config/cane.toml):
//   "nanodet"    NanoDet-Plus neural network (OpenCV model zoo, models/nanodet_2022nov.onnx, 3.8 MB). The default:
//                finds 80 everyday object types (person, chair, bench, bicycle, car, potted plant, ...) from any
//                angle. Every detection counts as an obstacle. ~170 ms per frame on the Pi 4 (input fixed at
//                416x416), which is over the 89 ms budget in CLAUDE.md 6: raise with the team (RTM-5).
//   "face"       Haar frontal-face cascade. Fast (~15-40 ms) but only people facing the camera. This lens is
//                narrow (~30 deg across, f_px ~606 at 320x240), so at 1-2 m a person fills the frame and only
//                a face fits. Measured Dec 2, 2026 at ~1.5 m: face 66/83 frames, upper body 0/83, HOG 0/83.
//   "upperbody"  Haar cascade for head + shoulders (needs a wider lens).
//   "hog"        OpenCV's HOG people detector, whole bodies only (needs a wider lens or more distance).
#pragma once
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "vision/obstacle_logic.h"

struct DetectorConfig {
    std::string type = "nanodet";
    std::string model = "models/nanodet_2022nov.onnx";  // nanodet only
    float min_score = 0.35f;                             // nanodet only: OpenCV zoo default
    std::string cascade = "/usr/share/opencv4/haarcascades/haarcascade_frontalface_default.xml";
    double scale = 1.1;      // cascades/hog: image pyramid step, bigger is faster but misses more
    int min_neighbors = 4;   // cascades: higher = fewer false boxes
    int min_size_px = 20;    // cascades: smallest box searched
};

class PersonDetector {
public:
    bool init(const DetectorConfig& c);  // false if the model or cascade file can't be loaded
    std::vector<Box> detect(const cv::Mat& bgr);
    const std::string& error() const { return error_; }

private:
    std::vector<Box> detect_nanodet(const cv::Mat& bgr);

    struct Impl;
    std::shared_ptr<Impl> impl_;
    DetectorConfig c_;
    std::string error_;
};
