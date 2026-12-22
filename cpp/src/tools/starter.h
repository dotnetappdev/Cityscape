// ---------------------------------------------------------------------------
//  Plays the opening of a new city by the book, paying for everything, to
//  prove that a player can start from bare land and have it work.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "sim/city_state.h"
#include "world/grid.h"

namespace cityscape::starter {

void build(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, CityState& city, Coord site);

} // namespace cityscape::starter
