#include "math/bend.h"
#include "world/region.h"
#include "math/scale.h"
#include "agents/agent_manager.h"
#include "render/quality.h"
#include "sim/emergencies.h"
#include "sim/opinions.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cstring>
#include <unordered_set>
#include <cmath>

namespace cityscape {
namespace {

// Vehicles keep to their own side of the centre line, pedestrians keep to the kerb.
constexpr float kVehicleLane    = 0.17f;
constexpr float kPedestrianLane = 0.44f;
constexpr float kS = scale::kStreet;

float shortestTurn(float from, float to) {
    float delta = std::fmod(to - from + 540.0f, 360.0f) - 180.0f;
    return delta;
}

} // namespace

// Corners that are the same in every way are kept once. Wheels stay in runs of their own, since they turn.
AgentManager::Template AgentManager::welded(const std::vector<Vertex>& v, const std::vector<uint32_t>& index, std::vector<vehiclemesh::Wheel> wheels) {
    Template t; std::vector<uint32_t> to(v.size()); std::unordered_map<uint64_t, uint32_t> made; std::vector<uint32_t> ends; for (const auto& w : wheels) { ends.push_back(w.from); ends.push_back(w.to); }
    const auto start = [&](size_t i) { return std::find(ends.begin(), ends.end(), uint32_t(i)) != ends.end(); }; std::vector<uint32_t> at(v.size() + 1);
    for (size_t i = 0; i < v.size(); ++i) {
        if (start(i)) made.clear(); at[i] = uint32_t(t.vertices.size());
        const Vertex& p = v[i]; uint64_t h = 1469598103934665603ull; const auto in = [&](uint64_t x) { h = (h ^ x) * 1099511628211ull; h ^= h >> 29; };
        for (float x : {p.position.x, p.position.y, p.position.z}) in(uint64_t(int64_t(std::lround(x * 20000.0f)) + 100000)); for (float x : {p.normal.x, p.normal.y, p.normal.z}) in(uint64_t(std::lround(x * 40.0f) + 100)); in(p.color); uint32_t s; std::memcpy(&s, &p.surface, 4); in(s);
        const auto [it, fresh] = made.try_emplace(h, uint32_t(t.vertices.size())); if (fresh) t.vertices.push_back(p); to[i] = it->second;
    }
    at[v.size()] = uint32_t(t.vertices.size());
    for (size_t i = 0; i + 2 < index.size(); i += 3) { const uint32_t a = to[index[i]], b = to[index[i + 1]], c = to[index[i + 2]]; if (a != b && b != c && a != c) { t.indices.push_back(a); t.indices.push_back(b); t.indices.push_back(c); } }
    for (auto& w : wheels) { w.from = at[w.from]; w.to = at[w.to]; } t.wheels = std::move(wheels); return t;
}

void AgentManager::initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed) {
    rng_.reseed(seed);
    pathfinder_.initialise(grid.width(), grid.depth());
    traffic_.initialise(grid, seed ^ 0x7CA2);
    agents_.clear();
    templates_.clear(); middle_.clear(); lite_.clear(); still_.clear(); bays_.clear();

    // Build the mesh library once: a few variants of each vehicle kind, then
    // the pedestrian roles.
    MeshBuilder builder;
    for (auto* all : {&templates_, &middle_, &lite_, &still_}) all->resize(size_t(int(VehicleKind::Count) * Traffic::kVariants));

    people_.clear();
    builder.clear(); citizenmesh::pram(builder, citizenmesh::marks().c[citizenmesh::Dye::Extra]); pram_ = {builder.vertices(), builder.indices()};
    builder.clear(); citizenmesh::baby(builder, citizenmesh::marks()); baby_ = {builder.vertices(), builder.indices()};

    builder.clear(); citizenmesh::shopping(builder);
    bagTemplate_ = {builder.vertices(), builder.indices()};
    // Lamps for the face of a signal, and the two little men.
    const Color lens[] = {palette::hex("FF3B2B"), palette::hex("FFB52E"), palette::hex("3CF08A")};
    for (int i = 0; i < 5; ++i) {
        builder.clear();
        for (int back = 0; back < (i < 3 ? 1 : 2); ++back) {
            builder.pushMatrix(); builder.scale(scale::kStreet); builder.rotateY((i < 3 ? 0.0f : 90.0f) + float(back) * 180.0f);
            if (i < 3) {
                const float y = 0.688f - 0.088f * float(i); const auto at = [&](int q) { const float a = float(q) / 12.0f * kTwoPi; return Vec3{std::cos(a) * 0.031f, y + std::sin(a) * 0.031f, 0.0605f}; };
                for (int k = 0; k < 12; ++k) builder.addTriangle({0, y, 0.0605f}, at(k), at(k + 1), lens[i].withAlpha(0.0f));
            } else {
                const Color c = lens[i == 3 ? 0 : 2].withAlpha(0.0f); const float y = i == 3 ? 0.368f : 0.322f;
                builder.addPanel({0, y - 0.004f, 0.0440f}, 0.011f, 0.020f, c); builder.addPanel({0, y + 0.012f, 0.0440f}, 0.008f, 0.008f, c); builder.addPanel({i == 3 ? 0.0f : 0.006f, y - 0.018f, 0.0440f}, 0.008f, 0.012f, c);
            }
            builder.popMatrix();
        }
        lampTemplates_[i] = {builder.vertices(), builder.indices()};
    }

    // Index the tiles agents can start from.
    drivable_.clear();
    walkable_.clear();
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            if (roads.isDrivable(c)) drivable_.push_back(c);
            if (roads.isWalkable(c)) walkable_.push_back(c);
        }
}

Coord AgentManager::randomTile(const RoadNetwork& roads, Rng& rng, bool onFoot) const {
    (void)roads;
    const std::vector<Coord>& pool = onFoot ? walkable_ : drivable_;
    if (pool.empty()) return Coord::invalid();
    return pool[size_t(rng.range(0, int(pool.size())))];
}

bool AgentManager::chooseRoute(const RoadNetwork& roads, Agent& agent, Rng& rng) {
    const Coord from = agent.path.empty()
                     ? randomTile(roads, rng, agent.onFoot)
                     : agent.path[std::min(agent.pathIndex, agent.path.size() - 1)];
    if (!from.valid()) return false;

    // A handful of attempts: many random pairs are on disconnected fragments,
    // and retrying is far cheaper than searching the whole map for a partner.
    for (int attempt = 0; attempt < 6; ++attempt) {
        const Coord to = randomTile(roads, rng, agent.onFoot);
        if (!to.valid() || to == from) continue;
        if (gridmath::manhattan(from, to) < 6) continue;
        if (pathfinder_.find(roads, from, to, agent.onFoot, agent.path)) {
            agent.pathIndex = 0;
            if (agent.position.x == 0.0f && agent.position.z == 0.0f) agent.position = {float(from.x) + 0.5f + (rng.chance(0.5f) ? 1.0f : -1.0f) * roads.walkLane(from, false, 0.44f), agent.position.y, float(from.z) + 0.5f + (rng.chance(0.5f) ? 1.0f : -1.0f) * roads.walkLane(from, true, 0.44f)};
            layOut(roads, agent, nullptr);
            return true;
        }
    }
    return false;
}

void AgentManager::setPlaces(const BuildingRegistry& registry, const Matches& matches, const MusicScene& music, float hour) {
    places_.gather(registry, matches, music, hour);
}

std::vector<int> AgentManager::census() const {
    std::vector<int> n(size_t(Want::Count), 0);
    for (const Agent& a : agents_) if (a.onFoot) ++n[size_t(a.mind.want)];
    return n;
}

