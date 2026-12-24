// ---------------------------------------------------------------------------
//  Vehicles, and how they behave.
//
//  A vehicle runs along the line of its lane as if on a rail: straight along
//  the street, a proper curve through a corner, clockwise round an island.
//  Its front and back wheels are each placed on that line, so it always points
//  the way it is going, and a lorry's trailer follows its cab round the bend.
//  Drivers keep their distance, stop at red, give way, and do not pull into a
//  junction they cannot get out of.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/pathfinder.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "mesh/vehicle_mesh.h"
#include "sim/bus_lines.h"
#include "sim/districts.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace cityscape {

struct TrafficPlan {
    int  people = 0;
    int  cityBuses = 0, schoolBuses = 0;
    bool schoolRun = false;       // the hours school buses are out
    bool police = false;
    bool farms = false;
    int  age = 4;                 // whose vehicles are about
    const BusLines* lines = nullptr;
    const Districts* districts = nullptr;
    std::vector<Coord> keepClear; // nobody may leave a car here
};

class Traffic {
public:
    static constexpr int kVariants = 5;

    void initialise(const WorldGrid& grid, int32_t seed);
    // Matches the traffic to the streets and the plan.
    void follow(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan);
    void update(const RoadNetwork& roads, float dt);

    // How the body and wheels sit just now: degrees of steer, distance rolled, lean outwards and nose up.
    struct Motion { float steer = 0, rolled = 0, lean = 0, nose = 0; };
    // Everything to draw: which model, where, which way.
    using Emit = std::function<void(VehicleKind, int variant, const Vec3& at, float heading, float pitch, float size, bool leads, const Motion& how)>;
    void each(const RoadNetwork& roads, const Emit& emit) const;
    // Lit lamps on the signals: position, facing in degrees, and which lamp (0 red, 1 amber, 2 green).
    void eachLamp(const RoadNetwork& roads, const std::function<void(const Vec3&, float, int)>& emit) const;

    // Tells the streets how busy they are, so routes steer clear of jams.
    void report(RoadNetwork& roads) const;
    // One vehicle, to follow it down the road.
    struct Sighting { uint32_t id = 0; VehicleKind kind = VehicleKind::Car; int line = -1; Vec3 at{}; float heading = 0, speed = 0; };
    std::vector<Sighting> sightings() const;
    bool isStop(Coord c) const { for (const auto& line : stops_) for (const Coord& s : line) if (s == c) return true; return false; }
    // Takes one off the road, for the player to drive. False if it has gone.
    bool take(uint32_t id, VehicleKind& kind, int& variant) { for (size_t i = 0; i < cars_.size(); ++i) if (cars_[i].id == id) { kind = cars_[i].kind; variant = cars_[i].variant; cars_.erase(cars_.begin() + std::ptrdiff_t(i)); byTile_.clear(); return true; } return false; }
    float clock() const { return clock_; }
    int  lorriesWhereBanned() const;
    int  count() const { return int(cars_.size()); }
    // For tests: the largest angle between where any vehicle points and where
    // it went, and how many are standing still.
    float worstSlide() const { return worstSlide_; }
    int   standing() const;
    int   overlapping() const;

    // The point on the lane `s` tiles from the middle of a route's first tile.
    // `lanePoint` is the bare line; `ride` is the smooth one that is driven.
    static Vec3 ride(const RoadNetwork& roads, const std::vector<Coord>& path, float s);
    static Vec3 lanePoint(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float lane = 0.17f);

    enum class Light { Red, RedAmber, Green, Amber };
public:
    // Whether the cars on this arm of a junction are being held, so people may cross it.
    bool heldAt(const RoadNetwork& roads, Coord junction, bool northSouth) const { return lightAt(roads, junction, northSouth, clock_) == Light::Red; }
    // People part of the way over a crossing. Everything stops for them.
    void setWalkers(std::vector<Vec3> at) { walkers_ = std::move(at); }
private:
    std::vector<Vec3> walkers_;
public:
    static Light lightAt(const RoadNetwork& roads, Coord junction, bool northSouth, float clock);

private:
    struct Car {
        VehicleKind kind = VehicleKind::Car, tows = VehicleKind::Count;
        int   variant = 0, towVariant = 0;
        float top = 3.0f, speed = 0.0f, s = 0.0f, length = 0.6f;
        float waiting = 0.0f, size = 0.0f;
        float fed = 0.0f;          // rises in a queue, falls on the move
        bool  leaving = false, rerouted = false;
        std::vector<Coord> path;
        Vec3  at{};               // middle of the front vehicle
        float heading = 0.0f, steer = 0.0f, rolled = 0.0f, lean = 0.0f, nose = 0.0f, push = 0.0f;
        float retry = 0.0f;
        uint32_t id = 0;
        int   line = -1; size_t leg = 0;    // on one of the player's bus lines, heading for stop `leg`
        float dwell = 0.0f;
    };
    bool  nextLeg(const RoadNetwork& roads, Car& car);
    static bool isLorry(VehicleKind k) { return k == VehicleKind::BoxTruck || k == VehicleKind::Truck || k == VehicleKind::Tipper || k == VehicleKind::Tanker || k == VehicleKind::TractorUnit; }
    std::vector<std::vector<Coord>> stops_ = std::vector<std::vector<Coord>>(BusLines::kMost);
    const Districts* districts_ = nullptr;
    int32_t linesVersion_ = -1;
    uint32_t nextId_ = 1;

    bool  route(const RoadNetwork& roads, Car& car, bool fresh);
    void  detour(const RoadNetwork& roads, Car& car);
    float room(const RoadNetwork& roads, size_t self) const;     // clear road ahead, in tiles
    Car   make(const TrafficPlan& plan);
    static int64_t key(Coord c) { return (int64_t(c.x) << 32) ^ uint32_t(c.z); }

    std::vector<Car>   cars_;
    std::vector<Coord> drivable_, signals_;
    std::unordered_map<int64_t, std::vector<int>> byTile_;
    Pathfinder pathfinder_;
    Rng   rng_{1};
    float clock_ = 0.0f, worstSlide_ = 0.0f;
};

} // namespace cityscape
