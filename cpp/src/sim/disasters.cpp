#include "sim/disasters.h"
#include "buildings/building_database.h"
#include "sim/emergencies.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>

namespace cityscape {

const char* Disasters::name(Calamity k) { static const char* n[] = {"Tornado", "Earthquake", "Storm flood", "Meteor", "Lightning storm", "Wildfire"}; return n[int(k)]; }
const char* Disasters::about(Calamity k) {
    static const char* n[] = {"Tears a path across the city.", "Shakes the whole city.", "Rivers and the sea spill over.", "One hit, one very big hole.", "Strikes and starts fires.", "Burns towards the town."};
    return n[int(k)];
}
float Disasters::lasts(Calamity k) { static const float s[] = {48.0f, 11.0f, 58.0f, 9.0f, 42.0f, 75.0f}; return s[int(k)]; }

float Disasters::shake() const {
    if (!raging()) return 0.0f;
    if (kind == Calamity::Earthquake) return std::sin(clampf(t / lasts(kind), 0.0f, 1.0f) * kPi) * 0.6f + (t < 7.0f ? 0.4f : 0.0f);
    if (kind == Calamity::Meteor && t > 3.0f) return std::exp(-(t - 3.0f) * 1.4f);
    return 0.0f;
}

bool Disasters::begin(Calamity k, const WorldGrid& grid, const BuildingRegistry& buildings, bool atOnce) {
    if (active()) return false;
    std::vector<const BuildingInstance*> town; Vec3 mid{};
    for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.def->isGrowable) { town.push_back(&b); mid += b.worldCentre; }
    if (town.empty()) return false;
    mid = mid / float(town.size());
    const Vec3 target = town[size_t(rng_.range(0, int(town.size())))]->worldCentre;
    kind = k; at = target; beat_ = 0; surge = 0; strength = rng_.range(0.75f, 1.15f); bolts.clear(); blazes.clear(); low.clear();
    damaged = destroyed = hurt = 0; lost.clear(); torn.clear();
    if (k == Calamity::Tornado) {
        // In from one side of town and out of the other.
        const float a = rng_.range(0.0f, kTwoPi); heading = {std::cos(a), 0, std::sin(a)};
        from = lerp(mid, target, 0.6f) - heading * 26.0f; at = from;
    } else if (k == Calamity::Meteor) { const float a = rng_.range(0.0f, kTwoPi); from = target + Vec3{std::cos(a) * 60.0f, 75.0f, std::sin(a) * 60.0f}; }
    else if (k == Calamity::Flood) {
        // Water finds the easiest way out of every river, lake and sea: for each
        // tile, the least rise that would let it in.
        const size_t n = grid.rawTiles().size(); constexpr float kMost = 3.0f;
        std::vector<float> need(n, 99.0f); floodLevel.assign(n, 0.0f);
        using Step = std::pair<float, int32_t>; std::priority_queue<Step, std::vector<Step>, std::greater<Step>> open;
        for (int z = 0; z < grid.depth(); ++z) for (int x = 0; x < grid.width(); ++x) if (grid.at(x, z).isWater()) { const size_t k = size_t(grid.index(x, z)); need[k] = 0; floodLevel[k] = grid.getWaterLevel(x, z); open.push({0.0f, int32_t(k)}); }
        while (!open.empty()) {
            const auto [cost, k] = open.top(); open.pop(); if (cost > need[size_t(k)]) continue;
            for (const Coord& s : gridmath::kNeighbours4) { const Coord c{k % grid.width() + s.x, k / grid.width() + s.z}; if (!grid.inBounds(c)) continue; const size_t m = size_t(grid.index(c.x, c.z)); const float over = grid.at(c).height - floodLevel[size_t(k)]; if (over < -0.7f) continue;      // off down the hill, and away
                const float to = std::max(cost + 0.035f, over); if (to < need[m] && to < kMost) { need[m] = to; floodLevel[m] = floodLevel[size_t(k)]; open.push({to, int32_t(m)}); } }
        }
        std::vector<float> feet; for (const BuildingInstance* b : town) feet.push_back(need[size_t(grid.index(b->origin.x, b->origin.z))]); std::sort(feet.begin(), feet.end());
        peak = clampf(feet[feet.size() / 9] + 0.3f, 0.9f, 2.6f);
        for (size_t k = 0; k < n; ++k) if (need[k] < peak && !grid.rawTiles()[k].isWater()) low.push_back({int32_t(k), floodLevel[k], need[k]});
        std::sort(low.begin(), low.end(), [](const Low& a, const Low& b) { return a.need < b.need; });
        if (low.size() < 12) return false;
    } else if (k == Calamity::Wildfire) {
        // Starts in the thickest trees within reach of town.
        Coord best = Coord::invalid(); float score = 0;
        for (int tries = 0; tries < 5000; ++tries) { const Coord c{int(target.x) + rng_.range(-48, 49), int(target.z) + rng_.range(-48, 49)}; if (!grid.inBounds(c)) continue; float trees = 0; for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) if (grid.inBounds(c.x + x, c.z + z)) trees += float(grid.at(c.x + x, c.z + z).treeDensity); if (trees > score && [&] { for (int z = -5; z <= 5; z += 1) for (int x = -5; x <= 5; x += 1) if (buildings.at({c.x + x, c.z + z})) return false; return true; }()) { score = trees; best = c; } }
        if (!best.valid() || score < 500.0f) return false;
        at = best.centre(grid.at(best).height); blazes.push_back({best, 0.0f}); const Vec3 to = target - at; heading = Vec3{to.x, 0, to.z}.normalised();
    }
    // A shelter comes with a siren, and people know what to do when it goes.
    shelters = 0; for (const BuildingInstance& b : buildings.buildings()) shelters += b.def && b.def->id == "storm_shelter" && b.isComplete();
    warning = shelters ? 20.0f : 9.0f; t = atOnce ? -0.05f : -warning; ++total;
    static const char* say[] = {"Tornado on its way", "Earthquake coming", "The water is rising", "Something is falling from the sky", "A big storm is close", "Fire in the woods"};
    title = say[int(k)]; detail = shelters ? "The sirens are going. People are taking shelter" : "People are running home. A storm shelter would give more warning"; severity = 3;
    return true;
}

