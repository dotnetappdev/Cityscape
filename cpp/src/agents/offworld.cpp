#include "agents/offworld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cityscape {
namespace {
constexpr float kHalf = 84.0f, kCell = 0.5f;            // the land reaches this far each way
constexpr float kLanderDeck = 0.62f;
constexpr int   kModules = 12, kModuleCost = 1500;

Vec3  facing(float yaw) { const float a = yaw * kDeg2Rad; return {std::sin(a), 0, std::cos(a)}; }
Vec3  rightOf(const Vec3& f) { return {-f.z, 0, f.x}; }
float glide(float from, float to, float rate, float dt) { return from + (to - from) * (1.0f - std::exp(-rate * dt)); }
float hash(int x, int z) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return float((h ^ (h >> 16)) & 0xFFFFFFu) / float(0xFFFFFF); }
float noise(float x, float z) { const int i = int(std::floor(x)), k = int(std::floor(z)); float u = x - float(i), v = z - float(k); u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); return lerpf(lerpf(hash(i, k), hash(i + 1, k), u), lerpf(hash(i, k + 1), hash(i + 1, k + 1), u), v); }
void rod(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c) { const Vec3 d = b - a; const float n = d.length(); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / n, -1, 1)) * kRad2Deg); mb.addCylinder({}, r, r, n, 7, c, true); mb.popMatrix(); }

const Color kGold = palette::hex("D9A441"), kGrey = palette::hex("B9BEC3"), kDark = palette::hex("2B2F34"), kWhite = palette::hex("F0F2F3"), kLit = palette::hex("FFF2C8").withAlpha(0.0f), kBlue = palette::hex("6FD0FF").withAlpha(0.0f), kPanel = palette::hex("1F3560");

