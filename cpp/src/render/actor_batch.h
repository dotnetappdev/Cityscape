// ---------------------------------------------------------------------------
//  A set of prebuilt models stamped out many times a frame into one mesh.
// ---------------------------------------------------------------------------
#pragma once

#include "render/stamps.h"

#include <deque>
#include <vector>

namespace cityscape {

class ActorBatch {
public:
    template <typename F> int add(F&& build) {
        MeshBuilder mb;
        build(mb);
        Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; for (const Vertex& v : mb.vertices()) { lo = minv(lo, v.position); hi = maxv(hi, v.position); }
        models_.push_back({mb.vertices(), mb.indices(), (lo + hi) * 0.5f, mb.vertices().empty() ? 0.0f : (hi - lo).length() * 0.5f, mb.features});
        return int(models_.size()) - 1;
    }
    bool empty() const { return models_.empty(); }
    void begin() { stamps_.begin(); }
    void place(int model, const Mat4& t) {
        const Model& m = models_[size_t(model)]; placed_ = seen(m, t);
        if (placed_) stamps_.add(m.vertices, m.indices, t);
    }
    // Part of the way from one pose to another.
    void place(int from, int to, float u, const Mat4& t) {
        const Model &a = models_[size_t(from)], &b = models_[size_t(to)]; const Mix mix[2] = {{&a.vertices, &a.indices, 1.0f - u}, {&b.vertices, &b.indices, u}}; placed_ = seen(a, t);
        if (placed_) stamps_.add(mix, 2, t);
    }
    // The same for people, with something going on in the face.
    void place(int from, int to, float u, const Mat4& t, const Mood& mood) {
        const Model &a = models_[size_t(from)], &b = models_[size_t(to)]; const Mix mix[2] = {{&a.vertices, &a.indices, 1.0f - u, &a.face}, {&b.vertices, &b.indices, u, &b.face}}; placed_ = seen(a, t);
        if (placed_) stamps_.add(mix, from == to || u <= 0.0f ? 1 : 2, t, nullptr, mood);
    }
    // Moves some corners of the model just placed: a wheel, say.
    void move(int, uint32_t from, uint32_t to, const Mat4& t) { if (placed_) stamps_.move(from, to, t); }
    void upload() { stamps_.finish(mesh_); }
    void draw() const { mesh_.draw(); }

private:
    struct Model { std::vector<Vertex> vertices; std::vector<uint32_t> indices; Vec3 middle; float size; Features face; };
    static bool seen(const Model& m, const Mat4& t) { const Vec3 at = t.transformPoint(m.middle); return Stamps::sees(at, m.size * (t.transformPoint(m.middle + Vec3{0, 1, 0}) - at).length()); }
    std::deque<Model> models_;      // never moves what it holds: models may be added while some are waiting to be stamped
    Stamps stamps_; bool placed_ = false;
    Mesh mesh_;
};

} // namespace cityscape
