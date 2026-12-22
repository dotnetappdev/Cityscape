// ---------------------------------------------------------------------------
//  Trains. Each stretch of joined-up track gets one, running from end to end
//  and back, calling at every station it passes. Level crossings shut for it.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "render/actor_batch.h"

#include <functional>
#include <vector>

namespace cityscape {

class Trains {
public:
    void initialise(int32_t seed);
    // Looks at the track again and works out who runs where.
    void follow(const RoadNetwork& roads, const BuildingRegistry& buildings);
    void update(RoadNetwork& roads, float dt);
    void place(ActorBatch& batch) const;
    void addModels(ActorBatch& batch);
    // Somewhere to put a headlamp or a puff of exhaust: position and heading.
    void eachFront(const std::function<void(const Vec3&, float, bool freight)>& f) const;

    int count() const { return int(trains_.size()); }
    int stations() const { return stations_; }

private:
    struct Train {
        std::vector<Coord> path;
        std::vector<float> stops;     // where along the path to wait
        bool  loop = false, freight = false;
        int   cars = 4, livery = 0;
        float s = 0.0f, speed = 0.0f, wait = 0.0f, passed = -1.0f;
        int   way = 1;
        std::vector<int> wagons;
        bool  clear = false;          // where it stood is no longer track
    };
    struct Pose { Vec3 at; float heading, pitch; };
    Pose  pose(const Train& t, float s) const;
    float length(const Train& t) const { return float(t.cars) * kCar; }
    static constexpr float kCar = 1.34f;       // tiles from one coupling to the next

    std::vector<Train> trains_;
    const RoadNetwork* roads_ = nullptr;
    Rng rng_{1};
    int stations_ = 0;
    int cab_[3] = {}, coach_[3] = {}, loco_ = 0, wagon_[4] = {};
};

} // namespace cityscape
