// ---------------------------------------------------------------------------
//  Other worlds. The mayor's own flight to the Moon, and then to Mars: bring
//  the lander down by hand, climb out, bounce about, plant a flag, pick up
//  samples, drive the rover and build a base that is still there next time.
// ---------------------------------------------------------------------------
#pragma once

#include "agents/player.h"
#include "sim/ages.h"

#include <vector>

namespace cityscape {

class OffWorld {
public:
    enum class World : uint8_t { None = 0, Moon, Mars };
    enum class Phase : uint8_t { Descent = 0, Aboard, Walk, Rover, Ascent, Home };

    bool on() const { return world_ != World::None; }
    World world() const { return world_; }
    Phase phase() const { return phase_; }
    void begin(World w, const Ages& ages, uint32_t who);
    void end() { world_ = World::None; }
    // For films and tests: skip the flight down, and stand somewhere useful.
    void settle(Ages& ages, Phase phase, bool built);

    void update(const Player::Controls& c, Ages& ages, int64_t& funds, float dt);
    void look(Camera& camera) const;
    void drawSolid() const { land_.draw(); batch_.draw(); }
    void effects(Particles& p) const;
    const Player::View& view() const { return view_; }
    std::vector<Player::Cue> takeCues() { std::vector<Player::Cue> c; c.swap(cues_); return c; }
    float engine() const { return burn_; }
    bool  wantsHome() const { return phase_ == Phase::Home; }

    // The Earth as it hangs in the sky, and where the light comes from.
    static Vec3 sun(World w)   { return (w == World::Mars ? Vec3{0.55f, 0.62f, 0.50f} : Vec3{0.72f, 0.40f, 0.42f}).normalised(); }
    static Vec3 earth()        { return Vec3{-0.42f, 0.36f, -0.83f}.normalised(); }

private:
    struct Crater { float x, z, r, deep; };
    struct Sample { Vec3 at; bool taken; };
    float height(float x, float z) const;
    Vec3  normal(float x, float z) const;
    void  shape();
    void  place(const Ages& ages);
    bool  solid(const Vec3& p, float r, const Ages& ages) const;
    static Vec3 plot(int module);
    void  say(const std::string& s, float t = 4.0f) { note_ = s; noteFor_ = t; }
    float gravity() const { return world_ == World::Mars ? 1.65f : 0.78f; }

    World world_ = World::None; Phase phase_ = Phase::Descent;
    uint32_t who_ = 1;
    std::vector<Crater> craters_; std::vector<Sample> samples_; std::vector<Vec3> steps_;
    Mesh land_; ActorBatch batch_;
    int body_[citizenmesh::kPoses] = {}, lander_ = -1, ascent_ = -1, descentStage_ = -1, rover_ = -1, flag_ = -1, sample_ = -1, print_ = -1, module_[4] = {-1, -1, -1, -1};
    bool built_ = false;

    Vec3 ship_{}, shipVel_{}, at_{}, rove_{}, flagAt_{}; float shipYaw_ = 0, tiltX_ = 0, tiltZ_ = 0, fuel_ = 100, burn_ = 0, left_ = 0;
    float yaw_ = 0, pitch_ = -8, face_ = 0, vy_ = 0, stride_ = 0, pace_ = 0, roverYaw_ = 0, roverSpeed_ = 0, clock_ = 0, fade_ = 0, stepped_ = 0;
    bool stand_ = true, planted_ = false, first_ = false, pilot_ = false; int found_ = 0, built0_ = 0;
    std::string note_; float noteFor_ = 0;
    std::vector<Player::Cue> cues_; Player::View view_;
};

} // namespace cityscape
