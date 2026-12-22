#include "agents/agent_manager.h"
#include "sim/emergencies.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// Vehicles drive on the left of the centre line, pedestrians keep to the kerb.
constexpr float kVehicleLane    = 0.17f;
constexpr float kPedestrianLane = 0.38f;

float shortestTurn(float from, float to) {
    float delta = std::fmod(to - from + 540.0f, 360.0f) - 180.0f;
    return delta;
}

} // namespace

void AgentManager::initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed) {
    rng_.reseed(seed);
    pathfinder_.initialise(grid.width(), grid.depth());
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
        for (int v = 0; v < 3; ++v)
            addTemplate([&](MeshBuilder& mb) {
                vehiclemesh::build(mb, VehicleKind(k), 3000 + k * 131 + v * 17);
            });

    firstPedestrianTemplate_ = int(templates_.size());

    for (int r = 0; r < int(CitizenRole::Count); ++r)
        for (int v = 0; v < 3; ++v)
            addTemplate([&](MeshBuilder& mb) {
                citizenmesh::build(mb, CitizenRole(r), 6000 + r * 97 + v * 23);
            });

    builder.clear();
    builder.pushSurface(surfaces::Paint);
    builder.addGroundedBox({0.075f, 0.09f, 0.0f}, {0.05f, 0.08f, 0.07f}, palette::hex("E8F0F4"));
    builder.addBox({0.075f, 0.13f, 0.0f}, {0.052f, 0.02f, 0.072f}, palette::hex("D8574A"));
    builder.popSurface();
    bagTemplate_ = {builder.vertices(), builder.indices()};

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

void AgentManager::setShops(const BuildingRegistry& registry) {
    shops_.clear();
    for (const BuildingInstance& b : registry.buildings()) {
        if (!b.isShop() || !b.frontDoor.valid() || !b.isComplete()) continue;
        // The door is in the middle of the front, which faces rotation * 90.
        const float a = float(b.rotation) * 90.0f * kDeg2Rad;
        const Vec3 out{std::sin(a), 0.0f, std::cos(a)};
        const float half = float(b.def->sizeZ) * 0.5f;
        const Vec3 door = b.worldCentre + out * (half - 0.04f);
        const Vec3 kerb = b.worldCentre + out * (half + 0.5f);
        const Coord road{int(std::floor(kerb.x)), int(std::floor(kerb.z))};
        shops_.push_back({b.id, road, door, 1.0f + float(b.def->jobs) * 0.05f});
    }
}

void AgentManager::setHomes(const BuildingRegistry& registry) {
    homes_.clear();
    for (const BuildingInstance& b : registry.buildings())
        if (b.def && b.occupants > 0) homes_.push_back(b.id);
    if (homes_.empty()) return;
    for (size_t i = 0; i < agents_.size(); ++i) {
        Agent& a = agents_[i];
        if (!a.onFoot || std::find(homes_.begin(), homes_.end(), a.homeId) != homes_.end()) continue;
        a.homeId = homes_[size_t(rng_.range(0, int(homes_.size())))];
    }
}

AgentManager::Person AgentManager::person(int index) const {
    Person p;
    if (index < 0 || index >= int(agents_.size())) return p;
    const Agent& a = agents_[size_t(index)];
    if (!a.onFoot || a.path.empty() || a.errand == Agent::Errand::Inside) return p;
    static const char* jobs[] = {"Resident", "Builder", "Farmer", "Child", "Police officer", "Firefighter", "Nurse", "Out shopping", "Student"};
    p.job = jobs[std::clamp((a.templateIndex - firstPedestrianTemplate_) / 3, 0, 8)];
    p.home = a.homeId;
    p.seed = uint32_t(index) * 7919u + 101u;
    p.at = a.position;
    p.valid = true;
    return p;
}

void AgentManager::addCrews(const RoadNetwork& roads) {
    if (!emergencies_) return;
    for (const Responder& r : emergencies_->responders()) {
        const VehicleKind kind = r.kind == Trouble::Crime ? VehicleKind::PoliceCar
                               : r.kind == Trouble::Fire  ? VehicleKind::FireEngine : VehicleKind::Ambulance;
        Agent lamp;
        lamp.position = r.position; lamp.heading = r.heading; lamp.templateIndex = int(kind) * 3;
        appendTransformed(templates_[size_t(int(kind) * 3)],
                          Mat4::translation(r.position) * Mat4::rotationY(r.heading * kDeg2Rad));
        addBeam(roads, lamp);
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
            p.y = roads.surfaceYAt(p.x, p.z) + std::fabs(std::sin(clock_ * 3.0f + float(k))) * 0.008f;
            const float facing = std::atan2(in.x, in.z) * kRad2Deg + (k == 0 ? 14.0f : -12.0f);
            appendTransformed(templates_[size_t(firstPedestrianTemplate_ + int(role) * 3 + k)],
                              Mat4::translation(p) * Mat4::rotationY(facing * kDeg2Rad));
        }
    }
}

