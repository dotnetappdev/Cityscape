#include "mesh/age_mesh.h"
#include "mesh/nature.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cityscape::agemesh {
namespace {

constexpr Surface kStraw{248, 0, 16, 17};
const Color kThatch = palette::hex("A78B52"), kOldThatch = palette::hex("857552"), kOak = palette::hex("4A3423"), kPole = palette::hex("7A5C3C"), kFlint = palette::hex("8D897E"), kHide = palette::hex("9A7650"),
            kEarth = palette::hex("8A7250"), kLime = palette::hex("E9DFC6"), kSlate = palette::hex("565B62"), kClay = palette::hex("A8502F"), kFire = palette::hex("FF8A2A").withAlpha(0.0f), kEmber = palette::hex("FFC24A").withAlpha(0.0f),
            kWhite = palette::hex("EEF1F2"), kGlow = palette::hex("6FE3FF").withAlpha(0.0f), kDarkGlass = palette::hex("5E8FA8");

void ground(MeshBuilder& mb, const Vec3& f, const Color& c, const Surface& s = surfaces::Ground) { mb.pushSurface(s); mb.addFlatQuad({0, 0.018f, 0}, f.x, f.z, c); mb.popSurface(); }
void stone(MeshBuilder& mb, const Vec3& at, const Vec3& r, Rng& rng, const Color& c = kFlint) { mb.pushSurface(surfaces::OldConcrete); mb.addFacetedSphere(at, r, 5, 8, palette::jitter(c, rng, 0.07f), 0.16f, &rng); mb.popSurface(); }
void beam(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c) {
    const Vec3 d = b - a; const float n = d.length(); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / n, -1, 1)) * kRad2Deg); mb.addCylinder({}, r, r * 0.85f, n, 6, c, true); mb.popMatrix();
}
void fire(MeshBuilder& mb, const Vec3& at, float s, Rng& rng) {
    for (int i = 0; i < 8; ++i) { const float a = float(i) * kTwoPi / 8; stone(mb, at + Vec3{std::cos(a) * 0.16f * s, 0.03f * s, std::sin(a) * 0.16f * s}, Vec3{0.045f * s}, rng); }
    for (int i = 0; i < 3; ++i) { const float a = float(i) * kPi / 3; beam(mb, at + Vec3{std::cos(a) * 0.11f * s, 0.03f, std::sin(a) * 0.11f * s}, at - Vec3{std::cos(a) * 0.11f * s, -0.06f * s, std::sin(a) * 0.11f * s}, 0.018f * s, kOak); }
    mb.addCone(at + Vec3{0, 0.05f * s, 0}, 0.07f * s, 0.20f * s, 7, kFire); mb.addCone(at + Vec3{0.03f * s, 0.05f * s, 0.02f * s}, 0.04f * s, 0.13f * s, 6, kEmber);
}
// Straw laid in courses, thicker at the eaves.
void cone(MeshBuilder& mb, float r, float y, float h, const Color& c, Rng& rng) {
    mb.pushSurface(kStraw); const int n = 5;
    for (int i = 0; i < n; ++i) { const float a = float(i) / n, b = float(i + 1) / n; mb.addCylinder({0, y + h * a, 0}, r * (1 - a) + 0.02f, std::max(0.03f, r * (1 - b)) - 0.005f, h / n + 0.012f, 18, palette::jitter(c, rng, 0.04f), i == n - 1); }
    mb.addCylinder({0, y - 0.05f, 0}, r * 0.97f, r + 0.02f, 0.05f, 18, palette::shade(c, -0.12f), false, true); mb.popSurface();
}
void hut(MeshBuilder& mb, const Vec3& at, float r, Rng& rng) {
    mb.pushMatrix(); mb.translate(at); const float wall = 0.42f;
    mb.pushSurface(surfaces::OldConcrete); mb.addCylinder({}, r, r * 0.97f, wall, 18, palette::jitter(palette::hex("9C9076"), rng, 0.06f), false); mb.popSurface();
    for (int i = 0; i < 16; ++i) { const float a = (float(i) + rng.range(-0.3f, 0.3f)) * kTwoPi / 16; if (std::fabs(std::remainder(a - kPi * 0.5f, kTwoPi)) < 0.38f) continue; stone(mb, {std::cos(a) * r, rng.range(0.05f, 0.14f), std::sin(a) * r}, {0.075f, 0.065f, 0.075f}, rng); }
    mb.addBox({0, 0.2f, r * 0.96f}, {0.24f, 0.40f, 0.08f}, palette::hex("1E1712")); for (float e : {-0.14f, 0.14f}) mb.addGroundedBox({e, 0, r + 0.02f}, {0.04f, 0.44f, 0.05f}, kPole); mb.addBox({0, 0.44f, r + 0.02f}, {0.36f, 0.05f, 0.06f}, kPole);
    mb.addBox({0.05f, 0.2f, r + 0.015f}, {0.11f, 0.37f, 0.012f}, kHide);
    cone(mb, r * 1.28f, wall - 0.03f, r * 1.45f, rng.chance(0.5f) ? kThatch : kOldThatch, rng);
    const float top = wall + r * 1.40f; for (int i = 0; i < 4; ++i) { const float a = float(i) * kPi * 0.5f + 0.4f; beam(mb, {std::cos(a) * 0.05f, top - 0.1f, std::sin(a) * 0.05f}, {-std::cos(a) * 0.07f, top + 0.13f, -std::sin(a) * 0.07f}, 0.012f, kPole); }
    mb.popMatrix();
}
void pots(MeshBuilder& mb, const Vec3& at, int n, Rng& rng) { for (int i = 0; i < n; ++i) { const Vec3 p = at + Vec3{rng.range(-0.18f, 0.18f), 0, rng.range(-0.1f, 0.1f)}; const float s = rng.range(0.7f, 1.2f); const Color c = palette::jitter(palette::hex("A9663D"), rng, 0.08f); mb.addCylinder(p, 0.03f * s, 0.055f * s, 0.06f * s, 9, c, false); mb.addCylinder(p + Vec3{0, 0.06f * s, 0}, 0.055f * s, 0.032f * s, 0.05f * s, 9, c, true, false, palette::hex("3A2417")); } }
void logs(MeshBuilder& mb, const Vec3& at, Rng& rng) { for (int r = 0; r < 3; ++r) for (int i = 0; i < 4 - r; ++i) { mb.pushMatrix(); mb.translate(at + Vec3{(float(i) - float(3 - r) * 0.5f) * 0.085f, 0.04f + float(r) * 0.073f, -0.2f}); mb.rotateX(90); mb.addCylinder({}, 0.042f, 0.042f, 0.4f, 8, palette::jitter(kPole, rng, 0.06f), true, true, palette::hex("C9A878")); mb.popMatrix(); } }
void fence(MeshBuilder& mb, const Vec3& f, Rng& rng) { for (float e : {-1.0f, 1.0f}) for (float z = -f.z * 0.47f; z < f.z * 0.4f; z += 0.17f) mb.addCylinder({e * f.x * 0.47f, 0, z}, 0.018f, 0.012f, rng.range(0.16f, 0.26f), 5, palette::jitter(kPole, rng, 0.06f), true); for (float x = -f.x * 0.47f; x < f.x * 0.47f; x += 0.17f) mb.addCylinder({x, 0, -f.z * 0.47f}, 0.018f, 0.012f, rng.range(0.16f, 0.26f), 5, palette::jitter(kPole, rng, 0.06f), true); }