void legs(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Metal);
    mb.pushMatrix(); mb.rotateY(22.5f); mb.addCylinder({0, 0.36f, 0}, 0.46f, 0.46f, 0.27f, 8, kGold, true, true); mb.popMatrix();
    for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.rotateY(45.0f + 90.0f * float(i)); rod(mb, {0, 0.58f, 0.42f}, {0, 0.05f, 0.80f}, 0.024f, kGold); for (float e : {-0.17f, 0.17f}) rod(mb, {e, 0.38f, 0.40f}, {0, 0.18f, 0.71f}, 0.014f, kGrey); mb.addCylinder({0, 0.0f, 0.82f}, 0.11f, 0.08f, 0.04f, 14, kGold, true); mb.popMatrix(); }
    mb.addCylinder({0, 0.14f, 0}, 0.20f, 0.08f, 0.23f, 16, kDark, false);
    for (int i = 0; i < 7; ++i) mb.addBox({0, 0.08f + 0.085f * float(i), 0.86f - 0.052f * float(i)}, {0.16f, 0.014f, 0.02f}, kGrey);
    for (float e : {-0.08f, 0.08f}) rod(mb, {e, 0.02f, 0.89f}, {e, 0.64f, 0.50f}, 0.009f, kGrey);
    mb.popSurface();
}
void cabin(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Paint);
    mb.addChamferedBox({0, 0.63f, 0.0f}, {0.62f, 0.48f, 0.56f}, 0.13f, kGrey); mb.addChamferedBox({0, 0.70f, 0.24f}, {0.40f, 0.34f, 0.20f}, 0.08f, kWhite); mb.addBox({0, 0.76f, 0.345f}, {0.17f, 0.23f, 0.015f}, kDark);
    for (float e : {-1.0f, 1.0f}) { mb.pushSurface(surfaces::Glass); mb.addBox({e * 0.145f, 0.99f, 0.342f}, {0.085f, 0.08f, 0.015f}, palette::hex("31424E").withAlpha(0.06f)); mb.popSurface(); mb.addFacetedSphere({e * 0.37f, 0.84f, -0.04f}, {0.13f, 0.18f, 0.18f}, 8, 12, kGold); for (float z : {-0.26f, 0.22f}) { mb.addBox({e * 0.36f, 0.98f, z}, {0.09f, 0.09f, 0.09f}, kWhite); mb.addCone({e * 0.36f, 1.02f, z}, 0.03f, 0.07f, 7, kDark); } }
    mb.addCylinder({0, 1.11f, -0.02f}, 0.15f, 0.13f, 0.10f, 14, kWhite, true); rod(mb, {-0.2f, 1.1f, -0.15f}, {-0.2f, 1.46f, -0.15f}, 0.01f, kWhite); mb.pushMatrix(); mb.translate({-0.2f, 1.46f, -0.15f}); mb.rotateX(55); mb.addCylinder({0, 0, 0}, 0.02f, 0.13f, 0.05f, 14, kWhite, false); mb.popMatrix();
    mb.addBox({0, 0.90f, 0.352f}, {0.05f, 0.012f, 0.01f}, kLit); mb.popSurface();
}
void rover(MeshBuilder& mb) {
    mb.pushSurface(surfaces::Metal); mb.addBox({0, 0.19f, 0}, {0.30f, 0.03f, 0.78f}, kGrey);
    for (float e : {-1.0f, 1.0f}) for (float z : {-0.30f, 0.30f}) { mb.pushMatrix(); mb.translate({e * 0.235f, 0.12f, z}); mb.rotateZ(90); mb.addCylinder({0, -0.045f, 0}, 0.12f, 0.12f, 0.09f, 16, palette::hex("7E858B"), true, true, kDark); mb.popMatrix(); mb.addBox({e * 0.235f, 0.255f, z}, {0.10f, 0.014f, 0.28f}, palette::hex("C9702F")); rod(mb, {e * 0.12f, 0.19f, z}, {e * 0.2f, 0.12f, z}, 0.014f, kGrey); }
    for (float e : {-0.085f, 0.085f}) { mb.addBox({e, 0.27f, -0.05f}, {0.13f, 0.025f, 0.16f}, palette::hex("8C8F7A")); mb.addBox({e, 0.36f, -0.14f}, {0.13f, 0.17f, 0.02f}, palette::hex("8C8F7A")); }
    mb.addBox({0, 0.27f, 0.17f}, {0.05f, 0.14f, 0.03f}, kDark); mb.addBox({0, 0.35f, 0.18f}, {0.14f, 0.08f, 0.02f}, kDark); mb.addBox({0, 0.27f, -0.30f}, {0.26f, 0.13f, 0.17f}, kWhite); mb.addBox({0.12f, 0.22f, 0.36f}, {0.09f, 0.08f, 0.08f}, kGold);
    rod(mb, {-0.1f, 0.2f, 0.36f}, {-0.1f, 0.62f, 0.36f}, 0.009f, kGrey); mb.pushMatrix(); mb.translate({-0.1f, 0.62f, 0.36f}); mb.rotateX(48); mb.addCylinder({}, 0.015f, 0.15f, 0.05f, 16, kGold, false); mb.addCylinder({0, 0.049f, 0}, 0.149f, 0.016f, 0.0005f, 16, kGold, true); mb.popMatrix(); for (float e : {-0.1f, 0.1f}) mb.addBox({e, 0.2f, 0.395f}, {0.05f, 0.03f, 0.01f}, kLit); mb.popSurface();
}
// Four kinds of base: a dome to live in, a greenhouse, a laboratory and power.
void module(MeshBuilder& mb, int kind) {
    mb.pushSurface(surfaces::Paint);
    if (kind == 0 || kind == 1) {
        const bool green = kind == 1; mb.addCylinder({}, 1.05f, 1.02f, 0.22f, 30, kWhite, true);
        mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({0, 0.2f, 0}, {0.95f, 0.85f, 0.95f}, 14, 28, green ? palette::hex("7FC9A0").withAlpha(0.06f) : palette::hex("9DB4C2").withAlpha(0.06f)); mb.popSurface();
        for (int i = 0; i < 4; ++i) { const float a = float(i) * 45 * kDeg2Rad; for (int k = 0; k < 12; ++k) { const float u = float(k) * kPi / 12, v = float(k + 1) * kPi / 12; const auto P = [&](float t) { return Vec3{std::cos(t) * 0.965f * std::cos(a), 0.2f + std::sin(t) * 0.865f, std::cos(t) * 0.965f * std::sin(a)}; }; rod(mb, P(u), P(v), 0.02f, green ? palette::hex("6FAE5C") : kWhite); } }
        mb.addChamferedBox({0, 0, 1.02f}, {0.46f, 0.52f, 0.5f}, 0.08f, kWhite); mb.addBox({0, 0.23f, 1.275f}, {0.22f, 0.4f, 0.012f}, kDark); mb.addBox({0, 0.47f, 1.28f}, {0.3f, 0.025f, 0.012f}, kLit); for (int i = 0; i < 10; ++i) { const float a = float(i) * kTwoPi / 10 + 0.3f; mb.addBox({std::cos(a) * 1.045f, 0.12f, std::sin(a) * 1.045f}, Vec3{0.05f}, green ? palette::hex("FF7BD0").withAlpha(0.0f) : kLit); }
    } else if (kind == 2) {
        mb.pushMatrix(); mb.translate({0, 0.55f, -1.1f}); mb.rotateX(90); mb.addCylinder({}, 0.46f, 0.46f, 2.2f, 26, kWhite, true, true); for (float y : {0.05f, 0.75f, 1.45f, 2.1f}) mb.addCylinder({0, y, 0}, 0.485f, 0.485f, 0.06f, 26, palette::hex("C9702F"), true, true); mb.popMatrix();
        for (float z : {-0.7f, 0.7f}) for (float e : {-1.0f, 1.0f}) rod(mb, {e * 0.3f, 0.35f, z}, {e * 0.5f, 0, z}, 0.03f, kGrey); for (int i = 0; i < 4; ++i) for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.45f, 0.66f, -0.75f + 0.42f * float(i)}, {0.03f, 0.14f, 0.2f}, kLit); mb.addBox({0, 0.4f, 1.11f}, {0.26f, 0.5f, 0.02f}, kDark); rod(mb, {0.1f, 1.0f, -0.6f}, {0.1f, 1.7f, -0.6f}, 0.012f, kGrey); mb.pushMatrix(); mb.translate({0.1f, 1.7f, -0.6f}); mb.rotateX(-50); mb.addCylinder({}, 0.03f, 0.3f, 0.1f, 20, kWhite, false); mb.popMatrix();
    } else {
        for (int r = 0; r < 2; ++r) for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate({-0.85f + 0.85f * float(i), 0.42f, -0.5f + 1.0f * float(r)}); rod(mb, {0, -0.42f, 0}, {0, 0, 0}, 0.025f, kGrey); mb.rotateX(38); mb.pushSurface(surfaces::Glass); mb.addBox({}, {0.74f, 0.03f, 0.62f}, kPanel); mb.popSurface(); for (float x : {-0.185f, 0.0f, 0.185f}) mb.addBox({x, 0.018f, 0}, {0.01f, 0.005f, 0.62f}, kGrey); mb.addBox({0, 0.018f, 0}, {0.74f, 0.005f, 0.01f}, kGrey); mb.popMatrix(); }
        mb.addChamferedBox({0, 0, 0}, {0.3f, 0.3f, 0.3f}, 0.04f, kWhite); mb.addBox({0, 0.2f, 0.155f}, {0.12f, 0.03f, 0.01f}, kBlue);
    }
    mb.popSurface();
}
} // namespace