void Disasters::hit(BuildingInstance& b, float harm, WorldGrid& grid, BuildingRegistry& buildings, Emergencies& calls, float fire) {
    if (!b.def || harm <= 0.0f || b.def->isRunway()) return;
    const std::string& id = b.def->id;
    if (id == "storm_shelter") return;
    if (b.condition > 0.72f && b.condition - harm <= 0.72f) ++damaged;
    b.condition -= harm;
    const int inside = b.occupants + b.staffedJobs;
    ache_ += float(inside) * std::min(0.6f, harm) * rng_.range(0.0f, 0.16f) * (shelters ? 0.3f : 1.0f); hurt += int(ache_); ache_ -= std::floor(ache_);
    if (b.condition > 0.0f) { if (!b.onFire && rng_.chance(fire)) calls.begin(Trouble::Fire, buildings, b.id); else if (harm > 0.25f && inside > 3 && rng_.chance(0.12f)) calls.begin(Trouble::Medical, buildings, b.id); return; }
    // Down it comes.
    ++destroyed;
    lost.push_back({id, b.origin, b.rotation, b.seed, b.def->cost});
    wrecks.push_back({b.worldCentre, float(std::max(b.sizeX(), b.sizeZ())), 0.0f});
    const ZoneType was = b.def->isGrowable ? b.def->growsIn : ZoneType::None; const Coord o = b.origin; const int sx = b.sizeX(), sz = b.sizeZ();
    b.onFire = false; buildings.demolish(grid, o);
    if (was != ZoneType::None) for (int z = o.z; z < o.z + sz; ++z) for (int x = o.x; x < o.x + sx; ++x) if (grid.inBounds(x, z)) grid.at(x, z).zone = was;
}

void Disasters::tear(Coord c, WorldGrid& grid, RoadNetwork& roads) {
    const RoadClass rc = roads.classAt(c);
    if (rc == RoadClass::None || rc == RoadClass::Bridge || roads.isShoulder(c) || roads.isWide(c)) return;
    torn.push_back({c, rc}); roads.remove(grid, c); landChanged = true;
}

