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
    templates_.clear();

    // Build the mesh library once: a few variants of each vehicle kind, then
    // the pedestrian roles.
    MeshBuilder builder;
    auto addTemplate = [&](auto buildFn) {
        builder.clear();
        buildFn(builder);
        templates_.push_back({builder.vertices(), builder.indices()});
    };

    for (int k = 0; k < int(VehicleKind::Count); ++k)
        for (int v = 0; v < Traffic::kVariants; ++v)
            addTemplate([&](MeshBuilder& mb) {
                vehiclemesh::build(mb, VehicleKind(k), 3000 + k * 131 + v * 17);
            });

    people_.assign(size_t(int(CitizenRole::Count) * kLooks * citizenmesh::kPoses * 2), {});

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
    const auto settle = [&](Agent& a, const Household& h, size_t me) {
        const Member& m = h.members[me];
        a.name = h.nameOf(me); a.age = m.age; a.mind.work = m.work;
        a.title = m.job; if (m.work >= 0) { std::string where = registry.buildings()[size_t(m.work)].def->displayName; if (!where.empty()) where[0] = char(std::tolower(where[0])); a.title += " at the " + where; }
        a.family.clear();
        for (size_t k = 0; k < h.members.size(); ++k) if (k != me) a.family += (a.family.empty() ? "Lives with " : ", ") + h.members[k].first + " (" + h.relation(me, k) + ")";
        if (a.family.empty()) a.family = "Lives alone";
    };
    for (size_t i = 0; i < agents_.size(); ++i) {
        Agent& a = agents_[i];
        if (!a.onFoot || (!a.name.empty() && std::binary_search(homes_.begin(), homes_.end(), a.homeId))) continue;
        a.homeId = homes_[size_t(rng_.range(0, int(homes_.size())))];
        const uint32_t seed = personSeed(int(i)); const CitizenRole role = CitizenRole(a.templateIndex / kLooks);
        a.mind.born(seed, role); a.with = -1;
        a.flat = int(seed % uint32_t(std::max(1, Families::homesIn(registry.buildings()[size_t(a.homeId)]))));
        const bool young = role == CitizenRole::Child;
        if (young) {
            // Out with a parent, if one of the grown-ups about has children.
            for (int tries = 0; tries < 24 && a.with < 0; ++tries) {
                const int k = rng_.range(0, int(agents_.size())); const Agent& g = agents_[size_t(k)];
                if (size_t(k) == i || !g.onFoot || g.with >= 0 || g.name.empty() || g.templateIndex / kLooks == int(CitizenRole::Child) || std::any_of(agents_.begin(), agents_.end(), [&](const Agent& o) { return o.with == k; })) continue;
                const Household h = families.at(registry, g.homeId, g.flat, day);
                for (size_t m = 0; m < h.members.size(); ++m) if (h.members[m].child && h.members[m].age > 2 && h.members[m].age < 13) { a.homeId = g.homeId; a.flat = g.flat; a.with = k; settle(a, h, m); break; }
            }
            if (a.with >= 0) continue;
        }
        const Household h = families.at(registry, a.homeId, a.flat, day);
        size_t me = size_t(h.members.size()); for (size_t m = 0; m < h.members.size(); ++m) if (h.members[m].child == young && (me == h.members.size() || rng_.chance(0.5f))) me = m;
        if (me == h.members.size()) me = 0;
        if (!h.members.empty()) settle(a, h, me);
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
    p.name = a.name; p.work = a.title; p.family = a.family; p.age = a.age;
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
            drawPerson(int(role) * kLooks + k, busy ? citizenmesh::kWork : citizenmesh::kStand,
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
            a.heading = std::atan2(d.x, d.z) * kRad2Deg; b.heading = a.heading + 180.0f; ++chats_;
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
    if (d < 0.06f) {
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
    agent.position.x += dir.x * std::min(d, agent.speed * dt);
    agent.position.z += dir.z * std::min(d, agent.speed * dt);
    agent.position.y = roads.walkYAt(agent.position.x, agent.position.z);
    // The shop floor is level even where the ground outside it is not.
    if (d < 0.5f && agent.errand == Errand::ToDoor)
        agent.position.y = std::max(agent.position.y, agent.door.y);
    agent.heading = std::atan2(dir.x, dir.z) * kRad2Deg;
    agent.bobPhase += dt * agent.speed / citizenmesh::kStride * kTwoPi;
    drawWalker(agent, true);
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
    clock_ += dt;

    traffic_.update(roads, dt);
    traffic_.each(roads, [&](VehicleKind kind, int variant, const Vec3& at, float heading, float pitch, float size, bool leads) {
        const Mat4 t = Mat4::translation(at) * Mat4::rotationY(heading * kDeg2Rad) * Mat4::rotationX(-pitch * kDeg2Rad) *
                       Mat4::scaling({size, size, size});
        appendTransformed(templates_[size_t(int(kind) * Traffic::kVariants + variant)], t);
        if (leads) addBeam(roads, at, heading, vehiclemesh::length(kind));
    });
    // The lamps that are lit on the traffic lights.
    traffic_.eachLamp(roads, [&](const Vec3& at, float facing, int which) {
        appendTransformed(lampTemplates_[which], Mat4::translation(at) * Mat4::rotationY(facing * kDeg2Rad));
    });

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
                drawWalker(agent, go > 0.02f * dt * 10.0f); continue;
            }
            if (agent.mind.chatting > 0.0f) { agent.mind.chatting -= dt; drawWalker(agent, false); continue; }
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

        if (distance < 0.08f) {
            ++agent.pathIndex;
            continue;
        }

        const float pace = roads.isCrossingShut(next) && !roads.isCrossingShut(current) ? 0.0f : agent.speed * (alarm_ ? 2.4f : wet_ ? 1.35f : 1.0f);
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
        if (walking) agent.bobPhase += dt * agent.speed / citizenmesh::kStride * kTwoPi;
        drawWalker(agent, walking);
    }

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

void AgentManager::appendTransformed(const Template& tpl, const Mat4& transform) {
    const uint32_t base = uint32_t(vertices_.size());
    vertices_.reserve(vertices_.size() + tpl.vertices.size());

    for (const Vertex& v : tpl.vertices) {
        Vertex out;
        out.position = transform.transformPoint(v.position);
        // The transform is a rotation and a translation only, so the normal
        // rides the same matrix with translation dropped.
        out.normal   = transform.transformDirection(v.normal);
        out.color    = v.color;
        out.surface  = v.surface;   // or bodywork and windscreens shade as chalk
        vertices_.push_back(out);
    }

    indices_.reserve(indices_.size() + tpl.indices.size());
    for (uint32_t i : tpl.indices) indices_.push_back(base + i);
}

const AgentManager::Template& AgentManager::person(int look, int pose, int detail) {
    Template& t = people_[size_t((look * citizenmesh::kPoses + pose) * 2 + detail)];
    if (t.vertices.empty()) {
        MeshBuilder mb;
        citizenmesh::build(mb, CitizenRole(look / kLooks), 6000 + look * 97, pose, detail);
        t = {mb.vertices(), mb.indices()};
    }
    return t;
}

void AgentManager::drawPerson(int look, int pose, const Mat4& at) {
    const Vec3 p = at.transformPoint({0.0f, 0.0f, 0.0f});
    appendTransformed(person(look, pose, (p - viewer_).length() < 20.0f ? 1 : 0), at);
}

void AgentManager::drawWalker(const Agent& agent, bool walking) {
    using namespace citizenmesh;
    const float turn = agent.bobPhase / kTwoPi;
    const int pose = walking ? int((turn - std::floor(turn)) * float(kWalkPoses)) % kWalkPoses : kStand;
    const Mat4 t = Mat4::translation(agent.position) * Mat4::rotationY(agent.heading * kDeg2Rad);
    drawPerson(agent.templateIndex, pose, t);
    if (agent.bag > 0.0f) appendTransformed(bagTemplate_, t);
}

void AgentManager::draw() const { mesh_.draw(); }

} // namespace cityscape
