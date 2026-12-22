// ---------------------------------------------------------------------------
//  Saving a city and getting it back.
//
//  One file holds everything the player could notice: the shape of the land,
//  every road, building, field and zone, the money, the clock and the weather.
//  Buildings are stored by name, not number, so a save survives the building
//  list being added to. Files are written beside the old one and swapped in,
//  and carry a checksum, so a crash or a half-copied file cannot cost a city.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "sim/city_simulation.h"
#include "sim/city_state.h"
#include "world/grid.h"
#include "world/weather.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cityscape {

struct CameraPose { Vec3 focus{}; float distance = 46.0f, yaw = 35.0f, pitch = 30.0f; };

struct SaveInfo {
    std::string path, name;
    int     population = 0, year = 1, month = 3;
    float   hour = 8.0f;
    int64_t funds = 0;
    int64_t savedAt = 0;             // seconds since 1970
    bool    automatic = false;
};

namespace savegame {

struct Parts {
    std::unique_ptr<WorldGrid>& grid;
    RoadNetwork& roads;
    BuildingRegistry& buildings;
    CitySimulation& sim;
    CityState& city;
    WeatherSystem& weather;
    CameraPose& camera;
};

// Where this player's cities live. Created if it is not there.
std::string folder();
void setFolder(const std::string& path);     // for tests
std::string pathFor(const std::string& cityName, bool automatic);

bool write(const std::string& path, const Parts& parts, bool automatic, std::string& error);
// Leaves everything untouched if the file is damaged or from a newer version.
bool read(const std::string& path, Parts parts, std::string& error);
// Newest first. Damaged files are left out.
std::vector<SaveInfo> list();
bool remove(const std::string& path);

} // namespace savegame
} // namespace cityscape
