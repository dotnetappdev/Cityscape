#include "render/stamps.h"
#include "math/bend.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace cityscape {

namespace {

class Crew {
public:
    Crew() {
        const int cores = int(std::thread::hardware_concurrency());
        for (int i = 0; i < std::clamp(cores - 1, 0, 7); ++i) hands_.emplace_back([this] { work(); });
    }
    ~Crew() {
        { std::lock_guard<std::mutex> hold(lock_); over_ = true; }
        start_.notify_all(); for (std::thread& t : hands_) t.join();
    }
    void run(int count, const std::function<void(int)>& fn) {
        if (count <= 1 || hands_.empty()) { for (int i = 0; i < count; ++i) fn(i); return; }
        { std::lock_guard<std::mutex> hold(lock_); fn_ = &fn; count_ = count; next_ = 0; busy_ = int(hands_.size()); ++round_; }
        start_.notify_all();
        for (int i; (i = next_++) < count;) fn(i);
        std::unique_lock<std::mutex> hold(lock_); done_.wait(hold, [this] { return busy_ == 0; }); fn_ = nullptr;
    }

private:
    void work() {
        uint64_t seen = 0;
        for (;;) {
            const std::function<void(int)>* fn; int count;
            { std::unique_lock<std::mutex> hold(lock_); start_.wait(hold, [&] { return over_ || round_ != seen; }); if (over_) return; seen = round_; fn = fn_; count = count_; }
            for (int i; (i = next_++) < count;) (*fn)(i);
            { std::lock_guard<std::mutex> hold(lock_); if (--busy_ == 0) done_.notify_one(); }
        }
    }
    std::vector<std::thread> hands_;
    std::mutex lock_; std::condition_variable start_, done_;
    const std::function<void(int)>* fn_ = nullptr;
    int count_ = 0, busy_ = 0; uint64_t round_ = 0; std::atomic<int> next_{0}; bool over_ = false;
};

Mat4 gView; bool gLooking = false;

} // namespace

void together(int count, const std::function<void(int)>& fn) { static Crew crew; crew.run(count, fn); }

void Stamps::look(const Mat4& v) { gView = v; gLooking = true; }

bool Stamps::sees(const Vec3& at, float size) {
    if (!gLooking) return true;
    const Vec4 c = gView * Vec4{bend::to(at), 1.0f};
    // A margin, so that shadows do not vanish with whoever is casting them.
    const float room = c.w * 1.12f + size * 2.4f; return c.w > -size && std::fabs(c.x) < room && std::fabs(c.y) < room;
}

void Stamps::put(const Mix* mix, int count, const Mat4& t, const citizenmesh::Dye* dye) {
    int full = 0, most = 0; for (int k = 1; k < count; ++k) { if (mix[k].model->size() > mix[full].model->size()) full = k; if (mix[k].share > mix[most].share) most = k; }
    size_t same = mix[full].model->size(); for (int k = 0; k < count; ++k) same = std::min(same, mix[k].model->size());
    Job j; j.t = t; j.vertex = vertices_; j.index = indices_; j.patch = patches_.size(); j.patches = 0; j.dye = -1;
    // Too different to blend: whichever there is most of. Otherwise the fullest
    // comes first, since it may have something in its hand the others lack.
    if (count == 1 || mix[full].model->size() - same > 400) { j.mix[0] = mix[most]; j.count = 1; }
    else { j.mix[0] = mix[full]; j.count = 1; for (int k = 0; k < count && j.count < 4; ++k) if (k != full) j.mix[j.count++] = mix[k]; }
    if (dye) { j.dye = int(dyes_.size()); dyes_.push_back({*dye, citizenmesh::dyesOf(*dye)}); }
    vertices_ += uint32_t(j.mix[0].model->size()); indices_ += uint32_t(j.mix[0].order->size()); jobs_.push_back(j);
}

void Stamps::move(uint32_t from, uint32_t to, const Mat4& t) { if (jobs_.empty()) return; patches_.push_back({from, to, t}); ++jobs_.back().patches; }

