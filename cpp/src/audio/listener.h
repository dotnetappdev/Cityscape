// ---------------------------------------------------------------------------
//  Works out what the camera would hear: what is near, how near, and to which
//  side of it.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/agent_manager.h"
#include "agents/boats.h"
#include "agents/crowds.h"
#include "agents/movers.h"
#include "agents/rockets.h"
#include "agents/rides.h"
#include "agents/match_day.h"
#include "audio/sound.h"
#include "render/camera.h"
#include "sim/city_simulation.h"
#include "world/weather.h"

namespace cityscape {

class Listener {
public:
    int   ownSiren = -1;                         // police, fire or ambulance, when the player is driving one
    float engine = 0; int engineKind = 0;         // whatever the player is driving: car, helicopter, plane
    // Once a frame. `day` is 0 at night and 1 in full daylight.
    void hear(Sound& sound, const Camera& camera, const WorldGrid& grid, const RoadNetwork& roads, const BuildingRegistry& buildings,
              const CitySimulation& sim, const CityState& city, const AgentManager& agents, const Movers& movers, const Boats& boats,
              const Crowds& crowds, const Rockets& rockets, const Rides& rides, const MatchDay& matchDay, const WeatherState& sky, float day, bool inMenu, bool running, float effects, float music, float dt);

private:
    Rng   rng_{77};
    float sinceLook_ = 9.0f;
    float sea_ = 0, green_ = 0, streets_ = 0, works_ = 0, people_ = 0;
    Vec3  church_{}, school_{}; bool hasChurch_ = false, hasSchool_ = false;
    int   lastHour_ = -1;
    float lastFlight_ = SpaceProgram::kIdle;
    bool  gates_ = false, schoolRun_ = false, playing_ = false;
    float horn_ = 6.0f, ship_ = 20.0f, thunder_ = 8.0f;
};

} // namespace cityscape
