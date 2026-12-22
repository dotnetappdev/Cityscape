#include "mesh/military_mesh.h"
#include "mesh/landmarks.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cityscape::militarymesh {
namespace {
const Color kOlive = palette::hex("59603C"), kDrab = palette::hex("7A7A55"), kNavy = palette::hex("8D979F"), kDark = palette::hex("22252A"), kWhite = palette::hex("ECECE4"), kConcrete = palette::hex("A5A49C");

struct Rib { float z, w, lo, hi; };
// A rounded body lofted from tail to nose.
void body(MeshBuilder& mb, const std::vector<Rib>& p, float square, const Color& top, const Color& under) {
    constexpr int cols = 20; std::vector<Vec3> at, n; std::vector<Color> c;
    const auto point = [&](const Rib& r, int k) { const float a = float(k) / float(cols) * kTwoPi, x = std::cos(a), y = std::sin(a), e = 2.0f / square; return Vec3{-std::copysign(std::pow(std::fabs(x), e), x) * r.w, (r.lo + r.hi) * 0.5f + std::copysign(std::pow(std::fabs(y), e), y) * (r.hi - r.lo) * 0.5f, r.z}; };
    for (size_t i = 0; i < p.size(); ++i)
        for (int k = 0; k <= cols; ++k) {
            const Vec3 along = point(p[std::min(p.size() - 1, i + 1)], k) - point(p[i ? i - 1 : 0], k), round = point(p[i], k + 1) - point(p[i], k - 1), out = cross(along, round);
            at.push_back(point(p[i], k)); n.push_back(out.length() > 1e-8f ? out.normalised() : Vec3{0, 1, 0});
            c.push_back(n.back().y < -0.35f ? under : top);
        }
    mb.addGrid(at, n, c, cols + 1);
}
void fin(MeshBuilder& mb, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Color& col) { mb.addQuad(a, b, c, d, col); mb.addQuad(d, c, b, a, col); }
void ground(MeshBuilder& mb, const Vec3& at, float w, float d, const Color& c) { mb.pushSurface(surfaces::Asphalt); mb.addFlatQuad(at, w, d, c); mb.popSurface(); }
void paint(MeshBuilder& mb, const Vec3& at, float w, float d, const Color& c = kWhite) { mb.pushSurface(surfaces::RoadPaint); mb.addFlatQuad(at, w, d, c); mb.popSurface(); }
void wire(MeshBuilder& mb, const Vec3& a, const Vec3& b) {
    const Vec3 run = b - a; const float len = run.length(); const int n = std::max(1, int(len / 0.35f)); const Color c = palette::hex("7B8288");
    for (int i = 0; i <= n; ++i) mb.addBox(a + run * (float(i) / float(n)) + Vec3{0, 0.17f, 0}, {0.018f, 0.34f, 0.018f}, c);
    for (float y : {0.08f, 0.16f, 0.24f, 0.32f}) mb.addBox((a + b) * 0.5f + Vec3{0, y, 0}, {std::fabs(run.x) + 0.008f, 0.008f, std::fabs(run.z) + 0.008f}, c);
}
void perimeter(MeshBuilder& mb, const Vec3& f, float gate) {
    const float x = f.x * 0.5f - 0.03f, z = f.z * 0.5f - 0.03f;
    wire(mb, {-x, 0, -z}, {x, 0, -z}); wire(mb, {-x, 0, -z}, {-x, 0, z}); wire(mb, {x, 0, -z}, {x, 0, z}); wire(mb, {-x, 0, z}, {gate - 0.42f, 0, z}); wire(mb, {gate + 0.42f, 0, z}, {x, 0, z});
    // The gate: a guardroom, a barrier and a sign.
    mb.addGroundedBox({gate - 0.6f, 0, z - 0.2f}, {0.3f, 0.42f, 0.3f}, kConcrete); mb.addBox({gate - 0.6f, 0.44f, z - 0.2f}, {0.4f, 0.03f, 0.4f}, kDark);
    mb.addBox({gate - 0.6f, 0.27f, z - 0.045f}, {0.2f, 0.13f, 0.012f}, palette::hex("2B3A44").withAlpha(0.3f));
    for (int i = 0; i < 6; ++i) mb.addBox({gate - 0.34f + 0.13f * float(i), 0.17f, z}, {0.13f, 0.025f, 0.02f}, i % 2 ? kWhite : palette::hex("C8302A"));
}
void pole(MeshBuilder& mb, const Vec3& at, float h, const Color& c) { mb.addCylinder(at, 0.016f, 0.009f, h, 6, kWhite, true); for (int i = 0; i < 4; ++i) mb.addBox(at + Vec3{0.055f + 0.085f * float(i), h - 0.14f - std::sin(float(i)) * 0.015f, std::sin(float(i) * 1.4f) * 0.015f}, {0.088f, 0.2f, 0.008f}, i % 4 == 0 ? palette::hex("1D3F7F") : c); }
void hut(MeshBuilder& mb, const Vec3& at, float w, float d, float turn, const Color& wall) {
    mb.pushMatrix(); mb.translate(at); mb.rotateY(turn); buildingmesh::parts::block(mb, Vec3{}, {w, 0.95f, d}, 1, wall, 1.7f, false);
    mb.pushSurface(surfaces::Tile); mb.addGableRoof({0, 0.95f, 0}, {w, 0, d}, 0.36f, palette::hex("5B6250"), false, 0.06f, wall, surfaces::Brick); mb.popSurface(); mb.popMatrix();
}
void arch(MeshBuilder& mb, const Vec3& at, float w, float d, float h, const Color& c) {       // an aircraft shelter, open to +Z
    constexpr int k = 14; std::vector<Vec3> p, n, q, m; std::vector<Color> col, in;
    for (int i = 0; i <= 1; ++i) for (int j = 0; j <= k; ++j) { const float a = kPi * (1.0f - float(j) / float(k)); const Vec3 o{std::cos(a), std::sin(a), 0}; p.push_back(at + Vec3{o.x * w * 0.5f, o.y * h, (float(i) - 0.5f) * d}); n.push_back(o); col.push_back(c); }
    mb.addGrid(p, n, col, k + 1);
    for (int i = 1; i >= 0; --i) for (int j = 0; j <= k; ++j) { const float a = kPi * (1.0f - float(j) / float(k)); const Vec3 o{std::cos(a), std::sin(a), 0}; q.push_back(at + Vec3{o.x * w * 0.46f, o.y * h * 0.94f, (float(i) - 0.5f) * d}); m.push_back(o * -1.0f); in.push_back(palette::shade(c, 0.45f)); }
    mb.addGrid(q, m, in, k + 1);
    for (int j = 0; j < k; ++j) {
        const float a = kPi * (1.0f - float(j) / float(k)), b = kPi * (1.0f - float(j + 1) / float(k));
        const Vec3 a0 = at + Vec3{std::cos(a) * w * 0.5f, std::sin(a) * h, d * 0.5f}, b0 = at + Vec3{std::cos(b) * w * 0.5f, std::sin(b) * h, d * 0.5f}, a1 = at + Vec3{std::cos(a) * w * 0.46f, std::sin(a) * h * 0.94f, d * 0.5f}, b1 = at + Vec3{std::cos(b) * w * 0.46f, std::sin(b) * h * 0.94f, d * 0.5f};
        mb.addQuad(a1, b1, b0, a0, palette::tint(c, 0.12f));
        mb.addTriangle({at.x, at.y, at.z - d * 0.5f}, a0 - Vec3{0, 0, d}, b0 - Vec3{0, 0, d}, palette::shade(c, 0.1f)); mb.addTriangle({at.x, at.y, at.z - d * 0.48f}, b0 - Vec3{0, 0, d * 0.98f}, a0 - Vec3{0, 0, d * 0.98f}, palette::shade(c, 0.5f));
    }
}
} // namespace

