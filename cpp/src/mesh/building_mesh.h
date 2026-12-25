// ---------------------------------------------------------------------------
//  Builds a mesh for any building in the catalogue.
//
//  Roughly forty archetypes cover every definition, and each is driven by the
//  footprint, storey count and a per-instance seed, so two factories of the
//  same type on the same street still look like two buildings rather than a
//  copy-paste.
//
//  Geometry is emitted into a caller-supplied builder at its current
//  transform, so a whole block can be batched into one mesh.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"
#include "render/mesh.h"

namespace cityscape::buildingmesh {

void build(MeshBuilder& mb, const BuildingDef& def, int32_t seed);

// Many things can be built more than one way. How many ways, which one a seed
// gives, and a number for the look of it that is the same wherever it turns up.
int styles(const BuildingDef& def);
int styleOf(const BuildingDef& def, int32_t seed);
int lookOf(const BuildingDef& def, int32_t seed);

// Height of one storey, in world units. Exposed so placement and the camera
// can reason about how tall a definition will end up.
inline constexpr float kFloorHeight = 1.05f;

// How far a building is stood down from the size it is drawn at.
float standing(const BuildingDef& def);

// Approximate finished height, without building the mesh.
float estimateHeight(const BuildingDef& def);

} // namespace cityscape::buildingmesh
