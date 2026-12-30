#include "agents/bowling.h"
#include "agents/furniture.h"
#include "agents/indoors.h"

#include <algorithm>
#include <cmath>

namespace cityscape::bowling {

void Rack::set() {
    int n = 0; for (int row = 0; row < 4; ++row) for (int i = 0; i <= row; ++i) { pins[size_t(n)] = Pin{}; pins[size_t(n)].x = 0.3048f * (float(i) - float(row) * 0.5f); pins[size_t(n)].z = kHead + 0.264f * float(row); ++n; }
}

int Rack::step(Ball& b, float dt) {
    int over = 0; const int parts = std::max(1, int(std::ceil(dt * 400.0f))); const float h = dt / float(parts);
    // A knock along (nx, nz): how hard the pin is sent off that way.
    const auto knock = [&](Pin& p, float nx, float nz, float v) { p.vx += nx * v; p.vz += nz * v; if (p.down) return; if (v < 0.22f) { p.vx = p.vz = 0; return; } p.down = true; ++over; const float s = std::max(0.01f, std::hypot(p.vx, p.vz)); p.dirX = p.vx / s; p.dirZ = p.vz / s; p.fall = 1.2f + std::min(6.0f, v * 2.2f); };
    for (int part = 0; part < parts; ++part) {
        if (b.z > 9.0f && !b.gutter) b.vx += b.hook * h; b.x += b.vx * h; b.z += b.vz * h; b.turned += b.vz * h / kBall;
        if (!b.gutter && b.z < kHead + 1.2f && std::fabs(b.x) > kHalf) b.gutter = true; if (b.gutter) { b.x += ((b.x > 0 ? 0.645f : -0.645f) - b.x) * std::min(1.0f, h * 14.0f); b.vx = 0; }
        if (!b.gutter) for (Pin& p : pins) if (!p.gone) { const float dx = p.x - b.x, dz = p.z - b.z, d = std::hypot(dx, dz), reach = kBall + kPin; if (d >= reach || d < 1e-5f) continue; const float nx = dx / d, nz = dz / d, into = (b.vx - p.vx) * nx + (b.vz - p.vz) * nz; if (into <= 0) continue; const float j = 1.90f * into / (1.0f / 6.6f + 1.0f / 1.55f); knock(p, nx, nz, j / 1.55f); b.vx -= nx * j / 6.6f; b.vz -= nz * j / 6.6f; }
        for (Pin& p : pins) if (p.down && !p.gone) {
            p.fall += 16.0f * h * (0.4f + std::sin(p.tilt)); p.tilt = std::min(1.5708f, p.tilt + p.fall * h); p.x += p.vx * h; p.z += p.vz * h; const float s = std::hypot(p.vx, p.vz), slow = std::max(0.0f, s - (p.tilt > 1.4f ? 1.5f : 0.5f) * h); if (s > 1e-5f) { p.vx *= slow / s; p.vz *= slow / s; }
            if (std::fabs(p.x) > 0.80f) { p.x = p.x > 0 ? 0.80f : -0.80f; p.vx *= -0.55f; } if (p.z > kHead + 1.45f) { p.gone = true; continue; }
            // It is as long as it is tall once it is over, and takes others with it.
            const float len = kTall * std::sin(p.tilt); for (Pin& q : pins) if (!q.gone && !q.down) { const float rx = q.x - p.x, rz = q.z - p.z, u = std::clamp(rx * p.dirX + rz * p.dirZ, 0.0f, len), cx = rx - p.dirX * u, cz = rz - p.dirZ * u, d = std::hypot(cx, cz); if (d >= kPin * 2 || d < 1e-5f) continue; const float nx = cx / d, nz = cz / d, sweep = p.fall * u * 1.2f, into = p.vx * nx + p.vz * nz + (p.dirX * nx + p.dirZ * nz) * sweep; if (into <= 0.05f) continue; knock(q, nx, nz, into * 0.70f); p.vx -= nx * into * 0.60f; p.vz -= nz * into * 0.60f; }
        }
    }
    return over;
}

bool Rack::still() const { for (const Pin& p : pins) if (p.down && !p.gone && (p.tilt < 1.55f || std::hypot(p.vx, p.vz) > 0.05f)) return false; return true; }

Where where(const std::vector<uint8_t>& r) {
    const size_t n = r.size(); size_t i = 0; Where w; for (int f = 0; f < 9; ++f) { w.frame = f; if (i == n) return w; if (r[i] == 10) { ++i; continue; } if (i + 1 == n) { w.ball = 1; w.fresh = false; return w; } i += 2; }
    w.frame = 9; const size_t left = n - i; if (left == 0) return w; const int a = r[i]; if (left == 1) { w.ball = 1; w.fresh = a == 10; return w; } const int b = r[i + 1]; if (left == 2 && (a == 10 || a + b == 10)) { w.ball = 2; w.fresh = b == 10 || (a != 10 && a + b == 10); return w; } w.ball = 2; w.over = true; return w;
}

int totals(const std::vector<uint8_t>& r, std::array<int, 10>& out) {
    out.fill(-1); size_t i = 0; const size_t n = r.size(); int sum = 0; for (int f = 0; f < 10; ++f) { if (i >= n) break; const bool strike = r[i] == 10, pair = i + 1 < n; const size_t need = strike || (pair && r[i] + r[i + 1] == 10) ? 3 : 2; if (i + need > n) break; for (size_t k = 0; k < need; ++k) sum += r[i + k]; out[size_t(f)] = sum; i += strike ? 1 : 2; } return sum;
}

std::array<std::array<char, 3>, 10> marks(const std::vector<uint8_t>& r) {
    std::array<std::array<char, 3>, 10> m; for (auto& f : m) f.fill(' '); size_t i = 0; const size_t n = r.size(); const auto one = [](int v) { return v == 10 ? 'X' : v == 0 ? '-' : char('0' + v); };
    for (size_t f = 0; f < 9 && i < n; ++f) { if (r[i] == 10) { m[f][1] = 'X'; ++i; continue; } m[f][0] = one(r[i]); if (i + 1 < n) m[f][1] = r[i] + r[i + 1] == 10 ? '/' : one(r[i + 1]); i += 2; }
    int stood = 10; for (size_t k = 0; k < 3 && i < n; ++k, ++i) { const int v = r[i]; m[9][k] = stood < 10 && v == stood ? '/' : one(v); stood = v == stood ? 10 : stood - v; if (stood <= 0) stood = 10; } return m;
}

} // namespace cityscape::bowling

