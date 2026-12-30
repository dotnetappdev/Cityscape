#include "render/precipitation.h"

#include "math/rng.h"

#include <cmath>

namespace cityscape {

namespace {
// The box the drops live in, in tiles. Wide enough to fill the view at the
// distances the city is usually looked at, small enough that a few thousand
// drops still look like weather rather than scattered dots.
// Sized to the view rather than to the world: the box follows the camera and
// shrinks when it comes in close, so the same pool of drops always fills the
// screen instead of scattering across ground that is off it.
constexpr float kMinRadius = 9.0f;
constexpr size_t kMaxDrops = 4200;

Rng g_rng(0x5EED17u);
}  // namespace

void Precipitation::reseed(const Vec3& centre, size_t count) {
    drops_.resize(count);
    for (Drop& d : drops_) {
        d.position = {centre.x + g_rng.range(-radius_, radius_),
                      centre.y + g_rng.range(-1.0f, height_),
                      centre.z + g_rng.range(-radius_, radius_)};
        d.fall  = g_rng.range(0.8f, 1.25f);
        d.drift = g_rng.range(-0.4f, 0.4f);
    }
    seeded_ = true;
}

void Precipitation::update(const Camera& camera, const WeatherState& weather, float dt) {
    const bool snowing = weather.kind == WeatherKind::Snow;
    const float amount = weather.precipitation;

    if (amount <= 0.01f) {
        // An empty builder gives an empty mesh, which draws nothing.
        builder_.clear();
        builder_.toMesh(mesh_, true);
        opacity_ = 0.0f;
        return;
    }

    // Sit the box on the ground the camera is looking at, not on the camera
    // itself, or a high view ends up with the weather underneath it.
    const Vec3 centre{camera.focus().x, camera.focus().y, camera.focus().z};
    const float radius = std::max(kMinRadius, camera.distance() * 0.75f);
    const float height = radius * 0.8f;
    const size_t want = size_t(float(kMaxDrops) * amount);

    // Re-seed when the pool size or the box changes, so coming in close
    // does not leave most of the weather outside the view.
    if (!seeded_ || drops_.size() != want || std::fabs(radius - radius_) > 1.5f) {
        radius_ = radius;
        height_ = height;
        reseed(centre, want);
    }

    // Snow drifts down; rain comes down hard and leans into the wind.
    const float fallSpeed = snowing ? 2.2f : 26.0f;
    const float lean      = snowing ? 2.4f : 3.4f;

    // Rain is a streak along its own path; snow is a flake.
    // Scaled with the box, so a drop keeps the same apparent size on screen
    // whether the camera is overhead or down in the street.
    const float scale      = radius_ / 18.0f;
    const float halfWidth  = (snowing ? 0.05f  : 0.0075f) * scale;
    const float halfLength = (snowing ? 0.05f  : 0.52f)  * scale;

    const Vec3 toCamera = (camera.eye() - centre).normalised();
    // Billboard axis: across the fall direction and facing the camera.
    Vec3 right{toCamera.z, 0.0f, -toCamera.x};
    if (right.length() < 1e-3f) right = {1.0f, 0.0f, 0.0f};
    right = right.normalised();

    const Color colour = snowing ? Color{0.97f, 0.98f, 1.0f, 0.25f}
                                 : Color{0.76f, 0.83f, 0.92f, 0.35f};
    opacity_ = snowing ? 0.9f : 0.5f;

    builder_.clear();
    for (Drop& d : drops_) {
        d.position.y -= fallSpeed * d.fall * dt;
        d.position.x += (weather.wind.x * lean + d.drift) * dt;
        d.position.z += (weather.wind.z * lean + d.drift) * dt;

        // Wrap back into the box rather than respawning, so the fall never
        // pulses as a whole generation lands at once.
        if (d.position.y < centre.y - 2.0f) d.position.y += height_;
        const float dx = d.position.x - centre.x, dz = d.position.z - centre.z;
        if (dx >  radius_) d.position.x -= radius_ * 2.0f;
        if (dx < -radius_) d.position.x += radius_ * 2.0f;
        if (dz >  radius_) d.position.z -= radius_ * 2.0f;
        if (dz < -radius_) d.position.z += radius_ * 2.0f;

        if (snowing) {
            // A flake is round, near enough, and no two are the same size.
            const float r = halfWidth * (0.45f + 0.35f * d.fall); const Vec3 up = cross(toCamera, right).normalised(); Vec3 ring[6]; for (int i = 0; i < 6; ++i) { const float t = float(i) * kTwoPi / 6.0f; ring[i] = d.position + right * (std::cos(t) * r) + up * (std::sin(t) * r); }
            for (int i = 1; i < 5; ++i) { builder_.addTriangle(ring[0], ring[i], ring[i + 1], colour); builder_.addTriangle(ring[0], ring[i + 1], ring[i], colour); }
            continue;
        }
        const Vec3 a = d.position + right * halfWidth + Vec3{0.0f,  halfLength, 0.0f};
        const Vec3 b = d.position - right * halfWidth + Vec3{0.0f,  halfLength, 0.0f};
        const Vec3 c = d.position - right * halfWidth + Vec3{0.0f, -halfLength, 0.0f};
        const Vec3 e = d.position + right * halfWidth + Vec3{0.0f, -halfLength, 0.0f};

        // Both windings: a drop has no back, and it should not disappear
        // when the camera swings round behind it.
        builder_.addQuad(a, b, c, e, colour);
        builder_.addQuad(e, c, b, a, colour);
    }

    centre_ = centre;
    builder_.toMesh(mesh_, true);
}

}  // namespace cityscape
