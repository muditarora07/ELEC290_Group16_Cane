// Distance, zones with hysteresis, side, and the persistence filter (CLAUDE.md 5.2).
#include <cassert>
#include <cmath>
#include <cstdio>

#include "vision/obstacle_logic.h"

static bool near_eq(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    VisionConfig c;  // fixed numbers so the test does not depend on the defaults
    c.f_px = 280;
    c.person_height_m = 1.7f;
    c.person_width_m = 0.45f;
    {   // Full body in frame: height model. 280 * 1.7 / 238 = 2.0 m
        assert(near_eq(person_distance_m({100, 2, 60, 236}, 320, 240, c), 280.0f * 1.7f / 236));
        // Cut off at the bottom: width model. 280 * 0.45 / 126 = 1.0 m
        assert(near_eq(person_distance_m({100, 40, 126, 200}, 320, 240, c), 1.0f));
        // Cut off at the top too
        assert(near_eq(person_distance_m({100, 0, 168, 240}, 320, 240, c), 0.75f));
        // NanoDet person not touching the edges: the closer of height (280*1.7/131 = 3.6 m) and width
        // (280*0.45/126 = 1.0 m) models
        Box torso{100, 50, 126, 131};
        torso.cls = 0;
        assert(near_eq(person_distance_m(torso, 320, 240, c), 1.0f));
        // Other objects: bigger side vs object_size_m. 280 * 0.5 / 140 = 1.0 m
        Box chair{100, 50, 80, 140};
        chair.cls = 56;
        VisionConfig o = c;
        o.object_size_m = 0.5f;
        assert(near_eq(person_distance_m(chair, 320, 240, o), 1.0f));
        // Upper-body detector: width always, even for a box well inside the frame
        VisionConfig u = c;
        u.width_only = true;
        assert(near_eq(person_distance_m({100, 50, 126, 100}, 320, 240, u), 1.0f));
    }
    {   // Zones and hysteresis.
        assert(classify_zone(2.5f, Zone::None, c) == Zone::None);
        assert(classify_zone(1.95f, Zone::None, c) == Zone::Far);  // RTM-1: in range at 2 m, no delay
        assert(classify_zone(1.8f, Zone::None, c) == Zone::Far);
        assert(classify_zone(1.0f, Zone::None, c) == Zone::Mid);
        assert(classify_zone(0.5f, Zone::None, c) == Zone::Near);
        assert(classify_zone(1.45f, Zone::Far, c) == Zone::Far);   // just past the edge: no flicker
        assert(classify_zone(1.35f, Zone::Far, c) == Zone::Mid);
        assert(classify_zone(0.8f, Zone::Near, c) == Zone::Near);
        assert(classify_zone(0.9f, Zone::Near, c) == Zone::Mid);
        assert(classify_zone(2.05f, Zone::Far, c) == Zone::Far);
        assert(classify_zone(2.2f, Zone::Far, c) == Zone::None);
    }
    {   // Side by thirds of a 320 px frame.
        assert(side_of({0, 0, 60, 100}, 320) == Side::Left);
        assert(side_of({130, 0, 60, 100}, 320) == Side::Centre);
        assert(side_of({260, 0, 60, 100}, 320) == Side::Right);
    }
    {   // Side dead band: an object on the CENTRE/RIGHT line (x = 213 of 320) keeps its side while it jitters.
        const float band = 0.06f;  // 19 px
        Box at_line{203, 0, 20, 50};   // centre 213
        Box a_bit_right{215, 0, 20, 50};  // centre 225, past the line but inside the band
        Box well_right{240, 0, 20, 50};   // centre 250, past the band
        assert(side_of(at_line, 320, Side::Centre, band) == Side::Centre);
        assert(side_of(a_bit_right, 320, Side::Centre, band) == Side::Centre);
        assert(side_of(well_right, 320, Side::Centre, band) == Side::Right);
        assert(side_of(at_line, 320, Side::Right, band) == Side::Right);  // and back the other way
        assert(side_of(Box{90, 0, 20, 50}, 320, Side::Right, band) == Side::Left);  // a big jump still moves
        assert(side_of(a_bit_right, 320, std::nullopt, band) == Side::Right);       // no history: plain thirds
    }
    {   // Persistence: one stray frame never alerts; two in a row do; two misses clear.
        ObstacleTracker t(c);
        Obstacle o;
        o.distance_m = 1.0f;
        o.side = Side::Left;
        assert(t.update(o).zone == Zone::None);
        assert(t.update(std::nullopt).zone == Zone::None);
        assert(t.update(o).zone == Zone::None);
        Obstacle r = t.update(o);
        assert(r.zone == Zone::Mid && r.side == Side::Left);
        o.distance_m = 0.5f;  // moves closer: zone updates at once
        assert(t.update(o).zone == Zone::Near);
        assert(t.update(std::nullopt).zone == Zone::Near);  // one dropped frame is ignored
        assert(t.update(o).zone == Zone::Near);
        assert(t.update(std::nullopt).zone == Zone::Near);
        assert(t.update(std::nullopt).zone == Zone::None);
        o.distance_m = 3.0f;  // out of range counts as nothing
        assert(t.update(o).zone == Zone::None && t.update(o).zone == Zone::None);
    }
    std::puts("test_obstacle_logic OK");
}
