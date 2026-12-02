// Calibrates f_px for the distance model (CLAUDE.md 5.2) and doubles as a live readout of what the
// detector sees. Frames stay in memory; only numbers are printed (D-12).
//   ./build/calibrate_distance                    live: one line per frame with boxes, distance and P
//   ./build/calibrate_distance --distance 1.0     stand a person at a tape-measured 1.0 m, then 2.0 m;
//                                                 prints the f_px to put in config/cane.toml [vision]
// Reads the [vision] settings from config/cane.toml (or --config path). Stop smartcane first: it owns the camera.
#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <opencv2/imgcodecs.hpp>

#include "drivers/camera_arducam.h"
#include "util/config.h"
#include "vision/obstacle_logic.h"
#include "vision/person_detector.h"

namespace {
volatile std::sig_atomic_t stop = 0;
uint64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

int main(int argc, char** argv) {
    std::string config_path = "config/cane.toml";
    double known_m = 0;
    int want = 30;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--config") && i + 1 < argc) config_path = argv[++i];
        else if (!std::strcmp(argv[i], "--distance") && i + 1 < argc) known_m = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) want = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "usage: calibrate_distance [--distance M] [--frames N] [--config path]\n");
            return 2;
        }
    }
    Config cfg;
    cfg.load(config_path);
    VisionConfig v;
    v.f_px = cfg.num("vision.f_px", v.f_px);
    v.person_height_m = cfg.num("vision.person_height_m", v.person_height_m);
    v.person_width_m = cfg.num("vision.person_width_m", v.person_width_m);
    DetectorConfig d;
    d.type = cfg.str("vision.detector", d.type);
    d.cascade = cfg.str("vision.cascade", d.cascade);
    d.model = cfg.str("vision.model", d.model);
    d.min_score = cfg.num("vision.min_score", d.min_score);
    v.object_size_m = cfg.num("vision.object_size_m", v.object_size_m);
    d.scale = cfg.num("vision.scale", d.scale);
    d.min_neighbors = cfg.integer("vision.min_neighbors", d.min_neighbors);
    d.min_size_px = cfg.integer("vision.min_size_px", d.min_size_px);
    v.width_only = d.type == "face" || d.type == "upperbody" || d.type == "cascade";

    PersonDetector det;
    if (!det.init(d)) {
        std::fprintf(stderr, "calibrate_distance: %s\n", det.error().c_str());
        return 1;
    }
    ArduCam cam;
    if (!cam.init(static_cast<uint32_t>(cfg.integer("vision.spi_hz", 8000000)), false)) return 1;
    std::signal(SIGINT, [](int) { stop = 1; });
    std::printf("detector=%s f_px=%.0f  (Ctrl+C to stop)\n", d.type.c_str(), v.f_px);

    std::vector<double> sizes;  // box width (upper body) or height (hog) of the biggest box per frame
    std::vector<uint8_t> jpeg;
    long frames = 0;
    const uint64_t start = now_ms();
    while (!stop && (known_m <= 0 || static_cast<int>(sizes.size()) < want)) {
        if (!cam.capture(jpeg)) continue;
        const uint64_t t1 = now_ms();
        cv::Mat gray = cv::imdecode(jpeg, cv::IMREAD_COLOR);
        if (gray.empty()) continue;
        std::vector<Box> boxes = det.detect(gray);
        const uint64_t t2 = now_ms();
        ++frames;
        std::printf("frame %ld  P=%llu ms  %.1f fps  people=%zu", frames, (unsigned long long)(t2 - t1),
                    frames * 1000.0 / std::max<uint64_t>(1, t2 - start), boxes.size());
        if (!boxes.empty()) {
            const Box& b = *std::max_element(boxes.begin(), boxes.end(),
                                             [](const Box& a, const Box& c) { return a.w * a.h < c.w * c.h; });
            std::printf("  biggest x=%d y=%d w=%d h=%d  -> %.2f m %s", b.x, b.y, b.w, b.h,
                        person_distance_m(b, gray.cols, gray.rows, v), to_string(side_of(b, gray.cols)));
            sizes.push_back(v.width_only ? b.w : b.h);
        }
        std::printf("\n");
    }
    if (known_m > 0 && !sizes.empty()) {
        std::sort(sizes.begin(), sizes.end());
        const double median = sizes[sizes.size() / 2];
        const double real = v.width_only ? v.person_width_m : v.person_height_m;
        std::printf("\nAt %.2f m: median box %s = %.0f px over %zu frames\n", known_m, v.width_only ? "width" : "height",
                    median, sizes.size());
        std::printf("f_px = %.0f   (put the average of your 1.0 m and 2.0 m results in config/cane.toml as vision.f_px)\n",
                    median * known_m / real);
    }
    return 0;
}
