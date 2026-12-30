#include "sim/construction.h"
#include "sim/city_simulation.h"
#include "buildings/building_database.h"
#include "farming/crop_def.h"
#include "render/daylight.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// The heavy fields are rebuilt at most this often, in game days.
constexpr float kSlowTickDays = 0.25f;

} // namespace

void CitySimulation::initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed) {
    utilities_.initialise(grid, roads);
    fields_.initialise(grid);
    zones_.initialise(grid, seed);
    emergencies_.initialise(grid, seed ^ 0x5E05);
    farms_.initialise(grid, seed ^ 0x3A17);
    farms_.irrigationCheck = [this](Coord c) { return utilities_.hasIrrigation(c); };
    demand_.fill(0.5f);
    alerts_.clear();
    accumulatedDays_ = 0.0;
    sinceSlowTick_ = 0.0f;
    lastLoanDay_ = 0.0;
    lastTradingDay_ = 0;
    moneyCarry_ = foodStored_ = foodPerDay_ = 0.0f;
    walkInSales_ = 0;
    warnedPower_ = warnedWater_ = warnedFunds_ = false;
    opinion_ = CityOpinion{};
}

float CitySimulation::demandFor(ZoneType zone) const {
    return demand_[size_t(zone)];
}

void CitySimulation::update(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                            CityState& city, float realSeconds, float speed) {
    if (cropsStale_) cropsStale_ = farms_.refresh(grid, realSeconds > 1.0f ? -1 : 1);     // a field at a time while playing
    if (speed <= 0.0f) return;

    const float days = realSeconds / kSecondsPerDay * speed;
    city.elapsedDays += double(days);
    if (city.skies.stopped) city.clockOffset -= double(days);           // work goes on, but the sun stays where it is
    accumulatedDays_ += double(days);
    sinceSlowTick_   += days;

    const double clock = city.elapsedDays + city.clockOffset;
    city.hour  = float(std::fmod(clock, 24.0));
    const int months = int(clock / 24.0);
    city.month = (months + 2) % 12 + 1;
    city.year  = (months + 2) / 12 + 1;
    city.season01 = float(std::fmod(clock / 288.0, 1.0));

    roads.decayTraffic(realSeconds);
    if (construction::advance(buildings, days, city.hour) > 0) buildings.refresh(grid);

    emergencies_.announce = [this, &city](const std::string& title, const std::string& detail, const Vec3& at, int severity) {
        post(city, title, detail, severity);
        alerts_.back().hasPlace = true;
        alerts_.back().place = at;
    };
    // Before there were engines to send, people saw to it themselves.
    if (city.ages.age >= int(Age::Machine)) emergencies_.update(grid, roads, buildings, fields_, city, days);

    city.disasters.update(clock, realSeconds * std::min(speed, 3.0f), city.population, grid, roads, buildings, emergencies_);
    if (!city.disasters.title.empty()) { post(city, city.disasters.title, city.disasters.detail, city.disasters.severity); alerts_.back().hasPlace = true; alerts_.back().place = city.disasters.kind == Calamity::Tornado && city.disasters.warned() ? city.disasters.from + city.disasters.heading * 14.0f : city.disasters.at; }
    city.space.update(clock, realSeconds * std::min(speed, 3.0f), buildings);
    if (city.space.news != SpaceProgram::News::None && city.space.centre >= 0) {
        const char* title = ""; std::string detail;
        switch (city.space.news) {
            case SpaceProgram::News::Countdown: title = "Rocket launch in 18 seconds"; detail = "Press Go to watch it"; break;
            case SpaceProgram::News::LiftOff:   title = "Lift-off!"; detail = "Launch number " + std::to_string(city.space.launches); break;
            case SpaceProgram::News::Deployed:  title = "Satellite in orbit"; detail = std::to_string(city.space.satellites) + " up there now, and the booster is on its way back"; break;
            default:                            title = "The booster has landed"; detail = "It will fly again in a few days"; break;
        }
        post(city, title, detail, 0);
        alerts_.back().hasPlace = true;
        alerts_.back().place = buildings.buildings()[size_t(city.space.centre)].worldCentre;
    }
    city.matches.update(clock, city.population, buildings);
    if (city.matches.finished >= 0) {
        const Matches::Game& g = city.matches.games[size_t(city.matches.finished)];
        if (g.seats >= 100) { post(city, Matches::homeName(g.sport, city.name) + " " + std::to_string(g.score[0]) + ", " + Matches::awayName(g) + " " + std::to_string(g.score[1]), std::to_string(g.crowd) + " people watched the " + (g.sport == Sport::Football ? "football" : g.sport == Sport::American ? "American football" : g.sport == Sport::Baseball ? "baseball" : "ice hockey"), 0); alerts_.back().hasPlace = true; alerts_.back().place = buildings.buildings()[size_t(g.venue)].worldCentre; }
    }
    {
        Families::Conditions c; c.population = city.population; c.age = city.ages.age; c.tax = city.budget.taxResidential; c.winter = 0.5f - 0.5f * std::sin(city.season01 * kTwoPi); c.hospital = false;
        for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.def->service == ServiceKind::Health && b.isComplete()) c.hospital = true;
        city.families.update(clock, days, c, buildings);
    }
    if (!city.families.news.empty()) { post(city, city.families.news, city.families.detail, 0); alerts_.back().hasPlace = true; alerts_.back().place = city.families.place; }
    city.travel.update(city.population, city.happiness, city.hour, days, buildings);
    city.music.update(city.population, city.happiness, clock, buildings);
    if (city.music.finished) {
        const Band& b = city.music.bands[size_t(city.music.lastBand)];
        post(city, b.name() + " played tonight", std::to_string(city.music.lastAudience) + " people came. The city made $" + std::to_string(city.music.lastTakings), 0);
    }

    if (sinceSlowTick_ >= kSlowTickDays) {
        tickDay(grid, roads, buildings, city, sinceSlowTick_);
        sinceSlowTick_ = 0.0f;
    }
}