void tank(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    for (float e : {-1.0f, 1.0f}) {
        // Tracks, road wheels and side skirts.
        body(mb, {{-0.45f, 0.055f, 0.05f, 0.11f}, {-0.4f, 0.06f, 0.0f, 0.17f}, {0.36f, 0.06f, 0.0f, 0.17f}, {0.45f, 0.055f, 0.08f, 0.16f}}, 6.0f, kDark, kDark);
        mb.pushMatrix(); mb.translate({e * 0.17f, 0, 0});
        body(mb, {{-0.45f, 0.05f, 0.05f, 0.11f}, {-0.4f, 0.055f, 0.0f, 0.165f}, {0.36f, 0.055f, 0.0f, 0.165f}, {0.45f, 0.05f, 0.08f, 0.155f}}, 6.0f, kDark, kDark);
        for (int i = 0; i < 6; ++i) { mb.pushMatrix(); mb.translate({e * 0.055f, 0.06f, -0.34f + 0.135f * float(i)}); mb.rotateZ(-e * 90.0f); mb.addCylinder(Vec3{}, 0.052f, 0.052f, 0.012f, 12, palette::shade(kOlive, 0.25f), true); mb.popMatrix(); }
        mb.addBox({e * 0.064f, 0.145f, -0.02f}, {0.012f, 0.06f, 0.78f}, kOlive);
        mb.popMatrix();
    }
    body(mb, {{-0.47f, 0.2f, 0.11f, 0.215f}, {-0.42f, 0.215f, 0.08f, 0.235f}, {0.2f, 0.215f, 0.08f, 0.22f}, {0.47f, 0.19f, 0.1f, 0.13f}}, 7.0f, kOlive, kDark);
    body(mb, {{-0.27f, 0.12f, 0.23f, 0.31f}, {-0.2f, 0.16f, 0.225f, 0.34f}, {0.02f, 0.165f, 0.225f, 0.345f}, {0.17f, 0.09f, 0.23f, 0.31f}}, 4.5f, palette::tint(kOlive, 0.05f), kOlive);
    mb.pushMatrix(); mb.translate({0, 0.282f, 0.14f}); mb.rotateX(88.0f); mb.addCylinder(Vec3{}, 0.024f, 0.02f, 0.62f, 10, kOlive, true, true, kDark); mb.addCylinder({0, 0.28f, 0}, 0.034f, 0.034f, 0.09f, 10, palette::shade(kOlive, 0.1f), true, true); mb.popMatrix();
    mb.addCylinder({0.06f, 0.34f, -0.07f}, 0.042f, 0.04f, 0.02f, 12, palette::shade(kOlive, 0.12f), true); mb.addBox({0.06f, 0.385f, 0.0f}, {0.012f, 0.012f, 0.15f}, kDark);
    mb.addCylinder({-0.1f, 0.33f, -0.18f}, 0.004f, 0.002f, 0.34f, 4, kDark, false);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.13f, 0.15f, 0.455f}, {0.035f, 0.022f, 0.015f}, palette::hex("F2EDD0").withAlpha(0.0f));
    mb.popSurface();
}

