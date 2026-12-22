// ---------------------------------------------------------------------------
//  Everything that moves but does not drive on the streets: trains and the
//  gates that shut for them, aeroplanes, helicopters, and racing cars.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/trains.h"
#include "render/particles.h"
#include "sim/emergencies.h"

#include <vector>

namespace cityscape {

class Movers {
public:
    void initialise(int32_t seed);
    void follow(const WorldGrid& grid, const RoadNetwork& roads, const BuildingRegistry& buildings);
    void update(const WorldGrid& grid, RoadNetwork& roads, const BuildingRegistry& buildings,
                const Emergencies& emergencies, float dt);
    void draw() const { batch_.draw(); }
    // Navigation lights, headlamps, contrails and exhaust.
    void lights(Particles& p, float night) const;

    // What can be heard, and from where. `power` is how hard it is working.
    enum class NoiseKind : uint8_t { Plane, Helicopter, Train, Racing };
    struct Noise { NoiseKind kind; Vec3 at; float power; };
    std::vector<Noise> noises() const;
    bool crossingShut() const { for (float g : gate_) if (g > 0.5f) return true; return false; }
    const Trains& trains() const { return trains_; }
    int runways() const { return int(runways_.size()); }
    int jets() const { return int(wings_.size()) * 2; }
    int helicopters() const { return int(helis_.size()); }

private:
    struct Runway { int32_t id; Vec3 centre, axis; float length, clock; bool hasStand; Vec3 stand, nose, taxi; };
    // Out from the runway to the stand, and how long the whole visit takes.
    static std::vector<Vec3> taxiRoute(const Runway& r);
    static float cycle(const Runway& r);
    struct Heli {
        int32_t base; int livery;
        Vec3 pad, at, velocity{}, target{};
        float heading = 0.0f, wait = 6.0f, spin = 0.0f, tiltX = 0.0f, tiltZ = 0.0f;
        int   legs = 0;           // stops left before it goes home
        bool  out = false;
    };
    struct Wing { int32_t id; Vec3 centre, axis, side; float length, clock; };     // a pair of jets
    std::vector<Wing> wings_;
    struct Flying { Vec3 at; float heading, pitch, roll; bool lights, contrail; bool jet = false; };

    bool plane(const Runway& r, const WorldGrid& grid, Flying& out) const;

    ActorBatch batch_;
    Trains trains_;
    std::vector<Runway> runways_;
    std::vector<Heli> helis_;
    std::vector<Flying> flying_;
    struct Track { Vec3 centre, foot; float turn; };
    std::vector<Track> tracks_;
    std::vector<Coord> crossings_;
    std::vector<float> gate_;       // 0 up, 1 down
    const RoadNetwork* roads_ = nullptr;
    Rng   rng_{1};
    float clock_ = 0.0f, mapWidth_ = 0.0f, mapDepth_ = 0.0f;
    int plane_ = 0, light_ = 0, heliBody_[4] = {}, jet_ = 0, rotor_ = 0, tailRotor_ = 0, racer_[6] = {}, gateArm_ = 0;
};

} // namespace cityscape
