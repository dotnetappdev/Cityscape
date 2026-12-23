#include "tools/starter.h"
#include "buildings/building_database.h"

#include <algorithm>
#include <cstdio>

namespace cityscape::starter {

void build(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, CityState& city, Coord site) {
    const int64_t before = city.funds; const int age = buildings.age = city.ages.age; const char* street = age == 0 ? "road_dirt" : "road_street";
    auto cost = [](const char* id) { const BuildingDef* d = buildingdb::get(id); return d ? int64_t(d->cost) : 0; };
    std::vector<Coord> laid;
    auto pave = [&](int x, int z) {
        if (city.funds < cost(street) || !roads.place(grid, {x, z}, age == 0 ? RoadClass::Dirt : RoadClass::Street)) return;
        city.funds -= cost(street);
        laid.push_back({x, z});
    };
    // Three streets joined by three.
    for (int i = -12; i <= 12; ++i) for (int k : {-6, 0, 6}) { pave(site.x + i, site.z + k); }
    for (int i = -6; i <= 6; ++i) for (int k : {-12, 0, 12}) pave(site.x + k, site.z + i);
    roads.grade(grid, laid);

    auto put = [&](const char* id) {
        const BuildingDef* d = buildingdb::get(id);
        if (!d) { std::printf("starter  : no such thing as %s\n", id); return; }
        // The nearest plot that will take it, water's edge included.
        for (int r = 1; r < 60; ++r)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                    for (int turn = 0; turn < 4; ++turn) {
                        const Coord at{site.x + dx, site.z + dz};
                        if (buildings.validate(*d, at, turn, city.level, int(city.funds)) != PlacementResult::Ok) continue;
                        Coord road;
                        const int sx = turn % 2 ? d->sizeZ : d->sizeX, sz = turn % 2 ? d->sizeX : d->sizeZ;
                        if (!grid.tryFindAdjacentRoad(at, sx, sz, road)) continue;
                        buildings.place(grid, *d, at, turn, 77 + r);
                        city.funds -= d->cost;
                        return;
                    }
                }
        std::printf("starter  : nowhere for %s\n", id);
    };
    if (age == 0) for (const char* id : {"big_fire", "well", "painted_cave", "healer_hut", "watch_post", "stone_circle", "barrow"}) put(id);
    else if (age == 1) for (const char* id : {"well", "market", "church", "monastery", "watch_post", "castle", "cemetery"}) put(id);
    else for (const char* id : {"power_coal", "water_pump", "water_tower", "sewage_septic", "police_post", "fire_post"}) put(id);

    int homes = 0, trade = 0;
    for (const Coord& c : laid)
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                const Coord n{c.x + dx, c.z + dz};
                if (!grid.inBounds(n)) continue;
                Tile& t = grid.at(n);
                if (t.zone != ZoneType::None || t.hasRoad() || t.isOccupied() || !t.isBuildable()) continue;
                const int side = n.x - site.x;
                t.zone = side < 3 ? ZoneType::ResidentialLow : side < 8 ? ZoneType::CommercialLow : ZoneType::Industrial;
                ++(side < 3 ? homes : trade);
            }
    std::printf("starter  : %d street tiles, %d home tiles, %d work tiles, $%lld spent, $%lld left\n",
                int(laid.size()), homes, trade, (long long)(before - city.funds), (long long)city.funds);
}

} // namespace cityscape::starter