void Stamps::stamp(const Job& j, Vertex* vertices, uint32_t* indices) const {
    static thread_local std::vector<Vertex> felt; const bool moody = j.mood >= 0; const size_t n = j.mix[0].model->size();
    size_t same = j.count > 1 ? n : 0; for (int k = 1; k < j.count; ++k) same = std::min(same, j.mix[k].model->size());
    if (moody) {
        felt = *j.mix[0].model; for (size_t k = 0; k < same; ++k) { Vec3 p = felt[k].position * j.mix[0].share, m = felt[k].normal * j.mix[0].share; for (int q = 1; q < j.count; ++q) { const Vertex& o = (*j.mix[q].model)[k]; p += o.position * j.mix[q].share; m += o.normal * j.mix[q].share; } felt[k].position = p; felt[k].normal = m; }
        const Features* faces[4]; float shares[4]; for (int q = 0; q < j.count; ++q) { faces[q] = j.mix[q].face; shares[q] = j.mix[q].share; } 
        // The face first, on the body as it was built, and then the whole of it bent to what it is doing.
        const Felt& how = moods_[size_t(j.mood)]; const motion::Rig* rig = faces[0] && faces[0]->rig.on && how.mood.act.on() ? &faces[0]->rig : nullptr; static thread_local motion::Posed posed; Vec3 target = how.target;
        if (rig) { motion::bend(*rig, how.mood.act, posed); const motion::Posed::Move& h = posed.move[size_t(rig->head)]; target = motion::turn(motion::back(h.q), target - h.t); }
        express(felt, faces, shares, j.count, how.mood, target); if (rig) motion::carry(*rig, posed, felt); same = 0;
    }
    const std::vector<Vertex>& big = moody ? felt : *j.mix[0].model;
    const float a = j.t.m[0], b = j.t.m[1], c = j.t.m[2], d = j.t.m[4], e = j.t.m[5], f = j.t.m[6], g = j.t.m[8], h = j.t.m[9], i = j.t.m[10], x = j.t.m[12], y = j.t.m[13], z = j.t.m[14];
    const Dyed* dye = j.dye >= 0 ? &dyes_[size_t(j.dye)] : nullptr; uint32_t last = 1, turned = 1;
    Vertex* out = vertices + j.vertex;
    // Built to one side and copied over whole: the card's memory is slow to read back.
    for (size_t k = 0; k < n; ++k) {
        Vertex v = big[k]; Vec3 p = v.position, m = v.normal;
        if (k < same) {
            p = p * j.mix[0].share; m = m * j.mix[0].share;
            for (int q = 1; q < j.count; ++q) { const Vertex& o = (*j.mix[q].model)[k]; const float w = j.mix[q].share; p.x += o.position.x * w; p.y += o.position.y * w; p.z += o.position.z * w; m.x += o.normal.x * w; m.y += o.normal.y * w; m.z += o.normal.z * w; }
        }
        v.position = {a * p.x + d * p.y + g * p.z + x, b * p.x + e * p.y + h * p.z + y, c * p.x + f * p.y + i * p.z + z};
        v.normal = {a * m.x + d * m.y + g * m.z, b * m.x + e * m.y + h * m.z, c * m.x + f * m.y + i * m.z};
        if (dye) {
            if (v.surface.material >= 21) { if (v.surface.metalness < 16) v.surface.metalness = dye->of.of[v.surface.metalness]; }
            else { if (v.color != last) { last = v.color; turned = citizenmesh::paint(v.color, dye->dye); } v.color = turned; }
        }
        out[k] = v;
    }
    for (size_t q = j.patch; q < j.patch + j.patches; ++q) {
        const Patch& w = patches_[q]; const Vec3 still = w.t.transformPoint({});
        for (uint32_t k = w.from; k < w.to && k < n; ++k) { Vertex v = big[k]; const Vec3 nrm = v.normal; v.position = w.t.transformPoint(v.position); v.normal = w.t.transformPoint(nrm) - still; out[k] = v; }
    }
    uint32_t* q = indices + j.index; for (uint32_t k : *j.mix[0].order) *q++ = j.vertex + k;
}

void Stamps::finish(Mesh& mesh) {
    Vertex* v = nullptr; uint32_t* i = nullptr;
    if (!mesh.open(vertices_, indices_, v, i)) return;
    // Shared out in runs of about the same number of corners.
    std::vector<size_t> cuts{0}; const uint32_t run = std::max(6000u, vertices_ / 48u);
    for (size_t k = 0, from = 0; k < jobs_.size(); ++k) if (jobs_[k].vertex - jobs_[from].vertex >= run) { cuts.push_back(k); from = k; }
    cuts.push_back(jobs_.size());
    together(int(cuts.size()) - 1, [&](int part) { for (size_t k = cuts[size_t(part)]; k < cuts[size_t(part) + 1]; ++k) stamp(jobs_[k], v, i); });
    mesh.close();
}

} // namespace cityscape
