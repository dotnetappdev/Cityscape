// The hospital, inside: reception and a waiting room at the front, the doctor's
// room on one side, and the ward with its nurses on the other.
#include "agents/indoors.h"

#include "agents/indoor_parts.h"
#include "world/region.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
using namespace indoor;
namespace {
const Color kWall = palette::hex("E4EAE8"), kTeal = palette::hex("2F7F86"), kSheet = palette::hex("F2F5F6"), kBlanket = palette::hex("8FC1CF"), kCurtain = palette::hex("7FB7BE"), kSeat = palette::hex("2E6E8E");

// Head to -z, feet to +z, the mattress top at 0.62.
void bed(MeshBuilder& mb, const Vec3& at, float yaw, bool taken, Rng& rng) {
    mb.pushMatrix(); mb.translate(at); mb.rotateY(yaw); mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.40f, 0}, {0.92f, 0.06f, 2.06f}, kSteel); for (float x : {-0.38f, 0.38f}) for (float z : {-0.86f, 0.86f}) { mb.addCylinder({x, 0.10f, z}, 0.022f, 0.022f, 0.30f, 8, kSteel, false); mb.pushMatrix(); mb.translate({x - 0.02f, 0.06f, z}); mb.rotateZ(-90); mb.addCylinder({}, 0.06f, 0.06f, 0.04f, 12, kDark, true, true); mb.popMatrix(); }
    mb.addChamferedBox({0, 0.36f, -1.05f}, {0.94f, 0.72f, 0.045f}, 0.02f, palette::hex("B98E5E")); mb.addChamferedBox({0, 0.36f, 1.05f}, {0.94f, 0.48f, 0.045f}, 0.02f, palette::hex("B98E5E")); mb.addBox({0, 0.70f, 1.078f}, {0.24f, 0.30f, 0.012f}, kWhite); mb.addBox({0, 0.72f, 1.086f}, {0.18f, 0.18f, 0.006f}, palette::hex("BFD3E2"));
    for (float x : {-0.475f, 0.475f}) for (float y : {0.70f, 0.82f}) mb.addBox({x, y, -0.35f}, {0.022f, 0.022f, 0.95f}, kSteel);
    mb.popSurface(); mb.pushSurface(surfaces::Cloth); mb.addChamferedBox({0, 0.43f, 0}, {0.86f, 0.17f, 1.98f}, 0.05f, kSheet); mb.addFacetedSphere({0, 0.655f, -0.78f}, {0.33f, 0.075f, 0.20f}, 8, 14, kSheet);
    if (taken) {
        // A blanket over whoever is under it, folded down at the chest.
        const int across = 12, along = 16; std::vector<Vec3> p, n; std::vector<Color> c; const auto high = [&](float u, float v) { const float side = u * 2 - 1, body = std::exp(-std::pow(std::fabs(side) * 1.55f, 4.0f)), z = -0.36f + 1.34f * v; const float legs = lerpf(0.215f, 0.150f, saturate((v - 0.25f) * 2.2f)); const float feet = std::exp(-(z - 0.86f) * (z - 0.86f) * 45.0f) * 0.13f; const float drop = std::max(0.0f, std::fabs(side) - 0.86f) * 1.9f; return 0.615f + (legs + feet) * body + 0.007f * std::sin(z * 17.0f + side * 5.0f) - drop; };
        for (int k = 0; k <= along; ++k) for (int i = 0; i <= across; ++i) { const float u = float(i) / across, v = float(k) / along, e = 0.01f; p.push_back({-0.47f + 0.94f * u, high(u, v), -0.36f + 1.34f * v}); n.push_back(Vec3{(high(u - e, v) - high(u + e, v)) / (0.94f * 2 * e), 1.0f, (high(u, v - e) - high(u, v + e)) / (1.34f * 2 * e)}.normalised()); c.push_back(v < 0.09f ? kSheet : palette::shade(kBlanket, i % 4 == 0 ? 0.05f : 0.0f)); }
        for (int k = 0; k < along; ++k) for (int i = 0; i < across; ++i) { const size_t a = size_t(k * (across + 1) + i), b = a + 1, d = a + size_t(across) + 1, e = d + 1; const Mat4& t = mb.matrix(); const auto P = [&](size_t q) { return p[q]; }; const auto N = [&](size_t q) { return (t.transformPoint(p[q] + n[q]) - t.transformPoint(p[q])).normalised(); }; mb.addSmoothTriangle({P(a), P(d), P(b)}, {N(a), N(d), N(b)}, {c[a], c[d], c[b]}); mb.addSmoothTriangle({P(b), P(d), P(e)}, {N(b), N(d), N(e)}, {c[b], c[d], c[e]}); }
    } else mb.addChamferedBox({0, 0.60f, 0.45f}, {0.90f, 0.03f, 1.05f}, 0.02f, kBlanket);
    mb.popSurface();
    // The monitor, a drip, and a cabinet with something on it.
    mb.pushSurface(surfaces::Paint); mb.addCylinder({-0.74f, 0, -0.80f}, 0.02f, 0.02f, 1.15f, 8, kSteel, false); mb.addGroundedBox({-0.74f, 0, -0.80f}, {0.36f, 0.05f, 0.30f}, kSteel); mb.addChamferedBox({-0.74f, 1.12f, -0.80f}, {0.36f, 0.28f, 0.14f}, 0.02f, kWhite); mb.addBox({-0.74f, 1.27f, -0.727f}, {0.30f, 0.20f, 0.008f}, palette::hex("0B1416"));
    if (taken) { const Color green = palette::hex("4CF07A").withAlpha(0.0f), blue = palette::hex("58B6F2").withAlpha(0.0f); float y0 = 0; for (int i = 0; i < 26; ++i) { const float x = -0.865f + 0.0098f * float(i), f = float(i % 13); const float y = f == 5 ? 0.055f : f == 6 ? -0.03f : f == 8 ? 0.015f : 0.0f; mb.addBox({x, 1.31f + (y + y0) * 0.5f, -0.721f}, {0.010f, 0.006f + std::fabs(y - y0), 0.004f}, green); y0 = y; } for (int i = 0; i < 24; ++i) mb.addBox({-0.86f + 0.0104f * float(i), 1.225f + 0.012f * std::sin(float(i) * 0.7f), -0.721f}, {0.011f, 0.006f, 0.004f}, blue); }
    mb.addCylinder({0.70f, 0, -0.88f}, 0.013f, 0.013f, 1.95f, 8, kSteel, true); mb.addGroundedBox({0.70f, 0, -0.88f}, {0.34f, 0.03f, 0.34f}, kSteel); mb.addBox({0.70f, 1.93f, -0.88f}, {0.24f, 0.014f, 0.014f}, kSteel); if (taken) { mb.addChamferedBox({0.79f, 1.60f, -0.88f}, {0.11f, 0.27f, 0.035f}, 0.012f, palette::hex("CFE4EC")); mb.addBox({0.76f, 1.18f, -0.87f}, {0.006f, 0.84f, 0.006f}, palette::hex("CFE4EC")); }
    mb.addChamferedBox({0.76f, 0, -0.40f}, {0.42f, 0.72f, 0.42f}, 0.02f, palette::hex("D9C7A8")); mb.addBox({0.76f, 0.50f, -0.185f}, {0.34f, 0.18f, 0.01f}, palette::hex("C6B08C")); mb.addBox({0.76f, 0.50f, -0.176f}, {0.10f, 0.015f, 0.012f}, kSteel); if (rng.chance(0.6f)) { mb.addCylinder({0.70f, 0.72f, -0.42f}, 0.035f, 0.045f, 0.16f, 12, palette::hex("9CC6D8"), false); for (int i = 0; i < 6; ++i) { const float a = float(i) * 1.05f; mb.addFacetedSphere({0.70f + 0.05f * std::cos(a), 0.98f + 0.04f * float(i % 2), -0.42f + 0.05f * std::sin(a)}, {0.035f, 0.032f, 0.035f}, 6, 8, palette::hex(i % 3 ? "E8C54A" : "D9789B")); mb.addCylinder({0.70f + 0.02f * std::cos(a), 0.84f, -0.42f + 0.02f * std::sin(a)}, 0.004f, 0.004f, 0.13f, 5, palette::hex("4E7A3A"), false); } } else mb.addCylinder({0.80f, 0.72f, -0.38f}, 0.032f, 0.038f, 0.11f, 12, palette::hex("DCECF2"), true);
    mb.popSurface(); mb.popMatrix();
}
} // namespace