void AgentManager::setHomes(const BuildingRegistry& registry, const Families& families, double day) {
    homes_.clear();
    for (const BuildingInstance& b : registry.buildings())
        if (b.def && b.occupants > 0) homes_.push_back(b.id);
    if (homes_.empty()) return;
    using citizenmesh::Stage;
    static const Color kHair[] = {palette::hex("17120F"), palette::hex("33241A"), palette::hex("5A3D26"), palette::hex("7E3B20"), palette::hex("B48A4E")}, kEyes[] = {palette::hex("3E2618"), palette::hex("6B4A26"), palette::hex("5E7350"), palette::hex("4A6E8C")};
    const auto dyeOf = [&](const Household& h, const Member& m) {
        const uint32_t s = uint32_t(std::hash<std::string>{}(h.nameOf(size_t(&m - h.members.data())))) ^ uint32_t(m.slot * 977);
        const Stage stage = m.age < 5 ? Stage::Toddler : m.age < 13 ? Stage::Child : m.age < 18 ? Stage::Teen : m.age > 65 ? Stage::Elder : Stage::Adult;
        const float grey = clampf((float(m.age) - 44.0f) / 26.0f + float(s % 100u) * 0.004f - 0.2f, 0.0f, 1.0f);
        return citizenmesh::dress(s, citizenmesh::skinColour(m.genes.tone()), lerp(kHair[m.genes.hair()], palette::hex(s & 1u ? "C4C2BC" : "9C9A95"), grey), kEyes[m.genes.eyes()], m.woman, stage);
    };
    const auto roleOf = [&](const Member& m, uint32_t s) {
        if (m.child) return m.age < 5 ? CitizenRole::Child : CitizenRole::Student; if (m.job == "At university") return CitizenRole::Student;
        const auto is = [&](std::initializer_list<const char*> l) { for (const char* w : l) if (m.job.rfind(w, 0) == 0) return true; return false; };
        if (is({"Police", "Detective"})) return CitizenRole::Officer; if (is({"Firefighter", "Watch"})) return CitizenRole::Firefighter; if (is({"Nurse", "Paramedic", "Surgeon"})) return CitizenRole::Medic; if (is({"Farm"})) return CitizenRole::Farmer;
        if (is({"Machinist", "Welder", "Factory", "Fork", "Electrician", "Plant", "Mechanic", "Groundskeeper", "Aircraft eng", "Baggage"})) return CitizenRole::Worker;
        return s % 4u == 0 ? CitizenRole::Shopper : CitizenRole::Resident;
    };
    const auto settle = [&](Agent& a, const Household& h, size_t me) {
        const Member& m = h.members[me]; const uint32_t s = uint32_t(std::hash<std::string>{}(h.nameOf(me))) ^ uint32_t(m.slot * 977);
        a.name = h.nameOf(me); a.age = m.age; a.slot = m.slot; a.mind.work = m.work;
        a.title = m.job; if (m.work >= 0 && !m.child) { std::string where = registry.buildings()[size_t(m.work)].def->displayName; if (!where.empty()) where[0] = char(std::tolower(where[0])); a.title += " at the " + where; }
        a.family.clear();
        for (size_t k = 0; k < h.members.size(); ++k) if (k != me) a.family += (a.family.empty() ? "Lives with " : ", ") + h.members[k].first + " (" + h.relation(me, k) + ")";
        if (a.family.empty()) a.family = "Lives alone";
        a.look = {}; a.look.woman = m.woman; a.look.keyed = true; a.look.stage = m.age < 5 ? Stage::Toddler : m.age < 13 ? Stage::Child : m.age < 18 ? Stage::Teen : m.age > 65 ? Stage::Elder : Stage::Adult;
        { const float build = float(m.genes.copy[Genes::Build][0] + m.genes.copy[Genes::Build][1]) / 510.0f, eats = float(s >> 13 & 255u) / 255.0f, w = build * 0.55f + eats * 0.45f + (m.age > 40 ? 0.08f : 0.0f); a.look.frame = uint8_t(w < 0.36f ? 0 : w < 0.58f ? 1 : w < 0.74f ? 2 : 3); a.tall = 0.94f + 0.12f * (0.6f * float(m.genes.copy[Genes::Build][0]) / 255.0f + 0.4f * float(s >> 21 & 255u) / 255.0f); a.girth = 0.97f + 0.06f * float(s >> 3 & 63u) / 63.0f; }
        a.look.skin = uint8_t(m.genes.tone() > 0.55f ? 2 : m.genes.tone() > 0.30f ? 1 : 0); a.look.middle = m.age > 42;
        a.look.expecting = m.expecting && h.books.due - float(day) < 130.0f; a.dye = dyeOf(h, m); a.pram = false;
        a.templateIndex = int(roleOf(m, s >> 5)) * kLooks + int((s >> 9) % uint32_t(kLooks));
        a.size = (a.look.stage == Stage::Toddler ? 0.53f : a.look.stage == Stage::Child ? 0.73f : a.look.stage == Stage::Teen ? 0.93f : a.look.stage == Stage::Elder ? 0.96f : 1.0f) * (a.look.woman ? 0.945f : 1.015f);
        a.speed = ((a.look.stage == Stage::Elder ? 0.185f : 0.235f) + float(s % 100u) * 0.0006f) * kS * 1.15f;
        a.looks = std::string(Genes::hairName(m.genes.hair())) + (m.age > 62 ? " hair going grey, " : " hair, ") + Genes::eyeName(m.genes.eyes()) + " eyes"; a.looks[0] = char(std::toupper(a.looks[0]));
        // Out with the baby: in somebody's arms at first, then in the pram.
        for (const Member& k : h.members) if (k.age < 2 && m.slot < 2 && (h.members.size() < 3 || h.members[1].slot != 1 || int(h.books.seed & 1u) == m.slot)) { a.look.arms = k.age < 1 && (s & 64u) ? citizenmesh::Arms::Carry : citizenmesh::Arms::Push; a.pram = a.look.arms == citizenmesh::Arms::Push; a.babyDye = dyeOf(h, k); if (a.templateIndex / kLooks != int(CitizenRole::Resident)) a.templateIndex = int(CitizenRole::Resident) * kLooks + a.templateIndex % kLooks; }
    };
    const auto& all = registry.buildings();
    for (size_t i = 0; i < agents_.size(); ++i) {
        Agent& a = agents_[i]; if (!a.onFoot) continue;
        if (!a.name.empty() && std::binary_search(homes_.begin(), homes_.end(), a.homeId) && a.flat < Families::homesIn(all[size_t(a.homeId)])) {
            // Still themselves, but life moves on: older, promoted, a parent.
            const Household h = families.at(registry, a.homeId, a.flat, day); bool same = false;
            for (size_t m = 0; m < h.members.size() && !same; ++m) if (h.members[m].slot == a.slot && h.nameOf(m) == a.name && (a.with < 0 || (h.members[m].age < 13 && size_t(a.with) < agents_.size() && agents_[size_t(a.with)].homeId == a.homeId && agents_[size_t(a.with)].flat == a.flat))) { settle(a, h, m); same = true; }
            if (same) continue;
        }
        const CitizenRole was = CitizenRole(a.templateIndex / kLooks); const bool young = was == CitizenRole::Child || (was == CitizenRole::Student && a.age < 18); const uint32_t seed = personSeed(int(i));
        a.name.clear(); a.with = -1; a.mind.born(seed, was);
        if (young) {
            // Out with a parent, if one of the grown-ups about has children.
            for (int tries = 0; tries < 24 && a.with < 0; ++tries) {
                const int k = rng_.range(0, int(agents_.size())); const Agent& g = agents_[size_t(k)];
                if (size_t(k) == i || !g.onFoot || g.with >= 0 || g.name.empty() || g.slot > 1 || std::any_of(agents_.begin(), agents_.end(), [&](const Agent& o) { return o.with == k; })) continue;
                const Household h = families.at(registry, g.homeId, g.flat, day);
                for (size_t m = 0; m < h.members.size(); ++m) if (h.members[m].child && h.members[m].age > 1 && h.members[m].age < 13) { a.homeId = g.homeId; a.flat = g.flat; a.with = k; settle(a, h, m); break; }
            }
            if (a.with >= 0) continue;
        }
        for (int tries = 0; tries < 6 && a.name.empty(); ++tries) {
            a.homeId = homes_[size_t(rng_.range(0, int(homes_.size())))]; a.flat = rng_.range(0, std::max(1, Families::homesIn(all[size_t(a.homeId)])));
            const Household h = families.at(registry, a.homeId, a.flat, day); std::vector<size_t> fit;
            for (size_t m = 0; m < h.members.size(); ++m) if (young && tries < 5 ? h.members[m].child && h.members[m].age > 9 : h.members[m].age >= 18) fit.push_back(m);
            if (!fit.empty()) settle(a, h, fit[size_t(rng_.range(0, int(fit.size())))]);
        }
    }
}

AgentManager::Person AgentManager::person(int index) const {
    Person p;
    if (index < 0 || index >= int(agents_.size())) return p;
    const Agent& a = agents_[size_t(index)];
    if (!a.onFoot) return p;
    static const char* jobs[] = {"Resident", "Builder", "Farmer", "Child", "Police officer", "Firefighter", "Nurse", "Out shopping", "Student", "Soldier", "Sailor", "Pilot"};
    p.job = jobs[std::clamp(a.templateIndex / kLooks, 0, 11)];
    p.home = a.homeId;
    p.seed = personSeed(index);
    p.at = a.position;
    p.name = a.name; p.work = a.title; p.family = a.family; p.looks = a.looks; p.age = a.age; p.flat = a.flat; p.look = a.look; p.heading = a.heading;
    p.mind = &a.mind;
    p.inside = a.errand == Agent::Errand::Inside;
    p.valid = (!a.path.empty() || a.with >= 0) && !p.inside && (a.position.x != 0.0f || a.position.z != 0.0f);
    return p;
}

// Hands the crews to the traffic to drive, unless time is flying: then they
// keep to the city's clock and nobody could see the road anyway.
void AgentManager::sendCrews(float dt) {
    if (!emergencies_) return;
    behind_ = std::max(0.0f, behind_ + emergencies_->takeHours() * 7.5f - dt); hurried_ = std::max(0.0f, hurried_ - dt);
    if (behind_ > 1.5f) { behind_ = 0.0f; hurried_ = 3.0f; }
    std::vector<Traffic::Crew> out;
    for (Responder& r : emergencies_->crews()) {
        r.driven = hurried_ <= 0.0f && r.path.size() >= 2; if (!r.driven) continue;
        out.push_back({r.id, r.trip, r.kind == Trouble::Crime ? VehicleKind::PoliceCar : r.kind == Trouble::Fire ? VehicleKind::FireEngine : VehicleKind::Ambulance,
                       r.state == Responder::State::Going ? Traffic::Duty::Going : r.state == Responder::State::Working ? Traffic::Duty::Working : Traffic::Duty::Returning, &r.path, r.along, r.heading, r.position});
    }
    traffic_.setCrews(out);
}
void AgentManager::crewsBack() {
    if (!emergencies_) return;
    for (Responder& r : emergencies_->crews()) { Traffic::Crew c; c.id = r.id; if (r.driven && traffic_.whereIs(c)) { r.along = c.along; r.position = c.at; r.heading = c.heading; r.arrived = c.there && r.state == Responder::State::Going; } }
}

void AgentManager::addCrews(const RoadNetwork& roads) {
    if (!emergencies_) return;
    for (const Responder& r : emergencies_->responders()) {
        const VehicleKind kind = r.kind == Trouble::Crime ? VehicleKind::PoliceCar
                               : r.kind == Trouble::Fire  ? VehicleKind::FireEngine : VehicleKind::Ambulance;
        if (!r.driven) {
            appendTransformed(vehicleFor(kind, 0, 0.0f), Mat4::translation(r.position) * Mat4::rotationY(r.heading * kDeg2Rad));
            addBeam(roads, r.position, r.heading, vehiclemesh::length(kind));
        }
        if (r.state != Responder::State::Working) continue;
        const Incident* call = nullptr;
        for (const Incident& i : emergencies_->incidents()) if (i.id == r.incident) call = &i;
        if (!call) continue;
        // Two of them, between the kerb and the door, facing the trouble.
        const CitizenRole role = r.kind == Trouble::Crime ? CitizenRole::Officer
                               : r.kind == Trouble::Fire  ? CitizenRole::Firefighter : CitizenRole::Medic;
        const Vec3 road{float(call->road.x) + 0.5f, 0.0f, float(call->road.z) + 0.5f};
        Vec3 in{call->door.x - road.x, 0.0f, call->door.z - road.z};
        in = in.normalised();
        const Vec3 side{in.z, 0.0f, -in.x};
        for (int k = 0; k < 2; ++k) {
            Vec3 p = road + in * 0.465f + side * (k == 0 ? -0.24f : 0.2f);
            p.y = roads.walkYAt(p.x, p.z);
            const float facing = std::atan2(in.x, in.z) * kRad2Deg + (k == 0 ? 14.0f : -12.0f);
            // One gets on with it while the other looks on, turn about.
            const bool busy = std::fmod(clock_ * 0.35f + float(k) * 0.5f, 1.0f) < 0.6f;
            citizenmesh::Look look; look.keyed = true; look.woman = (r.incident + k) & 1; look.frame = uint8_t((r.incident + k * 2) & 3); const uint32_t s = uint32_t(r.incident * 7 + k);
            drawPerson(int(role), int(s % 4u), look, citizenmesh::dress(s, citizenmesh::skinColour(region::tone(float(s * 37u % 100u) * 0.01f)), palette::hex(s & 2u ? "2A1D15" : "5A3D26"), palette::hex("3E2618"), look.woman, citizenmesh::Stage::Adult), busy ? citizenmesh::kWork : citizenmesh::kStand,
                       Mat4::translation(p) * Mat4::rotationY(facing * kDeg2Rad));
        }
    }
}

