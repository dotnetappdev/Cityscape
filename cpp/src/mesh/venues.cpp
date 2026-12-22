#include "mesh/funfair_mesh.h"
#include "mesh/venues.h"
#include "mesh/citizen_mesh.h"
#include "mesh/nature.h"

#include <algorithm>
#include <cmath>

namespace cityscape::venues {
namespace {

const Color kTurf = palette::hex("4C7A35"), kTurf2 = palette::hex("5B8B40"), kLine = palette::hex("F1F1EA"), kSteel = palette::hex("8B9298");
const Color kClay = palette::hex("A9693F"), kGlass = palette::GlassDay;

// Paint on the ground. Each layer sits a hair above the last.
void pad(MeshBuilder& mb, float x, float z, float w, float d, const Color& c, int layer) {
    mb.addFlatQuad({x, 0.03f + 0.006f * float(layer), z}, w, d, c);
}
void frame(MeshBuilder& mb, float x, float z, float w, float d, float t, const Color& c, int layer) {
    pad(mb, x, z - d * 0.5f, w + t, t, c, layer); pad(mb, x, z + d * 0.5f, w + t, t, c, layer);
    pad(mb, x - w * 0.5f, z, t, d, c, layer);     pad(mb, x + w * 0.5f, z, t, d, c, layer);
}
void arc(MeshBuilder& mb, float x, float z, float r0, float r1, float a0, float a1, const Color& c, int layer) {
    const int n = std::max(4, int(std::fabs(a1 - a0) * 9.0f));
    const float y = 0.03f + 0.006f * float(layer);
    for (int i = 0; i < n; ++i) {
        const float p = lerpf(a0, a1, float(i) / float(n)), q = lerpf(a0, a1, float(i + 1) / float(n));
        const Vec3 a{x + std::cos(p) * r0, y, z + std::sin(p) * r0}, b{x + std::cos(p) * r1, y, z + std::sin(p) * r1};
        const Vec3 d{x + std::cos(q) * r1, y, z + std::sin(q) * r1}, e{x + std::cos(q) * r0, y, z + std::sin(q) * r0};
        if (r0 < 1e-3f) mb.addTriangle(a, d, b, c); else mb.addQuad(e, d, b, a, c);
    }
}
void mown(MeshBuilder& mb, float w, float d, int stripes) {
    mb.pushSurface(surfaces::Ground);
    for (int i = 0; i < stripes; ++i)
        pad(mb, -w * 0.5f + w * (float(i) + 0.5f) / float(stripes), 0.0f, w / float(stripes) + 0.004f, d, i % 2 ? kTurf : kTurf2, 0);
    mb.popSurface();
}

// Filled in with every seat while somebody is asking where they are.
thread_local std::vector<Seat>* counting = nullptr;

// Raked seating that looks towards +Z.
void stand(MeshBuilder& mb, Rng& rng, const Vec3& at, float facing, float length, int rows, const Color& seat, bool roof) {
    constexpr float deep = 0.15f, tall = 0.105f;
    (void)rng;
    mb.pushMatrix();
    mb.translate(at);
    mb.rotateY(facing);
    for (int r = 0; r < rows; ++r) {
        const float z = -deep * (float(r) + 0.5f), top = 0.16f + tall * float(r);
        mb.pushSurface(surfaces::Stone);
        mb.addGroundedBox({0.0f, 0.0f, z}, {length, top, deep}, palette::hex("A9A69D"));
        mb.popSurface();
        mb.addBox({0.0f, top + 0.018f, z - 0.03f}, {length * 0.985f, 0.036f, 0.055f}, seat);
        if (counting) { const float a = facing * kDeg2Rad; for (float x = -length * 0.48f; x < length * 0.48f; x += 0.105f) { const Vec3 p{x, top + 0.036f, z - 0.035f}; counting->push_back({at + Vec3{p.x * std::cos(a) + p.z * std::sin(a), p.y, -p.x * std::sin(a) + p.z * std::cos(a)}, facing}); } }
    }
    const float back = -deep * float(rows), h = 0.16f + tall * float(rows);
    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox({0.0f, 0.0f, back - 0.05f}, {length, h + 0.2f, 0.1f}, palette::hex("B8B4AA"));
    mb.popSurface();
    // Stairs up through the seats.
    for (float x = -length * 0.5f + 1.0f; x < length * 0.5f - 0.5f; x += 1.4f)
        for (int r = 0; r < rows; ++r) mb.addBox({x, 0.18f + tall * float(r), -deep * (float(r) + 0.5f)}, {0.1f, 0.05f, deep}, palette::hex("CFCBC0"));
    if (roof) {
        for (float x = -length * 0.5f + 0.2f; x <= length * 0.5f; x += (length - 0.4f) / std::max(1.0f, std::floor(length / 1.3f)))
            mb.addGroundedBox({x, 0.0f, back - 0.14f}, {0.07f, h + 0.95f, 0.07f}, kSteel);
        const float z0 = back - 0.2f, z1 = back * 0.22f, y0 = h + 0.95f, y1 = h + 1.08f;
        mb.pushSurface(surfaces::Metal);
        mb.addQuad({-length * 0.5f, y0, z0}, {-length * 0.5f, y1, z1}, {length * 0.5f, y1, z1}, {length * 0.5f, y0, z0}, palette::hex("E3E6E8"));
        mb.addQuad({length * 0.5f, y0 - 0.04f, z0}, {length * 0.5f, y1 - 0.04f, z1}, {-length * 0.5f, y1 - 0.04f, z1}, {-length * 0.5f, y0 - 0.04f, z0}, palette::hex("9BA2A8"));
        mb.popSurface();
        mb.addBox({0.0f, y1 - 0.02f, z1}, {length, 0.07f, 0.03f}, seat);
    }
    mb.popMatrix();
}

void floodlight(MeshBuilder& mb, float x, float z, float height, float facing) {
    mb.pushMatrix();
    mb.translate({x, 0.0f, z});
    mb.rotateY(facing);
    mb.addCylinder(Vec3{}, 0.06f, 0.035f, height, 8, kSteel, false);
    mb.addBox({0.0f, height, 0.03f}, {0.62f, 0.34f, 0.05f}, palette::hex("555B61"));
    mb.pushSurface(surfaces::Lamp);
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 4; ++c) mb.addBox({-0.22f + float(c) * 0.147f, height - 0.08f + float(r) * 0.16f, 0.065f}, {0.11f, 0.11f, 0.02f}, palette::hex("F4F0DC"));
    mb.popSurface();
    mb.popMatrix();
}

void fence(MeshBuilder& mb, float w, float d, float height, const Color& c) {
    auto side = [&](float x0, float z0, float x1, float z1) {
        const float len = std::max(std::fabs(x1 - x0), std::fabs(z1 - z0));
        const int n = std::max(2, int(len / 0.45f));
        for (int i = 0; i <= n; ++i)
            mb.addGroundedBox({lerpf(x0, x1, float(i) / float(n)), 0.0f, lerpf(z0, z1, float(i) / float(n))}, {0.022f, height, 0.022f}, c);
        for (float y : {height, height * 0.5f, 0.06f})
            mb.addBox({(x0 + x1) * 0.5f, y, (z0 + z1) * 0.5f}, {std::fabs(x1 - x0) + 0.02f, 0.014f, std::fabs(z1 - z0) + 0.02f}, c);
    };
    side(-w / 2, -d / 2, w / 2, -d / 2); side(-w / 2, d / 2, w / 2, d / 2);
    side(-w / 2, -d / 2, -w / 2, d / 2); side(w / 2, -d / 2, w / 2, d / 2);
}

void pavilion(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& wall, const Color& roof) {
    mb.pushSurface(surfaces::Brick);
    mb.addGroundedBox(at, size, wall);
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    mb.addBox({at.x, size.y * 0.55f, at.z + size.z * 0.5f}, {size.x * 0.8f, size.y * 0.42f, 0.02f}, kGlass.withAlpha(0.06f));
    mb.popSurface();
    mb.addBox({at.x, size.y + 0.04f, at.z + 0.05f}, {size.x + 0.14f, 0.08f, size.z + 0.2f}, roof);
}

void americanFootball(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const float L = f.x * 0.60f, W = L * 0.444f, yard = L / 120.0f;
    mb.pushSurface(surfaces::Asphalt);
    pad(mb, 0.0f, 0.0f, f.x * 0.98f, f.z * 0.98f, palette::hex("77787A"), -2);
    mb.popSurface();
    mb.pushSurface(surfaces::Ground);
    pad(mb, 0.0f, 0.0f, L + 0.5f, W + 0.5f, kTurf, -1);
    mb.popSurface();
    mown(mb, L, W, 12);
    const Color home = palette::hex("8E1F2D"), away = palette::hex("1F3F7A");
    for (float e : {-1.0f, 1.0f}) {
        pad(mb, e * 55.0f * yard, 0.0f, 10.0f * yard, W, e < 0 ? home : away, 1);
        // Goal: one post, a crossbar, two uprights.
        const float x = e * 60.5f * yard;
        const Color gold = palette::hex("EFC52E");
        mb.addCylinder({x + e * 0.07f, 0.0f, 0.0f}, 0.022f, 0.022f, 0.3f, 8, gold, true);
        mb.addBox({x + e * 0.035f, 0.3f, 0.0f}, {0.08f, 0.025f, 0.025f}, gold);
        mb.addBox({x, 0.3f, 0.0f}, {0.025f, 0.025f, 0.42f}, gold);
        for (float z : {-0.21f, 0.21f}) mb.addBox({x, 0.72f, z}, {0.02f, 0.86f, 0.02f}, gold);
    }
    frame(mb, 0.0f, 0.0f, L, W, 0.045f, kLine, 2);
    for (int y = -50; y <= 50; y += 5) pad(mb, float(y) * yard, 0.0f, y % 10 == 0 ? 0.026f : 0.016f, W, kLine, 2);
    for (int y = -49; y < 50; ++y) if (y % 5) for (float z : {-0.09f, 0.09f}) pad(mb, float(y) * yard, W * z, 0.012f, 0.05f, kLine, 2);
    // Midfield crest.
    arc(mb, 0.0f, 0.0f, 0.0f, W * 0.12f, 0.0f, kTwoPi, home, 3);
    arc(mb, 0.0f, 0.0f, W * 0.12f, W * 0.135f, 0.0f, kTwoPi, kLine, 3);

    const int rows = std::max(6, int((f.z * 0.5f - W * 0.5f - 0.45f) / 0.15f));
    stand(mb, rng, {0.0f, 0.0f, -W * 0.5f - 0.28f}, 0.0f, L * 1.05f, rows, home, true);
    stand(mb, rng, {0.0f, 0.0f, W * 0.5f + 0.28f}, 180.0f, L * 1.05f, rows, home, true);
    const int endRows = std::max(4, int((f.x * 0.5f - L * 0.5f - 0.75f) / 0.15f));
    stand(mb, rng, {-L * 0.5f - 0.42f, 0.0f, 0.0f}, 90.0f, W * 1.05f, endRows, home, false);
    stand(mb, rng, {L * 0.5f + 0.42f, 0.0f, 0.0f}, 270.0f, W * 0.62f, endRows, home, false);
    // The big screen, over one end.
    const float sx = L * 0.5f + 0.55f + 0.15f * float(endRows);
    for (float z : {-0.6f, 0.6f}) mb.addGroundedBox({sx, 0.0f, z}, {0.09f, 1.9f, 0.09f}, kSteel);
    mb.addBox({sx, 2.0f, 0.0f}, {0.12f, 0.9f, 1.9f}, palette::hex("1C2026"));
    mb.addBox({sx - 0.064f, 2.04f, 0.0f}, {0.012f, 0.66f, 1.7f}, palette::hex("2E62B8").withAlpha(0.4f));
    mb.addBox({sx - 0.07f, 2.16f, 0.0f}, {0.01f, 0.12f, 1.1f}, palette::hex("F6E27A").withAlpha(0.2f));
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) floodlight(mb, x * L * 0.56f, z * f.z * 0.46f, 3.6f, z > 0 ? 180.0f : 0.0f);
}