void armyTruck(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    body(mb, {{0.18f, 0.2f, 0.14f, 0.46f}, {0.24f, 0.21f, 0.13f, 0.47f}, {0.4f, 0.2f, 0.13f, 0.45f}, {0.46f, 0.2f, 0.13f, 0.32f}, {0.6f, 0.17f, 0.14f, 0.29f}}, 6.0f, kOlive, kDark);
    mb.addBox({0, 0.2f, -0.2f}, {0.4f, 0.09f, 0.78f}, palette::shade(kOlive, 0.15f));
    mb.pushSurface(surfaces::Plaster); body(mb, {{-0.58f, 0.2f, 0.2f, 0.5f}, {-0.56f, 0.21f, 0.2f, 0.52f}, {0.12f, 0.21f, 0.2f, 0.52f}, {0.14f, 0.2f, 0.2f, 0.5f}}, 5.0f, kDrab, kDrab); mb.popSurface();
    mb.pushSurface(surfaces::Glass); mb.pushMatrix(); mb.translate({0, 0.385f, 0.436f}); mb.rotateX(-24.0f); mb.addBox(Vec3{}, {0.33f, 0.11f, 0.012f}, palette::hex("2E3A44")); mb.popMatrix(); mb.popSurface();
    for (float z : {0.42f, -0.22f, -0.42f}) for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({e * 0.19f, 0.095f, z}); mb.rotateZ(-e * 90.0f); mb.addCylinder({0, -0.03f, 0}, 0.095f, 0.095f, 0.065f, 14, kDark, true, true, palette::shade(kOlive, 0.1f)); mb.popMatrix(); }
    mb.popSurface();
}

void jet(MeshBuilder& mb, bool flying) {
    const Color grey = palette::hex("8E979E"), under = palette::hex("B2B9BE"), dark = palette::hex("5E676E");
    mb.pushSurface(surfaces::Paint);
    body(mb, {{-0.62f, 0.095f, 0.185f, 0.285f}, {-0.5f, 0.125f, 0.165f, 0.3f}, {-0.1f, 0.13f, 0.155f, 0.31f}, {0.2f, 0.09f, 0.17f, 0.305f}, {0.45f, 0.055f, 0.185f, 0.28f}, {0.64f, 0.03f, 0.2f, 0.25f}, {0.8f, 0.003f, 0.222f, 0.228f}}, 2.5f, grey, under);
    // Blended delta wing, tailplanes and a pair of canted fins.
    for (float e : {-1.0f, 1.0f}) {
        fin(mb, {e * 0.1f, 0.235f, 0.24f}, {e * 0.1f, 0.235f, -0.38f}, {e * 0.56f, 0.232f, -0.36f}, {e * 0.56f, 0.232f, -0.22f}, grey);
        fin(mb, {e * 0.1f, 0.222f, 0.22f}, {e * 0.1f, 0.222f, -0.38f}, {e * 0.56f, 0.229f, -0.36f}, {e * 0.56f, 0.229f, -0.22f}, under);
        fin(mb, {e * 0.1f, 0.225f, -0.42f}, {e * 0.1f, 0.225f, -0.62f}, {e * 0.34f, 0.225f, -0.76f}, {e * 0.34f, 0.225f, -0.64f}, grey);
        fin(mb, {e * 0.09f, 0.28f, -0.3f}, {e * 0.09f, 0.28f, -0.58f}, {e * 0.17f, 0.5f, -0.7f}, {e * 0.17f, 0.5f, -0.56f}, dark);
        mb.addBox({e * 0.56f, 0.232f, -0.24f}, {0.018f, 0.018f, 0.3f}, kWhite);              // wingtip rails
        mb.addBox({e * 0.115f, 0.2f, 0.12f}, {0.055f, 0.075f, 0.16f}, dark); mb.addBox({e * 0.115f, 0.2f, 0.203f}, {0.042f, 0.058f, 0.006f}, kDark);
        mb.pushMatrix(); mb.translate({e * 0.05f, 0.235f, -0.6f}); mb.rotateX(-90.0f); mb.addCylinder(Vec3{}, 0.05f, 0.042f, 0.09f, 14, palette::hex("3A3E44"), true, false, flying ? palette::hex("FF9A3C").withAlpha(0.0f) : kDark); mb.popMatrix();
        mb.addCylinder({e * 0.33f, 0.2325f, -0.2f}, 0.035f, 0.035f, 0.002f, 14, palette::hex("1D3F7F"), true); mb.addCylinder({e * 0.33f, 0.235f, -0.2f}, 0.014f, 0.014f, 0.002f, 12, palette::hex("C8302A"), true);
        if (!flying) { mb.addBox({e * 0.1f, 0.1f, -0.14f}, {0.014f, 0.13f, 0.014f}, kWhite); mb.addBox({e * 0.11f, 0.035f, -0.14f}, {0.026f, 0.07f, 0.07f}, kDark); }
    }
    if (!flying) { mb.addBox({0, 0.11f, 0.38f}, {0.012f, 0.15f, 0.012f}, kWhite); mb.addBox({0, 0.03f, 0.38f}, {0.022f, 0.06f, 0.06f}, kDark); }
    mb.popSurface();
    mb.pushSurface(surfaces::Glass); body(mb, {{0.14f, 0.02f, 0.28f, 0.31f}, {0.22f, 0.044f, 0.27f, 0.355f}, {0.36f, 0.044f, 0.25f, 0.35f}, {0.5f, 0.012f, 0.245f, 0.272f}}, 2.0f, palette::hex("4A4430"), palette::hex("4A4430")); mb.popSurface();
}

