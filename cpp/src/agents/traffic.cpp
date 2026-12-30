#include "agents/traffic.h"
#include "math/scale.h"
#include "world/region.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

constexpr float kLane = 0.17f;          // right of the centre line
constexpr float kIsland = 0.385f;        // how far out traffic circles a roundabout
constexpr float kGap = 0.09f;           // left between bumpers in a queue
constexpr float kBrake = 2.2f;

Vec3 centreOf(Coord c) { return {float(c.x) + 0.5f, 0.0f, float(c.z) + 0.5f}; }
Vec3 dirOf(Coord a, Coord b) { return {float(b.x - a.x), 0.0f, float(b.z - a.z)}; }
// Towards the near kerb, on the right or the left by country: everything here follows from this line.
Vec3 kerbOf(const Vec3& d) { return {-d.z * region::side(), 0.0f, d.x * region::side()}; }
float dot2(const Vec3& a, const Vec3& b) { return a.x * b.x + a.z * b.z; }
int waysOf(uint8_t m) { return int(m & 1u) + int((m >> 1) & 1u) + int((m >> 2) & 1u) + int((m >> 3) & 1u); }

} // namespace

// The way round an island is longer than the tile it is on, so there the ends
// of a long vehicle are closer together in steps of the route.
static float axleOn(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float axle) {
    const int k = std::clamp(int(std::floor(s + 0.5f)), 0, int(path.size()) - 1);
    float shrink = 1.0f;
    for (int i = std::max(1, k - 1); i <= std::min(k + 1, int(path.size()) - 2); ++i) {
        if (!roads.isRoundabout(path[size_t(i)])) continue;
        const Vec3 in = dirOf(path[size_t(i - 1)], path[size_t(i)]), out = dirOf(path[size_t(i)], path[size_t(i + 1)]);
        const float side = dot2(kerbOf(in), out); if (side > 0.5f) continue;
        const float target = side < -0.5f ? 0.40f : 0.62f, off = std::fabs(s - float(i));
        shrink = std::min(shrink, lerpf(target, 1.0f, smoothstepf(0.35f, 0.8f, off)));
    }
    return axle * shrink;
}

void Traffic::initialise(const WorldGrid& grid, int32_t seed) {
    rng_.reseed(seed);
    pathfinder_.initialise(grid.width(), grid.depth());
    cars_.clear();
}

// How far out from the middle of the road to be at `s`: the lane of an ordinary
// street, or on a wide avenue the lane that suits the next turning.
static float laneAt(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float lane, float pick) {
    const int n = int(path.size()); const auto wide = [&](int e) { return e >= 0 && e < n - 1 && roads.isWide(path[size_t(e)]) && roads.isWide(path[size_t(e + 1)]); };
    int e = int(std::floor(s)); if (s <= 0.0f) e = 0; e = std::clamp(e, 0, std::max(0, n - 2));
    const bool cycling = lane > 0.2f, middling = lane < 0.12f; if (middling) return lane;
    if (!wide(e)) return lane;
    float v = cycling ? 0.90f : pick < 0.0f ? lerpf(RoadNetwork::kLaneInner, RoadNetwork::kLaneTurn, std::min(1.0f, -pick)) : lerpf(RoadNetwork::kLaneInner, RoadNetwork::kLaneOuter, std::min(1.0f, pick));
    const auto turning = [&](int j) { if (j < 1 || j > n - 2) return 0; const float k = dot2(kerbOf(dirOf(path[size_t(j - 1)], path[size_t(j)])), dirOf(path[size_t(j)], path[size_t(j + 1)])); return k > 0.5f ? 1 : k < -0.5f ? -1 : 0; };
    // Out of a turn into the lane it leads to, and then over to the one wanted.
    for (int j = e; j >= std::max(1, e - 3); --j) if (const int w = turning(j); w != 0) { if (!cycling) v = lerpf(w > 0 ? RoadNetwork::kLaneOuter : RoadNetwork::kLaneInner, v, smoothstepf(float(j) + 1.2f, float(j) + 2.9f, s)); break; }
    for (int j = e + 1; j <= e + 4; ++j) if (const int w = turning(j); w != 0) { if (!wide(j - 1)) break; if (!cycling) v = w > 0 ? lerpf(v, RoadNetwork::kLaneOuter, smoothstepf(float(j) - 2.3f, float(j) - 1.3f, s)) : lerpf(v, RoadNetwork::kLaneTurn, smoothstepf(float(j) - 3.0f, float(j) - 1.8f, s)); break; }
    // Where the avenue narrows to a street, everybody is in line before the kerb comes in.
    for (int j = e + 1; j <= std::min(e + 3, n - 2); ++j) if (!wide(j)) { if (turning(j) == 0) v = lerpf(v, lane, smoothstepf(float(j) - 2.6f, float(j) + 0.1f, s)); break; }
    for (int j = e; j >= std::max(1, e - 3); --j) if (!wide(j - 1)) { if (turning(j) == 0) v = lerpf(lane, v, smoothstepf(float(j) - 0.1f, float(j) + 2.6f, s)); break; }
    return v;
}

Vec3 Traffic::lanePoint(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float lane, float pick) {
    const int n = int(path.size());
    if (n == 0) return {};
    if (n == 1) return centreOf(path[0]);
    const int k = std::clamp(int(std::floor(s + 0.5f)), 0, n - 1);
    const float t = s + 0.5f - float(k);
    const auto into = [&](int i) { return i > 0 ? dirOf(path[size_t(i - 1)], path[size_t(i)]) : dirOf(path[0], path[1]); };
    const auto from = [&](int i) { return i < n - 1 ? dirOf(path[size_t(i)], path[size_t(i + 1)]) : into(i); };
    const Vec3 in = into(k), out = from(k);
    const Vec3 c = centreOf(path[size_t(k)]);

    // First exit off a roundabout is just a right turn.
    if (roads.isRoundabout(path[size_t(k)]) && dot2(kerbOf(in), out) < 0.5f) {
        const Vec3 enter = c - in * 0.5f + kerbOf(in) * lane, leave = c + out * 0.5f + kerbOf(out) * lane;
        // Anticlockwise from where we came in to where we go out, seen from above.
        const Vec3 a = enter - c, b = leave - c;
        float a0 = std::atan2(a.z, a.x), a1 = std::atan2(b.z, b.x);
        // Which way round follows from which side we drive on.
        if (region::uk()) while (a1 < a0) a1 += kTwoPi; else while (a1 > a0) a1 -= kTwoPi;
        const float u = clampf((t - 0.18f) / 0.64f, 0.0f, 1.0f);
        const float ang = lerpf(a0, a1, u);
        const Vec3 ring = c + Vec3{std::cos(ang), 0.0f, std::sin(ang)} * kIsland;
        if (t < 0.18f) { const float m = clampf(t / 0.18f, -2.0f, 1.0f); return m < 0.0f ? enter + in * t : enter + (ring - enter) * m; }
        if (t > 0.82f) { const float m = (t - 0.82f) / 0.18f; return m > 1.0f ? leave + out * (t - 1.0f) : ring + (leave - ring) * m; }
        return ring;
    }
    // A curve that leaves along `in` and arrives along `out`. Turning right off or on
    // to a wide avenue it begins and ends well away from the middle of the junction.
    for (int j : {k, k + 1, k - 1}) {
        if (j < 1 || j > n - 2) continue; const Vec3 a = into(j), b = from(j); if (std::fabs(a.x * b.z - a.z * b.x) < 0.5f || (j != k && !roads.isWide(path[size_t(j)]))) continue;
        const bool right = dot2(kerbOf(a), b) > 0.5f, wideIn = roads.isWide(path[size_t(j - 1)]) && roads.isWide(path[size_t(j)]), wideOut = roads.isWide(path[size_t(j)]) && roads.isWide(path[size_t(j + 1)]);
        const float la = laneAt(roads, path, float(j) - 0.55f, lane, pick), lb = laneAt(roads, path, float(j) + 0.55f, lane, pick);
        const float before = right && wideOut ? lb + 0.33f : 0.5f, after = right && wideIn ? la + 0.33f : 0.5f; if (s < float(j) - before || s > float(j) + after) { if (j == k && s >= float(j) - 0.5f && s <= float(j) + 0.5f) continue; if (j != k) continue; }
        const Vec3 m = centreOf(path[size_t(j)]), enter = m - a * before + kerbOf(a) * la, leave = m + b * after + kerbOf(b) * lb, corner = m + kerbOf(a) * la + kerbOf(b) * lb;
        const float u = (s - float(j) + before) / (before + after); const Vec3 p = enter + (corner - enter) * u, q = corner + (leave - corner) * u;
        return p + (q - p) * u;
    }
    const float mine = laneAt(roads, path, s, lane, pick);
    // Where cars are parked down one side, both ways move over and sit closer together.
    const Coord here = path[size_t(k)]; const int kept = roads.parkSide(here); if (kept == 0) return c + in * (t - 0.5f) + kerbOf(in) * mine;
    const auto same = [&](int j) { const Coord by{here.x + int(std::lround(in.x)) * j, here.z + int(std::lround(in.z)) * j}; return roads.parkSide(by) == kept ? 1.0f : 0.0f; };
    const float over = t < 0.5f ? lerpf(same(-1), 1.0f, smoothstepf(0.0f, 0.5f, t)) : lerpf(1.0f, same(1), smoothstepf(0.5f, 1.0f, t));
    const Vec3 away = std::fabs(in.x) > 0.5f ? Vec3{0, 0, -float(kept)} : Vec3{-float(kept), 0, 0};
    return c + in * (t - 0.5f) + kerbOf(in) * lerpf(lane, clampf(lane, -0.128f, 0.128f), over) + away * (0.105f * over);
}

