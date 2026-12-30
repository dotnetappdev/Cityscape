#include "sim/bus_lines.h"
#include "sim/districts.h"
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

    // Straight runs only: a diagonal lays tiles that touch at their corners
    // and never join, which reads as loose squares dropped on the grass.
    const Coord step{(to.x > from.x) - (to.x < from.x), (to.z > from.z) - (to.z < from.z)};
    if (step.x != 0 && step.z != 0) return 0;

    // Where the line follows a river rather than crossing it, leave a gap.
    constexpr int kLongestBridge = 9;
    std::vector<char> tooLong(size_t(steps) + 1, 0);
    for (int i = 0; i <= steps;) {
        int j = i;
        while (j <= steps && grid.inBounds(from.x + step.x * j, from.z + step.z * j) &&
               grid.at(from.x + step.x * j, from.z + step.z * j).isWater()) ++j;
        const bool open = i == 0 || j > steps;      // starts or ends in the water
        if (j - i > kLongestBridge || (j > i && open))
            std::fill(tooLong.begin() + i, tooLong.begin() + std::min(j, steps + 1), 1);
        i = std::max(j, i + 1);
    }

    for (int i = 0; i <= steps; ++i) {
        const Coord c{from.x + step.x * i, from.z + step.z * i};
        if (!grid.inBounds(c) || tooLong[size_t(i)]) continue;
        if (roads.hasRoad(c) && (rc == RoadClass::Dirt || roads.isBridge(c))) continue;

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
              Coord origin, Rng& rng, int& placed, int& rejected, int facing = -1,
              bool anyFacing = false) {
    const int startRotation = facing >= 0 ? facing : rng.range(0, 4);
    const int tries = facing >= 0 ? 1 : 4;
    for (int r = 0; r < tries; ++r) {
        const int rotation = (startRotation + r) & 3;
        if (!anyFacing && def.requiresRoad && !frontsRoad(grid, def, origin, rotation)) continue;
        if (registry.validate(def, origin, rotation) != PlacementResult::Ok) continue;
        if (registry.place(grid, def, origin, rotation,
                           registry.freshSeed(def, origin, int32_t(rng.nextUInt() & 0x7FFFFFFF))) >= 0) {
            ++placed;
            return true;
        }
    }
    ++rejected;
    return false;
}

// A rectangle of open ground with its own frame, u along the front and v from
// the far side towards the road, and one road back to the town.
struct Site { Coord o{}; int turn = -1, W = 0, D = 0; float score = 1.0e9f; };       // turn: the way +v points. 0 +Z, 1 +X, 2 -Z, 3 -X
Coord tileOf(const Site& s, int u, int v) {
    switch (s.turn) { case 0: return {s.o.x + u, s.o.z + v}; case 1: return {s.o.x + v, s.o.z + u}; case 2: return {s.o.x + u, s.o.z + s.D - 1 - v}; default: return {s.o.x + s.D - 1 - v, s.o.z + u}; }
}
enum class Shore { None, Near, Touching };

