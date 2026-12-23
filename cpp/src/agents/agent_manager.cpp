#include "agents/agent_manager.h"
#include "sim/emergencies.h"
#include "sim/opinions.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// Vehicles drive on the left of the centre line, pedestrians keep to the kerb.
constexpr float kVehicleLane    = 0.17f;
constexpr float kPedestrianLane = 0.44f;

float shortestTurn(float from, float to) {
    float delta = std::fmod(to - from + 540.0f, 360.0f) - 180.0f;
    return delta;
}

} // namespace

void AgentManager::initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed) {
    rng_.reseed(seed);
    pathfinder_.initialise(grid.width(), grid.depth());
    traffic_.initialise(grid, seed ^ 0x7CA2);
    agents_.clear();
    templates_.clear(); lite_.clear();

    // Build the mesh library once: a few variants of each vehicle kind, then
    // the pedestrian roles.
    MeshBuilder builder;
    auto addTemplate = [&](auto buildFn) {
        builder.clear();
        buildFn(builder);
        templates_.push_back({builder.vertices(), builder.indices()});
        // For the distance: corners drawn together onto a grid, and every face
        // that comes to nothing dropped. Six pixels long, nobody can tell.
        const Template& full = templates_.back(); Template lite; std::unordered_map<uint64_t, uint32_t> made;
        const auto snap = [](float v) { return std::round(v / 0.036f) * 0.036f; };
        for (size_t i = 0; i + 2 < full.indices.size(); i += 3) {
            Vertex v[3]; for (int k = 0; k < 3; ++k) { v[k] = full.vertices[full.indices[i + size_t(k)]]; v[k].position = {snap(v[k].position.x), snap(v[k].position.y), snap(v[k].position.z)}; }
            const Vec3 n = cross(v[1].position - v[0].position, v[2].position - v[0].position); if (n.length() < 1e-6f) continue; const Vec3 face = n.normalised();
            for (Vertex& p : v) {
                p.normal = face; const uint64_t key = (uint64_t(uint32_t(int(std::lround(p.position.x / 0.036f)) + 200) & 511u) | uint64_t(uint32_t(int(std::lround(p.position.y / 0.036f)) + 200) & 511u) << 9 | uint64_t(uint32_t(int(std::lround(p.position.z / 0.036f)) + 200) & 511u) << 18 | uint64_t(uint32_t(int(face.x * 3.4f + 4.0f)) & 7u) << 27 | uint64_t(uint32_t(int(face.y * 3.4f + 4.0f)) & 7u) << 30 | uint64_t(uint32_t(int(face.z * 3.4f + 4.0f)) & 7u) << 33) ^ uint64_t(p.color) << 28;
                const auto [it, fresh] = made.try_emplace(key, uint32_t(lite.vertices.size())); if (fresh) lite.vertices.push_back(p); lite.indices.push_back(it->second);
            }
        }
        lite_.push_back(std::move(lite));
    };

    for (int k = 0; k < int(VehicleKind::Count); ++k)
        for (int v = 0; v < Traffic::kVariants; ++v)
            addTemplate([&](MeshBuilder& mb) {
                vehiclemesh::build(mb, VehicleKind(k), 3000 + k * 131 + v * 17);
            });

    people_.clear();
    builder.clear(); citizenmesh::pram(builder, citizenmesh::marks().c[citizenmesh::Dye::Extra]); pram_ = {builder.vertices(), builder.indices()};
    builder.clear(); citizenmesh::baby(builder, citizenmesh::marks()); baby_ = {builder.vertices(), builder.indices()};

    builder.clear();
    builder.pushSurface(surfaces::Paint);
    builder.addGroundedBox({0.056f, 0.062f, 0.006f}, {0.026f, 0.06f, 0.05f}, palette::hex("E8F0F4"));
    builder.addBox({0.056f, 0.094f, 0.006f}, {0.027f, 0.018f, 0.051f}, palette::hex("D8574A"));
    builder.popSurface();
    bagTemplate_ = {builder.vertices(), builder.indices()};
    const Color lens[] = {palette::hex("FF4030"), palette::hex("FFB52E"), palette::hex("38E07A")};
    for (int i = 0; i < 3; ++i) {
        builder.clear();
        builder.addPanel({0.0f, 0.565f - 0.065f * float(i), 0.166f}, 0.05f, 0.05f, lens[i].withAlpha(0.0f));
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
            agent.position = {float(from.x) + 0.5f, agent.position.y, float(from.z) + 0.5f};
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
        a.look.expecting = m.expecting && h.books.due - float(day) < 130.0f; a.dye = dyeOf(h, m); a.pram = false;
        a.templateIndex = int(roleOf(m, s >> 5)) * kLooks + int((s >> 9) % uint32_t(kLooks));
        a.speed = (a.look.stage == Stage::Elder ? 0.36f : 0.44f) + float(s % 100u) * 0.0015f;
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

void AgentManager::addCrews(const RoadNetwork& roads) {
    if (!emergencies_) return;
    for (const Responder& r : emergencies_->responders()) {
        const VehicleKind kind = r.kind == Trouble::Crime ? VehicleKind::PoliceCar
                               : r.kind == Trouble::Fire  ? VehicleKind::FireEngine : VehicleKind::Ambulance;
        appendTransformed(templates_[size_t(int(kind) * Traffic::kVariants)],
                          Mat4::translation(r.position) * Mat4::rotationY(r.heading * kDeg2Rad));
        addBeam(roads, r.position, r.heading, vehiclemesh::length(kind));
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
            Vec3 p = road + in * (r.kind == Trouble::Fire ? 0.36f : 0.46f) + side * (k == 0 ? -0.24f : 0.2f);
            p.y = roads.walkYAt(p.x, p.z);
            const float facing = std::atan2(in.x, in.z) * kRad2Deg + (k == 0 ? 14.0f : -12.0f);
            // One gets on with it while the other looks on, turn about.
            const bool busy = std::fmod(clock_ * 0.35f + float(k) * 0.5f, 1.0f) < 0.6f;
            citizenmesh::Look look; look.keyed = true; look.woman = (r.incident + k) & 1; const uint32_t s = uint32_t(r.incident * 7 + k);
            drawPerson(int(role), int(s % 4u), look, citizenmesh::dress(s, citizenmesh::skinColour(float(s * 37u % 100u) * 0.01f), palette::hex(s & 2u ? "2A1D15" : "5A3D26"), palette::hex("3E2618"), look.woman, citizenmesh::Stage::Adult), busy ? citizenmesh::kWork : citizenmesh::kStand,
                       Mat4::translation(p) * Mat4::rotationY(facing * kDeg2Rad));
        }
    }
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
    if (!o.place || !roads.isWalkable(o.place->road)) { agent.mind.want = Want::Stroll; return false; }
    if (from == o.place->road) agent.path.assign(1, from);
    else if (!pathfinder_.find(roads, from, o.place->road, true, agent.path)) { agent.mind.want = Want::Stroll; return false; }
    agent.pathIndex = 0;
    if (agent.position.x == 0.0f && agent.position.z == 0.0f) agent.position = {float(from.x) + 0.5f, 0.0f, float(from.z) + 0.5f};
    agent.errand = Agent::Errand::Walking;
    agent.shopId = o.place->id;
    agent.door   = o.place->door;
    return true;
}

// People who pass each other and could do with some company stop to talk.
void AgentManager::meetOthers() {
    std::unordered_map<int64_t, std::vector<int>> near;
    const auto key = [](const Vec3& p) { return (int64_t(std::floor(p.x)) << 32) ^ uint32_t(int(std::floor(p.z))); };
    for (size_t i = 0; i < agents_.size(); ++i) {
        Agent& a = agents_[i];
        if (!a.onFoot || a.with >= 0 || a.path.size() < 2 || a.errand == Agent::Errand::Inside || a.errand == Agent::Errand::ToDoor || a.errand == Agent::Errand::Leaving || a.mind.chatting > 0.0f || a.mind.notAgain > 0.0f) continue;
        auto& cell = near[key(a.position)];
        for (int k : cell) {
            Agent& b = agents_[size_t(k)];
            const Vec3 d = b.position - a.position; const float far = std::hypot(d.x, d.z);
            if (b.mind.chatting > 0.0f || far > 0.6f || a.mind.need[3] + b.mind.need[3] < 0.75f) continue;
            const float t = rng_.range(3.5f, 9.0f);
            a.mind.chatting = b.mind.chatting = t; a.mind.notAgain = b.mind.notAgain = 5.0f;
            a.mind.friendName = b.name; b.mind.friendName = a.name;
            a.mind.need[3] *= 0.35f; b.mind.need[3] *= 0.35f;
            // An arm's length apart, or the length of a pram.
            const float room = a.pram || b.pram ? 0.40f : 0.21f; const Vec3 way = far > 0.02f ? Vec3{d.x / far, 0, d.z / far} : Vec3{0, 0, 1};
            if (far < room) { const float y = b.position.y; b.position = a.position + way * room; b.position.y = y; }
            a.heading = std::atan2(way.x, way.z) * kRad2Deg; b.heading = a.heading + 180.0f; ++chats_;
            break;
        }
        if (a.mind.chatting <= 0.0f) cell.push_back(int(i));
    }
}

// Handles the part of a trip that is off the road. True while it is in charge.
bool AgentManager::runErrand(const RoadNetwork& roads, Agent& agent, float dt) {
    using Errand = Agent::Errand;
    if (agent.errand == Errand::None) return false;
    const bool arrived = agent.path.size() < 2 || agent.pathIndex + 1 >= agent.path.size();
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
        goal = mid + side.normalised() * kPedestrianLane;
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
    agent.position.x += dir.x * std::min(d, agent.speed * agent.room * dt);
    agent.position.z += dir.z * std::min(d, agent.speed * agent.room * dt);
    agent.position.y = roads.walkYAt(agent.position.x, agent.position.z);
    // The shop floor is level even where the ground outside it is not.
    if (d < 0.5f && agent.errand == Errand::ToDoor)
        agent.position.y = std::max(agent.position.y, agent.door.y);
    agent.heading = std::atan2(dir.x, dir.z) * kRad2Deg;
    agent.bobPhase += dt * agent.speed / citizenmesh::kStride * kTwoPi;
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
    a.speed      = rng_.range(0.4f, 0.62f);
    a.laneOffset = rng_.sign() * kPedestrianLane;
    a.bobPhase   = rng_.range(0.0f, kTwoPi);
    return a;
}

void AgentManager::follow(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan) {
    traffic_.follow(grid, roads, plan);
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
            if (!roads.hasRoad(c)) { a.path.clear(); a.pathIndex = 0; a.errand = Agent::Errand::None; break; }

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
    vertices_.clear();
    beamVertices_.clear();
    beamIndices_.clear();
    indices_.clear();
    boxes_.clear(); outdoors_.clear();
    clock_ += dt;
    // Shapes nobody has needed for a while are dropped, a few seconds apart.
    if (++frame_ % 240 == 0 && people_.size() > 1400) for (auto it = people_.begin(); it != people_.end();) it = frame_ - it->second.used > 200 ? people_.erase(it) : std::next(it);

    traffic_.update(roads, dt);
    traffic_.each(roads, [&](VehicleKind kind, int variant, const Vec3& at, float heading, float pitch, float size, bool leads) {
        const Mat4 t = Mat4::translation(at) * Mat4::rotationY(heading * kDeg2Rad) * Mat4::rotationX(-pitch * kDeg2Rad) *
                       Mat4::scaling({size, size, size});
        if ((at - viewer_).length() < 95.0f) boxes_.push_back({at, heading, vehiclemesh::length(kind)});
        if (inView(at, 1.4f)) appendTransformed(((at - viewer_).length() > 30.0f ? lite_ : templates_)[size_t(int(kind) * Traffic::kVariants + variant)], t);
        if (leads) addBeam(roads, at, heading, vehiclemesh::length(kind));
    });
    // The lamps that are lit on the traffic lights.
    traffic_.eachLamp(roads, [&](const Vec3& at, float facing, int which) {
        appendTransformed(lampTemplates_[which], Mat4::translation(at) * Mat4::rotationY(facing * kDeg2Rad));
    });

    trafficCorners_ = int(vertices_.size());
    inside_ = 0;
    // The sirens: whatever they were doing, they drop it and run.
    if (scatter_) { scatter_ = false; for (Agent& a : agents_) if (a.onFoot && a.errand == Agent::Errand::Walking) { if (a.pathIndex < a.path.size()) a.path.resize(std::min(a.path.size(), a.pathIndex + 2)); a.errand = Agent::Errand::None; a.mind.chatting = 0.0f; a.repathTimer = 0.0f; } }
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
                const float h = big.heading * kDeg2Rad; Vec3 to = big.position + Vec3{std::cos(h) * 0.125f, 0, -std::sin(h) * 0.125f}; to.y = roads.walkYAt(to.x, to.z);
                Vec3 step = to - agent.position; step.y = 0; const float far = step.length(), go = far > 1.5f ? far : std::min(far, dt * (big.speed + far * 3.0f));
                if (far > 1e-4f) agent.position += step * (go / far); agent.position.y = std::max(roads.walkYAt(agent.position.x, agent.position.z), grid.sampleHeight(agent.position.x, agent.position.z));
                agent.heading += shortestTurn(agent.heading, big.heading) * std::min(1.0f, dt * 8.0f); agent.bobPhase += go / (citizenmesh::kStride * 0.68f) * kTwoPi;
                shows(agent, go > 0.02f * dt * 10.0f); continue;
            }
            if (agent.mind.chatting > 0.0f) { agent.mind.chatting -= dt; shows(agent, false); continue; }
            if (runErrand(roads, agent, dt)) continue;
        }
        // Give up and look for a new route if there is nowhere to go.
        if (agent.path.size() < 2 || agent.pathIndex + 1 >= agent.path.size()) {
            agent.repathTimer -= dt;
            if (agent.repathTimer <= 0.0f) {
                const bool shopping = agent.onFoot && goSomewhere(roads, agent, int(&agent - agents_.data()));
                if (shopping && agent.path.size() < 2) continue;
                if (!shopping && !chooseRoute(roads, agent, rng_)) {
                    // Spread retries out, or every stranded agent re-searches
                    // the graph on the same frame.
                    agent.repathTimer = rng_.range(0.6f, 2.4f);
                    ++stranded_;
                    continue;
                }
            } else {
                ++stranded_;
                continue;
            }
        }

        const Coord current = agent.path[agent.pathIndex];
        const Coord next    = agent.path[agent.pathIndex + 1];

        const Vec3 a{float(current.x) + 0.5f, 0.0f, float(current.z) + 0.5f};
        const Vec3 b{float(next.x) + 0.5f,    0.0f, float(next.z) + 0.5f};
        const Vec3 forward = (b - a).normalised();
        const Vec3 right{forward.z, 0.0f, -forward.x};

        // Along the pavement on the same side all the way. At a turn, make for
        // where the two pavements meet rather than cutting across the junction.
        Vec3 target = b + right * agent.laneOffset;
        if (agent.pathIndex + 2 < agent.path.size()) {
            const Coord after = agent.path[agent.pathIndex + 2];
            const Vec3 onward{float(after.x - next.x), 0.0f, float(after.z - next.z)};
            if (std::fabs(dot(onward, forward)) < 0.5f) target += Vec3{onward.z, 0.0f, -onward.x} * agent.laneOffset;
        }
        Vec3 flat{agent.position.x, 0.0f, agent.position.z};
        const Vec3 toTarget = target - flat;
        const float distance = toTarget.length();

        // There, or carried past it by going round somebody.
        if (distance < 0.08f || (distance < 0.45f && dot(toTarget, forward) < 0.03f)) {
            ++agent.pathIndex; shows(agent, true);
            continue;
        }

        const float pace = roads.isCrossingShut(next) && !roads.isCrossingShut(current) ? 0.0f : agent.speed * agent.room * (alarm_ ? 2.4f : wet_ ? 1.35f : 1.0f);
        const Vec3 step = toTarget / distance * std::min(distance, pace * dt);
        flat += step;

        // Stand on whatever is under the wheels at this exact point, not at
        // the middle of the tile being driven towards. Sampling the next
        // tile sank traffic into the road on every slope and dropped it
        // through the carriageway at the crest of a hill.
        float groundY = roads.walkYAt(flat.x, flat.z);

        // Nothing is ever allowed under the ground. Bridges aside, this is
        // the floor: if the road lookup disagrees with the terrain, the
        // terrain wins.
        if (!roads.isBridge(roads.hasRoad(next) ? next : current))
            groundY = std::max(groundY, grid.sampleHeight(flat.x, flat.z));

        agent.position = {flat.x, groundY, flat.z};

        // Turn towards the direction of travel rather than snapping, so
        // corners read as a vehicle steering round them.
        const float desired = std::atan2(forward.x, forward.z) * kRad2Deg;
        agent.heading += shortestTurn(agent.heading, desired) *
                         std::min(1.0f, dt * (agent.onFoot ? 10.0f : 6.0f));

        const bool walking = pace > 0.0f;
        if (walking) agent.bobPhase += dt * agent.speed * agent.room / citizenmesh::kStride * kTwoPi;
        shows(agent, walking);
    }
    standClear(grid, roads, dt);
    for (const auto& [i, walking] : outdoors_) drawWalker(agents_[size_t(i)], walking);

    addCrews(roads);
    mesh_.upload(vertices_, indices_, true);
    beams_.upload(beamVertices_, beamIndices_, true);
    refreshTimer_ += dt;
}