// --- the ground ---------------------------------------------------------------

float OffWorld::height(float x, float z) const {
    const float d = std::hypot(x, z), away = saturate((d - 5.0f) / 22.0f); float y = (noise(x * 0.045f + 7, z * 0.045f) - 0.5f) * 7.0f * away + (noise(x * 0.16f, z * 0.16f + 31) - 0.5f) * 1.1f * (0.15f + away) + (noise(x * 0.7f + 90, z * 0.7f) - 0.5f) * 0.10f;
    y += std::pow(saturate((d - 44.0f) / 42.0f), 1.6f) * (world_ == World::Mars ? 15.0f * (0.35f + noise(x * 0.06f, z * 0.06f + 50)) : 11.0f * (0.45f + noise(x * 0.05f, z * 0.05f + 50)));      // hills all round
    if (world_ == World::Mars) y += (std::sin((x + noise(x * 0.1f, z * 0.1f) * 9) * 1.15f + z * 0.4f)) * 0.075f * away;                // wind ripples
    for (const Crater& c : craters_) { const float q = std::hypot(x - c.x, z - c.z) / c.r; if (q > 1.9f) continue; y += q < 1.0f ? c.deep * (q * q - 1.0f) + c.deep * 0.28f * q * q : c.deep * 0.28f * std::pow(1.0f - (q - 1.0f) / 0.9f, 2.0f); }
    return y;
}
Vec3 OffWorld::normal(float x, float z) const { const float e = 0.22f; return Vec3{height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e)}.normalised(); }
Vec3 OffWorld::plot(int i) { static const float p[kModules][2] = {{-6, -7}, {-2.6f, -8.2f}, {0.9f, -8.4f}, {4.6f, -7.6f}, {-7.6f, -10.6f}, {-3.8f, -11.8f}, {0.2f, -12.0f}, {4.2f, -11.4f}, {-9.4f, -6.2f}, {8.0f, -8.8f}, {-1.6f, -15.4f}, {3.0f, -15.2f}}; return {p[i % kModules][0], 0, p[i % kModules][1]}; }

void OffWorld::shape() {
    Rng rng(world_ == World::Mars ? 4433 : 1969); craters_.clear();
    const int many = world_ == World::Mars ? 46 : 150;
    for (int i = 0; i < many; ++i) { const float u = rng.range(0.0f, 1.0f), r = 0.4f + 8.5f * u * u * u * u; const Crater c{rng.range(-kHalf, kHalf), rng.range(-kHalf, kHalf), r, 0.10f + r * (world_ == World::Mars ? 0.13f : 0.19f)}; if (std::hypot(c.x, c.z) < r * 1.9f + 5.0f || (std::fabs(c.x) < 11 + r * 1.9f && c.z < 3 && c.z > -18 - r * 1.9f)) continue; craters_.push_back(c); }
    craters_.push_back({19, 13, 7.5f, 2.0f}); craters_.push_back({-20, 9, 5.0f, 1.3f});
    MeshBuilder mb; const int n = int(kHalf * 2 / kCell) + 1; std::vector<Vec3> p, q; std::vector<Color> c; p.reserve(size_t(n) * n); q.reserve(p.capacity()); c.reserve(p.capacity());
    const Color low = world_ == World::Mars ? palette::hex("8E4A2B") : palette::hex("77756F"), high = world_ == World::Mars ? palette::hex("C98352") : palette::hex("A9A7A0");
    for (int k = 0; k < n; ++k) for (int i = 0; i < n; ++i) { const float x = -kHalf + float(i) * kCell, z = -kHalf + float(k) * kCell; p.push_back({x, height(x, z), z}); q.push_back(normal(x, z)); float fresh = 0; for (const Crater& r : craters_) { const float s = std::hypot(x - r.x, z - r.z) / r.r; if (r.r < 3.0f && s < 2.6f) fresh = std::max(fresh, (1 - std::fabs(s - 1.0f) / 1.6f) * 0.6f); } c.push_back(lerp(lerp(low, high, noise(x * 0.09f + 3, z * 0.09f) * 0.8f + 0.1f), palette::hex(world_ == World::Mars ? "D79A68" : "C9C7C0"), saturate(fresh))); }
    mb.pushSurface(Surface{250, 0, 12, 16}); mb.addGrid(p, q, c, n);
    for (int i = 0; i < 420; ++i) { const float a = rng.range(0.0f, kTwoPi), d = 3.5f + 60.0f * std::pow(rng.range(0.0f, 1.0f), 1.5f), x = std::cos(a) * d, z = std::sin(a) * d; if (std::fabs(x) < 11 && z < -5 && z > -18) continue; const float s = 0.03f + 0.42f * std::pow(rng.range(0.0f, 1.0f), 5.0f); mb.pushMatrix(); mb.translate({x, height(x, z) + s * 0.25f, z}); mb.rotateY(rng.range(0.0f, 360.0f)); mb.addFacetedSphere({}, {s, s * rng.range(0.55f, 0.85f), s * rng.range(0.7f, 1.1f)}, 5, 7, palette::jitter(low, rng, 0.06f), 0.25f, &rng); mb.popMatrix(); }
    mb.popSurface(); mb.toMesh(land_);
}

// --- coming and going ------------------------------------------------------------

