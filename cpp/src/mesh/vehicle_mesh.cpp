#include "math/scale.h"
#include "mesh/vehicle_mesh.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cityscape::vehiclemesh {
namespace {

// Alpha below 1 marks an emissive surface, which the shader lifts after dark.
// Only genuine light sources use it: headlamps, tail lamps and beacons.
Color lamp(const Color& c) { return c.withAlpha(0.0f); }

const Color kGlass = palette::hex("2E3A44");
const Color kTyre  = palette::hex("1E1E22");
const Color kHub   = palette::hex("9A9AA2");

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) {
    return options[size_t(rng.range(0, int(N)))];
}

// Four wheels at the corners of a given wheelbase.
// How finely curves are cut: 1 for traffic seen close to, 0 for parked cars.
int gDetail = 1;

// A smooth skin over cross-sections from tail to nose. Each is a rounded box
// from its sill to its top; `square` is how boxy, 2 being an ellipse.
struct Section { float z, half, lo, hi; };
Section between(const std::vector<Section>& p, float t) {
    const int n = int(p.size()), i = std::clamp(int(t), 0, n - 2); const float u = t - float(i);
    const Section &a = p[size_t(std::max(0, i - 1))], &b = p[size_t(i)], &c = p[size_t(i + 1)], &d = p[size_t(std::min(n - 1, i + 2))];
    const auto spline = [&](float w, float x, float y, float z) { const float m0 = (y - w) * 0.36f, m1 = (z - x) * 0.36f, u2 = u * u, u3 = u2 * u; return x * (2 * u3 - 3 * u2 + 1) + m0 * (u3 - 2 * u2 + u) + y * (3 * u2 - 2 * u3) + m1 * (u3 - u2); };
    return {lerpf(b.z, c.z, u), spline(a.half, b.half, c.half, d.half), spline(a.lo, b.lo, c.lo, d.lo), spline(a.hi, b.hi, c.hi, d.hi)};
}
Vec3 onShell(const Section& s, float a, float square, float grow) {
    const float c = std::cos(a), k = std::sin(a), e = 2.0f / square;
    return {-std::copysign(std::pow(std::fabs(c), e), c) * (s.half + grow), s.lo + std::pow(std::max(0.0f, k), e) * (s.hi - s.lo + grow), s.z};
}
// The part of a shell between two places along it (in sections) and two angles
// round it: 0 the left sill, half a turn the right.
void shell(MeshBuilder& mb, const std::vector<Section>& p, float square, const Color& c, float t0 = 0.0f, float t1 = -1.0f, float a0 = 0.0f, float a1 = kPi, float grow = 0.0f) {
    if (t1 < 0.0f) t1 = float(p.size() - 1);
    const int rows = std::max(1, int((t1 - t0) * (gDetail ? 3.0f : 1.5f) + 0.5f)), cols = std::max(2, int((a1 - a0) / kPi * (gDetail ? 18.0f : 10.0f) + 0.5f));
    std::vector<Vec3> at, n; std::vector<Color> col;
    for (int i = 0; i <= rows; ++i)
        for (int k = 0; k <= cols; ++k) {
            const float t = lerpf(t0, t1, float(i) / float(rows)), a = lerpf(a0, a1, float(k) / float(cols)), dt = 0.03f, da = 0.05f;
            const float tl = std::max(0.0f, t - dt), th = std::min(float(p.size() - 1), t + dt), al = std::max(0.0f, a - da), ah = std::min(kPi, a + da);
            const Vec3 along = onShell(between(p, th), a, square, grow) - onShell(between(p, tl), a, square, grow), round = onShell(between(p, t), ah, square, grow) - onShell(between(p, t), al, square, grow);
            const Vec3 out = cross(along, round);
            at.push_back(onShell(between(p, t), a, square, grow));
            n.push_back(out.length() > 1e-9f ? out.normalised() : Vec3{0, 1, 0});
            col.push_back(c);
        }
    mb.addGrid(at, n, col, cols + 1);
}
void shellEnd(MeshBuilder& mb, const Section& s, float square, float facing, const Color& c) {
    const int cols = gDetail ? 14 : 8; const Vec3 mid{0, (s.lo + s.hi) * 0.5f, s.z};
    for (int k = 0; k < cols; ++k) { const Vec3 a = onShell(s, kPi * float(k) / float(cols), square, 0), b = onShell(s, kPi * float(k + 1) / float(cols), square, 0); if (facing > 0) mb.addTriangle(mid, b, a, c); else mb.addTriangle(mid, a, b, c); }
    const Vec3 l{-s.half, s.lo, s.z}, r{s.half, s.lo, s.z}; if (facing > 0) mb.addTriangle(mid, l, r, c); else mb.addTriangle(mid, r, l, c);
}
void bead(MeshBuilder& mb, const Vec3& at, const Vec3& r, const Color& c) { mb.addFacetedSphere(at, r, gDetail ? 5 : 3, gDetail ? 10 : 6, c); }

