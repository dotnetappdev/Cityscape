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
#include "render/stamps.h"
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
    void setSlippery(float v) { traffic_.slippery = v; }
    bool takeVehicle(uint32_t id, VehicleKind& kind, int& variant) {
        if (!(id & kParked)) return traffic_.take(id, kind, variant);
        const auto it = bays_.find(id & ~kParked); if (it == bays_.end() || !it->second.full) return false;
        kind = it->second.kind; variant = it->second.variant; it->second.full = false; it->second.seen = true; return true;
    }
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
    void setEmergencies(class Emergencies* e) { emergencies_ = e; }
    class Emergencies* emergencies() const { return emergencies_; }
    void setStrangers(const RoadNetwork& roads, const std::vector<Traffic::Stranger>& all) { traffic_.setStrangers(roads, all); }
    struct Person { int32_t home = -1; uint32_t seed = 0; Vec3 at{}; const char* job = ""; bool valid = false, inside = false; const Mind* mind = nullptr; std::string name, work, family, looks; int age = 0, flat = 0; citizenmesh::Look look; float heading = 0; };
    // Where the camera is, so people near it get the detailed models.
    // In a game being played, only so many new bodies are modelled in one frame.
    void setLive(bool on) { live_ = on; }
    void setViewer(const Vec3& eye) { viewer_ = eye; }
    void setView(const Mat4& viewProjection) { view_ = viewProjection; culls_ = true; }
    int  personCount() const { return int(agents_.size()); }
    Person person(int index) const;
    int  shoppersInside() const { return inside_; }
    int  purchases() const { return purchases_; }
    // Whoever the player is walking about as: people go round them too.
    void setPlayer(const Vec3& at, bool on) { player_ = at; playerOn_ = on; }
    // Somewhere for a person of radius `r` to stand that nobody else is standing.
    Vec3 makeRoom(Vec3 at, float r) const;
    // Pairs of people overlapping by more than a brush of the shoulders, and
    // people who have got nowhere for a while.
    int  overlapping() const { return overlaps_; }
    // People in the carriageway who are not crossing it, and how many are.
    int  strays() const { return strays_; }
    int  crossing() const { int n = 0; for (const Agent& a : agents_) n += a.crossing; return n; }
    void eachLamp(const RoadNetwork& roads, const std::function<void(const Vec3&, float, int)>& emit) const { traffic_.eachLamp(roads, emit); }
    int  jammed() const { int n = 0; for (const Agent& a : agents_) n += a.held > 6.0f; return n; }
    void draw() const;
    // Light thrown on the road ahead of each vehicle. Additive, after dark.
    void drawBeams() const { beams_.draw(); }

    int vehicleCount()   const { return traffic_.count(); }
    int corners() const { return stamps_.corners(); }
    int trafficCorners() const { return trafficCorners_; }
    int pedestrianCount() const { return pedestrianCount_; }
    int strandedCount()  const { return stranded_; }

private:
    struct Agent;
    struct Template {
        std::vector<Vertex>   vertices;
        std::vector<uint32_t> indices;
        std::vector<vehiclemesh::Wheel> wheels;
        Vec3 hand{};        // the right one, on people
        Features face;
    };

    static Template welded(const std::vector<Vertex>& v, const std::vector<uint32_t>& index, std::vector<vehiclemesh::Wheel> wheels);

    // People are modelled the first time each pose is needed.
    // A shape is a role, a sex, a time of life, a cut of clothes and a pose; the
    // colours of the person wearing it are filled in as it is drawn.
    static constexpr int kLooks = 16;       // cuts of clothes and hair in each role
    struct Shape { Template tpl; uint32_t used = 0; };
    const Template& person(int role, int variant, const citizenmesh::Look& look, int pose, int detail);
    mutable int modelled_ = 0; bool live_ = false;
    void drawPerson(int role, int variant, const citizenmesh::Look& look, const citizenmesh::Dye& dye, int pose, const Mat4& at);
    void drawPosed(int role, int variant, const citizenmesh::Look& look, const citizenmesh::Dye& dye, const std::pair<int, float>* poses, int count, const Mat4& at, const Mood* mood = nullptr, int base = 0);
    static int walkOf(const Agent& a);                      // which recorded walk is theirs
    void drawWalker(const Agent& agent, bool walking);
    // Turns them towards a heading as a body turns, not a dial, and settles into a
    // pace. Returns how far they may step.
    float carryOn(Agent& a, float towards, float pace, float dt) const;
    void appendPainted(const Template& tpl, const Mat4& transform, const citizenmesh::Dye& dye);
    std::unordered_map<uint64_t, Shape> people_;
    uint32_t frame_ = 0; Template pram_, baby_;
    Vec3 viewer_{}; Mat4 view_{}; bool culls_ = false;
    bool inView(const Vec3& at, float size) const;