// How far the road really goes for each step along a route: less than one, cutting
// the corner of a wide junction.
static float stretch(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float pick) {
    const int n = int(path.size()), k = int(std::floor(s + 0.5f));
    for (int i = std::max(1, k - 1); i <= std::min(k + 1, n - 2); ++i) if (roads.isWide(path[size_t(i)]) && dirOf(path[size_t(i - 1)], path[size_t(i)]).x != dirOf(path[size_t(i)], path[size_t(i + 1)]).x)
        return clampf((Traffic::ride(roads, path, s + 0.10f, pick) - Traffic::ride(roads, path, s - 0.10f, pick)).length() / 0.20f, 0.32f, 1.0f);
    return 1.0f;
}

// Nobody drives a line with corners in it. This is the lane with its joins drawn
// out, so the wheel is turned in and let back gradually.
Vec3 Traffic::ride(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float pick) {
    static constexpr float kShare[] = {0.06f, 0.24f, 0.40f, 0.24f, 0.06f};
    Vec3 p{}; for (int i = 0; i < 5; ++i) p += lanePoint(roads, path, s + float(i - 2) * 0.13f, kLane, pick) * kShare[i]; return p;
}

Traffic::Light Traffic::lightAt(const RoadNetwork& roads, Coord c, bool northSouth, float clock) {
    const RoadNetwork::Control plan = roads.controlAt(c);
    const bool wide = roads.isWide(c);                // longer, and longer to clear
    const float round = (plan.length == 1 ? 9.0f : plan.length == 2 ? 20.0f : 13.0f) + (wide ? 5.0f : 0.0f), hush = wide ? 1.1f : 0.0f, share = plan.favour == 1 ? 0.33f : plan.favour == 2 ? 0.67f : 0.5f;
    float t = std::fmod(clock + float((c.x * 7 + c.z * 13) % 13), round);
    // One way first, then the other, with everybody stopped in between.
    const float mine = round * (northSouth ? share : 1.0f - share);
    if (!northSouth) t = std::fmod(t + round * (1.0f - share), round);
    if (t < mine - 1.8f - hush)   return Light::Green;
    if (t < mine - 0.9f - hush)   return Light::Amber;
    if (t > round - 0.7f)  return Light::RedAmber;
    return Light::Red;
}

Traffic::Car Traffic::make(const TrafficPlan& plan) {
    Car c;
    const float r = rng_.nextFloat() * 100.0f;
    const struct { float upTo; VehicleKind kind; } mix[] = {
        {21, VehicleKind::Hatchback}, {36, VehicleKind::Car}, {46, VehicleKind::Estate}, {59, VehicleKind::Suv},
        {62, VehicleKind::Sports}, {67, VehicleKind::Taxi}, {71, VehicleKind::Pickup}, {80, VehicleKind::Van},
        {83, VehicleKind::Motorbike}, {87, VehicleKind::BoxTruck}, {89, VehicleKind::Truck}, {91, VehicleKind::Tipper},
        {92, VehicleKind::Tanker}, {93, VehicleKind::Refuse}, {98, VehicleKind::TractorUnit}, {99, VehicleKind::PoliceCar}, {101, VehicleKind::Tractor}};
    for (const auto& m : mix) if (r < m.upTo) { c.kind = m.kind; break; }
    if (plan.age <= 1) { c.kind = VehicleKind::HorseCart; return c; }
    if (plan.age == 2) { c.kind = r < 26 ? VehicleKind::HorseCart : VehicleKind::VintageCar; return c; }
    if (plan.age >= 4 && r < 46) { c.kind = VehicleKind::HoverCar; return c; }
    if ((c.kind == VehicleKind::PoliceCar && !plan.police) || (c.kind == VehicleKind::Tractor && !plan.farms)) c.kind = VehicleKind::Hatchback;
    if (c.kind == VehicleKind::TractorUnit) {
        const VehicleKind loads[] = {VehicleKind::TrailerContainer, VehicleKind::TrailerCurtain, VehicleKind::TrailerContainer,
                                     VehicleKind::TrailerTanker, VehicleKind::TrailerTimber, VehicleKind::TrailerCurtain};
        c.tows = loads[rng_.range(0, 6)];
    }
    return c;
}

void Traffic::follow(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan) {
    drivable_.clear();
    signals_.clear();
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            if (roads.isDrivable(c)) drivable_.push_back(c);
            if (roads.isSignalised(c)) signals_.push_back(c);
        }
    for (Car& car : cars_)
        for (const Coord& c : car.path)
            if (car.crew == 0 && !roads.isDrivable(c)) { car.path.clear(); break; }

    // Buses take cars off the road.
    int ordinary = std::min({180, int(drivable_.size()) / 10, plan.people / 4});
    districts_ = plan.districts;
    float lanes = 0.0f;
    if (districts_ && !drivable_.empty()) { for (const Coord& c : drivable_) lanes += districts_->has(c, Policy::CycleLanes); lanes /= float(drivable_.size()); }
    const int lineBuses = plan.lines ? plan.lines->buses() : 0;
    ordinary = int(float(ordinary) * std::max(0.5f, 1.0f - float(plan.cityBuses) * 0.03f - float(lineBuses) * 0.03f) * (1.0f - 0.3f * lanes));
    if (plan.lines) {
        const bool redrawn = plan.lines->version != linesVersion_;
        linesVersion_ = plan.lines->version;
        for (int l = 0; l < BusLines::kMost; ++l) {
            const BusLine& line = plan.lines->line[l];
            stops_[size_t(l)] = line.runs() && plan.lines->drawing != l ? line.stops : std::vector<Coord>{};
            const int want = stops_[size_t(l)].empty() ? 0 : std::min(int(line.buses), std::max(1, int(drivable_.size()) / 14));
            int have = 0;
            for (Car& c : cars_) if (c.line == l && !c.leaving) { if (++have > want) c.leaving = true; else if (redrawn) { c.path.clear(); c.leg = c.leg % stops_[size_t(l)].size(); } }
            for (int i = have; i < want; ++i) {
                Car c; c.id = nextId_++; c.kind = VehicleKind::Bus; c.line = l; c.variant = l % kVariants;
                c.top = 1.7f; c.length = vehiclemesh::length(c.kind); c.retry = float(i) * 1.5f;
                c.leg = size_t(i) * stops_[size_t(l)].size() / size_t(want);
                cars_.push_back(std::move(c));
            }
        }
    }
    if (drivable_.size() < 6 || plan.age == 0) ordinary = 0;
    if (plan.age == 1) ordinary = ordinary / 3; else if (plan.age == 2) ordinary = ordinary * 2 / 3;
    const int most = int(drivable_.size()) / 14;
    int want[3] = {ordinary, plan.age >= 2 ? std::min(plan.cityBuses, most) : 0, plan.age >= 3 && plan.schoolRun ? std::min(plan.schoolBuses, most) : 0};
    auto sort = [](const Car& c) { return c.kind == VehicleKind::Bus ? 1 : c.kind == VehicleKind::SchoolBus ? 2 : 0; };
    int have[3] = {};
    for (Car& c : cars_) if (!c.leaving && c.crew == 0 && c.line < 0 && ++have[sort(c)] > want[sort(c)]) c.leaving = true;
    for (int k = 0; k < 3; ++k)
        for (int i = have[k]; i < want[k]; ++i) {
            Car c = make(plan);
            c.id = nextId_++;
            if (k == 1) { c.kind = VehicleKind::Bus; c.tows = VehicleKind::Count; }
            if (k == 2) { c.kind = VehicleKind::SchoolBus; c.tows = VehicleKind::Count; }
            c.variant = rng_.range(0, kVariants / 2) + (rng_.chance(c.kind == VehicleKind::Bus ? 0.5f : 0.3f) ? kVariants / 2 : 0);
            c.towVariant = rng_.range(0, kVariants);
            const bool heavy = vehiclemesh::rawLength(c.kind) > 2.0f;
            c.top = c.kind == VehicleKind::HorseCart ? rng_.range(0.5f, 0.7f) : c.kind == VehicleKind::Tractor ? 1.0f : heavy ? rng_.range(1.4f, 1.8f) : rng_.range(1.7f, 2.5f);
            c.length = vehiclemesh::length(c.kind);
            c.retry = rng_.range(0.0f, 1.5f);
            cars_.push_back(std::move(c));
        }
}

bool Traffic::route(const RoadNetwork& roads, Car& car, bool fresh) {
    if (drivable_.empty()) return false;
    const bool cont = !fresh && car.path.size() >= 2;
    for (int attempt = 0; attempt < 7; ++attempt) {
        const Coord from = cont ? car.path.back() : drivable_[size_t(rng_.range(0, int(drivable_.size())))];
        const Coord to = drivable_[size_t(rng_.range(0, int(drivable_.size())))];
        if (gridmath::manhattan(from, to) < 6) continue;
        std::vector<Coord> found;
        if (!pathfinder_.find(roads, from, to, false, found) || found.size() < 4) continue;
        if (districts_ && isLorry(car.kind) && std::any_of(found.begin(), found.end(), [&](Coord c) { return districts_->has(c, Policy::NoLorries); })) continue;
        if (cont) {
            // Nobody turns round in the street.
            if (found[1] == car.path[car.path.size() - 2]) continue;
            const size_t keep = std::min<size_t>(car.path.size(), 14);
            std::vector<Coord> joined(car.path.end() - std::ptrdiff_t(keep), car.path.end());
            car.s -= float(car.path.size() - keep);
            joined.insert(joined.end(), found.begin() + 1, found.end());
            car.path = std::move(joined);
            return true;
        }
        // Pull out only where there is a space.
        bool clear = true;
        for (size_t i = 0; i < 4 && clear; ++i) {
            const auto it = byTile_.find(key(found[i]));
            clear = it == byTile_.end() || it->second.empty();
        }
        if (!clear) continue;
        car.path = std::move(found);
        car.s = car.tows != VehicleKind::Count ? 2.2f : 0.6f;
        car.speed = 0.0f; car.size = 0.0f; car.waiting = 0.0f;
        for (size_t i = 0; i < 4; ++i) byTile_[key(car.path[i])].push_back(int(&car - cars_.data()));      // taken, for anybody else pulling out just now
        return true;
    }
    return false;
}