void OffWorld::begin(World w, const Ages& ages, uint32_t who) {
    world_ = w; who_ = who; phase_ = Phase::Descent; shape(); batch_ = ActorBatch{};
    const auto suit = [&](int pose) { return batch_.add([&](MeshBuilder& mb) {
        citizenmesh::Kit kit; kit.top = kit.legs = world_ == World::Mars ? palette::hex("E2E0DA") : palette::hex("EEF0F1"); kit.head = kWhite; kit.padded = true; mb.pushMatrix(); mb.scale(Vec3{1.16f, 1.0f, 1.2f}); citizenmesh::build(mb, CitizenRole::Resident, int32_t(who_ & 0x7FFFFFFF), pose, 1, &kit); mb.popMatrix();
        mb.pushSurface(surfaces::Paint); mb.addChamferedBox({0, 0.165f, -0.055f}, {0.10f, 0.135f, 0.06f}, 0.015f, kWhite); mb.addBox({0, 0.25f, -0.086f}, {0.05f, 0.02f, 0.004f}, palette::hex("C9702F")); mb.addFacetedSphere({0, 0.315f, 0.0f}, {0.052f, 0.054f, 0.052f}, 10, 14, kWhite); mb.popSurface(); mb.pushSurface(surfaces::Metal); mb.addFacetedSphere({0, 0.315f, 0.012f}, {0.044f, 0.040f, 0.046f}, 10, 14, palette::hex("E0A83A")); mb.popSurface(); }); };
    for (int i = 0; i < citizenmesh::kPoses; ++i) body_[i] = suit(i);
    lander_ = batch_.add([](MeshBuilder& mb) { legs(mb); cabin(mb); }); descentStage_ = batch_.add([](MeshBuilder& mb) { legs(mb); }); ascent_ = batch_.add([](MeshBuilder& mb) { cabin(mb); mb.addCylinder({0, 0.52f, 0}, 0.11f, 0.05f, 0.11f, 12, kDark, false); }); rover_ = batch_.add([](MeshBuilder& mb) { rover(mb); });
    flag_ = batch_.add([](MeshBuilder& mb) { mb.pushSurface(surfaces::Metal); mb.addCylinder({}, 0.008f, 0.007f, 0.62f, 7, kGrey, true); rod(mb, {0, 0.6f, 0}, {0.33f, 0.6f, 0}, 0.005f, kGrey); mb.popSurface(); const Color navy = palette::hex("21407A"), gold = palette::hex("F0C24A"); for (int i = 0; i < 8; ++i) { const float a = float(i) / 8 * 0.32f, b = float(i + 1) / 8 * 0.32f, za = std::sin(float(i) * 1.1f) * 0.012f, zb = std::sin(float(i + 1) * 1.1f) * 0.012f; const Vec3 p{a, 0.595f, za}, q{b, 0.595f, zb}, r{b, 0.40f, zb}, s{a, 0.40f, za}; const Color c = i < 5 ? navy : palette::hex("F2F2EC"); mb.addQuad(s, r, q, p, c); mb.addQuad(p, q, r, s, c); } mb.addFacetedSphere({0.10f, 0.50f, 0.008f}, {0.042f, 0.042f, 0.012f}, 6, 12, gold); });      // the city's own flag: a sun on blue
    sample_ = batch_.add([](MeshBuilder& mb) { Rng rng(5); mb.addFacetedSphere({0, 0.04f, 0}, {0.07f, 0.055f, 0.06f}, 5, 7, palette::hex("3E86A8"), 0.2f, &rng); mb.addFacetedSphere({0.02f, 0.075f, 0.01f}, {0.03f, 0.035f, 0.03f}, 4, 6, kBlue, 0.2f, &rng); });
    print_ = batch_.add([](MeshBuilder& mb) { mb.addFlatQuad({0, 0.004f, 0}, 0.045f, 0.09f, palette::hex("3A3936")); });
    for (int i = 0; i < 4; ++i) module_[i] = batch_.add([i](MeshBuilder& mb) { module(mb, i); });
    built_ = true; ship_ = {15.0f, height(15, 24) + 24.0f, 24.0f}; shipVel_ = {-0.9f, -0.5f, -1.5f}; shipYaw_ = yaw_ = 212.0f; pitch_ = -22; fuel_ = 100; tiltX_ = tiltZ_ = burn_ = 0; fade_ = 1.5f; clock_ = 0; found_ = 0; planted_ = false; steps_.clear(); built0_ = ages.bases; first_ = false; roverSpeed_ = 0;
    Rng rng(77); samples_.clear(); while (samples_.size() < 5) { const float a = rng.range(0.0f, kTwoPi), d = rng.range(7.0f, 24.0f); const Vec3 s{std::cos(a) * d, 0, std::sin(a) * d}; if (std::fabs(s.x) < 11 && s.z < -4) continue; samples_.push_back({{s.x, height(s.x, s.z), s.z}, false}); }
    pilot_ = false; say("Hold Space to fire the engine. W A S D to steer. Land gently.", 8); place(ages);
}

void OffWorld::settle(Ages& ages, Phase phase, bool built) {
    if (phase == Phase::Descent) { ship_ = {1.6f, height(0, 0) + 6.0f, 1.2f}; shipVel_ = {-0.3f, -1.2f, -0.2f}; pilot_ = true; pitch_ = -10; note_.clear(); noteFor_ = 0; fade_ = 0; return; }
    ship_ = {0, height(0, 0), 0}; shipVel_ = {}; shipYaw_ = 200; phase_ = phase; fade_ = 0; yaw_ = face_ = 200; pitch_ = -6; at_ = {1.4f, 0, 2.9f}; at_.y = height(at_.x, at_.z); rove_ = {2.6f, 0, 0.8f}; rove_.y = height(rove_.x, rove_.z); roverYaw_ = 205; if (built) { ages.bases = std::max(ages.bases, 8); planted_ = true; flagAt_ = {0.4f, 0, 1.75f}; flagAt_.y = height(0.4f, 1.75f); } note_.clear(); noteFor_ = 0; place(ages);
}