void soccerPitch(MeshBuilder& mb, float L, float W) {
    mown(mb, L, W, 10);
    const float t = 0.024f, inset = 0.06f, l = L - inset * 2, w = W - inset * 2;
    frame(mb, 0, 0, l, w, t, kLine, 1);
    pad(mb, 0, 0, t, w, kLine, 1);
    arc(mb, 0, 0, w * 0.135f, w * 0.135f + t, 0, kTwoPi, kLine, 1);
    for (float e : {-1.0f, 1.0f}) {
        frame(mb, e * (l * 0.5f - l * 0.08f), 0, l * 0.16f, w * 0.59f, t, kLine, 1);
        frame(mb, e * (l * 0.5f - l * 0.027f), 0, l * 0.054f, w * 0.27f, t, kLine, 1);
        const float gx = e * l * 0.5f;
        for (float z : {-0.11f, 0.11f}) mb.addGroundedBox({gx, 0.0f, z * w / 1.6f}, {0.02f, 0.15f, 0.02f}, kLine);
        mb.addBox({gx, 0.15f, 0.0f}, {0.02f, 0.02f, 0.22f * w / 1.6f}, kLine);
        mb.addBox({gx + e * 0.05f, 0.075f, 0.0f}, {0.008f, 0.14f, 0.22f * w / 1.6f}, palette::hex("C9CFD2"));
    }
}