// Finds one, levels it, and lays its road (row `gateV`, column `gateU`) home.
bool claimSite(WorldGrid& grid, RoadNetwork& roads, Coord centre, int radius, int W, int D, int gateU, int gateV, int away, Shore shore, Site& best) {
    std::vector<Site> sites;
    for (int turn = 0; turn < 4; ++turn) {
        const int w = turn % 2 ? D : W, d = turn % 2 ? W : D;
        for (int z = 3; z + d < grid.depth() - 3; ++z)
            for (int x = 3; x + w < grid.width() - 3; ++x) {
                Site s{{x, z}, turn, W, D, 0.0f};
                const int gap = std::max({centre.x - radius - (x + w), x - centre.x - radius, centre.z - radius - (z + d), z - centre.z - radius});
                if (gap < away || gap > 70) continue;
                float lo = 1.0e9f, hi = -1.0e9f; bool clear = true;
                for (int v = 0; v < D && clear; ++v)
                    for (int u = 0; u < W; ++u) {
                        const Tile& t = grid.at(tileOf(s, u, v));
                        if (t.isWater() || t.hasRoad() || t.buildingId >= 0 || (t.flags & (TF_Blocked | TF_Rail))) { clear = false; break; }
                        lo = std::min(lo, t.height); hi = std::max(hi, t.height);
                    }
                // No road along its edge: those corners could not be levelled.
                for (int i = -1; i <= w && clear; ++i) clear = !grid.at(x + i, z - 1).hasRoad() && !grid.at(x + i, z + d).hasRoad();
                for (int i = -1; i <= d && clear; ++i) clear = !grid.at(x - 1, z + i).hasRoad() && !grid.at(x + w, z + i).hasRoad();
                if (!clear || hi - lo > (shore == Shore::Touching ? 6.0f : 3.4f)) continue;
                int wet = 0, edge = 0, sea = 0;
                for (int u = 0; u < W; ++u) {
                    const Coord e = tileOf(s, u, -1); edge += grid.inBounds(e) && grid.at(e).isWater();
                    for (int v = -10; v < 0; v += 2) { const Coord c = tileOf(s, u, v); const bool water = grid.inBounds(c) && grid.at(c).isWater(); wet += water; sea += water && grid.getWaterLevel(c) < 0.05f; }
                }
                if (shore == Shore::Touching && (edge * 5 < W * 2 || sea < W * 2)) continue;
                s.score = float(gap) * 0.55f + (hi - lo) * 7.0f - (shore == Shore::None ? 0.0f : float(std::min(wet, W * 3)) * 0.7f) + (shore == Shore::Touching ? float(W - edge) * 4.0f : 0.0f);
                sites.push_back(s);
            }
    }
    std::sort(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.score < b.score; });

    // The best one that a road can reach over dry land.
    std::vector<Coord> link;
    const int gw = grid.width();
    const auto idx = [&](Coord c) { return size_t(c.z * gw + c.x); };
    for (size_t k = 0, tried = 0; k < sites.size() && tried < 40; k += 1 + sites.size() / 400, ++tried) {
        const Site& s = sites[k];
        const Coord gate = tileOf(s, gateU, gateV);
        std::vector<int32_t> from(size_t(gw) * size_t(grid.depth()), -2);
        std::vector<Coord> queue{gate};
        from[idx(gate)] = -1;
        for (int u = 0; u < W; ++u) if (u != gateU) { const Coord c = tileOf(s, u, gateV); from[idx(c)] = -1; queue.push_back(c); }
        Coord reached = Coord::invalid();
        const int w = s.turn % 2 ? D : W, d = s.turn % 2 ? W : D;
        // In the site's own frame. The road may leave its row outwards, or off
        // either end, and past the car parks only along the drive.
        const auto barred = [&](Coord c) {
            const int a = c.x - s.o.x, b = c.z - s.o.z;
            const int u = s.turn % 2 ? b : a, v = s.turn == 0 ? b : s.turn == 1 ? a : s.turn == 2 ? d - 1 - b : w - 1 - a;
            if (u < -1 || v < -1 || u > W || v > D) return false;
            if (v == gateV) return false;
            return !(v > gateV && (u == gateU || v >= D));
        };
        for (size_t q = 0; q < queue.size() && !reached.valid(); ++q)
            for (const Coord& step : gridmath::kNeighbours4) {
                const Coord c = queue[q] + step;
                if (!grid.inBounds(c) || from[idx(c)] != -2) continue;
                const Tile& t = grid.at(c);
                if (barred(c) && !t.hasRoad()) continue;
                if (t.isWater() || t.buildingId >= 0 || (t.flags & (TF_Blocked | TF_Rail))) continue;
                if (std::fabs(t.height - grid.at(queue[q]).height) > 0.75f) continue;
                from[idx(c)] = int32_t(queue[q].z * gw + queue[q].x);
                if (t.hasRoad()) { reached = c; break; }
                queue.push_back(c);
            }
        if (!reached.valid()) continue;
        best = s; link.clear();
        for (int32_t at = from[idx(reached)]; at >= 0; at = from[size_t(at)]) link.push_back({at % gw, at / gw});
        break;
    }
    if (best.turn < 0) return false;

    // Level the ground, keeping it clear of the water, and ease the edges in.
    const int w = best.turn % 2 ? D : W, d = best.turn % 2 ? W : D;
    const float water = grid.highestAdjacentWaterLevel({best.o.x - 5, best.o.z - 5}, w + 10, d + 10) + 0.22f;
    const float level = shore == Shore::Touching ? std::max(0.42f, std::min(1.1f, grid.averageCornerHeight(best.o, w, d))) : std::max({grid.averageCornerHeight(best.o, w, d), 0.45f, water});
    grid.levelFootprintTo(best.o, w, d, level);
    for (int ring = 1; ring <= 4; ++ring)
        for (int z = best.o.z - ring; z <= best.o.z + d + ring; ++z)
            for (int x = best.o.x - ring; x <= best.o.x + w + ring; ++x) {
                const bool edge = x == best.o.x - ring || x == best.o.x + w + ring || z == best.o.z - ring || z == best.o.z + d + ring;
                if (!edge || !grid.inBounds(x, z) || !grid.inBounds(x - 1, z - 1)) continue;
                bool fixed = false;
                for (int q = 0; q < 4; ++q) { const Tile& t = grid.at(x - (q & 1), z - (q >> 1)); fixed |= t.isWater() || t.hasRoad() || t.buildingId >= 0; }
                // The bank of anything wet stays as it is.
                for (int qz = -2; qz <= 1; ++qz) for (int qx = -2; qx <= 1; ++qx) if (grid.inBounds(x + qx, z + qz)) fixed |= grid.at(x + qx, z + qz).isWater();
                if (!fixed) grid.setCorner(x, z, lerpf(level, grid.getCorner(x, z), float(ring) / 5.0f));
            }
    grid.rebuildTileHeights();
    for (int z = best.o.z - 4; z < best.o.z + d + 4; ++z)
        for (int x = best.o.x - 4; x < best.o.x + w + 4; ++x) if (grid.inBounds(x, z)) grid.at(x, z).treeDensity = 0;

    for (int u = 0; u < W; ++u) roads.place(grid, tileOf(best, u, gateV), RoadClass::Street);
    std::vector<Coord> route;
    for (const Coord& c : link) if (!roads.hasRoad(c) && roads.place(grid, c, RoadClass::Street)) route.push_back(c);
    roads.grade(grid, route);
    return true;
}