// Which corners belong to a wheel, so that it can turn.
std::vector<vehiclemesh::Wheel> gWheels;
void turns(const MeshBuilder& mb, size_t from, bool front) {
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi = lo * -1.0f; const auto& v = mb.vertices(); for (size_t i = from; i < v.size(); ++i) { const Vec3& p = v[i].position; lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    gWheels.push_back({uint32_t(from), uint32_t(v.size()), front, (lo + hi) * 0.5f, (hi.y - lo.y) * 0.5f});
}

// Four wheels at the corners: tyre, rim, spokes and a dark arch behind each.
void wheels(MeshBuilder& mb, float halfWidth, float frontZ, float rearZ, float radius) {
    const int sides = gDetail ? 18 : 9;
    for (int i = 0; i < 4; ++i) {
        const float e = i < 2 ? -1.0f : 1.0f, z = i % 2 == 0 ? rearZ : frontZ;
        mb.pushMatrix();
        mb.translate({e * halfWidth, radius, z});
        mb.rotateZ(-e * 90.0f);                      // +y now points out of the car
        mb.addCylinder({0.0f, -0.05f, 0.0f}, radius * 1.17f, radius * 1.17f, 0.062f, sides, palette::hex("101114"), true, false);
        const size_t from = mb.vertices().size();
        mb.addCylinder({0.0f, -0.03f, 0.0f}, radius, radius, 0.05f, sides, kTyre, false);
        mb.addCylinder({0.0f, 0.02f, 0.0f}, radius, radius * 0.86f, 0.012f, sides, kTyre, true);
        mb.pushSurface(surfaces::Metal);
        mb.addCylinder({0.0f, 0.028f, 0.0f}, radius * 0.64f, radius * 0.6f, 0.007f, sides, kHub, true, false, palette::hex("4A4D52"));
        if (gDetail) for (int k = 0; k < 5; ++k) { mb.pushMatrix(); mb.rotateY(float(k) * 72.0f); mb.addBox({radius * 0.3f, 0.036f, 0.0f}, {radius * 0.56f, 0.007f, radius * 0.17f}, palette::hex("C6C9CE")); mb.popMatrix(); }
        mb.popSurface();
        mb.popMatrix(); turns(mb, from, z == frontZ && frontZ > 0.0f);
    }
}

void beacon(MeshBuilder& mb, const Vec3& at, const Color& color) {
    mb.addBox(at, {0.26f, 0.055f, 0.1f}, lamp(color));
}

// A shape swept from a side view: each point is how far along, how high and
// how wide. Everything with a bonnet, a windscreen or a sloping tail is one.
struct Station { float z, y, half; };
void sweep(MeshBuilder& mb, const std::vector<Station>& p, float floor, float floorHalf, const Color& c) {
    for (size_t i = 0; i + 1 < p.size(); ++i) {       // from the nose back
        const Station &a = p[i], &b = p[i + 1];
        const Vec3 aL{-a.half, a.y, a.z}, aR{a.half, a.y, a.z}, bL{-b.half, b.y, b.z}, bR{b.half, b.y, b.z};
        const Vec3 fL{-floorHalf, floor, a.z}, fR{floorHalf, floor, a.z}, gL{-floorHalf, floor, b.z}, gR{floorHalf, floor, b.z};
        if (std::fabs(a.z - b.z) + std::fabs(a.y - b.y) > 1e-4f) mb.addQuad(aL, aR, bR, bL, c);
        if (std::fabs(a.z - b.z) > 1e-4f) {
            mb.addQuad(fR, gR, bR, aR, c);
            mb.addQuad(gL, fL, aL, bL, c);
        }
    }
    const Station &n = p.front(), &t = p.back();
    if (n.y > floor + 1e-3f) mb.addQuad({-floorHalf, floor, n.z}, {floorHalf, floor, n.z}, {n.half, n.y, n.z}, {-n.half, n.y, n.z}, c);
    if (t.y > floor + 1e-3f) mb.addQuad({floorHalf, floor, t.z}, {-floorHalf, floor, t.z}, {-t.half, t.y, t.z}, {t.half, t.y, t.z}, c);
}

// Lamps, number plates and bumpers at both ends.
void ends(MeshBuilder& mb, float half, float nose, float tail, float y) {
    for (float e : {-1.0f, 1.0f}) {
        mb.addBox({e * half * 0.72f, y, nose}, {half * 0.42f, 0.05f, 0.02f}, lamp(palette::hex("F2EDD0")));
        mb.addBox({e * half * 0.76f, y + 0.02f, tail}, {half * 0.34f, 0.055f, 0.02f}, lamp(palette::hex("B32A2A")));
    }
    mb.addBox({0.0f, y - 0.05f, nose + 0.004f}, {half * 1.9f, 0.035f, 0.02f}, palette::hex("2A2C30"));
    mb.addBox({0.0f, y - 0.05f, tail - 0.004f}, {half * 1.9f, 0.035f, 0.02f}, palette::hex("2A2C30"));
    mb.addBox({0.0f, y - 0.02f, nose + 0.012f}, {0.11f, 0.026f, 0.01f}, palette::hex("E9E9E2"));
    mb.addBox({0.0f, y - 0.01f, tail - 0.012f}, {0.11f, 0.026f, 0.01f}, palette::hex("E3C648"));
}

enum class Body { Saloon, Hatch, Estate, Suv, Sports };

void car(MeshBuilder& mb, Rng& rng, const Color& body, bool withBeacon, const Color& beaconColor,
         bool taxiSign = false, Body shape = Body::Saloon) {
    const bool suv = shape == Body::Suv, low = shape == Body::Sports;
    const float w = suv ? 0.215f : 0.2f, L = shape == Body::Hatch ? 0.41f : low ? 0.46f : suv ? 0.47f : 0.48f;
    const float sill = suv ? 0.095f : 0.066f, belt = suv ? 0.30f : low ? 0.212f : 0.246f, hood = belt - (suv ? 0.012f : low ? 0.03f : 0.022f), boot = shape == Body::Saloon ? belt - 0.006f : low ? belt + 0.006f : belt;
    const float roof = suv ? 0.455f : low ? 0.335f : 0.40f, r = suv ? 0.094f : 0.082f, axle = L * 0.62f;
    const Color dark = palette::hex("17191C"), trim = palette::hex("2A2D31");
    mb.pushSurface(surfaces::Paint);
    // Bodywork: rounded at both ends, widest over the wheels.
    const std::vector<Section> hull{{-L, w * 0.70f, sill + 0.045f, boot - 0.075f}, {-L + 0.018f, w * 0.86f, sill + 0.012f, boot - 0.022f}, {-L + 0.075f, w * 0.95f, sill, boot}, {-axle, w * 1.02f, sill, belt + 0.004f},
                                    {-L * 0.25f, w * 0.985f, sill, belt}, {L * 0.18f, w * 0.985f, sill, belt}, {L * 0.42f, w * 1.0f, sill, belt - 0.006f}, {axle, w * 1.02f, sill, hood}, {L - 0.085f, w * 0.95f, sill, hood - 0.022f},
                                    {L - 0.022f, w * 0.84f, sill + 0.01f, hood - 0.058f}, {L, w * 0.64f, sill + 0.045f, hood - 0.095f}};
    const float round = low ? 3.2f : suv ? 5.0f : 4.0f;
    shell(mb, hull, round, body);
    shellEnd(mb, hull.back(), round, 1.0f, body); shellEnd(mb, hull.front(), round, -1.0f, body);
    mb.addFlatQuad({0, sill + 0.004f, 0}, w * 1.7f, L * 1.7f, dark);
    // The cabin, one curve from bonnet to boot.
    float f0 = L * 0.46f, f1 = L * 0.10f, b1 = -L * 0.40f, b0 = -L * 0.76f;
    if (shape == Body::Hatch)  { f0 = L * 0.52f; f1 = L * 0.14f; b1 = -L * 0.62f; b0 = -L * 0.97f; }
    if (shape == Body::Estate) { b1 = -L * 0.82f; b0 = -L * 0.975f; }
    if (suv)                   { f0 = L * 0.50f; f1 = L * 0.18f; b1 = -L * 0.80f; b0 = -L * 0.965f; }
    if (low)                   { f0 = L * 0.36f; f1 = -L * 0.04f; b1 = -L * 0.32f; b0 = -L * 0.86f; }
    const float in = w * 0.93f, base = belt - 0.03f;
    const std::vector<Section> top{{b0, in * 0.90f, base, belt + 0.004f}, {lerpf(b0, b1, 0.5f), in * 0.95f, base, lerpf(belt, roof, shape == Body::Saloon || low ? 0.60f : 0.72f)}, {b1, in * 0.97f, base, roof - 0.008f}, {lerpf(b1, f1, 0.5f), in, base, roof}, {f1, in * 0.98f, base, roof - 0.012f}, {lerpf(f1, f0, 0.5f), in * 0.97f, base, lerpf(belt, roof, 0.52f)}, {f0, in * 0.93f, base, belt - 0.004f}};
    const float boxy = 2.9f;
    mb.pushSurface(surfaces::Glass);
    shell(mb, top, boxy, kGlass);
    mb.popSurface();
    // Roof, the rails that run down into the screen pillars, and door pillars.
    const float a = kPi * 0.27f;
    shell(mb, top, boxy, body, 1.72f, 4.2f, a, kPi - a, 0.004f);
    for (int side = 0; side < 2; ++side) {
        const float lo = side ? kPi - a : a - 0.17f, hi = side ? kPi - a + 0.17f : a;
        shell(mb, top, boxy, body, 0.0f, 6.0f, lo, hi, 0.004f);
        const float s0 = side ? kPi - a : 0.0f, s1 = side ? kPi : a;
        shell(mb, top, boxy, dark, 2.93f, 3.12f, s0, s1, 0.003f);
        if (shape != Body::Saloon && !low) shell(mb, top, boxy, body, 0.0f, 1.0f, s0, s1, 0.0035f);
        else shell(mb, top, boxy, body, 0.0f, 0.75f, s0, s1, 0.0035f);
    }
    const float front = L, tail = -L;
    for (float e : {-1.0f, 1.0f}) {
        bead(mb, {e * w * 0.66f, hood - 0.064f, front - 0.028f}, {w * 0.20f, 0.021f, 0.026f}, lamp(palette::hex("F4F0DA")));
        bead(mb, {e * w * 0.72f, boot - 0.055f, tail + 0.02f}, {w * 0.17f, 0.024f, 0.018f}, lamp(palette::hex("C0261F")));
        bead(mb, {e * (w + 0.022f), belt + 0.018f, f0 - 0.075f}, {0.022f, 0.015f, 0.013f}, body);
        // Sill, door shuts and handles.
        mb.addBox({e * w * 0.955f, sill + 0.012f, 0.0f}, {0.014f, 0.026f, axle * 1.3f}, trim);
        if (gDetail) {
            for (float z : {f0 - 0.10f, (f1 + b1) * 0.5f - 0.004f, shape == Body::Saloon || shape == Body::Estate || suv ? b1 - 0.02f : 9.0f}) if (z < 5.0f) mb.addBox({e * w * 0.978f, (sill + belt) * 0.5f + 0.01f, z}, {0.006f, (belt - sill) * 0.62f, 0.0045f}, palette::shade(body, 0.35f));
            for (float z : {(f1 + b1) * 0.5f + 0.035f, b1 + 0.015f}) mb.addBox({e * w * 0.99f, belt - 0.036f, z}, {0.008f, 0.009f, 0.034f}, palette::shade(body, 0.2f));
        }
    }
    // Grille, plates, bumper undersides, exhaust.
    mb.addBox({0, hood - 0.088f, front - 0.005f}, {w * 0.86f, 0.03f, 0.022f}, dark);
    mb.addBox({0, sill + 0.036f, front - 0.008f}, {w * 1.2f, 0.028f, 0.03f}, trim);
    mb.addBox({0, sill + 0.036f, tail + 0.008f}, {w * 1.25f, 0.03f, 0.03f}, trim);
    mb.addBox({0, sill + 0.062f, front + 0.006f}, {0.10f, 0.022f, 0.008f}, palette::hex("E9E9E2"));
    mb.addBox({0, boot - 0.085f, tail - 0.003f}, {0.10f, 0.022f, 0.008f}, palette::hex("E3C648"));
    mb.popSurface();
    wheels(mb, w * 0.98f, axle, -axle, r);
    const float mid = (f1 + b1) * 0.5f;
    if (withBeacon) { mb.addBox({0.0f, roof + 0.012f, mid}, {0.28f, 0.012f, 0.06f}, trim); for (float e : {-1.0f, 1.0f}) bead(mb, {e * 0.085f, roof + 0.03f, mid}, {0.055f, 0.021f, 0.03f}, lamp(beaconColor)); }
    if (taxiSign) { bead(mb, {0.0f, roof + 0.025f, mid}, {0.075f, 0.027f, 0.032f}, lamp(palette::hex("F4D35A"))); }
    if ((shape == Body::Estate || suv) && rng.chance(0.4f))
        for (float e : {-1.0f, 1.0f}) mb.addBox({e * in * 0.72f, roof + 0.012f, mid}, {0.012f, 0.012f, (f1 - b1) * 0.95f}, palette::hex("9A9EA3"));
    if (low && rng.chance(0.5f)) { mb.addBox({0, boot + 0.05f, tail + 0.06f}, {w * 1.7f, 0.01f, 0.05f}, body); for (float e : {-1.0f, 1.0f}) mb.addBox({e * w * 0.55f, boot + 0.024f, tail + 0.06f}, {0.012f, 0.05f, 0.03f}, body); }
}

void motorbike(MeshBuilder& mb, Rng& rng) {
    const Color paint = pick(rng, palette::CarBodies);
    for (float z : {-0.2f, 0.2f}) {
        mb.pushMatrix(); mb.translate({0.0f, 0.085f, z}); mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.02f, 0.0f}, 0.085f, 0.085f, 0.04f, 12, kTyre, true, true, kHub);
        mb.popMatrix();
    }
    mb.addBox({0.0f, 0.15f, 0.0f}, {0.06f, 0.09f, 0.24f}, palette::hex("3A3D42"));
    mb.addBox({0.0f, 0.215f, 0.05f}, {0.08f, 0.07f, 0.15f}, paint);
    mb.addBox({0.0f, 0.215f, -0.1f}, {0.07f, 0.035f, 0.18f}, palette::hex("1E1E22"));
    mb.addBox({0.0f, 0.27f, 0.16f}, {0.2f, 0.018f, 0.02f}, palette::hex("8A8E94"));
    mb.addBox({0.0f, 0.23f, 0.22f}, {0.05f, 0.05f, 0.02f}, lamp(palette::hex("F2EDD0")));
    mb.addBox({0.0f, 0.2f, -0.21f}, {0.05f, 0.025f, 0.02f}, lamp(palette::hex("B32A2A")));
    // Rider: jacket, arms forward, helmet.
    const Color jacket = rng.chance(0.5f) ? palette::hex("23262B") : palette::hex("7A2323");
    mb.addBox({0.0f, 0.34f, -0.06f}, {0.13f, 0.2f, 0.09f}, jacket);
    for (float e : {-1.0f, 1.0f}) {
        mb.addBox({e * 0.075f, 0.33f, 0.05f}, {0.035f, 0.035f, 0.2f}, jacket);
        mb.addBox({e * 0.06f, 0.2f, 0.0f}, {0.04f, 0.05f, 0.17f}, palette::hex("2C3442"));
    }
    mb.addFacetedSphere({0.0f, 0.485f, -0.04f}, {0.055f, 0.06f, 0.06f}, 4, 10, paint);
}

