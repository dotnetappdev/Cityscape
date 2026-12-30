#include "math/scale.h"
#include "mesh/nature.h"

#include <array>
#include <cmath>

namespace cityscape::nature {
namespace {

// One card with its own coordinates in the spare surface bytes. `side` and `up`
// are half its width and height; every corner is lit as if it faced `n`.
void card(MeshBuilder& mb, const Vec3& at, const Vec3& side, const Vec3& up, const Vec3& n, const Color& c, uint8_t material, bool twoSided) {
    const float u[] = {0, 1, 1, 0}, v[] = {0, 0, 1, 1};
    for (int pass = 0; pass < (twoSided ? 2 : 1); ++pass)
        for (const auto& tri : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
            Vec3 p[3], normals[3]; Color colours[3]; Surface corner[3];
            for (int k = 0; k < 3; ++k) {
                const int q = tri[size_t(pass ? 2 - k : k)];
                p[k] = at + side * (u[q] * 2.0f - 1.0f) + up * (v[q] * 2.0f - 1.0f);
                normals[k] = n; colours[k] = c;
                corner[k] = Surface{230, uint8_t(u[q] * 255.0f), uint8_t(v[q] * 255.0f), material};
            }
            mb.addCardTriangle(p, normals, colours, corner);
        }
}

// A limb from a to b, tapering.
void limb(MeshBuilder& mb, const Vec3& a, const Vec3& b, float ra, float rb, const Color& c, int sides = 6) {
    const Vec3 d = b - a; const float len = d.length();
    if (len < 0.01f) return;
    mb.pushMatrix();
    mb.translate(a);
    mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg);
    mb.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg);
    mb.addCylinder(Vec3{}, ra, rb, len, sides, c, false);
    mb.popMatrix();
}

// Roots flaring into the ground, a trunk that leans a little, and the forks.
Vec3 trunk(MeshBuilder& mb, Rng& rng, float r, float height, const Color& bark, int sides = 7) {
    const Vec3 mid{rng.bell() * 0.08f, height * 0.5f, rng.bell() * 0.08f}, top = mid + Vec3{rng.bell() * 0.1f, height * 0.5f, rng.bell() * 0.1f};
    limb(mb, {0, -0.12f, 0}, {0, 0.16f, 0}, r * 1.9f, r * 1.15f, palette::shade(bark, 0.06f), sides);
    limb(mb, {0, 0.14f, 0}, mid, r * 1.15f, r * 0.9f, bark, sides);
    limb(mb, mid, top, r * 0.92f, r * 0.7f, bark, sides);
    return top;
}

struct Stood { MeshBuilder& mb; Stood(MeshBuilder& m, float k) : mb(m) { mb.pushMatrix(); mb.scale(k); } ~Stood() { mb.popMatrix(); } };

void buildOak(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.7f, 4.3f), r = rng.range(0.1f, 0.16f), spread = height * 0.27f;
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.07f), leaf = seasonalLeaf(season01, rng);
    const Vec3 fork = trunk(mb, rng, r, height * 0.42f, bark);
    // Boughs reach out to each part of the crown, so it hangs together.
    const int lobes = rng.range(4, 6);
    const float turn = rng.range(0.0f, kTwoPi);
    for (int i = 0; i < lobes; ++i) {
        const float a = turn + float(i) / float(lobes) * kTwoPi + rng.range(-0.3f, 0.3f);
        const Vec3 at{std::cos(a) * spread * rng.range(0.75f, 1.05f), height * rng.range(0.56f, 0.7f), std::sin(a) * spread * rng.range(0.75f, 1.05f)};
        limb(mb, fork, at, r * 0.55f, r * 0.2f, bark, 5);
        const float q = spread * rng.range(0.68f, 0.86f);
        foliage(mb, at, {q, q * 0.78f, q}, palette::jitter(leaf, rng, 0.05f), rng, 11);
    }
    const float q = spread * rng.range(0.85f, 1.0f);
    foliage(mb, {fork.x, height * 0.84f, fork.z}, {q, q * 0.8f, q}, palette::tint(leaf, 0.04f), rng, 14);
}