public:
    // Cars standing at the kerb near a place. Their ids are not those of the traffic.
    void parkedNear(const Vec3& at, float within, std::vector<Traffic::Sighting>& out) const;
    static constexpr uint32_t kParked = 0x80000000u;
private:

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
        // The way there along the pavements, corner by corner. A step with a
        // `cross` goes over the road: 0 to 3 is an arm of a junction, 4 is a
        // quiet stretch with nothing coming.
        struct Step { Vec3 at; int tile = 0, cross = -1; Coord junction; };
        std::vector<Step> way; size_t next = 0; bool crossing = false; float waited = 0.0f;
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
        std::string name, title, family, looks; int age = 0, flat = 0, slot = -1;
        citizenmesh::Look look; citizenmesh::Dye dye, babyDye; bool pram = false; float tall = 1.0f, girth = 1.0f, size = 1.0f;     // size: height against a grown man's
        float  shownAt = 0.0f, going = 0.0f, spin = 0.0f, stir = 0.0f, shift = 1.0f; int pose = 0, poseWas = 0; bool face = false; float faceTo = 0.0f;   // how fast, how fast turning, how far into a walk, and changing from one way of standing to another
        float  room = 1.0f, held = 0.0f;   // how freely they can walk, and how long they have been stuck
        int    with = -1;         // a child out with this person
    };

    // Everybody out of doors takes up space: a circle for a person, another for
    // the pram in front of them, a box for a car.
    struct Body { Vec3 at; float r; int agent; float give; };
    struct Box { Vec3 at; float heading, length; };
    std::vector<Body> bodies_; std::vector<Box> boxes_; std::vector<std::pair<int, bool>> outdoors_;
    std::unordered_map<int64_t, std::vector<int>> cells_;
    Vec3 player_{}; bool playerOn_ = false; int overlaps_ = 0, strays_ = 0;
    void standClear(const WorldGrid& grid, const RoadNetwork& roads, float dt);
    void shows(const Agent& agent, bool walking) { outdoors_.push_back({int(&agent - agents_.data()), walking}); }
    Agent makePedestrian();
    void layOut(const RoadNetwork& roads, Agent& agent, const Vec3* door);
    bool mayCross(const RoadNetwork& roads, const Agent& agent, const Agent::Step& step) const;
    std::vector<Traffic::Sighting> cars_;
    bool goSomewhere(const RoadNetwork& roads, Agent& agent, int index);
    void meetOthers();
    bool runErrand(const RoadNetwork& roads, Agent& agent, float dt);
    Spots places_;
    float hour_ = 12.0f, sinceMeeting_ = 0.0f; bool wet_ = false, alarm_ = false, scatter_ = false; int chats_ = 0;
    std::vector<int32_t> homes_;
    class Emergencies* emergencies_ = nullptr;
    float behind_ = 0.0f, hurried_ = 0.0f;       // how far the city's clock has run ahead of the streets
    void sendCrews(float dt);
    void crewsBack();
    void addCrews(const RoadNetwork& roads);
    Template bagTemplate_, lampTemplates_[5];
    Traffic  traffic_;
    int inside_ = 0, purchases_ = 0;
    bool chooseRoute(const RoadNetwork& roads, Agent& agent, Rng& rng);
    Coord randomTile(const RoadNetwork& roads, Rng& rng, bool onFoot) const;
    void  appendTransformed(const Template& tpl, const Mat4& transform);

    // Each made the first time that one of it is seen from that near.
    mutable std::vector<Template> templates_, middle_, lite_, still_; void make(size_t which, int detail) const;
          // close to, along the street, and far away
    // Cars left at the kerb. They come and go, but only where nobody is looking.
    struct Bay { Vec3 at{}; float heading = 0, pitch = 0; VehicleKind kind = VehicleKind::Car; uint8_t variant = 0; bool full = false, seen = false; };
    std::unordered_map<uint32_t, Bay> bays_;
    void parkCars(const WorldGrid& grid, const RoadNetwork& roads, const TrafficPlan& plan);
    const Template& vehicleFor(VehicleKind kind, int variant, float away, bool parked = false) const;

    std::vector<Agent>  agents_;
    std::vector<Coord>  drivable_;
    std::vector<Coord>  walkable_;

    Pathfinder pathfinder_;
    Rng        rng_{1};

    // Rebuilt every frame.
    Stamps                stamps_;
    Mesh                  mesh_;
    std::vector<Vertex>   beamVertices_;
    std::vector<uint32_t> beamIndices_;
    Mesh                  beams_;
    void  addBeam(const RoadNetwork& roads, const Vec3& position, float heading, float length);

    int pedestrianCount_ = 0, trafficCorners_ = 0;
    int stranded_ = 0;
    float refreshTimer_ = 0.0f;
    float clock_ = 0.0f;
};

} // namespace cityscape