void destroyer(MeshBuilder& mb) {
    const Color deck = palette::hex("5F686E"), red = palette::hex("7A2E28"), pale = palette::tint(kNavy, 0.1f);
    mb.pushSurface(surfaces::Paint);
    const struct { float z, beam, water, sheer; } r[] = {{-1.8f, 0.25f, 0.2f, 0.22f}, {-1.0f, 0.29f, 0.24f, 0.22f}, {0.5f, 0.29f, 0.22f, 0.25f}, {1.3f, 0.17f, 0.1f, 0.33f}, {1.95f, 0.008f, 0.005f, 0.42f}};
    for (int i = 0; i < 4; ++i) for (float e : {-1.0f, 1.0f}) {
        const auto &a = r[i], &b = r[i + 1];
        const Vec3 a0{e * a.water, -0.12f, a.z}, a1{e * a.water, 0.03f, a.z}, a2{e * a.beam, a.sheer, a.z}, b0{e * b.water, -0.12f, b.z}, b1{e * b.water, 0.03f, b.z}, b2{e * b.beam, b.sheer, b.z};
        if (e > 0) { mb.addQuad(a0, a1, b1, b0, red); mb.addQuad(a1, a2, b2, b1, kNavy); } else { mb.addQuad(b0, b1, a1, a0, red); mb.addQuad(b1, b2, a2, a1, kNavy); }
        if (e > 0) mb.addQuad({-a.beam, a.sheer, a.z}, {-b.beam, b.sheer, b.z}, b2, a2, deck);
    }
    mb.addQuad({-0.2f, -0.12f, -1.8f}, {-0.25f, 0.22f, -1.8f}, {0.25f, 0.22f, -1.8f}, {0.2f, -0.12f, -1.8f}, kNavy);
    const auto tier = [&](float z, float y, float w, float h, float d) { body(mb, {{z - d * 0.5f, w * 0.4f, y, y + h * 0.92f}, {z - d * 0.46f, w * 0.5f, y, y + h}, {z + d * 0.42f, w * 0.5f, y, y + h}, {z + d * 0.5f, w * 0.36f, y, y + h * 0.8f}}, 9.0f, pale, pale); };
    tier(0.32f, 0.22f, 0.46f, 0.22f, 1.0f); tier(0.42f, 0.44f, 0.38f, 0.17f, 0.52f); tier(-0.55f, 0.2f, 0.42f, 0.2f, 0.62f);
    mb.addBox({0, 0.545f, 0.66f}, {0.3f, 0.035f, 0.05f}, palette::hex("2B3A44").withAlpha(0.3f));
    for (float z : {-0.12f, -0.46f}) { tier(z, 0.4f, 0.17f, 0.2f, 0.22f); mb.addBox({0, 0.61f, z}, {0.12f, 0.02f, 0.14f}, kDark); }
    // The mast, its radars and the gun on the foredeck.
    for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({e * 0.07f, 0.6f, 0.28f}); mb.rotateZ(e * 7.0f); mb.addCylinder(Vec3{}, 0.016f, 0.01f, 0.56f, 6, pale, false); mb.popMatrix(); }
    mb.addBox({0, 1.0f, 0.28f}, {0.34f, 0.018f, 0.03f}, pale); mb.addBox({0, 1.12f, 0.28f}, {0.24f, 0.06f, 0.03f}, palette::shade(kNavy, 0.2f)); mb.addCylinder({0, 1.0f, 0.28f}, 0.01f, 0.005f, 0.4f, 5, pale, true);
    mb.addFacetedSphere({0, 0.67f, -0.68f}, Vec3{0.07f}, 7, 14, kWhite);
    tier(1.12f, 0.31f, 0.17f, 0.12f, 0.26f); mb.pushMatrix(); mb.translate({0, 0.385f, 1.2f}); mb.rotateX(82.0f); mb.addCylinder(Vec3{}, 0.014f, 0.011f, 0.34f, 8, palette::shade(kNavy, 0.15f), true); mb.popMatrix();
    for (int i = 0; i < 8; ++i) mb.addBox({(i % 2 ? 0.05f : -0.05f), 0.29f, 0.88f - 0.055f * float(i / 2)}, {0.07f, 0.012f, 0.045f}, palette::shade(deck, 0.2f));      // launch cells
    // Helicopter deck aft, and boats in their davits.
    mb.addCylinder({0, 0.222f, -1.32f}, 0.19f, 0.19f, 0.003f, 20, kWhite, true); mb.addCylinder({0, 0.2245f, -1.32f}, 0.17f, 0.17f, 0.003f, 20, deck, true); for (float e : {-0.05f, 0.05f}) mb.addFlatQuad({e, 0.231f, -1.32f}, 0.02f, 0.16f, kWhite); mb.addFlatQuad({0, 0.231f, -1.32f}, 0.1f, 0.02f, kWhite);
    for (float e : {-1.0f, 1.0f}) mb.addFacetedSphere({e * 0.25f, 0.33f, -0.28f}, {0.03f, 0.026f, 0.11f}, 4, 9, palette::hex("E4702B"));
    pole(mb, {0, 0.22f, -1.76f}, 0.4f, palette::hex("C8302A"));
    mb.popSurface();
}