void Indoors::wards(uint32_t seed, bool big) {
    Rng rng(int32_t(seed & 0x7FFFFFFF)); blocks_.clear(); spots_.clear(); seats_.clear(); bedside_.clear(); bedsideFace_.clear(); MeshBuilder mb, top; mb.scale(M); top.scale(M);
    W_ = 16.0f; D_ = big ? 20.0f : 13.8f; H_ = 3.0f; doorX_ = -0.2f; const float hw = W_ * 0.5f, hall = 8.0f;
    // A pale floor with a coloured line to follow, as hospitals have.
    mb.pushSurface({105, 0, 66, 0}); const float s = 0.8f; for (int i = 0; float(i) * s < W_; ++i) for (int k = 0; float(k) * s < D_; ++k) { const float x0 = -hw + s * float(i), z0 = s * float(k), z1 = std::min(D_, z0 + s); mb.addFlatQuad({x0 + s * 0.5f, 0, (z0 + z1) * 0.5f}, s - 0.004f, z1 - z0 - 0.004f, palette::shade(palette::hex(z0 < hall ? "C9D3D2" : "D2DAD6"), rng.range(-0.012f, 0.012f))); }
    for (const auto& q : {std::pair{-0.55f, kTeal}, {-0.40f, palette::hex("D9A62E")}}) mb.addFlatQuad({q.first, 0.004f, (0.9f + D_) * 0.5f}, 0.10f, D_ - 1.6f, q.second); mb.popSurface(); mb.addFlatQuad({0, -0.004f, D_ * 0.5f}, W_ + 0.6f, D_ + 0.6f, palette::hex("8E9896"));
    mb.pushSurface(surfaces::Plaster);
    // One stretch of wall, plain below a rail and white above, along x or along z.
    const auto wall = [&](float x0, float z0, float x1, float z1, float from, float to, bool solidly) {
        const Vec3 c{(x0 + x1) * 0.5f, (from + to) * 0.5f, (z0 + z1) * 0.5f}, size{std::max(0.14f, std::fabs(x1 - x0)), to - from, std::max(0.14f, std::fabs(z1 - z0))}; mb.addBox(c, size, kWall); const Vec3 thick{size.x < 0.2f ? size.x + 0.02f : size.x, 0, size.z < 0.2f ? size.z + 0.02f : size.z};
        if (from < 0.05f) { mb.addBox({c.x, 0.07f, c.z}, {thick.x, 0.14f, thick.z}, palette::hex("7E8F90")); if (to > 1.0f) { mb.addBox({c.x, 0.96f, c.z}, {thick.x + 0.02f, 0.13f, thick.z + 0.02f}, palette::hex("B98E5E")); mb.addBox({c.x, 0.52f, c.z}, {thick.x, 0.76f, thick.z}, palette::hex("BFD8D6")); } }
        if (solidly) block(c.x, c.z, size.x, size.z, to); };
    wall(-hw - 0.07f, 0, -hw - 0.07f, D_, 0, H_, false); wall(hw + 0.07f, 0, hw + 0.07f, D_, 0, H_, false); wall(-hw, D_ + 0.07f, hw, D_ + 0.07f, 0, H_, false);
    // The front, glazed.
    const float head = 2.45f, sill = 0.5f, half = 0.85f; mb.addBox({0, (head + H_) * 0.5f, -0.1f}, {W_, H_ - head, 0.2f}, kWall);
    for (const auto& q : {std::pair{-hw, doorX_ - half}, {doorX_ + half, hw}}) { const float x0 = q.first, x1 = q.second; mb.addBox({(x0 + x1) * 0.5f, sill * 0.5f, -0.1f}, {x1 - x0, sill, 0.2f}, kWall); mb.addBox({(x0 + x1) * 0.5f, sill + 0.02f, -0.05f}, {x1 - x0, 0.04f, 0.34f}, kWhite); const int n = int((x1 - x0) / 1.8f + 0.5f); for (int i = 0; i <= n; ++i) mb.addBox({lerpf(x0, x1, float(i) / float(n)), (sill + head) * 0.5f, -0.1f}, {0.06f, head - sill, 0.08f}, kTeal); mb.addBox({(x0 + x1) * 0.5f, head - 0.03f, -0.1f}, {x1 - x0, 0.06f, 0.08f}, kTeal); }
    for (float e : {-half, 0.0f, half}) mb.addBox({doorX_ + e, head * 0.5f, -0.1f}, {0.07f, head, 0.10f}, kTeal); for (float y : {0.05f, 2.15f}) mb.addBox({doorX_, y, -0.1f}, {half * 2, 0.09f, 0.08f}, kTeal); for (float e : {-0.08f, 0.08f}) mb.addBox({doorX_ + e, 1.05f, -0.03f}, {0.025f, 0.5f, 0.03f}, kSteel); mb.addFlatQuad({doorX_, 0.006f, 0.8f}, 1.8f, 1.1f, palette::hex("3A4344"));
    // Between the hall and the rest, with the corridor through the middle.
    const float c0 = -1.5f, c1 = 1.5f; wall(-hw, hall, c0, hall, 0, H_, true); wall(c1, hall, hw, hall, 0, H_, true); mb.addBox({0, 2.72f, hall}, {c1 - c0, 0.56f, 0.14f}, kWall);
    // The ward is open to see into: a low wall with a frame over it. Its way in is by the hall.
    const float w0 = hall + 0.8f, w1 = hall + 2.2f; wall(c0, hall, c0, w0, 0, H_, true); mb.addBox({c0, 2.62f, (w0 + D_) * 0.5f}, {0.14f, 0.76f, D_ - w0}, kWall); wall(c0, w1, c0, D_, 0, 1.0f, true); for (float z = w1; z < D_; z += 1.75f) mb.addBox({c0, 1.6f, z}, {0.09f, 1.3f, 0.07f}, kTeal);
    // The doctor's room, and a treatment room behind it.
    const float d0 = hall + 1.7f, d1 = hall + 3.0f, back = hall + 5.6f; wall(c1, hall, c1, d0, 0, H_, true); mb.addBox({c1, 2.58f, (d0 + d1) * 0.5f}, {0.14f, 0.84f, d1 - d0}, kWall); if (big) wall(c1, back, hw, back, 0, H_, true);
    if (big) { const float t0 = back + 1.6f, t1 = back + 3.0f; wall(c1, d1, c1, t0, 0, H_, true); mb.addBox({c1, 2.58f, (t0 + t1) * 0.5f}, {0.14f, 0.84f, t1 - t0}, kWall); wall(c1, t1, c1, D_, 0, H_, true); } else wall(c1, d1, c1, D_, 0, H_, true);
    for (const auto& q : {std::pair{d0, d1}, {w0, w1}}) for (float z : {q.first, q.second}) mb.addBox({q.first == d0 ? c1 : c0, 1.10f, z}, {0.18f, 2.2f, 0.07f}, palette::hex("B98E5E"));
    mb.popSurface();
    const auto sign = [&](const std::string& what, const Vec3& at, float yaw, const Color& ground) { mb.pushMatrix(); mb.translate(at); mb.rotateY(yaw); mb.addBox({0, 0, 0.012f}, {0.20f + 0.115f * float(what.size()), 0.27f, 0.024f}, ground); words(mb, what, {0, 0, 0.030f}, 0.13f, kWhite); mb.popMatrix(); };
    sign("WARD", {-4.7f, 2.55f, hall - 0.08f}, 180, palette::hex("D09A24")); sign("DOCTOR", {2.35f, 2.45f, hall - 0.08f}, 180, kTeal); sign("DOCTOR", {c1 - 0.08f, 2.36f, (d0 + d1) * 0.5f}, -90, kTeal); sign("WARD", {c0 + 0.08f, 2.60f, (w0 + w1) * 0.5f}, 90, palette::hex("D09A24")); if (big) sign("TREATMENT", {c1 - 0.08f, 2.36f, back + 2.3f}, -90, palette::hex("8C3A46"));

    // Reception, on the left as you come in.
    const float rx = 5.0f, rz = 4.6f; mb.pushSurface(surfaces::Matt); mb.addGroundedBox({rx, 0, rz}, {4.4f, 1.02f, 0.62f}, kTeal); for (int i = 0; i < 6; ++i) mb.addBox({rx - 1.83f + 0.733f * float(i), 0.52f, rz - 0.315f}, {0.66f, 0.80f, 0.012f}, palette::shade(kTeal, -0.14f)); mb.addChamferedBox({rx, 1.02f, rz - 0.05f}, {4.5f, 0.045f, 0.78f}, 0.02f, palette::hex("D9C7A8")); mb.popSurface(); block(rx, rz, 4.5f, 0.78f, 1.1f);
    sign("RECEPTION", {rx + 0.2f, 2.45f, hall - 0.09f}, 180, kTeal); mb.pushSurface(surfaces::Paint); for (float x : {rx - 0.9f, rx + 1.0f}) { mb.pushMatrix(); mb.translate({x, 1.33f, rz + 0.02f}); mb.rotateX(8); mb.addBox({}, {0.50f, 0.32f, 0.03f}, kDark); mb.addBox({0, 0, 0.017f}, {0.46f, 0.28f, 0.004f}, palette::hex("BFE3F2").withAlpha(0.0f)); mb.popMatrix(); mb.addBox({x, 1.12f, rz + 0.02f}, {0.05f, 0.12f, 0.04f}, kDark); } mb.addChamferedBox({rx + 0.1f, 1.065f, rz - 0.1f}, {0.30f, 0.05f, 0.22f}, 0.01f, kWhite); mb.popSurface();
    till_ = {rx - 0.9f, 0, rz - 0.84f}; keeper_ = {rx - 0.9f, 0, rz + 0.78f}; keeperFace_ = 180;
    mb.pushSurface(surfaces::Paint); for (int i = 0; i < 5; ++i) { const float x = rx - 1.6f + 0.8f * float(i); mb.addGroundedBox({x, 0, hall - 0.36f}, {0.76f, 1.35f, 0.5f}, palette::hex("C3CBCD")); for (int k = 0; k < 4; ++k) { mb.addBox({x, 0.20f + 0.32f * float(k), hall - 0.617f}, {0.68f, 0.28f, 0.014f}, palette::hex("D5DCDD")); mb.addBox({x, 0.26f + 0.32f * float(k), hall - 0.63f}, {0.16f, 0.02f, 0.02f}, kSteel); } } mb.popSurface(); block(rx, hall - 0.36f, 4.0f, 0.5f, 1.4f);

    // Rows of chairs, facing each other over a low table.
    const auto chairs = [&](float z, float yaw, int many) { const Vec3 f = facing(yaw); for (int i = 0; i < many; ++i) { const float x = -7.0f + 0.66f * float(i); mb.pushMatrix(); mb.translate({x, 0, z}); mb.rotateY(yaw); mb.pushSurface(surfaces::Paint); mb.addChamferedBox({0, 0.41f, 0.02f}, {0.50f, 0.045f, 0.46f}, 0.03f, kSeat); mb.pushMatrix(); mb.translate({0, 0.70f, -0.23f}); mb.rotateX(-8); mb.addChamferedBox({0, -0.20f, 0}, {0.50f, 0.40f, 0.035f}, 0.03f, kSeat); mb.popMatrix(); for (float e : {-0.22f, 0.22f}) { mb.addBox({e, 0.21f, 0.18f}, {0.025f, 0.42f, 0.025f}, kSteel); mb.addBox({e, 0.21f, -0.18f}, {0.025f, 0.42f, 0.025f}, kSteel); } mb.popSurface(); mb.popMatrix(); block(x, z, 0.52f, 0.50f, 0.95f); seats_.push_back({Vec3{x, 0.445f, z} - f * 0.02f, yaw, Vec3{x, 0, z} + f * 0.62f}); } };
    chairs(1.9f, 0, 7); chairs(5.0f, 180, 7); chairs(7.45f, 180, 6);
    mb.pushSurface(surfaces::Matt); mb.addChamferedBox({-5.0f, 0.40f, 3.45f}, {1.3f, 0.04f, 0.55f}, 0.02f, kWood); for (float x : {-0.58f, 0.58f}) mb.addGroundedBox({-5.0f + x, 0, 3.45f}, {0.05f, 0.40f, 0.45f}, kWood); block(-5.0f, 3.45f, 1.3f, 0.55f, 0.5f); for (int i = 0; i < 5; ++i) { static const char* cover[] = {"B23A2C", "24507A", "E0B23A", "3C7A54", "6A3C78"}; mb.pushMatrix(); mb.translate({-5.45f + 0.22f * float(i), 0.44f, 3.42f + 0.05f * float(i % 2)}); mb.rotateY(rng.range(-20.0f, 20.0f)); mb.addGroundedBox({}, {0.18f, 0.012f, 0.25f}, palette::hex(cover[i])); mb.popMatrix(); } mb.popSurface();
    // A drinks machine, a plant, and notices.
    mb.pushSurface(surfaces::Paint); mb.addChamferedBox({-hw + 0.5f, 0, 6.35f}, {0.80f, 1.85f, 0.85f}, 0.03f, palette::hex("B8322A")); mb.addBox({-hw + 0.905f, 1.15f, 6.35f}, {0.012f, 1.1f, 0.62f}, kCool); for (int r = 0; r < 4; ++r) for (int i = 0; i < 6; ++i) { static const char* tin[] = {"C23A2A", "2A62B0", "3C9A54", "E8A02A"}; mb.addCylinder({-hw + 0.93f, 0.66f + 0.26f * float(r), 6.10f + 0.10f * float(i)}, 0.03f, 0.03f, 0.13f, 10, palette::hex(tin[(r + i) % 4]), true); } block(-hw + 0.5f, 6.35f, 0.86f, 0.9f, 1.9f);
    mb.addCylinder({hw - 0.6f, 0, 1.0f}, 0.20f, 0.26f, 0.46f, 16, kWhite, true); mb.popSurface(); block(hw - 0.6f, 1.0f, 0.5f, 0.5f, 1.4f); for (int i = 0; i < 16; ++i) { const float a = float(i) * 2.4f, r = 0.10f + 0.022f * float(i % 7), y = 0.75f + 0.055f * float(i); mb.pushMatrix(); mb.translate({hw - 0.6f + r * std::cos(a), y, 1.0f + r * std::sin(a)}); mb.rotateY(-a * kRad2Deg); mb.rotateZ(28); mb.addFacetedSphere({0.12f, 0, 0}, {0.20f, 0.012f, 0.065f}, 5, 9, palette::shade(palette::hex("3F7A3C"), rng.range(-0.1f, 0.15f))); mb.popMatrix(); }
    for (int i = 0; i < 4; ++i) { const float x = -6.6f + 1.25f * float(i); mb.addBox({x, 1.62f, hall - 0.085f}, {0.62f, 0.86f, 0.02f}, kWhite); static const char* ink[] = {"2F7F86", "D09A24", "8C3A46", "3C5C94"}; mb.addBox({x, 1.88f, hall - 0.098f}, {0.52f, 0.22f, 0.008f}, palette::hex(ink[i])); for (int k = 0; k < 4; ++k) mb.addBox({x - 0.03f * float(k % 2), 1.66f - 0.09f * float(k), hall - 0.098f}, {0.46f - 0.06f * float(k % 2), 0.025f, 0.006f}, palette::hex("8D9698")); }

    // The ward: beds along the outside wall, and along the inner one past the way in.
    int number = 0; const auto place_ = [&](const Vec3& at, float yaw, bool lies) { bed(mb, at, yaw, lies, rng); const Vec3 f = facing(yaw), r{f.z, 0, -f.x}; const bool across = std::fabs(f.x) > 0.5f; block(at.x, at.z, across ? 2.15f : 1.0f, across ? 1.0f : 2.15f, 0.9f); const Vec3 kit = at - f * 0.8f - r * 0.74f, tray = at - f * 0.4f + r * 0.76f; block(kit.x, kit.z, 0.36f, 0.36f, 1.4f); block(tray.x, tray.z, 0.42f, 0.42f, 0.8f); bedside_.push_back(at + f * 0.30f + r * 0.86f); bedsideFace_.push_back(yaw - 90.0f - 25.0f); if (lies) spots_.push_back({at, yaw, number}); ++number; };
    for (int i = 0; i < (big ? 4 : 2); ++i) { const float z = hall + 1.55f + 2.75f * float(i); place_({-hw + 1.14f, 0, z}, 90, i != 2); if (i) { mb.pushSurface(surfaces::Cloth); for (int k = 0; k < 22; ++k) mb.addGroundedBox({-hw + 0.15f + 0.105f * float(k), 0.32f, z - 1.375f + (k % 2 ? 0.03f : 0.0f)}, {0.11f, 1.75f, 0.035f}, palette::shade(kCurtain, k % 2 ? 0.10f : 0.0f)); mb.popSurface(); mb.addBox({-hw + 1.3f, 2.10f, z - 1.36f}, {2.5f, 0.03f, 0.03f}, kSteel); block(-hw + 1.3f, z - 1.36f, 2.4f, 0.10f, 2.1f); } }
    if (big) for (int i = 0; i < 3; ++i) place_({c0 - 1.24f, 0, hall + 4.3f + 2.75f * float(i)}, -90, i != 1);

    // The doctor's room.
    const float dx = 5.2f, dz = hall + 1.55f; mb.pushSurface(surfaces::Matt); mb.addChamferedBox({dx, 0.72f, dz}, {1.7f, 0.045f, 0.80f}, 0.02f, kWood); for (float e : {-0.78f, 0.78f}) mb.addGroundedBox({dx + e, 0, dz}, {0.06f, 0.72f, 0.70f}, kWood); mb.addGroundedBox({dx + 0.5f, 0.10f, dz}, {0.45f, 0.60f, 0.66f}, palette::shade(kWood, 0.1f)); mb.popSurface(); block(dx, dz, 1.7f, 0.8f, 0.9f);
    mb.pushSurface(surfaces::Paint); mb.pushMatrix(); mb.translate({dx + 0.45f, 1.02f, dz - 0.12f}); mb.rotateY(18); mb.addBox({}, {0.52f, 0.32f, 0.03f}, kDark); mb.addBox({0, 0, 0.017f}, {0.48f, 0.28f, 0.004f}, palette::hex("D5ECF6").withAlpha(0.0f)); mb.popMatrix(); mb.addBox({dx + 0.45f, 0.81f, dz - 0.12f}, {0.05f, 0.12f, 0.04f}, kDark); mb.addBox({dx + 0.35f, 0.755f, dz + 0.16f}, {0.42f, 0.02f, 0.14f}, kDark); mb.addGroundedBox({dx - 0.45f, 0.765f, dz + 0.05f}, {0.21f, 0.01f, 0.30f}, kWhite);
    // Two chairs: the doctor's behind the desk, yours at the side of it.
    const Vec3 dc{dx + 0.1f, 0, dz + 0.85f}; mb.addChamferedBox({dc.x, 0.42f, dc.z}, {0.48f, 0.06f, 0.46f}, 0.03f, kDark); mb.addChamferedBox({dc.x, 0.55f, dc.z + 0.25f}, {0.46f, 0.55f, 0.05f}, 0.03f, kDark); mb.addCylinder({dc.x, 0.06f, dc.z}, 0.03f, 0.03f, 0.36f, 8, kSteel, false); mb.addCylinder({dc.x, 0.03f, dc.z}, 0.28f, 0.06f, 0.05f, 10, kDark, true); block(dc.x, dc.z, 0.5f, 0.5f, 1.0f);
    const Vec3 pc{dx - 1.35f, 0, dz + 0.55f}; mb.addChamferedBox({pc.x, 0.41f, pc.z}, {0.48f, 0.045f, 0.46f}, 0.03f, kSeat); mb.addChamferedBox({pc.x - 0.23f, 0.50f, pc.z}, {0.035f, 0.42f, 0.46f}, 0.02f, kSeat); for (float a : {-0.19f, 0.19f}) for (float b : {-0.19f, 0.19f}) mb.addBox({pc.x + a, 0.21f, pc.z + b}, {0.025f, 0.42f, 0.025f}, kSteel); block(pc.x, pc.z, 0.48f, 0.48f, 0.9f); chair_ = int(seats_.size()); seats_.push_back({{pc.x + 0.02f, 0.445f, pc.z}, 90, {pc.x, 0, pc.z + 0.62f}, 1});
    // An eye chart, a couch to lie on, scales and a sink.
    mb.addBox({hw - 0.02f, 1.70f, hall + 1.5f}, {0.03f, 0.95f, 0.55f}, kWhite); { static const char* row[] = {"E", "FP", "TOZ", "LPED", "PECFD"}; for (int i = 0; i < 5; ++i) { mb.pushMatrix(); mb.translate({hw - 0.04f, 2.06f - 0.17f * float(i), hall + 1.5f}); mb.rotateY(-90); words(mb, row[i], {}, 0.13f - 0.018f * float(i), kDark); mb.popMatrix(); } }
    mb.popSurface(); mb.pushSurface(surfaces::Cloth); mb.addChamferedBox({hw - 0.45f, 0.52f, hall + 3.9f}, {0.72f, 0.12f, 1.95f}, 0.04f, kSeat); mb.addBox({hw - 0.45f, 0.645f, hall + 3.9f}, {0.52f, 0.008f, 1.94f}, kSheet); mb.popSurface(); mb.pushSurface(surfaces::Paint); mb.addGroundedBox({hw - 0.45f, 0, hall + 3.9f}, {0.64f, 0.52f, 1.75f}, palette::hex("C3CBCD")); block(hw - 0.45f, hall + 3.9f, 0.75f, 2.0f, 0.7f);
    mb.addGroundedBox({3.4f, 0, back - 0.33f}, {2.6f, 0.86f, 0.5f}, kWhite); mb.addChamferedBox({3.4f, 0.86f, back - 0.33f}, {2.65f, 0.04f, 0.55f}, 0.01f, palette::hex("AEB9BB")); mb.addBox({2.7f, 0.905f, back - 0.33f}, {0.5f, 0.012f, 0.34f}, kSteel); mb.addCylinder({2.7f, 0.90f, back - 0.14f}, 0.014f, 0.014f, 0.26f, 8, kSteel, true); mb.addBox({2.7f, 1.15f, back - 0.22f}, {0.022f, 0.022f, 0.17f}, kSteel); for (int i = 0; i < 6; ++i) mb.addCylinder({3.4f + 0.17f * float(i), 0.90f, back - 0.30f}, 0.045f, 0.045f, 0.10f + 0.03f * float(i % 3), 12, palette::hex(i % 2 ? "DCECF2" : "E8C98A"), true); mb.addBox({3.4f, 1.85f, back - 0.20f}, {2.6f, 0.62f, 0.30f}, kWhite); for (int i = 0; i < 4; ++i) mb.addBox({2.42f + 0.65f * float(i), 1.85f, back - 0.357f}, {0.60f, 0.56f, 0.012f}, palette::hex("D9E2E3")); block(3.4f, back - 0.33f, 2.65f, 0.56f, 1.0f);
    mb.popSurface();
    if (big) { // The treatment room: a table under a great lamp, and a machine.
        const float tx = 5.0f, tz = back + 3.3f; mb.pushSurface(surfaces::Paint); mb.addGroundedBox({tx, 0, tz}, {0.5f, 0.78f, 0.9f}, kSteel); mb.popSurface(); mb.pushSurface(surfaces::Cloth); mb.addChamferedBox({tx, 0.78f, tz}, {0.72f, 0.10f, 2.05f}, 0.04f, palette::hex("2C5F66")); mb.popSurface(); block(tx, tz, 0.75f, 2.1f, 0.95f); mb.pushSurface(surfaces::Paint);
        mb.addCylinder({tx, 2.05f, tz}, 0.52f, 0.40f, 0.13f, 26, kWhite, true); for (int i = 0; i < 7; ++i) { const float a = float(i) * kTwoPi / 6, r = i == 6 ? 0.0f : 0.30f; mb.addCylinder({tx + r * std::cos(a), 2.035f, tz + r * std::sin(a)}, 0.10f, 0.10f, 0.02f, 14, kCool, true, true); } mb.addCylinder({tx, 2.18f, tz}, 0.03f, 0.03f, 0.82f, 8, kSteel, false);
        mb.addChamferedBox({tx + 1.5f, 0, tz + 0.7f}, {0.62f, 1.35f, 0.62f}, 0.03f, palette::hex("CBD6D8")); mb.addBox({tx + 1.185f, 1.08f, tz + 0.7f}, {0.012f, 0.32f, 0.46f}, palette::hex("0B1416")); for (int i = 0; i < 20; ++i) mb.addBox({tx + 1.176f, 1.10f + 0.06f * std::sin(float(i) * 0.9f), tz + 0.51f + 0.02f * float(i)}, {0.006f, 0.010f, 0.021f}, palette::hex("4CF07A").withAlpha(0.0f)); block(tx + 1.5f, tz + 0.7f, 0.64f, 0.64f, 1.4f);
        mb.addBox({tx - 1.3f, 0.86f, tz - 0.3f}, {0.75f, 0.03f, 0.45f}, kSteel); for (float a : {-0.33f, 0.33f}) for (float b : {-0.19f, 0.19f}) mb.addBox({tx - 1.3f + a, 0.43f, tz - 0.3f + b}, {0.02f, 0.86f, 0.02f}, kSteel); for (int i = 0; i < 7; ++i) mb.addBox({tx - 1.58f + 0.09f * float(i), 0.882f, tz - 0.3f}, {0.018f, 0.012f, 0.17f + 0.03f * float(i % 3)}, kWhite); block(tx - 1.3f, tz - 0.3f, 0.8f, 0.5f, 0.95f); mb.popSurface(); }

    top.pushSurface(surfaces::Matt); top.addQuad({-hw - 0.2f, H_, -0.2f}, {hw + 0.2f, H_, -0.2f}, {hw + 0.2f, H_, D_ + 0.2f}, {-hw - 0.2f, H_, D_ + 0.2f}, palette::hex("E8EAE8")); for (float z = 1.4f; z < D_ - 0.4f; z += 2.3f) for (float x : {-6.6f, -4.0f, 0.0f, 3.4f, 6.4f}) { top.addBox({x, H_ - 0.012f, z}, {1.25f, 0.024f, 0.36f}, kWhite); top.addBox({x, H_ - 0.026f, z}, {1.15f, 0.006f, 0.28f}, kCool); } top.popSurface();
    mb.toMesh(room_); top.toMesh(ceiling_); chart();
}

