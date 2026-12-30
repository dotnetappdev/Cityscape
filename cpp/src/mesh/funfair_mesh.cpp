#include "mesh/funfair_mesh.h"
#include "mesh/nature.h"

#include <algorithm>
#include <cmath>

namespace cityscape::funfair {
namespace {
const Color kRed = palette::hex("D0342C"), kWhite = palette::hex("F3F0E8"), kGold = palette::hex("D9A62E"), kSteel = palette::hex("9BA3A9"), kBlue = palette::hex("2C6FB5"), kTeal = palette::hex("2A9D8F"), kDark = palette::hex("2A2E33"), kPink = palette::hex("E27AA0");
const Color kBulb = palette::hex("FFE9A8").withAlpha(0.0f);

void rod(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c, int sides = 7) {
    const Vec3 d = b - a; const float len = d.length(); if (len < 1e-4f) return;
    mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg); mb.addCylinder(Vec3{}, r, r, len, sides, c, false); mb.popMatrix();
}
// A smooth tube along a run of points, each with its own frame.
void pipe(MeshBuilder& mb, const std::vector<Vec3>& at, const std::vector<Vec3>& side, const std::vector<Vec3>& up, float r, const Color& c) {
    constexpr int n = 6; std::vector<Vec3> p, nn; std::vector<Color> col;
    for (size_t i = 0; i < at.size(); ++i) for (int k = 0; k <= n; ++k) { const float a = float(k) / n * kTwoPi; const Vec3 d = side[i] * std::cos(a) + up[i] * std::sin(a); p.push_back(at[i] + d * r); nn.push_back(d); col.push_back(c); }
    mb.addGrid(p, nn, col, n + 1);
}
void bulbs(MeshBuilder& mb, const Vec3& centre, float r, int n, float size) { for (int i = 0; i < n; ++i) { const float a = float(i) / float(n) * kTwoPi; mb.addBox(centre + Vec3{std::cos(a) * r, 0, std::sin(a) * r}, Vec3{size}, kBulb); } }
// Striped round roof, scalloped at the edge.
void tent(MeshBuilder& mb, const Vec3& at, float r, float h, const Color& a, const Color& b, int n = 16) {
    for (int i = 0; i < n; ++i) {
        const float t0 = float(i) / float(n) * kTwoPi, t1 = float(i + 1) / float(n) * kTwoPi; const Color& c = i % 2 ? a : b;
        const Vec3 p0 = at + Vec3{std::cos(t0) * r, 0, std::sin(t0) * r}, p1 = at + Vec3{std::cos(t1) * r, 0, std::sin(t1) * r}, top = at + Vec3{0, h, 0};
        mb.addTriangle(p1, p0, top, c); mb.addTriangle(p0, p1, top, palette::shade(c, -0.2f));
        const Vec3 drop{0, -0.09f, 0}; mb.addQuad(p1, p1 + drop, p0 + drop, p0, c); mb.addQuad(p0, p0 + drop, p1 + drop, p1, c);
    }
}
void stall(MeshBuilder& mb, const Vec3& at, float turn, const Color& c, Rng& rng) {
    mb.pushMatrix(); mb.translate(at); mb.rotateY(turn);
    mb.addGroundedBox({0, 0, -0.16f}, {0.62f, 0.52f, 0.04f}, palette::shade(c, -0.1f)); for (float e : {-0.3f, 0.3f}) mb.addGroundedBox({e, 0, 0}, {0.03f, 0.52f, 0.34f}, c); mb.addGroundedBox({0, 0, 0.13f}, {0.62f, 0.2f, 0.07f}, kWhite);
    for (int i = 0; i < 8; ++i) { const Color s = i % 2 ? kWhite : c; const float x = -0.315f + 0.09f * float(i); mb.addQuad({x, 0.50f, 0.30f}, {x + 0.09f, 0.50f, 0.30f}, {x + 0.09f, 0.64f, -0.18f}, {x, 0.64f, -0.18f}, s); mb.addQuad({x, 0.44f, 0.30f}, {x + 0.09f, 0.44f, 0.30f}, {x + 0.09f, 0.50f, 0.30f}, {x, 0.50f, 0.30f}, s); mb.addQuad({x, 0.64f, -0.18f}, {x + 0.09f, 0.64f, -0.18f}, {x + 0.09f, 0.50f, 0.30f}, {x, 0.50f, 0.30f}, palette::shade(s, -0.25f)); }
    for (int i = 0; i < 6; ++i) mb.addFacetedSphere({-0.24f + 0.095f * float(i), 0.25f, 0.13f}, Vec3{0.03f}, 5, 7, i % 3 == 0 ? kPink : i % 3 == 1 ? kGold : kTeal);
    for (int i = 0; i < 7; ++i) mb.addBox({-0.27f + 0.09f * float(i), 0.435f, 0.305f}, Vec3{0.018f}, kBulb);
    (void)rng; mb.popMatrix();
}
void lampPost(MeshBuilder& mb, const Vec3& at) { mb.addCylinder(at, 0.018f, 0.012f, 0.62f, 7, kDark, false); mb.addFacetedSphere(at + Vec3{0, 0.65f, 0}, Vec3{0.045f}, 6, 9, palette::hex("FFF0C8").withAlpha(0.0f)); }
void bench(MeshBuilder& mb, const Vec3& at, float turn) { mb.pushMatrix(); mb.translate(at); mb.rotateY(turn); mb.addBox({0, 0.085f, 0}, {0.3f, 0.012f, 0.08f}, palette::hex("8A6236")); mb.addBox({0, 0.14f, -0.04f}, {0.3f, 0.05f, 0.01f}, palette::hex("8A6236")); for (float e : {-0.12f, 0.12f}) mb.addGroundedBox({e, 0, 0}, {0.012f, 0.08f, 0.07f}, kDark); mb.popMatrix(); }
void rail(MeshBuilder& mb, const Vec3& a, const Vec3& b) { const Vec3 d = b - a; const int n = std::max(1, int(d.length() / 0.3f)); for (int i = 0; i <= n; ++i) mb.addGroundedBox(a + d * (float(i) / float(n)), {0.012f, 0.17f, 0.012f}, kSteel); rod(mb, a + Vec3{0, 0.165f, 0}, b + Vec3{0, 0.165f, 0}, 0.007f, kSteel, 5); rod(mb, a + Vec3{0, 0.09f, 0}, b + Vec3{0, 0.09f, 0}, 0.005f, kSteel, 5); }

Track make(bool wooden) {
    // Station, turn, lift hill along the back, the big drop, a loop, two hills
    // and home.
    std::vector<Vec3> c{{-1.4f, 0.42f, -0.35f}, {0.0f, 0.42f, -0.35f}, {1.4f, 0.42f, -0.35f}, {3.0f, 0.46f, -0.42f}, {4.5f, 0.55f, -0.95f}, {5.15f, 0.65f, -2.1f}, {5.0f, 0.75f, -3.3f}, {4.0f, 1.0f, -4.15f}, {2.6f, 2.0f, -4.35f}, {1.2f, 3.2f, -4.35f}, {0.0f, 4.2f, -4.35f},
                        {-0.8f, 4.62f, -4.35f}, {-1.6f, 4.45f, -4.33f}, {-2.6f, 2.9f, -4.3f}, {-3.6f, 1.15f, -4.2f}, {-4.55f, 0.55f, -3.85f}, {-5.2f, 0.8f, -3.0f}, {-4.9f, 1.05f, -2.2f}, {-3.9f, 0.7f, -1.9f}, {-2.6f, 0.45f, -1.95f}, {-1.5f, 0.45f, -2.05f}};
    const float r = 0.88f, cx = -0.75f, cy = 0.45f + r;
    for (int i = 1; i <= 8; ++i) { const float a = -kPi * 0.5f + float(i) / 9.0f * kTwoPi; c.push_back({cx + std::cos(a) * r * 0.95f, cy + std::sin(a) * r, -2.08f - 0.42f * float(i) / 9.0f}); }
    for (const Vec3& p : {Vec3{0.2f, 0.45f, -2.55f}, Vec3{1.2f, 0.85f, -2.75f}, Vec3{2.2f, 1.5f, -2.85f}, Vec3{3.1f, 1.1f, -2.65f}, Vec3{3.7f, 0.75f, -2.0f}, Vec3{3.2f, 0.9f, -1.35f}, Vec3{2.1f, 1.15f, -1.2f}, Vec3{0.9f, 0.7f, -1.15f}, Vec3{-0.4f, 0.85f, -1.1f}, Vec3{-1.8f, 0.6f, -1.05f}, Vec3{-3.1f, 0.5f, -1.05f}, Vec3{-3.75f, 0.45f, -0.75f}, Vec3{-3.3f, 0.42f, -0.4f}, Vec3{-2.4f, 0.42f, -0.35f}}) c.push_back(p);
    // The wooden one has no loop: it goes up half as high again and comes back over hill after hill.
    if (wooden) c = {{-1.4f, 0.42f, -0.35f}, {0.0f, 0.42f, -0.35f}, {1.4f, 0.42f, -0.35f}, {3.0f, 0.46f, -0.42f}, {4.8f, 0.55f, -0.9f}, {5.9f, 0.7f, -2.0f}, {6.2f, 0.9f, -3.5f}, {5.7f, 1.3f, -5.2f}, {4.5f, 2.2f, -6.6f}, {3.0f, 3.5f, -7.15f}, {1.6f, 4.8f, -7.25f}, {0.4f, 5.9f, -7.25f}, {-0.5f, 6.4f, -7.25f}, {-1.4f, 6.1f, -7.25f}, {-2.5f, 4.0f, -7.15f}, {-3.6f, 1.5f, -6.95f}, {-4.8f, 0.6f, -6.45f}, {-5.9f, 1.5f, -5.5f}, {-6.15f, 2.8f, -4.4f}, {-5.4f, 3.5f, -3.4f}, {-4.2f, 2.5f, -3.0f}, {-3.0f, 0.8f, -3.2f}, {-1.8f, 0.7f, -3.7f}, {-0.6f, 2.0f, -4.2f}, {0.6f, 2.9f, -4.5f}, {1.8f, 2.0f, -4.7f}, {3.0f, 0.7f, -4.7f}, {4.2f, 1.1f, -4.2f}, {4.6f, 1.6f, -3.2f}, {3.8f, 1.3f, -2.4f}, {2.4f, 0.6f, -2.2f}, {1.0f, 1.2f, -2.2f}, {-0.4f, 0.6f, -2.1f}, {-1.8f, 1.0f, -2.0f}, {-3.2f, 0.6f, -1.9f}, {-4.5f, 0.8f, -1.5f}, {-4.4f, 0.6f, -0.7f}, {-3.4f, 0.42f, -0.40f}, {-2.4f, 0.42f, -0.35f}};
    const int n = int(c.size());
    std::vector<Vec3> fine;
    for (int i = 0; i < n; ++i) {
        const Vec3 p0 = c[size_t((i + n - 1) % n)], p1 = c[size_t(i)], p2 = c[size_t((i + 1) % n)], p3 = c[size_t((i + 2) % n)];
        for (int k = 0; k < 40; ++k) { const float t = float(k) / 40.0f, t2 = t * t, t3 = t2 * t; fine.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f); }
    }
    Track out; std::vector<float> along{0.0f};
    for (size_t i = 0; i < fine.size(); ++i) along.push_back(along.back() + (fine[(i + 1) % fine.size()] - fine[i]).length());
    out.length = along.back();
    const int m = 720; out.step = out.length / float(m); out.points.resize(m);
    size_t j = 0;
    for (int i = 0; i < m; ++i) { const float d = float(i) * out.step; while (along[j + 1] < d) ++j; out.points[size_t(i)].at = lerp(fine[j], fine[(j + 1) % fine.size()], (d - along[j]) / std::max(1e-6f, along[j + 1] - along[j])); }
    const auto P = [&](int i) -> Track::Point& { return out.points[size_t(((i % m) + m) % m)]; };
    // Round off the joins between control points.
    for (int pass = 0; pass < 6; ++pass) { std::vector<Vec3> s(static_cast<size_t>(m)); for (int i = 0; i < m; ++i) s[size_t(i)] = P(i - 1).at * 0.25f + P(i).at * 0.5f + P(i + 1).at * 0.25f; for (int i = 0; i < m; ++i) P(i).at = s[size_t(i)]; }
    for (int i = 0; i < m; ++i) P(i).along = (P(i + 1).at - P(i - 1).at).normalised();
    int top = 0; for (int i = 0; i < m; ++i) if (P(i).at.y > P(top).at.y) top = i;
    int lift = top; while (P(lift).at.y > 0.8f) --lift;
    constexpr float g = 1.95f;
    float v = 0.9f; int left = m;
    for (int i = 0; i < m; ++i, --left) {
        P(i).speed = v;
        float v2 = v * v + 2.0f * g * (P(i).at.y - P(i + 1).at.y) - 0.012f * v * v * out.step * 10.0f * 0.35f;
        if (i < lift) v2 = std::max(v2, 1.25f * 1.25f);
        else if (i < top + 4) v2 = 0.85f * 0.85f;
        v = std::sqrt(std::max(0.45f * 0.45f, v2));
        const float home = float(left) * out.step;                     // brakes into the station
        v = std::min(v, std::sqrt(0.25f * 0.25f + 2.0f * 1.9f * std::max(0.0f, home - 1.0f)) + 0.28f);
        if (i < 40) v = std::min(v, 0.3f + float(i) * 0.02f);
    }
    // Riders are pressed into their seats: up is whatever gravity and the turn add up to.
    std::vector<Vec3> up(static_cast<size_t>(m));
    for (int i = 0; i < m; ++i) { const Vec3 bend = (P(i + 3).along - P(i - 3).along) / (6.0f * out.step); Vec3 u = bend * (P(i).speed * P(i).speed * 0.8f) + Vec3{0, g, 0}; u = u - P(i).along * dot(u, P(i).along); up[size_t(i)] = u.normalised(); }
    for (int pass = 0; pass < 14; ++pass) { auto s = up; for (int i = 0; i < m; ++i) s[size_t(i)] = (up[size_t((i + m - 1) % m)] + up[size_t(i)] * 2.0f + up[size_t((i + 1) % m)]).normalised(); up = s; }
    for (int i = 0; i < m; ++i) P(i).up = (up[size_t(i)] - P(i).along * dot(up[size_t(i)], P(i).along)).normalised();
    float when = 0; for (int i = 0; i < m; ++i) { P(i).when = when; when += out.step / ((P(i).speed + P(i + 1).speed) * 0.5f); }
    out.lap = when;
    return out;
}
} // namespace