void van(MeshBuilder& mb, Rng& rng, const Color& body, bool ambulance = false) {
    const float L = rng.range(0.50f, 0.56f), w = 0.215f, sill = 0.08f, roof = ambulance ? 0.56f : 0.50f;
    const Color dark = palette::hex("17191C"), trim = palette::hex("2A2D31");
    mb.pushSurface(surfaces::Paint);
    const std::vector<Section> hull{{-L, w * 0.92f, sill + 0.03f, roof - 0.03f}, {-L + 0.03f, w * 0.98f, sill, roof - 0.006f}, {-L * 0.4f, w, sill, roof}, {L * 0.22f, w, sill, roof - 0.002f}, {L * 0.42f, w * 0.99f, sill, roof - 0.05f},
                                    {L * 0.62f, w * 0.985f, sill, 0.345f}, {L * 0.72f, w * 0.98f, sill, 0.296f}, {L - 0.05f, w * 0.93f, sill, 0.25f}, {L, w * 0.72f, sill + 0.04f, 0.2f}};
    shell(mb, hull, 5.5f, body);
    shellEnd(mb, hull.front(), 5.5f, -1.0f, body); shellEnd(mb, hull.back(), 5.5f, 1.0f, body);
    mb.addFlatQuad({0, sill + 0.004f, 0}, w * 1.8f, L * 1.8f, dark);
    // The windscreen lies in the slope of the nose; the cab windows beside it.
    mb.pushSurface(surfaces::Glass);
    shell(mb, hull, 5.5f, kGlass, 3.75f, 5.35f, kPi * 0.27f, kPi * 0.73f, 0.004f);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * w * 0.994f, 0.365f, L * 0.34f}, {0.01f, 0.115f, 0.17f}, kGlass);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * w * 0.42f, 0.39f, -L - 0.002f}, {w * 0.62f, 0.11f, 0.01f}, kGlass);
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) {
        bead(mb, {e * w * 0.72f, 0.205f, L - 0.03f}, {0.042f, 0.026f, 0.028f}, lamp(palette::hex("F4F0DA")));
        mb.addBox({e * w * 0.9f, 0.28f, -L + 0.004f}, {0.028f, 0.09f, 0.02f}, lamp(palette::hex("C0261F")));
        bead(mb, {e * (w + 0.028f), 0.34f, L * 0.5f}, {0.018f, 0.032f, 0.014f}, dark);
        mb.addBox({e * w * 0.998f, 0.3f, -L * 0.28f}, {0.006f, 0.012f, L * 0.9f}, trim);        // sliding door rail
        mb.addBox({e * w * 1.0f, 0.13f, -L * 0.02f}, {0.012f, 0.028f, L * 1.1f}, trim);
        if (gDetail) for (float z : {L * 0.2f, L * 0.52f}) mb.addBox({e * w * 0.999f, 0.27f, z}, {0.006f, 0.3f, 0.005f}, palette::shade(body, 0.3f));
    }
    mb.addBox({0, 0.27f, -L - 0.001f}, {0.006f, 0.34f, 0.008f}, palette::shade(body, 0.3f));
    mb.addBox({0, 0.165f, L - 0.002f}, {w * 0.9f, 0.035f, 0.02f}, dark);
    mb.addBox({0, 0.11f, L - 0.012f}, {w * 1.5f, 0.045f, 0.04f}, trim); mb.addBox({0, 0.11f, -L + 0.004f}, {w * 1.8f, 0.045f, 0.03f}, trim);
    mb.addBox({0, 0.125f, L + 0.01f}, {0.1f, 0.022f, 0.008f}, palette::hex("E9E9E2"));
    if (ambulance) {
        for (float z : {L * 0.12f, -L * 0.88f}) for (float e : {-1.0f, 1.0f}) bead(mb, {e * 0.09f, roof + 0.012f, z}, {0.06f, 0.022f, 0.03f}, lamp(palette::hex("3A6FD4")));
        for (float e : {-1.0f, 1.0f}) {
            for (int i = 0; i < 11; ++i) for (int k = 0; k < 2; ++k) mb.addBox({e * (w + 0.002f), 0.2f + 0.042f * float(k), -L * 0.9f + 0.085f * float(i)}, {0.006f, 0.042f, 0.085f}, (i + k) % 2 ? palette::hex("2E7D4F") : palette::hex("E6D83A"));
            mb.addBox({e * (w + 0.002f), 0.41f, -L * 0.3f}, {0.006f, 0.032f, 0.1f}, palette::hex("D43A33")); mb.addBox({e * (w + 0.002f), 0.41f, -L * 0.3f}, {0.007f, 0.1f, 0.032f}, palette::hex("D43A33"));
        }
    }
    mb.popSurface();
    wheels(mb, w * 0.99f, L * 0.64f, -L * 0.62f, 0.09f);
}