void AgentManager::addBeam(const RoadNetwork& roads, const Vec3& position, float heading, float length) {
    const float a = heading * kDeg2Rad;
    const Vec3 ahead{std::sin(a), 0.0f, std::cos(a)}, side{ahead.z, 0.0f, -ahead.x};
    const float nose = length * 0.5f;
    const uint32_t base = uint32_t(beamVertices_.size());
    // Three rows of three: bright down the middle, nothing at the edges.
    for (int r = 0; r < 3; ++r)
        for (int c = -1; c <= 1; ++c) {
            const float along = nose + (r == 0 ? 0.02f : r == 1 ? 0.45f : 1.5f);
            const float wide = r == 0 ? 0.16f : r == 1 ? 0.3f : 0.5f;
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
constexpr float kPramAhead = 0.19f, kPramRoom = 0.072f, kCarHalf = 0.135f;
float roomFor(const citizenmesh::Look& k) { return k.stage == citizenmesh::Stage::Toddler ? 0.036f : k.stage == citizenmesh::Stage::Child ? 0.046f : 0.060f; }
int64_t cellOf(float x, float z) { return (int64_t(std::floor(x)) << 32) ^ int64_t(uint32_t(int32_t(std::floor(z)))); }
}

// Nobody walks through anybody. First everyone looks ahead and steps aside for
// whoever is coming, each to their own right, as people do; then any who are
// still touching are moved apart.
void AgentManager::standClear(const WorldGrid& grid, const RoadNetwork& roads, float dt) {
    bodies_.clear(); cells_.clear(); overlaps_ = 0;
    std::vector<Vec3> before(outdoors_.size()); std::vector<int> bodyOf(agents_.size(), -1);
    const auto ahead = [](const Agent& a) { const float h = a.heading * kDeg2Rad; return Vec3{std::sin(h), 0, std::cos(h)}; };
    for (size_t i = 0; i < outdoors_.size(); ++i) {
        const auto [n, walking] = outdoors_[i]; Agent& a = agents_[size_t(n)]; before[i] = a.position; a.room = 1.0f;
        bodyOf[size_t(n)] = int(bodies_.size()); bodies_.push_back({a.position, roomFor(a.look), n, a.mind.chatting > 0.0f ? 0.12f : 1.0f});
        if (a.pram) bodies_.push_back({a.position + ahead(a) * kPramAhead, kPramRoom, n, a.mind.chatting > 0.0f ? 0.12f : 1.0f});
    }
    if (playerOn_) bodies_.push_back({player_, 0.060f, -1, 0.0f});
    for (size_t i = 0; i < bodies_.size(); ++i) cells_[cellOf(bodies_[i].at.x, bodies_[i].at.z)].push_back(int(i));
    std::vector<std::pair<int, int>> pairs;
    for (size_t i = 0; i < bodies_.size(); ++i) for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) {
        const auto it = cells_.find(cellOf(bodies_[i].at.x + float(x), bodies_[i].at.z + float(z))); if (it == cells_.end()) continue;
        for (int k : it->second) if (k > int(i) && bodies_[size_t(k)].agent != bodies_[i].agent && std::fabs(bodies_[size_t(k)].at.y - bodies_[i].at.y) < 0.4f && std::hypot(bodies_[size_t(k)].at.x - bodies_[i].at.x, bodies_[size_t(k)].at.z - bodies_[i].at.z) < 0.62f) pairs.push_back({int(i), k});
    }
    std::vector<Vec3> shift(agents_.size());
    for (const auto& [p, q] : pairs) {
        const Body &A = bodies_[size_t(p)], &B = bodies_[size_t(q)];
        const bool together = (A.agent >= 0 && agents_[size_t(A.agent)].with == B.agent) || (B.agent >= 0 && agents_[size_t(B.agent)].with == A.agent); if (together) continue;
        for (int side = 0; side < 2; ++side) {
            const Body &me = side ? B : A, &them = side ? A : B; if (me.agent < 0) continue; Agent& a = agents_[size_t(me.agent)]; if (a.mind.chatting > 0.0f || a.with >= 0) continue;
            const Vec3 f = ahead(a), right{f.z, 0, -f.x}, d{them.at.x - me.at.x, 0, them.at.z - me.at.z}; const float along = dot(d, f), across = dot(d, right), need = me.r + them.r + 0.02f;
            if (along < 0.02f || along > 0.55f || std::fabs(across) > need) continue;
            const float theirs = them.agent < 0 || agents_[size_t(them.agent)].mind.chatting > 0.0f ? 0.0f : dot(ahead(agents_[size_t(them.agent)]), f) * agents_[size_t(them.agent)].speed;
            if (theirs > a.speed * 0.98f) continue;                                         // walking off ahead of us
            // Whichever way is shorter; if it is dead ahead, to the right.
            const float go = (across > need * 0.25f ? -1.0f : 1.0f) * (need - std::fabs(across) * 0.6f) * (1.0f - along / 0.62f);
            shift[size_t(me.agent)] += right * (go * std::min(1.0f, dt * 7.0f));
            if (along < need + 0.05f && a.held < 4.0f) a.room = std::min(a.room, 0.35f);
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
        if (!roads.hasRoad(c)) continue; if (roads.isRoundabout(c)) fixed.push_back({int(i), {float(c.x) + 0.5f, 0, float(c.z) + 0.5f}, 0.18f}); if (roads.lampAt(c, lamp, facing)) fixed.push_back({int(i), lamp, 0.018f});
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
                Body& b = bodies_[size_t(k)]; const Vec3 d{b.at.x - c.at.x, 0, b.at.z - c.at.z}; const float along = dot(d, f), across = dot(d, right), side = kCarHalf + b.r - std::fabs(across), end = c.length * 0.5f + b.r - std::fabs(along);
                if (side <= 0.0f || end <= 0.0f || std::fabs(b.at.y - c.at.y) > 0.35f) continue;
                move(b, side < end ? right * (across < 0 ? -side : side) : f * (along < 0 ? -end : end));
            }
        }
    }
    for (size_t i = 0; i < outdoors_.size(); ++i) {
        Agent& a = agents_[size_t(outdoors_[i].first)]; const Vec3& was = before[i]; Vec3& at = a.position;
        if (std::hypot(at.x - was.x, at.z - was.z) > 1e-5f) {
            // Never off a bridge, or into a wall.
            const Coord from{int(std::floor(was.x)), int(std::floor(was.z))}, to{int(std::floor(at.x)), int(std::floor(at.z))};
            if (roads.isWalkable(from) && !roads.isWalkable(to)) { at.x = clampf(at.x, float(from.x) + 0.02f, float(from.x) + 0.98f); at.z = clampf(at.z, float(from.z) + 0.02f, float(from.z) + 0.98f); }
            const Coord on{int(std::floor(at.x)), int(std::floor(at.z))}; const float road = roads.walkYAt(at.x, at.z); at.y = roads.isBridge(on) ? road : roads.hasRoad(on) ? std::max(road, grid.sampleHeight(at.x, at.z)) : was.y;
        }
        a.held = a.room < 0.5f && a.mind.chatting <= 0.0f ? a.held + dt : std::max(0.0f, a.held - dt * 2.0f);
    }
    for (const auto& [p, q] : pairs) { const Body &A = bodies_[size_t(p)], &B = bodies_[size_t(q)]; overlaps_ += A.r + B.r - std::hypot(A.at.x - B.at.x, A.at.z - B.at.z) > 0.025f; }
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
    const Vec4 c = view_ * Vec4{at, 1.0f};
    // A margin, so that shadows do not vanish with whoever is casting them.
    const float room = c.w * 1.12f + size * 2.4f; return c.w > -size && std::fabs(c.x) < room && std::fabs(c.y) < room;
}

