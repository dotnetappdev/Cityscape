#include "math/scale.h"
#include "mesh/nature.h"

#include <array>
#include <cmath>

namespace cityscape::nature {
namespace {

// One card with its own coordinates in the spare surface bytes. `side` and `up`
// are half its width and height; every corner is lit as if it faced `n`.
void card(MeshBuilder& mb, const Vec3& at, const Vec3& side, const Vec3& up, const Vec3& n, const Color& c, uint8_t material, bool twoSided, uint8_t cut = 0) {
    const float u[] = {0, 1, 1, 0}, v[] = {0, 0, 1, 1};
    for (int pass = 0; pass < (twoSided ? 2 : 1); ++pass)
        for (const auto& tri : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
            Vec3 p[3], normals[3]; Color colours[3]; Surface corner[3];
            for (int k = 0; k < 3; ++k) {
                const int q = tri[size_t(pass ? 2 - k : k)];
                p[k] = at + side * (u[q] * 2.0f - 1.0f) + up * (v[q] * 2.0f - 1.0f);
                normals[k] = n; colours[k] = c;
                corner[k] = Surface{cut, uint8_t(u[q] * 255.0f), uint8_t(v[q] * 255.0f), material};
            }
            mb.addCardTriangle(p, normals, colours, corner);
        }
}

// Making the copy that is seen from far away.
thread_local bool gLight = false;

// What the middle byte of a needle card is cut to.
enum Cut : uint8_t { Needles = 0, Strings = 1, Frond = 2 };

// How big the builder is drawing just now.
float drawnAt(const MeshBuilder& mb) { const float* m = mb.matrix().m; return std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]); }

// A limb from a to b, tapering, round and in bark.
void limb(MeshBuilder& mb, const Vec3& a, const Vec3& b, float ra, float rb, const Color& c, int sides = 6) {
    const Vec3 d = b - a; const float len = d.length(); if (len < 0.01f * ra) return;
    if (gLight) { if (ra * drawnAt(mb) < 0.012f) return; sides = 4; }
    const Vec3 along = d / len, s = cross(std::fabs(along.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, along).normalised(), t = cross(along, s); Surface bark = surfaces::Foliage; bark.material = surfaces::BarkTex; bark.roughness = c.g > 0.7f ? 255 : 230;
    for (int i = 0; i < sides; ++i) {
        const float u = float(i) * kTwoPi / float(sides), v = float(i + 1) * kTwoPi / float(sides); const Vec3 n = s * std::cos(u) + t * std::sin(u), m = s * std::cos(v) + t * std::sin(v), p[4] = {a + n * ra, a + m * ra, b + m * rb, b + n * rb};
        mb.addCardTriangle({p[0], p[1], p[2]}, {n, m, m}, {c, c, c}, {bark, bark, bark}); mb.addCardTriangle({p[0], p[2], p[3]}, {n, m, n}, {c, c, c}, {bark, bark, bark});
    }
}

// A whole head of leaves: clumps all over it, each at the end of its own bough from
// somewhere up the middle, and shade within. `low` is how far under it they reach.
void crown(MeshBuilder& mb, const Vec3& fork, const Vec3& centre, const Vec3& radii, float r, const Color& bark, const Color& leaf, Rng& rng, int clumps, int sprays, float big = 0.44f, float low = -0.55f) {
    Rng* const whole = &rng; const float turn = rng.range(0.0f, kTwoPi), size = std::cbrt(radii.x * radii.y * radii.z); limb(mb, fork - Vec3{0, size * 0.10f, 0}, {centre.x, std::max(fork.y, centre.y + radii.y * 0.50f), centre.z}, r * 0.74f, r * 0.16f, bark, 6);
    for (int i = 0; i < clumps; ++i) {
        Rng rng(int32_t(whole->nextUInt() & 0x7FFFFFFFu));       // its own, so that both copies of a tree have it in the same place
        const float y = lerpf(0.97f, low, (float(i) + 0.4f) / float(clumps)) + rng.range(-0.08f, 0.08f), ring = std::sqrt(std::max(0.0f, 1.0f - y * y)), a = turn + float(i) * 2.39996f + rng.range(-0.35f, 0.35f), out = rng.range(0.56f, 0.80f);
        const Vec3 at = centre + Vec3{std::cos(a) * ring * radii.x, y * radii.y, std::sin(a) * ring * radii.z} * out; const float q = size * big * rng.range(0.80f, 1.22f);
        const Vec3 from = lerp(fork, Vec3{centre.x, std::max(fork.y, centre.y + radii.y * 0.45f), centre.z}, saturate(0.5f + y * 0.6f)), knee = lerp(from, at, 0.55f) - Vec3{0, size * 0.06f, 0};
        limb(mb, from, knee, r * 0.42f, r * 0.26f, bark, 5); limb(mb, knee, at, r * 0.26f, r * 0.08f, bark, 4);
        nature::foliage(mb, at, {q * rng.range(0.95f, 1.2f), q * rng.range(0.72f, 0.9f), q * rng.range(0.95f, 1.2f)}, palette::jitter(y > 0 ? palette::tint(leaf, y * 0.05f) : palette::shade(leaf, -y * 0.20f), rng, 0.045f), rng, sprays);
    }
}

// Roots flaring into the ground, a trunk that leans a little, and the forks.
Vec3 trunk(MeshBuilder& mb, Rng& rng, float r, float height, const Color& bark, int sides = 7) {
    const Vec3 mid{rng.bell() * 0.08f, height * 0.5f, rng.bell() * 0.08f}, top = mid + Vec3{rng.bell() * 0.1f, height * 0.5f, rng.bell() * 0.1f};
    limb(mb, {0, -0.12f, 0}, {0, 0.16f, 0}, r * 1.6f, r * 1.12f, palette::shade(bark, 0.06f), sides);
    limb(mb, {0, 0.14f, 0}, mid, r * 1.15f, r * 0.9f, bark, sides);
    limb(mb, mid, top, r * 0.92f, r * 0.7f, bark, sides);
    return top;
}

struct Stood { MeshBuilder& mb; Stood(MeshBuilder& m, float k) : mb(m) { mb.pushMatrix(); mb.scale(k); } ~Stood() { mb.popMatrix(); } };

void buildOak(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.7f, 4.3f), r = rng.range(0.075f, 0.115f), spread = height * 0.27f;
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.07f), leaf = seasonalLeaf(season01, rng);
    const Vec3 fork = trunk(mb, rng, r, height * 0.36f, bark, 9);
    crown(mb, fork, {fork.x * 0.6f, height * 0.64f, fork.z * 0.6f}, {spread * rng.range(1.45f, 1.75f), height * 0.34f, spread * rng.range(1.45f, 1.75f)}, r, bark, leaf, rng, 15, 7, 0.46f);
}