void pickup(MeshBuilder& mb, Rng& rng) {
    const Color body = pick(rng, palette::CarBodies), dark = palette::hex("17191C"), trim = palette::hex("2A2D31");
    constexpr float L = 0.53f, w = 0.215f, sill = 0.105f, belt = 0.305f, roof = 0.455f;
    mb.pushSurface(surfaces::Paint);
    const std::vector<Section> hull{{-L * 0.02f, w * 0.99f, sill, belt}, {L * 0.3f, w, sill, belt}, {L * 0.62f, w * 1.02f, sill, belt - 0.012f}, {L - 0.07f, w * 0.96f, sill, belt - 0.035f}, {L - 0.02f, w * 0.88f, sill + 0.01f, belt - 0.07f}, {L, w * 0.72f, sill + 0.04f, belt - 0.1f}};
    shell(mb, hull, 5.0f, body); shellEnd(mb, hull.back(), 5.0f, 1.0f, body); shellEnd(mb, hull.front(), 5.0f, -1.0f, body);
    // The bed: floor, sides, tailgate, and sometimes a load.
    mb.addBox({0, sill + 0.05f, -L * 0.52f}, {w * 1.96f, 0.09f, L * 0.96f}, body);
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * w * 0.95f, 0.245f, -L * 0.52f}, {0.034f, 0.125f, L * 0.96f}, body); mb.addBox({e * w * 0.95f, 0.312f, -L * 0.52f}, {0.04f, 0.012f, L * 0.96f}, trim); }
    mb.addBox({0, 0.245f, -L + 0.012f}, {w * 1.9f, 0.13f, 0.026f}, body);
    if (rng.chance(0.5f)) for (int i = 0; i < 3; ++i) mb.addBox({rng.range(-0.08f, 0.08f), 0.25f, -L * 0.25f - 0.13f * float(i)}, {0.14f, 0.1f, 0.1f}, palette::jitter(palette::hex("9A7244"), rng, 0.08f));
    const std::vector<Section> top{{-L * 0.02f, w * 0.9f, belt - 0.02f, belt + 0.06f}, {L * 0.03f, w * 0.91f, belt - 0.02f, roof - 0.01f}, {L * 0.16f, w * 0.92f, belt - 0.02f, roof}, {L * 0.28f, w * 0.91f, belt - 0.02f, roof - 0.012f}, {L * 0.56f, w * 0.88f, belt - 0.02f, belt - 0.006f}};
    mb.pushSurface(surfaces::Glass); shell(mb, top, 3.4f, kGlass); mb.popSurface();
    const float a = kPi * 0.26f; shell(mb, top, 3.4f, body, 0.7f, 3.2f, a, kPi - a, 0.004f);
    for (int s2 = 0; s2 < 2; ++s2) { shell(mb, top, 3.4f, body, 0.0f, 4.0f, s2 ? kPi - a : a - 0.17f, s2 ? kPi - a + 0.17f : a, 0.004f); shell(mb, top, 3.4f, body, 0.0f, 0.9f, s2 ? kPi - a : 0.0f, s2 ? kPi : a, 0.0035f); }
    for (float e : {-1.0f, 1.0f}) {
        bead(mb, {e * w * 0.72f, belt - 0.075f, L - 0.025f}, {0.04f, 0.026f, 0.026f}, lamp(palette::hex("F4F0DA")));
        mb.addBox({e * w * 0.95f, 0.24f, -L + 0.002f}, {0.03f, 0.07f, 0.02f}, lamp(palette::hex("C0261F")));
        bead(mb, {e * (w + 0.026f), belt + 0.03f, L * 0.42f}, {0.024f, 0.02f, 0.014f}, body);
        mb.addBox({e * w * 0.99f, sill + 0.004f, L * 0.05f}, {0.03f, 0.018f, L * 0.56f}, trim);
    }
    mb.addBox({0, belt - 0.085f, L - 0.004f}, {w * 0.95f, 0.05f, 0.022f}, dark);
    mb.addBox({0, sill + 0.025f, L - 0.002f}, {w * 1.7f, 0.045f, 0.04f}, palette::hex("B8BCC1")); mb.addBox({0, sill + 0.02f, -L}, {w * 1.8f, 0.04f, 0.03f}, palette::hex("B8BCC1"));
    mb.popSurface();
    wheels(mb, w * 0.99f, L * 0.62f, -L * 0.62f, 0.1f);
}

