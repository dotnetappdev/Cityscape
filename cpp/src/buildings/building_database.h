// ---------------------------------------------------------------------------
//  The catalogue of everything the player can place, including the zone and
//  road tools so the UI can treat them all the same way.
//
//  Unlock levels are the spine of the progression curve: a new player gets
//  dirt roads, cottages and a well, and works up to nuclear plants and
//  international airports.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"

#include <limits>
#include <string>
#include <vector>

namespace cityscape::buildingdb {

const std::vector<BuildingDef>& all();

// Null when the id is unknown.
const BuildingDef* get(const std::string& id);

std::vector<const BuildingDef*> inCategory(BuildCategory category,
                                           int maxLevel = std::numeric_limits<int>::max(), int age = -1);

// Everything newly available at a given level -- used by the level-up notice.
std::vector<const BuildingDef*> unlockedAtLevel(int level);

// The density ladder for a zone, lowest tier first.
std::vector<const BuildingDef*> growablesFor(ZoneType zone);

// The zone type a zoning tool paints, or None.
ZoneType zoneFor(const BuildingDef* def);

} // namespace cityscape::buildingdb