// Turns a run of tiles into a walk: along one pavement, round the corners, and
// over the road only where there is a crossing, or straight over to a door on a
// street with no junction to cross at.
void AgentManager::layOut(const RoadNetwork& roads, Agent& a, const Vec3* door) {
    a.way.clear(); a.next = 0; a.crossing = false; a.waited = 0.0f; const std::vector<Coord>& p = a.path; const int n = int(p.size()); if (!n) return;
    const auto mid = [&](int i) { return Vec3{float(p[size_t(i)].x) + 0.5f, 0, float(p[size_t(i)].z) + 0.5f}; };
    const auto lane = [&](int i) { return roads.classAt(p[size_t(i)]) == RoadClass::Footpath ? 0.12f : kPedestrianLane; };
    // Beside the road that runs along x, or the one along z: further out where it is a wide avenue.
    const auto beside = [&](int i, bool alongX) { return roads.walkLane(p[size_t(i)], alongX, lane(i)); };
    const auto rightOf = [](const Vec3& d) { return Vec3{d.z, 0, -d.x}; };
    const auto ways = [&](int i) { return roads.waysAt(p[size_t(i)]); };
    const auto dirAt = [&](int i) {
        if (n == 1) return roads.maskAt(p[0]) & 3u ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
        const size_t k = size_t(std::min(i, n - 2)); return Vec3{float(p[k + 1].x - p[k].x), 0, float(p[k + 1].z - p[k].z)};
    };
    const auto add = [&](const Vec3& at, int tile, int cross = -1) { a.way.push_back({at, tile, cross, p[size_t(tile)]}); };
    int last = -1; for (int i = 0; i < n; ++i) if (ways(i) >= 3) last = i;
    const Vec3 end = dirAt(n - 1), start{a.position.x, 0, a.position.z}; float side = dot(start - mid(0), rightOf(dirAt(0))) < 0.0f ? -1.0f : 1.0f;
    const Vec3 to = door ? Vec3{door->x, 0, door->z} : Vec3{}; const float want = door ? (dot(to - mid(n - 1), rightOf(end)) < 0.0f ? -1.0f : 1.0f) : 0.0f;
    static const float cx[] = {1, -1, -1, 1}, cz[] = {1, 1, -1, -1}; static const int armBetween[] = {2, 1, 3, 0};      // the arm between a corner and the next one round
    const auto corner = [](const Vec3& v) { return v.z >= 0 ? (v.x >= 0 ? 0 : 1) : (v.x < 0 ? 2 : 3); };
    const auto cornerAt = [&](int i, int k) { return mid(i) + Vec3{cx[k] * beside(i, false), 0, cz[k] * beside(i, true)}; };
    for (int i = 0; i < n; ++i) {
        const Vec3 in = i > 0 ? dirAt(i - 1) : dirAt(0), out = dirAt(i); const bool final = i == n - 1;
        if (ways(i) >= 3) {
            const uint8_t mask = roads.maskAt(p[size_t(i)]);
            const int from = i == 0 ? corner(start - mid(0)) : corner(in * -1.0f + rightOf(in) * side);
            const auto armFrom = [&](int k, int by) { return armBetween[by > 0 ? k : (k + 3) & 3]; };
            const auto cost = [&](int goal, int by) { int c = 0; for (int k = from; k != goal; k = (k + by + 4) & 3) c += mask & (1u << armFrom(k, by)) ? 10 : 1; return c; };
            const auto least = [&](int goal) { return std::min(cost(goal, 1), cost(goal, -1)); };
            int goal = from; float then = side;
            if (final) { if (door) goal = corner(to - mid(i)); }
            else {
                const int r = corner(out + rightOf(out)), l = corner(out - rightOf(out));
                goal = i == last && want != 0.0f ? (want > 0 ? r : l) : least(r) == least(l) ? (side > 0 ? r : l) : least(r) < least(l) ? r : l; then = goal == r ? 1.0f : -1.0f;
            }
            add(cornerAt(i, from), i);
            const int by = cost(goal, 1) <= cost(goal, -1) ? 1 : -1;
            for (int k = from; k != goal;) { const int arm = armFrom(k, by); k = (k + by + 4) & 3; add(cornerAt(i, k), i, mask & (1u << arm) ? arm : -1); }
            side = then; continue;
        }
        if ((i == 0 || roads.isShoulder(p[size_t(i)])) && !final) continue;
        if (!final) { Vec3 at = mid(i) + rightOf(in) * (side * beside(i, std::fabs(in.x) > 0.5f)); if (std::fabs(dot(in, out)) < 0.5f) at += rightOf(out) * (side * beside(i, std::fabs(out.x) > 0.5f)); add(at, i); continue; }
        // The last stretch: abreast of the door, and over the road if need be.
        const Vec3 at = mid(i) + end * (door ? clampf(dot(to - mid(i), end), -0.42f, 0.42f) : 0.0f); const float out_ = beside(i, std::fabs(end.x) > 0.5f); add(at + rightOf(end) * (side * out_), i);
        if (want != 0.0f && want != side) add(at + rightOf(end) * (want * out_), i, 4);
    }
}

// Wait for the lights where there are some, and for a gap where there are not.
bool AgentManager::mayCross(const RoadNetwork& roads, const Agent& a, const Agent::Step& step) const {
    if (alarm_) return true;
    const Vec3 way{step.at.x - a.position.x, 0, step.at.z - a.position.z}; const int looks = way.length() > 1.4f ? 5 : 1; const bool lights = step.cross < 4 && roads.isSignalised(step.junction);
    if (lights && !traffic_.heldAt(roads, step.junction, step.cross >= 2)) return false;
    // At a zebra people go over together and then let the traffic through.
    if (!lights && step.cross < 4 && cars_.size() > 8 && std::fmod(clock_ + float((step.junction.x * 5 + step.junction.z * 11) % 8), 8.0f) > 3.2f) return false;
    const bool bold = a.waited > (step.cross < 4 ? 2.5f : 9.0f);        // nobody waits for ever
    for (int q = 0; q < looks; ++q) for (const Traffic::Sighting& c : cars_) {
        const Vec3 half = Vec3{a.position.x, 0, a.position.z} + way * (looks == 1 ? 0.5f : 0.11f + 0.195f * float(q));
        const float dx = half.x - c.at.x, dz = half.z - c.at.z; if (std::fabs(dx) > 1.7f || std::fabs(dz) > 1.7f || std::fabs(c.at.y - a.position.y) > 0.5f) continue;
        const float h = c.heading * kDeg2Rad, along = dx * std::sin(h) + dz * std::cos(h), across = dx * std::cos(h) - dz * std::sin(h), body = vehiclemesh::length(c.kind) * 0.5f;
        if (std::fabs(across) > 0.40f) continue;
        if (std::fabs(along) < body + 0.07f) return false;                                      // on the crossing now
        if (!lights && c.speed > 0.15f && along > 0.0f && along < body + (bold ? 0.35f : 0.4f + c.speed * 1.6f)) return false;
    }
    return true;
}

// Weighs up what to do next and sets off. False for a walk with no purpose.
bool AgentManager::goSomewhere(const RoadNetwork& roads, Agent& agent, int index) {
    (void)index;
    const Coord from = agent.path.empty() ? randomTile(roads, rng_, true) : agent.path[std::min(agent.pathIndex, agent.path.size() - 1)];
    if (!from.valid()) return false;
    const CitizenRole role = CitizenRole(agent.templateIndex / kLooks);
    Outing o = decide(agent.mind, places_, agent.homeId, from, role, hour_, wet_, rng_);
    if (alarm_) for (const Spot& p : places_.of[size_t(Want::Home)]) if (p.id == agent.homeId) o = {&p, Want::Home, 9.0f};
    agent.mind.want = o.want; agent.mind.going = o.place ? o.place->id : -1; agent.mind.where = o.place ? o.place->name : std::string();
    const Coord to = o.place ? roads.spineOf(o.place->road) : Coord::invalid();
    if (!o.place || !roads.isWalkable(to)) { agent.mind.want = Want::Stroll; return false; }
    if (from == to) agent.path.assign(1, from);
    else if (!pathfinder_.find(roads, from, to, true, agent.path)) { agent.mind.want = Want::Stroll; return false; }
    agent.pathIndex = 0;
    if (agent.position.x == 0.0f && agent.position.z == 0.0f) agent.position = {float(from.x) + 0.5f + (rng_.chance(0.5f) ? 1.0f : -1.0f) * roads.walkLane(from, false, 0.44f), 0.0f, float(from.z) + 0.5f + (rng_.chance(0.5f) ? 1.0f : -1.0f) * roads.walkLane(from, true, 0.44f)};
    agent.errand = Agent::Errand::Walking;
    agent.shopId = o.place->id;
    agent.door   = o.place->door;
    layOut(roads, agent, &agent.door);
    return true;
}

