#include "mesh/lettering.h"
#include "math/scale.h"
#include "mesh/landmarks.h"
#include "mesh/aircraft_mesh.h"
#include "mesh/nature.h"
#include "mesh/vehicle_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace cityscape::buildingmesh::landmarks {
namespace {

constexpr float kStorey = 1.05f;
const Color kWhite = palette::hex("ECECE4");

Color lit(const Color& c) { return c.withAlpha(0.0f); }         // glows after dark
Color shopLit(const Color& c) { return c.withAlpha(0.06f); }

// Capitals standing proud of a wall that faces +Z.
void letters(MeshBuilder& mb, const Vec3& centre, float height, const char* text, const Color& c) {
    lettering::write(mb, text, height, lettering::block(text, height), c, [&](float x, float y, bool front) { return centre + Vec3{x, y, front ? 0.024f : 0.0f}; });
}

// Panes in a frame on a wall that faces +Z.
void glazing(MeshBuilder& mb, const Vec3& centre, float w, float h, int nx, int ny, const Color& glass, const Color& frame) {
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(centre + Vec3{0, 0, 0.004f}, w, h, glass);
    mb.popSurface();
    for (int i = 0; i <= nx; ++i) mb.addBox(centre + Vec3{-w * 0.5f + w * float(i) / float(nx), 0, 0.012f}, {0.03f, h, 0.03f}, frame);
    for (int i = 0; i <= ny; ++i) mb.addBox(centre + Vec3{0, -h * 0.5f + h * float(i) / float(ny), 0.012f}, {w + 0.03f, 0.03f, 0.03f}, frame);
}

// A roller shutter in its frame, facing +Z, with its sill at centre.y.
void shutter(MeshBuilder& mb, const Vec3& sill, float w, float h, const Color& door, const Color& frame) {
    mb.addBox(sill + Vec3{0, h * 0.5f, 0.0f}, {w, h, 0.02f}, door);
    const int slats = std::max(4, int(h / 0.085f));
    for (int i = 1; i < slats; ++i) mb.addBox(sill + Vec3{0, h * float(i) / float(slats), 0.013f}, {w * 0.985f, 0.012f, 0.008f}, palette::shade(door, 0.16f));
    for (float e : {-1.0f, 1.0f}) mb.addBox(sill + Vec3{e * (w * 0.5f + 0.03f), h * 0.5f, 0.012f}, {0.06f, h, 0.05f}, frame);
    mb.addBox(sill + Vec3{0, h + 0.04f, 0.012f}, {w + 0.12f, 0.09f, 0.06f}, frame);
}

// A shed in ribbed metal: walls with a shadow line every rib, four ways round.
void ribbedShed(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& clad) {
    mb.addGroundedBox(at, size, clad);
    const Color rib = palette::shade(clad, 0.11f);
    for (int face = 0; face < 4; ++face) {
        const bool x = face < 2; const float e = face % 2 ? 1.0f : -1.0f, run = x ? size.x : size.z;
        const int n = std::max(4, int(run / 0.15f));
        for (int i = 0; i < n; ++i) {
            const float o = -run * 0.5f + run * (float(i) + 0.5f) / float(n);
            const Vec3 p = x ? Vec3{at.x + o, at.y + size.y * 0.5f, at.z + e * size.z * 0.5f} : Vec3{at.x + e * size.x * 0.5f, at.y + size.y * 0.5f, at.z + o};
            mb.addBox(p, x ? Vec3{0.035f, size.y * 0.995f, 0.016f} : Vec3{0.016f, size.y * 0.995f, 0.035f}, rib);
        }
    }
}

// A curved roof spanning x, open underneath, with filled ends if asked.
void vault(MeshBuilder& mb, const Vec3& eaves, float w, float d, float rise, const Color& skin, const Color* ends) {
    constexpr int kAcross = 18;
    const int ribs = std::max(3, int(d / 0.28f));
    std::vector<Vec3> p, n; std::vector<Color> c;
    const auto at = [&](int k, float lift) {
        const float a = kPi * (1.0f - float(k) / float(kAcross));
        return Vec3{eaves.x + std::cos(a) * w * 0.5f, eaves.y + std::sin(a) * (rise + lift) + lift * 0.4f, 0.0f};
    };
    for (int i = 0; i <= ribs * 2; ++i)
        for (int k = 0; k <= kAcross; ++k) {
            const float a = kPi * (1.0f - float(k) / float(kAcross));
            Vec3 q = at(k, 0.04f); q.z = eaves.z - d * 0.5f + d * float(i) / float(ribs * 2);
            p.push_back(q); n.push_back(Vec3{std::cos(a) * rise, std::sin(a) * w * 0.5f, 0.0f}.normalised());
            c.push_back(i % 2 ? palette::shade(skin, 0.07f) : skin);
        }
    mb.addGrid(p, n, c, kAcross + 1);
    // Underside, seen through an open end, and the fascia round the edge.
    for (int k = 0; k < kAcross; ++k)
        for (float e : {-1.0f, 1.0f}) {
            Vec3 a = at(k, 0.0f), b = at(k + 1, 0.0f), a1 = at(k, 0.05f), b1 = at(k + 1, 0.05f);
            for (Vec3* v : {&a, &b, &a1, &b1}) v->z = eaves.z + e * d * 0.5f;
            if (e > 0) mb.addQuad(a, b, b1, a1, palette::shade(skin, 0.2f)); else mb.addQuad(b, a, a1, b1, palette::shade(skin, 0.2f));
            if (ends) {
                const Vec3 foot{eaves.x, eaves.y, eaves.z + e * (d * 0.5f - 0.03f)};
                a.z = b.z = foot.z;
                if (e > 0) mb.addTriangle(foot, b, a, *ends); else mb.addTriangle(foot, a, b, *ends);
            }
            if (e > 0) { Vec3 c0 = at(k, 0.0f), c1 = at(k + 1, 0.0f), d0 = c0, d1 = c1; c0.z = c1.z = eaves.z - d * 0.5f; d0.z = d1.z = eaves.z + d * 0.5f; mb.addQuad(c0, c1, d1, d0, palette::shade(skin, 0.35f)); }
        }
}

void tarmac(MeshBuilder& mb, const Vec3& at, float w, float d, const Color& c = palette::hex("44474C")) {
    mb.pushSurface(surfaces::Asphalt); mb.addFlatQuad(at, w, d, c); mb.popSurface();
}
void stripe(MeshBuilder& mb, const Vec3& at, float w, float d, const Color& c = kWhite) {
    mb.pushSurface(surfaces::RoadPaint); mb.addFlatQuad(at, w, d, c); mb.popSurface();
}
void parked(MeshBuilder& mb, VehicleKind kind, float x, float z, float turn, int32_t seed, float y = 0.03f) {
    mb.pushMatrix(); mb.translate({x, y, z}); mb.rotateY(turn); vehiclemesh::build(mb, kind, seed, 0); mb.popMatrix();
}
VehicleKind someCar(Rng& rng) {
    const VehicleKind k[] = {VehicleKind::Car, VehicleKind::Hatchback, VehicleKind::Estate, VehicleKind::Suv, VehicleKind::Car, VehicleKind::Pickup};
    return k[rng.range(0, 6)];
}
void lampPost(MeshBuilder& mb, const Vec3& at, float h) {
    mb.addCylinder(at, 0.022f, 0.016f, h, 6, palette::hex("55595E"), false);
    mb.pushSurface(surfaces::Lamp); mb.addBox(at + Vec3{0, h, 0}, {0.2f, 0.03f, 0.08f}, palette::hex("F6F2DC")); mb.popSurface();
}
void flag(MeshBuilder& mb, const Vec3& at, float h, const Color& c) {
    mb.addCylinder(at, 0.016f, 0.01f, h, 6, palette::hex("D8DADC"), true);
    for (int i = 0; i < 4; ++i) mb.addBox(at + Vec3{0.05f + float(i) * 0.075f, h - 0.13f - std::sin(float(i) * 1.1f) * 0.014f, std::sin(float(i) * 1.4f) * 0.014f}, {0.078f, 0.17f, 0.008f}, c);
}
void fence(MeshBuilder& mb, const Vec3& a, const Vec3& b, float h = 0.26f) {
    const Vec3 run = b - a; const float len = run.length(); const int n = std::max(1, int(len / 0.4f));
    const Color post = palette::hex("7B8288");
    for (int i = 0; i <= n; ++i) mb.addBox(a + run * (float(i) / float(n)) + Vec3{0, h * 0.5f, 0}, {0.022f, h, 0.022f}, post);
    for (float y : {0.35f, 0.68f, 0.99f}) mb.addBox((a + b) * 0.5f + Vec3{0, h * y, 0}, {std::fabs(run.x) + 0.012f, 0.012f, std::fabs(run.z) + 0.012f}, post);
}
// A brick or steel chimney with hoops and a lip.
void stack(MeshBuilder& mb, const Vec3& at, float r, float h, const Color& c, const Color& band, int bands) {
    mb.addCylinder(at, r, r * 0.76f, h, 18, c, false);
    for (int b = 1; b <= bands; ++b) { const float t = float(b) / float(bands + 1), q = r * (1.0f - 0.24f * t); mb.addCylinder(at + Vec3{0, h * t, 0}, q * 1.04f, q * 1.02f, h * 0.05f, 18, band, false); }
    mb.addCylinder(at + Vec3{0, h - 0.05f, 0}, r * 0.86f, r * 0.86f, 0.09f, 18, palette::shade(c, 0.3f), true, false, palette::hex("1C1A19"));
}

} // namespace

static void airBridge(MeshBuilder& mb, float stand, float wall, float edge);
static void walkway(MeshBuilder& mb, float x, float z0, float z1);

// --- the airport ------------------------------------------------------------

void runway(MeshBuilder& mb, const Vec3& foot) {
    mb.pushSurface(surfaces::Ground);
    mb.addFlatQuad({0.0f, 0.022f, 0.0f}, foot.x + 0.14f, foot.z + 0.14f, palette::hex("6C8A4C"));
    mb.popSurface();
    tarmac(mb, {0.0f, 0.03f, 0.0f}, foot.x + 0.1f, foot.z * 0.52f, palette::hex("3B3D41"));
    mb.pushSurface(surfaces::RoadPaint);
    const float y = 0.037f, half = foot.x * 0.5f;
    for (float e : {-1.0f, 1.0f}) {
        mb.addFlatQuad({0.0f, y, e * foot.z * 0.245f}, foot.x * 0.97f, 0.05f, kWhite);
        for (int i = 0; i < 8; ++i) if (i != 3 && i != 4) mb.addFlatQuad({e * (half - 0.55f), y, (float(i) - 3.5f) * 0.17f}, 0.62f, 0.09f, kWhite);
        for (float z : {-0.32f, 0.32f}) mb.addFlatQuad({e * (half - 2.3f), y, z}, 0.75f, 0.17f, kWhite);
        for (float z : {-0.12f, 0.12f}) { mb.addFlatQuad({e * (half - 1.2f), y, z}, 0.3f, 0.035f, kWhite); mb.addFlatQuad({e * (half - 1.07f), y, z}, 0.035f, 0.15f, kWhite); }
    }
    for (float x = -half + 1.9f; x <= half - 1.8f; x += 0.82f) mb.addFlatQuad({x, y, 0.0f}, 0.45f, 0.06f, kWhite);
    // Black rubber where everything touches down.
    for (float e : {-1.0f, 1.0f}) for (float z : {-0.13f, 0.14f}) mb.addFlatQuad({e * (half - 2.9f), y - 0.003f, z}, 1.9f, 0.09f, palette::hex("26272A"));
    mb.popSurface();
    mb.pushSurface(surfaces::Lamp);
    for (float x = -half + 0.1f; x <= half - 0.05f; x += 0.7f)
        for (float e : {-1.0f, 1.0f}) mb.addBox({x, 0.055f, e * foot.z * 0.275f}, {0.05f, 0.05f, 0.05f}, palette::hex("F6F2DC"));
    mb.popSurface();
    mb.addCylinder({half * 0.6f, 0.0f, foot.z * 0.42f}, 0.016f, 0.012f, 0.6f, 6, kWhite, false);
    for (int i = 0; i < 4; ++i) mb.addBox({half * 0.6f + 0.06f + float(i) * 0.075f, 0.57f - float(i) * 0.012f, foot.z * 0.42f}, {0.076f, 0.085f - float(i) * 0.013f, 0.085f - float(i) * 0.013f}, i % 2 ? kWhite : palette::hex("E0562A"));
}

