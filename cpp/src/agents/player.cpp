#include "mesh/high_street.h"
#include "mesh/vehicle_mesh.h"
#include <tuple>
#include <cctype>
#include "world/region.h"
#include "agents/player.h"
#include "mesh/mini_golf.h"
#include "agents/indoors.h"

#include "mesh/aircraft_mesh.h"
#include "mesh/building_mesh.h"
#include "mesh/military_mesh.h"
#include "mesh/venues.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace cityscape {
namespace {
constexpr int   kCells = 14;                 // to a tile, for bumping into things
constexpr float kStep = 0.09f, kGravity = 2.64f, kBallGravity = 1.9f;
constexpr float kTops[] = {3.6f, 5.5f, 6.5f, 8.5f, 17.0f};       // tiles a second, by Craft
constexpr float kLift[] = {0, 0, 2.6f, 3.6f, 4.2f};              // speed needed to leave the ground

Vec3  facing(float yaw) { const float a = yaw * kDeg2Rad; return {std::sin(a), 0, std::cos(a)}; }
Vec3  rightOf(const Vec3& f) { return {-f.z, 0, f.x}; }
float flat(const Vec3& v) { return std::hypot(v.x, v.z); }
float wrap(float a) { return std::remainder(a, 360.0f); }
float glide(float from, float to, float rate, float dt) { return from + (to - from) * (1.0f - std::exp(-rate * dt)); }
Vec3  footOf(const BuildingInstance& b) { return {float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f}; }
std::string cash(int n) { return "$" + std::to_string(n); }

struct Trade { const char* job; CitizenRole role; bool round; VehicleKind vehicle; const char* doing; int pay; };
// Who you would be if you worked there.
Trade tradeOf(const BuildingDef& d) {
    using A = BuildingArchetype; const std::string& id = d.id;
    if (id == "hospital" || id == "clinic") return {"paramedic", CitizenRole::Medic, true, VehicleKind::Ambulance, "Answer three calls", 24};
    if (id.rfind("police", 0) == 0) return {"police officer", CitizenRole::Officer, true, VehicleKind::PoliceCar, "Answer three calls", 22};
    if (id.rfind("fire", 0) == 0) return {"firefighter", CitizenRole::Firefighter, true, VehicleKind::FireEngine, "Answer three calls", 22};
    if (id == "bus_depot" || id == "train_station") return {"bus driver", CitizenRole::Worker, true, VehicleKind::Bus, "Drive a round of three stops", 20};
    if (d.archetype == A::Shop || d.archetype == A::BigBox || d.archetype == A::Market || d.archetype == A::Warehouse) return {"delivery driver", CitizenRole::Worker, true, VehicleKind::Van, "Deliver three parcels", 18};
    if (d.category == BuildCategory::Farming || d.archetype == A::Barn || d.archetype == A::Farmhouse) return {"farm hand", CitizenRole::Farmer, false, VehicleKind::Tractor, "Plant five rows, in good time", 14};
    if (id == "army_base") return {"soldier", CitizenRole::Soldier, false, VehicleKind::Car, "Five exercises on the parade ground", 20};
    if (id == "naval_yard") return {"sailor", CitizenRole::Sailor, false, VehicleKind::Car, "Five jobs in the dry dock", 20};
    if (id == "air_base" || d.isAirside() || d.isRunway()) return {"ground crew", CitizenRole::Pilot, false, VehicleKind::Car, "Get five aircraft ready", 22};
    if (id == "space_centre") return {"engineer", CitizenRole::Worker, false, VehicleKind::Car, "Run five rocket checks", 30};
    if (d.category == BuildCategory::Education) return {"teacher", CitizenRole::Resident, false, VehicleKind::Car, "Teach five lessons", 20};
    if (d.archetype == A::OfficeBlock || d.archetype == A::CivicHall) return {"clerk", CitizenRole::Resident, false, VehicleKind::Car, "Finish five reports", 20};
    if (d.category == BuildCategory::Industry || d.archetype == A::Factory) return {"machinist", CitizenRole::Worker, false, VehicleKind::Car, "Make five good parts", 18};
    return {"helper", CitizenRole::Worker, false, VehicleKind::Car, "Do five odd jobs", 14};
}
// What can be played there, or Count.
Player::Game gameAt(const BuildingDef& d) {
    using G = Player::Game;
    if (d.id == "stadium" || d.id == "sports_field") return G::Penalties;
    if (d.id == "ice_rink") return G::IceShots;
    if (d.id == "basketball_court") return G::Hoops;
    if (d.id == "american_football") return G::FieldGoals;
    if (d.id == "baseball_park") return G::Batting;
    if (d.id == "golf_course") return G::Golf;
    if (d.id == "tennis_courts") return G::Rally;
    if (d.id == "driving_range") return G::Range;
    if (d.id == "mini_golf") return G::MiniGolf;
    return G::Count;
}
const char* kGameNames[] = {"Penalty shoot-out", "Ice hockey shoot-out", "Free throws", "Field goals", "Batting practice", "A hole of golf", "Tennis rally", "Hit a bucket of balls", "A round of mini golf"};
struct Hole { float tx, tz, gx, gz; };       // the same holes as the course is built with
constexpr Hole kHoles[] = {{-0.30f, 0.40f, -0.43f, 0.02f}, {-0.44f, -0.12f, -0.36f, -0.42f}, {-0.27f, -0.43f, -0.02f, -0.36f}, {0.06f, -0.43f, 0.40f, -0.42f}, {0.45f, -0.30f, 0.42f, 0.06f}, {0.44f, 0.18f, 0.28f, 0.42f}};
}

// --- the shape of things ---------------------------------------------------

Vec3 Player::toLocal(const BuildingInstance& b, const Vec3& p) {
    const float a = float(b.rotation) * 90.0f * kDeg2Rad; const Vec3 d = p - b.worldCentre;
    return {d.x * std::cos(a) - d.z * std::sin(a), d.y, d.x * std::sin(a) + d.z * std::cos(a)};
}
Vec3 Player::toWorld(const BuildingInstance& b, const Vec3& p) {
    const float a = float(b.rotation) * 90.0f * kDeg2Rad;
    return b.worldCentre + Vec3{p.x * std::cos(a) + p.z * std::sin(a), p.y, -p.x * std::sin(a) + p.z * std::cos(a)};
}

// Which parts of a building you bump into and which you can stand on, taken
// from the very mesh that is drawn.
const Player::Shell& Player::shell(const BuildingInstance& b) {
    const uint64_t which = std::hash<std::string>{}(b.def->id) ^ uint64_t(uint32_t(b.seed)) * 1099511628211ull;
    if (const auto it = shells_.find(b.id); it != shells_.end() && shellOf_[b.id] == which) return it->second;
    if (shells_.size() > 220) { shells_.clear(); shellOf_.clear(); }
    MeshBuilder mb; buildingmesh::build(mb, *b.def, b.seed);
    Shell s; s.w = b.def->sizeX * kCells; s.d = b.def->sizeZ * kCells;
    const size_t n = size_t(s.w) * size_t(s.d); s.wall.assign(n, 0); s.tall.assign(n, 0); s.low.assign(n, 0.0f); s.high.assign(n, 0.0f);
    const auto& v = mb.vertices(); const auto& idx = mb.indices(); const float hx = float(b.def->sizeX) * 0.5f, hz = float(b.def->sizeZ) * 0.5f;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const Vec3 p = v[idx[i]].position, q = v[idx[i + 1]].position, r = v[idx[i + 2]].position;
        const float size = std::max({(q - p).length(), (r - q).length(), (p - r).length()}); const int k = std::clamp(int(std::ceil(size / 0.05f)), 1, 260);
        for (int a = 0; a <= k; ++a) for (int c = 0; a + c <= k; ++c) {
            const float u = float(a) / float(k), w = float(c) / float(k); const Vec3 at = p * (1 - u - w) + q * u + r * w;
            const int x = int((at.x + hx) * kCells), z = int((at.z + hz) * kCells); if (x < 0 || z < 0 || x >= s.w || z >= s.d) continue;
            const size_t cell = size_t(z * s.w + x); s.high[cell] = std::max(s.high[cell], at.y);
            if (at.y < kStep) s.low[cell] = std::max(s.low[cell], at.y); else if (at.y < 0.19f) s.wall[cell] = 1;
            if (at.y > 0.17f && at.y < 0.37f) s.tall[cell] = 1;
        }
    }
    shellOf_[b.id] = which; return shells_[b.id] = std::move(s);
}

bool Player::wet(const World& w, const Vec3& p, float& level) {
    const Coord c{int(std::floor(p.x)), int(std::floor(p.z))}; if (!w.grid.inBounds(c)) { level = WorldGrid::kSeaLevel; return true; }
    level = w.grid.getWaterLevel(c); return w.grid.at(c).isWater() && !w.roads.hasRoad(c);
}

float Player::ground(const World& w, const Vec3& p, float feet) {
    const Coord c{int(std::floor(p.x)), int(std::floor(p.z))}; if (!w.grid.inBounds(c)) return WorldGrid::kSeaLevel - 1.0f;
    float y = w.roads.hasRoad(c) ? w.roads.surfaceYAt(p.x, p.z) : w.grid.sampleHeight(p.x, p.z);
    if (const BuildingInstance* b = w.buildings.at(c); b && b->def) {
        const Shell& s = shell(*b); const Vec3 l = toLocal(*b, p); const int x = std::clamp(int((l.x + float(b->def->sizeX) * 0.5f) * kCells), 0, s.w - 1), z = std::clamp(int((l.z + float(b->def->sizeZ) * 0.5f) * kCells), 0, s.d - 1);
        const size_t cell = size_t(z * s.w + x); const float base = b->worldCentre.y; y = std::max(y, base + s.low[cell]);
        if (base + s.high[cell] <= feet + kStep) y = std::max(y, base + s.high[cell]);
    }
    return y;
}

bool Player::blocked(const World& w, const Vec3& p, float feet, float radius) {
    for (int k = 0; k < 5; ++k) {
        const Vec3 q = p + Vec3{k == 1 ? radius : k == 2 ? -radius : 0, 0, k == 3 ? radius : k == 4 ? -radius : 0};
        const BuildingInstance* b = w.buildings.at({int(std::floor(q.x)), int(std::floor(q.z))}); if (!b || !b->def) continue;
        const Shell& s = shell(*b); const Vec3 l = toLocal(*b, q); const int x = int((l.x + float(b->def->sizeX) * 0.5f) * kCells), z = int((l.z + float(b->def->sizeZ) * 0.5f) * kCells);
        if (x < 0 || z < 0 || x >= s.w || z >= s.d) continue; const size_t cell = size_t(z * s.w + x); const float base = b->worldCentre.y;
        if (feet > base + 0.19f ? base + s.high[cell] > feet + kStep : s.wall[cell] != 0) return true;
    }
    return false;
}

// The building you are standing at or in, nearest first.
const BuildingInstance* Player::beside(const World& w) const {
    const BuildingInstance* best = nullptr; float near = 9.0f;
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
        const BuildingInstance* b = w.buildings.at({int(std::floor(at_.x)) + dx, int(std::floor(at_.z)) + dz}); if (!b || !b->def || !b->isComplete()) continue;
        const Vec3 l = toLocal(*b, at_); const float d = std::hypot(std::max(0.0f, std::fabs(l.x) - float(b->def->sizeX) * 0.5f), std::max(0.0f, std::fabs(l.z) - float(b->def->sizeZ) * 0.5f));
        const Vec3 to = b->worldCentre - at_, f{std::sin(face_ * kDeg2Rad), 0, std::cos(face_ * kDeg2Rad)}; const float score = d + 0.3f * (1 - dot(Vec3{to.x, 0, to.z}.normalised(), f)); if (d < 0.75f && score < near) { near = score; best = b; }
    }
    return best;
}
const BuildingInstance* Player::venue(const World& w) const {
    const auto& all = w.buildings.buildings(); return place_ >= 0 && size_t(place_) < all.size() && all[size_t(place_)].def ? &all[size_t(place_)] : nullptr;
}

// --- coming and going -------------------------------------------------------

void Player::enter(World w, const Vec3& near, uint32_t as) {
    if (as) w.city.life.seed = as;
    // The nearest bit of dry street.
    Vec3 best = near; float d = 1e9f; const int cx = int(near.x), cz = int(near.z);
    for (int z = cz - 14; z <= cz + 14; ++z) for (int x = cx - 14; x <= cx + 14; ++x) if (w.roads.hasRoad({x, z}) && !w.roads.isBridge({x, z})) { const float n = std::hypot(float(x) + 0.5f - near.x, float(z) + 0.5f - near.z); if (n < d) { d = n; best = {float(x) + 0.5f, 0, float(z) + 0.5f}; } }
    // Somebody already in the street keeps their exact place.
    at_ = d < 0.8f && as ? near : best; if (!as) at_ += Vec3{0.36f, 0, 0.36f}; if (blocked(w, at_, w.grid.sampleHeight(at_.x, at_.z), 0.05f)) at_ = best;
    at_.y = ground(w, at_, 1e3f > d ? w.grid.sampleHeight(at_.x, at_.z) + 0.1f : 0); mode_ = Mode::Walk; vy_ = 0; pitch_ = -8; standing_ = true; fade_ = 0.6f; parked_.clear(); round_ = false; target_ = {}; call_ = 0; shiftCalls_ = false; role_ = w.city.life.outfit;
    say("Walk with W A S D. Press E at any building to go in.", 6.0f);
}

bool Player::goTo(World w, const std::string& id) {
    const BuildingInstance* best = nullptr; float d = 1e9f;
    for (const BuildingInstance& b : w.buildings.buildings()) if (b.def && b.isComplete() && b.def->id == id) { const float n = flat(b.worldCentre - at_); if (n < d) { d = n; best = &b; } }
    if (!best) return false;
    // Somewhere outside with room to stand: on the street side if there is one.
    const float hx = float(best->def->sizeX) * 0.5f, hz = float(best->def->sizeZ) * 0.5f; float score = -1e9f; Vec3 spot = toWorld(*best, {0, 0, hz + 0.3f}); const Coord door = best->frontDoor;
    for (int side = 0; side < 4; ++side) for (float u = -0.9f; u <= 0.91f; u += 0.15f) {
        const Vec3 l = side == 0 ? Vec3{u * hx, 0, hz + 0.22f} : side == 1 ? Vec3{u * hx, 0, -hz - 0.22f} : side == 2 ? Vec3{hx + 0.22f, 0, u * hz} : Vec3{-hx - 0.22f, 0, u * hz}, out = side < 2 ? Vec3{0, 0, side ? -0.8f : 0.8f} : Vec3{side == 2 ? 0.8f : -0.8f, 0, 0};
        const Vec3 p = toWorld(*best, l), q = toWorld(*best, l + out); const Coord c{int(std::floor(p.x)), int(std::floor(p.z))}, e{int(std::floor(q.x)), int(std::floor(q.z))}; if (!w.grid.inBounds(c) || !w.grid.inBounds(e)) continue; float lv = 0;
        const float v = (w.roads.hasRoad(c) ? 6.0f : 0) + (c == door ? 2.0f : 0) - (w.buildings.at(c) ? 20.0f : 0) - (w.buildings.at(e) ? 8.0f : 0) - (wet(w, p, lv) ? 30.0f : 0) - std::fabs(w.grid.sampleHeight(p.x, p.z) - best->worldCentre.y) * 3 - std::fabs(u); if (v > score) { score = v; spot = p; }
    }
    at_ = spot; const Vec3 to = best->worldCentre - at_; first_ = false;
    at_.y = ground(w, at_, best->worldCentre.y + 0.1f); heading_ = face_ = std::atan2(to.x, to.z) * kRad2Deg; mode_ = Mode::Walk; vy_ = 0; pace_ = 0; standing_ = true; return true;
}