const Track& track(int which) { static const Track steel = make(false), timber = make(true); return which ? timber : steel; }
Track::Point Track::at(float d) const {
    d = std::fmod(std::fmod(d, length) + length, length); const float f = d / step; const int i = int(f) % int(points.size()), j = (i + 1) % int(points.size()); const float t = f - std::floor(f);
    Point p; p.at = lerp(points[size_t(i)].at, points[size_t(j)].at, t); p.along = lerp(points[size_t(i)].along, points[size_t(j)].along, t).normalised(); p.up = lerp(points[size_t(i)].up, points[size_t(j)].up, t).normalised(); p.speed = lerpf(points[size_t(i)].speed, points[size_t(j)].speed, t);
    return p;
}
float Track::distanceAt(float s) const {
    s = clampf(s, 0.0f, lap); size_t lo = 0, hi = points.size() - 1;
    while (lo < hi) { const size_t mid = (lo + hi + 1) / 2; if (points[mid].when <= s) lo = mid; else hi = mid - 1; }
    const float next = lo + 1 < points.size() ? points[lo + 1].when : lap;
    return (float(lo) + clampf((s - points[lo].when) / std::max(1e-5f, next - points[lo].when), 0.0f, 1.0f)) * step;
}

Layout layout(bool big) {
    Layout l;
    if (big) { l.coaster = l.tower = l.slide = l.dodgems = true; l.wheel = {-3.75f, 0, 2.7f}; l.carousel = {0, 0, 1.75f}; l.swing = {4.5f, 0, 3.2f}; l.drop = {2.35f, 0, 1.3f}; l.helter = {2.6f, 0, 3.75f}; l.cars = {-1.75f, 0, 1.05f}; }
    else { l.wheelRadius = 1.25f; l.wheel = {-1.45f, 0, -1.2f}; l.carousel = {1.5f, 0, -1.0f}; l.swing = {1.55f, 0, 1.15f}; }
    return l;
}
Vec3 slideAt(float t) { const float a = 0.6f + t * kTwoPi * 2.6f, r = 0.36f + 0.3f * t; return {std::cos(a) * r, lerpf(1.55f, 0.07f, t), std::sin(a) * r}; }

