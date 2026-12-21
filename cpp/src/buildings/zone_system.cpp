#include "buildings/zone_system.h"
#include "buildings/building_database.h"

#include <algorithm>

namespace cityscape {

void ZoneSystem::initialise(const WorldGrid& grid, int32_t seed) {
    rng_.reseed(seed);
    counts_.fill(0);
    recountZones(grid);
}

bool ZoneSystem::paint(WorldGrid& grid, Coord c, ZoneType zone) {
    if (!grid.inBounds(c)) return false;
    Tile& t = grid.at(c);
    if (t.isWater() || (t.flags & TF_Blocked) != 0) return false;
    if (t.hasRoad() || t.isOccupied()) return false;
    if (t.zone == zone) return false;

    if (t.zone != ZoneType::None) --counts_[size_t(t.zone)];
    t.zone = zone;
    if (zone != ZoneType::None) ++counts_[size_t(zone)];
    return true;
}

bool ZoneSystem::clear(WorldGrid& grid, Coord c) {
    if (!grid.inBounds(c)) return false;
    Tile& t = grid.at(c);
    if (t.zone == ZoneType::None) return false;
    --counts_[size_t(t.zone)];
    t.zone = ZoneType::None;
    return true;
}

void ZoneSystem::recountZones(const WorldGrid& grid) {
    counts_.fill(0);
    for (const Tile& t : grid.rawTiles())
        if (t.zone != ZoneType::None) ++counts_[size_t(t.zone)];
}

void ZoneSystem::tickGrowth(WorldGrid& grid, BuildingRegistry& buildings,
                            int playerLevel, int maxStarts) {
    if (!demandProvider) return;

    int started = 0, attempts = 0;
    constexpr int kMaxAttempts = 240;

    while (started < maxStarts && attempts < kMaxAttempts) {
        ++attempts;

        const Coord c{rng_.range(0, grid.width()), rng_.range(0, grid.depth())};
        const Tile t = grid.get(c);

        // Farmland and parks are not built on by the growth system: farmland
        // is sown and a park is already what it is.
        if (t.zone == ZoneType::None || t.zone == ZoneType::Farmland ||
            t.zone == ZoneType::Park) continue;
        if (t.buildingId >= 0) continue;
        if (t.isWater() || (t.flags & TF_Blocked) != 0) continue;

        const float demand = demandProvider(t.zone);
        if (demand <= 0.08f) continue;
        // Demand throttles how often a tile is even considered.
        if (!rng_.chance(saturate(demand))) continue;

        if (tryGrowAt(grid, buildings, c, t.zone, playerLevel)) ++started;
    }
}

bool ZoneSystem::tryGrowAt(WorldGrid& grid, BuildingRegistry& buildings,
                           Coord origin, ZoneType zone, int playerLevel) {
    if (serviceCheck && !serviceCheck(origin, zone)) return false;

    const float landValue = landValueProvider ? landValueProvider(origin) : 0.3f;

    // Pick the densest tier the land will currently support.
    const auto ladder = buildingdb::growablesFor(zone);
    const BuildingDef* chosen = nullptr;
    for (auto it = ladder.rbegin(); it != ladder.rend(); ++it)
        if ((*it)->minLandValue <= landValue) { chosen = *it; break; }
    if (!chosen) return false;

    // Try several rotations, nudging the origin so a 3x2 building can still
    // fit when the sampled tile happens to be its far corner.
    for (int attempt = 0; attempt < 6; ++attempt) {
        const int rotation = rng_.range(0, 4);
        const int sx = (rotation % 2 == 0) ? chosen->sizeX : chosen->sizeZ;
        const int sz = (rotation % 2 == 0) ? chosen->sizeZ : chosen->sizeX;

        const Coord tryOrigin{origin.x - rng_.range(0, sx), origin.z - rng_.range(0, sz)};
        if (!footprintIsZoned(grid, tryOrigin, sx, sz, zone)) continue;
        if (buildings.validate(*chosen, tryOrigin, rotation, playerLevel) != PlacementResult::Ok)
            continue;

        const int32_t id = buildings.place(grid, *chosen, tryOrigin, rotation,
                                           rng_.range(0, 100000));
        if (id < 0) continue;
        ++totalGrown_;
        if (onGrown) onGrown(buildings.buildings()[size_t(id)]);
        return true;
    }

    return false;
}

bool ZoneSystem::footprintIsZoned(const WorldGrid& grid, Coord origin,
                                  int sizeX, int sizeZ, ZoneType zone) const {
    if (!grid.inBounds(origin, sizeX, sizeZ)) return false;

    for (int z = origin.z; z < origin.z + sizeZ; ++z)
        for (int x = origin.x; x < origin.x + sizeX; ++x) {
            const Tile t = grid.get(x, z);
            if (t.zone != zone) return false;
            if (t.buildingId >= 0) return false;
            if (t.isWater() || (t.flags & TF_Blocked) != 0) return false;
        }
    return true;
}

// Buildings left without the services they need fall into disrepair and are
// eventually abandoned, which is how a mismanaged district visibly rots.
void ZoneSystem::tickDecay(WorldGrid& grid, BuildingRegistry& buildings, float days) {
    std::vector<Coord> abandoned;

    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def || !b.def->isGrowable) continue;

        // Neglect has to run for a season before it costs a building, not a
        // fortnight: at the original rates a city that was briefly short of
        // water lost half its buildings before the player could react.
        float wear = 0.0f;
        if (!b.hasRoadAccess)                                wear += 0.012f;
        if (b.def->powerDemand  > 0.01f && !b.hasPower)      wear += 0.008f;
        if (b.def->waterDemand  > 0.01f && !b.hasWater)      wear += 0.008f;
        if (b.def->sewageOutput > 0.01f && !b.hasSewage)     wear += 0.005f;

        if (wear > 0.0f) {
            b.condition = std::max(0.0f, b.condition - wear * days);
        } else {
            // Repairs are slower than decay, so neglect costs more to undo
            // than it did to cause.
            b.condition = std::min(1.0f, b.condition + 0.006f * days);
        }

        if (b.condition <= 0.0f) abandoned.push_back(b.origin);
    }

    for (const Coord& c : abandoned) {
        if (const BuildingInstance* b = buildings.at(c))
            if (onAbandoned) onAbandoned(*b);
        buildings.demolish(grid, c);
        ++totalAbandoned_;
    }
    if (!abandoned.empty()) buildings.refresh(grid);
}

Color ZoneSystem::zoneColor(ZoneType zone) {
    switch (zone) {
        case ZoneType::ResidentialLow:    return palette::hex("5BC27A");
        case ZoneType::ResidentialMedium: return palette::hex("3FA862");
        case ZoneType::ResidentialHigh:   return palette::hex("2E8C52");
        case ZoneType::CommercialLow:     return palette::hex("4FA8D4");
        case ZoneType::CommercialHigh:    return palette::hex("3A86B5");
        case ZoneType::Office:            return palette::hex("7A8CD4");
        case ZoneType::Industrial:        return palette::hex("D4A03A");
        case ZoneType::Farmland:          return palette::hex("C2B45A");
        case ZoneType::Park:              return palette::hex("8FD46A");
        default:                          return palette::UiPanelEdge;
    }
}

} // namespace cityscape
