#include "mesh/motion.h"
#include "mesh/citizen_mesh.h"
#include "render/mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace cityscape::motion {

namespace {
struct Clip { std::string name; int frames = 0; float rate = 20, stride = 0; std::vector<int16_t> v; Quat mean[kBones]; };
std::vector<Clip> gClips; std::vector<int> gOf[size_t(Kind::Count)]; bool gReady = false;
constexpr int kWide = kBones * 4 + 4;
Quat unit(Quat q) { const float l = 1.0f / std::sqrt(std::max(1e-12f, q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z)); return {q.w * l, q.x * l, q.y * l, q.z * l}; }
float same(const Quat& a, const Quat& b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }
void more(Quat& sum, const Quat& q, float k) { if (same(sum, q) < 0) k = -k; sum.w += q.w * k; sum.x += q.x * k; sum.y += q.y * k; sum.z += q.z * k; }
}

Quat operator*(const Quat& a, const Quat& b) { return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w}; }
Vec3 turn(const Quat& q, const Vec3& v) { const Vec3 u{q.x, q.y, q.z}, t = cross(u, v) * 2.0f; return v + t * q.w + cross(u, t); }
Quat between(const Vec3& from, const Vec3& to) { const Vec3 a = from.normalised(), b = to.normalised(), c = cross(a, b); const float d = dot(a, b); if (d < -0.9999f) { const Vec3 o = std::fabs(a.x) < 0.8f ? cross(a, Vec3{1, 0, 0}).normalised() : cross(a, Vec3{0, 0, 1}).normalised(); return {0, o.x, o.y, o.z}; } return unit({1 + d, c.x, c.y, c.z}); }
Quat towards(Quat a, Quat b, float u) { Quat s{a.w * (1 - u), a.x * (1 - u), a.y * (1 - u), a.z * (1 - u)}; if (u >= 1) return b; const float k = same(a, b) < 0 ? -u : u; return unit({s.w + b.w * k, s.x + b.x * k, s.y + b.y * k, s.z + b.z * k}); }
Quat of(const Vec3& x, const Vec3& y, const Vec3& z) {
    const float t = x.x + y.y + z.z; Quat q;
    if (t > 0) { const float k = std::sqrt(t + 1) * 2; q = {k * 0.25f, (y.z - z.y) / k, (z.x - x.z) / k, (x.y - y.x) / k}; }
    else if (x.x > y.y && x.x > z.z) { const float k = std::sqrt(1 + x.x - y.y - z.z) * 2; q = {(y.z - z.y) / k, k * 0.25f, (y.x + x.y) / k, (z.x + x.z) / k}; }
    else if (y.y > z.z) { const float k = std::sqrt(1 + y.y - x.x - z.z) * 2; q = {(z.x - x.z) / k, (y.x + x.y) / k, k * 0.25f, (z.y + y.z) / k}; }
    else { const float k = std::sqrt(1 + z.z - x.x - y.y) * 2; q = {(x.y - y.x) / k, (z.x + x.z) / k, (z.y + y.z) / k, k * 0.25f}; }
    return unit(q);
}

bool ready() { return gReady; }
bool load(const std::string& path) {
    gClips.clear(); for (auto& o : gOf) o.clear(); gReady = false; std::ifstream in(path, std::ios::binary); char magic[8]; if (!in.read(magic, 8) || std::memcmp(magic, "MOTION01", 8)) return false;
    uint32_t n = 0, bones = 0; in.read(reinterpret_cast<char*>(&n), 4); in.read(reinterpret_cast<char*>(&bones), 4); if (!in || n > 500 || bones != uint32_t(kBones)) return false;
    for (uint32_t i = 0; i < n; ++i) {
        Clip c; uint8_t l = 0; uint32_t f = 0; in.read(reinterpret_cast<char*>(&l), 1); c.name.resize(l); in.read(c.name.data(), l); in.read(reinterpret_cast<char*>(&f), 4); in.read(reinterpret_cast<char*>(&c.rate), 4); in.read(reinterpret_cast<char*>(&c.stride), 4);
        if (!in || f < 2 || f > 5000 || !(c.rate > 0.1f) || !(c.stride >= 0 && c.stride < 10)) return false; c.frames = int(f); c.v.resize(size_t(f) * kWide); if (!in.read(reinterpret_cast<char*>(c.v.data()), std::streamsize(c.v.size() * 2))) return false;
        static const char* kinds[] = {"walk:", "run:", "stand:", "talk:"}; int k = -1; for (int q = 0; q < 4; ++q) if (c.name.rfind(kinds[q], 0) == 0) k = q; if (k < 0) continue;
        gOf[k].push_back(int(gClips.size())); gClips.push_back(std::move(c)); Clip& kept = gClips.back(); Quat sum[kBones]; for (Quat& q : sum) q = {0, 0, 0, 0};
        for (int j = 0; j < kept.frames; ++j) { const int16_t* v = &kept.v[size_t(j) * kWide]; for (int b = 0; b < kBones; ++b) more(sum[b], {float(v[b * 4]), float(v[b * 4 + 1]), float(v[b * 4 + 2]), float(v[b * 4 + 3])}, 1.0f / 32767.0f); } for (int b = 0; b < kBones; ++b) kept.mean[b] = unit(sum[b]);
    }
    for (const auto& o : gOf) if (o.empty()) return false;
    return gReady = true;
}

