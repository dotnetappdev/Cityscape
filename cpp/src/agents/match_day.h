// ---------------------------------------------------------------------------
//  The players, the ball, and everybody watching.
// ---------------------------------------------------------------------------
#pragma once

#include "math/rng.h"
#include "mesh/citizen_mesh.h"
#include "mesh/venues.h"
#include "render/actor_batch.h"
#include "sim/matches.h"

#include <unordered_map>
#include <vector>

namespace cityscape {

class MatchDay {
public:
    void update(const BuildingRegistry& buildings, const Matches& matches, float hour, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    struct Noise { float level = 0; Vec3 at{}; bool cheer = false, whistle = false; };
    const Noise& noise() const { return noise_; }
    int  watching() const { return watching_; }
    // The ball at one ground, in the world, for a camera to follow.
    bool ball(int32_t venue, Vec3& at) const;

private:
    struct Player { Vec3 at{}, want{}; float heading = 0, phase = 0, top = 1; int team = 0, slot = 0; float speed = 0; };
    struct Live {
        int32_t venue = -1; Sport sport = Sport::Football; uint32_t seed = 0;
        float L = 4, W = 2; Vec3 home{}; float R = 4;                       // pitch, or the diamond
        std::vector<Player> players;
        Vec3 ball{}, from{}, to{}; float flight = -1, lasts = 1, arc = 0;
        int holder = -1, next = -1, scored = 0, shooter = -1;               // events already shown
        float wait = 0, party = 0, clock = 0; int partySide = 0;
        int side = 0, down = 0; float line = 0; int phase = 0;              // American football and baseball
        Mat4 frame; Vec3 centre{};
    };
    void begin(Live& g, const BuildingInstance& b, const Matches::Game& m);
    void passing(Live& g, const Matches::Game& m, float dt);
    void gridiron(Live& g, const Matches::Game& m, float dt);
    void diamond(Live& g, const Matches::Game& m, float dt);
    void send(Live& g, const Vec3& to, float speed, float arc) { g.from = g.ball; g.to = to; g.lasts = std::max(0.12f, (to - g.ball).length() / speed); g.flight = 0; g.arc = arc; }
    void run(Live& g, float dt);
    int  person(int sport, int team, int look, int pose, int detail);
    ActorBatch batch_;
    std::vector<int> people_;
    int fans_[2][10] = {}, seated_[2][2][10] = {}, ball_[4] = {}, stick_ = -1, bat_ = -1, skater_[4][citizenmesh::kWalkPoses] = {};
    std::vector<Live> live_;
    std::unordered_map<int32_t, std::vector<venues::Seat>> seats_;
    Rng rng_{77};
    Noise noise_;
    float clock_ = 0;
    int watching_ = 0;
};

} // namespace cityscape