void apron(MeshBuilder& mb, const Vec3& foot, int32_t seed) {
    Rng rng(seed);
    const Color yellow = palette::hex("E3B52C"), slab = palette::hex("8E8F8C");
    // Concrete, poured in bays.
    mb.pushSurface(surfaces::Stone); mb.addFlatQuad({0, 0.026f, 0}, foot.x + 0.14f, foot.z + 0.14f, slab); mb.popSurface();
    for (float x = -foot.x * 0.5f + 1.0f; x < foot.x * 0.5f; x += 1.0f) mb.addFlatQuad({x, 0.029f, 0}, 0.018f, foot.z + 0.1f, palette::shade(slab, 0.2f));
    // The taxiway along the far edge, and a lead-in line to each stand.
    const float taxi = -foot.z * 0.5f + 0.35f;
    stripe(mb, {0, 0.034f, taxi}, foot.x + 0.14f, 0.045f, yellow);
    for (float x : {-1.45f, 1.45f}) {
        stripe(mb, {x, 0.034f, 0.2f}, 0.045f, foot.z - 1.1f, yellow);
        stripe(mb, {x, 0.034f, foot.z * 0.5f - 0.1f}, 0.5f, 0.05f, yellow);
        stripe(mb, {x - 1.3f, 0.034f, 0.45f}, 0.03f, foot.z - 1.3f, palette::hex("C8352C"));
    }
    stripe(mb, {2.75f, 0.034f, 0.45f}, 0.03f, foot.z - 1.3f, palette::hex("C8352C"));
    // Out to the back door of each plane, for those who are not using a bridge.
    for (float x : {-1.45f, 1.45f}) { walkway(mb, x - 0.72f, foot.z * 0.5f + 0.05f, -0.42f); stripe(mb, {x - 0.45f, 0.037f, -0.42f}, 0.5f, 0.26f, palette::hex("3F8F5A")); }
    const char* airlines[] = {"B8322B", "1D5C93", "2E7D5B", "D0862A", "5A3F86"};
    const float taken = -freeStand(seed);
    mb.pushMatrix(); mb.translate({taken, 0.035f, 0.2f});
    aircraftmesh::airliner(mb, palette::hex(airlines[rng.range(0, 5)]));
    mb.popMatrix();
    mb.pushMatrix(); mb.translate({taken - 0.3f, 0.035f, -0.42f});
    for (int i = 0; i < 6; ++i) mb.addGroundedBox({-0.12f + 0.045f * float(i), 0, 0}, {0.046f, 0.05f + 0.045f * float(i), 0.16f}, palette::hex("D8DBDD"));
    for (float e : {-0.085f, 0.085f}) { mb.pushMatrix(); mb.translate({-0.01f, 0.3f, e}); mb.rotateZ(45.0f); mb.addBox(Vec3{}, {0.36f, 0.012f, 0.012f}, palette::hex("E0B32C")); mb.popMatrix(); }
    mb.popMatrix();
    // Ground crew's kit: a baggage train, steps and a bowser.
    const float g = taken + 0.62f;
    for (int i = 0; i < 4; ++i) {
        mb.addBox({g, 0.1f, 0.25f - float(i) * 0.2f}, {0.1f, i ? 0.03f : 0.1f, 0.16f}, i ? palette::hex("6E7378") : palette::hex("E0B32C"));
        if (i) mb.addBox({g, 0.15f, 0.25f - float(i) * 0.2f}, {0.09f, 0.08f, 0.13f}, palette::jitter(palette::hex("5C6A78"), rng, 0.16f));
    }
    parked(mb, VehicleKind::Tanker, taken + 0.95f, -0.1f, 0.0f, seed, 0.035f);
    lampPost(mb, {0.0f, 0.0f, foot.z * 0.5f - 0.05f}, 1.5f);
}

// A walkway from the lounge to an aircraft's door: a fixed tunnel, a sloping
// telescopic one, and the cab that meets the plane. `stand` is where the nose
// line of the aircraft is, `wall` the terminal's back wall and `edge` the end
// of its plot; the stands lie just beyond.
static void airBridge(MeshBuilder& mb, float stand, float wall, float edge) {
    const Color skin = palette::hex("DDE1E3"), glass = palette::hex("4F6B80"), dark = palette::hex("3E454B");
    const float bend = edge - 0.42f, door = edge - 0.72f, x = stand + 0.56f;
    const auto tunnel = [&](const Vec3& a, const Vec3& b, float w) {
        const Vec3 run = b - a; const float len = run.length();
        mb.pushMatrix(); mb.translate((a + b) * 0.5f); mb.rotateY(std::atan2(run.x, run.z) * kRad2Deg); mb.rotateX(-std::asin(run.y / len) * kRad2Deg);
        mb.addBox(Vec3{}, {w, 0.24f, len}, skin); mb.pushSurface(surfaces::Glass); mb.addBox({0, 0.02f, 0}, {w + 0.008f, 0.09f, len * 0.92f}, glass.withAlpha(0.06f)); mb.popSurface();
        const int ribs = std::max(2, int(len / 0.16f)); for (int i = 0; i <= ribs; ++i) mb.addBox({0, 0, (float(i) / float(ribs) - 0.5f) * len}, {w + 0.02f, 0.255f, 0.014f}, palette::hex("AEB6BB"));
        mb.popMatrix();
    };
    tunnel({x, 0.6f, wall + 0.05f}, {x, 0.56f, bend}, 0.24f);
    mb.addCylinder({x, 0.42f, bend}, 0.17f, 0.17f, 0.27f, 16, skin, true, true);
    mb.addCylinder({x, 0, bend}, 0.045f, 0.045f, 0.42f, 10, palette::hex("7B8288"), false);
    tunnel({x, 0.55f, bend}, {stand + 0.24f, 0.42f, door}, 0.2f);
    mb.addBox({stand + 0.19f, 0.4f, door - 0.01f}, {0.16f, 0.26f, 0.2f}, dark); mb.addBox({stand + 0.12f, 0.4f, door - 0.01f}, {0.03f, 0.29f, 0.23f}, palette::hex("1B1D20"));
    for (float e : {-0.05f, 0.05f}) mb.addCylinder({stand + 0.34f + e, 0, (bend + door) * 0.5f}, 0.018f, 0.018f, 0.34f, 8, dark, false);
    mb.addBox({stand + 0.34f, 0.04f, (bend + door) * 0.5f}, {0.18f, 0.08f, 0.08f}, dark);
}

// The painted path for passengers who walk out to their plane.
static void walkway(MeshBuilder& mb, float x, float z0, float z1) {
    stripe(mb, {x, 0.036f, (z0 + z1) * 0.5f}, 0.3f, std::fabs(z1 - z0), palette::hex("3F8F5A"));
    for (float e : {-0.16f, 0.16f}) stripe(mb, {x + e, 0.04f, (z0 + z1) * 0.5f}, 0.022f, std::fabs(z1 - z0));
    for (float z = std::min(z0, z1) + 0.1f; z < std::max(z0, z1); z += 0.2f) stripe(mb, {x, 0.041f, z}, 0.2f, 0.05f);
}

// Check-in below, lounges above, and gates numbered along the back.
void departures(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color frame = palette::hex("E6E9EA"), stone = palette::jitter(palette::hex("BDB6A8"), rng, 0.02f), blue = palette::hex("1F5F8B"), yellow = palette::hex("F2C230");
    const float w = foot.x * 0.96f, d = foot.z * 0.5f, z = -foot.z * 0.17f, back = z - d * 0.5f, front = z + d * 0.5f;
    tarmac(mb, {0, 0.03f, foot.z * 0.34f}, foot.x, foot.z * 0.32f);
    mb.addGroundedBox({0, 0, z}, {w, 0.12f, d}, palette::shade(stone, 0.3f));
    parts::glassBlock(mb, {0, 0.12f, z}, {w * 0.97f, 0.72f, d * 0.96f}, palette::GlassDay, frame);
    mb.addBox({0, 0.88f, z}, {w, 0.12f, d}, stone);
    parts::glassBlock(mb, {0, 0.94f, z - d * 0.06f}, {w * 0.92f, 0.6f, d * 0.8f}, palette::GlassDay, frame);
    mb.pushMatrix(); mb.translate({0, 1.63f, z - d * 0.04f}); mb.rotateX(4.0f); mb.addBox(Vec3{}, {w * 1.02f, 0.07f, d * 1.12f}, frame); mb.popMatrix();
    mb.addBox({0, 0.99f, front + 0.02f}, {w * 0.5f, 0.24f, 0.06f}, blue); letters(mb, {0, 0.99f, front + 0.05f}, 0.16f, "DEPARTURES", lit(kWhite));
    for (float x : {-w * 0.3f, 0.0f, w * 0.3f}) glazing(mb, {x, 0.42f, d * 0.48f + z + 0.03f}, 0.5f, 0.54f, 4, 1, shopLit(palette::GlassDay), palette::hex("3C4248"));
    mb.addBox({0, 0.78f, front + 0.24f}, {w * 0.9f, 0.04f, 0.46f}, frame); for (int i = 0; i < 6; ++i) mb.addCylinder({-w * 0.42f + w * 0.84f * float(i) / 5.0f, 0, front + 0.42f}, 0.02f, 0.02f, 0.77f, 8, frame, false);
    // Gate signs on the side that faces the planes, and both bridges.
    for (int i = 0; i < 2; ++i) {
        const float x = i ? 1.45f : -1.45f;
        airBridge(mb, x, back, -foot.z * 0.5f);
        mb.pushMatrix(); mb.translate({x - 0.1f, 1.16f, back + d * 0.04f - 0.05f}); mb.rotateY(180.0f); mb.addBox(Vec3{}, {0.5f, 0.26f, 0.04f}, yellow.withAlpha(0.0f)); letters(mb, {0, 0, 0.02f}, 0.15f, "GATE", palette::hex("22242A")); mb.popMatrix();
    }
    // Trolleys, and people being dropped off.
    for (int i = 0; i < 9; ++i) { const float x = -w * 0.44f + 0.05f * float(i); mb.addBox({x, 0.1f, front + 0.12f}, {0.03f, 0.02f, 0.12f}, palette::hex("AEB6BB")); mb.addBox({x, 0.14f, front + 0.17f}, {0.03f, 0.08f, 0.012f}, palette::hex("AEB6BB")); }
    for (int i = 0; i < 4; ++i) parked(mb, i % 2 ? VehicleKind::Taxi : someCar(rng), -w * 0.36f + w * 0.24f * float(i), foot.z * 0.43f, 90.0f, rng.range(0, 9999));
}

// Tickets and a waiting room on the quay, a covered way down to the berth.
void ferryTerminal(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color blue = palette::hex("1F5F8B"), white = palette::hex("EEF0F0"), timber = palette::hex("8A6C4A");
    mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, -2.4f, 0}, {foot.x + 0.06f, 2.43f, foot.z + 0.06f}, palette::hex("99968C")); mb.popSurface();
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.036f, 0}, foot.x, foot.z, palette::hex("ABA698")); mb.popSurface();
    parts::block(mb, {-foot.x * 0.14f, 0.03f, foot.z * 0.02f}, {foot.x * 0.56f, 1.05f, foot.z * 0.4f}, 0, white, 1.0f, false);
    mb.pushSurface(surfaces::Metal); mb.addHipRoof({-foot.x * 0.14f, 1.08f, foot.z * 0.02f}, {foot.x * 0.62f, 0, foot.z * 0.48f}, 0.42f, blue); mb.popSurface();
    const float fz = foot.z * 0.22f;
    for (int i = 0; i < 4; ++i) { const Vec3 w{-foot.x * 0.14f + (float(i) - 1.5f) * 0.5f, 0.5f, fz + 0.004f}; glazing(mb, w, 0.34f, 0.44f, 2, 2, shopLit(palette::GlassDay), blue); mb.addBox(w + Vec3{0, -0.26f, 0.05f}, {0.4f, 0.025f, 0.1f}, timber); }
    mb.addBox({-foot.x * 0.14f, 0.92f, fz + 0.03f}, {foot.x * 0.5f, 0.2f, 0.05f}, blue); letters(mb, {-foot.x * 0.14f, 0.92f, fz + 0.055f}, 0.13f, "FERRY TICKETS", lit(kWhite));
    // Clock turret, so nobody misses the boat.
    mb.addGroundedBox({-foot.x * 0.14f, 1.3f, foot.z * 0.02f}, {0.34f, 0.5f, 0.34f}, white); mb.addPyramid({-foot.x * 0.14f, 1.8f, foot.z * 0.02f}, {0.44f, 0, 0.44f}, 0.32f, blue);
    mb.addBox({-foot.x * 0.14f, 1.57f, foot.z * 0.02f + 0.176f}, {0.24f, 0.24f, 0.01f}, lit(palette::hex("F6F2DC"))); mb.addBox({-foot.x * 0.14f, 1.61f, foot.z * 0.02f + 0.184f}, {0.016f, 0.1f, 0.006f}, palette::hex("22242A")); mb.addBox({-foot.x * 0.14f + 0.03f, 1.57f, foot.z * 0.02f + 0.184f}, {0.07f, 0.016f, 0.006f}, palette::hex("22242A"));
    // The pier: decking on piles out over the water, a canopy, a gangway.
    const float px = foot.x * 0.33f, out = foot.z * 0.5f + 1.7f, mid = -foot.z * 0.5f - 0.85f;
    mb.addBox({px, 0.0f, mid + 0.4f}, {0.8f, 0.07f, out}, timber);
    for (int i = 0; i < 5; ++i) for (float e : {-0.34f, 0.34f}) mb.addCylinder({px + e, -2.4f, -foot.z * 0.5f - 0.25f - 0.36f * float(i)}, 0.045f, 0.045f, 2.4f, 8, palette::shade(timber, 0.35f), false);
    for (float z = -foot.z * 0.5f - 1.6f; z < foot.z * 0.1f; z += 0.55f) for (float e : {-0.36f, 0.36f}) mb.addCylinder({px + e, 0.03f, z}, 0.02f, 0.02f, 0.72f, 8, white, false);
    vault(mb, {px, 0.75f, mid + 0.55f}, 0.9f, out * 0.86f, 0.16f, blue, nullptr);
    mb.pushMatrix(); mb.translate({px + 0.62f, 0.02f, -foot.z * 0.5f - 1.3f}); mb.rotateZ(-6.0f); mb.addBox(Vec3{}, {0.5f, 0.03f, 0.24f}, palette::hex("B9BEC2")); mb.popMatrix();
    for (int i = 0; i < 3; ++i) mb.addBox({-foot.x * 0.4f + 0.42f * float(i), 0.12f, -foot.z * 0.36f}, {0.34f, 0.025f, 0.1f}, timber);
    lampPost(mb, {foot.x * 0.12f, 0, foot.z * 0.38f}, 0.9f); flag(mb, {foot.x * 0.42f, 0.03f, foot.z * 0.4f}, 1.3f, blue);
    parked(mb, VehicleKind::Taxi, -foot.x * 0.3f, foot.z * 0.4f, 90.0f, rng.range(0, 999), 0.04f);
}