// From the stop it is at, on to the next one.
bool Traffic::nextLeg(const RoadNetwork& roads, Car& car) {
    const auto& stops = stops_[size_t(car.line)];
    if (stops.size() < 2) { car.leaving = true; return false; }
    const bool on = car.path.size() >= 2;
    const Coord from = on ? car.path.back() : stops[car.leg % stops.size()];
    const size_t next = (car.leg + 1) % stops.size();
    if (!roads.isDrivable(from) || !roads.isDrivable(stops[next])) return false;
    std::vector<Coord> found;
    bool ok = pathfinder_.find(roads, from, stops[next], false, found) && found.size() >= 2;
    if (ok && on && found[1] == car.path[car.path.size() - 2]) {
        // It would have to turn round: go round the block instead.
        ok = false;
        for (const Coord& step : gridmath::kNeighbours4) {
            const Coord n = from + step; std::vector<Coord> round;
            if (n == car.path[car.path.size() - 2] || !roads.isDrivable(n)) continue;
            if (!pathfinder_.find(roads, n, stops[next], false, round) || (round.size() > 1 && round[1] == from) || round.size() > 60) continue;
            found.assign(1, from); found.insert(found.end(), round.begin(), round.end()); ok = true; break;
        }
    }
    if (!ok && on) { car.path.clear(); car.size = 0.0f; car.retry = 0.3f; return false; }     // turns in a yard, out of sight
    if (!ok) { car.leg = next; return false; }
    if (on) {
        const size_t keep = std::min<size_t>(car.path.size(), 6);
        std::vector<Coord> joined(car.path.end() - std::ptrdiff_t(keep), car.path.end());
        car.s -= float(car.path.size() - keep);
        joined.insert(joined.end(), found.begin() + 1, found.end());
        car.path = std::move(joined);
    } else {
        for (size_t i = 0; i < std::min<size_t>(2, found.size()); ++i) if (const auto it = byTile_.find(key(found[i])); it != byTile_.end() && !it->second.empty()) return false;
        car.path = std::move(found); car.s = 0.5f; car.speed = 0.0f; car.size = 0.0f; car.waiting = 0.0f;
    }
    car.leg = next; car.dwell = 0.0f;
    return true;
}

std::vector<Traffic::Sighting> Traffic::sightings() const {
    std::vector<Sighting> out;
    for (const Car& c : cars_) if (c.path.size() >= 2 && c.size > 0.5f && c.crew != kStranger) out.push_back({c.id, c.kind, c.line, c.at, c.heading, c.speed});
    return out;
}
int Traffic::lorriesWhereBanned() const {
    int n = 0;
    for (const Car& c : cars_) if (districts_ && isLorry(c.kind) && c.path.size() >= 2) n += districts_->has({int(c.at.x), int(c.at.z)}, Policy::NoLorries);
    return n;
}

void Traffic::detour(const RoadNetwork& roads, Car& car) {
    // The next junction not yet entered is the last tile that is kept.
    size_t k = size_t(car.s + car.length * 0.5f + 0.5f) + 1; if (k < car.path.size() && roads.isWide(car.path[k])) k += 3;
    while (k < car.path.size() && waysOf(roads.maskAt(car.path[k])) < 3) ++k;
    if (k + 1 >= car.path.size() || k == 0) return;
    const Coord junction = car.path[k], from = car.path[k - 1], avoid = car.path[k + 1];
    for (const Coord& step : gridmath::kNeighbours4) {
        const Coord n = junction + step;
        if (n == from || n == avoid || !roads.isDrivable(n)) continue;
        std::vector<Coord> onward;
        for (int attempt = 0; attempt < 3; ++attempt) {
            const Coord to = drivable_[size_t(rng_.range(0, int(drivable_.size())))];
            if (!pathfinder_.find(roads, n, to, false, onward) || onward.size() < 4 || onward[1] == junction) continue;
            car.path.resize(k + 1);
            car.path.insert(car.path.end(), onward.begin(), onward.end());
            return;
        }
    }
}

void Traffic::report(RoadNetwork& roads) const {
    for (const Car& c : cars_)
        if (c.path.size() >= 2)
            roads.reportTraffic(c.path[size_t(std::clamp(int(c.s + 0.5f), 0, int(c.path.size()) - 1))], c.speed < 0.4f ? 3.0f : 1.0f);
}

// --- sirens -----------------------------------------------------------------

Vec3 Traffic::wheels(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float aside, float pick) {
    const Vec3 p = ride(roads, path, s, pick); if (std::fabs(aside) < 0.001f) return p;
    return p + kerbOf((ride(roads, path, s + 0.06f, pick) - ride(roads, path, s - 0.06f, pick)).normalised()) * aside;
}

void Traffic::setCrews(const std::vector<Crew>& crews) {
    for (Car& c : cars_) if (c.crew != 0 && c.crew != kStranger && std::none_of(crews.begin(), crews.end(), [&](const Crew& w) { return w.id == c.crew; })) { c.crew = 0; c.duty = Duty::None; c.leaving = true; }
    for (const Crew& w : crews) {
        if (!w.path || w.path->size() < 2) continue;
        auto it = std::find_if(cars_.begin(), cars_.end(), [&](const Car& c) { return c.crew == w.id; });
        if (it == cars_.end()) {
            Car c; c.id = nextId_++; c.crew = w.id; c.kind = w.kind; c.length = vehiclemesh::length(w.kind); c.trip = w.trip; c.path = *w.path; c.s = w.along; c.at = w.at; c.heading = w.heading;
            c.top = w.kind == VehicleKind::PoliceCar ? 3.6f : 3.1f; if (w.along > 0.5f) c.size = 1.0f;
            cars_.push_back(std::move(c)); it = cars_.end() - 1;
        } else if (it->trip != w.trip) {
            // Home again. Turned about in the road, what was the kerb side is now the other.
            const bool about = w.path->size() > 1 && it->path.size() > 1 && w.along < 0.5f; it->path = *w.path; it->s = w.along; it->trip = w.trip; it->speed = 0.0f;
            if (about) { it->aside = it->trail = it->tow = 0.0f; it->size = 0.0f; it->retry = 0.0f; }     // turned round out of the way, and off when there is a space
        }
        it->duty = w.duty;
    }
}

// Works out a road ahead for somebody who has not said where they are going:
// straight on, or round the only bend there is.
void Traffic::setStrangers(const RoadNetwork& roads, const std::vector<Stranger>& all) {
    cars_.erase(std::remove_if(cars_.begin(), cars_.end(), [](const Car& c) { return c.crew == kStranger; }), cars_.end());
    for (const Stranger& v : all) {
        const Coord here = roads.spineOf({int(std::floor(v.at.x)), int(std::floor(v.at.z))}); if (!roads.isDrivable(here)) continue;
        const float a = v.heading * kDeg2Rad; const Vec3 f{std::sin(a), 0, std::cos(a)}; const bool alongX = std::fabs(f.x) > std::fabs(f.z);
        Coord step = alongX ? Coord{f.x > 0 ? 1 : -1, 0} : Coord{0, f.z > 0 ? 1 : -1};
        // On a bend, or slewed across the road, go by where there is any road.
        if (!roads.isDrivable(here + step)) { const Coord turn = alongX ? Coord{0, f.z > 0 ? 1 : -1} : Coord{f.x > 0 ? 1 : -1, 0}; if (roads.isDrivable(here + turn)) step = turn; }
        Car c; c.id = 0; c.crew = kStranger; c.kind = v.kind; c.length = vehiclemesh::length(v.kind); c.at = v.at; c.heading = v.heading; c.speed = v.speed; c.size = 1.0f; c.duty = v.standing ? Duty::Working : v.siren ? Duty::Going : Duty::None;
        c.path = {Coord{here.x - step.x, here.z - step.z}, here}; const Vec3 way = dirOf(c.path[0], here); c.s = 1.0f + clampf(dot2(v.at - centreOf(here), way), -0.5f, 0.5f);
        Coord at = here, dir = step;
        for (int i = 0; i < 7; ++i) {
            Coord n = at + dir;
            if (!roads.isDrivable(n)) { const Coord p{dir.z, dir.x}, q{-dir.z, -dir.x}; const bool pp = roads.isDrivable(at + p), qq = roads.isDrivable(at + q); if (pp == qq) break; dir = pp ? p : q; n = at + dir; }
            c.path.push_back(n); at = n;
        }
        cars_.push_back(std::move(c));
    }
}

bool Traffic::whereIs(Crew& w) const {
    for (const Car& c : cars_) if (c.crew == w.id) { w.along = c.s; w.at = c.at; w.heading = c.heading; w.there = c.there; return true; }
    return false;
}

Traffic::Light Traffic::signal(const RoadNetwork& roads, Coord junction, bool northSouth) const {
    const Light usual = lightAt(roads, junction, northSouth, clock_); if (cleared_.empty()) return usual;
    const auto it = cleared_.find(key(junction)); if (it == cleared_.end()) return usual;
    const Cleared& h = it->second;
    if (northSouth == h.northSouth) return usual == Light::Green || h.age > 1.5f ? Light::Green : h.age > 0.9f ? Light::RedAmber : usual == Light::Amber ? Light::Amber : Light::Red;
    return h.age < 0.9f && (usual == Light::Green || usual == Light::Amber) ? Light::Amber : Light::Red;
}

