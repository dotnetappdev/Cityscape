#include "tools/demo_town.h"
#include "buildings/building_database.h"
#include "math/rng.h"
#include "world/gridmath.h"

#include <algorithm>
#include <vector>

namespace cityscape::demo {
namespace {

// Drags a road along a straight run, skipping anything it cannot take and
// bridging water where it can, which is what a player does by hand.
int dragRoad(WorldGrid& grid, RoadNetwork& roads, Coord from, Coord to,
             RoadClass rc, int& bridges) {
    int placed = 0;
    const int steps = std::max(std::abs(to.x - from.x), std::abs(to.z - from.z));
    if (steps == 0) return 0;

    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const Coord c{from.x + int(std::lround(float(to.x - from.x) * t)),
                      from.z + int(std::lround(float(to.z - from.z) * t))};
        if (!grid.inBounds(c)) continue;

        if (grid.at(c).isWater()) {
            if (roads.place(grid, c, RoadClass::Bridge)) { ++placed; ++bridges; }
            continue;
        }
        if (roads.place(grid, c, rc)) ++placed;
    }
    return placed;
}

// True when the side with the door on it has a road along it.
bool frontsRoad(const WorldGrid& grid, const BuildingDef& def, Coord o, int rotation) {
    const int sx = rotation % 2 == 0 ? def.sizeX : def.sizeZ;
    const int sz = rotation % 2 == 0 ? def.sizeZ : def.sizeX;
    const bool alongX = rotation % 2 == 0;
    for (int i = 0; i < (alongX ? sx : sz); ++i) {
        const Coord c = rotation == 0 ? Coord{o.x + i, o.z + sz}
                      : rotation == 1 ? Coord{o.x + sx, o.z + i}
                      : rotation == 2 ? Coord{o.x + i, o.z - 1}
                                      : Coord{o.x - 1, o.z + i};
        if (grid.inBounds(c) && grid.at(c).hasRoad()) return true;
    }
    return false;
}

// Tries a definition at every rotation and returns the first that validates.
bool tryPlace(WorldGrid& grid, BuildingRegistry& registry, const BuildingDef& def,
              Coord origin, Rng& rng, int& placed, int& rejected, int facing = -1) {
    const int startRotation = facing >= 0 ? facing : rng.range(0, 4);
    const int tries = facing >= 0 ? 1 : 4;
    for (int r = 0; r < tries; ++r) {
        const int rotation = (startRotation + r) & 3;
        if (def.requiresRoad && !frontsRoad(grid, def, origin, rotation)) continue;
        if (registry.validate(def, origin, rotation) != PlacementResult::Ok) continue;
        if (registry.place(grid, def, origin, rotation,
                           int32_t(rng.nextUInt() & 0x7FFFFFFF)) >= 0) {
            ++placed;
            return true;
        }
    }
    ++rejected;
    return false;
}

} // namespace