void Disasters::blast(const Vec3& c, float radius, float harm, float fire, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, Emergencies& calls) {
    for (size_t i = 0; i < buildings.buildings().size(); ++i) {
        BuildingInstance& b = buildings.mutableBuildings()[i]; if (!b.def) continue;
        const float d = std::max(0.0f, std::hypot(b.worldCentre.x - c.x, b.worldCentre.z - c.z) - float(std::min(b.sizeX(), b.sizeZ())) * 0.4f);
        if (d < radius) hit(b, harm * (1.0f - d / radius) * rng_.range(0.6f, 1.25f), grid, buildings, calls, fire);
    }
    (void)roads;
}

void Disasters::update(double clock, float seconds, int population, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, Emergencies& calls) {
    title.clear(); struck = false;
    for (Wreck& w : wrecks) w.age += seconds;
    // Rubble goes when somebody builds on it, or after a few minutes.
    wrecks.erase(std::remove_if(wrecks.begin(), wrecks.end(), [&](const Wreck& w) { return w.age > 420.0f || buildings.at({int(w.at.x), int(w.at.z)}); }), wrecks.end());
    if (!active()) {
        if (often <= 0 || !allowed || population < 350) { next = -1.0; return; }
        if (next < 0.0) next = clock + (often == 2 ? rng_.range(70.0f, 170.0f) : rng_.range(260.0f, 560.0f));
        if (clock < next) return;
        next = -1.0;
        for (int tries = 0; tries < 24 && !active(); ++tries) if (const Calamity k = Calamity(rng_.range(0, kCalamities)); allows(k) && (k != Calamity::Tornado || allowed == 1u || rng_.chance(0.15f))) begin(k, grid, buildings);      // tornadoes are rare
        return;
    }
    const float was = t; t += seconds;
    if (t < 0.0f) return;
    const float end = lasts(kind); const auto passed = [&](float when) { return was < when && t >= when; };
    beat_ += seconds;
    switch (kind) {
        case Calamity::Tornado: {
            const float u = t; at = from + heading * (u * 1.12f) + Vec3{-heading.z, 0, heading.x} * (std::sin(u * 0.33f) * 3.2f + std::sin(u * 0.9f) * 0.8f);
            if (grid.inBounds(int(at.x), int(at.z))) at.y = std::max(grid.sampleHeight(at.x, at.z), 0.0f);
            if (beat_ > 0.25f) {
                beat_ = 0.0f; blast(at, 1.9f * strength, 0.42f, 0.02f, grid, roads, buildings, calls);
                for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) { const Coord c{int(at.x) + x, int(at.z) + z}; if (!grid.inBounds(c) || x * x + z * z > 3) continue; if (grid.at(c).treeDensity > 40 && rng_.chance(0.3f)) { grid.at(c).treeDensity = uint8_t(grid.at(c).treeDensity / 4); landChanged = true; } if (rng_.chance(0.012f)) tear(c, grid, roads); }
            }
            break;
        }
        case Calamity::Earthquake:
            if (beat_ > 0.5f && t < 9.0f) {
                beat_ = 0.0f;
                for (size_t i = 0; i < buildings.buildings().size(); ++i) { BuildingInstance& b = buildings.mutableBuildings()[i]; if (!b.def) continue; const float d = (b.worldCentre - at).length(), near = std::exp(-d / 13.0f) * strength; if (rng_.chance(0.35f)) hit(b, near * rng_.range(0.0f, 0.44f) * (b.def->floors > 5 ? 1.3f : 1.0f), grid, buildings, calls, near * 0.014f); }
                for (int k = 0; k < 5; ++k) { const Coord c{int(at.x + rng_.range(-13.0f, 13.0f)), int(at.z + rng_.range(-13.0f, 13.0f))}; if (grid.inBounds(c) && roads.hasRoad(c) && rng_.chance(0.35f)) tear(c, grid, roads); }
            }
            break;
        case Calamity::Flood: {
            // Up in a quarter of a minute, holds, and drains away.
            surge = peak * smoothstepf(0.0f, 18.0f, t) * (1.0f - smoothstepf(end - 20.0f, end - 1.0f, t));
            if (beat_ > 0.5f) { beat_ = 0.0f; for (size_t i = 0; i < buildings.buildings().size(); ++i) { BuildingInstance& b = buildings.mutableBuildings()[i]; if (!b.def || b.def->placeOnWater || b.def->requiresWaterAdjacency) continue; const size_t k = size_t(grid.index(b.origin.x, b.origin.z)); const float deep = k < floodLevel.size() && floodLevel[k] != 0.0f ? floodLevel[k] + surge - b.worldCentre.y : surge - b.worldCentre.y; if (deep > 0.05f && deep < 4.0f && std::any_of(low.begin(), low.end(), [&](const Low& l) { return l.tile == int32_t(k) && l.need < surge; })) hit(b, std::min(0.026f, 0.004f + deep * 0.011f), grid, buildings, calls, 0.0f); } }
            break;
        }
        case Calamity::Meteor:
            if (passed(3.0f)) {
                struck = true; blast(at, 5.2f * strength, 1.7f, 0.35f, grid, roads, buildings, calls);
                const Coord c{int(at.x), int(at.z)}; const int r = 3;
                for (int z = -r; z <= r; ++z) for (int x = -r; x <= r; ++x) { const Coord n{c.x + x, c.z + z}; if (!grid.inBounds(n) || x * x + z * z > 8) continue; if (const BuildingInstance* b = buildings.at(n)) { BuildingInstance& m = buildings.mutableBuildings()[size_t(b->id)]; hit(m, 9.0f, grid, buildings, calls, 0.0f); } if (roads.hasRoad(n)) tear(n, grid, roads); grid.at(n).treeDensity = 0; if (!grid.at(n).isWater()) { grid.at(n).terrain = TerrainType::Soil; grid.at(n).zone = ZoneType::None; } }
                wrecks.erase(std::remove_if(wrecks.begin(), wrecks.end(), [&](const Wreck& w) { return (w.at - at).length() < 2.7f; }), wrecks.end()); craters.push_back(at); if (craters.size() > 12) craters.erase(craters.begin());
                // A bowl with a raised rim.
                for (int z = c.z - r - 1; z <= c.z + r + 2; ++z) for (int x = c.x - r - 1; x <= c.x + r + 2; ++x) {
                    const float d = std::hypot(float(x) - at.x, float(z) - at.z); bool fixed = false;
                    for (int q = 0; q < 4; ++q) { const int tx = x - (q & 1), tz = z - (q >> 1); if (!grid.inBounds(tx, tz)) { fixed = true; continue; } const Tile& k = grid.at(tx, tz); fixed |= k.isWater() || k.hasRoad() || k.buildingId >= 0 || (k.flags & TF_Rail); }
                    if (fixed || d > 3.4f) continue;
                    const float dig = d < 2.3f ? -1.05f * (1.0f - (d / 2.3f) * (d / 2.3f)) : 0.22f * (1.0f - std::fabs(d - 2.7f) / 0.7f);
                    grid.setCorner(x, z, std::max(0.12f, grid.getCorner(x, z) + dig));
                }
                grid.rebuildTileHeights(); landChanged = true;
            }
            break;
        case Calamity::Lightning:
            for (Bolt& b : bolts) b.age += seconds;
            bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](const Bolt& b) { return b.age > 0.7f; }), bolts.end());
            if (beat_ > 2.6f && t < end - 3.0f) {
                beat_ = rng_.range(-1.6f, 1.6f);
                // The tallest of a handful draws it.
                BuildingInstance* tall = nullptr; auto& all = buildings.mutableBuildings();
                for (int k = 0; k < 7; ++k) { BuildingInstance& b = all[size_t(rng_.range(0, int(all.size())))]; if (b.def && (!tall || b.def->floors > tall->def->floors)) tall = &b; }
                if (tall) { bolts.push_back({tall->worldCentre + Vec3{0, float(std::max(1, tall->def->floors)) * 1.05f + 0.6f, 0}, 0.0f}); struck = true; at = tall->worldCentre; hit(*tall, 0.16f, grid, buildings, calls, 0.45f); }
            }
            break;
        default: {                                    // Wildfire
            for (Blaze& b : blazes) b.age += seconds;
            if (beat_ > 0.4f) {
                beat_ = 0.0f; const size_t n = blazes.size();
                for (size_t i = 0; i < n && t < end - 14.0f; ++i) {
                    const Blaze b = blazes[i]; if (b.age < 1.5f || b.age > 9.0f || !rng_.chance(0.34f)) continue;
                    const Coord c = b.at + gridmath::kNeighbours4[size_t(rng_.range(0, 4))]; if (!grid.inBounds(c)) continue;
                    const Vec3 way{float(c.x - b.at.x), 0, float(c.z - b.at.z)}; if (dot(way, heading) < -0.3f && rng_.chance(0.6f)) continue;
                    if (std::any_of(blazes.begin(), blazes.end(), [&](const Blaze& o) { return o.at == c; })) continue;
                    if (const BuildingInstance* h = buildings.at(c)) { if (!h->onFire && rng_.chance(0.3f)) { calls.begin(Trouble::Fire, buildings, h->id); ++damaged; } continue; }
                    if (blazes.size() < 420 && (grid.at(c).treeDensity > 12 || rng_.chance(0.45f)) && !grid.at(c).isWater() && !grid.at(c).hasRoad()) blazes.push_back({c, 0.0f});
                }
                for (Blaze& b : blazes) if (b.age > 7.0f && grid.at(b.at).treeDensity > 0) { grid.at(b.at).treeDensity = 0; landChanged = true; }
            }
            if (!blazes.empty()) { Vec3 sum{}; float k = 0; for (const Blaze& b : blazes) if (b.age < 9.0f) { sum += b.at.centre(grid.at(b.at).height); k += 1; } if (k > 0) at = sum / k; }
            break;
        }
    }
    if (t >= end) {
        t = kIdle; surge = 0; bolts.clear(); blazes.clear();
        title = std::string(name(kind)) + " over";
        const auto many = [](int n, const char* one, const char* more) { return (n == 0 ? std::string("No") : std::to_string(n)) + (n == 1 ? one : more); };
        detail = many(destroyed, " building lost, ", " buildings lost, ") + std::to_string(damaged) + " damaged, " + std::to_string(hurt) + " hurt" + (lost.empty() && torn.empty() ? "" : ". Press X to rebuild");
        severity = destroyed > 0 ? 2 : 1;
    }
    roads.refresh(grid);
    buildings.refresh(grid);
}