void Player::wakeInHospital(World& w, const std::string& why) {
    parked_.erase(std::remove_if(parked_.begin(), parked_.end(), [](const Ride& r) { return r.craft == Craft::Car && r.speed > 99; }), parked_.end());
    if (!goTo(w, "hospital") && !goTo(w, "clinic")) { const Vec3 here = at_; enter(w, {clampf(here.x, 15, float(w.grid.width()) - 15), 0, clampf(here.z, 15, float(w.grid.depth()) - 15)}); }
    const int bill = std::min(w.city.life.cash, 25); w.city.life.cash -= bill; w.city.life.health = 60; round_ = false; target_ = {}; call_ = 0; shiftCalls_ = false; fade_ = 1.8f; pitch_ = -8; mode_ = Mode::Walk;
    say(why + " The hospital patched you up" + (bill ? " for " + cash(bill) : std::string()) + ".", 6.0f);
}

void Player::pay(World& w, int amount) { Life& me = w.city.life; if (me.owed > 0) { const int back = std::min(me.owed, amount / 4); me.owed -= back; amount -= back; } (me.account ? me.bank : me.cash) += amount; if (amount) cues_.push_back(Cue::Cash); }

// --- each frame -------------------------------------------------------------

void Player::update(World w, const Controls& c, float dt) {
    if (!on()) return;
    dt = std::min(dt, 0.1f); clock_ += dt; fade_ = std::max(0.0f, fade_ - dt); noteFor_ -= dt; view_ = View{};
    sinceTurn_ = std::fabs(c.turn) > 0.01f ? 0.0f : sinceTurn_ + dt;
    cars_ = w.agents.traffic().sightings(); w.agents.parkedNear(at_, 4.0f, cars_);
    if (c.view) first_ = !first_;
    for (Burst& b : bursts_) b.age += dt; bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(), [](const Burst& b) { return b.age > 5.0f; }), bursts_.end());
    Life& me = w.city.life;
    switch (mode_) {
        case Mode::Walk:   walk(w, c, dt); break;
        case Mode::Drive:  motor(w, c, dt); break;
        case Mode::Fly:    pilot(w, c, dt); break;
        case Mode::Inside: inside(w, c); break;
        case Mode::Shift:  shift(w, c, dt); break;
        case Mode::Sport:  sport(w, c, dt); break;
        case Mode::Watch: { heading_ -= c.turn + c.side * 60 * dt; pitch_ = clampf(pitch_ + c.look, -50, 40); const BuildingInstance* b = venue(w); const Matches::Game* g = b ? w.city.matches.at(b->id) : nullptr;
            if (!b || c.use || c.back || !g || !g->on) { mode_ = Mode::Walk; if (b) goTo(w, b->def->id); say(g && g->on ? "You left early." : "The match is over."); }
            else { view_.title = Matches::homeName(g->sport, w.city.name) + " " + std::to_string(g->score[0]) + ", " + Matches::awayName(*g) + " " + std::to_string(g->score[1]); view_.detail = Matches::clockText(*g); view_.prompt = "E  leave your seat"; } break; }
        case Mode::Off: break;
    }
    if (c.warp && round_) at_ = ride_.at = target_;
    if (round_ && (mode_ == Mode::Walk || mode_ == Mode::Drive)) {
        const Vec3 to = target_ - at_; view_.target = true; view_.far = flat(to); view_.bearing = wrap(heading_ - std::atan2(to.x, to.z) * kRad2Deg);
        view_.goal = targetName_ + "  (" + std::to_string(stop_ + 1) + " of " + std::to_string(stops_) + ")";
        if (view_.far < 0.95f && (mode_ == Mode::Walk || std::fabs(ride_.speed) < 1.6f)) { const int due = int((7.0f + earned_) * (1.0f + 0.2f * float(me.skill))); pay(w, due); hits_ += due; if (++stop_ >= stops_) finishShift(w, 1.0f); else { nextStop(w); say("That's one. " + cash(due) + " earned. On to the next.", 3.5f); } }
    }
    onCall(w, dt);
    if (me.health <= 0.5f && mode_ != Mode::Inside) wakeInHospital(w, "You were hurt.");
    describe(w); place(w, dt);
}

void Player::walk(World& w, const Controls& c, float dt) {
    Life& me = w.city.life; me.pass(dt);
    heading_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -60, 50);
    const Vec3 f = facing(heading_), r = rightOf(f); Vec3 go = f * c.ahead + r * c.side; const float n = go.length(); if (n > 1) go = go / n;
    float level = 0; const bool water = wet(w, at_, level); swimming_ = water && at_.y < level + 0.05f && level - w.grid.sampleHeight(at_.x, at_.z) > 0.12f;
    const bool run = c.run && me.energy > 3 && n > 0.1f; const float want = n > 0.05f ? (swimming_ ? 0.35f : run ? 1.35f : 0.42f) : 0.0f;
    pace_ = glide(pace_, want, 9, dt); me.energy = clampf(me.energy + (run ? -3.2f : n < 0.05f ? 1.6f : 0.4f) * dt, 0, 100);
    if (n > 0.05f) { const float to = std::atan2(go.x, go.z) * kRad2Deg; face_ += wrap(to - face_) * std::min(1.0f, dt * 11); }
    const Vec3 step = (n > 0.05f ? go : facing(face_)) * (pace_ * dt); const Vec3 was = at_;
    // Slide along whatever is in the way.
    const auto open = [&](const Vec3& p) { return p.x > 1 && p.z > 1 && p.x < float(w.grid.width()) - 1 && p.z < float(w.grid.depth()) - 1 && !blocked(w, p, at_.y, 0.028f) && (swimming_ || !standing_ || ground(w, p, at_.y) < at_.y + 0.14f); };
    // Nor through a car that is standing still.
    const auto metal = [&](const Vec3& p) { for (const auto& v : cars_) { const Vec3 d = p - v.at, vf = facing(v.heading); if (v.speed < 0.1f && d.y < 0.08f && d.y > -0.3f && std::fabs(dot(d, rightOf(vf))) < (vehiclemesh::length(v.kind) > 0.72f ? 0.165f : 0.125f) && std::fabs(dot(d, vf)) < vehiclemesh::length(v.kind) * 0.5f + 0.022f) return true; } return false; };
    const bool wedged = metal(at_); const auto may = [&](const Vec3& p) { return open(p) && (wedged || !metal(p)); };
    if (blocked(w, at_, at_.y, 0.0f)) at_ += step;                   // somehow inside: let them out
    else if (may(at_ + step)) at_ += step; else if (may(at_ + Vec3{step.x, 0, 0})) at_.x += step.x; else if (may(at_ + Vec3{0, 0, step.z})) at_.z += step.z; else pace_ *= 0.4f;
    if (const Vec3 room = w.agents.makeRoom(at_, 0.036f); may(room)) at_ = room;             // round people, not through them
    stride_ += flat(at_ - was) / (pace_ > 0.6f ? citizenmesh::kRunStride * (0.8f + pace_ * 0.33f) : citizenmesh::kStride * (motion::ready() ? motion::reach(citizenmesh::gaitOf(int32_t(seed_ & 0x7FFFFFFF), citizenmesh::self(seed_, sex_))) : 0.8f + pace_ * 0.8f));
    static_cast<void>(c.up);
    if (swimming_) { at_.y = glide(at_.y, level - 0.10f, 6, dt); vy_ = 0; standing_ = true; me.energy = std::max(0.0f, me.energy - (n > 0.1f ? 0.6f : 0) * dt); }
    else {
        const float floor = ground(w, at_, at_.y);
        if (standing_ && c.jump) { vy_ = 0.81f; standing_ = false; }
        if (standing_ && at_.y - floor < 0.10f) { at_.y = glide(at_.y, floor, 18, dt); vy_ = 0; }
        else { standing_ = false; vy_ -= kGravity * dt; at_.y += vy_ * dt; if (at_.y <= floor) { at_.y = floor; if (vy_ < -2.0f) { me.health -= (-vy_ - 2.0f) * 53; say("That hurt."); cues_.push_back(Cue::Miss); } else if (vy_ < -0.48f) cues_.push_back(Cue::Step); vy_ = 0; standing_ = true; }
            if (water && at_.y < level) { cues_.push_back(Cue::Splash); at_.y = level - 0.10f; standing_ = true; vy_ = 0; } }
        const int beat = int(stride_ * 2); static int last = 0; if (beat != last && pace_ > 0.3f && standing_) cues_.push_back(Cue::Step); last = beat;
    }
    // Traffic brakes for nobody who steps straight out.
    for (const auto& v : cars_) { const Vec3 d = at_ - v.at; const Vec3 vf = facing(v.heading); const float along = dot(d, vf), across = dot(d, rightOf(vf)); if (v.speed > 0.4f && std::fabs(d.y) < 0.4f && std::fabs(across) < 0.12f && std::fabs(along) < vehiclemesh::length(v.kind) * 0.5f + 0.06f) { const Vec3 out = at_ + rightOf(vf) * (across >= 0 ? 0.13f : -0.13f); if (!blocked(w, out, at_.y, 0.04f)) at_ = out; me.health -= 6; say("Look out for traffic!"); cues_.push_back(Cue::Horn); break; } }
    // Bad weather for a stroll.
    if (const Disasters& d = w.city.disasters; d.raging() && (d.kind == Calamity::Tornado || d.kind == Calamity::Wildfire) && flat(d.at - at_) < 4.0f) { me.health -= 14 * dt; say("Get away from here!"); }

    // What is within reach.
    const Ride* near = nullptr; float best = 0.5f; for (const Ride& p : parked_) if (const float d = flat(p.at - at_) - (p.craft == Craft::Airliner ? 0.9f : p.craft == Craft::Jet ? 0.5f : 0.1f); d < best && std::fabs(p.at.y - at_.y) < 1.0f) { best = d; near = &p; }
    uint32_t car = 0; const char* carName = "car"; if (!near) for (const auto& v : cars_) if (const float d = flat(v.at - at_); d < 0.42f && d < best && v.line < 0 && v.kind != VehicleKind::TractorUnit) { best = d; car = v.id; carName = v.kind == VehicleKind::Bus || v.kind == VehicleKind::SchoolBus ? "bus" : v.kind == VehicleKind::Motorbike ? "motorbike" : v.kind == VehicleKind::Tractor ? "tractor" : v.kind == VehicleKind::Car || v.kind == VehicleKind::Hatchback || v.kind == VehicleKind::Estate || v.kind == VehicleKind::Suv || v.kind == VehicleKind::Sports || v.kind == VehicleKind::Taxi || v.kind == VehicleKind::PoliceCar ? "car" : "vehicle"; }
    const BuildingInstance* b = beside(w);
    if (!near) for (const BuildingInstance& s : w.buildings.buildings()) { if (!s.def || !s.isComplete() || flat(s.worldCentre - at_) > 6.0f) continue; for (const Vec3& p : highstreet::cashMachines(*s.def, s.seed)) if (flat(toWorld(s, p + Vec3{0, 0, 0.11f}) - at_) < 0.15f) { view_.prompt = "E  use the cash machine"; if (c.use) { place_ = -1; cashMachine(w); } return; } }
    if (near) { view_.prompt = "E  get in"; if (c.use) { ride_ = *near; parked_.erase(parked_.begin() + (near - parked_.data())); mode_ = ride_.craft == Craft::Car ? Mode::Drive : Mode::Fly; heading_ = ride_.yaw; pitch_ = -8; cues_.push_back(Cue::Door); return; } }
    else if (car) { view_.prompt = std::string("E  borrow this ") + carName; if (c.use) { VehicleKind k; int variant = 0; Vec3 at{}; float yaw = 0; for (const auto& v : cars_) if (v.id == car) { at = v.at; yaw = v.heading; } if (w.agents.takeVehicle(car, k, variant)) { ride_ = {}; ride_.kind = k; ride_.variant = variant; ride_.at = at; ride_.yaw = heading_ = yaw; mode_ = Mode::Drive; pitch_ = -8; cues_.push_back(Cue::Door); say("W and S to drive, A and D to steer, E to get out.", 5); } return; } }
    else if (b) { view_.prompt = "E  " + b->def->displayName; if (c.use) { openDoor(w, *b); return; } }
    if (c.car && !swimming_) drive(w, VehicleKind::Hatchback, int(me.seed % 5u));
}

// --- at the wheel -----------------------------------------------------------

void Player::drive(World w, VehicleKind kind, int variant) {
    Vec3 best = at_; float d = 1e9f; Coord on{}; const int cx = int(at_.x), cz = int(at_.z);
    for (int z = cz - 6; z <= cz + 6; ++z) for (int x = cx - 6; x <= cx + 6; ++x) if (w.roads.hasRoad({x, z})) { const float n = std::hypot(float(x) + 0.5f - at_.x, float(z) + 0.5f - at_.z); if (n < d) { d = n; best = {float(x) + 0.5f, 0, float(z) + 0.5f}; on = {x, z}; } }
    if (d > 99) { say("There is no road near enough."); return; }
    const bool alongX = w.roads.hasRoad({on.x + 1, on.z}) || w.roads.hasRoad({on.x - 1, on.z}), alongZ = w.roads.hasRoad({on.x, on.z + 1}) || w.roads.hasRoad({on.x, on.z - 1});
    float yaw = alongX && !alongZ ? 90.0f : alongZ && !alongX ? 0.0f : std::fabs(facing(heading_).x) > 0.7f ? 90.0f : 0.0f; if (dot(facing(yaw), facing(heading_)) < 0) yaw += 180;
    // Not at a dead end, though: point it the way out.
    const auto clear = [&](float y) { int n = 0; for (int i = 1; i <= 3; ++i) { const Vec3 p = best + facing(y) * float(i); if (!w.roads.hasRoad({int(std::floor(p.x)), int(std::floor(p.z))})) break; ++n; } return n; };
    if (clear(yaw) < 2 && clear(yaw + 180) > clear(yaw)) yaw += 180;
    ride_ = {}; ride_.kind = kind; ride_.variant = variant; ride_.yaw = heading_ = yaw; ride_.at = best + rightOf(facing(yaw)) * (0.17f * region::side()); ride_.at.y = w.roads.surfaceYAt(best.x, best.z); at_ = ride_.at; mode_ = Mode::Drive; pitch_ = -8;
    cues_.push_back(Cue::Door); say("W and S to drive, A and D to steer, E to get out.", 5);
}

