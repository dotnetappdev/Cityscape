#include "mesh/aircraft_mesh.h"

#include <cmath>
#include <vector>

namespace cityscape::aircraftmesh {
namespace {

struct Ring { float z, y, rx, ry; };
// A body of rings from tail to nose, smooth all round.
void tube(MeshBuilder& mb, const std::vector<Ring>& rings, const Color& top, const Color& belly) {
    constexpr int n = 16;
    auto at = [](const Ring& r, int k) { const float a = float(k) / float(n) * kTwoPi; return Vec3{std::cos(a) * r.rx, r.y + std::sin(a) * r.ry, r.z}; };
    auto out = [](int k) { const float a = float(k) / float(n) * kTwoPi; return Vec3{std::cos(a), std::sin(a), 0.0f}; };
    for (size_t i = 0; i + 1 < rings.size(); ++i)
        for (int k = 0; k < n; ++k) {
            const Vec3 a = at(rings[i], k), b = at(rings[i], k + 1), c = at(rings[i + 1], k + 1), d = at(rings[i + 1], k);
            const Color col = out(k).y + out(k + 1).y < -0.7f ? belly : top;
            mb.addSmoothTriangle({a, b, c}, {out(k), out(k + 1), out(k + 1)}, {col, col, col});
            mb.addSmoothTriangle({a, c, d}, {out(k), out(k + 1), out(k)}, {col, col, col});
        }
}
// A flat wing with a little thickness: root and tip, front to back.
void wing(MeshBuilder& mb, Vec3 rootFront, Vec3 rootBack, Vec3 tipFront, Vec3 tipBack, float thick, const Color& c) {
    const Vec3 up{0, thick, 0};
    auto both = [&](Vec3 p, Vec3 q, Vec3 r, Vec3 s) { mb.addQuad(p, q, r, s, c); mb.addQuad(s, r, q, p, c); };
    both(rootFront + up, rootBack + up, tipBack, tipFront);
    both(rootFront, tipFront, tipBack, rootBack);
    both(rootFront, rootFront + up, tipFront, tipFront);
}

} // namespace

void airliner(MeshBuilder& mb, const Color& brand) {
    const Color white = palette::hex("EEF0F1"), grey = palette::hex("A9AFB4");
    mb.pushSurface(surfaces::Paint);
    tube(mb, {{-1.18f, 0.40f, 0.012f, 0.02f}, {-0.95f, 0.36f, 0.055f, 0.06f}, {-0.55f, 0.31f, 0.115f, 0.115f}, {0.62f, 0.30f, 0.12f, 0.12f}, {0.86f, 0.29f, 0.105f, 0.105f}, {1.02f, 0.275f, 0.065f, 0.065f}, {1.09f, 0.265f, 0.006f, 0.006f}}, white, grey);
    for (float e : {-1.0f, 1.0f}) {
        wing(mb, {e * 0.10f, 0.23f, 0.24f}, {e * 0.10f, 0.23f, -0.20f}, {e * 1.10f, 0.30f, -0.34f}, {e * 1.10f, 0.30f, -0.46f}, 0.03f, grey);
        wing(mb, {e * 0.04f, 0.39f, -0.86f}, {e * 0.04f, 0.39f, -1.06f}, {e * 0.42f, 0.42f, -1.08f}, {e * 0.42f, 0.42f, -1.17f}, 0.018f, grey);
        wing(mb, {e * 1.10f, 0.30f, -0.34f}, {e * 1.10f, 0.30f, -0.46f}, {e * 1.13f, 0.42f, -0.44f}, {e * 1.13f, 0.42f, -0.49f}, 0.0f, brand);
        mb.pushMatrix(); mb.translate({e * 0.42f, 0.17f, -0.10f}); mb.rotateX(90.0f);
        mb.addCylinder(Vec3{}, 0.056f, 0.07f, 0.24f, 16, white, true, true, palette::hex("24272B"));
        mb.popMatrix();
        mb.addBox({e * 0.42f, 0.235f, 0.0f}, {0.02f, 0.05f, 0.16f}, grey);
        for (int i = 0; i < 17; ++i) mb.addBox({e * 0.117f, 0.335f, 0.66f - float(i) * 0.072f}, {0.012f, 0.026f, 0.026f}, palette::hex("27303A").withAlpha(0.06f));
        mb.addBox({e * 0.119f, 0.285f, 0.05f}, {0.006f, 0.02f, 1.3f}, brand);
        for (float z : {-0.09f}) { mb.addBox({e * 0.15f, 0.09f, z}, {0.02f, 0.16f, 0.02f}, grey); mb.addBox({e * 0.15f, 0.045f, z}, {0.05f, 0.09f, 0.09f}, palette::hex("1E1F22")); }
    }
    // Fin.
    const Vec3 a{0, 0.40f, -0.72f}, b{0, 0.40f, -1.08f}, c{0, 0.80f, -1.22f}, d{0, 0.80f, -1.06f};
    for (float x : {-0.012f, 0.012f}) { const Vec3 o{x, 0, 0}; if (x > 0) mb.addQuad(a + o, b + o, c + o, d + o, brand); else mb.addQuad(d + o, c + o, b + o, a + o, brand); }
    mb.addQuad(a + Vec3{-0.012f, 0, 0}, a + Vec3{0.012f, 0, 0}, d + Vec3{0.012f, 0, 0}, d + Vec3{-0.012f, 0, 0}, brand);
    mb.addBox({0, 0.09f, 0.72f}, {0.02f, 0.14f, 0.02f}, grey);
    mb.addBox({0, 0.04f, 0.72f}, {0.05f, 0.08f, 0.08f}, palette::hex("1E1F22"));
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0, 0.345f, 0.93f}, {0.13f, 0.035f, 0.05f}, palette::hex("1C242C"));
    mb.popSurface();
}