void soccerStadium(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const float L = f.x * 0.56f, W = f.z * 0.46f;
    mb.pushSurface(surfaces::Asphalt);
    pad(mb, 0, 0, f.x * 0.98f, f.z * 0.98f, palette::hex("77787A"), -2);
    mb.popSurface();
    soccerPitch(mb, L, W);
    const Color seat = palette::hex("2466AE");
    const int rows = std::max(5, int((f.z * 0.5f - W * 0.5f - 0.4f) / 0.15f)), ends = std::max(5, int((f.x * 0.5f - L * 0.5f - 0.4f) / 0.15f));
    stand(mb, rng, {0, 0, -W * 0.5f - 0.2f}, 0, L * 1.02f, rows, seat, true);
    stand(mb, rng, {0, 0, W * 0.5f + 0.2f}, 180, L * 1.02f, rows, seat, true);
    stand(mb, rng, {-L * 0.5f - 0.2f, 0, 0}, 90, W * 1.02f, ends, seat, true);
    stand(mb, rng, {L * 0.5f + 0.2f, 0, 0}, 270, W * 1.02f, ends, seat, true);
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) floodlight(mb, x * f.x * 0.45f, z * f.z * 0.44f, 3.9f, x > 0 ? 270.0f : 90.0f);
}

void sportsField(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    soccerPitch(mb, f.x * 0.86f, f.z * 0.78f);
    pavilion(mb, {-f.x * 0.22f, 0, -f.z * 0.445f}, {0.9f, 0.42f, 0.26f}, palette::BrickPale, palette::hex("4F6B4A"));
    stand(mb, rng, {f.x * 0.16f, 0, -f.z * 0.405f}, 0, 1.3f, 2, palette::hex("B3382E"), false);
}

void tennis(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    (void)rng;
    const int courts = std::max(1, int(f.x / 1.45f));
    const float cw = f.x * 0.94f / float(courts), len = f.z * 0.66f, wid = std::min(cw * 0.62f, len * 0.46f);
    pad(mb, 0, 0, f.x * 0.94f, f.z * 0.92f, palette::hex("3F7A4C"), 0);
    for (int i = 0; i < courts; ++i) {
        const float x = -f.x * 0.47f + cw * (float(i) + 0.5f), t = 0.018f;
        pad(mb, x, 0, wid, len, palette::hex("2F66A3"), 1);
        frame(mb, x, 0, wid, len, t, kLine, 2);
        for (float e : {-1.0f, 1.0f}) {
            pad(mb, x + e * wid * 0.375f, 0, t, len, kLine, 2);
            pad(mb, x, e * len * 0.27f, wid * 0.75f, t, kLine, 2);
            mb.addGroundedBox({x + e * wid * 0.56f, 0, 0}, {0.025f, 0.13f, 0.025f}, palette::hex("2A3A30"));
        }
        pad(mb, x, 0, t, len * 0.54f, kLine, 2);
        mb.addBox({x, 0.07f, 0}, {wid * 1.12f, 0.1f, 0.008f}, palette::hex("3B4348"));
        mb.addBox({x, 0.125f, 0}, {wid * 1.12f, 0.018f, 0.014f}, kLine);
        // The umpire's chair, and somebody playing at each end.
        mb.addGroundedBox({x + wid * 0.68f, 0, 0}, {0.06f, 0.2f, 0.06f}, palette::hex("D9DCDD"));
        for (float e : {-1.0f, 1.0f}) {
            const Vec3 p{x + e * wid * 0.18f, 0, e * len * 0.44f};
            mb.addGroundedBox(p, {0.05f, 0.13f, 0.04f}, palette::hex("E9E7E1"));
            mb.addGroundedBox(p + Vec3{0, 0.13f, 0}, {0.065f, 0.11f, 0.045f}, e > 0 ? palette::hex("D6493C") : palette::hex("F1EFE8"));
            mb.addFacetedSphere(p + Vec3{0, 0.275f, 0}, {0.03f, 0.034f, 0.03f}, 3, 8, palette::hex("C99B77"));
        }
    }
    fence(mb, f.x * 0.94f, f.z * 0.92f, 0.42f, palette::hex("2E4A38"));
}

void basketball(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const float L = f.z * 0.8f, W = std::min(f.x * 0.6f, L * 0.56f), t = 0.02f;
    pad(mb, 0, 0, f.x * 0.92f, f.z * 0.92f, palette::hex("5B6A73"), 0);
    pad(mb, 0, 0, W + 0.16f, L + 0.16f, palette::hex("2B5C8C"), 1);
    pad(mb, 0, 0, W, L, palette::hex("C4763A"), 2);
    frame(mb, 0, 0, W, L, t, kLine, 3);
    pad(mb, 0, 0, W, t, kLine, 3);
    arc(mb, 0, 0, W * 0.12f, W * 0.12f + t, 0, kTwoPi, kLine, 3);
    for (float e : {-1.0f, 1.0f}) {
        const float base = e * L * 0.5f;
        pad(mb, 0, base - e * L * 0.105f, W * 0.32f, L * 0.21f, palette::hex("2B5C8C"), 3);
        frame(mb, 0, base - e * L * 0.105f, W * 0.32f, L * 0.21f, t, kLine, 4);
        arc(mb, 0, base - e * L * 0.055f, W * 0.44f, W * 0.44f + t, e > 0 ? kPi : 0.0f, e > 0 ? kTwoPi : kPi, kLine, 3);
        // Post, board, ring and net.
        mb.addCylinder({0, 0, base + e * 0.1f}, 0.025f, 0.02f, 0.5f, 8, palette::hex("30363C"), true);
        mb.addBox({0, 0.49f, base + e * 0.045f}, {0.022f, 0.022f, 0.13f}, palette::hex("30363C"));
        mb.addBox({0, 0.54f, base - e * 0.02f}, {0.28f, 0.19f, 0.014f}, palette::hex("F2F4F4"));
        mb.addBox({0, 0.52f, base - e * 0.029f}, {0.09f, 0.07f, 0.006f}, palette::hex("D6442E"));
        mb.addCylinder({0, 0.47f, base - e * 0.085f}, 0.044f, 0.044f, 0.012f, 12, palette::hex("E0562A"), false);
        mb.addCylinder({0, 0.41f, base - e * 0.085f}, 0.025f, 0.042f, 0.06f, 10, palette::hex("E8E8E2"), false);
    }
    stand(mb, rng, {-W * 0.5f - 0.18f, 0, 0}, 90, L * 0.7f, 2, palette::hex("3E7F57"), false);
    for (float z : {-1.0f, 1.0f}) floodlight(mb, f.x * 0.4f, z * f.z * 0.3f, 1.5f, 270.0f);
}