// A working quay: a wall down into the water, cranes, containers and sheds.
void harbour(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color steel = palette::hex("6E757B"), red = palette::hex("B5452F");
    mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, -2.4f, 0}, {foot.x + 0.06f, 2.43f, foot.z + 0.06f}, palette::hex("8F8C82")); mb.popSurface();
    tarmac(mb, {0, 0.036f, 0}, foot.x, foot.z, palette::hex("67696B"));
    ribbedShed(mb, {-foot.x * 0.29f, 0.03f, foot.z * 0.12f}, {foot.x * 0.38f, 0.95f, foot.z * 0.56f}, palette::jitter(palette::hex("7F97A6"), rng, 0.04f));
    mb.pushSurface(surfaces::Metal); mb.addGableRoof({-foot.x * 0.29f, 0.98f, foot.z * 0.12f}, {foot.x * 0.38f, 0, foot.z * 0.56f}, 0.26f, palette::hex("4F5B64"), true, 0.05f, palette::hex("7F97A6"), surfaces::Metal); mb.popSurface();
    shutter(mb, {-foot.x * 0.29f, 0.03f, foot.z * 0.4f + 0.02f}, 0.7f, 0.66f, palette::hex("C9CED1"), steel);
    // A ship-to-shore crane, its boom out over the water at -Z.
    const float cx = foot.x * 0.2f, cz = -foot.z * 0.24f;
    for (float x : {-0.36f, 0.36f}) for (float z : {-0.3f, 0.34f}) mb.addGroundedBox({cx + x, 0.03f, cz + z}, {0.07f, 1.7f, 0.07f}, red);
    for (float z : {-0.3f, 0.34f}) mb.addBox({cx, 0.86f, cz + z}, {0.76f, 0.06f, 0.05f}, red);
    for (float x : {-0.14f, 0.14f}) mb.addBox({cx + x, 1.74f, cz - 0.5f}, {0.05f, 0.09f, 2.9f}, red);
    mb.addGroundedBox({cx, 1.74f, cz - 0.1f}, {0.12f, 0.62f, 0.12f}, red); mb.addBox({cx, 1.84f, cz + 0.62f}, {0.36f, 0.2f, 0.4f}, steel);
    for (float t : {-1.5f, 0.75f}) { const Vec3 a{cx, 2.34f, cz - 0.1f}, b{cx, 1.78f, cz - 0.1f + t}; const Vec3 run = b - a; mb.pushMatrix(); mb.translate((a + b) * 0.5f); mb.rotateX(std::atan2(-run.y, run.z) * kRad2Deg); mb.addBox(Vec3{}, {0.014f, 0.014f, run.length()}, steel); mb.popMatrix(); }
    mb.addBox({cx, 1.64f, cz - 1.0f}, {0.24f, 0.1f, 0.2f}, steel); mb.addBox({cx, 1.3f, cz - 1.0f}, {0.012f, 0.6f, 0.012f}, steel); mb.addBox({cx, 0.95f, cz - 1.0f}, {0.21f, 0.14f, 0.4f}, palette::hex("2F6B9E"));
    const Color boxes[] = {palette::hex("B5452F"), palette::hex("2F6B9E"), palette::hex("3E7F55"), palette::hex("D39A2B"), palette::hex("8B8F94")};
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 2; ++k) for (int y = 0; y < 1 + rng.range(0, 3); ++y) mb.addGroundedBox({foot.x * 0.08f + 0.27f * float(i), 0.03f + 0.15f * float(y), foot.z * (0.16f + 0.18f * float(k))}, {0.24f, 0.145f, 0.44f}, palette::jitter(boxes[rng.range(0, 5)], rng, 0.05f));
    for (float x = -foot.x * 0.46f; x < foot.x * 0.48f; x += 0.6f) { mb.addCylinder({x, 0.03f, -foot.z * 0.47f}, 0.045f, 0.035f, 0.12f, 10, palette::hex("22252A"), true); mb.addCylinder({x + 0.25f, -0.32f, -foot.z * 0.5f - 0.05f}, 0.05f, 0.05f, 0.22f, 10, palette::hex("1B1C1F"), true, true); }
    parked(mb, VehicleKind::Tipper, foot.x * 0.38f, -foot.z * 0.05f, 0.0f, rng.range(0, 999), 0.04f);
}

void terminal(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color frame = palette::hex("E6E9EA"), steel = palette::hex("C9CFD3"), stone = palette::jitter(palette::hex("CFC8BA"), rng, 0.02f);
    const float w = foot.x * 0.96f, d = foot.z * 0.6f, h = 1.35f, z = -foot.z * 0.12f;
    tarmac(mb, {0, 0.03f, foot.z * 0.36f}, foot.x, foot.z * 0.28f);
    stripe(mb, {0, 0.036f, foot.z * 0.36f}, foot.x * 0.94f, 0.03f);
    // The hall: glass on all sides under one long wave of a roof.
    mb.addGroundedBox({0, 0, z}, {w, 0.16f, d}, palette::shade(stone, 0.35f));
    parts::glassBlock(mb, {0, 0.16f, z}, {w * 0.95f, h, d * 0.92f}, palette::GlassDay, frame);
    constexpr int waves = 3;
    for (int i = 0; i < waves; ++i) vault(mb, {(float(i) - 1.0f) * w / float(waves), h + 0.2f, z + 0.06f}, w / float(waves) * 1.02f, d * 1.22f, 0.46f, steel, &frame);
    for (int i = 0; i <= waves; ++i) {
        const float x = (float(i) - 1.5f) * w / float(waves) * 0.985f;
        for (float e : {-1.0f, 1.0f}) mb.addCylinder({x, 0.0f, z + 0.06f + e * d * 0.55f}, 0.045f, 0.035f, h + 0.24f, 10, frame, false);
    }
    // Set-down canopy, doors and the name over them.
    mb.addBox({0, 0.86f, z + d * 0.5f + 0.42f}, {w * 0.78f, 0.05f, 0.66f}, frame);
    for (int i = 0; i < 6; ++i) mb.addCylinder({-w * 0.36f + w * 0.72f * float(i) / 5.0f, 0.0f, z + d * 0.5f + 0.68f}, 0.024f, 0.024f, 0.85f, 8, steel, false);
    letters(mb, {0, 1.08f, z + d * 0.5f + 0.72f}, 0.34f, "AIRPORT", lit(palette::hex("2B6CB0")));
    for (float x : {-w * 0.25f, 0.0f, w * 0.25f}) glazing(mb, {x, 0.44f, z + d * 0.46f + 0.03f}, 0.62f, 0.56f, 4, 1, shopLit(palette::GlassDay), palette::hex("3C4248"));
    for (float x : {-1.45f, 1.45f}) airBridge(mb, x, z - d * 0.5f, -foot.z * 0.5f);
    for (int i = 0; i < 3; ++i) parked(mb, i == 1 ? VehicleKind::Taxi : i == 2 ? VehicleKind::Bus : VehicleKind::Taxi, -1.9f + float(i) * 1.5f, foot.z * 0.42f, 90.0f, rng.range(0, 9999));
}

void hangar(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color clad = palette::jitter(palette::hex("B9C1C6"), rng, 0.03f), dark = palette::hex("2C3136");
    const float w = foot.x * 0.92f, d = foot.z * 0.8f, h = 0.9f, z = -foot.z * 0.08f, open = w * 0.62f;
    tarmac(mb, {0, 0.028f, foot.z * 0.4f}, foot.x, foot.z * 0.2f);
    // Three walls and two door leaves slid back, so there is an inside.
    for (float e : {-1.0f, 1.0f}) {
        ribbedShed(mb, {e * (w * 0.5f - 0.04f), 0, z}, {0.08f, h, d}, clad);
        ribbedShed(mb, {e * (open * 0.5f + (w - open) * 0.25f), 0, z + d * 0.5f - 0.03f}, {(w - open) * 0.5f, h, 0.07f}, palette::shade(clad, 0.1f));
    }
    ribbedShed(mb, {0, 0, z - d * 0.5f + 0.04f}, {w, h, 0.08f}, clad);
    mb.addFlatQuad({0, 0.032f, z}, w * 0.96f, d * 0.96f, palette::hex("7E817F"));
    vault(mb, {0, h, z}, w * 1.02f, d * 1.02f, 0.78f, clad, &clad);
    mb.addBox({0, h - 0.02f, z + d * 0.5f}, {w, 0.1f, 0.12f}, palette::hex("2F6494"));
    letters(mb, {0, h + 0.3f, z + d * 0.5f - 0.01f}, 0.22f, "HANGAR", kWhite);
    mb.addBox({0, h * 0.94f, z}, {open, 0.02f, 0.06f}, lit(palette::hex("FFF2CF")));
    mb.pushMatrix(); mb.translate({0, 0.04f, z + 0.55f});
    if (rng.chance(0.5f)) { mb.scale(0.85f); aircraftmesh::airliner(mb, palette::hex("2E7D5B")); }
    else aircraftmesh::lightAircraft(mb);
    mb.popMatrix();
    (void)dark;
}

void controlTower(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    const Color shaft = palette::hex("D9D7CF"), trim = palette::hex("8B9399");
    const float r = std::min(foot.x, foot.z) * 0.15f, h = 3.5f;
    parts::block(mb, {0, 0, -foot.z * 0.08f}, {foot.x * 0.78f, kStorey, foot.z * 0.6f}, 1, palette::hex("CFC8BA"), 1.4f, true);
    mb.pushSurface(surfaces::Stone);
    std::vector<std::pair<float, float>> flare{{0.0f, 1.25f}, {h * 0.5f, 1.0f}, {h * 0.86f, 1.0f}, {h, 1.75f}};
    for (size_t i = 0; i + 1 < flare.size(); ++i) mb.addCylinder({0, flare[i].first, 0}, r * flare[i].second, r * flare[i + 1].second, flare[i + 1].first - flare[i].first, 24, shaft, false);
    mb.popSurface();
    for (int i = 0; i < 6; ++i) mb.addBox({0, 1.4f + float(i) * 0.3f, r * 1.04f}, {0.09f, 0.16f, 0.03f}, palette::hex("4A6072").withAlpha(0.3f));
    // The gallery, the raked glass of the cab, and its roof.
    mb.addCylinder({0, h, 0}, r * 2.05f, r * 2.05f, 0.07f, 24, trim, true, true);
    mb.addCylinder({0, h + 0.07f, 0}, r * 1.65f, r * 1.7f, 0.16f, 24, shaft, false);
    mb.pushSurface(surfaces::Glass); mb.addCylinder({0, h + 0.23f, 0}, r * 1.66f, r * 2.0f, 0.42f, 24, lit(palette::hex("4F7C93")), false); mb.popSurface();
    for (int i = 0; i < 12; ++i) {
        const float a = float(i) / 12.0f * kTwoPi;
        mb.addBox({std::cos(a) * r * 1.86f, h + 0.44f, std::sin(a) * r * 1.86f}, {0.022f, 0.43f, 0.022f}, trim);
        mb.addBox({std::cos(a) * r * 2.02f, h + 0.17f, std::sin(a) * r * 2.02f}, {0.014f, 0.2f, 0.014f}, trim);
    }
    mb.addCylinder({0, h + 0.65f, 0}, r * 2.15f, r * 1.9f, 0.1f, 24, shaft, true, true);
    mb.addCylinder({0, h + 0.75f, 0}, 0.05f, 0.04f, 0.3f, 8, trim, true);
    mb.pushMatrix(); mb.translate({0, h + 1.1f, 0}); mb.rotateY(25.0f); mb.rotateX(-10.0f); mb.addBox(Vec3{}, {0.72f, 0.16f, 0.05f}, palette::hex("E0562A")); mb.popMatrix();
    for (float x : {-0.12f, 0.14f}) mb.addCylinder({x, h + 0.75f, -0.12f}, 0.012f, 0.006f, 0.7f, 5, kWhite, true);
    mb.addFacetedSphere({0.14f, h + 1.47f, -0.12f}, Vec3{0.03f}, 5, 8, lit(palette::hex("FF3528")));
}

