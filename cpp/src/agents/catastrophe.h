// What a disaster looks like, and the rubble it leaves.
#pragma once

#include "render/actor_batch.h"
#include "render/particles.h"
#include "sim/disasters.h"

namespace cityscape {

class Catastrophe {
public:
    void update(const Disasters& d, const WorldGrid& grid, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    // The sea where it should not be. Drawn with the rest of the water.
    void drawFlood() const { flood_.draw(); }
    bool flooding() const { return flooding_; }
    void effects(Particles& p, const Disasters& d, const WorldGrid& grid, float night) const;
    // A flash lights the whole sky for an instant.
    float flash(const Disasters& d) const;

private:
    ActorBatch batch_; int rubble_[3] = {}, bits_[4] = {}, rock_ = 0, scorch_ = 0;
    Mesh flood_; MeshBuilder water_; float level_ = -1.0f; bool flooding_ = false;
    float clock_ = 0.0f;
};

} // namespace cityscape