// --- each frame -------------------------------------------------------------------

bool OffWorld::solid(const Vec3& p, float r, const Ages& ages) const {
    if (std::hypot(p.x - ship_.x, p.z - ship_.z) < 0.50f + r && p.y < ship_.y + 1.0f) return true;
    for (int i = 0; i < std::min(ages.bases, kModules); ++i) { const Vec3 m = plot(i); if (std::hypot(p.x - m.x, p.z - m.z) < 1.08f + r && p.y < height(m.x, m.z) + 1.0f) return true; }
    return std::fabs(p.x) > kHalf - 14 || std::fabs(p.z) > kHalf - 14;
}

void OffWorld::update(const Player::Controls& given, Ages& ages, int64_t& funds, float dt) {
    Player::Controls c = given;
    if (phase_ != Phase::Descent) pilot_ = false; else if (c.pilot) { pilot_ = !pilot_; say(pilot_ ? "The pilot has her." : "You have her.", 3); }
    if (pilot_) {
        // Down fast at first, then gently, drifting over the landing site.
        const float over = ship_.y - height(ship_.x, ship_.z), off = std::hypot(ship_.x, ship_.z), want = -clampf(over * 0.32f, 0.55f, off > 4 && over < 7 ? 0.0f : 2.4f); c.up = shipVel_.y < want; c.held = false;
        const Vec3 go{clampf(-ship_.x * 0.35f, -1.9f, 1.9f) - shipVel_.x, 0, clampf(-ship_.z * 0.35f, -1.9f, 1.9f) - shipVel_.z}, f = facing(yaw_); c.ahead = clampf(dot(go, f) * 1.6f, -1, 1); c.side = clampf(dot(go, rightOf(f)) * 1.6f, -1, 1);
    }
    dt = std::min(dt, 0.1f); clock_ += dt; fade_ = std::max(0.0f, fade_ - dt); noteFor_ -= dt; view_ = Player::View{}; view_.bars = true; view_.barName[0] = "Air"; view_.bar[0] = 1.0f; burn_ = glide(burn_, 0, 6, dt);
    const float g = gravity(); if (c.view) first_ = !first_; const char* place_ = world_ == World::Mars ? "Mars" : "the Moon";
    if (phase_ == Phase::Descent) {
        yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -75, 10); const Vec3 f = facing(yaw_), r = rightOf(f); const bool fire = (c.up || c.held) && fuel_ > 0;
        const Vec3 push = (f * c.ahead + r * c.side) * (fuel_ > 0 ? 1.0f : 0.0f); if (fire) { burn_ = 1; fuel_ -= dt * 2.3f; } if (push.length() > 0.1f) { fuel_ -= dt * 0.7f; burn_ = std::max(burn_, 0.35f); } fuel_ = std::max(0.0f, fuel_);
        shipVel_ += (Vec3{0, fire ? g * 2.6f : 0, 0} - Vec3{0, g, 0} + push * 1.1f) * dt; if (push.length() < 0.1f) { shipVel_.x *= std::exp(-dt * 0.22f); shipVel_.z *= std::exp(-dt * 0.22f); }
        tiltX_ = glide(tiltX_, push.z * 13, 3, dt); tiltZ_ = glide(tiltZ_, -push.x * 13, 3, dt); ship_ += shipVel_ * dt;
        const float ground = height(ship_.x, ship_.z), over = ship_.y - ground, fall = -shipVel_.y, drift = std::hypot(shipVel_.x, shipVel_.z); const float edge = kHalf - 16; if (std::fabs(ship_.x) > edge) { ship_.x = clampf(ship_.x, -edge, edge); shipVel_.x *= -0.4f; } if (std::fabs(ship_.z) > edge) { ship_.z = clampf(ship_.z, -edge, edge); shipVel_.z *= -0.4f; } if (over > 60) shipVel_.y = std::min(shipVel_.y, 0.0f);
        view_.vehicle = view_.flying = true; view_.speed = std::max(0.0f, fall) * 20; view_.unit = "km/h down"; view_.height = over * 16; view_.throttle = burn_; view_.barName[1] = "Fuel"; view_.bar[1] = fuel_ / 100; view_.target = std::hypot(ship_.x, ship_.z) > 5; view_.goal = "Landing site"; view_.far = std::hypot(ship_.x, ship_.z); view_.bearing = std::remainder(yaw_ - std::atan2(-ship_.x, -ship_.z) * kRad2Deg, 360.0f);
        view_.hint = pilot_ ? "R  take over from the pilot" : "R  let the pilot land her   Esc abandon";
        if (over < 9 && fall > 1.5f) view_.prompt = "Too fast! Hold Space"; else if (over < 9 && drift > 1.1f) view_.prompt = "Sideways too fast. Steer against it";
        if (over <= 0) {
            const bool flat = normal(ship_.x, ship_.z).y > 0.90f; ship_.y = ground;
            if (fall < 2.1f && drift < 1.7f && flat) { shipVel_ = {}; tiltX_ = tiltZ_ = 0; phase_ = Phase::Aboard; cues_.push_back(Player::Cue::Goal); if (world_ == World::Moon) ++ages.flags; else ++ages.marsFlags; say(std::string("You have landed on ") + place_ + "!", 6); rove_ = ship_ + rightOf(facing(shipYaw_)) * 2.3f; if (solid(rove_, 0.4f, ages)) rove_ = ship_ - rightOf(facing(shipYaw_)) * 2.3f; rove_.y = height(rove_.x, rove_.z); roverYaw_ = shipYaw_ + 90; }
            else { cues_.push_back(Player::Cue::Crash); say(!flat ? "Too steep there. The pilot takes her up for another go." : "Too hard! The pilot takes her up for another go.", 6); ship_.y += 12; shipVel_ = {0, 0.4f, 0}; fuel_ = std::max(fuel_, 55.0f); fade_ = 0.9f; }
        }
    } else if (phase_ == Phase::Aboard) {
        yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -60, 20); view_.barName[1] = "Fuel"; view_.bar[1] = fuel_ / 100; view_.title = world_ == World::Mars ? "Mars" : "The Moon"; view_.detail = "Engine off"; view_.prompt = "E  climb down the ladder";
        if (c.use) { phase_ = Phase::Walk; at_ = ship_ + facing(shipYaw_) * 1.25f; at_.y = height(at_.x, at_.z) + 0.4f; vy_ = 0; stand_ = false; face_ = shipYaw_; yaw_ = shipYaw_ + 180; pitch_ = -8; say("Space to leap. F plants the flag, B builds a base module.", 7); cues_.push_back(Player::Cue::Door); }
    } else if (phase_ == Phase::Walk) {
        yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -60, 60); const Vec3 f = facing(yaw_), r = rightOf(f); Vec3 go = f * c.ahead + r * c.side; const float n = go.length(); if (n > 1) go = go / n; const float want = n > 0.05f ? (c.run ? 2.0f : 1.05f) : 0; pace_ = glide(pace_, want, stand_ ? 7.0f : 1.2f, dt); if (n > 0.05f) face_ += std::remainder(std::atan2(go.x, go.z) * kRad2Deg - face_, 360.0f) * std::min(1.0f, dt * 9);
        const Vec3 step = (n > 0.05f ? go : facing(face_)) * (pace_ * dt); const Vec3 next = at_ + step; if (!solid(next, 0.07f, ages) || solid(at_, 0.05f, ages)) at_ += step; else if (!solid(at_ + Vec3{step.x, 0, 0}, 0.07f, ages)) at_.x += step.x; else if (!solid(at_ + Vec3{0, 0, step.z}, 0.07f, ages)) at_.z += step.z;
        // In so little weight, walking fast turns into bounding.
        const float ground = height(at_.x, at_.z); if (stand_ && c.jump) { vy_ = 1.45f; stand_ = false; } else if (stand_ && c.run && pace_ > 1.5f) { vy_ = 0.42f; stand_ = false; }
        if (!stand_) { vy_ -= g * dt; at_.y += vy_ * dt; if (at_.y <= ground) { at_.y = ground; vy_ = 0; stand_ = true; cues_.push_back(Player::Cue::Step); } } else at_.y = ground;
        stride_ += step.length() / (citizenmesh::kStride * 1.4f); stepped_ += stand_ ? step.length() : 0; if (stand_ && stepped_ > 0.16f) { stepped_ = 0; const float side = steps_.size() % 2 ? 0.028f : -0.028f; Vec3 p = at_ + rightOf(facing(face_)) * side; p.y = face_; steps_.push_back(p); if (steps_.size() > 260) steps_.erase(steps_.begin()); }
        for (Sample& s : samples_) if (!s.taken && std::hypot(s.at.x - at_.x, s.at.z - at_.z) < 0.35f) { s.taken = true; ++found_; funds += 600; cues_.push_back(Player::Cue::Cash); say(found_ == 5 ? "All five samples! The scientists are delighted. $600" : "Sample " + std::to_string(found_) + " of 5. The university pays $600", 4); }
        const float toShip = std::hypot(at_.x - ship_.x, at_.z - ship_.z), toRover = std::hypot(at_.x - rove_.x, at_.z - rove_.z); view_.barName[1] = "Samples"; view_.bar[1] = float(found_) / 5;
        if (toRover < 0.75f) { view_.prompt = "E  drive the rover"; if (c.use) { phase_ = Phase::Rover; yaw_ = roverYaw_; pitch_ = -10; roverSpeed_ = 0; cues_.push_back(Player::Cue::Door); } }
        else if (toShip < 1.35f) { view_.prompt = "E  fly home"; if (c.use) { phase_ = Phase::Ascent; left_ = 0; yaw_ = shipYaw_ + 180; pitch_ = 4; cues_.push_back(Player::Cue::Door); } }
        if (c.flag) { if (planted_) say("Your flag is already flying."); else { planted_ = true; flagAt_ = at_ + facing(face_) * 0.3f; flagAt_.y = height(flagAt_.x, flagAt_.z); cues_.push_back(Player::Cue::Goal); say(std::string("One small step for a mayor. The city's flag flies on ") + place_ + ".", 6); } }
        if (c.build) { if (ages.bases >= kModules) say("The base is complete."); else if (funds < kModuleCost) say("A module costs $1,500, and the city can't afford it."); else { const Vec3 m = plot(ages.bases); funds -= kModuleCost; ++ages.bases; static const char* what[] = {"A living dome", "A greenhouse", "A laboratory", "A solar field"}; say(std::string(what[(ages.bases - 1) % 4]) + " joins the base. $1,500", 5); cues_.push_back(Player::Cue::Kick); if (std::hypot(at_.x - m.x, at_.z - m.z) < 1.3f) at_.z = m.z + 1.6f; } }
    } else if (phase_ == Phase::Rover) {
        const Vec3 f0 = facing(roverYaw_); roverSpeed_ = glide(roverSpeed_, c.ahead > 0 ? 4.6f : c.ahead < 0 ? -1.4f : 0.0f, c.ahead < 0 && roverSpeed_ > 0 ? 3.0f : 0.9f, dt); roverYaw_ -= c.side * 95 * dt * clampf(roverSpeed_ / 1.5f, -1, 1); const Vec3 next = rove_ + f0 * (roverSpeed_ * dt), nose = next + f0 * (roverSpeed_ >= 0 ? 0.45f : -0.45f);
        if (solid(nose, 0.16f, ages) || height(nose.x, nose.z) - height(rove_.x, rove_.z) > 0.55f) { if (std::fabs(roverSpeed_) > 1) cues_.push_back(Player::Cue::Miss); roverSpeed_ *= -0.2f; } else { rove_.x = next.x; rove_.z = next.z; }
        // It leaves the ground over a crest, and comes back when it is ready.
        const float ground = height(rove_.x, rove_.z); static float vy = 0; vy -= g * dt; rove_.y += vy * dt; if (rove_.y <= ground) { vy = clampf((ground - rove_.y) / std::max(dt, 0.001f) * 0.5f, 0.0f, 1.1f); rove_.y = ground; if (std::fabs(roverSpeed_) < 1.5f) vy = 0; }
        at_ = rove_; burn_ = 0; yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -40, 25); if (std::fabs(c.turn) < 0.01f) yaw_ += std::remainder(roverYaw_ - yaw_, 360.0f) * std::min(1.0f, dt * 2.6f);
        for (Sample& s : samples_) if (!s.taken && std::hypot(s.at.x - at_.x, s.at.z - at_.z) < 0.5f) { s.taken = true; ++found_; funds += 600; cues_.push_back(Player::Cue::Cash); say("Sample " + std::to_string(found_) + " of 5. The university pays $600", 4); }
        view_.vehicle = true; view_.speed = std::fabs(roverSpeed_) * 5; view_.barName[1] = "Samples"; view_.bar[1] = float(found_) / 5; if (std::fabs(roverSpeed_) < 0.6f) view_.prompt = "E  get off"; if (c.use && std::fabs(roverSpeed_) < 0.8f) { phase_ = Phase::Walk; roverSpeed_ = 0; at_ = rove_ + rightOf(facing(roverYaw_)) * 0.45f; at_.y = height(at_.x, at_.z); stand_ = true; vy_ = 0; face_ = roverYaw_; cues_.push_back(Player::Cue::Door); }
    } else if (phase_ == Phase::Ascent) {
        left_ += dt; burn_ = left_ > 0.6f ? 1.0f : 0.0f; if (left_ > 0.6f) shipVel_.y += 1.5f * dt; if (left_ > 5.6f) fade_ = std::min(1.0f, (left_ - 5.6f) * 1.4f); if (left_ > 6.6f) phase_ = Phase::Home; view_.title = "Heading home"; view_.detail = "Thank you for flying with the city"; view_.barName[1] = "Fuel"; view_.bar[1] = fuel_ / 100; yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -30, 60);
    }
    // Something still to find? Point at the nearest.
    if (phase_ == Phase::Walk || phase_ == Phase::Rover) { float best = 1e9f; for (const Sample& s : samples_) if (!s.taken) if (const float d = std::hypot(s.at.x - at_.x, s.at.z - at_.z); d < best) { best = d; view_.target = true; view_.far = d; view_.goal = "Rock sample"; view_.bearing = std::remainder(yaw_ - std::atan2(s.at.x - at_.x, s.at.z - at_.z) * kRad2Deg, 360.0f); } view_.hint = "F flag   B build base, $1,500   Space leap   V view   Esc abandon"; }
    view_.fade = clampf(fade_, 0, 1); if (noteFor_ > 0) view_.note = note_; place(ages);
}

