#include "mesh/skyline.h"
#include "mesh/nature.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace cityscape::skyline {
namespace {

// Going round the building, x towards z.
using Outline = std::vector<Vec3>;
using Lid     = std::function<float(const Vec3&)>;      // how high the walls may go at a point

struct Look {
    Color   glass, frame, edge;
    Surface edgeSkin = surfaces::Paint;
    float   edgeShare = 0.26f;      // how much of a storey is slab and sill
    float   fin = 0.03f, proud = 0.03f;
    int     finEvery = 1;
};

Outline rounded(float hx, float hz, float r, float pane) {
    Outline o; r = std::min(r, std::min(hx, hz) * 0.98f); const int bend = r < pane * 0.4f ? 1 : std::max(2, int(r * 1.57f / pane + 0.5f));
    const Vec3 mid[4] = {{hx - r, 0, hz - r}, {-hx + r, 0, hz - r}, {-hx + r, 0, -hz + r}, {hx - r, 0, -hz + r}};
    for (int c = 0; c < 4; ++c) {
        for (int i = 0; i <= bend; ++i) { const float a = (float(c) + float(i) / float(bend)) * kPi * 0.5f; o.push_back(mid[c] + Vec3{std::cos(a) * r, 0, std::sin(a) * r}); }
        const float a = float(c + 1) * kPi * 0.5f; const Vec3 from = o.back(), to = mid[(c + 1) % 4] + Vec3{std::cos(a) * r, 0, std::sin(a) * r}; const int n = std::max(1, int((to - from).length() / pane + 0.5f));
        for (int i = 1; i < n; ++i) o.push_back(lerp(from, to, float(i) / float(n)));
    }
    return o;
}
Outline oval(float hx, float hz, int n) { Outline o; for (int i = 0; i < n; ++i) { const float a = float(i) / float(n) * kTwoPi; o.push_back({std::cos(a) * hx, 0, std::sin(a) * hz}); } return o; }
// Two arcs meeting in a sharp edge at either end.
Outline lens(float hx, float front, float back, int n) {
    Outline o; for (int i = 0; i < n; ++i) { const float x = std::cos(float(i) / float(n) * kPi); o.push_back({x * hx, 0, front * (1 - x * x)}); }
    for (int i = 0; i < n; ++i) { const float x = -std::cos(float(i) / float(n) * kPi); o.push_back({x * hx, 0, -back * (1 - x * x)}); } return o;
}
Outline moved(Outline o, float size, float turn, const Vec3& by = {}) { const float c = std::cos(turn) * size, s = std::sin(turn) * size; for (Vec3& p : o) p = {p.x * c - p.z * s + by.x, 0, p.x * s + p.z * c + by.z}; return o; }
Vec3 centre(const Outline& o) { Vec3 c; for (const Vec3& p : o) c += p; return c * (1.0f / float(o.size())); }
Vec3 outOf(const Outline& o, size_t k) { const size_t n = o.size(); const Vec3 d = o[(k + 1) % n] - o[(k + n - 1) % n]; return Vec3{d.z, 0, -d.x}.normalised(); }
float at(const Lid& lid, const Vec3& p, float y) { return lid ? std::min(y, lid(p)) : y; }

void rod(MeshBuilder& mb, const Vec3& a, const Vec3& b, float ra, float rb, const Color& c, int sides = 6) {
    const Vec3 d = b - a; const float n = d.length(); if (n < 1e-4f) return;
    mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / n, -1, 1)) * kRad2Deg); mb.addCylinder({}, ra, rb, n, sides, c, true); mb.popMatrix();
}
void hoop(MeshBuilder& mb, const Outline& o, float y, float r, const Color& c) { for (size_t k = 0; k < o.size(); ++k) { Vec3 a = o[k], b = o[(k + 1) % o.size()]; a.y = b.y = y; rod(mb, a, b, r, r, c, 5); } }