void buildPine(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.4f, 6.2f), wide = height * rng.range(0.19f, 0.25f);
    const Color bark = palette::jitter(palette::shade(palette::TrunkBrown, 0.15f), rng, 0.06f), needle = palette::jitter(palette::LeafPine, rng, 0.07f);
    limb(mb, {0, -0.1f, 0}, {0, height * 0.98f, 0}, 0.085f, 0.008f, palette::shade(bark, 0.2f), 6);
    // Boughs all the way up in a long spiral, each drooping a little more the lower it
    // hangs, and each turned about its own length so there is always some of it to see.
    const int boughs = int(height * (gLight ? 15.0f : 34.0f));
    for (int i = 0; i < boughs; ++i) {
        const float t = std::pow(float(i) / float(boughs - 1), 1.15f), y = height * lerpf(0.11f, 0.97f, t), len = (wide * std::pow(1.0f - t, 0.80f) + 0.10f) * rng.range(0.80f, 1.14f), a = float(i) * 2.39996f + rng.range(-0.25f, 0.25f), droop = lerpf(0.46f, -0.55f, t * t) + rng.range(-0.12f, 0.12f), roll = (i & 1 ? 0.75f : -0.75f) + rng.range(-0.35f, 0.35f);
        const Vec3 out{std::cos(a), 0, std::sin(a)}, along = Vec3{out.x, -droop, out.z}.normalised(), across = Vec3{-out.z, roll, out.x}.normalised();
        card(mb, Vec3{0, y, 0} + along * (len * 0.5f), along * (len * 0.5f), across * (len * (gLight ? 0.66f : 0.46f)), (out * 0.8f + Vec3{0, 0.6f, 0}).normalised(), palette::jitter(palette::shade(needle, (1.0f - t) * 0.12f), rng, 0.06f), surfaces::NeedleCardTex, false, Needles);
    }
    // The leader.
    for (float a : {0.0f, 1.57f}) card(mb, {0, height * 0.98f, 0}, {0, 0.22f, 0}, Vec3{std::cos(a), 0, std::sin(a)} * 0.10f, {0, 1, 0}, palette::tint(needle, 0.08f), surfaces::NeedleCardTex, false);
}

void buildBirch(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(3.0f, 4.7f);
    const Color bark = palette::jitter(palette::hex("DEDACF"), rng, 0.03f), leaf = palette::tint(seasonalLeaf(std::min(0.95f, season01 + 0.08f), rng), 0.06f);
    const Vec3 fork = trunk(mb, rng, 0.065f, height * 0.6f, bark, 6);
    // Light, layered and taller than it is wide.
    limb(mb, fork, {fork.x * 0.5f, height * 0.93f, fork.z * 0.5f}, 0.045f, 0.010f, bark, 5);
    crown(mb, {fork.x, height * 0.42f, fork.z}, {fork.x * 0.6f, height * 0.66f, fork.z * 0.6f}, {height * 0.19f, height * 0.33f, height * 0.19f}, 0.06f, palette::shade(bark, 0.45f), leaf, rng, 13, 6, 0.42f, -0.85f);
}

