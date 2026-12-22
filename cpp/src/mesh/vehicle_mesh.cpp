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
void wheels(MeshBuilder& mb, float halfWidth, float frontZ, float rearZ, float radius) {
    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -1.0f : 1.0f) * halfWidth;
        const float z = (i % 2 == 0 ? rearZ : frontZ);

        mb.pushMatrix();
        mb.translate({x, radius, z});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.035f, 0.0f}, radius, radius, 0.07f, 8, kTyre, true, true, kHub);
        mb.popMatrix();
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
    const float h = shape == Body::Suv ? 0.06f : shape == Body::Sports ? -0.035f : 0.0f;
    const float half = shape == Body::Suv ? 0.215f : 0.2f, L = shape == Body::Hatch ? 0.41f : shape == Body::Sports ? 0.45f : 0.46f;
    const float belt = 0.245f + h, bonnet = belt - (shape == Body::Suv ? 0.0f : 0.025f);
    // The lower body, nose to tail.
    std::vector<Station> hull{{L, 0.15f + h * 0.5f, half * 0.88f}, {L - 0.02f, bonnet - 0.03f, half * 0.93f}, {L * 0.45f, bonnet, half}, {L * 0.38f, belt, half}};
    if (shape == Body::Saloon || shape == Body::Sports) hull.insert(hull.end(), {{-L * 0.60f, belt, half}, {-L + 0.03f, belt - 0.005f, half * 0.95f}, {-L, belt - 0.05f, half * 0.9f}});
    else hull.insert(hull.end(), {{-L + 0.015f, belt, half * 0.97f}, {-L, belt - 0.05f, half * 0.93f}});
    sweep(mb, hull, 0.075f + std::max(h, 0.0f) * 0.5f, half * 0.96f, body);
    // Glass above the waistline, then the roof laid on it.
    const float roof = belt + (shape == Body::Suv ? 0.165f : shape == Body::Sports ? 0.115f : 0.15f), in = half * 0.80f;
    float front = L * 0.40f, top0 = L * 0.10f, top1 = -L * 0.42f, back = -L * 0.72f;
    if (shape == Body::Hatch)  { top1 = -L * 0.66f; back = -L * 0.96f; }
    if (shape == Body::Estate) { top1 = -L * 0.88f; back = -L * 0.97f; }
    if (shape == Body::Suv)    { top0 = L * 0.16f; top1 = -L * 0.86f; back = -L * 0.95f; }
    if (shape == Body::Sports) { front = L * 0.30f; top0 = -L * 0.04f; top1 = -L * 0.34f; back = -L * 0.80f; }
    mb.pushSurface(surfaces::Glass);
    sweep(mb, {{front, belt, half * 0.94f}, {top0, roof, in}, {top1, roof, in}, {back, belt, half * 0.92f}}, belt, half * 0.94f, kGlass);
    mb.popSurface();
    mb.addBox({0.0f, roof + 0.004f, (top0 + top1) * 0.5f}, {in * 2.0f + 0.012f, 0.016f, top0 - top1 + 0.03f}, body);
    const float mid = (top0 + top1) * 0.5f;
    for (float e : {-1.0f, 1.0f}) {
        // Door pillar, wing mirror, and a dark sill.
        mb.addBox({e * (half * 0.90f), (belt + roof) * 0.5f, mid}, {0.03f, roof - belt, 0.028f}, body);
        mb.addBox({e * (half + 0.022f), belt + 0.03f, front - 0.05f}, {0.04f, 0.03f, 0.022f}, body);
        mb.addBox({e * half * 0.975f, 0.09f + std::max(h, 0.0f) * 0.5f, 0.0f}, {0.012f, 0.035f, L * 1.1f}, palette::hex("26282C"));
    }
    ends(mb, half * 0.94f, L, -L, 0.165f + h * 0.6f);
    wheels(mb, half - 0.012f, L * 0.62f, -L * 0.62f, shape == Body::Suv ? 0.095f : 0.082f);
    if (withBeacon) beacon(mb, {0.0f, roof + 0.03f, mid}, beaconColor);
    if (taxiSign) mb.addBox({0.0f, roof + 0.035f, mid}, {0.16f, 0.05f, 0.06f}, lamp(palette::hex("F4D35A")));
    if (shape == Body::Estate && rng.chance(0.4f))
        for (float e : {-1.0f, 1.0f}) mb.addBox({e * in * 0.85f, roof + 0.022f, mid}, {0.012f, 0.014f, top0 - top1}, palette::hex("9A9EA3"));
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
    const float length = rng.range(1.0f, 1.15f);
    constexpr float width = 0.44f;

    mb.addGroundedBox({0.0f, 0.0f, -length * 0.1f},  {width, 0.42f, length * 0.78f}, body);
    mb.addGroundedBox({0.0f, 0.0f,  length * 0.36f}, {width * 0.96f, 0.3f, length * 0.26f}, body);

    mb.pushMatrix();
    mb.translate({0.0f, 0.23f, length * 0.49f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.8f, 0.14f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.09f);

    if (ambulance) {
        beacon(mb, {0.0f, 0.44f, length * 0.3f}, palette::hex("3A6FD4"));
        mb.pushMatrix();
        mb.translate({width * 0.5f + 0.004f, 0.24f, 0.0f});
        mb.rotateY(90.0f);
        mb.addPanel(Vec3{}, 0.3f, 0.09f, palette::hex("D43A33"));
        mb.addPanel({0.0f, 0.0f, 0.002f}, 0.09f, 0.3f, palette::hex("D43A33"));
        mb.popMatrix();
    }
}

