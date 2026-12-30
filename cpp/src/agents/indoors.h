// ---------------------------------------------------------------------------
//  Inside a shop, on foot. A real room: shelves you walk round, goods you pick
//  up, a till to pay at, and customers who are people from the city.
//
//  Everything in here is laid out in metres, with the door in the wall at z = 0
//  and the shop beyond it, and stood down to the city's scale as it is drawn.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/bowling.h"
#include "agents/player.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace cityscape {

class Indoors {
public:
    enum class Kind : uint8_t { Grocer = 0, Clothes, Books, Cafe, Hospital, School, Bank, Airport, Station, Church, Factory, Cinema, Gym, Arcade, Bowling, Home, Flats, Office, Count };
    static constexpr int kShops = 4;
    enum class Exit : uint8_t { None = 0, Door, Work, Ambulance, Helicopter, Light, Airliner };

    bool on() const { return on_; }
    // What there is inside a building, or Count for nothing to walk round.
    static Kind insideOf(const BuildingDef& d);
    static bool fits(const BuildingDef& d) { return insideOf(d) != Kind::Count; }
    float hour = 12;
    bool takeSleep() { const bool s = slept_; slept_ = false; return s; }
    // For tests and pictures: straight to a storey, or something to do.
    void visitStorey(int n, bool mine, Life& me) { if (kind_ == Kind::Home) { floor_ = std::clamp(n, 0, 1); blocks_ = storey_[floor_].blocks; open_ = storey_[floor_].open; } else if (kind_ > Kind::Home) { if (n != floor_) layStorey(n); if (mine) { me.flat = homeFlat_ = floor_ * 10 + 2; me.home = building_; own_ = true; layFlat(true); } } }
    int  storey() const { return floor_; }
    Vec3 size() const { return {W_, H_, D_}; }
    void trial(Life& me);
    void doing(int what, Life& me) { begun_ = -1; act(what, me); }
    Kind kind() const { return kind_; }
    void begin(const BuildingInstance& b, const Life& me, const AgentManager& agents, float hour, bool wet, int force = -1);
    void end() { on_ = false; }

    void update(const Player::Controls& c, Life& me, float dt);
    void look(Camera& camera) const;
    // The room and everybody in it; the ceiling is left out when shadows are cast from the lamps.
    void drawRoom(bool ceiling) const { if (kind_ == Kind::Home && !flat_) { if (ceiling || floor_ == 0) room_.draw(); if (ceiling || floor_ == 1) upper_.draw(); } else room_.draw(); if (ceiling) ceiling_.draw(); batch_.draw(); }
    // How bright the lamps are, and what is on at the cinema, which has a light of its own.
    float lamps() const { return dim_; }
    bool  filming() const { return kind_ == Kind::Cinema; }
    void  drawScreen() const { film_.draw(); }
    static Color filmGlow(int film); Color screenLight() const { return kind_ == Kind::Cinema ? filmGlow(showing_) : Color{0, 0, 0, 1}; }
    static constexpr int kFilms = 4; static const char* filmName(int i); static float filmLong();
    void  wind(int film, float to) { showing_ = film; reel_ = to; }
    // What can be seen through the window.
    void drawStreet() const { if (aboard_) return; if (kind_ != Kind::Flats || floor_ == 0 || flat_) street_.draw(); if (floor_ == 0 || kind_ == Kind::Home) traffic_.draw(); }
    const Player::View& view() const { return view_; }
    std::vector<Player::Cue> takeCues() { std::vector<Player::Cue> c; c.swap(cues_); return c; }
    Exit wants() const { return exit_; }
    bool choosing() const { return on_ && menu_; }          // a list of things to pick from is up
    int  buildingId() const { return building_; }

