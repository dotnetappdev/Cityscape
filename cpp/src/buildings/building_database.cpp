#include "buildings/building_database.h"
#include "buildings/mods.h"

#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace cityscape::buildingdb {
namespace {

std::vector<BuildingDef>                             g_all;
std::unordered_map<std::string, const BuildingDef*>  g_byId;

void add(BuildingDef&& def) {
    // Families, not one person to a house: enough people for the jobs there are.
    if (def.isGrowable && def.residents > 0) def.residents = int(float(def.residents) * 1.8f + 0.5f);
    g_all.push_back(std::move(def));
}

// Zoning tools paint intent; the simulation grows the actual buildings.
void addZone(const char* id, const char* name, const Color& color,
             int level, int cost, const char* description) {
    BuildingDef d;
    d.id            = id;
    d.displayName   = name;
    d.category      = BuildCategory::Zoning;
    d.isZoneTool    = true;
    d.sizeX         = 1;
    d.sizeZ         = 1;
    d.cost          = cost;
    d.upkeepPerDay  = 0;
    d.requiresRoad  = false;
    d.requiresFlat  = false;
    d.maxSlope      = 1.8f;
    d.rotatable     = false;
    d.requiredLevel = level;
    d.xpReward      = 1;
    d.iconColor     = color;
    d.description   = description;
    add(std::move(d));
}

// Grown by the simulation rather than placed, so these never reach the
// toolbar. Service demand scales with how many people use the building.
void addGrowable(const char* id, const char* name, BuildingArchetype archetype,
                 ZoneType zone, int tier, int sizeX, int sizeZ, int floors,
                 int residents, int jobs, int cost, float landValue,
                 float pollution = 0.0f) {
    const float people = float(residents + jobs);

    BuildingDef d;
    d.id              = id;
    d.displayName     = name;
    // Growable, but also offered in the build category so a player can put
    // one up directly instead of painting a zone and waiting for it.
    d.category        = BuildCategory::Buildings;
    d.archetype       = archetype;
    d.isGrowable      = true;
    d.growsIn         = zone;
    d.densityTier     = tier;
    d.minLandValue    = landValue;
    d.sizeX           = sizeX;
    d.sizeZ           = sizeZ;
    d.floors          = floors;
    d.cost            = cost;
    d.upkeepPerDay    = std::max(1, cost / 120);
    d.residents       = residents;
    d.jobs            = jobs;
    d.powerDemand     = people * 0.075f + 0.4f;
    d.waterDemand     = people * 0.06f + 0.3f;
    d.sewageOutput    = people * 0.05f + 0.2f;
    d.pollutionPerDay = pollution;
    d.noisePerDay     = pollution * 0.4f + (jobs > 40 ? 3.0f : 0.0f);
    d.landValueBonus  = zone == ZoneType::Industrial ? -pollution * 0.4f : 0.0f;
    d.requiresRoad    = true;
    d.maxSlope        = 1.4f;
    d.xpReward        = 4 + tier * 6;
    d.iconColor       = palette::UiAccent;
    d.description     = name;
    add(std::move(d));
}

void buildZoning() {
    addZone("zone_res_low",   "Low-density housing",    palette::hex("5BC27A"), 0,  8,
            "Cottages and houses. Grows slowly, asks little of your services.");
    addZone("zone_res_med",   "Medium-density housing", palette::hex("3FA862"), 2, 14,
            "Townhouses and small blocks. Needs schools and a water main.");
    addZone("zone_res_high",  "High-density housing",   palette::hex("2E8C52"), 5, 22,
            "Apartment towers. Enormous demand on power, water and transit.");
    addZone("zone_com_low",   "Local shops",            palette::hex("4FA8D4"), 1, 10,
            "Corner shops and cafes serving the streets around them.");
    addZone("zone_com_high",  "Commercial centre",      palette::hex("3A86B5"), 4, 18,
            "Department stores and nightlife. Wants footfall and parking.");
    addZone("zone_office",    "Offices",                palette::hex("7A8CD4"), 6, 20,
            "Clean jobs for educated residents. No pollution, high land value.");
    addZone("zone_industry",  "Industry",               palette::hex("D4A03A"), 1, 16,
            "Workshops and factories. Jobs for everyone, smoke for the neighbours.");
    addZone("zone_farm",      "Farmland",               palette::hex("C2B45A"), 0,  6,
            "Mark fields for cultivation, then choose what to sow in each one.");
    addZone("zone_park",      "Parkland",               palette::hex("8FD46A"), 0,  6,
            "Protected green space. Lifts land value and happiness nearby.");
}

void buildGrowables() {
    // Residential
    addGrowable("grow_res_cottage",  "Cottage",           BuildingArchetype::Cottage,        ZoneType::ResidentialLow,    0, 2, 2,  1,   4,   0,   70, 0.00f);
    addGrowable("grow_res_house",    "House",             BuildingArchetype::House,          ZoneType::ResidentialLow,    1, 2, 2,  2,   6,   0,  120, 0.25f);
    addGrowable("grow_res_terrace",  "Terrace",           BuildingArchetype::Townhouse,      ZoneType::ResidentialMedium, 0, 3, 2,  3,  18,   2,  260, 0.20f);
    addGrowable("grow_res_block",    "Apartment block",   BuildingArchetype::ApartmentBlock, ZoneType::ResidentialMedium, 1, 3, 3,  5,  48,   4,  560, 0.45f);
    addGrowable("grow_res_tower",    "Residential tower", BuildingArchetype::Tower,          ZoneType::ResidentialHigh,   0, 3, 3, 12, 160,  10, 1600, 0.60f);
    addGrowable("grow_res_highrise", "High-rise",         BuildingArchetype::Tower,          ZoneType::ResidentialHigh,   1, 4, 4, 20, 320,  18, 3200, 0.78f);

    // Commercial
    addGrowable("grow_com_shop",     "Corner shop",       BuildingArchetype::Shop,           ZoneType::CommercialLow,     0, 2, 2,  1,   0,   6,  110, 0.00f);
    addGrowable("grow_com_parade",   "Shopping parade",   BuildingArchetype::Shop,           ZoneType::CommercialLow,     1, 3, 2,  2,   4,  16,  280, 0.30f);
    addGrowable("grow_com_store",    "Department store",  BuildingArchetype::BigBox,         ZoneType::CommercialHigh,    0, 4, 3,  2,   0,  44,  760, 0.42f);
    addGrowable("grow_com_mall",     "Shopping centre",   BuildingArchetype::BigBox,         ZoneType::CommercialHigh,    1, 5, 4,  3,   0,  96, 1800, 0.60f);

    // Offices
    addGrowable("grow_off_low",      "Office building",   BuildingArchetype::OfficeBlock,    ZoneType::Office,            0, 3, 3,  5,   0,  60,  900, 0.40f);
    addGrowable("grow_off_tower",    "Office tower",      BuildingArchetype::Tower,          ZoneType::Office,            1, 4, 4, 16,   0, 220, 3400, 0.72f);

    // Industry
    addGrowable("grow_ind_workshop", "Workshop",          BuildingArchetype::Factory,        ZoneType::Industrial,        0, 2, 2,  1,   0,  12,  150, 0.00f,  4.0f);
    addGrowable("grow_ind_works",    "Works",             BuildingArchetype::Warehouse,      ZoneType::Industrial,        1, 3, 3,  1,   0,  30,  420, 0.15f,  9.0f);
    addGrowable("grow_ind_plant",    "Industrial plant",  BuildingArchetype::Factory,        ZoneType::Industrial,        2, 4, 4,  2,   0,  70, 1100, 0.30f, 18.0f);
}

// Everything the player places directly. Converted from the original
// balance tables, so the numbers are unchanged.
void buildPlaceables() {
    {
        BuildingDef d;
        d.id            = "road_dirt";
        d.displayName   = "Dirt track";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 4;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 2.2f;
        d.rotatable     = false;
        d.requiredLevel = 0;
        d.xpReward      = 1;
        d.iconColor     = palette::hex("8A7352");
        d.description   = "Cheap and slow. Good enough for farm access.";
        d.shortcut      = "1";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "road_street";
        d.displayName   = "Street";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 10;
        d.upkeepPerDay  = 1;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 1.9f;
        d.rotatable     = false;
        d.requiredLevel = 0;
        d.xpReward      = 1;
        d.iconColor     = palette::hex("5A5F66");
        d.description   = "The everyday two-lane street. Carries houses and shops.";
        d.shortcut      = "2";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "road_avenue";
        d.displayName   = "Avenue";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 26;
        d.upkeepPerDay  = 3;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 1.5f;
        d.rotatable     = false;
        d.requiredLevel = 3;
        d.xpReward      = 2;
        d.iconColor     = palette::hex("44484E");
        d.description   = "A wider street with a solid centre line. Moves more traffic.";
        d.shortcut      = "3";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "road_boulevard";
        d.displayName   = "Wide avenue";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 60;
        d.upkeepPerDay  = 6;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 1.3f;
        d.rotatable     = false;
        d.requiredLevel = 4;
        d.xpReward      = 4;
        d.iconColor     = palette::hex("3E4248");
        d.description   = "Two lanes each way and a turning lane down the middle. Three squares wide, so leave room.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "road_highway";
        d.displayName   = "Highway";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 70;
        d.upkeepPerDay  = 8;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 1.1f;
        d.rotatable     = false;
        d.requiredLevel = 7;
        d.xpReward      = 4;
        d.iconColor     = palette::hex("32363B");
        d.description   = "High capacity, no frontage. Buildings cannot connect directly.";
        d.shortcut      = "4";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "road_bridge";
        d.displayName   = "Bridge";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 95;
        d.upkeepPerDay  = 5;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 4.0f;
        d.rotatable     = false;
        d.requiredLevel = 2;
        d.xpReward      = 15;
        d.placeOnWater  = true;
        d.iconColor     = palette::hex("9A9A94");
        d.description   = "Carries a street over water. Your first river crossing is a milestone.";
        d.shortcut      = "5";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "path_foot";
        d.displayName   = "Footpath";
        d.category      = BuildCategory::Roads;
        d.isRoadTool    = true;
        d.cost          = 3;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.maxSlope      = 2.4f;
        d.rotatable     = false;
        d.requiredLevel = 1;
        d.xpReward      = 1;
        d.iconColor     = palette::hex("B0A890");
        d.description   = "Pedestrians only. Cuts through parks and between blocks.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "farmhouse";
        d.displayName   = "Farmhouse";
        d.category      = BuildCategory::Farming;
        d.archetype     = BuildingArchetype::Farmhouse;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 220;
        d.upkeepPerDay  = 3;
        d.residents     = 4;
        d.jobs          = 6;
        d.powerDemand   = 2.0f;
        d.waterDemand   = 2.0f;
        d.sewageOutput  = 1.5f;
        d.foodStorage   = 200.0f;
        d.requiredLevel = 0;
        d.xpReward      = 40;
        d.iconColor     = palette::hex("C2A765");
        d.description   = "Houses a farming family and manages the fields around it.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "barn";
        d.displayName   = "Barn";
        d.category      = BuildCategory::Farming;
        d.archetype     = BuildingArchetype::Barn;
        d.sizeX         = 3;
        d.sizeZ         = 2;
        d.cost          = 180;
        d.upkeepPerDay  = 2;
        d.jobs          = 4;
        d.foodStorage   = 500.0f;
        d.requiredLevel = 0;
        d.xpReward      = 30;
        d.iconColor     = palette::hex("9E5240");
        d.description   = "Stores harvested crops so they do not spoil in the field.";
        add(std::move(d));
    }
    {
        struct Field { const char* id; const char* name; int x, z, cost, jobs; float food; const char* colour; const char* about; };
        const Field fields[] = {
            {"pasture_cows",  "Cattle field", 5, 4, 260, 3, 26.0f, "7A4A2E", "Grass, a trough and a small herd. Milk and beef all year round."},
            {"pasture_sheep", "Sheep field",  5, 4, 210, 2, 18.0f, "D8CDB8", "A flock behind dry stone walls. Does well on rough ground."},
            {"orchard",       "Orchard",      4, 4, 240, 3, 22.0f, "C43A33", "Rows of apple trees. In blossom in spring, picked in autumn."}};
        for (const Field& f : fields) {
            BuildingDef d;
            d.id = f.id; d.displayName = f.name; d.category = BuildCategory::Farming; d.archetype = BuildingArchetype::Park;
            d.sizeX = f.x; d.sizeZ = f.z; d.cost = f.cost; d.upkeepPerDay = 2; d.jobs = f.jobs; d.foodProducedPerDay = f.food;
            d.requiresFlat = true; d.maxSlope = 2.6f; d.requiredLevel = 0; d.xpReward = 30; d.landValueBonus = 3.0f;
            d.iconColor = palette::hex(f.colour); d.description = f.about;
            add(std::move(d));
        }
    }
    {
        BuildingDef d;
        d.id            = "granary";
        d.displayName   = "Granary";
        d.category      = BuildCategory::Farming;
        d.archetype     = BuildingArchetype::Silo;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 300;
        d.upkeepPerDay  = 4;
        d.jobs          = 3;
        d.foodStorage   = 1400.0f;
        d.powerDemand   = 2.0f;
        d.requiredLevel = 2;
        d.xpReward      = 45;
        d.iconColor     = palette::hex("C7C2B0");
        d.description   = "Bulk grain storage. Keeps the city fed through a bad winter.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                 = "greenhouse";
        d.displayName        = "Greenhouse";
        d.category           = BuildCategory::Farming;
        d.archetype          = BuildingArchetype::Greenhouse;
        d.sizeX              = 3;
        d.sizeZ              = 2;
        d.cost               = 420;
        d.upkeepPerDay       = 7;
        d.jobs               = 5;
        d.powerDemand        = 6.0f;
        d.waterDemand        = 5.0f;
        d.foodProducedPerDay = 8.0f;
        d.requiredLevel      = 4;
        d.xpReward           = 60;
        d.iconColor          = palette::hex("A8D4C2");
        d.description        = "Grows tender crops out of season. Expensive, but frost-proof.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                 = "windmill";
        d.displayName        = "Windmill";
        d.category           = BuildCategory::Farming;
        d.archetype          = BuildingArchetype::Windmill;
        d.sizeX              = 2;
        d.sizeZ              = 2;
        d.cost               = 340;
        d.upkeepPerDay       = 3;
        d.jobs               = 3;
        d.foodProducedPerDay = 4.0f;
        d.landValueBonus     = 4.0f;
        d.requiredLevel      = 1;
        d.xpReward           = 55;
        d.iconColor          = palette::hex("E0D7C4");
        d.description        = "Mills grain into flour. Also the prettiest thing on the skyline.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "well";
        d.displayName   = "Farm well";
        d.category      = BuildCategory::Farming;
        d.archetype     = BuildingArchetype::PumpHouse;
        d.sizeX         = 1;
        d.sizeZ         = 1;
        d.cost          = 60;
        d.upkeepPerDay  = 1;
        d.waterProduced = 6.0f;
        d.utilityRadius = 9.0f;
        d.requiresRoad  = false;
        d.requiredLevel = 0;
        d.xpReward      = 15;
        d.iconColor     = palette::hex("8FB5C2");
        d.description   = "Draws groundwater for nearby fields and cottages.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "irrigation_pump";
        d.displayName            = "Irrigation pump";
        d.category               = BuildCategory::Farming;
        d.archetype              = BuildingArchetype::PumpHouse;
        d.sizeX                  = 2;
        d.sizeZ                  = 1;
        d.cost                   = 260;
        d.upkeepPerDay           = 5;
        d.jobs                   = 2;
        d.powerDemand            = 4.0f;
        d.waterProduced          = 24.0f;
        d.utilityRadius          = 16.0f;
        d.requiresWaterAdjacency = true;
        d.requiredLevel          = 2;
        d.xpReward               = 50;
        d.iconColor              = palette::hex("5CAFB8");
        d.description            = "Lifts river water onto the fields. Must sit on a bank.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                 = "stable";
        d.displayName        = "Stable";
        d.category           = BuildCategory::Farming;
        d.archetype          = BuildingArchetype::Barn;
        d.sizeX              = 2;
        d.sizeZ              = 2;
        d.cost               = 200;
        d.upkeepPerDay       = 3;
        d.jobs               = 3;
        d.foodProducedPerDay = 3.0f;
        d.requiredLevel      = 1;
        d.xpReward           = 30;
        d.iconColor          = palette::hex("8B6A45");
        d.description        = "Livestock shelter. Pasture nearby keeps the animals productive.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "market";
        d.displayName     = "Farmers' market";
        d.category        = BuildCategory::Farming;
        d.archetype       = BuildingArchetype::Market;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 380;
        d.upkeepPerDay    = 6;
        d.jobs            = 12;
        d.landValueBonus  = 8.0f;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 14.0f;
        d.serviceStrength = 0.6f;
        d.foodStorage     = 300.0f;
        d.requiredLevel   = 2;
        d.xpReward        = 70;
        d.iconColor       = palette::hex("E0A046");
        d.description     = "Turns produce into money and gives the neighbourhood somewhere to go.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "power_coal";
        d.displayName     = "Coal power station";
        d.category        = BuildCategory::Power;
        d.archetype       = BuildingArchetype::PowerPlant;
        d.sizeX           = 4;
        d.sizeZ           = 4;
        d.cost            = 1200;
        d.upkeepPerDay    = 30;
        d.jobs            = 24;
        d.powerProduced   = 160.0f;
        d.waterDemand     = 12.0f;
        d.utilityRadius   = 26.0f;
        d.pollutionPerDay = 26.0f;
        d.noisePerDay     = 10.0f;
        d.landValueBonus  = -12.0f;
        d.requiredLevel   = 0;
        d.xpReward        = 120;
        d.iconColor       = palette::hex("6A6A72");
        d.description     = "Cheap, filthy and dependable. Put it downwind of your housing.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "power_gas";
        d.displayName     = "Gas turbine plant";
        d.category        = BuildCategory::Power;
        d.archetype       = BuildingArchetype::PowerPlant;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 1600;
        d.upkeepPerDay    = 38;
        d.jobs            = 16;
        d.powerProduced   = 180.0f;
        d.waterDemand     = 8.0f;
        d.utilityRadius   = 26.0f;
        d.pollutionPerDay = 11.0f;
        d.noisePerDay     = 8.0f;
        d.landValueBonus  = -5.0f;
        d.requiredLevel   = 3;
        d.xpReward        = 140;
        d.iconColor       = palette::hex("A7ADB5");
        d.description     = "Half the smoke of coal for a higher running cost.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "power_solar";
        d.displayName   = "Solar array";
        d.category      = BuildCategory::Power;
        d.archetype     = BuildingArchetype::SolarArray;
        d.sizeX         = 4;
        d.sizeZ         = 4;
        d.cost          = 1400;
        d.upkeepPerDay  = 10;
        d.jobs          = 4;
        d.powerProduced = 70.0f;
        d.utilityRadius = 20.0f;
        d.requiredLevel = 5;
        d.xpReward      = 150;
        d.iconColor     = palette::hex("3A5A8C");
        d.description   = "Silent and clean, but output drops at night and under heavy cloud.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "power_wind";
        d.displayName   = "Wind turbine";
        d.category      = BuildCategory::Power;
        d.archetype     = BuildingArchetype::WindTurbine;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 520;
        d.upkeepPerDay  = 6;
        d.jobs          = 1;
        d.powerProduced = 26.0f;
        d.utilityRadius = 14.0f;
        d.noisePerDay   = 3.0f;
        d.requiredLevel = 4;
        d.xpReward      = 80;
        d.iconColor     = palette::hex("E8EEF4");
        d.description   = "Needs open, exposed ground. Produces more in a storm.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "power_hydro";
        d.displayName            = "Hydroelectric dam";
        d.category               = BuildCategory::Power;
        d.archetype              = BuildingArchetype::HydroDam;
        d.sizeX                  = 4;
        d.sizeZ                  = 2;
        d.cost                   = 2600;
        d.upkeepPerDay           = 24;
        d.jobs                   = 18;
        d.powerProduced          = 220.0f;
        d.utilityRadius          = 30.0f;
        d.waterProduced          = 30.0f;
        d.requiresWaterAdjacency = true;
        d.placeOnWater           = true;
        d.requiresFlat           = false;
        d.requiredLevel          = 6;
        d.xpReward               = 220;
        d.iconColor              = palette::hex("8FB5C2");
        d.description            = "Dams a river for power and water at once. Must span the channel.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "power_nuclear";
        d.displayName     = "Nuclear plant";
        d.category        = BuildCategory::Power;
        d.archetype       = BuildingArchetype::CoolingTower;
        d.sizeX           = 5;
        d.sizeZ           = 5;
        d.cost            = 6500;
        d.upkeepPerDay    = 90;
        d.jobs            = 60;
        d.powerProduced   = 640.0f;
        d.waterDemand     = 40.0f;
        d.utilityRadius   = 40.0f;
        d.pollutionPerDay = 4.0f;
        d.landValueBonus  = -18.0f;
        d.requiredLevel   = 9;
        d.xpReward        = 400;
        d.iconColor       = palette::hex("C2D4C7");
        d.description     = "Vast output, vast cost, and a very unhappy neighbourhood.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "power_substation";
        d.displayName   = "Substation";
        d.category      = BuildCategory::Power;
        d.archetype     = BuildingArchetype::PumpHouse;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 240;
        d.upkeepPerDay  = 4;
        d.powerDemand   = 0.0f;
        d.utilityRadius = 24.0f;
        d.requiredLevel = 1;
        d.xpReward      = 35;
        d.iconColor     = palette::hex("E0B33A");
        d.description   = "Extends the grid. Chain these out to reach distant districts.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "water_pump";
        d.displayName            = "Water pumping station";
        d.category               = BuildCategory::WaterWorks;
        d.archetype              = BuildingArchetype::PumpHouse;
        d.sizeX                  = 2;
        d.sizeZ                  = 2;
        d.cost                   = 320;
        d.upkeepPerDay           = 6;
        d.jobs                   = 4;
        d.powerDemand            = 5.0f;
        d.waterProduced          = 60.0f;
        d.utilityRadius          = 22.0f;
        d.requiresWaterAdjacency = true;
        d.requiredLevel          = 0;
        d.xpReward               = 60;
        d.iconColor              = palette::hex("5CAFB8");
        d.description            = "Takes raw water from a river or lake. Pollution upstream matters.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "water_tower";
        d.displayName   = "Water tower";
        d.category      = BuildCategory::WaterWorks;
        d.archetype     = BuildingArchetype::WaterTower;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 280;
        d.upkeepPerDay  = 4;
        d.powerDemand   = 1.0f;
        d.waterProduced = 45.0f;
        d.utilityRadius = 22.0f;
        d.requiredLevel = 0;
        d.xpReward      = 45;
        d.iconColor     = palette::hex("B6B4AC");
        d.description   = "Draws from a borehole and holds pressure. Works anywhere, river or not.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "water_treatment";
        d.displayName            = "Water treatment works";
        d.category               = BuildCategory::WaterWorks;
        d.archetype              = BuildingArchetype::TreatmentWorks;
        d.sizeX                  = 4;
        d.sizeZ                  = 3;
        d.cost                   = 900;
        d.upkeepPerDay           = 18;
        d.jobs                   = 14;
        d.powerDemand            = 10.0f;
        d.waterProduced          = 120.0f;
        d.utilityRadius          = 28.0f;
        d.requiresWaterAdjacency = true;
        d.requiredLevel          = 3;
        d.xpReward               = 110;
        d.iconColor              = palette::hex("7FC2D4");
        d.description            = "Clean drinking water regardless of how dirty the river has become.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "sewage_outlet";
        d.displayName            = "Sewage outfall";
        d.category               = BuildCategory::WaterWorks;
        d.archetype              = BuildingArchetype::PumpHouse;
        d.sizeX                  = 2;
        d.sizeZ                  = 2;
        d.cost                   = 180;
        d.upkeepPerDay           = 3;
        d.powerDemand            = 2.0f;
        d.sewageCapacity         = 50.0f;
        d.utilityRadius          = 20.0f;
        d.pollutionPerDay        = 14.0f;
        d.requiresWaterAdjacency = true;
        d.requiredLevel          = 0;
        d.xpReward               = 40;
        d.iconColor              = palette::hex("7A6A4A");
        d.description            = "Dumps waste straight into the water. Cheap now, costly later.";
        add(std::move(d));
    }
    {
        // Needs no river, so the first streets of a new city can always drain.
        BuildingDef d;
        d.id              = "sewage_septic";
        d.displayName     = "Septic works";
        d.category        = BuildCategory::WaterWorks;
        d.archetype       = BuildingArchetype::TreatmentWorks;
        d.sizeX           = 3;
        d.sizeZ           = 2;
        d.cost            = 420;
        d.upkeepPerDay    = 9;
        d.jobs            = 2;
        d.powerDemand     = 1.0f;
        d.sewageCapacity  = 45.0f;
        d.utilityRadius   = 22.0f;
        d.pollutionPerDay = 3.0f;
        d.landValueBonus  = -4.0f;
        d.requiredLevel   = 0;
        d.xpReward        = 40;
        d.iconColor       = palette::hex("7E8F5A");
        d.description     = "Tanks and filter beds for a small town. Goes anywhere beside a street.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "sewage_treatment";
        d.displayName     = "Sewage treatment plant";
        d.category        = BuildCategory::WaterWorks;
        d.archetype       = BuildingArchetype::TreatmentWorks;
        d.sizeX           = 4;
        d.sizeZ           = 4;
        d.cost            = 1100;
        d.upkeepPerDay    = 22;
        d.jobs            = 16;
        d.powerDemand     = 14.0f;
        d.sewageCapacity  = 220.0f;
        d.utilityRadius   = 30.0f;
        d.pollutionPerDay = 3.0f;
        d.noisePerDay     = 4.0f;
        d.landValueBonus  = -8.0f;
        d.requiredLevel   = 4;
        d.xpReward        = 150;
        d.iconColor       = palette::hex("8C9E7A");
        d.description     = "Processes waste properly. Your rivers will thank you.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "recycling";
        d.displayName     = "Recycling centre";
        d.category        = BuildCategory::WaterWorks;
        d.archetype       = BuildingArchetype::Warehouse;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 760;
        d.upkeepPerDay    = 14;
        d.jobs            = 20;
        d.powerDemand     = 8.0f;
        d.pollutionPerDay = -8.0f;
        d.requiredLevel   = 6;
        d.xpReward        = 120;
        d.iconColor       = palette::hex("5BC27A");
        d.description     = "Actively reduces pollution across the district.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "police_post";
        d.displayName     = "Police post";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::PoliceStation;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 360;
        d.upkeepPerDay    = 12;
        d.jobs            = 8;
        d.powerDemand     = 3.0f;
        d.waterDemand     = 2.0f;
        d.sewageOutput    = 1.5f;
        d.service         = ServiceKind::Police;
        d.serviceRadius   = 16.0f;
        d.serviceStrength = 0.7f;
        d.requiredLevel   = 1;
        d.xpReward        = 60;
        d.iconColor       = palette::hex("4F7FD4");
        d.description     = "Keeps crime down on the streets around it.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "police_station";
        d.displayName     = "Police station";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::PoliceStation;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 980;
        d.upkeepPerDay    = 28;
        d.jobs            = 26;
        d.powerDemand     = 7.0f;
        d.waterDemand     = 5.0f;
        d.sewageOutput    = 4.0f;
        d.service         = ServiceKind::Police;
        d.serviceRadius   = 30.0f;
        d.serviceStrength = 1.2f;
        d.requiredLevel   = 4;
        d.xpReward        = 140;
        d.iconColor       = palette::hex("2F6FB5");
        d.description     = "District-wide coverage with patrol cars that actually drive around.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "fire_post";
        d.displayName     = "Fire post";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::FireStation;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 380;
        d.upkeepPerDay    = 12;
        d.jobs            = 8;
        d.powerDemand     = 3.0f;
        d.waterDemand     = 6.0f;
        d.sewageOutput    = 2.0f;
        d.service         = ServiceKind::Fire;
        d.serviceRadius   = 16.0f;
        d.serviceStrength = 0.7f;
        d.requiredLevel   = 1;
        d.xpReward        = 60;
        d.iconColor       = palette::hex("E05A4A");
        d.description     = "A single engine and crew. Fires outside its reach burn.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "fire_station";
        d.displayName     = "Fire station";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::FireStation;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 1020;
        d.upkeepPerDay    = 30;
        d.jobs            = 24;
        d.powerDemand     = 7.0f;
        d.waterDemand     = 14.0f;
        d.sewageOutput    = 5.0f;
        d.service         = ServiceKind::Fire;
        d.serviceRadius   = 30.0f;
        d.serviceStrength = 1.3f;
        d.requiredLevel   = 4;
        d.xpReward        = 150;
        d.iconColor       = palette::hex("C23B3B");
        d.description     = "Full appliance hall. Industry needs this nearby or it will burn.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "clinic";
        d.displayName     = "Clinic";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::Hospital;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 420;
        d.upkeepPerDay    = 14;
        d.jobs            = 10;
        d.powerDemand     = 4.0f;
        d.waterDemand     = 5.0f;
        d.sewageOutput    = 4.0f;
        d.service         = ServiceKind::Health;
        d.serviceRadius   = 15.0f;
        d.serviceStrength = 0.6f;
        d.requiredLevel   = 2;
        d.xpReward        = 70;
        d.iconColor       = palette::hex("5BC2A8");
        d.description     = "Day-to-day care. Enough for a village, not for a city.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "hospital";
        d.displayName     = "Hospital";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::Hospital;
        d.sizeX           = 4;
        d.sizeZ           = 4;
        d.cost            = 2200;
        d.upkeepPerDay    = 60;
        d.jobs            = 80;
        d.powerDemand     = 20.0f;
        d.waterDemand     = 24.0f;
        d.sewageOutput    = 20.0f;
        d.service         = ServiceKind::Health;
        d.serviceRadius   = 34.0f;
        d.serviceStrength = 1.5f;
        d.landValueBonus  = 6.0f;
        d.requiredLevel   = 5;
        d.xpReward        = 250;
        d.iconColor       = palette::hex("3FA896");
        d.description     = "Serious medicine. Raises happiness and life expectancy citywide.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "cemetery";
        d.displayName     = "Graveyard";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::Cemetery;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 300;
        d.upkeepPerDay    = 5;
        d.jobs            = 3;
        d.service         = ServiceKind::Faith;
        d.serviceRadius   = 12.0f;
        d.serviceStrength = 0.4f;
        d.requiredLevel   = 3;
        d.xpReward        = 50;
        d.iconColor       = palette::hex("9AA7B4");
        d.description     = "Somewhere to lay the dead, each with a stone of their own.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "church";
        d.displayName     = "Church";
        d.category        = BuildCategory::Services;
        d.archetype       = BuildingArchetype::Church;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 640;
        d.upkeepPerDay    = 8;
        d.jobs            = 4;
        d.powerDemand     = 2.0f;
        d.waterDemand     = 2.0f;
        d.service         = ServiceKind::Faith;
        d.serviceRadius   = 20.0f;
        d.serviceStrength = 0.8f;
        d.landValueBonus  = 7.0f;
        d.requiredLevel   = 2;
        d.xpReward        = 100;
        d.iconColor       = palette::hex("D8CFB8");
        d.description     = "A spire to build the old town around.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id             = "town_hall";
        d.displayName    = "Town hall";
        d.category       = BuildCategory::Services;
        d.archetype      = BuildingArchetype::CivicHall;
        d.floors         = 2;
        d.sizeX          = 4;
        d.sizeZ          = 3;
        d.cost           = 1500;
        d.upkeepPerDay   = 24;
        d.jobs           = 30;
        d.powerDemand    = 10.0f;
        d.waterDemand    = 8.0f;
        d.sewageOutput   = 6.0f;
        d.landValueBonus = 14.0f;
        d.requiredLevel  = 0;
        d.xpReward       = 300;
        d.iconColor      = palette::hex("E0D7C4");
        d.description    = "The seat of the city, with a clock tower you can set your watch by.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "school_primary";
        d.displayName     = "Primary school";
        d.category        = BuildCategory::Education;
        d.archetype       = BuildingArchetype::SchoolBlock;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 680;
        d.upkeepPerDay    = 20;
        d.jobs            = 18;
        d.powerDemand     = 6.0f;
        d.waterDemand     = 8.0f;
        d.sewageOutput    = 6.0f;
        d.service         = ServiceKind::Education;
        d.serviceRadius   = 20.0f;
        d.serviceStrength = 1.0f;
        d.landValueBonus  = 5.0f;
        d.requiredLevel   = 1;
        d.xpReward        = 110;
        d.iconColor       = palette::hex("E0A046");
        d.description     = "Children must be able to walk here. Watch the catchment overlay.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "school_high";
        d.displayName     = "High school";
        d.category        = BuildCategory::Education;
        d.archetype       = BuildingArchetype::SchoolBlock;
        d.sizeX           = 4;
        d.sizeZ           = 3;
        d.cost            = 1250;
        d.upkeepPerDay    = 34;
        d.jobs            = 32;
        d.powerDemand     = 11.0f;
        d.waterDemand     = 13.0f;
        d.sewageOutput    = 11.0f;
        d.service         = ServiceKind::Education;
        d.serviceRadius   = 28.0f;
        d.serviceStrength = 1.3f;
        d.landValueBonus  = 7.0f;
        d.requiredLevel   = 4;
        d.xpReward        = 180;
        d.iconColor       = palette::hex("D48C2E");
        d.description     = "Educated residents take the office jobs and pay more tax.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "library";
        d.displayName     = "Library";
        d.category        = BuildCategory::Education;
        d.archetype       = BuildingArchetype::CivicHall;
        d.sizeX           = 3;
        d.sizeZ           = 2;
        d.cost            = 540;
        d.upkeepPerDay    = 12;
        d.jobs            = 8;
        d.powerDemand     = 4.0f;
        d.waterDemand     = 2.0f;
        d.service         = ServiceKind::Education;
        d.serviceRadius   = 22.0f;
        d.serviceStrength = 0.6f;
        d.landValueBonus  = 6.0f;
        d.requiredLevel   = 3;
        d.xpReward        = 90;
        d.iconColor       = palette::hex("B58C5A");
        d.description     = "Cheap education coverage and a happiness bump.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "university";
        d.displayName     = "University";
        d.category        = BuildCategory::Education;
        d.archetype       = BuildingArchetype::CivicHall;
        d.sizeX           = 5;
        d.sizeZ           = 4;
        d.cost            = 3200;
        d.upkeepPerDay    = 70;
        d.jobs            = 90;
        d.powerDemand     = 24.0f;
        d.waterDemand     = 22.0f;
        d.sewageOutput    = 18.0f;
        d.service         = ServiceKind::Education;
        d.serviceRadius   = 40.0f;
        d.serviceStrength = 1.8f;
        d.landValueBonus  = 16.0f;
        d.requiredLevel   = 7;
        d.xpReward        = 400;
        d.iconColor       = palette::hex("9E7A4A");
        d.description     = "Unlocks the high-tech industries and the tallest office towers.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "park_small";
        d.displayName     = "Pocket park";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Park;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 90;
        d.upkeepPerDay    = 2;
        d.requiresRoad    = false;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 9.0f;
        d.serviceStrength = 0.5f;
        d.landValueBonus  = 6.0f;
        d.pollutionPerDay = -2.0f;
        d.requiredLevel   = 0;
        d.xpReward        = 25;
        d.iconColor       = palette::hex("8FD46A");
        d.description     = "Trees, a bench, and happier neighbours.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "plaza";
        d.displayName     = "Plaza";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Plaza;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 220;
        d.upkeepPerDay    = 4;
        d.requiresRoad    = false;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 13.0f;
        d.serviceStrength = 0.7f;
        d.landValueBonus  = 9.0f;
        d.requiredLevel   = 2;
        d.xpReward        = 50;
        d.iconColor       = palette::hex("C7C2B0");
        d.description     = "Paving, a fountain and somewhere for the market crowd to spill into.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "playground";
        d.displayName     = "Playground";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Playground;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 140;
        d.upkeepPerDay    = 3;
        d.requiresRoad    = false;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 10.0f;
        d.serviceStrength = 0.6f;
        d.landValueBonus  = 5.0f;
        d.requiredLevel   = 1;
        d.xpReward        = 35;
        d.iconColor       = palette::hex("E8B23A");
        d.description     = "Families with children will not settle far from one.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "sports_field";
        d.displayName     = "Sports field";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Stadium;
        d.sizeX           = 4;
        d.sizeZ           = 3;
        d.cost            = 320;
        d.upkeepPerDay    = 7;
        d.jobs            = 4;
        d.waterDemand     = 4.0f;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 16.0f;
        d.serviceStrength = 0.9f;
        d.landValueBonus  = 7.0f;
        d.requiredLevel   = 2;
        d.xpReward        = 70;
        d.iconColor       = palette::hex("6FA83F");
        d.description     = "Pitches and courts. Keeps a growing population content.";
        add(std::move(d));
    }
    // --- sport ---
    {
        struct Venue { const char* id; const char* name; int x, z, cost, upkeep, jobs, level; float radius, strength, power, noise; const char* colour; const char* about; };
        const Venue all[] = {
            {"basketball_court",  "Basketball court",          2, 2,  160,  3,  1, 1,  9.0f, 0.55f,  1.0f,  2.0f, "C4763A", "Two hoops, a hard court and somewhere to sit."},
            {"tennis_courts",     "Tennis courts",             3, 3,  280,  5,  2, 1, 12.0f, 0.70f,  1.0f,  1.0f, "2F66A3", "Two fenced courts. Quiet, and good for the neighbourhood."},
            {"swimming_pool",     "Swimming pool",             4, 3,  520, 12,  8, 2, 16.0f, 0.90f,  6.0f,  3.0f, "2FA4C4", "Lanes, diving boards and a slide. Popular in July."},
            {"baseball_park",     "Baseball park",             6, 6, 1500, 26, 22, 4, 26.0f, 1.30f, 12.0f,  8.0f, "1F6043", "A diamond, a green wall to clear, and stands behind the plate."},
            {"american_football", "American football stadium", 8, 6, 3800, 70, 60, 5, 40.0f, 1.80f, 26.0f, 14.0f, "8E1F2D", "A hundred yards, two end zones and a very big screen."},
            {"bandstand",         "Bandstand",                 3, 3,  240,  4,  2, 1, 12.0f, 0.70f,  1.0f,  4.0f, "2E5B45", "A small stage in the park. Local bands play every evening and sell tickets."},
            {"concert_arena",     "Concert arena",             8, 7, 3200, 60, 45, 3, 40.0f, 1.90f, 28.0f, 18.0f, "6A2C91", "Screens, lights and room for hundreds. Set the ticket price and pick who plays."},
            {"golf_course",       "Golf course",              14,10, 2600, 20, 16, 2, 30.0f, 1.20f,  4.0f,  0.0f, "4C8C3A", "Nine greens, bunkers, a lake to lose balls in, and a clubhouse."},
            {"driving_range",     "Driving range",             4, 8,  900, 12, 10, 1, 20.0f, 1.00f,  5.0f,  0.0f, "3E7F4A", "Two decks of bays, targets to aim at and tall nets. Hit a bucket of balls yourself."},
            {"mini_golf",         "Mini golf",                 5, 4,  640,  8,  6, 1, 18.0f, 0.95f,  3.0f,  1.0f, "2F9A52", "Nine little holes with a windmill, a castle and a volcano in the way. Walk in and play a round."},
            {"amusement_park",    "Amusement park",           12,10, 6800, 64, 60, 3, 44.0f, 2.20f, 30.0f, 14.0f, "D0342C", "A rollercoaster, a big wheel, dodgems and more. Set the ticket price, or have a go yourself."},
            {"thrill_park",       "Coaster park",             14,13, 9800, 92, 80, 4, 52.0f, 2.40f, 34.0f, 16.0f, "8A5A2C", "A huge wooden rollercoaster, twice the drop of the other one, with all the usual rides in front."},
            {"funfair",           "Funfair",                   6, 5, 1300, 18, 14, 1, 24.0f, 1.10f,  8.0f,  7.0f, "E27AA0", "A small big wheel, a carousel and a chair swing. Good for a town just starting out."},
            {"ice_rink",          "Ice hockey rink",           7, 5, 1900, 30, 24, 2, 26.0f, 1.30f, 16.0f,  8.0f, "2B5FA8", "Hockey in the evening, skating for everyone in the day."},
            {"race_track",        "Racing circuit",           10, 7, 4400, 75, 45, 6, 38.0f, 1.70f, 18.0f, 20.0f, "C8232B", "Cars race here day and night. Loud: keep it away from bedrooms."},
        };
        for (const Venue& v : all) {
            BuildingDef d;
            d.id = v.id; d.displayName = v.name;
            d.category = BuildCategory::Leisure;
            d.archetype = BuildingArchetype::Stadium;
            d.sizeX = v.x; d.sizeZ = v.z; d.cost = v.cost; d.upkeepPerDay = v.upkeep; d.jobs = v.jobs;
            d.powerDemand = v.power;
            d.waterDemand = v.id == std::string("swimming_pool") ? 14.0f : float(v.x) * 0.6f;
            d.sewageOutput = d.waterDemand * 0.7f;
            d.service = ServiceKind::Leisure; d.serviceRadius = v.radius; d.serviceStrength = v.strength;
            d.noisePerDay = v.noise;
            d.landValueBonus = v.noise > 12.0f ? 2.0f : 8.0f;
            d.requiredLevel = v.level;
            d.xpReward = v.cost / 8;
            d.iconColor = palette::hex(v.colour);
            d.description = v.about;
            add(std::move(d));
        }
    }
    {
        BuildingDef d;
        d.id              = "stadium";
        d.displayName     = "Football stadium";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Stadium;
        d.sizeX           = 7;
        d.sizeZ           = 5;
        d.cost            = 4200;
        d.upkeepPerDay    = 80;
        d.jobs            = 70;
        d.powerDemand     = 30.0f;
        d.waterDemand     = 20.0f;
        d.sewageOutput    = 18.0f;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 44.0f;
        d.serviceStrength = 2.0f;
        d.noisePerDay     = 14.0f;
        d.landValueBonus  = 10.0f;
        d.requiredLevel   = 6;
        d.xpReward        = 450;
        d.iconColor       = palette::hex("46B0E0");
        d.description     = "A landmark that lifts the whole city - and jams every road near it.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "monument";
        d.displayName     = "Monument";
        d.category        = BuildCategory::Leisure;
        d.archetype       = BuildingArchetype::Monument;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 1800;
        d.upkeepPerDay    = 10;
        d.requiresRoad    = false;
        d.service         = ServiceKind::Leisure;
        d.serviceRadius   = 26.0f;
        d.serviceStrength = 1.0f;
        d.landValueBonus  = 22.0f;
        d.requiredLevel   = 6;
        d.xpReward        = 300;
        d.iconColor       = palette::hex("E0C54A");
        d.description     = "Pure prestige. Built when a city has nothing left to prove.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "bus_depot";
        d.displayName     = "Bus depot";
        d.category        = BuildCategory::Transport;
        d.archetype       = BuildingArchetype::BusDepot;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 620;
        d.upkeepPerDay    = 16;
        d.jobs            = 18;
        d.powerDemand     = 5.0f;
        d.waterDemand     = 4.0f;
        d.sewageOutput    = 3.0f;
        d.service         = ServiceKind::Transit;
        d.serviceRadius   = 26.0f;
        d.serviceStrength = 1.0f;
        d.noisePerDay     = 5.0f;
        d.requiredLevel   = 3;
        d.xpReward        = 120;
        d.iconColor       = palette::hex("E0A046");
        d.description     = "Takes cars off the street. Traffic drops wherever it reaches.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "dock";
        d.displayName            = "Dock";
        d.category               = BuildCategory::Transport;
        d.archetype              = BuildingArchetype::Dock;
        d.sizeX                  = 4;
        d.sizeZ                  = 3;
        d.cost                   = 880;
        d.upkeepPerDay           = 18;
        d.jobs                   = 26;
        d.powerDemand            = 6.0f;
        d.pollutionPerDay        = 6.0f;
        d.foodStorage            = 400.0f;
        d.requiresWaterAdjacency = true;
        d.requiresFlat           = false;
        d.requiredLevel          = 4;
        d.xpReward               = 180;
        d.iconColor              = palette::hex("5A6B7A");
        d.description            = "Moves goods by water and lands fishing boats.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id                     = "lighthouse";
        d.displayName            = "Lighthouse";
        d.category               = BuildCategory::Transport;
        d.archetype              = BuildingArchetype::Lighthouse;
        d.sizeX                  = 2;
        d.sizeZ                  = 2;
        d.cost                   = 520;
        d.upkeepPerDay           = 6;
        d.jobs                   = 2;
        d.powerDemand            = 2.0f;
        d.landValueBonus         = 8.0f;
        d.requiresWaterAdjacency = true;
        d.requiresRoad           = false;
        d.requiredLevel          = 5;
        d.xpReward               = 140;
        d.iconColor              = palette::hex("E05A4A");
        d.description            = "Guides boats in at night. Mostly, it just looks right on a headland.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "rail_track"; d.displayName = "Railway track";
        d.category = BuildCategory::Transport;
        d.isRoadTool = true;
        d.cost = 18; d.upkeepPerDay = 1;
        d.requiresRoad = false; d.requiresFlat = false; d.maxSlope = 1.9f; d.rotatable = false;
        d.requiredLevel = 1; d.xpReward = 1;
        d.iconColor = palette::hex("6B5A4A");
        d.description = "Drag to lay it. Crosses straight streets, and rivers on arches. Trains run by themselves.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "train_station"; d.displayName = "Railway station";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Terminal;
        d.sizeX = 5; d.sizeZ = 2; d.cost = 900; d.upkeepPerDay = 18; d.jobs = 14;
        d.powerDemand = 6.0f; d.waterDemand = 3.0f; d.sewageOutput = 2.0f;
        d.service = ServiceKind::Transit; d.serviceRadius = 22.0f; d.serviceStrength = 1.0f;
        d.landValueBonus = 8.0f; d.requiredLevel = 1; d.xpReward = 120;
        d.iconColor = palette::hex("8E2430");
        d.description = "Put its back to the track and trains will call. Two on a line earn fares.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "helipad"; d.displayName = "Heliport";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Hangar;
        d.sizeX = 2; d.sizeZ = 2; d.cost = 650; d.upkeepPerDay = 14; d.jobs = 5;
        d.powerDemand = 3.0f; d.noisePerDay = 7.0f;
        d.requiredLevel = 3; d.xpReward = 90;
        d.iconColor = palette::hex("A9302B");
        d.description = "Sightseeing flights over the city. Police stations and hospitals bring their own.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id             = "runway";
        d.displayName    = "Runway";
        d.category       = BuildCategory::Transport;
        d.archetype      = BuildingArchetype::Hangar;
        d.sizeX          = 12;
        d.sizeZ          = 3;
        d.cost           = 1800;
        d.upkeepPerDay   = 20;
        d.requiresRoad   = false;
        d.noisePerDay    = 20.0f;
        d.landValueBonus = -10.0f;
        d.maxSlope       = 1.6f;
        d.requiredLevel  = 4;
        d.xpReward       = 220;
        d.iconColor      = palette::hex("44484E");
        d.description    = "Build this first, out of town: it is loud, and nobody will have one near their home. The coast is best.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id             = "runway_long";
        d.displayName    = "Long runway";
        d.category       = BuildCategory::Transport;
        d.archetype      = BuildingArchetype::Hangar;
        d.sizeX          = 18;
        d.sizeZ          = 3;
        d.cost           = 3600;
        d.upkeepPerDay   = 45;
        d.requiresRoad   = false;
        d.noisePerDay    = 20.0f;
        d.landValueBonus = -10.0f;
        d.maxSlope       = 1.6f;
        d.requiredLevel  = 5;
        d.xpReward       = 220;
        d.iconColor      = palette::hex("44484E");
        d.description    = "Room for the big jets. Keep it well away from homes, with the sea or a lake off the end.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "airport_pier"; d.displayName = "Departures pier";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Terminal;
        d.sizeX = 6; d.sizeZ = 4; d.cost = 2400; d.upkeepPerDay = 28; d.jobs = 60;
        d.powerDemand = 18.0f; d.waterDemand = 14.0f; d.sewageOutput = 12.0f; d.noisePerDay = 6.0f;
        d.requiredLevel = 5; d.xpReward = 260;
        d.iconColor = palette::hex("4F7C93");
        d.description = "Check-in, lounges and two more gates with bridges to the planes. Goes beside a terminal, backing on to the stands.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "ferry_terminal"; d.displayName = "Ferry terminal";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Dock;
        d.sizeX = 4; d.sizeZ = 3; d.cost = 1100; d.upkeepPerDay = 24; d.jobs = 24;
        d.powerDemand = 6.0f; d.waterDemand = 5.0f; d.sewageOutput = 4.0f;
        d.service = ServiceKind::Transit; d.serviceRadius = 20.0f; d.serviceStrength = 0.9f;
        d.requiresWaterAdjacency = true; d.requiresFlat = false;
        d.requiredLevel = 2; d.xpReward = 140;
        d.iconColor = palette::hex("1F5F8B");
        d.description = "Tickets, a waiting room and a berth. Ferries run from here to the islands, and between terminals.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "travel_agent"; d.displayName = "Travel agent";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Shop;
        d.sizeX = 2; d.sizeZ = 2; d.floors = 2; d.cost = 380; d.upkeepPerDay = 6; d.jobs = 6;
        d.powerDemand = 2.0f; d.waterDemand = 1.0f; d.sewageOutput = 1.0f;
        d.requiredLevel = 1; d.xpReward = 40;
        d.iconColor = palette::hex("E07A2C");
        d.description = "Sells train, ferry and plane tickets. Three in ten more people travel with one in town.";
        add(std::move(d));
    }
    {
        BuildingDef d; d.id = "car_dealer"; d.displayName = "Car dealership"; d.category = BuildCategory::Transport; d.archetype = BuildingArchetype::Shop;
        d.sizeX = 4; d.sizeZ = 3; d.floors = 1; d.cost = 720; d.upkeepPerDay = 12; d.jobs = 14; d.powerDemand = 4.0f; d.waterDemand = 1.0f; d.sewageOutput = 1.0f; d.landValueBonus = 1.0f; d.requiredLevel = 2; d.xpReward = 70;
        d.iconColor = palette::hex("3E6E8E"); d.description = "New cars, one make to each showroom. Walk in and buy yourself one."; add(std::move(d));
    }
    {
        BuildingDef d; d.id = "drive_in"; d.displayName = "Drive-in cinema"; d.category = BuildCategory::Leisure; d.archetype = BuildingArchetype::Shop;
        d.sizeX = 5; d.sizeZ = 6; d.floors = 1; d.cost = 940; d.upkeepPerDay = 14; d.jobs = 9; d.powerDemand = 4.0f; d.waterDemand = 1.0f; d.sewageOutput = 1.0f; d.landValueBonus = 2.0f; d.requiredLevel = 1; d.xpReward = 60;
        d.iconColor = palette::hex("E0705A"); d.description = "A big screen under the stars, and a speaker for every car. Best after dark."; add(std::move(d));
    }
    // The high street. Cities put these up among the shops by themselves, too.
    struct Front { const char *id, *name, *about; int cost, jobs; const char* colour; }; for (const Front& f : {Front{"bank", "Bank", "Accounts, loans and cash machines. Money in the bank earns a little every day.", 620, 14, "2F6E9E"}, {"cinema", "Cinema", "Four films to choose from and a great deal of popcorn. Walk in, take a seat and watch one.", 780, 12, "B23A48"}, {"gym", "Gym", "Treadmills, weights and mats. Keeps people well.", 460, 8, "E2622A"}, {"arcade", "Amusement arcade", "Rows of games machines and grabbers full of teddies. Walk in and have a go.", 520, 9, "7A3FB0"}, {"bowling", "Bowling alley", "Six lanes, hired shoes and a snack bar. Walk in and bowl ten frames.", 880, 12, "D83A8C"}, {"multiplex", "Multiplex cinema", "Six screens under one roof, for a bigger city. Walk in and watch a film.", 1650, 26, "C8283A"}}) {
        BuildingDef d; d.id = f.id; d.displayName = f.name; d.category = std::string(f.id) == "bank" ? BuildCategory::Services : BuildCategory::Leisure; d.archetype = BuildingArchetype::Shop; const std::string id = f.id; d.sizeX = id == "multiplex" ? 5 : id == "bowling" ? 4 : 3; d.sizeZ = id == "multiplex" || id == "bowling" ? 3 : 2; d.floors = 2; d.cost = f.cost; d.upkeepPerDay = f.cost / 60; d.jobs = f.jobs; d.powerDemand = 3.0f; d.waterDemand = 1.5f; d.sewageOutput = 1.5f; d.landValueBonus = 4.0f; d.requiredLevel = 1; d.xpReward = 50; d.iconColor = palette::hex(f.colour); d.description = f.about; add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "space_centre"; d.displayName = "Space centre";
        d.category = BuildCategory::Industry;
        d.archetype = BuildingArchetype::Hangar;
        d.sizeX = 16; d.sizeZ = 13; d.cost = 14000; d.upkeepPerDay = 90; d.jobs = 180;
        d.powerDemand = 45.0f; d.waterDemand = 25.0f; d.sewageOutput = 18.0f; d.noisePerDay = 24.0f;
        d.maxSlope = 2.0f; d.requiredLevel = 6; d.xpReward = 1200;
        d.iconColor = palette::hex("1C4E8A");
        d.description = "Engineers, rockets and a launch pad. A satellite goes up every few days and the booster flies home. Keep it far from homes.";
        add(std::move(d));
    }
    {
        struct Base { const char* id; const char* name; int x, z, cost, upkeep, jobs; bool shore; float noise; const char* colour; const char* about; };
        const Base bases[] = {
            {"army_base",  "Army base",      8, 7, 4200, 34, 120, false, 12.0f, "59603C", "Barracks, tanks and two helicopters. People can sign up at 18."},
            {"air_base",   "Air force base", 12, 6, 6500, 46, 90, false, 22.0f, "5E93C8", "Fighter jets with their own strip. As loud as an airport, so keep it away from homes."},
            {"naval_yard", "Naval yard",     9, 6, 5600, 40, 110, true,  8.0f,  "33506B", "Dry dock, warships and submarines. Has to be on the shore."}};
        for (const Base& b : bases) {
            BuildingDef d;
            d.id = b.id; d.displayName = b.name;
            d.category = BuildCategory::Services;
            d.archetype = BuildingArchetype::Hangar;
            d.sizeX = b.x; d.sizeZ = b.z; d.cost = b.cost; d.upkeepPerDay = b.upkeep; d.jobs = b.jobs;
            d.powerDemand = 20.0f; d.waterDemand = 12.0f; d.sewageOutput = 10.0f; d.noisePerDay = b.noise;
            d.service = ServiceKind::Police; d.serviceRadius = 16.0f; d.serviceStrength = 0.35f;
            d.requiresWaterAdjacency = b.shore; d.maxSlope = b.shore ? 3.0f : 1.8f;
            d.landValueBonus = -4.0f; d.requiredLevel = 5; d.xpReward = 400;
            d.iconColor = palette::hex(b.colour);
            d.description = b.about;
            add(std::move(d));
        }
    }
    {
        BuildingDef d;
        d.id = "airport_apron"; d.displayName = "Aircraft stands";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Hangar;
        d.sizeX = 6; d.sizeZ = 3; d.cost = 700; d.upkeepPerDay = 12; d.jobs = 10;
        d.requiresRoad = false; d.maxSlope = 1.6f; d.noisePerDay = 6.0f;
        d.requiredLevel = 4; d.xpReward = 80;
        d.iconColor = palette::hex("8E8F8C");
        d.description = "Goes between the runway and the terminal. Arrivals taxi in and park here.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id = "airport_hotel"; d.displayName = "Airport hotel";
        d.category = BuildCategory::Transport;
        d.archetype = BuildingArchetype::Tower;
        d.sizeX = 3; d.sizeZ = 3; d.floors = 6; d.cost = 1900; d.upkeepPerDay = 40; d.jobs = 40;
        d.powerDemand = 12.0f; d.waterDemand = 14.0f; d.sewageOutput = 12.0f;
        d.requiredLevel = 5; d.xpReward = 180;
        d.iconColor = palette::hex("7A3140");
        d.description = "Beds for the early flight. Earns its keep beside a busy terminal.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "airport_terminal";
        d.displayName     = "Airport terminal";
        d.category        = BuildCategory::Transport;
        d.archetype       = BuildingArchetype::Terminal;
        d.sizeX           = 6;
        d.sizeZ           = 4;
        d.cost            = 3400;
        d.upkeepPerDay    = 70;
        d.jobs            = 90;
        d.powerDemand     = 28.0f;
        d.waterDemand     = 22.0f;
        d.sewageOutput    = 18.0f;
        d.service         = ServiceKind::Transit;
        d.serviceRadius   = 30.0f;
        d.serviceStrength = 1.2f;
        d.noisePerDay     = 12.0f;
        d.requiredLevel   = 5;
        d.xpReward        = 420;
        d.iconColor       = palette::hex("7FA9C4");
        d.description     = "Connects the city to the world. Goes beside a runway, with its back to the stands.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "hangar";
        d.displayName   = "Hangar";
        d.category      = BuildCategory::Transport;
        d.archetype     = BuildingArchetype::Hangar;
        d.sizeX         = 4;
        d.sizeZ         = 4;
        d.cost          = 900;
        d.upkeepPerDay  = 14;
        d.jobs          = 16;
        d.powerDemand   = 6.0f;
        d.noisePerDay   = 6.0f;
        d.requiredLevel = 5;
        d.xpReward      = 160;
        d.iconColor     = palette::hex("A7ADB5");
        d.description   = "Maintenance and parking for aircraft between flights.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "control_tower";
        d.displayName   = "Control tower";
        d.category      = BuildCategory::Transport;
        d.archetype     = BuildingArchetype::ControlTower;
        d.sizeX         = 2;
        d.sizeZ         = 2;
        d.cost          = 1200;
        d.upkeepPerDay  = 22;
        d.jobs          = 14;
        d.powerDemand   = 9.0f;
        d.requiredLevel = 5;
        d.xpReward      = 200;
        d.iconColor     = palette::hex("46B0E0");
        d.description   = "Half as many flights again. Goes beside a runway.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id             = "car_park";
        d.displayName    = "Car park";
        d.category       = BuildCategory::Transport;
        d.archetype      = BuildingArchetype::Plaza;
        d.sizeX          = 3;
        d.sizeZ          = 3;
        d.cost           = 180;
        d.upkeepPerDay   = 2;
        d.landValueBonus = -3.0f;
        d.requiredLevel  = 2;
        d.xpReward       = 20;
        d.iconColor      = palette::hex("4A4D52");
        d.description    = "Shops want one nearby or customers stay home.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "workshop";
        d.displayName     = "Workshop";
        d.category        = BuildCategory::Industry;
        d.archetype       = BuildingArchetype::Factory;
        d.sizeX           = 2;
        d.sizeZ           = 2;
        d.cost            = 240;
        d.upkeepPerDay    = 5;
        d.jobs            = 10;
        d.powerDemand     = 4.0f;
        d.waterDemand     = 2.0f;
        d.sewageOutput    = 2.0f;
        d.pollutionPerDay = 4.0f;
        d.noisePerDay     = 3.0f;
        d.requiredLevel   = 0;
        d.xpReward        = 40;
        d.iconColor       = palette::hex("8B6A45");
        d.description     = "Small-scale making and mending. The first industry a town gets.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "lumber_mill";
        d.displayName     = "Lumber mill";
        d.category        = BuildCategory::Industry;
        d.archetype       = BuildingArchetype::Warehouse;
        d.sizeX           = 3;
        d.sizeZ           = 3;
        d.cost            = 480;
        d.upkeepPerDay    = 9;
        d.jobs            = 18;
        d.powerDemand     = 7.0f;
        d.waterDemand     = 3.0f;
        d.pollutionPerDay = 6.0f;
        d.noisePerDay     = 7.0f;
        d.requiredLevel   = 1;
        d.xpReward        = 80;
        d.iconColor       = palette::hex("8C6239");
        d.description     = "Works best with forest nearby - it will clear the trees as it runs.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "quarry";
        d.displayName     = "Quarry";
        d.category        = BuildCategory::Industry;
        d.archetype       = BuildingArchetype::Warehouse;
        d.sizeX           = 4;
        d.sizeZ           = 4;
        d.cost            = 560;
        d.upkeepPerDay    = 11;
        d.jobs            = 22;
        d.powerDemand     = 9.0f;
        d.waterDemand     = 4.0f;
        d.pollutionPerDay = 12.0f;
        d.noisePerDay     = 14.0f;
        d.landValueBonus  = -10.0f;
        d.requiresFlat    = false;
        d.maxSlope        = 3.0f;
        d.requiredLevel   = 2;
        d.xpReward        = 90;
        d.iconColor       = palette::hex("8A8A93");
        d.description     = "Cuts stone out of the hillside. Noisy, dusty, necessary.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "factory";
        d.displayName     = "Factory";
        d.category        = BuildCategory::Industry;
        d.archetype       = BuildingArchetype::Factory;
        d.sizeX           = 4;
        d.sizeZ           = 3;
        d.cost            = 980;
        d.upkeepPerDay    = 20;
        d.jobs            = 48;
        d.powerDemand     = 18.0f;
        d.waterDemand     = 10.0f;
        d.sewageOutput    = 8.0f;
        d.pollutionPerDay = 18.0f;
        d.noisePerDay     = 10.0f;
        d.landValueBonus  = -8.0f;
        d.requiredLevel   = 3;
        d.xpReward        = 150;
        d.iconColor       = palette::hex("8A5A3C");
        d.description     = "Serious employment and serious smoke. Zone housing well away.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "warehouse";
        d.displayName   = "Warehouse";
        d.category      = BuildCategory::Industry;
        d.archetype     = BuildingArchetype::Warehouse;
        d.sizeX         = 4;
        d.sizeZ         = 3;
        d.cost          = 420;
        d.upkeepPerDay  = 7;
        d.jobs          = 14;
        d.powerDemand   = 5.0f;
        d.foodStorage   = 600.0f;
        d.noisePerDay   = 4.0f;
        d.requiredLevel = 2;
        d.xpReward      = 70;
        d.iconColor     = palette::hex("B6B4AC");
        d.description   = "Storage for goods and food. Keeps shops stocked.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id              = "refinery";
        d.displayName     = "Refinery";
        d.category        = BuildCategory::Industry;
        d.archetype       = BuildingArchetype::Factory;
        d.sizeX           = 5;
        d.sizeZ           = 4;
        d.cost            = 2400;
        d.upkeepPerDay    = 46;
        d.jobs            = 70;
        d.powerDemand     = 34.0f;
        d.waterDemand     = 26.0f;
        d.sewageOutput    = 20.0f;
        d.pollutionPerDay = 38.0f;
        d.noisePerDay     = 14.0f;
        d.landValueBonus  = -20.0f;
        d.requiredLevel   = 6;
        d.xpReward        = 280;
        d.iconColor       = palette::hex("6A6A72");
        d.description     = "The dirtiest thing you can build. Also the most profitable.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id             = "tech_park";
        d.displayName    = "Technology park";
        d.category       = BuildCategory::Industry;
        d.archetype      = BuildingArchetype::OfficeBlock;
        d.sizeX          = 4;
        d.sizeZ          = 4;
        d.cost           = 2800;
        d.upkeepPerDay   = 40;
        d.jobs           = 80;
        d.powerDemand    = 22.0f;
        d.waterDemand    = 10.0f;
        d.sewageOutput   = 8.0f;
        d.landValueBonus = 12.0f;
        d.requiredLevel  = 8;
        d.xpReward       = 320;
        d.iconColor      = palette::hex("7A8CD4");
        d.description    = "Clean industry for an educated workforce. Needs a university.";
        add(std::move(d));
    }
    {
        struct Tool { const char* id; const char* name; BuildCategory where; int cost; const char* colour; const char* about; };
        const Tool tools[] = {
            {"district_paint", "Paint district", BuildCategory::Zoning, 0, "2F9E8F", "Mark out part of the city, then give it its own rules and tax."},
            {"district_rub", "Rub out district", BuildCategory::Zoning, 0, "8A9299", "Take land back out of a district."},
            {"bus_line", "Draw a bus line", BuildCategory::Transport, 15, "E23D3D", "Click streets in turn to make stops. Click the first one again to finish."},
            {"move_building", "Move a building", BuildCategory::Demolish, 0, "3A86B5", "Pick up anything and put it somewhere else, for a tenth of its price."}};
        for (const Tool& t : tools) {
            BuildingDef d;
            d.id = t.id; d.displayName = t.name; d.category = t.where; d.cost = t.cost; d.upkeepPerDay = 0;
            d.requiresRoad = false; d.requiresFlat = false; d.requiredLevel = 0; d.xpReward = 0;
            d.isCityTool = true; d.iconColor = palette::hex(t.colour); d.description = t.about;
            add(std::move(d));
        }
    }
    {
        BuildingDef d;
        d.id = "storm_shelter"; d.displayName = "Storm shelter"; d.category = BuildCategory::Services;
        d.archetype = BuildingArchetype::CivicHall; d.sizeX = 3; d.sizeZ = 2; d.cost = 900; d.upkeepPerDay = 8; d.jobs = 3;
        d.powerDemand = 2.0f; d.waterDemand = 1.0f; d.sewageOutput = 1.0f; d.requiredLevel = 2; d.xpReward = 120;
        d.iconColor = palette::hex("C98A12");
        d.description = "Watches the weather and sounds the sirens. More warning of a disaster, and far fewer people hurt.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "terrain_raise";
        d.terrainOp     = BuildingDef::TerrainOp::Raise;
        d.displayName   = "Raise ground";
        d.category      = BuildCategory::Terraform;
        d.cost          = 12;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.rotatable     = false;
        d.requiredLevel = 2;
        d.xpReward      = 0;
        d.iconColor     = palette::hex("8A7352");
        d.description   = "Build up the land under the cursor.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "terrain_lower";
        d.terrainOp     = BuildingDef::TerrainOp::Lower;
        d.displayName   = "Lower ground";
        d.category      = BuildCategory::Terraform;
        d.cost          = 12;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.rotatable     = false;
        d.requiredLevel = 2;
        d.xpReward      = 0;
        d.iconColor     = palette::hex("6B4F3A");
        d.description   = "Dig the land down. Below sea level it floods.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "terrain_level";
        d.terrainOp     = BuildingDef::TerrainOp::Level;
        d.displayName   = "Level ground";
        d.category      = BuildCategory::Terraform;
        d.cost          = 18;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.rotatable     = false;
        d.requiredLevel = 2;
        d.xpReward      = 0;
        d.iconColor     = palette::hex("B6B4AC");
        d.description   = "Flatten an area to one height, ready to build on.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "plant_trees";
        d.displayName   = "Plant trees";
        d.category      = BuildCategory::Terraform;
        d.cost          = 8;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.rotatable     = false;
        d.requiredLevel = 1;
        d.xpReward      = 1;
        d.iconColor     = palette::hex("3F7F2E");
        d.description   = "Replant woodland. Soaks up pollution over time.";
        add(std::move(d));
    }
    {
        BuildingDef d;
        d.id            = "demolish";
        d.displayName   = "Demolish";
        d.category      = BuildCategory::Demolish;
        d.cost          = 0;
        d.upkeepPerDay  = 0;
        d.requiresRoad  = false;
        d.requiresFlat  = false;
        d.rotatable     = false;
        d.requiredLevel = 0;
        d.xpReward      = 0;
        d.iconColor     = palette::hex("E05A4A");
        d.shortcut      = "X";
        d.description   = "Clear buildings, roads and zoning. Refunds a fraction of the cost.";
        add(std::move(d));
    }
}

// ---- the ages ---------------------------------------------------------------
// What belongs to one age only, and when everything else is invented.
void buildAges() {
    const auto grow = [](const char* id, const char* name, BuildingArchetype a, ZoneType z, int tier, int sx, int sz, int floors, int res, int jobs, int cost, float value, int age, int last, float dirt = 0.0f) {
        addGrowable(id, name, a, z, tier, sx, sz, floors, res, jobs, cost, value, dirt); BuildingDef& d = g_all.back(); d.age = age; d.lastAge = last;
        if (age < 2) d.powerDemand = d.waterDemand = d.sewageOutput = 0.0f;      // candles, buckets and a hole in the ground
    };
    using A = BuildingArchetype; using Z = ZoneType;
    grow("grow_stone_hut",       "Hut",            A::Cottage, Z::ResidentialLow, 0, 2, 2, 1,  3,  0,  30, 0.00f, 0, 0);
    grow("grow_stone_longhouse", "Longhouse",      A::House,   Z::ResidentialLow, 1, 3, 2, 1,  6,  0,  60, 0.30f, 0, 0);
    grow("grow_stone_barter",    "Barter stall",   A::Shop,    Z::CommercialLow,  0, 2, 2, 1,  0,  4,  35, 0.00f, 0, 0);
    grow("grow_stone_flint",     "Flint workshop", A::Factory, Z::Industrial,     0, 2, 2, 1,  0,  5,  45, 0.00f, 0, 0, 0.5f);
    grow("grow_med_cottage",     "Thatched cottage", A::Cottage, Z::ResidentialLow, 0, 2, 2, 1,  4, 0,  60, 0.00f, 1, 1);
    grow("grow_med_townhouse",   "Timber house",   A::House,   Z::ResidentialLow, 1, 2, 2, 3,  6,  0, 110, 0.28f, 1, 1);
    grow("grow_med_shop",        "Merchant's shop", A::Shop,   Z::CommercialLow,  0, 2, 2, 3,  2,  5, 100, 0.00f, 1, 1);
    grow("grow_med_smithy",      "Smithy",         A::Factory, Z::Industrial,     0, 2, 2, 1,  0,  8, 110, 0.00f, 1, 1, 2.0f);
    grow("grow_space_home",      "Dome home",      A::House,   Z::ResidentialLow, 2, 2, 2, 1, 12,  0, 400, 0.30f, 4, 4);
    grow("grow_space_garden",    "Sky garden",     A::Tower,   Z::ResidentialMedium, 2, 3, 3, 8, 210, 10, 2400, 0.40f, 4, 4);
    grow("grow_space_shop",      "Holo store",     A::Shop,    Z::CommercialLow,  2, 3, 2, 1,  0, 30, 700, 0.30f, 4, 4);
    grow("grow_space_spire",     "Science spire",  A::Tower,   Z::Office,         2, 4, 4, 11, 0, 300, 4600, 0.50f, 4, 4);
    grow("grow_space_works",     "Robot works",    A::Factory, Z::Industrial,     3, 3, 3, 1,  0, 40, 1300, 0.20f, 4, 4, 1.0f);

    const auto place = [](const char* id, const char* name, BuildCategory c, A a, int sx, int sz, int cost, int upkeep, int jobs, ServiceKind s, float radius, float value, int age, int last, const char* about) {
        BuildingDef d; d.id = id; d.displayName = name; d.category = c; d.archetype = a; d.sizeX = sx; d.sizeZ = sz; d.cost = cost; d.upkeepPerDay = upkeep; d.jobs = jobs; d.service = s; d.serviceRadius = radius; d.serviceStrength = 1.0f; d.landValueBonus = value; d.age = age; d.lastAge = last; d.requiredLevel = 0; d.xpReward = 60; d.maxSlope = 1.6f; d.iconColor = palette::hex("A8834E"); d.description = about; add(std::move(d));
    };
    place("big_fire",     "Great fire",    BuildCategory::Leisure,   A::Plaza,       2, 2,  40, 1,  0, ServiceKind::Leisure,   13, 5, 0, 0, "Somewhere warm to sit, eat and tell stories.");
    place("healer_hut",   "Healer's hut",  BuildCategory::Services,  A::Cottage,     2, 2,  80, 2,  4, ServiceKind::Health,    18, 2, 0, 1, "Herbs, bandages and good advice.");
    place("watch_post",   "Watchtower",    BuildCategory::Services,  A::ControlTower, 2, 2, 70, 2,  4, ServiceKind::Police,    20, 1, 0, 1, "Somebody always has an eye out for trouble.");
    place("painted_cave", "Painted cave",  BuildCategory::Education, A::SchoolBlock, 3, 2, 120, 2,  8, ServiceKind::Education, 20, 4, 0, 0, "The elders teach here. Adds to what your people know.");
    place("stone_circle", "Stone circle",  BuildCategory::Leisure,   A::Monument,    4, 4, 600, 3,  0, ServiceKind::Faith,     26, 9, 0, 4, "A great work, lined up with the sun. Needed to reach the Middle Ages.");
    place("castle",       "Castle",        BuildCategory::Services,  A::Monument,    5, 5, 2600, 14, 24, ServiceKind::Police,  34, 14, 1, 4, "Walls, towers and a keep. Needed to reach the Machine Age.");
    place("monastery",    "Monastery",     BuildCategory::Education, A::SchoolBlock, 3, 3, 480, 6, 14, ServiceKind::Education, 26, 6, 1, 1, "Monks copy books and teach. Adds to what your people know.");
    place("barrow",       "Burial mound",  BuildCategory::Services,  A::Cemetery,    3, 3, 60, 1,   0, ServiceKind::Faith,     12, 1, 0, 0, "Where your people lay their dead, ringed with stones.");
    place("cemetery_large", "Cemetery",    BuildCategory::Services,  A::Cemetery,    5, 5, 900, 12, 6, ServiceKind::Faith,     16, 3, 2, 4, "Room for a whole town, with a chapel and yew trees.");
    place("crematorium",  "Crematorium",   BuildCategory::Services,  A::Cemetery,    4, 4, 1800, 22, 8, ServiceKind::Faith,    18, 2, 2, 4, "A quiet garden with a plaque for each person. Holds many more.");
    place("med_inn",      "Inn",           BuildCategory::Leisure,   A::Shop,        3, 2, 260, 4,  8, ServiceKind::Leisure,   16, 4, 1, 1, "A bed, a fire and a mug of something.");
    { BuildingDef d; d.id = "power_fusion"; d.displayName = "Fusion plant"; d.category = BuildCategory::Power; d.archetype = A::PowerPlant; d.sizeX = d.sizeZ = 4; d.cost = 9000; d.upkeepPerDay = 40; d.jobs = 24; d.powerProduced = 1400; d.waterDemand = 8; d.utilityRadius = 40; d.age = 4; d.xpReward = 400; d.iconColor = palette::hex("6FE3FF"); d.description = "A small star in a magnetic bottle. A great deal of power and no smoke at all."; add(std::move(d)); }

    // Everything else, by when it was invented. The rest is the Tech Age.
    static const char* first[3][60] = {
        {"zone_res_low", "zone_com_low", "zone_industry", "zone_farm", "zone_park", "road_dirt", "path_foot", "pasture_cows", "pasture_sheep", "orchard", "granary", "well", "quarry", "move_building", "terrain_raise", "terrain_lower", "terrain_level", "plant_trees", "demolish"},
        {"road_street", "road_bridge", "farmhouse", "barn", "stable", "windmill", "market", "church", "cemetery", "lumber_mill", "plaza", "monument", "lighthouse", "dock"},
        {"zone_res_med", "road_avenue", "grow_res_cottage", "grow_res_house", "grow_res_terrace", "grow_com_shop", "grow_com_parade", "grow_ind_workshop", "grow_ind_works", "grow_ind_plant", "greenhouse", "irrigation_pump", "power_coal", "power_hydro", "power_substation", "water_pump", "water_tower", "water_treatment", "sewage_outlet", "sewage_septic", "sewage_treatment", "police_post", "fire_post", "clinic", "bank", "cinema", "gym", "car_dealer", "town_hall", "school_primary", "school_high", "library", "park_small", "playground", "sports_field", "bandstand", "golf_course", "driving_range", "funfair", "stadium", "bus_depot", "rail_track", "train_station", "ferry_terminal", "army_base", "naval_yard", "workshop", "factory", "warehouse", "district_paint", "district_rub", "bus_line", "storm_shelter", "university"}};
    for (BuildingDef& d : g_all) {
        for (int a = 0; a < 3; ++a) for (const char* id : first[a]) if (id && d.id == id) d.age = a;
        if (d.id == "space_centre") d.age = 4;
        if (d.id == "university") { d.age = 3; d.requiredLevel = std::min(d.requiredLevel, 6); }
        if (d.id == "train_station" || d.id == "rail_track") d.requiredLevel = std::min(d.requiredLevel, 3);
        if (d.id == "well" || d.id == "granary" || d.id == "quarry" || d.id == "cemetery" || d.id == "market" || d.id == "church" || d.id == "windmill" || d.id == "farmhouse" || d.id == "barn" || d.id == "stable" || d.id == "road_street" || d.id == "road_bridge") d.requiredLevel = std::min(d.requiredLevel, 1);
        if (d.age < 2 && d.age > 0 && d.powerDemand > 0 && (d.id == "market" || d.id == "church" || d.id == "farmhouse" || d.id == "barn" || d.id == "windmill" || d.id == "stable" || d.id == "lumber_mill")) d.powerDemand = d.waterDemand = d.sewageOutput = 0.0f;
        if (d.id == "granary" || d.id == "well" || d.id == "quarry") d.powerDemand = d.waterDemand = d.sewageOutput = 0.0f;
    }
}

void buildAll() {
    g_all.clear();
    g_all.reserve(200);
    buildZoning();
    buildPlaceables();
    buildGrowables();
    buildAges();

    for (BuildingDef& d : mods::load(g_all)) g_all.push_back(std::move(d));
    g_byId.clear();
    g_byId.reserve(g_all.size() * 2);
    for (const BuildingDef& d : g_all) g_byId.emplace(d.id, &d);
}

void ensureBuilt() {
    static std::once_flag once;
    std::call_once(once, buildAll);
}

} // namespace