bool AgentManager::goShopping(const RoadNetwork& roads, Agent& agent) {
    if (shops_.empty()) return false;
    const Coord from = agent.path.empty()
                     ? randomTile(roads, rng_, true)
                     : agent.path[std::min(agent.pathIndex, agent.path.size() - 1)];
    if (!from.valid()) return false;

    // Nearby and big both draw people in; the pick is weighted, not fixed.
    const Shop* best = nullptr;
    float bestScore = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const Shop& s = shops_[size_t(rng_.range(0, int(shops_.size())))];
        if (!roads.isWalkable(s.road)) continue;
        const float score = s.pull * rng_.range(0.5f, 1.0f) /
                            (4.0f + float(gridmath::manhattan(from, s.road)));
        if (score > bestScore) { bestScore = score; best = &s; }
    }
    if (!best) return false;
    if (from == best->road) agent.path.assign(1, from);
    else if (!pathfinder_.find(roads, from, best->road, true, agent.path)) return false;

    agent.pathIndex = 0;
    if (agent.position.x == 0.0f && agent.position.z == 0.0f)
        agent.position = {float(from.x) + 0.5f, 0.0f, float(from.z) + 0.5f};
    agent.errand = Agent::Errand::Walking;
    agent.shopId = best->id;
    agent.door   = best->door;
    return true;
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
        ++purchases_;
        if (onPurchase) onPurchase(agent.shopId, agent.door);
        agent.bag = 45.0f;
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
            agent.inside = rng_.range(4.0f, 10.0f);
        } else {
            agent.errand = Errand::None;
            agent.shopId = -1;
        }
        return true;
    }
    const Vec3 dir = to / d;
    agent.position.x += dir.x * std::min(d, agent.speed * dt);
    agent.position.z += dir.z * std::min(d, agent.speed * dt);
    agent.position.y = roads.surfaceYAt(agent.position.x, agent.position.z);
    // The shop floor is level even where the ground outside it is not.
    if (d < 0.5f && agent.errand == Errand::ToDoor)
        agent.position.y = std::max(agent.position.y, agent.door.y);
    agent.heading = std::atan2(dir.x, dir.z) * kRad2Deg;
    agent.bobPhase += dt * agent.speed * 11.0f;
    const Mat4 t = Mat4::translation(agent.position) * Mat4::rotationY(agent.heading * kDeg2Rad);
    appendTransformed(templates_[size_t(agent.templateIndex)], t);
    if (agent.bag > 0.0f) appendTransformed(bagTemplate_, t);
    return true;
}

AgentManager::Agent AgentManager::makeVehicle() {
    Agent a;
    a.onFoot = false;
    // Service vehicles and buses are rarer than ordinary traffic.
    const float roll = rng_.nextFloat();
    VehicleKind kind = VehicleKind::Car;
    // Police on patrol; engines and ambulances only come out to calls.
    if      (roll > 0.97f) kind = VehicleKind::PoliceCar;
    else if (roll > 0.90f) kind = VehicleKind::Bus;
    else if (roll > 0.78f) kind = VehicleKind::Truck;
    else if (roll > 0.70f) kind = VehicleKind::Taxi;
    else if (roll > 0.60f) kind = VehicleKind::Van;
    else if (roll > 0.52f) kind = VehicleKind::Pickup;
    else if (roll > 0.48f) kind = VehicleKind::Tractor;

    a.templateIndex = int(kind) * 3 + rng_.range(0, 3);
    a.speed      = rng_.range(2.4f, 4.2f);
    a.laneOffset = kVehicleLane;
    return a;
}

