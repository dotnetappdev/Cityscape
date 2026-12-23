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
        stamp(vertices_, indices_, m.vertices, m.indices, t, [](Vertex&) {});
    }
    // Part of the way from one pose to another.
    void place(int from, int to, float u, const Mat4& t) {
        const Model &a = models_[size_t(from)], &b = models_[size_t(to)]; const Mix mix[2] = {{&a.vertices, &a.indices, 1.0f - u}, {&b.vertices, &b.indices, u}};
        stampMix(vertices_, indices_, mix, 2, t, [](Vertex&) {});
    }
    // Moves some corners of the model just placed: a wheel, say.
    void move(int model, uint32_t from, uint32_t to, const Mat4& t) {
        const Model& m = models_[size_t(model)]; const size_t base = vertices_.size() - m.vertices.size();
        for (uint32_t i = from; i < to; ++i) { Vertex& v = vertices_[base + i]; const Vec3 n = m.vertices[i].normal; v.position = t.transformPoint(m.vertices[i].position); v.normal = t.transformPoint(n) - t.transformPoint({}); }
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