void CitySimulation::tickDay(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings,
                             CityState& city, float days) {
    roadTiles_ = roads.tileCount();
    zones_.recountZones(grid);
    city.forces.update(city.population, days, buildings);
    // Farmers are out planting first thing in the morning.
    if (int(city.elapsedDays) != lastSowDay_ && city.hour >= 6.0f && city.hour < 9.0f) {
        lastSowDay_ = int(city.elapsedDays);
        sowFarmland(grid, city, city.level);
    }
    // Kettles and lights: use peaks in the evening and drops off overnight.
    const Daylight sky = Daylight::at(city.hour, city.season01);
    city.sunlight = sky.day * weatherLight_;
    const float evening = Daylight::ease(16.0f, 19.0f, city.hour) * (1.0f - Daylight::ease(21.5f, 24.0f, city.hour));
    const float asleep  = 1.0f - Daylight::ease(5.0f, 8.0f, city.hour);
    utilities_.setConditions(city.sunlight, 0.9f + 0.2f * evening - 0.25f * asleep,
                             city.ages.age >= int(Age::Machine) ? float(roadTiles_) * 0.03f * (1.0f - sky.day) : 0.0f);
    city.solarNow = utilities_.solarNow();
    utilities_.savesEnergy = [&city](Coord c) { return city.districts.has(c, Policy::SaveEnergy); };
    utilities_.recalculate(grid, roads, buildings);
    utilities_.savesEnergy = nullptr;
    const Budget& plan = city.budget;
    fields_.funding = [&plan](ServiceKind k) {
        Department d = Department::Leisure;
        if (k == ServiceKind::Police || k == ServiceKind::Fire) d = Department::Safety;
        else if (k == ServiceKind::Health)    d = Department::Health;
        else if (k == ServiceKind::Education) d = Department::Education;
        else if (k == ServiceKind::Transit)   d = Department::Roads;
        const float buses = k == ServiceKind::Education ? 1.0f + float(plan.schoolBuses) * 0.035f
                          : k == ServiceKind::Transit  ? 1.0f + float(plan.cityBuses) * 0.04f : 1.0f;
        return float(plan.funding[int(d)]) / 100.0f * buses;
    };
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
    cropsStale_ = true;         // drawn afresh next frame, so that one frame does not do everything

    updatePopulation(buildings, city, days);
    city.districts.tally(roads, buildings);
    city.lines.tally(buildings, city.hour);
    city.fair.tally(city.population, city.happiness, city.hour, days, buildings);
    updateShopping(buildings, city, days);
    updateEconomy(buildings, city, days);
    updateDemand(city);
    updateHappiness(buildings, city);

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
    zones_.serviceCheck = [this, &city](Coord c, ZoneType zone) {
        // Low density will grow on a bare road; anything denser wants mains.
        const bool dense = zone == ZoneType::ResidentialHigh ||
                           zone == ZoneType::CommercialHigh ||
                           zone == ZoneType::Office;
        if (dense && city.districts.has(c, Policy::LowRise)) return false;
        if (city.ages.age >= int(Age::Machine) && !utilities_.isPowered(c)) return false;
        if (dense && !utilities_.isWatered(c)) return false;
        return true;
    };

    zones_.age = buildings.age = city.ages.age;
    city.ages.update(days, city.population, buildings);
    static_assert(kSlowTickDays > 0.0f);
    if (city.ages.ready(city.population) && !toldReady_) { toldReady_ = true; post(city, "Ready for the " + std::string(Ages::name(city.ages.age + 1)), "Press G to take the city there", 1); }
    if (!city.ages.ready(city.population)) toldReady_ = false;
    {   // An old house is only pulled down where the new one would have power and water.
        const auto grow = zones_.serviceCheck; if (city.ages.age >= int(Age::Machine)) zones_.serviceCheck = [this](Coord c, ZoneType) { return utilities_.isPowered(c) && utilities_.isWatered(c); };
        zones_.renew(grid, buildings, city.level, 2); zones_.serviceCheck = grow;
    }
    // Only so many firms to go round.
    int going = 0; for (const BuildingInstance& b : buildings.buildings()) going += b.def && !b.isComplete();
    zones_.tickGrowth(grid, buildings, city.level, std::clamp(6 + city.population / 90 - going, 0, 4));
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

int CitySimulation::sowFarmland(WorldGrid& grid, const CityState& city, int level) {
    const Season season = cropdb::seasonFor(city.season01);
    const auto sowable = cropdb::sowableIn(season, level);
    if (sowable.empty()) return 0;
    int sown = 0;
    std::string why;
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            if (grid.at(x, z).zone != ZoneType::Farmland || farms_.isSown({x, z})) continue;
            // One crop per block, so a field reads as a field and not a
            // patchwork of single tiles.
            const CropType crop = sowable[size_t(((x / 5) * 7 + (z / 5) * 13) % int(sowable.size()))]->type;
            if (farms_.trySow(grid, {x, z}, crop, season, level, why)) ++sown;
        }
    return sown;
}