// Works out who can hear a siren coming, and turns the lights for it.
void Traffic::hear(const RoadNetwork& roads, float dt) {
    sirens_.clear();
    for (size_t i = 0; i < cars_.size(); ++i) {
        const Car& c = cars_[i]; if (c.duty != Duty::Going || c.path.size() < 2 || c.size <= 0.0f) continue;
        Siren w; w.car = i; const int n = int(c.path.size()), first = std::clamp(int(std::floor(c.s + 0.5f)), 0, n - 1);
        for (int k = std::max(0, first - 1); k < std::min(n, first + 7); ++k) {
            w.tiles.try_emplace(key(c.path[size_t(k)]), k);
            if (k <= first - 1 || k > first + 5 || k == 0 || !roads.isSignalised(c.path[size_t(k)])) continue;
            const bool ns = std::fabs(dirOf(c.path[size_t(k - 1)], c.path[size_t(k)]).z) > 0.5f; const auto [it, fresh] = cleared_.try_emplace(key(c.path[size_t(k)]), Cleared{ns, 0.0f, 0.0f}); (void)fresh;
            if (it->second.northSouth == ns) it->second.seen = 0.0f;
        }
        sirens_.push_back(std::move(w));
    }
    for (auto it = cleared_.begin(); it != cleared_.end();) { it->second.age += dt; it->second.seen += dt; it = it->second.seen > 0.35f ? cleared_.erase(it) : std::next(it); }
}

// What a driver does about a siren, or about a crew already at work in the road.
Traffic::Manners Traffic::manners(const RoadNetwork& roads, size_t self) const {
    Manners m; const Car& me = cars_[self]; const int n = int(me.path.size()), k = std::clamp(int(std::floor(me.s + 0.5f)), 0, n - 1); const Coord here = me.path[size_t(k)];
    const Vec3 in = k > 0 ? dirOf(me.path[size_t(k - 1)], here) : dirOf(me.path[0], me.path[1]), out = k < n - 1 ? dirOf(here, me.path[size_t(k + 1)]) : in;
    const auto plain = [&](Coord c) { return waysOf(roads.maskAt(c)) < 3 && !roads.isRoundabout(c) && !roads.rails().has(c); };
    const bool straight = dot2(in, out) > 0.5f && plain(here); const float hw = halfWidth(me), kerb = roads.halfWidthAt(here) - hw + (hw > 0.12f ? 0.07f : 0.04f);    // two wheels up on the pavement
    if (k + 1 < n ? roads.isWide(here) && roads.isWide(me.path[size_t(k + 1)]) : k > 0 && roads.isWide(here) && roads.isWide(me.path[size_t(k - 1)])) {
        // There is room for everybody here: a siren comes down the middle, and pulls over at the end.
        if (me.duty == Duty::Working) { m.stop = true; m.aside = me.aside; return m; }
        if (me.duty == Duty::Going && float(n) - 1.0f - me.s < 2.6f && me.pick > 0.9f) m.aside = std::max(0.0f, kerb - RoadNetwork::kLaneOuter);
        return m;
    }
    const int kept = roads.parkSide(here); const Vec3 left = kerbOf(in); const bool parkedOnMine = kept != 0 && (std::fabs(in.x) > 0.5f ? left.z : left.x) * float(kept) > 0.0f;
    const float over = kept == 0 ? kerb - kLane : parkedOnMine ? 0.0f : kerb - 0.233f;

    if (me.duty == Duty::Going || me.duty == Duty::Working) {
        // Close to where they are wanted, in to the side of the road.
        const float left_ = float(n) - 1.0f - me.s; if (me.duty == Duty::Working) { m.stop = true; m.aside = me.aside; return m; }
        bool taken = false; if (const auto it = byTile_.find(key(here)); it != byTile_.end()) for (int i : it->second) { const Car& o = cars_[size_t(i)]; const Vec3 d = o.at - me.at; taken = taken || (size_t(i) != self && dot2(d, left) > 0.1f && dot2(d, in) > -(o.length + me.length) * 0.5f && dot2(d, in) < 1.2f); }
        if (left_ < 2.6f && !taken && straight && plain(me.path.back())) { m.aside = std::max(0.0f, over); return m; }
        // Otherwise up the middle, wherever there is somebody to pass.
        const Coord soon = me.path[size_t(std::min(n - 1, k + 1))]; 
        const float t = me.s + 0.5f - float(k); if ((kept != 0 && (t < 0.4f || roads.parkSide(soon) != 0)) || (kept == 0 && roads.parkSide(soon) != 0)) {
            // Back into the lane, but not into the side of whoever is still being passed.
            if (kept == 0 && me.aside < -0.04f) if (const auto it = byTile_.find(key(here)); it != byTile_.end()) for (int i : it->second) { const Car& o = cars_[size_t(i)]; const Vec3 d = o.at - me.at; if (size_t(i) != self && dot2(d, left) > 0.1f && std::fabs(dot2(d, in)) < (o.length + me.length) * 0.5f) m.aside = me.aside; }
            return m;
        }
        const float wide = roads.halfWidthAt(here); float to = 1.0f, from = -1.0f; bool pass = false;
        for (int q = k; q < std::min(n, k + 4); ++q) {
            const auto it = byTile_.find(key(me.path[size_t(q)])); if (it == byTile_.end()) continue; const Vec3 way = q > 0 ? dirOf(me.path[size_t(q - 1)], me.path[size_t(q)]) : in;
            for (int i : it->second) {
                const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.duty == Duty::Going) continue; const float a = o.heading * kDeg2Rad, along = dot2(o.at - me.at, way); const Vec3 od{std::sin(a), 0, std::cos(a)}; const float same = dot2(od, way), w = halfWidth(o);
                if (std::fabs(same) < 0.7f || along < -(o.length + me.length) * 0.5f - (o.tows != VehicleKind::Count ? 1.4f : 0.0f)) continue;
                // The inner side of it, once it has got over.
                const float inner = wide - 2.0f * w + (w > 0.12f ? 0.07f : 0.04f); if (same > 0.0f) { pass = true; to = std::min(to, inner); } else from = std::max(from, -inner);
            }
        }
        if (pass) { const float lo = from + hw, hi = to - hw; m.aside = (lo > hi ? (lo + hi) * 0.5f : clampf(0.0f, lo, hi)) - kLane; }
        return m;
    }

    for (const Siren& w : sirens_) {
        const Car& s = cars_[w.car]; auto it = w.tiles.find(key(here)); if (it == w.tiles.end()) continue;
        const int at = it->second; const Vec3 way = at > 0 ? dirOf(s.path[size_t(at - 1)], s.path[size_t(at)]) : dirOf(s.path[0], s.path[1]); const float same = dot2(way, in);
        const float away = float(at) + dot2(me.at - centreOf(here), way) - s.s, clear = (me.length + s.length) * 0.5f + (me.tows != VehicleKind::Count ? 1.3f : 0.0f);
        if (away < -clear || away > 6.0f || std::fabs(same) < 0.5f || roads.isWide(here)) continue;
        if (!straight) continue;                             // clear the junction first
        if (same > 0.0f && kept == 0 && k > 0 && roads.parkSide(me.path[size_t(k - 1)]) != 0 && me.s + 0.5f - float(k) < 0.7f) continue;       // well clear of the narrow part
        if (same > 0.0f && kept != 0) continue;              // nowhere to go: lead it out to where there is
        m.aside = std::max(m.aside, std::max(0.0f, over)); m.ease = true;
        if (kept == 0 && away < 3.4f && me.aside > m.aside - 0.025f) m.stop = true;
    }
    // Not so soon after a junction that whoever is still in it cannot get out.
    if (m.stop) for (int q = k - 1; q >= std::max(0, k - 2) && m.stop; --q) {
        if (waysOf(roads.maskAt(me.path[size_t(q)])) < 3) continue;
        if (const auto it = byTile_.find(key(me.path[size_t(q)])); it != byTile_.end()) for (int i : it->second) {
            const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.duty == Duty::Going || o.path.size() < 2) continue;
            for (int j = std::max(0, int(o.s)); j < std::min(int(o.path.size()), int(o.s) + 3); ++j) if (o.path[size_t(j)] == me.path[size_t(q + 1)] && j > 0 && o.path[size_t(j - 1)] == me.path[size_t(q)]) m.stop = false;
        }
        break;
    }
    if (m.ease) return m;

    // Round a crew at work: out to pass it, or in to let others out.
    if (!straight || kept != 0) return m;
    for (int q = k; q < std::min(n, k + 3); ++q) {
        const auto it = byTile_.find(key(me.path[size_t(q)])); if (it == byTile_.end()) continue; if (q > k && !plain(me.path[size_t(q)])) break;
        for (int i : it->second) {
            const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.duty != Duty::Working) continue; const float a = o.heading * kDeg2Rad, ahead = dot2(o.at - me.at, in); const Vec3 od{std::sin(a), 0, std::cos(a)};
            if (ahead < -(o.length + me.length) * 0.5f - 0.05f || ahead > 2.2f) continue;
            // Whichever half of the road it is standing in.
            const Vec3 off = o.at - centreOf(me.path[size_t(q)]); static_cast<void>(od);
            if (dot2(off, left) > 0.04f) { m.aside = -0.19f; m.round = true; return m; }
            m.aside = std::max(0.0f, over);
        }
    }
    return m;
}