void pool(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    mb.pushSurface(surfaces::Stone);
    pad(mb, 0, 0, f.x * 0.96f, f.z * 0.94f, palette::hex("BDB29A"), 0);
    mb.popSurface();
    auto basin = [&](float x, float z, float w, float d, const Color& c) {
        mb.addBox({x, 0.05f, z}, {w + 0.14f, 0.05f, d + 0.14f}, palette::hex("F0EEE6"));
        mb.pushSurface(surfaces::Water);
        mb.addFlatQuad({x, 0.079f, z}, w, d, c);
        mb.popSurface();
    };
    const float L = f.x * 0.56f, W = f.z * 0.40f, px = -f.x * 0.16f, pz = f.z * 0.14f;
    basin(px, pz, L, W, palette::hex("2FA4C4"));
    for (int i = 1; i < 6; ++i) {
        const float z = pz - W * 0.5f + W * float(i) / 6.0f;
        for (int k = 0; k < 18; ++k) mb.addBox({px - L * 0.5f + L * (float(k) + 0.5f) / 18.0f, 0.085f, z}, {L / 24.0f, 0.016f, 0.016f}, k % 2 ? palette::hex("E8E8E4") : palette::hex("D2402F"));
        mb.addGroundedBox({px - L * 0.5f - 0.1f, 0.06f, z - W / 12.0f}, {0.07f, 0.08f, 0.07f}, palette::hex("E6E8EA"));
    }
    // Swimmers, one to a lane.
    for (int i = 0; i < 6; ++i)
        mb.addFacetedSphere({px + rng.range(-0.42f, 0.42f) * L, 0.095f, pz - W * 0.5f + W * (float(i) + 0.5f) / 6.0f}, {0.028f, 0.028f, 0.028f}, 3, 8, i % 2 ? palette::hex("D9A07A") : palette::hex("3A2A22"));
    // Diving pool with its boards, and a round one for the little ones.
    const float dx = f.x * 0.31f;
    basin(dx, pz, f.x * 0.19f, W, palette::hex("1C6F9E"));
    mb.addGroundedBox({dx, 0, pz - W * 0.5f - 0.2f}, {0.12f, 0.95f, 0.12f}, palette::hex("E8EAEC"));
    mb.addBox({dx, 0.95f, pz - W * 0.5f - 0.06f}, {0.13f, 0.035f, 0.44f}, palette::hex("4DA0D8"));
    mb.addBox({dx + 0.2f, 0.36f, pz - W * 0.5f - 0.04f}, {0.09f, 0.025f, 0.44f}, palette::hex("4DA0D8"));
    mb.addGroundedBox({dx + 0.2f, 0, pz - W * 0.5f - 0.2f}, {0.07f, 0.36f, 0.09f}, palette::hex("E8EAEC"));
    // A slide in a loop.
    for (int i = 0; i < 26; ++i) {
        const float a = float(i) / 26.0f * kTwoPi * 1.35f, h = 0.95f - float(i) * 0.034f;
        mb.addBox({dx - 0.35f + std::cos(a) * 0.2f, h, -f.z * 0.23f + std::sin(a) * 0.2f}, {0.12f, 0.045f, 0.12f}, i % 6 < 3 ? palette::hex("E6B02E") : palette::hex("D6543A"));
    }
    mb.addCylinder({dx - 0.35f, 0, -f.z * 0.23f}, 0.045f, 0.045f, 1.0f, 10, kSteel, true);
    pavilion(mb, {-f.x * 0.2f, 0, -f.z * 0.33f}, {f.x * 0.5f, 0.62f, f.z * 0.2f}, palette::hex("D9CDB4"), palette::hex("3E7C93"));
    const Color shades[] = {palette::hex("D6493C"), palette::hex("E8B83A"), palette::hex("3C87B5")};
    for (int i = 0; i < 7; ++i) {
        const float x = -f.x * 0.42f + float(i) * f.x * 0.125f, z = f.z * 0.415f;
        mb.addBox({x, 0.075f, z}, {0.09f, 0.03f, 0.24f}, palette::hex("F0F0EC"));
        if (i % 2 == 0) { mb.addCylinder({x + 0.09f, 0, z}, 0.009f, 0.009f, 0.33f, 6, kSteel, false); mb.addCone({x + 0.09f, 0.31f, z}, 0.15f, 0.08f, 10, shades[i / 2 % 3]); }
    }
    fence(mb, f.x * 0.96f, f.z * 0.94f, 0.2f, palette::hex("DDE2E4"));
}