void OffWorld::place(const Ages& ages) {
    batch_.begin(); const float ground = height(0, 0); (void)ground;
    const Mat4 ship = Mat4::translation(ship_) * Mat4::rotationX(tiltX_ * kDeg2Rad) * Mat4::rotationZ(tiltZ_ * kDeg2Rad) * Mat4::rotationY(shipYaw_ * kDeg2Rad);
    if (phase_ == Phase::Ascent || phase_ == Phase::Home) { batch_.place(descentStage_, ship); batch_.place(ascent_, Mat4::translation({0, std::max(0.0f, left_ - 0.6f) * std::max(0.0f, left_ - 0.6f) * 0.75f, 0}) * ship); } else batch_.place(lander_, ship);
    const auto lie = [&](const Vec3& p, float yaw) { const Vec3 n = normal(p.x, p.z); const Vec3 f = facing(yaw), r = rightOf(f); return Mat4::translation(p) * Mat4::rotationY(yaw * kDeg2Rad) * Mat4::rotationX(std::atan2(dot(n, f), n.y)) * Mat4::rotationZ(std::atan2(dot(n, r), n.y)); };
    if (phase_ != Phase::Descent) batch_.place(rover_, lie(rove_, roverYaw_));
    if (planted_) batch_.place(flag_, Mat4::translation(flagAt_) * Mat4::rotationY(1.1f));
    for (const Sample& s : samples_) if (!s.taken) batch_.place(sample_, Mat4::translation(s.at));
    for (const Vec3& s : steps_) { const float y = height(s.x, s.z); batch_.place(print_, lie({s.x, y, s.z}, s.y)); }
    for (int i = 0; i < std::min(ages.bases, kModules); ++i) { const Vec3 m = plot(i); batch_.place(module_[i % 4], Mat4::translation({m.x, height(m.x, m.z) - 0.06f, m.z}) * Mat4::rotationY((i % 3 - 1) * 0.35f)); }
    if (phase_ == Phase::Walk && !first_) { const citizenmesh::Step q = citizenmesh::step(stride_, false); const bool goes = stand_ && pace_ > 0.05f; batch_.place(body_[!stand_ ? 3 : goes ? q.a : citizenmesh::kStand], body_[!stand_ ? 3 : goes ? q.b : citizenmesh::kStand], goes ? q.mix : 0.0f, Mat4::translation(at_) * Mat4::rotationY(face_ * kDeg2Rad) * Mat4::rotationX(clampf(pace_ * 0.06f, 0, 0.14f))); }
    if (phase_ == Phase::Rover) batch_.place(body_[citizenmesh::kWork], lie(rove_, roverYaw_) * Mat4::translation({0.085f, 0.115f, -0.03f}));
    batch_.upload();
}

