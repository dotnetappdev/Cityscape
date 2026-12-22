// The rocket on the pad, on the way up, and its booster coming home.
#pragma once

#include "render/actor_batch.h"
#include "render/particles.h"
#include "sim/space.h"
#include "world/grid.h"

#include <vector>

namespace cityscape {

class Rockets {
public:
    void update(const BuildingRegistry& buildings, const SpaceProgram& space, float dt);
    void draw() const { batch_.draw(); }
    void effects(Particles& p, float night) const;
    // How hard engines are burning, 0 to 1, and where.
    float power() const { return power_; }
    Vec3  where() const { return at_; }

private:
    struct Pose { Vec3 at; float lean = 0, turn = 0, fire = 0; };
    Pose ascent(float t) const;
    Pose descent(float t) const;
    ActorBatch batch_;
    int booster_ = 0, landed_ = 0, upper_ = 0;
    Vec3 pad_{}, home_{}, out_{0, 0, 1};
    float t_ = SpaceProgram::kIdle, clock_ = 0, power_ = 0;
    Vec3 at_{};
    bool here_ = false;
};

} // namespace cityscape
