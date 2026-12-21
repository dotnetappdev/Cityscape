#include "farming/crop_def.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace cityscape::cropdb {
namespace {

std::vector<CropDef> g_all;
std::unordered_map<uint8_t, const CropDef*> g_byType;

void add(CropDef&& def) { g_all.push_back(std::move(def)); }

void buildAll() {
    g_all.clear();
    g_all.reserve(32);

    // Fallow is a real state rather than an absence, so a field between crops
    // still has something to draw and something to say in the UI.
    {
        CropDef d;
        d.type          = CropType::Fallow;
        d.displayName   = "Fallow";
        d.form          = CropForm::Grass;
        d.growthDays    = 1.0f;
        d.yieldPerTile  = 0.0f;
        d.seedCost      = 0;
        d.unitPrice     = 0.0f;
        d.waterDemand   = 0.0f;
        d.minFertility  = 0.0f;
        d.sowSeasons    = {Season::Spring, Season::Summer, Season::Autumn, Season::Winter};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("8A7A52");
        d.produceColor  = palette::hex("6B5A3C");
        d.plantsPerTile = 0;
        d.matureHeight  = 0.05f;
        d.blurb         = "Resting ground. Fertility recovers while it lies idle.";
        add(std::move(d));
    }

    {
        CropDef d;
        d.type          = CropType::Wheat;
        d.displayName   = "Wheat";
        d.form          = CropForm::Grain;
        d.growthDays    = 70.0f;
        d.yieldPerTile  = 12.0f;
        d.seedCost      = 5;
        d.unitPrice     = 1.0f;
        d.waterDemand   = 0.9f;
        d.minFertility  = 0.25f;
        d.sowSeasons    = {Season::Spring, Season::Autumn};
        d.frostTender   = false;
        d.plantColor    = palette::hex("A8A045");
        d.produceColor  = palette::hex("E0C765");
        d.plantsPerTile = 26;
        d.matureHeight  = 0.72f;
        d.blurb         = "The backbone of any city's bread supply. Hardy and forgiving.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Barley;
        d.displayName   = "Barley";
        d.form          = CropForm::Grain;
        d.growthDays    = 60.0f;
        d.yieldPerTile  = 10.0f;
        d.seedCost      = 5;
        d.unitPrice     = 1.1f;
        d.waterDemand   = 0.7f;
        d.minFertility  = 0.2f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.plantColor    = palette::hex("B0A656");
        d.produceColor  = palette::hex("D8C879");
        d.plantsPerTile = 26;
        d.matureHeight  = 0.66f;
        d.blurb         = "Tolerates poor soil. Feeds livestock and the brewery alike.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Rye;
        d.displayName   = "Rye";
        d.form          = CropForm::Grain;
        d.growthDays    = 78.0f;
        d.yieldPerTile  = 9.0f;
        d.seedCost      = 4;
        d.unitPrice     = 1.0f;
        d.waterDemand   = 0.55f;
        d.minFertility  = 0.12f;
        d.sowSeasons    = {Season::Autumn};
        d.frostTender   = false;
        d.plantColor    = palette::hex("97974E");
        d.produceColor  = palette::hex("C9BE72");
        d.plantsPerTile = 24;
        d.matureHeight  = 0.85f;
        d.blurb         = "Grows where nothing else will. Overwinters happily.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Oats;
        d.displayName   = "Oats";
        d.form          = CropForm::Grain;
        d.growthDays    = 64.0f;
        d.yieldPerTile  = 10.0f;
        d.seedCost      = 5;
        d.unitPrice     = 1.0f;
        d.waterDemand   = 1.0f;
        d.minFertility  = 0.22f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.plantColor    = palette::hex("A5A860");
        d.produceColor  = palette::hex("DCD28A");
        d.plantsPerTile = 24;
        d.matureHeight  = 0.7f;
        d.blurb         = "Likes a wet spring. Good rotation partner for roots.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Corn;
        d.displayName   = "Corn";
        d.form          = CropForm::Tall;
        d.growthDays    = 85.0f;
        d.yieldPerTile  = 18.0f;
        d.seedCost      = 9;
        d.unitPrice     = 1.2f;
        d.waterDemand   = 1.5f;
        d.minFertility  = 0.42f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("5C8F38");
        d.produceColor  = palette::hex("E8C244");
        d.plantsPerTile = 9;
        d.matureHeight  = 1.8f;
        d.requiredLevel = 2;
        d.blurb         = "Heavy yields, heavy thirst. Needs rich ground and a long summer.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Onion;
        d.displayName   = "Onions";
        d.form          = CropForm::Root;
        d.growthDays    = 55.0f;
        d.yieldPerTile  = 14.0f;
        d.seedCost      = 7;
        d.unitPrice     = 1.5f;
        d.waterDemand   = 1.0f;
        d.minFertility  = 0.38f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.plantColor    = palette::hex("6FA050");
        d.produceColor  = palette::hex("C9A36A");
        d.plantsPerTile = 20;
        d.matureHeight  = 0.38f;
        d.blurb         = "Stores through winter and sells well. Hates waterlogged soil.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Potato;
        d.displayName   = "Potatoes";
        d.form          = CropForm::Root;
        d.growthDays    = 68.0f;
        d.yieldPerTile  = 20.0f;
        d.seedCost      = 8;
        d.unitPrice     = 0.9f;
        d.waterDemand   = 1.1f;
        d.minFertility  = 0.3f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("4F8440");
        d.produceColor  = palette::hex("C2A878");
        d.plantsPerTile = 16;
        d.matureHeight  = 0.42f;
        d.blurb         = "The most calories per tile in the game. Feeds a crowd cheaply.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Carrot;
        d.displayName   = "Carrots";
        d.form          = CropForm::Root;
        d.growthDays    = 58.0f;
        d.yieldPerTile  = 13.0f;
        d.seedCost      = 6;
        d.unitPrice     = 1.2f;
        d.waterDemand   = 0.95f;
        d.minFertility  = 0.35f;
        d.sowSeasons    = {Season::Spring, Season::Summer};
        d.frostTender   = false;
        d.plantColor    = palette::hex("4C8C3C");
        d.produceColor  = palette::hex("E08430");
        d.plantsPerTile = 24;
        d.matureHeight  = 0.34f;
        d.blurb         = "Quick, reliable and happy in sandy ground.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Turnip;
        d.displayName   = "Turnips";
        d.form          = CropForm::Root;
        d.growthDays    = 48.0f;
        d.yieldPerTile  = 12.0f;
        d.seedCost      = 4;
        d.unitPrice     = 0.8f;
        d.waterDemand   = 0.8f;
        d.minFertility  = 0.2f;
        d.sowSeasons    = {Season::Spring, Season::Summer, Season::Autumn};
        d.frostTender   = false;
        d.plantColor    = palette::hex("5E9440");
        d.produceColor  = palette::hex("D9D2E0");
        d.plantsPerTile = 20;
        d.matureHeight  = 0.33f;
        d.blurb         = "Fast and undemanding. The filler crop between the good ones.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Beetroot;
        d.displayName   = "Beetroot";
        d.form          = CropForm::Root;
        d.growthDays    = 62.0f;
        d.yieldPerTile  = 12.0f;
        d.seedCost      = 6;
        d.unitPrice     = 1.3f;
        d.waterDemand   = 0.9f;
        d.minFertility  = 0.33f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.plantColor    = palette::hex("7A5A4A");
        d.produceColor  = palette::hex("8C2F4A");
        d.plantsPerTile = 20;
        d.matureHeight  = 0.36f;
        d.blurb         = "Deep red leaves make a striking field. Sweetens the market basket.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Cabbage;
        d.displayName   = "Cabbage";
        d.form          = CropForm::Leafy;
        d.growthDays    = 72.0f;
        d.yieldPerTile  = 15.0f;
        d.seedCost      = 7;
        d.unitPrice     = 1.1f;
        d.waterDemand   = 1.2f;
        d.minFertility  = 0.4f;
        d.sowSeasons    = {Season::Spring, Season::Summer};
        d.frostTender   = false;
        d.plantColor    = palette::hex("7FA86A");
        d.produceColor  = palette::hex("9FC27F");
        d.plantsPerTile = 9;
        d.matureHeight  = 0.32f;
        d.blurb         = "Shrugs off the first frosts. Big heads, big water bill.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Lettuce;
        d.displayName   = "Lettuce";
        d.form          = CropForm::Leafy;
        d.growthDays    = 38.0f;
        d.yieldPerTile  = 9.0f;
        d.seedCost      = 5;
        d.unitPrice     = 1.6f;
        d.waterDemand   = 1.4f;
        d.minFertility  = 0.45f;
        d.sowSeasons    = {Season::Spring, Season::Summer};
        d.frostTender   = true;
        d.plantColor    = palette::hex("8FC265");
        d.produceColor  = palette::hex("A8D47A");
        d.plantsPerTile = 16;
        d.matureHeight  = 0.24f;
        d.blurb         = "Harvested in weeks, worth good money, wilts if you look away.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Tomato;
        d.displayName   = "Tomatoes";
        d.form          = CropForm::Vine;
        d.growthDays    = 76.0f;
        d.yieldPerTile  = 17.0f;
        d.seedCost      = 11;
        d.unitPrice     = 1.8f;
        d.waterDemand   = 1.5f;
        d.minFertility  = 0.48f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("4F8440");
        d.produceColor  = palette::hex("C8332C");
        d.plantsPerTile = 9;
        d.matureHeight  = 0.95f;
        d.requiredLevel = 3;
        d.blurb         = "High value, needs staking, and one cold night ends it.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Pumpkin;
        d.displayName   = "Pumpkins";
        d.form          = CropForm::Vine;
        d.growthDays    = 90.0f;
        d.yieldPerTile  = 16.0f;
        d.seedCost      = 10;
        d.unitPrice     = 1.4f;
        d.waterDemand   = 1.3f;
        d.minFertility  = 0.44f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("3F7A33");
        d.produceColor  = palette::hex("E08C2A");
        d.plantsPerTile = 4;
        d.matureHeight  = 0.4f;
        d.requiredLevel = 2;
        d.blurb         = "Sprawling vines and an autumn payday.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Strawberry;
        d.displayName   = "Strawberries";
        d.form          = CropForm::Vine;
        d.growthDays    = 52.0f;
        d.yieldPerTile  = 11.0f;
        d.seedCost      = 13;
        d.unitPrice     = 2.4f;
        d.waterDemand   = 1.2f;
        d.minFertility  = 0.5f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.perennial     = true;
        d.plantColor    = palette::hex("4A8C42");
        d.produceColor  = palette::hex("D43A48");
        d.plantsPerTile = 20;
        d.matureHeight  = 0.2f;
        d.requiredLevel = 4;
        d.blurb         = "Comes back each year. The luxury end of the produce market.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Sunflower;
        d.displayName   = "Sunflowers";
        d.form          = CropForm::Tall;
        d.growthDays    = 80.0f;
        d.yieldPerTile  = 11.0f;
        d.seedCost      = 8;
        d.unitPrice     = 1.5f;
        d.waterDemand   = 0.9f;
        d.minFertility  = 0.3f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("5C8F38");
        d.produceColor  = palette::hex("F0C92E");
        d.plantsPerTile = 9;
        d.matureHeight  = 1.7f;
        d.requiredLevel = 2;
        d.blurb         = "Oil and seed, and the best-looking field on the map.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Soybean;
        d.displayName   = "Soybeans";
        d.form          = CropForm::Leafy;
        d.growthDays    = 74.0f;
        d.yieldPerTile  = 13.0f;
        d.seedCost      = 7;
        d.unitPrice     = 1.3f;
        d.waterDemand   = 1.0f;
        d.minFertility  = 0.28f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("6B9442");
        d.produceColor  = palette::hex("C7B96A");
        d.plantsPerTile = 16;
        d.matureHeight  = 0.45f;
        d.requiredLevel = 3;
        d.blurb         = "Fixes nitrogen: leaves the soil better than it found it.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Flax;
        d.displayName   = "Flax";
        d.form          = CropForm::Grain;
        d.growthDays    = 66.0f;
        d.yieldPerTile  = 8.0f;
        d.seedCost      = 6;
        d.unitPrice     = 2.0f;
        d.waterDemand   = 0.85f;
        d.minFertility  = 0.3f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.plantColor    = palette::hex("7FA88F");
        d.produceColor  = palette::hex("8FA8D4");
        d.plantsPerTile = 26;
        d.matureHeight  = 0.6f;
        d.requiredLevel = 3;
        d.blurb         = "Blue flowers, linen and oil. Industry wants every bale.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Hops;
        d.displayName   = "Hops";
        d.form          = CropForm::Trellis;
        d.growthDays    = 88.0f;
        d.yieldPerTile  = 9.0f;
        d.seedCost      = 15;
        d.unitPrice     = 2.8f;
        d.waterDemand   = 1.3f;
        d.minFertility  = 0.45f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("5F8F3A");
        d.produceColor  = palette::hex("B6C46A");
        d.plantsPerTile = 6;
        d.matureHeight  = 2.4f;
        d.requiredLevel = 5;
        d.blurb         = "Tall trellises and a high price. Breweries pay for these.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Rice;
        d.displayName   = "Rice";
        d.form          = CropForm::Paddy;
        d.growthDays    = 92.0f;
        d.yieldPerTile  = 19.0f;
        d.seedCost      = 10;
        d.unitPrice     = 1.2f;
        d.waterDemand   = 3.2f;
        d.minFertility  = 0.3f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = true;
        d.plantColor    = palette::hex("7FA84A");
        d.produceColor  = palette::hex("DCCF86");
        d.plantsPerTile = 20;
        d.matureHeight  = 0.55f;
        d.requiredLevel = 4;
        d.blurb         = "Must be flooded. Only worth it beside a river or a reservoir.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Grapes;
        d.displayName   = "Vineyard";
        d.form          = CropForm::Trellis;
        d.growthDays    = 120.0f;
        d.yieldPerTile  = 12.0f;
        d.seedCost      = 24;
        d.unitPrice     = 3.4f;
        d.waterDemand   = 0.8f;
        d.minFertility  = 0.4f;
        d.sowSeasons    = {Season::Spring};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("52803C");
        d.produceColor  = palette::hex("6B3A66");
        d.plantsPerTile = 8;
        d.matureHeight  = 1.3f;
        d.requiredLevel = 6;
        d.blurb         = "Slow to establish, then pays out every autumn. Likes a slope.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Apples;
        d.displayName   = "Orchard";
        d.form          = CropForm::Orchard;
        d.growthDays    = 150.0f;
        d.yieldPerTile  = 14.0f;
        d.seedCost      = 30;
        d.unitPrice     = 2.2f;
        d.waterDemand   = 1.1f;
        d.minFertility  = 0.42f;
        d.sowSeasons    = {Season::Spring, Season::Autumn};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("457A33");
        d.produceColor  = palette::hex("C43A33");
        d.plantsPerTile = 2;
        d.matureHeight  = 2.8f;
        d.requiredLevel = 5;
        d.blurb         = "Takes years to come good and then feeds the city for decades.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Pasture;
        d.displayName   = "Pasture";
        d.form          = CropForm::Grass;
        d.growthDays    = 30.0f;
        d.yieldPerTile  = 6.0f;
        d.seedCost      = 3;
        d.unitPrice     = 1.4f;
        d.waterDemand   = 0.6f;
        d.minFertility  = 0.15f;
        d.sowSeasons    = {Season::Spring, Season::Summer, Season::Autumn};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("6E9B45");
        d.produceColor  = palette::hex("B6C27A");
        d.plantsPerTile = 30;
        d.matureHeight  = 0.22f;
        d.blurb         = "Grazing for livestock. Cheap, and it keeps the soil alive.";
        add(std::move(d));
    }
    {
        CropDef d;
        d.type          = CropType::Fallow;
        d.displayName   = "Leave fallow";
        d.form          = CropForm::Grass;
        d.growthDays    = 40.0f;
        d.yieldPerTile  = 0.0f;
        d.seedCost      = 0;
        d.unitPrice     = 0.0f;
        d.waterDemand   = 0.0f;
        d.minFertility  = 0.0f;
        d.sowSeasons    = {Season::Spring, Season::Summer, Season::Autumn, Season::Winter};
        d.frostTender   = false;
        d.perennial     = true;
        d.plantColor    = palette::hex("8C8C5A");
        d.produceColor  = palette::hex("8C8C5A");
        d.plantsPerTile = 6;
        d.matureHeight  = 0.18f;
        d.blurb         = "Rest the field. Fertility recovers faster than under any crop.";
        add(std::move(d));
    }

    g_byType.clear();
    for (const CropDef& d : g_all) g_byType.emplace(uint8_t(d.type), &d);
}

void ensureBuilt() {
    static std::once_flag once;
    std::call_once(once, buildAll);
}

} // namespace

