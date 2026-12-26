// ---------------------------------------------------------------------------
//  People on bicycles, and the bus stops with people waiting at them.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/pathfinder.h"
#include "math/rng.h"
#include "render/actor_batch.h"
#include "sim/bus_lines.h"
#include "sim/districts.h"

#include <vector>

namespace cityscape {

class Traffic;

class StreetLife {
public:
    void initialise(const WorldGrid& grid, int32_t seed);
    void follow(const WorldGrid& grid, const RoadNetwork& roads, const Districts& districts, const BusLines& lines, int people);
    void update(const RoadNetwork& roads, const Traffic& traffic, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    // The routes themselves, as ribbons down the streets.
    void buildRoutes(const RoadNetwork& roads, const BusLines& lines);
    void drawRoutes() const { routes_.draw(); }
    struct Rider { uint32_t id = 0; Vec3 at{}; float heading = 0; };
    std::vector<Rider> riders() const;
    int stops() const { return int(stops_.size()); }

private:
    struct Bike { uint32_t id = 0; int look = 0; float top = 1.2f, speed = 0, s = 0, turned = 0, lane = 0.28f, retry = 0; std::vector<Coord> path; Vec3 at{}; float heading = 0; };
    struct Stop { Vec3 at; float facing; int line, waiting; };
    bool route(const RoadNetwork& roads, Bike& b);
    static constexpr int kLooks = 8, kTurns = 8;
    ActorBatch batch_;
    int bikes0_ = 0, shelter_[BusLines::kMost] = {}, people_[6] = {};
    std::vector<Bike> bikes_;
    std::vector<Stop> stops_;
    std::vector<Coord> streets_, lanes_;
    Pathfinder finder_;
    Rng rng_{1};
    uint32_t nextId_ = 1;
    MeshBuilder mb_;
    Mesh routes_;
};

} // namespace cityscape