void baseball(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const float R = std::min(f.x, f.z) * 0.80f;             // home plate to the outfield wall
    const Vec3 home{-f.x * 0.36f, 0, f.z * 0.36f};
    // Fair ground fans out from the plate, between north and east.
    const float a0 = -kPi * 0.5f, a1 = 0.0f;
    mb.pushSurface(surfaces::Ground);
    for (int i = 0; i < 8; ++i)
        arc(mb, home.x, home.z, R * (0.36f + 0.08f * float(i)), R * (0.36f + 0.08f * float(i + 1)), a0 - 0.05f, a1 + 0.05f, i % 2 ? kTurf : kTurf2, 0);
    arc(mb, home.x, home.z, 0.0f, R * 0.36f, a0 - 0.22f, a1 + 0.22f, kClay, 0);
    arc(mb, home.x, home.z, R * 0.955f, R * 1.0f, a0 - 0.05f, a1 + 0.05f, palette::hex("B57B4E"), 1);
    arc(mb, home.x, home.z, 0.0f, R * 0.075f, 0.0f, kTwoPi, kClay, 1);
    mb.popSurface();
    const float base = R * 0.25f;
    const Vec3 first = home + Vec3{base, 0, 0}, third = home + Vec3{0, 0, -base}, second = home + Vec3{base, 0, -base}, mid = home + Vec3{base * 0.5f, 0, -base * 0.5f};
    pad(mb, mid.x, mid.z, base * 0.82f, base * 0.82f, kTurf2, 1);
    arc(mb, mid.x, mid.z, 0.0f, R * 0.032f, 0, kTwoPi, kClay, 2);
    pad(mb, mid.x, mid.z, 0.05f, 0.015f, kLine, 3);
    for (const Vec3& b : {first, second, third}) pad(mb, b.x, b.z, 0.065f, 0.065f, kLine, 3);
    pad(mb, home.x, home.z, 0.055f, 0.055f, kLine, 3);
    pad(mb, home.x + R * 0.5f, home.z, R, 0.022f, kLine, 2);
    pad(mb, home.x, home.z - R * 0.5f, 0.022f, R, kLine, 2);
    // The wall, padded green, with the distance markers on it.
    const int n = 22;
    for (int i = 0; i < n; ++i) {
        const float a = lerpf(a0 - 0.05f, a1 + 0.05f, (float(i) + 0.5f) / float(n));
        mb.pushMatrix();
        mb.translate({home.x + std::cos(a) * R * 1.005f, 0, home.z + std::sin(a) * R * 1.005f});
        mb.rotateY(-a * kRad2Deg);
        mb.addGroundedBox(Vec3{}, {0.05f, 0.26f, R * 1.7f / float(n)}, palette::hex("1F5238"));
        mb.addBox({0, 0.265f, 0}, {0.056f, 0.018f, R * 1.7f / float(n)}, palette::hex("EBC83A"));
        if (i % 5 == 2) mb.addBox({-0.03f, 0.15f, 0}, {0.008f, 0.09f, 0.2f}, kLine);
        mb.popMatrix();
    }
    for (float e : {0.0f, 1.0f}) {                          // foul poles
        const float a = e < 0.5f ? a0 : a1;
        mb.addGroundedBox({home.x + std::cos(a) * R, 0, home.z + std::sin(a) * R}, {0.03f, 1.1f, 0.03f}, palette::hex("F0CB2E"));
    }
    // Stands wrap round behind the plate; the net keeps the ball off them.
    const Color seat = palette::hex("1F6043");
    const float back = f.z * 0.5f - (home.z) - 0.42f;
    const int rows = std::max(3, int(back / 0.15f));
    stand(mb, rng, {home.x + R * 0.34f, 0, home.z + 0.4f}, 180, R * 0.62f, rows, seat, true);
    stand(mb, rng, {home.x - 0.4f, 0, home.z - R * 0.34f}, 90, R * 0.62f, rows, seat, true);
    for (int i = 0; i < 6; ++i) {
        const float a = lerpf(kPi * 0.35f, kPi * 1.15f, float(i) / 5.0f);
        mb.addGroundedBox({home.x + std::cos(a) * 0.36f, 0, home.z + std::sin(a) * 0.36f}, {0.02f, 0.62f, 0.02f}, kSteel);
    }
    for (const Vec3& d : {home + Vec3{base * 0.9f, 0, 0.27f}, home + Vec3{-0.27f, 0, -base * 0.9f}}) {   // dugouts
        const bool side = d.z > home.z;
        mb.addGroundedBox(d, side ? Vec3{0.7f, 0.16f, 0.13f} : Vec3{0.13f, 0.16f, 0.7f}, palette::hex("2C3A33"));
        mb.addBox(d + Vec3{0, 0.17f, 0}, side ? Vec3{0.76f, 0.03f, 0.2f} : Vec3{0.2f, 0.03f, 0.76f}, seat);
    }
    // Scoreboard beyond centre field.
    const float c = R * 1.1f * 0.7071f;
    mb.pushMatrix();
    mb.translate({home.x + c, 0, home.z - c});
    mb.rotateY(-45.0f);
    for (float x : {-0.45f, 0.45f}) mb.addGroundedBox({x, 0, 0}, {0.07f, 0.8f, 0.07f}, kSteel);
    mb.addBox({0, 1.1f, 0}, {1.4f, 0.66f, 0.1f}, palette::hex("16372A"));
    mb.addBox({0, 1.12f, 0.056f}, {1.2f, 0.42f, 0.01f}, palette::hex("0E1712"));
    for (int i = 0; i < 9; ++i) mb.addBox({-0.5f + float(i) * 0.125f, 1.14f, 0.064f}, {0.06f, 0.09f, 0.008f}, palette::hex("FFD25A").withAlpha(0.15f));
    mb.popMatrix();
    floodlight(mb, home.x + R * 0.8f, home.z + 0.9f, 3.0f, 215.0f);
    floodlight(mb, home.x - 0.9f, home.z - R * 0.8f, 3.0f, 35.0f);
    floodlight(mb, home.x + R * 1.02f, home.z - R * 0.5f, 3.0f, 250.0f);
    floodlight(mb, home.x + R * 0.5f, home.z - R * 1.02f, 3.0f, 20.0f);
}

// Corners of the circuit, as shares of the plot. Smoothed into a racing line.
const float kCircuit[][2] = {{-0.30f, 0.38f}, {0.30f, 0.38f}, {0.43f, 0.24f}, {0.40f, -0.02f}, {0.20f, -0.05f}, {0.16f, -0.24f},
                             {0.02f, -0.40f}, {-0.20f, -0.38f}, {-0.24f, -0.12f}, {-0.40f, -0.06f}, {-0.44f, 0.22f}};

