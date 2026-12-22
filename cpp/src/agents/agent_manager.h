// ---------------------------------------------------------------------------
//  Everything that moves through the city.
//
//  Agents share a small library of prebuilt meshes. Each frame their vertices
//  are transformed into one combined buffer rather than rebuilt from the mesh
//  factories, so a few hundred agents cost a copy rather than a few hundred
//  procedural mesh builds.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/mind.h"
#include "agents/pathfinder.h"
#include "agents/traffic.h"
#include "sim/families.h"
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
    void follow(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan);
    const Traffic& traffic() const { return traffic_; }
    bool takeVehicle(uint32_t id, VehicleKind& kind, int& variant) { return traffic_.take(id, kind, variant); }
    void update(const WorldGrid& grid, const RoadNetwork& roads, float dt);
    // Called as someone leaves a shop with their shopping.
    std::function<void(int32_t buildingId, const Vec3& at)> onPurchase;
    // Where people can go in and buy something. Refreshed as shops come and go.
    void setPlaces(const BuildingRegistry& registry, const Matches& matches, const MusicScene& music, float hour);
    // The hour and the weather, which people take into account.
    void setDay(float hour, bool wet, bool alarm = false) { hour_ = hour; wet_ = wet; if (alarm && !alarm_) scatter_ = true; alarm_ = alarm; }
    // How many are doing each thing just now, in the order of Want.
    std::vector<int> census() const;
    int chats() const { return chats_; }
    // Where the people on the street live, so each speaks for a real home.
    void setHomes(const BuildingRegistry& registry, const Families& families, double day);
    // Crews and their vehicles are drawn with the rest of the traffic.
    void setEmergencies(const class Emergencies* e) { emergencies_ = e; }
    struct Person { int32_t home = -1; uint32_t seed = 0; Vec3 at{}; const char* job = ""; bool valid = false, inside = false; const Mind* mind = nullptr; std::string name, work, family; int age = 0; };
    // Where the camera is, so people near it get the detailed models.
    void setViewer(const Vec3& eye) { viewer_ = eye; }
    int  personCount() const { return int(agents_.size()); }
    Person person(int index) const;
    int  shoppersInside() const { return inside_; }
    int  purchases() const { return purchases_; }
    void draw() const;
    // Light thrown on the road ahead of each vehicle. Additive, after dark.
    void drawBeams() const { beams_.draw(); }

    int vehicleCount()   const { return traffic_.count(); }
    int pedestrianCount() const { return pedestrianCount_; }
    int strandedCount()  const { return stranded_; }

private:
    struct Agent;
    struct Template {
        std::vector<Vertex>   vertices;
        std::vector<uint32_t> indices;
    };

    // People are modelled the first time each pose is needed.
    static constexpr int kLooks = 8;        // different people in each role
    const Template& person(int look, int pose, int detail);
    void drawPerson(int look, int pose, const Mat4& at);
    void drawWalker(const Agent& agent, bool walking);
    std::vector<Template> people_;
    Vec3 viewer_{};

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
        float  bagHours = 1.0f;  // how long this visit is
        float  bag = 0.0f;       // seconds left carrying the shopping
        Mind   mind;
        std::string name, title, family; int age = 0, flat = 0;
        int    with = -1;         // a child out with this person
    };

    Agent makePedestrian();
    bool goSomewhere(const RoadNetwork& roads, Agent& agent, int index);
    void meetOthers();
    bool runErrand(const RoadNetwork& roads, Agent& agent, float dt);
    Spots places_;
    float hour_ = 12.0f, sinceMeeting_ = 0.0f; bool wet_ = false, alarm_ = false, scatter_ = false; int chats_ = 0;
    std::vector<int32_t> homes_;
    const class Emergencies* emergencies_ = nullptr;
    void addCrews(const RoadNetwork& roads);
    Template bagTemplate_, lampTemplates_[3];
    Traffic  traffic_;
    int inside_ = 0, purchases_ = 0;
    bool chooseRoute(const RoadNetwork& roads, Agent& agent, Rng& rng);
    Coord randomTile(const RoadNetwork& roads, Rng& rng, bool onFoot) const;
    void  appendTransformed(const Template& tpl, const Mat4& transform);

    std::vector<Template> templates_;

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
    void  addBeam(const RoadNetwork& roads, const Vec3& position, float heading, float length);

    int pedestrianCount_ = 0;
    int stranded_ = 0;
    float refreshTimer_ = 0.0f;
    float clock_ = 0.0f;
};

} // namespace cityscape
