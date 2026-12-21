// ---------------------------------------------------------------------------
//  Crops.
//
//  The spread of growth times, water needs and sowing seasons is what makes
//  crop rotation worth doing rather than planting wheat everywhere.
// ---------------------------------------------------------------------------
#pragma once

#include "render/color.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

enum class CropType : uint8_t {
    Fallow = 0, Wheat, Barley, Rye, Oats, Corn, Onion, Potato, Carrot,
    Turnip, Beetroot, Cabbage, Lettuce, Tomato, Pumpkin, Strawberry,
    Sunflower, Soybean, Flax, Hops, Rice, Grapes, Apples, Pasture, Count
};

// How a crop is drawn, which also decides how it behaves in the field.
enum class CropForm : uint8_t {
    Grain = 0,  // dense stalks with a seed head
    Root,       // bulb or crown sitting in a ridge of soil
    Leafy,      // tight heads of leaves
    Vine,       // staked rows with fruit
    Tall,       // corn, sunflowers
    Orchard,    // trees in rows
    Paddy,      // flooded field
    Trellis,    // hops, grapes
    Grass,      // pasture for animals
    Count
};

enum class Season : uint8_t { Spring = 0, Summer, Autumn, Winter, Count };

struct CropDef {
    CropType    type = CropType::Wheat;
    std::string displayName;
    CropForm    form = CropForm::Grain;

    // In-game days from sowing to harvest at ideal fertility.
    float growthDays = 60.0f;
    // Food units produced per tile at full fertility and health.
    float yieldPerTile = 10.0f;
    // Cost in credits to sow one tile.
    int   seedCost = 6;
    // Market value per unit of produce.
    float unitPrice = 1.0f;
    // Water demand per tile per day. Paddy rice is thirsty, rye is not.
    float waterDemand = 1.0f;
    // Minimum soil fertility below which the crop will not thrive.
    float minFertility = 0.2f;

    std::vector<Season> sowSeasons{Season::Spring};

    // Dies if left in the ground through a frost.
    bool frostTender = true;
    // Harvested without replanting: pasture, orchards, vines.
    bool perennial = false;

    Color plantColor   = palette::hex("6E9B45");
    Color produceColor = palette::hex("D8C25A");

    int         requiredLevel = 0;
    std::string blurb;

    int   plantsPerTile = 14;
    float matureHeight  = 0.6f;
};

namespace cropdb {

const std::vector<CropDef>& all();
const CropDef& get(CropType type);
bool canSow(CropType type, Season season);
std::vector<const CropDef*> sowableIn(Season season, int playerLevel);

// Season from the year fraction the city clock keeps.
Season seasonFor(float season01);

} // namespace cropdb
} // namespace cityscape