// Room in front of a vehicle that is not keeping to its lane, measured against
// the sides of whatever it is squeezing past, whichever way that is pointing.
float Traffic::gapFor(const RoadNetwork& roads, size_t self, float target) const {
    const Car& me = cars_[self]; const int n = int(me.path.size()), first = std::clamp(int(std::floor(me.s + 0.5f)), 0, n - 1); const float front = me.s + me.length * 0.5f, hw = halfWidth(me); float clear = 9.0f;
    for (int k = first; k < std::min(n, first + 5); ++k) {
        const auto it = byTile_.find(key(me.path[size_t(k)])); if (it == byTile_.end()) continue;
        for (int i : it->second) {
            const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.size < 0.3f) continue;
            float best = 1.0e9f, at = 0.0f; Vec3 near{}, way{}; for (int q = 0; q <= 10; ++q) { const float s = float(k) - 0.5f + float(q) * 0.1f; const Vec3 p = lanePoint(roads, me.path, s, kLane, me.pick); const float d = (p.x - o.at.x) * (p.x - o.at.x) + (p.z - o.at.z) * (p.z - o.at.z); if (d < best) { best = d; at = s; near = p; } }
            way = (lanePoint(roads, me.path, at + 0.05f, kLane, me.pick) - lanePoint(roads, me.path, at - 0.05f, kLane, me.pick)).normalised(); at += dot2(o.at - near, way);
            const float a = o.heading * kDeg2Rad; const Vec3 od{std::sin(a), 0, std::cos(a)}; const float c = std::fabs(dot2(od, way)), s = std::sqrt(std::max(0.0f, 1.0f - c * c)), lateral = dot2(o.at - near, kerbOf(way)), long_ = c * o.length * 0.5f + s * halfWidth(o), wide = c * halfWidth(o) + s * o.length * 0.5f;
            const float off = at - me.s; if (off < long_ * 0.6f || best > 0.7f) continue;                 // alongside already
            if (dot2(od, way) < -0.4f && std::fabs(target) < 0.04f && std::fabs(me.aside) < 0.05f) continue;     // each in their own lane
            const float mine = clampf(target, me.aside - off * 0.45f, me.aside + off * 0.45f); if (std::fabs(lateral - mine) > hw + wide - 0.02f) continue;
            clear = std::min(clear, at - long_ - (o.tows != VehicleKind::Count && dot2(od, way) > 0.0f ? vehiclemesh::length(o.tows) : 0.0f) - 0.07f - front);
        }
    }
    return clear;
}

bool Traffic::kerbTaken(const Vec3& at, float heading) const {
    const float a = heading * kDeg2Rad; const Vec3 f{std::sin(a), 0, std::cos(a)};
    for (const Car& c : cars_) if (c.aside > 0.03f && c.path.size() >= 2) { const Vec3 d = c.at - at; const float along = dot2(d, f) - c.length * 0.5f; if (along > -0.06f && along < 0.22f && std::fabs(d.x * f.z - d.z * f.x) < halfWidth(c) + 0.04f) return true; }
    return false;
}

int Traffic::drawnIn() const { int n = 0; for (const Car& c : cars_) n += c.crew == 0 && c.aside > 0.03f; return n; }
int Traffic::crewClashes() const {
    int n = 0;
    for (const Car& c : cars_) if (c.crew != 0 && c.size > 0.9f) for (const Car& o : cars_) {
        if (&o == &c || o.path.size() < 2 || o.size < 0.9f || (o.crew != 0 && o.crew < c.crew)) continue;
        const float a = c.heading * kDeg2Rad, b = o.heading * kDeg2Rad; const Vec3 f{std::sin(a), 0, std::cos(a)}, g{std::sin(b), 0, std::cos(b)}, d = o.at - c.at; const float k = std::fabs(dot2(f, g)), s = std::sqrt(std::max(0.0f, 1 - k * k));
        const bool hit = std::fabs(dot2(d, f)) < c.length * 0.5f + k * o.length * 0.5f + s * halfWidth(o) - 0.04f && std::fabs(dot2(d, kerbOf(f))) < halfWidth(c) + k * halfWidth(o) + s * o.length * 0.5f - 0.04f; n += hit;
    }
    return n;
}

void Traffic::inside(const RoadNetwork& roads, Coord c, std::vector<int>& who) const {
    if (const auto it = byTile_.find(key(c)); it != byTile_.end()) who = it->second;
    if (!roads.isWide(c)) return;
    for (const Coord& s : gridmath::kNeighbours4) {
        if (!roads.setBack(c, s.x != 0)) continue;
        // Not whoever is waiting at the line.
        const Vec3 way{float(s.x), 0, float(s.z)}; const auto it = byTile_.find(key(c + s)); if (it == byTile_.end()) continue;
        for (int i : it->second) { const Car& o = cars_[size_t(i)]; if (std::fabs(dot2(o.at - centreOf(c), way)) - o.length * 0.5f < 1.03f && std::find(who.begin(), who.end(), i) == who.end()) who.push_back(i); }
    }
}

// Which lane to be in, where there is a choice.
void Traffic::choose(const RoadNetwork& roads, size_t self, float dt) {
    Car& c = cars_[self]; const int n = int(c.path.size()), k = std::clamp(int(std::floor(c.s + 0.5f)), 0, n - 1); c.limit = 1.0e9f;
    const auto wide = [&](int e) { return e >= 0 && e < n - 1 && roads.isWide(c.path[size_t(e)]) && roads.isWide(c.path[size_t(e + 1)]); };
    int next = 0, off = n; bool ends = false; for (int j = std::max(1, k); j < std::min(n - 1, k + 9); ++j) { const float t = dot2(kerbOf(dirOf(c.path[size_t(j - 1)], c.path[size_t(j)])), dirOf(c.path[size_t(j)], c.path[size_t(j + 1)])); if (std::fabs(t) > 0.5f && float(j) > c.s - 1.0f) { next = t > 0 ? 1 : -1; off = j; break; } if (wide(j - 1) && !wide(j)) { ends = true; off = j; break; } }
    if (!wide(k) && !wide(k - 1)) {
        // Not there yet: the lane that the turning on to it leads to.
        c.pick = 0.0f; for (int j = std::max(1, k); j < std::min(n - 1, k + 9); ++j) if (wide(j)) { if (dot2(kerbOf(dirOf(c.path[size_t(j - 1)], c.path[size_t(j)])), dirOf(c.path[size_t(j)], c.path[size_t(j + 1)])) > 0.5f) c.pick = 1.0f; break; }
        c.wants = c.pick; c.settled = 0.0f; return;
    }
    c.settled += dt; const bool heavy = c.length > 0.72f || c.tows != VehicleKind::Count; const float left = float(n) - 1.0f - c.s;
    const auto open = [&](float lane, float ahead, float behind) {
        const float out = lane < 0 ? RoadNetwork::kLaneTurn : lerpf(RoadNetwork::kLaneInner, RoadNetwork::kLaneOuter, lane); const Vec3 f = wide(k) ? dirOf(c.path[size_t(k)], c.path[size_t(k + 1)]) : dirOf(c.path[size_t(k - 1)], c.path[size_t(k)]);
        for (int q = std::max(0, k - 3); q <= std::min(n - 1, k + 3); ++q) if (const auto it = byTile_.find(key(c.path[size_t(q)])); it != byTile_.end()) for (int i : it->second) {
            const Car& o = cars_[size_t(i)]; if (size_t(i) == self) continue; const Vec3 d = o.at - centreOf(c.path[size_t(k)]); const float along = dot2(o.at - c.at, f), tail = o.tows != VehicleKind::Count ? vehiclemesh::length(o.tows) : 0.0f;
            if (std::fabs(dot2(d, kerbOf(f)) - out) < 0.24f && along - o.length * 0.5f - tail < c.length * 0.5f + ahead && along + o.length * 0.5f > -c.length * 0.5f - behind - (c.tows != VehicleKind::Count ? vehiclemesh::length(c.tows) : 0.0f)) return false;
        }
        return true;
    };
    if (c.duty == Duty::Going || c.duty == Duty::Working) c.wants = left < 4.0f || (next > 0 && float(off) - c.s < 4.0f) ? 1.0f : -1.0f;
    else if (next != 0 && (float(off) - c.s < 7.0f)) c.wants = next > 0 ? 1.0f : 0.0f;
    else if (ends) c.wants = 0.0f;
    else if (c.line >= 0 || c.kind == VehicleKind::Tractor || c.kind == VehicleKind::HorseCart || c.crew != 0) c.wants = 1.0f;
    else if (c.settled > 5.0f) {
        // Held up by somebody slower, and room to go round them.
        const float now = c.pick > 0.5f ? 1.0f : 0.0f, other = 1.0f - now; if (c.speed < c.top * 0.75f && !open(now, 1.1f, 0.0f) && open(other, 1.6f, 0.5f)) { c.wants = other; c.settled = 0.0f; }
        else if (c.wants != (heavy ? 1.0f : float(c.id & 1u)) && c.settled > 11.0f) { c.wants = heavy ? 1.0f : float(c.id & 1u); c.settled = 0.0f; }
    }
    // Only sideways while rolling, and only into a gap.
    const float to = c.wants, gap = to - c.pick; if (std::fabs(gap) < 0.001f) return;
    // Where the lane runs out, or has to be left for a turning, wait short of it to be let in.
    if (std::fabs(gap) > 0.25f && c.duty == Duty::None && (next != 0 || ends) && c.waiting < 14.0f) { const float by = float(off) - (next < 0 ? 2.9f : 2.3f); if (c.s < by + 0.5f) c.limit = std::max(by, c.s + c.length * 0.5f); }
    const bool begun = std::fabs(c.pick - std::round(c.pick)) > 0.3f; if (!begun && !open(to, 0.12f, 0.20f + 0.15f * c.speed) && !(c.duty == Duty::Going && to < 0.0f)) return;
    const float most = c.speed * dt * (heavy ? 0.55f : 0.85f); c.pick += clampf(gap, -most, most);
}

