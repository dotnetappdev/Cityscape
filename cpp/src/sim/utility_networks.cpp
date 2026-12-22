#include "sim/funfair.h"
#include "sim/matches.h"
#include "sim/utility_networks.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace cityscape {
namespace {

// Stable pseudo-random rationing keyed on the building id. During a shortfall
// the same buildings keep service every tick, so a brownout is steady and the
// player can see which districts went dark rather than watching them flicker.
bool ration(int32_t id, float available) {
    if (available >= 0.999f) return true;
    if (available <= 0.001f) return false;
    uint32_t h = uint32_t(id) * 2654435761u;
    h ^= h >> 15;
    return float(h & 0xFFFFu) / 65535.0f < available;
}

} // namespace

void UtilityNetworks::initialise(const WorldGrid& grid, const RoadNetwork& roads) {
    (void)roads;
    width_ = grid.width();
    depth_ = grid.depth();
    const size_t n = size_t(width_) * size_t(depth_);
    powered_.assign(n, 0);
    watered_.assign(n, 0);
    sewered_.assign(n, 0);
    visitStamp_.assign(n, 0);
    distance_.assign(n, 0);
    stamp_ = 0;
}

void UtilityNetworks::recalculate(const WorldGrid& grid, const RoadNetwork& roads,
                                  BuildingRegistry& buildings, float brownoutRatio) {
    std::fill(powered_.begin(), powered_.end(), uint8_t(0));
    std::fill(watered_.begin(), watered_.end(), uint8_t(0));
    std::fill(sewered_.begin(), sewered_.end(), uint8_t(0));

    powerSupply_ = powerDemand_ = 0.0f;
    waterSupply_ = waterDemand_ = 0.0f;
    sewageCapacity_ = sewageOutput_ = 0.0f;

    // Pass one: totals, and spread each producer's reach along the roads.
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const BuildingDef& def = *b.def;

        const bool solar = def.archetype == BuildingArchetype::SolarArray;
        powerSupply_    += def.powerProduced * (solar ? solarNow() : 1.0f);
        waterSupply_    += def.waterProduced;
        sewageCapacity_ += def.sewageCapacity;
        powerDemand_    += def.powerDemand * use_ * (savesEnergy && savesEnergy(b.origin) ? 0.84f : 1.0f);
        waterDemand_    += def.waterDemand;
        sewageOutput_   += def.sewageOutput;

        if (def.utilityRadius <= 0.0f) continue;

        if (def.powerProduced > 0.01f || def.id == "power_substation")
            spread(grid, roads, b, def.utilityRadius, powered_);
        if (def.waterProduced > 0.01f || def.id == "water_tower")
            spread(grid, roads, b, def.utilityRadius, watered_);
        if (def.sewageCapacity > 0.01f)
            spread(grid, roads, b, def.utilityRadius, sewered_);
    }

    powerDemand_ += lampLoad_;

    // Pass two: hand the result to each building and apply any shortfall.
    const float powerRatio  = saturate(brownoutRatio * powerBalance());
    const float waterRatio  = saturate(brownoutRatio * waterBalance());
    const float sewageRatio = saturate(sewageBalance());

    int needPower = 0, havePower = 0;
    int needWater = 0, haveWater = 0;
    int needSewage = 0, haveSewage = 0;

    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def) continue;

        bool poweredByNetwork = footprintTouches(b, powered_);
        bool wateredByNetwork = footprintTouches(b, watered_);
        bool seweredByNetwork = footprintTouches(b, sewered_);

        // Producers always serve themselves.
        if (b.def->powerProduced  > 0.01f) poweredByNetwork = true;
        if (b.def->waterProduced  > 0.01f) wateredByNetwork = true;
        if (b.def->sewageCapacity > 0.01f) seweredByNetwork = true;

        // Stations and hospitals are the last to be switched off.
        const bool vital = b.def->service == ServiceKind::Police || b.def->service == ServiceKind::Fire ||
                           b.def->service == ServiceKind::Health;
        b.hasPower  = poweredByNetwork && (b.def->powerDemand  <= 0.01f || (vital && powerRatio > 0.2f) ||
                                           ration(b.id, powerRatio));
        // Big venues bring their own generators.
        if (b.offGrid()) b.hasPower = b.hasWater = b.hasSewage = true;
        if (b.isComplete() && (Funfair::holds(b) || Matches::seats(b))) b.hasPower = true;
        b.hasWater  = wateredByNetwork && (b.def->waterDemand  <= 0.01f || ration(b.id, waterRatio));
        b.hasSewage = seweredByNetwork && (b.def->sewageOutput <= 0.01f || ration(b.id, sewageRatio));

        if (b.def->powerDemand  > 0.01f) { ++needPower;  if (b.hasPower)  ++havePower; }
        if (b.def->waterDemand  > 0.01f) { ++needWater;  if (b.hasWater)  ++haveWater; }
        if (b.def->sewageOutput > 0.01f) { ++needSewage; if (b.hasSewage) ++haveSewage; }

        Coord door;
        b.hasRoadAccess = !b.def->requiresRoad ||
                          grid.tryFindAdjacentRoad(b.origin, b.sizeX(), b.sizeZ(), door);
    }

    powerServed_  = needPower  > 0 ? float(havePower)  / float(needPower)  : 1.0f;
    waterServed_  = needWater  > 0 ? float(haveWater)  / float(needWater)  : 1.0f;
    sewageServed_ = needSewage > 0 ? float(haveSewage) / float(needSewage) : 1.0f;
}

