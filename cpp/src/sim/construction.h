// ---------------------------------------------------------------------------
//  Putting buildings up: how long it takes, and who does it.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <string>

namespace cityscape::construction {

// The builders a site has work for, and the hours a full crew takes.
int   crew(const BuildingInstance& b);
float hours(const BuildingDef& def);
// Moves every site on by so many hours. Returns how many were finished.
int   advance(BuildingRegistry& buildings, float hours, float hourOfDay);
// Work stops at night.
inline bool working(float hour) { return hour >= 7.0f && hour < 19.0f; }
// What is going on there, in words.
const char* stage(float progress);
// What somebody employed on a site does for a living.
std::string trade(uint32_t pick, int age, int& wage);

} // namespace cityscape::construction