void OffWorld::effects(Particles& p) const {
    if (!on()) return;
    const bool away = phase_ == Phase::Ascent; const Vec3 jet = ship_ + Vec3{0, away ? 0.5f + std::max(0.0f, left_ - 0.6f) * std::max(0.0f, left_ - 0.6f) * 0.75f : 0.14f, 0};
    if (burn_ > 0.05f) for (int i = 0; i < 9; ++i) p.sprite(jet - Vec3{0, 0.04f + 0.075f * float(i), 0}, (0.26f + 0.035f * float(i)) * (0.6f + 0.4f * burn_), Color{1.0f, 0.72f - 0.03f * float(i), 0.40f, 0.62f * burn_ * (1 - float(i) / 10)}, 1.0f, -1.0f);
    const float over = jet.y - height(ship_.x, ship_.z); const Color dust = world_ == World::Mars ? Color{0.55f, 0.30f, 0.17f, 1} : Color{0.50f, 0.49f, 0.47f, 1};
    if (burn_ > 0.3f && over < 5) for (int i = 0; i < 46; ++i) { const float u = std::fmod(clock_ * 0.9f + float(i) * 0.137f, 1.0f), a = float(i) * 2.39996f, r = 0.4f + u * 4.6f; const Vec3 q{ship_.x + std::cos(a) * r, 0, ship_.z + std::sin(a) * r}; p.sprite({q.x, height(q.x, q.z) + 0.10f + 0.25f * u, q.z}, 0.35f + u * 0.9f, dust.withAlpha(0.42f * (1 - u) * (1 - over / 5) * burn_), 0.0f, float(i)); }
    if (phase_ == Phase::Descent) for (int i = 0; i < 12; ++i) { const float u = std::fmod(clock_ * 0.4f + float(i) / 12, 1.0f); p.sprite({0, height(0, 0) + u * 5, 0}, 0.5f - 0.2f * u, Color{0.4f, 0.85f, 1.0f, 0.5f * (1 - u)}, 1.0f, -1.0f); }
    if (phase_ == Phase::Rover && std::fabs(roverSpeed_) > 0.8f) for (int i = 0; i < 16; ++i) { const float u = std::fmod(clock_ * 1.1f + float(i) * 0.31f, 1.0f); const Vec3 q = rove_ - facing(roverYaw_) * (0.3f + u * 0.9f * std::fabs(roverSpeed_) * 0.35f) + rightOf(facing(roverYaw_)) * (i % 2 ? 0.23f : -0.23f); p.sprite({q.x, height(q.x, q.z) + 0.05f + u * (1 - u) * 1.1f, q.z}, 0.14f + u * 0.3f, dust.withAlpha(0.35f * (1 - u)), 0.0f, float(i)); }
    for (const Sample& s : samples_) if (!s.taken) p.sprite(s.at + Vec3{0, 0.12f, 0}, 0.34f + 0.08f * std::sin(clock_ * 3), Color{0.35f, 0.75f, 1.0f, 0.45f}, 1.0f, -1.0f);
}