void buildPine(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.4f, 6.2f), wide = height * rng.range(0.19f, 0.25f);
    const Color bark = palette::jitter(palette::shade(palette::TrunkBrown, 0.15f), rng, 0.06f), needle = palette::jitter(palette::LeafPine, rng, 0.07f);
    limb(mb, {0, -0.1f, 0}, {0, height * 0.92f, 0}, 0.12f, 0.012f, palette::shade(bark, 0.2f), 6);
    // Whorls of boughs, each drooping a little more the lower it hangs.
    const int whorls = int(height * 3.1f);
    for (int w = 0; w < whorls; ++w) {
        const float t = float(w) / float(whorls - 1), y = height * lerpf(0.14f, 0.93f, t), len = wide * std::pow(1.0f - t, 0.72f) + 0.2f;
        const int boughs = t > 0.8f ? 4 : 6;
        const float turn = rng.range(0.0f, kTwoPi);
        for (int i = 0; i < boughs; ++i) {
            const float a = turn + float(i) / float(boughs) * kTwoPi + rng.range(-0.2f, 0.2f), q = len * rng.range(0.86f, 1.12f), droop = lerpf(0.42f, -0.05f, t) + rng.range(-0.08f, 0.08f);
            const Vec3 out{std::cos(a), 0, std::sin(a)}, along = Vec3{out.x, -droop, out.z}.normalised(), across{-out.z, 0, out.x};
            const Color c = palette::jitter(palette::shade(needle, (1.0f - t) * 0.1f), rng, 0.05f);
            card(mb, Vec3{0, y, 0} + along * (q * 0.5f), along * (q * 0.5f), (across + Vec3{0, rng.range(-0.25f, 0.25f), 0}) * (q * 0.44f), (out * 0.8f + Vec3{0, 0.75f, 0}).normalised(), c, surfaces::NeedleCardTex, false);
        }
    }
    // The leader.
    for (float a : {0.0f, 1.57f}) card(mb, {0, height * 0.96f, 0}, {0, 0.3f, 0}, Vec3{std::cos(a), 0, std::sin(a)} * 0.13f, {0, 1, 0}, palette::tint(needle, 0.08f), surfaces::NeedleCardTex, false);
}

void buildBirch(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(3.0f, 4.7f);
    const Color bark = palette::jitter(palette::hex("DEDACF"), rng, 0.03f), leaf = palette::tint(seasonalLeaf(std::min(0.95f, season01 + 0.08f), rng), 0.06f);
    const Vec3 fork = trunk(mb, rng, 0.065f, height * 0.6f, bark, 6);
    for (int i = 0; i < 7; ++i) {
        const float y = rng.range(0.15f, height * 0.5f);
        mb.pushMatrix(); mb.rotateY(rng.range(0.0f, 360.0f));
        mb.addBox({0.058f, y, 0.0f}, {0.02f, rng.range(0.02f, 0.06f), 0.07f}, palette::hex("3A3630"));
        mb.popMatrix();
    }
    // Light, layered and taller than it is wide.
    for (int i = 0; i < 5; ++i) {
        const float t = float(i) / 4.0f, a = rng.range(0.0f, kTwoPi), out = i == 4 ? 0.0f : 0.34f, q = lerpf(0.56f, 0.34f, t) * height / 3.8f;
        const Vec3 at{fork.x * 0.5f + std::cos(a) * out, height * lerpf(0.5f, 0.93f, t), fork.z * 0.5f + std::sin(a) * out};
        limb(mb, {fork.x * t, at.y - 0.4f, fork.z * t}, at, 0.03f, 0.012f, bark, 4);
        foliage(mb, at, {q, q * 0.85f, q}, palette::jitter(leaf, rng, 0.05f), rng, 10);
    }
}

