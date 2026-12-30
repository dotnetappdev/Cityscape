// The amusement park: what stands still, and the shape of what moves.
#pragma once

#include "math/rng.h"
#include "render/mesh.h"

#include <vector>

namespace cityscape::funfair {

// A closed rollercoaster track with the speed worked out from its height, so
// the train races through the dips and creeps over the top.
struct Track {
    struct Point { Vec3 at, along, up; float speed = 1; float when = 0; };
    std::vector<Point> points;                 // evenly spaced
    float step = 0, length = 0, lap = 0;       // lap in seconds, not counting the station stop
    static constexpr float kStop = 9.0f;       // seconds loading
    Point at(float distance) const;
    float distanceAt(float seconds) const;     // from the start of a lap
};
const Track& track(int which = 0);             // 0 steel with a loop, 1 the big wooden one

struct Layout {
    bool coaster = false, tower = false, slide = false, dodgems = false;
    Vec3 wheel, carousel, swing, drop, helter, cars;
    float wheelRadius = 1.8f;
};
Layout layout(bool big);
inline constexpr float kFront = 1.5f;          // how much further forward the rides stand in the coaster park
inline float hub(const Layout& l) { return l.wheelRadius + 0.62f; }

void park(MeshBuilder& mb, const Vec3& foot, bool big, Rng& rng, bool wooden = false);

// Moving parts. Riders sit on seats given in each part's own frame.
void coasterCar(MeshBuilder& mb, bool front);
void wheelFrame(MeshBuilder& mb, float radius);
void gondola(MeshBuilder& mb, const Color& paint);
void carouselTop(MeshBuilder& mb);
void horse(MeshBuilder& mb, const Color& coat, const Color& saddle);
void dropRing(MeshBuilder& mb);
void swingTop(MeshBuilder& mb);
void chair(MeshBuilder& mb);
void dodgem(MeshBuilder& mb, const Color& paint);
Vec3 slideAt(float t);                         // down the helter-skelter, 0 top to 1 bottom

inline constexpr float kDropHeight = 4.3f;
} // namespace cityscape::funfair