void Player::motor(World& w, const Controls& c, float dt) {
    Ride& r = ride_; const bool onRoad = w.roads.hasRoad({int(std::floor(r.at.x)), int(std::floor(r.at.z))});
    const bool heavy = vehiclemesh::length(r.kind) > 0.72f; const Trouble service = serviceOf(r.kind); const float top = (r.kind == VehicleKind::Sports || r.kind == VehicleKind::Motorbike ? 4.8f : service == Trouble::Crime ? 4.6f : service != Trouble::Count ? 3.5f : heavy ? 2.9f : kTops[0]) * (onRoad ? 1.0f : 0.5f);
    const int32_t built = vehiclemesh::seedOf(r.kind, r.variant); const bool plug = vehiclemesh::electric(r.kind, built), quick = vehiclemesh::sporty(r.kind, built);
    const float want = c.ahead > 0 ? top * (quick && r.kind != VehicleKind::Sports ? 1.12f : 1.0f) * c.ahead : c.ahead < 0 ? (r.speed > 0.2f ? 0.0f : -1.0f) : 0.0f;
    const float hold = 1.0f - 0.72f * std::max(w.city.skies.ice, w.city.skies.snow * 0.55f);      // how well the tyres grip
    r.speed = glide(r.speed, want, c.ahead < 0 && r.speed > 0 ? 4.5f * hold : c.ahead == 0 ? 1.1f : plug ? 1.7f : quick ? 1.35f : 1.0f, dt); if (c.up || c.held) r.speed = glide(r.speed, 0, 5 * hold, dt);
    if (service != Trouble::Count && c.siren) { r.siren = !r.siren; cues_.push_back(Cue::Door); if (r.siren) say("Siren on. Keep to the middle and they will move over.", 3); }
    r.still = std::fabs(r.speed) < 0.08f ? r.still + dt : 0.0f;
    // With the siren going and your hands off the wheel, it holds the middle of a straight road.
    if (const Coord on{int(std::floor(r.at.x)), int(std::floor(r.at.z))}; r.siren && std::fabs(c.side) < 0.05f && r.speed > 0.4f && onRoad && !w.roads.isJunction(on) && !w.roads.isRoundabout(on)) {
        const uint8_t mask = w.roads.maskAt(on); const float axis = std::round(r.yaw / 90.0f) * 90.0f; const bool x = std::fabs(facing(axis).x) > 0.5f;
        if (mask == (x ? 0x3 : 0xC) && std::fabs(wrap(r.yaw - axis)) < 16.0f) { const Vec3 a = facing(axis); const float off = dot(r.at - Vec3{float(on.x) + 0.5f, r.at.y, float(on.z) + 0.5f}, rightOf(a)); r.yaw += wrap(axis + clampf(off * 95.0f, -9.0f, 9.0f) - r.yaw) * std::min(1.0f, dt * 2.6f); }
    }
    // The front wheels swing round and the car follows them, less sharply the faster it goes.
    const float base = vehiclemesh::length(r.kind) * 0.62f, most = std::min(36.0f, std::atan(3.4f * base / std::max(0.2f, r.speed * r.speed)) * kRad2Deg); r.steer = glide(r.steer, c.side * most, (std::fabs(c.side) > 0.05f ? 4.5f : 7.0f) * hold, dt);
    const float swing = r.speed * std::tan(r.steer * kDeg2Rad) / base; r.yaw -= swing * kRad2Deg * dt;
    r.roll = glide(r.roll, -swing * r.speed * (r.kind == VehicleKind::Motorbike ? -7.0f : heavy ? 1.5f : 1.1f), 5, dt); r.nose = glide(r.nose, clampf((want - r.speed) * 0.7f, -3.5f, 2.2f) * clampf(std::fabs(r.speed) + std::fabs(want), 0, 1), 4, dt);
    r.rolled += r.speed * dt;
    const Vec3 f = facing(r.yaw); const float half = vehiclemesh::length(r.kind) * 0.5f; Vec3 next = r.at + f * (r.speed * dt); const float ahead = r.speed >= 0 ? half : -half; const Vec3 nose = next + f * ahead;
    float level = 0; bool stop = false;
    if (nose.x < 1 || nose.z < 1 || nose.x > float(w.grid.width()) - 1 || nose.z > float(w.grid.depth()) - 1 || (wet(w, nose, level) && level > w.grid.sampleHeight(nose.x, nose.z) + 0.02f)) stop = true;
    if (blocked(w, nose, r.at.y, 0.06f) || std::fabs(ground(w, nose, r.at.y + 0.1f) - r.at.y) > 0.55f + std::fabs(r.speed) * 0.02f) stop = true;
    for (const auto& v : cars_) if (const Vec3 d = v.at - nose, vf = facing(v.heading); std::fabs(d.y) < 0.5f && std::fabs(dot(d, rightOf(vf))) < (half > 0.36f ? 0.230f : 0.195f) + (vehiclemesh::length(v.kind) > 0.72f ? 0.035f : 0.0f) && std::fabs(dot(d, vf)) < vehiclemesh::length(v.kind) * 0.5f + 0.045f && dot(d, f) * ahead > 0) stop = true;
    // The island in a roundabout is solid. Clip it and the car is turned aside;
    // meet it square on and it stops.
    if (const Coord here{int(std::floor(nose.x)), int(std::floor(nose.z))}; !stop && w.roads.isRoundabout(here)) {
        const Vec3 mid{float(here.x) + 0.5f, nose.y, float(here.z) + 0.5f}, d = nose - mid; const float room = RoadNetwork::kRoundaboutRadius + 0.07f, off = dot(d, rightOf(f));
        if (flat(d) < room) { if (std::fabs(off) < 0.05f) stop = dot(d, f) * ahead < 0; else { next += rightOf(f) * ((off > 0 ? 1.0f : -1.0f) * std::min(room - flat(d), 2.2f * dt)); r.speed = glide(r.speed, 0, 3, dt); } }
    }
    // The car will not run anybody down, however you drive.
    for (int i = 0; i < w.agents.personCount(); ++i) { const Vec3 d0 = Vec3{0, 0, 0}; (void)d0; const AgentManager::Person p = w.agents.person(i); if (!p.valid) continue; const Vec3 d = p.at - r.at; const float along = dot(d, f) * (r.speed >= 0 ? 1.0f : -1.0f); if (along > 0 && along < half + 0.09f + std::fabs(r.speed) * 0.16f && std::fabs(dot(d, rightOf(f))) < 0.10f) { r.speed = glide(r.speed, 0, 16, dt); if (along < half + 0.07f) stop = true; } }
    if (stop) { if (std::fabs(r.speed) > 1.2f) cues_.push_back(Cue::Miss); r.speed *= -0.15f; } else r.at = next;
    const float fy = ground(w, r.at + f * (half * 0.7f), r.at.y + 0.1f), by = ground(w, r.at - f * (half * 0.7f), r.at.y + 0.1f); r.at.y = glide(r.at.y, (fy + by) * 0.5f, 16, dt); r.pitch = glide(r.pitch, std::atan2(fy - by, half * 1.4f) * kRad2Deg, 9, dt);
    at_ = r.at; rev_ = plug ? 0.03f + 0.22f * std::fabs(r.speed) / 4.1f : 0.25f + 0.75f * std::fabs(r.speed) / 4.1f;
    // The camera swings in behind once you stop looking about.
    heading_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -40, 20); if (sinceTurn_ > 0.8f) { heading_ += wrap(r.yaw - heading_) * std::min(1.0f, dt * 3.2f); pitch_ = glide(pitch_, -9, 2, dt); }
    view_.vehicle = true; view_.speed = std::fabs(r.speed) * 8.7f; view_.prompt = std::fabs(r.speed) < 0.6f && !(call_ && r.siren) ? "E  get out" : "";
    if (service != Trouble::Count) { view_.hint = std::string(r.siren ? "Q siren off" : "Q siren") + "   Space brake and horn   V view   E get out"; if (view_.prompt.empty() == false && !r.siren) view_.prompt = "Q  siren     E  get out"; }
    if (c.jump) cues_.push_back(Cue::Horn);
    if (c.use && std::fabs(r.speed) < 0.9f) { r.speed = 0; for (float e : {-1.0f, 1.0f}) { const Vec3 out = r.at + rightOf(f) * (0.17f * e * region::side()); if (!blocked(w, out, r.at.y, 0.04f) || e > 0) { at_ = out; break; } } at_.y = ground(w, at_, r.at.y + 0.05f); parked_.push_back(r); if (parked_.size() > 8) parked_.erase(parked_.begin()); mode_ = Mode::Walk; face_ = heading_; vy_ = 0; standing_ = true; cues_.push_back(Cue::Door); }
}

// --- in the air ---------------------------------------------------------------

bool Player::fly(World w, Craft craft) {
    ride_ = {}; ride_.craft = craft;
    if (craft == Craft::Helicopter) {
        const BuildingInstance* pad = nullptr; float d = 1e9f; for (const BuildingInstance& b : w.buildings.buildings()) if (b.def && b.def->id == "helipad" && flat(b.worldCentre - at_) < d) { d = flat(b.worldCentre - at_); pad = &b; }
        if (pad && d < 12) { ride_.at = pad->worldCentre + Vec3{0, 0.06f, 0}; ride_.yaw = heading_; }
        else { Vec3 on = at_; float n = 1e9f; for (int z = -5; z <= 5; ++z) for (int x = -5; x <= 5; ++x) { const Coord c{int(at_.x) + x, int(at_.z) + z}; if (w.roads.hasRoad(c) && std::hypot(float(x), float(z)) < n) { n = std::hypot(float(x), float(z)); on = {float(c.x) + 0.5f, 0, float(c.z) + 0.5f}; } } ride_.at = on; ride_.at.y = ground(w, on, on.y + 9); ride_.yaw = heading_; }
        say("Space to rise, Shift to come down, W A S D to fly.", 6);
    } else {
        // Lined up at the end of the nearest runway.
        const bool jet = craft == Craft::Jet; const BuildingInstance* strip = nullptr; float d = 1e9f;
        for (int pass = 0; pass < 2 && !strip; ++pass) for (const BuildingInstance& b : w.buildings.buildings()) if (b.def && b.isComplete() && (((b.def->id == "air_base") == (jet && !pass)) && (b.def->isRunway() || b.def->id == "air_base")) && flat(b.worldCentre - at_) < d) { d = flat(b.worldCentre - at_); strip = &b; }
        if (!strip) { say("There is no runway in the city yet."); return false; }
        const Vec3 foot = footOf(*strip); const float z = strip->def->id == "air_base" ? militarymesh::airStripZ(foot) : 0.0f; const Vec3 a = toWorld(*strip, {-foot.x * 0.44f, 0.04f, z}), b = toWorld(*strip, {foot.x * 0.44f, 0.04f, z});
        // Towards lower ground, for a clear way out.
        const auto rise = [&](const Vec3& from, const Vec3& to) { const Vec3 dir = (to - from).normalised(); float most = -9; for (float s = 1; s < 16; s += 1) { const Vec3 p = to + dir * s; const BuildingInstance* o = w.buildings.at({int(std::floor(p.x)), int(std::floor(p.z))}); most = std::max(most, (o && o->def && o != strip ? buildingmesh::estimateHeight(*o->def) + (o->def->id == "space_centre" ? 6.0f : 0.0f) : 0.0f) + w.grid.sampleHeight(clampf(p.x, 0, float(w.grid.width()) - 1), clampf(p.z, 0, float(w.grid.depth()) - 1)) - from.y - s * 0.12f); } return most; };
        const bool swap = rise(b, a) < rise(a, b); const Vec3 from = swap ? b : a, to = swap ? a : b; ride_.home = strip->id; ride_.at = from; ride_.yaw = std::atan2(to.x - from.x, to.z - from.z) * kRad2Deg;
        say(std::string("W opens the throttle. Pull up with Space or the mouse at ") + std::to_string(int(kLift[int(craft)] * 28)) + " mph. A and D to turn.", 8);
    }
    heading_ = ride_.yaw; pitch_ = -8; at_ = ride_.at; mode_ = Mode::Fly; cues_.push_back(Cue::Door); return true;
}