void submarine(MeshBuilder& mb) {
    const Color black = palette::hex("25282D"), deck = palette::hex("34383E");
    mb.pushSurface(surfaces::Asphalt);
    body(mb, {{-1.5f, 0.015f, -0.1f, -0.04f}, {-1.3f, 0.09f, -0.19f, 0.04f}, {-0.9f, 0.185f, -0.27f, 0.105f}, {0.8f, 0.2f, -0.28f, 0.115f}, {1.25f, 0.165f, -0.24f, 0.085f}, {1.46f, 0.09f, -0.17f, 0.02f}, {1.52f, 0.01f, -0.09f, -0.06f}}, 2.0f, black, black);
    mb.addBox({0, 0.115f, -0.05f}, {0.17f, 0.018f, 1.9f}, deck);
    body(mb, {{0.12f, 0.012f, 0.1f, 0.36f}, {0.2f, 0.05f, 0.1f, 0.385f}, {0.42f, 0.06f, 0.1f, 0.39f}, {0.52f, 0.02f, 0.1f, 0.38f}}, 3.0f, black, black);
    for (float e : {-1.0f, 1.0f}) { fin(mb, {e * 0.05f, 0.29f, 0.42f}, {e * 0.05f, 0.29f, 0.28f}, {e * 0.23f, 0.285f, 0.29f}, {e * 0.23f, 0.285f, 0.39f}, black); fin(mb, {e * 0.05f, -0.06f, -1.12f}, {e * 0.03f, -0.06f, -1.34f}, {e * 0.27f, -0.06f, -1.38f}, {e * 0.27f, -0.06f, -1.26f}, black); }
    fin(mb, {0, 0.0f, -1.12f}, {0, -0.02f, -1.36f}, {0, 0.24f, -1.42f}, {0, 0.24f, -1.28f}, black);
    mb.addCylinder({0, 0.38f, 0.3f}, 0.011f, 0.011f, 0.2f, 6, kNavy, true); mb.addCylinder({0.02f, 0.38f, 0.37f}, 0.008f, 0.006f, 0.27f, 6, kNavy, true); mb.addCylinder({0, 0.38f, 0.22f}, 0.005f, 0.003f, 0.32f, 5, kDark, true);
    for (int i = 0; i < 4; ++i) for (float e : {-0.045f, 0.045f}) mb.addCylinder({e, 0.123f, -0.25f - 0.15f * float(i)}, 0.034f, 0.034f, 0.004f, 12, palette::shade(deck, 0.25f), true);
    mb.popSurface();
}

// --- bases ------------------------------------------------------------------

