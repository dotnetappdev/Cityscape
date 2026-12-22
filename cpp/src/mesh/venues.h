// ---------------------------------------------------------------------------
//  Places to play and watch sport.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <string>

namespace cityscape::venues {

// Builds the venue with this id, or returns false if there is no such thing.
bool build(MeshBuilder& mb, const std::string& id, const Vec3& foot, Rng& rng);

// The racing line round the circuit, `t` running 0 to 1, in the building's own
// space. Shared with whatever is racing on it.
Vec3 trackPoint(const Vec3& foot, float t, float across = 0.0f);

} // namespace cityscape::venues
