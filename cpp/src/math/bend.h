// ---------------------------------------------------------------------------
//  The lie of the land. Everything in the city is worked out on a square grid,
//  and nothing but the drawing of it knows better: on its way to the screen the
//  whole map is drawn out into long, gentle curves, so that no street runs dead
//  straight and no two blocks are quite the same shape.
//
//  Only positions across the ground move, never heights. Shadows, lights and
//  textures are all looked up from where a thing is on the grid. The shaders
//  hold the same sums, in kBendGlsl.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"

namespace cityscape::bend {

inline bool on = false;              // not in rooms, on the Moon, or in the studio

inline Vec3 shift(float x, float z) {
    if (!on) return {};
    return {3.0f * std::sin(z * 0.050f + 0.6f + x * 0.012f) + 0.80f * std::sin(z * 0.128f - x * 0.040f + 2.1f), 0.0f,
            -3.0f * std::sin(x * 0.046f + 1.9f - z * 0.010f) + 0.80f * std::sin(x * 0.121f + z * 0.043f + 4.0f)};
}
inline Vec3 to(const Vec3& p) { return p + shift(p.x, p.z); }
inline Vec3 from(const Vec3& q) { if (!on) return q; Vec3 p = q; for (int i = 0; i < 9; ++i) p = q - shift(p.x, p.z); return p; }
// Which way something at `p` faces once it is there.
inline Vec3 turn(const Vec3& p, const Vec3& way) { if (!on) return way; const Vec3 d = way * 0.05f; return ((to(p + d) - to(p)) * 20.0f).normalised(); }

} // namespace cityscape::bend