TownReport buildTown(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                     Coord centre, int32_t seed, int radius) {
    TownReport report;
    report.centre = centre;
    Rng rng(seed);

    // ---- street grid -------------------------------------------------------
    // Avenues on the spine, streets on the blocks between them.
    constexpr int block = 6;
    int bridges = 0;

    dragRoad(grid, roads, {centre.x - radius, centre.z}, {centre.x + radius, centre.z},
             RoadClass::Avenue, bridges);
    dragRoad(grid, roads, {centre.x, centre.z - radius}, {centre.x, centre.z + radius},
             RoadClass::Avenue, bridges);

    for (int offset = block; offset <= radius; offset += block) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const int z = centre.z + sign * offset;
            dragRoad(grid, roads, {centre.x - radius, z}, {centre.x + radius, z},
                     RoadClass::Street, bridges);
            const int x = centre.x + sign * offset;
            dragRoad(grid, roads, {x, centre.z - radius}, {x, centre.z + radius},
                     RoadClass::Street, bridges);
        }
    }

    // A few dirt tracks reaching into the countryside.
    for (int i = 0; i < 4; ++i) {
        const Coord from{centre.x + rng.range(-radius, radius),
                         centre.z + rng.range(-radius, radius)};
        const Coord to{from.x + rng.range(-14, 14), from.z + rng.range(-14, 14)};
        dragRoad(grid, roads, from, to, RoadClass::Dirt, bridges);
    }

    roads.refresh(grid);
    report.roadTiles   = roads.tileCount();
    report.bridgeTiles = bridges;

    // ---- buildings ---------------------------------------------------------
    // Density falls off with distance from the centre, the way a real town
    // thins out: towers downtown, houses in the middle, farms at the edge.
    const BuildingDef* towers[]   = {buildingdb::get("grow_res_tower"),
                                     buildingdb::get("grow_off_tower"),
                                     buildingdb::get("grow_res_block")};
    const BuildingDef* midRise[]  = {buildingdb::get("grow_res_terrace"),
                                     buildingdb::get("grow_com_parade"),
                                     buildingdb::get("grow_off_low"),
                                     buildingdb::get("grow_com_store")};
    const BuildingDef* houses[]   = {buildingdb::get("grow_res_cottage"),
                                     buildingdb::get("grow_res_house"),
                                     buildingdb::get("grow_com_shop")};
    const BuildingDef* rural[]    = {buildingdb::get("farmhouse"),
                                     buildingdb::get("barn"),
                                     buildingdb::get("granary"),
                                     buildingdb::get("windmill")};
    const BuildingDef* industry[] = {buildingdb::get("grow_ind_workshop"),
                                     buildingdb::get("grow_ind_works"),
                                     buildingdb::get("warehouse")};
    const BuildingDef* civic[]    = {buildingdb::get("town_hall"),
                                     buildingdb::get("church"),
                                     buildingdb::get("school_primary"),
                                     buildingdb::get("clinic"),
                                     buildingdb::get("police_post"),
                                     buildingdb::get("fire_post"),
                                     buildingdb::get("park_small"),
                                     buildingdb::get("plaza"),
                                     buildingdb::get("market")};

    // Utilities, placed out towards the edge of town the way a player would
    // keep a power station away from the housing.
    const BuildingDef* utilities[] = {buildingdb::get("power_coal"),
                                      buildingdb::get("power_solar"),
                                      buildingdb::get("water_pump"),
                                      buildingdb::get("water_tower"),
                                      buildingdb::get("sewage_treatment"),
                                      buildingdb::get("water_treatment"),
                                      buildingdb::get("power_substation")};
    // Several of each: one pump does not reach a whole town, and a city that
    // is permanently half-supplied slowly loses its buildings.
    for (const BuildingDef* def : utilities) {
        if (!def) continue;
        // Substations and towers are what carry the grid out to the edge of
        // town, so there are more of them than there are sources.
        const int wanted = def->id == "power_substation" ? 6
                         : def->sewageCapacity > 0.01f   ? 5
                         : def->waterProduced  > 0.01f   ? 4 : 2;
        for (int n = 0; n < wanted; ++n)
            for (int attempt = 0; attempt < 140; ++attempt) {
                const int sign = rng.chance(0.5f) ? 1 : -1;
                const Coord origin{centre.x + sign * rng.range(10, radius),
                                   centre.z + rng.range(-radius, radius)};
                if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected))
                    break;
            }
    }

    // Landmarks first, so they get the best plots near the centre.
    for (const BuildingDef* def : civic) {
        if (!def) continue;
        for (int attempt = 0; attempt < 90; ++attempt) {
            const Coord origin{centre.x + rng.range(-12, 13), centre.z + rng.range(-12, 13)};
            if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected))
                break;
        }
    }

    // Then fill the blocks. Plots are offered beside existing road tiles
    // rather than at random coordinates: buildings need frontage, so random
    // placement spends almost all its attempts on plots with no road at all.
    std::vector<Coord> frontage;
    frontage.reserve(size_t(radius * radius));
    for (int z = centre.z - radius - 2; z <= centre.z + radius + 2; ++z)
        for (int x = centre.x - radius - 2; x <= centre.x + radius + 2; ++x) {
            const Coord c{x, z};
            if (!grid.inBounds(c)) continue;
            if (roads.allowsFrontage(c)) frontage.push_back(c);
        }
    rng.shuffle(frontage);

    for (const Coord& road : frontage) {
        // The plot sits on one side of the road, far enough back that its
        // footprint does not start on the carriageway.
        for (const Coord& step : {Coord{1, 0}, Coord{-1, 0}, Coord{0, 1}, Coord{0, -1}}) {
            const int dx = road.x - centre.x;
            const int dz = road.z - centre.z;
            const float distance = std::sqrt(float(dx * dx + dz * dz));

            const BuildingDef* def = nullptr;
            if (distance < 7.0f) {
                def = towers[rng.range(0, 3)];
            } else if (distance < 13.0f) {
                def = midRise[rng.range(0, 4)];
            } else if (distance < 19.0f) {
                // Industry clusters on one side of town rather than scattering.
                def = (dx > 8 && rng.chance(0.45f)) ? industry[rng.range(0, 3)]
                                                    : houses[rng.range(0, 3)];
            } else {
                // Windmills are landmarks, not housing stock: one every so
                // often reads as countryside, a field of them reads as a bug.
                if (rng.chance(0.45f))
                    def = rng.chance(0.08f) ? rural[3] : rural[rng.range(0, 3)];
                else
                    def = houses[rng.range(0, 3)];
            }
            if (!def) continue;

            // Step off the road by one tile, then back off by the footprint on
            // the near side so the building faces the street.
            // The door is on +Z, which rotations 0..3 turn to +Z, +X, -Z, -X.
            const int facing = step.x > 0 ? 3 : step.x < 0 ? 1 : step.z > 0 ? 2 : 0;
            const int sx = facing % 2 == 0 ? def->sizeX : def->sizeZ;
            const int sz = facing % 2 == 0 ? def->sizeZ : def->sizeX;
            Coord origin{road.x + step.x, road.z + step.z};
            if (step.x < 0) origin.x -= sx - 1;
            if (step.z < 0) origin.z -= sz - 1;

            if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected,
                         facing))
                continue;
        }
    }

    // Zone the band behind each road, not just the tiles touching it. A
    // one-tile ribbon cannot hold a 2x2 building, so growth had nowhere to
    // go even with every zone painted and demand at maximum.
    for (const Coord& road : frontage)
        for (const Coord& c : gridmath::disc(road, 3.2f)) {
            if (!grid.inBounds(c)) continue;
            Tile& t = grid.at(c);
            if (t.isWater() || t.hasRoad() || t.isOccupied()) continue;
            if ((t.flags & TF_Blocked) != 0) continue;
            if (t.zone != ZoneType::None) continue;

            const int dx = c.x - centre.x;
            const int dz = c.z - centre.z;
            const float distance = std::sqrt(float(dx * dx + dz * dz));

            // Chosen from the block the tile sits in rather than per tile.
            // Painted at random, neighbouring tiles disagree and a 2x2
            // footprint almost never finds four matching tiles, so nothing
            // can ever grow on it.
            const int blockX = (c.x + 1000) / 4;
            const int blockZ = (c.z + 1000) / 4;
            uint32_t h = uint32_t(blockX) * 374761393u + uint32_t(blockZ) * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            const float roll = float((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;

            ZoneType zone;
            if (distance < 8.0f)       zone = roll < 0.45f ? ZoneType::ResidentialHigh
                                                           : ZoneType::CommercialHigh;
            else if (distance < 14.0f) zone = roll < 0.55f ? ZoneType::ResidentialMedium
                                                           : ZoneType::CommercialLow;
            else if (distance < 18.0f) zone = (dx > 8 && roll < 0.5f) ? ZoneType::Industrial
                                                                      : ZoneType::ResidentialLow;
            else                       zone = roll < 0.82f ? ZoneType::Farmland
                                                           : ZoneType::ResidentialLow;
            t.zone = zone;
            ++report.zonedTiles;
            if (zone == ZoneType::Farmland) {
                ++report.farmTiles;
                // Keep the one furthest out, which is the middle of a block of
                // fields rather than a stray tile on the town's edge.
                if (!report.farmSample.valid() ||
                    gridmath::euclidean(c, centre) > gridmath::euclidean(report.farmSample, centre))
                    report.farmSample = c;
            }
        }

    for (const BuildingInstance& b : registry.buildings()) {
        if (!b.def || !b.def->requiresRoad) continue;
        ++report.needFrontage;
        if (frontsRoad(grid, *b.def, b.origin, b.rotation)) ++report.facingRoad;
    }

    registry.refresh(grid);
    return report;
}

} // namespace cityscape::demo