void Player::pilot(World& w, const Controls& c, float dt) {
    Ride& r = ride_; const int k = int(r.craft); const bool heli = r.craft == Craft::Helicopter;
    const float top = kTops[k], need = kLift[k], reach = r.craft == Craft::Airliner ? 1.1f : r.craft == Craft::Jet ? 0.7f : 0.5f;
    Vec3 move{};
    if (heli) {
        r.spin += dt * 1500; r.speed = glide(r.speed, r.airborne ? c.ahead * top * (c.ahead < 0 ? 0.4f : 1.0f) : 0, 0.9f, dt); const float slide = r.airborne ? c.side * 1.0f : 0;
        r.yaw -= (c.side * 62 * dt + c.turn * 0.5f) * (r.airborne ? 1.0f : 0.0f); r.vy = glide(r.vy, c.up ? 2.6f : c.down ? -1.7f : 0.0f, 2.2f, dt);
        r.pitch = glide(r.pitch, -r.speed / top * 17, 3, dt); r.roll = glide(r.roll, slide * (5 + r.speed * 3), 3, dt); move = facing(r.yaw) * r.speed + Vec3{0, r.vy, 0}; rev_ = 0.7f + 0.3f * std::fabs(r.vy) / 2.6f;
        if (c.up) r.airborne = true;
    } else {
        r.throttle = clampf(r.throttle + c.ahead * dt * 0.55f, 0, 1); rev_ = 0.25f + 0.75f * r.throttle; r.spin += dt * (600 + r.throttle * 2600);
        const float pull = clampf(c.look * 0.5f + (c.up ? 1.0f : 0) - (c.down ? 1.0f : 0), -1.6f, 1.6f);
        r.speed += (r.throttle * top - r.speed) * (r.craft == Craft::Jet ? (r.airborne ? 0.42f : 0.30f) : 0.5f) * dt - std::sin(r.pitch * kDeg2Rad) * 1.3f * dt; if (!r.airborne && r.throttle < 0.05f) r.speed = glide(r.speed, 0, 1.6f, dt); r.speed = std::max(0.0f, r.speed);
        const float bank = clampf(c.side + c.turn * 0.25f, -1.2f, 1.2f);
        if (!r.airborne) { r.yaw -= bank * 42 * dt * clampf(r.speed, 0, 1); r.roll = glide(r.roll, 0, 6, dt); r.pitch = r.speed > need * 0.8f ? clampf(r.pitch + pull * 34 * dt, 0, 13) : glide(r.pitch, 0, 4, dt); if (r.speed > need * 1.1f && r.throttle > 0.6f && !c.down) r.pitch = std::min(13.0f, r.pitch + 26 * dt); if (r.speed > need && r.pitch > 3) { r.airborne = true; r.vy = 0; r.air = 0; } }
        else {
            const float most = r.craft == Craft::Jet ? 72.0f : 42.0f; r.roll = glide(r.roll, bank * most, 2.4f, dt); r.pitch = clampf(r.pitch + pull * (r.craft == Craft::Jet ? 58.0f : 38.0f) * dt, -55, 60); if (std::fabs(pull) < 0.05f) r.pitch = glide(r.pitch, 0, 0.45f, dt);
            r.yaw -= std::sin(r.roll * kDeg2Rad) * (r.craft == Craft::Jet ? 66.0f : 50.0f) * dt;
            // Too slow, and the nose drops whether you like it or not.
            const float stall = clampf((need * 0.9f - r.speed) / need, 0, 1); r.pitch -= stall * 60 * dt; r.vy = glide(r.vy, -stall * 3.2f, 2, dt); if (stall > 0.05f) view_.goal = "Too slow. Nose down, throttle up.";
        }
        const float p = r.pitch * kDeg2Rad; move = r.airborne ? facing(r.yaw) * (std::cos(p) * r.speed) + Vec3{0, std::sin(p) * r.speed + r.vy, 0} : facing(r.yaw) * r.speed;
    }
    // On the way out, the plane is helped over whatever stands past the runway.
    if (!heli && r.airborne && (r.air += dt) < 7 && r.throttle > 0.4f) {
        float top = -9; for (float s = 0; s < std::max(3.0f, r.speed * 1.3f); s += 0.4f) { const Vec3 p = r.at + facing(r.yaw) * s; const Coord q{int(std::floor(p.x)), int(std::floor(p.z))}; if (!w.grid.inBounds(q)) break; const BuildingInstance* o = w.buildings.at(q); top = std::max(top, o && o->def && o->id != r.home ? o->worldCentre.y + std::max(1.5f, buildingmesh::estimateHeight(*o->def)) + 0.9f : w.grid.sampleHeight(p.x, p.z) + 0.9f); }
        if (r.at.y < top) { move.y = std::max(move.y, std::min(5.0f, 1.2f + (top - r.at.y) * 1.6f)); r.pitch = glide(r.pitch, std::max(r.pitch, 16.0f), 2.5f, dt); }
    }
    const Vec3 next = r.at + move * dt; bool crash = false, sea = false;
    float level = 0; const bool overWater = wet(w, next, level); const Coord cell{int(std::floor(next.x)), int(std::floor(next.z))}; const bool offMap = !w.grid.inBounds(cell);
    const float floor = offMap ? WorldGrid::kSeaLevel : std::max(ground(w, next, next.y + (r.airborne ? 0.12f : 0.05f)), overWater ? level : -9.0f);
    // Into the side of something.
    if (!offMap && r.airborne) { const Vec3 nose = next + facing(r.yaw) * (reach * (r.speed >= 0 ? 1.0f : -1.0f)); const BuildingInstance* under = w.buildings.at({int(std::floor(nose.x)), int(std::floor(nose.z))}); const bool strip = !heli && under && under->def && (under->id == r.home || under->def->isRunway()); if (!strip && (blocked(w, nose, next.y + 0.1f, 0.12f) || blocked(w, next, next.y + 0.1f, 0.1f))) { if (heli && r.speed < 1.6f) { r.speed *= -0.3f; r.vy = std::max(r.vy, 0.0f); return; } crash = true; } }
    r.at = next;
    if (r.at.y <= floor + 0.001f || !r.airborne) {
        if (r.airborne) {
            sea = overWater || offMap; const float hit = -move.y; const bool level_ = std::fabs(r.roll) < 32 && (heli || r.pitch > -14);
            if (sea || hit > (heli ? 2.4f : 1.5f) || !level_ || (!heli && !offMap && w.grid.slopeAt(cell.x, cell.z) > 0.7f)) crash = true;
            else if (r.vy <= 0 && move.y <= 0.02f) { r.airborne = false; r.vy = 0; r.speed *= heli ? 0.0f : 0.92f; r.pitch = heli ? 0 : std::max(0.0f, r.pitch); cues_.push_back(Cue::Step); if (clock_ > 1) say(heli ? "Down safely." : "Nice landing."); }
        }
        r.at.y = r.airborne && !crash ? std::max(r.at.y, floor) : floor;
        if (!r.airborne && !heli) { if (overWater || offMap) { crash = true; sea = true; } else if (const BuildingInstance* o = w.buildings.at(cell); r.speed > 1 && !(o && o->def && (o->id == r.home || o->def->isRunway())) && blocked(w, r.at + facing(r.yaw) * reach * 0.6f, r.at.y, 0.1f)) { if (r.speed > 2.2f) crash = true; else r.speed = 0; } }
    }
    r.at.y = std::min(r.at.y, 60.0f);
    // Nothing out there but sea: the city calls you back.
    const float out = std::max({-r.at.x, -r.at.z, r.at.x - float(w.grid.width()), r.at.z - float(w.grid.depth())});
    if (out > 18) { const float home = std::atan2(float(w.grid.width()) * 0.5f - r.at.x, float(w.grid.depth()) * 0.5f - r.at.z) * kRad2Deg; r.yaw += wrap(home - r.yaw) * std::min(1.0f, dt * 0.9f); view_.goal = "Turning back towards the city"; }
    at_ = r.at; heading_ += wrap(r.yaw - heading_) * std::min(1.0f, dt * (r.craft == Craft::Jet ? 5.0f : 3.5f)); pitch_ = glide(pitch_, heli ? -14.0f : r.pitch * 0.75f - 7.0f, 3, dt);
    if (crash) { bursts_.push_back({r.at, 0}); cues_.push_back(sea ? Cue::Splash : Cue::Crash); if (!sea) cues_.push_back(Cue::Miss); wakeInHospital(w, sea ? "You came down in the water." : "You crashed."); return; }
    view_.vehicle = view_.flying = true; view_.speed = std::fabs(r.speed) * 28; view_.height = std::max(0.0f, r.at.y - floor) * 16; view_.throttle = r.throttle;
    const bool still = !r.airborne && r.speed < 0.7f; view_.prompt = still ? "E  climb out" : "";
    if (c.use && still) { r.speed = 0; r.throttle = 0; at_ = r.at + rightOf(facing(r.yaw)) * (r.craft == Craft::Airliner ? 0.7f : 0.45f); at_.y = ground(w, at_, r.at.y + 0.1f); parked_.push_back(r); mode_ = Mode::Walk; face_ = heading_; vy_ = 0; standing_ = true; cues_.push_back(Cue::Door); }
}

// --- through a door -------------------------------------------------------------

void Player::comeOut(World w, int to) { mode_ = Mode::Walk; pace_ = 0; heading_ = face_ + 180.0f; cues_.push_back(Cue::Door); if (to == 1) work(w); if (to == 2) choose(w, kTake); if (to == 3) choose(w, kHeli); if (to == 4) choose(w, kLight); if (to == 5) choose(w, kAirliner); }

void Player::openDoor(World& w, const BuildingInstance& b, int floor) {
    // Shops you walk round. The older ages keep to stalls.
    const bool hospital = b.def->archetype == BuildingArchetype::Hospital && (b.def->id == "hospital" || b.def->id == "clinic");
    if (hospital && w.city.ages.age >= 2 && b.hasPower && b.staffedJobs > 0) { place_ = door_ = b.id; pace_ = 0; return; }
    if (w.city.ages.age >= 2 && Indoors::fits(*b.def) && (b.def->residents > 0 || (b.hasPower && b.staffedJobs > 0))) { place_ = door_ = b.id; pace_ = 0; return; }
    if (b.isShop() && w.city.ages.age >= 2 && b.def->id != "market" && b.def->id != "travel_agent" && b.def->id != "car_dealer" && b.def->id != "drive_in") {
        if (b.hasPower && b.staffedJobs > 0) { place_ = door_ = b.id; pace_ = 0; return; }
        say(b.hasPower ? "Closed. Nobody has come to work here." : "Closed. The power is off."); cues_.push_back(Cue::Miss); return;
    }
    const Life& me = w.city.life; const BuildingDef& d = *b.def; place_ = b.id; title_ = d.displayName; detail_.clear(); choices_.clear(); mode_ = Mode::Inside; pace_ = 0; cues_.push_back(Cue::Door);
    const auto add = [&](const std::string& s, int what, int cost = 0) { if (choices_.size() < 6) choices_.push_back({s + (cost ? "  " + cash(cost) : std::string()), what, cost}); };
    const Matches::Game* g = w.city.matches.at(b.id);
    if (d.id == "hospital" || d.id == "clinic") { detail_ = me.health > 95 ? "You are in good health." : "A nurse will see you now."; if (me.health < 99) add("See a doctor", kDoctor, me.health < 50 ? 30 : 15); }
    if (g && g->on) add("Watch the match", kWatch, w.city.matches.price);
    if (const Game k = gameAt(d); k != Game::Count && !(g && g->on)) { add(std::string(kGameNames[int(k)]), kGame + int(k)); if (me.best[int(k)]) detail_ = "Your best score is " + std::to_string(me.best[int(k)]) + "."; }
    if (d.isRunway() || d.isAirside() || d.id == "airport_terminal") { add("Fly a light aircraft", kLight); add("Fly an airliner", kAirliner); }
    if (d.id == "air_base") add("Fly a fighter jet", kJet);
    if (d.id == "helipad" || d.id == "hospital" || d.id == "police_station" || d.id == "army_base" || d.id == "air_base" || d.isAirside()) add("Take a helicopter", kHeli);
    if (d.id == "drive_in") { detail_ = "The Last Road, on the big screen tonight."; add("Watch the film from the car", kDriveIn, 8); }
    if (d.id == "car_dealer") {
        const int make = highstreet::makeSold(b.seed); std::string name = vehiclemesh::makeName(make); for (size_t i = 1; i < name.size(); ++i) name[i] = char(std::tolower(name[i])); title_ = name + " dealership"; detail_ = "In your pocket " + cash(me.cash) + (me.bank > 0 ? ", in the bank " + cash(me.bank) : std::string());
        const std::tuple<const char*, VehicleKind, int> cars[] = {{" hatchback", VehicleKind::Hatchback, 90}, {" saloon", VehicleKind::Car, 140}, {" SUV", VehicleKind::Suv, 190}, {" sports car", VehicleKind::Sports, 320}}; int sold[2] = {};
        for (const auto& [text, kind, price] : cars) for (int plug = 0; plug < 2; ++plug) for (int v = 0; v < Traffic::kVariants; ++v) {
            const int32_t s = vehiclemesh::seedOf(kind, v); if (vehiclemesh::makeOf(kind, s) != make || vehiclemesh::electric(kind, s) != (plug == 1)) continue;
            ++sold[plug]; if (floor == plug + 1) { std::string model = vehiclemesh::modelOf(kind, make); if (model.find_first_of("0123456789") == std::string::npos) for (size_t i = 1; i < model.size(); ++i) model[i] = char(std::tolower(model[i])); add(model + text + (kind != VehicleKind::Sports && vehiclemesh::sporty(kind, s) ? ", tuned" : ""), kBuyCar + int(kind) * 16 + v, plug ? price * 5 / 4 : price); } break;
        }
        if (floor) { detail_ = (floor == 2 ? "Electric: quiet and quick. " : "Petrol. ") + detail_; add("Back", kBack); }
        else { if (me.car > 0) add("Collect your own car", kOwnCar); if (sold[0]) add("See the petrol cars", kPetrol); if (sold[1]) add(sold[0] ? "See the electric cars" : "See the cars, all electric", kElectric); }
    } else if (b.isShop() || d.id == "market" || d.id == "airport_hotel") { add("Something to eat", kEat, 6); add("New clothes", kClothes, 20); }
    if (d.category == BuildCategory::Education && me.skill < 5) { add("Take a class", kClass, 20 + me.skill * 15); detail_ = "Each class means better pay at work."; }
    if (d.jobs > 0 && !floor) { const Trade t = tradeOf(d); add(std::string("Work a shift as a ") + t.job, kWork); }
    if (const Trouble s = serviceOf(tradeOf(d).vehicle); s != Trouble::Count && d.jobs > 0) add(s == Trouble::Crime ? "Take out a police car" : s == Trouble::Fire ? "Take out a fire engine" : "Take out an ambulance", kTake);
    if (d.residents > 0 || d.id == "airport_hotel") add("Sleep until morning", kRest);
    if (choices_.empty()) add("Have a look round", kRest + 100);
    add("Leave", kOut);
}

void Player::cashMachine(World& w) {
    const Life& me = w.city.life; title_ = "Cash machine"; choices_.clear(); mode_ = Mode::Inside; pace_ = 0; cues_.push_back(Cue::Step);
    if (!me.account) { detail_ = "You haven't a bank account yet. It takes a moment to open one."; choices_.push_back({"Open an account", kOpen, 0}); }
    else { detail_ = "In the bank " + cash(me.bank) + ", in your pocket " + cash(me.cash); for (int n : {20, 50, 100}) if (me.bank >= n) choices_.push_back({"Take out " + cash(n), kCash + n, 0}); if (me.bank > 0 && me.bank < 20) choices_.push_back({"Take out " + cash(me.bank), kCash + me.bank, 0}); if (me.cash > 0) choices_.push_back({"Pay in all your cash", kPayIn, 0}); }
    choices_.push_back({"Take your card", kOut, 0});
}

void Player::inside(World& w, const Controls& c) {
    if (c.back) { mode_ = Mode::Walk; return; }
    view_.title = title_; view_.detail = detail_; for (const Choice& o : choices_) view_.choices.push_back(o.text);
    if (c.pick >= 0 && c.pick < int(choices_.size())) { const Choice o = choices_[size_t(c.pick)]; if (o.cost > w.city.life.cash) { detail_ = "You can't afford that. A shift at work would help."; cues_.push_back(Cue::Miss); return; } w.city.life.cash -= o.cost; if (o.cost) cues_.push_back(Cue::Cash); choose(w, o.what); }
}

void Player::choose(World& w, int what) {
    Life& me = w.city.life; mode_ = Mode::Walk; const BuildingInstance* b = venue(w);
    if (what >= kBuyCar) { me.car = 1 + (what - kBuyCar); at_ = b && b->frontDoor.x >= 0 ? Vec3{float(b->frontDoor.x) + 0.5f, 0, float(b->frontDoor.z) + 0.5f} : at_; drive(w, VehicleKind((what - kBuyCar) / 16), (what - kBuyCar) % 16); say("It's yours. Any dealership will keep it for you.", 6); return; }
    if (what > kCash) { const int n = std::min(what - kCash, me.bank); me.bank -= n; me.cash += n; cues_.push_back(Cue::Cash); cashMachine(w); return; }
    switch (what) {
        case kDoctor: me.health = 100; fade_ = 1.2f; say("Good as new."); break;
        case kEat: me.energy = 100; me.health = std::min(100.0f, me.health + 8); say("That hit the spot. Your energy is full."); break;
        case kClothes: me.wear = 1 + rng_.range(0, 4) + 8 * rng_.range(0, 8); me.outfit = 0; role_ = 0; say("A whole new you."); break;
        case kRest: me.energy = 100; me.health = std::min(100.0f, me.health + 25); fade_ = 1.8f; w.city.clockOffset += std::fmod(7.5 - std::fmod(w.city.elapsedDays + w.city.clockOffset, 24.0) + 24.0, 24.0); say("Good morning."); break;
        case kClass: ++me.skill; fade_ = 1.2f; say("Class passed. You will earn more from now on."); break;
        case kPetrol: case kElectric: case kBack: if (b) openDoor(w, *b, what == kPetrol ? 1 : what == kElectric ? 2 : 0); break;
        case kOwnCar: if (b && b->frontDoor.x >= 0) at_ = {float(b->frontDoor.x) + 0.5f, 0, float(b->frontDoor.z) + 0.5f}; drive(w, VehicleKind((me.car - 1) / 16), (me.car - 1) % 16); break;
        case kLight: fly(w, Craft::Light); break;
        case kAirliner: fly(w, Craft::Airliner); break;
        case kJet: fly(w, Craft::Jet); break;
        case kHeli: fly(w, Craft::Helicopter); break;
        case kWork: work(w); break;
        case kTake: if (b) { const Trade t = tradeOf(*b->def); if (b->frontDoor.x >= 0) at_ = {float(b->frontDoor.x) + 0.5f, 0, float(b->frontDoor.z) + 0.5f}; role_ = me.outfit = int(t.role); call_ = 0; shiftCalls_ = round_ = false; radio_ = 1.5f; drive(w, t.vehicle, 0); say("All yours. Q for the siren. Calls come in on the radio.", 6); } break;
        case kWatch: if (b) { const auto seats = venues::seats(b->def->id, footOf(*b)); if (seats.empty()) break; w.city.funds += w.city.matches.price; const venues::Seat s = seats[size_t(rng_.range(int(seats.size() / 4), int(seats.size() / 2) + 1)) % seats.size()]; seat_ = toWorld(*b, s.at); at_ = seat_; heading_ = s.facing + float(b->rotation) * 90.0f; pitch_ = -12; mode_ = Mode::Watch; } break;
        case kRest + 100: say("Quiet in here."); break;
        case kOpen: me.account = 1; say("You have a bank account. Wages go straight into it from now on."); cashMachine(w); break;
        case kDriveIn: me.fun = 100; me.energy = std::max(20.0f, me.energy - 5.0f); mode_ = Mode::Walk; say("You wind the window down, hang up the speaker and watch it to the end. Wonderful.", 7); break;
        case kPayIn: me.bank += me.cash; me.cash = 0; cues_.push_back(Cue::Cash); cashMachine(w); break;
        case kOut: break;
        default: if (what >= kGame && what < kGame + int(Game::Count)) play(w, Game(what - kGame)); break;
    }
}

