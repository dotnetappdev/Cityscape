// ---------------------------------------------------------------------------
//  Crops growing in a field.
//
//  A tile's worth of plants is built as one mesh at a given growth stage, so
//  a whole field is a handful of meshes rather than thousands of plants.
// ---------------------------------------------------------------------------
#pragma once

#include "farming/crop_def.h"
#include "render/mesh.h"

namespace cityscape::cropmesh {

// Growth stages between bare soil and harvest. More stages means smoother
// growth and more prebuilt meshes.
inline constexpr int kStageCount = 5;

// A square of field with its middle at 0, 0, at the size things really are. `fine`
// is for walking through; otherwise it has a tenth of the detail.
void build(MeshBuilder& mb, CropType type, int stage, int32_t seed, bool fine = true);

} // namespace cityscape::cropmesh