    // For tests: how many people are standing in something solid or in each other.
    int  tangled() const;
    int  customers() const { return int(people_.size()) - 1; }
    int  bought() const { return sold_; }
    int  served() const { return served_; }
    int  gaveUp() const { return gaveUp_; }
    // Places to stand that cannot be reached from the door.
    int  cutOff() const { int n = 0; for (const Spot& s : spots_) n += solid(s.at.x, s.at.z, 0.2f); return n; }
    void stand(float x, float z, float yaw) { at_ = {x, 0, z}; yaw_ = face_ = yaw; fade_ = 0; }

private:
    struct Block { float x, z, hw, hd, tall; };
    struct Spot  { Vec3 at; float face; int good; };        // somewhere to stand, and what is in reach
    struct Seat  { Vec3 at; float face; Vec3 step; int who = -1; };
    enum class Doing : uint8_t { Browse, Look, Queue, Pay, ToSeat, Sit, Leave, Away, Keep, Doctor, Called, Seen, Rounds, Tend, Bed, Desk };
    struct Someone {
        uint32_t seed = 1; CitizenRole role = CitizenRole::Resident; citizenmesh::Look look; std::string name, thought;
        Vec3 at{}; float face = 0, stride = 0, pace = 0; Doing doing = Doing::Browse; float left = 0; int spot = -1, seat = -1, visits = 0, pose = 0, place = -1, said = 0;
        Vec3 to{}, aim{}; std::vector<uint16_t> far; float stuck = 0, idle = 0; bool bag = false, coat = false; int ticket = 0, age = 30, storey = 0, desk = -1; bool uniform = false;
        mutable float stir = 0, chat = 0;                       // how far into a walk they are, and into talking
    };