AgentManager::Agent AgentManager::makePedestrian() {
    Agent a;
    a.onFoot = true;
    const CitizenRole role = CitizenRole(rng_.range(0, int(CitizenRole::Count)));
    a.templateIndex = firstPedestrianTemplate_ + int(role) * 3 + rng_.range(0, 3);
    a.speed      = rng_.range(0.5f, 0.85f);
    a.laneOffset = rng_.sign() * kPedestrianLane;
    a.bobPhase   = rng_.range(0.0f, kTwoPi);
    return a;
}

void AgentManager::follow(const WorldGrid& grid, const RoadNetwork& roads, int people) {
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
    vehicleCount_    = std::min({200, roads.tileCount() / 8, people / 3});
    pedestrianCount_ = std::min({420, roads.tileCount() / 3, people});
    int cars = 0, walkers = 0;
    std::vector<Agent> keep;
    keep.reserve(size_t(vehicleCount_ + pedestrianCount_));
    for (Agent& a : agents_) {
        int& n = a.onFoot ? walkers : cars;
        if (n < (a.onFoot ? pedestrianCount_ : vehicleCount_)) { ++n; keep.push_back(std::move(a)); }
    }
    while (cars++ < vehicleCount_) keep.push_back(makeVehicle());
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

    // Who is on which tile, so each driver only checks the cars near it.
    byTile_.clear();
    for (size_t i = 0; i < agents_.size(); ++i) {
        const Agent& a = agents_[i];
        if (a.onFoot || a.path.empty()) continue;
        byTile_[tileKey(int(std::floor(a.position.x)), int(std::floor(a.position.z)))]
            .push_back(int(i));
    }

    inside_ = 0;
    for (Agent& agent : agents_) {
        if (agent.onFoot) {
            agent.bag = std::max(0.0f, agent.bag - dt);
            if (runErrand(roads, agent, dt)) continue;
        }
        // Give up and look for a new route if there is nowhere to go.
        if (agent.path.size() < 2 || agent.pathIndex + 1 >= agent.path.size()) {
            agent.repathTimer -= dt;
            if (agent.repathTimer <= 0.0f) {
                const bool shopping = agent.onFoot && rng_.chance(0.6f) && goShopping(roads, agent);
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

        // Advance along the current segment. On a roundabout the lane swings
        // wide, which carries traffic round the outside of the island instead
        // of straight over the top of it.
        float lane = agent.laneOffset;
        if (roads.isRoundabout(next) || roads.isRoundabout(current)) {
            const float wide = 0.31f;
            lane = lane < 0.0f ? std::min(lane, -wide) : std::max(lane, wide);
        }
        const Vec3 target = b + right * lane;
        Vec3 flat{agent.position.x, 0.0f, agent.position.z};
        const Vec3 toTarget = target - flat;
        const float distance = toTarget.length();

        if (distance < 0.08f) {
            ++agent.pathIndex;
            continue;
        }

        float pace = agent.speed;
        if (!agent.onFoot) {
            const bool held = mustWait(roads, agent, current, next, forward);
            agent.waiting = held ? agent.waiting + dt : 0.0f;
            // Patience runs out eventually, so a ring of queues cannot lock
            // the town up for good.
            if (held && agent.waiting < 12.0f) pace = 0.0f;
        }
        const Vec3 step = toTarget / distance * std::min(distance, pace * dt);
        flat += step;

        // Stand on whatever is under the wheels at this exact point, not at
        // the middle of the tile being driven towards. Sampling the next
        // tile sank traffic into the road on every slope and dropped it
        // through the carriageway at the crest of a hill.
        float groundY = roads.surfaceYAt(flat.x, flat.z);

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

        Mat4 transform = Mat4::translation(agent.position) *
                         Mat4::rotationY(agent.heading * kDeg2Rad);

        if (agent.onFoot) {
            // A small bob is the entire walk cycle at this zoom.
            agent.bobPhase += dt * agent.speed * 11.0f;
            const float bob = std::sin(agent.bobPhase) * 0.012f;
            transform = Mat4::translation(agent.position + Vec3{0.0f, bob, 0.0f}) *
                        Mat4::rotationY(agent.heading * kDeg2Rad);
        }

        appendTransformed(templates_[size_t(agent.templateIndex)], transform);
        if (!agent.onFoot) addBeam(roads, agent);
        if (agent.bag > 0.0f) appendTransformed(bagTemplate_, transform);
    }

    addCrews(roads);
    mesh_.upload(vertices_, indices_, true);
    beams_.upload(beamVertices_, beamIndices_, true);
    refreshTimer_ += dt;
}

void AgentManager::addBeam(const RoadNetwork& roads, const Agent& agent) {
    const float a = agent.heading * kDeg2Rad;
    const Vec3 ahead{std::sin(a), 0.0f, std::cos(a)}, side{ahead.z, 0.0f, -ahead.x};
    const float nose = vehiclemesh::length(VehicleKind(agent.templateIndex / 3)) * 0.5f;
    const uint32_t base = uint32_t(beamVertices_.size());
    // Three rows of three: bright down the middle, nothing at the edges.
    for (int r = 0; r < 3; ++r)
        for (int c = -1; c <= 1; ++c) {
            const float along = nose + (r == 0 ? 0.02f : r == 1 ? 0.45f : 1.5f);
            const float wide = r == 0 ? 0.16f : r == 1 ? 0.3f : 0.5f;
            Vec3 p = agent.position + ahead * along + side * (wide * float(c));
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

bool AgentManager::mustWait(const RoadNetwork& roads, const Agent& agent, Coord current,
                            Coord next, const Vec3& forward) const {
    const float mine = vehiclemesh::length(VehicleKind(agent.templateIndex / 3));

    // Red light: hold at the line, but never stop once past it.
    if (roads.isSignalised(next) && !roads.isSignalised(current)) {
        const Vec3 centre{float(next.x) + 0.5f, 0.0f, float(next.z) + 0.5f};
        const float toCentre = (centre.x - agent.position.x) * forward.x +
                               (centre.z - agent.position.z) * forward.z;
        const float line = 0.58f + mine * 0.5f;
        const float phase = std::fmod(clock_ + float((next.x * 7 + next.z * 13) % 10), 10.0f);
        const bool northSouth = std::fabs(forward.z) > std::fabs(forward.x);
        const bool green = northSouth ? phase < 4.4f : (phase >= 5.0f && phase < 9.4f);
        if (!green && toCentre > line - 0.12f && toCentre < line + 0.14f) return true;
    }

    // The car in front.
    const int tx = int(std::floor(agent.position.x)), tz = int(std::floor(agent.position.z));
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const auto it = byTile_.find(tileKey(tx + dx, tz + dz));
            if (it == byTile_.end()) continue;
            for (int i : it->second) {
                const Agent& other = agents_[size_t(i)];
                if (&other == &agent) continue;
                const float ox = other.position.x - agent.position.x;
                const float oz = other.position.z - agent.position.z;
                const float ahead = ox * forward.x + oz * forward.z;
                const float aside = std::fabs(ox * forward.z - oz * forward.x);
                if (ahead <= 0.01f || aside > 0.2f) continue;
                // Only traffic going our way; crossing traffic is the lights' job.
                const float h = other.heading * kDeg2Rad;
                if (std::sin(h) * forward.x + std::cos(h) * forward.z < 0.3f) continue;
                const float theirs = vehiclemesh::length(VehicleKind(other.templateIndex / 3));
                if (ahead < (mine + theirs) * 0.5f + 0.14f) return true;
            }
        }
    return false;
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

void AgentManager::draw() const { mesh_.draw(); }

} // namespace cityscape
