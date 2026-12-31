// ---------------------------------------------------------------------------
//  You, in the city: on foot, at the wheel, in the air, at work, or playing
//  sport. Everything here is arcade rather than simulator, so it can be picked
//  up without instructions.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/agent_manager.h"
#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "mesh/citizen_mesh.h"
#include "mesh/vehicle_mesh.h"
#include "render/actor_batch.h"
#include "render/camera.h"
#include "render/particles.h"
#include "sim/city_state.h"
#include "sim/emergencies.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace cityscape {

class Player {
public:
    enum class Mode : uint8_t { Off = 0, Walk, Drive, Fly, Inside, Shift, Sport, Watch };
    enum class Craft : uint8_t { Car = 0, Helicopter, Light, Airliner, Jet };
    enum class Game : uint8_t { Penalties = 0, IceShots, Hoops, FieldGoals, Batting, Golf, Rally, Range, MiniGolf, Count };
    enum class Cue : uint8_t { None = 0, Step, Kick, Goal, Miss, Crash, Splash, Cash, Horn, Door, Whistle, Bell, Roll, Pins };

    struct Controls {
        float ahead = 0, side = 0;           // -1 to 1
        float turn = 0, look = 0;            // degrees this frame, right and up
        bool  run = false, up = false, down = false;
        bool  use = false, jump = false, view = false, car = false, back = false;
        bool  siren = false;
        bool  flag = false, build = false, pilot = false;   // on other worlds
        bool  held = false, let = false, warp = false;     // the action button, for sport and timing
        int   pick = -1;                     // an answer to a list of choices
    };
    struct World {
        WorldGrid& grid; RoadNetwork& roads; BuildingRegistry& buildings; CityState& city; AgentManager& agents;
    };
    // What the screen should say.
    struct View {
        std::string title, detail, prompt, note, goal, place;
        std::vector<std::string> choices;
        float power = -1, from = 0, to = 0;  // a meter, and the part of it to aim for
        int   score = -1, tries = 0, goes = 0;
        bool  vehicle = false, flying = false;
        float speed = 0, height = 0, throttle = 0;
        bool  target = false; float bearing = 0, far = 0;
        float fade = 0;
        // Other worlds have their own gauges.
        bool  bars = false; std::string barName[2], unit = "mph", hint; float bar[2] = {1, 1};
    };

    bool on() const { return mode_ != Mode::Off; }
    Mode mode() const { return mode_; }
    int  playingAt() const { return mode_ == Mode::Sport ? place_ : -1; }
    bool aiming() const { return mode_ == Mode::Sport && game_ != Game::Batting && game_ != Game::Rally; }   // hold, then let go
    bool choosing() const { return mode_ == Mode::Inside; }
    void enter(World w, const Vec3& near, uint32_t as = 0);
    void leave() { mode_ = Mode::Off; }
    void update(World w, const Controls& c, float dt);
    void look(Camera& camera, const World& w);
    void draw() const { batch_.draw(); }
    void effects(Particles& p, float night) const;
    const View& view() const { return view_; }
    const Vec3& at() const { return at_; }
    float heading() const { return heading_; }

    // Sounds that go off once, and what is running.
    std::vector<Cue> takeCues() { std::vector<Cue> c; c.swap(cues_); return c; }
    // Tells the rest of the city what you are driving, and whether you are on call.
    void report(World w);
    // The siren you can hear: police, fire or ambulance, or -1.
    int  siren() const { return mode_ == Mode::Drive && ride_.siren ? int(serviceOf(ride_.kind)) : -1; }
    struct Beacon { Vec3 at; float heading; Trouble kind; bool hose; Vec3 to; };
    std::vector<Beacon> beacons(const World& w) const;
    static Trouble serviceOf(VehicleKind k) { return k == VehicleKind::PoliceCar ? Trouble::Crime : k == VehicleKind::FireEngine ? Trouble::Fire : k == VehicleKind::Ambulance ? Trouble::Medical : Trouble::Count; }
    float engine() const { return mode_ == Mode::Drive || mode_ == Mode::Fly ? rev_ : 0.0f; }
    Craft craft() const { return ride_.craft; }

    // For films and tests.
    bool goTo(World w, const std::string& id);        // stand outside the nearest of these
    bool fly(World w, Craft c);
    void drive(World w, VehicleKind kind, int variant);
    bool play(World w, Game g);
    bool work(World w);
    // The shop somebody has just gone into, to be walked round; -1 for none.
    int32_t takeDoor() { const int32_t d = door_; door_ = -1; return d; }
    // Out on the pavement again, or behind the counter.
    void comeOut(World w, int to);           // 0 the street, 1 a shift, 2 an ambulance, 3 a helicopter

private:
    struct Shell { int w = 0, d = 0; std::vector<uint8_t> wall, tall; std::vector<float> low, high; };
    struct Ride  { Craft craft = Craft::Car; VehicleKind kind = VehicleKind::Car; int variant = 0; Vec3 at{}; float yaw = 0, steer = 0, rolled = 0, nose = 0, pitch = 0, roll = 0, speed = 0, throttle = 0, vy = 0, spin = 0, air = 99; bool airborne = false, siren = false; float still = 0; int32_t home = -1; };
    struct Choice { std::string text; int what; int cost; };
    enum { kDoctor = 1, kWork, kEat, kClothes, kRest, kClass, kLight, kAirliner, kJet, kHeli, kWatch, kOut, kTake, kOwnCar, kPetrol, kElectric, kBack, kGame = 40, kOpen = 60, kPayIn, kDriveIn, kCash = 100, kBuyCar = 1000000 };
    void cashMachine(World& w);