// One storey of wall between two outlines.
void storey(MeshBuilder& mb, const Outline& low, const Outline& high, float y, float h, const Look& k, Rng& rng, const Lid& lid = {}, bool lobby = false) {
    const size_t n = low.size(); const float s = h * (lobby ? 0.06f : k.edgeShare);
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n; const Vec3 p0 = low[i], p1 = low[j], q0 = high[i], q1 = high[j]; if ((p1 - p0).lengthSquared() < 1e-6f && (q1 - q0).lengthSquared() < 1e-6f) continue;
        const auto P = [&](const Vec3& a, const Vec3& b, float t) { Vec3 v = lerp(a, b, t); v.y = at(lid, v, y + h * t); return v; }; const float m = s / h;
        const Vec3 a0 = P(p0, q0, 0), a1 = P(p1, q1, 0), m0 = P(p0, q0, m), m1 = P(p1, q1, m), t0 = P(p0, q0, 1), t1 = P(p1, q1, 1); if (t0.y - a0.y < 1e-4f && t1.y - a1.y < 1e-4f) continue;
        const Vec3 o0 = outOf(low, i) * k.proud, o1 = outOf(low, j) * k.proud;
        mb.pushSurface(surfaces::Glass); const float tint = lobby ? 0.0f : rng.range(-0.11f, 0.09f); const Color pane = tint < 0 ? palette::shade(k.glass, -tint) : palette::tint(k.glass, tint); mb.addQuad(m1, m0, t0, t1, pane.withAlpha(lobby ? 0.06f : 0.30f + 0.66f * rng.range(0.0f, 1.0f))); mb.popSurface();
        mb.pushSurface(k.edgeSkin); mb.addQuad(a1 + o1, a0 + o0, m0 + o0, m1 + o1, k.edge); mb.addQuad(m1 + o1, m0 + o0, m0, m1, k.edge); mb.addQuad(a1, a0, a0 + o0, a1 + o1, k.edge); mb.popSurface();
        if (k.fin > 0 && i % size_t(k.finEvery) == 0) {
            const Vec3 out = outOf(low, i), side = Vec3{-out.z, 0, out.x} * (k.fin * 0.5f), f = out * (k.proud + k.fin * 0.6f); mb.pushSurface(k.edgeSkin);
            mb.addQuad(a0 + f + side, a0 + f - side, t0 + f - side, t0 + f + side, k.frame); mb.addQuad(a0 + side, a0 + f + side, t0 + f + side, t0 + side, k.frame); mb.addQuad(a0 + f - side, a0 - side, t0 - side, t0 + f - side, k.frame); mb.popSurface();
        }
    }
}
// A flat plate, its edge `thick` deep, seen from above and below.
void plate(MeshBuilder& mb, const Outline& o, float y, float thick, const Color& c, const Surface& skin = surfaces::Paint, const Lid& lid = {}, bool under = true) {
    const Vec3 m = centre(o); const auto P = [&](const Vec3& p, float up) { Vec3 v = p; v.y = at(lid, v, y + up); return v; }; mb.pushSurface(skin);
    for (size_t i = 0; i < o.size(); ++i) { const Vec3 &p = o[i], &q = o[(i + 1) % o.size()]; mb.addTriangle(P(m, thick), P(q, thick), P(p, thick), c); if (thick > 0) mb.addQuad(P(q, 0), P(p, 0), P(p, thick), P(q, thick), c); if (under) mb.addTriangle(P(m, 0), P(p, 0), P(q, 0), c); } mb.popSurface();
}
// A roof with a wall round it, and what keeps a building going standing on it.
void deck(MeshBuilder& mb, const Outline& o, float y, float unit, const Look& k, Rng& rng, bool plant = true) {
    plate(mb, moved(o, 1.0f, 0.0f), y, 0.0f, palette::hex("74736E"), surfaces::Felt, {}, false); mb.pushSurface(k.edgeSkin); const Vec3 m = centre(o);
    for (size_t i = 0; i < o.size(); ++i) { const Vec3 p = o[i] + outOf(o, i) * k.proud, q = o[(i + 1) % o.size()] + outOf(o, (i + 1) % o.size()) * k.proud, up{0, unit * 0.32f, 0}, b{0, y, 0}, pi = lerp(p, m, 0.05f), qi = lerp(q, m, 0.05f); mb.addQuad(q + b, p + b, p + b + up, q + b + up, k.edge); mb.addQuad(q + b + up, p + b + up, pi + b + up, qi + b + up, k.edge); mb.addQuad(pi + b, qi + b, qi + b + up, pi + b + up, k.edge); } mb.popSurface();
    if (!plant) return; float r = 1e9f; for (const Vec3& p : o) r = std::min(r, (p - m).length());
    mb.pushSurface(surfaces::Metal); mb.addGroundedBox({m.x, y, m.z}, {r * 0.8f, unit * 0.62f, r * 0.55f}, palette::hex("9EA4A8")); for (int i = 0; i < 4; ++i) { const float a = 0.7f + float(i) * 1.57f; mb.addGroundedBox({m.x + std::cos(a) * r * 0.62f, y, m.z + std::sin(a) * r * 0.62f}, {r * 0.2f, unit * 0.3f, r * 0.2f}, palette::hex("B8BDBF")); mb.addCylinder({m.x + std::cos(a) * r * 0.62f, y + unit * 0.3f, m.z + std::sin(a) * r * 0.62f}, r * 0.07f, r * 0.07f, unit * 0.06f, 9, palette::hex("4A4E52"), true); } mb.popSurface();
}
void needle(MeshBuilder& mb, const Vec3& at, float h, float r, const Color& c, bool lamp = true) { mb.pushSurface(surfaces::Metal); mb.addCylinder(at, r, r * 0.55f, h * 0.55f, 9, c, false); mb.addCylinder(at + Vec3{0, h * 0.55f, 0}, r * 0.45f, r * 0.1f, h * 0.45f, 7, c, true); mb.popSurface(); if (lamp) mb.addFacetedSphere(at + Vec3{0, h, 0}, Vec3{r * 0.55f}, 5, 7, palette::hex("FF4B3A").withAlpha(0.0f)); }
void bush(MeshBuilder& mb, const Vec3& at, float r, Rng& rng) { const Color greens[] = {palette::hex("4E7D3A"), palette::hex("5F8F42"), palette::hex("6F9A4B"), palette::hex("3F6E3C")}; mb.pushSurface(surfaces::Foliage); nature::foliage(mb, at, {r, r * 0.8f, r}, palette::jitter(greens[rng.range(0, 4)], rng, 0.04f), rng, 12, false, 0.62f); mb.popSurface(); }
void sapling(MeshBuilder& mb, const Vec3& at, float h, Rng& rng) {
    // On the pavement people walk past them, so those are proper trees.
    if (at.y < 0.6f) { mb.pushMatrix(); mb.translate(at); mb.scale(h / 0.86f); nature::buildStreetTree(mb, rng.range(1, 1 << 20), false, {}); mb.popMatrix(); return; }
    mb.addCylinder(at, h * 0.035f, h * 0.025f, h * 0.55f, 6, palette::hex("6E5B45"), false); bush(mb, at + Vec3{0, h * 0.72f, 0}, h * 0.30f, rng); }

using Shape = std::function<Outline(float)>;            // 0 at the pavement, 1 at the top
struct Tower { float y = 0, h = 0; int floors = 1; bool stepped = false; float slab = 0; float ledge = 0; Lid lid; };
// Storey upon storey. Stepped ones stand straight and turn a little at each slab.
void shaft(MeshBuilder& mb, const Shape& shape, const Tower& t, const Look& k, Rng& rng) {
    const float f = t.h / float(t.floors);
    for (int i = 0; i < t.floors; ++i) {
        const float u = float(i) / float(t.floors), v = float(i + 1) / float(t.floors), y = t.y + f * float(i); const Outline a = shape(t.stepped ? (u + v) * 0.5f : u);
        storey(mb, a, t.stepped ? a : shape(v), y, f, k, rng, t.lid);
        if (t.slab > 0) { Outline e = a; const Outline was = e; for (size_t j = 0; j < e.size(); ++j) e[j] = was[j] + outOf(was, j) * t.ledge; plate(mb, e, y - t.slab * 0.5f, t.slab, k.edge, k.edgeSkin, t.lid); }
    }
}
// The way in: tall clear glass set back behind columns, with light in it all evening.
void lobby(MeshBuilder& mb, const Outline& o, float h, const Look& k, Rng& rng, int posts) {
    Look l = k; l.fin *= 0.8f; storey(mb, moved(o, 0.93f, 0.0f, centre(o) * 0.07f), moved(o, 0.93f, 0.0f, centre(o) * 0.07f), 0.0f, h, l, rng, {}, true); const size_t step = std::max<size_t>(1, o.size() / size_t(posts));
    mb.pushSurface(surfaces::Stone); for (size_t i = 0; i < o.size(); i += step) mb.addCylinder(o[i] * 0.985f, h * 0.075f, h * 0.075f, h, 10, k.edge, false); mb.popSurface(); plate(mb, o, h - 0.03f, 0.06f, k.edge, k.edgeSkin);
}
void square(MeshBuilder& mb, const Vec3& foot, float unit, Rng& rng, bool future) {
    const Color stones[] = {palette::hex("C8CDD0"), palette::hex("BDB6A8"), palette::hex("A9ADB0"), palette::hex("CFC6B6")}; mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.018f, 0}, foot.x, foot.z, future ? stones[0] : stones[rng.range(0, 4)]); mb.popSurface();
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) { if (rng.chance(0.2f)) continue; const Vec3 p{x * foot.x * 0.42f, 0, z * foot.z * 0.42f}; mb.pushSurface(surfaces::Stone); mb.addChamferedBox(p, {unit * 1.0f, unit * 0.22f, unit * 1.0f}, unit * 0.12f, palette::hex("DDDCD6")); mb.popSurface(); sapling(mb, p + Vec3{0, unit * 0.2f, 0}, unit * rng.range(1.7f, 2.3f), rng); }
    for (float x : {-0.2f, 0.2f}) mb.addGroundedBox({x * foot.x, 0, foot.z * 0.45f}, {unit * 0.9f, unit * 0.14f, unit * 0.25f}, palette::hex("8A6A48"));
}