Vec3 armyPad(const Vec3& f, int which) { return {f.x * (which ? 0.39f : 0.22f), 0.05f, -f.z * 0.32f}; }
Vec3 paradeGround(const Vec3& f) { return {-f.x * 0.04f, 0.036f, f.z * 0.16f}; }
float airStripZ(const Vec3& f) { return -f.z * 0.32f; }

void armyBase(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    ground(mb, {0, 0.024f, 0}, f.x, f.z, palette::hex("6B6A5C"));
    const Color brick = palette::hex("93705A");
    // The square, with its marks to fall in on, and the colours flying.
    const Vec3 sq = paradeGround(f);
    ground(mb, {sq.x, 0.032f, sq.z}, f.x * 0.42f, f.z * 0.36f, palette::hex("4A4C50"));
    for (float e : {-1.0f, 1.0f}) { paint(mb, {sq.x, 0.038f, sq.z + e * f.z * 0.17f}, f.x * 0.4f, 0.03f); paint(mb, {sq.x + e * f.x * 0.2f, 0.038f, sq.z}, 0.03f, f.z * 0.34f); }
    pole(mb, {sq.x, 0, sq.z - f.z * 0.2f}, 1.9f, palette::hex("B3261E"));
    // Barrack blocks down one side, headquarters at the end.
    for (int i = 0; i < 3; ++i) hut(mb, {-f.x * 0.39f, 0, -f.z * 0.34f + f.z * 0.29f * float(i)}, f.x * 0.17f, f.z * 0.2f, 0.0f, brick);
    buildingmesh::parts::block(mb, {f.x * 0.33f, 0, f.z * 0.2f}, {f.x * 0.2f, 2.1f, f.z * 0.24f}, 2, palette::hex("B5A98E"), 1.7f, true);
    // Tank sheds along the back, some with their engines running outside.
    for (int i = 0; i < 4; ++i) {
        const Vec3 at{-f.x * 0.2f + 0.86f * float(i), 0, -f.z * 0.39f};
        mb.addGroundedBox(at + Vec3{0, 0, -0.38f}, {0.8f, 0.7f, 0.08f}, kDrab); for (float e : {-0.38f, 0.38f}) mb.addGroundedBox(at + Vec3{e, 0, 0}, {0.05f, 0.7f, 0.8f}, kDrab);
        mb.pushMatrix(); mb.translate(at + Vec3{0, 0.74f, 0}); mb.rotateX(5.0f); mb.addBox(Vec3{}, {0.86f, 0.04f, 0.92f}, palette::hex("5B6250")); mb.popMatrix();
        mb.pushMatrix(); mb.translate(at + Vec3{0, 0.03f, i % 2 ? 0.72f : 0.06f}); tank(mb); mb.popMatrix();
    }
    for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate({-f.x * 0.2f + 0.52f * float(i), 0.03f, -f.z * 0.12f}); mb.rotateY(90.0f * 0.0f); armyTruck(mb); mb.popMatrix(); }
    for (int i = 0; i < 2; ++i) {
        const Vec3 p = armyPad(f, i);
        mb.addCylinder({p.x, 0.026f, p.z}, 0.6f, 0.6f, 0.012f, 28, palette::hex("55575B"), true); mb.addCylinder({p.x, 0.036f, p.z}, 0.5f, 0.5f, 0.004f, 28, kWhite, true); mb.addCylinder({p.x, 0.038f, p.z}, 0.46f, 0.46f, 0.005f, 28, palette::hex("55575B"), true);
        for (float e : {-0.11f, 0.11f}) paint(mb, {p.x + e, 0.05f, p.z}, 0.05f, 0.36f); paint(mb, {p.x, 0.05f, p.z}, 0.22f, 0.05f);
    }
    // Watchtowers at two corners.
    for (float e : {-1.0f, 1.0f}) {
        const Vec3 t{e * (f.x * 0.5f - 0.25f), 0, f.z * 0.5f - 0.28f};
        for (float x : {-0.12f, 0.12f}) for (float z : {-0.12f, 0.12f}) mb.addCylinder(t + Vec3{x, 0, z}, 0.02f, 0.02f, 1.15f, 6, palette::hex("6B5238"), false);
        mb.addGroundedBox(t + Vec3{0, 1.15f, 0}, {0.38f, 0.16f, 0.38f}, kOlive); for (float x : {-0.17f, 0.17f}) for (float z : {-0.17f, 0.17f}) mb.addBox(t + Vec3{x, 1.42f, z}, {0.025f, 0.24f, 0.025f}, kOlive);
        mb.pushSurface(surfaces::Tile); mb.addPyramid(t + Vec3{0, 1.53f, 0}, {0.48f, 0, 0.48f}, 0.2f, palette::hex("5B6250")); mb.popSurface();
    }
    // An assault course nobody enjoys.
    for (int i = 0; i < 4; ++i) mb.addGroundedBox({f.x * 0.1f + 0.3f * float(i), 0, f.z * 0.42f}, {0.05f, 0.16f + 0.07f * float(i % 3), 0.34f}, palette::jitter(palette::hex("8A6238"), rng, 0.06f));
    perimeter(mb, f, -f.x * 0.1f);
}