void OffWorld::look(Camera& camera) const {
    const float a = yaw_ * kDeg2Rad, p = pitch_ * kDeg2Rad; const Vec3 ahead{std::sin(a) * std::cos(p), std::sin(p), std::cos(a) * std::cos(p)}, level = facing(yaw_); Vec3 focus = at_, eye;
    if (phase_ == Phase::Descent || phase_ == Phase::Aboard) { focus = ship_; eye = first_ && phase_ == Phase::Aboard ? ship_ + Vec3{0, 0.95f, 0} + level * 0.4f : ship_ + Vec3{0, 0.9f, 0} - ahead * 3.6f; }
    else if (phase_ == Phase::Ascent || phase_ == Phase::Home) { const float up = std::max(0.0f, left_ - 0.6f); focus = ship_; eye = ship_ + Vec3{0, 0.9f + up * up * 0.35f, 0} - level * 4.5f; }
    else if (phase_ == Phase::Rover) eye = first_ ? rove_ + Vec3{0, 0.5f, 0} : rove_ + Vec3{0, 0.45f, 0} - ahead * 1.7f;
    else eye = first_ ? at_ + Vec3{0, 0.32f, 0} : at_ + Vec3{0, 0.38f, 0} - ahead * 1.15f + rightOf(level) * 0.12f;
    eye.y = std::max(eye.y, height(eye.x, eye.z) + 0.10f); camera.setFocus(focus); camera.setDistance(16.0f); camera.ride(eye, ahead, {0, 1, 0});
}

} // namespace cityscape