// ---------------------------------------------------------------------------
//  The bowling alley: six lanes, five of them busy, and one for you.
// ---------------------------------------------------------------------------
namespace cityscape {
using namespace indoor;
namespace {
constexpr float F = 12.5f;                              // the foul line
const float kLane[6] = {5.38f, 3.62f, 0.88f, -0.88f, -3.62f, -5.38f};
const char* kHue[] = {"C2261E", "2A6FD0", "7A2FB0", "1E9A5A", "E07A1E", "D83A8C"};
Color lit(const char* c, float a = 0.0f) { return palette::hex(c).withAlpha(a); }
const Surface kPolish{34, 0, 130, 0};

void pin(MeshBuilder& mb) {
    static const float y[] = {0, 0.02f, 0.06f, 0.114f, 0.17f, 0.215f, 0.255f, 0.285f, 0.315f, 0.343f, 0.365f, 0.378f}, r[] = {0.026f, 0.031f, 0.046f, 0.0605f, 0.052f, 0.033f, 0.0235f, 0.0245f, 0.031f, 0.0325f, 0.024f, 0.008f}; const Color c = palette::hex("F6F5F0"), red = palette::hex("C8201C"); mb.pushSurface(Surface{40, 0, 120, 0});
    for (int i = 0; i < 11; ++i) mb.addCylinder({0, y[i], 0}, r[i], r[i + 1], y[i + 1] - y[i], 18, c, i == 10); for (float at : {0.238f, 0.262f}) mb.addCylinder({0, at, 0}, 0.0285f, 0.0265f, 0.010f, 18, red, false); mb.popSurface();
}
void ball(MeshBuilder& mb, const Color& c) { mb.pushSurface(Surface{26, 0, 150, 0}); mb.addFacetedSphere({}, {bowling::kBall, bowling::kBall, bowling::kBall}, 14, 24, c); mb.popSurface(); for (const Vec3& q : {Vec3{-0.018f, 0, 0}, {0.018f, 0, 0}, {0, 0, -0.045f}}) { const Vec3 at = Vec3{q.x, 0.10f, q.z}.normalised() * (bowling::kBall + 0.0005f); mb.addFacetedSphere(at, {0.011f, 0.004f, 0.011f}, 5, 10, palette::hex("0C0C0E")); } }
}

void Indoors::layLanes(MeshBuilder& mb, MeshBuilder& top, Rng& rng) {
    W_ = 14.6f; D_ = 32.8f; H_ = 3.7f; const float hw = W_ * 0.5f; const Color night = palette::hex("241C44"), wood = palette::hex("D9B27A"), red = palette::hex("C2392C"), teal = palette::hex("1F8A8C"); const Solid solid_ = [&](float x, float z, float w, float d, float tall) { block(x, z, w, d, tall); };
    // Carpet by the door, boards from the seats to the foul line.
    mb.pushSurface(surfaces::Cloth); mb.addFlatQuad({0, 0, 3.6f}, W_, 7.2f, palette::hex("2A2350")); static const char* fleck[] = {"E23A8C", "2C9FE0", "F0C52E", "4CC77A"}; for (int i = 0; i < 70; ++i) { mb.pushMatrix(); mb.translate({rng.range(-hw + 0.2f, hw - 0.2f), 0.004f, rng.range(0.4f, 7.0f)}); mb.rotateY(rng.range(0.0f, 360.0f)); mb.addFlatQuad({}, i % 3 ? 0.30f : 0.13f, i % 3 ? 0.03f : 0.13f, palette::hex(fleck[i % 4])); mb.popMatrix(); } mb.popSurface();
    mb.pushSurface(kPolish); boards(mb, -hw, 7.2f, hw, F, wood, rng); mb.addFlatQuad({0, 0.006f, F - 0.03f}, W_, 0.05f, palette::hex("1A1A1C"));
    for (int i = 0; i < 6; ++i) {
        const float x = kLane[i]; for (int b = 0; b < 26; ++b) { const float w = 1.054f / 26.0f, at = x - 0.527f + w * (float(b) + 0.5f); for (int part = 0; part < 3; ++part) { const float z0 = F + (part == 0 ? 0.0f : part == 1 ? 4.6f + 0.35f * float(b % 2) : 17.6f), z1 = F + (part == 0 ? 4.6f + 0.35f * float(b % 2) : part == 1 ? 17.6f : 19.4f); mb.addFlatQuad({at, 0, (z0 + z1) * 0.5f}, w, z1 - z0, palette::shade(palette::hex(part == 1 ? "D8A868" : "E6C692"), rng.range(-0.05f, 0.05f))); } }
        for (int k = 0; k < 7; ++k) { const float at = x + 0.1317f * float(k - 3), z = F + 4.7f - 0.22f * std::fabs(float(k - 3)); mb.addTriangle({at - 0.028f, 0.003f, z - 0.15f}, {at, 0.003f, z + 0.05f}, {at + 0.028f, 0.003f, z - 0.15f}, palette::hex("4A2A18")); mb.addTriangle({at + 0.028f, 0.003f, z - 0.15f}, {at, 0.003f, z + 0.05f}, {at - 0.028f, 0.003f, z - 0.15f}, palette::hex("4A2A18")); } for (int k = 0; k < 7; ++k) if (k != 3) mb.addFlatQuad({x + 0.1317f * float(k - 3), 0.002f, F - 3.6f}, 0.025f, 0.025f, palette::hex("4A2A18"));
        for (float e : {-1.0f, 1.0f}) { for (int k = 0; k < 6; ++k) { const float a0 = kPi * float(k) / 6.0f, a1 = kPi * float(k + 1) / 6.0f; const auto at = [&](float a, float z) { return Vec3{x + e * 0.645f - 0.118f * std::cos(a), -0.085f * std::sin(a), z}; }; mb.addQuad(at(a0, F), at(a0, F + 19.4f), at(a1, F + 19.4f), at(a1, F), palette::hex("3A3D46")); } mb.addBox({x + e * 0.785f, -0.01f, F + 9.7f}, {0.045f, 0.06f, 19.4f}, palette::hex("20202A")); mb.addBox({x + e * 0.785f, 0.024f, F + 8.8f}, {0.022f, 0.012f, 17.4f}, lit(i % 2 ? "FF4FA8" : "4FB4FF")); }
    }
    mb.popSurface(); mb.addFlatQuad({0, -0.10f, F + 10.0f}, W_ + 0.4f, 21.0f, palette::hex("15131E")); mb.addBox({0, -0.05f, F + 0.01f}, {W_, 0.10f, 0.02f}, kDark);
    for (int p = 0; p < 2; ++p) mb.addGroundedBox({p ? 2.25f : -2.25f, -0.1f, F + 9.7f}, {1.08f, 0.13f, 19.4f}, palette::hex("2A2540")); for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({e * (hw - 0.55f), -0.1f, F + 9.7f}, {1.12f, 0.13f, 19.4f}, palette::hex("2A2540")); mb.addGroundedBox({0, -0.1f, F + 9.7f}, {0.14f, 0.12f, 19.4f}, palette::hex("2A2540")); block(0, F + 10.2f, W_, 20.2f, 0.12f);
    // Walls, lights along them, and the hood over the pins.
    mb.pushSurface(surfaces::Plaster); Walls w{mb, H_, night, kDark, solid_}; w.glazed(-hw, -0.1f, -0.95f, -0.1f, 0.25f, 3.0f, {{-hw + 0.4f, -1.3f}}, kDark); w.glazed(0.95f, -0.1f, hw, -0.1f, 0.25f, 3.0f, {{1.3f, hw - 0.4f}}, kDark); w.stretch(-0.95f, -0.1f, 0.95f, -0.1f, 2.6f, H_); for (float e : {-0.95f, 0.0f, 0.95f}) mb.addBox({e, 1.3f, -0.1f}, {0.07f, 2.6f, 0.10f}, kDark); w.run(-hw - 0.07f, -0.2f, -hw - 0.07f, D_, {}, false); w.run(hw + 0.07f, -0.2f, hw + 0.07f, D_, {}, false); mb.popSurface(); mb.addFlatQuad({0, 0.006f, 0.85f}, 2.0f, 1.2f, palette::hex("33363A")); things_.push_back({{0, 0, 0.1f}, Leave, 1.1f, {}, 0, 0});
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * (hw - 0.02f), 2.72f, D_ * 0.5f}, {0.03f, 0.04f, D_ - 0.4f}, lit("FF4FA8")); mb.addBox({e * (hw - 0.02f), 2.84f, D_ * 0.5f}, {0.03f, 0.04f, D_ - 0.4f}, lit("4FB4FF")); for (int i = 0; i < 7; ++i) { Piece p(mb, {e * hw, 1.55f, F + 1.8f + 2.5f * float(i)}, e > 0 ? -90.0f : 90.0f); mb.addFacetedSphere({0, 0, 0.02f}, {0.52f, 0.52f, 0.02f}, 4, 30, palette::hex(kHue[i % 6])); for (int k = 0; k < 3; ++k) { const float a = -0.5f + 0.5f * float(k); mb.pushMatrix(); mb.translate({0.17f * (float(k) - 1.0f), -0.30f, 0.05f}); mb.rotateZ(-a * 24.0f); mb.scale({1.25f, 1.45f, 0.10f}); pin(mb); mb.popMatrix(); } } }
    const float hz = F + 17.45f; mb.addGroundedBox({0, 0.86f, hz + 0.10f}, {W_, H_ - 0.86f, 0.20f}, palette::hex("1C1638")); { Piece p(mb, {0, 0, hz - 0.01f}, 180); mb.addBox({0, 2.10f, 0}, {W_ - 0.1f, 2.30f, 0.012f}, lit("2A1A5C", 0.15f)); for (int i = 0; i < 19; ++i) { const float a = kPi * float(i) / 18.0f; mb.pushMatrix(); mb.translate({0, 1.02f, 0.008f}); mb.rotateZ(a * kRad2Deg); if (i % 2) mb.addBox({3.4f, 0, 0}, {5.4f, 0.16f, 0.004f}, lit("5A2F9A", 0.1f)); mb.popMatrix(); }
        for (int i = 0; i < 46; ++i) { const float x = rng.range(-6.9f, 6.9f), y = rng.range(1.1f, 3.15f); mb.addBox({x, y, 0.012f}, {0.035f, 0.035f, 0.004f}, lit(i % 3 ? "FFE9A8" : "7FD0FF")); } for (float e : {-1.0f, 1.0f}) for (int k = 0; k < 3; ++k) { mb.pushMatrix(); mb.translate({e * (4.3f + 0.75f * float(k)), 1.12f, 0.03f}); mb.rotateZ(e * (-10.0f + 9.0f * float(k))); mb.scale({4.6f, 4.6f, 0.2f}); pin(mb); mb.popMatrix(); } mb.addFacetedSphere({0, 1.05f + 0.35f, 0.02f}, {0.30f, 0.30f, 0.03f}, 6, 26, lit("FF4FA8", 0.2f)); words(mb, "STRIKE CITY", {0, 2.35f, 0.03f}, 0.62f, lit("FFE14A")); words(mb, "TEN-PIN BOWLING", {0, 1.88f, 0.03f}, 0.19f, lit("7FE0FF")); }
    mb.addBox({0, 0.90f, hz + 0.32f}, {W_, 0.05f, 0.10f}, lit("FFF6E0")); mb.addGroundedBox({0, -0.1f, D_ - 0.15f}, {W_, 1.3f, 0.10f}, palette::hex("0B0A10")); mb.addBox({0, 0.95f, D_ - 1.5f}, {W_, 0.04f, 3.0f}, palette::hex("0F0E16")); for (float x : {hw - 0.5f, 2.25f, -2.25f, -hw + 0.5f}) mb.addGroundedBox({x, 0, F + 18.7f}, {x > 5 || x < -5 ? 1.0f : 1.05f, 0.9f, 2.4f}, palette::hex("141220")); mb.addGroundedBox({0, 0, F + 18.7f}, {0.10f, 0.9f, 2.4f}, palette::hex("141220"));
    // Between each pair of lanes, the balls come back.
    for (float x : {4.5f, 0.0f, -4.5f}) { mb.pushSurface(kPolish); mb.addChamferedBox({x, 0, F - 2.7f}, {0.42f, 0.62f, 1.7f}, 0.08f, palette::hex("2C2A3A")); mb.addChamferedBox({x, 0, F - 1.7f}, {0.46f, 0.80f, 0.5f}, 0.10f, red); for (float e : {-0.17f, 0.17f}) mb.addBox({x + e, 0.65f, F - 2.75f}, {0.04f, 0.05f, 1.5f}, kSteel); mb.popSurface(); for (int i = 0; i < 5; ++i) { mb.pushMatrix(); mb.translate({x + (i % 2 ? 0.06f : -0.06f), 0.74f, F - 3.35f + 0.22f * float(i)}); mb.rotateX(35.0f * float(i)); ball(mb, palette::hex(kHue[(i + int(x + 9)) % 6])); mb.popMatrix(); } block(x, F - 2.5f, 0.50f, 2.1f, 0.9f); }
    // The screens over the lanes.
    for (int i = 0; i < 6; ++i) { const float x = kLane[i]; mb.addBox({x, 2.86f, F + 0.60f}, {1.70f, 0.74f, 0.08f}, kDark); for (float e : {-0.5f, 0.5f}) mb.addBox({x + e, 3.45f, F + 0.60f}, {0.03f, 0.5f, 0.03f}, kDark); Piece p(mb, {x, 2.86f, F + 0.555f}, 180); mb.addBox({}, {1.62f, 0.66f, 0.004f}, lit("10183A")); mb.addBox({0, 0.245f, 0.003f}, {1.62f, 0.17f, 0.002f}, lit(i == 2 ? "B0206A" : "1E4FA0")); words(mb, "LANE " + std::to_string(i + 1) + (i == 2 ? "   YOU" : ""), {0, 0.245f, 0.006f}, 0.085f, lit("FFFFFF")); for (int f = 0; f < 10; ++f) { const float at = -0.70f + 0.1555f * float(f); mb.addBox({at, 0.005f, 0.003f}, {0.146f, 0.27f, 0.002f}, lit("22306A")); mb.addBox({at, 0.055f, 0.004f}, {0.146f, 0.006f, 0.002f}, lit("5A72C0")); } }
    // The desk with the shoes on the left, and something to eat on the right.
    for (int s = 0; s < 2; ++s) {
        const float x = s ? -4.5f : 4.5f; const Color c = s ? teal : red; mb.pushSurface(surfaces::Matt); mb.addGroundedBox({x, 0, 4.2f}, {4.2f, 1.02f, 0.60f}, c); mb.addChamferedBox({x, 1.02f, 4.17f}, {4.3f, 0.045f, 0.74f}, 0.02f, palette::hex("E8E2D6")); mb.addGroundedBox({x, 0, 6.05f}, {5.4f, H_, 0.12f}, palette::shade(night, 0.06f)); mb.popSurface(); mb.addBox({x, 0.50f, 3.89f}, {3.9f, 0.05f, 0.02f}, lit(s ? "5AE0D8" : "FF7A4A")); block(x, 4.2f, 4.3f, 0.74f, 1.1f); block(x, 6.05f, 5.4f, 0.14f, H_); mb.addBox({x + 1.2f, 1.31f, 4.28f}, {0.46f, 0.30f, 0.03f}, kDark); mb.addBox({x + 1.2f, 1.12f, 4.28f}, {0.05f, 0.12f, 0.04f}, kDark);
        { Piece p(mb, {x, 2.95f, 5.97f}, 180); mb.addBox({}, {3.9f, 0.52f, 0.05f}, kDark); words(mb, s ? "SNACK BAR" : "SHOES AND LANES", {0, 0, 0.032f}, s ? 0.28f : 0.22f, lit(s ? "8AF0E8" : "FFD23E")); }
        if (!s) { for (int r = 0; r < 5; ++r) { mb.addBox({x, 0.55f + 0.38f * float(r), 5.84f}, {4.4f, 0.03f, 0.30f}, kWood); for (int k = 0; k < 14; ++k) for (float e : {-0.055f, 0.055f}) { const Vec3 at{x - 2.0f + 0.31f * float(k) + e, 0.565f + 0.38f * float(r), 5.82f}; mb.addChamferedBox(at, {0.085f, 0.07f, 0.26f}, 0.025f, palette::hex(e < 0 ? "C8302A" : "2A4A9A")); mb.addGroundedBox(at + Vec3{0, 0, -0.01f}, {0.09f, 0.018f, 0.28f}, palette::hex("F0E8D8")); } } }
        else { mb.addChamferedBox({x + 1.3f, 1.06f, 5.78f}, {0.7f, 0.9f, 0.4f}, 0.04f, red); mb.addGroundedBox({x, 0, 5.75f}, {4.6f, 1.04f, 0.46f}, palette::hex("8E969A")); for (int k = 0; k < 9; ++k) { mb.addCylinder({x - 1.9f + 0.24f * float(k), 1.05f, 5.72f}, 0.04f, 0.05f, 0.16f, 12, palette::hex(k % 3 == 0 ? "D83A2C" : k % 3 == 1 ? "F4F0E4" : "2A9A8C"), true); } static const char* eat[] = {"BURGER  $6", "HOT DOG  $5", "NACHOS  $5"}; for (int k = 0; k < 3; ++k) { Piece p(mb, {x - 1.35f + 1.35f * float(k), 2.25f, 5.97f}, 180); mb.addBox({}, {1.2f, 0.42f, 0.03f}, lit("FFF2D0", 0.2f)); words(mb, eat[k], {0, 0, 0.02f}, 0.10f, palette::hex("7A1E18")); } }
        lines__.push_back({{x, 0, 3.45f}, 0, s ? -1 : -2, 4.0f}); things_.push_back({{x, 0, 3.9f}, s ? Kiosk : Shoes, 1.4f, {}, 0, 0});
    }
    // Seats behind the lanes, and racks of balls.
    for (float x : {4.5f, 0.0f, -4.5f}) { mb.pushSurface(surfaces::Cloth); for (int k = 0; k < 4; ++k) { const float at = x + 0.68f * (float(k) - 1.5f); mb.addChamferedBox({at, 0.36f, 8.0f}, {0.62f, 0.12f, 0.52f}, 0.05f, k % 2 ? teal : red); mb.addChamferedBox({at, 0.44f, 7.72f}, {0.62f, 0.50f, 0.10f}, 0.04f, k % 2 ? teal : red); seats_.push_back({{at, 0.47f, 8.0f}, 0, {at, 0, 8.68f}}); } mb.popSurface(); mb.addGroundedBox({x, 0, 7.95f}, {2.5f, 0.36f, 0.30f}, kDark); block(x, 7.95f, 2.76f, 0.70f, 0.95f); }
    for (float e : {-1.0f, 1.0f}) { for (int r = 0; r < 3; ++r) { mb.addBox({e * (hw - 0.22f), 0.30f + 0.36f * float(r), 8.0f}, {0.30f, 0.03f, 1.9f}, kSteel); for (int k = 0; k < 7; ++k) { mb.pushMatrix(); mb.translate({e * (hw - 0.22f), 0.425f + 0.36f * float(r), 7.2f + 0.26f * float(k)}); mb.rotateZ(e * 30.0f + 40.0f * float(k)); ball(mb, palette::hex(kHue[(r * 5 + k * 2 + (e > 0)) % 6])); mb.popMatrix(); } } for (float z : {7.05f, 8.95f}) mb.addGroundedBox({e * (hw - 0.22f), 0, z}, {0.30f, 1.25f, 0.05f}, kDark); block(e * (hw - 0.22f), 8.0f, 0.40f, 2.0f, 1.3f); }
    for (int i = 0; i < 6; ++i) if (i != 2) kit_.push_back({{kLane[i] + (i % 2 ? -0.35f : 0.35f), 0, F - 2.4f}, 0, 5 + i}); things_.push_back({{kLane[2], 0, F - 2.3f}, Bowl, 1.5f, {}, 0, 0}); spots_ = {{{1.2f, 0, 5.0f}, 0, 0}, {{-1.0f, 0, 6.6f}, 0, 0}, {{0.4f, 0, 2.6f}, 180, 0}, {{2.25f, 0, 9.4f}, 0, 0}, {{-2.25f, 0, 9.6f}, 0, 0}}; where_ = "Shoes on the left, then lane 3";
    top.pushSurface(surfaces::Matt); top.addQuad({-hw - 0.2f, H_, -0.2f}, {hw + 0.2f, H_, -0.2f}, {hw + 0.2f, H_, D_ + 0.2f}, {-hw - 0.2f, H_, D_ + 0.2f}, palette::hex("191430")); for (float z : {2.2f, 5.0f}) for (float x = -5.4f; x < 6; x += 2.7f) { top.addCylinder({x, H_ - 0.05f, z}, 0.26f, 0.26f, 0.05f, 22, kWhite, false); top.addFacetedSphere({x, H_ - 0.05f, z}, {0.22f, 0.03f, 0.22f}, 5, 20, kGlow); } for (int i = 0; i < 4; ++i) for (float x : {-4.5f, 0.0f, 4.5f}) top.addBox({x, H_ - 0.03f, 9.0f + 5.6f * float(i)}, {0.10f, 0.03f, 4.6f}, lit(i % 2 ? "7A5AFF" : "FF6AC0")); top.popSurface();
    for (int i = 0; i < 6; ++i) { Alley& a = alleys_[size_t(i)]; a = Alley{}; a.x = kLane[i]; a.t = 1.5f + 2.7f * float(i); a.skill = 0.35f + 0.13f * float((seed_ + uint32_t(i) * 7u) % 5u); if (i == 2) continue; const int played = int((seed_ / 7u + uint32_t(i) * 5u) % 9u); for (int k = 0; k < played; ++k) { const int b = rng.range(4, 11); a.rolls.push_back(uint8_t(b)); if (b < 10) a.rolls.push_back(uint8_t(rng.range(0, 11 - b))); } } bowling_ = false;
}