// A building at u,v of a site, facing the road (side 0) or away from it (1).
bool putOn(WorldGrid& grid, BuildingRegistry& registry, const Site& s, const std::string& id, int u, int v, int side, int seed) {
    const BuildingDef* def = buildingdb::get(id);
    if (!def) return false;
    const Coord a = tileOf(s, u, v), b = tileOf(s, u + def->sizeX - 1, v + def->sizeZ - 1);
    const Coord o{std::min(a.x, b.x), std::min(a.z, b.z)};
    const int turn = (s.turn + (side ? 2 : 0)) & 3;
    const PlacementResult ok = registry.validate(*def, o, turn);
    if (ok != PlacementResult::Ok) { std::printf("site     : %s refused, %s\n", id.c_str(), describe(ok)); return false; }
    return registry.place(grid, *def, o, turn, seed) >= 0;
}

// An airport out on the coast: runway along the water, stands, terminal, piers,
// tower and hangars behind it, the car park and hotel across a road.
int buildAirport(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry, Coord centre, int radius) {
    constexpr int kRoadRow = 10;
    Site s; bool wide = true;
    if (!claimSite(grid, roads, centre, radius, 24, 14, 9, kRoadRow, 11, Shore::Near, s)) {
        wide = false; s = Site{};
        if (!claimSite(grid, roads, centre, radius, 18, 14, 9, kRoadRow, 11, Shore::Near, s)) return 0;
    }
    int built = 0;
    const auto put = [&](const char* id, int u, int v, int side) { built += putOn(grid, registry, s, id, u, v, side, 100 + built); };
    // Planes come in over whichever end points away from town.
    const Coord u0 = tileOf(s, 0, 1), u1 = tileOf(s, s.W - 1, 1);
    const bool flip = gridmath::euclidean(u0, centre) < gridmath::euclidean(u1, centre);
    const float a = float(s.turn) * 90.0f * kDeg2Rad;
    const bool ahead = std::cos(a) * float(u1.x - u0.x) - std::sin(a) * float(u1.z - u0.z) > 0.0f;
    put("runway_long", wide ? 3 : 0, 0, ahead == flip ? 1 : 0);
    for (int i = 0; i < (wide ? 4 : 3); ++i) put("airport_apron", i * 6, 3, 0);
    put("airport_terminal", 6, 6, 0);
    put("hangar", 0, 6, 1);
    if (wide) { put("airport_pier", 12, 6, 0); put("hangar", 19, 6, 1); put("control_tower", 4, 8, 0); }
    else      { put("hangar", 14, 6, 1); put("control_tower", 12, 8, 0); put("power_substation", 4, 8, 0); }
    put("car_park", 0, 11, 1); put("car_park", 3, 11, 1); put("car_park", 6, 11, 1); put("airport_hotel", 10, 11, 1);
    if (wide) { put("car_park", 13, 11, 1); put("car_park", 16, 11, 1); put("power_substation", 19, 11, 1); put("fire_post", 21, 11, 1); }
    else      { put("water_tower", 13, 11, 1); put("car_park", 15, 11, 1); }
    std::printf("airport  : %d buildings at %d %d, facing %d%s\n", built, s.o.x, s.o.z, s.turn, wide ? "" : ", small");
    return built;
}