void park(MeshBuilder& mb, const Vec3& plot, bool big, Rng& rng, bool wooden) {
    // The rides and the gate stand towards the front, and the wooden coaster has the rest.
    const Vec3 f = wooden ? Vec3{plot.x, plot.y, 10.0f} : plot; const float back = plot.z * 0.5f + (wooden ? kFront : 0.0f); if (wooden) { mb.pushMatrix(); mb.translate({0, 0, kFront}); } struct Undo { MeshBuilder& b; bool on; ~Undo() { if (on) b.popMatrix(); } } undo{mb, wooden}; const Color rib = wooden ? palette::hex("A5713A") : kRed, leg = wooden ? palette::hex("B98A54") : kWhite;
    const Layout l = layout(big);
    mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.02f, wooden ? -kFront : 0.0f}, f.x, plot.z, palette::hex("6F8A4A")); mb.popSurface();
    const Color paving = palette::hex("C9B797");
    mb.pushSurface(surfaces::Paving);
    if (big) { mb.addFlatQuad({0, 0.026f, 2.45f}, f.x - 0.5f, 4.7f, paving); mb.addFlatQuad({0, 0.026f, 0.1f}, 3.4f, 0.5f, paving); } else mb.addFlatQuad({0, 0.026f, 0.1f}, f.x - 0.3f, f.z - 0.4f, paving);
    mb.popSurface();
    mb.pushSurface(surfaces::Paint);

    if (l.coaster) {
        const Track& t = track(wooden); const int m = int(t.points.size());
        std::vector<Vec3> left, right, spine, side, up;
        for (int i = 0; i <= m; i += 2) { const auto& p = t.points[size_t(i % m)]; const Vec3 s = cross(p.up, p.along).normalised(); left.push_back(p.at - s * 0.06f); right.push_back(p.at + s * 0.06f); spine.push_back(p.at - p.up * 0.085f); side.push_back(s); up.push_back(p.up); }
        pipe(mb, left, side, up, 0.012f, kWhite); pipe(mb, right, side, up, 0.012f, kWhite); pipe(mb, spine, side, up, wooden ? 0.034f : 0.026f, rib);
        for (int i = 0; i < m; i += 5) { const auto& p = t.points[size_t(i)]; const Vec3 s = cross(p.up, p.along).normalised(); const Vec3 mid = p.at - p.up * 0.07f; rod(mb, p.at - s * 0.06f, mid, wooden ? 0.012f : 0.007f, rib, 4); rod(mb, p.at + s * 0.06f, mid, wooden ? 0.012f : 0.007f, rib, 4); }
        // Legs, wherever nothing else runs underneath.
        if (wooden) for (int i = 4; i < m; i += 8) {
            // Timber trestles: two posts to a frame, a rail every so often, and braces across.
            const auto& p = t.points[size_t(i)]; const float high = p.at.y - 0.12f; if (high < 0.25f || (p.at.z > -0.9f && std::fabs(p.at.x) < 2.4f)) continue; const Vec3 s = cross(Vec3{0, 1, 0}, p.along).normalised(); bool clear = true; for (int k = 0; k < m && clear; ++k) { const Vec3& o = t.points[size_t(k)].at; const float dx = o.x - p.at.x, dz = o.z - p.at.z; clear = !(dx * dx + dz * dz < 0.09f && o.y < p.at.y - 0.25f); } if (!clear) continue;
            const float spread = 0.09f + high * 0.05f; const auto foot = [&](float e, float y) { return Vec3{p.at.x, y, p.at.z} + s * (e * lerpf(spread, 0.09f, y / std::max(0.1f, high))); }; for (float e : {-1.0f, 1.0f}) rod(mb, foot(e, 0.02f), foot(e, high), 0.018f, leg, 5); int n = 0; for (float y = 0.45f; y < high; y += 0.55f, ++n) { rod(mb, foot(-1, y), foot(1, y), 0.011f, leg, 4); rod(mb, foot(n % 2 ? -1.0f : 1.0f, y - 0.5f < 0.02f ? 0.02f : y - 0.5f), foot(n % 2 ? 1.0f : -1.0f, y), 0.009f, leg, 4); }
            const auto& q = t.points[size_t((i + 8) % m)]; if (q.at.y > 0.7f) for (float y = 0.45f; y < std::min(high, q.at.y - 0.12f); y += 1.1f) rod(mb, {p.at.x, y, p.at.z}, {q.at.x, y, q.at.z}, 0.010f, leg, 4);
        } else for (int i = 6; i < m; i += 22) {
            const auto& p = t.points[size_t(i)]; if (p.up.y < 0.45f || p.at.y < 0.35f) continue;
            const Vec3 head = p.at - p.up * 0.1f; bool clear = true;
            for (int k = 0; k < m && clear; ++k) { const Vec3& o = t.points[size_t(k)].at; const float dx = o.x - head.x, dz = o.z - head.z; clear = !(dx * dx + dz * dz < 0.05f && o.y < head.y - 0.12f); }
            if (!clear) continue;
            rod(mb, {head.x, 0.02f, head.z}, head, head.y > 2.0f ? 0.045f : 0.03f, kWhite, 9); mb.addCylinder({head.x, 0.02f, head.z}, 0.08f, 0.08f, 0.04f, 10, kSteel, true);
            if (head.y > 1.6f) for (float e : {-1.0f, 1.0f}) { const Vec3 s = cross(Vec3{0, 1, 0}, p.along).normalised(); rod(mb, Vec3{head.x, 0.02f, head.z} + s * (e * head.y * 0.17f), Vec3{head.x, head.y * 0.78f, head.z}, 0.028f, kWhite, 7); }
        }
        // The loop hangs from two tall masts.
        if (!wooden) for (float e : {-1.0f, 1.0f}) { rod(mb, {-0.75f + e * 1.2f, 0.02f, -2.3f}, {-0.75f + e * 0.95f, 1.35f, -2.28f}, 0.04f, kWhite, 9); }
        // Station: platform, steps, posts and a bright roof.
        mb.addGroundedBox({0, 0.02f, -0.08f}, {3.3f, 0.36f, 0.32f}, palette::hex("8D8A84")); mb.addGroundedBox({0, 0.02f, -0.66f}, {3.3f, 0.36f, 0.3f}, palette::hex("8D8A84"));
        for (int i = 0; i < 4; ++i) mb.addGroundedBox({1.2f, 0.02f, 0.13f + 0.07f * float(i)}, {0.5f, 0.3f - 0.075f * float(i), 0.08f}, palette::hex("A5A29B"));
        for (int i = 0; i < 5; ++i) for (float z : {0.04f, -0.78f}) mb.addGroundedBox({-1.55f + 0.775f * float(i), 0.38f, z}, {0.035f, 0.75f, 0.035f}, kWhite);
        mb.addGableRoof({0, 1.13f, -0.37f}, {3.5f, 0, 1.05f}, 0.32f, kRed, false, 0.12f); for (int i = 0; i < 18; ++i) mb.addBox({-1.7f + 0.2f * float(i), 1.14f, 0.18f}, Vec3{0.022f}, kBulb);
        mb.addBox({0, 1.5f, 0.12f}, {1.5f, 0.3f, 0.05f}, kDark); mb.addBox({0, 1.5f, 0.15f}, {1.4f, 0.2f, 0.01f}, palette::hex("FFB52E").withAlpha(0.05f));
    }
    // Big wheel: two A-frames and a boarding deck.
    {
        const float h = hub(l), r = l.wheelRadius;
        for (float z : {-0.32f, 0.32f}) { for (float e : {-1.0f, 1.0f}) rod(mb, l.wheel + Vec3{e * r * 0.52f, 0.02f, z * 1.5f}, l.wheel + Vec3{0, h, z}, 0.05f, kWhite, 9); mb.addFacetedSphere(l.wheel + Vec3{0, h, z}, Vec3{0.11f}, 7, 12, kRed); }
        rod(mb, l.wheel + Vec3{0, h, -0.34f}, l.wheel + Vec3{0, h, 0.34f}, 0.05f, kSteel, 10);
        mb.addGroundedBox(l.wheel + Vec3{0, 0.02f, 0}, {1.0f, 0.16f, 0.9f}, palette::hex("8D8A84")); rail(mb, l.wheel + Vec3{-0.5f, 0.17f, 0.45f}, l.wheel + Vec3{0.15f, 0.17f, 0.45f});
    }
    // Carousel floor and centre.
    mb.addCylinder(l.carousel + Vec3{0, 0.02f, 0}, 1.02f, 1.02f, 0.06f, 32, palette::hex("7A3E2B"), true);
    // Swing mast.
    mb.addCylinder(l.swing + Vec3{0, 0.02f, 0}, 0.42f, 0.36f, 0.12f, 20, kTeal, true); mb.addCylinder(l.swing + Vec3{0, 0.1f, 0}, 0.13f, 0.09f, 1.75f, 14, kWhite, false);
    if (l.tower) {
        const Vec3 at = l.drop; const float e = 0.13f;
        mb.addCylinder(at + Vec3{0, 0.02f, 0}, 0.62f, 0.6f, 0.09f, 24, palette::hex("8D8A84"), true);
        for (float x : {-e, e}) for (float z : {-e, e}) mb.addGroundedBox(at + Vec3{x, 0.1f, z}, {0.04f, kDropHeight, 0.04f}, kBlue);
        for (int i = 0; i < 17; ++i) { const float y = 0.2f + 0.25f * float(i); for (float s : {-e, e}) { rod(mb, at + Vec3{-e, y, s}, at + Vec3{e, y + 0.25f, s}, 0.011f, kWhite, 4); rod(mb, at + Vec3{s, y, e}, at + Vec3{s, y + 0.25f, -e}, 0.011f, kWhite, 4); } for (float s : {-1.0f, 1.0f}) mb.addBox(at + Vec3{s * (e + 0.02f), y, s * (e + 0.02f)}, Vec3{0.026f}, kBulb); }
        mb.addCylinder(at + Vec3{0, kDropHeight + 0.08f, 0}, 0.3f, 0.22f, 0.16f, 16, kRed, true); mb.addFacetedSphere(at + Vec3{0, kDropHeight + 0.36f, 0}, Vec3{0.11f}, 7, 12, kGold); 
    }
    if (l.slide) {
        const Vec3 at = l.helter;
        for (int i = 0; i < 8; ++i) mb.addCylinder(at + Vec3{0, 0.02f + 0.2f * float(i), 0}, 0.42f - 0.026f * float(i), 0.394f - 0.026f * float(i), 0.2f, 20, i % 2 ? kWhite : kRed, false);
        for (int i = 0; i < 6; ++i) { const float a = float(i) / 6.0f * kTwoPi; mb.addGroundedBox(at + Vec3{std::cos(a) * 0.19f, 1.62f, std::sin(a) * 0.19f}, {0.02f, 0.28f, 0.02f}, kWhite); }
        tent(mb, at + Vec3{0, 1.92f, 0}, 0.3f, 0.34f, kRed, kWhite, 12); bulbs(mb, at + Vec3{0, 1.9f, 0}, 0.3f, 12, 0.02f);
        for (int i = 0; i < 78; ++i) { const Vec3 a = slideAt(float(i) / 78.0f), b = slideAt(float(i + 1) / 78.0f); const Vec3 oa = Vec3{a.x, 0, a.z}.normalised() * 0.085f, ob = Vec3{b.x, 0, b.z}.normalised() * 0.085f, lip{0, 0.05f, 0}; const Color c = kGold; mb.addQuad(at + a - oa, at + a + oa, at + b + ob, at + b - ob, c); mb.addQuad(at + a - oa, at + b - ob, at + b + ob, at + a + oa, palette::shade(c, -0.2f)); mb.addQuad(at + a + oa, at + a + oa + lip, at + b + ob + lip, at + b + ob, kRed); mb.addQuad(at + a + oa, at + b + ob, at + b + ob + lip, at + a + oa + lip, kRed); }
    }
    if (l.dodgems) {
        const Vec3 at = l.cars;
        mb.addGroundedBox(at + Vec3{0, 0.02f, 0}, {1.36f, 0.05f, 1.1f}, palette::hex("4A4F55")); for (float x : {-0.66f, 0.66f}) for (float z : {-0.53f, 0.53f}) mb.addGroundedBox(at + Vec3{x, 0.02f, z}, {0.045f, 0.72f, 0.045f}, kGold);
        mb.addBox(at + Vec3{0, 0.77f, 0}, {1.46f, 0.08f, 1.2f}, kBlue); mb.addBox(at + Vec3{0, 0.9f, 0.58f}, {0.9f, 0.2f, 0.04f}, kPink); mb.addBox(at + Vec3{0, 0.9f, 0.603f}, {0.8f, 0.12f, 0.01f}, palette::hex("FFF1C0").withAlpha(0.02f)); for (int i = 0; i < 12; ++i) mb.addBox(at + Vec3{-0.68f + 0.124f * float(i), 0.77f, 0.61f}, Vec3{0.022f}, kBulb);
    }
    // Gate, booths, stalls and somewhere to sit.
    const float gz = f.z * 0.5f - 0.08f, gx = big ? 0.95f : 0.7f;
    for (float e : {-1.0f, 1.0f}) { mb.addGroundedBox({e * gx, 0.02f, gz}, {0.22f, 0.95f, 0.22f}, kRed); tent(mb, {e * gx, 1.02f, gz}, 0.2f, 0.32f, kWhite, kRed, 10); mb.addFacetedSphere({e * gx, 1.37f, gz}, Vec3{0.03f}, 5, 8, kGold); if (big) { mb.addGroundedBox({e * 0.42f, 0.02f, gz - 0.3f}, {0.26f, 0.42f, 0.24f}, kTeal); mb.addBox({e * 0.42f, 0.47f, gz - 0.3f}, {0.32f, 0.05f, 0.3f}, kWhite); } }
    { std::vector<Vec3> arch, s, u; for (int i = 0; i <= 18; ++i) { const float a = kPi * float(i) / 18.0f; arch.push_back({std::cos(a) * gx, 0.86f + std::sin(a) * 0.5f, gz}); s.push_back({0, 0, 1}); u.push_back({std::cos(a), std::sin(a), 0}); if (i % 1 == 0) mb.addBox({std::cos(a) * gx, 0.9f + std::sin(a) * 0.52f, gz + 0.05f}, Vec3{0.026f}, kBulb); } pipe(mb, arch, s, u, 0.045f, kBlue); }
    mb.addBox({0, 1.12f, gz}, {gx * 1.35f, 0.24f, 0.05f}, kDark); mb.addBox({0, 1.12f, gz + 0.03f}, {gx * 1.25f, 0.16f, 0.01f}, palette::hex("FF7FB0").withAlpha(0.03f));
    const Color paints[] = {kRed, kBlue, kTeal, kPink, kGold};
    if (big) { for (int i = 0; i < 3; ++i) stall(mb, {-2.0f - 0.0f * float(i), 0.03f, 2.35f + 0.78f * float(i)}, 90.0f, paints[i], rng); for (int i = 0; i < 2; ++i) stall(mb, {1.65f + 0.0f * float(i), 0.03f, 2.75f + 0.8f * float(i)}, -90.0f, paints[3 + i], rng); for (float x : {-1.35f, 1.2f}) for (float z : {0.62f, 2.9f, 4.1f}) lampPost(mb, {x, 0.02f, z}); bench(mb, {-0.9f, 0.03f, 3.35f}, 90); bench(mb, {0.95f, 0.03f, 3.35f}, -90); bench(mb, {4.5f, 0.03f, 1.35f}, 0); }
    else { stall(mb, {-2.3f, 0.03f, 1.0f}, 90, kRed, rng); stall(mb, {-1.2f, 0.03f, 1.75f}, 180, kBlue, rng); for (float x : {-0.6f, 0.5f}) lampPost(mb, {x, 0.02f, 0.6f}); }
    mb.popSurface();
    if (big && !wooden) for (const Vec3& p : {Vec3{-5.4f, 0.02f, 0.4f}, Vec3{5.45f, 0.02f, 0.4f}, Vec3{5.5f, 0.02f, 1.6f}, Vec3{-5.45f, 0.02f, 4.6f}, Vec3{5.5f, 0.02f, 4.6f}, Vec3{-2.9f, 0.02f, -3.1f}, Vec3{1.5f, 0.02f, -3.7f}, Vec3{4.45f, 0.02f, -2.6f}}) { mb.addCylinder(p, 0.035f, 0.025f, 0.45f, 7, palette::hex("6B4F38"), false); nature::foliage(mb, p + Vec3{0, 0.68f, 0}, {0.32f, 0.36f, 0.32f}, palette::hex("4E8A3E"), rng, 26, true); }
    const float x = f.x * 0.5f - 0.05f, z = f.z * 0.5f - 0.05f;
    const float zb = back - 0.05f; rail(mb, {-x, 0.02f, -zb}, {x, 0.02f, -zb}); rail(mb, {-x, 0.02f, -zb}, {-x, 0.02f, z}); rail(mb, {x, 0.02f, -zb}, {x, 0.02f, z}); rail(mb, {-x, 0.02f, z}, {-gx - 0.12f, 0.02f, z}); rail(mb, {gx + 0.12f, 0.02f, z}, {x, 0.02f, z});
}

