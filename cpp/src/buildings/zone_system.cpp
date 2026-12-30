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


namespace {

// Which way a building must be turned for its front to face `d`. The mesh is
// modelled with its door on the +Z face, and the registry turns an instance
// by rotation * 90 degrees, so +Z lands on +Z, +X, -Z, -X in turn.
int rotationFacing(Coord d) {
    if (d.x > 0) return 1;
    if (d.x < 0) return 3;
    if (d.z > 0) return 0;
    return 2;
}

// The nearest road tile within `reach`, and the single step from the plot
// towards it. A building with no road near it has no frontage to speak of.
bool findFrontage(const WorldGrid& grid, Coord origin, int reach, Coord& roadOut,
                  Coord& stepOut) {
    int bestDistance = reach * reach * 4 + 1;
    bool found = false;

    for (int dz = -reach; dz <= reach; ++dz) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const Coord c{origin.x + dx, origin.z + dz};
            if (!grid.inBounds(c) || !grid.at(c).hasRoad()) continue;

            // Manhattan, and ties broken towards whichever axis is further,
            // so a plot on a corner picks the road it genuinely fronts.
            const int d = std::abs(dx) + std::abs(dz);
            if (d == 0 || d >= bestDistance) continue;

            bestDistance = d;
            roadOut = c;
            stepOut = std::abs(dx) >= std::abs(dz) ? Coord{dx > 0 ? 1 : -1, 0}
                                                   : Coord{0, dz > 0 ? 1 : -1};
            found = true;
        }
    }
    return found;
}

}  // namespace

