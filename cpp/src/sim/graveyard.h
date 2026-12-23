// Where each grave lies in a burial ground, so the books, the stones and the
// mourners all agree.
#pragma once

#include "buildings/building_registry.h"

namespace cityscape::graveyard {

// Plot `i` in the building's own space, facing +Z. False once it is full.
inline bool plot(const BuildingDef& d, int i, Vec3& at) {
    const std::string& id = d.id; const float w = float(d.sizeX), l = float(d.sizeZ);
    if (id == "barrow") {                       // rings of small stones round the mound
        for (int ring = 0; ring < 2; ++ring) { const int n = ring ? 26 : 20; if (i < n) { const float a = (float(i) + 0.5f) / float(n) * kTwoPi; const float r = (ring ? 0.44f : 0.35f) * w; if (std::cos(a) > 0.985f && ring) return false; at = {std::sin(a) * r, 0, std::cos(a) * r}; return true; } i -= n; }
        return false;
    }
    if (id != "cemetery" && id != "cemetery_large" && id != "crematorium") return false;
    const bool ashes = id == "crematorium"; const float dx = ashes ? 0.10f : 0.21f, dz = ashes ? 0.13f : 0.34f;
    for (float z = -l * 0.5f + (ashes ? l * 0.58f : 0.30f); z < l * 0.5f - 0.28f; z += dz)
        for (float x = -w * 0.5f + 0.26f; x < w * 0.5f - 0.22f; x += dx) {
            if (std::fabs(x) < 0.17f) continue;                                                  // the path
            if (!ashes && z < -l * 0.5f + 1.15f && std::fabs(x) < 0.62f) continue;              // the chapel
            if (std::fabs(x) > w * 0.5f - 0.42f && std::fabs(z) > l * 0.5f - 0.62f) continue;    // trees in the corners
            if (i-- == 0) { at = {x, 0, z}; return true; }
        }
    return false;
}
inline int capacity(const BuildingDef& d) { Vec3 v; int n = 0; while (n < 5000 && plot(d, n, v)) ++n; return n; }

} // namespace cityscape::graveyard