// Something that wants a place of its own at the end of a road.
// What an age would build where the modern town has this.
const BuildingDef* fitting(const BuildingDef* d, int age, Rng& rng) {
    if (!d) return nullptr;
    const auto any = [&](std::initializer_list<const char*> ids) { return buildingdb::get(*(ids.begin() + rng.range(0, int(ids.size())))); };
    const bool shop = d->archetype == BuildingArchetype::Shop || d->archetype == BuildingArchetype::BigBox, works = d->growsIn == ZoneType::Industrial || d->id == "warehouse";
    if (age == 4) return d->id == "grow_off_tower" ? any({"grow_space_spire", "grow_off_tower"}) : d->id == "grow_res_block" || d->id == "grow_res_tower" ? any({"grow_space_garden", "grow_res_tower", "grow_space_garden"}) : d->id == "grow_res_house" && rng.chance(0.4f) ? any({"grow_space_home"}) : d->id == "grow_com_parade" && rng.chance(0.6f) ? any({"grow_space_shop"}) : d->growsIn == ZoneType::Industrial && rng.chance(0.4f) ? any({"grow_space_works"}) : d;
    if (d->age <= age && d->lastAge >= age && !(age < 2 && d->isGrowable && d->age > age)) return d;
    if (!d->isGrowable && d->id != "warehouse") return nullptr;
    if (age == 0) return shop ? any({"grow_stone_barter"}) : works ? any({"grow_stone_flint"}) : any({"grow_stone_hut", "grow_stone_hut", "grow_stone_longhouse"});
    if (age == 1) return shop ? any({"grow_med_shop"}) : works ? any({"grow_med_smithy"}) : any({"grow_med_cottage", "grow_med_townhouse", "grow_med_townhouse"});
    return shop ? any({"grow_com_parade", "grow_com_shop"}) : works ? any({"grow_ind_works"}) : any({"grow_res_terrace", "grow_res_house", "grow_res_terrace"});
}

int buildOutpost(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry, Coord centre, int radius, const char* id, int away, Shore shore) {
    const BuildingDef* def = buildingdb::get(id);
    Site s;
    if (def && def->age > registry.age) return 0;
    if (!def || !claimSite(grid, roads, centre, radius, def->sizeX, def->sizeZ + 1, def->sizeX / 2, def->sizeZ, away, shore, s)) { std::printf("outpost  : no room for %s\n", id); return 0; }
    // The road up the hill may have pulled the corners about.
    const Coord p = tileOf(s, 0, 0), q = tileOf(s, def->sizeX - 1, def->sizeZ - 1); const Coord o{std::min(p.x, q.x), std::min(p.z, q.z)};
    const int sx = std::abs(p.x - q.x) + 1, sz = std::abs(p.z - q.z) + 1;
    grid.levelFootprintTo(o, sx, sz, std::max(0.42f, grid.averageCornerHeight(o, sx, sz))); grid.rebuildTileHeights(); roads.markAllDirty();
    const bool ok = putOn(grid, registry, s, id, 0, 0, 0, 7);
    std::printf("outpost  : %s at %d %d, facing %d\n", id, s.o.x, s.o.z, s.turn);
    return ok;
}

} // namespace

