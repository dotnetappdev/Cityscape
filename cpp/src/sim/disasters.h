// ---------------------------------------------------------------------------
//  Natural disasters: what they do, how much warning there is, and putting
//  things back afterwards. The drawing and the noise are done elsewhere.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include <cstdint>
#include "world/grid.h"

#include <string>
#include <vector>

namespace cityscape {

class Emergencies;

enum class Calamity : uint8_t { Tornado = 0, Earthquake, Flood, Meteor, Lightning, Wildfire, Count };
inline constexpr int kCalamities = int(Calamity::Count);

struct Disasters {
    static constexpr float kIdle = -1000.0f;
    // What was knocked down, so it can be put back in one go.
    struct Lost  { std::string id; Coord at; int32_t rotation, seed; int32_t cost; };
    struct Torn  { Coord at; RoadClass road; };
    struct Bolt  { Vec3 at; float age; };
    struct Blaze { Coord at; float age; };
    struct Wreck { Vec3 at; float size; float age; };

    int32_t often = 1;                       // 0 never, 1 now and then, 2 often
    uint8_t allowed = (1u << kCalamities) - 1u;          // one bit for each kind; off means it never happens
    bool    allows(Calamity k) const { return (allowed >> int(k)) & 1u; }
    void    allow(Calamity k, bool yes) { allowed = uint8_t(yes ? allowed | (1u << int(k)) : allowed & ~(1u << int(k))); }
    double  next = -1.0;
    Calamity kind = Calamity::Tornado;
    float   t = kIdle;                       // seconds; below nought is the warning
    float   warning = 14.0f;
    Vec3    at{}, from{}, heading{1, 0, 0};
    float   strength = 1.0f, surge = 0.0f, peak = 1.5f;   // surge: how far the sea has risen
    int32_t damaged = 0, destroyed = 0, hurt = 0, total = 0;
    std::vector<Lost> lost; std::vector<Torn> torn;
    std::vector<Bolt> bolts; std::vector<Blaze> blazes; std::vector<Wreck> wrecks; std::vector<Vec3> craters;
    // Ground the water can reach: which tile, the level of the river, lake or
    // sea it floods from, and how far that has to rise. Least first.
    struct Low { int32_t tile; float level, need; };
    std::vector<Low> low; std::vector<float> floodLevel;
    int32_t shelters = 0;

    // For one update: something to say, and what has to be redrawn.
    std::string title, detail; int severity = 0; bool landChanged = false, struck = false;

    bool active() const { return t > kIdle + 1.0f; }
    bool warned() const { return active() && t < 0.0f; }
    bool raging() const { return active() && t >= 0.0f; }
    bool begin(Calamity k, const WorldGrid& grid, const BuildingRegistry& buildings, bool atOnce = false);
    void update(double clock, float seconds, int population, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, Emergencies& calls);
    int  rebuildCost() const;
    // Puts back what still fits. Returns how many buildings stand again.
    int  rebuild(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, int64_t& funds);
    float shake() const;                     // how much the ground is moving, 0 to 1
    static const char* name(Calamity k);
    static const char* about(Calamity k);
    static float lasts(Calamity k);

private:
    void hit(BuildingInstance& b, float harm, WorldGrid& grid, BuildingRegistry& buildings, Emergencies& calls, float fire);
    void tear(Coord c, WorldGrid& grid, RoadNetwork& roads);
    void blast(const Vec3& c, float radius, float harm, float fire, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, Emergencies& calls);
    Rng   rng_{4242};
    float beat_ = 0.0f, ache_ = 0.0f;
};

} // namespace cityscape