int count(Kind k) { return int(gOf[size_t(k)].size()); }
int find(Kind k, const char* name) { for (int c : gOf[size_t(k)]) if (gClips[size_t(c)].name.find(name) != std::string::npos) return c; return -1; }
float stride(int c) { return c < 0 ? 1.4f : gClips[size_t(c)].stride; }
float seconds(int c) { return c < 0 ? 1.0f : float(gClips[size_t(c)].frames) / gClips[size_t(c)].rate; }
int pick(Kind k, uint32_t seed) { const auto& o = gOf[size_t(k)]; if (!gReady) return -1; seed = (seed ^ seed >> 13) * 2654435761u; return o[(seed >> 9) % o.size()]; }

Frame sample(int c, float at) {
    const Clip& k = gClips[size_t(c)]; const float t = (at - std::floor(at)) * float(k.frames); const int i = std::min(int(t), k.frames - 1), j = (i + 1) % k.frames; const float u = t - float(i); const int16_t *a = &k.v[size_t(i) * kWide], *b = &k.v[size_t(j) * kWide]; Frame f;
    for (int q = 0; q < kBones; ++q, a += 4, b += 4) f.q[q] = towards({float(a[0]), float(a[1]), float(a[2]), float(a[3])}, {float(b[0]), float(b[1]), float(b[2]), float(b[3])}, u), f.q[q] = unit(f.q[q]);
    const auto h = [&](int q) { return lerpf(float(a[q]), float(b[q]), u) / 8192.0f; }; f.hip = {h(0), h(1), h(2)}; f.air = h(3); return f;
}

int gait(uint32_t seed, bool woman, int stage, bool expecting, bool heavy) {
    if (!gReady) return -1;
    static const char *men[] = {"16_15", "12_01", "10_04", "37_01", "55_04", "35_01", "104_19", "104_02", "69_01", "91_29", "07_01", "91_23", "82_09", "81_04", "91_22", "91_33"}, *women[] = {"49_01", "05_01", "43_01", "113_25", "82_11", "82_12", "10_04", "37_01", "91_20", "82_09", "55_04", "16_15"}, *old[] = {"91_21", "104_35", "29_01", "91_10", "91_14"}, *young[] = {"82_12", "10_04", "91_22", "43_01"}, *big[] = {"17_08", "104_35", "91_33", "104_02"};
    seed = (seed ^ seed >> 11) * 2246822519u; seed ^= seed >> 15; const auto one = [&](auto& list) { const int c = find(Kind::Walk, list[seed % std::size(list)]); return c < 0 ? gOf[0][0] : c; };
    if (expecting) { const int c = find(Kind::Walk, "111_34"); return c < 0 ? gOf[0][0] : c; } if (stage <= 1) return one(young); if (stage >= 4) return one(old); if (heavy && seed % 3u) return one(big); return woman ? one(women) : one(men);
}
int runs(uint32_t seed) { return pick(Kind::Run, seed); }
// A leg is a little under half of anybody.
float reach(int c) { return c < 0 ? 1.0f : stride(c) * 0.475f * citizenmesh::kAdultHeight / (citizenmesh::kStride / scale::kStreet); }