void buildWillow(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.8f, 3.8f);
    const Color bark = palette::jitter(palette::TrunkPale, rng, 0.06f), leaf = palette::shiftHue(seasonalLeaf(season01, rng), 12.0f);
    const Vec3 fork = trunk(mb, rng, 0.115f, height * 0.45f, bark, 9);
    crown(mb, fork, {fork.x, height * 0.74f, fork.z}, {1.10f, 0.70f, 1.10f}, 0.12f, bark, leaf, rng, 11, 7, 0.44f, 0.0f);
    // Curtains of hanging shoots, in two layers.
    for (int layer = 0; layer < 3; ++layer) {
        const int n = (layer == 2 ? 11 : layer ? 15 : 19) / (gLight ? 2 : 1); const float r = layer == 2 ? 0.62f : layer ? 0.88f : 1.08f;
        for (int i = 0; i < n; ++i) {
            const float a = (float(i) + rng.range(-0.3f, 0.3f)) / float(n) * kTwoPi, len = rng.range(0.55f, 0.95f) * (layer ? 0.9f : 1.0f);
            const Vec3 out{std::cos(a), 0, std::sin(a)}, across{-out.z, 0, out.x}, top = Vec3{fork.x, height * 0.72f, fork.z} + out * r;
            const Vec3 down = Vec3{out.x * 0.12f, -1.0f, out.z * 0.12f}.normalised();
            card(mb, top + down * len * 0.8f, down * len, across * (gLight ? 0.42f : 0.27f), (out + Vec3{0, 0.35f, 0}).normalised(), palette::jitter(palette::shade(leaf, layer ? 0.12f : 0.02f), rng, 0.05f), surfaces::NeedleCardTex, false, Strings);
        }
    }
}

void buildPoplar(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(4.2f, 6.4f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.05f), leaf = seasonalLeaf(season01, rng);
    limb(mb, {0, -0.1f, 0}, {0, height * 0.85f, 0}, 0.085f, 0.02f, bark, 7);
    // Everything in it reaches up, close to the trunk.
    for (int i = 0; i < 15; ++i) {
        const float t = float(i) / 14.0f, q = (0.36f * std::sin(0.55f + t * 2.3f) + 0.05f) * rng.range(0.85f, 1.15f), a = float(i) * 2.39996f, out = q * 0.62f; const Vec3 at{std::cos(a) * out, height * lerpf(0.20f, 0.95f, t), std::sin(a) * out};
        limb(mb, {0, at.y - 0.35f, 0}, at, 0.03f, 0.010f, bark, 4); foliage(mb, at, {q, q * 1.35f, q}, palette::jitter(leaf, rng, 0.04f), rng, 6);
    }
}

void buildPalm(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.2f, 5.0f);
    const Color bark  = palette::jitter(palette::hex("8A7A5C"), rng, 0.06f);
    const Color frond = palette::jitter(palette::hex("4E8F42"), rng, 0.07f);
    // A trunk that leans and then straightens, ringed where old leaves came away.
    const float lean = rng.range(-0.55f, 0.55f), way = rng.range(0.0f, kTwoPi); const auto up = [&](float t) { const float o = lean * (1.0f - (1.0f - t) * (1.0f - t)); return Vec3{std::cos(way) * o, height * t, std::sin(way) * o}; }; constexpr int kRings = 14;
    limb(mb, up(0) - Vec3{0, 0.1f, 0}, up(0.05f), 0.135f, 0.095f, bark, 8); for (int i = 0; i < kRings; ++i) limb(mb, up(float(i) / kRings), up(float(i + 1) / kRings), lerpf(0.088f, 0.064f, float(i) / kRings), lerpf(0.094f, 0.070f, float(i) / kRings), i & 1 ? bark : palette::shade(bark, 0.07f), 8);
    const Vec3 top = up(1.0f); const int fronds = rng.range(17, 22) / (gLight ? 2 : 1);
    for (int i = 0; i < fronds; ++i) {
        // Each rises, arches over and hangs, its leaflets folded down either side.
        const float a = float(i) * 2.39996f, t = float(i) / float(fronds), len = rng.range(1.25f, 1.6f); float pitch = lerpf(1.25f, -0.25f, t); Vec3 at = top; const Vec3 out{std::cos(a), 0, std::sin(a)}, side{-out.z, 0, out.x}; const Color c = palette::jitter(palette::shade(frond, t * 0.16f), rng, 0.05f); constexpr int kParts = 5;
        Vec3 row[kParts + 1], hang[kParts + 1], face[kParts + 1];
        for (int k = 0; k <= kParts; ++k) { const Vec3 along = out * std::cos(pitch) + Vec3{0, std::sin(pitch), 0}, n = Vec3{0, std::cos(pitch), 0} - out * std::sin(pitch); row[k] = at; hang[k] = n * -0.13f; face[k] = (n + Vec3{0, 0.3f, 0}).normalised(); at += along * (len / kParts); pitch -= 1.75f / kParts; }
        for (float e : {-1.0f, 1.0f}) for (int k = 0; k < kParts; ++k) {
            const auto s = [&](int q, float v) { return Surface{Frond, uint8_t(float(q) / kParts * 255.0f), uint8_t(127.5f + 127.0f * v), surfaces::NeedleCardTex}; }; const Vec3 b0 = row[k] + side * (e * 0.30f) + hang[k], b1 = row[k + 1] + side * (e * 0.30f) + hang[k + 1], n0 = (face[k] + side * (e * 0.4f)).normalised(), n1 = (face[k + 1] + side * (e * 0.4f)).normalised();
            mb.addCardTriangle({row[k], row[k + 1], b1}, {n0, n1, n1}, {c, c, c}, {s(k, 0), s(k + 1, 0), s(k + 1, e)}); mb.addCardTriangle({row[k], b1, b0}, {n0, n1, n0}, {c, c, c}, {s(k, 0), s(k + 1, e), s(k, e)});
        }
    }
}

