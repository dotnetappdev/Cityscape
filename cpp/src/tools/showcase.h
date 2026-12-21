// ---------------------------------------------------------------------------
//  Showcase scenes.
//
//  Builds a row of one kind of thing on flat ground, so a mesh factory can be
//  inspected on its own instead of being judged through a forest. Driven by
//  --showcase on the command line.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <string>

namespace cityscape::showcase {

// Fills `out` with the named scene and reports its extent in world units, so
// the camera can frame it. Returns false if the name is unknown.
bool build(const std::string& name, MeshBuilder& out, float& widthOut, float& depthOut);

} // namespace cityscape::showcase