void Indoors::throwBall(Alley& a, float from, float across, float speed) { a.ball = {}; a.ball.x = from; a.ball.z = 0.1f; a.ball.vx = across; a.ball.vz = speed; a.phase = 2; a.t = 0; a.before = a.rack.standing(); a.felled = 0; const float d = at_.z > F - 6 ? 1.0f : 0.0f; if (d > 0 && std::fabs(a.x - at_.x) < 3.0f) cues_.push_back(Player::Cue::Roll); }

void Indoors::runLanes(float dt) {
    for (int i = 0; i < 6; ++i) {
        Alley& a = alleys_[size_t(i)]; const bool yours = i == 2; Someone* who = nullptr; if (!yours) for (Someone& s : people_) if (s.doing == Doing::Tend && s.spot <= -10 && kit_[size_t(-10 - s.spot)].good == 5 + i) who = &s;
        const float side = i % 2 ? -0.35f : 0.35f; if (who) { who->pace = 0; who->pose = citizenmesh::kStand; } a.t += dt;
        switch (a.phase) {
            case 0: if (yours) break; if (who) { const float back = clampf(a.t / 1.6f, 0, 1); if (back < 1 && who->at.z > F - 2.35f) { who->at = {a.x + side, 0, F - 0.7f - 1.7f * back}; who->face = 180; who->pace = 1.1f; who->stride += dt * 1.1f * M / citizenmesh::kStride; } else who->face = turnTo(who->face, 0, dt * 5); if (a.t > 1.8f) who->pose = citizenmesh::kWork; } if (a.t > 4.5f + 1.1f * float(i % 3)) { a.phase = 1; a.t = 0; } break;
            case 1: { const float u = clampf(a.t / 1.25f, 0, 1); if (who) { who->at = {a.x + side * (1 - u) + 0.22f * u, 0, F - 2.4f + 1.7f * u}; who->face = 0; who->pace = 1.5f; who->stride += dt * 1.5f * M / citizenmesh::kStride; } if (yours) { at_ = {a.x + stance_ + 0.24f, 0, F - 3.0f + 2.45f * u}; face_ = 0; pace_ = 1.9f; stride_ += dt * 1.9f * M / citizenmesh::kStride; }
                if (u >= 1) { if (yours) { const float power = charge_, wild = power > 0.88f ? 0.16f : power < 0.25f ? 0.05f : 0.012f, speed = 5.6f + 4.2f * power; pace_ = 0; throwBall(a, stance_, std::tan(aimAt_ * kDeg2Rad) * speed + rng_.range(-wild, wild), speed); }
                    else { float aim = rng_.chance(0.5f) ? 0.09f : -0.09f; if (a.rack.standing() < 10) { float z = 99; for (const bowling::Pin& p : a.rack.pins) if (!p.down && !p.gone && p.z < z) { z = p.z; aim = p.x; } } const float speed = rng_.range(6.4f, 8.6f), from = rng_.range(-0.2f, 0.2f), miss = (1.05f - a.skill) * 0.30f; throwBall(a, from, (aim + rng_.range(-miss, miss) + rng_.range(-miss, miss) - from) * speed / 18.2f, speed); } } break; }
            case 2: { if (yours) { a.ball.vx -= strafe_ * 0.22f * dt; } const int over = a.rack.step(a.ball, dt); a.felled += over; if (over && (yours || (at_.z > F - 6 && std::fabs(a.x - at_.x) < 3.0f)) && a.felled - over < 3) cues_.push_back(Player::Cue::Pins); if (a.ball.z > bowling::kHead + 1.4f || a.t > 9) { a.phase = 3; a.t = 0; } break; }
            case 3: { bowling::Ball none; none.x = 9; a.felled += a.rack.step(none, dt); if (a.t < 0.7f || (!a.rack.still() && a.t < 3)) break; const bowling::Where was = bowling::where(a.rolls); const int stood = a.rack.standing(), felled = std::clamp(a.before - stood, 0, 10); a.rolls.push_back(uint8_t(felled)); a.strike = felled == 10; a.spare = !a.strike && stood == 0; a.fresh = bowling::where(a.rolls).fresh || stood == 0; (void)was; a.last = felled; a.told = false; a.phase = 4; a.t = 0; break; }
            case 4: if (who && (a.strike || a.spare) && a.t < 1.8f) who->pose = citizenmesh::kCheer; if (a.t > 1.25f) { a.rack.clear(); if (a.fresh && !a.reset) { a.rack.set(); a.reset = true; } } if (a.t > 2.4f) { a.phase = 0; a.t = 0; a.reset = false; if (!yours && bowling::where(a.rolls).over) a.rolls.clear(); } break;
            default: break;
        }
    }
}