void pickup(MeshBuilder& mb, Rng& rng) {
    const Color body = pick(rng, palette::CarBodies);
    constexpr float length = 1.0f, width = 0.44f;

    mb.addGroundedBox({0.0f, 0.1f, 0.0f}, {width, 0.18f, length}, body);
    mb.addGroundedBox({0.0f, 0.28f, length * 0.16f},
                      {width * 0.9f, 0.19f, length * 0.4f}, body);
    // Open bed with side walls.
    mb.addBox({ width * 0.46f, 0.33f, -length * 0.22f}, {0.04f, 0.14f, length * 0.48f}, body);
    mb.addBox({-width * 0.46f, 0.33f, -length * 0.22f}, {0.04f, 0.14f, length * 0.48f}, body);
    mb.addBox({0.0f, 0.33f, -length * 0.47f}, {width, 0.14f, 0.04f}, body);

    mb.pushMatrix();
    mb.translate({0.0f, 0.36f, length * 0.36f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.78f, 0.13f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.1f);
}

void bus(MeshBuilder& mb, Rng& rng, const Color& body, bool school) {
    (void)rng;
    constexpr float L = 1.02f, half = 0.25f;
    const Color low = school ? body : palette::shade(body, 0.12f), roof = school ? palette::hex("EDE6CF") : palette::hex("E6E8EA");
    if (school) {
        // Bonneted, as school buses are.
        sweep(mb, {{L, 0.24f, 0.2f}, {L - 0.04f, 0.38f, 0.21f}, {L - 0.34f, 0.42f, 0.23f}}, 0.1f, 0.21f, body);
        mb.addGroundedBox({0.0f, 0.12f, -0.17f}, {half * 2, 0.62f, (L - 0.17f) * 2}, body);
    } else {
        sweep(mb, {{L, 0.40f, half * 0.96f}, {L - 0.05f, 0.76f, half * 0.96f}, {-L, 0.76f, half}}, 0.1f, half, body);
        mb.addBox({0.0f, 0.17f, 0.0f}, {half * 2 + 0.008f, 0.12f, L * 1.94f}, low);
    }
    mb.addBox({0.0f, 0.765f, school ? -0.17f : -0.03f}, {half * 1.9f, 0.035f, school ? 1.66f : 1.92f}, roof);
    const float front = school ? L - 0.34f : L - 0.01f;
    mb.pushSurface(surfaces::Glass);
    for (float e : {-1.0f, 1.0f}) {
        const int n = school ? 7 : 5;
        const float a = front - 0.16f, b = -L + 0.1f, step = (a - b) / float(n);
        for (int i = 0; i < n; ++i)
            mb.addBox({e * half, 0.56f, a - step * (float(i) + 0.5f)}, {0.012f, 0.2f, step * 0.84f}, kGlass.withAlpha(0.7f));
    }
    mb.addBox({0.0f, 0.56f, front - (school ? 0.0f : 0.022f)}, {half * 1.75f, 0.24f, 0.014f}, kGlass);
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
        mb.addBox({0.0f, 0.725f, L - 0.034f}, {0.34f, 0.045f, 0.012f}, lamp(palette::hex("FFB43A")));
        mb.addBox({-half - 0.004f, 0.36f, L - 0.2f}, {0.01f, 0.46f, 0.16f}, palette::hex("30343A"));
    }
    ends(mb, half * 0.94f, L, -L, 0.2f);
    wheels(mb, half - 0.012f, L * 0.62f, -L * 0.55f, 0.105f);
}

// A flat-fronted lorry cab with its nose at `nose`.
void cab(MeshBuilder& mb, const Color& paint, float nose, float height, bool deflector) {
    constexpr float half = 0.25f;
    const float back = nose - 0.46f;
    sweep(mb, {{nose, 0.38f, half * 0.96f}, {nose - 0.035f, height, half * 0.94f}, {back, height, half * 0.96f}}, 0.13f, half, paint);
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0.0f, height - 0.15f, nose - 0.016f}, {half * 1.7f, 0.19f, 0.02f}, kGlass);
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
constexpr float kVehicleScale = 0.68f;

void build(MeshBuilder& mb, VehicleKind kind, int32_t seed) {
    Rng rng(seed);
    // Vehicles are modelled at something close to a tile long because that is
    // the easy scale to draw them at, but a car that nearly fills its lane
    // reads as squashed and leaves no road showing. Everything is built at
    // full size and then stood down to the scale traffic actually looks right
    // at against buildings and a kerb.
    mb.pushMatrix();
    mb.scale(kVehicleScale);
    // Car bodywork is clear-coated: smoother than a wall, and it catches a
    // highlight, which is most of what makes traffic read as traffic.
    mb.pushSurface(surfaces::Paint);
    const Color any = palette::jitter(pick(rng, palette::CarBodies), rng, 0.05f);
    switch (kind) {
        case VehicleKind::Van:       van(mb, rng, palette::jitter(rng.chance(0.6f) ? palette::hex("E0E0E0") : any, rng, 0.06f)); break;
        case VehicleKind::Pickup:    pickup(mb, rng); break;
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
        default:                      return 0.94f;
    }
}

} // namespace cityscape::vehiclemesh