void circuit(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    mb.pushSurface(surfaces::Ground);
    pad(mb, 0, 0, f.x * 0.98f, f.z * 0.98f, palette::hex("5C7F41"), 0);
    mb.popSurface();
    constexpr int n = 150;
    const float half = 0.24f;
    auto strip = [&](float in, float out, const Color& a, const Color& b, int layer, bool tarmac, int every) {
        if (tarmac) mb.pushSurface(surfaces::Asphalt);
        for (int i = 0; i < n; ++i) {
            const float t0 = float(i) / float(n), t1 = float(i + 1) / float(n);
            const Vec3 up{0, 0.03f + 0.006f * float(layer), 0};
            mb.addQuad(trackPoint(f, t1, in) + up, trackPoint(f, t1, out) + up, trackPoint(f, t0, out) + up, trackPoint(f, t0, in) + up, (i / every) % 2 ? a : b);
        }
        if (tarmac) mb.popSurface();
    };
    strip(-half - 0.16f, half + 0.16f, palette::hex("B79A6B"), palette::hex("B79A6B"), 0, false, 1);   // gravel
    strip(-half, half, palette::Asphalt, palette::Asphalt, 1, true, 1);
    strip(half, half + 0.05f, palette::hex("D9352B"), palette::hex("F2F2EC"), 2, false, 2);
    strip(-half - 0.05f, -half, palette::hex("D9352B"), palette::hex("F2F2EC"), 2, false, 2);
    // The start: grid, chequers and gantry.
    const float z = f.z * 0.38f;
    for (int i = 0; i < 8; ++i) for (int k = 0; k < 2; ++k)
        pad(mb, float(k) * 0.05f, z - half + (float(i) + 0.5f) * half / 4.0f, 0.05f, half / 4.0f, (i + k) % 2 ? palette::hex("17191C") : kLine, 3);
    for (int i = 0; i < 6; ++i) pad(mb, -0.3f - float(i) * 0.24f, z + (i % 2 ? 0.1f : -0.1f), 0.015f, 0.13f, kLine, 3);
    for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({0.05f, 0, z + e * (half + 0.12f)}, {0.06f, 0.95f, 0.06f}, palette::hex("2B2E33"));
    mb.addBox({0.05f, 0.98f, z}, {0.12f, 0.17f, half * 2 + 0.34f}, palette::hex("C8232B"));
    for (int i = 0; i < 5; ++i) mb.addBox({-0.02f, 0.9f, z - 0.2f + float(i) * 0.1f}, {0.02f, 0.05f, 0.05f}, palette::hex("FF3B2B").withAlpha(0.0f));
    // Pits and grandstand either side of the straight.
    const float pits = z - half - 0.62f, len = f.x * 0.46f;
    mb.pushSurface(surfaces::Asphalt);
    pad(mb, 0, z - half - 0.28f, len * 1.15f, 0.22f, palette::hex("4B4E53"), 1);
    mb.popSurface();
    mb.addGroundedBox({0, 0, pits}, {len, 0.62f, 0.44f}, palette::hex("E4E6E6"));
    const int bays = std::max(4, int(len / 0.34f));
    for (int i = 0; i < bays; ++i) mb.addBox({-len * 0.5f + len * (float(i) + 0.5f) / float(bays), 0.15f, pits + 0.222f}, {len / float(bays) * 0.78f, 0.28f, 0.01f}, i % 3 ? palette::hex("2E3238") : palette::hex("B9342C"));
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0, 0.47f, pits + 0.222f}, {len * 0.96f, 0.2f, 0.012f}, kGlass.withAlpha(0.06f));
    mb.popSurface();
    mb.addBox({0, 0.65f, pits + 0.05f}, {len + 0.1f, 0.06f, 0.6f}, palette::hex("B9342C"));
    const int rows = std::max(3, int((f.z * 0.5f - z - half - 0.35f) / 0.15f));
    stand(mb, rng, {0, 0, z + half + 0.24f}, 180, f.x * 0.52f, std::max(3, rows), palette::hex("C8232B"), true);
    // Tyre walls on the outside of the corners.
    for (float t : {0.24f, 0.36f, 0.52f, 0.62f, 0.76f, 0.88f})
        for (int k = 0; k < 6; ++k) {
            const Vec3 p = trackPoint(f, t + float(k) * 0.006f, half + 0.24f);
            for (int h = 0; h < 2; ++h) mb.addCylinder(p + Vec3{0, 0.05f * float(h), 0}, 0.05f, 0.05f, 0.05f, 8, h ? palette::hex("E8E8E4") : palette::hex("1F2226"), true);
        }
}

} // namespace

Vec3 trackPoint(const Vec3& f, float t, float across) {
    constexpr int n = int(sizeof kCircuit / sizeof kCircuit[0]);
    auto at = [&](float u) {
        u = (u - std::floor(u)) * float(n);
        const int i = int(u) % n; const float k = u - std::floor(u);
        const float* a = kCircuit[(i + n - 1) % n]; const float* b = kCircuit[i]; const float* c = kCircuit[(i + 1) % n]; const float* d = kCircuit[(i + 2) % n];
        auto spline = [k](float p, float q, float r, float s) {
            return 0.5f * (2 * q + (r - p) * k + (2 * p - 5 * q + 4 * r - s) * k * k + (3 * q - p - 3 * r + s) * k * k * k); };
        return Vec3{spline(a[0], b[0], c[0], d[0]) * f.x, 0.0f, spline(a[1], b[1], c[1], d[1]) * f.z};
    };
    const Vec3 p = at(t), d = (at(t + 0.002f) - at(t - 0.002f)).normalised();
    return p + Vec3{-d.z, 0.0f, d.x} * -across;
}