void planTown(const WorldGrid& grid, const RoadNetwork& roads, Coord centre, Districts& d, BusLines& lines) {
    const auto wash = [&](int which, int x, int z, float r, std::initializer_list<Policy> rules) { d.active = which; d.paint(grid, {centre.x + x, centre.z + z}, r, false); for (Policy p : rules) if (!d.list[which].has(p)) d.list[which].toggle(p); };
    wash(0, 0, 0, 13.0f, {Policy::NoLorries, Policy::Recycling});
    wash(1, 21, 4, 11.0f, {Policy::Recycling, Policy::SmokeAlarms}); wash(1, 20, -10, 7.0f, {});
    wash(2, -22, 3, 11.0f, {Policy::Watch, Policy::LowRise}); wash(3, 0, -23, 10.0f, {Policy::SaveEnergy, Policy::CycleLanes});
    d.active = 0; d.list[1].taxShift = 2;
    // The nearest street to each of a ring of points.
    const auto ring = [&](std::initializer_list<Coord> around) {
        if (!lines.startNew()) return;
        for (const Coord& want : around) {
            Coord best = Coord::invalid(); int near = 9;
            for (int z = -5; z <= 5; ++z) for (int x = -5; x <= 5; ++x) { const Coord c{centre.x + want.x + x, centre.z + want.z + z}; if (grid.inBounds(c) && roads.isDrivable(c) && !roads.isBridge(c) && std::abs(x) + std::abs(z) < near) { near = std::abs(x) + std::abs(z); best = c; } }
            if (best.valid()) lines.addStop(roads, best);
        }
        lines.finish();
    };
    ring({{14, 0}, {10, 10}, {0, 15}, {-10, 10}, {-15, 0}, {-10, -10}, {0, -15}, {10, -10}});
    ring({{-26, 0}, {-16, 3}, {-6, 1}, {5, -1}, {16, 2}, {27, 1}, {16, 9}, {0, 7}, {-16, 9}});
    lines.line[0].buses = 3; lines.line[1].buses = 3;
}

