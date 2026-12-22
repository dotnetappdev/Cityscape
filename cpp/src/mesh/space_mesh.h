// The space centre, and what flies from it.
#pragma once

#include "math/rng.h"
#include "render/mesh.h"

namespace cityscape::spacemesh {

inline constexpr float kBooster = 3.0f, kUpper = 1.75f, kRadius = 0.13f;
void booster(MeshBuilder& mb, bool legs);           // standing on y=0
void upperStage(MeshBuilder& mb);                   // its base on y=0
void centre(MeshBuilder& mb, const Vec3& foot, Rng& rng);
Vec3 launchPad(const Vec3& foot);                   // in the building's own frame
Vec3 landingPad(const Vec3& foot, int which);
} // namespace cityscape::spacemesh