// A box in timber and plaster: posts, rails and braces standing proud.
void framed(MeshBuilder& mb, const Vec3& at, const Vec3& s, const Color& wall, Rng& rng, bool shopFront = false, bool doorHere = false) {
    mb.pushMatrix(); mb.translate(at); mb.pushSurface(surfaces::Plaster); mb.addGroundedBox({}, s, wall); mb.popSurface(); const float t = 0.045f, p = 0.014f;
    for (int side = 0; side < 4; ++side) {
        mb.pushMatrix(); mb.rotateY(float(side) * 90.0f); const float w = side % 2 ? s.z : s.x, d = (side % 2 ? s.x : s.z) * 0.5f + p; const int bays = std::max(2, int(w / 0.42f + 0.5f)); const float bay = w / float(bays);
        for (float y : {t * 0.5f, s.y - t * 0.5f}) mb.addBox({0, y, d}, {w + 2 * p, t, 0.03f}, kOak);
        const bool front = side == 0; const int door = front && doorHere ? bays / 2 : -1;
        if (!(front && shopFront)) mb.addBox({0, s.y * 0.5f, d}, {w, t * 0.8f, 0.024f}, kOak);
        for (int i = 0; i <= bays; ++i) mb.addGroundedBox({-w * 0.5f + bay * float(i), 0, d}, {t, s.y, 0.03f}, kOak);
        for (int i = 0; i < bays; ++i) {
            const float x = -w * 0.5f + bay * (float(i) + 0.5f);
            if (front && shopFront) { mb.addBox({x, s.y * 0.44f, d - 0.006f}, {bay - t, s.y * 0.72f, 0.02f}, palette::hex("2A1F17")); mb.addBox({x, s.y * 0.26f, d + 0.07f}, {bay - t, 0.03f, 0.16f}, palette::hex("8A6A45")); continue; }
            if (i == door) { mb.addBox({x, 0.21f, d + 0.004f}, {std::min(0.24f, bay - t), 0.42f, 0.03f}, palette::hex("5D3B22")); mb.addBox({x, 0.22f, d + 0.02f}, {0.02f, 0.4f, 0.01f}, kOak); continue; }
            if ((i + side) % 2 == 0) { mb.pushSurface(surfaces::Glass); mb.addBox({x, s.y * 0.70f, d - 0.004f}, {bay * 0.55f, s.y * 0.30f, 0.02f}, palette::hex("7C8C74").withAlpha(0.06f)); mb.popSurface(); for (float k : {-1.0f, 0.0f, 1.0f}) mb.addBox({x + k * bay * 0.275f, s.y * 0.70f, d + 0.006f}, {0.016f, s.y * 0.32f, 0.018f}, kOak); }
            else { const float e = rng.chance(0.5f) ? 1.0f : -1.0f; mb.pushMatrix(); mb.translate({x, s.y * 0.26f, d}); mb.rotateZ(e * std::atan2(s.y * 0.46f, bay) * kRad2Deg); mb.addBox({}, {std::hypot(bay, s.y * 0.46f) * 0.92f, t * 0.75f, 0.022f}, kOak); mb.popMatrix(); }
        }
        mb.popMatrix();
    }
    mb.popMatrix();
}
void roof(MeshBuilder& mb, const Vec3& at, const Vec3& f, float h, const Color& c, bool alongZ, const Color& gable) { const bool straw = c.r == kThatch.r || c.r == kOldThatch.r; mb.pushSurface(straw ? kStraw : surfaces::Tile); mb.addGableRoof(at, f, h, c, alongZ, 0.11f, gable, surfaces::Plaster); mb.popSurface(); }
void stack(MeshBuilder& mb, const Vec3& at, float h) { mb.pushSurface(surfaces::Stone); mb.addGroundedBox(at, {0.16f, h, 0.16f}, palette::hex("9A8F7D")); mb.addGroundedBox(at + Vec3{0, h, 0}, {0.2f, 0.05f, 0.2f}, palette::hex("857B6B")); mb.popSurface(); }
void battlements(MeshBuilder& mb, const Vec3& a, const Vec3& b, const Color& c) { const Vec3 d = b - a; const float n = d.length(); const int k = std::max(1, int(n / 0.22f)); for (int i = 0; i < k; ++i) mb.addGroundedBox(a + d * ((float(i) + 0.5f) / float(k)), {std::fabs(d.x) > 0.1f ? 0.12f : 0.08f, 0.11f, std::fabs(d.z) > 0.1f ? 0.12f : 0.08f}, c); }
void roundTower(MeshBuilder& mb, const Vec3& at, float r, float h, const Color& c, bool spire, const Color& flag) {
    mb.pushSurface(surfaces::Stone); mb.addCylinder(at, r * 1.08f, r, h, 18, c, true); mb.addCylinder(at + Vec3{0, h - 0.12f, 0}, r, r * 1.16f, 0.12f, 18, palette::shade(c, -0.05f), true);
    for (int i = 0; i < 10; ++i) { const float a = float(i) * kTwoPi / 10; mb.addGroundedBox(at + Vec3{std::cos(a) * r * 1.04f, h, std::sin(a) * r * 1.04f}, {0.09f, 0.12f, 0.09f}, c); } mb.popSurface();
    for (int i = 0; i < 4; ++i) for (float y : {0.45f, 0.8f}) { const float a = float(i) * kPi * 0.5f + 0.5f; mb.pushMatrix(); mb.translate(at + Vec3{std::cos(a) * r * 1.02f, h * y, std::sin(a) * r * 1.02f}); mb.rotateY(90 - a * kRad2Deg); mb.addBox({}, {0.035f, 0.17f, 0.03f}, palette::hex("1F1C19")); mb.popMatrix(); }
    float top = h; if (spire) { mb.pushSurface(surfaces::Tile); mb.addCone(at + Vec3{0, h + 0.05f, 0}, r * 1.05f, r * 2.3f, 18, kSlate); mb.popSurface(); top = h + r * 2.3f; }
    mb.addCylinder(at + Vec3{0, top, 0}, 0.012f, 0.01f, 0.5f, 6, kOak, true); mb.addBox(at + Vec3{0.14f, top + 0.41f, 0}, {0.26f, 0.14f, 0.012f}, flag);
}
void ring(MeshBuilder& mb, const Vec3& at, float r, float tube, const Color& c, int n = 28) { for (int i = 0; i < n; ++i) { const float a = float(i) * kTwoPi / float(n); mb.pushMatrix(); mb.translate(at + Vec3{std::cos(a) * r, 0, std::sin(a) * r}); mb.rotateY(-a * kRad2Deg); mb.addBox({}, {tube, tube, kTwoPi * r / float(n) * 1.06f}, c); mb.popMatrix(); } }
void greenery(MeshBuilder& mb, const Vec3& at, float s, Rng& rng) { nature::foliage(mb, at, Vec3{s, s * 0.8f, s}, palette::jitter(palette::hex("4F8A3C"), rng, 0.06f), rng, 26); }

} // namespace