void AgentManager::appendTransformed(const Template& tpl, const Mat4& transform) {
    stamp(vertices_, indices_, tpl.vertices, tpl.indices, transform, [](uint32_t c) { return c; });
}

void AgentManager::appendPainted(const Template& tpl, const Mat4& transform, const citizenmesh::Dye& dye) {
    uint32_t last = 1, turned = 1;
    stamp(vertices_, indices_, tpl.vertices, tpl.indices, transform, [&](uint32_t c) { if (c != last) { last = c; turned = citizenmesh::paint(c, dye); } return turned; });
}

const AgentManager::Template& AgentManager::person(int role, int variant, const citizenmesh::Look& look, int pose, int detail) {
    const uint64_t key = uint64_t(role) | uint64_t(variant) << 4 | uint64_t(look.woman) << 8 | uint64_t(look.stage) << 9 | uint64_t(look.expecting) << 12 | uint64_t(look.arms) << 13 | uint64_t(pose) << 16 | uint64_t(detail) << 24;
    Shape& t = people_[key]; t.used = frame_;
    if (t.tpl.vertices.empty()) {
        MeshBuilder mb;
        citizenmesh::build(mb, CitizenRole(role), 6000 + variant * 97 + role * 13, pose, detail, nullptr, &look);
        t.tpl = {mb.vertices(), mb.indices()};
    }
    return t.tpl;
}

