#include "agents/agent_manager.h"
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

void AgentManager::setPopulation(int vehicles, int pedestrians) {
    vehicleCount_    = std::max(0, vehicles);
    pedestrianCount_ = std::max(0, pedestrians);

    agents_.clear();
    agents_.reserve(size_t(vehicleCount_ + pedestrianCount_));

    for (int i = 0; i < vehicleCount_; ++i) {
        Agent a;
        a.onFoot = false;
        // Service vehicles and buses are rarer than ordinary traffic.
        const float roll = rng_.nextFloat();
        VehicleKind kind = VehicleKind::Car;
        if      (roll > 0.96f) kind = VehicleKind::FireEngine;
        else if (roll > 0.93f) kind = VehicleKind::Ambulance;
        else if (roll > 0.89f) kind = VehicleKind::PoliceCar;
        else if (roll > 0.85f) kind = VehicleKind::Bus;
        else if (roll > 0.78f) kind = VehicleKind::Truck;
        else if (roll > 0.70f) kind = VehicleKind::Taxi;
        else if (roll > 0.60f) kind = VehicleKind::Van;
        else if (roll > 0.52f) kind = VehicleKind::Pickup;
        else if (roll > 0.48f) kind = VehicleKind::Tractor;

        a.templateIndex = int(kind) * 3 + rng_.range(0, 3);
        a.speed      = rng_.range(2.4f, 4.2f);
        a.laneOffset = kVehicleLane;
        agents_.push_back(std::move(a));
    }

    for (int i = 0; i < pedestrianCount_; ++i) {
        Agent a;
        a.onFoot = true;
        const CitizenRole role = CitizenRole(rng_.range(0, int(CitizenRole::Count)));
        a.templateIndex = firstPedestrianTemplate_ + int(role) * 3 + rng_.range(0, 3);
        a.speed      = rng_.range(0.5f, 0.85f);
        a.laneOffset = rng_.sign() * kPedestrianLane;
        a.bobPhase   = rng_.range(0.0f, kTwoPi);
        agents_.push_back(std::move(a));
    }
}

void AgentManager::update(const WorldGrid& grid, const RoadNetwork& roads, float dt) {
    stranded_ = 0;
    vertices_.clear();
    indices_.clear();

    for (Agent& agent : agents_) {
        // Give up and look for a new route if there is nowhere to go.
        if (agent.path.size() < 2 || agent.pathIndex + 1 >= agent.path.size()) {
            agent.repathTimer -= dt;
            if (agent.repathTimer <= 0.0f) {
                if (!chooseRoute(roads, agent, rng_)) {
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

        const Vec3 step = toTarget / distance * std::min(distance, agent.speed * dt);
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
    }

    mesh_.upload(vertices_, indices_, true);
    refreshTimer_ += dt;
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
        vertices_.push_back(out);
    }

    indices_.reserve(indices_.size() + tpl.indices.size());
    for (uint32_t i : tpl.indices) indices_.push_back(base + i);
}

void AgentManager::draw() const { mesh_.draw(); }

} // namespace cityscape
