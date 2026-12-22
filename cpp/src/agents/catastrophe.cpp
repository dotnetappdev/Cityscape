#include "agents/catastrophe.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
float hash(int a) { const float v = std::sin(float(a) * 12.9898f + 4.1f) * 43758.5453f; return v - std::floor(v); }
// The funnel: thin at the ground, wide in the cloud, swaying as it goes.
Vec3 funnel(const Vec3& foot, float h, float clock) { const float s = h * h * 0.008f; return foot + Vec3{std::sin(clock * 0.8f + h * 0.32f) * (0.12f + s), h, std::cos(clock * 0.63f + h * 0.27f) * (0.12f + s)}; }
float girth(float h) { return 0.26f + h * 0.085f + std::pow(h / 15.0f, 4.0f) * 2.6f; }
}

void Catastrophe::update(const Disasters& d, const WorldGrid& grid, const Vec3& eye, float dt) {
    clock_ += dt;
    if (batch_.empty()) {
        for (int k = 0; k < 3; ++k) rubble_[k] = batch_.add([&](MeshBuilder& mb) {
            // One tile of what used to be a building.
            Rng r(900 + k); const Color cs[] = {palette::hex("8C4A38"), palette::hex("A39C8E"), palette::hex("6E6A64"), palette::hex("5A4636"), palette::hex("B7A98F")};
            mb.pushSurface(surfaces::Stone);
            for (int i = 0; i < 30; ++i) { const float a = r.range(0.0f, kTwoPi), q = std::sqrt(r.nextFloat()) * 0.52f, s = r.range(0.04f, 0.15f), y = (0.55f - q) * r.range(0.1f, 0.55f); mb.pushMatrix(); mb.translate({std::cos(a) * q, std::max(0.02f, y), std::sin(a) * q}); mb.rotateY(r.range(0.0f, 180.0f)); mb.rotateX(r.range(-50.0f, 50.0f)); mb.addBox({}, {s * r.range(0.8f, 2.2f), s * 0.6f, s}, cs[r.range(0, 5)]); mb.popMatrix(); }
            for (int i = 0; i < 5; ++i) { mb.pushMatrix(); mb.translate({r.range(-0.3f, 0.3f), 0.1f, r.range(-0.3f, 0.3f)}); mb.rotateY(r.range(0.0f, 180.0f)); mb.rotateX(r.range(20.0f, 75.0f)); mb.addBox({}, {0.03f, 0.55f, 0.03f}, palette::hex("4A3A2C")); mb.popMatrix(); }
            mb.addGroundedBox({r.range(-0.3f, 0.1f), 0, -0.38f}, {0.4f, 0.42f, 0.05f}, cs[k % 2]); mb.addGroundedBox({0.36f, 0, r.range(-0.2f, 0.2f)}, {0.05f, 0.28f, 0.34f}, cs[k % 2]);
            mb.popSurface();
        });
        const char* cs[] = {"7A5A40", "9A4A38", "6B7278", "4F6B3A"};
        for (int k = 0; k < 4; ++k) bits_[k] = batch_.add([&](MeshBuilder& mb) { mb.addBox({}, k == 0 ? Vec3{0.05f, 0.28f, 0.03f} : k == 1 ? Vec3{0.14f, 0.03f, 0.12f} : k == 2 ? Vec3{0.2f, 0.015f, 0.13f} : Vec3{0.12f, 0.1f, 0.12f}, palette::hex(cs[k])); });
        scorch_ = batch_.add([](MeshBuilder& mb) { mb.addFacetedSphere({}, {1.0f, 0.7f, 0.85f}, 4, 6, palette::hex("4A3B31")); });
        rock_ = batch_.add([](MeshBuilder& mb) { mb.addFacetedSphere({}, {0.75f, 0.62f, 0.68f}, 6, 9, palette::hex("3A2A22")); });
    }
    batch_.begin();
    // Burnt earth, laid over the bowl the way it dips, with what is left of the rock.
    for (const Vec3& c : d.craters) {
        if ((c - eye).length() > 140.0f) continue;
        const Vec3 at{c.x, grid.sampleHeight(c.x, c.z) + 0.05f, c.z}; batch_.place(rock_, Mat4::translation(at) * Mat4::scaling({0.45f, 0.4f, 0.45f}));
        for (int i = 0; i < 60; ++i) { const float a = float(i) * 2.4f, r = 2.9f * std::sqrt((float(i) + 0.5f) / 60.0f), x = c.x + std::cos(a) * r, z = c.z + std::sin(a) * r; const float s = 0.06f + 0.13f * hash(i); batch_.place(scorch_, Mat4::translation({x, grid.sampleHeight(x, z) + s * 0.3f, z}) * Mat4::rotationY(float(i)) * Mat4::scaling({s, s, s})); }
    }
    for (size_t i = 0; i < d.wrecks.size(); ++i) {
        const auto& w = d.wrecks[i]; if ((w.at - eye).length() > 140.0f) continue;
        const int n = std::max(1, int(w.size + 0.3f));
        for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) { const Vec3 p = w.at + Vec3{float(x) - float(n - 1) * 0.5f, 0, float(z) - float(n - 1) * 0.5f}; const int k = int(i) * 7 + x * 3 + z; batch_.place(rubble_[k % 3], Mat4::translation(p) * Mat4::rotationY(float(k % 4) * kPi * 0.5f) * Mat4::scaling({1.0f, 0.8f + 0.5f * hash(k), 1.0f})); }
    }
    if (d.raging() && d.kind == Calamity::Tornado)
        for (int i = 0; i < 70; ++i) { const float h = std::fmod(clock_ * (0.7f + hash(i)) + hash(i + 50) * 9.0f, 9.0f), r = girth(h) * (1.25f + 0.9f * hash(i + 9)), a = clock_ * (3.4f - h * 0.16f) + float(i) * 2.4f; batch_.place(bits_[i % 4], Mat4::translation(funnel(d.at, h, clock_) + Vec3{std::cos(a) * r, 0, std::sin(a) * r}) * Mat4::rotationY(a * 2.0f) * Mat4::rotationX(clock_ * 5.0f + float(i))); }
    if (d.raging() && d.kind == Calamity::Meteor && d.t < 3.0f) { const Vec3 p = lerp(d.from, d.at, d.t / 3.0f); batch_.place(rock_, Mat4::translation(p) * Mat4::rotationX(clock_ * 4.0f) * Mat4::rotationY(clock_ * 3.0f)); }
    batch_.upload();

    flooding_ = d.surge > 0.03f;
    if (flooding_ && std::fabs(d.surge - level_) > 0.012f) {
        level_ = d.surge; water_.clear();
        const Vec3 up{0, 1, 0};
        for (const auto& l : d.low) {
            if (l.need > level_ + 0.35f) break;
            const int x = l.tile % grid.width(), z = l.tile / grid.width(); const float top = l.level + level_;
            const auto c = [&](int a, int b) { return Color{1, 1, 1, saturate((top - grid.getCorner(a, b)) / 2.2f)}; };
            if (std::min({grid.getCorner(x, z), grid.getCorner(x + 1, z), grid.getCorner(x, z + 1), grid.getCorner(x + 1, z + 1)}) > top) continue;
            const float X = float(x), Z = float(z);
            water_.addSmoothTriangle({Vec3{X, top, Z}, {X, top, Z + 1}, {X + 1, top, Z + 1}}, {up, up, up}, {c(x, z), c(x, z + 1), c(x + 1, z + 1)});
            water_.addSmoothTriangle({Vec3{X, top, Z}, {X + 1, top, Z + 1}, {X + 1, top, Z}}, {up, up, up}, {c(x, z), c(x + 1, z + 1), c(x + 1, z)});
        }
        // The rivers and lakes themselves rise as well.
        for (int z = 0; z < grid.depth(); ++z) for (int x = 0; x < grid.width(); ++x) {
            if (!grid.at(x, z).isWater()) continue; const float top = grid.getWaterLevel(x, z) + level_, X = float(x), Z = float(z); const Color deep{1, 1, 1, 0.9f};
            water_.addSmoothTriangle({Vec3{X, top, Z}, {X, top, Z + 1}, {X + 1, top, Z + 1}}, {up, up, up}, {deep, deep, deep}); water_.addSmoothTriangle({Vec3{X, top, Z}, {X + 1, top, Z + 1}, {X + 1, top, Z}}, {up, up, up}, {deep, deep, deep});
        }
        water_.toMesh(flood_, true);
    }
}