const std::vector<BuildingDef>& all() { ensureBuilt(); return g_all; }

const BuildingDef* get(const std::string& id) {
    ensureBuilt();
    const auto it = g_byId.find(id);
    return it != g_byId.end() ? it->second : nullptr;
}

std::vector<const BuildingDef*> inCategory(BuildCategory category, int maxLevel, int age) {
    ensureBuilt();
    std::vector<const BuildingDef*> result;
    for (const BuildingDef& d : g_all)
        // The build category is where the growables live when a player wants
        // to put one up directly instead of zoning and waiting.
        if (d.category == category && d.requiredLevel <= maxLevel && (age < 0 || (d.age <= age && d.lastAge >= age)) &&
            (!d.isGrowable || category == BuildCategory::Buildings))
            result.push_back(&d);
    return result;
}

std::vector<const BuildingDef*> unlockedAtLevel(int level) {
    ensureBuilt();
    std::vector<const BuildingDef*> result;
    for (const BuildingDef& d : g_all)
        if (d.requiredLevel == level && !d.isGrowable) result.push_back(&d);
    return result;
}

std::vector<const BuildingDef*> growablesFor(ZoneType zone) {
    ensureBuilt();
    std::vector<const BuildingDef*> result;
    for (const BuildingDef& d : g_all)
        if (d.isGrowable && d.growsIn == zone) result.push_back(&d);
    std::sort(result.begin(), result.end(),
              [](const BuildingDef* a, const BuildingDef* b) {
                  return a->densityTier < b->densityTier;
              });
    return result;
}

ZoneType zoneFor(const BuildingDef* def) {
    if (!def || !def->isZoneTool) return ZoneType::None;
    if (def->id == "zone_res_low")   return ZoneType::ResidentialLow;
    if (def->id == "zone_res_med")   return ZoneType::ResidentialMedium;
    if (def->id == "zone_res_high")  return ZoneType::ResidentialHigh;
    if (def->id == "zone_com_low")   return ZoneType::CommercialLow;
    if (def->id == "zone_com_high")  return ZoneType::CommercialHigh;
    if (def->id == "zone_office")    return ZoneType::Office;
    if (def->id == "zone_industry")  return ZoneType::Industrial;
    if (def->id == "zone_farm")      return ZoneType::Farmland;
    if (def->id == "zone_park")      return ZoneType::Park;
    return ZoneType::None;
}

} // namespace cityscape::buildingdb