void bend(const Rig& rig, const Act& act, Posed& out) {
    const size_t B = rig.bones.size(); static thread_local std::vector<Quat> R; static thread_local std::vector<Vec3> P; R.resize(B); P.resize(B); out.move.resize(B);
    Frame f; for (Quat& q : f.q) q = {0, 0, 0, 0}; float all = 0, air = 0; Vec3 hip{};
    for (int i = 0; i < 3; ++i) if (act.clip[i] >= 0 && act.share[i] > 0) { const Frame g = sample(act.clip[i], act.at[i]); for (int b = 0; b < kBones; ++b) more(f.q[b], g.q[b], act.share[i]); hip += g.hip * act.share[i]; air += g.air * act.share[i]; all += act.share[i]; }
    if (all <= 0) { for (size_t b = 0; b < B; ++b) R[b] = rig.bones[b].base; } else for (Quat& q : f.q) q = unit(q);
    const Quat* mean = act.clip[0] >= 0 ? gClips[size_t(act.clip[0])].mean : nullptr;
    if (all > 0) for (size_t b = 0; b < B; ++b) {
        const Rig::Bone& k = rig.bones[b]; const Quat follow = k.parent < 0 ? k.base : R[size_t(k.parent)] * back(rig.bones[size_t(k.parent)].base) * k.base; const int c = k.clip;
        if (act.whole) {
            if (c < 0) { R[b] = follow; continue; }                                     // fingers go with the hand
            Quat q = f.q[c] * k.fit;
            const bool arm = c == ArmR || c == ArmL || c == ForearmR || c == ForearmL || c == HandR || c == HandL || c == ClavicleR || c == ClavicleL;
            if (arm && act.arms < 1) q = towards(follow, q, act.arms);
            R[b] = q;
        } else {
            // Breathing, a shift of the shoulders, a look round: how far from the usual the recording is just now.
            const float much = c == Chest || c == Neck ? 0.8f : c == Waist ? 0.6f : c == Head ? 0.7f : c == ArmR || c == ArmL ? 0.25f : 0.0f; R[b] = follow; if (much > 0 && mean && c != Hips) R[b] = towards(k.base, f.q[c] * back(mean[c]) * k.base, much); if (c == Hips || c >= ThighR && c <= ToesR || c >= ThighL) R[b] = k.base;
        }
    }
    for (size_t b = 0; b < B; ++b) { const Rig::Bone& k = rig.bones[b]; if (k.parent < 0) P[b] = act.whole && all > 0 ? Vec3{hip.x * rig.leg, 0, hip.z * rig.leg} : k.at; else { const size_t q = size_t(k.parent); P[b] = P[q] + turn(R[q], k.joint - rig.bones[q].joint); } }
    if (act.whole && all > 0) {
        float low = 1e9f; for (int s = 0; s < 2; ++s) { const size_t a = size_t(rig.foot[s]), t = size_t(rig.toes[s]); low = std::min({low, P[a].y + turn(R[a], rig.under[s][0]).y, P[a].y + turn(R[a], rig.under[s][1]).y, P[t].y + turn(R[t], rig.under[s][2]).y}); }
        const float up = air * rig.leg - low; for (Vec3& p : P) p.y += up;
    }
    for (size_t b = 0; b < B; ++b) {
        Posed::Move& m = out.move[b]; const Rig::Bone& k = rig.bones[b]; m.q = R[b] * back(k.base); m.t = P[b] - turn(m.q, k.at);
        const Vec3 x = turn(m.q, {1, 0, 0}), y = turn(m.q, {0, 1, 0}), z = turn(m.q, {0, 0, 1}); const float n[9] = {x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z}; std::memcpy(m.m, n, sizeof n);
    }
}