void hotel(MeshBuilder& mb, const Vec3& foot, int floors, Rng& rng) {
    const Color wall = palette::jitter(palette::hex("DAD3C4"), rng, 0.03f), accent = palette::hex("7A3140");
    const float h = float(std::max(5, floors)) * kStorey;
    tarmac(mb, {0, 0.028f, foot.z * 0.36f}, foot.x, foot.z * 0.28f);
    parts::block(mb, {0, 0, -foot.z * 0.16f}, {foot.x * 0.92f, h, foot.z * 0.48f}, int(h / kStorey), wall, 1.9f, true);
    parts::glassBlock(mb, {foot.x * 0.3f, 0, foot.z * 0.1f}, {foot.x * 0.22f, h + 0.35f, foot.z * 0.12f}, palette::GlassDay, palette::hex("4A5056"));
    parts::block(mb, {0, 0, foot.z * 0.14f}, {foot.x * 0.92f, kStorey, foot.z * 0.2f}, 1, palette::hex("B9A88E"), 1.0f, true);
    mb.addBox({-foot.x * 0.1f, 0.8f, foot.z * 0.32f}, {foot.x * 0.4f, 0.07f, foot.z * 0.2f}, accent);
    for (float x : {-0.28f, 0.08f}) mb.addCylinder({foot.x * x, 0, foot.z * 0.4f}, 0.03f, 0.03f, 0.78f, 10, kWhite, false);
    letters(mb, {-foot.x * 0.12f, h - 0.36f, foot.z * 0.08f + 0.01f}, 0.46f, "HOTEL", lit(accent));
    for (int i = 0; i < 3; ++i) flag(mb, {foot.x * (0.24f + 0.08f * float(i)), 0, foot.z * 0.44f}, 1.3f, i == 1 ? palette::hex("2B5AA0") : i ? palette::hex("C8352C") : palette::hex("2E7D5B"));
    parked(mb, VehicleKind::Taxi, -foot.x * 0.12f, foot.z * 0.4f, 90.0f, rng.range(0, 9999));
}

// A charging post with its screen, two leads and a green light. `m` is a metre.
void charger(MeshBuilder& mb, const Vec3& at, float turn, float m) {
    const Color body = palette::hex("E9ECEE"), dark = palette::hex("1E2226"), green = palette::hex("25B062"); mb.pushMatrix(); mb.translate(at); mb.rotateY(turn); mb.scale(m); mb.pushSurface(surfaces::Paint);
    mb.addGroundedBox({}, {0.62f, 0.10f, 0.50f}, palette::hex("9A9C9B")); mb.addChamferedBox({0, 0.10f, 0}, {0.46f, 1.72f, 0.32f}, 0.07f, body); mb.addBox({0, 1.42f, 0.162f}, {0.34f, 0.52f, 0.012f}, dark); mb.addBox({0, 1.52f, 0.170f}, {0.25f, 0.20f, 0.006f}, palette::hex("7FD6E8").withAlpha(0.0f)); mb.addBox({0, 1.78f, 0.03f}, {0.40f, 0.035f, 0.28f}, green.withAlpha(0.0f));
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.255f, 1.05f, 0.06f}, {0.07f, 0.20f, 0.10f}, dark); Vec3 last{e * 0.27f, 0.97f, 0.07f}; for (int i = 1; i <= 8; ++i) { const float t = float(i) / 8.0f; const Vec3 p{e * (0.27f + 0.07f * std::sin(t * kPi)), 0.97f - 0.62f * std::sin(t * kPi), 0.07f + 0.10f * t}; const Vec3 d = p - last; mb.pushMatrix(); mb.translate((p + last) * 0.5f); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(-std::asin(clampf(d.y / std::max(1e-5f, std::sqrt(dot(d, d))), -1.0f, 1.0f)) * kRad2Deg); mb.addBox({}, {0.03f, 0.03f, std::sqrt(dot(d, d)) * 1.1f}, dark); mb.popMatrix(); last = p; } }
    mb.popSurface(); mb.popMatrix();
}

void carPark(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    // In small squares, so that it follows a slope as the cars on it do, and clear of the grass.
    mb.pushMatrix(); mb.translate({0, 0.05f, 0}); struct Back { MeshBuilder& b; ~Back() { b.popMatrix(); } } back{mb};
    mb.pushSurface(surfaces::Asphalt); const int across = std::max(4, int(foot.x * 4.0f)), along = std::max(4, int(foot.z * 4.0f)); const float tx = (foot.x + 0.1f) / float(across), tz = (foot.z + 0.1f) / float(along); for (int i = 0; i < across; ++i) for (int q = 0; q < along; ++q) mb.addFlatQuad({(float(i) + 0.5f - float(across) * 0.5f) * tx, 0.028f, (float(q) + 0.5f - float(along) * 0.5f) * tz}, tx, tz, palette::hex("4A4D51")); mb.popSurface();
    const int bays = std::max(3, int(foot.x / 0.33f));
    const float M = 1.0f / (8.6f * scale::gPlot); const int plugs = std::min(4, bays / 2);      // the bays for electric cars
    for (float row : {-0.36f, 0.0f, 0.36f}) {
        const float z = foot.z * row;
        for (int i = 0; i <= bays; ++i) stripe(mb, {-foot.x * 0.46f + foot.x * 0.92f * float(i) / float(bays), 0.034f, z}, 0.022f, foot.z * 0.2f);
        for (int i = 0; i < bays; ++i)
        {
            const float x = -foot.x * 0.46f + foot.x * 0.92f * (float(i) + 0.5f) / float(bays); const bool plug = row == 0.0f && i < plugs; if (plug) { mb.addFlatQuad({x, 0.0325f, z}, foot.x * 0.92f / float(bays) - 0.03f, foot.z * 0.2f, palette::hex("3E8F63")); if (i % 2 == 0) charger(mb, {x + foot.x * 0.46f / float(bays), 0.03f, z - foot.z * 0.115f}, 0.0f, M); }
            if (!rng.chance(plug ? 0.7f : 0.62f)) continue; const VehicleKind k = someCar(rng); int32_t seed = rng.range(0, 9999); for (int t = 0; plug && t < 16 && !vehiclemesh::electric(k, seed); ++t) seed += 17; parked(mb, k, x, z, rng.chance(0.5f) ? 0.0f : 180.0f, seed);
        }
    }
    for (float x : {-0.3f, 0.3f}) lampPost(mb, {foot.x * x, 0, foot.z * 0.18f}, 1.0f);
    mb.addGroundedBox({foot.x * 0.42f, 0, foot.z * 0.2f}, {0.1f, 0.3f, 0.08f}, palette::hex("2B6CB0"));
}

// --- police and fire ----------------------------------------------------------

void policeStation(MeshBuilder& mb, const Vec3& foot, int defFloors, Rng& rng) {
    const bool big = foot.x > 2.4f;
    const Color wall = palette::jitter(big ? palette::hex("C9BFA8") : palette::hex("9E5240"), rng, 0.03f), blue = palette::hex("1F4E9E");
    const int floors = big ? std::max(2, defFloors) : 2;
    const float h = float(floors) * kStorey, w = foot.x * (big ? 0.94f : 0.62f), d = foot.z * 0.62f, x = big ? 0.0f : -foot.x * 0.18f, z = -foot.z * 0.16f, front = z + d * 0.5f;
    tarmac(mb, {0, 0.028f, foot.z * 0.33f}, foot.x, foot.z * 0.34f);
    if (!big) tarmac(mb, {foot.x * 0.32f, 0.028f, 0}, foot.x * 0.34f, foot.z);
    parts::block(mb, {x, 0, z}, {w, h, d}, floors, wall, 1.5f, true);
    // The entrance: a glazed porch, steps, and the blue lamp.
    const float px = x - (big ? 0.0f : w * 0.12f);
    parts::glassBlock(mb, {px, 0, front + 0.1f}, {0.62f, 0.8f, 0.24f}, palette::GlassDay, blue);
    mb.addGroundedBox({px, 0, front + 0.3f}, {0.8f, 0.05f, 0.2f}, palette::hex("B5AFA2"));
    mb.addBox({x, 1.14f, front + 0.02f}, {w * 0.99f, 0.17f, 0.05f}, blue);
    mb.addBox({x, 1.14f, front + 0.05f}, {std::min(w * 0.7f, 0.98f), 0.25f, 0.05f}, blue);
    letters(mb, {x, 1.14f, front + 0.07f}, 0.16f, "POLICE", lit(kWhite));
    mb.addCylinder({px - 0.44f, 0, front + 0.34f}, 0.02f, 0.016f, 0.66f, 8, palette::hex("23272C"), false);
    mb.addCylinder({px - 0.44f, 0.66f, front + 0.34f}, 0.045f, 0.065f, 0.13f, 8, lit(palette::hex("3A7BFF")), true);
    mb.addCone({px - 0.44f, 0.79f, front + 0.34f}, 0.075f, 0.05f, 8, palette::hex("23272C"));
    if (big) {
        // The helicopter's deck, and the radio mast beside it.
        mb.addCylinder({0, h + 0.08f, 0}, 0.82f, 0.82f, 0.1f, 28, palette::hex("5B6066"), true);
        mb.addCylinder({0, h + 0.175f, 0}, 0.7f, 0.7f, 0.012f, 28, palette::hex("E9E6DA"), true);
        mb.addCylinder({0, h + 0.18f, 0}, 0.62f, 0.62f, 0.012f, 28, palette::hex("5B6066"), true);
        for (float e : {-0.14f, 0.14f}) mb.addFlatQuad({e, h + 0.2f, 0}, 0.06f, 0.44f, kWhite);
        mb.addFlatQuad({0, h + 0.2f, 0}, 0.28f, 0.06f, kWhite);
    }
    const Vec3 mast{x + w * 0.42f, h, z - d * 0.36f};
    for (int i = 0; i < 5; ++i) mb.addBox(mast + Vec3{0, 0.12f + float(i) * 0.22f, 0}, {0.1f - float(i) * 0.014f, 0.02f, 0.1f - float(i) * 0.014f}, palette::hex("7B8288"));
    mb.addCylinder(mast, 0.02f, 0.008f, 1.3f, 6, palette::hex("7B8288"), true);
    flag(mb, {x - w * 0.42f, 0, front + 0.42f}, 1.25f, blue);
    if (big) for (int i = 0; i < 4; ++i) parked(mb, i == 2 ? VehicleKind::Van : VehicleKind::PoliceCar, foot.x * (-0.36f + 0.24f * float(i) + (i > 1 ? 0.05f : -0.02f)), foot.z * (i == 2 ? 0.335f : 0.36f), 180.0f, 40 + i);
    else for (int i = 0; i < 2; ++i) parked(mb, VehicleKind::PoliceCar, foot.x * 0.33f, foot.z * (-0.2f + 0.42f * float(i)), 0.0f, 40 + i);
}

