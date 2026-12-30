// ---------------------------------------------------------------------------
//  The rides going round, the people on them, and the people waiting.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "mesh/funfair_mesh.h"
#include "render/actor_batch.h"
#include "render/particles.h"
#include "sim/funfair.h"

#include <vector>

namespace cityscape {

class Rides {
public:
    enum Kind { Coaster = 0, Wheel, Carousel, Drop, Swing, Dodgems, Slide, Kinds };
    static const char* name(int kind);
    void update(const BuildingRegistry& buildings, const Funfair& fair, float hour, const Vec3& eye, float dt);
    void draw() const { batch_.draw(); }
    void effects(Particles& p, float night) const;
    // A seat on the coaster or the wheel, for the camera.
    bool seat(int32_t building, int kind, Vec3& eye, Vec3& forward, Vec3& up) const;
    void skip(float seconds) { clock_ += seconds; }
    int  riding() const { return riding_; }
    // For the ears: the nearest park, how fast the coaster is going, and
    // whether it has just gone over the top.
    struct Noise { bool any = false; Vec3 at{}; float rush = 0; bool screams = false; };
    const Noise& noise() const { return noise_; }

private:
    struct Park { int32_t id; Mat4 frame; Vec3 centre; float angle; bool wooden = false, big; float busy; };
    ActorBatch batch_;
    int car_[2] = {}, frame_[2] = {}, gondola_[4] = {}, top_ = 0, horse_[4] = {}, ring_ = 0, swingTop_ = 0, chair_ = 0, dodgem_[4] = {};
    int sit_[8] = {}, cheer_[8] = {}, stand_[8] = {}, walk_ = 0;
    int sails_ = -1, boat_ = -1;       // at the mini golf
    std::vector<Park> parks_;
    float clock_ = 0, lastTrain_ = 0;
    bool going_ = false;
    int riding_ = 0;
    Noise noise_;
};

} // namespace cityscape