void drape(const Rig& rig, const Posed& posed, std::vector<Vertex>& v);
void carry(const Rig& rig, const Posed& posed, std::vector<Vertex>& v) {
    const size_t n = std::min(v.size(), rig.ties.size()); const size_t B = posed.move.size();
    struct Pair { float r[4], d[4]; }; static thread_local std::vector<Pair> S; S.resize(B);
    for (size_t b = 0; b < B; ++b) { const Quat& q = posed.move[b].q; const Vec3& t = posed.move[b].t; S[b] = {{q.w, q.x, q.y, q.z}, {-0.5f * (t.x * q.x + t.y * q.y + t.z * q.z), 0.5f * (t.x * q.w + t.y * q.z - t.z * q.y), 0.5f * (-t.x * q.z + t.y * q.w + t.z * q.x), 0.5f * (t.x * q.y - t.y * q.x + t.z * q.w)}}; }
    for (size_t i = 0; i < n; ++i) {
        const Rig::Tie& t = rig.ties[i]; if (t.bone[0] == 255) continue; const Vec3 p = v[i].position, m = v[i].normal;
        if (t.share[0] >= 250) { const Posed::Move& k = posed.move[t.bone[0]]; const float* a = k.m; v[i].position = {a[0] * p.x + a[3] * p.y + a[6] * p.z + k.t.x, a[1] * p.x + a[4] * p.y + a[7] * p.z + k.t.y, a[2] * p.x + a[5] * p.y + a[8] * p.z + k.t.z}; v[i].normal = {a[0] * m.x + a[3] * m.y + a[6] * m.z, a[1] * m.x + a[4] * m.y + a[7] * m.z, a[2] * m.x + a[5] * m.y + a[8] * m.z}; continue; }
        // As the bodies are built: turns and slides mixed together, so a joint keeps its thickness.
        float r[4] = {}, d[4] = {}; const Pair& lead = S[t.bone[0]];
        for (int q = 0; q < 4; ++q) if (t.share[q]) { const Pair& b = S[t.bone[q]]; float k = float(t.share[q]); if (b.r[0] * lead.r[0] + b.r[1] * lead.r[1] + b.r[2] * lead.r[2] + b.r[3] * lead.r[3] < 0) k = -k; for (int c = 0; c < 4; ++c) { r[c] += b.r[c] * k; d[c] += b.d[c] * k; } }
        const float l = 1.0f / std::sqrt(std::max(1e-9f, r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3])); const float w = r[0] * l, dw = d[0] * l; const Vec3 u{r[1] * l, r[2] * l, r[3] * l}, e{d[1] * l, d[2] * l, d[3] * l};
        v[i].position = p + cross(u, cross(u, p) + p * w) * 2.0f + (e * w - u * dw + cross(u, e)) * 2.0f; v[i].normal = m + cross(u, cross(u, m) + m * w) * 2.0f;
    }
    if (!rig.hangs.empty()) drape(rig, posed, v);
}

// A skirt lies on whichever leg is in its way.
void drape(const Rig& rig, const Posed& posed, std::vector<Vertex>& v) {
    Vec3 at[2][3]; for (int s = 0; s < 2; ++s) for (int k = 0; k < 3; ++k) { const size_t b = size_t(rig.legs[s][k]); at[s][k] = turn(posed.move[b].q, rig.bones[b].at) + posed.move[b].t; }
    for (const Rig::Hang& h : rig.hangs) {
        if (h.front >= v.size() || h.back >= v.size()) continue; Vec3 p = v[h.front].position; const Vec3 n = v[h.front].normal; float most = 0;
        for (int s = 0; s < 2; ++s) for (int k = 0; k < 2; ++k) {
            const Vec3 a = at[s][k], d = at[s][k + 1] - a; const float u = clampf(dot(p - a, d) / std::max(1e-9f, d.lengthSquared()), 0, 1), r = lerpf(rig.thick[k], rig.thick[k + 1], u) + (k ? 0.30f * rig.thick[1] * std::sin(std::min(1.0f, u * 1.25f) * kPi) : 0.0f); const Vec3 off = p - (a + d * u); const float out = dot(off, n), side2 = std::max(0.0f, off.lengthSquared() - out * out);
            if (side2 < r * r) most = std::max(most, std::sqrt(r * r - side2) - out);
        }
        if (most > 0) { p += n * std::min(most, rig.leg * 0.35f); v[h.front].position = p; v[h.back].position = p; }
    }
}

Vec3 handAt(const Rig& rig, const Act& act, int side, const Vec3& built) { if (!rig.on || !act.on()) return built; static thread_local Posed p; bend(rig, act, p); const Posed::Move& m = p.move[size_t(rig.hand[side])]; return turn(m.q, built) + m.t; }

} // namespace cityscape::motion