bool ZoneSystem::tryGrowAt(WorldGrid& grid, BuildingRegistry& buildings,
                           Coord origin, ZoneType zone, int playerLevel) {
    if (serviceCheck && !serviceCheck(origin, zone)) return false;

    const float landValue = landValueProvider ? landValueProvider(origin) : 0.3f;

    // Pick the densest tier the land will currently support.
    // Where the land is not yet worth a tower, a high-density zone starts with
    // the next size down rather than standing empty for good.
    const BuildingDef* chosen = nullptr;
    for (ZoneType z = zone; !chosen;) {
        const auto ladder = buildingdb::growablesFor(z);
        for (auto it = ladder.rbegin(); it != ladder.rend(); ++it)
            if ((*it)->minLandValue <= landValue && (*it)->age <= age && (*it)->lastAge >= age) { chosen = *it; break; }
        if      (z == ZoneType::ResidentialHigh)   z = ZoneType::ResidentialMedium;
        else if (z == ZoneType::ResidentialMedium) z = ZoneType::ResidentialLow;
        else if (z == ZoneType::CommercialHigh)    z = ZoneType::CommercialLow;
        else if (z == ZoneType::Office)            z = ZoneType::CommercialLow;
        else break;
    }
    if (!chosen) return false;
    // A high street has a bank for every few shops, and now and then a cinema or a gym.
    if (chosen->archetype == BuildingArchetype::Shop && age >= 2 && age <= 3 && rng_.chance(0.5f)) {
        int shops = 0, have[6] = {}; static const char* front[] = {"bank", "gym", "cinema", "car_dealer", "arcade", "bowling"}; static const int each[] = {8, 14, 18, 22, 16, 20}; for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.isShop()) { ++shops; for (int i = 0; i < 6; ++i) have[i] += b.def->id == front[i]; }
        for (int i = 0; i < 6; ++i) if (shops / each[i] > have[i]) if (const BuildingDef* d = buildingdb::get(front[i])) { chosen = d; break; }
    }

    // A building faces its street. Finding the road first and turning the
    // building to it is what makes a block read as a street frontage rather
    // than as boxes dropped on a grid at whatever angle came up.
    Coord road{}, step{};
    const bool hasFrontage = findFrontage(grid, origin, 3, road, step);

    for (int attempt = 0; attempt < 8; ++attempt) {
        // Without a road in reach there is nothing to face, so fall back to
        // the old behaviour rather than refusing to grow at all.
        const int rotation = hasFrontage ? rotationFacing(step) : rng_.range(0, 4);
        const int sx = (rotation % 2 == 0) ? chosen->sizeX : chosen->sizeZ;
        const int sz = (rotation % 2 == 0) ? chosen->sizeZ : chosen->sizeX;

        Coord tryOrigin;
        if (hasFrontage) {
            // Pull the plot up to the kerb: the row of tiles touching the
            // road is the front of the building, and the rest runs back from
            // it. Sliding along the frontage is what fills a street in.
            const Coord front{road.x - step.x, road.z - step.z};
            const int slide = rng_.range(0, step.x != 0 ? sz : sx);
            if (step.x > 0)      tryOrigin = {front.x - sx + 1, front.z - slide};
            else if (step.x < 0) tryOrigin = {front.x,          front.z - slide};
            else if (step.z > 0) tryOrigin = {front.x - slide,  front.z - sz + 1};
            else                 tryOrigin = {front.x - slide,  front.z};
        } else {
            tryOrigin = {origin.x - rng_.range(0, sx), origin.z - rng_.range(0, sz)};
        }

        if (!footprintIsZoned(grid, tryOrigin, sx, sz, zone)) continue;
        if (buildings.validate(*chosen, tryOrigin, rotation, playerLevel) != PlacementResult::Ok)
            continue;

        const int32_t id = buildings.begin(grid, *chosen, tryOrigin, rotation,
                                           buildings.freshSeed(*chosen, tryOrigin, rng_.range(0, 100000)));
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

int ZoneSystem::renew(WorldGrid& grid, BuildingRegistry& buildings, int playerLevel, int most) {
    int done = 0; const int n = int(buildings.buildings().size()); if (!n) return 0;
    const int from = rng_.range(0, n);
    for (int i = 0; i < n && done < most; ++i) {
        const BuildingInstance& b = buildings.buildings()[size_t((from + i) % n)];
        if (!b.def || !b.def->isGrowable || b.def->lastAge >= age || !b.isComplete()) continue;
        const Coord at = b.origin; const int sx = b.sizeX(), sz = b.sizeZ(); const ZoneType zone = b.def->growsIn;
        if (serviceCheck && !serviceCheck(at, zone)) continue;               // no power yet: they stay as they are
        buildings.demolish(grid, at);
        for (int z = at.z; z < at.z + sz; ++z) for (int x = at.x; x < at.x + sx; ++x) if (grid.inBounds(x, z)) paint(grid, {x, z}, zone);
        for (int tries = 0; tries < 6; ++tries) if (tryGrowAt(grid, buildings, {at.x + rng_.range(0, sx), at.z + rng_.range(0, sz)}, zone, playerLevel)) break;
        ++done;
    }
    return done;
}

// Buildings left without the services they need fall into disrepair and are
// eventually abandoned, which is how a mismanaged district visibly rots.
void ZoneSystem::tickDecay(WorldGrid& grid, BuildingRegistry& buildings, float days) {
    std::vector<Coord> abandoned;

    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def || !b.def->isGrowable || !b.isComplete()) continue;

        // Neglect has to run for a season before it costs a building, not a
        // fortnight: at the original rates a city that was briefly short of
        // water lost half its buildings before the player could react.
        float wear = 0.0f;
        if (!b.hasRoadAccess)                                wear += 0.012f;
        if (b.def->powerDemand  > 0.01f && !b.hasPower)      wear += 0.008f;
        if (b.def->waterDemand  > 0.01f && !b.hasWater)      wear += 0.008f;
        if (b.def->sewageOutput > 0.01f && !b.hasSewage)     wear += 0.005f;

        if (wear > 0.0f) {
            // One missing service makes a building shabby. It takes no road,
            // or two services gone, to empty it for good.
            const float floor = b.hasRoadAccess && wear < 0.0121f ? 0.35f : 0.0f;
            b.condition = std::max(std::min(b.condition, floor), b.condition - wear * days);
        } else {
            // Repairs are slower than decay, so neglect costs more to undo
            // than it did to cause.
            b.condition = std::min(1.0f, b.condition + 0.006f * days);
        }

        if (b.condition <= 0.0f) abandoned.push_back(b.origin);
    }

    for (const Coord& c : abandoned) {
        ZoneType was = ZoneType::None;
        int sx = 1, sz = 1;
        if (const BuildingInstance* b = buildings.at(c)) {
            if (onAbandoned) onAbandoned(*b);
            was = b->def->growsIn; sx = b->sizeX(); sz = b->sizeZ();
        }
        buildings.demolish(grid, c);
        // The plot keeps its zoning, or nothing could ever replace it.
        for (int z = c.z; z < c.z + sz; ++z)
            for (int x = c.x; x < c.x + sx; ++x)
                if (grid.inBounds(x, z)) paint(grid, {x, z}, was);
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