void coasterCar(MeshBuilder& mb, bool front) {
    mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.035f, 0}, {0.17f, 0.035f, 0.25f}, kBlue); for (float e : {-0.085f, 0.085f}) { mb.addBox({e, 0.065f, -0.01f}, {0.012f, 0.05f, 0.22f}, kBlue); mb.addBox({e, 0.082f, -0.01f}, {0.016f, 0.012f, 0.22f}, kGold); }
    mb.addBox({0, 0.115f, -0.085f}, {0.165f, 0.13f, 0.025f}, kDark); mb.addBox({0, 0.075f, 0.112f}, {0.17f, 0.06f, 0.02f}, kBlue); mb.addBox({0, 0.095f, 0.05f}, {0.15f, 0.012f, 0.012f}, kSteel);
    if (front) { mb.addFacetedSphere({0, 0.055f, 0.13f}, {0.085f, 0.045f, 0.1f}, 8, 14, kRed); for (float e : {-0.045f, 0.045f}) mb.addFacetedSphere({e, 0.075f, 0.205f}, Vec3{0.014f}, 5, 7, palette::hex("FFF4D0").withAlpha(0.0f)); }
    for (float x : {-0.062f, 0.062f}) for (float z : {-0.09f, 0.09f}) mb.addBox({x, 0.01f, z}, {0.018f, 0.024f, 0.04f}, kDark);
    mb.popSurface();
}
void wheelFrame(MeshBuilder& mb, float r) {
    mb.pushSurface(surfaces::Paint);
    for (float z : {-0.2f, 0.2f}) {
        for (float q : {1.0f, 0.62f}) { std::vector<Vec3> p, s, u; for (int i = 0; i <= 48; ++i) { const float a = float(i) / 48.0f * kTwoPi; p.push_back({std::cos(a) * r * q, std::sin(a) * r * q, z}); s.push_back({0, 0, 1}); u.push_back({std::cos(a), std::sin(a), 0}); } pipe(mb, p, s, u, q > 0.9f ? 0.022f : 0.014f, kWhite); }
        for (int i = 0; i < 16; ++i) { const float a = float(i) / 16.0f * kTwoPi; const Vec3 e{std::cos(a) * r, std::sin(a) * r, z}; rod(mb, {0, 0, z * 1.1f}, e, 0.011f, i % 2 ? kRed : kWhite, 5); for (float q : {0.4f, 0.7f, 1.0f}) mb.addBox({e.x * q, e.y * q, z * 1.13f}, Vec3{0.024f}, kBulb); const float b = a + kTwoPi / 32.0f; mb.addBox({std::cos(b) * r, std::sin(b) * r, z * 1.13f}, Vec3{0.024f}, kBulb); }
    }
    for (int i = 0; i < 16; ++i) { const float a = float(i) / 16.0f * kTwoPi; rod(mb, {std::cos(a) * r, std::sin(a) * r, -0.2f}, {std::cos(a) * r, std::sin(a) * r, 0.2f}, 0.012f, kSteel, 5); }
    mb.popSurface();
}
void gondola(MeshBuilder& mb, const Color& c) {
    // Hangs from the origin; its floor is 0.33 below.
    mb.pushSurface(surfaces::Paint);
    mb.addCylinder({0, -0.33f, 0}, 0.13f, 0.155f, 0.13f, 14, c, false); mb.addCylinder({0, -0.33f, 0}, 0.13f, 0.13f, 0.012f, 14, palette::shade(c, -0.1f), true); mb.addCylinder({0, -0.21f, 0}, 0.16f, 0.16f, 0.014f, 14, kWhite, false);
    for (int i = 0; i < 4; ++i) { const float a = (float(i) + 0.5f) * kPi * 0.5f; rod(mb, {std::cos(a) * 0.145f, -0.2f, std::sin(a) * 0.145f}, {std::cos(a) * 0.12f, -0.01f, std::sin(a) * 0.12f}, 0.006f, kSteel, 4); }
    mb.addCylinder({0, -0.02f, 0}, 0.175f, 0.02f, 0.075f, 14, c, false); mb.addCylinder({0, -0.021f, 0}, 0.02f, 0.175f, 0.002f, 14, palette::shade(c, -0.2f), false);
    mb.popSurface();
}
void carouselTop(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    mb.addCylinder({0, 0.08f, 0}, 0.97f, 0.97f, 0.03f, 32, palette::hex("B98A55"), true); mb.addCylinder({0, 0.1f, 0}, 0.24f, 0.24f, 0.86f, 16, kWhite, false);
    for (int i = 0; i < 8; ++i) { const float a = float(i) / 8.0f * kTwoPi; mb.addBox({std::cos(a) * 0.245f, 0.52f, std::sin(a) * 0.245f}, {0.07f, 0.3f, 0.07f}, i % 2 ? kGold : palette::hex("9FC4D8")); }
    tent(mb, {0, 0.98f, 0}, 1.08f, 0.48f, kRed, kWhite, 20); bulbs(mb, {0, 0.93f, 0}, 1.09f, 30, 0.026f); mb.addFacetedSphere({0, 1.5f, 0}, {0.05f, 0.07f, 0.05f}, 6, 10, kGold);
    for (int i = 0; i < 12; ++i) { const float a = float(i) / 12.0f * kTwoPi, r = i % 2 ? 0.56f : 0.82f; rod(mb, {std::cos(a) * r, 0.1f, std::sin(a) * r}, {std::cos(a) * r, 1.04f, std::sin(a) * r}, 0.007f, kGold, 5); }
    mb.popSurface();
}
void horse(MeshBuilder& mb, const Color& c, const Color& saddle) {
    // Its back is at y=0, facing +Z.
    mb.pushSurface(surfaces::Paint);
    mb.addFacetedSphere({0, -0.05f, 0}, {0.042f, 0.052f, 0.105f}, 7, 12, c); mb.addFacetedSphere({0, 0.02f, 0.105f}, {0.024f, 0.068f, 0.034f}, 6, 9, c); mb.addFacetedSphere({0, 0.075f, 0.14f}, {0.02f, 0.024f, 0.046f}, 6, 9, c); mb.addBox({0, 0.045f, 0.082f}, {0.01f, 0.1f, 0.022f}, kDark);
    for (int i = 0; i < 4; ++i) { const float x = i % 2 ? 0.026f : -0.026f, z = i < 2 ? 0.07f : -0.07f, k = i % 3 == 0 ? 0.04f : -0.025f; rod(mb, {x, -0.07f, z}, {x, -0.13f, z + k}, 0.012f, c, 6); rod(mb, {x, -0.13f, z + k}, {x, -0.18f, z - k * 0.5f}, 0.008f, c, 6); }
    rod(mb, {0, -0.04f, -0.1f}, {0, -0.12f, -0.145f}, 0.013f, kDark, 6); mb.addFacetedSphere({0, -0.012f, -0.005f}, {0.04f, 0.022f, 0.045f}, 5, 9, saddle); mb.addBox({0, -0.05f, 0}, {0.088f, 0.05f, 0.05f}, saddle);
    mb.popSurface();
}
void dropRing(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    mb.addCylinder({0, 0.06f, 0}, 0.25f, 0.25f, 0.24f, 16, kRed, true); mb.addCylinder({0, 0.0f, 0}, 0.37f, 0.37f, 0.03f, 20, kDark, true);
    for (int i = 0; i < 8; ++i) { const float a = float(i) / 8.0f * kTwoPi; mb.pushMatrix(); mb.rotateY(a * kRad2Deg); mb.addBox({0, 0.17f, 0.265f}, {0.13f, 0.27f, 0.03f}, kGold); mb.addBox({0, 0.045f, 0.33f}, {0.13f, 0.03f, 0.13f}, kDark); mb.addBox({0, 0.31f, 0.265f}, Vec3{0.03f}, kBulb); mb.popMatrix(); }
    mb.popSurface();
}
void swingTop(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    tent(mb, {0, 0, 0}, 0.78f, 0.3f, kTeal, kWhite, 16); mb.addCylinder({0, -0.1f, 0}, 0.2f, 0.74f, 0.1f, 20, kGold, false); bulbs(mb, {0, -0.03f, 0}, 0.79f, 20, 0.024f); mb.addFacetedSphere({0, 0.33f, 0}, Vec3{0.06f}, 6, 10, kGold);
    mb.popSurface();
}
void chair(MeshBuilder& mb) {
    // Hangs from the origin on chains; the seat is 0.95 below. Faces +Z.
    mb.pushSurface(surfaces::Paint);
    for (float x : {-0.05f, 0.05f}) for (float z : {-0.035f, 0.04f}) rod(mb, {0, 0, 0}, {x, -0.86f, z}, 0.0028f, kSteel, 4);
    mb.addBox({0, -0.95f, 0.005f}, {0.105f, 0.012f, 0.09f}, kRed); mb.addBox({0, -0.89f, -0.04f}, {0.105f, 0.1f, 0.01f}, kRed); mb.addBox({0, -0.87f, 0.045f}, {0.1f, 0.008f, 0.008f}, kSteel);
    mb.popSurface();
}
void dodgem(MeshBuilder& mb, const Color& c) {
    mb.pushSurface(surfaces::Paint);
    mb.addCylinder({0, 0.012f, 0}, 0.1f, 0.1f, 0.03f, 16, kDark, true); mb.addFacetedSphere({0, 0.05f, 0.045f}, {0.075f, 0.045f, 0.062f}, 7, 12, c); mb.addBox({0, 0.05f, -0.03f}, {0.13f, 0.045f, 0.09f}, c); mb.addBox({0, 0.09f, -0.075f}, {0.12f, 0.08f, 0.02f}, c); rod(mb, {0, 0.05f, -0.088f}, {0, 0.7f, -0.088f}, 0.004f, kSteel, 4);
    for (float e : {-0.03f, 0.03f}) mb.addFacetedSphere({e, 0.06f, 0.1f}, Vec3{0.011f}, 5, 7, palette::hex("FFF4D0").withAlpha(0.0f));
    mb.popSurface();
}

} // namespace cityscape::funfair
