#include "sim/city_simulation.h"
#include "buildings/building_database.h"
#include "farming/crop_def.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// One game day is this many real seconds at speed 1, which is brisk enough to
// watch a district fill in without the clock running away.
constexpr float kSecondsPerDay = 4.0f;
// The heavy fields are rebuilt at most this often, in game days.
constexpr float kSlowTickDays = 0.25f;

} // namespace

void CitySimulation::initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed) {
    utilities_.initialise(grid, roads);
    fields_.initialise(grid);
    zones_.initialise(grid, seed);
    farms_.initialise(grid, seed ^ 0x3A17);
    farms_.irrigationCheck = [this](Coord c) { return utilities_.hasIrrigation(c); };
    demand_.fill(0.5f);
    alerts_.clear();
    accumulatedDays_ = 0.0;
    sinceSlowTick_ = 0.0f;
}

float CitySimulation::demandFor(ZoneType zone) const {
    return demand_[size_t(zone)];
}

void CitySimulation::update(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                            CityState& city, float realSeconds, float speed) {
    if (speed <= 0.0f) return;

    const float days = realSeconds / kSecondsPerDay * speed;
    city.elapsedDays += double(days);
    accumulatedDays_ += double(days);
    sinceSlowTick_   += days;

    // Calendar. A tidy thirty-day month beats a realistic one here: it keeps
    // monthly figures comparable and nobody is checking the dates.
    const int totalDays = int(city.elapsedDays);
    city.day   = totalDays % 30 + 1;
    city.month = (totalDays / 30) % 12 + 1;
    city.year  = totalDays / 360 + 1;
    city.season01 = float((city.elapsedDays / 360.0) - std::floor(city.elapsedDays / 360.0));

    roads.decayTraffic(realSeconds);

    if (sinceSlowTick_ >= kSlowTickDays) {
        tickDay(grid, roads, buildings, city, sinceSlowTick_);
        sinceSlowTick_ = 0.0f;
    }
}