// Nine greens worked in round a lake, with bunkers to catch the careless.
static void iceRink(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const float L = f.x * 0.62f, W = L * 0.46f, r = W * 0.30f;
    mb.pushSurface(surfaces::Asphalt); pad(mb, 0, 0, f.x * 0.98f, f.z * 0.98f, palette::hex("77787A"), -2); mb.popSurface();
    const Color ice = palette::hex("E6F1F6"), red = palette::hex("C5303A"), blue = palette::hex("2B5FA8"), board = palette::hex("F4F5F4");
    // The ice, with rounded corners.
    std::vector<Vec3> edge;
    for (int q = 0; q < 4; ++q) { const float cx = (q == 0 || q == 3 ? 1.0f : -1.0f) * (L * 0.5f - r), cz = (q < 2 ? 1.0f : -1.0f) * (W * 0.5f - r); for (int i = 0; i <= 8; ++i) { const float a = (float(q) + float(i) / 8.0f) * kPi * 0.5f; edge.push_back({cx + std::cos(a) * r, 0.03f, cz + std::sin(a) * r}); } }
    mb.pushSurface(surfaces::Glass);
    for (size_t i = 0; i < edge.size(); ++i) mb.addTriangle({0, 0.03f, 0}, edge[(i + 1) % edge.size()], edge[i], ice);
    mb.popSurface();
    pad(mb, 0, 0, 0.035f, W * 0.985f, red, 1); for (float e : {-1.0f, 1.0f}) { pad(mb, e * L * 0.15f, 0, 0.045f, W * 0.985f, blue, 1); pad(mb, e * L * 0.42f, 0, 0.018f, W * 0.86f, red, 1); for (float z : {-1.0f, 1.0f}) { arc(mb, e * L * 0.31f, z * W * 0.25f, W * 0.135f, W * 0.147f, 0, kTwoPi, red, 1); arc(mb, e * L * 0.31f, z * W * 0.25f, 0, W * 0.016f, 0, kTwoPi, red, 1); } arc(mb, e * L * 0.42f, 0, 0, W * 0.09f, e > 0 ? kPi * 0.5f : -kPi * 0.5f, e > 0 ? kPi * 1.5f : kPi * 0.5f, palette::hex("8FC0DE"), 1); }
    arc(mb, 0, 0, W * 0.14f, W * 0.152f, 0, kTwoPi, blue, 1);
    for (float e : {-1.0f, 1.0f}) { const float x = e * L * 0.42f; for (float z : {-0.11f, 0.11f}) mb.addCylinder({x, 0.03f, z}, 0.009f, 0.009f, 0.15f, 6, red, false); mb.addBox({x, 0.18f, 0}, {0.018f, 0.018f, 0.235f}, red); mb.addBox({x + e * 0.075f, 0.09f, 0}, {0.006f, 0.12f, 0.2f}, palette::hex("D7DEE2")); for (float z : {-0.105f, 0.105f}) mb.addBox({x + e * 0.04f, 0.09f, z}, {0.075f, 0.12f, 0.005f}, palette::hex("D7DEE2")); }
    // Boards with a yellow kick strip, and glass on top.
    for (size_t i = 0; i < edge.size(); ++i) {
        const Vec3 a = edge[i], b = edge[(i + 1) % edge.size()], d = b - a; const float len = d.length(); if (len < 1e-4f) continue;
        mb.pushMatrix(); mb.translate((a + b) * 0.5f); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg);
        mb.addBox({0, 0.09f, 0}, {0.035f, 0.16f, len + 0.02f}, board); mb.addBox({0, 0.025f, 0}, {0.04f, 0.03f, len + 0.02f}, palette::hex("E5B92E")); mb.addBox({0, 0.175f, 0}, {0.042f, 0.014f, len + 0.02f}, blue);
        const int posts = std::max(1, int(len / 0.3f)); for (int k = 0; k < posts; ++k) mb.addBox({0, 0.25f, (float(k) / float(posts) - 0.5f) * len}, {0.01f, 0.16f, 0.01f}, kSteel); mb.addBox({0, 0.33f, 0}, {0.008f, 0.008f, len}, kSteel);
        mb.popMatrix();
    }
    const Color seat = palette::hex("B3262E"); const int rows = std::max(4, int((f.z * 0.5f - W * 0.5f - 0.5f) / 0.15f));
    stand(mb, rng, {0, 0, -W * 0.5f - 0.24f}, 0, L * 0.98f, rows, seat, true); stand(mb, rng, {0, 0, W * 0.5f + 0.24f}, 180, L * 0.98f, rows, seat, true);
    // A scoreboard over the middle, hung from a truss.
    for (float z : {-1.0f, 1.0f}) mb.addGroundedBox({0, 0, z * (W * 0.5f + 0.14f)}, {0.07f, 1.95f, 0.07f}, kSteel);
    for (float y : {1.8f, 1.95f}) mb.addBox({0, y, 0}, {0.05f, 0.04f, W + 0.34f}, kSteel); for (int i = 0; i < 9; ++i) mb.addBox({0, 1.875f, (float(i) / 8.0f - 0.5f) * W}, {0.03f, 0.13f, 0.03f}, kSteel);
    mb.addBox({0, 1.5f, 0}, {0.46f, 0.36f, 0.46f}, palette::hex("191C22")); for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.235f, 1.52f, 0}, {0.008f, 0.22f, 0.38f}, palette::hex("FF5A4A").withAlpha(0.05f)); mb.addBox({0, 1.52f, e * 0.235f}, {0.38f, 0.22f, 0.008f}, palette::hex("FFD25A").withAlpha(0.05f)); }
    // Where the ice machine lives, and the way in.
    pavilion(mb, {-f.x * 0.41f, 0, 0}, {0.95f, 0.62f, 1.5f}, palette::hex("8FA3B2"), blue); pavilion(mb, {f.x * 0.42f, 0, f.z * 0.05f}, {0.8f, 0.5f, 1.2f}, palette::hex("D6D3C9"), seat);
    mb.addGroundedBox({-L * 0.5f - 0.28f, 0.03f, -W * 0.38f}, {0.34f, 0.13f, 0.18f}, board); mb.addGroundedBox({-L * 0.5f - 0.34f, 0.15f, -W * 0.38f}, {0.13f, 0.1f, 0.16f}, blue);
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) floodlight(mb, x * L * 0.55f, z * f.z * 0.46f, 3.0f, z > 0 ? 180.0f : 0.0f);
}