const std::vector<CropDef>& all() { ensureBuilt(); return g_all; }

const CropDef& get(CropType type) {
    ensureBuilt();
    const auto it = g_byType.find(uint8_t(type));
    if (it != g_byType.end()) return *it->second;
    // Wheat is the fallback: every map can grow it, so a bad id degrades to
    // something sensible rather than crashing a save.
    return *g_byType.at(uint8_t(CropType::Wheat));
}

bool canSow(CropType type, Season season) {
    const CropDef& def = get(type);
    return std::find(def.sowSeasons.begin(), def.sowSeasons.end(), season) !=
           def.sowSeasons.end();
}

std::vector<const CropDef*> sowableIn(Season season, int playerLevel) {
    ensureBuilt();
    std::vector<const CropDef*> result;
    for (const CropDef& d : g_all) {
        if (d.type == CropType::Fallow) continue;
        if (d.requiredLevel > playerLevel) continue;
        if (std::find(d.sowSeasons.begin(), d.sowSeasons.end(), season) == d.sowSeasons.end())
            continue;
        result.push_back(&d);
    }
    return result;
}

Season seasonFor(float season01) {
    const float t = season01 - std::floor(season01);
    if (t < 0.25f) return Season::Spring;
    if (t < 0.50f) return Season::Summer;
    if (t < 0.75f) return Season::Autumn;
    return Season::Winter;
}

} // namespace cityscape::cropdb
