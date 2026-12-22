// ---------------------------------------------------------------------------
//  Farm work: tractors going up and down the fields, a combine at harvest,
//  and animals grazing.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "math/rng.h"
#include "render/actor_batch.h"
#include "render/particles.h"
#include "world/grid.h"

#include <vector>

namespace cityscape {

class Countryside {
public:
    void initialise(int32_t seed);
    void follow(const WorldGrid& grid, const BuildingRegistry& buildings);
    void update(const WorldGrid& grid, const BuildingRegistry& buildings, float hour, int month, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    void effects(Particles& p) const;
    int  tractors() const { return int(machines_.size()); }
    int  animals() const { return animals_; }
    std::vector<Vec3> working() const;

private:
    struct Machine { std::vector<Vec3> way; float along = 0, length = 0; int kind = 0; Vec3 at{}; float heading = 0; bool busy = false; };
    ActorBatch batch_;
    int tractor_[2] = {}, plough_ = 0, combine_ = 0, cow_[4] = {}, sheep_[2] = {}, horse_ = 0, hen_ = 0;
    std::vector<Machine> machines_;
    size_t print_ = 0;
    int animals_ = 0;
    float clock_ = 0;
    Rng rng_{3};
};

} // namespace cityscape
