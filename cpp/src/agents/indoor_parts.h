// Small things every room indoors is built with.
#pragma once

#include "math/scale.h"
#include "mesh/lettering.h"
#include "mesh/strokes.h"
#include "render/mesh.h"

#include <cmath>
#include <string>

namespace cityscape::indoor {

constexpr float M = scale::kMetre, kCell = 0.25f;
inline Vec3  facing(float yaw) { const float a = yaw * kDeg2Rad; return {std::sin(a), 0, std::cos(a)}; }
inline Vec3  rightOf(const Vec3& f) { return {-f.z, 0, f.x}; }
inline float glide(float from, float to, float rate, float dt) { return from + (to - from) * (1.0f - std::exp(-rate * dt)); }
inline float turnTo(float from, float to, float k) { return from + std::remainder(to - from, 360.0f) * std::min(1.0f, k); }
inline float flat(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
inline std::string cash(int n) { return "$" + std::to_string(n); }

inline const Color kWhite = palette::hex("EDEEEC"), kSteel = palette::hex("A9AFB4"), kDark = palette::hex("24282C"), kWood = palette::hex("9A6E42"), kGlow = palette::hex("FFF6E4").withAlpha(0.0f), kCool = palette::hex("DDF2FF").withAlpha(0.0f);

inline void words(MeshBuilder& mb, const std::string& s, const Vec3& at, float h, const Color& c) {     // facing +z, centred
    lettering::write(mb, s, h, lettering::block(s, h), c, [&](float x, float y, bool front) { return at + Vec3{x, y, front ? 0.006f : -0.006f}; });
}

} // namespace cityscape::indoor