const Color kWhite = palette::hex("EEF1F2"), kCoal = palette::hex("33383D"), kChampagne = palette::hex("C9B48C"), kSteel = palette::hex("A9B1B7");

Look looks(Rng& rng) {
    // Real skylines are every colour glass comes in.
    static const char* glass[] = {"4F86A6", "3E6E86", "6FA3B0", "4B8A7C", "7F8F9C", "2F4C66", "9A7B55", "56616C", "86B4C8", "3F6F9E"}; const Color frames[] = {kWhite, kCoal, kSteel, kChampagne, palette::hex("D9D6CE")};
    Look k; k.glass = palette::jitter(palette::hex(glass[rng.range(0, 10)]), rng, 0.04f); k.frame = frames[rng.range(0, 5)]; k.edge = rng.chance(0.6f) ? k.frame : palette::shade(k.glass, 0.35f); k.edgeSkin = surfaces::Paint; return k;
}

} // namespace

void build(MeshBuilder& mb, Design design, const Vec3& foot, float f, int floors, Rng& rng, bool future) {
    Look k = looks(rng); const float R = std::min(foot.x, foot.z) * 0.5f, H = f * float(floors), hall = f * 1.7f, pane = f * 0.95f; k.fin = f * 0.055f; k.proud = f * 0.045f;
    const Color glows[] = {palette::hex("6FE3FF"), palette::hex("FFC46A"), palette::hex("B88CFF"), palette::hex("7CF0B4"), palette::hex("F4F7FF")}; const Color glow = glows[rng.range(0, 5)].withAlpha(0.0f); const float hand = rng.sign();
    square(mb, foot, f, rng, future); const auto rise = [&](float y, float h) { Tower t; t.y = y; t.h = h; t.floors = std::max(1, int(h / f + 0.5f)); return t; };

    switch (design) {
    case Design::Twist: {
        const float turn = hand * rng.range(1.2f, 1.9f), r = R * 0.62f; k.edge = kWhite; k.finEvery = 2; const Outline o = rounded(r, r, r * 0.35f, pane); const Shape s = [&](float u) { return moved(o, 1 - 0.22f * u, turn * u); };
        lobby(mb, s(0), hall, k, rng, 12); Tower t = rise(hall, H - hall); t.stepped = true; t.slab = f * 0.10f; t.ledge = f * 0.22f; shaft(mb, s, t, k, rng); deck(mb, s(1), H, f, k, rng);
        const Outline c = moved(s(1), 0.97f, 0); for (size_t i = 0; i < c.size(); i += 2) rod(mb, c[i] + Vec3{0, H, 0}, moved(c, 1, turn * 0.09f)[i] + Vec3{0, H + f * 1.6f, 0}, f * 0.05f, f * 0.05f, k.edge); hoop(mb, moved(c, 1, turn * 0.09f), H + f * 1.6f, f * 0.07f, future ? glow : k.edge); break;
    }
    case Design::Sail: {
        // One edge upright, the other a long curve in to meet it.
        const float w = R * 0.80f, d = R * 0.42f; k.glass = palette::jitter(palette::hex("5E9BB8"), rng, 0.05f); k.edge = kWhite; k.edgeShare = 0.16f;
        const Shape s = [&](float u) { const float q = std::sqrt(std::max(0.0f, 1 - std::pow(u, 2.4f) * 0.90f)); return moved(lens(w * q, d * lerpf(1, 0.55f, u), d * 0.7f * lerpf(1, 0.55f, u), 14), 1, 0, {-hand * w * (1 - q), 0, 0}); };
        lobby(mb, s(0), hall, k, rng, 10); shaft(mb, s, rise(hall, H - hall), k, rng); plate(mb, s(1), H, 0.04f, kWhite);
        Vec3 was; for (int i = 0; i <= 28; ++i) { const float u = float(i) / 28; const Outline o = s(u); Vec3 e = hand > 0 ? o[0] : o[14]; e = e + Vec3{hand * f * 0.35f, hall * (1 - u) * 0 + (H + f * 0.3f) * u, 0}; if (i) rod(mb, was, e, f * 0.16f, f * 0.16f, kWhite, 8); was = e; if (i % 4 == 2) rod(mb, e, {o[hand > 0 ? 0 : 14].x, e.y, o[0].z}, f * 0.07f, f * 0.07f, kWhite, 5); }
        needle(mb, {-hand * w * 0.94f, H - f, 0}, f * 5.5f, f * 0.16f, kWhite); break;
    }
    case Design::Twins: {
        const float x = R * 0.44f, r = R * 0.34f, short_ = H * rng.range(0.74f, 0.88f); const Outline o = rng.chance(0.5f) ? oval(r, r * 1.25f, 26) : rounded(r, r * 1.2f, r * 0.45f, pane);
        for (float e : {-1.0f, 1.0f}) {
            const float h = e == hand ? H : short_; const Outline base = moved(o, 1, 0, {e * x, 0, e * hand * R * 0.10f}); Tower t = rise(hall, h - hall); const float top = h; t.lid = [=](const Vec3& p) { return top - f * 1.6f + (p.x - e * x) * -e * (f * 1.5f / r); };
            lobby(mb, base, hall, k, rng, 8); shaft(mb, [&](float) { return base; }, t, k, rng); plate(mb, base, h, 0.0f, k.edge, surfaces::Metal, t.lid, false); Outline rim = base; for (size_t i = 0; i < rim.size(); ++i) { const Vec3 a = rim[i] + Vec3{0, t.lid(rim[i]), 0}, b = rim[(i + 1) % rim.size()]; rod(mb, a, b + Vec3{0, t.lid(b), 0}, f * 0.06f, f * 0.06f, future ? glow : k.edge, 5); }
        }
        for (float u : {0.42f, 0.66f}) { const float y = std::floor(H * u / f) * f; mb.pushMatrix(); mb.rotateY(-std::atan2(hand * R * 0.2f, x * 2) * kRad2Deg); mb.pushSurface(surfaces::Glass); mb.addGroundedBox({0, y, 0}, {x * 1.1f, f * 1.7f, r * 0.62f}, k.glass.withAlpha(0.3f)); mb.popSurface(); for (float up : {0.0f, 0.85f, 1.7f}) mb.addBox({0, y + f * up, 0}, {x * 1.12f, f * 0.14f, r * 0.68f}, kWhite); mb.popMatrix(); rod(mb, {-x * 0.5f, y - f * 2.2f, 0}, {0, y, 0}, f * 0.09f, f * 0.09f, kWhite); rod(mb, {x * 0.5f, y - f * 2.2f, 0}, {0, y, 0}, f * 0.09f, f * 0.09f, kWhite); }
        break;
    }
    case Design::Diagrid: {
        // Fat in the middle, held in a net of steel.
        const int n = 28; const auto wide = [&](float u) { return R * (0.50f + 0.20f * std::sin(std::pow(u, 0.8f) * kPi * 0.92f)) * (u < 0.72f ? 1.0f : std::sqrt(std::max(0.02f, 1 - std::pow((u - 0.72f) / 0.285f, 2.0f)))); }; const Shape s = [&](float u) { const float w = wide(u); return oval(w, w, n); };
        k.fin = 0; k.edgeShare = 0.12f; k.edge = palette::shade(k.glass, 0.30f); const Color steel = rng.chance(0.6f) ? kWhite : kCoal; Tower t = rise(0, H); shaft(mb, s, t, k, rng); plate(mb, s(1), H, 0.05f, steel);
        const int rows = std::max(6, t.floors / 2); mb.pushSurface(surfaces::Paint); for (int i = 0; i < rows; ++i) for (int c = 0; c < n / 2; ++c) for (int way : {-1, 1}) { const auto P = [&](int row, float turn) { const float u = float(row) / float(rows), a = turn * kTwoPi / float(n / 2), w = wide(u) + f * 0.06f; return Vec3{std::cos(a) * w, u * H, std::sin(a) * w}; }; const float o = float(c) + 0.5f * float(i % 2); if (wide(float(i + 1) / float(rows)) < R * 0.16f && c % 2) continue; rod(mb, P(i, o), P(i + 1, o + 0.5f * float(way)), f * 0.085f, f * 0.085f, steel, 5); } mb.popSurface();
        if (future) hoop(mb, oval(wide(0.72f) + f * 0.12f, wide(0.72f) + f * 0.12f, 30), H * 0.72f, f * 0.08f, glow); break;
    }
    case Design::Petals: {
        // Three wings round a core, giving out one after another, then a mast.
        const int steps = 9; const float w = R * 0.27f; k.edge = kSteel; k.frame = kSteel; k.edgeShare = 0.2f;
        const Outline core = oval(w * 0.95f, w * 0.95f, 18); shaft(mb, [&](float u) { return moved(core, 1 - 0.35f * u, 0); }, rise(0, H), k, rng); deck(mb, moved(core, 0.65f, 0), H, f, k, rng, false); needle(mb, {0, H, 0}, H * 0.24f, w * 0.30f, kSteel);
        for (int s = 0; s < steps; ++s) { const int wing = s % 3, tier = s / 3; const float a = float(wing) * kTwoPi / 3 + kPi * 0.5f, far = R * (0.70f - 0.22f * float(tier)), top = H * (0.30f + 0.068f * float(s)); const Outline o = moved(rounded(w * 0.62f + far * 0.5f, w * 0.62f, w * 0.55f, pane), 1, a, {std::cos(a) * far * 0.5f, 0, std::sin(a) * far * 0.5f}); shaft(mb, [&](float) { return o; }, rise(0, top), k, rng); deck(mb, o, top, f, k, rng, false); }
        break;
    }
    case Design::Shifted: {
        const int blocks = rng.range(4, 7); const float h = H / float(blocks); float turn = 0; k.edgeShare = 0.2f;
        for (int i = 0; i < blocks; ++i) { const float w = R * rng.range(0.50f, 0.66f), d = R * rng.range(0.50f, 0.66f); const Vec3 by{rng.range(-0.13f, 0.13f) * R, 0, rng.range(-0.13f, 0.13f) * R}; const Outline o = moved(rounded(w, d, w * 0.05f, pane), 1, turn, i ? by : Vec3{}); Look b = k; if (i % 2) { b.glass = palette::shade(k.glass, 0.18f); }
            const float y = h * float(i); if (i == 0) { lobby(mb, o, hall, b, rng, 10); shaft(mb, [&](float) { return o; }, rise(hall, h - hall), b, rng); } else { plate(mb, o, y - f * 0.12f, f * 0.12f, b.edge); shaft(mb, [&](float) { return o; }, rise(y, h - f * 0.4f), b, rng); }
            deck(mb, o, y + h - (i ? f * 0.4f : 0.0f), f, b, rng, i == blocks - 1); if (i < blocks - 1) for (size_t p = 0; p < o.size(); p += 3) bush(mb, o[p] * 0.93f + Vec3{0, y + h, 0}, f * 0.34f, rng); turn += hand * rng.range(0.10f, 0.35f); }
        break;
    }
    case Design::Portal: {
        // A slab with a window through the top of it.
        const float w = R * 0.74f, d = R * 0.34f, gap0 = H * 0.70f, gap1 = H * 0.90f; const auto thin = [&](float y) { return d * lerpf(1.25f, 0.62f, y / H); }; const Shape low = [&](float u) { const float y = lerpf(hall, gap0, u); return rounded(w, thin(y), f * 0.1f, pane); };
        lobby(mb, low(0), hall, k, rng, 10); shaft(mb, low, rise(hall, gap0 - hall), k, rng); plate(mb, low(1), gap0, f * 0.06f, k.edge);
        for (float e : {-1.0f, 1.0f}) shaft(mb, [&](float u) { const float y = lerpf(gap0, gap1, u), t = w * lerpf(0.26f, 0.20f, u); return moved(rounded(t, thin(y), f * 0.1f, pane), 1, 0, {e * (w - t), 0, 0}); }, rise(gap0, gap1 - gap0), k, rng);
        const Shape cap = [&](float u) { return rounded(w, thin(lerpf(gap1, H, u)), f * 0.1f, pane); }; plate(mb, cap(0), gap1 - f * 0.08f, f * 0.08f, k.edge); shaft(mb, cap, rise(gap1, H - gap1), k, rng); deck(mb, cap(1), H, f, k, rng, false); if (future) { for (float y : {gap0 + f * 0.1f, gap1 - f * 0.12f}) mb.addBox({0, y, 0}, {w * 1.1f, f * 0.05f, f * 0.08f}, glow); } break;
    }
    case Design::Shard: {
        const float r = R * 0.70f; k.glass = palette::jitter(palette::hex("8FB3C4"), rng, 0.04f); k.edge = palette::shade(k.glass, 0.12f); k.frame = kWhite; k.edgeShare = 0.10f; k.fin = f * 0.03f;
        const Outline o = [&] { Outline q; const float a = r * 0.72f; const Vec3 c[8] = {{r, 0, a}, {a, 0, r}, {-a, 0, r}, {-r, 0, a}, {-r, 0, -a}, {-a, 0, -r}, {a, 0, -r}, {r, 0, -a}}; for (int i = 0; i < 8; ++i) { const int n = i % 2 ? 9 : 2; for (int j = 0; j < n; ++j) q.push_back(lerp(c[i], c[(i + 1) % 8], float(j) / float(n))); } return q; }();
        const Shape s = [&](float u) { return moved(o, 1 - 0.84f * u, 0); }; lobby(mb, s(0), hall, k, rng, 12); shaft(mb, s, rise(hall, H - hall), k, rng); plate(mb, s(1), H, 0.03f, k.edge);
        // The glass runs on past the roof in splinters, no two the same height.
        const Outline t = s(1); mb.pushSurface(surfaces::Glass); for (int side = 0; side < 4; ++side) { const float a = float(side) * kPi * 0.5f, up = f * (2.6f + 1.5f * float((side * 2 + 1) % 4)), w = r * 0.15f; const Vec3 n{std::cos(a), 0, std::sin(a)}, l{-n.z, 0, n.x}; const Vec3 b0 = n * r * 0.17f + l * w + Vec3{0, H - f, 0}, b1 = n * r * 0.17f - l * w + Vec3{0, H - f, 0}, t0 = n * r * 0.05f + l * w * 0.35f + Vec3{0, H + up, 0}, t1 = n * r * 0.05f - l * w * 0.7f + Vec3{0, H + up * 0.86f, 0}; mb.addQuad(b0, b1, t1, t0, k.glass.withAlpha(0.2f)); mb.addQuad(b1, b0, t0, t1, k.glass.withAlpha(0.2f)); } mb.popSurface(); break;
    }
    case Design::Halo: {
        // A slim stem carrying a wheel of rooms with the sky through it.
        const float r = R * 0.27f, big = R * 0.72f, y = H - big; const Outline o = oval(r, r, 20); const Shape s = [&](float u) { return moved(o, lerpf(1.25f, 0.72f, std::sin(u * kPi * 0.5f)), 0); }; lobby(mb, moved(s(0), 1.5f, 0), hall, k, rng, 10); plate(mb, moved(s(0), 1.65f, 0), hall, f * 0.1f, kWhite); shaft(mb, s, rise(hall, y - big - hall), k, rng);
        const int n = 40, m = 10; const float tube = R * 0.17f; for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) { const auto P = [&](int a, int b) { const float t = float(a) / float(n) * kTwoPi, q = float(b) / float(m) * kTwoPi, w = big + std::cos(q) * tube; return Vec3{std::cos(t) * w, y + std::sin(t) * w, std::sin(q) * tube * 1.35f}; }; const bool band = j == 0 || j == 1 || j == 8 || j == 9 || i % 5 == 0; mb.pushSurface(band ? surfaces::Paint : surfaces::Glass); mb.addQuad(P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1), band ? kWhite : k.glass.withAlpha(0.30f + 0.66f * rng.range(0.0f, 1.0f))); mb.popSurface(); }
        for (float z : {-1.0f, 1.0f}) { Vec3 was; for (int i = 0; i <= n; ++i) { const float t = float(i) / float(n) * kTwoPi; const Vec3 p{std::cos(t) * (big - tube * 0.2f), y + std::sin(t) * (big - tube * 0.2f), z * tube * 1.36f}; if (i) rod(mb, was, p, f * 0.05f, f * 0.05f, glow, 5); was = p; } } break;
    }
    case Design::Waves: {
        // Straight glass inside, and floors that ripple in and out round it.
        const float r = R * 0.52f; const bool round = rng.chance(0.5f); const Outline in = round ? oval(r, r, 30) : rounded(r, r * 0.8f, r * 0.3f, pane); const float phase = rng.range(0.0f, 6.0f); k.edgeShare = 0.05f; k.finEvery = 3; Tower t = rise(hall, H - hall); lobby(mb, in, hall, k, rng, 10); shaft(mb, [&](float) { return in; }, t, k, rng);
        for (int i = 0; i <= t.floors; ++i) { const float y = hall + (H - hall) * float(i) / float(t.floors); Outline e; const int n = 44; for (int j = 0; j < n; ++j) { const float a = float(j) / float(n) * kTwoPi; const size_t q = size_t(float(j) / float(n) * float(in.size())) % in.size(); const Vec3 base = lerp(in[q], in[(q + 1) % in.size()], std::fmod(float(j) / float(n) * float(in.size()), 1.0f)); const float w = 0.5f + 0.5f * std::sin(a * 3.0f + float(i) * 0.34f + phase) * std::cos(a * 2.0f - float(i) * 0.21f); e.push_back(base * (1.06f + 0.30f * w)); } plate(mb, e, y - f * 0.06f, f * 0.13f, kWhite); if (i % 3 == 1) for (int j = 0; j < n; j += 11) bush(mb, e[size_t((j + i) % n)] * 0.93f + Vec3{0, y + f * 0.2f, 0}, f * 0.24f, rng); }
        deck(mb, in, H, f, k, rng); break;
    }
    case Design::Forest: {
        // Balconies that jut out here and there, each big enough for trees.
        const float w = R * 0.52f, d = R * 0.42f; const Color walls[] = {palette::hex("4C5055"), palette::hex("8C7864"), palette::hex("D8D3C7")}; k.edge = walls[rng.range(0, 3)]; k.edgeSkin = surfaces::Stone; k.edgeShare = 0.32f; k.fin = f * 0.18f; k.finEvery = 2; k.frame = k.edge; const Outline o = rounded(w, d, 0.0f, pane); lobby(mb, o, hall, k, rng, 10); Tower t = rise(hall, H - hall); shaft(mb, [&](float) { return o; }, t, k, rng); deck(mb, o, H, f, k, rng); for (int i = 0; i < 6; ++i) sapling(mb, {rng.range(-w, w) * 0.8f, H, rng.range(-d, d) * 0.8f}, f * 1.6f, rng);
        for (int i = 0; i < t.floors; ++i) for (int side = 0; side < 4; ++side) { const float y = hall + f * float(i), len = side % 2 ? d : w, off = side % 2 ? w : d, x = (i * 7 + side * 3) % 3 - 1.0f; const float b = len * 0.42f; mb.pushMatrix(); mb.rotateY(float(side) * 90.0f); const Vec3 p{x * len * 0.55f, y, off + f * 0.42f}; mb.pushSurface(surfaces::Stone); mb.addBox(p, {b * 2, f * 0.12f, f * 0.95f}, kWhite); mb.addBox(p + Vec3{0, f * 0.2f, f * 0.42f}, {b * 2, f * 0.32f, f * 0.1f}, kWhite); mb.popSurface(); if ((i + side) % 2 == 0) sapling(mb, p + Vec3{b * 0.5f, 0, f * 0.15f}, f * 1.25f, rng); for (float e : {-0.6f, 0.0f}) bush(mb, p + Vec3{b * e, f * 0.42f, f * 0.32f}, f * 0.30f, rng); mb.popMatrix(); } break;
    }
    case Design::Terraces: {
        // A hillside of flats, every step somebody's garden.
        const int steps = std::max(5, floors / 2); const float h = H / float(steps); k.edge = rng.chance(0.5f) ? kWhite : palette::hex("D9C8AC"); k.edgeSkin = surfaces::Plaster; k.edgeShare = 0.3f; const float back = -R * 0.72f;
        for (int i = 0; i < steps; ++i) { const float u = float(i) / float(steps), dz = R * lerpf(0.76f, 0.20f, std::pow(u, 0.8f)), w = R * lerpf(0.86f, 0.36f, u); const Outline o = moved(rounded(w, dz, std::min(dz, w) * 0.6f, pane), 1, 0, {hand * R * 0.18f * u, 0, back + dz}); shaft(mb, [&](float) { return o; }, rise(h * float(i), h), k, rng); deck(mb, o, h * float(i + 1), f, k, rng, i == steps - 1); if (i < steps - 1) for (size_t p = 0; p < o.size(); p += 2) if (outOf(o, p).z > -0.3f) { const Vec3 g = o[p] - outOf(o, p) * f * 0.35f + Vec3{0, h * float(i + 1) + f * 0.25f, 0}; if (p % 6 == 0) sapling(mb, g - Vec3{0, f * 0.2f, 0}, f * 1.4f, rng); else bush(mb, g, f * 0.30f, rng); } } break;
    }
    case Design::Discs: {
        const float r = R * 0.68f; const int n = floors; k.edge = kWhite; k.edgeShare = 0.06f; const float swirl = hand * rng.range(0.25f, 0.5f), off = R * rng.range(0.06f, 0.14f); lobby(mb, oval(r * 0.8f, r * 0.8f, 24), hall, k, rng, 9);
        for (int i = 0; i < std::max(1, n - 2); ++i) { const float a = float(i) * swirl, y = hall + f * float(i), s = 1 - 0.30f * float(i) / float(n); const Outline o = moved(oval(r * 0.82f, r * 0.82f, 26), s, 0, {std::cos(a) * off, 0, std::sin(a) * off}); storey(mb, o, o, y, f, k, rng); plate(mb, moved(oval(r, r, 30), s, 0, {std::cos(a) * off, 0, std::sin(a) * off}), y - f * 0.06f, f * 0.15f, kWhite); if (i % 2) for (int b = 0; b < 4; ++b) { const float t = a * 2 + float(b) * 0.55f; bush(mb, {std::cos(a) * off + std::cos(t) * r * s * 0.92f, y + f * 0.22f, std::sin(a) * off + std::sin(t) * r * s * 0.92f}, f * 0.26f, rng); } }
        const float a = float(n - 2) * swirl; const Vec3 c{std::cos(a) * off, hall + f * float(n - 2), std::sin(a) * off}; plate(mb, moved(oval(r, r, 30), 0.70f, 0, {c.x, 0, c.z}), c.y, f * 0.2f, kWhite); for (int i = 0; i < 5; ++i) sapling(mb, c + Vec3{std::cos(float(i) * 1.3f) * r * 0.4f, f * 0.2f, std::sin(float(i) * 1.3f) * r * 0.4f}, f * 1.5f, rng); break;
    }
    case Design::Deco: {
        // Nineteen thirty-one: stone piers running up between narrow windows, setbacks, a crown and a real spire.
        const Color stones[] = {palette::hex("CFC3A8"), palette::hex("B9A98C"), palette::hex("D8D2C4"), palette::hex("A8765A")}; const Color stone = palette::jitter(stones[rng.range(0, 4)], rng, 0.03f); k.edge = palette::shade(stone, 0.22f); k.frame = stone; k.edgeSkin = surfaces::Stone; k.edgeShare = 0.36f; k.fin = pane * 0.42f; k.proud = f * 0.02f; k.glass = palette::hex("4E606C");
        const float parts[] = {0.20f, 0.30f, 0.26f, 0.14f, 0.10f}, wide[] = {0.86f, 0.66f, 0.52f, 0.38f, 0.26f}; float y = 0; for (int i = 0; i < 5; ++i) { const float h = std::max(1.0f, std::round(H * parts[i] / f)) * f, w = R * wide[i]; const Outline o = rounded(w, w * (i ? 0.92f : 1.0f), 0.0f, pane * 0.92f); shaft(mb, [&](float) { return o; }, rise(y, h), k, rng); y += h; deck(mb, o, y, f * 1.3f, k, rng, false); mb.pushSurface(surfaces::Stone); if (i < 4) for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) mb.addGroundedBox({x * w * 0.93f, y, z * w * 0.86f}, {f * 0.5f, f * 1.1f, f * 0.5f}, stone); mb.popSurface(); }
        const Color crown = rng.chance(0.5f) ? palette::hex("6FA08C") : kSteel; mb.pushSurface(surfaces::Metal); float r = R * 0.27f; for (int i = 0; i < 4; ++i) { mb.addCylinder({0, y, 0}, r, r * 0.74f, f * 1.1f, 8, crown, true); y += f * 1.1f; r *= 0.70f; } mb.popSurface(); needle(mb, {0, y, 0}, f * rng.range(4.0f, 6.5f), r * 0.7f, crown);
        mb.pushSurface(surfaces::Glass); mb.addBox({0, f * 0.75f, R * 0.88f}, {R * 0.36f, f * 1.5f, f * 0.1f}, palette::hex("E8C98A").withAlpha(0.06f)); mb.popSurface(); mb.pushSurface(surfaces::Metal); mb.addBox({0, f * 1.6f, R * 0.95f}, {R * 0.5f, f * 0.16f, f * 0.9f}, kChampagne); mb.popSurface(); break;
    }
    case Design::Leaning: {
        // A plain shaft sliced off at an angle, its corners cut deeper as it climbs.
        const float r = R * 0.60f, slope = rng.range(0.7f, 1.3f); const Shape s = [&](float u) { Outline o; const float c = r * lerpf(0.10f, 0.42f, u); const Vec3 q[8] = {{r, 0, r - c}, {r - c, 0, r}, {-r + c, 0, r}, {-r, 0, r - c}, {-r, 0, -r + c}, {-r + c, 0, -r}, {r - c, 0, -r}, {r, 0, -r + c}}; for (int i = 0; i < 8; ++i) { const int n = i % 2 ? 9 : 3; for (int j = 0; j < n; ++j) o.push_back(lerp(q[i], q[(i + 1) % 8], float(j) / float(n))); } return o; };
        lobby(mb, s(0), hall, k, rng, 12); Tower t = rise(hall, H - hall); const float mid = H - r * slope; t.lid = [=](const Vec3& p) { return mid + p.x * hand * slope; }; shaft(mb, s, t, k, rng); plate(mb, s(1), H, 0, palette::shade(k.glass, 0.1f), surfaces::Glass, t.lid, false); const Outline top = s(1); for (size_t i = 0; i < top.size(); ++i) { const Vec3 a = top[i], b = top[(i + 1) % top.size()]; rod(mb, a + Vec3{0, t.lid(a), 0}, b + Vec3{0, t.lid(b), 0}, f * 0.09f, f * 0.09f, k.frame, 5); } break;
    }
    case Design::Curved: {
        const float w = R * 0.80f, d = R * 0.40f; const Shape s = [&](float u) { return moved(lens(w * (1 - 0.10f * u), d, d * 0.8f, 16), 1, 0.35f * hand); }; k.edgeShare = 0.2f; const Outline pod = rounded(R * 0.9f, R * 0.84f, R * 0.12f, pane); lobby(mb, pod, hall * 1.2f, k, rng, 14); deck(mb, pod, hall * 1.2f, f, k, rng, false); for (size_t i = 1; i < pod.size(); i += 5) bush(mb, pod[i] * 0.88f + Vec3{0, hall * 1.2f + f * 0.2f, 0}, f * 0.4f, rng);
        shaft(mb, s, rise(hall * 1.2f, H - hall * 1.2f), k, rng); const Outline o = s(1); deck(mb, o, H, f, k, rng, false); Look open = k; for (size_t i = 0; i < o.size(); ++i) rod(mb, o[i] + Vec3{0, H, 0}, o[i] + Vec3{0, H + f * 1.8f, 0}, f * 0.04f, f * 0.04f, open.frame, 4); hoop(mb, o, H + f * 1.8f, f * 0.07f, open.frame); if (rng.chance(0.5f)) for (float x : {-0.25f, 0.25f}) needle(mb, {x * w, H, 0}, f * 5, f * 0.10f, kSteel); break;
    }
    case Design::Balconies: {
        // Flats in brick or render, a balcony to each, and penthouses set back on top.
        const Color walls[] = {palette::hex("9C5A43"), palette::hex("C8B08C"), palette::hex("E3DFD4"), palette::hex("6C5248"), palette::hex("B4B9BA")}; const Color wall = palette::jitter(walls[rng.range(0, 5)], rng, 0.03f); const bool brick = wall.r > wall.b * 1.3f; k.edge = wall; k.frame = wall; k.edgeSkin = brick ? surfaces::Brick : surfaces::Plaster; k.edgeShare = 0.42f; k.fin = pane * 0.5f; k.proud = f * 0.02f; k.glass = palette::hex("6E8794");
        const float w = R * 0.64f, d = R * 0.50f; const Outline o = rounded(w, d, 0, pane * 1.15f); const float body = std::floor(H * 0.9f / f) * f; lobby(mb, o, hall, k, rng, 10); Tower t = rise(hall, body - hall); shaft(mb, [&](float) { return o; }, t, k, rng); deck(mb, o, body, f, k, rng, false); const Outline p = moved(o, 0.74f, 0); Look glassy = k; glassy.edgeShare = 0.12f; glassy.edgeSkin = surfaces::Paint; glassy.edge = glassy.frame = kCoal; glassy.fin = f * 0.05f; shaft(mb, [&](float) { return p; }, rise(body, H - body), glassy, rng); deck(mb, p, H, f, glassy, rng);
        const Color rail = palette::hex("A9C3CC"); const int style = rng.range(0, 3); for (int i = 0; i < t.floors; ++i) for (int side = 0; side < 4; ++side) { mb.pushMatrix(); mb.rotateY(float(side) * 90); const float len = side % 2 ? d : w, off = side % 2 ? w : d; const int n = style == 0 ? 1 : 2; for (int b = 0; b < n; ++b) { const float x = n == 1 ? (style == 0 && i % 2 ? len * 0.35f : -len * 0.35f) : (b ? 0.55f : -0.55f) * len, bw = len * (n == 1 ? 1.1f : 0.52f); const Vec3 q{x, hall + (H * 0 + f) * float(i) * (body - hall) / (f * float(t.floors)), off + f * 0.42f}; mb.addBox(q, {bw, f * 0.12f, f * 0.84f}, palette::hex("DAD6CC")); mb.pushSurface(surfaces::Glass); mb.addBox(q + Vec3{0, f * 0.26f, f * 0.41f}, {bw, f * 0.40f, f * 0.03f}, rail.withAlpha(0.9f)); mb.popSurface(); mb.addBox(q + Vec3{0, f * 0.48f, f * 0.41f}, {bw, f * 0.05f, f * 0.07f}, kCoal); for (float e : {-0.5f, 0.5f}) mb.addBox(q + Vec3{e * bw, f * 0.28f, 0}, {f * 0.04f, f * 0.42f, f * 0.84f}, kCoal); } mb.popMatrix(); } break;
    }
    default: {
        // Bronze: dark metal, strict lines, a deep reveal at every bay.
        const float w = R * 0.70f, d = R * 0.50f; const Color metals[] = {palette::hex("5A4632"), palette::hex("2E3136"), palette::hex("7C8288")}; k.frame = metals[rng.range(0, 3)]; k.edge = palette::shade(k.frame, 0.2f); k.glass = palette::hex("6B5B48"); if (k.frame.b > k.frame.r) k.glass = palette::hex("3F5563"); k.edgeSkin = surfaces::Metal; k.fin = f * 0.11f; k.proud = f * 0.05f; const Outline o = rounded(w, d, 0, pane * 0.8f); lobby(mb, o, hall * 1.15f, k, rng, 12); const float mech = std::floor((H - hall * 1.15f) * 0.52f / f) * f + hall * 1.15f;
        shaft(mb, [&](float) { return o; }, rise(hall * 1.15f, mech - hall * 1.15f), k, rng); plate(mb, moved(o, 0.99f, 0), mech, f * 0.8f, k.edge, surfaces::Metal); shaft(mb, [&](float) { return o; }, rise(mech + f * 0.8f, H - mech - f * 0.8f), k, rng); deck(mb, o, H, f, k, rng); break;
    }
    }
}