void Indoors::admit(const BuildingInstance& b, const Life& me, const AgentManager& agents, float hour, bool wet) {
    building_ = b.id; kind_ = Kind::Hospital; const bool big = b.def->id != "clinic"; title_ = big ? (region::uk() ? "City Infirmary" : "City General Hospital") : "Health clinic"; const uint32_t seed = uint32_t(b.id) * 2654435761u + uint32_t(b.origin.x * 31 + b.origin.z);
    rng_ = Rng(int32_t(seed & 0x7FFFFFFF)); wards(seed, big); street(seed); batch_ = ActorBatch{}; bodies_.clear(); people_.clear(); waiting_.clear(); basket_.clear(); exit_ = Exit::None; on_ = true; served_ = gaveUp_ = sold_ = 0; mySeat_ = -1; tickets_ = myTicket_ = 0; doctorWith_ = -1; menu_ = treated_ = false; seeing_ = 0;
    at_ = {doorX_, 0, 0.95f}; yaw_ = face_ = 0; pitch_ = -8; pace_ = 0; fade_ = 0.7f; clock_ = 0; noteFor_ = 0;
    const std::vector<Someone> found = residents(agents, seed, 24, hour, wet); size_t next = 0; const auto take = [&] { return found[next++ % found.size()]; };
    Someone desk = take(); desk.doing = Doing::Keep; desk.at = keeper_; desk.face = 180; desk.role = CitizenRole::Resident; people_.push_back(desk);
    Someone doc = take(); doc.doing = Doing::Doctor; doc.coat = true; doc.at = {5.3f, 0.445f, 8.0f + 1.55f + 0.83f}; doc.face = 180; doctor_ = "Dr " + doc.name.substr(doc.name.rfind(' ') == std::string::npos ? 0 : doc.name.rfind(' ') + 1); doc.name = doctor_; people_.push_back(doc);
    for (int i = 0; i < (big ? 2 : 1); ++i) { Someone n = take(); n.role = CitizenRole::Medic; n.name = "Nurse " + n.name.substr(0, n.name.find(' ')); n.spot = i * 3 % int(bedside_.size()); n.at = bedside_[size_t(n.spot)]; n.face = bedsideFace_[size_t(n.spot)]; n.doing = Doing::Tend; n.left = 3.0f + 4.0f * float(i); people_.push_back(n); }
    for (const Spot& s : spots_) { Someone p = take(); const Vec3 f = facing(s.face); p.doing = Doing::Bed; p.role = CitizenRole::Resident; p.at = s.at + f * 0.80f + Vec3{0, 0.655f, 0}; p.face = s.face; p.look.expecting = false; people_.push_back(p); }
    const int here = hour < 7.0f || hour > 21.0f ? 2 : big ? 5 : 3; for (int i = 0; i < here; ++i) { Someone p = take(); p.seat = (i * 5 + int(seed % 3u)) % chair_; while (seats_[size_t(p.seat)].who >= 0) p.seat = (p.seat + 1) % chair_; seats_[size_t(p.seat)].who = 1; p.at = seats_[size_t(p.seat)].at; p.face = seats_[size_t(p.seat)].face; p.doing = Doing::Sit; p.left = 1e6f; p.ticket = ++tickets_; people_.push_back(p); }
    for (int i = 0; i < 3; ++i) waiting_.push_back(take()); spots_.clear();       // nobody browses in here
    cues_.push_back(Player::Cue::Door); say(me.health < 99 ? "Check in at reception, on your left, to see the doctor." : "Reception is on your left. The wards are straight on.", 7); place(me);
}