void AgentManager::drawPerson(int role, int variant, const citizenmesh::Look& look, const citizenmesh::Dye& dye, int pose, const Mat4& at) {
    const float far = (at.transformPoint({0.0f, 0.0f, 0.0f}) - viewer_).length();
    if (far > 95.0f || !inView(at.transformPoint({0.0f, 0.15f, 0.0f}), 0.5f)) return;
    // From across the street nobody can tell one haircut from another.
    const int detail = far < 4.5f ? 2 : far < 17.0f ? 1 : 0;
    appendPainted(person(role, detail ? variant : variant & 3, look, pose, detail), at, dye);
}

void AgentManager::drawWalker(const Agent& agent, bool walking) {
    using namespace citizenmesh;
    const float turn = agent.bobPhase / kTwoPi;
    int pose = walking ? int((turn - std::floor(turn)) * float(kWalkPoses)) % kWalkPoses : kStand;
    if (!walking && agent.look.arms == Arms::Free && agent.look.stage >= Stage::Teen) pose = agent.mind.chatting > 0.0f ? (std::fmod(clock_ * 0.4f + agent.laneOffset * 1.3f + agent.speed * 9.0f, 1.0f) < 0.5f ? kTalk : kStand) : agent.templateIndex % 3 == 0 ? kPhone : kStand;
    const Mat4 t = Mat4::translation(agent.position) * Mat4::rotationY(agent.heading * kDeg2Rad);
    const bool near = (agent.position - viewer_).length() < 60.0f && inView(agent.position, 0.6f);
    drawPerson(agent.templateIndex / kLooks, agent.templateIndex % kLooks, agent.look, agent.dye, pose, t);
    if (near && agent.pram) { const Mat4 at = t * Mat4::translation({0, 0, 0.19f}); appendPainted(pram_, at, agent.babyDye); appendPainted(baby_, at * Mat4::translation({0, 0.128f, 0.0f}) * Mat4::rotationY(90.0f * kDeg2Rad) * Mat4::scaling({0.86f, 0.86f, 0.86f}), agent.babyDye); }
    else if (near && agent.look.arms == Arms::Carry) appendPainted(baby_, t * Mat4::translation({0.0f, 0.212f, 0.047f}) * Mat4::rotationZ(0.42f) * Mat4::rotationX(0.6f) * Mat4::scaling({0.74f, 0.74f, 0.74f}), agent.babyDye);
    if (agent.bag > 0.0f && !agent.pram) appendTransformed(bagTemplate_, t);
}

void AgentManager::draw() const { mesh_.draw(); }

} // namespace cityscape