// People who pass each other and could do with some company stop to talk.
void AgentManager::meetOthers() {
    std::unordered_map<int64_t, std::vector<int>> near;
    const auto key = [](const Vec3& p) { return (int64_t(std::floor(p.x)) << 32) ^ uint32_t(int(std::floor(p.z))); };
    for (size_t i = 0; i < agents_.size(); ++i) {
        Agent& a = agents_[i];
        if (!a.onFoot || a.with >= 0 || a.path.size() < 2 || a.crossing || a.waited > 0.0f || a.errand == Agent::Errand::Inside || a.errand == Agent::Errand::ToDoor || a.errand == Agent::Errand::Leaving || a.mind.chatting > 0.0f || a.mind.notAgain > 0.0f) continue;
        auto& cell = near[key(a.position)];
        for (int k : cell) {
            Agent& b = agents_[size_t(k)];
            const Vec3 d = b.position - a.position; const float far = std::hypot(d.x, d.z);
            if (b.mind.chatting > 0.0f || b.crossing || far > 0.36f || far < (a.pram || b.pram ? 0.21f : 0.10f) || a.mind.need[3] + b.mind.need[3] < 0.75f) continue;
            const float t = rng_.range(3.5f, 9.0f);
            a.mind.chatting = b.mind.chatting = t; a.mind.notAgain = b.mind.notAgain = 5.0f;
            a.mind.friendName = b.name; b.mind.friendName = a.name;
            a.mind.need[3] *= 0.35f; b.mind.need[3] *= 0.35f;
            // An arm's length apart, or the length of a pram.
            const float room = (a.pram || b.pram ? 0.40f : 0.21f) * kS; const Vec3 way = far > 0.02f ? Vec3{d.x / far, 0, d.z / far} : Vec3{0, 0, 1};
            static_cast<void>(room); a.face = b.face = true; a.faceTo = std::atan2(way.x, way.z) * kRad2Deg; b.faceTo = a.faceTo + 180.0f; ++chats_;
            break;
        }
        if (a.mind.chatting <= 0.0f) cell.push_back(int(i));
    }
}

// Handles the part of a trip that is off the road. True while it is in charge.
bool AgentManager::runErrand(const RoadNetwork& roads, Agent& agent, float dt) {
    using Errand = Agent::Errand;
    if (agent.errand == Errand::None) return false;
    const bool arrived = agent.next >= agent.way.size();
    if (agent.errand == Errand::Walking) {
        if (!arrived) return false;
        agent.errand = Errand::ToDoor;
    }

    if (agent.errand == Errand::Inside) {
        ++inside_;
        agent.inside -= dt;
        if (agent.inside > 0.0f) return true;
        const Spot* was = places_.find(agent.shopId);
        for (const Spot& p : places_.of[size_t(agent.mind.want)]) if (p.id == agent.shopId) was = &p;
        if (was) agent.mind.did(*was, agent.bagHours, rng_);
        if (agent.mind.want == Want::Shop || agent.mind.want == Want::Eat) {
            ++purchases_;
            if (onPurchase) onPurchase(agent.shopId, agent.door);
            if (agent.mind.want == Want::Shop) agent.bag = 45.0f;
        }
        agent.errand = Errand::Leaving;
    }

    const Coord kerbTile = agent.path.empty() ? Coord{} : agent.path.back();
    Vec3 goal = agent.door;
    if (agent.errand == Errand::Leaving) {
        // Back to the pavement on the shop's side of the road.
        const Vec3 mid{float(kerbTile.x) + 0.5f, 0.0f, float(kerbTile.z) + 0.5f};
        Vec3 side{agent.door.x - mid.x, 0.0f, agent.door.z - mid.z};
        if (std::fabs(side.x) > std::fabs(side.z)) side.z = 0.0f; else side.x = 0.0f;
        goal = mid + side.normalised() * roads.walkLane(kerbTile, side.x == 0.0f, kPedestrianLane);
    }
    const Vec3 to{goal.x - agent.position.x, 0.0f, goal.z - agent.position.z};
    const float d = to.length();
    if (d < 0.09f) {
        if (agent.errand == Errand::ToDoor) {
            agent.errand = Errand::Inside;
            agent.bagHours = hoursAt(agent.mind.want, agent.mind, hour_, rng_);
            agent.inside = agent.bagHours * 7.5f;
        } else {
            agent.errand = Errand::None;
            agent.shopId = -1;
        }
        return true;
    }
    const Vec3 dir = to / d;
    const float went = std::min(d, carryOn(agent, std::atan2(dir.x, dir.z) * kRad2Deg, agent.speed * agent.room, dt));
    agent.position.x += dir.x * went; agent.position.z += dir.z * went;
    agent.position.y = roads.walkYAt(agent.position.x, agent.position.z);
    // The shop floor is level even where the ground outside it is not.
    if (d < 0.5f && agent.errand == Errand::ToDoor)
        agent.position.y = std::max(agent.position.y, agent.door.y);
    shows(agent, true);
    return true;
}

AgentManager::Agent AgentManager::makePedestrian() {
    Agent a;
    a.onFoot = true;
    // Mostly ordinary people; a uniform is the exception.
    static constexpr std::pair<CitizenRole, float> kMix[] = {
        {CitizenRole::Resident, 0.46f}, {CitizenRole::Shopper, 0.14f}, {CitizenRole::Student, 0.11f}, {CitizenRole::Child, 0.09f},
        {CitizenRole::Worker, 0.08f}, {CitizenRole::Farmer, 0.05f}, {CitizenRole::Officer, 0.03f}, {CitizenRole::Medic, 0.02f}, {CitizenRole::Firefighter, 0.02f}};
    float roll = rng_.range(0.0f, 1.0f);
    CitizenRole role = CitizenRole::Resident;
    for (const auto& [r, share] : kMix) { role = r; if ((roll -= share) <= 0.0f) break; }
    a.templateIndex = int(role) * kLooks + rng_.range(0, kLooks);
    a.speed      = rng_.range(0.23f, 0.29f) * kS * 1.15f;
    a.laneOffset = rng_.sign() * kPedestrianLane;
    a.bobPhase   = rng_.range(0.0f, kTwoPi);
    return a;
}

void AgentManager::follow(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan) {
    traffic_.follow(grid, roads, plan); parkCars(grid, roads, plan);
    const int people = plan.people;
    // The streets may have changed: index them again, and anyone whose way is
    // gone thinks of somewhere else to go.
    drivable_.clear();
    walkable_.clear();
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            if (roads.isDrivable(c)) drivable_.push_back(c);
            if (roads.isWalkable(c)) walkable_.push_back(c);
        }
    for (Agent& a : agents_)
        for (const Coord& c : a.path)
            if (!roads.hasRoad(c)) { a.path.clear(); a.way.clear(); a.next = 0; a.crossing = false; a.pathIndex = 0; a.errand = Agent::Errand::None; break; }

    // As busy as the city is big, up to what the streets can hold.
    pedestrianCount_ = std::min({420, roads.tileCount() / 3, people});
    int walkers = 0;
    std::vector<Agent> keep;
    keep.reserve(size_t(pedestrianCount_));
    for (Agent& a : agents_)
        if (walkers < pedestrianCount_) { ++walkers; keep.push_back(std::move(a)); }
    while (walkers++ < pedestrianCount_) keep.push_back(makePedestrian());
    agents_ = std::move(keep);
}