void fireStation(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color brick = palette::jitter(palette::hex("8E3B2E"), rng, 0.03f), stone = palette::hex("DDD4C0"), red = palette::hex("B3261E");
    const int bays = foot.x > 2.4f ? 3 : 1;
    const float h = kStorey * 2.0f, d = foot.z * 0.62f, z = -foot.z * 0.17f, front = z + d * 0.5f;
    const float hall = bays == 3 ? foot.x * 0.74f : foot.x * 0.62f, hx = -foot.x * 0.5f + hall * 0.5f + 0.06f, bay = hall / float(bays);
    tarmac(mb, {0, 0.028f, foot.z * 0.32f}, foot.x, foot.z * 0.36f);
    // Yellow hatching: keep the doors clear.
    for (int i = 0; i < bays * 5; ++i) stripe(mb, {hx - hall * 0.5f + hall * (float(i) + 0.5f) / float(bays * 5), 0.035f, front + 0.17f}, 0.035f, 0.26f, palette::hex("E8BE2E"));
    parts::block(mb, {hx, 0, z}, {hall, h, d}, 0, brick, 1.0f, true);
    for (int i = 0; i < bays; ++i) {
        const float x = hx - hall * 0.5f + bay * (float(i) + 0.5f), w = bay * 0.78f;
        // A stone arch round each bay; the first stands open with its engine out.
        mb.addBox({x, 0.52f, front}, {w + 0.14f, 1.1f, 0.07f}, stone);
        if (i == 0) {
            mb.addBox({x, 0.46f, front + 0.012f}, {w, 0.92f, 0.06f}, palette::hex("17181A"));
            mb.addBox({x, 0.9f, front + 0.045f}, {w, 0.1f, 0.03f}, red);
            parked(mb, VehicleKind::FireEngine, x, front + 0.34f, 0.0f, 5);
        } else {
            shutter(mb, {x, 0.02f, front + 0.04f}, w, 0.9f, red, stone);
            for (int k = 0; k < 3; ++k) mb.addBox({x + (float(k) - 1.0f) * w * 0.28f, 0.56f, front + 0.056f}, {w * 0.2f, 0.1f, 0.012f}, shopLit(palette::hex("2E3C46")));
        }
        glazing(mb, {x, 1.55f, front + 0.01f}, w * 0.86f, 0.5f, 3, 2, palette::GlassDay.withAlpha(0.3f + 0.2f * float(i)), stone);
    }
    mb.addBox({hx, 1.17f, front + 0.02f}, {hall * 0.98f, 0.2f, 0.06f}, stone);
    letters(mb, {hx, 1.17f, front + 0.05f}, 0.14f, bays == 3 ? "FIRE STATION" : "FIRE", red);
    // The drill tower, open at each landing, with a ladder up its side.
    const float tx = foot.x * 0.5f - 0.32f, tz = -foot.z * 0.26f, th = h + 1.5f;
    mb.pushSurface(surfaces::Brick); mb.addGroundedBox({tx, 0, tz}, {0.54f, th, 0.54f}, brick); mb.popSurface();
    for (int i = 0; i < 4; ++i) {
        const float y = 0.55f + float(i) * 0.82f;
        mb.addBox({tx, y, tz + 0.272f}, {0.24f, 0.42f, 0.012f}, palette::hex("1E2226").withAlpha(0.5f));
        mb.addBox({tx, y - 0.25f, tz + 0.29f}, {0.34f, 0.05f, 0.06f}, stone);
    }
    mb.addBox({tx, th + 0.04f, tz}, {0.62f, 0.09f, 0.62f}, stone);
    for (float e : {-0.05f, 0.05f}) mb.addBox({tx + 0.285f, th * 0.5f, tz + e}, {0.012f, th, 0.012f}, palette::hex("9AA0A5"));
    for (float y = 0.15f; y < th; y += 0.13f) mb.addBox({tx + 0.285f, y, tz}, {0.01f, 0.01f, 0.1f}, palette::hex("9AA0A5"));
    // Offices beside the engines.
    if (bays == 3) parts::block(mb, {foot.x * 0.36f, 0, foot.z * 0.06f}, {foot.x * 0.24f, kStorey, foot.z * 0.34f}, 1, stone, 1.4f, true);
    flag(mb, {hx + hall * 0.5f - 0.1f, h + 0.06f, front - 0.12f}, 0.7f, red);
}

// --- industry and trade -------------------------------------------------------

// Who the sheds and works belong to. Nobody real.
const char* tradeName(Rng& rng, bool works) { static const char* sheds[] = {"NORTHWAY", "PARCELJET", "COLDCHAIN", "HARLOW FREIGHT", "BLUE ANCHOR"}; static const char* mills[] = {"HOBB AND SONS", "ALDER WORKS", "CRESCENT MILL", "VICTORY FOUNDRY", "ELM STREET WORKS"}; return works ? mills[rng.range(0, 5)] : sheds[rng.range(0, 5)]; }
// A gutter along an eave that faces +Z or -Z, and the pipes down from it.
void rainwater(MeshBuilder& mb, float w, float y, float z, int pipes, const Color& c) {
    const float e = z > 0 ? 1.0f : -1.0f; mb.addBox({0, y, z + e * 0.02f}, {w, 0.025f, 0.035f}, c);
    for (int i = 0; i < pipes; ++i) { const float x = -w * 0.5f + 0.03f + (w - 0.06f) * float(i) / float(std::max(1, pipes - 1)); mb.addCylinder({x, 0, z + e * 0.022f}, 0.013f, 0.013f, y, 8, c, false); for (float t : {0.3f, 0.7f}) mb.addBox({x, y * t, z + e * 0.014f}, {0.04f, 0.012f, 0.03f}, c); }
}
// A ladder in a cage up a wall that faces +Z.
void ladder(MeshBuilder& mb, const Vec3& at, float h, const Color& c) {
    for (float e : {-1.0f, 1.0f}) mb.addGroundedBox(at + Vec3{e * 0.028f, 0, 0}, {0.006f, h, 0.006f}, c); for (float y = 0.03f; y < h; y += 0.035f) mb.addBox(at + Vec3{0, y, 0}, {0.056f, 0.005f, 0.005f}, c);
    for (float y = 0.32f; y < h; y += 0.12f) { Vec3 last{-0.040f, y, 0}; for (int k = 1; k <= 6; ++k) { const float a = kPi - kPi * float(k) / 6.0f; const Vec3 p{std::cos(a) * 0.040f, y, std::sin(a) * 0.075f}; const Vec3 m = (last + p) * 0.5f, d = p - last; mb.pushMatrix(); mb.translate(at + m); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.addBox({}, {0.004f, 0.008f, std::sqrt(dot(d, d)) * 1.05f}, c); mb.popMatrix(); last = p; } }
}

void warehouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color clads[] = {palette::hex("8FA3B0"), palette::hex("A8B0A2"), palette::hex("C3BFB2"), palette::hex("6F8494"), palette::hex("9A5B4A")};
    const Color clad = palette::jitter(clads[rng.range(0, 5)], rng, 0.03f), band = palette::jitter(palette::hex(rng.chance(0.5f) ? "2F5F8F" : "B9472F"), rng, 0.05f), roof = palette::shade(clad, 0.1f);
    const float w = foot.x * 0.96f, d = foot.z * 0.66f, h = rng.range(1.35f, 1.6f), z = -foot.z * 0.15f, front = z + d * 0.5f;
    tarmac(mb, {0, 0.028f, foot.z * 0.33f}, foot.x, foot.z * 0.34f);
    mb.addGroundedBox({0, 0, z}, {w + 0.04f, 0.24f, d + 0.04f}, palette::hex("8C8A82"));
    ribbedShed(mb, {0, 0.24f, z}, {w, h - 0.24f, d}, clad);
    mb.addBox({0, h - 0.09f, z}, {w + 0.03f, 0.18f, d + 0.03f}, band);
    mb.pushSurface(surfaces::Metal);
    mb.addGableRoof({0, h, z}, {w, 0, d}, 0.3f, roof, false, 0.05f, clad, surfaces::Metal);
    mb.popSurface();
    // Rooflights in rows, and turning vents along the ridge.
    for (int i = 0; i < 4; ++i)
        for (float e : {-1.0f, 1.0f}) {
            mb.pushMatrix(); mb.translate({-w * 0.36f + w * 0.24f * float(i), h + 0.165f, z + e * d * 0.26f}); mb.rotateX(e * std::atan2(0.3f, d * 0.5f) * kRad2Deg);
            mb.addBox(Vec3{}, {0.24f, 0.02f, d * 0.3f}, palette::hex("DCE8EA").withAlpha(0.7f)); mb.popMatrix();
        }
    for (int i = 0; i < 3; ++i) { const Vec3 v{-w * 0.3f + w * 0.3f * float(i), h + 0.3f, z}; mb.addCylinder(v, 0.05f, 0.05f, 0.07f, 8, palette::hex("8B9298"), false); mb.addFacetedSphere(v + Vec3{0, 0.1f, 0}, {0.075f, 0.055f, 0.075f}, 4, 10, palette::hex("B4BABF")); }
    // Loading docks with buffers, some with a trailer backed on.
    const float office = w * 0.24f, run = w - office;
    const int docks = std::max(1, int(run / 0.78f));
    for (int i = 0; i < docks; ++i) {
        const float x = -w * 0.5f + run * (float(i) + 0.5f) / float(docks);
        shutter(mb, {x, 0.24f, front + 0.02f}, 0.5f, 0.6f, palette::hex("D9DCDD"), palette::hex("23272B"));
        for (float e : {-0.2f, 0.2f}) mb.addBox({x + e, 0.18f, front + 0.05f}, {0.07f, 0.1f, 0.05f}, palette::hex("1C1D1F"));
        for (float e : {-0.39f, 0.39f}) stripe(mb, {x + e, 0.035f, foot.z * 0.33f}, 0.025f, foot.z * 0.26f, palette::hex("E3B52C"));
        if (rng.chance(0.6f)) parked(mb, rng.chance(0.5f) ? VehicleKind::BoxTruck : VehicleKind::Van, x, front + 0.5f, 0.0f, rng.range(0, 9999));
    }
    // Numbers over the doors, the name on the wall, and the water off the roof.
    for (int i = 0; i < docks; ++i) { const std::string n = std::to_string(i + 1); letters(mb, {-w * 0.5f + run * (float(i) + 0.5f) / float(docks), 1.00f, front + 0.022f}, 0.075f, n.c_str(), palette::hex("23272B")); }
    const char* name = tradeName(rng, false); const float nameH = std::min(0.17f, run * 0.5f / float(std::strlen(name)) * 1.2f); mb.addBox({-w * 0.5f + run * 0.5f, h - 0.09f, front + 0.022f}, {nameH * float(std::strlen(name)) * 0.92f, 0.22f, 0.02f}, band); letters(mb, {-w * 0.5f + run * 0.5f, h - 0.09f, front + 0.036f}, std::min(nameH, 0.15f), name, kWhite);
    for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({0, 0, z}); rainwater(mb, w + 0.06f, h - 0.005f, e * (d * 0.5f + 0.015f), 5, palette::hex("70767B")); mb.popMatrix(); }
    mb.pushMatrix(); mb.translate({w * 0.5f, 0, z}); mb.rotateY(90.0f); ladder(mb, {-d * 0.28f, 0.24f, 0.03f}, h - 0.1f, palette::hex("D8A92E")); mb.addBox({d * 0.12f, 0.47f, 0.012f}, {0.13f, 0.25f, 0.02f}, palette::hex("3F6B52")); mb.addBox({d * 0.12f, 0.63f, 0.03f}, {0.05f, 0.03f, 0.03f}, lit(palette::hex("FFF1D0"))); for (int k = 0; k < 3; ++k) mb.addGroundedBox({d * 0.12f, 0, 0.05f + 0.035f * float(k)}, {0.17f, 0.24f - 0.08f * float(k), 0.05f}, palette::hex("9A978F")); mb.popMatrix();
    // The office on the corner: dark cladding, two long windows and a glass way in under a canopy.
    { const float ox = w * 0.5f - office * 0.5f, oz = front + 0.10f, od = 0.28f, oh = std::min(h - 0.22f, 1.02f), of = oz + od * 0.5f; const Color deep = palette::hex("3C444B");
      mb.pushSurface(surfaces::Metal); mb.addGroundedBox({ox, 0, oz}, {office, oh, od}, deep); mb.addGroundedBox({ox, oh, oz}, {office + 0.04f, 0.035f, od + 0.04f}, palette::hex("B8BEC2")); mb.addBox({ox, 0.52f, of + 0.006f}, {office + 0.01f, 0.05f, 0.02f}, band); mb.popSurface();
      glazing(mb, {ox, 0.76f, of + 0.004f}, office * 0.86f, 0.30f, std::max(3, int(office / 0.16f)), 1, shopLit(palette::GlassDay), kWhite); glazing(mb, {ox + office * 0.20f, 0.29f, of + 0.004f}, office * 0.44f, 0.28f, 3, 1, shopLit(palette::GlassDay), kWhite); glazing(mb, {ox - office * 0.27f, 0.25f, of + 0.004f}, 0.24f, 0.44f, 2, 1, shopLit(palette::GlassDay), palette::hex("DADDDF")); mb.addBox({ox - office * 0.27f, 0.50f, of + 0.09f}, {0.36f, 0.025f, 0.18f}, kWhite); for (float e : {-0.15f, 0.15f}) mb.addCylinder({ox - office * 0.27f + e, 0, of + 0.16f}, 0.008f, 0.008f, 0.49f, 8, kWhite, false); }
    // Pallets and drums that never got put away.
    for (int i = 0; i < 4; ++i) mb.addGroundedBox({w * 0.5f - 0.12f - float(i % 2) * 0.16f, 0.03f, foot.z * 0.4f - float(i / 2) * 0.17f}, {0.13f, 0.06f + 0.05f * float(rng.range(1, 4)), 0.13f}, palette::jitter(palette::hex("9A7244"), rng, 0.08f));
}