float Traffic::room(const RoadNetwork& roads, size_t self, bool round) const {
    const Car& me = cars_[self];
    const int n = int(me.path.size());
    const float front = me.s + me.length * 0.5f;
    float clear = me.crew != 0 ? float(n) - 1.0f - me.s : float(n) - 1.0f - front + 0.4f; const bool siren = me.duty == Duty::Going;
    // Anybody on a crossing in front of us.
    if (!walkers_.empty() && me.size > 0.5f) {
        const float a = me.heading * kDeg2Rad; const Vec3 f{std::sin(a), 0.0f, std::cos(a)};
        for (const Vec3& w : walkers_) {
            const Vec3 d{w.x - me.at.x, 0.0f, w.z - me.at.z}; const float along = d.x * f.x + d.z * f.z - me.length * 0.5f, across = d.x * f.z - d.z * f.x;
            if (along > (siren ? 0.03f : -0.02f) && along < 1.1f && std::fabs(across) < (siren ? 0.16f : 0.22f) && std::fabs(w.y - me.at.y) < 0.4f) clear = std::min(clear, along - 0.10f);
        }
    }
    const int first = std::clamp(int(std::floor(me.s + 0.5f)), 0, n - 1);

    for (int k = first; k < std::min(n, first + 4); ++k) {
        const Coord c = me.path[size_t(k)];
        const Vec3 in  = k > 0     ? dirOf(me.path[size_t(k - 1)], c) : dirOf(me.path[0], me.path[1]);
        const Vec3 out = k < n - 1 ? dirOf(c, me.path[size_t(k + 1)]) : in;
        const bool junction = waysOf(roads.maskAt(c)) >= 3, island = roads.isRoundabout(c); const float back = junction ? roads.setBack(c, std::fabs(in.x) > 0.5f) : 0.0f;
        const float line = float(k) - 0.5f - (junction ? 0.115f : 0.05f) - back;           // where to stop short of this tile, and clear of the crossing
        const bool before = front <= line + 0.12f;

        if (k > first && before && roads.isCrossingShut(c)) { clear = std::min(clear, line - front); break; }
        if (siren) continue;            // everybody else is waiting for them
        if ((junction || roads.rails().has(c)) && k > first && before) {
            bool hold = false, patient = true;
            if (roads.isSignalised(c)) {
                const Light l = signal(roads, c, std::fabs(in.z) > 0.5f);
                const float stop = me.speed * me.speed / (2.0f * kBrake);
                hold = l == Light::Red || l == Light::RedAmber || (l == Light::Amber && line - front > stop);
                patient = !hold;                               // a red light is a red light
            }
            // Nobody pulls out in front of a siren.
            for (const Siren& w : sirens_) if (const auto s = w.tiles.find(key(c)); s != w.tiles.end() && w.car != self) {
                const Car& o = cars_[w.car]; const float away = float(s->second) - o.s; const Vec3 way = s->second > 0 ? dirOf(o.path[size_t(s->second - 1)], c) : in;
                if (away > -0.9f && away < 4.6f && dot2(way, in) < 0.5f) { hold = true; patient = false; }
            }
            std::vector<int> over; if (!hold) inside(roads, c, over);
            if (!hold)
                for (int i : over) {
                    if (size_t(i) == self) continue;
                    const Car& o = cars_[size_t(i)];
                    const float a = o.heading * kDeg2Rad;
                    const Vec3 od{std::sin(a), 0.0f, std::cos(a)};
                    if (island) {
                        // Give way to anyone about to come past the entry.
                        const Vec3 enter = centreOf(c) - in * 0.5f + kerbOf(in) * kLane;
                        const Vec3 d{o.at.x - enter.x, 0.0f, o.at.z - enter.z};
                        if (d.length() < 0.5f && dot2(od, in) < 0.8f) hold = true;
                    } else if (std::fabs(dot2(od, in)) < 0.75f) hold = true;      // crossing us
                    else if (dot2(od, in) < 0.0f && in.x * out.z - in.z * out.x != 0.0f && dot2(kerbOf(in), out) < 0.0f)
                        hold = true;                           // turning across what is coming
                }
            // Turning left off a wide avenue, wait for a gap in what is coming.
            if (!hold && roads.isWide(c) && k + 1 < n && dot2(kerbOf(in), out) < -0.5f && me.waiting < 14.0f)
                for (int q = 1; q <= 4 && !hold; ++q) if (const auto on = byTile_.find(key({c.x + int(in.x) * q, c.z + int(in.z) * q})); on != byTile_.end()) for (int i : on->second) {
                    const Car& o = cars_[size_t(i)]; const float a = o.heading * kDeg2Rad; const Vec3 od{std::sin(a), 0, std::cos(a)}; if (dot2(od, in) > -0.8f || dot2(o.at - centreOf(c), kerbOf(in)) > -0.25f) continue;
                    if (o.speed > 0.35f && (dot2(o.at - centreOf(c), in) - o.length * 0.5f) / o.speed < 1.9f) hold = true;
                }
            // Do not enter if there is nowhere to go on the far side.
            const int beyond = k + 1 + (k + 1 < n && roads.isShoulder(me.path[size_t(k + 1)]) ? 1 : 0);
            if (!hold && beyond < n) {
                const auto far = byTile_.find(key(me.path[size_t(beyond)]));
                if (far != byTile_.end())
                    for (int i : far->second) {
                        const Car& o = cars_[size_t(i)];
                        const float a = o.heading * kDeg2Rad;
                        if (size_t(i) == self || o.speed > 0.35f || std::sin(a) * out.x + std::cos(a) * out.z < 0.5f) continue;
                        if (roads.isWide(c) && dot2(kerbOf(in), out) > -0.5f && std::fabs(dot2(o.at - lanePoint(roads, me.path, float(beyond), kLane, me.pick), kerbOf(out))) > 0.24f) continue;      // in another lane
                        const float along = dot2(o.at - centreOf(me.path[size_t(beyond)]), out) + 0.5f;
                        const float tail = o.length * 0.5f + (o.tows != VehicleKind::Count ? vehiclemesh::length(o.tows) : 0.0f);
                        if (along - tail < me.length * 0.6f) hold = true;
                    }
            }
            // At an all-way stop, whoever has been there longest goes first.
            if (!hold && me.halted == c && roads.isAllWayStop(c)) for (size_t j = 0; j < cars_.size(); ++j) if (const Car& o = cars_[j]; j != self && o.halted == c && o.path.size() >= 2 && o.s < float(o.path.size()) - 1.0f && o.path[size_t(std::clamp(int(std::floor(o.s + 0.5f)), 0, int(o.path.size()) - 1))] != c) {
                const float a = o.heading * kDeg2Rad; const Vec3 od{std::sin(a), 0.0f, std::cos(a)}; if (std::fabs(dot2(od, in)) < 0.75f && (o.waiting > me.waiting || (o.waiting == me.waiting && j < self))) hold = true;
            }
            // A stop sign means stop, even with nobody about.
            if (!region::uk() && !hold && me.halted != c && k > 0 && me.speed < 9.0f) { Vec3 post; float facing; const Coord from = me.path[size_t(k - 1)]; for (int d = 0; d < 4; ++d) if (c + gridmath::kNeighbours4[size_t(d)] == from && roads.stopSignAt(c, d, post, facing)) { clear = std::min(clear, line - front); hold = true; } if (hold) break; }
            if (hold && (!patient || me.waiting < 5.0f + float(self % 5))) { clear = std::min(clear, line - front); break; }
        }

        // Two on their way out by the same road, from different sides: whoever is nearer to it goes first.
        if (junction && !island && k + 1 < n && k <= first + 1 && !before) {
            const Coord to = me.path[size_t(k + 1)], came = k > 0 ? me.path[size_t(k - 1)] : c; const Vec3 door = centreOf(c) + out * (0.5f + roads.setBack(c, std::fabs(out.x) > 0.5f)); std::vector<int> near; inside(roads, c, near);
            for (int i : near) {
                const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.crew == kStranger) continue; int at = -1; for (int q = std::max(1, int(o.s) - 2); q < std::min(int(o.path.size()) - 1, int(o.s) + 4); ++q) if (o.path[size_t(q)] == c) at = q;
                if (at < 0 || o.path[size_t(at + 1)] != to || o.path[size_t(at - 1)] == came) continue; const Vec3 a = me.at - door, b = o.at - door; float mine = std::hypot(a.x, a.z), theirs = std::hypot(b.x, b.z); if (dot2(a, out) > 0.0f) mine = -mine; if (dot2(b, out) > 0.0f) theirs = -theirs;
                if (mine < theirs || (mine == theirs && self < size_t(i))) continue; clear = std::min(clear, std::max(0.0f, mine - theirs - (o.length + me.length) * 0.5f - kGap));
            }
        }

        // Whoever is in front.
        const auto it = byTile_.find(key(c));
        if (it == byTile_.end()) continue;
        for (int i : it->second) {
            if (size_t(i) == self) continue;
            const Car& o = cars_[size_t(i)]; if (round && o.duty == Duty::Working) continue;
            const float a = o.heading * kDeg2Rad;
            const Vec3 od{std::sin(a), 0.0f, std::cos(a)}, way = k == first && me.s > float(k) ? out : in;
            if (std::max(dot2(od, in), dot2(od, out)) < 0.6f && !island) continue;
            // Where it is along our own line, found by stepping along it.
            float best = 1.0e9f, at = 0.0f;
            for (int q = 0; q <= 8; ++q) {
                const float s = float(k) - 0.5f + float(q) / 8.0f;
                const Vec3 p = lanePoint(roads, me.path, s, kLane, me.pick) + kerbOf(od) * std::max(0.0f, o.aside);     // drawn in, it is still in front
                const float d = (p.x - o.at.x) * (p.x - o.at.x) + (p.z - o.at.z) * (p.z - o.at.z);
                if (d < best) { best = d; at = s; }
            }
            (void)way;
            const float reach = halfWidth(me) + halfWidth(o);
            if (best > (o.crew == kStranger ? (o.duty == Duty::Going ? 0.018f : 0.055f) : roads.isWide(c) ? reach * reach * 0.80f : 0.024f) || at <= me.s) continue;
            // Two abreast at the same spot: the lower number goes first.
            if (at - me.s < 0.05f && self < size_t(i)) continue;
            const float behind = o.length * 0.5f + (o.tows != VehicleKind::Count ? vehiclemesh::length(o.tows) + 0.02f : 0.0f);
            clear = std::min(clear, at - behind - kGap - front);
        }
        // Let in whoever is signalling just ahead.
        if (roads.isWide(c) && k > first) for (int i : it->second) { const Car& o = cars_[size_t(i)]; if (size_t(i) == self || o.limit > 1.0e8f || std::fabs(o.pick - me.pick) < 0.5f || std::fabs(o.wants - me.pick) > 0.3f) continue; const float a = o.heading * kDeg2Rad, ahead = dot2(o.at - me.at, in); if (std::sin(a) * in.x + std::cos(a) * in.z > 0.9f && ahead > (o.length + me.length) * 0.5f && me.waiting < 3.0f) clear = std::min(clear, ahead - (o.length + me.length) * 0.5f - 0.25f); }
        // Cutting a wide corner, the route is longer than the road: go by how far off they really are.
        if (roads.isWide(c) && k > 0 && k < n - 1 && dot2(kerbOf(in), out) > 0.5f) for (int i : it->second) { const Car& o = cars_[size_t(i)]; if (size_t(i) == self) continue; const float a = me.heading * kDeg2Rad; const Vec3 f{std::sin(a), 0, std::cos(a)}, d = o.at - me.at; const float along = dot2(d, f), a2 = o.heading * kDeg2Rad; if (along > 0.05f && std::fabs(dot2(d, kerbOf(f))) < 0.17f && std::sin(a2) * f.x + std::cos(a2) * f.z > 0.3f) clear = std::min(clear, d.length() - (o.length + me.length) * 0.5f - kGap); }
    }
    return clear;
}