void Indoors::bowl(const Player::Controls& c, Life& me, float dt) {
    Alley& a = alleys_[2]; std::array<int, 10> sum; const int score = bowling::totals(a.rolls, sum); const bowling::Where w = bowling::where(a.rolls); me.fun = std::min(100.0f, me.fun + 1.5f * dt); strafe_ = c.side;
    view_.title = "Lane 3"; view_.score = score; view_.detail = w.over ? "Game over" : "Frame " + std::to_string(w.frame + 1) + (w.ball == 0 ? ", first ball" : w.ball == 1 ? ", second ball" : ", last ball"); view_.hint = a.phase == 2 ? "A D to curl it" : "A D step across   Mouse or Shift + A D to aim   Hold Space, let go to bowl   Esc stop";
    if (a.phase == 0 && !w.over) {
        if (c.run) aimAt_ = clampf(aimAt_ - c.side * 1.6f * dt, -3.0f, 3.0f); else stance_ = clampf(stance_ - c.side * 0.45f * dt, -0.45f, 0.45f); aimAt_ = clampf(aimAt_ - c.turn * 0.05f, -3.0f, 3.0f); at_ = {a.x + stance_ + 0.24f, 0, F - 3.0f}; yaw_ = face_ = 0; pace_ = 0;
        if (c.held) { if (!charging_) { charging_ = true; rising_ = 0; } rising_ += dt * 0.85f; const float u = std::fmod(rising_, 2.0f); charge_ = u < 1 ? u : 2 - u; } else if (charging_) { charging_ = false; a.phase = 1; a.t = 0; }
        if (charging_) { view_.power = charge_; view_.from = 0.45f; view_.to = 0.88f; } view_.prompt = charging_ ? "Let go to bowl" : "Hold Space to swing";
    }
    if (a.phase == 4 && !a.told) {
        a.told = true; static const char* good[] = {"What a ball!", "All ten!", "Perfect!"}; if (a.strike) { say(std::string("Strike! ") + good[a.rolls.size() % 3], 3); cues_.push_back(Player::Cue::Goal); } else if (a.spare) { say("Spare!", 3); cues_.push_back(Player::Cue::Goal); } else if (a.ball.gutter && a.last == 0) { say("Gutter ball.", 2.5f); cues_.push_back(Player::Cue::Miss); } else say(a.last == 0 ? "Not one." : a.last == 1 ? "One down." : std::to_string(a.last) + " down.", 2.5f);
        if (bowling::where(a.rolls).over) { const int all = bowling::totals(a.rolls, sum); const bool record = all > bowlBest_; bowlBest_ = std::max(bowlBest_, all); me.fun = std::min(100.0f, me.fun + 25.0f); me.energy = std::max(0.0f, me.energy - 6.0f); say("You scored " + std::to_string(all) + (all == 300 ? ". A perfect game!" : record ? ", your best today." : ".") + (all >= 150 ? " The desk gives you $10 for a good game." : ""), 8); if (all >= 150) { me.cash += 10; cues_.push_back(Player::Cue::Cash); } pass_ = 0; }
    }
    // Watching from behind, then down the lane after the ball, and back again.
    const bool chase = a.phase == 2 || a.phase == 3 || (a.phase == 4 && a.t < 1.2f); const Vec3 eye = chase ? Vec3{a.x * 0.98f, 1.0f, F + std::min(std::max(a.ball.z - 3.0f, -3.4f), 16.35f)} : Vec3{a.x - 0.25f, 1.92f, F - 5.5f}, to = chase ? Vec3{a.x, 0.20f, F + std::min(a.ball.z + 3.0f, 18.6f)} : Vec3{a.x, 1.05f, F + 10.0f}; const float k = std::min(1.0f, dt * (chase ? 9.0f : 4.0f)); bowlEye_ += (eye - bowlEye_) * k; bowlTo_ += (to - bowlTo_) * k;
    if (c.back || (w.over && a.phase == 0)) { bowling_ = false; charging_ = false; at_ = {a.x, 0, F - 3.0f}; yaw_ = face_ = 180; if (w.over) a.rolls.clear(); if (a.phase == 1) a.phase = 0; }
}

