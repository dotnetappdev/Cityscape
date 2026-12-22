// ---------------------------------------------------------------------------
//  Lays out a plausible small city on a generated map.
//
//  This is a development aid, not the game's own growth simulation: it drives
//  the road network and the placement rules hard enough to show what a real
//  city will look like, and it fails loudly if the rules reject everything.
// ---------------------------------------------------------------------------
#pragma once

#include "sim/bus_lines.h"
#include "sim/districts.h"
#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "world/grid.h"

namespace cityscape::demo {

struct TownReport {
    int roadTiles      = 0;
    int bridgeTiles    = 0;
    int buildings      = 0;
    int rejected       = 0;
    int zonedTiles     = 0;
    int farmTiles      = 0;
    // A tile that really is farmland. The centroid of a ring of fields is
    // the city in the middle of it, which is not where to point a camera.
    int needFrontage = 0, facingRoad = 0;   // doors that open onto a street
    Coord farmSample = Coord::invalid();
    Coord centre       = Coord::invalid();
};

// Districts with rules of their own, and two bus lines, for a town this made.
void planTown(const WorldGrid& grid, const RoadNetwork& roads, Coord centre, Districts& districts, BusLines& lines);
TownReport buildTown(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                     Coord centre, int32_t seed, int radius = 29, int age = 4);

} // namespace cityscape::demo