void buildWillow(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.8f, 3.8f);
    const Color bark = palette::jitter(palette::TrunkPale, rng, 0.06f), leaf = palette::shiftHue(seasonalLeaf(season01, rng), 12.0f);
    const Vec3 fork = trunk(mb, rng, 0.17f, height * 0.45f, bark);
    foliage(mb, {fork.x, height * 0.74f, fork.z}, {1.02f, 0.66f, 1.02f}, leaf, rng, 24);
    // Curtains of hanging shoots, in two layers.
    for (int layer = 0; layer < 2; ++layer) {
        const int n = layer ? 9 : 14; const float r = layer ? 0.72f : 1.08f;
        for (int i = 0; i < n; ++i) {
            const float a = (float(i) + rng.range(-0.3f, 0.3f)) / float(n) * kTwoPi, len = rng.range(0.55f, 0.95f) * (layer ? 0.9f : 1.0f);
            const Vec3 out{std::cos(a), 0, std::sin(a)}, across{-out.z, 0, out.x}, top = Vec3{fork.x, height * 0.72f, fork.z} + out * r;
            const Vec3 down = Vec3{out.x * 0.12f, -1.0f, out.z * 0.12f}.normalised();
            card(mb, top + down * len * 0.8f, down * len, across * 0.3f, (out + Vec3{0, 0.35f, 0}).normalised(), palette::jitter(palette::shade(leaf, layer ? 0.12f : 0.02f), rng, 0.05f), surfaces::NeedleCardTex, false);
        }
    }
}

void buildPoplar(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(4.2f, 6.4f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.05f), leaf = seasonalLeaf(season01, rng);
    limb(mb, {0, -0.1f, 0}, {0, height * 0.8f, 0}, 0.13f, 0.03f, bark, 6);
    for (int i = 0; i < 6; ++i) {
        const float t = float(i) / 5.0f, q = 0.5f * std::sin(0.55f + t * 2.3f) + 0.06f;
        foliage(mb, {rng.bell() * 0.05f, height * lerpf(0.24f, 0.93f, t), rng.bell() * 0.05f}, {q, height * 0.13f, q}, palette::jitter(leaf, rng, 0.04f), rng, 9);
    }
}

void buildPalm(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.2f, 5.0f);
    const Color bark  = palette::jitter(palette::hex("8A7A5C"), rng, 0.06f);
    const Color frond = palette::jitter(palette::hex("4E8F42"), rng, 0.07f);
    const float lean = rng.range(-9.0f, 9.0f);

    mb.pushMatrix();
    mb.rotateZ(lean);

    // Segmented trunk, so it curves slightly rather than being a straight pole.
    constexpr int segments = 6;
    for (int i = 0; i < segments; ++i) {
        const float t = float(i) / float(segments);
        mb.pushMatrix();
        mb.translate(std::sin(t * 2.2f) * 0.12f, height * t, 0.0f);
        mb.addCylinder(Vec3{}, lerpf(0.16f, 0.1f, t), lerpf(0.15f, 0.09f, t),
                       height / float(segments) * 1.05f, 6, bark, false);
        mb.popMatrix();
    }

    const int fronds = rng.range(6, 9);
    for (int i = 0; i < fronds; ++i) {
        const float a = float(i) / float(fronds) * 360.0f + rng.range(-10.0f, 10.0f);
        mb.pushMatrix();
        mb.translate(std::sin(2.2f) * 0.12f, height, 0.0f);
        mb.rotateY(a);
        mb.rotateZ(rng.range(18.0f, 42.0f));
        mb.translate(0.7f, 0.0f, 0.0f);
        // An arch of two cards with the leaflets hanging either side.
        for (float e : {-1.0f, 1.0f}) card(mb, {0.0f, -0.04f, e * 0.13f}, {0.78f, 0.0f, 0.0f}, {0.0f, -0.1f, e * 0.24f}, {0.2f, 0.95f, 0.0f}, palette::jitter(frond, rng, 0.05f), surfaces::NeedleCardTex, false);
        mb.popMatrix();
    }
    mb.popMatrix();
}

