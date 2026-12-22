// ---------------------------------------------------------------------------
//  Static definition of one placeable thing.
//
//  All balance numbers live here so the simulation stays generic and the game
//  can be tuned in one file.
// ---------------------------------------------------------------------------
#pragma once

#include "render/color.h"
#include "world/grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

// Top-level grouping. Drives the toolbar and the radial picker's outer ring.
enum class BuildCategory : uint8_t {
    Zoning = 0, Roads, Buildings, Farming, Power, WaterWorks, Services,
    Education, Leisure, Transport, Industry, Terraform, Demolish, Count
};

// Which mesh recipe builds this. Many definitions share one archetype.
enum class BuildingArchetype : uint8_t {
    Cottage = 0, House, Townhouse, ApartmentBlock, Tower,
    Shop, BigBox, OfficeBlock, Warehouse, Factory,
    Barn, Farmhouse, Silo, Greenhouse, Windmill,
    WaterTower, PumpHouse, TreatmentWorks,
    PowerPlant, CoolingTower, SolarArray, WindTurbine, HydroDam,
    CivicHall, Church, SchoolBlock, Hospital, PoliceStation, FireStation,
    Stadium, Terminal, Hangar, ControlTower, Dock,
    Park, Plaza, Playground, Cemetery, Monument, Lighthouse,
    BusDepot, Market, Count
};

// Services that radiate coverage over nearby tiles.
enum class ServiceKind : uint8_t {
    None = 0, Police, Fire, Health, Education, Leisure, Transit, Faith, Count
};

// One piece of a model described in a mod file.
struct ModPart {
    enum class Shape : uint8_t { Box = 0, Cylinder, Ball, Roof, Window, Light, Tree, Stone, Brick };
    Shape shape = Shape::Box; Vec3 at{}, size{1, 1, 1}; Color colour; float turn = 0.0f;
};

struct BuildingDef {
    std::string       id;
    std::string       displayName;
    BuildCategory     category  = BuildCategory::Services;
    BuildingArchetype archetype = BuildingArchetype::House;

    int sizeX = 1;
    int sizeZ = 1;

    int cost         = 100;
    int upkeepPerDay = 2;

    // Storeys, where the archetype supports it.
    int floors = 1;

    // ---- utilities ----
    // Production is what the building adds to the network, demand what it takes.
    float powerProduced  = 0.0f;
    float powerDemand    = 0.0f;
    float waterProduced  = 0.0f;
    float waterDemand    = 0.0f;
    float sewageCapacity = 0.0f;
    float sewageOutput   = 0.0f;
    // Tiles the utility reaches along the road and pipe network.
    float utilityRadius  = 0.0f;

    // ---- people ----
    int residents = 0;
    int jobs      = 0;

    // ---- services ----
    ServiceKind service         = ServiceKind::None;
    float       serviceRadius   = 0.0f;
    float       serviceStrength = 1.0f;

    // ---- nuisance and appeal ----
    float pollutionPerDay = 0.0f;
    float noisePerDay     = 0.0f;
    bool isRunway()    const { return id.rfind("runway", 0) == 0; }
    bool isLoud()      const { return isRunway() || id == "air_base" || id == "space_centre"; }        // nobody lives beside one
    // Everything that belongs beside a runway.
    bool isAirside()   const { return id == "airport_terminal" || id == "airport_pier" || id == "airport_apron" || id == "airport_hotel" || id == "hangar" || id == "control_tower"; }
    float landValueBonus  = 0.0f;

    // ---- food ----
    float foodStorage        = 0.0f;
    float foodProducedPerDay = 0.0f;

    // ---- placement rules ----
    bool  requiresRoad           = true;
    bool  requiresWaterAdjacency = false;
    bool  placeOnWater           = false;
    bool  requiresFlat           = true;
    float maxSlope               = 1.2f;
    bool  rotatable              = true;
    bool  isZoneTool             = false;
    bool  isCityTool             = false;   // paints, draws or moves; builds nothing
    bool  isRoadTool             = false;

    // Terraforming. These tools do not place anything: they push the
    // heightmap around under a brush for as long as the button is held.
    enum class TerrainOp : uint8_t { None = 0, Raise, Lower, Level, Smooth };
    TerrainOp terrainOp = TerrainOp::None;

    // Grown by the simulation when demand allows, rather than placed by the
    // player. These never appear in the toolbar or the radial picker.
    bool     isGrowable = false;
    ZoneType growsIn    = ZoneType::None;
    // 0 is the lowest density of its zone; higher tiers need more demand and
    // land value.
    int      densityTier  = 0;
    float    minLandValue = 0.0f;

    // ---- progression ----
    int requiredLevel = 0;
    int xpReward      = 10;
    // The first age it can be built in, and the last it still looks right in.
    int age = 3, lastAge = 4;

    std::string description;

    // Accent colour used by the picker icon and the minimap blip.
    Color iconColor = palette::UiAccent;

    // Keyboard shortcut shown in the UI and announced by the screen reader.
    std::string shortcut;

    // Set for buildings from mod files that bring their own model.
    std::vector<ModPart> parts;
    std::string like;                       // or the id of the one it looks like

    int footprintArea() const { return sizeX * sizeZ; }
};

} // namespace cityscape