void bus(MeshBuilder& mb, Rng& rng, const Color& body, bool school) {
    (void)rng;
    constexpr float L = 1.02f, half = 0.25f;
    const Color low = school ? body : palette::shade(body, 0.12f), roof = school ? palette::hex("EDE6CF") : palette::hex("E6E8EA");
    if (school) {
        // Bonneted, as school buses are.
        const std::vector<Section> bonnet{{L - 0.4f, 0.235f, 0.1f, 0.44f}, {L - 0.2f, 0.225f, 0.1f, 0.42f}, {L - 0.06f, 0.21f, 0.1f, 0.39f}, {L, 0.17f, 0.14f, 0.32f}};
        shell(mb, bonnet, 4.5f, body); shellEnd(mb, bonnet.back(), 4.5f, 1.0f, palette::hex("22242A"));
        const std::vector<Section> hold{{-L, half * 0.95f, 0.13f, 0.73f}, {-L + 0.03f, half, 0.12f, 0.755f}, {0.0f, half, 0.12f, 0.76f}, {L - 0.37f, half, 0.12f, 0.755f}, {L - 0.34f, half * 0.95f, 0.13f, 0.73f}};
        shell(mb, hold, 7.0f, body); shellEnd(mb, hold.front(), 7.0f, -1.0f, body); shellEnd(mb, hold.back(), 7.0f, 1.0f, body);
    } else {
        const std::vector<Section> hold{{-L, half * 0.95f, 0.13f, 0.75f}, {-L + 0.03f, half, 0.1f, 0.775f}, {0.0f, half, 0.1f, 0.78f}, {L - 0.06f, half, 0.1f, 0.775f}, {L - 0.015f, half * 0.97f, 0.11f, 0.73f}};
        shell(mb, hold, 7.0f, body); shellEnd(mb, hold.front(), 7.0f, -1.0f, body); shellEnd(mb, hold.back(), 7.0f, 1.0f, body);
        mb.addBox({0.0f, 0.17f, 0.0f}, {half * 2 + 0.008f, 0.12f, L * 1.94f}, low);
    }
    mb.addBox({0.0f, 0.768f, school ? -0.17f : -0.03f}, {half * 1.5f, 0.03f, school ? 1.5f : 1.8f}, roof);
    const float front = school ? L - 0.34f : L - 0.01f;
    mb.pushSurface(surfaces::Glass);
    for (float e : {-1.0f, 1.0f}) {
        const int n = school ? 7 : 5;
        const float a = front - 0.16f, b = -L + 0.1f, step = (a - b) / float(n);
        for (int i = 0; i < n; ++i)
            mb.addBox({e * (half + 0.001f), 0.56f, a - step * (float(i) + 0.5f)}, {0.014f, 0.2f, step * 0.84f}, kGlass.withAlpha(0.7f));
    }
    mb.addBox({0.0f, 0.55f, front + (school ? 0.004f : 0.0f)}, {half * 1.72f, 0.26f, 0.018f}, kGlass);
    mb.addBox({0.0f, 0.58f, -L + 0.0f}, {half * 1.5f, 0.16f, 0.014f}, kGlass);
    mb.popSurface();
    if (school) {
        for (float e : {-1.0f, 1.0f}) {
            for (float y : {0.28f, 0.39f}) mb.addBox({e * (half + 0.004f), y, -0.17f}, {0.008f, 0.018f, 1.68f}, palette::hex("22242A"));
            mb.addBox({e * 0.17f, 0.725f, front + 0.006f}, {0.05f, 0.035f, 0.012f}, lamp(palette::hex("D9402F")));
        }
        mb.addBox({0.0f, 0.725f, front + 0.006f}, {0.22f, 0.03f, 0.01f}, palette::hex("22242A"));
    } else {
        // Where it is going, in lights.
        mb.addBox({0.0f, 0.71f, L - 0.008f}, {0.34f, 0.045f, 0.016f}, lamp(palette::hex("FFB43A")));
        mb.addBox({-half - 0.004f, 0.36f, L - 0.2f}, {0.01f, 0.46f, 0.16f}, palette::hex("30343A"));
    }
    ends(mb, half * 0.94f, L, -L, 0.2f);
    wheels(mb, half - 0.012f, L * 0.62f, -L * 0.55f, 0.105f);
}

// A flat-fronted lorry cab with its nose at `nose`.
void cab(MeshBuilder& mb, const Color& paint, float nose, float height, bool deflector) {
    constexpr float half = 0.25f;
    const float back = nose - 0.46f;
    const std::vector<Section> box{{back, half * 0.96f, 0.13f, height - 0.01f}, {back + 0.03f, half, 0.13f, height + 0.004f}, {nose - 0.09f, half, 0.13f, height}, {nose - 0.03f, half * 0.985f, 0.13f, height - 0.03f}, {nose - 0.008f, half * 0.93f, 0.15f, height - 0.09f}};
    shell(mb, box, 6.5f, paint); shellEnd(mb, box.front(), 6.5f, -1.0f, paint); shellEnd(mb, box.back(), 6.5f, 1.0f, paint);
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0.0f, height - 0.17f, nose - 0.006f}, {half * 1.66f, 0.19f, 0.014f}, kGlass);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * half * 0.97f, height - 0.15f, nose - 0.17f}, {0.014f, 0.16f, 0.2f}, kGlass);
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * (half + 0.035f), height - 0.13f, nose - 0.03f}, {0.03f, 0.12f, 0.03f}, palette::hex("26282C"));
    mb.addBox({0.0f, 0.29f, nose + 0.004f}, {half * 1.5f, 0.12f, 0.012f}, palette::hex("2A2D31"));
    if (deflector) sweep(mb, {{nose - 0.16f, height, half * 0.7f}, {back + 0.03f, height + 0.17f, half * 0.86f}}, height, half * 0.8f, paint);
}

void cargoBox(MeshBuilder& mb, float z, float length, float floor, float height, const Color& c, bool ribs) {
    constexpr float w = 0.5f;
    mb.addGroundedBox({0.0f, floor, z}, {w, height, length}, c);
    if (ribs)
        for (float e : {-1.0f, 1.0f})
            for (float k = -length * 0.5f + 0.06f; k < length * 0.5f; k += 0.11f)
                mb.addBox({e * w * 0.5f, floor + height * 0.5f, z + k}, {0.014f, height * 0.9f, 0.035f}, palette::shade(c, 0.12f));
    mb.addBox({0.0f, floor + height * 0.5f, z - length * 0.5f - 0.004f}, {0.02f, height * 0.94f, 0.012f}, palette::shade(c, 0.3f));
}

const Color kContainers[] = {palette::hex("2F6FB5"), palette::hex("A83A32"), palette::hex("4F7F3A"), palette::hex("B5B8BE"),
                             palette::hex("C9822F"), palette::hex("2E4A62"), palette::hex("7A2F45")};
const Color kCurtains[] = {palette::hex("D9DCDD"), palette::hex("2C5AA0"), palette::hex("1F6B4A"), palette::hex("C43A2F"), palette::hex("E0B12F")};

void chassis(MeshBuilder& mb, float front, float back) {
    mb.addBox({0.0f, 0.21f, (front + back) * 0.5f}, {0.3f, 0.07f, front - back}, palette::hex("2B2D31"));
}

void tank(MeshBuilder& mb, float z, float length, const Color& c) {
    mb.pushMatrix();
    mb.translate({0.0f, 0.52f, z - length * 0.5f});
    mb.rotateX(90.0f);
    mb.pushSurface(surfaces::Metal);
    mb.addCylinder(Vec3{}, 0.235f, 0.235f, length, 20, c, true, true, c);
    mb.popSurface();
    mb.popMatrix();
    mb.addBox({0.0f, 0.765f, z}, {0.12f, 0.02f, length * 0.86f}, palette::hex("55595E"));
    mb.addBox({0.0f, 0.52f, z}, {0.474f, 0.035f, length * 0.98f}, palette::hex("C4472F"));
}

