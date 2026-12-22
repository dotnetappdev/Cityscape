// ---------------------------------------------------------------------------
//  Zoning and growth.
//
//  The player paints intent; the simulation grows the buildings when demand,
//  land value and services allow, and abandons them when they do not.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "world/grid.h"

#include <array>
#include <functional>

namespace cityscape {

class ZoneSystem {
public:
    void initialise(const WorldGrid& grid, int32_t seed);

    // How badly each zone wants to grow, 0-1.
    std::function<float(ZoneType)> demandProvider;
    // Land value at a tile, 0-1.
    std::function<float(Coord)> landValueProvider;
    // Whether a tile has the services the zone needs to grow at all.
    std::function<bool(Coord, ZoneType)> serviceCheck;
    // Called for each building that grows, so the city can react.
    std::function<void(const BuildingInstance&)> onGrown;
    std::function<void(const BuildingInstance&)> onAbandoned;

    bool paint(WorldGrid& grid, Coord c, ZoneType zone);
    bool clear(WorldGrid& grid, Coord c);
    void recountZones(const WorldGrid& grid);
    int  tilesZoned(ZoneType zone) const {
        return counts_[size_t(zone)];
    }

    void tickGrowth(WorldGrid& grid, BuildingRegistry& buildings,
                    int playerLevel, int maxStarts = 3);
    void tickDecay(WorldGrid& grid, BuildingRegistry& buildings, float days);

    // The age the city is in. Only its own kind of building grows, and older
    // ones are pulled down and replaced a few at a time.
    int age = 4;
    int renew(WorldGrid& grid, BuildingRegistry& buildings, int playerLevel, int most);

    static Color zoneColor(ZoneType zone);

    // Running totals, so a soak test can tell growth from abandonment.
    int totalGrown()     const { return totalGrown_; }
    int totalAbandoned() const { return totalAbandoned_; }

private:
    bool tryGrowAt(WorldGrid& grid, BuildingRegistry& buildings,
                   Coord origin, ZoneType zone, int playerLevel);
    bool footprintIsZoned(const WorldGrid& grid, Coord origin,
                          int sizeX, int sizeZ, ZoneType zone) const;

    Rng rng_{1};
    int totalGrown_ = 0;
    int totalAbandoned_ = 0;
    std::array<int, size_t(ZoneType::Count)> counts_{};
};

} // namespace cityscape