void CitySimulation::updatePopulation(BuildingRegistry& buildings, CityState& city, float days) {
    int population = 0, capacity = 0, jobs = 0, staffed = 0;

    // People move in where the building is actually habitable, and drift away
    // where it is not. The rate is gentle so a district fills over days.
    const float rate = 1.0f - std::exp(-days * 0.6f);
    // Move at least one whole person towards the target. Rounding the eased
    // value froze a four-person cottage at one, so homes never filled.
    auto approach = [rate](int now, float target) {
        const int goal = int(target + 0.5f);
        if (now == goal) return now;
        const int step = int(float(goal - now) * rate);
        return now + (step != 0 ? step : (goal > now ? 1 : -1));
    };

    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def) continue;
        if (!b.isComplete()) {                 // the builders
            const int hands = construction::crew(b); jobs += hands; b.staffedJobs = approach(b.staffedJobs, float(hands)); continue;
        }

        if (b.def->residents > 0) {
            float habitability = 1.0f;
            if (!b.hasRoadAccess) habitability *= 0.1f;
            // A power cut is put up with for an evening; a home with no supply is not.
            b.darkFor = b.def->powerDemand > 0.01f && !b.hasPower ? b.darkFor + days : 0.0f;
            if (b.darkFor > 10.0f) habitability *= 0.35f;
            if (b.def->waterDemand > 0.01f && !b.hasWater) habitability *= 0.35f;
            habitability *= clampf(b.condition, 0.1f, 1.0f);

            const float target = float(b.def->residents) * habitability;
            b.occupants = approach(b.occupants, target);
            population += b.occupants;
            capacity   += b.def->residents;
        }

        // Bases take recruits, not job seekers.
        if (b.def->jobs > 0 && Forces::of(b) == Service::Count) {
            jobs += b.def->jobs;
            // A workplace only staffs up if people can reach it.
            const float reachable = b.hasRoadAccess ? 1.0f : 0.15f;
            const float target = float(b.def->jobs) * reachable;
            b.staffedJobs = approach(b.staffedJobs, target);
        }
    }

    // Jobs cannot be filled by more workers than the city has.
    const int workforce = int(float(population) * 0.62f);
    // Everyone runs equally short-handed. Filling them in list order gave the
    // first few buildings everybody and left every shop without a till.
    // Police, fire, health and schools hire first: a city runs those before
    // anyone opens a second department store.
    auto essential = [](const BuildingInstance& b) {
        if (!b.isComplete()) return false;
        const ServiceKind k = b.def->service;
        return k == ServiceKind::Police || k == ServiceKind::Fire || k == ServiceKind::Health || k == ServiceKind::Education;
    };
    const auto employs = [](const BuildingInstance& b) { return b.def && (!b.isComplete() || (b.def->jobs > 0 && Forces::of(b) == Service::Count)); };
    int left = std::max(0, workforce - city.forces.total());
    for (int pass = 0; pass < 2; ++pass) {
        int wantedStaff = 0;
        for (const BuildingInstance& b : buildings.buildings())
            if (employs(b) && essential(b) == (pass == 0)) wantedStaff += b.staffedJobs;
        // Services come first, but never take more than half the town: somebody
        // has to mind the shops.
        const int offered = pass == 0 ? std::min(left, workforce / 2) : left;
        const float share = wantedStaff > offered ? float(offered) / float(wantedStaff) : 1.0f;
        float owed = 0.0f;
        int taken = 0;
        for (BuildingInstance& b : buildings.mutableBuildings()) {
            if (!employs(b) || essential(b) != (pass == 0)) continue;
            owed += float(b.staffedJobs) * share;
            const int take = std::min(b.staffedJobs, int(owed + 0.001f));
            owed -= float(take);
            b.staffedJobs = take;
            taken += take;
        }
        staffed += taken;
        left = std::max(0, left - taken);
    }

    city.population = population;
    city.jobs       = jobs;
    city.employed   = staffed + city.forces.total();
    city.homeless   = std::max(0, workforce - capacity);
}