// --- on call ----------------------------------------------------------------

// The radio, the arrow, and lending a hand once you are there.
void Player::onCall(World& w, float dt) {
    Emergencies* all = w.agents.emergencies(); if (!all) return;
    const bool driving = mode_ == Mode::Drive && ride_.craft == Craft::Car; const Trouble kind = driving ? serviceOf(ride_.kind) : Trouble::Count;
    const std::vector<int> done = all->takeCredit();
    for (int id : done) {
        const int due = int((shiftCalls_ ? 7.0f + earned_ : 15.0f) * (1.0f + 0.2f * float(w.city.life.skill))); pay(w, due); static const char* well[] = {"Got them. ", "The fire is out. ", "They will be fine. "};
        const std::string praise = kind != Trouble::Count ? well[int(kind)] : "Well done. "; if (id == call_) call_ = 0; radio_ = 4.0f; cues_.push_back(Cue::Goal);
        if (shiftCalls_) { hits_ += due; if (++stop_ >= stops_) { shiftCalls_ = false; finishShift(w, 1.0f); say(praise + "That was the last call. You earned " + cash(hits_) + ".", 6); continue; } }
        say(praise + cash(due) + " earned.", 4);
    }
    if (kind == Trouble::Count) return;                       // on foot, or in something else
    const Incident* call = call_ ? all->call(call_) : nullptr;
    if (call_ && (!call || call->kind != kind)) { if (!call) say("Another crew got there first.", 4); call_ = 0; radio_ = 3.0f; call = nullptr; }
    if (!call && (radio_ -= dt) <= 0.0f) {
        radio_ = 1.0f; call_ = all->claim(kind, at_);
        if (!call_ && shiftCalls_) {
            // A quiet day: somebody rings from a few streets away.
            const BuildingInstance* best = nullptr; int seen = 0;
            for (const BuildingInstance& b : w.buildings.buildings()) if (b.def && b.isComplete() && b.id != workplace_ && b.frontDoor.valid() && b.occupants + b.staffedJobs > 0) { const float d = flat(b.worldCentre - at_); if (d > 8 && d < 26 && rng_.range(0, ++seen) == 0) best = &b; }
            if (best && all->begin(kind, w.buildings, best->id)) call_ = all->claim(kind, best->worldCentre);
        }
        call = call_ ? all->call(call_) : nullptr;
        if (call) {
            const BuildingInstance& b = w.buildings.buildings()[size_t(call->building)]; callAt_ = b.def ? b.def->displayName : "the corner"; begun_ = kind == Trouble::Fire ? 0.38f : std::max(0.1f, call->work);
            static const char* what[] = {"Break-in: ", "Fire: ", "Patient: "}; cues_.push_back(Cue::Whistle); say(std::string(what[int(kind)]) + callAt_ + (ride_.siren ? "" : ".  Q for the siren"), 5);
        }
    }
    if (!call) { view_.goal = shiftCalls_ ? "Call " + std::to_string(stop_ + 1) + " of " + std::to_string(stops_) + ": waiting for the radio" : "On patrol, waiting for a call"; return; }
    const Vec3 to{float(call->road.x) + 0.5f, 0, float(call->road.z) + 0.5f}; target_ = to; target_.y = w.roads.hasRoad(call->road) ? w.roads.surfaceYAt(to.x, to.z) : call->door.y;
    const Vec3 d = target_ - at_; view_.target = true; view_.far = flat(d); view_.bearing = wrap(heading_ - std::atan2(d.x, d.z) * kRad2Deg); static const char* sort[] = {"Break-in, ", "Fire, ", "Patient, "};
    view_.goal = sort[int(kind)] + callAt_ + (shiftCalls_ ? "  (" + std::to_string(stop_ + 1) + " of " + std::to_string(stops_) + ")" : std::string());
    if (all->withYou(*call)) {
        const BuildingInstance& b = w.buildings.buildings()[size_t(call->building)]; const float left = kind == Trouble::Fire ? b.fireIntensity : call->work; begun_ = std::max(begun_, left);
        view_.target = false; static const char* doing[] = {"Making the arrest", "Putting the fire out", "Looking after the patient"}; view_.goal = std::string(doing[int(kind)]) + ". Stay here."; view_.power = 1.0f - left / begun_; view_.from = 0; view_.to = view_.power; view_.prompt.clear();
    } else if (view_.far < 1.3f) view_.goal = "Stop here";
}

void Player::report(World w) {
    std::vector<Traffic::Stranger> all;
    const auto add = [&](const Ride& r, bool standing) { if (r.craft == Craft::Car) all.push_back({r.kind, r.at, r.yaw, r.speed, r.siren && !standing, standing}); };
    Emergencies* calls = w.agents.emergencies(); Emergencies::Volunteer v;
    if (on()) {
        for (const Ride& r : parked_) add(r, true);
        if (mode_ == Mode::Drive) {
            const Trouble kind = serviceOf(ride_.kind); if (kind != Trouble::Count) { v.on = true; v.kind = kind; v.at = ride_.at; v.stopped = std::fabs(ride_.speed) < 0.35f; }
            const Incident* call = calls && call_ ? calls->call(call_) : nullptr;
            // Once you are at work, or have clearly stopped for good, people go round you.
            add(ride_, (call && v.stopped && calls->withYou(*call)) || ride_.still > 9.0f);
        }
    }
    if (calls) calls->setVolunteer(v);
    w.agents.setStrangers(w.roads, all);
}

std::vector<Player::Beacon> Player::beacons(const World& w) const {
    std::vector<Beacon> out; if (!on()) return out;
    const auto add = [&](const Ride& r) { if (r.craft == Craft::Car && r.siren) out.push_back({r.at, r.yaw, serviceOf(r.kind), false, {}}); };
    for (const Ride& r : parked_) add(r);
    if (mode_ == Mode::Drive) {
        add(ride_); const Emergencies* calls = w.agents.emergencies(); const Incident* call = calls && call_ ? calls->call(call_) : nullptr;
        if (call && call->kind == Trouble::Fire && calls->withYou(*call)) { const BuildingInstance& b = w.buildings.buildings()[size_t(call->building)]; if (b.def) out.push_back({ride_.at, ride_.yaw, Trouble::Count, true, b.worldCentre + Vec3{0, buildingmesh::estimateHeight(*b.def) * 0.75f, 0}}); }
    }
    return out;
}

// --- work ------------------------------------------------------------------------

bool Player::work(World w) {
    const BuildingInstance* b = venue(w); if (!b) b = beside(w); if (!b) return false; place_ = workplace_ = b->id;
    const Trade t = tradeOf(*b->def); jobName_ = t.job; role_ = w.city.life.outfit = int(t.role); stop_ = 0; hits_ = 0; earned_ = float(t.pay);
    call_ = 0; shiftCalls_ = false;
    if (serviceOf(t.vehicle) != Trouble::Count) {
        // The real thing: three calls.
        stops_ = 3; round_ = false; shiftCalls_ = true; radio_ = 1.0f; if (b->frontDoor.x >= 0) at_ = {float(b->frontDoor.x) + 0.5f, 0, float(b->frontDoor.z) + 0.5f};
        drive(w, t.vehicle, 0); say("Answer three calls. Q for the siren, then follow the arrow and stop outside.", 7);
    } else if (t.round) { stops_ = 3; round_ = true; at_ = b->frontDoor.x >= 0 ? Vec3{float(b->frontDoor.x) + 0.5f, 0, float(b->frontDoor.z) + 0.5f} : at_; nextStop(w); drive(w, t.vehicle, 0); say(std::string(t.doing) + ". Follow the arrow.", 6); }
    else { stops_ = 5; round_ = false; mode_ = Mode::Shift; needle_ = 0; zone_ = 0.6f; wait_ = 0.6f; detail_ = t.doing; }
    return true;
}

void Player::nextStop(World& w) {
    const BuildingInstance* best = nullptr; int seen = 0;
    for (const BuildingInstance& b : w.buildings.buildings()) { if (!b.def || b.id == workplace_ || b.frontDoor.x < 0) continue; const Vec3 door{float(b.frontDoor.x) + 0.5f, 0, float(b.frontDoor.z) + 0.5f}; const float d = flat(door - at_); if (d < 6 || d > 24 || flat(door - target_) < 3) continue; if (rng_.range(0, ++seen) == 0) best = &b; }
    if (!best) { finishShift(w, 1); return; }
    target_ = {float(best->frontDoor.x) + 0.5f, w.roads.surfaceYAt(float(best->frontDoor.x) + 0.5f, float(best->frontDoor.z) + 0.5f), float(best->frontDoor.z) + 0.5f}; targetName_ = best->def->displayName;
}

void Player::finishShift(World& w, float quality) {
    ++w.city.life.shifts; round_ = false; target_ = {}; if (mode_ == Mode::Shift) mode_ = Mode::Walk; w.city.life.energy = std::max(5.0f, w.city.life.energy - 18);
    say(std::string(quality > 0.75f ? "Great shift. " : quality > 0.35f ? "Shift done. " : "Not your best day. ") + "You earned " + cash(hits_) + " as a " + jobName_ + ".", 6); cues_.push_back(Cue::Goal);
}

void Player::shift(World& w, const Controls& c, float dt) {
    if (c.back) { mode_ = Mode::Walk; say("You left work early."); return; }
    const int due = int(earned_ * (1 + 0.2f * float(w.city.life.skill)));
    wait_ -= dt; if (wait_ <= 0) needle_ += dt * (0.62f + 0.13f * float(stop_)); const float half = 0.11f, at = 1.0f - std::fabs(std::fmod(needle_, 2.0f) - 1.0f);
    if (c.let && wait_ <= 0) { const float off = std::fabs(at - zone_); const bool good = off < half; if (good) { const int gain = off < half * 0.4f ? due + due / 2 : due; pay(w, gain); hits_ += gain; ++score_; say(off < half * 0.4f ? "Perfect! " + cash(gain) : "Good. " + cash(gain), 1.6f); } else { say("Missed it.", 1.6f); cues_.push_back(Cue::Miss); } zone_ = rng_.range(0.25f, 0.85f); wait_ = 0.7f; needle_ = 0; if (++stop_ >= stops_) { finishShift(w, float(hits_) / float(std::max(1, due * stops_))); return; } }
    view_.title = "At work: " + jobName_; view_.detail = detail_; view_.power = at; view_.from = zone_ - half; view_.to = zone_ + half; view_.goes = stops_; view_.tries = stop_; view_.prompt = "Space  in the green";
}

// --- sport -------------------------------------------------------------------------

bool Player::play(World w, Game g) {
    const BuildingInstance* b = venue(w); if (!b || gameAt(*b->def) != g) { b = nullptr; for (const BuildingInstance& v : w.buildings.buildings()) if (v.def && v.isComplete() && gameAt(*v.def) == g) { b = &v; break; } if (!b) return false; place_ = b->id; }
    game_ = g; goes_ = 0; score_ = 0; strokes_ = 0; hole_ = g == Game::MiniGolf ? (std::getenv("CITYSCAPE_HOLE") ? std::clamp(std::atoi(std::getenv("CITYSCAPE_HOLE")), 1, 9) - 1 : 0) : rng_.range(0, 6); parSoFar_ = 0; mode_ = Mode::Sport; after_ = 0; setBall(w); cues_.push_back(Cue::Whistle);
    static const char* how[] = {"Aim with the mouse or A and D. Hold Space for power, let go to shoot.", "Aim, hold Space, and let go to shoot past the keeper.", "Hold Space and let go in the green.", "Get it between the posts. It gets further every time.", "Press Space as the ball reaches you.", "Aim at the flag. Hold Space for power.", "Press Space as the ball reaches you. Keep it going.", "Land it on the green. Hold Space for power, let go to swing.", "Nine holes. Aim with the mouse or A and D, hold Space, let go to putt."}; say(how[int(g)], 6); return true;
}

