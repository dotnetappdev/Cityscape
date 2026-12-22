// ---------------------------------------------------------------------------
//  Districts: parts of the city painted on the map, each with a name, its own
//  rules, and its own tax on top of the city's.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "world/grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

enum class Policy : uint8_t { CycleLanes = 0, NoLorries, Recycling, SmokeAlarms, Watch, LowRise, SaveEnergy, Count };
inline constexpr int kPolicies = int(Policy::Count);

struct District {
    std::string name;                   // empty: not drawn yet
    uint8_t policies = 0;
    int32_t taxShift = 0;               // points on top of the city's rates
    // Counted up by tally().
    int tiles = 0, people = 0, jobs = 0, roads = 0;
    float cost = 0.0f;                  // an hour, for its policies
    bool has(Policy p) const { return (policies >> int(p)) & 1; }
    void toggle(Policy p) { policies = uint8_t(policies ^ (1u << int(p))); }
};

struct Districts {
    static constexpr int kMost = 8, kMostShift = 4;
    District list[kMost];
    std::vector<uint8_t> of;            // per tile: 0 for none, else 1 + index
    int width = 0, depth = 0;
    int active = 0;                     // the one being painted or looked at

    int  at(Coord c) const { return of.empty() || c.x < 0 || c.z < 0 || c.x >= width || c.z >= depth ? -1 : int(of[size_t(c.z * width + c.x)]) - 1; }
    bool has(Coord c, Policy p) const { const int d = at(c); return d >= 0 && list[d].has(p); }
    int  taxShift(Coord c) const { const int d = at(c); return d >= 0 ? list[d].taxShift : 0; }
    // Paints a round patch with the active district, or rubs one out.
    bool paint(const WorldGrid& grid, Coord centre, float radius, bool rub);
    void rename(int which);             // the next name off the list
    void remove(int which);
    void tally(const RoadNetwork& roads, const BuildingRegistry& buildings);
    float cost() const { float c = 0; for (const District& d : list) c += d.cost; return c; }

    static const char* name(Policy p);
    static const char* about(Policy p);
    static float rate(const District& d, Policy p);     // an hour, if it were on
    static const char* colour(int which);               // hex
};

} // namespace cityscape