float Catastrophe::flash(const Disasters& d) const {
    float f = 0; for (const auto& b : d.bolts) f = std::max(f, std::exp(-b.age * 9.0f) * (0.6f + 0.4f * std::sin(b.age * 70.0f)));
    if (d.raging() && d.kind == Calamity::Meteor && d.t > 2.95f) f = std::max(f, std::exp(-(d.t - 3.0f) * 3.5f));
    return f;
}

void Catastrophe::effects(Particles& p, const Disasters& d, const WorldGrid& grid, float night) const {
    // Dust hanging over anything that has just come down.
    for (size_t i = 0; i < d.wrecks.size(); ++i) { const auto& w = d.wrecks[i]; if (w.age > 14.0f) continue; for (int k = 0; k < 9; ++k) { const float a = hash(int(i) * 11 + k) * kTwoPi, u = w.age / 14.0f, r = w.size * (0.25f + 0.8f * std::sqrt(u)); p.sprite(w.at + Vec3{std::cos(a) * r, 0.25f + 1.4f * u * hash(k + 3), std::sin(a) * r}, w.size * (0.45f + 0.5f * u), Color{0.72f, 0.66f, 0.57f, 0.55f * (1.0f - u)}, 0.0f, float(k) + u); } }
    if (!d.raging()) return;
    if (d.kind == Calamity::Tornado) {
        const float in = smoothstepf(0.0f, 4.0f, d.t) * (1.0f - smoothstepf(44.0f, 48.0f, d.t)), shade = lerpf(0.34f, 0.13f, night);
        for (int i = 0; i < 340; ++i) {
            const float h = 15.0f * std::pow((float(i) + 0.5f) / 340.0f, 1.15f), r = girth(h) * 0.72f, a = float(i) * 2.39996f + clock_ * (4.6f - h * 0.2f), g = shade * (0.8f + 0.5f * hash(i));
            if (h < 15.0f * (1.0f - in)) continue;                                  // reaches down out of the cloud
            p.sprite(funnel(d.at, h, clock_) + Vec3{std::cos(a) * r, 0, std::sin(a) * r}, 0.3f + h * 0.075f + (h > 12.5f ? (h - 12.5f) * 0.7f : 0.0f), Color{g, g * 0.97f, g * 0.93f, 0.62f * in}, 0.0f, float(i) + clock_ * 0.6f);
        }
        for (int i = 0; i < 60; ++i) { const float u = std::fmod(clock_ * 0.7f + hash(i), 1.0f), a = float(i) * 2.4f + clock_ * 2.6f, r = 0.5f + 2.6f * u; p.sprite(d.at + Vec3{std::cos(a) * r, 0.15f + 0.8f * u * hash(i + 4), std::sin(a) * r}, 0.4f + 0.7f * u, Color{0.55f, 0.47f, 0.37f, 0.5f * (1.0f - u) * in}, 0.0f, float(i)); }
    } else if (d.kind == Calamity::Earthquake) {
        for (int i = 0; i < 70; ++i) { const float a = hash(i) * kTwoPi, r = 15.0f * std::sqrt(hash(i + 60)), u = std::fmod(clock_ * 0.4f + hash(i + 7), 1.0f); const float x = d.at.x + std::cos(a) * r, z = d.at.z + std::sin(a) * r; if (!grid.inBounds(int(x), int(z))) continue; p.sprite({x, grid.sampleHeight(x, z) + 0.2f + u * 0.9f, z}, 0.5f + 0.9f * u, Color{0.70f, 0.63f, 0.53f, 0.34f * (1.0f - u) * std::min(1.0f, d.t)}, 0.0f, float(i)); }
    } else if (d.kind == Calamity::Meteor) {
        if (d.t < 3.0f) {
            for (int i = 0; i < 80; ++i) { const float back = float(i) * 0.012f, u = d.t / 3.0f - back; if (u < 0) continue; const Vec3 q = lerp(d.from, d.at, u) + Vec3{hash(i) - 0.5f, hash(i + 5) - 0.5f, hash(i + 9) - 0.5f} * back * 5.0f; const float k = float(i) / 80.0f; p.sprite(q, 1.1f + 2.0f * k, Color{1.0f, 0.75f - 0.5f * k, 0.35f * (1.0f - k), 0.9f * (1.0f - k)}, 1.0f - k * 0.6f, -1.0f); }
            p.sprite(lerp(d.from, d.at, d.t / 3.0f), 4.5f, Color{1.0f, 0.8f, 0.5f, 0.7f}, 1.0f, -1.0f);
        } else {
            const float u = d.t - 3.0f;
            p.sprite(d.at + Vec3{0, 1.0f, 0}, 3.0f + u * 9.0f, Color{1.0f, 0.85f, 0.6f, std::exp(-u * 3.0f)}, 1.0f, -1.0f);
            for (int i = 0; i < 90; ++i) { const float a = hash(i) * kTwoPi, v = 2.0f + 4.5f * hash(i + 3), r = v * (1.0f - std::exp(-u * 1.3f)); p.sprite(d.at + Vec3{std::cos(a) * r, 0.3f + (i % 3 ? 0.5f : 4.0f) * (1.0f - std::exp(-u * 0.9f)) * hash(i + 8), std::sin(a) * r}, 0.7f + u * 0.45f, u < 1.2f && i % 2 ? Color{1.0f, 0.5f, 0.15f, 0.7f * (1.2f - u)} : Color{0.38f, 0.33f, 0.29f, 0.65f * std::exp(-u * 0.4f)}, u < 1.2f && i % 2 ? 0.8f : 0.0f, float(i) + u * 0.3f); }
        }
    } else if (d.kind == Calamity::Lightning) {
        for (const auto& b : d.bolts) {
            const float glow = std::exp(-b.age * 6.0f); Vec3 q = b.at; const int seed = int(b.at.x * 13.0f + b.at.z * 7.0f);
            for (int i = 0; i < 26; ++i) { const Vec3 n = q + Vec3{(hash(seed + i) - 0.5f) * 1.5f, 1.05f, (hash(seed + i + 99) - 0.5f) * 1.5f}; for (int s = 0; s < 9; ++s) { const Vec3 at = lerp(q, n, float(s) / 9.0f); p.sprite(at, 0.09f, Color{1, 1, 1, glow}, 1.0f, -1.0f); if (s % 3 == 0) p.sprite(at, 0.6f, Color{0.6f, 0.7f, 1.0f, 0.45f * glow}, 1.0f, -1.0f); } q = n; }
            p.sprite(b.at, 3.2f, Color{0.8f, 0.87f, 1.0f, 0.9f * glow}, 1.0f, -1.0f);
        }
    } else if (d.kind == Calamity::Wildfire) {
        for (size_t i = 0; i < d.blazes.size(); ++i) {
            const auto& b = d.blazes[i]; if (b.age > 13.0f) continue;
            const Vec3 q = b.at.centre(grid.at(b.at).height); const float hot = std::min(1.0f, b.age) * (1.0f - smoothstepf(7.0f, 10.0f, b.age));
            for (int k = 0; k < 7 && hot > 0.02f; ++k) { const float u = std::fmod(clock_ * (1.0f + 0.4f * hash(k)) + hash(int(i) * 3 + k), 1.0f); p.sprite(q + Vec3{(hash(int(i) + k * 7) - 0.5f), 0.1f + u * 1.9f, (hash(int(i) * 5 + k) - 0.5f)}, 0.42f * (1.1f - u), Color{1.0f, 0.62f - 0.4f * u, 0.12f * (1.0f - u), 0.85f * hot * (1.0f - u)}, 0.9f, float(k) + clock_); }
            if (hot > 0.02f) p.sprite(q + Vec3{0, 0.6f, 0}, 1.7f, Color{1.0f, 0.4f, 0.1f, 0.2f * hot}, 1.0f, -1.0f);
            for (int k = 0; k < 4; ++k) { const float u = std::fmod(clock_ * 0.17f + hash(int(i) * 9 + k), 1.0f); p.sprite(q + Vec3{u * 2.2f, 1.0f + u * 5.5f, u * 0.8f}, 0.6f + 1.7f * u, Color{0.2f, 0.19f, 0.18f, 0.42f * (1.0f - u) * std::min(1.0f, b.age * 0.5f) * (1.0f - smoothstepf(10.0f, 13.0f, b.age))}, 0.0f, float(k) + u); }
        }
    }
}

} // namespace cityscape