void CitySimulation::recordPurchase(BuildingInstance& shop, int people, int spent) {
    shop.visitsToday  += people;
    shop.takingsToday += spent;
    walkInSales_      += spent;
}

// Households spend in proportion to how many they are and how things are
// going; shops sell what their staff can handle. The people seen walking in
// are part of that total, and the rest of the city makes up the difference.
void CitySimulation::updateShopping(BuildingRegistry& buildings, CityState& city, float days) {
    const int today = int(city.elapsedDays);
    if (today != lastTradingDay_) {
        lastTradingDay_ = today;
        for (BuildingInstance& b : buildings.mutableBuildings()) {
            if (!b.isShop()) continue;
            b.visitsYesterday  = b.visitsToday;   b.visitsToday  = 0;
            b.takingsYesterday = b.takingsToday;  b.takingsToday = 0;
        }
    }

    constexpr float kBasket = 6.0f, kSalesPerStaff = 45.0f;
    const float wanted = float(city.population) * 4.0f * (0.6f + 0.6f * city.happiness);
    float capacity = 0.0f;
    for (const BuildingInstance& b : buildings.buildings())
        if (b.isShop() && b.hasPower) capacity += float(b.staffedJobs) * kSalesPerStaff;

    const float sold = std::min(wanted, capacity);
    city.shoppingWanted = int(wanted);
    city.shoppingDone   = int(sold);

    const float rest = std::max(0.0f, sold * days - float(walkInSales_));
    walkInSales_ = 0;
    if (capacity <= 0.0f) return;
    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.isShop() || !b.hasPower) continue;
        const float share = rest * float(b.staffedJobs) * kSalesPerStaff / capacity;
        b.takingsToday += int(share + 0.5f);
        b.visitsToday  += int(share / kBasket + 0.5f);
    }
}

Department CitySimulation::departmentOf(const BuildingDef& def, bool& utility, bool& other) {
    utility = def.category == BuildCategory::Power || def.category == BuildCategory::WaterWorks;
    other = false;
    if (utility) return Department::Roads;
    switch (def.service) {
        case ServiceKind::Police:
        case ServiceKind::Fire:      return Department::Safety;
        case ServiceKind::Health:    return Department::Health;
        case ServiceKind::Education: return Department::Education;
        case ServiceKind::Leisure:
        case ServiceKind::Faith:     return Department::Leisure;
        case ServiceKind::Transit:   return Department::Roads;
        default: break;
    }
    if (def.category == BuildCategory::Transport) return Department::Roads;
    if (def.category == BuildCategory::Leisure)   return Department::Leisure;
    if (def.category == BuildCategory::Education) return Department::Education;
    other = true;
    return Department::Roads;
}