static void golf(MeshBuilder& mb, const Vec3& f, Rng& rng) {
    const Color rough = palette::hex("557F3C"), fair = palette::hex("6FA04A"), fair2 = palette::hex("7AAB52"), green = palette::hex("8CC25C"), sand = palette::hex("E3D3A0"), fringe = palette::hex("629347");
    const auto layer = [&](float x, float z, float rx, float rz, float turn, const Color& c, int level, float wobble, int seed) {
        constexpr int n = 26; const float y = 0.024f + 0.005f * float(level), cs = std::cos(turn), sn = std::sin(turn);
        const auto rim = [&](int i) { const float a = float(i % n) / float(n) * kTwoPi, r = 1.0f + wobble * (std::sin(a * 3.0f + float(seed)) * 0.6f + std::sin(a * 2.0f + float(seed) * 1.7f) * 0.4f); const float px = std::cos(a) * rx * r, pz = std::sin(a) * rz * r; return Vec3{x + px * cs + pz * sn, y, z - px * sn + pz * cs}; };
        for (int i = 0; i < n; ++i) mb.addTriangle({x, y, z}, rim(i + 1), rim(i), c);
    };
    mb.pushSurface(surfaces::Ground);
    mb.addFlatQuad({0, 0.022f, 0}, f.x, f.z, rough);
    struct Hole { float tx, tz, gx, gz; };        // tee and green, as shares of the plot
    const Hole holes[] = {{-0.30f, 0.40f, -0.43f, 0.02f}, {-0.44f, -0.12f, -0.36f, -0.42f}, {-0.27f, -0.43f, -0.02f, -0.36f}, {0.06f, -0.43f, 0.40f, -0.42f}, {0.45f, -0.30f, 0.42f, 0.06f}, {0.44f, 0.18f, 0.28f, 0.42f},
                          {0.18f, 0.43f, -0.12f, 0.24f}, {-0.22f, 0.12f, -0.18f, -0.22f}, {0.02f, -0.18f, 0.28f, -0.10f}};
    int h = 0;
    for (const Hole& o : holes) {
        const Vec3 a{o.tx * f.x, 0, o.tz * f.z}, b{o.gx * f.x, 0, o.gz * f.z}, run = b - a; const float len = run.length(), turn = std::atan2(run.x, run.z) + kPi * 0.5f;
        layer((a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f, len * 0.56f, 0.62f, turn, fringe, 1, 0.10f, h);
        layer((a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f, len * 0.50f, 0.46f, turn, h % 2 ? fair : fair2, 2, 0.12f, h);
        layer(b.x, b.z, 0.56f, 0.46f, turn, fringe, 3, 0.08f, h + 3); layer(b.x, b.z, 0.44f, 0.35f, turn, green, 4, 0.08f, h + 3);
        for (int k = 0; k < 2; ++k) { const float side = k ? 1.0f : -1.0f, along = k ? 0.1f : -0.42f; const Vec3 d = run / len, q = b + Vec3{d.z, 0, -d.x} * (side * 0.62f) + d * along; layer(q.x, q.z, 0.2f + 0.05f * float(h % 3), 0.13f, turn + float(k), palette::shade(sand, 0.18f), 3, 0.18f, h * 3 + k); layer(q.x, q.z, 0.175f + 0.05f * float(h % 3), 0.108f, turn + float(k), sand, 4, 0.18f, h * 3 + k); }
        ++h;
    }
    mb.popSurface();
    for (const Hole& o : holes) {
        const Vec3 b{o.gx * f.x, 0.04f, o.gz * f.z}, t{o.tx * f.x, 0.034f, o.tz * f.z};
        mb.addCylinder(b, 0.006f, 0.005f, 0.42f, 5, kLine, false); mb.addBox(b + Vec3{0.065f, 0.37f, 0}, {0.12f, 0.08f, 0.006f}, palette::hex("D23B35")); mb.addCylinder(b + Vec3{0, 0.006f, 0}, 0.02f, 0.02f, 0.003f, 10, palette::hex("1B1C1F"), true);
        mb.addFlatQuad(t + Vec3{0, 0.012f, 0}, 0.34f, 0.24f, palette::hex("7FB554")); for (float e : {-0.11f, 0.11f}) mb.addFacetedSphere(t + Vec3{e, 0.03f, 0}, Vec3{0.014f}, 4, 7, kLine);
    }
    // The lake, with reeds and a little bridge.
    layer(f.x * 0.10f, f.z * 0.12f, f.x * 0.11f, f.z * 0.10f, 0.4f, palette::hex("8D8A66"), 5, 0.14f, 5);
    mb.pushSurface(surfaces::Glass); layer(f.x * 0.10f, f.z * 0.12f, f.x * 0.103f, f.z * 0.092f, 0.4f, palette::hex("3F6E86"), 6, 0.14f, 5); mb.popSurface();
    for (int i = 0; i < 5; ++i) { const float x = f.x * 0.10f + (float(i) - 2.0f) * 0.2f; mb.addBox({x, 0.10f + 0.06f * std::cos((float(i) - 2.0f) * 0.7f), f.z * 0.12f}, {0.21f, 0.025f, 0.26f}, palette::hex("8A6238")); for (float e : {-0.12f, 0.12f}) mb.addBox({x, 0.18f + 0.06f * std::cos((float(i) - 2.0f) * 0.7f), f.z * 0.12f + e}, {0.21f, 0.015f, 0.015f}, palette::hex("6B4A30")); }
    // Clubhouse, putting green, carts and players.
    pavilion(mb, {-f.x * 0.10f, 0, f.z * 0.42f}, {1.7f, 0.72f, 0.72f}, palette::hex("EDE6D6"), palette::hex("7A4434"));
    for (int i = 0; i < 4; ++i) { const float x = f.x * (0.0f + 0.03f * float(i)); mb.addBox({x, 0.09f, f.z * 0.45f}, {0.13f, 0.06f, 0.24f}, kLine); mb.addBox({x, 0.27f, f.z * 0.45f}, {0.14f, 0.014f, 0.24f}, palette::hex("2E5B45")); for (float e : {-0.06f, 0.06f}) for (float q : {-0.1f, 0.1f}) mb.addBox({x + e, 0.18f, f.z * 0.45f + q}, {0.01f, 0.18f, 0.01f}, kLine); for (float q : {-0.09f, 0.09f}) mb.addBox({x, 0.045f, f.z * 0.45f + q}, {0.15f, 0.07f, 0.07f}, palette::hex("1E1E22")); }
    for (int i = 0; i < 9; ++i) {
        const Hole& o = holes[i]; const bool putting = i % 2; const float x = (putting ? o.gx : o.tx) * f.x, z = (putting ? o.gz : o.tz) * f.z;
        for (int k = 0; k < 2; ++k) { mb.pushMatrix(); mb.translate({x + 0.16f + 0.2f * float(k), 0.045f, z + 0.12f * float(k)}); mb.rotateY(rng.range(0.0f, 360.0f)); citizenmesh::build(mb, CitizenRole::Resident, rng.range(1, 90000), k ? citizenmesh::kStand : citizenmesh::kWork, 0); if (!k) { mb.pushMatrix(); mb.translate({0, 0.1f, 0.1f}); mb.rotateX(24.0f); mb.addBox(Vec3{}, {0.007f, 0.21f, 0.007f}, kSteel); mb.popMatrix(); } mb.popMatrix(); }
    }
    // Trees between the holes, kept off the fairways.
    for (int tries = 0, grown = 0; tries < 260 && grown < 34; ++tries) {
        const Vec3 p{rng.range(-0.48f, 0.48f) * f.x, 0, rng.range(-0.48f, 0.48f) * f.z};
        bool clear = std::hypot(p.x - f.x * 0.10f, p.z - f.z * 0.12f) > f.x * 0.15f && std::hypot(p.x + f.x * 0.06f, (p.z - f.z * 0.42f) * 1.4f) > 1.5f;
        for (const Hole& o : holes) { const Vec3 a{o.tx * f.x, 0, o.tz * f.z}, b{o.gx * f.x, 0, o.gz * f.z}, d = b - a; const float t = clampf(dot(p - a, d) / dot(d, d), 0.0f, 1.0f); clear = clear && (p - (a + d * t)).length() > 0.82f; }
        if (!clear) continue;
        ++grown;
        const float s = rng.range(0.5f, 0.95f); const Color leaf = palette::jitter(palette::LeafSummer, rng, 0.08f);
        mb.addCylinder(p, 0.06f * s, 0.04f * s, 1.0f * s, 6, palette::TrunkBrown, false);
        nature::foliage(mb, p + Vec3{0, 1.2f * s, 0}, Vec3{0.52f, 0.56f, 0.52f} * s, leaf, rng, 14, true);
    }
}

bool build(MeshBuilder& mb, const std::string& id, const Vec3& foot, Rng& rng) {
    if      (id == "american_football") americanFootball(mb, foot, rng);
    else if (id == "stadium")           soccerStadium(mb, foot, rng);
    else if (id == "sports_field")      sportsField(mb, foot, rng);
    else if (id == "tennis_courts")     tennis(mb, foot, rng);
    else if (id == "basketball_court")  basketball(mb, foot, rng);
    else if (id == "swimming_pool")     pool(mb, foot, rng);
    else if (id == "baseball_park")     baseball(mb, foot, rng);
    else if (id == "race_track")        circuit(mb, foot, rng);
    else if (id == "ice_rink")          iceRink(mb, foot, rng);
    else if (id == "amusement_park")    funfair::park(mb, foot, true, rng);
    else if (id == "funfair")           funfair::park(mb, foot, false, rng);
    else if (id == "golf_course")       golf(mb, foot, rng);
    else return false;
    return true;
}

std::vector<Seat> seats(const std::string& id, const Vec3& foot) {
    std::vector<Seat> out; MeshBuilder mb; Rng rng(1);
    if (id == "golf_course" || id == "amusement_park" || id == "funfair") return out;
    counting = &out; build(mb, id, foot, rng); counting = nullptr;
    return out;
}

} // namespace cityscape::venues
