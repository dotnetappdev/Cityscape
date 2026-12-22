#include "render/particles.h"

#include <cmath>

namespace cityscape {
namespace {
float hash(int a, int b) {
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}
float fract(float v) { return v - std::floor(v); }
} // namespace

void Particles::begin(const Camera& camera, float time) {
    vertices_.clear();
    indices_.clear();
    time_ = time;
    const float yaw = camera.yaw() * kDeg2Rad;
    right_ = {std::cos(yaw), 0.0f, -std::sin(yaw)};
    up_ = {0.0f, 1.0f, 0.0f};
}

void Particles::sprite(const Vec3& at, float size, const Color& colour, float glow, float seed) {
    const uint32_t base = uint32_t(vertices_.size());
    const float u[4] = {-1, 1, 1, -1}, v[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i) {
        Vertex p;
        p.position = at + right_ * (u[i] * size) + up_ * (v[i] * size);
        p.normal = {u[i], v[i], seed};
        p.color = colour.packed();
        p.surface.roughness = uint8_t(glow * 255.0f);
        vertices_.push_back(p);
    }
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) indices_.push_back(base + k);
}

void Particles::smoke(const Vec3& from, float amount, float rise, float dark, int seed) {
    const int puffs = 5 + int(amount * 9.0f);
    for (int i = 0; i < puffs; ++i) {
        const float t = fract(time_ * 0.16f + float(i) / float(puffs) + hash(seed, 3) );
        const float sway = std::sin(time_ * 0.6f + float(i) * 2.1f + float(seed)) * 0.18f * t;
        const Vec3 p = from + Vec3{t * rise * 0.42f + sway, t * rise * (1.0f - 0.22f * t), t * rise * 0.16f - sway};
        const float fade = std::min(1.0f, t * 7.0f) * (1.0f - t) * 0.55f * (0.5f + 0.5f * amount);
        const float g = lerpf(0.62f, 0.10f, dark);
        sprite(p, (0.16f + 0.75f * t) * (0.6f + 0.6f * amount), Color{g, g, g * 1.02f, fade}, 0.0f, hash(seed, i) * 50.0f + t * 0.4f);
    }
}

void Particles::fire(const Vec3& centre, float width, float depth, float height, float strength, int seed) {
    const int tongues = 16 + int(strength * 50.0f);
    for (int i = 0; i < tongues; ++i) {
        const float t = fract(time_ * (0.9f + 0.5f * hash(seed, i)) + hash(seed, i + 77));
        // Out of the windows and through the roof, round the outside.
        const float a = hash(seed, i + 11) * kTwoPi, top = hash(seed, i + 29);
        const bool roof = i % 2 == 0;
        const float r = roof ? 0.36f * std::sqrt(hash(seed, i + 41)) : 0.47f + 0.05f * hash(seed, i + 41);
        const float y = roof ? height * 0.96f : height * (0.2f + 0.6f * top);
        const Vec3 from = centre + Vec3{std::cos(a) * width * r, y, std::sin(a) * depth * r};
        const Vec3 p = from + Vec3{0.0f, t * (0.45f + 0.9f * strength), 0.0f};
        const float hot = 1.0f - t;
        const Color c{1.0f, 0.22f + 0.5f * hot, 0.03f + 0.18f * hot * hot, 0.75f * hot * std::min(1.0f, t * 6.0f)};
        sprite(p, (0.2f + 0.3f * hot) * (0.7f + 0.7f * strength), c, 0.85f, hash(seed, i) * 30.0f + time_);
    }
    // The glow it throws on everything round it.
    const float flicker = 0.8f + 0.2f * std::sin(time_ * 13.0f + float(seed));
    sprite(centre + Vec3{0.0f, height * 0.7f, 0.0f}, width * 0.9f + height, Color{1.0f, 0.36f, 0.08f, 0.22f * strength * flicker}, 1.0f, -1.0f);
}

void Particles::spray(const Vec3& from, const Vec3& to, int seed) {
    for (int i = 0; i < 22; ++i) {
        const float t = fract(time_ * 1.5f + float(i) / 22.0f);
        const float w = (hash(seed, i) - 0.5f) * 0.25f * t;
        const Vec3 p = from + (to - from) * t + Vec3{w, std::sin(t * kPi) * 0.45f, w};
        sprite(p, 0.03f + 0.10f * t, Color{0.80f, 0.90f, 1.0f, 0.5f * (1.0f - t * 0.6f)}, 0.15f, -1.0f);
    }
}

void Particles::draw() {
    if (vertices_.empty()) return;
    mesh_.upload(vertices_, indices_, true);
    mesh_.draw();
}

} // namespace cityscape