void Player::setBall(World& w) {
    const BuildingInstance* b = venue(w); if (!b) return; const Vec3 f = footOf(*b); aim_ = 0; power_ = 0; charging_ = false; flight_ = -1; scored_ = false; keeper_ = 0; vel_ = {}; lean_ = 0; club_ = 0; swinging_ = 0;
    const float floor = 0.045f;
    switch (game_) {
        case Game::Penalties: { const bool big = b->def->id == "stadium"; const float L = f.x * (big ? 0.56f : 0.86f) - 0.12f, W = f.z * (big ? 0.46f : 0.78f) - 0.12f; goal_ = {L * 0.5f, 0.15f, 0.11f * W / 1.6f}; spot_ = {goal_.x - 0.95f, floor + 0.026f, 0}; break; }
        case Game::IceShots: { const float L = f.x * 0.62f; goal_ = {L * 0.42f, 0.18f, 0.11f}; spot_ = {goal_.x - 1.2f, floor, 0}; break; }
        case Game::Hoops: { const float L = f.z * 0.8f, e = 1; goal_ = {0, 0.47f, L * 0.5f - e * 0.085f}; static const float from[5][2] = {{0, 0.45f}, {0.2f, 0.5f}, {-0.22f, 0.55f}, {0.1f, 0.7f}, {0, 0.85f}}; spot_ = {from[goes_ % 5][0], 0.30f, goal_.z - from[goes_ % 5][1]}; break; }
        case Game::FieldGoals: { const float yard = f.x * 0.60f / 120.0f; goal_ = {60.5f * yard, 0.31f, 0.21f}; spot_ = {goal_.x - (1.0f + 0.32f * float(goes_)), floor + 0.02f, (goes_ % 3 - 1) * 0.12f}; break; }
        case Game::Batting: { const float R = std::min(f.x, f.z) * 0.80f, base = R * 0.25f; const Vec3 h{-f.x * 0.36f, 0, f.z * 0.36f}; spot_ = h + Vec3{0, 0.15f, 0}; goal_ = h + Vec3{base * 0.5f, 0.2f, -base * 0.5f}; pitchFor_ = rng_.range(0.75f, 1.25f); break; }
        case Game::Range: { const venues::RangeSpot r = venues::rangeSpot(f); goal_ = r.green[size_t(goes_ < 3 ? goes_ : (goes_ * 2 + hole_) % 3)]; goal_.y = 0.055f; spot_ = r.tee; break; }
        case Game::Golf: { const Hole& o = kHoles[hole_ % 6]; goal_ = {o.gx * f.x, 0.055f, o.gz * f.z}; if (!strokes_) spot_ = {o.tx * f.x, 0.06f, o.tz * f.z}; break; }
        case Game::MiniGolf: { const minigolf::Hole& o = minigolf::holes()[size_t(hole_ % 9)]; goal_ = o.at + o.cup; goal_.y = minigolf::kFloor; if (!strokes_) spot_ = o.at + o.tee; spot_.y = minigolf::kFloor + minigolf::kBall; const float still = std::atan2(goal_.x - spot_.x, goal_.z - spot_.z) * kRad2Deg; (void)still; break; }
        default: { const int courts = std::max(1, int(f.x / 1.45f)); const float cw = f.x * 0.94f / float(courts), len = f.z * 0.66f; rally_ = {-f.x * 0.47f + cw * 0.5f, 0, len}; spot_ = {rally_.x, 0.13f, len * 0.44f}; goal_ = {rally_.x, 0.2f, -len * 0.44f}; pitchFor_ = std::max(0.42f, 1.0f - 0.045f * float(score_)); break; }
    }
    ball_ = spot_; if (game_ == Game::Batting || game_ == Game::Rally) { ball_ = goal_; flight_ = game_ == Game::Rally && score_ ? 0.0f : -1.1f; }
    const Vec3 to = game_ == Game::Batting ? Vec3{0.7f, 0, -0.7f} : goal_ - spot_, way = game_ == Game::Penalties || game_ == Game::IceShots || game_ == Game::FieldGoals ? Vec3{1, 0, 0} : to; sway_ = std::atan2(way.x, way.z) * kRad2Deg;      // straight at it, in the venue's space
    heading_ = sway_ + float(b->rotation) * 90.0f; pitch_ = game_ == Game::MiniGolf ? -27.0f : game_ == Game::Range ? -18.0f : game_ == Game::Golf ? -17.0f : -11.0f;
}

void Player::result(World& w, bool good, const std::string& says) {
    scored_ = good; if (good) ++score_; cues_.push_back(good ? Cue::Goal : Cue::Miss); after_ = good ? 2.4f : 1.9f; say(says, 2.2f); (void)w;
}

bool Player::putting() const { return game_ == Game::MiniGolf || (game_ == Game::Golf && flat(goal_ - spot_) < 0.62f); }

// Carries the club on once the button is let go: down, through the ball, and round.
void Player::swingClub(World& w, float dt) {
    if (!swinging_) return; const bool putt = putting(); const float through = std::max(0.35f, power_);
    if (swinging_ == 1) {
        const bool whole = !putt && club_ >= 7.0f; bool hit = false; if (whole) { club_ = std::max(club_, 10.0f) + dt * 24.0f; hit = club_ >= float(citizenmesh::kSwingHit); } else { club_ -= dt * (putt ? 11.0f : 34.0f); hit = club_ <= 0; }
        if (hit) { club_ = putt ? 0.0f : float(citizenmesh::kSwingHit); swinging_ = 2; struck(w); }
    } else club_ = std::min(club_ + dt * (putt ? 9.0f : 17.0f), putt ? 1.0f + 3.0f * through : float(citizenmesh::kSwingHit) + 7.0f * through);
}

// One hole after another. The whole round is counted against par.
void Player::miniGolf(World& w, const Controls& c, float dt) {
    const BuildingInstance* b = venue(w); const minigolf::Hole& o = minigolf::holes()[size_t(hole_ % 9)]; view_.title = "Hole " + std::to_string(hole_ + 1) + ": " + o.name; view_.score = strokes_; view_.goes = 9; view_.tries = hole_; view_.detail = "Par " + std::to_string(o.par) + ".  Round so far: " + std::to_string(score_);
    if (flight_ < 0) {
        if (!swinging_) aim_ = clampf(aim_ + c.turn * 0.22f + c.side * (c.run ? 8.0f : 34.0f) * dt, -180.0f, 180.0f); heading_ = sway_ - aim_ + float(b->rotation) * 90.0f;
        if (!swinging_ && c.held) { charging_ = true; power_ = std::min(1.0f, power_ + dt * 0.55f); club_ = power_ * 3.0f; }
        view_.power = power_; const float need = std::sqrt(2 * 0.42f * (flat(goal_ - spot_) + 0.05f)) / 1.35f; view_.from = clampf(need - 0.05f, 0.0f, 0.93f); view_.to = clampf(need + 0.07f, 0.06f, 1.0f); view_.prompt = charging_ ? "Let go to putt" : "Hold Space for power"; if (charging_ && !swinging_ && !c.held) swinging_ = 1;
        return;
    }
    flight_ += dt; const minigolf::Hit hit = minigolf::roll(o, ball_, vel_, minigolf::gClock, dt); if (hit == minigolf::Hit::Wall) cues_.push_back(Cue::Step);
    if (hit == minigolf::Hit::Cup) { const int over = strokes_ - o.par; const std::string how = strokes_ == 1 ? "A hole in one!" : over < -1 ? "Two under par!" : over == -1 ? "One under par!" : over == 0 ? "Par." : "In the hole, " + std::to_string(over) + " over par."; result(w, true, how); --score_; ball_.y = minigolf::kFloor - 0.004f; return; }
    if (hit == minigolf::Hit::Water) { ++strokes_; ++score_; say("Splash! That costs a shot.", 2.5f); cues_.push_back(Cue::Miss); if (strokes_ < 8) { const float keep = aim_; setBall(w); aim_ = keep; return; } }
    if (hit == minigolf::Hit::Water || flat(vel_) < 0.012f || flight_ > 14) { if (strokes_ >= 8) { result(w, false, "Eight shots is plenty. On to the next."); return; } const float was = sway_ - aim_; spot_ = {ball_.x, minigolf::kFloor + minigolf::kBall, ball_.z}; setBall(w); (void)was; }
}

// The moment of contact.
void Player::struck(World& w) {
    const Vec3 dir = facing(sway_ - aim_); cues_.push_back(Cue::Kick); lean_ = 0.5f; flight_ = 0;
    switch (game_) {
        case Game::Penalties: vel_ = dir * (1.1f + 2.5f * power_) + Vec3{0, 0.12f + power_ * power_ * 1.1f, 0}; keeperTo_ = float(rng_.range(-1, 2)) * goal_.z * 0.72f; break;
        case Game::IceShots:  vel_ = dir * (2.6f + 2.4f * power_) + Vec3{0, power_ > 0.55f ? (power_ - 0.55f) * 1.7f : 0, 0}; keeperTo_ = float(rng_.range(-1, 2)) * goal_.z * 0.62f; break;
        case Game::Hoops: case Game::FieldGoals: {
            const bool hoop = game_ == Game::Hoops; const float e = (hoop ? 58.0f : 42.0f) * kDeg2Rad, d = flat(goal_ - spot_), up = goal_.y - spot_.y + (hoop ? 0.0f : 0.12f);
            const float ideal = std::sqrt(std::max(0.01f, kBallGravity * d * d / (2 * std::cos(e) * std::cos(e) * (d * std::tan(e) - up)))); const float v = ideal * (hoop ? 0.72f + power_ * 0.40f : 0.55f + power_ * 0.65f);
            vel_ = dir * (v * std::cos(e)) + Vec3{0, v * std::sin(e), 0}; break; }
        case Game::Range: { aim_ += rng_.range(-1.3f, 1.3f); const Vec3 off = facing(sway_ - aim_); const float v = std::sqrt(kBallGravity * 5.2f) * (0.18f + 0.82f * power_) * rng_.range(0.975f, 1.025f), e = 38 * kDeg2Rad; vel_ = off * (v * std::cos(e)) + Vec3{0, v * std::sin(e), 0}; break; }
        case Game::MiniGolf: ++strokes_; ++score_; vel_ = dir * std::max(0.05f, power_ * 1.35f); break;
        case Game::Golf: { const float d = flat(goal_ - spot_); const bool putt = d < 0.62f; ++strokes_; if (putt) vel_ = dir * (power_ * 1.35f); else { aim_ += rng_.range(-1.6f, 1.6f); const Vec3 off = facing(sway_ - aim_); const float v = std::sqrt(kBallGravity * 5.2f) * (0.18f + 0.82f * power_) * rng_.range(0.965f, 1.035f), e = 38 * kDeg2Rad; vel_ = off * (v * std::cos(e)) + Vec3{0, v * std::sin(e), 0}; } break; }
        default: break;
    }
    (void)w;
}

