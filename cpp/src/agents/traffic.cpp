#include "agents/traffic.h"
#include "math/scale.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

constexpr float kLane = 0.17f;          // left of the centre line
constexpr float kIsland = 0.385f;        // how far out traffic circles a roundabout
constexpr float kGap = 0.09f;           // left between bumpers in a queue
constexpr float kBrake = 2.2f;

Vec3 centreOf(Coord c) { return {float(c.x) + 0.5f, 0.0f, float(c.z) + 0.5f}; }
Vec3 dirOf(Coord a, Coord b) { return {float(b.x - a.x), 0.0f, float(b.z - a.z)}; }
Vec3 leftOf(const Vec3& d) { return {d.z, 0.0f, -d.x}; }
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
        const float side = dot2(leftOf(in), out); if (side > 0.5f) continue;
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

Vec3 Traffic::lanePoint(const RoadNetwork& roads, const std::vector<Coord>& path, float s, float lane) {
    const int n = int(path.size());
    if (n == 0) return {};
    if (n == 1) return centreOf(path[0]);
    const int k = std::clamp(int(std::floor(s + 0.5f)), 0, n - 1);
    const float t = s + 0.5f - float(k);
    const Vec3 in  = k > 0     ? dirOf(path[size_t(k - 1)], path[size_t(k)]) : dirOf(path[0], path[1]);
    const Vec3 out = k < n - 1 ? dirOf(path[size_t(k)], path[size_t(k + 1)]) : in;
    const Vec3 c = centreOf(path[size_t(k)]);
    const Vec3 enter = c - in * 0.5f + leftOf(in) * lane, leave = c + out * 0.5f + leftOf(out) * lane;
    const float turn = in.x * out.z - in.z * out.x;       // not zero on a corner

    // First exit off a roundabout is just a left turn.
    if (roads.isRoundabout(path[size_t(k)]) && dot2(leftOf(in), out) < 0.5f) {
        // Clockwise from where we came in to where we go out, seen from above.
        const Vec3 a = enter - c, b = leave - c;
        float a0 = std::atan2(a.z, a.x), a1 = std::atan2(b.z, b.x);
        // Which way round is clockwise follows from which side we drive on.
        while (a1 < a0) a1 += kTwoPi;
        const float u = clampf((t - 0.18f) / 0.64f, 0.0f, 1.0f);
        const float ang = lerpf(a0, a1, u);
        const Vec3 ring = c + Vec3{std::cos(ang), 0.0f, std::sin(ang)} * kIsland;
        if (t < 0.18f) { const float m = clampf(t / 0.18f, -2.0f, 1.0f); return m < 0.0f ? enter + in * t : enter + (ring - enter) * m; }
        if (t > 0.82f) { const float m = (t - 0.82f) / 0.18f; return m > 1.0f ? leave + out * (t - 1.0f) : ring + (leave - ring) * m; }
        return ring;
    }
    if (std::fabs(turn) < 0.5f) {
        // Where cars are parked down one side, both ways move over and sit closer together.
        const Coord here = path[size_t(k)]; const int kept = roads.parkSide(here); if (kept == 0) return enter + in * t;
        const auto same = [&](int j) { const Coord by{here.x + int(std::lround(in.x)) * j, here.z + int(std::lround(in.z)) * j}; return roads.parkSide(by) == kept ? 1.0f : 0.0f; };
        const float over = t < 0.5f ? lerpf(same(-1), 1.0f, smoothstepf(0.0f, 0.5f, t)) : lerpf(1.0f, same(1), smoothstepf(0.5f, 1.0f, t));
        const Vec3 away = std::fabs(in.x) > 0.5f ? Vec3{0, 0, -float(kept)} : Vec3{-float(kept), 0, 0};
        return c + in * (t - 0.5f) + leftOf(in) * lerpf(lane, clampf(lane, -0.128f, 0.128f), over) + away * (0.105f * over);
    }
    // A curve that leaves along `in` and arrives along `out`.
    const Vec3 corner = c + leftOf(in) * lane + leftOf(out) * lane;
    const Vec3 p = enter + (corner - enter) * t, q = corner + (leave - corner) * t;
    return p + (q - p) * t;
}