void factory(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const bool big = foot.x > 2.4f;
    const Color wall = palette::jitter(rng.chance(0.6f) ? palette::hex("8C4636") : palette::hex("A08D72"), rng, 0.04f), trim = palette::hex("D3C8B2"), slate = palette::hex("565C64");
    const float h = 1.15f, d = foot.z * 0.7f, w = foot.x * 0.94f, z = -foot.z * 0.11f, front = z + d * 0.5f;
    tarmac(mb, {0, 0.028f, foot.z * 0.36f}, foot.x, foot.z * 0.28f);
    mb.pushSurface(surfaces::Brick); mb.addGroundedBox({0, 0, z}, {w, h, d}, wall); mb.popSurface();
    mb.addBox({0, h - 0.03f, z}, {w + 0.05f, 0.08f, d + 0.05f}, trim);
    mb.addGroundedBox({0, 0, z}, {w + 0.04f, 0.14f, d + 0.04f}, palette::hex("7C766B"));
    // North lights: each tooth is glass on its steep side.
    const int teeth = std::max(2, int(w / 0.85f)); const float tw = w / float(teeth), rise = 0.42f;
    for (int i = 0; i < teeth; ++i) {
        const float x0 = -w * 0.5f + tw * float(i), x1 = x0 + tw, zb = z - d * 0.5f, zf = z + d * 0.5f;
        const Vec3 lb{x0, h, zb}, lf{x0, h, zf}, tb{x0 + 0.05f, h + rise, zb}, tf{x0 + 0.05f, h + rise, zf}, rb{x1, h, zb}, rf{x1, h, zf};
        mb.pushSurface(surfaces::Tile); mb.addQuad(tf, rf, rb, tb, slate); mb.popSurface();
        mb.pushSurface(surfaces::Glass); mb.addQuad(lf, tf, tb, lb, shopLit(palette::hex("8FB4C4"))); mb.popSurface();
        for (int k = 0; k <= 6; ++k) mb.addBox({x0 + 0.02f, h + rise * 0.5f, lerpf(zb, zf, float(k) / 6.0f)}, {0.02f, rise * 0.92f, 0.018f}, trim);
        mb.pushSurface(surfaces::Metal); mb.addBox({x0 + 0.055f, h + rise + 0.002f, z}, {0.05f, 0.018f, d + 0.03f}, palette::hex("8C9399")); mb.addBox({x0 + 0.005f, h + 0.012f, z}, {0.07f, 0.02f, d + 0.02f}, palette::hex("7B8288")); for (int k = 0; k < 2; ++k) { const Vec3 c{x0 + tw * 0.45f, h + rise * 0.56f, lerpf(zb, zf, 0.3f + 0.4f * float(k))}; mb.addCylinder(c, 0.028f, 0.028f, 0.09f, 12, palette::hex("AEB5BA"), false); mb.addCone(c + Vec3{0, 0.10f, 0}, 0.045f, 0.03f, 12, palette::hex("AEB5BA")); } mb.popSurface();
        mb.pushSurface(surfaces::Brick); mb.addTriangle(lf, rf, tf, wall); mb.addTriangle(rb, lb, tb, wall); mb.popSurface();
    }
    // Tall arched-look windows between brick piers, and the works door.
    const int n = std::max(3, int(w / 0.5f));
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < n; ++i) {
            const float x = -w * 0.5f + w * (float(i) + 0.5f) / float(n), fz = side ? z - d * 0.5f : front;
            if (!side && std::fabs(x - w * 0.22f) < 0.36f) continue;
            mb.pushMatrix(); mb.translate({x, 0.6f, fz}); if (side) mb.rotateY(180.0f);
            // A segmental arch of brick on edge over each, a stone sill, and a pier to either side.
            const Color soldier = palette::shade(wall, 0.18f); mb.pushSurface(surfaces::Brick); for (int k = 0; k < 7; ++k) { const float u = (float(k) - 3.0f) / 3.0f; mb.pushMatrix(); mb.translate({u * 0.145f, 0.352f - u * u * 0.022f, 0.012f}); mb.rotateZ(-u * 14.0f); mb.addBox({}, {0.044f, 0.075f, 0.030f}, k % 2 ? soldier : wall); mb.popMatrix(); } mb.popSurface(); mb.addBox({0, -0.335f, 0.022f}, {0.33f, 0.035f, 0.05f}, trim);
            mb.pushSurface(surfaces::Brick); for (float e : {-0.5f, 0.5f}) mb.addGroundedBox({e * w / float(n), -0.6f, 0.012f}, {0.075f, h - 0.06f, 0.035f}, wall); mb.popSurface();
            glazing(mb, {0, 0, 0.004f}, 0.27f, 0.62f, 2, 3, palette::GlassDay.withAlpha(0.2f + 0.7f * rng.range(0.0f, 1.0f)), palette::hex("3B4046"));
            mb.popMatrix();
        }
    shutter(mb, {w * 0.22f, 0.03f, front + 0.02f}, 0.58f, 0.74f, palette::hex("3F6B52"), trim);
    // The name over the door, painted on the brick, a lamp each side, and pipes down the back.
    { const char* name = tradeName(rng, true); const float s = std::min(0.085f, w * 0.52f / float(std::strlen(name)) * 1.1f), x = w * 0.14f; mb.addBox({x, h - 0.125f, front + 0.036f}, {s * float(std::strlen(name)) * 0.94f, s + 0.035f, 0.012f}, palette::hex("2B3A35")); letters(mb, {x, h - 0.125f, front + 0.046f}, s, name, trim); for (float e : {-0.42f, 0.42f}) { mb.addBox({w * 0.22f + e, 0.86f, front + 0.05f}, {0.012f, 0.012f, 0.09f}, palette::hex("2B2E31")); mb.addCone({w * 0.22f + e, 0.83f, front + 0.09f}, 0.035f, 0.035f, 10, palette::hex("2B2E31")); } }
    mb.pushMatrix(); mb.translate({0, 0, z}); rainwater(mb, w + 0.04f, h - 0.07f, -d * 0.5f - 0.03f, 4, palette::hex("4A4F54")); mb.popMatrix();
    // Chimneys: the visual tell for smoke.
    const int stacks = big ? 2 : 1;
    for (int i = 0; i < stacks; ++i) { mb.pushSurface(surfaces::Brick); stack(mb, {w * (0.4f - 0.18f * float(i)), h, z - d * 0.3f}, 0.15f, rng.range(1.8f, 2.4f), palette::hex("8E4A38"), trim, 2); mb.popSurface(); }
    if (big) {
        // Hoppers on legs and the pipe bridge between them.
        mb.pushSurface(surfaces::Metal);
        for (int i = 0; i < 2; ++i) {
            const Vec3 t{-w * 0.36f + 0.62f * float(i), 0, front + 0.36f};
            for (int k = 0; k < 4; ++k) mb.addCylinder(t + Vec3{(k & 1) ? 0.15f : -0.15f, 0, (k & 2) ? 0.15f : -0.15f}, 0.015f, 0.015f, 0.4f, 6, palette::hex("6E757B"), false);
            for (int k = 0; k < 5; ++k) mb.addCylinder(t + Vec3{0, 0.45f + 0.165f * float(k), 0}, 0.226f, 0.226f, 0.014f, 32, palette::hex("A9B0B5"), true); ladder(mb, t + Vec3{0, 0.02f, 0.235f}, 1.18f, palette::hex("D8A92E")); mb.addCylinder(t + Vec3{0, 0.24f, 0}, 0.05f, 0.22f, 0.2f, 32, palette::hex("C5CBCF"), false);
            mb.addCylinder(t + Vec3{0, 0.44f, 0}, 0.22f, 0.22f, 0.7f, 32, palette::hex("C5CBCF"), false);
            mb.addCone(t + Vec3{0, 1.14f, 0}, 0.23f, 0.13f, 32, palette::hex("AEB5BA"));
        }
        mb.addBox({-w * 0.36f + 0.31f, 1.0f, front + 0.36f}, {0.62f, 0.06f, 0.06f}, palette::hex("D8A92E"));
        mb.addBox({-w * 0.36f, 1.0f, front + 0.1f}, {0.06f, 0.06f, 0.5f}, palette::hex("D8A92E"));
        mb.popSurface();
        parked(mb, VehicleKind::Tipper, w * 0.3f, foot.z * 0.36f, 90.0f, rng.range(0, 9999));
    }
}

void bigBox(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color brands[] = {palette::hex("1F5FA8"), palette::hex("C0392B"), palette::hex("2E7D4F"), palette::hex("D4742A"), palette::hex("6B3F8C")};
    const Color brand = brands[rng.range(0, 5)], wall = palette::jitter(palette::hex("D6D0C3"), rng, 0.03f);
    const float w = foot.x * 0.95f, d = foot.z * 0.64f, h = 1.4f, z = -foot.z * 0.16f, front = z + d * 0.5f;
    tarmac(mb, {0, 0.028f, foot.z * 0.33f}, foot.x, foot.z * 0.36f);
    mb.pushSurface(surfaces::Plaster); mb.addGroundedBox({0, 0, z}, {w, h, d}, wall); mb.popSurface();
    mb.addGroundedBox({0, 0, z}, {w + 0.03f, 0.2f, d + 0.03f}, palette::hex("8A7F70"));
    mb.addBox({0, h - 0.13f, z}, {w + 0.04f, 0.26f, d + 0.04f}, brand);
    mb.pushSurface(surfaces::Felt); mb.addBox({0, h + 0.01f, z}, {w - 0.08f, 0.03f, d - 0.08f}, palette::hex("77756F")); mb.popSurface();
    parts::clutter(mb, {w * 0.8f, 0, d * 0.7f}, h + 0.02f, rng);
    // Shop windows along the front, and a tall entrance breaking the roofline.
    for (float x : {-0.34f, 0.34f}) glazing(mb, {w * x, 0.52f, front}, w * 0.24f, 0.6f, 4, 1, shopLit(palette::GlassDay), palette::hex("3C4248"));
    mb.addGroundedBox({0, 0, front + 0.04f}, {w * 0.36f, h + 0.42f, 0.3f}, brand);
    glazing(mb, {0, 0.48f, front + 0.195f}, w * 0.29f, 0.86f, 4, 2, shopLit(palette::GlassDay), kWhite);
    static const char* names[] = {"MART", "HOME", "FOOD", "SPORT", "PLUS"};
    const char* name = names[rng.range(0, 5)];
    letters(mb, {0, h + 0.12f, front + 0.19f}, std::min(0.3f, w * 0.3f / float(std::strlen(name)) * 1.1f), name, lit(kWhite));
    mb.addBox({0, 0.98f, front + 0.36f}, {w * 0.4f, 0.05f, 0.36f}, kWhite);
    // Customers' cars, and the trolleys.
    const int bays = std::max(3, int(foot.x / 0.34f));
    for (int i = 0; i <= bays; ++i) stripe(mb, {-foot.x * 0.46f + foot.x * 0.92f * float(i) / float(bays), 0.034f, foot.z * 0.41f}, 0.02f, foot.z * 0.15f);
    for (int i = 0; i < bays; ++i) if (rng.chance(0.55f)) parked(mb, someCar(rng), -foot.x * 0.46f + foot.x * 0.92f * (float(i) + 0.5f) / float(bays), foot.z * 0.41f, rng.chance(0.5f) ? 0.0f : 180.0f, rng.range(0, 9999));
    for (int i = 0; i < 2; ++i) charger(mb, {-foot.x * 0.46f + foot.x * 0.92f * float(1 + 2 * i) / float(bays), 0.03f, foot.z * 0.325f}, 0.0f, 1.0f / (8.6f * scale::gPlot));
    for (int i = 0; i < 6; ++i) mb.addBox({w * 0.24f + float(i) * 0.03f, 0.09f, front + 0.13f}, {0.018f, 0.1f, 0.09f}, palette::hex("AEB5BA"));
}