    float shownAt_ = 0, myStir_ = 0;
    void  lay(uint32_t seed, bool large);
    void  shelf(MeshBuilder& mb, const Vec3& at, float yaw, float length, float height, const std::vector<int>& goods, bool wood, bool cold, Rng& rng);
    void  rail(MeshBuilder& mb, const Vec3& at, float yaw, float length, const std::vector<int>& goods, Rng& rng);
    void  block(float x, float z, float w, float d, float tall) { blocks_.push_back({x, z, w * 0.5f, d * 0.5f, tall}); }
    bool  solid(float x, float z, float r) const;
    void  chart();                                          // where there is room to walk
    std::vector<Someone> residents(const AgentManager& agents, uint32_t seed, int many, float hour, bool wet) const;
    // The hospital.
    void  wards(uint32_t seed, bool big);
    void  admit(const BuildingInstance& b, const Life& me, const AgentManager& agents, float hour, bool wet);
    bool  care(Someone& s, int index, float dt);            // true if it has seen to them
    void  visit(const Player::Controls& c, Life& me, float dt);
    std::string standing(const Life& me) const;
    // Homes, flats and offices: more than one storey, and things to do in them.
    enum What { Leave = 1, Toilet, Basin, Shower, BedDo, Wardrobe, Telly, Fridge, Cooker, Phone, Lift, StairsUp, StairsDown, FlatDoor, Reception, Desk, Coffee, Claim,
                Wee, Poo, Hands, Teeth, Shave, Night, Nap, Cuddle, Wear0, Wear1, Wear2, Wear3, Wear4, Wear5, Football, News, Film, Cartoon, Play, Off, Cook, Snack, Ask0, Ask1, Ask2, Chat, Flirt, Hug, Kiss, Dance, Together, Bye, Work_, Car_, Heli_, Class_, Teller = 60, OpenAcc, PayIn, TakeOut50, TakeOutAll, Borrow, Repay, Atm, CheckIn, Board, TrainDoor, Candle, Wed, FilmTicket, Popcorn, GymPass, Run, Weights, FlyLight, FlyAir, Kiosk, Bags, Cab0, Cab1, Cab2, Claw, Change, Enrol = 90, Lunch, Dinner, More, Answer0 = 100, Place0 = 110, Shoes = 150, Bowl, Throw_, Film0 = 160, Go0 = 200 };
    struct Thing { Vec3 at; int what; float reach; Vec3 stand; float face; int storey; };
    struct Storey { std::vector<Block> blocks; std::vector<uint8_t> open; };
    void  house(uint32_t seed);
    void  layFlat(bool from);                                // your own flat, from the landing
    void  layStorey(int n);                                  // a storey of flats or offices
    // The school: a timetable with a bell, and a lesson that can be joined.
    void  classrooms(uint32_t seed, bool high);
    void  enrol(const AgentManager& agents, bool high, bool evening);
    void  bell(float dt);
    void  attend(Someone& s, float dt);
    void  lesson(Life& me, float dt);
    void  answer(int which, Life& me);
    void  drawBoard();
    int   answerOf(int question) const;
    // Everywhere else there is a desk to queue at: bank, airport, station, church, factory, cinema and gym.
    struct Line { Vec3 at; float face; int next; float took; };                    // where the first in the queue stands, and where they go after: another line, -1 a seat, -2 a wander, -3 out
    void  venue(uint32_t seed);
    void  peopled();
    void  mingle(Someone& s, int index, float dt);
    void  drawVenue();
    void  tour(const Player::Controls& c, Life& me, float dt);
    bool  deal(int what, Life& me);                         // the choices made there; false if it was none of them
    void  cabin(bool train);                                // aboard, on the way
    void  arrive(const BuildingInstance& b, const Life& me, const AgentManager& agents, float hour, bool wet);
    void  dwell(const Player::Controls& c, Life& me, float dt);
    void  act(int what, Life& me);
    void  done(int what, Life& me);
    bool  romance(const Life& me) const;                    // a man and a woman, both grown up, and neither with anybody else
    void  potter(Someone& s, float dt);
    void  tellyGame(const Player::Controls& c, Life& me, float dt);
    void  arcadeGame(const Player::Controls& c, Life& me, float dt);        // the three machines you can play
    void  drawGame();
    // The bowling alley. Each lane goes round: waiting, the run up, the ball rolling, the pins settling, the sweep.
    struct Alley { float x = 0, t = 0, skill = 0.5f; bowling::Rack rack; bowling::Ball ball; int phase = 0, before = 10, felled = 0, last = 0; std::vector<uint8_t> rolls; bool strike = false, spare = false, fresh = false, reset = false, told = true; };
    void  layLanes(MeshBuilder& mb, MeshBuilder& top, Rng& rng);
    void  runLanes(float dt);
    void  throwBall(Alley& a, float from, float across, float speed);
    void  startBowling(Life& me);
    void  bowl(const Player::Controls& c, Life& me, float dt);
    void  drawLanes();
    // The cinema: a set built behind the screen, and what happens on it.
    void  drawFilm(const Life& me);
    int   prop(uint64_t key, const std::function<void(MeshBuilder&)>& build);
    void  playOn(int machine, Life& me);
    void  placeThings();
    int   thing(uint64_t key, const std::function<void(MeshBuilder&)>& build);
    float under(const Vec3& p) const;                        // how high the floor is
    void  street(uint32_t seed);
    void  send(Someone& s, const Vec3& to);
    bool  goes(Someone& s, float dt);                       // true once there
    void  live(Someone& s, int index, float dt);
    int   freeSpot(int not_) ;
    int   body(const Someone& s, int pose);
    int   mine(const Life& me, int pose);
    void  place(const Life& me);
    void  say(const std::string& s, float t = 4.0f) { note_ = s; noteFor_ = t; }
    std::string list() const;

    bool on_ = false; Kind kind_ = Kind::Grocer; Exit exit_ = Exit::None; int building_ = -1; std::string title_;
    float W_ = 9.6f, D_ = 13.0f, H_ = 3.3f, doorX_ = -2.6f; Vec3 till_{}, keeper_{}; float keeperFace_ = 180;
    std::vector<Block> blocks_; std::vector<Spot> spots_; std::vector<Seat> seats_;
    std::vector<uint8_t> open_; int cols_ = 0, rows_ = 0;   // a grid of where there is room to walk
    std::vector<Someone> people_, waiting_;                 // the first is the shopkeeper
    std::vector<int> basket_; int sold_ = 0, served_ = 0, gaveUp_ = 0;