void airBase(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    (void)rng;
    mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.022f, 0}, f.x, f.z, palette::hex("66814A")); mb.popSurface();
    const float z = airStripZ(f), half = f.x * 0.5f;
    ground(mb, {0, 0.03f, z}, f.x * 0.98f, 1.15f, palette::hex("3B3D41"));
    for (float e : {-1.0f, 1.0f}) { paint(mb, {0, 0.037f, z + e * 0.53f}, f.x * 0.96f, 0.035f); for (int i = 0; i < 6; ++i) if (i != 2 && i != 3) paint(mb, {e * (half - 0.5f), 0.037f, z + (float(i) - 2.5f) * 0.16f}, 0.55f, 0.08f); }
    for (float x = -half + 1.3f; x < half - 1.2f; x += 0.75f) paint(mb, {x, 0.037f, z}, 0.4f, 0.05f);
    mb.pushSurface(surfaces::Lamp); for (float x = -half + 0.2f; x < half; x += 0.7f) for (float e : {-1.0f, 1.0f}) mb.addBox({x, 0.055f, z + e * 0.62f}, {0.045f, 0.045f, 0.045f}, palette::hex("F6F2DC")); mb.popSurface();
    // Hard standing, hardened shelters with a jet in each, and a line outside.
    ground(mb, {-f.x * 0.08f, 0.028f, f.z * 0.12f}, f.x * 0.8f, f.z * 0.46f, palette::hex("8A8B87"));
    paint(mb, {0, 0.036f, -f.z * 0.05f}, f.x * 0.76f, 0.04f, palette::hex("E3B52C"));
    for (int i = 0; i < 4; ++i) {
        const Vec3 at{-f.x * 0.4f + 1.75f * float(i), 0.02f, f.z * 0.27f};
        mb.pushMatrix(); mb.translate(at); mb.rotateY(180.0f); arch(mb, Vec3{}, 1.6f, 1.75f, 0.82f, palette::hex("7C8468")); mb.popMatrix();
        mb.pushMatrix(); mb.translate({at.x, 0.03f, i % 2 ? f.z * 0.06f : at.z - 0.1f}); mb.rotateY(180.0f); jet(mb, false); mb.popMatrix();
    }
    // Operations block, tower and radar under its dome.
    buildingmesh::parts::block(mb, {f.x * 0.36f, 0, f.z * 0.28f}, {f.x * 0.2f, 1.05f, f.z * 0.26f}, 1, palette::hex("B9B39F"), 1.8f, true);
    mb.addGroundedBox({f.x * 0.27f, 0, f.z * 0.1f}, {0.42f, 1.7f, 0.42f}, kConcrete); mb.pushSurface(surfaces::Glass); mb.addGroundedBox({f.x * 0.27f, 1.7f, f.z * 0.1f}, {0.6f, 0.3f, 0.6f}, palette::hex("4F7C93").withAlpha(0.0f)); mb.popSurface(); mb.addBox({f.x * 0.27f, 2.03f, f.z * 0.1f}, {0.7f, 0.06f, 0.7f}, kDark);
    mb.addCylinder({f.x * 0.42f, 0, f.z * 0.02f}, 0.24f, 0.24f, 0.5f, 16, kConcrete, true); mb.addFacetedSphere({f.x * 0.42f, 0.8f, f.z * 0.02f}, Vec3{0.38f}, 10, 20, kWhite);
    for (int i = 0; i < 2; ++i) mb.addCylinder({f.x * 0.45f, 0, f.z * (0.40f - 0.0f) - 0.5f * float(i)}, 0.2f, 0.2f, 0.42f, 18, palette::hex("D8DADB"), true);
    pole(mb, {f.x * 0.23f, 0, f.z * 0.42f}, 1.7f, palette::hex("5E93C8"));
    perimeter(mb, f, f.x * 0.12f);
}