// Rigid lorries, by what they carry.
void truck(MeshBuilder& mb, Rng& rng, VehicleKind kind) {
    const bool fire = kind == VehicleKind::FireEngine;
    const Color paint = fire ? palette::hex("BC2A24") : kind == VehicleKind::Refuse ? palette::hex("E8EAE6") : pick(rng, palette::CarBodies);
    const float nose = 1.12f, tail = -1.12f;
    cab(mb, paint, nose, fire ? 0.72f : 0.74f, false);
    chassis(mb, nose - 0.4f, tail);
    switch (kind) {
        case VehicleKind::FireEngine: {
            mb.addGroundedBox({0.0f, 0.14f, 0.38f}, {0.5f, 0.58f, 0.46f}, paint);              // crew
            mb.pushSurface(surfaces::Glass);
            for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.25f, 0.58f, 0.4f}, {0.014f, 0.16f, 0.32f}, kGlass);
            mb.popSurface();
            mb.addGroundedBox({0.0f, 0.14f, -0.5f}, {0.5f, 0.56f, 1.22f}, paint);
            for (float e : {-1.0f, 1.0f}) {
                for (int i = 0; i < 3; ++i) mb.addBox({e * 0.252f, 0.46f, -0.13f - float(i) * 0.39f}, {0.012f, 0.36f, 0.34f}, palette::hex("BFC4C8"));
                mb.addBox({e * 0.254f, 0.22f, -0.1f}, {0.01f, 0.06f, 1.96f}, palette::hex("F0E04A"));
            }
            for (float e : {-0.11f, 0.11f}) mb.addBox({e, 0.76f, -0.35f}, {0.025f, 0.04f, 1.6f}, palette::hex("C9CED2"));
            for (int i = 0; i < 9; ++i) mb.addBox({0.0f, 0.76f, -1.08f + float(i) * 0.18f}, {0.2f, 0.02f, 0.02f}, palette::hex("C9CED2"));
            beacon(mb, {0.0f, 0.755f, nose - 0.2f}, palette::hex("3A6FD4"));
            break;
        }
        case VehicleKind::Tipper: {
            const Color bed = palette::hex("8A8F94");
            sweep(mb, {{0.58f, 0.66f, 0.25f}, {-1.05f, 0.62f, 0.25f}, {-1.12f, 0.5f, 0.24f}}, 0.27f, 0.21f, bed);
            sweep(mb, {{0.5f, 0.66f, 0.2f}, {0.1f, 0.77f, 0.13f}, {-0.6f, 0.75f, 0.14f}, {-1.0f, 0.64f, 0.2f}}, 0.6f, 0.23f, rng.chance(0.5f) ? palette::hex("8C7A5C") : palette::hex("5B5650"));
            break;
        }
        case VehicleKind::Tanker: tank(mb, -0.28f, 1.62f, palette::hex("DDE0E2")); break;
        case VehicleKind::Refuse: {
            sweep(mb, {{0.6f, 0.82f, 0.25f}, {-0.75f, 0.82f, 0.25f}, {-1.14f, 0.62f, 0.25f}, {-1.2f, 0.3f, 0.24f}}, 0.24f, 0.25f, palette::hex("4F8A4A"));
            mb.addBox({0.0f, 0.42f, -1.2f}, {0.4f, 0.2f, 0.05f}, palette::hex("3A3D40"));
            beacon(mb, {0.0f, 0.77f, nose - 0.22f}, palette::hex("F0A030"));
            break;
        }
        case VehicleKind::BoxTruck: {
            const Color c = pick(rng, kCurtains);
            cargoBox(mb, -0.28f, 1.68f, 0.25f, 0.68f, palette::hex("E9EBEC"), false);
            for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.252f, 0.6f, -0.28f}, {0.01f, 0.24f, 1.5f}, c);
            break;
        }
        default: cargoBox(mb, -0.28f, 1.68f, 0.25f, 0.6f, pick(rng, kContainers), true); break;
    }
    ends(mb, 0.235f, nose, tail - (kind == VehicleKind::Refuse ? 0.1f : 0.0f), 0.2f);
    wheels(mb, 0.238f, 0.82f, -0.62f, 0.108f);
    wheels(mb, 0.238f, 0.82f, -0.86f, 0.108f);
}

// Both halves are built round the point midway between their own axles.
void tractorUnit(MeshBuilder& mb, Rng& rng) {
    const Color paint = pick(rng, palette::CarBodies);
    cab(mb, paint, 0.6f, 0.84f, true);
    chassis(mb, 0.3f, -0.62f);
    mb.addCylinder({0.0f, 0.245f, -0.34f}, 0.13f, 0.13f, 0.03f, 12, palette::hex("1E2023"), true);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.2f, 0.2f, 0.0f}, {0.1f, 0.12f, 0.26f}, palette::hex("9BA1A6"));
    ends(mb, 0.235f, 0.6f, -0.62f, 0.2f);
    wheels(mb, 0.238f, 0.36f, -0.3f, 0.108f);
    wheels(mb, 0.238f, 0.36f, -0.52f, 0.108f);
}

void trailer(MeshBuilder& mb, Rng& rng, VehicleKind kind) {
    constexpr float L = 2.7f, back = -L * 0.5f;
    chassis(mb, L * 0.42f, back);
    if (kind == VehicleKind::TrailerTanker) tank(mb, 0.0f, L * 0.98f, palette::hex("D5D9DC"));
    else if (kind == VehicleKind::TrailerContainer) cargoBox(mb, 0.0f, L, 0.26f, 0.62f, pick(rng, kContainers), true);
    else if (kind == VehicleKind::TrailerTimber) {
        mb.addBox({0.0f, 0.27f, 0.0f}, {0.5f, 0.05f, L}, palette::hex("4A4D51"));
        const Color bark = palette::hex("7A5B3C");
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 4 - r; ++k) {
                mb.pushMatrix();
                mb.translate({(float(k) - float(3 - r) * 0.5f) * 0.118f, 0.35f + float(r) * 0.1f, back + 0.15f});
                mb.rotateX(90.0f);
                mb.addCylinder(Vec3{}, 0.058f, 0.052f, L - 0.35f, 10, palette::jitter(bark, rng, 0.08f), true, true, palette::hex("D9B98A"));
                mb.popMatrix();
            }
        for (float z : {-0.9f, 0.0f, 0.9f}) for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.245f, 0.46f, z}, {0.025f, 0.36f, 0.03f}, palette::hex("4A4D51"));
    } else {
        const Color c = pick(rng, kCurtains);
        cargoBox(mb, 0.0f, L, 0.26f, 0.7f, c, false);
        for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.252f, 0.66f, 0.1f}, {0.01f, 0.2f, 1.2f}, palette::tint(c, 0.6f));
        mb.addBox({0.0f, 0.965f, 0.0f}, {0.49f, 0.012f, L}, palette::hex("E4E6E7"));
    }
    for (float e : {-1.0f, 1.0f}) {
        mb.addBox({e * 0.18f, 0.24f, back - 0.006f}, {0.09f, 0.04f, 0.014f}, lamp(palette::hex("B32A2A")));
        mb.addBox({e * 0.24f, 0.17f, 0.2f}, {0.012f, 0.05f, 1.1f}, palette::hex("8E9398"));
    }
    wheels(mb, 0.238f, back + 0.75f, back + 0.3f, 0.108f);
    wheels(mb, 0.238f, back + 0.52f, back + 0.3f, 0.108f);
}

void tractor(MeshBuilder& mb, Rng& rng) {
    const Color body = rng.chance(0.5f) ? palette::hex("3A7A3A") : palette::hex("C23B3B");

    mb.addGroundedBox({0.0f, 0.22f, 0.1f},   {0.34f, 0.26f, 0.8f}, body);
    mb.addGroundedBox({0.0f, 0.48f, 0.32f},  {0.28f, 0.16f, 0.36f}, body);   // bonnet
    mb.addGroundedBox({0.0f, 0.48f, -0.18f}, {0.34f, 0.42f, 0.34f},
                      kGlass, palette::shade(body, 0.1f));                   // cab

    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -0.17f : 0.17f);
        const float z = (i % 2 == 0 ? -0.35f : -0.01f);
        mb.addBox({x, 0.69f, z}, {0.03f, 0.42f, 0.03f}, palette::MetalSteel);
    }
    mb.addBox({0.0f, 0.92f, -0.18f}, {0.38f, 0.05f, 0.38f}, body);
    mb.addCylinder({0.13f, 0.56f, 0.44f}, 0.025f, 0.025f, 0.42f, 6,
                   palette::hex("3A3A3A"), true);                            // exhaust

    // Big rear wheels and small fronts -- the whole silhouette of a tractor.
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * 0.24f;
        mb.pushMatrix();
        mb.translate({x, 0.22f, -0.3f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.06f, 0.0f}, 0.22f, 0.22f, 0.12f, 9, kTyre,
                       true, true, palette::hex("C2B048"));
        mb.popMatrix();

        mb.pushMatrix();
        mb.translate({x * 0.78f, 0.12f, 0.45f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.04f, 0.0f}, 0.12f, 0.12f, 0.08f, 8, kTyre,
                       true, true, palette::hex("C2B048"));
        mb.popMatrix();
    }
}