// A wall round the edge with a gate at the front, a path, and yews in the corners.
void churchyard(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const Color wall = palette::hex("8F897C"); const float x = f.x * 0.5f - 0.03f, z = f.z * 0.5f - 0.03f;
    ground(mb, f, palette::hex("6E9450")); mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.026f, 0.12f}, 0.24f, f.z - 0.5f, palette::hex("B7AD98")); mb.popSurface();
    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox({0, 0, -z}, {f.x, 0.15f, 0.06f}, wall); for (float e : {-1.0f, 1.0f}) { mb.addGroundedBox({e * x, 0, 0}, {0.06f, 0.15f, f.z}, wall); mb.addGroundedBox({e * (x * 0.5f + 0.09f), 0, z}, {x - 0.18f, 0.15f, 0.06f}, wall); mb.addGroundedBox({e * 0.19f, 0, z}, {0.08f, 0.30f, 0.08f}, wall); }
    mb.popSurface(); mb.pushSurface(surfaces::Metal); for (int i = 0; i < 4; ++i) for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({e * (0.03f + 0.035f * float(i)), 0, z}, {0.008f, 0.22f, 0.008f}, palette::hex("26282C")); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) for (float g : {-1.0f, 1.0f}) { mb.addCylinder({e * (x - 0.2f), 0, g * (z - 0.22f)}, 0.03f, 0.025f, 0.2f, 6, palette::hex("5A4030"), false); nature::foliage(mb, {e * (x - 0.2f), 0.38f, g * (z - 0.22f)}, {0.15f, 0.26f, 0.15f}, palette::jitter(palette::hex("2F5A33"), rng, 0.05f), rng, 34); }
}