void navalYard(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    // The quay stands on a wall that goes down into the water. The sea is at -Z.
    mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, -2.6f, 0}, {f.x + 0.06f, 2.63f, f.z + 0.06f}, palette::hex("8F8C82")); mb.popSurface();
    ground(mb, {0, 0.04f, 0}, f.x, f.z, palette::hex("6E7072"));
    // A dry dock with a submarine in for repair.
    const float dx = -f.x * 0.22f, dw = 1.05f, dl = f.z * 0.72f, dz = -f.z * 0.12f;
    mb.addFlatQuad({dx, 0.046f, dz}, dw, dl, palette::hex("3B3F42"));
    for (float e : {-1.0f, 1.0f}) { mb.addGroundedBox({dx + e * (dw * 0.5f + 0.06f), 0.04f, dz}, {0.12f, 0.2f, dl}, kConcrete); for (int i = 0; i < 6; ++i) mb.addBox({dx + e * (dw * 0.5f + 0.06f), 0.25f, dz - dl * 0.45f + dl * 0.18f * float(i)}, {0.07f, 0.05f, 0.07f}, palette::hex("E3B52C")); }
    mb.pushMatrix(); mb.translate({dx, 0.36f, dz + 0.1f}); mb.scale(0.95f); submarine(mb); mb.popMatrix();
    for (int i = 0; i < 5; ++i) mb.addGroundedBox({dx, 0.045f, dz - 1.0f + 0.5f * float(i)}, {0.3f, 0.07f, 0.1f}, palette::hex("8A6238"));
    // The big gantry crane straddling it, painted the way they are.
    const Color yellow = palette::hex("E0A92B");
    for (float e : {-1.0f, 1.0f}) for (float k : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({dx + e * 0.86f, 0.04f, dz + k * 0.34f}); mb.rotateX(-k * 7.0f); mb.addGroundedBox(Vec3{}, {0.1f, 2.5f, 0.1f}, yellow); mb.popMatrix(); }
    for (float k : {-0.07f, 0.07f}) mb.addBox({dx, 2.55f, dz + k}, {2.1f, 0.16f, 0.07f}, yellow);
    mb.addBox({dx + 0.3f, 2.42f, dz}, {0.3f, 0.16f, 0.26f}, kDark); mb.addBox({dx + 0.3f, 1.6f, dz}, {0.012f, 1.5f, 0.012f}, kDark);
    // Assembly hall, stores, headquarters.
    const Vec3 hall{f.x * 0.2f, 0, -f.z * 0.05f};
    mb.addGroundedBox(hall, {f.x * 0.26f, 1.7f, f.z * 0.5f}, palette::hex("7F93A3")); mb.pushSurface(surfaces::Metal); mb.addGableRoof(hall + Vec3{0, 1.7f, 0}, {f.x * 0.26f, 0, f.z * 0.5f}, 0.42f, palette::hex("596773"), true, 0.06f, palette::hex("7F93A3"), surfaces::Metal); mb.popSurface();
    mb.addBox(hall + Vec3{0, 0.75f, -f.z * 0.25f - 0.012f}, {f.x * 0.19f, 1.4f, 0.03f}, palette::hex("3E4C58")); for (int i = 0; i < 7; ++i) mb.addBox(hall + Vec3{0, 0.18f + 0.19f * float(i), -f.z * 0.25f - 0.03f}, {f.x * 0.19f, 0.02f, 0.012f}, palette::hex("56646F"));
    buildingmesh::parts::block(mb, {f.x * 0.38f, 0, f.z * 0.28f}, {f.x * 0.18f, 2.1f, f.z * 0.28f}, 2, palette::hex("9A5A48"), 1.7f, true);
    hut(mb, {-f.x * 0.08f, 0, f.z * 0.37f}, f.x * 0.26f, f.z * 0.16f, 0.0f, palette::hex("9A7A62"));
    // Bollards and ladders along the quay, an anchor by the gate, the ensign.
    for (float x = -f.x * 0.46f; x < f.x * 0.48f; x += 0.7f) { mb.addCylinder({x, 0.04f, -f.z * 0.47f}, 0.045f, 0.035f, 0.13f, 10, kDark, true); mb.addBox({x + 0.3f, -0.4f, -f.z * 0.5f - 0.045f}, {0.1f, 1.0f, 0.02f}, kDark); }
    for (int i = 0; i < 7; ++i) mb.addGroundedBox({f.x * 0.42f, 0.04f, -f.z * 0.4f + 0.23f * float(i)}, {0.42f, 0.18f * float(1 + rng.range(0, 3)), 0.2f}, palette::jitter(palette::hex("6E7F8C"), rng, 0.1f));
    mb.addCylinder({f.x * 0.16f, 0.04f, f.z * 0.43f}, 0.022f, 0.022f, 0.5f, 8, kDark, true); mb.addBox({f.x * 0.16f, 0.46f, f.z * 0.43f}, {0.24f, 0.03f, 0.03f}, kDark); for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({f.x * 0.16f + e * 0.1f, 0.13f, f.z * 0.43f}); mb.rotateZ(-e * 38.0f); mb.addBox(Vec3{}, {0.04f, 0.2f, 0.04f}, kDark); mb.popMatrix(); }
    pole(mb, {f.x * 0.26f, 0.04f, f.z * 0.44f}, 1.8f, palette::hex("F2F2F0"));
    const float x = f.x * 0.5f - 0.03f, zf = f.z * 0.5f - 0.03f; wire(mb, {-x, 0.04f, zf}, {f.x * 0.02f, 0.04f, zf}); wire(mb, {f.x * 0.14f, 0.04f, zf}, {x, 0.04f, zf});
}

} // namespace cityscape::militarymesh