void AgentManager::update(const WorldGrid& grid, const RoadNetwork& roads, float dt) {
    stranded_ = 0;
    stamps_.begin();
    modelled_ = 0;
    beamVertices_.clear();
    beamIndices_.clear();
    boxes_.clear(); outdoors_.clear();
    clock_ += dt;
    // Shapes nobody has needed for a while are dropped, a few seconds apart.
    if (++frame_ % 240 == 0 && people_.size() > 900) for (auto it = people_.begin(); it != people_.end();) it = frame_ - it->second.used > 200 ? people_.erase(it) : std::next(it);

    sendCrews(dt);
    traffic_.update(roads, dt);
    crewsBack();
    traffic_.each(roads, [&](VehicleKind kind, int variant, const Vec3& at, float heading, float pitch, float size, bool leads, const Traffic::Motion& how) {
        const Mat4 flat = Mat4::translation(at) * Mat4::rotationY(heading * kDeg2Rad) * Mat4::rotationX(-pitch * kDeg2Rad);
        const Mat4 t = flat * Mat4::rotationX(-how.nose * kDeg2Rad) * Mat4::rotationZ(how.lean * kDeg2Rad) * Mat4::scaling({size, size, size});
        if ((at - viewer_).length() < 95.0f) boxes_.push_back({at, heading, vehiclemesh::length(kind)});
        if (inView(at, 1.4f)) {
            const float away = (at - viewer_).length(); const bool near = away < 26.0f * gQuality.reach; const Template& tpl = vehicleFor(kind, variant, away);
            appendTransformed(tpl, t);
            // The wheels stay on the road, turn as fast as it goes by, and point into the bend.
            if (near) for (const vehiclemesh::Wheel& w : tpl.wheels) {
                const Mat4 on = flat * Mat4::scaling({size, size, size}) * Mat4::translation(w.hub) * Mat4::rotationY(w.steers ? how.steer * kDeg2Rad : 0.0f) * Mat4::rotationX(std::fmod(how.rolled / std::max(0.01f, w.radius), kTwoPi)) * Mat4::translation(w.hub * -1.0f);
                stamps_.move(w.from, w.to, on);
            }
        }
        if (leads) addBeam(roads, at, heading, vehiclemesh::length(kind));
    });
    // The lamps that are lit on the traffic lights.
    traffic_.eachLamp(roads, [&](const Vec3& at, float facing, int which) {
        appendTransformed(lampTemplates_[which], Mat4::translation(at) * Mat4::rotationY(facing * kDeg2Rad));
    });

    for (auto& [id, b] : bays_) {
        (void)id; const float away = (b.at - viewer_).length(); b.seen = away < 60.0f && inView(b.at, 0.6f); if (!b.full || away > 60.0f * gQuality.reach || !inView(b.at, 0.4f)) continue;
        appendTransformed(vehicleFor(b.kind, b.variant, away, true), Mat4::translation(b.at) * Mat4::rotationY(b.heading * kDeg2Rad) * Mat4::rotationX(-b.pitch * kDeg2Rad));
    }
    trafficCorners_ = stamps_.corners();
    cars_ = traffic_.sightings();
    inside_ = 0;
    // The sirens: whatever they were doing, they drop it and run.
    if (scatter_) { scatter_ = false; for (Agent& a : agents_) if (a.onFoot && a.errand == Agent::Errand::Walking) { if (a.pathIndex < a.path.size()) a.path.resize(std::min(a.path.size(), a.pathIndex + 2)); a.errand = Agent::Errand::None; a.way.clear(); a.next = 0; a.crossing = false; a.mind.chatting = 0.0f; a.repathTimer = 0.0f; } }
    if ((sinceMeeting_ += dt) > 0.35f) { sinceMeeting_ = 0.0f; meetOthers(); }
    for (Agent& agent : agents_) {
        if (agent.onFoot) {
            agent.bag = std::max(0.0f, agent.bag - dt);
            agent.mind.pass(dt / 7.5f);
            if (agent.with >= int(agents_.size())) agent.with = -1;
            if (agent.with >= 0) {
                // Trotting along beside whoever they are out with. In school
                // hours they are at school.
                const Agent& big = agents_[size_t(agent.with)];
                const bool lessons = hour_ > 8.7f && hour_ < 15.2f && agent.age > 4 && !places_.of[size_t(Want::Learn)].empty();
                agent.errand = lessons || big.errand == Agent::Errand::Inside ? Agent::Errand::Inside : Agent::Errand::None;
                agent.mind.want = lessons ? Want::Learn : big.mind.want; agent.mind.where = lessons ? "school" : big.mind.where; agent.mind.going = big.mind.going;
                if (agent.errand == Agent::Errand::Inside) { ++inside_; agent.position = big.position; continue; }
                const float h = big.heading * kDeg2Rad; Vec3 to = big.position - Vec3{std::sin(h) * 0.135f - std::cos(h) * 0.02f, 0, std::cos(h) * 0.135f + std::sin(h) * 0.02f} * kS; agent.crossing = big.crossing; to.y = roads.walkYAt(to.x, to.z);
                Vec3 step = to - agent.position; step.y = 0; const float far = step.length(), go = far > 1.5f ? far : std::min(far, dt * (far < 0.018f && big.going < 0.03f ? 0.0f : big.going + std::min(0.27f, far * 1.6f)));
                if (far > 1e-4f) agent.position += step * (go / far); agent.position.y = std::max(roads.walkYAt(agent.position.x, agent.position.z), grid.sampleHeight(agent.position.x, agent.position.z));
                const float pace = far > 1.5f || dt <= 0.0f ? 0.0f : go / dt; agent.going += (pace - agent.going) * std::min(1.0f, dt * 6.0f);
                const float to2 = agent.going > 0.036f && far > 0.045f ? std::atan2(step.x, step.z) * kRad2Deg : big.heading, held = agent.going; carryOn(agent, to2, held, dt); agent.going = held;
                shows(agent, agent.going > 0.024f); continue;
            }
            if (agent.mind.chatting > 0.0f) { agent.mind.chatting -= dt; carryOn(agent, agent.face ? agent.faceTo : agent.heading, 0.0f, dt); shows(agent, false); continue; }
            agent.face = false;
            if (runErrand(roads, agent, dt)) continue;
        }
        // Give up and look for a new route if there is nowhere to go.
        if (agent.next >= agent.way.size()) {
            agent.repathTimer -= dt;
            if (agent.repathTimer <= 0.0f) {
                const bool shopping = agent.onFoot && goSomewhere(roads, agent, int(&agent - agents_.data()));
                if (shopping && agent.next >= agent.way.size()) { shows(agent, false); continue; }
                if (!shopping && !chooseRoute(roads, agent, rng_)) {
                    // Spread retries out, or every stranded agent re-searches
                    // the graph on the same frame.
                    agent.repathTimer = rng_.range(0.6f, 2.4f);
                    ++stranded_; if (agent.position.x != 0.0f) shows(agent, false);
                    continue;
                }
            } else {
                ++stranded_; if (agent.position.x != 0.0f) shows(agent, false);
                continue;
            }
        }

        // On to the next corner, or over the road when it is safe.
        const Agent::Step& step = agent.way[agent.next];
        const Vec3 flat{agent.position.x, 0.0f, agent.position.z}, toGo{step.at.x - flat.x, 0.0f, step.at.z - flat.z};
        const float distance = toGo.length();
        Vec3 forward = distance > 1e-4f ? toGo / distance : Vec3{0, 0, 1};
        // Round the corner, not up to it and then off at an angle.
        if (agent.next + 1 < agent.way.size() && agent.way[agent.next + 1].cross < 0 && step.cross < 0 && distance < 0.16f) {
            const Vec3& after = agent.way[agent.next + 1].at; Vec3 on{after.x - step.at.x, 0.0f, after.z - step.at.z}; const float l = on.length();
            if (l > 0.05f && dot(on / l, forward) > -0.3f) { const float u = 0.5f * (1.0f - smoothstepf(0.024f, 0.16f, distance)); forward = (forward * (1.0f - u) + on / l * u).normalised(); }
        }
        bool walking = true;
        if (step.cross >= 0 && !agent.crossing) {
            if (mayCross(roads, agent, step)) { agent.crossing = true; agent.waited = 0.0f; }
            else { agent.waited += dt; walking = false; }
        } else if (agent.crossing) agent.waited += dt;
        // There, or as near as makes no difference with others in the way.
        const bool nearly = agent.next + 1 < agent.way.size() && agent.way[agent.next + 1].cross >= 0;
        const Vec3 from = agent.next > 0 ? agent.way[agent.next - 1].at : agent.position; const Vec3 leg{step.at.x - from.x, 0.0f, step.at.z - from.z};
        if (walking && (distance < (agent.crossing ? (agent.waited > 6.5f ? 0.12f : 0.035f) : nearly ? 0.075f : 0.055f) || (distance < 0.20f && leg.length() > 0.1f && dot(toGo, leg) < 0.0f))) {
            agent.crossing = false; agent.waited = 0.0f; agent.pathIndex = std::min(size_t(step.tile), agent.path.size() - 1); ++agent.next; shows(agent, true); continue;
        }
        const Coord here{int(std::floor(flat.x)), int(std::floor(flat.z))}, there = agent.path[std::min(size_t(step.tile), agent.path.size() - 1)];
        if (roads.isCrossingShut(there) && !roads.isCrossingShut(here)) walking = false;
        const float pace = walking ? agent.speed * agent.room * (agent.crossing ? (roads.isWide(step.junction) ? 1.9f : 1.25f) : 1.0f) * (alarm_ ? 2.4f : wet_ ? 1.35f : 1.0f) : 0.0f;
        const float went = walking ? carryOn(agent, std::atan2(forward.x, forward.z) * kRad2Deg, pace, dt) : (carryOn(agent, distance > 0.05f ? std::atan2(forward.x, forward.z) * kRad2Deg : agent.heading, 0.0f, dt), 0.0f);
        const Vec3 to = flat + forward * std::min(distance, went);
        const Coord on{int(std::floor(to.x)), int(std::floor(to.z))}; float ground = roads.walkYAt(to.x, to.z);
        // Bridges aside, nobody is ever under the ground.
        if (!roads.isBridge(on)) ground = std::max(ground, grid.sampleHeight(to.x, to.z));
        agent.position = {to.x, ground, to.z};
        shows(agent, walking);
    }
    { std::vector<Vec3> over; for (const auto& [i, walking] : outdoors_) if (agents_[size_t(i)].crossing) over.push_back(agents_[size_t(i)].position); traffic_.setWalkers(std::move(over)); }
    standClear(grid, roads, dt);
    for (const auto& [i, walking] : outdoors_) drawWalker(agents_[size_t(i)], walking);

    addCrews(roads);
    stamps_.finish(mesh_);
    beams_.upload(beamVertices_, beamIndices_, true);
    refreshTimer_ += dt;
}

float AgentManager::carryOn(Agent& a, float towards, float pace, float dt) const {
    if (dt <= 0.0f) return 0.0f;
    const float off = shortestTurn(a.heading, towards), step = std::min(dt, 0.05f);
    // A turn builds up and dies away.
    for (float left = std::min(dt, 0.3f); left > 1e-5f; left -= step) { const float t = std::min(step, left), o = shortestTurn(a.heading, towards); a.spin += (o * 55.0f - a.spin * 14.5f) * t; a.spin = clampf(a.spin, -330.0f, 330.0f); a.heading += a.spin * t; }
    a.heading = std::remainder(a.heading, 360.0f);
    // Nobody walks off sideways: face the way first, then go.
    const float want = pace * smoothstepf(-0.35f, 0.75f, std::cos(off * kDeg2Rad)); a.going += clampf(want - a.going, -1.3f * kS * dt, 0.75f * kS * dt);
    // Turning on the spot takes little steps.
    const float shuffle = std::max(0.0f, std::fabs(a.spin) * kDeg2Rad * 0.028f * kS - a.going * 0.5f) * (a.going < 0.03f ? 1.0f : 0.0f);
    a.stir += (smoothstepf(0.006f, 0.078f, a.going + shuffle) - a.stir) * std::min(1.0f, dt * 7.0f);
    a.bobPhase = std::fmod(a.bobPhase + dt * (a.going + shuffle) / (citizenmesh::kStride * a.size * a.tall * motion::reach(walkOf(a))) * kTwoPi, kTwoPi * 64.0f);
    return a.going * dt;
}

void AgentManager::addBeam(const RoadNetwork& roads, const Vec3& position, float heading, float length) {
    const float a = heading * kDeg2Rad;
    const Vec3 ahead{std::sin(a), 0.0f, std::cos(a)}, side{ahead.z, 0.0f, -ahead.x};
    const float nose = length * 0.5f;
    const uint32_t base = uint32_t(beamVertices_.size());
    // Three rows of three: bright down the middle, nothing at the edges.
    for (int r = 0; r < 3; ++r)
        for (int c = -1; c <= 1; ++c) {
            const float along = nose + (r == 0 ? 0.012f : r == 1 ? 0.36f : 1.2f);
            const float wide = r == 0 ? 0.10f : r == 1 ? 0.2f : 0.36f;
            Vec3 p = position + ahead * along + side * (wide * float(c));
            p.y = roads.surfaceYAt(p.x, p.z) + 0.02f;
            Vertex v;
            v.position = p;
            v.normal = {0.0f, 1.0f, 0.0f};
            const float strength = c != 0 || r == 2 ? 0.0f : r == 0 ? 0.55f : 0.8f;
            v.color = palette::hex("FFE9BE").withAlpha(strength).packed();
            beamVertices_.push_back(v);
        }
    for (uint32_t r = 0; r < 2; ++r)
        for (uint32_t c = 0; c < 2; ++c) {
            const uint32_t i = base + r * 3 + c;
            for (uint32_t k : {0u, 3u, 4u, 0u, 4u, 1u}) beamIndices_.push_back(i + k);
        }
}