void CitySimulation::updateEconomy(const BuildingRegistry& buildings, CityState& city,
                                   float days) {
    Budget& book = city.budget;
    float cost[int(Department::Count)] = {};
    float utilities = 0.0f, otherCost = 0.0f;
    // Counted against the tax each district pays on top of the city's own.
    float commercialStaff = 0.0f, industrialStaff = 0.0f, homeTax = 0.0f, tradeTax = 0.0f, worksTax = 0.0f;

    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        bool utility = false, other = false;
        const Department d = departmentOf(*b.def, utility, other);
        // Homes, shops and works pay their own way; the city keeps up the rest.
        if (utility)                     utilities += float(b.def->upkeepPerDay);
        else if (b.def->isGrowable || other) otherCost += float(b.def->upkeepPerDay);
        else                             cost[int(d)] += float(b.def->upkeepPerDay);

        const bool industry = b.def->growsIn == ZoneType::Industrial ||
                              b.def->category == BuildCategory::Industry ||
                              b.def->category == BuildCategory::Farming;
        // Only businesses pay business tax: the city's own staff are a cost.
        const bool trade = b.def->growsIn == ZoneType::CommercialLow || b.def->growsIn == ZoneType::CommercialHigh || b.isShop() ||
                           (b.def->isGrowable && !industry && b.def->residents == 0);
        const float shift = float(city.districts.taxShift(b.origin)) / float(Budget::kNeutralTax);
        homeTax += float(b.occupants) * shift;
        if (industry) worksTax += float(b.staffedJobs) * (shift - (city.districts.has(b.origin, Policy::NoLorries) ? 0.08f : 0.0f));
        else if (trade) tradeTax += float(b.staffedJobs) * shift;
        if (industry)   industrialStaff += float(b.staffedJobs);
        else if (trade) commercialStaff += float(b.staffedJobs);
    }

    // Tuned against the soak test: a city with its services working and its
    // people employed should run a modest surplus at the usual tax rate.
    // Early ages have little to tax, and little to pay for.
    static constexpr float kWealth[kAges] = {0.40f, 0.62f, 0.90f, 1.0f, 1.0f};
    const float wealth = kWealth[std::clamp(city.ages.age, 0, kAges - 1)], prosperity = (0.7f + city.happiness * 0.7f) * wealth;
    auto rate = [](int tax) { return float(tax) / float(Budget::kNeutralTax); };
    book.inResidential = int((float(city.population) * rate(book.taxResidential) + homeTax) * prosperity);
    book.inCommercial  = int((commercialStaff * rate(book.taxCommercial) + tradeTax) * 1.2f * prosperity);
    book.inIndustrial  = int((industrialStaff * rate(book.taxIndustrial) + worksTax) * 1.8f * prosperity);
    book.inSales       = int(float(city.shoppingDone) * float(book.taxCommercial) / 100.0f * wealth);
    // Gate money and fares: the big venues, the railway and the airport earn
    // some of their keep, as far as they are staffed.
    int stations = 0; bool runway = false, control = false; float gate = 0.0f, flights = 0.0f;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        if (b.def->archetype == BuildingArchetype::Stadium && !MusicScene::seats(b) && !Funfair::holds(b) && !Matches::seats(b)) gate += float(b.staffedJobs) * 1.7f;
        stations += b.def->id == "train_station";
        runway |= b.def->isRunway();
        control |= b.def->id == "control_tower" && b.staffedJobs > 0;
        if (b.def->id == "airport_hotel") flights += float(b.staffedJobs) * 1.4f;
    }
    if (stations >= 2) gate += float(stations) * std::min(34.0f, 8.0f + float(city.population) * 0.03f);
    book.inSales += int(gate + (runway ? flights * (control ? 1.5f : 1.0f) : 0.0f));

    int upkeep = 0;
    for (int d = 0; d < int(Department::Count); ++d) {
        if (d == int(Department::Roads)) cost[d] += float(roadTiles_) * (city.ages.age == 0 ? 0.08f : city.ages.age == 1 ? 0.2f : 0.45f) + float(city.lines.buses() * Budget::kBusCost);   // upkeep of every tile
        if (d == int(Department::Roads))     cost[d] += float(book.cityBuses * Budget::kBusCost);
        if (d == int(Department::Education)) cost[d] += float(book.schoolBuses * Budget::kBusCost);
        book.out[d] = int(cost[d] * float(book.funding[d]) / 100.0f + 0.5f);
        upkeep += book.out[d];
    }
    book.outUtilities = int(utilities);
    // Bins, clerks, lamps and pensions: every person costs a little, and in a
    // bigger place a little more each.
    const float heads = float(city.population);
    book.outOther     = int(otherCost + heads * (0.12f + std::min(0.45f, heads / 9000.0f)));
    book.outLoans     = book.loanCount() * Budget::kLoanPayment;
    book.outPolicies  = int(city.districts.cost() + 0.5f);
    upkeep += book.outUtilities + book.outOther + book.outLoans + book.outPolicies;

    book.inTickets = city.music.perHour;
    book.inBuses   = city.lines.fares();
    book.inMatches = city.matches.perHour;
    book.inRides   = city.fair.perHour;
    book.inTravel  = city.travel.perHour;
    book.inSpace   = city.space.perHour();
    book.inDefence = int(float(city.forces.total()) * 2.2f);        // the government pays its way
    city.incomePerDay = book.inResidential + book.inCommercial + book.inIndustrial + book.inSales + book.inTickets + book.inTravel + book.inDefence + book.inSpace + book.inBuses + book.inRides + book.inMatches;
    city.upkeepPerDay = upkeep;

    // Loans run down by whole days.
    while (city.elapsedDays - lastLoanDay_ >= 1.0) {
        lastLoanDay_ += 1.0;
        for (int& d : book.loanDaysLeft) if (d > 0) --d;
    }

    // Carried as a running fraction so a quarter-day tick does not round the
    // whole balance away to nothing.
    const float change = float(city.balancePerDay()) * days + moneyCarry_;
    const int whole = int(change);
    moneyCarry_ = change - float(whole);
    city.funds += whole;
}

