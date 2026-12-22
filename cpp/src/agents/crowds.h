// ---------------------------------------------------------------------------
//  People who are there to be together: the audience in front of a stage and
//  the band on it, the queue outside, and knots of people in squares, parks
//  and markets.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "render/actor_batch.h"
#include "render/particles.h"
#include "sim/music_scene.h"
#include "sim/travel.h"
#include "world/grid.h"

#include <vector>

namespace cityscape {

class Crowds {
public:
    void update(const WorldGrid& grid, const BuildingRegistry& buildings, const MusicScene& music, float hour, bool wet, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    // Stage lights, haze and confetti.
    void effects(Particles& p, const BuildingRegistry& buildings, const MusicScene& music, float night) const;
    int count() const { return count_; }

private:
    int person(int look, int pose, int detail);
    ActorBatch batch_;
    std::vector<int> models_;
    int gear_[5] = {-1, -1, -1, -1, -1};
    float clock_ = 0.0f;
    int count_ = 0;
};

} // namespace cityscape
