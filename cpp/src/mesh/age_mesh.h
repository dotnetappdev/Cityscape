// Buildings that belong to one age: huts, timber houses, castles, and what
// comes after glass towers.
#pragma once

#include "buildings/building_def.h"
#include "math/rng.h"
#include "render/mesh.h"

namespace cityscape::agemesh {

// False if this building is not one of these.
bool build(MeshBuilder& mb, const BuildingDef& def, const Vec3& foot, Rng& rng);
float height(const std::string& id);                 // 0 if not one of these

} // namespace cityscape::agemesh
