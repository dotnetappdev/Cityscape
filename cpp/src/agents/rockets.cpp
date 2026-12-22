#include "agents/rockets.h"
#include "mesh/space_mesh.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace { float hash(int a) { const float v = std::sin(float(a) * 12.9898f) * 43758.5453f; return v - std::floor(v); } }

Rockets::Pose Rockets::ascent(float t) const {
    Pose p; p.turn = std::atan2(out_.x, out_.z);
    if (t < 0.0f) { p.at = pad_; p.fire = t > -1.6f ? (t + 1.6f) / 1.6f : 0.0f; return p; }
    // Slow off the pad, then away, leaning over the sea as it goes.
    const float up = 0.16f * t * t + 0.0105f * t * t * t, over = std::max(0.0f, t - 5.0f);
    p.lean = std::min(1.05f, over * 0.06f);
    p.at = pad_ + Vec3{0, up, 0} + out_ * (0.020f * over * over * over);
    p.fire = 1.0f;
    return p;
}
Rockets::Pose Rockets::descent(float t) const {
    // Falls tail first, braking late, to stop exactly at the ground.
    Pose p; const float left = SpaceProgram::kDown - t; p.turn = std::atan2(out_.x, out_.z);
    if (left <= 0.0f) { p.at = home_; return p; }
    const float brake = 6.0f, high = left < brake ? 0.27f * left * left : 0.27f * brake * brake + (left - brake) * 3.24f + 0.05f * (left - brake) * (left - brake);
    p.at = home_ + Vec3{0, high, 0} + out_ * (0.045f * left * left * std::min(1.0f, left / 9.0f));
    p.lean = -std::min(0.32f, left * 0.018f);
    p.fire = left < brake ? 0.75f : left > 12.0f && left < 15.0f ? 0.7f : 0.0f;
    return p;
}

void Rockets::update(const BuildingRegistry& buildings, const SpaceProgram& space, float dt) {
    clock_ += dt; power_ = 0.0f; t_ = space.flight;
    batch_.begin();
    if (batch_.empty()) {
        booster_ = batch_.add([](MeshBuilder& mb) { spacemesh::booster(mb, false); });
        landed_  = batch_.add([](MeshBuilder& mb) { spacemesh::booster(mb, true); });
        upper_   = batch_.add([](MeshBuilder& mb) { spacemesh::upperStage(mb); });
    }
    here_ = space.centre >= 0 && size_t(space.centre) < buildings.buildings().size() && buildings.buildings()[size_t(space.centre)].def;
    if (here_) {
        const BuildingInstance& b = buildings.buildings()[size_t(space.centre)];
        const float a = float(b.rotation) * 90.0f * kDeg2Rad;
        const Vec3 fx{std::cos(a), 0, -std::sin(a)}, fz{std::sin(a), 0, std::cos(a)}, foot{float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f};
        const auto world = [&](const Vec3& p) { return b.worldCentre + fx * p.x + fz * p.z + Vec3{0, p.y, 0}; };
        pad_ = world(spacemesh::launchPad(foot)); home_ = world(spacemesh::landingPad(foot, space.launches % 2)); out_ = fz * -1.0f;
        const bool flying = space.flying();
        const auto put = [&](int model, const Pose& p, float offset) { batch_.place(model, Mat4::translation(p.at) * Mat4::rotationY(p.turn) * Mat4::rotationX(p.lean) * Mat4::translation({0, offset, 0})); };
        // Stacked on the pad until it goes. A new one is rolled out near the end.
        if (!flying || t_ < 0.0f) { const Pose p = ascent(flying ? t_ : -100.0f); put(booster_, p, 0); put(upper_, p, spacemesh::kBooster); power_ = p.fire; at_ = p.at; }
        else {
            const Pose p = ascent(t_);
            if (t_ < SpaceProgram::kSplit) { put(booster_, p, 0); put(upper_, p, spacemesh::kBooster); power_ = 1.0f; at_ = p.at; }
            else {
                if (t_ < SpaceProgram::kSplit + 15.0f) { Pose q = ascent(SpaceProgram::kSplit + (t_ - SpaceProgram::kSplit) * 0.9f); put(upper_, q, spacemesh::kBooster); power_ = std::max(0.0f, 0.55f - (t_ - SpaceProgram::kSplit) * 0.04f); at_ = q.at; }
                // The booster drops back, flips over, and is gone for a while.
                if (t_ < SpaceProgram::kSplit + 6.0f) { const float u = t_ - SpaceProgram::kSplit; Pose q = ascent(SpaceProgram::kSplit + u * 0.62f); q.lean += u * 0.5f; q.at += Vec3{0, -0.25f * u * u, 0}; put(booster_, q, 0); }
                if (t_ > SpaceProgram::kLanding) { const Pose q = descent(t_); const float left = SpaceProgram::kDown - t_; put(left < 3.0f ? landed_ : booster_, q, 0); if (q.fire > 0.0f) { power_ = std::max(power_, q.fire * 0.8f); at_ = q.at; } }
            }
        }
    }
    batch_.upload();
}

