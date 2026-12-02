#include "obstacle_logic.h"

const char* to_string(Zone z) {
    switch (z) {
        case Zone::None: return "NONE";
        case Zone::Far: return "FAR";
        case Zone::Mid: return "MID";
        case Zone::Near: return "NEAR";
    }
    return "?";
}

const char* to_string(Side s) {
    switch (s) {
        case Side::Left: return "LEFT";
        case Side::Centre: return "CENTRE";
        case Side::Right: return "RIGHT";
    }
    return "?";
}

float person_distance_m(const Box& b, int /*frame_w*/, int frame_h, const VisionConfig& c) {
    if (b.cls > 0) {
        const int size = b.w > b.h ? b.w : b.h;
        return size > 0 ? c.f_px * c.object_size_m / size : 1e9f;
    }
    const bool clipped = b.y <= 1 || b.y + b.h >= frame_h - 1;
    if ((clipped || c.width_only) && b.w > 0) return c.f_px * c.person_width_m / b.w;
    if (b.h <= 0) return 1e9f;
    const float by_height = c.f_px * c.person_height_m / b.h;
    // A NanoDet "person" box is often only a torso or legs with this narrow lens, and then the full-height
    // model says "far away" when they are close (seen Dec 2, 2026: 131 px box -> 7.9 m). Take the closer of
    // the height and width estimates, so any error warns early instead of missing the person.
    if (b.cls == 0 && b.w > 0) {
        const float by_width = c.f_px * c.person_width_m / b.w;
        return by_width < by_height ? by_width : by_height;
    }
    return by_height;
}

namespace {
Zone plain_zone(float d, const VisionConfig& c) {
    if (d < c.near_m) return Zone::Near;
    if (d < c.mid_m) return Zone::Mid;
    if (d <= c.far_m) return Zone::Far;
    return Zone::None;
}
}  // namespace

Zone classify_zone(float d, Zone prev, const VisionConfig& c) {
    // Stay in the previous zone while d is within hysteresis_m of its edges.
    const float h = c.hysteresis_m;
    switch (prev) {
        case Zone::Near: if (d < c.near_m + h) return Zone::Near; break;
        case Zone::Mid: if (d >= c.near_m - h && d < c.mid_m + h) return Zone::Mid; break;
        case Zone::Far: if (d >= c.mid_m - h && d <= c.far_m + h) return Zone::Far; break;
        case Zone::None: break;  // enter Far right at far_m, or RTM-1 (detect at 2 m) would slip to 1.9 m
    }
    return plain_zone(d, c);
}

Side side_of(const Box& b, int frame_w) {
    const float cx = b.x + b.w / 2.0f;
    if (cx < frame_w / 3.0f) return Side::Left;
    if (cx > 2.0f * frame_w / 3.0f) return Side::Right;
    return Side::Centre;
}

Side side_of(const Box& b, int frame_w, std::optional<Side> previous, float band) {
    if (previous && frame_w > 0) {
        const float cx = (b.x + b.w / 2.0f) / frame_w;  // 0..1 across the frame
        switch (*previous) {
            case Side::Left: if (cx < 1.0f / 3 + band) return Side::Left; break;
            case Side::Centre: if (cx >= 1.0f / 3 - band && cx <= 2.0f / 3 + band) return Side::Centre; break;
            case Side::Right: if (cx > 2.0f / 3 - band) return Side::Right; break;
        }
    }
    return side_of(b, frame_w);
}

Obstacle ObstacleTracker::update(std::optional<Obstacle> seen) {
    Zone z = Zone::None;
    if (seen) z = classify_zone(seen->distance_m, current_.zone, c_);
    if (z == Zone::None) {
        hits_ = 0;
        if (current_.zone != Zone::None && ++misses_ >= c_.clear_frames) current_ = Obstacle{};
        return current_;
    }
    misses_ = 0;
    if (current_.zone != Zone::None || ++hits_ >= c_.persist_frames) {
        current_ = *seen;
        current_.zone = z;
    }
    return current_;
}