void Indoors::startBowling(Life& me) {
    (void)me; if (!pass_) { say("You need shoes and a lane first. Ask at the desk by the door."); return; } Alley& a = alleys_[2]; bowling_ = true; charging_ = false; stance_ = aimAt_ = charge_ = 0; if (a.phase == 0 && bowling::where(a.rolls).over) a.rolls.clear(); bowlEye_ = {a.x - 0.25f, 1.92f, F - 5.5f}; bowlTo_ = {a.x, 1.05f, F + 10.0f}; at_ = {a.x + 0.24f, 0, F - 3.0f}; yaw_ = face_ = 0; pace_ = 0; say("Lane 3 is yours. Aim just to one side of the front pin.", 5);
}

void Indoors::drawLanes() {
    const auto scaled = [](auto&& f) { return [f](MeshBuilder& mb) { mb.scale(M); f(mb); }; }; const int stand = thing(2500, scaled([](MeshBuilder& mb) { pin(mb); })); const auto at = [](const Vec3& p) { return Mat4::translation(p * M); };
    for (int i = 0; i < 6; ++i) {
        const Alley& a = alleys_[size_t(i)]; const bool sweeping = a.phase == 4; const float t = a.t, up = !sweeping ? 0.0f : t < 0.45f ? 0.0f : t < 0.85f ? (t - 0.45f) / 0.4f : t < 1.7f ? 1.0f : std::max(0.0f, 1.0f - (t - 1.7f) / 0.6f);
        const float bar = !sweeping || t > 1.75f ? -9.0f : t < 0.85f ? bowling::kHead - 0.32f : bowling::kHead - 0.32f + 1.5f * std::min(1.0f, (t - 0.85f) / 0.4f);
        for (const bowling::Pin& p : a.rack.pins) if (!p.gone) { if (p.down) { const Vec3 axis{p.dirZ, 0, -p.dirX}; const float yaw = std::atan2(p.dirX, p.dirZ); (void)axis; const float push = sweeping && bar > p.z ? bar - p.z : 0.0f; batch_.place(stand, at({a.x + p.x, 0.045f * std::sin(p.tilt), F + p.z + push}) * Mat4::rotationY(yaw) * Mat4::rotationX(p.tilt)); } else batch_.place(stand, at({a.x + p.x, 0.62f * up, F + p.z})); }
        if (bar > 0) batch_.place(thing(2501, scaled([](MeshBuilder& mb) { mb.addBox({0, 0.13f, 0}, {1.42f, 0.20f, 0.05f}, palette::hex("2A2F45")); mb.addBox({0, 0.13f, -0.028f}, {1.30f, 0.05f, 0.006f}, palette::hex("E8B422")); for (float e : {-0.68f, 0.68f}) mb.addBox({e, 0.5f, 0}, {0.04f, 0.8f, 0.04f}, kSteel); })), at({a.x, t < 0.35f ? 0.8f * (1 - t / 0.35f) : 0.0f, F + bar}));
        // The ball: in the hand, down the lane, or not there.
        const int mineBall = thing(uint64_t(2510 + i), scaled([i](MeshBuilder& mb) { ball(mb, palette::hex(kHue[i])); })); const Someone* who = nullptr; if (i != 2) for (const Someone& s : people_) if (s.doing == Doing::Tend && s.spot <= -10 && kit_[size_t(-10 - s.spot)].good == 5 + i) who = &s;
        if (a.phase == 2 && a.ball.z < bowling::kHead + 1.6f) batch_.place(mineBall, at({a.x + a.ball.x, a.ball.gutter ? 0.03f : bowling::kBall, F + a.ball.z}) * Mat4::rotationX(a.ball.turned) * Mat4::rotationZ(0.6f));
        else if ((a.phase == 0 && ((i == 2 && bowling_) || (who && a.t > 1.8f))) || a.phase == 1) { const Vec3 p = i == 2 ? at_ : who ? who->at : Vec3{a.x, 0, F - 2}; const float swing = a.phase == 1 ? clampf(a.t / 1.25f, 0, 1) : 0.0f, angle = swing < 0.6f ? -1.5f * swing : -0.9f + (swing - 0.6f) * 3.2f; batch_.place(mineBall, at(a.phase == 1 ? p + Vec3{-0.24f, 0.88f - 0.62f * std::cos(angle), 0.02f + 0.62f * std::sin(angle)} : p + Vec3{-0.10f, 1.02f, 0.30f})); }
        // The score.
        const auto glyph = [&](char ch, float x, float y, float h, bool gold) { if (ch == ' ') return; batch_.place(thing(uint64_t(2560 + int(ch) + (gold ? 200 : 0)), scaled([ch, gold](MeshBuilder& mb) { words(mb, std::string(1, ch), {}, 1.0f, lit(gold ? "FFD84A" : "F4F8FF")); })), Mat4::translation(Vec3{a.x, 2.86f + y, F + 0.545f} * M) * Mat4::rotationY(kPi) * Mat4::translation(Vec3{x, 0, 0} * M) * Mat4::scaling({h, h, h})); };
        const auto marks = bowling::marks(a.rolls); std::array<int, 10> sum; const int all = bowling::totals(a.rolls, sum); for (int f = 0; f < 10; ++f) { const float x = -0.70f + 0.1555f * float(f); for (int k = 0; k < 3; ++k) glyph(marks[size_t(f)][size_t(k)], x + (f == 9 ? -0.045f + 0.045f * float(k) : -0.03f + 0.062f * float(k)), 0.097f, 0.055f, false); if (sum[size_t(f)] >= 0) { const std::string n = std::to_string(sum[size_t(f)]); for (size_t k = 0; k < n.size(); ++k) glyph(n[k], x + 0.042f * (float(k) - float(n.size() - 1) * 0.5f), -0.035f, 0.055f, true); } } const std::string n = std::to_string(all); for (size_t k = 0; k < n.size(); ++k) glyph(n[k], 0.12f * (float(k) - float(n.size() - 1) * 0.5f), -0.235f, 0.14f, true);
    }
    if (bowling_ && alleys_[2].phase == 0) { const Alley& a = alleys_[2]; const int dot = thing(2502, scaled([](MeshBuilder& mb) { mb.addTriangle({-0.05f, 0.006f, -0.09f}, {0, 0.006f, 0.09f}, {0.05f, 0.006f, -0.09f}, lit("FFF04A")); mb.addTriangle({0.05f, 0.006f, -0.09f}, {0, 0.006f, 0.09f}, {-0.05f, 0.006f, -0.09f}, lit("FFF04A")); })); const float slope = std::tan(aimAt_ * kDeg2Rad); for (int k = 0; k < 15; ++k) { const float z = 0.5f + 0.75f * float(k) + 0.75f * std::fmod(clock_ * 1.2f, 1.0f), x = stance_ + slope * z; if (std::fabs(x) < 0.5f) batch_.place(dot, at({a.x + x, 0, F + z}) * Mat4::rotationY(aimAt_ * kDeg2Rad)); } }
}
} // namespace cityscape
