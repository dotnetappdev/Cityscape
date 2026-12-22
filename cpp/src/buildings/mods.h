// ---------------------------------------------------------------------------
//  Buildings added by players: plain text files in a mods folder, read when
//  the game starts. See mods/README.md for how to write one.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"

#include <string>
#include <vector>

namespace cityscape::mods {

struct Report { int files = 0, added = 0; std::vector<std::string> problems; };
// Where to look, before anything asks for a building.
void setFolders(std::vector<std::string> folders);
// Reads them all. `find` looks up a building to copy from.
std::vector<BuildingDef> load(const std::vector<BuildingDef>& known);
const Report& report();

} // namespace cityscape::mods