// Nobody drives a line with corners in it. This is the lane with its joins drawn
// out, so the wheel is turned in and let back gradually.
Vec3 Traffic::ride(const RoadNetwork& roads, const std::vector<Coord>& path, float s) {
    static constexpr float kShare[] = {0.06f, 0.24f, 0.40f, 0.24f, 0.06f};
    Vec3 p{}; for (int i = 0; i < 5; ++i) p += lanePoint(roads, path, s + float(i - 2) * 0.13f) * kShare[i]; return p;
}

Traffic::Light Traffic::lightAt(const RoadNetwork& roads, Coord c, bool northSouth, float clock) {
    const RoadNetwork::Control plan = roads.controlAt(c);
    const float round = plan.length == 1 ? 9.0f : plan.length == 2 ? 20.0f : 13.0f, share = plan.favour == 1 ? 0.33f : plan.favour == 2 ? 0.67f : 0.5f;
    float t = std::fmod(clock + float((c.x * 7 + c.z * 13) % 13), round);
    // One way first, then the other, with everybody stopped in between.
    const float mine = round * (northSouth ? share : 1.0f - share);
    if (!northSouth) t = std::fmod(t + round * (1.0f - share), round);
    if (t < mine - 1.8f)   return Light::Green;
    if (t < mine - 0.9f)   return Light::Amber;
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
            if (!roads.isDrivable(c)) { car.path.clear(); break; }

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
    for (Car& c : cars_) if (!c.leaving && c.line < 0 && ++have[sort(c)] > want[sort(c)]) c.leaving = true;
    for (int k = 0; k < 3; ++k)
        for (int i = have[k]; i < want[k]; ++i) {
            Car c = make(plan);
            c.id = nextId_++;
            if (k == 1) { c.kind = VehicleKind::Bus; c.tows = VehicleKind::Count; }
            if (k == 2) { c.kind = VehicleKind::SchoolBus; c.tows = VehicleKind::Count; }
            c.variant = rng_.range(0, kVariants);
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
            const size_t keep = std::min<size_t>(car.path.size(), 6);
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
    for (const Car& c : cars_) if (c.path.size() >= 2 && c.size > 0.5f) out.push_back({c.id, c.kind, c.line, c.at, c.heading, c.speed});
    return out;
}
int Traffic::lorriesWhereBanned() const {
    int n = 0;
    for (const Car& c : cars_) if (districts_ && isLorry(c.kind) && c.path.size() >= 2) n += districts_->has({int(c.at.x), int(c.at.z)}, Policy::NoLorries);
    return n;
}

void Traffic::detour(const RoadNetwork& roads, Car& car) {
    // The next junction not yet entered is the last tile that is kept.
    size_t k = size_t(car.s + car.length * 0.5f + 0.5f) + 1;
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

float Traffic::room(const RoadNetwork& roads, size_t self) const {
    const Car& me = cars_[self];
    const int n = int(me.path.size());
    const float front = me.s + me.length * 0.5f;
    float clear = float(n) - 1.0f - front + 0.4f;
    // Anybody on a crossing in front of us.
    if (!walkers_.empty() && me.size > 0.5f) {
        const float a = me.heading * kDeg2Rad; const Vec3 f{std::sin(a), 0.0f, std::cos(a)};
        for (const Vec3& w : walkers_) {
            const Vec3 d{w.x - me.at.x, 0.0f, w.z - me.at.z}; const float along = d.x * f.x + d.z * f.z - me.length * 0.5f, across = d.x * f.z - d.z * f.x;
            if (along > -0.02f && along < 1.1f && std::fabs(across) < 0.22f && std::fabs(w.y - me.at.y) < 0.4f) clear = std::min(clear, along - 0.10f);
        }
    }
    const int first = std::clamp(int(std::floor(me.s + 0.5f)), 0, n - 1);

    for (int k = first; k < std::min(n, first + 4); ++k) {
        const Coord c = me.path[size_t(k)];
        const Vec3 in  = k > 0     ? dirOf(me.path[size_t(k - 1)], c) : dirOf(me.path[0], me.path[1]);
        const Vec3 out = k < n - 1 ? dirOf(c, me.path[size_t(k + 1)]) : in;
        const bool junction = waysOf(roads.maskAt(c)) >= 3, island = roads.isRoundabout(c);
        const float line = float(k) - 0.5f - (junction ? 0.115f : 0.05f);           // where to stop short of this tile, and clear of the crossing
        const bool before = front <= line + 0.12f;

        if (k > first && before && roads.isCrossingShut(c)) { clear = std::min(clear, line - front); break; }
        if ((junction || roads.rails().has(c)) && k > first && before) {
            bool hold = false, patient = true;
            if (roads.isSignalised(c)) {
                const Light l = lightAt(roads, c, std::fabs(in.z) > 0.5f, clock_);
                const float stop = me.speed * me.speed / (2.0f * kBrake);
                hold = l == Light::Red || l == Light::RedAmber || (l == Light::Amber && line - front > stop);
                patient = !hold;                               // a red light is a red light
            }
            const auto it = byTile_.find(key(c));
            if (!hold && it != byTile_.end())
                for (int i : it->second) {
                    if (size_t(i) == self) continue;
                    const Car& o = cars_[size_t(i)];
                    const float a = o.heading * kDeg2Rad;
                    const Vec3 od{std::sin(a), 0.0f, std::cos(a)};
                    if (island) {
                        // Give way to anyone about to come past the entry.
                        const Vec3 enter = centreOf(c) - in * 0.5f + leftOf(in) * kLane;
                        const Vec3 d{o.at.x - enter.x, 0.0f, o.at.z - enter.z};
                        if (d.length() < 0.5f && dot2(od, in) < 0.8f) hold = true;
                    } else if (std::fabs(dot2(od, in)) < 0.75f) hold = true;      // crossing us
                    else if (dot2(od, in) < 0.0f && in.x * out.z - in.z * out.x != 0.0f && dot2(leftOf(in), out) < 0.0f)
                        hold = true;                           // turning across what is coming
                }
            // Do not enter if there is nowhere to go on the far side.
            if (!hold && k + 1 < n) {
                const auto far = byTile_.find(key(me.path[size_t(k + 1)]));
                if (far != byTile_.end())
                    for (int i : far->second) {
                        const Car& o = cars_[size_t(i)];
                        const float a = o.heading * kDeg2Rad;
                        if (size_t(i) == self || o.speed > 0.35f || std::sin(a) * out.x + std::cos(a) * out.z < 0.5f) continue;
                        const float along = dot2(o.at - centreOf(me.path[size_t(k + 1)]), out) + 0.5f;
                        const float tail = o.length * 0.5f + (o.tows != VehicleKind::Count ? vehiclemesh::length(o.tows) : 0.0f);
                        if (along - tail < me.length * 0.6f) hold = true;
                    }
            }
            if (hold && (!patient || me.waiting < 5.0f + float(self % 5))) { clear = std::min(clear, line - front); break; }
        }

        // Whoever is in front.
        const auto it = byTile_.find(key(c));
        if (it == byTile_.end()) continue;
        for (int i : it->second) {
            if (size_t(i) == self) continue;
            const Car& o = cars_[size_t(i)];
            const float a = o.heading * kDeg2Rad;
            const Vec3 od{std::sin(a), 0.0f, std::cos(a)}, way = k == first && me.s > float(k) ? out : in;
            if (std::max(dot2(od, in), dot2(od, out)) < 0.6f && !island) continue;
            // Where it is along our own line, found by stepping along it.
            float best = 1.0e9f, at = 0.0f;
            for (int q = 0; q <= 8; ++q) {
                const float s = float(k) - 0.5f + float(q) / 8.0f;
                const Vec3 p = lanePoint(roads, me.path, s);
                const float d = (p.x - o.at.x) * (p.x - o.at.x) + (p.z - o.at.z) * (p.z - o.at.z);
                if (d < best) { best = d; at = s; }
            }
            (void)way;
            if (best > 0.024f || at <= me.s) continue;
            // Two abreast at the same spot: the lower number goes first.
            if (at - me.s < 0.05f && self < size_t(i)) continue;
            const float behind = o.length * 0.5f + (o.tows != VehicleKind::Count ? vehiclemesh::length(o.tows) + 0.02f : 0.0f);
            clear = std::min(clear, at - behind - kGap - front);
        }
    }
    return clear;
}

void Traffic::update(const RoadNetwork& roads, float dt) {
    clock_ += dt;
    if (clock_ > 13000.0f) clock_ -= 13000.0f;
    byTile_.clear();
    for (size_t i = 0; i < cars_.size(); ++i) {
        const Car& c = cars_[i];
        if (c.path.size() < 2) continue;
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

    worstSlide_ = 0.0f;
    for (size_t i = 0; i < cars_.size(); ++i) {
        Car& c = cars_[i];
        if (c.path.size() < 2) {
            c.retry -= dt;
            if (c.line >= 0) { if (c.retry <= 0.0f && !c.leaving && !nextLeg(roads, c)) c.retry = 0.7f; }
            else if (c.retry <= 0.0f && !c.leaving && !route(roads, c, true)) c.retry = rng_.range(0.4f, 2.0f);
            if (c.path.size() < 2) continue;
        }
        c.size = std::clamp(c.size + (c.leaving ? -dt : dt) * 2.5f, 0.0f, 1.0f);
        const float end = float(c.path.size()) - 1.0f;
        if (c.line >= 0) {
            // Doors open for a while at every stop.
            if (c.s > end - 0.75f && c.speed < 0.08f && !c.leaving) { c.dwell += dt; c.fed = 0.0f; if (c.dwell > 2.6f && !nextLeg(roads, c)) continue; }
        } else if (c.s > end - 1.6f && !c.leaving && !route(roads, c, false)) {
            // Journey's end somewhere it cannot turn: it parks, and somebody
            // else sets out from another street.
            if (c.s > end - 0.7f) { c.path.clear(); c.retry = rng_.range(0.2f, 1.5f); continue; }
        }

        const float clear = room(roads, i);
        // Ease off for a corner, starting well before it, and only as much as it needs.
        const int k = std::clamp(int(std::floor(c.s + 0.75f)), 1, int(c.path.size()) - 2);
        const bool bend = c.path.size() > 2 && dirOf(c.path[size_t(k - 1)], c.path[size_t(k)]).x != dirOf(c.path[size_t(k)], c.path[size_t(k + 1)]).x;
        float want = c.top; static_cast<void>(bend);
        const bool heavy = c.length > 0.72f || c.tows != VehicleKind::Count; const float grip = heavy ? 0.42f : 0.70f, ease = 1.1f;
        bool corner = false; for (int i = std::max(1, k - 1); i <= std::min(k + 2, int(c.path.size()) - 2) && !corner; ++i) { const Vec3 in = dirOf(c.path[size_t(i - 1)], c.path[size_t(i)]), out = dirOf(c.path[size_t(i)], c.path[size_t(i + 1)]); corner = in.x != out.x || roads.isRoundabout(c.path[size_t(i)]); }
        if (corner) {
            Vec3 a = ride(roads, c.path, c.s - 0.1f), b = ride(roads, c.path, c.s + 0.1f);
            for (float d = 0.3f; d < 2.0f; d += 0.2f) {
                const Vec3 e = ride(roads, c.path, c.s + d), p = b - a, q = e - b; const float l = std::max(0.02f, q.length()), turn = std::fabs(std::atan2(p.x * q.z - p.z * q.x, p.x * q.x + p.z * q.z)) / l;
                const float most = std::max(0.34f, std::sqrt(grip / std::max(0.02f, turn))), off = std::max(0.0f, d - 0.3f); want = std::min(want, std::sqrt(most * most + 2.0f * ease * off)); a = b; b = e;
            }
        }
        want = std::min(want, std::sqrt(2.0f * kBrake * std::max(0.0f, clear)));
        const float before = c.speed, pull = (heavy ? 0.5f : 0.9f) * (1.0f - 0.55f * c.speed / std::max(0.5f, c.top));
        c.push += clampf(clampf((want - c.speed) * 6.0f, -7.0f, pull) - c.push, -30.0f * dt, 5.0f * dt);
        c.speed = std::max(0.0f, want < c.speed ? std::max(want, c.speed + std::min(c.push, 0.0f) * dt) : std::min(want, c.speed + std::max(c.push, 0.0f) * dt)); if (c.speed > std::sqrt(2.0f * kBrake * std::max(0.0f, clear)) * 1.02f) c.speed = std::sqrt(2.0f * kBrake * std::max(0.0f, clear));
        c.nose += (clampf((c.speed - before) / std::max(dt, 1e-3f), -4.0f, 2.0f) * (heavy ? 0.7f : 1.1f) - c.nose) * std::min(1.0f, dt * 5.0f);
        c.waiting = c.speed < 0.05f ? c.waiting + dt : 0.0f;
        c.fed = c.speed < 0.3f ? c.fed + dt : std::max(0.0f, c.fed - dt * 2.0f);
        // Fed up with the queue: try another way from the next junction. If
        // even that is hopeless, they give up on the car altogether.
        if (c.fed > 16.0f && !c.rerouted && c.line < 0) { c.rerouted = true; detour(roads, c); }
        if (c.fed > 45.0f && c.kind != VehicleKind::Bus && c.kind != VehicleKind::SchoolBus) c.leaving = true;
        if (c.fed <= 0.0f) c.rerouted = false;
        const Vec3 was = c.at;
        c.s += std::min(c.speed * dt, std::max(0.0f, clear));

        // Both ends of the wheelbase sit on the lane.
        const float axle = axleOn(roads, c.path, c.s, c.length * 0.32f);
        const Vec3 f = ride(roads, c.path, c.s + axle), b = ride(roads, c.path, c.s - axle);
        c.at = (f + b) * 0.5f;
        c.at.y = (roads.surfaceYAt(f.x, f.z) + roads.surfaceYAt(b.x, b.z)) * 0.5f;
        const float faced = c.heading; if ((f - b).length() > 0.02f) c.heading = std::atan2(f.x - b.x, f.z - b.z) * kRad2Deg;
        // Front wheels point along the line ahead of them; the body leans away from the turn.
        const Vec3 g = ride(roads, c.path, c.s + axle + 0.045f), nextTo = g - f; const float fresh = std::fmod(std::atan2(nextTo.x, nextTo.z) * kRad2Deg - c.heading + 900.0f, 360.0f) - 180.0f;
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
    auto place = [&](const Car& c, VehicleKind kind, int variant, float s, float length, bool leads, const Motion& how) {
        const float axle = axleOn(roads, c.path, s, length * 0.32f);
        const Vec3 f = ride(roads, c.path, s + axle), b = ride(roads, c.path, s - axle);
        const float fy = roads.surfaceYAt(f.x, f.z), by = roads.surfaceYAt(b.x, b.z);
        const float flat = std::max(0.01f, Vec3{f.x - b.x, 0.0f, f.z - b.z}.length());
        const Vec3 at{(f.x + b.x) * 0.5f, (fy + by) * 0.5f, (f.z + b.z) * 0.5f};
        emit(kind, variant, at, std::atan2(f.x - b.x, f.z - b.z) * kRad2Deg, std::atan2(fy - by, flat) * kRad2Deg, c.size, leads, how);
    };
    for (const Car& c : cars_) {
        if (c.path.size() < 2 || c.size <= 0.01f) continue;
        place(c, c.kind, c.variant, c.s, c.length, true, {c.steer, c.rolled, c.lean, c.nose});
        if (c.tows == VehicleKind::Count) continue;
        const float l = vehiclemesh::length(c.tows);
        place(c, c.tows, c.towVariant, c.s - c.length * 0.27f - l * 0.42f, l, false, {0.0f, c.rolled, c.lean, 0.0f});
    }
}

void Traffic::eachLamp(const RoadNetwork& roads, const std::function<void(const Vec3&, float, int)>& emit) const {
    for (const Coord& c : signals_)
        for (int d = 0; d < 4; ++d) {
            Vec3 at; float facing;
            if (!roads.signalAt(c, d, at, facing)) continue;
            const Light l = lightAt(roads, c, d >= 2, clock_);
            if (l == Light::Red || l == Light::RedAmber) emit(at, facing, 0);
            if (l == Light::Amber || l == Light::RedAmber) emit(at, facing, 1);
            if (l == Light::Green) emit(at, facing, 2);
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
            if (d.length() < 0.24f) ++n;
        }
    return n;
}

} // namespace cityscape
