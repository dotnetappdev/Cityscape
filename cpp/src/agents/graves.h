// Headstones, one for each person buried, the flowers on them, and the people
// who come to say goodbye.
#pragma once

#include "render/actor_batch.h"
#include "sim/families.h"

namespace cityscape {

class Graves {
public:
    void update(const BuildingRegistry& buildings, const Families& families, double day, float hour, int age, const Vec3& eye);
    void draw() const { batch_.draw(); }
    int  stones() const { return stones_; }
    int  mourners() const { return mourners_; }

private:
    ActorBatch batch_;
    int stone_[6] = {-1}, mound_ = -1, flowers_[3] = {}, urn_ = -1, people_[6] = {}, coffin_ = -1, madeFor_ = -1;
    int stones_ = 0, mourners_ = 0;
};

} // namespace cityscape