void Rockets::effects(Particles& p, float night) const {
    if (!here_) return;
    const auto flame = [&](const Pose& q, float length) {
        const Vec3 axis = Vec3{std::sin(q.lean) * std::sin(q.turn), std::cos(q.lean), std::sin(q.lean) * std::cos(q.turn)};
        for (int i = 0; i < 14; ++i) { const float t = float(i) / 14.0f, jump = 0.92f + 0.08f * std::sin(clock_ * 60.0f + float(i) * 2.0f); p.sprite(q.at - axis * (t * length * jump), (0.2f + 0.26f * std::sin(t * 2.6f)) * (0.6f + 0.4f * q.fire), i < 3 ? Color{1.0f, 0.97f, 0.88f, 1.0f} : Color{1.0f, 0.72f - 0.35f * t, 0.3f * (1.0f - t), 0.85f * (1.0f - t)}, 1.0f, -1.0f); }
        p.sprite(q.at - axis * 0.2f, 1.9f + 1.5f * night, Color{1.0f, 0.75f, 0.42f, 0.28f + 0.3f * night}, 1.0f, -1.0f);
    };
    // Boiling oxygen drifting off a fuelled rocket.
    if (t_ < 0.0f && t_ > SpaceProgram::kIdle + 1.0f)
        for (int i = 0; i < 16; ++i) { const float u = std::fmod(clock_ * 0.45f + hash(i), 1.0f); p.sprite(pad_ + Vec3{-0.12f - u * 0.7f, 0.5f + 3.6f * hash(i + 40) - u * 0.5f, 0.1f * hash(i + 9)}, 0.1f + 0.3f * u, Color{0.95f, 0.97f, 1.0f, 0.42f * (1.0f - u)}, 0.0f, float(i) + u); }
    // Steam and dust rolling out from the trench, thinning over half a minute.
    if (t_ > -1.6f && t_ < 26.0f)
        for (int i = 0; i < 70; ++i) {
            const float born = -1.6f + 5.5f * hash(i + 3), age = t_ - born; if (age < 0.0f || age > 16.0f) continue;
            const float a = hash(i) * kTwoPi, r = 0.4f + 3.4f * (1.0f - std::exp(-age * 0.55f)) * (0.4f + 0.6f * hash(i + 77)), shade = 0.78f + 0.2f * hash(i + 5);
            const Vec3 jet = out_ * (i % 2 ? 2.4f : 0.4f) * (1.0f - std::exp(-age * 0.8f));
            const float lit = clampf(1.0f - t_ * 0.12f, 0.0f, 1.0f);
            p.sprite(pad_ + jet + Vec3{std::cos(a) * r, 0.1f + age * 0.16f * hash(i + 21), std::sin(a) * r}, 0.55f + age * 0.17f, Color{shade + lit * 0.12f, shade * (1.0f - lit * 0.06f), shade * (1.0f - lit * 0.18f), 0.62f * std::exp(-age * 0.17f)}, 0.0f, float(i) + age * 0.05f);
        }
    // The trail it leaves, which hangs and spreads.
    if (t_ > 0.6f && t_ < 34.0f)
        for (int i = 0; i < 90; ++i) {
            const float when = SpaceProgram::kSplit * std::pow((float(i) + 0.5f) / 90.0f, 0.8f), age = t_ - when; if (age < 0.12f || when < 0.5f) continue;
            const Pose q = ascent(when);
            p.sprite(q.at + Vec3{std::sin(float(i) * 1.7f) * 0.06f * age, -0.2f, std::cos(float(i) * 2.3f) * 0.06f * age}, 0.26f + 0.075f * age + 0.05f * q.at.y / 8.0f, Color{0.93f, 0.93f, 0.94f, 0.55f * std::exp(-age * 0.10f)}, 0.0f, float(i) * 0.7f);
        }
    if (t_ > -1.6f && t_ < SpaceProgram::kSplit) flame(ascent(t_), 1.3f + 0.8f * std::min(1.0f, std::max(0.0f, t_) * 0.4f));
    else if (t_ >= SpaceProgram::kSplit && t_ < SpaceProgram::kSplit + 15.0f) { Pose q = ascent(SpaceProgram::kSplit + (t_ - SpaceProgram::kSplit) * 0.9f); const float gone = (t_ - SpaceProgram::kSplit) / 15.0f; q.at += Vec3{std::sin(q.lean) * std::sin(q.turn), std::cos(q.lean), std::sin(q.lean) * std::cos(q.turn)} * spacemesh::kBooster; p.sprite(q.at, 1.1f * (1.0f - gone) + 0.15f, Color{0.75f, 0.85f, 1.0f, 0.95f * (1.0f - gone)}, 1.0f, -1.0f); }
    if (t_ > SpaceProgram::kLanding && t_ < SpaceProgram::kDown) {
        const Pose q = descent(t_); if (q.fire > 0.0f) flame(q, 1.2f);
        const float left = SpaceProgram::kDown - t_;
        if (left < 2.2f) for (int i = 0; i < 26; ++i) { const float a = hash(i) * kTwoPi, u = std::fmod(clock_ * 0.8f + hash(i + 4), 1.0f); p.sprite(home_ + Vec3{std::cos(a) * (0.3f + u * 1.6f), 0.1f + u * 0.2f, std::sin(a) * (0.3f + u * 1.6f)}, 0.3f + u * 0.5f, Color{0.86f, 0.84f, 0.8f, 0.5f * (1.0f - u) * (1.0f - left / 2.2f)}, 0.0f, float(i)); }
    }
    if (t_ >= SpaceProgram::kDown && t_ < SpaceProgram::kDown + 8.0f)
        for (int i = 0; i < 26; ++i) { const float a = hash(i) * kTwoPi, u = (t_ - SpaceProgram::kDown) / 8.0f; p.sprite(home_ + Vec3{std::cos(a) * (0.6f + 1.8f * u * hash(i + 8)), 0.15f + u * 0.8f * hash(i + 2), std::sin(a) * (0.6f + 1.8f * u * hash(i + 8))}, 0.5f + u, Color{0.88f, 0.87f, 0.84f, 0.4f * (1.0f - u)}, 0.0f, float(i)); }
}

} // namespace cityscape
