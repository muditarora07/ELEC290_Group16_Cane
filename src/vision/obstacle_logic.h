// Turns detector boxes into what the user hears (CLAUDE.md 5.2): distance, zone, side, and a persistence
// filter against one-frame false alerts (RTM-3). Pure logic, no OpenCV, so it is unit-tested on a laptop.
#pragma once
#include <optional>

enum class Zone { None, Far, Mid, Near };
enum class Side { Left, Centre, Right };

const char* to_string(Zone z);
const char* to_string(Side s);

struct Box {
    int x = 0, y = 0, w = 0, h = 0;  // pixels, top-left origin
    int cls = -1;                    // NanoDet COCO class (0 = person, >0 = other object); -1 = cascade/HOG person
};

struct VisionConfig {
    float f_px = 606.0f;             // focal length in pixels at 320x240, measured Dec 2, 2026 with a face at 1.0 m
    float person_height_m = 1.7f;    // H_real
    float person_width_m = 0.16f;    // real width of a person box (face ~0.16 m, body ~0.45 m); if cut off, or always if width_only
    float object_size_m = 0.5f;      // assumed size of a non-person object (no known size: rough distance, CLAUDE.md open issue 2)
    bool width_only = false;         // true for face/upper-body boxes: their height is not the person's height
    float far_m = 2.0f;              // ignore anything beyond this
    float mid_m = 1.5f;
    float near_m = 0.75f;
    float hysteresis_m = 0.10f;      // so zones don't flicker at an edge
    float side_band = 0.06f;         // side keeps its pitch until the box centre is this far (fraction of width) past a third
    int persist_frames = 2;          // N consecutive frames before an alert starts (RTM-3)
    int clear_frames = 2;            // frames without a person before the alert stops
};

// Pinhole model, d = f_px * H_real / h_px. When a person is close the frame cuts off their head or feet,
// so the box is shorter than the person and height would overestimate the distance; then use the width.
// Other objects (cls > 0) have no known size, so their bigger box side is taken as object_size_m.
float person_distance_m(const Box& b, int frame_w, int frame_h, const VisionConfig& c);

Zone classify_zone(float d_m, Zone previous, const VisionConfig& c);
Side side_of(const Box& b, int frame_w);  // thirds of the frame
// Same, but sticks to `previous` until the centre is `band` past the boundary, so an object sitting on
// a third line doesn't flip the pitch every frame (seen Dec 2, 2026: CENTRE/RIGHT ~4x a second).
Side side_of(const Box& b, int frame_w, std::optional<Side> previous, float band);

struct Obstacle {
    Zone zone = Zone::None;
    Side side = Side::Centre;
    float distance_m = 0;
};

// Feed one result per frame (the closest person, or nothing). Reports an obstacle only once it has been
// seen in persist_frames frames in a row, and clears it after clear_frames empty frames.
class ObstacleTracker {
public:
    explicit ObstacleTracker(VisionConfig c) : c_(c) {}
    Obstacle update(std::optional<Obstacle> seen);  // seen.zone is ignored; it is recomputed with hysteresis

private:
    VisionConfig c_;
    Obstacle current_;
    int hits_ = 0, misses_ = 0;
};
