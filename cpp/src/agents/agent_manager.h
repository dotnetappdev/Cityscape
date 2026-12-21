// ---------------------------------------------------------------------------
//  Everything that moves through the city.
//
//  Agents share a small library of prebuilt meshes. Each frame their vertices
//  are transformed into one combined buffer rather than rebuilt from the mesh
//  factories, so a few hundred agents cost a copy rather than a few hundred
//  procedural mesh builds.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/pathfinder.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "mesh/citizen_mesh.h"
#include "mesh/vehicle_mesh.h"
#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace cityscape {

class AgentManager {
public:
    void initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed);

    void setPopulation(int vehicles, int pedestrians);
    void update(const WorldGrid& grid, const RoadNetwork& roads, float dt);
    void draw() const;

    int vehicleCount()   const { return vehicleCount_; }
    int pedestrianCount() const { return pedestrianCount_; }
    int strandedCount()  const { return stranded_; }

private:
    struct Template {
        std::vector<Vertex>   vertices;
        std::vector<uint32_t> indices;
    };

    struct Agent {
        int   templateIndex = 0;
        bool  onFoot        = false;
        Vec3  position{};
        float heading   = 0.0f;   // degrees, 0 faces +Z
        float speed     = 3.0f;
        float laneOffset = 0.0f;
        float bobPhase  = 0.0f;
        std::vector<Coord> path;
        size_t pathIndex = 0;
        float  repathTimer = 0.0f;
        float  waiting = 0.0f;    // seconds held in a queue or at a light
    };

    bool chooseRoute(const RoadNetwork& roads, Agent& agent, Rng& rng);
    Coord randomTile(const RoadNetwork& roads, Rng& rng, bool onFoot) const;
    // True when a light or the vehicle in front says stop.
    bool  mustWait(const RoadNetwork& roads, const Agent& agent, Coord current, Coord next,
                   const Vec3& forward) const;
    static int64_t tileKey(int x, int z) { return (int64_t(x) << 32) ^ uint32_t(z); }
    void  appendTransformed(const Template& tpl, const Mat4& transform);

    std::vector<Template> templates_;
    int firstPedestrianTemplate_ = 0;

    std::vector<Agent>  agents_;
    std::vector<Coord>  drivable_;
    std::vector<Coord>  walkable_;

    Pathfinder pathfinder_;
    Rng        rng_{1};

    // Rebuilt every frame.
    std::vector<Vertex>   vertices_;
    std::vector<uint32_t> indices_;
    Mesh                  mesh_;

    int vehicleCount_ = 0;
    int pedestrianCount_ = 0;
    int stranded_ = 0;
    float refreshTimer_ = 0.0f;
    float clock_ = 0.0f;
    std::unordered_map<int64_t, std::vector<int>> byTile_;
};

} // namespace cityscape