namespace {
constexpr float kPramAhead = 0.19f * kS, kPramRoom = 0.072f * kS, kCarHalf = 0.106f, kLorryHalf = 0.146f;
float roomFor(const citizenmesh::Look& k) { return k.stage == citizenmesh::Stage::Toddler ? 0.036f * kS : k.stage == citizenmesh::Stage::Child ? 0.046f * kS : 0.060f * kS; }
int64_t cellOf(float x, float z) { return (int64_t(std::floor(x)) << 32) ^ int64_t(uint32_t(int32_t(std::floor(z)))); }
}

// Nobody walks through anybody. First everyone looks ahead and steps aside for
// whoever is coming, each to their own right, as people do; then any who are
// still touching are moved apart.
void AgentManager::standClear(const WorldGrid& grid, const RoadNetwork& roads, float dt) {
    bodies_.clear(); cells_.clear(); overlaps_ = strays_ = 0;
    std::vector<Vec3> before(outdoors_.size()); std::vector<int> bodyOf(agents_.size(), -1);
    const auto ahead = [](const Agent& a) { const float h = a.heading * kDeg2Rad; return Vec3{std::sin(h), 0, std::cos(h)}; };
    for (size_t i = 0; i < outdoors_.size(); ++i) {
        const auto [n, walking] = outdoors_[i]; Agent& a = agents_[size_t(n)]; before[i] = a.position; a.room = 1.0f;
        bodyOf[size_t(n)] = int(bodies_.size()); bodies_.push_back({a.position, roomFor(a.look), n, a.mind.chatting > 0.0f ? 0.12f : 1.0f});
        if (a.pram) bodies_.push_back({a.position + ahead(a) * kPramAhead, kPramRoom, n, a.mind.chatting > 0.0f ? 0.12f : 1.0f});
    }
    if (playerOn_) bodies_.push_back({player_, 0.060f * kS, -1, 0.0f});
    for (size_t i = 0; i < bodies_.size(); ++i) cells_[cellOf(bodies_[i].at.x, bodies_[i].at.z)].push_back(int(i));
    std::vector<std::pair<int, int>> pairs;
    for (size_t i = 0; i < bodies_.size(); ++i) for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) {
        const auto it = cells_.find(cellOf(bodies_[i].at.x + float(x), bodies_[i].at.z + float(z))); if (it == cells_.end()) continue;
        for (int k : it->second) if (k > int(i) && bodies_[size_t(k)].agent != bodies_[i].agent && std::fabs(bodies_[size_t(k)].at.y - bodies_[i].at.y) < 0.4f && std::hypot(bodies_[size_t(k)].at.x - bodies_[i].at.x, bodies_[size_t(k)].at.z - bodies_[i].at.z) < 0.37f) pairs.push_back({int(i), k});
    }
    std::vector<Vec3> shift(agents_.size());
    for (const auto& [p, q] : pairs) {
        const Body &A = bodies_[size_t(p)], &B = bodies_[size_t(q)];
        const bool together = (A.agent >= 0 && agents_[size_t(A.agent)].with == B.agent) || (B.agent >= 0 && agents_[size_t(B.agent)].with == A.agent); if (together) continue;
        for (int side = 0; side < 2; ++side) {
            const Body &me = side ? B : A, &them = side ? A : B; if (me.agent < 0) continue; Agent& a = agents_[size_t(me.agent)]; if (a.mind.chatting > 0.0f || a.with >= 0) continue;
            const Vec3 f = ahead(a), right{f.z, 0, -f.x}, d{them.at.x - me.at.x, 0, them.at.z - me.at.z}; const float along = dot(d, f), across = dot(d, right), need = me.r + them.r + 0.012f;
            if (along < 0.012f || along > 0.33f || std::fabs(across) > need) continue;
            const float theirs = them.agent < 0 || agents_[size_t(them.agent)].mind.chatting > 0.0f ? 0.0f : dot(ahead(agents_[size_t(them.agent)]), f) * agents_[size_t(them.agent)].speed;
            if (theirs > a.speed * 0.98f) continue;                                         // walking off ahead of us
            // Whichever way is shorter; if it is dead ahead, to the right.
            const float go = (across > need * 0.25f ? -1.0f : 1.0f) * (need - std::fabs(across) * 0.6f) * (1.0f - along / 0.37f);
            shift[size_t(me.agent)] += right * (go * std::min(1.0f, dt * 7.0f));
            if (along < need + 0.03f && a.held < 4.0f) a.room = std::min(a.room, 0.35f);
        }
    }
    for (const auto& [n, walking] : outdoors_) {
        Agent& a = agents_[size_t(n)]; Vec3 s = shift[size_t(n)]; const float most = a.speed * 0.75f * dt, l = s.length(); if (l > most) s = s * (most / l);
        a.position += s; (void)walking;
        const int k = bodyOf[size_t(n)]; bodies_[size_t(k)].at += s; if (a.pram) bodies_[size_t(k) + 1].at += s;
    }
    // Things that stand still: the islands in the middle of roundabouts, and lamp posts.
    struct Fixed { int body; Vec3 at; float r; }; std::vector<Fixed> fixed;
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i]; if (b.agent < 0 || agents_[size_t(b.agent)].errand == Agent::Errand::ToDoor) continue; const Coord c{int(std::floor(b.at.x)), int(std::floor(b.at.z))}; Vec3 lamp; float facing;
        if (!roads.hasRoad(c)) continue; if (roads.isRoundabout(c)) fixed.push_back({int(i), {float(c.x) + 0.5f, 0, float(c.z) + 0.5f}, 0.18f}); if (roads.lampAt(c, lamp, facing)) fixed.push_back({int(i), lamp, 0.018f * kS});
    }
    const auto move = [&](Body& b, const Vec3& by) { if (b.agent < 0) return; Agent& a = agents_[size_t(b.agent)]; a.position += by; const int k = bodyOf[size_t(b.agent)]; bodies_[size_t(k)].at += by; if (a.pram) bodies_[size_t(k) + 1].at += by; };
    for (int pass = 0; pass < 5; ++pass) {
        for (const auto& [p, q] : pairs) {
            Body &A = bodies_[size_t(p)], &B = bodies_[size_t(q)]; Vec3 d{B.at.x - A.at.x, 0, B.at.z - A.at.z}; float far = d.length(); const float need = A.r + B.r; if (far >= need) continue;
            if (far < 1e-4f) { d = Vec3{1, 0, 0}; far = 1.0f; } else d = d / far;
            const float total = A.give + B.give; if (total <= 0.0f) continue; const float gap = need - std::min(far, need);
            move(A, d * (-gap * A.give / total)); move(B, d * (gap * B.give / total));
        }
        for (const Fixed& s : fixed) {
            Body& b = bodies_[size_t(s.body)]; const float dx = b.at.x - s.at.x, dz = b.at.z - s.at.z, far = std::hypot(dx, dz), need = b.r + s.r; if (far >= need) continue;
            const Vec3 out = far > 1e-3f ? Vec3{dx / far, 0, dz / far} : Vec3{1, 0, 0}; move(b, (out + Vec3{out.z, 0, -out.x} * 0.35f) * (need - far));       // and a little round, so nobody is stopped dead
        }
        // Out of the way of anything on wheels, to whichever side is nearer.
        for (const Box& c : boxes_) {
            const float h = c.heading * kDeg2Rad; const Vec3 f{std::sin(h), 0, std::cos(h)}, right{f.z, 0, -f.x}; const int cx = int(std::floor(c.at.x)), cz = int(std::floor(c.at.z));
            for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) if (const auto it = cells_.find(cellOf(float(cx + x) + 0.5f, float(cz + z) + 0.5f)); it != cells_.end()) for (int k : it->second) {
                Body& b = bodies_[size_t(k)]; const Vec3 d{b.at.x - c.at.x, 0, b.at.z - c.at.z}; const float along = dot(d, f), across = dot(d, right), side = (c.length > 0.72f ? kLorryHalf : kCarHalf) + b.r - std::fabs(across), end = c.length * 0.5f + b.r - std::fabs(along);
                if (side <= 0.0f || end <= 0.0f || std::fabs(b.at.y - c.at.y) > 0.35f) continue;
                move(b, side < end ? right * (across < 0 ? -side : side) : f * (along < 0 ? -end : end));
            }
        }
    }
    for (size_t i = 0; i < outdoors_.size(); ++i) {
        Agent& a = agents_[size_t(outdoors_[i].first)]; const Vec3& was = before[i]; Vec3& at = a.position;
        if (!a.crossing && a.with < 0 && a.errand != Agent::Errand::ToDoor && a.errand != Agent::Errand::Leaving) {
            // Keep to the pavement.
            const Coord c{int(std::floor(at.x)), int(std::floor(at.z))}; const RoadClass rc = roads.classAt(c);
            if (rc == RoadClass::Boulevard || rc == RoadClass::Shoulder) {
                // Off the carriageway of a wide avenue, whichever side is nearer.
                const float x = at.x - float(c.x) - 0.5f, z = at.z - float(c.z) - 0.5f; const Coord mid = roads.isWide(c) ? c : Coord{c.x + (roads.isWide({c.x + 1, c.z}) ? 1 : roads.isWide({c.x - 1, c.z}) ? -1 : 0), c.z + (roads.isWide({c.x, c.z + 1}) ? 1 : roads.isWide({c.x, c.z - 1}) ? -1 : 0)};
                const uint8_t mouth = rc == RoadClass::Shoulder ? roads.maskAt(c) : uint8_t(0); const bool onRoad = roads.walkYAt(at.x, at.z) < roads.surfaceYAt(at.x, at.z) + 0.5f * RoadNetwork::kKerb;
                if (onRoad && roads.isWide(mid) && !roads.isJunction(mid)) { const float go = std::min(1.0f, dt * 9.0f), edge = RoadNetwork::kWideHalf + 0.02f; const bool alongX = roads.wideAlong(mid, true); float& w = alongX ? at.z : at.x; const float m = (alongX ? float(mid.z) : float(mid.x)) + 0.5f; strays_ += edge - std::fabs(w - m) > 0.07f; w = lerpf(w, m + std::copysign(edge, w - m), go); }
                else if (onRoad && mouth != 0) { const float go = std::min(1.0f, dt * 9.0f); float& w = mouth & 3u ? at.z : at.x; const float o = mouth & 3u ? z : x; if (std::fabs(o) > 0.2f) w += (std::copysign(0.39f, o) - o) * go; }
            } else if (rc != RoadClass::None && rc != RoadClass::Footpath) {
                const float edge = roads.halfWidthAt(c) + 0.018f, go = std::min(1.0f, dt * 9.0f); const uint8_t m = roads.maskAt(c); const bool ew = m & 3u, ns = m & 12u; float x = at.x - float(c.x) - 0.5f, z = at.z - float(c.z) - 0.5f;
                const bool nearX = std::fabs(x) > std::fabs(z), lost = ew && ns ? std::fabs(x) < edge && std::fabs(z) < edge : ew ? std::fabs(z) < edge : std::fabs(x) < edge;
                if (lost) { const float in = edge - (ew && ns ? std::max(std::fabs(x), std::fabs(z)) : ew ? std::fabs(z) : std::fabs(x)); strays_ += in > 0.07f; float& w = ew && ns ? (nearX ? x : z) : ew ? z : x; w = lerpf(w, std::copysign(edge, w), go); at.x = float(c.x) + 0.5f + x; at.z = float(c.z) + 0.5f + z; }
            }
        }
        if (std::hypot(at.x - was.x, at.z - was.z) > 1e-5f) {
            // Never off a bridge, or into a wall.
            const Coord from{int(std::floor(was.x)), int(std::floor(was.z))}, to{int(std::floor(at.x)), int(std::floor(at.z))};
            if (roads.isWalkable(from) && !roads.isWalkable(to)) { at.x = clampf(at.x, float(from.x) + 0.02f, float(from.x) + 0.98f); at.z = clampf(at.z, float(from.z) + 0.02f, float(from.z) + 0.98f); }
            const Coord on{int(std::floor(at.x)), int(std::floor(at.z))}; const float road = roads.walkYAt(at.x, at.z); at.y = roads.isBridge(on) ? road : roads.hasRoad(on) ? std::max(road, grid.sampleHeight(at.x, at.z)) : was.y;
        }
        a.held = a.room < 0.5f && a.mind.chatting <= 0.0f ? a.held + dt : std::max(0.0f, a.held - dt * 2.0f);
    }
    for (const auto& [p, q] : pairs) { const Body &A = bodies_[size_t(p)], &B = bodies_[size_t(q)]; overlaps_ += A.r + B.r - std::hypot(A.at.x - B.at.x, A.at.z - B.at.z) > 0.015f; }
}