void lightAircraft(MeshBuilder& mb) {
    const Color white = palette::hex("F0EEE6"), red = palette::hex("B8352C");
    mb.pushSurface(surfaces::Paint);
    tube(mb, {{-0.62f, 0.27f, 0.012f, 0.03f}, {-0.2f, 0.24f, 0.06f, 0.07f}, {0.1f, 0.24f, 0.085f, 0.1f}, {0.34f, 0.21f, 0.07f, 0.065f}, {0.44f, 0.2f, 0.03f, 0.03f}}, white, red);
    for (float e : {-1.0f, 1.0f}) {
        wing(mb, {e * 0.02f, 0.335f, 0.2f}, {e * 0.02f, 0.335f, -0.02f}, {e * 0.78f, 0.36f, 0.17f}, {e * 0.78f, 0.36f, 0.01f}, 0.02f, white);
        wing(mb, {e * 0.01f, 0.28f, -0.48f}, {e * 0.01f, 0.28f, -0.62f}, {e * 0.24f, 0.28f, -0.52f}, {e * 0.24f, 0.28f, -0.62f}, 0.012f, red);
        mb.addBox({e * 0.12f, 0.1f, 0.06f}, {0.015f, 0.14f, 0.02f}, palette::hex("8B9298"));
        mb.addBox({e * 0.14f, 0.045f, 0.06f}, {0.03f, 0.09f, 0.09f}, palette::hex("1E1F22"));
    }
    mb.addBox({0, 0.36f, -0.56f}, {0.014f, 0.2f, 0.12f}, red);
    mb.addBox({0, 0.045f, 0.32f}, {0.03f, 0.08f, 0.08f}, palette::hex("1E1F22"));
    mb.addBox({0, 0.2f, 0.455f}, {0.42f, 0.03f, 0.008f}, palette::hex("2A2C30"));
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0, 0.295f, 0.12f}, {0.15f, 0.06f, 0.2f}, palette::hex("22303A"));
    mb.popSurface();
}

void helicopter(MeshBuilder& mb, const Color& body, const Color& trim) {
    mb.pushSurface(surfaces::Paint);
    tube(mb, {{-0.92f, 0.36f, 0.018f, 0.022f}, {-0.35f, 0.33f, 0.035f, 0.04f}, {-0.2f, 0.28f, 0.115f, 0.12f}, {0.12f, 0.25f, 0.14f, 0.145f}, {0.24f, 0.24f, 0.135f, 0.135f}}, body, trim);
    mb.addBox({0, 0.41f, -0.04f}, {0.12f, 0.09f, 0.32f}, trim);
    mb.addCylinder({0, 0.44f, -0.02f}, 0.022f, 0.018f, 0.09f, 8, palette::hex("3A3D42"), true);
    const Vec3 a{0, 0.34f, -0.8f}, b{0, 0.34f, -0.93f}, c{0, 0.56f, -1.02f}, d{0, 0.56f, -0.93f};
    mb.addQuad(a, b, c, d, trim); mb.addQuad(d, c, b, a, trim);
    mb.addBox({0, 0.37f, -0.72f}, {0.26f, 0.012f, 0.07f}, trim);
    for (float e : {-1.0f, 1.0f}) {
        mb.addBox({e * 0.13f, 0.025f, 0.02f}, {0.02f, 0.02f, 0.56f}, palette::hex("3A3D42"));
        for (float z : {-0.12f, 0.14f}) mb.addBox({e * 0.115f, 0.08f, z}, {0.014f, 0.11f, 0.014f}, palette::hex("3A3D42"));
        mb.addBox({e * 0.138f, 0.255f, 0.0f}, {0.012f, 0.035f, 0.3f}, trim);
    }
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    tube(mb, {{0.24f, 0.24f, 0.135f, 0.135f}, {0.34f, 0.22f, 0.11f, 0.11f}, {0.42f, 0.2f, 0.055f, 0.055f}, {0.44f, 0.19f, 0.004f, 0.004f}}, palette::hex("22303A"), trim);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.128f, 0.315f, 0.1f}, {0.014f, 0.08f, 0.14f}, palette::hex("22303A"));
    mb.popSurface();
}

} // namespace cityscape::aircraftmesh
