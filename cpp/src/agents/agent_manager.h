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
#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "math/rng.h"
#include "mesh/citizen_mesh.h"
#include "mesh/vehicle_mesh.h"
#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace cityscape {

class AgentManager {
public:
    void initialise(const WorldGrid& grid, const RoadNetwork& roads, int32_t seed);

    // Keeps the traffic in step with the streets and the number of people.
    void follow(const WorldGrid& grid, const RoadNetwork& roads, int people);
    void update(const WorldGrid& grid, const RoadNetwork& roads, float dt);
    // Called as someone leaves a shop with their shopping.
    std::function<void(int32_t buildingId, const Vec3& at)> onPurchase;
    // Where people can go in and buy something. Refreshed as shops come and go.
    void setShops(const BuildingRegistry& registry);
    // Where the people on the street live, so each speaks for a real home.
    void setHomes(const BuildingRegistry& registry);
    // Crews and their vehicles are drawn with the rest of the traffic.
    void setEmergencies(const class Emergencies* e) { emergencies_ = e; }
    struct Person { int32_t home = -1; uint32_t seed = 0; Vec3 at{}; const char* job = ""; bool valid = false; };
    int  personCount() const { return int(agents_.size()); }
    Person person(int index) const;
    int  shoppersInside() const { return inside_; }
    int  purchases() const { return purchases_; }
    void draw() const;
    // Light thrown on the road ahead of each vehicle. Additive, after dark.
    void drawBeams() const { beams_.draw(); }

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
        int32_t homeId      = -1;
        Vec3  position{};
        float heading   = 0.0f;   // degrees, 0 faces +Z
        float speed     = 3.0f;
        float laneOffset = 0.0f;
        float bobPhase  = 0.0f;
        std::vector<Coord> path;
        size_t pathIndex = 0;
        float  repathTimer = 0.0f;
        // A shopping trip: walk to the shop's stretch of pavement, cross to the
        // door, spend a while inside, come out with a bag.
        enum class Errand : uint8_t { None, Walking, ToDoor, Inside, Leaving };
        Errand errand = Errand::None;
        int32_t shopId = -1;
        Vec3   door{};
        float  inside = 0.0f;
        float  bag = 0.0f;       // seconds left carrying the shopping
        float  waiting = 0.0f;    // seconds held in a queue or at a light
    };

    Agent makeVehicle();
    Agent makePedestrian();
    struct Shop { int32_t id; Coord road; Vec3 door; float pull; };
    bool goShopping(const RoadNetwork& roads, Agent& agent);
    bool runErrand(const RoadNetwork& roads, Agent& agent, float dt);
    std::vector<Shop> shops_;
    std::vector<int32_t> homes_;
    const class Emergencies* emergencies_ = nullptr;
    void addCrews(const RoadNetwork& roads);
    Template bagTemplate_;
    int inside_ = 0, purchases_ = 0;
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
    std::vector<Vertex>   beamVertices_;
    std::vector<uint32_t> beamIndices_;
    Mesh                  beams_;
    void  addBeam(const RoadNetwork& roads, const Agent& agent);

    int vehicleCount_ = 0;
    int pedestrianCount_ = 0;
    int stranded_ = 0;
    float refreshTimer_ = 0.0f;
    float clock_ = 0.0f;
    std::unordered_map<int64_t, std::vector<int>> byTile_;
};

} // namespace cityscape