void buildDeadTree(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(2.2f, 3.6f);
    const Color bark = palette::jitter(palette::hex("6A5F52"), rng, 0.08f);

    limb(mb, {0, -0.05f, 0}, {0, height * 0.6f, 0}, 0.15f, 0.10f, bark, 7); limb(mb, {0, height * 0.6f, 0}, {rng.bell() * 0.15f, height, rng.bell() * 0.15f}, 0.10f, 0.02f, bark, 6);

    const int branches = rng.range(3, 6);
    for (int i = 0; i < branches; ++i) {
        const float a = rng.range(0.0f, kTwoPi), y = rng.range(height * 0.4f, height * 0.85f), len = rng.range(0.5f, 1.1f); const Vec3 out{std::cos(a), 0, std::sin(a)}, elbow = Vec3{0, y, 0} + (out + Vec3{0, 0.5f, 0}) * len * 0.5f, tip = elbow + (out * 0.5f + Vec3{rng.bell() * 0.3f, 0.7f, rng.bell() * 0.3f}) * len * 0.5f;
        limb(mb, {0, y, 0}, elbow, 0.055f, 0.035f, bark, 5); limb(mb, elbow, tip, 0.035f, 0.008f, bark, 4); limb(mb, elbow, elbow + (out + Vec3{rng.bell(), 0.2f, rng.bell()}) * len * 0.3f, 0.022f, 0.006f, bark, 4);
    }
}

void buildAppleTree(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.2f, 3.0f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.06f);
    const Color leaf = seasonalLeaf(season01, rng);

    limb(mb, {0, -0.05f, 0}, {0, height * 0.42f, 0}, 0.075f, 0.055f, bark, 8);
    crown(mb, {0, height * 0.40f, 0}, {0, height * 0.74f, 0}, {0.78f, 0.56f, 0.78f}, 0.07f, bark, leaf, rng, 11, 7, 0.46f, -0.4f);

    // Fruit appears only in the back half of the year.
    if (season01 > 0.5f && season01 < 0.9f) {
        const int apples = rng.range(4, 9);
        const Color apple = rng.chance(0.3f) ? palette::hex("D8C24A") : palette::hex("C43A33");
        for (int i = 0; i < apples; ++i) {
            const Vec3 p{rng.bell() * 0.62f,
                         height * 0.78f + rng.bell() * 0.4f,
                         rng.bell() * 0.62f};
            mb.addFacetedSphere(p, Vec3{0.085f}, 2, 4, apple);
        }
    }
}

} // namespace