bool build(MeshBuilder& mb, const BuildingDef& def, const Vec3& f, Rng& rng) {
    const std::string& id = def.id;
    if (id == "barrow") {
        ground(mb, f, palette::hex("7C9A55")); mb.pushSurface(surfaces::Ground); mb.addFacetedSphere({0, -0.10f, -0.05f}, {0.72f, 0.62f, 0.72f}, 10, 24, palette::hex("6F9450")); mb.popSurface();
        for (float e : {-1.0f, 1.0f}) stone(mb, {e * 0.17f, 0.17f, 0.60f}, {0.08f, 0.24f, 0.09f}, rng); stone(mb, {0, 0.42f, 0.58f}, {0.30f, 0.07f, 0.13f}, rng); mb.addBox({0, 0.16f, 0.62f}, {0.22f, 0.34f, 0.05f}, palette::hex("17120E")); return true;
    }
    if (id == "cemetery" || id == "cemetery_large") {
        churchyard(mb, f, rng); const Color c = palette::hex("A79F8D"); const float z = -float(def.sizeZ) * 0.5f + 0.62f;
        // The chapel, with a bell over the door.
        mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, z}, {0.62f, 0.55f, 0.82f}, c); mb.addGroundedBox({0, 0.55f, z + 0.36f}, {0.2f, 0.42f, 0.14f}, c); mb.popSurface(); roof(mb, {0, 0.55f, z}, {0.70f, 0, 0.92f}, 0.40f, kSlate, true, c); mb.addPyramid({0, 0.97f, z + 0.36f}, {0.26f, 0, 0.2f}, 0.2f, kSlate);
        mb.addBox({0, 0.15f, z + 0.415f}, {0.16f, 0.30f, 0.02f}, palette::hex("4A3222")); mb.addBox({0, 0.80f, z + 0.435f}, {0.08f, 0.12f, 0.02f}, palette::hex("1C1916")); mb.pushSurface(surfaces::Glass); for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) mb.addBox({e * 0.312f, 0.30f, z - 0.24f + 0.24f * float(i)}, {0.01f, 0.24f, 0.09f}, palette::hex("8A6F9C").withAlpha(0.06f)); mb.popSurface(); return true;
    }
    if (id == "crematorium") {
        churchyard(mb, f, rng); const Color c = palette::hex("CFC8B8"); const float z = -f.z * 0.24f;
        mb.pushSurface(surfaces::Brick); mb.addGroundedBox({0, 0, z}, {f.x * 0.66f, 0.62f, f.z * 0.32f}, palette::hex("A9694A")); mb.popSurface(); mb.pushSurface(surfaces::Plaster); mb.addGroundedBox({0, 0, z + f.z * 0.17f}, {f.x * 0.30f, 0.74f, 0.32f}, c); mb.popSurface();
        roof(mb, {0, 0.62f, z}, {f.x * 0.70f, 0, f.z * 0.36f}, 0.42f, kSlate, false, palette::hex("A9694A")); mb.pushSurface(surfaces::Brick); mb.addGroundedBox({f.x * 0.22f, 0, z - 0.1f}, {0.24f, 1.55f, 0.24f}, palette::hex("9A5E42")); mb.popSurface(); mb.addGroundedBox({f.x * 0.22f, 1.55f, z - 0.1f}, {0.28f, 0.05f, 0.28f}, c);
        mb.addBox({0, 0.22f, z + f.z * 0.17f + 0.165f}, {0.34f, 0.44f, 0.02f}, palette::hex("3B2A20")); mb.pushSurface(surfaces::Glass); for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 2; ++i) mb.addBox({e * f.x * (0.19f + 0.09f * float(i)), 0.32f, z + f.z * 0.16f + 0.005f}, {0.16f, 0.3f, 0.02f}, palette::hex("6E93A8").withAlpha(0.06f)); mb.popSurface(); return true;
    }
    if (id == "grow_stone_hut") {
        ground(mb, f, kEarth); hut(mb, {rng.range(-0.12f, 0.12f), 0, -0.14f}, rng.range(0.52f, 0.6f), rng); if (rng.chance(0.6f)) fence(mb, f, rng);
        fire(mb, {0.5f, 0.02f, 0.68f}, 0.8f, rng); if (rng.chance(0.5f)) logs(mb, {-0.62f, 0.02f, 0.5f}, rng); else pots(mb, {-0.55f, 0.02f, 0.6f}, 4, rng); return true;
    }
    if (id == "grow_stone_longhouse") {
        ground(mb, f, kEarth); const float w = f.x * 0.86f, d = f.z * 0.6f; mb.pushSurface(surfaces::OldConcrete); mb.addGroundedBox({0, 0, -0.15f}, {w, 0.36f, d}, palette::hex("9C9076")); mb.popSurface();
        roof(mb, {0, 0.32f, -0.15f}, {w + 0.1f, 0, d + 0.22f}, 0.95f, kThatch, false, kOldThatch); mb.addBox({0, 0.2f, -0.15f + d * 0.5f + 0.01f}, {0.3f, 0.42f, 0.05f}, palette::hex("1E1712")); for (float e : {-0.19f, 0.19f}) mb.addGroundedBox({e, 0, d * 0.5f - 0.1f}, {0.05f, 0.5f, 0.06f}, kPole);
        for (float x : {-w * 0.45f, 0.0f, w * 0.45f}) { beam(mb, {x, 1.15f, -0.27f}, {x, 1.4f, -0.05f}, 0.014f, kPole); beam(mb, {x, 1.15f, -0.03f}, {x, 1.4f, -0.25f}, 0.014f, kPole); }
        fire(mb, {-0.8f, 0.02f, f.z * 0.36f}, 1.0f, rng); logs(mb, {0.9f, 0.02f, f.z * 0.3f}, rng); return true;
    }
    if (id == "grow_stone_barter") {
        ground(mb, f, kEarth); for (int s = 0; s < 2; ++s) { const float x = s ? 0.42f : -0.42f; for (float px : {-0.32f, 0.32f}) { mb.addCylinder({x + px, 0, -0.25f}, 0.022f, 0.018f, 0.68f, 6, kPole, true); mb.addCylinder({x + px, 0, 0.3f}, 0.022f, 0.018f, 0.5f, 6, kPole, true); }
            const Color skin = palette::jitter(kHide, rng, 0.09f); const Vec3 a{x - 0.4f, 0.70f, -0.33f}, b{x + 0.4f, 0.68f, -0.33f}, c{x + 0.4f, 0.49f, 0.4f}, d{x - 0.4f, 0.47f, 0.4f}; mb.addQuad(d, c, b, a, skin); mb.addQuad(a, b, c, d, palette::shade(skin, -0.2f));
            mb.addBox({x, 0.13f, 0.12f}, {0.58f, 0.03f, 0.3f}, palette::hex("8B6B47")); for (float e : {-0.24f, 0.24f}) stone(mb, {x + e, 0.05f, 0.12f}, {0.07f, 0.07f, 0.1f}, rng); pots(mb, {x, 0.145f, 0.12f}, 5, rng); }
        for (int i = 0; i < 3; ++i) { const float x = -0.5f + 0.5f * float(i); mb.addCylinder({x, 0, -0.72f}, 0.02f, 0.015f, 0.55f, 5, kPole, true); } mb.addBox({0, 0.52f, -0.72f}, {1.1f, 0.03f, 0.03f}, kPole); for (int i = 0; i < 4; ++i) mb.addBox({-0.4f + 0.26f * float(i), 0.36f, -0.72f}, {0.18f, 0.28f, 0.012f}, palette::jitter(kHide, rng, 0.12f)); return true;
    }
    if (id == "grow_stone_flint") {
        ground(mb, f, palette::hex("8F8268")); for (int i = 0; i < 22; ++i) { const float a = rng.range(0.0f, kTwoPi), r = rng.range(0.0f, 0.4f); stone(mb, {-0.42f + std::cos(a) * r, 0.05f + (0.42f - r) * 0.45f, -0.4f + std::sin(a) * r}, Vec3{rng.range(0.06f, 0.13f)}, rng); }
        for (float x : {0.05f, 0.8f}) { mb.addCylinder({x, 0, -0.75f}, 0.025f, 0.02f, 0.8f, 6, kPole, true); mb.addCylinder({x, 0, -0.05f}, 0.025f, 0.02f, 0.55f, 6, kPole, true); } mb.pushSurface(kStraw); { const Vec3 a{-0.06f, 0.86f, -0.86f}, b{0.9f, 0.86f, -0.86f}, c{0.9f, 0.53f, 0.08f}, d{-0.06f, 0.53f, 0.08f}; mb.addQuad(d, c, b, a, kThatch); mb.addQuad(a, b, c, d, kOldThatch); } mb.popSurface();
        stone(mb, {0.42f, 0.08f, -0.35f}, {0.18f, 0.12f, 0.14f}, rng, palette::hex("6F6C66")); logs(mb, {0.55f, 0.02f, 0.5f}, rng); fire(mb, {-0.35f, 0.02f, 0.5f}, 0.9f, rng); return true;
    }
    if (id == "well") {
        ground(mb, f, kEarth); const float k = std::min(f.x, f.z) * 0.5f; for (int r = 0; r < 3; ++r) for (int i = 0; i < 11; ++i) { const float a = (float(i) + 0.5f * float(r % 2)) * kTwoPi / 11; stone(mb, {std::cos(a) * k * 0.5f, 0.06f + 0.1f * float(r), std::sin(a) * k * 0.5f}, {0.11f * k + 0.03f, 0.06f, 0.08f}, rng); }
        mb.pushSurface(surfaces::Glass); mb.addCylinder({}, k * 0.45f, k * 0.45f, 0.14f, 16, palette::hex("2F4E5C"), true); mb.popSurface(); for (float e : {-1.0f, 1.0f}) mb.addCylinder({e * k * 0.55f, 0, 0}, 0.03f, 0.025f, 0.85f, 6, kPole, true); beam(mb, {-k * 0.6f, 0.62f, 0}, {k * 0.6f, 0.62f, 0}, 0.03f, kPole); mb.addCylinder({0, 0.38f, 0}, 0.05f, 0.065f, 0.1f, 9, kOak, true); mb.addCylinder({0, 0.46f, 0}, 0.006f, 0.006f, 0.16f, 4, kHide, false); roof(mb, {0, 0.8f, 0}, {k * 1.3f, 0, k * 0.9f}, 0.32f, kThatch, false, kOldThatch); return true;
    }
    if (id == "stone_circle") {
        ground(mb, f, palette::hex("76894D")); const float R = f.x * 0.37f; mb.pushSurface(surfaces::Ground); mb.addCylinder({}, R * 0.72f, R * 0.70f, 0.03f, 30, kEarth, true); mb.popSurface();
        const int n = 12; for (int i = 0; i < n; ++i) { const float a = float(i) * kTwoPi / n; mb.pushMatrix(); mb.translate({std::sin(a) * R, 0, std::cos(a) * R}); mb.rotateY(a * kRad2Deg); mb.pushSurface(surfaces::OldConcrete); const float h = rng.range(0.92f, 1.0f); if (i == 5) { mb.rotateX(80); mb.translate({0, 0, -0.12f}); } mb.addChamferedBox({0, 0, 0}, {rng.range(0.28f, 0.34f), h, 0.19f}, 0.04f, palette::jitter(kFlint, rng, 0.05f)); mb.popSurface(); mb.popMatrix();
            if (i != 4 && i != 5 && i != 9) { const float b = (float(i) + 0.5f) * kTwoPi / n; mb.pushMatrix(); mb.translate({std::sin(b) * R * 0.97f, 0.97f, std::cos(b) * R * 0.97f}); mb.rotateY(b * kRad2Deg); mb.pushSurface(surfaces::OldConcrete); mb.addChamferedBox({}, {kTwoPi * R / n * 1.02f, 0.16f, 0.2f}, 0.03f, palette::jitter(kFlint, rng, 0.05f)); mb.popSurface(); mb.popMatrix(); } }
        for (int i = 0; i < 3; ++i) { const float a = kPi + (float(i) - 1) * 0.75f; mb.pushMatrix(); mb.translate({std::sin(a) * R * 0.5f, 0, std::cos(a) * R * 0.5f}); mb.rotateY(a * kRad2Deg); mb.pushSurface(surfaces::OldConcrete); for (float e : {-0.2f, 0.2f}) mb.addChamferedBox({e, 0, 0}, {0.24f, 1.25f, 0.2f}, 0.04f, kFlint); mb.addChamferedBox({0, 1.25f, 0}, {0.72f, 0.19f, 0.24f}, 0.03f, palette::shade(kFlint, 0.04f)); mb.popSurface(); mb.popMatrix(); }
        mb.pushSurface(surfaces::OldConcrete); mb.addChamferedBox({0, 0, 0.1f}, {0.5f, 0.16f, 0.28f}, 0.04f, kFlint); mb.popSurface(); return true;
    }
    if (id == "big_fire") {
        ground(mb, f, kEarth); fire(mb, {0, 0.02f, 0}, 2.0f, rng); for (int i = 0; i < 6; ++i) { const float a = float(i) * kTwoPi / 6 + 0.3f; mb.pushMatrix(); mb.translate({std::cos(a) * 0.68f, 0.06f, std::sin(a) * 0.68f}); mb.rotateY(90 - a * kRad2Deg); mb.rotateZ(90); mb.addCylinder({0, -0.21f, 0}, 0.055f, 0.05f, 0.42f, 9, kPole, true, true, palette::hex("C9A878")); mb.popMatrix(); }
        for (float e : {-0.36f, 0.36f}) { beam(mb, {e, 0, -0.08f}, {e, 0.5f, 0.02f}, 0.016f, kPole); beam(mb, {e, 0, 0.1f}, {e, 0.5f, 0.0f}, 0.016f, kPole); } beam(mb, {-0.42f, 0.47f, 0.01f}, {0.42f, 0.47f, 0.01f}, 0.014f, kPole); mb.addFacetedSphere({0, 0.44f, 0.01f}, {0.17f, 0.07f, 0.07f}, 6, 9, palette::hex("8C4A2A")); return true;
    }
    if (id == "healer_hut") { ground(mb, f, palette::hex("76894D")); hut(mb, {0, 0, -0.18f}, 0.55f, rng); for (float e : {-0.62f, 0.62f}) { mb.addCylinder({e, 0, 0.55f}, 0.05f, 0.045f, 0.75f, 8, kPole, true); for (int k = 0; k < 3; ++k) { mb.addBox({e, 0.2f + 0.2f * float(k), 0.59f}, {0.09f, 0.11f, 0.05f}, palette::hex(k == 0 ? "B8452E" : k == 1 ? "E2C46A" : "3F6E8A")); } mb.addBox({e, 0.74f, 0.55f}, {0.26f, 0.06f, 0.03f}, palette::hex("E2C46A")); } for (int i = 0; i < 5; ++i) greenery(mb, {-0.4f + 0.2f * float(i), 0.05f, 0.78f}, 0.07f, rng); return true; }
    if (id == "watch_post") { ground(mb, f, kEarth); const float h = 1.5f; for (float x : {-0.35f, 0.35f}) for (float z : {-0.35f, 0.35f}) beam(mb, {x * 1.25f, 0, z * 1.25f}, {x, h + 0.7f, z}, 0.035f, kPole); mb.addBox({0, h, 0}, {0.95f, 0.05f, 0.95f}, palette::hex("8B6B47")); for (int s = 0; s < 4; ++s) { mb.pushMatrix(); mb.rotateY(float(s) * 90); mb.addBox({0, h + 0.22f, 0.42f}, {0.85f, 0.035f, 0.03f}, kPole); beam(mb, {-0.42f, 0.1f, 0.42f}, {0.38f, h - 0.1f, 0.37f}, 0.02f, kPole); mb.popMatrix(); } mb.pushMatrix(); mb.rotateY(45); mb.pushSurface(kStraw); mb.addCylinder({0, h + 0.62f, 0}, 0.75f, 0.03f, 0.5f, 4, kThatch, true); mb.popSurface(); mb.popMatrix(); for (int i = 0; i < 7; ++i) mb.addBox({0, 0.15f + 0.2f * float(i), 0.47f}, {0.22f, 0.025f, 0.025f}, kPole); return true; }
    if (id == "painted_cave") {
        ground(mb, f, palette::hex("76894D")); for (int i = 0; i < 16; ++i) { const float a = rng.range(0.0f, kPi), r = rng.range(0.25f, 0.95f); stone(mb, {std::cos(a) * r * f.x * 0.42f, 0.22f + (1 - r) * 0.5f, -0.15f - std::sin(a) * r * f.z * 0.32f}, {rng.range(0.35f, 0.6f), rng.range(0.4f, 0.75f), rng.range(0.3f, 0.45f)}, rng, palette::hex("948A78")); }
        for (float e : {-0.42f, 0.42f}) stone(mb, {e, 0.32f, 0.1f}, {0.24f, 0.5f, 0.3f}, rng, palette::hex("A2937C")); stone(mb, {0, 0.82f, 0.08f}, {0.6f, 0.2f, 0.32f}, rng, palette::hex("A2937C"));
        mb.addBox({0, 0.32f, 0.17f}, {0.5f, 0.64f, 0.06f}, palette::hex("231B15")); const Color ochre = palette::hex("B4552C"); for (int i = 0; i < 3; ++i) { const float x = -0.95f + 0.0f, y = 0.5f; (void)x; mb.addBox({-0.42f + 0.1f * float(i), y - 0.08f * float(i), 0.40f}, {0.10f, 0.04f, 0.02f}, ochre); } fire(mb, {0.75f, 0.02f, 0.55f}, 1.0f, rng); for (int i = 0; i < 4; ++i) stone(mb, {-0.75f + 0.25f * float(i), 0.05f, 0.65f}, {0.09f, 0.07f, 0.08f}, rng); return true;
    }
    if (id == "grow_med_cottage") {
        ground(mb, f, palette::hex("7F9455")); const float w = 1.35f, d = 1.0f; framed(mb, {0, 0.05f, -0.2f}, {w, 0.62f, d}, palette::jitter(kLime, rng, 0.05f), rng, false, true); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, -0.2f}, {w + 0.06f, 0.06f, d + 0.06f}, palette::hex("948A78")); mb.popSurface();
        roof(mb, {0, 0.66f, -0.2f}, {w + 0.06f, 0, d + 0.1f}, 0.72f, rng.chance(0.5f) ? kThatch : kOldThatch, false, kLime); stack(mb, {w * 0.42f, 0, -0.2f}, 1.55f);
        for (int r = 0; r < 2; ++r) for (int i = 0; i < 6; ++i) greenery(mb, {-0.75f + 0.17f * float(i), 0.05f, 0.55f + 0.17f * float(r)}, 0.055f, rng); fence(mb, f, rng); return true;
    }
    if (id == "grow_med_townhouse" || id == "grow_med_shop" || id == "med_inn") {
        const bool sh = id == "grow_med_shop", inn = id == "med_inn"; ground(mb, f, palette::hex("9A917F"), surfaces::Paving); const int floors = inn ? 2 : rng.chance(0.5f) ? 3 : 2; const float w = f.x * (inn ? 0.88f : 0.84f), d = f.z * 0.72f; const Color plaster = palette::jitter(rng.chance(0.3f) ? palette::hex("D9B98A") : rng.chance(0.25f) ? palette::hex("C9A7A0") : kLime, rng, 0.04f); float y = 0, out = 0;
        for (int i = 0; i < floors; ++i) { framed(mb, {0, y, -0.12f}, {w * 0.9f + out, 0.68f, d * 0.88f + out}, plaster, rng, i == 0 && sh, i == 0); y += 0.68f; out += 0.10f; }         // each floor leans out over the last
        roof(mb, {0, y, -0.12f}, {w * 0.9f + out, 0, d * 0.88f + out}, 0.75f, rng.chance(0.6f) ? kClay : kSlate, !inn, plaster); stack(mb, {-w * 0.3f, y, -0.4f}, 0.85f);
        if (sh || inn) { const float z = -0.12f + d * 0.44f + 0.12f; mb.addBox({w * 0.33f, 0.86f, z + 0.12f}, {0.02f, 0.02f, 0.28f}, palette::hex("2A2523")); mb.addBox({w * 0.33f, 0.72f, z + 0.16f}, {0.02f, 0.2f, 0.18f}, inn ? palette::hex("B8862D") : palette::hex("7C2D2A")); }
        if (sh) { for (int i = 0; i < 5; ++i) mb.addFacetedSphere({-0.45f + 0.22f * float(i), 0.23f, f.z * 0.27f}, Vec3{0.05f}, 5, 7, palette::hex(i % 2 ? "C9762E" : "9AA63C")); }
        if (inn) for (int i = 0; i < 3; ++i) { mb.addCylinder({-w * 0.38f + 0.2f * float(i), 0, f.z * 0.36f}, 0.075f, 0.075f, 0.2f, 10, palette::hex("8A6238"), true); mb.addCylinder({-w * 0.38f + 0.2f * float(i), 0.09f, f.z * 0.36f}, 0.085f, 0.085f, 0.025f, 10, palette::hex("3A3431"), false); } return true;
    }
    if (id == "grow_med_smithy") {
        ground(mb, f, palette::hex("857A66")); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({-0.35f, 0, -0.25f}, {0.9f, 0.75f, 1.1f}, palette::hex("9A8F7D")); mb.popSurface(); roof(mb, {-0.35f, 0.75f, -0.25f}, {0.95f, 0, 1.15f}, 0.5f, kSlate, true, palette::hex("9A8F7D"));
        for (float z : {-0.7f, 0.25f}) mb.addGroundedBox({0.8f, 0, z}, {0.06f, 0.6f, 0.06f}, kOak); { const Vec3 a{0.1f, 0.78f, -0.82f}, b{0.1f, 0.78f, 0.35f}, c{0.9f, 0.58f, 0.35f}, d{0.9f, 0.58f, -0.82f}; mb.pushSurface(surfaces::Tile); mb.addQuad(a, b, c, d, kSlate); mb.addQuad(d, c, b, a, kOak); mb.popSurface(); }
        mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0.42f, 0, -0.6f}, {0.42f, 0.26f, 0.32f}, palette::hex("7B7266")); mb.addGroundedBox({0.42f, 0.26f, -0.72f}, {0.3f, 1.25f, 0.18f}, palette::hex("857B6B")); mb.popSurface(); mb.addBox({0.42f, 0.275f, -0.52f}, {0.3f, 0.03f, 0.14f}, kFire); mb.addCylinder({0.45f, 0, 0.02f}, 0.08f, 0.07f, 0.14f, 9, kPole, true); mb.pushSurface(surfaces::Metal); mb.addBox({0.45f, 0.19f, 0.02f}, {0.24f, 0.07f, 0.09f}, palette::hex("4A4D52")); mb.popSurface(); mb.addBox({-0.35f, 0.25f, 0.31f}, {0.26f, 0.5f, 0.03f}, palette::hex("5D3B22")); logs(mb, {0.5f, 0.02f, 0.68f}, rng); return true;
    }
    if (id == "castle") {
        const Color c = palette::hex("A79D8A"), flag = palette::hex("B32A2A"); ground(mb, f, palette::hex("748850")); mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.03f, 0}, f.x * 0.76f, f.z * 0.76f, palette::hex("8D8371")); mb.popSurface(); const float e = f.x * 0.40f, h = 1.25f;
        mb.pushSurface(surfaces::Stone); for (int s = 0; s < 4; ++s) { mb.pushMatrix(); mb.rotateY(float(s) * 90);
            if (s == 0) { for (float k : {-1.0f, 1.0f}) mb.addGroundedBox({k * (e * 0.5f + 0.16f), 0, e}, {e - 0.32f, h, 0.24f}, c); mb.addGroundedBox({0, 0.75f, e}, {0.7f, h - 0.75f, 0.24f}, c); for (float k : {-1.0f, 1.0f}) mb.addGroundedBox({k * 0.44f, 0, e + 0.04f}, {0.32f, h + 0.45f, 0.42f}, palette::shade(c, 0.04f)); battlements(mb, {-0.6f, h + 0.45f, e + 0.2f}, {0.6f, h + 0.45f, e + 0.2f}, c); mb.addBox({0, 0.37f, e - 0.02f}, {0.56f, 0.74f, 0.1f}, palette::hex("4A3423")); for (int i = 0; i < 5; ++i) mb.addBox({-0.22f + 0.11f * float(i), 0.37f, e + 0.05f}, {0.02f, 0.74f, 0.02f}, palette::hex("2B2D31")); mb.addBox({0, 0.03f, e + 0.42f}, {0.6f, 0.04f, 0.65f}, palette::hex("6B4C30")); }
            else mb.addGroundedBox({0, 0, e}, {e * 2, h, 0.24f}, c);
            battlements(mb, {-e, h, e + 0.08f}, {e, h, e + 0.08f}, c); mb.popMatrix(); }
        mb.addGroundedBox({0, 0, -e * 0.35f}, {e * 0.85f, 2.6f, e * 0.75f}, palette::shade(c, 0.03f)); for (int s = 0; s < 4; ++s) { const float x = e * 0.425f, z = e * 0.375f; const Vec3 q[4] = {{-x, 2.6f, z}, {x, 2.6f, z}, {x, 2.6f, -z}, {-x, 2.6f, -z}}; const Vec3 o{0, 0, -e * 0.35f}; battlements(mb, q[s] + o, q[(s + 1) % 4] + o, c); } mb.popSurface();
        for (int fl = 0; fl < 3; ++fl) for (float x : {-0.28f, 0.28f}) { mb.pushSurface(surfaces::Glass); mb.addBox({x, 0.75f + 0.7f * float(fl), -e * 0.35f + e * 0.375f + 0.005f}, {0.13f, 0.32f, 0.02f}, palette::hex("6C7A78").withAlpha(0.06f)); mb.popSurface(); } mb.addBox({0, 1.6f, -e * 0.35f + e * 0.375f + 0.015f}, {0.2f, 0.95f, 0.015f}, flag); mb.addBox({0, 1.7f, -e * 0.35f + e * 0.375f + 0.025f}, {0.1f, 0.2f, 0.012f}, palette::hex("E2C46A"));
        for (float x : {-e, e}) for (float z : {-e, e}) roundTower(mb, {x, 0, z}, 0.36f, 2.0f, c, true, flag); roundTower(mb, {e * 0.42f, 0, -e * 0.72f}, 0.26f, 3.3f, c, true, palette::hex("E2C46A")); return true;
    }
    if (id == "monastery") {
        const Color c = palette::hex("BBAF97"); ground(mb, f, palette::hex("7F9455")); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({-f.x * 0.27f, 0, 0}, {0.85f, 1.05f, f.z * 0.84f}, c); mb.addGroundedBox({f.x * 0.16f, 0, -f.z * 0.32f}, {f.x * 0.52f, 0.7f, 0.65f}, c); mb.addGroundedBox({f.x * 0.36f, 0, 0.1f}, {0.6f, 0.7f, f.z * 0.55f}, c); mb.addGroundedBox({-f.x * 0.27f, 0, f.z * 0.33f}, {0.62f, 2.0f, 0.62f}, palette::shade(c, 0.03f)); mb.popSurface();
        roof(mb, {-f.x * 0.27f, 1.05f, -0.05f}, {0.9f, 0, f.z * 0.84f}, 0.6f, kSlate, true, c); roof(mb, {f.x * 0.16f, 0.7f, -f.z * 0.32f}, {f.x * 0.54f, 0, 0.7f}, 0.4f, kClay, false, c); roof(mb, {f.x * 0.36f, 0.7f, 0.1f}, {0.65f, 0, f.z * 0.55f}, 0.4f, kClay, true, c);
        mb.pushSurface(surfaces::Tile); mb.pushMatrix(); mb.translate({-f.x * 0.27f, 2.0f, f.z * 0.33f}); mb.rotateY(45); mb.addCylinder({}, 0.5f, 0.02f, 0.85f, 4, kSlate, true); mb.popMatrix(); mb.popSurface(); mb.addBox({-f.x * 0.27f, 0.3f, f.z * 0.33f + 0.32f}, {0.28f, 0.6f, 0.03f}, palette::hex("5D3B22")); for (int s = 0; s < 4; ++s) { mb.pushMatrix(); mb.translate({-f.x * 0.27f, 1.62f, f.z * 0.33f}); mb.rotateY(float(s) * 90); mb.addBox({0, 0, 0.312f}, {0.2f, 0.34f, 0.02f}, palette::hex("2A2420")); mb.popMatrix(); }
        for (int i = 0; i < 6; ++i) { mb.pushSurface(surfaces::Glass); mb.addBox({-f.x * 0.27f - 0.43f, 0.58f, -f.z * 0.34f + 0.26f * float(i)}, {0.02f, 0.5f, 0.12f}, palette::hex("8A6F9C").withAlpha(0.06f)); mb.popSurface(); mb.addCylinder({f.x * 0.36f - 0.36f, 0, -0.35f + 0.2f * float(i)}, 0.03f, 0.026f, 0.45f, 8, palette::shade(c, 0.06f), true); }
        greenery(mb, {0.15f, 0.35f, 0.25f}, 0.26f, rng); for (int i = 0; i < 6; ++i) greenery(mb, {-0.1f + 0.12f * float(i), 0.05f, f.z * 0.40f}, 0.05f, rng); return true;
    }
    if (id == "grow_space_home") {
        ground(mb, f, palette::hex("7FA257")); mb.pushSurface(surfaces::Paint); mb.addCylinder({0, 0, -0.1f}, 0.70f, 0.74f, 0.14f, 28, kWhite, true); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({0, 0.14f, -0.1f}, {0.66f, 0.62f, 0.66f}, 12, 24, kDarkGlass.withAlpha(0.06f)); mb.popSurface(); mb.pushSurface(surfaces::Paint); for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate({0, 0.14f, -0.1f}); mb.rotateY(float(i) * 60); for (int k = 0; k < 12; ++k) { const float a = float(k) * kPi / 12, b = float(k + 1) * kPi / 12; beam(mb, {std::cos(a) * 0.67f, std::sin(a) * 0.63f, 0}, {std::cos(b) * 0.67f, std::sin(b) * 0.63f, 0}, 0.022f, kWhite); } mb.popMatrix(); } mb.popSurface(); ring(mb, {0, 0.15f, -0.1f}, 0.72f, 0.03f, kGlow); mb.addBox({0, 0.22f, 0.6f}, {0.26f, 0.44f, 0.12f}, kWhite); mb.addBox({0, 0.2f, 0.665f}, {0.17f, 0.36f, 0.01f}, kGlow); for (float e : {-0.72f, 0.72f}) greenery(mb, {e, 0.12f, 0.65f}, 0.13f, rng); return true;
    }
    if (id == "grow_space_garden") {
        // Discs of flats stacked off-centre, a garden on every ledge.
        ground(mb, f, palette::hex("7FA257")); const int n = 9; float y = 0.0f; mb.pushSurface(surfaces::Paint); mb.addCylinder({}, 0.34f, 0.30f, float(n) * 0.92f, 20, palette::hex("C9D2D6"), true); mb.popSurface();
        for (int i = 0; i < n; ++i) { const float a = float(i) * 0.75f, r = (1.22f - 0.05f * float(i)) * f.x / 2.86f; const Vec3 c{std::cos(a) * 0.16f, y + 0.3f, std::sin(a) * 0.16f}; mb.pushSurface(surfaces::Paint); mb.addCylinder(c, r * 0.9f, r, 0.10f, 30, kWhite, true); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addCylinder(c + Vec3{0, 0.10f, 0}, r * 0.84f, r * 0.84f, 0.50f, 30, kDarkGlass.withAlpha(0.06f), false); mb.popSurface(); mb.pushSurface(surfaces::Paint); mb.addCylinder(c + Vec3{0, 0.60f, 0}, r * 0.88f, r * 0.86f, 0.05f, 30, kWhite, true); mb.popSurface(); if (i % 3 == 1) ring(mb, c + Vec3{0, 0.05f, 0}, r * 0.985f, 0.03f, kGlow, 34);
            for (int k = 0; k < 7; ++k) { const float b = a + (float(k) - 3) * 0.32f; greenery(mb, c + Vec3{std::cos(b) * r * 0.9f, 0.14f, std::sin(b) * r * 0.9f}, 0.10f, rng); } y += 0.90f; }
        mb.addCylinder({0, y + 0.1f, 0}, 0.03f, 0.01f, 0.9f, 8, kWhite, true); mb.addFacetedSphere({0, y + 1.0f, 0}, Vec3{0.05f}, 6, 8, kGlow); return true;
    }
    if (id == "grow_space_shop") {
        ground(mb, f, palette::hex("C8CDD0"), surfaces::Paving); const float w = f.x * 0.42f; mb.pushSurface(surfaces::Paint); for (int i = 0; i < 9; ++i) { const float a = kPi * float(i) / 9, b = kPi * float(i + 1) / 9; const Vec3 p{std::cos(a) * w, std::sin(a) * 1.0f, 0}, q{std::cos(b) * w, std::sin(b) * 1.0f, 0}; const Vec3 zb{0, 0, -f.z * 0.42f}, zf{0, 0, f.z * 0.28f}; mb.addQuad(p + zb, q + zb, q + zf, p + zf, kWhite); mb.addQuad(p + zf, q + zf, q + zb, p + zb, kWhite); mb.addTriangle(Vec3{0, 0, 0} + zb, q + zb, p + zb, palette::shade(kWhite, -0.08f)); } mb.popSurface();
        mb.pushSurface(surfaces::Glass); for (int i = 0; i < 9; ++i) { const float a = kPi * float(i) / 9, b = kPi * float(i + 1) / 9, z = f.z * 0.24f; mb.addTriangle({0, 0, z}, {std::cos(a) * w * 0.98f, std::sin(a) * 0.98f, z}, {std::cos(b) * w * 0.98f, std::sin(b) * 0.98f, z}, kDarkGlass.withAlpha(0.06f)); } mb.popSurface(); const Color pinks[] = {palette::hex("FF5FA8").withAlpha(0), kGlow, palette::hex("FFD35A").withAlpha(0)}; const Color g = pinks[rng.range(0, 3)]; ring(mb, {0, 1.35f, 0.1f}, 0.32f, 0.035f, g, 20); mb.addBox({0, 1.35f, 0.1f}, {0.34f, 0.07f, 0.03f}, g); mb.addCylinder({0, 0.98f, 0.1f}, 0.02f, 0.02f, 0.3f, 6, kWhite, false); return true;
    }
    if (id == "grow_space_spire") {
        ground(mb, f, palette::hex("C8CDD0"), surfaces::Paving); const float h = 11.5f, r = f.x * 0.36f; const int rows = 22, n = 6; for (int i = 0; i < rows; ++i) { const float u = float(i) / rows, v = float(i + 1) / rows, a = u * 100, b = v * 100, ra = r * (1 - 0.62f * u * u), rb = r * (1 - 0.62f * v * v); for (int k = 0; k < n; ++k) { const auto P = [&](float t, float rr, float y, int q) { const float w = (float(q) * 360.0f / n + t) * kDeg2Rad; return Vec3{std::cos(w) * rr, y, std::sin(w) * rr}; }; const Vec3 p0 = P(a, ra, u * h, k), p1 = P(a, ra, u * h, k + 1), q0 = P(b, rb, v * h, k), q1 = P(b, rb, v * h, k + 1); mb.pushSurface(surfaces::Glass); for (int w = 0; w < 3; ++w) for (int g = 0; g < 2; ++g) { const float s0 = float(w) / 3, s1 = float(w + 1) / 3, t0 = float(g) / 2, t1 = float(g + 1) / 2; const auto Q = [&](float s, float t) { return lerp(lerp(p0, p1, s), lerp(q0, q1, s), t); }; mb.addQuad(Q(s1, t0), Q(s0, t0), Q(s0, t1), Q(s1, t1), palette::hex("4F86A6").withAlpha(rng.chance(0.38f) ? 0.06f : 1.0f)); } mb.popSurface(); beam(mb, p0, q0, 0.035f, kWhite); } if (i % 7 == 6) ring(mb, {0, v * h, 0}, rb * 1.25f, 0.05f, kGlow, 34); }
        mb.addCylinder({0, h - 0.05f, 0}, r * 0.38f, 0.02f, 1.7f, 12, kWhite, true); mb.addFacetedSphere({0, h + 1.65f, 0}, Vec3{0.06f}, 6, 8, kGlow); mb.pushSurface(surfaces::Paint); mb.addCylinder({}, r * 1.15f, r * 1.1f, 0.22f, 30, kWhite, true); mb.popSurface(); return true;
    }
    if (id == "grow_space_works") {
        ground(mb, f, palette::hex("9FA4A6"), surfaces::Paving); mb.pushSurface(surfaces::Paint); mb.addChamferedBox({-0.2f, 0, -0.25f}, {f.x * 0.76f, 0.95f, f.z * 0.62f}, 0.12f, kWhite); mb.popSurface(); mb.addBox({-0.2f, 0.62f, -0.25f + f.z * 0.31f + 0.005f}, {f.x * 0.6f, 0.05f, 0.02f}, palette::hex("FF9A3D").withAlpha(0)); mb.addBox({-0.55f, 0.24f, -0.25f + f.z * 0.31f + 0.005f}, {0.5f, 0.46f, 0.02f}, palette::hex("3C4349")); for (int i = 0; i < 3; ++i) { mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({-0.95f + 0.75f * float(i), 0.92f, -0.3f}, {0.26f, 0.2f, 0.26f}, 7, 16, kDarkGlass.withAlpha(0.06f)); mb.popSurface(); }
        mb.addCylinder({f.x * 0.36f, 0, f.z * 0.32f}, 0.16f, 0.13f, 0.14f, 12, palette::hex("FF9A3D"), true); beam(mb, {f.x * 0.36f, 0.14f, f.z * 0.32f}, {f.x * 0.28f, 0.75f, f.z * 0.32f}, 0.05f, palette::hex("FF9A3D")); beam(mb, {f.x * 0.28f, 0.75f, f.z * 0.32f}, {f.x * 0.05f, 0.5f, f.z * 0.36f}, 0.04f, palette::hex("FF9A3D")); for (int i = 0; i < 4; ++i) mb.addGroundedBox({-f.x * 0.1f + 0.24f * float(i % 2), 0.2f * float(i / 2), f.z * 0.36f}, {0.2f, 0.19f, 0.2f}, palette::hex("6FB7CF")); return true;
    }
    if (id == "power_fusion") {
        ground(mb, f, palette::hex("9FA4A6"), surfaces::Paving); mb.pushSurface(surfaces::Paint); mb.addCylinder({}, 1.55f, 1.45f, 0.3f, 34, kWhite, true); mb.popSurface(); ring(mb, {0, 0.95f, 0}, 1.05f, 0.42f, kGlow, 40); for (int i = 0; i < 14; ++i) { const float a = float(i) * kTwoPi / 14; mb.pushMatrix(); mb.translate({std::cos(a) * 1.05f, 0.95f, std::sin(a) * 1.05f}); mb.rotateY(-a * kRad2Deg); mb.pushSurface(surfaces::Metal); mb.addBox({0.32f, 0, 0}, {0.1f, 0.85f, 0.2f}, palette::hex("B9774A")); mb.addBox({-0.32f, 0, 0}, {0.1f, 0.85f, 0.2f}, palette::hex("B9774A")); for (float y : {-0.38f, 0.38f}) mb.addBox({0, y, 0}, {0.7f, 0.1f, 0.2f}, palette::hex("B9774A")); mb.popSurface(); mb.popMatrix(); }
        mb.pushSurface(surfaces::Metal); mb.addCylinder({0, 0.3f, 0}, 0.3f, 0.24f, 1.7f, 18, palette::hex("AEB6BC"), true); mb.popSurface(); mb.addFacetedSphere({0, 2.1f, 0}, Vec3{0.16f}, 8, 12, kGlow); for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) { mb.pushSurface(surfaces::Paint); mb.addChamferedBox({x * f.x * 0.39f, 0, z * f.z * 0.39f}, {0.6f, 0.7f, 0.6f}, 0.08f, kWhite); mb.popSurface(); beam(mb, {x * f.x * 0.34f, 0.5f, z * f.z * 0.34f}, {x * 0.8f, 0.4f, z * 0.8f}, 0.06f, palette::hex("8E969C")); } return true;
    }
    return false;
}

float height(const std::string& id) {
    if (id == "grow_stone_hut" || id == "grow_stone_barter" || id == "grow_stone_flint" || id == "well" || id == "healer_hut" || id == "painted_cave" || id == "grow_space_home") return 1.3f;
    if (id == "grow_stone_longhouse" || id == "stone_circle" || id == "grow_med_smithy" || id == "grow_med_cottage" || id == "grow_space_shop" || id == "grow_space_works") return 1.6f;
    if (id == "big_fire") return 0.6f;
    if (id == "watch_post" || id == "grow_med_townhouse" || id == "grow_med_shop" || id == "med_inn" || id == "monastery" || id == "power_fusion") return 2.7f;
    if (id == "castle") return 4.4f;
    if (id == "barrow") return 0.6f; if (id == "cemetery" || id == "cemetery_large") return 1.2f; if (id == "crematorium") return 1.6f;
    if (id == "grow_space_garden") return 9.3f;
    if (id == "grow_space_spire") return 13.2f;
    return 0.0f;
}

} // namespace cityscape::agemesh