// What the people in here do, on top of queueing and sitting down.
bool Indoors::care(Someone& s, int index, float dt) {
    const Vec3 door{doorX_, 0, 0.45f}; Seat& chair = seats_[size_t(chair_)];
    switch (s.doing) {
        case Doing::Bed: return true;
        case Doing::Doctor: {
            // Calls whoever has waited longest, as soon as the last has gone.
            if (doctorWith_ < 0) seeing_ = std::max(0.0f, seeing_ - dt); s.pose = citizenmesh::kSit; s.face = turnTo(s.face, doctorWith_ >= 0 && mySeat_ == chair_ ? 235.0f : 180.0f, dt * 3);
            if (doctorWith_ < 0 && seeing_ <= 0) { int who = -1, first = 1 << 30; for (int i = 0; i < int(people_.size()); ++i) if (const Someone& p = people_[size_t(i)]; p.doing == Doing::Sit && p.ticket > 0 && p.ticket < first) { first = p.ticket; who = i; } if (myTicket_ > 0 && myTicket_ < first) who = kYou;
                if (who == kYou) { doctorWith_ = kYou; myTicket_ = 0; say(doctor_ + " will see you now. Through the opening, first on the left.", 9); cues_.push_back(Player::Cue::Whistle); }
                else if (who >= 0) { doctorWith_ = who; Someone& p = people_[size_t(who)]; p.ticket = 0; seats_[size_t(p.seat)].who = -1; p.at = seats_[size_t(p.seat)].step; p.seat = -1; p.doing = Doing::Called; send(p, chair.step); } }
            return true; }
        case Doing::Called: if (goes(s, dt)) { s.doing = Doing::Seen; s.at = chair.at; s.face = chair.face; s.left = rng_.range(6.0f, 10.0f); } return true;
        case Doing::Seen: s.left -= dt; if (s.left <= 0) { ++served_; doctorWith_ = -1; seeing_ = 2.5f; s.at = chair.step; s.doing = Doing::Leave; send(s, door); } return true;
        case Doing::Rounds: if (goes(s, dt)) { s.doing = Doing::Tend; s.left = rng_.range(4.0f, 9.0f); } return true;
        case Doing::Tend: s.pace = 0; s.face = turnTo(s.face, bedsideFace_[size_t(s.spot)], dt * 5); s.left -= dt; s.pose = s.left > 1.0f ? citizenmesh::kWork : citizenmesh::kStand;
            if (s.left <= 0) { int to = s.spot; for (int i = 0; i < 12; ++i) { to = rng_.range(0, int(bedside_.size())); bool taken = to == s.spot; for (const Someone& o : people_) taken = taken || (&o != &s && (o.doing == Doing::Rounds || o.doing == Doing::Tend) && o.spot == to); if (!taken) break; to = s.spot; } if (to == s.spot) { s.left = 3; break; } s.spot = to; s.doing = Doing::Rounds; s.pose = citizenmesh::kStand; send(s, bedside_[size_t(to)]); } return true;
        default: (void)index; return false;
    }
    return true;
}