void CitySimulation::tickDay(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                             CityState& city, float days) {
    utilities_.recalculate(grid, roads, buildings);
    fields_.recalculate(grid, roads, buildings, days);

    // Farming runs before the economy so the harvest lands in the same tick
    // it was earned.
    const Season season = cropdb::seasonFor(city.season01);
    const HarvestReport harvest = farms_.tickDay(grid, days, season, rainfall_, frost_);
    if (harvest.tiles > 0) {
        foodStored_ += harvest.food;
        city.funds  += int64_t(harvest.value);
        if (harvest.tiles >= 8)
            post(city, "HARVEST IN",
                 std::to_string(harvest.tiles) + " tiles of " +
                 cropdb::get(harvest.crop).displayName, 1);
    }
    foodPerDay_ = farms_.projectedDailyFood(grid);
    // The city eats. A shortfall is felt in happiness rather than starvation,
    // which would be punishing in a builder.
    foodStored_ = std::max(0.0f, foodStored_ - float(city.population) * 0.02f * days);
    farms_.refresh(grid);

    updatePopulation(buildings, city, days);
    updateEconomy(buildings, city, days);
    updateDemand(city);
    updateHappiness(grid, city);

    city.powerSupplied  = utilities_.powerSupply();
    city.powerDemanded  = utilities_.powerDemand();
    city.waterSupplied  = utilities_.waterSupply();
    city.waterDemanded  = utilities_.waterDemand();
    city.sewageCapacity = utilities_.sewageCapacity();
    city.sewageProduced = utilities_.sewageOutput();
    city.powerServed    = utilities_.powerServed();
    city.waterServed    = utilities_.waterServed();
    city.sewageServed   = utilities_.sewageServed();

    // Growth is gated on the player's level, on demand, and on the tile
    // actually having the services the zone needs.
    zones_.demandProvider = [this](ZoneType z) { return demandFor(z); };
    zones_.landValueProvider = [this](Coord c) { return fields_.landValue(c); };
    zones_.serviceCheck = [this](Coord c, ZoneType zone) {
        // Low density will grow on a bare road; anything denser wants mains.
        const bool dense = zone == ZoneType::ResidentialHigh ||
                           zone == ZoneType::CommercialHigh ||
                           zone == ZoneType::Office;
        if (!utilities_.isPowered(c)) return false;
        if (dense && !utilities_.isWatered(c)) return false;
        return true;
    };

    zones_.tickGrowth(grid, buildings, city.level, 4);
    zones_.tickDecay(grid, buildings, days);
    buildings.refresh(grid);

    // Level up on experience, and tell the player what it opened.
    while (city.xp >= city.xpForNextLevel) {
        city.xp -= city.xpForNextLevel;
        ++city.level;
        city.xpForNextLevel = int(float(city.xpForNextLevel) * 1.45f);
        const auto unlocked = buildingdb::unlockedAtLevel(city.level);
        post(city, "LEVEL " + std::to_string(city.level),
             unlocked.empty() ? "Your city is growing."
                              : std::to_string(unlocked.size()) + " new things to build",
             1);
    }

    // Warnings fire once on the way down and reset on the way back up, so a
    // city teetering on the edge does not spam the feed.
    const bool powerShort = std::min(utilities_.powerBalance(), utilities_.powerServed()) < 0.92f;
    if (powerShort && !warnedPower_) {
        post(city, "POWER SHORTAGE", "Some districts are going dark", 3);
        warnedPower_ = true;
    } else if (!powerShort) warnedPower_ = false;

    const bool waterShort = std::min(utilities_.waterBalance(), utilities_.waterServed()) < 0.92f;
    if (waterShort && !warnedWater_) {
        post(city, "WATER SHORTAGE", "Build another pump or tower", 2);
        warnedWater_ = true;
    } else if (!waterShort) warnedWater_ = false;

    const bool broke = city.funds < 0;
    if (broke && !warnedFunds_) {
        post(city, "IN THE RED", "Spending is outrunning income", 3);
        warnedFunds_ = true;
    } else if (!broke) warnedFunds_ = false;
}

void CitySimulation::updatePopulation(BuildingRegistry& buildings, CityState& city, float days) {
    int population = 0, capacity = 0, jobs = 0, staffed = 0;

    // People move in where the building is actually habitable, and drift away
    // where it is not. The rate is gentle so a district fills over days.
    const float rate = 1.0f - std::exp(-days * 0.6f);

    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def || !b.isComplete()) continue;

        if (b.def->residents > 0) {
            float habitability = 1.0f;
            if (!b.hasRoadAccess) habitability *= 0.1f;
            if (b.def->powerDemand > 0.01f && !b.hasPower) habitability *= 0.35f;
            if (b.def->waterDemand > 0.01f && !b.hasWater) habitability *= 0.35f;
            habitability *= clampf(b.condition, 0.1f, 1.0f);

            const float target = float(b.def->residents) * habitability;
            b.occupants = int(lerpf(float(b.occupants), target, rate) + 0.5f);
            population += b.occupants;
            capacity   += b.def->residents;
        }

        if (b.def->jobs > 0) {
            jobs += b.def->jobs;
            // A workplace only staffs up if people can reach it.
            const float reachable = b.hasRoadAccess ? 1.0f : 0.15f;
            const float target = float(b.def->jobs) * reachable;
            b.staffedJobs = int(lerpf(float(b.staffedJobs), target, rate) + 0.5f);
        }
    }

    // Jobs cannot be filled by more workers than the city has.
    const int workforce = int(float(population) * 0.62f);
    int remaining = workforce;
    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def || b.def->jobs <= 0) continue;
        const int take = std::min(b.staffedJobs, std::max(0, remaining));
        b.staffedJobs = take;
        remaining -= take;
        staffed += take;
    }

    city.population = population;
    city.jobs       = jobs;
    city.employed   = staffed;
    city.homeless   = std::max(0, workforce - capacity);
}