    const Shell& shell(const BuildingInstance& b);
    static Vec3 toLocal(const BuildingInstance& b, const Vec3& p);
    static Vec3 toWorld(const BuildingInstance& b, const Vec3& p);
    float ground(const World& w, const Vec3& p, float feet);
    bool  blocked(const World& w, const Vec3& p, float feet, float radius);
    static bool wet(const World& w, const Vec3& p, float& level);
    const BuildingInstance* beside(const World& w) const;
    const BuildingInstance* venue(const World& w) const;

    void walk(World& w, const Controls& c, float dt);
    void motor(World& w, const Controls& c, float dt);
    void pilot(World& w, const Controls& c, float dt);
    void inside(World& w, const Controls& c);
    void shift(World& w, const Controls& c, float dt);
    void sport(World& w, const Controls& c, float dt);
    void onCall(World& w, float dt);
    void openDoor(World& w, const BuildingInstance& b, int floor = 0);       // `floor` at a dealer's: 1 petrol, 2 electric
    void choose(World& w, int what);
    void nextStop(World& w);
    void finishShift(World& w, float quality);
    void setBall(World& w);
    bool golfing() const { return game_ == Game::Golf || game_ == Game::Range || game_ == Game::MiniGolf; }
    bool putting() const;
    void swingClub(World& w, float dt);
    void miniGolf(World& w, const Controls& c, float dt);
    void struck(World& w);
    void result(World& w, bool good, const std::string& says);
    void wakeInHospital(World& w, const std::string& why);
    void say(const std::string& s, float forSeconds = 3.5f) { note_ = s; noteFor_ = forSeconds; }
    void pay(World& w, int amount);
    int  body(int pose, bool keeper = false);
    int  machine(const Ride& r);
    void place(const World& w, float dt);
    void describe(const World& w);

    Mode  mode_ = Mode::Off;
    Vec3  at_{}, eye_{}; float heading_ = 0, pitch_ = -8, vy_ = 0, stride_ = 0, pace_ = 0, face_ = 0;
    bool  first_ = false, swimming_ = false, standing_ = true;
    float clock_ = 0, rev_ = 0, fade_ = 0, sinceTurn_ = 9;
    Ride  ride_; std::vector<Ride> parked_;
    struct Burst { Vec3 at; float age; }; std::vector<Burst> bursts_;

    int32_t place_ = -1, door_ = -1; std::vector<Choice> choices_; std::string title_, detail_;
    // A shift: either addresses to visit, or a row of moments to hit.
    // Calls for help: the one you are going to, and whether three of them make up a shift.
    int call_ = 0; bool shiftCalls_ = false; float radio_ = 0, begun_ = 1; std::string callAt_;
    int role_ = 0; bool round_ = false; int stop_ = 0, stops_ = 0; Vec3 target_{}; std::string targetName_, jobName_; float needle_ = 0, zone_ = 0.5f, wait_ = 0, earned_ = 0; int hits_ = 0; int32_t workplace_ = -1;
    // Sport, in the venue's own space.
    Game  game_ = Game::Penalties; int goes_ = 0, score_ = 0, hole_ = 0, strokes_ = 0; Vec3 ball_{}, vel_{}, spot_{}, goal_{}; float aim_ = 0, power_ = 0, sway_ = 0, keeper_ = 0, keeperTo_ = 0, flight_ = -1, after_ = 0, lean_ = 0, pitchFor_ = 1; bool charging_ = false, scored_ = false; Vec3 rally_{};
    float club_ = 0; int swinging_ = 0; int parSoFar_ = 0; float reach_[2] = {};      // how far through the swing: 1 on the way down, 2 after the ball has gone
    // Watching a match.
    Vec3 seat_{}; float seatYaw_ = 0;

    std::string note_; float noteFor_ = 0;
    std::vector<Cue> cues_;
    View view_;
    std::unordered_map<int32_t, Shell> shells_; std::unordered_map<int32_t, uint64_t> shellOf_;
    ActorBatch batch_;
    std::unordered_map<int64_t, int> models_;
    std::unordered_map<int, std::vector<vehiclemesh::Wheel>> wheels_;
    uint32_t seed_ = 1; int wear_ = 0, sex_ = 0, beard_ = 0;
    Rng rng_{90210};
    std::vector<Traffic::Sighting> cars_;
};

} // namespace cityscape
