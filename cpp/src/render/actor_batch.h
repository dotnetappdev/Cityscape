// ---------------------------------------------------------------------------
//  A set of prebuilt models stamped out many times a frame into one mesh.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <vector>

namespace cityscape {

class ActorBatch {
public:
    template <typename F> int add(F&& build) {
        MeshBuilder mb;
        build(mb);
        models_.push_back({mb.vertices(), mb.indices()});
        return int(models_.size()) - 1;
    }
    bool empty() const { return models_.empty(); }
    void begin() { vertices_.clear(); indices_.clear(); }
    void place(int model, const Mat4& t) {
        const Model& m = models_[size_t(model)];
        stamp(vertices_, indices_, m.vertices, m.indices, t, [](uint32_t c) { return c; });
    }
    void upload() { mesh_.upload(vertices_, indices_, true); }
    void draw() const { mesh_.draw(); }

private:
    struct Model { std::vector<Vertex> vertices; std::vector<uint32_t> indices; };
    std::vector<Model>    models_;
    std::vector<Vertex>   vertices_;
    std::vector<uint32_t> indices_;
    Mesh mesh_;
};

} // namespace cityscape