Vec3 AgentManager::makeRoom(Vec3 at, float r) const {
    for (int pass = 0; pass < 3; ++pass) for (const Body& b : bodies_) {
        if (b.agent < 0 || std::fabs(b.at.y - at.y) > 0.4f) continue; const float dx = at.x - b.at.x, dz = at.z - b.at.z, far = std::hypot(dx, dz), need = r + b.r;
        if (far < need && far > 1e-4f) { at.x += dx / far * (need - far); at.z += dz / far * (need - far); }
    }
    return at;
}

bool AgentManager::inView(const Vec3& at, float size) const {
    if (!culls_) return true;
    const Vec4 c = view_ * Vec4{bend::to(at), 1.0f};
    // A margin, so that shadows do not vanish with whoever is casting them.
    const float room = c.w * 1.12f + size * 2.4f; return c.w > -size && std::fabs(c.x) < room && std::fabs(c.y) < room;
}

void AgentManager::make(size_t which, int detail) const {
    const int kind = int(which) / Traffic::kVariants, variant = int(which) % Traffic::kVariants;
    if (detail > 0) {
        Template& out = (detail == 3 ? still_ : detail == 2 ? templates_ : middle_)[which]; if (!out.vertices.empty()) return; vehiclemesh::gCrewed = detail == 2;
        MeshBuilder mb; vehiclemesh::build(mb, VehicleKind(kind), vehiclemesh::seedOf(VehicleKind(kind), variant), detail >= 2 ? 1 : 0); vehiclemesh::gCrewed = false; out = welded(mb.vertices(), mb.indices(), vehiclemesh::turning()); return;
    }
    // For the distance: corners drawn together onto a grid, and every face
    // that comes to nothing dropped. Six pixels long, nobody can tell.
    make(which, 1); const Template& full = middle_[which]; Template lite; std::unordered_map<uint64_t, uint32_t> made;
    const auto snap = [](float v) { return std::round(v / 0.026f) * 0.026f; };
    for (size_t i = 0; i + 2 < full.indices.size(); i += 3) {
        Vertex v[3]; for (int k = 0; k < 3; ++k) { v[k] = full.vertices[full.indices[i + size_t(k)]]; v[k].position = {snap(v[k].position.x), snap(v[k].position.y), snap(v[k].position.z)}; }
        const Vec3 n = cross(v[1].position - v[0].position, v[2].position - v[0].position); if (n.length() < 1e-6f) continue; const Vec3 face = n.normalised();
        for (Vertex& p : v) {
            p.normal = face; const uint64_t key = (uint64_t(uint32_t(int(std::lround(p.position.x / 0.026f)) + 200) & 511u) | uint64_t(uint32_t(int(std::lround(p.position.y / 0.026f)) + 200) & 511u) << 9 | uint64_t(uint32_t(int(std::lround(p.position.z / 0.026f)) + 200) & 511u) << 18 | uint64_t(uint32_t(int(face.x * 3.4f + 4.0f)) & 7u) << 27 | uint64_t(uint32_t(int(face.y * 3.4f + 4.0f)) & 7u) << 30 | uint64_t(uint32_t(int(face.z * 3.4f + 4.0f)) & 7u) << 33) ^ uint64_t(p.color) << 28;
            const auto [it, fresh] = made.try_emplace(key, uint32_t(lite.vertices.size())); if (fresh) lite.vertices.push_back(p); lite.indices.push_back(it->second);
        }
    }
    lite_[which] = std::move(lite);
}

const AgentManager::Template& AgentManager::vehicleFor(VehicleKind kind, int variant, float away, bool parked) const {
    const size_t which = size_t(int(kind) * Traffic::kVariants + variant); const int detail = away < 8.0f * gQuality.reach ? (parked ? 3 : 2) : away < 26.0f * gQuality.reach ? 1 : 0;
    const Template& t = (detail == 3 ? still_ : detail == 2 ? templates_ : detail ? middle_ : lite_)[which]; if (t.vertices.empty()) make(which, detail); return t;
}

// Who has parked where. Every bay has its own hours, and is full about two times in five.
void AgentManager::parkCars(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan) {
    const int age = plan.age; std::unordered_set<int> clear; for (const Coord& c : plan.keepClear) clear.insert(c.z * grid.width() + c.x);
    const auto mix = [](uint32_t h) { h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; return h ^ h >> 16; };
    std::unordered_map<uint32_t, Bay> now; now.reserve(bays_.size() + 64);
    for (int z = 0; z < grid.depth(); ++z) for (int x = 0; x < grid.width(); ++x) {
        const Coord c{x, z}; if (!roads.hasRoad(c) || traffic_.isStop(c) || clear.count(z * grid.width() + x)) continue;
        for (int k = 0; k < RoadNetwork::kBays; ++k) {
            Bay b; if (!roads.bayAt(c, k, b.at, b.heading)) continue;
            const uint32_t id = uint32_t(z * grid.width() + x) * 4u + uint32_t(k), own = mix(id * 2654435761u + 77u); const auto was = bays_.find(id);
            if (was != bays_.end() && was->second.seen && std::fabs(was->second.at.y - b.at.y) < 0.01f) { now[id] = was->second; continue; }
            const uint32_t turn = uint32_t(clock_ / 75.0f + float(own % 64u) / 64.0f), h = mix(own + turn * 40503u); const float r = float(h % 1000u) * 0.001f, q = float((h >> 10) % 1000u) * 0.001f;
            // Fewer beside empty ground than outside somebody's door.
            const float a = b.heading * kDeg2Rad; const Vec3 kerb = Vec3{-std::cos(a), 0, std::sin(a)} * region::side(), f{std::sin(a), 0, std::cos(a)}; const Coord by{int(std::floor(b.at.x + kerb.x * 0.5f)), int(std::floor(b.at.z + kerb.z * 0.5f))};
            b.full = r < (grid.inBounds(by) && grid.at(by).isOccupied() ? 0.72f : 0.40f); b.variant = uint8_t((h >> 20) % uint32_t(Traffic::kVariants / 2) + ((h >> 26) % 10u < 3u ? Traffic::kVariants / 2 : 0));
            b.kind = age == 2 ? VehicleKind::VintageCar : age >= 4 && q > 0.55f ? VehicleKind::HoverCar : q < 0.17f ? VehicleKind::Hatchback : q < 0.29f ? VehicleKind::Car : q < 0.37f ? VehicleKind::Estate : q < 0.48f ? VehicleKind::Suv : q < 0.51f ? VehicleKind::Sports : q < 0.57f ? VehicleKind::Van : q < 0.61f ? VehicleKind::Pickup : q < 0.78f ? VehicleKind::Hatchback : q < 0.90f ? VehicleKind::Car : VehicleKind::Suv;
            const float l = vehiclemesh::length(b.kind) * 0.32f; b.pitch = std::atan2(roads.surfaceYAt(b.at.x + f.x * l, b.at.z + f.z * l) - roads.surfaceYAt(b.at.x - f.x * l, b.at.z - f.z * l), 2.0f * l) * kRad2Deg;
            now[id] = b;
        }
    }
    bays_ = std::move(now);
}

void AgentManager::parkedNear(const Vec3& at, float within, std::vector<Traffic::Sighting>& out) const {
    for (const auto& [id, b] : bays_) if (b.full && std::fabs(b.at.x - at.x) < within && std::fabs(b.at.z - at.z) < within) out.push_back({id | kParked, b.kind, -1, b.at, b.heading, 0.0f});
}

void AgentManager::appendTransformed(const Template& tpl, const Mat4& transform) {
    stamps_.add(tpl.vertices, tpl.indices, transform);
}

void AgentManager::appendPainted(const Template& tpl, const Mat4& transform, const citizenmesh::Dye& dye) { stamps_.add(tpl.vertices, tpl.indices, transform, dye); }