bool UtilityNetworks::streetLit(Coord c, float share) const {
    return isPowered(c) && ration((c.x / 8) * 131 + (c.z / 8) * 7 + 1, share);
}

// Breadth-first spread from a producer out along road tiles, limited by
// radius. Tiles immediately around the producer are served even without a
// road, so a farm well works for the fields beside it.
void UtilityNetworks::spread(const WorldGrid& grid, const RoadNetwork& roads,
                             const BuildingInstance& producer, float radius,
                             std::vector<uint8_t>& field) {
    ++stamp_;
    std::deque<Coord> queue;
    const int maxDistance = int(std::ceil(radius));

    const int sx = producer.sizeX(), sz = producer.sizeZ();
    for (int z = producer.origin.z; z < producer.origin.z + sz; ++z)
        for (int x = producer.origin.x; x < producer.origin.x + sx; ++x)
            for (const Coord& n : gridmath::disc({x, z}, 2.2f)) {
                if (!inBounds(n)) continue;
                const size_t idx = size_t(index(n));
                field[idx] = 1;

                if (visitStamp_[idx] == stamp_) continue;
                if (!roads.hasRoad(n)) continue;
                visitStamp_[idx] = stamp_;
                distance_[idx] = 0;
                queue.push_back(n);
            }

    while (!queue.empty()) {
        const Coord c = queue.front();
        queue.pop_front();
        const int d = distance_[size_t(index(c))];
        if (d >= maxDistance) continue;

        for (const Coord& step : gridmath::kNeighbours4) {
            const Coord n = c + step;
            if (!inBounds(n)) continue;
            const size_t ni = size_t(index(n));
            if (visitStamp_[ni] == stamp_) continue;
            if (!roads.hasRoad(n)) continue;

            visitStamp_[ni] = stamp_;
            distance_[ni] = d + 1;
            queue.push_back(n);

            // Service reaches the frontage either side of the road, which is
            // where the buildings are.
            for (const Coord& side : gridmath::disc(n, 1.6f))
                if (inBounds(side)) field[size_t(index(side))] = 1;
        }
    }

    (void)grid;
}

bool UtilityNetworks::footprintTouches(const BuildingInstance& b,
                                       const std::vector<uint8_t>& field) const {
    const int sx = b.sizeX(), sz = b.sizeZ();
    for (int z = b.origin.z; z < b.origin.z + sz; ++z)
        for (int x = b.origin.x; x < b.origin.x + sx; ++x)
            if (sample(field, {x, z})) return true;
    return false;
}

bool UtilityNetworks::hasIrrigation(Coord c) const {
    // Irrigation follows the water main: a field beside a served tile is wet.
    for (const Coord& n : gridmath::disc(c, 1.6f))
        if (isWatered(n)) return true;
    return false;
}

} // namespace cityscape