void foliage(MeshBuilder& mb, const Vec3& centre, const Vec3& radii, const Color& leaf, Rng& rng, int sprays, bool twoSided, float grain) {
    const float size = std::cbrt(radii.x * radii.y * radii.z), real = drawnAt(mb); sprays = gLight ? std::max(4, sprays / 2 + 1) : sprays * 3 / 2;
    if (gLight) {
        Surface shade = surfaces::Foliage; shade.material = surfaces::HedgeTex; mb.pushSurface(shade); mb.addFacetedSphere(centre, radii * 0.50f, 2, 4, palette::shade(leaf, 0.30f), 0.12f, &rng); mb.popSurface();
    } else for (int i = 0, inner = std::max(3, sprays / 3); i < inner; ++i) {
        // Shaded leaves further in, so that there is never a clear view through.
        const float a = float(i) * kPi / float(inner) + rng.range(-0.3f, 0.3f), q = size * 0.62f; const Vec3 side{std::cos(a), rng.range(-0.3f, 0.3f), std::sin(a)}, up = Vec3{rng.range(-0.4f, 0.4f), 1.0f, rng.range(-0.4f, 0.4f)}.normalised();
        card(mb, centre, side.normalised() * q, up * q, {0, 1, 0}, palette::jitter(palette::shade(leaf, 0.34f), rng, 0.04f), surfaces::LeafCardTex, twoSided, uint8_t(clampf(q * real / 0.0125f, 4.0f, 60.0f)));
    }
    for (int i = 0; i < sprays; ++i) {
        // Even over the sphere, by the golden angle, then nudged.
        const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(sprays), ring = std::sqrt(std::max(0.0f, 1.0f - y * y)), a = float(i) * 2.39996f + rng.range(-0.4f, 0.4f);
        const Vec3 n = Vec3{std::cos(a) * ring, y, std::sin(a) * ring};
        const Vec3 at = centre + Vec3{n.x * radii.x, n.y * radii.y, n.z * radii.z} * rng.range(0.52f, 0.88f);
        // Each card is tipped off the surface so none is ever seen quite edge-on.
        const Vec3 tilt = (n + Vec3{rng.range(-0.9f, 0.9f), rng.range(-0.9f, 0.9f), rng.range(-0.9f, 0.9f)}).normalised();
        Vec3 side = cross(std::fabs(tilt.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, tilt).normalised();
        const Vec3 up = cross(tilt, side);
        const float q = size * std::min(1.0f, grain * 1.15f) * rng.range(0.55f, 0.78f) * (gLight ? 1.30f : 1.0f); const uint8_t leaves = uint8_t(clampf(q * real / 0.0095f, 4.0f, 60.0f));     // each as long as a hand
        // Sunlit on top and at the tips, dim underneath.
        card(mb, at, side * q, up * q, (n + Vec3{0, 0.25f, 0}).normalised(), palette::jitter(y > 0.0f ? palette::tint(leaf, y * 0.09f) : palette::shade(leaf, -y * 0.16f), rng, 0.05f), surfaces::LeafCardTex, twoSided, leaves);
    }
}

void hedge(MeshBuilder& mb, const Vec3& foot, const Vec3& size, const Color& c, Rng& rng) {
    const bool alongX = size.x >= size.z; const float length = alongX ? size.x : size.z, thick = (alongX ? size.z : size.x) * 0.5f, high = size.y; const int parts = std::max(3, int(length / 0.075f));
    constexpr int kRound = 9; static const float across[kRound] = {-0.92f, -1.04f, -1.02f, -0.80f, 0.0f, 0.80f, 1.02f, 1.04f, 0.92f}, up[kRound] = {0.0f, 0.35f, 0.78f, 0.96f, 1.0f, 0.96f, 0.78f, 0.35f, 0.0f};
    std::vector<Vec3> p, n; std::vector<Color> tint; const float phase = rng.range(0.0f, 9.0f);
    for (int i = 0; i <= parts; ++i) {
        const float u = float(i) / float(parts), x = (u - 0.5f) * length, end = std::min({1.0f, 0.55f + float(std::min(i, parts - i)) * 0.45f}), tall = 1.0f + 0.05f * std::sin(x * 9.0f + phase) + rng.range(-0.035f, 0.035f);
        for (int k = 0; k < kRound; ++k) {
            const float a = across[k] * thick * end * (1.0f + rng.range(-0.09f, 0.09f)), y = up[k] * high * tall * (0.93f + 0.07f * end), out = i == 0 ? -0.8f : i == parts ? 0.8f : 0.0f; const Vec3 q = Vec3{across[k] * (k == 4 ? 0.0f : 1.0f), k > 2 && k < 6 ? 1.3f : 0.15f, out};
            p.push_back(foot + (alongX ? Vec3{x, y, a} : Vec3{a, y, x})); n.push_back((alongX ? Vec3{q.z, q.y, q.x} : Vec3{q.x, q.y, q.z}).normalised()); tint.push_back(palette::shade(c, 0.26f * (1.0f - up[k])));
        }
    }
    Surface leafy = surfaces::Foliage; leafy.material = surfaces::HedgeTex; mb.pushSurface(leafy);
    const auto tri = [&](size_t a, size_t b, size_t d) { Vec3 q[3] = {p[a], p[b], p[d]}, m[3] = {n[a], n[b], n[d]}; Color t[3] = {tint[a], tint[b], tint[d]}; if (dot(cross(q[1] - q[0], q[2] - q[0]), m[0] + m[1] + m[2]) < 0) { std::swap(q[1], q[2]); std::swap(m[1], m[2]); std::swap(t[1], t[2]); } mb.addCardTriangle(q, m, t, {leafy, leafy, leafy}); };
    for (int i = 0; i < parts; ++i) for (int k = 0; k + 1 < kRound; ++k) { const size_t a = size_t(i * kRound + k); tri(a, a + 1, a + kRound + 1); tri(a, a + kRound + 1, a + kRound); }
    // The ends.
    for (int e : {0, parts}) for (int k = 1; k + 1 < kRound; ++k) { const size_t a = size_t(e * kRound); tri(a, a + size_t(k), a + size_t(k) + 1); }
    mb.popSurface();
    // Sprigs the shears missed, so that it has no clean edge against the sky.
    for (int i = 0; i < int(length / 0.021f); ++i) {
        const float x = rng.range(-0.5f, 0.5f) * length, round = rng.range(-1.25f, 1.25f), a = std::sin(round) * thick * 0.98f, y = high * (0.90f + 0.09f * std::cos(round)), r = rng.range(0.012f, 0.021f), turn = rng.range(-0.9f, 0.9f), lean = rng.range(-0.5f, 0.5f);
        const Vec3 out = (alongX ? Vec3{turn * 0.4f, 1.1f, std::sin(round)} : Vec3{std::sin(round), 1.1f, turn * 0.4f}).normalised(), side = Vec3{std::cos(turn * 3.0f), lean * 0.5f, std::sin(turn * 3.0f)}.normalised();
        card(mb, foot + (alongX ? Vec3{x, y, a} : Vec3{a, y, x}) + out * r * 0.35f, side * r, (out + side * lean * 0.4f).normalised() * r, out, palette::jitter(palette::tint(c, 0.05f), rng, 0.06f), surfaces::LeafCardTex, true, 4);
    }
}

Color seasonalLeaf(float season01, Rng& rng) {
    Color c;
    if (season01 < 0.25f)
        c = lerp(palette::LeafSpring, palette::LeafSummer, season01 / 0.25f);
    else if (season01 < 0.55f)
        c = palette::LeafSummer;
    else if (season01 < 0.8f)
        c = lerp(palette::LeafSummer, palette::LeafAutumn, (season01 - 0.55f) / 0.25f);
    else
        c = lerp(palette::LeafAutumn, palette::shade(palette::LeafAutumn, 0.35f),
                 (season01 - 0.8f) / 0.2f);
    return palette::jitter(c, rng, 0.08f);
}

void buildTree(MeshBuilder& mb, TreeKind kind, int32_t seed, float season01, bool fine) {
    gLight = !fine;
    const Stood stood(mb, cityscape::scale::kTree);
    // Leaves scatter light rather than reflecting it; without this a canopy
    // reads as painted plastic under a low sun.
    mb.pushSurface(surfaces::Foliage);
    Rng rng(seed);
    switch (kind) {
        case TreeKind::Pine:      buildPine(mb, rng); break;
        case TreeKind::Birch:     buildBirch(mb, rng, season01); break;
        case TreeKind::Willow:    buildWillow(mb, rng, season01); break;
        case TreeKind::Poplar:    buildPoplar(mb, rng, season01); break;
        case TreeKind::Palm:      buildPalm(mb, rng); break;
        case TreeKind::DeadTree:  buildDeadTree(mb, rng); break;
        case TreeKind::AppleTree: buildAppleTree(mb, rng, season01); break;
        default:                  buildOak(mb, rng, season01); break;
    }
    mb.popSurface(); gLight = false;
}

void buildStreetTree(MeshBuilder& mb, int32_t seed, bool narrow, const Vec3& away, float season01, bool fine) {
    gLight = !fine; Rng rng(seed); mb.pushSurface(surfaces::Foliage);
    const float height = narrow ? rng.range(0.66f, 0.88f) : rng.range(0.74f, 1.05f), spread = narrow ? rng.range(0.105f, 0.130f) : rng.range(0.17f, 0.23f), r = rng.range(0.011f, 0.016f), fork = height * rng.range(0.36f, 0.42f);
    const Color bark = palette::jitter(palette::hex("7A6E5E"), rng, 0.05f), leaf = seasonalLeaf(season01, rng); mb.addFlatQuad({0, 0.004f, 0}, 0.085f, 0.085f, palette::hex("4A3B2C"));
    const Vec3 lean = away * (narrow ? 0.050f : 0.035f), top{rng.bell() * 0.01f + lean.x * 0.4f, fork, rng.bell() * 0.01f + lean.z * 0.4f}; limb(mb, {0, -0.01f, 0}, {0, 0.03f, 0}, r * 1.7f, r * 1.1f, bark, 7); limb(mb, {0, 0.028f, 0}, top, r * 1.1f, r * 0.8f, bark, 7);
    const Vec3 mid{lean.x, (fork + height) * 0.5f, lean.z}; const float tall = (height - fork) * 0.5f; limb(mb, top, {mid.x, height * 0.86f, mid.z}, r * 0.75f, r * 0.2f, bark, 5);
    crown(mb, top, mid + Vec3{0, tall * 0.08f, 0}, {spread, tall * 1.05f, spread}, r, bark, leaf, rng, narrow ? 10 : 13, 6, 0.46f);
    mb.popSurface(); gLight = false;
}

// Low scrub used to dress parks, verges and untended farmland.
void buildBush(MeshBuilder& mb, int32_t seed) {
    const Stood stood(mb, cityscape::scale::kTree);
    Rng rng(seed);
    const Color c = palette::jitter(palette::BushGreen, rng, 0.08f);

    const int blobs = rng.range(2, 4);
    for (int i = 0; i < blobs; ++i) {
        const Vec3 p{rng.bell() * 0.22f, rng.range(0.14f, 0.3f), rng.bell() * 0.22f};
        const float r = rng.range(0.22f, 0.4f);
        foliage(mb, p, {r, r * 0.8f, r}, palette::jitter(c, rng, 0.05f), rng, 12, true);
    }
}

// Boulders. Also used as the quarry's visible stone. Each is a block broken along a
// dozen planes, its edges worn round, sitting in the ground with chips about it.
void buildRock(MeshBuilder& mb, int32_t seed, float scale, bool fine) {
    const Stood stood(mb, cityscape::scale::kTree);
    Rng rng(seed);
    const Color c = palette::jitter(palette::Rock, rng, 0.1f); Surface stone = surfaces::Stone; stone.material = surfaces::RockTex; mb.pushSurface(stone);
    const int lumps = rng.range(2, 5), chips = fine ? rng.range(3, 8) : 0;
    for (int i = 0; i < lumps + chips; ++i) {
        const bool chip = i >= lumps; const float a = rng.range(0.0f, kTwoPi), out = (chip ? rng.range(0.4f, 0.85f) : i == 0 ? 0.0f : rng.range(0.22f, 0.45f)) * scale, big = (chip ? rng.range(0.03f, 0.08f) : i == 0 ? rng.range(0.30f, 0.46f) : rng.range(0.13f, 0.28f)) * scale;
        const Vec3 at{std::cos(a) * out, big * 0.22f, std::sin(a) * out}, stretch{rng.range(0.85f, 1.35f), rng.range(0.60f, 0.95f), rng.range(0.85f, 1.25f)}; Vec3 face[13]; float far[13];
        for (int k = 0; k < 13; ++k) { const float y = 1.0f - 2.0f * (float(k) + 0.5f) / 13.0f, t = float(k) * 2.39996f + rng.range(-0.5f, 0.5f), q = std::sqrt(std::max(0.0f, 1.0f - y * y)); face[k] = Vec3{std::cos(t) * q, y + rng.range(-0.2f, 0.2f), std::sin(t) * q}.normalised(); far[k] = rng.range(0.70f, 1.0f); }
        const int rows = !fine ? 5 : chip ? 6 : 18, cols = !fine ? 7 : chip ? 8 : 26; const float turn = rng.range(0.0f, 9.0f);
        const auto on = [&](float v, float u) {
            const float ph = v * kPi, th = u * kTwoPi; const Vec3 d{std::sin(ph) * std::cos(th), std::cos(ph), std::sin(ph) * std::sin(th)}; float s = 0.0f; for (int k = 0; k < 13; ++k) { const float f = std::max(0.0f, dot(d, face[k])) / far[k], f2 = f * f, f4 = f2 * f2, f8 = f4 * f4; s += f8 * f8 * f4; }
            const float r = std::pow(s, -1.0f / 20.0f) * (1.0f + 0.018f * std::sin(d.x * 13.0f + turn) * std::sin(d.y * 11.0f + turn * 2.0f) * std::sin(d.z * 12.0f)); return at + Vec3{d.x * stretch.x, d.y * stretch.y, d.z * stretch.z} * (r * big); };
        std::vector<Vec3> p, n; const Color shade = palette::jitter(c, rng, 0.05f);
        for (int v = 0; v <= rows; ++v) for (int u = 0; u <= cols; ++u) { const float V = float(v) / float(rows), U = float(u) / float(cols), e = 0.012f, V0 = clampf(V, 0.02f, 0.98f); p.push_back(on(V, U)); n.push_back(cross(on(V0, U + e) - on(V0, U - e), on(V0 + e, U) - on(V0 - e, U)).normalised()); if (dot(n.back(), p.back() - at) < 0) n.back() = n.back() * -1.0f; }
        const size_t w = size_t(cols + 1); const auto tri = [&](size_t x, size_t y, size_t z) { if ((p[x] - p[y]).length() < 1e-6f || (p[y] - p[z]).length() < 1e-6f || (p[z] - p[x]).length() < 1e-6f) return; if (dot(cross(p[y] - p[x], p[z] - p[x]), n[x] + n[y] + n[z]) < 0) std::swap(y, z); mb.addCardTriangle({p[x], p[y], p[z]}, {n[x], n[y], n[z]}, {shade, shade, shade}, {stone, stone, stone}); };
        for (size_t v = 0; v < size_t(rows); ++v) for (size_t u = 0; u < size_t(cols); ++u) { const size_t k = v * w + u; tri(k, k + w, k + w + 1); tri(k, k + w + 1, k + 1); }
    }
    mb.popSurface();
}

// Wildflowers in the long grass: drifts of one or two kinds, as they grow.
void buildFlowerPatch(MeshBuilder& mb, int32_t seed, bool fine) {
    Rng rng(seed); constexpr float M = cityscape::scale::kMetre;
    // Petals, how many; how wide the flower, how tall it stands, in metres.
    struct Kind { Color petal, heart; int petals; float wide, tall, cup; };
    static const Kind kinds[] = {{palette::hex("F4F3EE"), palette::hex("E2B52B"), 11, 0.060f, 0.42f, 8.0f}, {palette::hex("CC2F1E"), palette::hex("1E1A1C"), 4, 0.085f, 0.52f, 42.0f}, {palette::hex("F0C61E"), palette::hex("D29A12"), 5, 0.042f, 0.38f, 38.0f}, {palette::hex("3F5FC4"), palette::hex("5A3E8E"), 9, 0.052f, 0.55f, 26.0f}, {palette::hex("D58BB8"), palette::hex("E9D77A"), 5, 0.050f, 0.36f, 20.0f}};
    const Kind pair[2] = {kinds[size_t(rng.range(0, 5))], kinds[size_t(rng.range(0, 5))]}; const Color stem = palette::hex("5B7F3A");
    const auto strip = [&](const Vec3& a, const Vec3& b, const Vec3& side, const Vec3& n, const Color& c0, const Color& c1, uint8_t cut) {
        const auto s = [&](float u, float v) { return Surface{uint8_t(cut * 16 + 8), uint8_t(u * 255.0f), uint8_t(v * 255.0f), surfaces::PlantTex}; };
        mb.addCardTriangle({a - side, a + side, b + side}, {n, n, n}, {c0, c0, c1}, {s(0, 0), s(0, 1), s(1, 1)}); mb.addCardTriangle({a - side, b + side, b - side}, {n, n, n}, {c0, c1, c1}, {s(0, 0), s(1, 1), s(1, 0)}); };
    const int flowers = fine ? rng.range(75, 110) : 30, grass = fine ? 120 : 0;
    for (int i = 0; i < grass; ++i) { const float a = rng.range(0.0f, kTwoPi), r = std::sqrt(rng.range(0.0f, 1.0f)) * 0.42f, t = rng.range(0.0f, kTwoPi), h = rng.range(0.22f, 0.50f) * M; const Vec3 p{std::cos(a) * r, 0, std::sin(a) * r}, lean{std::cos(t) * h * 0.45f, h, std::sin(t) * h * 0.45f}, side{-std::sin(t) * 0.011f * M, 0, std::cos(t) * 0.011f * M}; strip(p, p + lean, side, {0, 1, 0}, palette::shade(stem, 0.12f), palette::tint(palette::hex("8C9A4E"), rng.range(0.0f, 0.2f)), 2); }
    for (int i = 0; i < flowers; ++i) {
        const Kind& k = pair[rng.chance(0.7f) ? 0 : 1]; const float a = rng.range(0.0f, kTwoPi), r = std::sqrt(rng.range(0.0f, 1.0f)) * 0.33f, h = k.tall * rng.range(0.8f, 1.35f) * M, t = rng.range(0.0f, kTwoPi), wide = k.wide * 2.3f * rng.range(0.8f, 1.15f) * M; const Vec3 p{std::cos(a) * r, 0, std::sin(a) * r}, top = p + Vec3{std::cos(t) * h * 0.18f, h, std::sin(t) * h * 0.18f}; const Color petal = palette::jitter(k.petal, rng, 0.04f);
        if (!fine) { const float q = wide * 0.75f; mb.pushSurface(surfaces::Foliage); mb.addQuad(top + Vec3{-q, 0, q}, top + Vec3{q, 0, q}, top + Vec3{q, 0, -q}, top + Vec3{-q, 0, -q}, petal); mb.popSurface(); continue; }
        for (int s = 0; s < 2; ++s) strip(p, top, s ? Vec3{0.0035f * M, 0, 0} : Vec3{0, 0, 0.0035f * M}, {0, 1, 0}, palette::shade(stem, 0.1f), stem, 2);
        for (int s = 0; s < 2; ++s) { const float b = t + float(s) * 2.7f; const Vec3 at = lerp(p, top, 0.22f + 0.24f * float(s)); strip(at, at + Vec3{std::cos(b) * h * 0.26f, h * 0.10f, std::sin(b) * h * 0.26f}, Vec3{-std::sin(b), 0, std::cos(b)} * (0.018f * M), {0, 1, 0}, stem, palette::tint(stem, 0.08f), 1); }
        const Vec3 up = Vec3{std::cos(t) * 0.35f, 1.0f, std::sin(t) * 0.35f}.normalised(), s0 = cross(up, Vec3{1, 0, 0}).normalised(), s1 = cross(up, s0); const float cup = std::sin(k.cup * 0.01745f), flat = std::cos(k.cup * 0.01745f);
        for (int q = 0; q < k.petals; ++q) { const float b = float(q) * kTwoPi / float(k.petals); const Vec3 out = s0 * std::cos(b) + s1 * std::sin(b), side = (s1 * std::cos(b) - s0 * std::sin(b)) * (wide * 0.5f * std::min(1.0f, 4.6f / float(k.petals))); strip(top + out * wide * 0.06f, top + (out * flat + up * cup) * wide * 0.5f, side, up, palette::shade(petal, 0.12f), petal, 6); }
        mb.pushSurface(surfaces::Foliage); mb.addFacetedSphere(top + up * (wide * 0.05f), Vec3{wide * 0.13f}, 3, 6, k.heart); mb.popSurface();
    }
}

TreeKind kindForTile(TerrainType terrain, float height, float heightScale, Rng& rng) {
    // Palms only right at the waterline, conifers take over with altitude, and
    // the broadleaves fill the temperate middle.
    if (terrain == TerrainType::Beach) return TreeKind::Palm;

    const float altitude = heightScale > 0.0f ? saturate(height / heightScale) : 0.0f;
    if (altitude > 0.52f) return rng.chance(0.85f) ? TreeKind::Pine : TreeKind::DeadTree;

    if (terrain == TerrainType::Riverbank)
        return rng.chance(0.5f) ? TreeKind::Willow : TreeKind::Poplar;

    const float roll = rng.nextFloat();
    if (altitude > 0.34f) return roll < 0.55f ? TreeKind::Pine : TreeKind::Birch;
    if (roll < 0.46f) return TreeKind::Oak;
    if (roll < 0.66f) return TreeKind::Birch;
    if (roll < 0.80f) return TreeKind::Poplar;
    if (roll < 0.92f) return TreeKind::Pine;
    return TreeKind::AppleTree;
}

} // namespace cityscape::nature