TownReport buildTown(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                     Coord centre, int32_t seed, int radius, int age) {
    TownReport report;
    report.centre = centre;
    Rng rng(seed);

    // ---- street grid -------------------------------------------------------
    // Avenues on the spine, streets on the blocks between them.
    constexpr int block = 6;
    int bridges = 0;

    dragRoad(grid, roads, {centre.x - radius, centre.z}, {centre.x + radius, centre.z},
             age >= 3 ? RoadClass::Boulevard : RoadClass::Avenue, bridges);
    dragRoad(grid, roads, {centre.x, centre.z - radius}, {centre.x, centre.z + radius},
             age >= 3 ? RoadClass::Boulevard : RoadClass::Avenue, bridges);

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

    // Farm lanes, carrying the outer streets on into the countryside.
    for (int i = 0; i < 6; ++i) {
        const int along = rng.range(-radius / block, radius / block + 1) * block;
        const int reach = rng.range(6, 13), side = i % 2 == 0 ? 1 : -1;
        if (i < 3)
            dragRoad(grid, roads, {centre.x + side * (radius + 1), centre.z + along},
                     {centre.x + side * (radius + reach), centre.z + along}, RoadClass::Dirt, bridges);
        else
            dragRoad(grid, roads, {centre.x + along, centre.z + side * (radius + 1)},
                     {centre.x + along, centre.z + side * (radius + reach)}, RoadClass::Dirt, bridges);
    }

    roads.settleWide(grid);

    // Take up bridges that never reached the far bank, and fragments of road
    // cut off from the rest.
    for (bool again = true; again;) {
        again = false;
        for (int z = 0; z < grid.depth(); ++z)
            for (int x = 0; x < grid.width(); ++x) {
                const Coord c{x, z};
                if (!roads.isBridge(c)) continue;
                int ways = 0;
                for (const Coord& d : gridmath::kNeighbours4) ways += roads.hasRoad(c + d) ? 1 : 0;
                if (ways <= 1 && roads.remove(grid, c)) { --bridges; again = true; }
            }
    }
    std::vector<Coord> all;
    {
        std::vector<char> seen(size_t(grid.width()) * size_t(grid.depth()), 0);
        for (int z = 0; z < grid.depth(); ++z)
            for (int x = 0; x < grid.width(); ++x) {
                if (!roads.hasRoad({x, z}) || seen[size_t(z * grid.width() + x)]) continue;
                std::vector<Coord> part{{x, z}};
                seen[size_t(z * grid.width() + x)] = 1;
                for (size_t k = 0; k < part.size(); ++k)
                    for (const Coord& d : gridmath::kNeighbours4) {
                        const Coord n = part[k] + d;
                        if (!roads.hasRoad(n) || seen[size_t(n.z * grid.width() + n.x)]) continue;
                        seen[size_t(n.z * grid.width() + n.x)] = 1;
                        part.push_back(n);
                    }
                if (part.size() < 12) for (const Coord& c : part) roads.remove(grid, c);
                else all.insert(all.end(), part.begin(), part.end());
            }
    }
    roads.grade(grid, all);

    roads.refresh(grid);
    report.roadTiles   = roads.tileCount();
    report.bridgeTiles = bridges;

    registry.age = age;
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

    // What this age is known for.
    static const char* pride[5][9] = {{"stone_circle", "big_fire", "painted_cave", "healer_hut", "watch_post", "barrow", "well", "healer_hut", nullptr}, {"castle", "monastery", "market", "church", "med_inn", "watch_post", "stone_circle", "healer_hut", "cemetery"}, {"cemetery_large", "castle", nullptr}, {"cemetery_large", nullptr}, {"cemetery_large", "power_fusion", "castle", nullptr}};
    if (age == 4) for (int i = 0; i < 26; ++i) {                // a skyline, before the houses take the middle
        const BuildingDef* def = buildingdb::get(i < 2 ? "power_fusion" : i % 3 == 0 ? "grow_space_spire" : i % 3 == 1 ? "grow_space_garden" : i % 6 == 2 ? "grow_res_tower" : "grow_space_garden");
        for (int attempt = 0; attempt < 700; ++attempt) { const float a = rng.range(0.0f, kTwoPi), d = i < 2 ? rng.range(14.0f, 24.0f) : rng.range(1.0f, 15.0f); if (tryPlace(grid, registry, *def, {centre.x + int(std::cos(a) * d), centre.z + int(std::sin(a) * d)}, rng, report.buildings, report.rejected)) break; }
    }
    for (const char* id : pride[age]) if (const BuildingDef* def = id ? buildingdb::get(id) : nullptr)
        for (int attempt = 0; attempt < 1500; ++attempt) {
            const float a = rng.range(0.0f, kTwoPi), d = rng.range(2.0f, float(radius) * (def->sizeX > 3 ? 1.1f : 0.6f));
            if (tryPlace(grid, registry, *def, {centre.x + int(std::cos(a) * d) - def->sizeX / 2, centre.z + int(std::sin(a) * d) - def->sizeZ / 2}, rng, report.buildings, report.rejected)) break;
        }

    // Utilities, placed out towards the edge of town the way a player would
    // keep a power station away from the housing.
    const BuildingDef* utilities[] = {buildingdb::get("power_coal"),
                                      buildingdb::get("power_gas"),
                                      buildingdb::get("power_solar"),
                                      buildingdb::get("water_pump"),
                                      buildingdb::get("water_tower"),
                                      buildingdb::get("sewage_treatment"),
                                      buildingdb::get("water_treatment"),
                                      buildingdb::get("power_substation")};
    // Several of each: one pump does not reach a whole town, and a city that
    // is permanently half-supplied slowly loses its buildings.
    for (const BuildingDef* def : utilities) {
        if (!def || def->age > age) continue;
        if (age == 4 && (def->id == "power_coal" || def->id == "power_gas")) continue;       // fusion does it all
        // Substations and towers are what carry the grid out to the edge of
        // town, so there are more of them than there are sources.
        const int wanted = def->id == "power_substation" ? 6
                         : def->sewageCapacity > 0.01f   ? 6
                         : def->waterProduced  > 0.01f   ? 11 : 5;
        for (int n = 0; n < wanted; ++n)
            // Each one tries its own sector first, so they spread round the
            // town instead of all serving the same corner of it.
            for (int attempt = 0; attempt < 1600; ++attempt) {
                const float a = (float(n) + rng.range(0.0f, 1.0f) + float(attempt) / 400.0f) *
                                kTwoPi / float(wanted);
                const float d = rng.range(6.0f, float(radius));
                const Coord origin{centre.x + int(std::cos(a) * d), centre.z + int(std::sin(a) * d)};
                if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected,
                             -1, true))
                    break;
            }
    }

    // A railway along one side of town, where it is all dry land and only ever
    // meets a street square on, with a station either end.
    if (age >= 2) {
        int best = 1 << 30, at = 0; bool alongX = true;
        const int reach = radius + 14;
        for (int pass = 0; pass < 2; ++pass)
            for (int k = -radius - 3; k <= radius + 3; ++k) {
                if (std::abs(k) < radius / 3) continue;
                int score = std::abs(std::abs(k) - radius * 2 / 3);
                for (int i = -reach; i <= reach && score < best; ++i) {
                    const Coord c = pass == 0 ? Coord{centre.x + i, centre.z + k} : Coord{centre.x + k, centre.z + i};
                    if (!grid.inBounds(c)) { score += 40; continue; }
                    if (roads.rails().refuses(grid, roads, c)) score += 1000;
                    else if (roads.hasRoad(c) && (roads.maskAt(c) == 0x3) == (pass == 0)) score += 1000;    // running along the street
                    if (grid.at(c).isWater()) score += 12;
                }
                if (score < best) { best = score; at = k; alongX = pass == 0; }
            }
        if (best < 1000) {
            std::vector<Coord> run;
            for (int i = -reach; i <= reach; ++i) {
                const Coord c = alongX ? Coord{centre.x + i, centre.z + at} : Coord{centre.x + at, centre.z + i};
                if (roads.rails().place(grid, roads, c)) run.push_back(c);
            }
            roads.rails().grade(grid, roads, run);
            const BuildingDef* station = buildingdb::get("train_station");
            for (int half : {-1, 1}) {
                bool done = false;
                for (int i = 4; i <= radius && !done; ++i)
                    for (int side : {0, 1}) {
                        const int along = half * i;
                        // Its back to the track, whichever side it stands on.
                        Coord o; int turn;
                        if (alongX) { o = {centre.x + along, side ? centre.z + at + 1 : centre.z + at - station->sizeZ}; turn = side ? 0 : 2; }
                        else        { o = {side ? centre.x + at + 1 : centre.x + at - station->sizeZ, centre.z + along}; turn = side ? 1 : 3; }
                        if (registry.validate(*station, o, turn) != PlacementResult::Ok) continue;
                        if (registry.place(grid, *station, o, turn, rng.range(0, 1 << 20)) >= 0) { ++report.buildings; done = true; break; }
                    }
            }
        }
    }
    // A harbour, wherever a street comes nearest the water: the widest water it
    // can find, so the ships have somewhere to come from.
    if (const BuildingDef* def = buildingdb::get("dock"); def && age >= def->age) {
        Coord spot = Coord::invalid(); int turn = 0; float best = -1.0f;
        for (int z = centre.z - radius - 14; z <= centre.z + radius + 14; ++z)
            for (int x = centre.x - radius - 14; x <= centre.x + radius + 14; ++x)
                for (int r = 0; r < 4; ++r) {
                    if (registry.validate(*def, {x, z}, r) != PlacementResult::Ok || !frontsRoad(grid, *def, {x, z}, r)) continue;
                    int wet = 0;
                    for (int dz = -8; dz <= 8; dz += 2) for (int dx = -8; dx <= 8; dx += 2) wet += grid.inBounds(x + dx, z + dz) && grid.at(x + dx, z + dz).isWater();
                    if (float(wet) > best) { best = float(wet); spot = {x, z}; turn = r; }
                }
        if (spot.valid() && registry.place(grid, *def, spot, turn, 3) >= 0) { ++report.buildings; std::printf("harbour  : dock at %d %d\n", spot.x, spot.z); }
    }
    Rng street(seed ^ 0x51); if (age == 2 || age == 3) for (const char* id : {"car_dealer", "car_dealer", "bank", "cinema", "gym", "bank", "arcade", "bowling", "multiplex"}) if (const BuildingDef* def = buildingdb::get(id))
        for (int attempt = 0; attempt < 4000; ++attempt) { const float a = street.range(0.0f, kTwoPi), d = street.range(3.0f, float(radius) * 0.8f); if (tryPlace(grid, registry, *def, {centre.x + int(std::cos(a) * d) - 1, centre.z + int(std::sin(a) * d) - 1}, street, report.buildings, report.rejected)) break; }

    if (age >= 3) report.buildings += buildAirport(grid, roads, registry, centre, radius);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "naval_yard", 3, Shore::Touching);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "ferry_terminal", 1, Shore::Touching);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "space_centre", 16, Shore::Near);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "air_base", 12, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "army_base", 5, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "amusement_park", 1, Shore::None);
    if (age == 2 || age == 3) report.buildings += buildOutpost(grid, roads, registry, centre, radius, "drive_in", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "thrill_park", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "golf_course", 2, Shore::None);
    if (age >= 2) report.buildings += buildOutpost(grid, roads, registry, centre, radius, "mini_golf", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "driving_range", 2, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "pasture_cows", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "pasture_sheep", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "orchard", 1, Shore::None);
    report.buildings += buildOutpost(grid, roads, registry, centre, radius, "pasture_cows", 1, Shore::None);

    // Somewhere to play, and the big things that need the room, before the
    // houses take it all.
    for (const char* id : {"concert_arena", "race_track", "american_football", "baseball_park", "ice_rink", "stadium", "university", "hospital", "school_high",
                           "swimming_pool", "tennis_courts", "basketball_court", "bandstand", "travel_agent", "helipad", "sports_field"}) {
        const BuildingDef* def = buildingdb::get(id);
        if (!def || def->age > age) continue;
        for (int attempt = 0; attempt < 2600; ++attempt) {
            const float a = rng.range(0.0f, kTwoPi), d = rng.range(float(radius) * (def->sizeX > 3 ? 0.62f : 0.35f), float(radius) + 12.0f);
            const Coord origin{centre.x + int(std::cos(a) * d) - def->sizeX / 2, centre.z + int(std::sin(a) * d) - def->sizeZ / 2};
            if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected)) break;
        }
    }

    // Landmarks first, so they get the best plots near the centre.
    for (const BuildingDef* def : civic) {
        if (!def || def->age > age) continue;
        for (int attempt = 0; attempt < 90; ++attempt) {
            const Coord origin{centre.x + rng.range(-12, 13), centre.z + rng.range(-12, 13)};
            if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected))
                break;
        }
    }

    // One of each only serves the middle. More of the ones people notice,
    // each in its own quarter of the town.
    for (const char* id : {"police_post", "fire_post", "school_primary", "clinic"}) {
        const BuildingDef* def = buildingdb::get(id);
        for (int n = 0; def && def->age <= age && n < 3; ++n)
            for (int attempt = 0; attempt < 400; ++attempt) {
                const float a = (float(n) + rng.range(0.0f, 1.0f)) * kTwoPi / 3.0f;
                const float d = rng.range(float(radius) * 0.4f, float(radius) * 0.75f);
                const Coord origin{centre.x + int(std::cos(a) * d), centre.z + int(std::sin(a) * d)};
                if (tryPlace(grid, registry, *def, origin, rng, report.buildings, report.rejected)) break;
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
                    def = rng.chance(0.08f) ? rural[3] : (rng.chance(0.62f) ? houses[rng.range(0, 2)] : rng.chance(0.55f) ? rural[0] : rng.chance(0.5f) ? rural[1] : rural[rng.range(2, 4)]);
                else
                    def = houses[rng.range(0, 3)];
            }
            def = fitting(def, age, rng);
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
            if (age < 2 && (zone == ZoneType::ResidentialHigh || zone == ZoneType::ResidentialMedium)) zone = ZoneType::ResidentialLow;
            if (age < 3 && zone == ZoneType::CommercialHigh) zone = ZoneType::CommercialLow;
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
        if (!b.def || !b.def->requiresRoad || b.def->category == BuildCategory::Power ||
            b.def->category == BuildCategory::WaterWorks) continue;
        ++report.needFrontage;
        if (frontsRoad(grid, *b.def, b.origin, b.rotation)) ++report.facingRoad;
    }

    // Everything that moves the ground has happened: mesh the roads on it.
    roads.markAllDirty();
    roads.refresh(grid);
    registry.refresh(grid);
    return report;
}

} // namespace cityscape::demo