const AgentManager::Template& AgentManager::person(int role, int variant, const citizenmesh::Look& look, int pose, int detail) {
    const uint64_t key = uint64_t(role) | uint64_t(variant) << 4 | uint64_t(look.woman) << 8 | uint64_t(look.stage) << 9 | uint64_t(look.expecting) << 12 | uint64_t(look.arms) << 13 | uint64_t(pose) << 16 | uint64_t(detail) << 24 | uint64_t(look.frame) << 26 | uint64_t(look.skin) << 28 | uint64_t(look.middle) << 30 | uint64_t(look.face) << 31;
    if (live_ && modelled_ >= 4) if (const auto known = people_.find(key); known == people_.end() || known->second.tpl.vertices.empty()) {
        // Enough new ones for this frame. The same person as last modelled will do for a moment.
        const uint64_t anyone = key & ~(uint64_t(255) << 16) & ~(uint64_t(1) << 31);
        for (int d : {detail, 1, 0, 2}) for (int p : {citizenmesh::kStand, pose, 0, 4, 8, 12}) if (const auto near = people_.find((anyone & ~(uint64_t(3) << 24)) | uint64_t(d) << 24 | uint64_t(p) << 16); near != people_.end() && !near->second.tpl.vertices.empty()) { near->second.used = frame_; return near->second.tpl; }
    }
    Shape& t = people_[key]; t.used = frame_;
    if (t.tpl.vertices.empty()) {
        MeshBuilder mb;
        ++modelled_;
        citizenmesh::build(mb, CitizenRole(role), 6000 + variant * 97 + role * 13, pose, detail, nullptr, &look);
        t.tpl = {mb.vertices(), mb.indices()}; t.tpl.hand = citizenmesh::freeHand(); t.tpl.face = std::move(mb.features);
    }
    return t.tpl;
}

void AgentManager::drawPerson(int role, int variant, const citizenmesh::Look& look, const citizenmesh::Dye& dye, int pose, const Mat4& at) {
    const float far = (at.transformPoint({0.0f, 0.0f, 0.0f}) - viewer_).length();
    if (far > 95.0f || !inView(at.transformPoint({0.0f, 0.15f, 0.0f}), 0.5f)) return;
    // From across the street nobody can tell one haircut from another.
    const int detail = far < 6.0f * gQuality.reach ? 2 : far < 24.0f * gQuality.reach ? 1 : 0;
    appendPainted(person(role, detail ? variant : variant & 3, look, pose, detail), at, dye);
}

void AgentManager::drawPosed(int role, int variant, const citizenmesh::Look& look, const citizenmesh::Dye& dye, const std::pair<int, float>* poses, int count, const Mat4& at, const Mood* mood, int base) {
    const float far = (at.transformPoint({0.0f, 0.0f, 0.0f}) - viewer_).length();
    if (far > 95.0f || !inView(at.transformPoint({0.0f, 0.15f, 0.0f}), 0.5f)) return;
    int most = 0; for (int k = 1; k < count; ++k) if (poses[k].second > poses[most].second) most = k;
    const bool felt = mood && far < 6.0f * gQuality.reach; if (far > 14.0f * gQuality.reach || (count == 1 && !felt)) { drawPerson(role, variant, look, dye, poses[most].first, at); return; }
    if (felt && mood->act.on()) { const Template& t = person(role, variant, look, base, 2); const Mix one{&t.vertices, &t.indices, 1.0f, &t.face}; if (t.face.rig.on) { stamps_.add(&one, 1, at, &dye, *mood); return; } }
    const int detail = far < 6.0f * gQuality.reach ? 2 : 1; Mix mix[4]; int n = 0; float all = 0.0f;
    for (int k = 0; k < count; ++k) if (poses[k].second > 0.02f) { const Template& t = person(role, variant, look, poses[k].first, detail); mix[n++] = {&t.vertices, &t.indices, poses[k].second, &t.face}; all += poses[k].second; }
    for (int k = 0; k < n; ++k) mix[k].share /= all;
    if (felt) stamps_.add(mix, n, at, &dye, *mood); else stamps_.add(mix, n, at, dye);
}

void AgentManager::drawWalker(const Agent& agent, bool walking) {
    using namespace citizenmesh;
    // Into a walk and out of it by degrees, and never from one frame to the next.
    Agent& me = const_cast<Agent&>(agent); const float beat = std::min(0.1f, std::max(0.0f, clock_ - me.shownAt)); me.shownAt = clock_;
    const bool talks = !walking && agent.mind.chatting > 0.0f && agent.look.stage >= Stage::Teen; int pose = kStand;
    if (!walking && agent.look.arms == Arms::Free && agent.look.stage >= Stage::Teen) pose = talks ? (std::fmod(clock_ * 0.22f + agent.laneOffset * 1.3f + agent.speed * 9.0f, 1.0f) < 0.5f ? kTalk : kStand) : agent.templateIndex % 3 == 0 && agent.going < 0.02f ? kPhone : kStand;
    if (me.pose == 0) me.pose = me.poseWas = kStand; if (pose != me.pose && me.shift >= 1.0f) { me.poseWas = me.pose; me.pose = pose; me.shift = 0.0f; } me.shift = std::min(1.0f, me.shift + beat * 2.2f); if (!walking && agent.going < 0.01f) me.stir = std::max(0.0f, me.stir - beat * 1.5f);
    pose = me.pose;
    const Mat4 t = Mat4::translation(agent.position) * Mat4::rotationY(agent.heading * kDeg2Rad);
    const bool near = (agent.position - viewer_).length() < 60.0f && inView(agent.position, 0.6f);
    // Close to, there is something going on in every face, and they notice you.
    const Vec3 you = playerOn_ ? player_ + Vec3{0, 0.19f, 0} : viewer_; const float from = (you - agent.position).length(); const bool heard = talks || (pose == kPhone && std::fmod(clock_ * 0.09f + agent.laneOffset * 3.1f, 1.0f) < 0.55f); float need = 0; for (float q : agent.mind.need) need += q / float(Mind::kNeeds);
    Mood felt = citizenmesh::mood(uint32_t(agent.templateIndex) * 977u + uint32_t(int(agent.laneOffset * 9173.0f)) + uint32_t(int(agent.speed * 77777.0f)), clock_, heard, clampf(0.75f - need * 1.9f + (talks ? 0.25f : 0.0f), -0.8f, 0.8f), from < 1.6f ? (talks ? 0.25f : walking ? 0.55f : 0.75f) : 0.0f, you);
    const citizenmesh::Step gait = citizenmesh::step(agent.bobPhase / kTwoPi, alarm_ && agent.going > 0.4f); const float w = agent.stir, u = smoothstepf(0.0f, 1.0f, agent.shift); std::pair<int, float> poses[4]; int n = 0;
    if (w > 0.02f) { poses[n++] = {gait.a, w * (1.0f - gait.mix)}; poses[n++] = {gait.b, w * gait.mix}; }
    if (w < 0.98f) { if (u < 1.0f && agent.poseWas != agent.pose) poses[n++] = {agent.poseWas, (1.0f - w) * (1.0f - u)}; poses[n++] = {agent.pose, (1.0f - w) * (agent.poseWas == agent.pose ? 1.0f : u)}; }
    // Near by, what they do is a recording of somebody doing it. A hand that holds a phone or a baby stays where it was.
    int base = kStand; const float onPhone = (agent.pose == kPhone ? (agent.poseWas == kPhone ? 1.0f : u) : agent.poseWas == kPhone ? 1.0f - u : 0.0f) * (1.0f - w), chat = agent.pose == kTalk ? (agent.poseWas == kTalk ? 1.0f : u) : agent.poseWas == kTalk ? 1.0f - u : 0.0f;
    if (agent.look.arms == Arms::Free) { const uint32_t own3 = uint32_t(agent.templateIndex) * 31u + uint32_t(int(agent.laneOffset * 9173.0f)); felt.act = citizenmesh::acting(own3, walkOf(agent), agent.bobPhase / kTwoPi, w, alarm_ ? smoothstepf(0.3f, 0.5f, agent.going) : 0.0f, chat, clock_); if (onPhone > 0.002f) { base = kPhone; felt.act.arms = 1.0f - onPhone; } }
    // Nobody stands like a post: weight goes from foot to foot, and they lean into a bend.
    const float idle = (1.0f - w) * 0.013f, own2 = agent.laneOffset * 5.0f + agent.speed * 90.0f; const Mat4 stance = t * Mat4::rotationZ(idle * std::sin(clock_ * 0.8f + own2) + clampf(agent.spin * agent.going * 0.0011f, -0.09f, 0.09f)) * Mat4::rotationX(idle * 0.6f * std::sin(clock_ * 0.53f + own2));
    drawPosed(agent.templateIndex / kLooks, agent.templateIndex % kLooks, agent.look, agent.dye, poses, n, stance * Mat4::scaling({agent.girth, agent.tall, agent.girth}), &felt, base);
    if (near && agent.pram) { const Mat4 at = t * Mat4::translation({0, 0, 0.19f * kS}); appendPainted(pram_, at, agent.babyDye); appendPainted(baby_, at * Mat4::translation({0, 0.128f * kS, 0.0f}) * Mat4::rotationY(90.0f * kDeg2Rad) * Mat4::scaling({0.86f, 0.86f, 0.86f}), agent.babyDye); }
    else if (near && agent.look.arms == Arms::Carry) appendPainted(baby_, t * citizenmesh::cradled(agent.look.woman, agent.tall), agent.babyDye);
    // Shopping hangs from the right hand, wherever the walk has swung it.
    if (near && agent.bag > 0.0f && !agent.pram && agent.look.arms == Arms::Free) {
        Vec3 hand{}; float all = 0.0f; for (int k = 0; k < n; ++k) { hand += person(agent.templateIndex / kLooks, agent.templateIndex % kLooks, agent.look, poses[k].first, 1).hand * poses[k].second; all += poses[k].second; }
        hand = hand * (1.0f / std::max(all, 0.01f)); if (felt.act.on() && (agent.position - viewer_).length() < 6.0f * gQuality.reach) if (const Template& t2 = person(agent.templateIndex / kLooks, agent.templateIndex % kLooks, agent.look, base, 2); t2.face.rig.on) hand = motion::handAt(t2.face.rig, felt.act, 0, t2.hand); if (hand.y > 0.01f) appendTransformed(bagTemplate_, stance * Mat4::translation({hand.x * agent.girth, hand.y * agent.tall, hand.z * agent.girth}));
    }
}

int AgentManager::walkOf(const Agent& a) { const int role = a.templateIndex / kLooks, variant = a.templateIndex % kLooks; return citizenmesh::gaitOf(6000 + variant * 97 + role * 13, a.look); }

void AgentManager::draw() const { mesh_.draw(); }

} // namespace cityscape