void Player::sport(World& w, const Controls& c, float dt) {
    const BuildingInstance* b = venue(w); if (!b || c.back) { mode_ = Mode::Walk; if (b) { at_ = toWorld(*b, spot_ + Vec3{0, 0, 0}); at_.y = ground(w, at_, b->worldCentre.y + 0.1f); } return; }
    Life& me = w.city.life; swingClub(w, dt); const bool mini = game_ == Game::MiniGolf; const int most = mini ? 9 : game_ == Game::Golf ? 1 : game_ == Game::Rally ? 1 : 5; const bool timed = game_ == Game::Batting || game_ == Game::Rally; const float floor = mini ? minigolf::kFloor - 0.004f : game_ == Game::Golf || game_ == Game::Range ? 0.055f : game_ == Game::IceShots ? 0.045f : 0.07f;
    lean_ = std::max(0.0f, lean_ - dt); pitch_ = clampf(pitch_ + c.look * 0.4f, -35, 15);
    view_.title = kGameNames[int(game_)]; view_.score = game_ == Game::Golf ? strokes_ : score_; view_.tries = goes_; view_.goes = most > 1 ? most : 0; view_.detail = game_ == Game::Golf ? "Shots taken" : game_ == Game::Rally ? "Shots in a row" : game_ == Game::Range ? "On the green" : game_ == Game::Batting ? "Home runs and hits" : "Scored";
    if (mini) { const minigolf::Hole& o = minigolf::holes()[size_t(hole_ % 9)]; view_.title = "Hole " + std::to_string(hole_ + 1) + ": " + o.name; view_.score = strokes_; view_.detail = "Par " + std::to_string(o.par) + ".  Round so far: " + std::to_string(score_); }
    const Vec3 before = ball_;
    if (after_ > 0) {
        // Watch it finish, then the next go.
        after_ -= dt; if (mini) { minigolf::Hit none = minigolf::Hit::None; (void)none; } else if (!timed || flight_ > 50) { vel_.y -= kBallGravity * dt; ball_ += vel_ * dt; if (ball_.y < floor) { ball_.y = floor; vel_.y *= -0.45f; vel_.x *= 0.96f; vel_.z *= 0.96f; } if (scored_ && (game_ == Game::Penalties || game_ == Game::IceShots) && ball_.x > goal_.x + 0.05f) { ball_.x = goal_.x + 0.05f; vel_.x = 0; vel_.z *= 0.8f; } }
        if (after_ > 0) return;
        ++goes_; if (mini) { parSoFar_ += minigolf::holes()[size_t(hole_)].par; ++hole_; strokes_ = 0; if (hole_ >= 9) hole_ = 8; } if (goes_ >= most) {
            const int g = int(game_); const bool golf = game_ == Game::Golf || mini; if (mini) strokes_ = score_; const bool record = golf ? me.best[g] == 0 || strokes_ < me.best[g] : score_ > me.best[g]; if (record) me.best[g] = golf ? strokes_ : score_;
            const int prize = mini ? std::max(0, parSoFar_ + 4 - score_) * 2 : golf ? std::max(0, 6 - strokes_) * 4 : score_ * (game_ == Game::Rally ? 1 : 3); const std::string sum = mini ? "Round in " + std::to_string(score_) + (score_ < parSoFar_ ? ", " + std::to_string(parSoFar_ - score_) + " under par." : score_ == parSoFar_ ? ", level with par." : ", " + std::to_string(score_ - parSoFar_) + " over par.") : golf ? "Round in " + std::to_string(strokes_) + (strokes_ == 1 ? " shot." : " shots.") : game_ == Game::Rally ? "A rally of " + std::to_string(score_) + "." : std::to_string(score_) + " out of " + std::to_string(most) + ".";
            pay(w, prize); mode_ = Mode::Walk; at_ = toWorld(*b, spot_); at_.y = ground(w, at_, b->worldCentre.y + 0.1f); face_ = heading_; me.energy = std::max(5.0f, me.energy - 8); say(sum + (record ? " Your best yet!" : "") + (prize ? " You won " + cash(prize) + "." : ""), 6); return; }
        setBall(w); return;
    }
    if (timed) {
        if (flight_ < 0) { flight_ = std::min(0.0f, flight_ + dt); if (flight_ < 0) { view_.prompt = "Get ready"; if (c.let) flight_ = std::min(flight_, -0.3f); return; } cues_.push_back(Cue::Step); }
        flight_ += dt; const float u = flight_ / pitchFor_; const bool tennis = game_ == Game::Rally; ball_ = lerp(goal_, spot_, u); ball_.y += tennis ? 0.0f : 0.05f * 4 * u * (1 - u); if (tennis) { const float hop = u < 0.72f ? 4 * (u / 0.72f) * (1 - u / 0.72f) * 0.16f + lerpf(0.0f, -0.13f, u / 0.72f) : -0.13f * (1 - (u - 0.72f) / 0.28f); ball_.y += hop; if (std::fabs(ball_.x - rally_.x) < 1) ball_.x = rally_.x + aim_ * u; }
        view_.prompt = "Space  as it reaches the green"; view_.power = clampf(u * 0.8f, 0, 1); view_.from = 0.8f * (tennis ? 0.84f : 0.88f); view_.to = 0.8f * (tennis ? 1.16f : 1.12f);
        if (c.let) {
            lean_ = 0.45f; const float off = u - 1.0f, wide = tennis ? 0.16f : 0.12f;
            if (std::fabs(off) < wide) {
                cues_.push_back(Cue::Kick);
                if (tennis) { ++score_; aim_ = rng_.range(-0.22f, 0.22f); if (score_ % 10 == 0) cues_.push_back(Cue::Goal); goal_ = {rally_.x - aim_, 0.2f, -rally_.z * 0.44f}; ball_ = goal_; pitchFor_ = std::max(0.42f, 1.0f - 0.045f * float(score_)); flight_ = -pitchFor_ * 0.55f; vel_ = {}; }
                else { const float q = 1 - std::fabs(off) / wide, a = -45.0f * kDeg2Rad + off / wide * 0.9f; const bool homer = q > 0.62f; const float v = 1.5f + q * 2.3f; vel_ = {std::cos(a) * v, 0.5f + q * 1.9f, std::sin(a) * v}; flight_ = 99; result(w, homer || q > 0.3f, homer ? "Home run!" : q > 0.3f ? "A clean hit." : "Caught in the field."); after_ = 2.8f; }
            } else if (off < 0) say("Too soon!", 1.0f);
        }
        if (after_ <= 0 && u > (tennis ? 1.2f : 1.16f)) { result(w, false, tennis ? "It got past you." : "Strike."); }
        return;
    }
    if (mini) { miniGolf(w, c, dt); return; }
    const float turn = swinging_ ? 0.0f : c.turn * 0.35f + c.side * (game_ == Game::Golf ? 24.0f : 13.0f) * dt; 
    if (flight_ < 0) {
        aim_ = clampf(aim_ + turn, game_ == Game::Golf ? -180.0f : -32.0f, game_ == Game::Golf ? 180.0f : 32.0f); heading_ = sway_ - aim_ * 0.6f + float(b->rotation) * 90.0f; keeper_ = std::sin(clock_ * 2.1f) * goal_.z * 0.3f;
        const float d = flat(goal_ - spot_); if (game_ == Game::Golf) { heading_ = sway_ - aim_ + float(b->rotation) * 90.0f; char s[48]; std::snprintf(s, sizeof s, "%d metres to the flag", int(d * 30 + 0.5f)); view_.goal = s; }
        if (c.held && !swinging_) { charging_ = true; power_ = std::min(1.0f, power_ + dt * (golfing() ? 0.55f : 0.85f)); if (golfing()) club_ = power_ * (putting() ? 3.0f : 10.0f); }
        if (game_ == Game::Hoops) { view_.from = 0.62f; view_.to = 0.78f; } else if (game_ == Game::FieldGoals) { view_.from = 0.70f; view_.to = 0.95f; } else if (game_ == Game::Penalties) { view_.from = 0.45f; view_.to = 0.78f; } else if (game_ == Game::IceShots) { view_.from = 0.5f; view_.to = 0.95f; }
        else if (game_ == Game::Range) { const float need = (std::sqrt(d / 5.2f) * 0.985f - 0.18f) / 0.82f; view_.from = clampf(need - 0.045f, 0.0f, 0.93f); view_.to = clampf(need + 0.045f, 0.05f, 1.0f); char s[48]; std::snprintf(s, sizeof s, "%d metres to the flag", int(d * 30 + 0.5f)); view_.goal = s; }
        else if (game_ == Game::Golf) { const float need = d < 0.62f ? std::sqrt(d / 0.52f) / 1.35f : (std::sqrt(d / 5.2f) * 0.94f - 0.18f) / 0.82f; view_.from = clampf(need - 0.05f, 0.0f, 0.93f); view_.to = clampf(need + 0.05f, 0.05f, 1.0f); }
        view_.power = power_; view_.prompt = charging_ ? "Let go to " + std::string(game_ == Game::Hoops ? "throw" : golfing() ? putting() ? "putt" : "swing" : "shoot") : "Hold Space for power"; if (charging_ && c.let && !swinging_) { if (golfing()) swinging_ = 1; else struck(w); }
        return;
    }
    // On its way.
    for (int i = 0; i < 4; ++i) {
        const float h = dt * 0.25f; const Vec3 was = ball_; flight_ += h; vel_.y -= kBallGravity * h; ball_ += vel_ * h;
        if (ball_.y < floor) { ball_.y = floor; vel_.y = std::fabs(vel_.y) > 0.25f ? -vel_.y * 0.42f : 0; const float slow = game_ == Game::IceShots ? 0.05f : game_ == Game::Golf ? 1.1f : 1.4f; const float v = flat(vel_), n = std::max(0.0f, v - (slow * 0.9f + (vel_.y > 0 ? 6.0f : 0.0f)) * h); if (v > 1e-4f) { vel_.x *= n / v; vel_.z *= n / v; } }
        if (game_ == Game::Penalties || game_ == Game::IceShots) {
            if (flight_ > 0.10f) { const float to = clampf(keeperTo_ - keeper_, -1.15f * h, 1.15f * h); keeper_ += to; }
            if (was.x < goal_.x - 0.04f && ball_.x >= goal_.x - 0.04f && std::fabs(ball_.z - keeper_) < 0.075f && ball_.y < (std::fabs(keeperTo_) > 0.01f ? 0.16f : 0.3f)) { vel_ = {-std::fabs(vel_.x) * 0.35f, 0.4f, vel_.z + (ball_.z - keeper_) * 6}; result(w, false, "Saved!"); return; }
            if (was.x < goal_.x && ball_.x >= goal_.x) { const bool in = std::fabs(ball_.z) < goal_.z && ball_.y < goal_.y; result(w, in, in ? "Goal!" : ball_.y >= goal_.y && std::fabs(ball_.z) < goal_.z ? "Over the bar." : "Wide."); return; }
        } else if (game_ == Game::Hoops) {
            if (was.y > goal_.y && ball_.y <= goal_.y && vel_.y < 0) { const float off = flat(ball_ - goal_); if (off < 0.052f) { ball_.x = goal_.x; ball_.z = goal_.z; vel_ = {0, -0.5f, 0.0f}; result(w, true, off < 0.02f ? "Nothing but net!" : "It's in!"); } else { if (off < 0.09f) { vel_.y = 0.7f; vel_.x += rng_.range(-0.3f, 0.3f); vel_.z *= -0.4f; } result(w, false, off < 0.09f ? "Off the rim." : ball_.z < goal_.z ? "Short." : "Too long."); } return; }
            if (ball_.z > goal_.z + 0.06f && ball_.y > 0.44f && ball_.y < 0.64f && std::fabs(ball_.x) < 0.14f && vel_.z > 0) vel_.z *= -0.35f;
        } else if (game_ == Game::FieldGoals) {
            if (was.x < goal_.x && ball_.x >= goal_.x) { const bool in = std::fabs(ball_.z) < goal_.z && ball_.y > goal_.y; result(w, in, in ? "It's good!" : ball_.y <= goal_.y ? "Short." : "Wide."); return; }
        } else if (game_ == Game::Range) {
            const Vec3 f = footOf(*b); if (std::fabs(ball_.x) > f.x * 0.49f || ball_.z < -f.z * 0.49f) { vel_ = {0, -0.2f, 0}; result(w, false, "Into the net."); return; }
            if (was.y > floor + 0.002f && ball_.y <= floor + 0.001f && flight_ > 0.25f) { const float off = flat(ball_ - goal_); const bool on = off < 0.38f; char s[64]; if (on) std::snprintf(s, sizeof s, off < 0.12f ? "Right by the flag!" : "On the green, %d metres away.", int(off * 30 + 0.5f)); else std::snprintf(s, sizeof s, "%s by %d metres.", flat(ball_ - spot_) < flat(goal_ - spot_) - 0.2f ? "Short" : flat(ball_ - spot_) > flat(goal_ - spot_) + 0.2f ? "Long" : "Wide", int(off * 30 + 0.5f)); result(w, on, s); return; }
        } else {
            const float d = flat(ball_ - goal_); if (d < 0.045f && ball_.y < 0.12f && flat(vel_) < 1.0f) { ball_ = goal_; vel_ = {}; result(w, true, strokes_ == 1 ? "A hole in one!" : "In the hole!"); return; }
            const Vec3 f = footOf(*b); if (std::fabs(ball_.x) > f.x * 0.5f || std::fabs(ball_.z) > f.z * 0.5f) { say("Out of bounds. Play it again."); cues_.push_back(Cue::Miss); setBall(w); return; }
            if (ball_.y <= floor + 0.001f && flat(vel_) < 0.02f) { if (strokes_ >= 9) { result(w, false, "Nine shots is plenty."); return; } spot_ = ball_; setBall(w); return; }
        }
    }
    if (flight_ > 5 || (game_ != Game::Golf && flat(vel_) < 0.05f && ball_.y <= floor + 0.01f)) result(w, false, "Not this time.");
    stride_ += 0 * flat(ball_ - before);
}

// --- drawing --------------------------------------------------------------------------

void Player::describe(const World& w) {
    view_.fade = clampf(fade_, 0, 1); if (noteFor_ > 0) view_.note = note_; (void)w;
}

int Player::body(int pose, bool keeper) {
    const uint32_t seed = keeper ? 5151u : seed_; const int role = keeper ? 0 : role_; const int64_t key = (int64_t(seed) << 24) ^ (int64_t(role) << 16) ^ (int64_t(pose) << 1) ^ int64_t(keeper) ^ (int64_t(wear_) << 56) ^ (int64_t(sex_) << 62) ^ (int64_t(beard_) << 54);
    if (const auto it = models_.find(key); it != models_.end()) return it->second;
    citizenmesh::Kit kit; kit.top = palette::hex("E8B92C"); kit.legs = palette::hex("22262C"); kit.shorts = true; kit.club = 3;
    return models_[key] = batch_.add([&](MeshBuilder& mb) { const citizenmesh::Look me = citizenmesh::self(seed, sex_); if (!keeper) { citizenmesh::wearing(wear_); citizenmesh::unshaven(beard_); } citizenmesh::build(mb, CitizenRole(std::clamp(role, 0, int(CitizenRole::Count) - 1)), int32_t(seed & 0x7FFFFFFF), pose, keeper ? 1 : 2, keeper ? &kit : nullptr, keeper ? nullptr : &me); citizenmesh::wearing(0); citizenmesh::unshaven(-1); });
}

int Player::machine(const Ride& r) {
    const bool crew = mode_ == Mode::Drive && &r == &ride_; const int64_t key = (crew ? -(int64_t(1) << 40) : 0) - 1 - (int64_t(r.craft) * 4096 + int64_t(r.kind) * 16 + r.variant);
    if (const auto it = models_.find(key); it != models_.end()) return it->second;
    const int made = models_[key] = batch_.add([&](MeshBuilder& mb) { switch (r.craft) {
        case Craft::Car: vehiclemesh::gCrewed = crew; vehiclemesh::build(mb, r.kind, 3000 + int(r.kind) * 131 + r.variant * 17); vehiclemesh::gCrewed = false; break;
        case Craft::Helicopter: aircraftmesh::helicopter(mb, palette::hex("1F6E8C"), palette::hex("F2F2EC")); break;
        case Craft::Light: aircraftmesh::lightAircraft(mb); break;
        case Craft::Airliner: aircraftmesh::airliner(mb, palette::hex("C8372D")); break;
        case Craft::Jet: militarymesh::jet(mb, true); break; } });
    if (r.craft == Craft::Car) wheels_[made] = vehiclemesh::turning(); return made;
}