    Vec3 at_{}; float yaw_ = 0, pitch_ = -6, face_ = 0, stride_ = 0, pace_ = 0, clock_ = 0, fade_ = 0; bool first_ = false; int mySeat_ = -1;
    // Waiting your turn. `doctorWith_` is who is in there: nobody, a person, or you.
    static constexpr int kYou = 999; int tickets_ = 0, myTicket_ = 0, doctorWith_ = -1, chair_ = -1; float seeing_ = 0; bool menu_ = false, treated_ = false; std::string doctor_; std::vector<Vec3> bedside_; std::vector<float> bedsideFace_;
    std::string note_; float noteFor_ = 0;
    int floor_ = 0, floors_ = 1, beginFloor_ = 0, begun_ = 0, channel_ = 0, friend_ = -1, coming_ = -1; bool flat_ = false, slept_ = false, own_ = false, evening_ = false; uint32_t seed_ = 1; const BuildingDef* def_ = nullptr;
    std::vector<Thing> things_; Storey storey_[2]; Mesh upper_; std::vector<std::pair<std::string, int>> ask_; std::string asking_;
    Vec3 telly_{}; float tellyFace_ = 0, begunFor_ = 0, streetDrop_ = 0, black_ = 0, comesIn_ = 0, chatty_ = 0; Vec3 actAt_{}, actBack_{}; float actFace_ = 0; int actPose_ = 0, sofa_ = -1; std::vector<Vec3> beds_; Vec3 curtain_{}; Color cover_;
    float liftOpen_ = 1, liftFor_ = -1, liftWhole_ = 1; float startZ_ = 1.0f; int liftTo_ = 0, liftPage_ = 0; bool liftHalf_ = false; int homeFlat_ = -1;
    struct { bool on = false; float ballX = 0, ballY = 0.2f, vx = 0.5f, vy = 0.7f, bat = 0; int score = 0, lives = 3, level = 1; std::array<uint8_t, 40> brick{}; int kind = 0; float ex = 0, ey = 0, dir = 1, shotX = 0, shotY = -9, foeX = 0, foeY = -9, t = 0; std::array<Vec2, 6> cars{}; } game_;
    std::array<Vec3, 3> screens_{}; std::array<int, 3> best_{};
    std::array<Alley, 6> alleys_{}; bool bowling_ = false, charging_ = false; float stance_ = 0, aimAt_ = 0, charge_ = 0, rising_ = 0, strafe_ = 0; int bowlBest_ = 0; Vec3 bowlEye_{}, bowlTo_{};
    ActorBatch film_; std::unordered_map<uint64_t, int> props_; int showing_ = 0; float reel_ = 0, dim_ = 1; bool seenIt_ = false;
    std::vector<Someone> friends_;
    std::vector<Line> lines__; Spot in_{}; std::string where_; int ticket_ = -1, trip_ = -1, pass_ = 0; float away_ = 0, wholeTrip_ = 1, trainAt_ = 0; bool checked_ = false, aboard_ = false, refill_ = false; Vec3 gate_{}, scan_{}; std::vector<Spot> kit_;
    int desks_ = 0, asked_ = -1, right_ = 0, step_ = 0, first__ = 0; bool class_ = true, joined_ = false, high_ = false, taught_ = false; float period_ = 60, wait_ = 0; Vec3 hatch_{}, cook_{}, board_{}; std::vector<Spot> teach_;
    Mesh room_, ceiling_, street_; ActorBatch batch_, traffic_; std::vector<int> cars_; std::unordered_map<uint64_t, int> bodies_;
    std::vector<Player::Cue> cues_; Player::View view_; Rng rng_{7};
};

} // namespace cityscape