void Traffic::update(const RoadNetwork& roads, float dt) {
    clock_ += dt;
    if (clock_ > 13000.0f) clock_ -= 13000.0f;
    byTile_.clear();
    for (size_t i = 0; i < cars_.size(); ++i) {
        const Car& c = cars_[i];
        if (c.path.size() < 2 || (c.crew != 0 && c.size <= 0.0f)) continue;
        // Long things are on more than one tile.
        const float tail = c.tows != VehicleKind::Count ? vehiclemesh::length(c.tows) : 0.0f;
        Coord last = Coord::invalid();
        for (float s = c.s + c.length * 0.45f; s > c.s - c.length * 0.45f - tail; s -= 0.45f) {
            const Coord t = c.path[size_t(std::clamp(int(std::floor(s + 0.5f)), 0, int(c.path.size()) - 1))];
            if (t == last) continue;
            byTile_[key(t)].push_back(int(i));
            last = t;
        }
    }

    hear(roads, dt);
    worstSlide_ = 0.0f;
    for (size_t i = 0; i < cars_.size(); ++i) {
        Car& c = cars_[i]; if (c.crew == kStranger) continue;
        if (c.path.size() < 2) {
            c.retry -= dt;
            if (c.crew != 0) continue;
            if (c.line >= 0) { if (c.retry <= 0.0f && !c.leaving && !nextLeg(roads, c)) c.retry = 0.7f; }
            else if (c.retry <= 0.0f && !c.leaving && !route(roads, c, true)) c.retry = rng_.range(0.4f, 2.0f);
            if (c.path.size() < 2) continue;
        }
        if (c.crew != 0 && c.size <= 0.0f) {
            // Out of the station when there is a space to come out into.
            c.at = ride(roads, c.path, c.s, c.pick); c.retry += dt; bool clear = c.retry > (c.duty == Duty::Going ? 10.0f : 40.0f);
            if (!clear) { clear = true; for (const Car& o : cars_) if (&o != &c && o.path.size() >= 2 && o.size > 0.0f && Vec3{o.at.x - c.at.x, 0.0f, o.at.z - c.at.z}.length() < (o.length + c.length) * 0.5f + 0.1f) { clear = false; break; } }
            if (!clear) continue;
        }
        c.size = std::clamp(c.size + (c.leaving ? -dt : dt) * 2.5f, 0.0f, 1.0f);
        const float end = float(c.path.size()) - 1.0f;
        // A new way on from here may want a different lane: get there bit by bit.
        const Vec3 stood = ride(roads, c.path, c.s, c.pick); const auto ease_ = [&] { if (c.path.size() < 2) return; const float a = c.heading * kDeg2Rad; const float off = dot2(stood - ride(roads, c.path, c.s, c.pick), kerbOf({std::sin(a), 0, std::cos(a)})); if (std::fabs(off) > 0.02f && std::fabs(off) < 1.0f) { c.aside += off; c.trail += off; c.tow += off; } };
        if (c.crew != 0) {
        } else if (c.line >= 0) {
            // Doors open for a while at every stop.
            if (c.s > end - 0.75f && c.speed < 0.08f && !c.leaving) { c.dwell += dt; c.fed = 0.0f; if (c.dwell > 2.6f) { if (!nextLeg(roads, c)) continue; ease_(); } }
        } else if (c.s > end - 7.0f && !c.leaving && (c.retry -= dt) < 0.0f && (c.retry = 0.4f, route(roads, c, false))) {
            ease_();
        } else if (c.s > end - 1.6f && !c.leaving && c.s > end - 0.7f && !route(roads, c, false)) {
            // Journey's end somewhere it cannot turn: it parks, and somebody
            // else sets out from another street.
            if (c.s > end - 0.7f) { c.path.clear(); c.retry = rng_.range(0.2f, 1.5f); continue; }
        }

        // Stopped at a stop sign: now it may go when the way is clear.
        { const int k = std::clamp(int(std::floor(c.s + 0.5f)), 0, int(c.path.size()) - 1); if (k + 1 < int(c.path.size()) && c.speed < 0.07f && float(k) + 0.5f - 0.115f - c.s - c.length * 0.5f < 0.16f) c.halted = c.path[size_t(k + 1)]; else if (k + 2 < int(c.path.size()) && c.speed < 0.07f && roads.isShoulder(c.path[size_t(k + 1)]) && float(k) + 0.765f - c.s - c.length * 0.5f < 0.16f) c.halted = c.path[size_t(k + 2)]; else if (roads.isShoulder(c.path[size_t(k)]) && k + 1 < int(c.path.size()) && c.path[size_t(k + 1)] == c.halted) {} else if (c.path[size_t(k)] == c.halted && c.s > float(k)) c.halted = Coord::invalid(); }
        choose(roads, i, dt); const float lane = c.pick;
        const Manners m = manners(roads, i); bool heard = false; for (const Siren& w : sirens_) heard = heard || (w.car != i && (cars_[w.car].at - c.at).length() < 3.5f); if (c.crew != 0) heard = false;
        float clear = room(roads, i, m.round); const bool siren = c.duty == Duty::Going;
        if (c.limit < 1.0e8f) clear = std::min(clear, std::max(0.0f, c.limit - c.s - c.length * 0.5f));
        if (siren || m.round || c.aside < -0.03f) clear = std::min(clear, gapFor(roads, i, m.aside));
        if (siren) {
            // Behind the crew that got here first is near enough.
            c.there = false; if (c.speed < 0.1f && c.waiting > 0.4f && float(c.path.size()) - 1.0f - c.s < 2.6f) for (const Car& o : cars_) if (o.duty == Duty::Working && (o.at - c.at).length() < 1.7f && o.path.back() == c.path.back()) c.there = true;
            if (c.waiting > 1.5f && float(c.path.size()) - 1.0f - c.s < 1.4f) c.there = true;
            // Hemmed in for too long, they make people move.
            if (c.waiting > 9.0f) { c.barge = 1.6f; c.waiting = 0.0f; ++forced_; }
            if (c.barge > 0.0f) { c.barge -= dt; clear = std::min(0.5f, float(c.path.size()) - 1.0f - c.s); }
        }
        // Ease off for a corner, starting well before it, and only as much as it needs.
        const int k = std::clamp(int(std::floor(c.s + 0.75f)), 1, int(c.path.size()) - 2);
        const bool bend = c.path.size() > 2 && dirOf(c.path[size_t(k - 1)], c.path[size_t(k)]).x != dirOf(c.path[size_t(k)], c.path[size_t(k + 1)]).x;
        float want = c.duty == Duty::Returning ? 1.9f : c.top * (roads.isWide(c.path[size_t(k)]) ? 1.15f : 1.0f) * (1.0f - 0.38f * slippery); static_cast<void>(bend); static_cast<void>(lane);
        if (m.stop) want = 0.0f; else if (m.ease) want = std::min(want, 0.9f);
        if (siren && m.aside < -0.05f) want = std::min(want, 2.0f);                       // between two lines of cars
        const bool heavy = c.length > 0.72f || c.tows != VehicleKind::Count; const float grip = (heavy ? 0.42f : 0.70f) * (siren ? 1.8f : 1.0f), ease = 1.1f;
        bool corner = false; for (int i = std::max(1, k - 1); i <= std::min(k + 2, int(c.path.size()) - 2) && !corner; ++i) { const Vec3 in = dirOf(c.path[size_t(i - 1)], c.path[size_t(i)]), out = dirOf(c.path[size_t(i)], c.path[size_t(i + 1)]); corner = in.x != out.x || roads.isRoundabout(c.path[size_t(i)]); }
        if (corner) {
            Vec3 a = ride(roads, c.path, c.s - 0.1f, c.pick), b = ride(roads, c.path, c.s + 0.1f, c.pick);
            for (float d = 0.3f; d < 2.0f; d += 0.2f) {
                const Vec3 e = ride(roads, c.path, c.s + d, c.pick), p = b - a, q = e - b; const float l = std::max(0.02f, q.length()), turn = std::fabs(std::atan2(p.x * q.z - p.z * q.x, p.x * q.x + p.z * q.z)) / l;
                const float most = std::max(0.34f, std::sqrt(grip / std::max(0.02f, turn))), off = std::max(0.0f, d - 0.3f); want = std::min(want, std::sqrt(most * most + 2.0f * ease * off)); a = b; b = e;
            }
        }
        // How far the road really goes for each step along the route, which is less round a wide corner.
        const float real = stretch(roads, c.path, c.s, c.pick);
        clear *= real;
        want = std::min(want, std::sqrt(2.0f * kBrake * std::max(0.0f, clear)));
        const float before = c.speed, pull = (heavy ? 0.5f : 0.9f) * (siren ? 2.2f : 1.0f) * (1.0f - 0.55f * c.speed / std::max(0.5f, c.top));
        c.push += clampf(clampf((want - c.speed) * 6.0f, -7.0f, pull) - c.push, -30.0f * dt, 5.0f * dt);
        c.speed = std::max(0.0f, want < c.speed ? std::max(want, c.speed + std::min(c.push, 0.0f) * dt) : std::min(want, c.speed + std::max(c.push, 0.0f) * dt)); if (c.speed > std::sqrt(2.0f * kBrake * std::max(0.0f, clear)) * 1.02f) c.speed = std::sqrt(2.0f * kBrake * std::max(0.0f, clear));
        c.nose += (clampf((c.speed - before) / std::max(dt, 1e-3f), -4.0f, 2.0f) * (heavy ? 0.7f : 1.1f) - c.nose) * std::min(1.0f, dt * 5.0f);
        c.waiting = c.speed < 0.05f ? c.waiting + dt : 0.0f;
        c.fed = c.speed < 0.3f ? c.fed + dt : std::max(0.0f, c.fed - dt * 2.0f);
        // Fed up with the queue: try another way from the next junction. If
        // even that is hopeless, they give up on the car altogether.
        if (c.crew != 0 || m.ease) c.fed = 0.0f;
        if (m.ease || heard) c.waiting = 0.0f;       // nobody loses patience with a siren about
        if (c.fed > 16.0f && !c.rerouted && c.line < 0) { c.rerouted = true; detour(roads, c); ease_(); }
        if (c.fed > 45.0f && c.kind != VehicleKind::Bus && c.kind != VehicleKind::SchoolBus) c.leaving = true;
        if (c.fed <= 0.0f) c.rerouted = false;
        const Vec3 was = c.at;
        const float went_ = std::min(c.speed * dt, std::max(0.0f, clear)); c.s += went_ / real;
        // Only a vehicle that is rolling can move over, and the back follows the front.
        { const float most = went_ * (heavy ? 0.42f : 0.55f); c.aside += clampf(m.aside - c.aside, -most, most); if (m.ease && c.speed < 0.05f) { const float edge = 0.045f * dt; c.aside += clampf(m.aside - c.aside, -edge, edge); c.trail += clampf(c.aside - c.trail, -edge, edge); }     // no room to roll: shuffled over, a bit at a time
          c.trail += (c.aside - c.trail) * std::min(1.0f, went_ / (c.length * 0.35f)); c.tow += (c.trail - c.tow) * std::min(1.0f, went_ / 0.7f); }

        // Both ends of the wheelbase sit on the lane.
        const float axle = axleOn(roads, c.path, c.s, c.length * 0.32f) / real;
        const Vec3 f = wheels(roads, c.path, c.s + axle, c.aside, c.pick), b = wheels(roads, c.path, c.s - axle, c.trail, c.pick);
        c.at = (f + b) * 0.5f;
        c.at.y = (roads.surfaceYAt(f.x, f.z) + roads.surfaceYAt(b.x, b.z)) * 0.5f;
        const float faced = c.heading; if ((f - b).length() > 0.02f) c.heading = std::atan2(f.x - b.x, f.z - b.z) * kRad2Deg;
        // Front wheels point along the line ahead of them; the body leans away from the turn.
        const Vec3 g = wheels(roads, c.path, c.s + axle + 0.045f, c.aside + clampf(m.aside - c.aside, -0.02f, 0.02f) * (c.speed > 0.03f ? 1.0f : 0.0f), c.pick), nextTo = g - f; const float fresh = std::fmod(std::atan2(nextTo.x, nextTo.z) * kRad2Deg - c.heading + 900.0f, 360.0f) - 180.0f;
        if (nextTo.length() > 0.01f) c.steer += (clampf(fresh, -38.0f, 38.0f) - c.steer) * std::min(1.0f, dt * 12.0f);
        const float spun = std::fmod(c.heading - faced + 900.0f, 360.0f) - 180.0f, rate = dt > 1e-4f && std::fabs(spun) < 40.0f ? spun * kDeg2Rad / dt : 0.0f;
        c.lean += (clampf(rate * c.speed * (c.kind == VehicleKind::Motorbike ? -16.0f : heavy ? 2.6f : 2.0f), -24.0f, 24.0f) - c.lean) * std::min(1.0f, dt * 5.0f);
        c.rolled = std::fmod(c.rolled + Vec3{c.at.x - was.x, 0, c.at.z - was.z}.length() * (c.size > 0.9f ? 1.0f : 0.0f), 1000.0f);
        const Vec3 went{c.at.x - was.x, 0.0f, c.at.z - was.z};
        if (went.length() > 0.004f && went.length() < 0.6f && c.size > 0.9f) {
            const float a = std::atan2(went.x, went.z) * kRad2Deg;
            const float off = std::fabs(std::fmod(a - c.heading + 540.0f, 360.0f) - 180.0f);
            worstSlide_ = std::max(worstSlide_, off);
        }
    }
    cars_.erase(std::remove_if(cars_.begin(), cars_.end(), [](const Car& c) { return c.leaving && (c.size <= 0.0f || c.path.size() < 2); }), cars_.end());
}