int Disasters::rebuildCost() const {
    int64_t sum = 0; for (const Lost& l : lost) sum += l.cost / 2;
    return int(std::min<int64_t>(sum + int64_t(torn.size()) * 12, 2000000000));
}
int Disasters::rebuild(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& buildings, int64_t& funds) {
    std::vector<Coord> laid; std::vector<Torn> leftRoads; std::vector<Lost> left; int stood = 0;
    for (const Torn& r : torn) { if (roads.hasRoad(r.at)) continue; if (funds >= 12 && roads.place(grid, r.at, r.road)) { funds -= 12; laid.push_back(r.at); } else leftRoads.push_back(r); }
    if (!laid.empty()) roads.grade(grid, laid);
    for (const Lost& l : lost) {
        const BuildingDef* d = buildingdb::get(l.id); if (!d) continue;
        if (funds < l.cost / 2) { left.push_back(l); continue; }
        if (buildings.validate(*d, l.at, l.rotation) != PlacementResult::Ok) continue;         // somebody has built there since
        if (buildings.begin(grid, *d, l.at, l.rotation, l.seed) >= 0) { funds -= l.cost / 2; ++stood; }
    }
    lost = std::move(left); torn = std::move(leftRoads); wrecks.clear(); craters.clear(); landChanged = true;
    roads.refresh(grid); buildings.reseat(grid); buildings.refresh(grid);
    return stood;
}

} // namespace cityscape
