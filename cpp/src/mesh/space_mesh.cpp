#include "mesh/space_mesh.h"
#include "mesh/landmarks.h"

#include <algorithm>
#include <cmath>

namespace cityscape::spacemesh {
namespace {
const Color kWhite = palette::hex("EEF0F1"), kBlack = palette::hex("1B1D21"), kSteel = palette::hex("8B9399"), kConcrete = palette::hex("A9A79E"), kBlue = palette::hex("1C4E8A");
void drum(MeshBuilder& mb, const Vec3& at, float r0, float r1, float h, const Color& c, bool top = false) { mb.addCylinder(at, r0, r1, h, 24, c, top, false); }
void slab(MeshBuilder& mb, const Vec3& at, float w, float d, const Color& c) { mb.pushSurface(surfaces::OldConcrete); mb.addFlatQuad(at, w, d, c); mb.popSurface(); }
void strut(MeshBuilder& mb, const Vec3& a, const Vec3& b, float t, const Color& c) {
    const Vec3 d = b - a; const float len = d.length();
    mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg); mb.addGroundedBox(Vec3{}, {t, len, t}, c); mb.popMatrix();
}
void lattice(MeshBuilder& mb, const Vec3& at, float w, float h, float step, const Color& c) {
    const float e = w * 0.5f;
    for (float x : {-e, e}) for (float z : {-e, e}) mb.addGroundedBox(at + Vec3{x, 0, z}, {0.035f, h, 0.035f}, c);
    for (float y = 0; y < h - 0.01f; y += step) {
        const float up = std::min(step, h - y);
        for (float s : {-e, e}) { strut(mb, at + Vec3{-e, y, s}, at + Vec3{e, y + up, s}, 0.016f, c); strut(mb, at + Vec3{s, y, e}, at + Vec3{s, y + up, -e}, 0.016f, c); mb.addBox(at + Vec3{0, y + up, s}, {w, 0.02f, 0.02f}, c); mb.addBox(at + Vec3{s, y + up, 0}, {0.02f, 0.02f, w}, c); }
    }
}
void dish(MeshBuilder& mb, const Vec3& at, float r, float turn) {
    mb.addCylinder(at, r * 0.18f, r * 0.13f, r * 0.9f, 10, kSteel, true);
    mb.pushMatrix(); mb.translate(at + Vec3{0, r * 1.1f, 0}); mb.rotateY(turn); mb.rotateX(48.0f);
    mb.addCylinder(Vec3{}, r * 0.16f, r, r * 0.42f, 20, kWhite, false, true); mb.addCylinder({0, r * 0.41f, 0}, r * 0.98f, r * 0.2f, 0.004f, 20, palette::hex("CFD4D7"), true); strut(mb, {0, r * 0.1f, 0}, {0, r * 0.95f, 0}, 0.018f, kSteel); mb.addFacetedSphere({0, r * 0.95f, 0}, Vec3{r * 0.07f}, 5, 8, kSteel);
    mb.popMatrix();
}
}