void harvester(MeshBuilder& mb, Rng& rng) {
    (void)rng;
    const Color body = palette::hex("C2A02E");

    mb.addGroundedBox({0.0f, 0.3f, -0.1f},  {0.6f, 0.5f, 1.2f}, body);
    mb.addGroundedBox({0.0f, 0.8f, 0.25f},  {0.44f, 0.4f, 0.4f},
                      kGlass, palette::shade(body, 0.1f));

    // Cutting header out front, with reel and teeth.
    mb.addBox({0.0f, 0.22f, 0.86f}, {1.3f, 0.2f, 0.3f}, palette::shade(body, 0.12f));
    mb.pushMatrix();
    mb.translate({0.0f, 0.38f, 0.92f});
    mb.rotateZ(90.0f);
    mb.addCylinder({0.0f, -0.6f, 0.0f}, 0.11f, 0.11f, 1.2f, 7, palette::MetalSteel, false);
    mb.popMatrix();
    for (int i = 0; i < 13; ++i)
        mb.addBox({-0.6f + float(i) * 0.1f, 0.14f, 1.0f}, {0.02f, 0.03f, 0.1f},
                  palette::MetalSteel);

    // Unloading auger.
    mb.pushMatrix();
    mb.translate({-0.3f, 0.78f, -0.3f});
    mb.rotateY(-28.0f);
    mb.addCylinder(Vec3{}, 0.07f, 0.07f, 0.9f, 6, palette::MetalSteel, true);
    mb.popMatrix();

    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * 0.32f;
        mb.pushMatrix();
        mb.translate({x, 0.24f, 0.3f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.08f, 0.0f}, 0.24f, 0.24f, 0.16f, 9, kTyre, true, true, kHub);
        mb.popMatrix();
        mb.pushMatrix();
        mb.translate({x * 0.72f, 0.13f, -0.62f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.05f, 0.0f}, 0.13f, 0.13f, 0.1f, 8, kTyre, true, true, kHub);
        mb.popMatrix();
    }
}

} // namespace

// How much smaller traffic is drawn than it is modelled.
constexpr float kVehicleScale = 0.68f * scale::kStreet;

namespace {
void wheelAt(MeshBuilder& mb, float x, float z, float r, const Color& rim) {
    const size_t from = mb.vertices().size(); mb.pushMatrix(); mb.translate({x, r, z}); mb.rotateZ(90.0f);
    mb.addCylinder({0, -0.015f, 0}, r, r, 0.03f, 16, rim, true, true, palette::shade(rim, -0.12f)); mb.addCylinder({0, -0.03f, 0}, r * 0.24f, r * 0.24f, 0.06f, 8, palette::hex("3A2A1C"), true, true);
    mb.popMatrix(); turns(mb, from, false);
}
void horse(MeshBuilder& mb, const Vec3& at, const Color& coat) {
    mb.pushMatrix(); mb.translate(at); const Color dark = palette::hex("2A1D14");
    mb.addFacetedSphere({0, 0.37f, 0}, {0.095f, 0.115f, 0.24f}, 8, 12, coat); mb.addFacetedSphere({0, 0.38f, -0.17f}, {0.09f, 0.11f, 0.11f}, 7, 10, coat);
    mb.pushMatrix(); mb.translate({0, 0.43f, 0.18f}); mb.rotateX(36.0f); mb.addCylinder({}, 0.066f, 0.045f, 0.25f, 9, coat, true); mb.addBox({0, 0.13f, -0.05f}, {0.018f, 0.25f, 0.045f}, dark); mb.popMatrix();
    mb.pushMatrix(); mb.translate({0, 0.63f, 0.34f}); mb.rotateX(28.0f); mb.addFacetedSphere({0, 0, 0.05f}, {0.038f, 0.045f, 0.10f}, 6, 9, coat); for (float e : {-0.02f, 0.02f}) mb.addBox({e, 0.055f, -0.02f}, {0.014f, 0.04f, 0.012f}, coat); mb.popMatrix();
    int i = 0; for (float x : {-0.055f, 0.055f}) for (float z : {-0.17f, 0.15f}) { mb.pushMatrix(); mb.translate({x, 0.32f, z}); mb.rotateX(180.0f + (++i % 2 ? 14.0f : -14.0f)); mb.addCylinder({}, 0.034f, 0.018f, 0.31f, 7, coat, true); mb.popMatrix(); }
    mb.pushMatrix(); mb.translate({0, 0.42f, -0.26f}); mb.rotateX(200.0f); mb.addCylinder({}, 0.02f, 0.028f, 0.24f, 6, dark, true); mb.popMatrix(); mb.popMatrix();
}
void horseCart(MeshBuilder& mb, Rng& rng, int seed) {
    mb.pushSurface(surfaces::Matt); const Color oak = palette::hex("7A5634"), rim = palette::hex("5A3F27"); const Color coats[] = {palette::hex("5B3A24"), palette::hex("8A6A45"), palette::hex("2E2621"), palette::hex("B8AFA2")};
    horse(mb, {0, 0, 0.46f}, coats[rng.range(0, 4)]);
    for (float e : {-0.13f, 0.13f}) mb.addBox({e, 0.3f, 0.22f}, {0.02f, 0.02f, 0.78f}, rim);
    mb.addBox({0, 0.27f, -0.36f}, {0.36f, 0.03f, 0.66f}, oak); for (float e : {-0.18f, 0.18f}) mb.addBox({e, 0.36f, -0.36f}, {0.02f, 0.15f, 0.66f}, oak); for (float z : {-0.69f, -0.03f}) mb.addBox({0, 0.35f, z}, {0.36f, 0.13f, 0.02f}, oak);
    wheelAt(mb, -0.22f, -0.38f, 0.19f, rim); wheelAt(mb, 0.22f, -0.38f, 0.19f, rim);
    if (seed % 3 == 0) mb.addFacetedSphere({0, 0.42f, -0.38f}, {0.17f, 0.13f, 0.28f}, 6, 10, palette::hex("C9AC57"), 0.12f, &rng); else if (seed % 3 == 1) for (int i = 0; i < 4; ++i) mb.addCylinder({i % 2 ? 0.085f : -0.085f, 0.28f, -0.5f + 0.24f * float(i / 2)}, 0.075f, 0.075f, 0.19f, 10, palette::hex("8A6238"), true); else for (int i = 0; i < 5; ++i) mb.addFacetedSphere({rng.range(-0.1f, 0.1f), 0.33f + 0.03f * float(i), rng.range(-0.55f, -0.2f)}, {0.09f, 0.06f, 0.11f}, 5, 8, palette::hex("BFAE8A"));
    mb.addBox({0, 0.40f, 0.0f}, {0.3f, 0.02f, 0.1f}, oak); mb.addFacetedSphere({0, 0.52f, 0.0f}, {0.065f, 0.11f, 0.055f}, 6, 9, palette::hex("6F5A3B")); mb.addFacetedSphere({0, 0.68f, 0.01f}, Vec3{0.046f}, 7, 9, palette::hex("D9A77E")); mb.addCylinder({0, 0.705f, 0.01f}, 0.075f, 0.07f, 0.012f, 10, palette::hex("5B4630"), true); mb.addCylinder({0, 0.71f, 0.01f}, 0.045f, 0.035f, 0.04f, 9, palette::hex("5B4630"), true);
    mb.popSurface();
}
void vintageCar(MeshBuilder& mb, Rng& rng) {
    const Color paints[] = {palette::hex("1B1D20"), palette::hex("173A2C"), palette::hex("5A1B1B"), palette::hex("22314F"), palette::hex("1B1D20")}; const Color c = paints[rng.range(0, 5)], brass = palette::hex("C2A052"), black = palette::hex("17181A");
    mb.addBox({0, 0.155f, 0}, {0.24f, 0.04f, 0.86f}, black); mb.addBox({0, 0.25f, 0.27f}, {0.2f, 0.16f, 0.28f}, c, palette::shade(c, 0.06f)); mb.pushSurface(surfaces::Metal); mb.addBox({0, 0.25f, 0.42f}, {0.18f, 0.17f, 0.02f}, brass); mb.popSurface();
    mb.addChamferedBox({0, 0.17f, -0.14f}, {0.32f, 0.17f, 0.5f}, 0.03f, c); mb.pushSurface(surfaces::Glass); mb.addChamferedBox({0, 0.34f, -0.14f}, {0.29f, 0.17f, 0.46f}, 0.03f, palette::hex("3E4C55")); mb.popSurface(); for (float x : {-0.145f, 0.145f}) for (float z : {-0.36f, -0.14f, 0.08f}) mb.addGroundedBox({x, 0.33f, z}, {0.02f, 0.19f, 0.022f}, c); mb.addChamferedBox({0, 0.51f, -0.14f}, {0.34f, 0.03f, 0.53f}, 0.03f, black);
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.2f, 0.13f, -0.02f}, {0.07f, 0.015f, 0.36f}, black); for (float z : {0.3f, -0.32f}) { mb.addBox({e * 0.2f, 0.235f, z}, {0.085f, 0.018f, 0.24f}, c); wheelAt(mb, e * 0.2f, z, 0.108f, palette::hex("D6CDB4")); mb.pushMatrix(); mb.translate({e * 0.2f, 0.108f, z}); mb.rotateZ(90); mb.addCylinder({0, -0.02f, 0}, 0.118f, 0.118f, 0.04f, 16, black, false); mb.popMatrix(); } mb.addFacetedSphere({e * 0.13f, 0.32f, 0.43f}, {0.035f, 0.035f, 0.03f}, 6, 10, lamp(palette::hex("F2EDD0"))); mb.addBox({e * 0.13f, 0.22f, -0.4f}, {0.03f, 0.03f, 0.02f}, lamp(palette::hex("B32A2A"))); }
    mb.addBox({0, 0.13f, 0.47f}, {0.42f, 0.03f, 0.02f}, palette::hex("8A8E94"));
}
void hoverCar(MeshBuilder& mb, Rng& rng) {
    const Color paints[] = {palette::hex("EEF1F2"), palette::hex("2FA7B8"), palette::hex("D8572F"), palette::hex("3A3F8F"), palette::hex("B9C1C6")}; const Color c = paints[rng.range(0, 5)], glow = palette::hex("6FE3FF").withAlpha(0.0f);
    mb.addFacetedSphere({0, 0.21f, 0}, {0.21f, 0.085f, 0.48f}, 9, 20, c); mb.addFacetedSphere({0, 0.25f, 0.32f}, {0.15f, 0.045f, 0.2f}, 7, 14, palette::shade(c, 0.05f)); mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({0, 0.27f, -0.03f}, {0.145f, 0.12f, 0.27f}, 9, 18, palette::hex("2C3E4C")); mb.popSurface();
    mb.addBox({0, 0.115f, 0}, {0.26f, 0.018f, 0.62f}, glow); for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.19f, 0.22f, -0.32f}, {0.05f, 0.10f, 0.22f}, palette::shade(c, -0.1f)); mb.addBox({e * 0.19f, 0.22f, -0.435f}, {0.035f, 0.06f, 0.012f}, palette::hex("FF5A3C").withAlpha(0.0f)); mb.addBox({e * 0.1f, 0.225f, 0.44f}, {0.09f, 0.014f, 0.02f}, palette::hex("F2F8FF").withAlpha(0.0f)); }
}
} // namespace

