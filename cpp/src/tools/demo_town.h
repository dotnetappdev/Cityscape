// ---------------------------------------------------------------------------
//  Lays out a plausible small city on a generated map.
//
//  This is a development aid, not the game's own growth simulation: it drives
//  the road network and the placement rules hard enough to show what a real
//  city will look like, and it fails loudly if the rules reject everything.
// ---------------------------------------------------------------------------
#pragma once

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
    Coord centre       = Coord::invalid();
};

TownReport buildTown(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                     Coord centre, int32_t seed, int radius = 26);

} // namespace cityscape::demo