void booster(MeshBuilder& mb, bool legs) {
    constexpr float r = kRadius, h = kBooster;
    mb.pushSurface(surfaces::Paint);
    drum(mb, {0, 0.12f, 0}, r, r, h - 0.46f, kWhite); drum(mb, {0, h - 0.34f, 0}, r * 1.01f, r * 1.01f, 0.34f, kBlack, true);
    // Soot rises from the engines: it has flown before.
    for (int i = 0; i < 6; ++i) drum(mb, {0, 0.12f + 0.17f * float(i), 0}, r * 1.004f, r * 1.004f, 0.172f, lerp(palette::hex("6B6A69"), kWhite, float(i) / 6.0f));
    drum(mb, {0, 0.06f, 0}, r * 0.98f, r * 1.03f, 0.09f, kBlack);
    mb.addCylinder({0, 0.059f, 0}, 0.001f, r * 0.98f, 0.002f, 20, kBlack, false);
    for (int i = 0; i < 9; ++i) { const float a = float(i) / 8.0f * kTwoPi, q = i == 8 ? 0.0f : r * 0.66f; mb.addCylinder({std::cos(a) * q, 0.0f, std::sin(a) * q}, 0.028f, 0.016f, 0.07f, 10, palette::hex("4C4642"), false); }
    for (int i = 0; i < 4; ++i) {
        const float a = (float(i) + 0.5f) * kPi * 0.5f; const Vec3 o{std::cos(a), 0, std::sin(a)}, s{-o.z, 0, o.x};
        // Grid fins, out flat; legs folded up the side or braced wide.
        for (int k = 0; k < 4; ++k) { mb.addBox(o * (r + 0.03f + 0.03f * float(k)) + Vec3{0, h - 0.42f, 0}, {std::fabs(s.x) * 0.12f + 0.008f, 0.035f, std::fabs(s.z) * 0.12f + 0.008f}, palette::hex("5B6167")); }
        strut(mb, o * r + Vec3{0, h - 0.42f, 0}, o * (r + 0.13f) + Vec3{0, h - 0.42f, 0}, 0.012f, palette::hex("5B6167"));
        if (legs) { const Vec3 hip = o * r + Vec3{0, 0.2f, 0}, foot = o * (r + 0.36f) + Vec3{0, 0.005f, 0}; strut(mb, hip, foot, 0.035f, kBlack); strut(mb, o * r + Vec3{0, 0.72f, 0}, lerp(hip, foot, 0.8f), 0.02f, kSteel); mb.addCylinder(foot, 0.045f, 0.045f, 0.012f, 10, kBlack, true); }
        else mb.addBox(o * (r + 0.008f) + Vec3{0, 0.45f, 0}, {std::fabs(s.x) * 0.075f + 0.02f, 0.58f, std::fabs(s.z) * 0.075f + 0.02f}, kBlack);
    }
    // The maker's name, up the side, one letter to a block.
    for (int i = 0; i < 9; ++i) mb.addBox({0, h * 0.42f + 0.085f * float(i), r + 0.002f}, {0.06f, i % 3 == 2 ? 0.02f : 0.055f, 0.006f}, kBlue);
    mb.popSurface();
}

void upperStage(MeshBuilder& mb) {
    constexpr float r = kRadius;
    mb.pushSurface(surfaces::Paint);
    mb.addCylinder({0, -0.13f, 0}, 0.075f, 0.022f, 0.15f, 16, palette::hex("6A5E55"), false);
    drum(mb, {0, 0, 0}, r, r, 0.72f, kWhite); drum(mb, {0, 0.7f, 0}, r * 1.01f, r * 1.01f, 0.03f, kBlack);
    // The fairing, round-nosed and a little fatter than the rocket.
    const float ys[] = {0.72f, 0.82f, 1.32f, 1.5f, 1.64f, 1.72f, 1.75f}, rs[] = {1.0f, 1.3f, 1.3f, 1.1f, 0.72f, 0.32f, 0.02f};
    for (int i = 0; i < 6; ++i) drum(mb, {0, ys[i], 0}, r * rs[i], r * rs[i + 1], ys[i + 1] - ys[i], kWhite);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * r * 1.3f, 1.07f, 0}, {0.004f, 0.5f, 0.008f}, kSteel);
    mb.addFacetedSphere({0, 1.08f, r * 1.29f}, {0.075f, 0.075f, 0.006f}, 5, 14, kBlue); mb.addBox({0, 1.08f, r * 1.29f + 0.007f}, {0.11f, 0.012f, 0.003f}, kWhite);
    mb.popSurface();
}

Vec3 launchPad(const Vec3& f) { return {f.x * 0.27f, 0.36f, -f.z * 0.24f}; }
Vec3 landingPad(const Vec3& f, int which) { return {-f.x * (which ? 0.37f : 0.12f), 0.05f, -f.z * 0.34f}; }