void build(MeshBuilder& mb, VehicleKind kind, int32_t seed, int detail) {
    gDetail = detail; gWheels.clear();
    Rng rng(seed);
    // Vehicles are modelled at something close to a tile long because that is
    // the easy scale to draw them at, but a car that nearly fills its lane
    // reads as squashed and leaves no road showing. Everything is built at
    // full size and then stood down to the scale traffic actually looks right
    // at against buildings and a kerb.
    mb.pushMatrix();
    mb.scale(0.68f * scale::inPlot());
    // Car bodywork is clear-coated: smoother than a wall, and it catches a
    // highlight, which is most of what makes traffic read as traffic.
    mb.pushSurface(surfaces::Paint);
    const Color any = palette::jitter(pick(rng, palette::CarBodies), rng, 0.05f);
    switch (kind) {
        case VehicleKind::Van:       van(mb, rng, palette::jitter(rng.chance(0.6f) ? palette::hex("E0E0E0") : any, rng, 0.06f)); break;
        case VehicleKind::Pickup:    pickup(mb, rng); break;
        case VehicleKind::HorseCart:  horseCart(mb, rng, seed); break;
        case VehicleKind::VintageCar: vintageCar(mb, rng); break;
        case VehicleKind::HoverCar:   hoverCar(mb, rng); break;
        case VehicleKind::Bus:       bus(mb, rng, seed % 2 ? palette::hex("B5312B") : palette::hex("2B6C8F"), false); break;
        case VehicleKind::SchoolBus: bus(mb, rng, palette::hex("E3A32B"), true); break;
        case VehicleKind::Tractor:   tractor(mb, rng); break;
        case VehicleKind::Harvester: harvester(mb, rng); break;
        case VehicleKind::PoliceCar: car(mb, rng, palette::hex("E9ECEF"), true, palette::hex("3A6FD4"), false, Body::Estate);
                                     for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.203f, 0.19f, 0.0f}, {0.008f, 0.05f, 0.7f}, palette::hex("2456B0")); break;
        case VehicleKind::Ambulance: van(mb, rng, palette::hex("F0F4F6"), true); break;
        case VehicleKind::Taxi:      car(mb, rng, rng.chance(0.5f) ? palette::hex("E8C23A") : palette::hex("1F2226"), false, Color{}, true); break;
        case VehicleKind::Hatchback: car(mb, rng, any, false, Color{}, false, Body::Hatch); break;
        case VehicleKind::Estate:    car(mb, rng, any, false, Color{}, false, Body::Estate); break;
        case VehicleKind::Suv:       car(mb, rng, any, false, Color{}, false, Body::Suv); break;
        case VehicleKind::Sports:    car(mb, rng, rng.chance(0.5f) ? palette::hex("C4231F") : palette::hex("E8B21E"), false, Color{}, false, Body::Sports); break;
        case VehicleKind::Motorbike: motorbike(mb, rng); break;
        case VehicleKind::TractorUnit: tractorUnit(mb, rng); break;
        case VehicleKind::TrailerContainer: case VehicleKind::TrailerTanker:
        case VehicleKind::TrailerCurtain:   case VehicleKind::TrailerTimber: trailer(mb, rng, kind); break;
        case VehicleKind::Truck: case VehicleKind::FireEngine: case VehicleKind::BoxTruck: case VehicleKind::Tipper:
        case VehicleKind::Tanker: case VehicleKind::Refuse: truck(mb, rng, kind); break;
        default:                     car(mb, rng, any, false, Color{}); break;
    }
    mb.popSurface();
    mb.popMatrix();
}

const std::vector<Wheel>& turning() { return gWheels; }

float length(VehicleKind kind) {
    // Scaled with the mesh, because this is what spacing and queueing use.
    return rawLength(kind) * kVehicleScale;
}

float rawLength(VehicleKind kind) {
    switch (kind) {
        case VehicleKind::Bus: case VehicleKind::SchoolBus: return 2.06f;
        case VehicleKind::Truck: case VehicleKind::FireEngine: case VehicleKind::BoxTruck:
        case VehicleKind::Tipper: case VehicleKind::Tanker: case VehicleKind::Refuse: return 2.3f;
        case VehicleKind::TractorUnit: return 1.24f;
        case VehicleKind::TrailerContainer: case VehicleKind::TrailerTanker:
        case VehicleKind::TrailerCurtain: case VehicleKind::TrailerTimber: return 2.7f;
        case VehicleKind::Harvester:  return 1.9f;
        case VehicleKind::Van:
        case VehicleKind::Ambulance:  return 1.1f;
        case VehicleKind::Pickup:     return 1.0f;
        case VehicleKind::Tractor:    return 1.2f;
        case VehicleKind::Motorbike:  return 0.56f;
        case VehicleKind::Hatchback:  return 0.84f;
        case VehicleKind::HorseCart:  return 1.5f;
        default:                      return 0.94f;
    }
}

} // namespace cityscape::vehiclemesh
