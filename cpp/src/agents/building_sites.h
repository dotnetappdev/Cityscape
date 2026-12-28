// ---------------------------------------------------------------------------
//  Buildings going up: the hole in the ground, the frame, the walls rising
//  inside their scaffolding, and the people, crane and digger doing it.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "render/actor_batch.h"

#include <unordered_map>
#include <vector>

namespace cityscape {

class BuildingSites {
public:
    void update(const WorldGrid& grid, const BuildingRegistry& buildings, int age, float hour, const Vec3& eye, float dt);
    void draw() const;
    int  sites() const { return int(open_.size()); }
    int  workers() const { return workers_; }
    float slowest() const { return slowest_; }         // the longest one has taken to draw up, in ms

private:
    struct Site {
        int32_t seed = 0; int step = -1; float height = 0; bool seen = false, tall = false;
        std::vector<Vertex> v; std::vector<uint32_t> i;        // the finished thing, to take slices of
        std::vector<Vec3> wall;                               // the line of its walls, for the scaffolding
        float top = 0, deck = 0; Vec3 mast{}; float mastTop = 0;
        Mesh mesh;
    };
    void raise(const WorldGrid& grid, const BuildingInstance& b, Site& s, int age);
    int  person(int look, int pose, int detail);
    std::unordered_map<int32_t, Site> open_;
    ActorBatch batch_; std::vector<int> models_;
    int crane_ = -1, cable_ = -1, load_ = -1, tracks_ = -1, digger_[2] = {-1, -1}, mixer_ = -1, bricks_ = -1;
    float clock_ = 0, slowest_ = 0; int workers_ = 0;
};

} // namespace cityscape