void CitySimulation::updateDemand(CityState& city) {
    // Residential demand rises when there are jobs going spare, commercial
    // when there are people to sell to, industry behind both.
    const float people = float(std::max(1, city.population));
    const float jobs   = float(std::max(1, city.jobs));

    const float jobsPerPerson = jobs / people;
    float residential = saturate(0.25f + (jobsPerPerson - 0.55f) * 1.2f +
                                       float(city.homeless) / people * 0.5f);

    float commercial = saturate(0.2f + (people / std::max(1.0f, jobs) - 0.9f) * 0.8f +
                                      city.happiness * 0.25f);

    float industrial = saturate(0.18f + (people / 900.0f) * 0.5f +
                                      (1.0f - city.unemployment()) * 0.2f);

    float office = saturate((float(city.level) - 4.0f) * 0.14f + commercial * 0.4f);

    // Tax is felt against the usual rate, and shoppers who cannot find
    // anywhere to spend are the best reason to open a shop.
    const Budget& book = city.budget;
    auto taxed = [](float demand, int tax) {
        return saturate(demand - float(tax - Budget::kNeutralTax) * 0.055f);
    };
    const float unmet = city.shoppingWanted > 0
        ? 1.0f - float(city.shoppingDone) / float(city.shoppingWanted) : 0.0f;
    residential = taxed(residential, book.taxResidential);
    commercial  = taxed(saturate(commercial + unmet * 0.5f), book.taxCommercial);
    industrial  = taxed(industrial, book.taxIndustrial);
    office      = taxed(office, book.taxCommercial);
    city.demandR = residential; city.demandC = commercial; city.demandI = industrial;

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

void CitySimulation::updateHappiness(const BuildingRegistry& buildings, CityState& city) {
    opinion_ = opinions::ofCity(buildings, fields_, utilities_, city);
    if (city.population <= 0) return;
    const float score = opinion_.overall - (city.funds < 0 ? 0.08f : 0.0f)
        // People who can't pay their way, children with no school, and nowhere to lay the dead.
        - 0.10f * float(city.families.tally.behind) / float(std::max(1, city.families.tally.homes)) - 0.04f * float(city.families.tally.unplaced) / float(std::max(1, city.families.tally.pupils)) - std::min(0.05f, 0.004f * float(city.families.waiting()));
    // Eased rather than snapped, so one bad hour does not swing the whole mood.
    city.happiness = lerpf(city.happiness, saturate(score), 0.12f);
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
    if (alerts_.size() > 40) alerts_.erase(alerts_.begin());
}

} // namespace cityscape