void centre(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.022f, 0}, f.x, f.z, palette::hex("7A8A52")); mb.popSurface();
    const Vec3 pad = launchPad(f);
    // The pad: a raised mound with a flame trench cut through it.
    slab(mb, {pad.x, 0.03f, pad.z}, 4.6f, 4.4f, kConcrete);
    for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({pad.x + e * 0.72f, 0, pad.z}, {0.92f, 0.3f, 2.0f}, palette::shade(kConcrete, 0.06f));
    mb.addGroundedBox({pad.x, 0, pad.z + 0.55f}, {0.54f, 0.3f, 0.9f}, palette::shade(kConcrete, 0.06f)); mb.addFlatQuad({pad.x, 0.034f, pad.z - 0.7f}, 0.52f, 1.6f, palette::hex("3B3532"));
    mb.pushMatrix(); mb.translate({pad.x, 0.15f, pad.z}); mb.rotateX(38.0f); mb.addBox(Vec3{}, {0.5f, 0.03f, 0.5f}, palette::hex("5A504A")); mb.popMatrix();
    mb.addCylinder({pad.x, 0.29f, pad.z}, 0.26f, 0.24f, 0.06f, 20, kSteel, false); for (int i = 0; i < 4; ++i) { const float a = (float(i) + 0.5f) * kPi * 0.5f; mb.addGroundedBox({pad.x + std::cos(a) * 0.2f, 0.33f, pad.z + std::sin(a) * 0.2f}, {0.05f, 0.09f, 0.05f}, palette::hex("D8A92E")); }
    // The tower, its crew arm and fuel lines, and two lightning masts.
    const Vec3 tower{pad.x + 0.62f, 0.3f, pad.z}; lattice(mb, tower, 0.42f, 5.2f, 0.52f, palette::hex("A33B30")); mb.addBox(tower + Vec3{0, 5.22f, 0}, {0.5f, 0.05f, 0.5f}, kSteel); mb.addCylinder(tower + Vec3{0, 5.24f, 0}, 0.018f, 0.006f, 0.9f, 6, kSteel, true);
    mb.addBox(tower + Vec3{-0.3f, 3.9f, 0.1f}, {0.42f, 0.16f, 0.12f}, kWhite); mb.addBox(tower + Vec3{-0.26f, 2.4f, -0.08f}, {0.3f, 0.05f, 0.05f}, kSteel); mb.addBox(tower + Vec3{-0.26f, 1.1f, -0.08f}, {0.3f, 0.05f, 0.05f}, kSteel);
    mb.pushSurface(surfaces::Lamp); for (int i = 1; i < 5; ++i) mb.addBox(tower + Vec3{-0.23f, float(i) * 1.05f, 0.2f}, {0.06f, 0.05f, 0.05f}, palette::hex("F6F2DC")); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { const Vec3 m{pad.x + e * 1.9f, 0, pad.z + 1.5f * e}; mb.addCylinder(m, 0.05f, 0.02f, 5.6f, 8, kSteel, true); mb.addCylinder(m + Vec3{0, 5.6f, 0}, 0.012f, 0.004f, 0.6f, 5, kWhite, true); }
    // Tanks of fuel and oxygen, frosted, with pipes to the pad.
    for (int i = 0; i < 3; ++i) { const Vec3 s{pad.x + 1.95f, 0, pad.z - 1.55f + 0.95f * float(i)}; for (int k = 0; k < 4; ++k) { const float a = float(k) * kPi * 0.5f + 0.7f; mb.addCylinder(s + Vec3{std::cos(a) * 0.24f, 0, std::sin(a) * 0.24f}, 0.022f, 0.022f, 0.42f, 6, kSteel, false); } mb.addFacetedSphere(s + Vec3{0, 0.62f, 0}, Vec3{0.36f}, 10, 18, kWhite); }
    mb.addBox({pad.x + 1.28f, 0.12f, pad.z - 0.6f}, {1.1f, 0.05f, 0.05f}, palette::hex("D8DDE0")); mb.addBox({pad.x + 1.28f, 0.12f, pad.z - 0.5f}, {1.1f, 0.04f, 0.04f}, palette::hex("D8A92E"));
    // Landing pads, ringed and lettered.
    for (int i = 0; i < 2; ++i) {
        const Vec3 p = landingPad(f, i);
        mb.pushSurface(surfaces::OldConcrete); mb.addCylinder({p.x, 0.02f, p.z}, 1.45f, 1.45f, 0.012f, 40, palette::hex("7D7C77"), true); mb.popSurface();
        mb.addCylinder({p.x, 0.032f, p.z}, 1.2f, 1.2f, 0.004f, 40, kWhite, true); mb.addCylinder({p.x, 0.036f, p.z}, 1.13f, 1.13f, 0.005f, 40, palette::hex("6B6A66"), true); mb.addCylinder({p.x, 0.041f, p.z}, 0.52f, 0.52f, 0.004f, 32, palette::hex("D8A92E"), true); mb.addCylinder({p.x, 0.045f, p.z}, 0.45f, 0.45f, 0.004f, 32, palette::hex("6B6A66"), true);
        for (float turn : {42.0f, -42.0f}) { mb.pushMatrix(); mb.translate({p.x, 0.052f, p.z}); mb.rotateY(turn); mb.addFlatQuad(Vec3{}, 0.09f, 0.62f, kWhite); mb.popMatrix(); }
    }
    // The assembly building, with doors the height of a rocket and the flag
    // down its side, and the crawlerway from there to the pad.
    const Vec3 hall{f.x * 0.27f, 0, f.z * 0.24f};
    slab(mb, {pad.x, 0.029f, (pad.z + hall.z) * 0.5f}, 0.95f, hall.z - pad.z, palette::hex("9A8F78")); slab(mb, {hall.x, 0.03f, hall.z}, 4.4f, 3.4f, kConcrete);
    mb.addGroundedBox(hall, {2.5f, 5.0f, 2.1f}, palette::hex("D9DBDA")); mb.addGroundedBox(hall + Vec3{-1.7f, 0, 0.1f}, {0.95f, 2.3f, 1.8f}, palette::hex("CDD0D0")); mb.addGroundedBox(hall + Vec3{1.65f, 0, 0.2f}, {0.85f, 1.6f, 1.5f}, palette::hex("CDD0D0"));
    mb.addBox(hall + Vec3{0, 5.04f, 0}, {2.58f, 0.1f, 2.18f}, palette::hex("5E666C")); for (int i = 0; i < 4; ++i) mb.addGroundedBox(hall + Vec3{-0.8f + 0.52f * float(i), 5.08f, -0.3f}, {0.34f, 0.18f, 0.5f}, kSteel);
    for (int i = 0; i < 2; ++i) { const float x = -0.58f + 1.16f * float(i); mb.addBox(hall + Vec3{x, 2.15f, -1.06f}, {0.86f, 4.2f, 0.04f}, palette::hex("4B545C")); for (int k = 0; k < 11; ++k) mb.addBox(hall + Vec3{x, 0.24f + 0.38f * float(k), -1.085f}, {0.84f, 0.025f, 0.02f}, palette::hex("6B757D")); }
    for (float x : {-1.0f, 0.0f, 1.0f}) mb.addBox(hall + Vec3{x * 1.22f, 2.5f, 1.055f}, {0.07f, 5.0f, 0.03f}, palette::hex("B4B9BB"));
    mb.addFacetedSphere(hall + Vec3{0.45f, 3.6f, 1.06f}, {0.62f, 0.62f, 0.03f}, 8, 28, kBlue); mb.addBox(hall + Vec3{0.45f, 3.6f, 1.1f}, {1.1f, 0.07f, 0.02f}, kWhite); mb.addFacetedSphere(hall + Vec3{0.62f, 3.8f, 1.09f}, {0.1f, 0.1f, 0.02f}, 5, 12, kWhite);
    // The engineering complex: labs and workshops, clean rooms, and mission
    // control with its dishes listening.
    slab(mb, {-f.x * 0.2f, 0.03f, f.z * 0.2f}, f.x * 0.56f, f.z * 0.44f, palette::hex("8D8D88"));
    buildingmesh::parts::glassBlock(mb, {-f.x * 0.36f, 0, f.z * 0.12f}, {2.4f, 1.35f, 1.4f}, palette::GlassDay, kWhite); mb.addBox({-f.x * 0.36f, 1.42f, f.z * 0.12f}, {2.7f, 0.1f, 1.7f}, kWhite);
    buildingmesh::parts::block(mb, {-f.x * 0.36f, 0, f.z * 0.33f}, {2.6f, 2.1f, 1.2f}, 2, palette::hex("C9C5B8"), 1.9f, true);
    for (int i = 0; i < 3; ++i) {                          // workshops under curved roofs, a stage in each doorway
        const Vec3 w{-f.x * 0.15f + 1.35f * float(i) - 0.5f, 0, f.z * 0.14f};
        for (float e : {-0.58f, 0.58f}) mb.addGroundedBox(w + Vec3{e, 0, 0}, {0.06f, 0.75f, 2.1f}, palette::hex("AEB6BB")); mb.addGroundedBox(w + Vec3{0, 0, 1.03f}, {1.2f, 1.05f, 0.05f}, palette::hex("AEB6BB"));
        for (int k = 0; k < 10; ++k) { const float a = kPi * (float(k) + 0.5f) / 10.0f; mb.pushMatrix(); mb.translate(w + Vec3{std::cos(a) * 0.6f, 0.75f + std::sin(a) * 0.36f, 0}); mb.rotateZ(std::atan2(std::cos(a) * 0.36f, -std::sin(a) * 0.6f) * kRad2Deg); mb.addBox(Vec3{}, {0.2f, 0.03f, 2.14f}, palette::tint(kSteel, 0.25f)); mb.popMatrix(); }
        mb.pushMatrix(); mb.translate(w + Vec3{0, 0.32f, -1.35f}); mb.rotateX(90.0f); mb.scale(0.72f); if (i == 1) upperStage(mb); else booster(mb, false); mb.popMatrix();
        for (float z : {-0.8f, 0.3f}) mb.addGroundedBox(w + Vec3{0, 0.03f, z}, {0.34f, 0.18f, 0.12f}, palette::hex("D8A92E"));
    }
    dish(mb, {-f.x * 0.44f, 0.03f, -f.z * 0.05f}, 0.62f, 30.0f); dish(mb, {-f.x * 0.33f, 0.03f, -f.z * 0.04f}, 0.42f, 80.0f); dish(mb, {-f.x * 0.36f, 2.2f, f.z * 0.33f}, 0.3f, -40.0f);
    // Rocket garden by the gate, and a satellite on a plinth.
    for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate({-f.x * 0.1f + 0.75f * float(i), 0.03f, f.z * 0.42f}); mb.scale(0.36f + 0.1f * float(i)); booster(mb, i == 2); if (i < 2) { mb.translate({0, kBooster, 0}); upperStage(mb); } mb.popMatrix(); }
    const Vec3 sat{f.x * 0.08f, 0, f.z * 0.42f}; mb.addGroundedBox(sat, {0.3f, 0.3f, 0.3f}, kConcrete); mb.addBox(sat + Vec3{0, 0.52f, 0}, {0.2f, 0.26f, 0.2f}, palette::hex("D9B04A")); for (float e : {-1.0f, 1.0f}) { mb.addBox(sat + Vec3{e * 0.38f, 0.52f, 0}, {0.48f, 0.2f, 0.012f}, palette::hex("23406E")); for (int k = 0; k < 4; ++k) mb.addBox(sat + Vec3{e * (0.2f + 0.12f * float(k)), 0.52f, 0.008f}, {0.008f, 0.2f, 0.004f}, kSteel); }
    for (int i = 0; i < 5; ++i) mb.addGroundedBox({f.x * (0.2f + 0.02f * float(i)) + 0.24f * float(i), 0.03f, f.z * 0.44f}, {0.2f, 0.3f + 0.1f * float(rng.range(0, 2)), 0.2f}, palette::jitter(palette::hex("8E979D"), rng, 0.08f));
    const float x = f.x * 0.5f - 0.03f, z = f.z * 0.5f - 0.03f; const Color wire = palette::hex("7B8288");
    const auto fence = [&](const Vec3& a, const Vec3& b) { const Vec3 run = b - a; const float len = run.length(); const int n = std::max(1, int(len / 0.45f)); for (int i = 0; i <= n; ++i) mb.addGroundedBox(a + run * (float(i) / float(n)), {0.018f, 0.32f, 0.018f}, wire); for (float y : {0.1f, 0.2f, 0.3f}) mb.addBox((a + b) * 0.5f + Vec3{0, y, 0}, {std::fabs(run.x) + 0.01f, 0.008f, std::fabs(run.z) + 0.01f}, wire); };
    fence({-x, 0, -z}, {x, 0, -z}); fence({-x, 0, -z}, {-x, 0, z}); fence({x, 0, -z}, {x, 0, z}); fence({-x, 0, z}, {-0.6f, 0, z}); fence({0.6f, 0, z}, {x, 0, z});
}

} // namespace cityscape::spacemesh