void coalPlant(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color brick = palette::jitter(palette::hex("9B6B52"), rng, 0.03f), clad = palette::hex("9FAAB0"), coal = palette::hex("201E1D"), steel = palette::hex("6E757B");
    tarmac(mb, {0, 0.026f, 0}, foot.x, foot.z, palette::hex("5B5751"));
    // The boiler house, tall and blank, and the turbine hall along its side.
    const float bz = -foot.z * 0.1f;
    ribbedShed(mb, {0.0f, 0, bz}, {foot.x * 0.5f, 2.5f, foot.z * 0.34f}, clad);
    mb.addBox({0, 2.54f, bz}, {foot.x * 0.52f, 0.1f, foot.z * 0.36f}, palette::hex("5C666D"));
    for (int i = 0; i < 3; ++i) mb.addGroundedBox({foot.x * (-0.15f + 0.15f * float(i)), 2.58f, bz}, {0.3f, 0.2f, 0.5f}, steel);
    mb.addBox({0, 1.7f, bz + foot.z * 0.17f + 0.012f}, {foot.x * 0.42f, 0.24f, 0.02f}, palette::hex("4F6B80").withAlpha(0.4f));
    const float tz = foot.z * 0.2f;
    mb.pushSurface(surfaces::Brick); mb.addGroundedBox({foot.x * 0.06f, 0, tz}, {foot.x * 0.84f, 1.25f, foot.z * 0.26f}, brick); mb.popSurface();
    vault(mb, {foot.x * 0.06f - foot.x * 0.21f, 1.25f, tz}, foot.x * 0.42f, foot.z * 0.27f, 0.3f, palette::hex("7E8890"), &brick);
    vault(mb, {foot.x * 0.06f + foot.x * 0.21f, 1.25f, tz}, foot.x * 0.42f, foot.z * 0.27f, 0.3f, palette::hex("7E8890"), &brick);
    for (int i = 0; i < 7; ++i) glazing(mb, {foot.x * (0.06f - 0.36f + 0.12f * float(i)), 0.68f, tz + foot.z * 0.13f}, 0.26f, 0.84f, 2, 4, shopLit(palette::GlassDay), palette::hex("D3C8B2"));
    // Two stacks; the smoke is drawn from their tops, 4.2 up.
    for (float e : {-1.0f, 1.0f}) {
        const Vec3 at{e * foot.x * 0.3f, 0, -foot.z * 0.34f};
        mb.pushSurface(surfaces::Stone); stack(mb, at, 0.3f, 4.2f, palette::hex("C9C5BA"), palette::hex("B5352F"), 3); mb.popSurface();
        mb.addBox({e * foot.x * 0.22f, 1.0f, -foot.z * 0.3f}, {foot.x * 0.12f, 0.3f, 0.3f}, steel);
    }
    // The coal: a heap in the yard and the belt that lifts it to the bunkers.
    const Vec3 heap{-foot.x * 0.36f, 0, foot.z * 0.06f};
    for (int i = 0; i < 3; ++i) mb.addCone(heap + Vec3{0.08f * float(i), 0, -0.34f + 0.34f * float(i)}, 0.4f - 0.05f * float(i % 2), 0.36f, 12, palette::shade(coal, 0.05f * float(i)));
    mb.pushMatrix(); mb.translate({-foot.x * 0.3f, 1.25f, bz + 0.1f}); mb.rotateZ(58.0f); mb.addBox(Vec3{}, {2.3f, 0.16f, 0.2f}, palette::hex("B98A3A")); mb.popMatrix();
    for (float y : {0.5f, 1.2f}) mb.addBox({-foot.x * 0.36f + y * 0.24f, y * 0.5f, bz + 0.1f}, {0.05f, y, 0.05f}, steel);
    // Transformers behind their fence.
    for (int i = 0; i < 3; ++i) {
        const Vec3 p{foot.x * (0.12f + 0.13f * float(i)), 0, foot.z * 0.41f};
        mb.addGroundedBox(p, {0.34f, 0.3f, 0.22f}, palette::hex("7C8A86"));
        for (float e : {-0.1f, 0.0f, 0.1f}) mb.addCylinder(p + Vec3{e, 0.3f, 0}, 0.022f, 0.016f, 0.2f, 6, palette::hex("6B4436"), true);
    }
    fence(mb, {foot.x * 0.02f, 0, foot.z * 0.485f}, {foot.x * 0.49f, 0, foot.z * 0.485f});
}

void busDepot(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color frame = palette::hex("E6E9EA"), red = palette::hex("B5282A");
    tarmac(mb, {0, 0.028f, 0}, foot.x + 0.08f, foot.z + 0.08f);
    const float bz = -foot.z * 0.36f;
    parts::block(mb, {0, 0, bz}, {foot.x * 0.94f, kStorey, foot.z * 0.24f}, 1, palette::hex("C9BFA8"), 1.7f, true);
    mb.addBox({0, 0.98f, bz + foot.z * 0.12f + 0.03f}, {foot.x * 0.6f, 0.22f, 0.05f}, red);
    letters(mb, {0, 0.98f, bz + foot.z * 0.12f + 0.055f}, 0.14f, "BUS STATION", lit(kWhite));
    // Buses nose-in under a run of small vaults.
    const int bays = std::max(3, int(foot.x / 0.7f)); const float bay = foot.x * 0.94f / float(bays);
    for (int i = 0; i < bays; ++i) {
        const float x = -foot.x * 0.47f + bay * (float(i) + 0.5f);
        vault(mb, {x, 0.92f, -foot.z * 0.06f}, bay * 0.98f, foot.z * 0.3f, 0.16f, frame, nullptr);
        mb.addGroundedBox({x - bay * 0.5f, 0, -foot.z * 0.02f}, {0.1f, 0.06f, foot.z * 0.36f}, palette::hex("B5AFA2"));
        mb.addCylinder({x - bay * 0.5f, 0, -foot.z * 0.06f}, 0.022f, 0.022f, 0.92f, 8, frame, false);
        if (rng.chance(0.75f)) parked(mb, i % 3 == 2 ? VehicleKind::SchoolBus : VehicleKind::Bus, x + 0.03f, foot.z * 0.06f, 180.0f, rng.range(0, 9999));
    }
    stripe(mb, {0, 0.035f, foot.z * 0.4f}, foot.x * 0.9f, 0.03f);
}

// --- music --------------------------------------------------------------------

StageFloor stageFloor(bool arena, const Vec3& f) {
    if (!arena) return {f.x * 0.8f, f.z * 0.42f, 0.12f * f.z, 0.03f, -f.z * 0.18f, 0.3f, 1.1f};
    return {f.x * 0.56f, f.z * 0.44f, -f.z * 0.17f, 0.035f, -f.z * 0.31f, 0.42f, 2.05f};
}

void concertArena(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color concrete = palette::hex("A9A69D"), black = palette::hex("1F2125"), steel = palette::hex("8B9298"), brand = palette::hex("6A2C91"), seat = palette::hex("5B2C83");
    const StageFloor floor = stageFloor(true, foot);
    tarmac(mb, {0, 0.026f, 0}, foot.x + 0.1f, foot.z + 0.1f, palette::hex("55565A"));
    // The stage: a deck, wings, a curved roof on trusses, and three big screens.
    const float sw = foot.x * 0.62f, sd = foot.z * 0.24f, sz = -foot.z * 0.5f + sd * 0.5f + 0.08f, h = 2.15f;
    mb.addGroundedBox({0, 0, sz}, {sw, floor.stageY, sd}, black);
    mb.addBox({0, floor.stageY + 0.005f, sz}, {sw, 0.012f, sd}, palette::hex("4A3B30"));
    mb.addGroundedBox({0, floor.stageY, sz - 0.14f}, {0.7f, 0.08f, 0.62f}, black);                       // the drum riser
    mb.addGroundedBox({0, 0, sz - sd * 0.5f + 0.04f}, {sw, h, 0.08f}, palette::hex("2A2C31"));
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) {
        const Vec3 leg{x * (sw * 0.5f + 0.06f), 0, sz + z * (sd * 0.5f - 0.05f)};
        for (float ex : {-0.05f, 0.05f}) for (float ez : {-0.05f, 0.05f}) mb.addCylinder(leg + Vec3{ex, 0, ez}, 0.011f, 0.011f, h, 6, steel, false);
        for (float y = 0.1f; y < h; y += 0.2f) mb.addBox(leg + Vec3{0, y, 0}, {0.11f, 0.012f, 0.11f}, steel);
    }
    vault(mb, {0, h, sz + 0.06f}, sw + 0.34f, sd + 0.34f, 0.62f, brand, &black);
    for (float z : {0.0f, sd * 0.42f}) { mb.addBox({0, h - 0.06f, sz + z}, {sw, 0.02f, 0.02f}, steel); mb.addBox({0, h - 0.17f, sz + z}, {sw, 0.02f, 0.02f}, steel); for (float x = -sw * 0.48f; x < sw * 0.48f; x += 0.2f) mb.addBox({x, h - 0.115f, sz + z}, {0.014f, 0.11f, 0.014f}, steel); }
    // Lamps on the front truss.
    mb.pushSurface(surfaces::Lamp); for (int i = 0; i < 11; ++i) mb.addBox({sw * (float(i) / 10.0f - 0.5f) * 0.92f, h - 0.22f, sz + sd * 0.42f}, {0.07f, 0.07f, 0.07f}, palette::hex("F6E9FF")); mb.popSurface();
    const auto screen = [&](const Vec3& at, float w, float hh, int kind) {
        mb.addBox(at, {w + 0.06f, hh + 0.06f, 0.06f}, black);
        const Color glow[] = {palette::hex("8A3FD1"), palette::hex("2F7BE0"), palette::hex("E0457F"), palette::hex("F0A93A")};
        for (int i = 0; i < 12; ++i) mb.addBox(at + Vec3{-w * 0.5f + w * (float(i) + 0.5f) / 12.0f, 0, 0.034f}, {w / 12.0f, hh * (0.35f + 0.6f * std::fabs(std::sin(float(i * 3 + kind)))), 0.006f}, lit(glow[(i + kind) % 4]));
    };
    screen({0, 1.32f, sz - sd * 0.5f + 0.12f}, sw * 0.6f, 0.72f, 0);
    for (float e : {-1.0f, 1.0f}) {
        screen({e * (sw * 0.5f + 0.52f), 1.35f, sz + sd * 0.3f}, 0.74f, 0.98f, e > 0 ? 1 : 2);
        mb.addGroundedBox({e * (sw * 0.5f + 0.52f), 0, sz + sd * 0.2f}, {0.1f, 0.85f, 0.1f}, steel);
        // Speakers: a curved hang each side and subs along the ground.
        for (int i = 0; i < 6; ++i) { mb.pushMatrix(); mb.translate({e * (sw * 0.5f - 0.1f), h - 0.34f - 0.13f * float(i), sz + sd * 0.5f + 0.1f - 0.012f * float(i * i)}); mb.rotateX(float(i) * 6.0f); mb.addBox(Vec3{}, {0.24f, 0.115f, 0.16f}, black); mb.addBox({0, 0, 0.082f}, {0.2f, 0.075f, 0.004f}, palette::hex("3A3D42")); mb.popMatrix(); }
        for (int i = 0; i < 3; ++i) mb.addGroundedBox({e * (0.42f + 0.34f * float(i)), 0, sz + sd * 0.5f + 0.09f}, {0.28f, 0.24f, 0.15f}, black);
    }
    for (int i = 0; i < 4; ++i) mb.addGroundedBox({(float(i) - 1.5f) * 0.42f, floor.stageY, sz + sd * 0.5f - 0.06f}, {0.13f, 0.05f, 0.07f}, black);   // monitors
    // The barrier, the floor and the sound desk.
    mb.addFlatQuad({0, 0.032f, floor.front + floor.depth * 0.5f}, floor.width + 0.2f, floor.depth + 0.1f, palette::hex("6E7468"));
    for (float x = -floor.width * 0.5f; x <= floor.width * 0.5f; x += 0.16f) mb.addBox({x, 0.09f, floor.front - 0.08f}, {0.01f, 0.18f, 0.01f}, steel);
    mb.addBox({0, 0.18f, floor.front - 0.08f}, {floor.width, 0.014f, 0.014f}, steel);
    mb.addGroundedBox({0, 0, floor.front + floor.depth + 0.2f}, {0.56f, 0.24f, 0.24f}, black);
    mb.addBox({0, 0.62f, floor.front + floor.depth + 0.2f}, {0.72f, 0.03f, 0.4f}, brand);
    for (float x : {-0.33f, 0.33f}) for (float z : {-0.17f, 0.17f}) mb.addCylinder({x, 0, floor.front + floor.depth + 0.2f + z}, 0.012f, 0.012f, 0.62f, 6, steel, false);
    // Seats raked up on both sides, turned a little towards the stage.
    for (float e : {-1.0f, 1.0f}) {
        mb.pushMatrix(); mb.translate({e * (floor.width * 0.5f + 0.26f), 0, foot.z * 0.08f}); mb.rotateY(-e * 90.0f);
        const float len = foot.z * 0.56f; constexpr int rows = 7; constexpr float deep = 0.17f, tall = 0.13f;
        for (int r = 0; r < rows; ++r) {
            const float z = -deep * (float(r) + 0.5f), top = 0.2f + tall * float(r);
            mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, z}, {len, top, deep}, concrete); mb.popSurface();
            for (float x = -len * 0.48f; x < len * 0.48f; x += 0.12f) { if (std::fabs(std::fmod(std::fabs(x), 1.3f) - 0.65f) < 0.08f) continue; mb.addBox({x, top + 0.02f, z - 0.02f}, {0.085f, 0.03f, 0.07f}, seat); mb.addBox({x, top + 0.06f, z - 0.055f}, {0.085f, 0.07f, 0.014f}, seat); }
        }
        mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, -deep * float(rows) - 0.05f}, {len, 0.2f + tall * float(rows) + 0.22f, 0.1f}, palette::hex("B8B4AA")); mb.popSurface();
        mb.popMatrix();
    }
    // The gatehouse: ticket windows, turnstiles and the name in lights.
    const float gz = foot.z * 0.5f - 0.62f;
    for (float e : {-1.0f, 1.0f}) {
        parts::block(mb, {e * foot.x * 0.33f, 0, gz}, {foot.x * 0.26f, 0.8f, 0.5f}, 0, palette::hex("3A3D45"), 1.0f, true);
        for (int i = 0; i < 3; ++i) { const Vec3 w{e * foot.x * 0.33f + (float(i) - 1.0f) * 0.42f, 0.4f, gz + 0.252f}; glazing(mb, w, 0.26f, 0.26f, 1, 1, shopLit(palette::hex("F3D58A")), brand); mb.addBox(w + Vec3{0, -0.16f, 0.05f}, {0.3f, 0.02f, 0.1f}, steel); }
        letters(mb, {e * foot.x * 0.33f, 0.66f, gz + 0.255f}, 0.1f, "TICKETS", lit(palette::hex("FFE08A")));
        mb.addGroundedBox({e * foot.x * 0.185f, 0, gz}, {0.12f, 1.35f, 0.12f}, steel);
    }
    mb.addBox({0, 1.3f, gz}, {foot.x * 0.4f, 0.5f, 0.1f}, brand);
    letters(mb, {0, 1.3f, gz + 0.055f}, 0.3f, "ARENA", lit(kWhite));
    for (int i = -4; i <= 4; ++i) if (i % 2) mb.addBox({float(i) * 0.12f, 0.13f, gz}, {0.05f, 0.26f, 0.22f}, steel);
    for (float x : {-0.47f, 0.47f}) flag(mb, {foot.x * x, 0, foot.z * 0.46f}, 1.7f, x < 0 ? brand : palette::hex("E0457F"));
    parked(mb, VehicleKind::BoxTruck, -foot.x * 0.42f, sz, 0.0f, rng.range(0, 999)); parked(mb, VehicleKind::BoxTruck, foot.x * 0.42f, sz, 0.0f, rng.range(0, 999));
}

