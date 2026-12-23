// ---------------------------------------------------------------------------
//  The simulation tick.
//
//  Owns the utility networks, the coverage fields and the zone system, and
//  runs them on a slow clock: none of this changes meaningfully between one
//  frame and the next, and running it per-frame would spend the whole budget
//  on numbers nobody can see move.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "buildings/zone_system.h"
#include "sim/city_state.h"
#include "sim/coverage_fields.h"
#include "sim/emergencies.h"
#include "sim/opinions.h"
#include "sim/utility_networks.h"
#include "farming/farming_system.h"
#include "world/grid.h"

#include <array>
#include <string>
#include <vector>

namespace cityscape {
struct SaveAccess;

struct CityAlert {
    std::string title;
    std::string detail;
    int   severity = 0;      // 0 info, 1 good, 2 warning, 3 critical
    double atDay = 0.0;
    bool   hasPlace = false;     // somewhere to go and look
    Vec3   place{};
};

class CitySimulation {
    friend struct SaveAccess;
public:
    // Real seconds in one unit of simulated time, an hour on the city's clock,
    // at normal speed: three minutes from one midnight to the next.
    static constexpr float kSecondsPerDay = 7.5f;

    void initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed);

    // `speed` scales game days per real second. Call every frame; the heavy
    // work only runs when enough game time has passed.
    void update(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                CityState& city, float realSeconds, float speed);

    float demandFor(ZoneType zone) const;

    const CoverageFields&  fields()    const { return fields_; }
    const UtilityNetworks& utilities() const { return utilities_; }
    const Emergencies&     emergencies() const { return emergencies_; }
    Emergencies&           emergencies()       { return emergencies_; }
    // Plants whatever farmland is standing empty with something in season.
    int sowFarmland(WorldGrid& grid, const CityState& city, int level);
    int zoneTiles(ZoneType z) const { return zones_.tilesZoned(z); }
    int roadTiles() const { return roadTiles_; }
    const CityOpinion&     opinion()     const { return opinion_; }
    Opinion opinionOf(const BuildingInstance& home, const CityState& city) const {
        return opinions::of(home, fields_, utilities_, city);
    }
    ZoneSystem&            zones()           { return zones_; }
    FarmingSystem&         farms()           { return farms_; }
    const FarmingSystem&   farms()     const { return farms_; }

    // Weather drives crop growth; the weather system sets these.
    void setRainfall(float rain01) { rainfall_ = saturate(rain01); }
    void setFrost(bool frost)      { frost_ = frost; }
    void setWeatherLight(float l)  { weatherLight_ = saturate(l); }

    // A person on the pavement has been into a shop. They stand for a few
    // dozen shoppers, since only some of the city is drawn.
    void recordPurchase(BuildingInstance& shop, int people, int spent);
    static Department departmentOf(const BuildingDef& def, bool& utility, bool& other);

    float foodStored()    const { return foodStored_; }
    float foodPerDay()    const { return foodPerDay_; }

    void announce(const CityState& city, const std::string& title, const std::string& detail, int severity, const Vec3& at) { post(city, title, detail, severity); alerts_.back().hasPlace = true; alerts_.back().place = at; }
    const std::vector<CityAlert>& alerts() const { return alerts_; }
    void clearAlerts() { alerts_.clear(); }

private:
    void tickDay(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                 CityState& city, float days);
    void updatePopulation(BuildingRegistry& buildings, CityState& city, float days);
    void updateEconomy(const BuildingRegistry& buildings, CityState& city, float days);
    void updateShopping(BuildingRegistry& buildings, CityState& city, float days);
    void updateDemand(CityState& city);
    void updateHappiness(const BuildingRegistry& buildings, CityState& city);
    void post(const CityState& city, const std::string& title,
              const std::string& detail, int severity);

    UtilityNetworks utilities_;
    FarmingSystem   farms_;
    CoverageFields  fields_;
    ZoneSystem      zones_;
    Emergencies     emergencies_;
    CityOpinion     opinion_;
    int32_t         seed_ = 0;

    std::array<float, size_t(ZoneType::Count)> demand_{};
    std::vector<CityAlert> alerts_;

    double accumulatedDays_ = 0.0;
    float  sinceSlowTick_   = 0.0f;
    bool cropsStale_ = false;
    bool   toldReady_ = false;
    bool   warnedPower_ = false, warnedWater_ = false, warnedFunds_ = false;
    float  rainfall_ = 0.45f;
    bool   frost_ = false;
    float  weatherLight_ = 1.0f;
    float  foodStored_ = 0.0f;
    float  foodPerDay_ = 0.0f;
    int    lastTradingDay_ = 0;
    int    roadTiles_ = 0;
    int    lastSowDay_ = -1;
    int    walkInSales_ = 0;      // rung up by visible shoppers since the last tick
    float  moneyCarry_ = 0.0f;
    double lastLoanDay_ = 0.0;
};

} // namespace cityscape