void Traffic::each(const RoadNetwork& roads, const Emit& emit) const {
    auto place = [&](const Car& c, VehicleKind kind, int variant, float s, float length, bool leads, const Motion& how, float fore, float aft) {
        const float axle = axleOn(roads, c.path, s, length * 0.32f) / stretch(roads, c.path, s, c.pick);
        const Vec3 f = wheels(roads, c.path, s + axle, fore, c.pick), b = wheels(roads, c.path, s - axle, aft, c.pick);
        const float fy = roads.surfaceYAt(f.x, f.z), by = roads.surfaceYAt(b.x, b.z);
        const float flat = std::max(0.01f, Vec3{f.x - b.x, 0.0f, f.z - b.z}.length());
        const Vec3 at{(f.x + b.x) * 0.5f, (fy + by) * 0.5f, (f.z + b.z) * 0.5f};
        emit(kind, variant, at, std::atan2(f.x - b.x, f.z - b.z) * kRad2Deg, std::atan2(fy - by, flat) * kRad2Deg, c.size, leads, how);
    };
    for (const Car& c : cars_) { if (c.crew == kStranger) continue;
        if (c.path.size() < 2 || c.size <= 0.01f) continue;
        place(c, c.kind, c.variant, c.s, c.length, true, {c.steer, c.rolled, c.lean, c.nose}, c.aside, c.trail);
        if (c.tows == VehicleKind::Count) continue;
        const float l = vehiclemesh::length(c.tows), real = stretch(roads, c.path, c.s - 0.4f, c.pick);
        place(c, c.tows, c.towVariant, c.s - (c.length * 0.27f + l * 0.42f) / real, l, false, {0.0f, c.rolled, c.lean, 0.0f}, c.trail, c.tow);
    }
}

void Traffic::eachLamp(const RoadNetwork& roads, const std::function<void(const Vec3&, float, int)>& emit) const {
    for (const Coord& c : signals_)
        for (int d = 0; d < 4; ++d) {
            Vec3 at; float facing;
            if (!roads.signalAt(c, d, at, facing)) continue;
            const Light l = signal(roads, c, d >= 2);
            // Red goes straight to green over here. One head over the lane, one on the post.
            const float a = facing * kDeg2Rad; Vec3 heads[4]; const int count = roads.signalHeads(c, d, heads);
            for (int q = 0; q < count; ++q) {
                const Vec3 h = heads[q], from = at + Vec3{h.x * std::cos(a) + h.z * std::sin(a), h.y, -h.x * std::sin(a) + h.z * std::cos(a)};
                if (!region::uk()) { emit(from, facing, l == Light::Green ? 2 : l == Light::Amber ? 1 : 0); continue; }
                // Two-faced, and red comes back with amber before it is green.
                for (float turn : {0.0f, 180.0f}) { if (l == Light::Red || l == Light::RedAmber) emit(from, facing + turn, 0); if (l == Light::Amber || l == Light::RedAmber) emit(from, facing + turn, 1); if (l == Light::Green) emit(from, facing + turn, 2); }
            }
            emit(at, facing, l == Light::Red ? 4 : 3);          // the red and green man
        }
}

int Traffic::standing() const {
    int n = 0;
    for (const Car& c : cars_) n += c.path.size() >= 2 && c.waiting > 20.0f;
    return n;
}

int Traffic::overlapping() const {
    int n = 0;
    for (size_t i = 0; i < cars_.size(); ++i)
        for (size_t j = i + 1; j < cars_.size(); ++j) {
            const Car &a = cars_[i], &b = cars_[j];
            if (a.path.size() < 2 || b.path.size() < 2 || a.size < 0.9f || b.size < 0.9f) continue;
            const Vec3 d{a.at.x - b.at.x, 0.0f, a.at.z - b.at.z};
            const float p = a.heading * kDeg2Rad, q = b.heading * kDeg2Rad; const Vec3 f{std::sin(p), 0, std::cos(p)}, g{std::sin(q), 0, std::cos(q)}; const float k = std::fabs(dot2(f, g)), sn = std::sqrt(std::max(0.0f, 1.0f - k * k));
            // One body into another by more than a few centimetres of wing mirror.
            if (d.length() < 1.2f && std::fabs(dot2(d, f)) < a.length * 0.5f + k * b.length * 0.5f + sn * halfWidth(b) - 0.05f && std::fabs(dot2(d, kerbOf(f))) < halfWidth(a) + k * halfWidth(b) + sn * b.length * 0.5f - 0.05f && std::fabs(dot2(d, g)) < b.length * 0.5f + k * a.length * 0.5f + sn * halfWidth(a) - 0.05f && std::fabs(dot2(d, kerbOf(g))) < halfWidth(b) + k * halfWidth(a) + sn * a.length * 0.5f - 0.05f) ++n;
        }
    return n;
}

} // namespace cityscape
