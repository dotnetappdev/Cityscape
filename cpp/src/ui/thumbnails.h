// Small pictures of every building, taken from the models themselves, so the
// toolbox shows exactly what will be built.
#pragma once

#include "buildings/building_def.h"
#include "render/mesh.h"

#include <functional>
#include <string>
#include <unordered_map>

namespace cityscape {

class Thumbnails {
public:
    struct Rect { float u0, v0, u1, v1; };
    // `draw` renders a mesh with a view-projection and a camera position.
    void build(const std::function<void(const Mesh&, const Mat4&, const Vec3&)>& draw);
    const Rect* find(const std::string& id) const;
    uint32_t texture() const { return texture_; }
private:
    uint32_t texture_ = 0;
    std::unordered_map<std::string, Rect> rects_;
};

} // namespace cityscape