void bandstand(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const StageFloor floor = stageFloor(false, foot);
    const Color green = palette::hex("2E5B45"), cream = palette::hex("EDE6D2");
    mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.022f, 0}, foot.x, foot.z, palette::hex("5F8A42")); mb.popSurface();
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.028f, floor.front + floor.depth * 0.4f}, foot.x * 0.86f, floor.depth * 1.05f, palette::hex("B9B3A4")); mb.popSurface();
    const Vec3 c{0, 0, floor.stage}; const float r = foot.x * 0.24f;
    mb.pushSurface(surfaces::Stone); mb.addCylinder(c, r * 1.12f, r * 1.12f, 0.29f, 8, palette::hex("A9A498"), true); mb.popSurface();
    for (int i = 0; i < 3; ++i) mb.addGroundedBox(c + Vec3{0, 0, r * 1.1f + 0.05f + 0.08f * float(i)}, {0.44f, 0.22f - 0.075f * float(i), 0.09f}, palette::hex("A9A498"));
    for (int i = 0; i < 8; ++i) {
        const float a = (float(i) + 0.5f) / 8.0f * kTwoPi; const Vec3 p = c + Vec3{std::sin(a) * r, 0.29f, std::cos(a) * r};
        mb.addCylinder(p, 0.017f, 0.014f, 0.86f, 8, green, false);
        if (i != 0 && i != 7) { const float b = (float(i) + 1.0f) / 8.0f * kTwoPi; mb.pushMatrix(); mb.translate(c + Vec3{std::sin(b) * r * 0.92f, 0.44f, std::cos(b) * r * 0.92f}); mb.rotateY(b * kRad2Deg); mb.addBox({0, 0.03f, 0}, {r * 0.74f, 0.014f, 0.014f}, green); mb.addBox({0, -0.08f, 0}, {r * 0.74f, 0.012f, 0.012f}, green); mb.popMatrix(); }
    }
    mb.addCylinder(c + Vec3{0, 1.13f, 0}, r * 1.24f, r * 1.24f, 0.06f, 8, cream, false);
    mb.pushSurface(surfaces::Metal); mb.addCylinder(c + Vec3{0, 1.19f, 0}, r * 1.3f, r * 0.34f, 0.32f, 8, green, false); mb.addCylinder(c + Vec3{0, 1.51f, 0}, r * 0.34f, r * 0.3f, 0.1f, 8, cream, false); mb.addCone(c + Vec3{0, 1.61f, 0}, r * 0.38f, 0.24f, 8, green); mb.popSurface();
    mb.addCylinder(c + Vec3{0, 1.83f, 0}, 0.01f, 0.004f, 0.2f, 6, palette::hex("D9B04A"), true);
    for (int row = 0; row < 2; ++row) for (float e : {-1.0f, 1.0f}) mb.addBox({e * foot.x * 0.4f, 0.09f, foot.z * (0.1f + 0.22f * float(row))}, {0.1f, 0.03f, 0.42f}, palette::hex("8A6238"));
    for (int i = 0; i < 6; ++i) mb.addFacetedSphere({foot.x * (rng.range(-0.46f, 0.46f)), 0.07f, foot.z * (i % 2 ? 0.46f : -0.46f)}, {0.1f, 0.07f, 0.08f}, 4, 8, i % 3 ? palette::hex("D9688F") : palette::hex("E2B93B"));
}

void field(MeshBuilder& mb, const Vec3& foot, const std::string& id, Rng& rng) {
    const bool sheep = id == "pasture_sheep", trees = id == "orchard";
    const Color timber = palette::hex("8A6C4A"), stone = palette::hex("9C988C");
    mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.022f, 0}, foot.x + 0.1f, foot.z + 0.1f, trees ? palette::hex("6B8F45") : palette::hex("5F8C40")); mb.popSurface();
    const float x = foot.x * 0.5f - 0.04f, z = foot.z * 0.5f - 0.04f;
    const auto side = [&](Vec3 a, Vec3 b) {
        const Vec3 run = b - a; const float len = run.length(); const bool along = std::fabs(run.x) > std::fabs(run.z);
        if (sheep) {                                    // dry stone, no two the same
            for (float t = 0.06f; t < len; t += 0.12f) { const Vec3 p = a + run * (t / len); mb.addGroundedBox(p, {along ? 0.125f : 0.09f, rng.range(0.13f, 0.17f), along ? 0.09f : 0.125f}, palette::jitter(stone, rng, 0.08f)); }
        } else {
            const int n = std::max(1, int(len / 0.42f));
            for (int i = 0; i <= n; ++i) mb.addGroundedBox(a + run * (float(i) / float(n)), {0.035f, 0.24f, 0.035f}, timber);
            for (float y : {0.09f, 0.155f, 0.22f}) mb.addBox((a + b) * 0.5f + Vec3{0, y, 0}, {along ? len : 0.014f, 0.02f, along ? 0.014f : len}, palette::shade(timber, 0.06f));
        }
    };
    side({-x, 0, -z}, {x, 0, -z}); side({-x, 0, -z}, {-x, 0, z}); side({x, 0, -z}, {x, 0, z}); side({-x, 0, z}, {-0.3f, 0, z}); side({0.3f, 0, z}, {x, 0, z});
    // The gate, standing a little open.
    mb.pushMatrix(); mb.translate({-0.3f, 0, z}); mb.rotateY(24.0f); for (int i = 0; i < 4; ++i) mb.addBox({0.29f, 0.05f + 0.055f * float(i), 0}, {0.58f, 0.014f, 0.014f}, palette::hex("B9BEC2")); mb.addBox({0.29f, 0.14f, 0}, {0.6f, 0.012f, 0.01f}, palette::hex("B9BEC2")); mb.popMatrix();
    if (trees) {
        const int nx = int(foot.x / 0.85f), nz = int(foot.z / 0.85f);
        for (int i = 0; i < nx; ++i) for (int k = 0; k < nz; ++k) {
            const Vec3 p{-x + 0.35f + (2.0f * x - 0.7f) * float(i) / float(std::max(1, nx - 1)), 0, -z + 0.35f + (2.0f * z - 0.7f) * float(k) / float(std::max(1, nz - 1))};
            const float s = rng.range(0.85f, 1.1f);
            mb.addCylinder(p, 0.035f, 0.025f, 0.34f * s, 7, palette::TrunkBrown, false);
            nature::foliage(mb, p + Vec3{0, 0.52f * s, 0}, Vec3{0.27f, 0.24f, 0.27f} * s, palette::jitter(palette::LeafSummer, rng, 0.06f), rng, 12, true);
            for (int a = 0; a < 5; ++a) { const float t = rng.range(0.0f, kTwoPi); mb.addFacetedSphere(p + Vec3{std::cos(t) * 0.25f * s, rng.range(0.4f, 0.62f) * s, std::sin(t) * 0.25f * s}, Vec3{0.021f}, 4, 7, palette::hex(a % 3 ? "C43A33" : "D8B23A")); }
        }
        for (int i = 0; i < 4; ++i) { mb.addGroundedBox({0.5f + 0.15f * float(i % 2), 0.02f, z - 0.2f - 0.13f * float(i / 2)}, {0.13f, 0.07f, 0.1f}, timber); mb.addFacetedSphere({0.5f + 0.15f * float(i % 2), 0.1f, z - 0.2f - 0.13f * float(i / 2)}, {0.05f, 0.022f, 0.038f}, 4, 7, palette::hex("C43A33")); }
        return;
    }
    // Water, shelter and winter feed.
    mb.addGroundedBox({x - 0.35f, 0.02f, -z + 0.22f}, {0.5f, 0.1f, 0.16f}, palette::hex("9AA3A8")); mb.addFlatQuad({x - 0.35f, 0.124f, -z + 0.22f}, 0.44f, 0.11f, palette::hex("4E7E96"));
    const Vec3 shed{-x + 0.55f, 0, -z + 0.42f};
    mb.addGroundedBox(shed + Vec3{0, 0, -0.27f}, {0.84f, 0.42f, 0.03f}, timber); for (float e : {-0.41f, 0.41f}) mb.addGroundedBox(shed + Vec3{e, 0, 0}, {0.03f, 0.4f, 0.54f}, timber); mb.pushMatrix(); mb.translate(shed + Vec3{0, 0.45f, 0}); mb.rotateX(-9.0f); mb.addBox(Vec3{}, {0.94f, 0.03f, 0.68f}, palette::hex("6E757B")); mb.popMatrix();
    for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate({x - 0.3f - 0.02f * float(i), 0.13f, z - 0.34f - 0.29f * float(i)}); mb.rotateZ(90.0f); mb.addCylinder({0, -0.11f, 0}, 0.125f, 0.125f, 0.22f, 14, palette::hex("CDB161"), true, true, palette::hex("B79A4B")); mb.popMatrix(); }
    for (int i = 0; i < 22; ++i) { const Vec3 p{rng.range(-x, x) * 0.94f, 0.03f, rng.range(-z, z) * 0.94f}; for (int k = 0; k < 3; ++k) mb.addBox(p + Vec3{rng.range(-0.03f, 0.03f), 0.022f, rng.range(-0.03f, 0.03f)}, {0.006f, rng.range(0.03f, 0.06f), 0.006f}, palette::hex("7FA64E")); }
}

} // namespace cityscape::buildingmesh::landmarks