void Player::place(const World& w, float dt) {
    (void)dt; batch_.begin(); seed_ = w.city.life.seed; wear_ = w.city.life.wear; sex_ = w.city.life.sex; beard_ = w.city.life.unshaven();
    enum { kRotor = -100000, kBall, kPuck, kOval, kBat, kArrow, kSmall, kTennis, kRacket, kStick, kMini };
    const auto model = [&](int64_t key, auto&& build) { const auto it = models_.find(key); return it != models_.end() ? it->second : models_[key] = batch_.add(build); };
    const auto craft = [&](const Ride& r) {
        const Mat4 t = Mat4::translation(r.at) * Mat4::rotationY(r.yaw * kDeg2Rad) * Mat4::rotationX(-r.pitch * kDeg2Rad) * Mat4::rotationX(-r.nose * kDeg2Rad) * Mat4::rotationZ(r.roll * kDeg2Rad); const int m = machine(r); batch_.place(m, t);
        if (r.craft == Craft::Car) for (const vehiclemesh::Wheel& k : wheels_[m]) batch_.move(m, k.from, k.to, Mat4::translation(r.at) * Mat4::rotationY(r.yaw * kDeg2Rad) * Mat4::rotationX(-r.pitch * kDeg2Rad) * Mat4::translation(k.hub) * Mat4::rotationY(k.steers ? -r.steer * kDeg2Rad : 0.0f) * Mat4::rotationX(std::fmod(r.rolled / std::max(0.01f, k.radius), kTwoPi)) * Mat4::translation(k.hub * -1.0f));
        if (r.craft == Craft::Helicopter) { const int rotor = model(kRotor, [](MeshBuilder& mb) { for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.rotateY(float(i) * 90.0f); mb.addBox({0.42f, 0, 0}, {0.8f, 0.008f, 0.045f}, palette::hex("34373C")); mb.popMatrix(); } mb.addCylinder({0, -0.02f, 0}, 0.04f, 0.03f, 0.04f, 10, palette::hex("55595E"), true); }); batch_.place(rotor, t * Mat4::translation({0, 0.54f, -0.02f}) * Mat4::rotationY(std::fmod(r.spin, 360.0f) * kDeg2Rad)); }
    };
    for (const Ride& r : parked_) craft(r);
    if ((mode_ == Mode::Drive || mode_ == Mode::Fly) && !first_) craft(ride_);
    if ((mode_ == Mode::Walk || mode_ == Mode::Inside || mode_ == Mode::Shift) && !first_) {
        const Mat4 t = Mat4::translation(at_ + Vec3{0, swimming_ ? 0.06f : 0, 0}) * Mat4::rotationY(face_ * kDeg2Rad) * Mat4::rotationX(swimming_ ? 1.15f : 0.0f);
        const Mood mood = citizenmesh::mood(seed_ + 5u, clock_, false, 0.2f, 0, at_);
        if (mode_ == Mode::Shift) { const int a = body(citizenmesh::kStand), k = body(citizenmesh::kWork); batch_.place(a, k, 0.5f - 0.5f * std::cos(clock_ * kTwoPi), t, mood); }
        else if (!standing_) { const int a = body(citizenmesh::kRun + 5); batch_.place(a, a, 0, t, mood); }
        else if (motion::ready()) { Mood now = mood; now.act = citizenmesh::acting(seed_, citizenmesh::gaitOf(int32_t(seed_ & 0x7FFFFFFF), citizenmesh::self(seed_, sex_)), stride_, smoothstepf(0.012f, 0.10f, pace_), smoothstepf(0.45f, 0.65f, pace_), 0, clock_); const int a = body(citizenmesh::kStand); batch_.place(a, a, 0, t, now); }
        else if (pace_ > 0.6f || pace_ < 0.012f) { const citizenmesh::Step q = citizenmesh::step(stride_, true); const int a = body(pace_ < 0.012f ? citizenmesh::kStand : q.a), k = body(pace_ < 0.012f ? citizenmesh::kStand : q.b); batch_.place(a, k, q.mix, t, mood); }
        else { const citizenmesh::Step q = citizenmesh::step(stride_, false); const float into = smoothstepf(0.012f, 0.084f, pace_); const int still = body(citizenmesh::kStand), a = body(q.a), k = body(q.b); batch_.place(into < 1.0f ? still : a, into < 1.0f ? (q.mix < 0.5f ? a : k) : k, into < 1.0f ? into : q.mix, t, mood); }
    }
    if (mode_ != Mode::Sport) { batch_.upload(); return; }
    const BuildingInstance* b = venue(w); if (!b) { batch_.upload(); return; }
    const Mat4 frame = Mat4::translation(b->worldCentre) * Mat4::rotationY(float(b->rotation) * 90.0f * kDeg2Rad); const float base = game_ == Game::Golf || game_ == Game::Range ? 0.055f : game_ == Game::IceShots ? 0.035f : 0.04f;
    // You, beside the ball.
    const bool timed = game_ == Game::Batting || game_ == Game::Rally; const Vec3 dir = facing(sway_ - aim_ * (timed ? 0 : 1)), side = rightOf(dir); Vec3 me = spot_ - dir * (game_ == Game::Hoops ? 0.06f : 0.10f) - side * (game_ == Game::Hoops ? 0.0f : 0.07f); if (timed) me = spot_ - side * 0.10f + Vec3{game_ == Game::Rally ? aim_ * clampf(flight_ / pitchFor_, 0, 1) : 0, 0, 0}; me.y = base;
    const float faceTo = (game_ == Game::Golf || game_ == Game::Range || game_ == Game::Batting ? 62.0f : 0.0f); const bool joy = after_ > 0 && scored_;
    const Mat4 you = frame * Mat4::translation(me + Vec3{0, joy ? 0.04f * std::fabs(std::sin(clock_ * 8)) : 0, 0}) * Mat4::rotationY((sway_ - faceTo) * kDeg2Rad) * Mat4::rotationX(lean_ * 0.4f);
    if (golfing()) {
        // Side on to where it is going, with both hands on the club.
        const bool putt = putting(); const int from = putt ? citizenmesh::kPutt : citizenmesh::kSwing; float& reach = reach_[putt]; if (reach <= 0) { citizenmesh::Look self = citizenmesh::self(seed_, sex_); MeshBuilder one; citizenmesh::build(one, CitizenRole::Resident, int32_t(seed_ & 0x7FFFFFFF), from, 0, nullptr, &self); reach = citizenmesh::golfBall(); } int a = int(club_), k = a + 1; float mix = club_ - float(a);
        if (putt && swinging_ == 2) { a = club_ < 1 ? 0 : 3 + int(club_); k = 4 + int(club_); } const int last = (putt ? citizenmesh::kPutts : citizenmesh::kSwings) - 1; a = std::min(a, last); k = std::min(k, last);
        const float feet = game_ == Game::MiniGolf ? minigolf::kFloor : base, way = sway_ - aim_ - 90.0f; const Vec3 stand = Vec3{spot_.x, feet, spot_.z} - facing(way) * reach; const Mat4 there = frame * Mat4::translation(stand) * Mat4::rotationY(way * kDeg2Rad);
        if (joy) batch_.place(body(citizenmesh::kCheer), there * Mat4::translation({0, 0.03f * std::fabs(std::sin(clock_ * 7)), 0})); else { const int one = body(from + a), two = body(from + k); batch_.place(one, two, mix, there, citizenmesh::mood(seed_ + 5u, clock_, false, 0.2f, 0, at_)); }
    } else batch_.place(body(joy ? citizenmesh::kCheer : lean_ > 0.2f ? 2 : charging_ ? 8 : citizenmesh::kStand), you);
    if (game_ == Game::Batting) { const int bat = model(kBat, [](MeshBuilder& mb) { mb.addCylinder({}, 0.006f, 0.012f, 0.2f, 7, palette::hex("D9B77A"), true); }); batch_.place(bat, you * Mat4::translation({0.05f, 0.21f, 0.03f}) * Mat4::rotationY(lean_ * 5) * Mat4::rotationX(lean_ > 0 ? 1.4f : -0.6f)); }
    if (game_ == Game::Rally) { const int bat = model(kRacket, [](MeshBuilder& mb) { mb.addCylinder({}, 0.005f, 0.005f, 0.08f, 6, palette::hex("30343A"), true); mb.addBox({0, 0.115f, 0}, {0.06f, 0.075f, 0.006f}, palette::hex("E9EDE2")); }); batch_.place(bat, you * Mat4::translation({-0.07f, 0.17f, 0.04f}) * Mat4::rotationX(0.5f + lean_ * 2)); }
    if (game_ == Game::IceShots) { const int stick = model(kStick, [](MeshBuilder& mb) { mb.pushMatrix(); mb.rotateX(-24); mb.addGroundedBox({}, {0.008f, 0.2f, 0.008f}, palette::hex("B9BEC4")); mb.popMatrix(); mb.addBox({0, 0.01f, 0.02f}, {0.012f, 0.02f, 0.05f}, palette::hex("2B2E33")); }); batch_.place(stick, you * Mat4::translation({0.0f, 0.0f, 0.11f}) * Mat4::rotationZ(charging_ ? 0.7f : -lean_)); }
    if (game_ == Game::Penalties || game_ == Game::IceShots) { const float dive = clampf(flight_ * 3, 0, 1) * (keeperTo_ > 0.01f ? 1.0f : keeperTo_ < -0.01f ? -1.0f : 0.0f) * (flight_ >= 0 || after_ > 0 ? 1 : 0); batch_.place(body(flight_ >= 0 ? citizenmesh::kCheer : citizenmesh::kStand, true), frame * Mat4::translation({goal_.x - 0.05f, base + 0.03f * std::fabs(dive), keeper_ - dive * 0.09f}) * Mat4::rotationY(-kPi * 0.5f) * Mat4::rotationZ(dive * 1.0f)); }
    // The ball.
    const int64_t kind = game_ == Game::IceShots ? kPuck : game_ == Game::FieldGoals ? kOval : game_ == Game::MiniGolf ? kMini : game_ == Game::Golf || game_ == Game::Range ? kSmall : game_ == Game::Batting || game_ == Game::Rally ? kTennis : kBall; const Game g = game_;
    const int ball = model(kind * 10 - int64_t(g == Game::Hoops || g == Game::Rally), [&](MeshBuilder& mb) { switch (g) { case Game::IceShots: mb.addCylinder({0, -0.008f, 0}, 0.022f, 0.022f, 0.012f, 14, palette::hex("15171A"), true); break; case Game::FieldGoals: mb.addFacetedSphere({}, {0.02f, 0.034f, 0.02f}, 8, 10, palette::hex("7A3F20")); break; case Game::MiniGolf: mb.addFacetedSphere({}, Vec3{minigolf::kBall}, 9, 14, palette::hex("FF7A2A")); break; case Game::Golf: case Game::Range: mb.addFacetedSphere({}, Vec3{0.0065f}, 7, 9, palette::hex("FFFFFF")); break; case Game::Batting: mb.addFacetedSphere({}, Vec3{0.014f}, 7, 9, palette::hex("FAFAF4")); break; case Game::Rally: mb.addFacetedSphere({}, Vec3{0.014f}, 7, 9, palette::hex("D8F03C")); break; case Game::Hoops: mb.addFacetedSphere({}, Vec3{0.030f}, 9, 12, palette::hex("D9702A")); break; default: mb.addFacetedSphere({}, Vec3{0.026f}, 9, 12, palette::hex("F7F7F2")); } });
    batch_.place(ball, frame * Mat4::translation(ball_) * Mat4::rotationX(flight_ > 0 ? flight_ * 9 : 0));
    // Chevrons along the ground, showing the aim.
    if (flight_ < 0 && after_ <= 0 && !timed) { const int arrow = model(kArrow, [](MeshBuilder& mb) { const Color c = palette::hex("FFD23E").withAlpha(0.0f); mb.addTriangle({-0.022f, 0, 0}, {0, 0, 0.035f}, {0.022f, 0, 0}, c); }); for (int i = 0; i < 6; ++i) { Vec3 p = spot_ + dir * (0.09f + 0.075f * float(i) + 0.03f * std::fmod(clock_ * 1.6f, 1.0f)); p.y = base + 0.025f; batch_.place(arrow, frame * Mat4::translation(p) * Mat4::rotationY((sway_ - aim_) * kDeg2Rad)); } }
    at_ = toWorld(*b, me); batch_.upload();
}

void Player::effects(Particles& p, float night) const {
    if (!on()) return;
    if (round_ || (call_ && mode_ == Mode::Drive)) for (int i = 0; i < 14; ++i) { const float u = std::fmod(clock_ * 0.35f + float(i) / 14.0f, 1.0f); p.sprite(target_ + Vec3{0, 0.1f + u * 2.6f, 0}, 0.34f - 0.12f * u, Color{1.0f, 0.75f, 0.18f, 0.55f * (1 - u)}, 1.0f, -1.0f); }
    for (const Burst& b : bursts_) for (int i = 0; i < 16; ++i) { const float a = float(i) * 2.4f, r = std::min(b.age * 2.4f, 1.1f) * (0.4f + 0.06f * float(i)); p.sprite(b.at + Vec3{std::cos(a) * r, 0.2f + b.age * (0.3f + 0.05f * float(i % 5)), std::sin(a) * r}, 0.5f + b.age * 0.35f, b.age < 0.7f ? Color{1.0f, 0.55f, 0.15f, 0.9f} : Color{0.14f, 0.13f, 0.12f, std::max(0.0f, 0.6f - b.age * 0.12f)}, b.age < 0.7f ? 1.0f : 0.0f, float(i)); }
    if ((mode_ == Mode::Drive) && night > 0.3f) { const Vec3 f = facing(ride_.yaw), s = rightOf(f); const float h = vehiclemesh::length(ride_.kind) * 0.5f; for (float e : {-0.07f, 0.07f}) { p.sprite(ride_.at + f * (h + 0.02f) + s * e + Vec3{0, 0.1f, 0}, 0.14f, Color{1.0f, 0.93f, 0.75f, 0.8f * night}, 1.0f, -1.0f); p.sprite(ride_.at - f * (h + 0.02f) + s * e + Vec3{0, 0.1f, 0}, 0.1f, Color{1.0f, 0.12f, 0.08f, 0.8f * night}, 1.0f, -1.0f); } }
    if (mode_ == Mode::Fly && ride_.craft == Craft::Jet && ride_.throttle > 0.3f && !first_) { const float a = ride_.pitch * kDeg2Rad; const Vec3 f = facing(ride_.yaw) * std::cos(a) + Vec3{0, std::sin(a), 0}; for (int i = 0; i < 6; ++i) p.sprite(ride_.at - f * (0.74f + 0.07f * float(i)) + Vec3{0, 0.2f, 0}, 0.16f - 0.018f * float(i), Color{1.0f, 0.55f + 0.05f * float(i), 0.25f, 0.8f * ride_.throttle}, 1.0f, -1.0f); }
}

// Over the shoulder, or through your own eyes.
void Player::look(Camera& camera, const World& w) {
    if (!on()) return;
    const float a = heading_ * kDeg2Rad, p = pitch_ * kDeg2Rad; const Vec3 ahead{std::sin(a) * std::cos(p), std::sin(p), std::cos(a) * std::cos(p)}, level = facing(heading_); Vec3 eye, way = ahead, up{0, 1, 0};
    if (mode_ == Mode::Watch) eye = seat_ + Vec3{0, 0.15f, 0} + level * 0.02f;
    else if (mode_ == Mode::Fly) {
        const float size = ride_.craft == Craft::Airliner ? 1.35f : ride_.craft == Craft::Jet ? 1.0f : 0.85f;
        if (first_) { const float q = ride_.pitch * kDeg2Rad; way = facing(ride_.yaw) * std::cos(q) + Vec3{0, std::sin(q), 0}; const Vec3 r = rightOf(facing(ride_.yaw)); up = Vec3{0, std::cos(ride_.roll * kDeg2Rad), 0} + r * std::sin(ride_.roll * kDeg2Rad); eye = ride_.at + Vec3{0, 0.32f * size, 0} + way * 0.2f; }
        else { eye = ride_.at + Vec3{0, 0.35f + 0.42f * size, 0} - ahead * (2.1f * size); if (ride_.airborne && ride_.craft != Craft::Helicopter) { const float q = ride_.roll * 0.25f * kDeg2Rad; up = Vec3{0, std::cos(q), 0} + rightOf(level) * std::sin(q); } }
    } else if (mode_ == Mode::Drive) { const bool tall = vehiclemesh::length(ride_.kind) > 0.72f; eye = first_ ? ride_.at + Vec3{0, tall ? 0.285f : 0.145f, 0} + facing(ride_.yaw) * (tall ? vehiclemesh::length(ride_.kind) * 0.5f + 0.01f : 0.09f) : ride_.at + Vec3{0, tall ? 0.52f : 0.27f, 0} - ahead * (tall ? 1.7f : 0.95f); }
    else if (mode_ == Mode::Sport) { const bool golf = golfing(), mini = game_ == Game::MiniGolf; const BuildingInstance* b = venue(w); const Vec3 from = b ? toWorld(*b, spot_) : at_; const bool chase = golf && !mini && flight_ >= (putting() ? 0.0f : 0.55f); const Vec3 on = (chase || (mini && flight_ >= 0)) && b ? toWorld(*b, ball_) : from; const bool bat = game_ == Game::Batting, court = game_ == Game::Rally; const bool bay = game_ == Game::Range && !chase; eye = on + Vec3{0, bay ? 0.30f : mini ? 0.33f : golf ? (chase ? 0.42f : 0.27f) : bat ? 0.24f : 0.36f, 0} - level * (bay ? 0.47f : mini ? 0.44f : golf ? (chase ? 0.85f : 0.52f) : bat ? 0.17f : court ? 0.40f : 0.72f) + rightOf(level) * (bay ? 0.02f : golf ? 0.0f : bat ? 0.09f : 0.10f); way = facing(heading_) * std::cos(p) + Vec3{0, std::sin(p), 0}; }
    else if (first_) eye = at_ + Vec3{0, 0.186f, 0} + level * 0.018f;
    else {
        // Step in close when there is a wall behind.
        const Vec3 head = at_ + Vec3{0, 0.215f, 0}; float back = 0.60f;
        for (float s = 0.08f; s <= 0.60f; s += 0.05f) { const Vec3 q = head - ahead * s; const BuildingInstance* b = w.buildings.at({int(std::floor(q.x)), int(std::floor(q.z))}); if (!b || !b->def) continue; const Shell& sh = shell(*b); const Vec3 l = toLocal(*b, q); const int x = int((l.x + float(b->def->sizeX) * 0.5f) * kCells), z = int((l.z + float(b->def->sizeZ) * 0.5f) * kCells); if (x >= 0 && z >= 0 && x < sh.w && z < sh.d && sh.high[size_t(z * sh.w + x)] > l.y && (l.y > 0.62f || sh.tall[size_t(z * sh.w + x)])) { back = std::max(0.1f, s - 0.1f); break; } }
        eye = head - ahead * back + rightOf(level) * (0.055f * std::min(1.0f, back)) + Vec3{0, 0.03f, 0};
    }
    if (mode_ != Mode::Watch) { float lowest = eye.y; const Coord c{int(std::floor(eye.x)), int(std::floor(eye.z))}; if (w.grid.inBounds(c)) { lowest = w.grid.sampleHeight(eye.x, eye.z) + 0.045f; float level_ = 0; if (wet(w, eye, level_)) lowest = std::max(lowest, level_ + 0.06f); } else lowest = 0.1f; eye.y = std::max(eye.y, lowest); }
    camera.setFocus(at_); camera.setDistance(16.0f); camera.ride(eye, way, up);
}

} // namespace cityscape
