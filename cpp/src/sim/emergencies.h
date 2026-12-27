// ---------------------------------------------------------------------------
//  Fires, crimes and people taken ill, and the crews who go to them.
//
//  A call goes to the nearest station that has power, staff and a vehicle in.
//  The vehicle drives there by road, so a station on the far side of a river
//  with no bridge is no help, and how long it takes is decided by the streets
//  the player laid. Works without any graphics; the renderer only reads it.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/pathfinder.h"
#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "sim/city_state.h"
#include "sim/coverage_fields.h"

#include <functional>
#include <string>
#include <vector>

namespace cityscape {
struct SaveAccess;

enum class Trouble : uint8_t { Crime = 0, Fire, Medical, Count };

struct Incident {
    int     id = 0;
    Trouble kind = Trouble::Fire;
    int32_t building = -1;
    Coord   road{};
    Vec3    door{};
    float   age = 0.0f;          // hours since the call
    float   work = 0.0f;         // hours of attention still needed; unused for fires
    int     sent = 0, onScene = 0;
    float   nextTry = 0.0f;
    bool    over = false;
    bool    yours = false;       // the player has taken it, so the stations hold back a while
};

struct Responder {
    enum class State : uint8_t { Going, Working, Returning };
    Trouble kind = Trouble::Fire;
    int32_t station = -1;
    int     incident = 0;
    State   state = State::Going;
    std::vector<Coord> path;
    float   along = 0.0f;        // tiles travelled down the path
    Vec3    position{};
    float   heading = 0.0f;
    uint32_t id = 0, trip = 0;   // `trip` goes up whenever the route is a new one
    bool    arrived = false;     // as near as it can get, behind another crew
    bool    driven = false;      // the traffic is moving it, through the other vehicles
};

class Emergencies {
    friend struct SaveAccess;
public:
    void initialise(const WorldGrid& grid, int32_t seed);
    void update(WorldGrid& grid, const RoadNetwork& roads, BuildingRegistry& buildings,
                const CoverageFields& fields, CityState& city, float hours);

    // Starts one by hand. Returns false if there is nowhere for it to happen.
    bool begin(Trouble kind, BuildingRegistry& buildings, int32_t building);
    // Told to the player: title, detail, where, and how serious.
    std::function<void(const std::string&, const std::string&, const Vec3&, int)> announce;

    const std::vector<Incident>&  incidents()  const { return incidents_; }
    const std::vector<Responder>& responders() const { return responders_; }
    // For the traffic, which drives them while the clock runs slowly enough to watch.
    std::vector<Responder>& crews() { return responders_; }
    // The player, out in a vehicle of their own.
    struct Volunteer { bool on = false, stopped = false; Trouble kind = Trouble::Fire; Vec3 at{}; };
    void setVolunteer(const Volunteer& v) { volunteer_ = v; }
    bool withYou(const Incident& call) const;                 // you are there, and helping
    int  claim(Trouble kind, const Vec3& from);               // the nearest call nobody has gone to, or any; 0 if none
    const Incident* call(int id) const { for (const Incident& i : incidents_) if (i.id == id && !i.over) return &i; return nullptr; }
    std::vector<int> takeCredit() { std::vector<int> c; c.swap(credit_); return c; }   // calls you saw through
    float takeHours() { const float h = hours_; hours_ = 0.0f; return h; }
    int answered(Trouble k) const { return answered_[int(k)]; }
    int missed(Trouble k)   const { return missed_[int(k)]; }

private:
    void strike(const BuildingRegistry& buildings, BuildingRegistry& mutableBuildings,
                const CoverageFields& fields, const CityState& city, float hours);
    bool dispatch(const RoadNetwork& roads, const BuildingRegistry& buildings, Incident& call);
    void burnDown(WorldGrid& grid, BuildingRegistry& buildings, BuildingInstance& b);
    Incident* find(int id);
    void homeward(const RoadNetwork& roads, Responder& r);
    float hours_ = 0.0f;
    Volunteer volunteer_;
    std::vector<int> credit_;
    void reach(const RoadNetwork& roads, const BuildingRegistry& buildings, Incident& call) const;
    uint32_t nextCrew_ = 1;

    Pathfinder pathfinder_;
    Rng rng_{1};
    std::vector<Incident>  incidents_;
    std::vector<Responder> responders_;
    int nextId_ = 1;
    int answered_[int(Trouble::Count)] = {}, missed_[int(Trouble::Count)] = {};
};

} // namespace cityscape