std::string Indoors::standing(const Life& me) const {
    if (doctorWith_ == kYou) return mySeat_ == chair_ ? "With " + doctor_ : doctor_ + " is waiting for you";
    if (myTicket_ > 0) { int before = doctorWith_ >= 0 ? 1 : 0; for (const Someone& s : people_) before += s.doing == Doing::Sit && s.ticket > 0 && s.ticket < myTicket_; return before == 0 ? "You are next" : before == 1 ? "One person in front of you" : std::to_string(before) + " people in front of you"; }
    return me.health > 95 ? "You are in good health" : me.health > 60 ? "You could do with a check-up" : "You are hurt. See a doctor";
}

void Indoors::visit(const Player::Controls& c, Life& me, float dt) {
    view_.hint = "Shift walk faster   V view   Esc leave"; const int cost = region::uk() ? 0 : me.health < 50 ? 30 : 15; const auto line = [](int i) { return std::string(i ? "" : ""); }; (void)line;
    if (menu_) {
        // At the desk.
        const bool ill = myTicket_ == 0 && doctorWith_ != kYou; std::vector<std::pair<std::string, int>> all; if (ill) all.push_back({"See the doctor" + (cost ? "   " + cash(cost) : std::string(", free")), 0}); all.push_back({"Work a shift here", 1}); all.push_back({"Take out an ambulance", 2}); all.push_back({"Take the helicopter", 3}); all.push_back({"Nothing, thank you", 4});
        view_.detail = people_[0].name + ": \"Hello, how can I help?\""; for (const auto& q : all) view_.choices.push_back(q.first);
        if (c.pick >= 0 && c.pick < int(all.size())) { menu_ = false; switch (all[size_t(c.pick)].second) {
            case 0: { if (cost > me.cash) { say("You need " + cash(cost) + " and only have " + cash(me.cash) + ". A shift at work would help.", 6); cues_.push_back(Player::Cue::Miss); break; }
                // Next after whoever is in there now, so that you do not sit about for long.
                myTicket_ = 1 << 20; int first = 1 << 30; for (const Someone& s : people_) if (s.doing == Doing::Sit && s.ticket > 0) first = std::min(first, s.ticket); if (first < 1 << 30) { for (Someone& s : people_) if (s.ticket > 0) s.ticket += 1; myTicket_ = first; tickets_ += 1; } say("\"Take a seat, and the doctor will call you.\"", 6); cues_.push_back(Player::Cue::Kick); break; }
            case 1: exit_ = Exit::Work; break; case 2: exit_ = Exit::Ambulance; break; case 3: exit_ = Exit::Helicopter; break; default: break; } }
        return;
    }
    if (mySeat_ == chair_ && doctorWith_ == kYou) {
        const float was = seeing_; seeing_ += dt; view_.prompt = ""; const auto at = [&](float t) { return was < t && seeing_ >= t; };
        if (at(0.2f)) say(doctor_ + ": \"Come in, sit down. Let's have a look at you.\"", 3.2f);
        if (at(3.4f)) say(doctor_ + (me.health > 95 ? ": \"Heart, lungs, all good. There's nothing wrong with you.\"" : me.health > 60 ? ": \"A few bumps and bruises. This will sort you out.\"" : ": \"You've been in the wars. Hold still.\""), 3.2f);
        if (at(6.6f)) { me.cash -= std::min(cost, me.cash); if (cost) cues_.push_back(Player::Cue::Cash); me.health = 100; me.energy = std::min(100.0f, me.energy + 25); treated_ = true; ++served_; cues_.push_back(Player::Cue::Goal); say(cost ? "Good as new. That came to " + cash(cost) + "." : "Good as new, and nothing to pay.", 5); doctorWith_ = -1; seeing_ = 3.0f; seats_[size_t(chair_)].who = 1; at_ = seats_[size_t(chair_)].step; mySeat_ = -1; }
        return;
    }
    if (doctorWith_ == kYou) { const Vec3 to = seats_[size_t(chair_)].at; view_.target = true; view_.goal = "Doctor's room"; view_.far = flat(at_, to) / 12.0f; view_.bearing = std::remainder(yaw_ - std::atan2(to.x - at_.x, to.z - at_.z) * kRad2Deg, 360.0f); }
    if (mySeat_ >= 0) return;
    const Vec3 f = facing(yaw_); const auto weigh = [&](const Vec3& p, float reach) { const Vec3 d{p.x - at_.x, 0, p.z - at_.z}; const float q = d.length(); return q > reach ? 9.0f : q + 0.35f * (1.0f - (q > 0.05f ? dot(d / q, f) : 1.0f)); };
    float best = 5.0f; int what = 0, which = -1; const auto offer = [&](float w, int k, int i) { if (w < best) { best = w; what = k; which = i; } };
    offer(weigh({doorX_, 0, 0.1f}, 1.1f), 1, 0); offer(weigh(till_ + Vec3{0, 0, 0.4f}, 1.5f) - 0.5f, 2, 0); if (doctorWith_ == kYou) offer(weigh(seats_[size_t(chair_)].at, 1.3f) - 0.6f, 6, 0);
    for (int i = 1; i < int(people_.size()); ++i) if (people_[size_t(i)].doing != Doing::Away) { const Someone& s = people_[size_t(i)]; const bool lies = s.doing == Doing::Bed; offer(weigh(lies ? s.at - facing(s.face) * 1.2f : s.at, lies ? 1.7f : s.doing == Doing::Doctor ? 1.7f : 0.95f) + (lies ? 0.0f : 0.22f), 4, i); }
    for (int i = 0; i < chair_; ++i) if (seats_[size_t(i)].who < 0) offer(weigh(seats_[size_t(i)].at, 0.85f) + 0.1f, 5, i);
    if (what == 1) { view_.prompt = "E  leave"; if (c.use) { exit_ = Exit::Door; cues_.push_back(Player::Cue::Door); } }
    else if (what == 2) { view_.prompt = "E  talk to reception"; if (c.use) menu_ = true; }
    else if (what == 6) { view_.prompt = "E  sit down with " + doctor_; if (c.use) { mySeat_ = chair_; face_ = seats_[size_t(chair_)].face; yaw_ = 60; pitch_ = -4; pace_ = 0; seeing_ = 0; } }
    else if (what == 5) { view_.prompt = "E  sit down"; if (c.use) { mySeat_ = which; seats_[size_t(which)].who = 99; face_ = seats_[size_t(which)].face; pace_ = 0; } }
    else if (what == 4) {
        Someone& s = people_[size_t(which)]; view_.prompt = "E  talk to " + s.name; if (c.use) {
            static const char* bedside[] = {"They say I can go home on Friday.", "The food isn't as bad as people say.", "The nurses have been so kind.", "I fell off a ladder. Never again.", "It's nice to have a visitor.", "I'm feeling much better today."}; static const char* waits[] = {"I've had this cough for weeks.", "How long have you been waiting?", "I hate needles.", "It's probably nothing.", "My back is killing me."}; static const char* nurse[] = {"Just doing my rounds.", "We're rushed off our feet today.", "Visiting is fine, but keep it quiet.", "This one is on the mend."};
            const uint32_t k = s.seed + uint32_t(s.said++); std::string says = s.doing == Doing::Bed ? bedside[k % 6u] : s.doing == Doing::Tend || s.doing == Doing::Rounds ? nurse[k % 4u] : s.doing == Doing::Doctor ? (doctorWith_ >= 0 && doctorWith_ != kYou ? "I'm with a patient. Please check in at reception." : "Please check in at reception, and I'll call you.") : waits[k % 5u]; say(s.name + ": \"" + says + "\"", 5); } }
}

} // namespace cityscape