void offices(MeshBuilder& mb, int style, const Vec3& foot, float f, int floors, Rng& rng) {
    Look k = looks(rng); k.fin = f * 0.05f; k.proud = f * 0.04f; const float w = foot.x * 0.43f, d = foot.z * 0.36f, pane = f * 0.95f, hall = f * 1.25f, H = hall + f * float(floors - 1), hand = rng.sign(); const auto rise = [&](float y, float h) { Tower t; t.y = y; t.h = h; t.floors = std::max(1, int(h / f + 0.5f)); return t; };
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.018f, 0}, foot.x, foot.z, palette::hex("B9B4AA")); mb.popSurface(); const Vec3 back{0, 0, -foot.z * 0.09f};
    if (style == 0) {
        // Long bands of glass under sunshades, and a stair tower of brick.
        const Color wall = palette::jitter(palette::hex(rng.chance(0.5f) ? "D9D4C8" : "8E9498"), rng, 0.03f), brick = palette::jitter(palette::hex("8E4E3A"), rng, 0.04f); k.edge = wall; k.frame = kCoal; k.edgeSkin = surfaces::Stone; k.edgeShare = 0.40f; k.finEvery = 2; const Outline o = moved(rounded(w, d, 0, pane), 1, 0, back); lobby(mb, o, hall, k, rng, 14); shaft(mb, [&](float) { return o; }, rise(hall, H - hall), k, rng); deck(mb, o, H, f, k, rng);
        for (int i = 1; i < floors; ++i) for (int b = 0; b < 3; ++b) mb.addBox({back.x, hall + f * (float(i) - 0.04f), back.z + d + f * (0.18f + 0.14f * float(b))}, {w * 2, f * 0.03f, f * 0.09f}, kSteel);
        mb.pushSurface(surfaces::Brick); mb.addGroundedBox({hand * w * 0.70f, 0, back.z + d + f * 0.45f}, {w * 0.34f, H + f * 1.1f, f * 1.5f}, brick); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addBox({hand * w * 0.70f, H * 0.52f, back.z + d + f * 1.21f}, {w * 0.10f, H * 0.92f, f * 0.04f}, k.glass.withAlpha(0.06f)); mb.popSurface();
    } else if (style == 1) {
        // An old works made into offices: brick piers, big black windows, a stone band, a water tank.
        const Color walls[] = {palette::hex("8B4634"), palette::hex("A8674A"), palette::hex("6E4A3C"), palette::hex("B79A72")}; const Color wall = palette::jitter(walls[rng.range(0, 4)], rng, 0.03f), stone = palette::hex("CFC6B2"); k.edge = wall; k.frame = wall; k.edgeSkin = surfaces::Brick; k.edgeShare = 0.30f; k.fin = pane * 0.42f; k.proud = f * 0.02f; k.glass = palette::hex("56666E"); const float bay = pane * 1.7f; const Outline o = moved(rounded(w, d, 0, bay), 1, 0, back); shaft(mb, [&](float) { return o; }, rise(0, H), k, rng);
        mb.pushSurface(surfaces::Stone); for (float y : {hall, H - f * 0.1f, H + f * 0.35f}) mb.addBox({back.x, y, back.z}, {w * 2 + f * 0.5f, f * 0.16f, d * 2 + f * 0.5f}, stone); mb.popSurface(); deck(mb, o, H, f * 1.3f, k, rng); for (size_t i = 0; i < o.size(); ++i) { const Vec3 a = lerp(o[i], o[(i + 1) % o.size()], 0.5f), n = outOf(o, i); (void)n; for (int s = 0; s < floors; ++s) mb.addBox(a + Vec3{0, H * (float(s) + 0.66f) / float(floors), 0}, {f * 0.06f, f * 0.6f, f * 0.06f}, kCoal); }
        const Vec3 t{hand * w * 0.55f, H, back.z - d * 0.3f}; for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) mb.addGroundedBox(t + Vec3{x * f * 0.55f, 0, z * f * 0.55f}, {f * 0.1f, f * 1.2f, f * 0.1f}, kCoal); mb.addCylinder(t + Vec3{0, f * 1.2f, 0}, f * 0.85f, f * 0.80f, f * 1.4f, 16, palette::hex("7A5B40"), true, true); mb.addCone(t + Vec3{0, f * 2.6f, 0}, f * 0.92f, f * 0.55f, 16, palette::hex("4C4F52"));
        mb.addBox({0, hall * 0.86f, back.z + d + f * 0.5f}, {f * 3.2f, f * 0.1f, f * 1.0f}, kCoal); mb.pushSurface(surfaces::Glass); mb.addBox({0, hall * 0.4f, back.z + d + f * 0.06f}, {f * 2.2f, hall * 0.8f, f * 0.06f}, k.glass.withAlpha(0.06f)); mb.popSurface();
    } else if (style == 2) {
        // Glass that sweeps round the corner.
        k.edge = kWhite; k.edgeShare = 0.18f; const Outline o = moved(rounded(w, d, d * 0.85f, pane), 1, 0, back); lobby(mb, o, hall, k, rng, 14); Tower t = rise(hall, H - hall); t.slab = f * 0.1f; t.ledge = f * 0.20f; shaft(mb, [&](float) { return o; }, t, k, rng); deck(mb, o, H, f, k, rng); const Outline p = moved(rounded(w * 0.6f, d * 0.6f, d * 0.5f, pane), 1, 0, back); shaft(mb, [&](float) { return p; }, rise(H, f), k, rng); plate(mb, moved(rounded(w * 0.7f, d * 0.72f, d * 0.6f, pane), 1, 0, back), H + f, f * 0.12f, kWhite); for (int i = 0; i < 7; ++i) bush(mb, {lerpf(-w, w, (float(i) + 0.5f) / 7) * 0.8f, H + f * 0.15f, back.z + d * 0.80f}, f * 0.36f, rng);
    } else {
        // Two wings with a glass hall between them.
        const float a = w * 0.40f; k.edgeSkin = surfaces::Stone; k.edge = k.frame = palette::jitter(palette::hex(rng.chance(0.5f) ? "C7B08A" : "D6D3CB"), rng, 0.03f); k.edgeShare = 0.36f; k.fin = pane * 0.34f; const float other = H - f * float(rng.range(1, 3));
        for (float e : {-1.0f, 1.0f}) { const float h = e == hand ? H : other; const Outline o = moved(rounded(a, d, 0, pane), 1, 0, back + Vec3{e * (w - a), 0, 0}); lobby(mb, o, hall, k, rng, 8); shaft(mb, [&](float) { return o; }, rise(hall, h - hall), k, rng); deck(mb, o, h, f, k, rng); }
        Look g = k; g.edge = g.frame = kWhite; g.edgeSkin = surfaces::Paint; g.edgeShare = 0.05f; g.fin = f * 0.05f; const Outline o = moved(rounded(w * 0.24f, d * 0.86f, 0, pane), 1, 0, back); for (int i = 0; i < floors - 2; ++i) storey(mb, o, o, f * float(i) * (other - f * 0.5f) / (f * float(floors - 2)), (other - f * 0.5f) / float(floors - 2), g, rng, {}, true); plate(mb, o, other - f * 0.5f, f * 0.1f, palette::hex("BFD6DE"), surfaces::Glass);
    }
    for (float x : {-0.42f, -0.2f, 0.2f, 0.42f}) { const Vec3 p{x * foot.x, 0, foot.z * 0.42f}; mb.addGroundedBox(p, {f * 0.9f, f * 0.2f, f * 0.9f}, palette::hex("D9D6CE")); sapling(mb, p + Vec3{0, f * 0.18f, 0}, f * rng.range(1.7f, 2.2f), rng); }
}

} // namespace cityscape::skyline