void CitySimulation::updateEconomy(const BuildingRegistry& buildings, CityState& city,
                                   float days) {
    int upkeep = 0;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def) continue;
        upkeep += b.def->upkeepPerDay;
    }

    // Residents pay rates, employers pay business rates. Both scale with how
    // desirable the city is, so improving it pays for itself.
    // Tuned against the soak test: a city with its services working and its
    // people employed should run a modest surplus, and one that has
    // over-built infrastructure for its population should not.
    const float prosperity = 0.7f + city.happiness * 0.7f;
    const int residentTax = int(float(city.population) * 1.9f * prosperity);
    const int businessTax = int(float(city.employed) * 2.6f * prosperity);

    city.incomePerDay = residentTax + businessTax;
    city.upkeepPerDay = upkeep;

    // Carried as a running fraction so a quarter-day tick does not round the
    // whole balance away to nothing.
    static float carry = 0.0f;
    const float change = float(city.balancePerDay()) * days + carry;
    const int whole = int(change);
    carry = change - float(whole);
    city.funds += whole;
}

void CitySimulation::updateDemand(const CityState& city) {
    // Residential demand rises when there are jobs going spare, commercial
    // when there are people to sell to, industry behind both.
    const float people = float(std::max(1, city.population));
    const float jobs   = float(std::max(1, city.jobs));

    const float jobsPerPerson = jobs / people;
    const float residential = saturate(0.25f + (jobsPerPerson - 0.55f) * 1.2f +
                                       float(city.homeless) / people * 0.5f);

    const float commercial = saturate(0.2f + (people / std::max(1.0f, jobs) - 0.9f) * 0.8f +
                                      city.happiness * 0.25f);

    const float industrial = saturate(0.18f + (people / 900.0f) * 0.5f +
                                      (1.0f - city.unemployment()) * 0.2f);

    const float office = saturate((float(city.level) - 4.0f) * 0.14f + commercial * 0.4f);

    demand_[size_t(ZoneType::ResidentialLow)]    = residential;
    demand_[size_t(ZoneType::ResidentialMedium)] = residential * 0.85f;
    demand_[size_t(ZoneType::ResidentialHigh)]   = residential * 0.7f;
    demand_[size_t(ZoneType::CommercialLow)]     = commercial;
    demand_[size_t(ZoneType::CommercialHigh)]    = commercial * 0.75f;
    demand_[size_t(ZoneType::Office)]            = office;
    demand_[size_t(ZoneType::Industrial)]        = industrial;
    demand_[size_t(ZoneType::Farmland)]          = 0.0f;
    demand_[size_t(ZoneType::Park)]              = 0.0f;
}

void CitySimulation::updateHappiness(const WorldGrid& grid, CityState& city) {
    float score = 0.5f;

    score += city.powerServed  * 0.12f;
    score += city.waterServed  * 0.12f;
    score += city.sewageServed * 0.08f;
    score += fields_.averageLandValue(grid) * 0.22f;
    score -= fields_.averagePollution(grid) * 0.25f;
    score -= city.unemployment() * 0.3f;
    if (city.funds < 0) score -= 0.1f;

    // Eased rather than snapped, so one bad day does not swing the whole mood.
    city.happiness = lerpf(city.happiness, saturate(score), 0.25f);
}

void CitySimulation::post(const CityState& city, const std::string& title,
                          const std::string& detail, int severity) {
    CityAlert alert;
    alert.title    = title;
    alert.detail   = detail;
    alert.severity = severity;
    alert.atDay    = city.elapsedDays;
    alerts_.push_back(std::move(alert));
    // The feed only shows the most recent few, so there is no point keeping
    // an unbounded history in memory.
    if (alerts_.size() > 24) alerts_.erase(alerts_.begin());
}

} // namespace cityscape
