// ---------------------------------------------------------------------------
//  Signwriting: solid letters cut from the game's own typeface.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <functional>
#include <string>

namespace cityscape::lettering {

// Writes capitals `height` tall and centred on 0, 0. `at` says where a point of
// the writing goes: x to the reader's right, y up, and `front` for the face or
// the back of the letters. `room` is as wide as it may be; narrower if need be.
void write(MeshBuilder& mb, const std::string& text, float height, float room, const Color& c, const std::function<Vec3(float x, float y, bool front)>& at, bool sides = true);
// As wide as these words used to be in block letters, which signs were made for.
inline float block(const std::string& text, float height) { return (float(text.size()) * 4.0f - 1.0f) * height / 5.0f; }

} // namespace cityscape::lettering