void buildDeadTree(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(2.2f, 3.6f);
    const Color bark = palette::jitter(palette::hex("6A5F52"), rng, 0.08f);

    mb.addCylinder(Vec3{}, 0.14f, 0.07f, height, 5, bark, false);

    const int branches = rng.range(3, 6);
    for (int i = 0; i < branches; ++i) {
        const float a = rng.range(0.0f, 360.0f);
        const float y = rng.range(height * 0.4f, height * 0.9f);
        const float len = rng.range(0.5f, 1.1f);
        mb.pushMatrix();
        mb.rotateY(a);
        mb.translate(0.0f, y, 0.0f);
        mb.rotateZ(rng.range(-55.0f, -25.0f));
        mb.translate(len * 0.5f, 0.0f, 0.0f);
        mb.addBox(Vec3{}, {len, 0.06f, 0.06f}, bark);
        mb.popMatrix();
    }
}

void buildAppleTree(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.2f, 3.0f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.06f);
    const Color leaf = seasonalLeaf(season01, rng);

    mb.addCylinder(Vec3{}, 0.11f, 0.09f, height * 0.45f, 6, bark, false);
    for (int i = 0; i < 3; ++i) {
        const float t = float(i) / 3.0f * kTwoPi;
        foliage(mb, {std::cos(t) * 0.3f, height * 0.74f, std::sin(t) * 0.3f}, {0.5f, 0.44f, 0.5f}, palette::jitter(leaf, rng, 0.04f), rng, 11);
    }
    foliage(mb, {0.0f, height * 0.92f, 0.0f}, {0.46f, 0.4f, 0.46f}, leaf, rng, 9);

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
    mb.pushSurface(surfaces::Foliage);
    mb.addFacetedSphere(centre, radii * 0.68f, 3, 6, palette::shade(leaf, 0.3f), 0.06f, &rng);
    mb.popSurface();
    const float size = std::cbrt(radii.x * radii.y * radii.z);
    for (int i = 0; i < sprays; ++i) {
        // Even over the sphere, by the golden angle, then nudged.
        const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(sprays), ring = std::sqrt(std::max(0.0f, 1.0f - y * y)), a = float(i) * 2.39996f + rng.range(-0.4f, 0.4f);
        const Vec3 n = Vec3{std::cos(a) * ring, y, std::sin(a) * ring};
        const Vec3 at = centre + Vec3{n.x * radii.x, n.y * radii.y, n.z * radii.z} * rng.range(0.66f, 0.86f);
        // Each card is tipped off the surface so none is ever seen quite edge-on.
        const Vec3 tilt = (n + Vec3{rng.range(-0.9f, 0.9f), rng.range(-0.9f, 0.9f), rng.range(-0.9f, 0.9f)}).normalised();
        Vec3 side = cross(std::fabs(tilt.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, tilt).normalised();
        const Vec3 up = cross(tilt, side);
        const float q = size * grain * rng.range(0.6f, 0.82f);
        // Sunlit on top and at the tips, dim underneath.
        card(mb, at, side * q, up * q, (n + Vec3{0, 0.25f, 0}).normalised(), palette::jitter(y > 0.0f ? palette::tint(leaf, y * 0.09f) : palette::shade(leaf, -y * 0.16f), rng, 0.05f), surfaces::LeafCardTex, twoSided);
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
        card(mb, foot + (alongX ? Vec3{x, y, a} : Vec3{a, y, x}) + out * r * 0.35f, side * r, (out + side * lean * 0.4f).normalised() * r, out, palette::jitter(palette::tint(c, 0.05f), rng, 0.06f), surfaces::LeafCardTex, true);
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

void buildTree(MeshBuilder& mb, TreeKind kind, int32_t seed, float season01) {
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
    mb.popSurface();
}

void buildStreetTree(MeshBuilder& mb, int32_t seed, bool narrow, const Vec3& away, float season01) {
    Rng rng(seed); mb.pushSurface(surfaces::Foliage);
    const float height = narrow ? rng.range(0.66f, 0.88f) : rng.range(0.74f, 1.05f), spread = narrow ? rng.range(0.105f, 0.130f) : rng.range(0.17f, 0.23f), r = rng.range(0.011f, 0.016f), fork = height * rng.range(0.36f, 0.42f);
    const Color bark = palette::jitter(palette::hex("7A6E5E"), rng, 0.05f), leaf = seasonalLeaf(season01, rng); mb.addFlatQuad({0, 0.004f, 0}, 0.085f, 0.085f, palette::hex("4A3B2C"));
    const Vec3 lean = away * (narrow ? 0.050f : 0.035f), top{rng.bell() * 0.01f + lean.x * 0.4f, fork, rng.bell() * 0.01f + lean.z * 0.4f}; limb(mb, {0, -0.01f, 0}, {0, 0.03f, 0}, r * 1.7f, r * 1.1f, bark, 7); limb(mb, {0, 0.028f, 0}, top, r * 1.1f, r * 0.8f, bark, 7);
    const Vec3 mid{lean.x, (fork + height) * 0.5f, lean.z}; const float tall = (height - fork) * 0.5f; limb(mb, top, {mid.x, height * 0.86f, mid.z}, r * 0.75f, r * 0.2f, bark, 5);
    const int lobes = 4; const float turn = rng.range(0.0f, kTwoPi);
    for (int i = 0; i < lobes; ++i) { const float a = turn + float(i) / float(lobes) * kTwoPi; const Vec3 at = mid + Vec3{std::cos(a) * spread * 0.48f, tall * rng.range(-0.45f, 0.05f), std::sin(a) * spread * 0.48f}; limb(mb, top, at, r * 0.5f, r * 0.18f, bark, 4); const float q = spread * rng.range(0.52f, 0.62f); foliage(mb, at, {q, q * 0.95f, q}, palette::jitter(leaf, rng, 0.04f), rng, 10, false, 0.70f); }
    foliage(mb, mid + Vec3{0, tall * 0.42f, 0}, {spread * 0.70f, tall * 0.62f, spread * 0.70f}, palette::tint(leaf, 0.04f), rng, 14, false, 0.66f);
    mb.popSurface();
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
        foliage(mb, p, {r, r * 0.8f, r}, c, rng, 8, true);
    }
}

// Boulders. Also used as the quarry's visible stone.
void buildRock(MeshBuilder& mb, int32_t seed, float scale) {
    const Stood stood(mb, cityscape::scale::kTree);
    Rng rng(seed);
    const Color c = palette::jitter(palette::Rock, rng, 0.1f);

    const int lumps = rng.range(1, 4);
    for (int i = 0; i < lumps; ++i) {
        const Vec3 p = Vec3{rng.bell() * 0.3f, rng.range(0.05f, 0.25f), rng.bell() * 0.3f} * scale;
        const Vec3 r = Vec3{rng.range(0.25f, 0.5f), rng.range(0.18f, 0.38f),
                            rng.range(0.25f, 0.5f)} * scale;
        // Weathered and half sunk, turned so no two show the same face.
        mb.pushMatrix();
        mb.translate(p.x, p.y * 0.45f, p.z);
        mb.rotateY(rng.range(0.0f, 360.0f));
        mb.rotateX(rng.range(-14.0f, 14.0f));
        mb.pushSurface(surfaces::Stone);
        mb.addFacetedSphere(Vec3{}, r, 6, 10, palette::shade(c, 0.05f * float(i)), 0.085f * scale, &rng);
        mb.popSurface();
        mb.popMatrix();
    }
}

// A clump of wildflowers -- cheap scenery that sells the meadows.
void buildFlowerPatch(MeshBuilder& mb, int32_t seed) {
    const Stood stood(mb, cityscape::scale::kStreet);
    Rng rng(seed);
    const Color stem = palette::hex("5A8C3F");
    const Color petals[] = {palette::FlowerPink, palette::FlowerYellow,
                            palette::hex("B98BD9"), palette::hex("E8E8E8")};

    const int count = rng.range(5, 11);
    for (int i = 0; i < count; ++i) {
        const Vec3 p{rng.bell() * 0.4f, 0.0f, rng.bell() * 0.4f};
        const float h = rng.range(0.12f, 0.26f);
        mb.addBox(p + Vec3{0.0f, h * 0.5f, 0.0f}, {0.018f, h, 0.018f}, stem);
        mb.addFacetedSphere(p + Vec3{0.0f, h, 0.0f}, Vec3{0.045f}, 2, 4,
                            petals[rng.range(0, 4)]);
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
