#include "mesh/crop_mesh.h"
#include "math/scale.h"
#include "mesh/nature.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cityscape::cropmesh {
namespace {

using scale::kMetre;
constexpr float kDeg = 0.01745329f;

// What a leaf is cut to by the shader: see `material == 31` there.
enum Cut : uint8_t { Round = 0, Oval, Strap, Ears, Fern, Lobed, Petal, Blades };

struct Ctx { MeshBuilder& mb; const CropDef& def; float growth; Rng& rng; bool fine; };

Color mixed(const Color& c, Rng& rng, float by) { return palette::jitter(c, rng, by); }

// One leaf: a strip that rises from `at`, arches over and droops. `up` is how
// steeply it sets off and `droop` how far it bends, in degrees; `fold` lifts its
// two halves into a shallow gutter.
void leaf(Ctx& x, const Vec3& at, float yaw, float up, float droop, float length, float width, Cut cut, const Color& base, const Color& tip, int parts, float fold = 0.25f) {
    if (!x.fine) parts = cut == Strap ? std::min(parts, 2) : 1;
    const Vec3 ahead{std::cos(yaw), 0, std::sin(yaw)}, side{-ahead.z, 0, ahead.x}; Vec3 p = at; float a = up; struct Row { Vec3 p, n, s; Color c; float u; }; std::array<Row, 6> row{}; parts = std::min(parts, 5);
    for (int i = 0; i <= parts; ++i) {
        const float u = float(i) / float(parts), ang = a * kDeg; const Vec3 along = ahead * std::cos(ang) + Vec3{0, std::sin(ang), 0}, n = cross(side, along) * -1.0f; row[size_t(i)] = {p, n.y < 0 ? n * -1.0f : n, side, lerp(base, tip, u), u}; p += along * (length / float(parts)); a -= droop / float(parts);
    }
    const auto put = [&](const Row& r, float v) { return r.p + r.s * ((v * 2.0f - 1.0f) * width * 0.5f) + r.n * (std::fabs(v * 2.0f - 1.0f) * width * 0.5f * fold); };
    const auto surf = [&](float u, float v) { return Surface{uint8_t(cut * 16 + 8), uint8_t(u * 255.0f), uint8_t(v * 255.0f), surfaces::PlantTex}; };
    const auto tri = [&](const Row& a0, float va, const Row& b0, float vb, const Row& c0, float vc) {
        const auto normal = [&](const Row& r, float v) { return (r.n + r.s * ((1.0f - v * 2.0f) * fold) + Vec3{0, 0.35f, 0}).normalised(); };
        x.mb.addCardTriangle({put(a0, va), put(b0, vb), put(c0, vc)}, {normal(a0, va), normal(b0, vb), normal(c0, vc)}, {a0.c, b0.c, c0.c}, {surf(a0.u, va), surf(b0.u, vb), surf(c0.u, vc)}); };
    for (int i = 0; i < parts; ++i) {
        const Row &r = row[size_t(i)], &q = row[size_t(i) + 1];
        if (x.fine && fold > 0.0f) { tri(r, 0, r, 0.5f, q, 0.5f); tri(r, 0, q, 0.5f, q, 0); tri(r, 0.5f, r, 1, q, 1); tri(r, 0.5f, q, 1, q, 0.5f); }
        else { tri(r, 0, r, 1, q, 1); tri(r, 0, q, 1, q, 0); }
    }
}

// Standing stalks, sixteen or so to a strip, each strip a little out of true.
void stand(Ctx& x, float height, const Color& foot, const Color& top, Cut cut, int rows, int along, float lift = 0.0f) {
    if (!x.fine) { rows = std::max(4, rows * 3 / 5); along = std::max(2, along * 2 / 3); }
    for (int way = 0; way < 2; ++way) for (int r = 0; r < rows; ++r) for (int k = 0; k < along; ++k) {
        const float step = 1.0f / float(along), z = (float(r) + 0.5f) / float(rows) - 0.5f + x.rng.bell() * 0.35f / float(rows), u0 = float(k) * step - 0.5f, h = height * x.rng.range(0.86f, 1.12f), lean = x.rng.range(-0.30f, 0.30f) * h, skew = x.rng.bell() * 0.4f / float(rows); const float off = x.rng.range(0.0f, 0.2f) * step;
        const auto at = [&](float u, float y, float s) { const float across = z + s + lean * y; return way ? Vec3{across, lift + y * h, u} : Vec3{u, lift + y * h, across}; };
        const Vec3 a = at(u0 - off, 0, -skew), b = at(u0 + step + off, 0, skew), c = at(u0 + step + off, 1, skew), d = at(u0 - off, 1, -skew); const Color f = mixed(foot, x.rng, 0.05f), t = mixed(top, x.rng, 0.06f); const Vec3 n = (Vec3{way ? 0.35f : 0.0f, 1.0f, way ? 0.0f : 0.35f}).normalised();
        const auto s = [&](float u, float v) { return Surface{uint8_t(cut * 16 + 8), uint8_t(u * 255.0f), uint8_t(v * 255.0f), surfaces::PlantTex}; };
        x.mb.addCardTriangle({a, b, c}, {n, n, n}, {f, f, t}, {s(0, 0), s(1, 0), s(1, 1)}); x.mb.addCardTriangle({a, c, d}, {n, n, n}, {f, t, t}, {s(0, 0), s(1, 1), s(0, 1)});
    }
}

// Calls `f` for each plant of so many rows of so many, in its own place and turned its own way.
template <typename Fn> void plants(Ctx& x, int rows, int inRow, Fn&& f) {
    for (int r = 0; r < rows; ++r) for (int k = 0; k < inRow; ++k) {
        const Vec3 at{(float(k) + 0.5f) / float(inRow) - 0.5f + x.rng.bell() * 0.22f / float(inRow), 0, (float(r) + 0.5f) / float(rows) - 0.5f + x.rng.bell() * 0.08f / float(rows)};
        f(at, x.rng.range(0.86f, 1.14f), x.rng.range(0.0f, kTwoPi));
    }
}
void ball(Ctx& x, const Vec3& at, const Vec3& r, const Color& c, int rings = 4, int around = 8) { if (x.fine) x.mb.addFacetedSphere(at, r, rings, around, c); else x.mb.addFacetedSphere(at, r, 3, 6, c); }
void stem(Ctx& x, const Vec3& at, float r, float h, const Color& c) { x.mb.addCylinder(at, r, r * 0.65f, h, x.fine ? 5 : 3, c, false); }

void grain(Ctx& x, float metres) {
    const float ripe = remapf(x.growth, 0.55f, 1.0f, 0.0f, 1.0f), h = metres * kMetre * (0.15f + 0.85f * std::min(1.0f, x.growth * 1.3f)); const Color green = palette::hex("5E8A3C"), straw = lerp(x.def.produceColor, palette::hex("C39A55"), 0.65f);
    const Color foot = lerp(green, palette::shade(straw, 0.22f), ripe), top = lerp(palette::tint(green, 0.12f), straw, ripe); stand(x, h, foot, top, x.growth > 0.6f ? Ears : Blades, 34, 6);
}

void onion(Ctx& x) {
    const float g = x.growth, h = 0.52f * kMetre * g; const Color c = x.def.plantColor;
    plants(x, 11, x.fine ? 16 : 11, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? 6 : 3; i < n; ++i) leaf(x, at, turn + float(i) * 2.4f, x.rng.range(66.0f, 86.0f), x.rng.range(15.0f, 75.0f), h * s * x.rng.range(0.8f, 1.15f), 0.016f * kMetre * 2.2f, Strap, mixed(palette::tint(c, 0.12f), x.rng, 0.04f), palette::shade(c, 0.08f), 3, 0.7f);
        if (g > 0.45f) { const float r = 0.055f * kMetre * remapf(g, 0.45f, 1.0f, 0.5f, 1.0f) * s; ball(x, at + Vec3{0, r * 0.55f, 0}, {r, r * 0.95f, r}, mixed(x.def.produceColor, x.rng, 0.06f)); }
    });
}

// Potatoes and beans: a mound of oval leaves.
void bush(Ctx& x, float metres, int rows, int inRow, int leaves, bool flowers) {
    const float r = metres * kMetre * x.growth; const Color c = x.def.plantColor;
    plants(x, rows, inRow, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? leaves : leaves / 4; i < n; ++i) { const float t = (float(i) + 0.5f) / float(n), y = r * s * (0.25f + 0.70f * t), out = r * s * 0.55f * std::sqrt(1.0f - t * 0.85f), yaw = turn + float(i) * 2.4f; leaf(x, at + Vec3{std::cos(yaw) * out * 0.45f, y * 0.8f, std::sin(yaw) * out * 0.45f}, yaw, lerpf(5.0f, 52.0f, t), 40.0f, r * s * (x.fine ? 0.62f : 0.95f), r * s * (x.fine ? 0.40f : 0.85f), Oval, palette::shade(mixed(c, x.rng, 0.06f), 0.22f * (1.0f - t)), palette::tint(c, 0.06f + 0.10f * t), 2); }
        if (flowers && x.fine && x.growth > 0.5f && x.growth < 0.9f) for (int i = 0; i < 2; ++i) ball(x, at + Vec3{x.rng.bell() * r * 0.4f, r * s * 1.02f, x.rng.bell() * r * 0.4f}, Vec3{0.025f * kMetre}, palette::hex("EDE6F2"), 2, 5);
    });
}

void carrot(Ctx& x) {
    const float h = 0.42f * kMetre * x.growth;
    plants(x, 11, x.fine ? 16 : 11, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? 7 : 3; i < n; ++i) leaf(x, at, turn + float(i) * 2.4f, x.rng.range(48.0f, 80.0f), 55.0f, h * s * 1.15f, h * s * 0.55f, Fern, mixed(x.def.plantColor, x.rng, 0.05f), palette::tint(x.def.plantColor, 0.14f), 2, 0.15f);
        if (x.fine && x.growth > 0.6f) ball(x, at + Vec3{0, 0.006f * kMetre, 0}, Vec3{0.030f * kMetre * s}, mixed(x.def.produceColor, x.rng, 0.05f), 2, 6);
    });
}

void beet(Ctx& x) {
    const bool red = x.def.type == CropType::Beetroot; const float h = 0.42f * kMetre * x.growth; const Color vein = red ? palette::hex("8E2442") : palette::hex("A9BF7C"), blade = red ? palette::hex("4C6A38") : x.def.plantColor;
    plants(x, 10, x.fine ? 13 : 9, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? 8 : 3; i < n; ++i) leaf(x, at, turn + float(i) * 2.4f, x.rng.range(42.0f, 76.0f), 62.0f, h * s * x.rng.range(0.9f, 1.2f), h * s * 0.42f, Oval, mixed(vein, x.rng, 0.05f), mixed(blade, x.rng, 0.07f), 3);
        if (x.growth > 0.45f) { const float r = 0.052f * kMetre * x.growth * s; ball(x, at + Vec3{0, r * 0.45f, 0}, {r, r * 0.9f, r}, mixed(x.def.produceColor, x.rng, 0.06f)); }
    });
}

void cabbage(Ctx& x) {
    const bool lettuce = x.def.type == CropType::Lettuce; const float r = (lettuce ? 0.25f : 0.40f) * kMetre * (0.3f + 0.7f * x.growth); const Color outer = lettuce ? palette::hex("6FA043") : palette::hex("66906A"), heart = lettuce ? palette::hex("9CC264") : palette::hex("A9C98A");
    plants(x, lettuce ? 12 : 10, lettuce ? 13 : 10, [&](const Vec3& at, float s, float turn) {
        const int spread = x.fine ? 8 : 4; const float q = r * s;
        for (int i = 0; i < spread; ++i) leaf(x, at + Vec3{0, 0.01f * kMetre, 0}, turn + float(i) * 2.4f, 22.0f + 5.0f * float(i), lettuce ? 10.0f : 34.0f, q * (1.25f - 0.04f * float(i)), q * (x.fine ? 1.02f : 1.5f), Round, palette::shade(mixed(outer, x.rng, 0.05f), 0.10f), palette::tint(outer, 0.08f), 3, 0.34f);
        // The heart: leaves cupped round one another.
        if (x.growth > 0.4f && x.fine) for (int i = 0; i < 6; ++i) { const float yaw = turn + 0.6f + float(i) * 1.257f * 1.6f, in = 0.34f * q; leaf(x, at + Vec3{std::cos(yaw) * in, q * 0.10f, std::sin(yaw) * in}, yaw, lettuce ? 78.0f : 98.0f, lettuce ? 22.0f : -92.0f, q * (lettuce ? 0.95f : 1.10f), q * 0.95f, Round, mixed(heart, x.rng, 0.04f), palette::tint(heart, 0.10f), 3, lettuce ? 0.30f : -0.25f); }
        if (x.growth > 0.4f && !lettuce) ball(x, at + Vec3{0, q * 0.42f, 0}, {q * 0.40f, q * 0.40f, q * 0.40f}, palette::shade(heart, 0.05f), 4, 9);
    });
}

void tomato(Ctx& x) {
    const float full = 1.5f * kMetre, h = full * x.growth; const Color c = x.def.plantColor;
    plants(x, 6, x.fine ? 13 : 10, [&](const Vec3& at, float s, float turn) {
        if (x.fine) stem(x, at + Vec3{0.03f * kMetre, 0, 0}, 0.012f * kMetre, full * 1.08f, palette::Timber); stem(x, at, 0.012f * kMetre, h * s, palette::tint(c, 0.05f));
        for (int i = 0, n = x.fine ? 22 : 6; i < n; ++i) { const float t = (float(i) + 0.6f) / float(n); leaf(x, at + Vec3{0, h * s * t * 0.92f, 0}, turn + float(i) * 2.4f, lerpf(12.0f, 48.0f, t), 62.0f, 0.44f * kMetre * lerpf(1.0f, 0.55f, t) * (x.fine ? 1.0f : 1.3f), 0.36f * kMetre * (x.fine ? 1.0f : 1.8f), Fern, palette::shade(mixed(c, x.rng, 0.06f), 0.12f), palette::tint(c, 0.07f), 2, 0.2f); }
        if (x.growth > 0.66f) for (int i = 0, n = x.fine ? 7 : 2; i < n; ++i) { const float a = x.rng.range(0.0f, kTwoPi), y = h * x.rng.range(0.15f, 0.72f), r = 0.036f * kMetre * (x.fine ? 1.0f : 1.6f); ball(x, at + Vec3{std::cos(a) * 0.13f * kMetre, y, std::sin(a) * 0.13f * kMetre}, {r, r * 0.88f, r}, lerp(palette::hex("9DB04A"), mixed(x.def.produceColor, x.rng, 0.05f), saturate(remapf(x.growth, 0.7f, 1.0f, 0.2f, 1.2f) + x.rng.range(-0.3f, 0.3f)))); }
    });
}

void pumpkin(Ctx& x) {
    const Color c = x.def.plantColor;
    plants(x, 5, 5, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? 26 : 10; i < n; ++i) { const float a = turn + float(i) * 2.4f, out = 0.115f * std::sqrt((float(i) + 0.4f) / float(n)) * x.growth, up = x.rng.range(0.16f, 0.34f) * kMetre * x.growth; const Vec3 p = at + Vec3{std::cos(a) * out, 0, std::sin(a) * out}; if (x.fine) stem(x, p, 0.008f * kMetre, up, palette::tint(c, 0.12f)); leaf(x, p + Vec3{-std::cos(a) * 0.12f * kMetre, up, -std::sin(a) * 0.12f * kMetre}, a, 14.0f, 38.0f, (x.fine ? 0.46f : 0.70f) * kMetre * s * (0.4f + 0.6f * x.growth), (x.fine ? 0.46f : 0.70f) * kMetre * s * (0.4f + 0.6f * x.growth), Lobed, palette::shade(mixed(c, x.rng, 0.07f), 0.08f), palette::tint(c, 0.06f), 2, 0.22f); }
        if (x.growth > 0.66f) for (int f = 0; f < 2; ++f) {
            const float r = 0.19f * kMetre * remapf(x.growth, 0.66f, 1.0f, 0.4f, 1.0f) * x.rng.range(0.8f, 1.15f), a = turn + 2.0f + float(f) * 2.7f; const Vec3 p = at + Vec3{std::cos(a) * 0.065f, r * 0.72f, std::sin(a) * 0.065f}; const Color o = lerp(palette::hex("7E9A3A"), mixed(x.def.produceColor, x.rng, 0.06f), remapf(x.growth, 0.66f, 0.95f, 0.2f, 1.0f));
            // Ribs: ten fat slices round a middle.
            if (x.fine) for (int k = 0; k < 10; ++k) { const float b = float(k) * kTwoPi / 10.0f; x.mb.addFacetedSphere(p + Vec3{std::cos(b) * r * 0.46f, 0, std::sin(b) * r * 0.46f}, {r * 0.56f, r * 0.76f, r * 0.56f}, 5, 6, k & 1 ? o : palette::shade(o, 0.05f)); } else ball(x, p, {r, r * 0.76f, r}, o);
            stem(x, p + Vec3{0, r * 0.60f, 0}, r * 0.11f, r * 0.42f, palette::hex("5F6B33"));
        }
    });
}

void strawberry(Ctx& x) {
    const float h = 0.24f * kMetre * (0.4f + 0.6f * x.growth); const Color c = x.def.plantColor;
    plants(x, 9, x.fine ? 15 : 11, [&](const Vec3& at, float s, float turn) {
        for (int i = 0, n = x.fine ? 9 : 3; i < n; ++i) for (int k = -1, e = x.fine ? 1 : -1; k <= e; ++k) { const float a = turn + float(i) * 2.4f, t = (float(i) + 0.3f) / float(n), out = x.fine ? std::sqrt(t) * 0.75f : 0.1f; const Vec3 p = at + Vec3{std::cos(a) * h * out, h * s * (1.0f - 0.45f * t), std::sin(a) * h * out}; leaf(x, p, a + float(x.fine ? k : 0) * 1.25f, 14.0f, 40.0f, h * s * (x.fine ? 0.68f : 1.35f), h * s * (x.fine ? 0.56f : 1.2f), Oval, palette::shade(mixed(c, x.rng, 0.05f), 0.10f), palette::tint(c, 0.06f), 1, 0.3f); }
        if (x.growth > 0.6f && x.fine) for (int i = 0; i < 4; ++i) { const float a = x.rng.range(0.0f, kTwoPi), r = 0.021f * kMetre; ball(x, at + Vec3{std::cos(a) * h * 1.25f, r * 1.2f, std::sin(a) * h * 1.25f}, {r, r * 1.25f, r}, i == 3 ? palette::hex("DDE3B0") : mixed(x.def.produceColor, x.rng, 0.05f), 3, 6); }
    });
}

void corn(Ctx& x) {
    const float h = 2.3f * kMetre * x.growth; const float dry = remapf(x.growth, 0.85f, 1.0f, 0.0f, 0.25f); const Color c = lerp(x.def.plantColor, palette::hex("B7A65C"), dry);
    plants(x, 10, x.fine ? 13 : 9, [&](const Vec3& at, float s, float turn) {
        const float tall = h * s; stem(x, at, 0.017f * kMetre, tall, palette::tint(mixed(c, x.rng, 0.05f), 0.08f));
        // Leaves come off to one side and the other, not all round.
        for (int i = 0, n = x.fine ? 9 : 4; i < n; ++i) { const float t = (float(i) + 0.8f) / (float(n) + 1.0f); leaf(x, at + Vec3{0, tall * t * 0.88f, 0}, turn + (i & 1 ? 3.14159f : 0.0f) + x.rng.range(-0.35f, 0.35f), x.rng.range(50.0f, 68.0f), x.rng.range(95.0f, 130.0f), 0.85f * kMetre * (0.3f + 0.7f * x.growth) * (1.0f - 0.45f * std::fabs(t - 0.45f)), 0.10f * kMetre * (x.fine ? 1.0f : 1.25f), Strap, mixed(c, x.rng, 0.06f), palette::tint(c, 0.10f), 4, 0.35f); }
        if (x.growth > 0.66f) {
            if (x.fine) for (int i = 0; i < 6; ++i) leaf(x, at + Vec3{0, tall * 0.97f, 0}, turn + float(i) * 1.05f, i ? 68.0f : 88.0f, 40.0f, 0.24f * kMetre, 0.035f * kMetre, Strap, palette::hex("B9A35E"), palette::hex("D3BE7C"), 2, 0.1f);
            const float a = turn + 0.5f; const Vec3 p = at + Vec3{std::cos(a) * 0.035f * kMetre, tall * 0.46f, std::sin(a) * 0.035f * kMetre}; x.mb.addFacetedSphere(p + Vec3{std::cos(a) * 0.02f * kMetre, 0.10f * kMetre, std::sin(a) * 0.02f * kMetre}, {0.032f * kMetre, 0.13f * kMetre, 0.032f * kMetre}, x.fine ? 5 : 2, x.fine ? 7 : 4, mixed(x.def.produceColor, x.rng, 0.05f)); if (x.fine) for (int i = 0; i < 3; ++i) leaf(x, p, a + float(i) * 2.1f, 84.0f, 14.0f, 0.21f * kMetre, 0.075f * kMetre, Strap, palette::tint(c, 0.10f), palette::tint(c, 0.22f), 2, 0.6f);
        }
    });
}

void sunflower(Ctx& x) {
    const float h = 1.9f * kMetre * x.growth; const Color c = x.def.plantColor;
    plants(x, 8, x.fine ? 9 : 8, [&](const Vec3& at, float s, float turn) {
        const float tall = h * s; stem(x, at, 0.016f * kMetre, tall, palette::tint(c, 0.06f));
        for (int i = 0, n = x.fine ? 10 : 4; i < n; ++i) { const float t = (float(i) + 1.0f) / (float(n) + 1.4f); leaf(x, at + Vec3{0, tall * t, 0}, turn + float(i) * 2.4f, 34.0f, 72.0f, 0.34f * kMetre * (1.1f - 0.45f * t), 0.27f * kMetre * (1.1f - 0.45f * t), Oval, palette::shade(mixed(c, x.rng, 0.05f), 0.08f), palette::tint(c, 0.07f), 2, 0.2f); }
        if (x.growth < 0.7f) return;
        // They all look the same way, more or less, as they do in a real field.
        x.mb.pushMatrix(); x.mb.translate(at + Vec3{0, tall, 0}); x.mb.rotateY(35.0f + x.rng.range(-14.0f, 14.0f)); x.mb.rotateX(x.rng.range(48.0f, 70.0f)); const float r = 0.10f * kMetre * s;
        for (int ring = 0; ring < (x.fine ? 2 : 1); ++ring) for (int i = 0, n = x.fine ? 15 : 7; i < n; ++i) { const float a = (float(i) + 0.5f * float(ring)) * kTwoPi / float(n); leaf(x, {std::cos(a) * r * 0.85f, 0.004f * kMetre * float(ring), std::sin(a) * r * 0.85f}, a, 12.0f + 14.0f * float(ring), 24.0f, r * 1.05f, r * (x.fine ? 0.44f : 0.95f), Petal, palette::hex("E39A1C"), mixed(x.def.produceColor, x.rng, 0.04f), 2, 0.15f); }
        x.mb.addFacetedSphere({0, 0, 0}, {r, r * 0.28f, r}, x.fine ? 4 : 2, x.fine ? 14 : 6, palette::hex("3B2A17")); if (x.fine) x.mb.addFacetedSphere({0, r * 0.10f, 0}, {r * 0.55f, r * 0.25f, r * 0.55f}, 4, 12, palette::hex("6A5422"));
        x.mb.popMatrix();
    });
}

void orchard(Ctx& x) {
    for (int i = 0; i < 2; ++i) {
        x.mb.pushMatrix(); x.mb.translate({i ? 0.25f : -0.25f, 0, i ? -0.25f : 0.25f}); x.mb.rotateY(x.rng.range(0.0f, 360.0f)); x.mb.scale(lerpf(0.4f, 1.0f, x.growth) * x.rng.range(0.9f, 1.1f)); const float h = 4.2f * kMetre; const Color c = mixed(palette::hex("4F7436"), x.rng, 0.06f), bark = mixed(palette::TrunkBrown, x.rng, 0.06f);
        x.mb.addCylinder({}, 0.012f, 0.009f, h * 0.45f, 7, bark, false);
        for (int b = 0; b < 4; ++b) { const float a = float(b) * 1.571f + 0.4f; nature::foliage(x.mb, {std::cos(a) * h * 0.24f, h * (0.60f + 0.05f * float(b & 1)), std::sin(a) * h * 0.24f}, Vec3{h * 0.23f, h * 0.20f, h * 0.23f}, mixed(c, x.rng, 0.05f), x.rng, x.fine ? 34 : 9, false, x.fine ? 0.55f : 1.0f); }
        nature::foliage(x.mb, {0, h * 0.80f, 0}, Vec3{h * 0.25f, h * 0.19f, h * 0.25f}, palette::tint(c, 0.04f), x.rng, x.fine ? 38 : 9, false, x.fine ? 0.55f : 1.0f);
        if (x.growth > 0.8f) for (int f = 0; f < (x.fine ? 46 : 10); ++f) { const float a = x.rng.range(0.0f, kTwoPi), y = x.rng.range(-0.75f, 0.7f), q = std::sqrt(1.0f - y * y) * h * 0.44f; ball(x, {std::cos(a) * q, h * 0.68f + y * h * 0.24f, std::sin(a) * q}, Vec3{0.042f * kMetre * (x.fine ? 1.0f : 1.7f)}, mixed(x.def.produceColor, x.rng, 0.08f), 3, 6); }
        x.mb.popMatrix();
    }
}

void trellis(Ctx& x) {
    const bool hops = x.def.type == CropType::Hops; const float full = (hops ? 4.6f : 1.8f) * kMetre, h = full * x.growth; const Color c = x.def.plantColor; const int rows = hops ? 3 : 4, vines = hops ? 6 : 8;
    for (int r = 0; r < rows; ++r) {
        const float z = (float(r) + 0.5f) / float(rows) - 0.5f; for (float px : {-0.25f, 0.25f}) stem(x, {px, 0, z}, 0.05f * kMetre, full * 1.03f, palette::Timber); for (float up : {0.5f, 0.75f, 1.0f}) if (!hops || up == 1.0f) x.mb.addBox({0, full * up, z}, {1.0f, 0.010f * kMetre, 0.010f * kMetre}, palette::MetalSteel);
        if (x.growth < 0.05f) continue;
        for (int k = 0; k < vines; ++k) {
            const float vx = (float(k) + 0.5f) / float(vines) - 0.5f; stem(x, {vx, 0, z}, 0.025f * kMetre, h * (hops ? 1.0f : 0.5f), palette::hex(hops ? "6F7F3F" : "5B4430"));
            const float leafy = (hops ? 0.34f : 0.34f) * kMetre * (x.fine ? 1.0f : 1.9f);
            for (int i = 0, n = x.fine ? (hops ? 62 : 40) : 10; i < n; ++i) { const float t = hops ? (float(i) + 0.5f) / float(n) : 0.34f + 0.66f * (float(i) + 0.5f) / float(n), a = float(i) * 2.4f + float(k), wide = hops ? 0.10f * kMetre * (0.8f + t * 2.2f) : 0.13f * kMetre; const Vec3 p{vx + (hops ? std::cos(a) * wide : x.rng.range(-0.5f, 0.5f) / float(vines) * 1.1f), h * t, z + std::sin(a) * wide}; leaf(x, p, a + x.rng.range(-0.5f, 0.5f), x.rng.range(-55.0f, 25.0f), 50.0f, leafy * x.rng.range(0.7f, 1.05f), leafy * x.rng.range(0.7f, 1.0f), Lobed, palette::shade(mixed(c, x.rng, 0.07f), 0.10f), palette::tint(c, 0.05f), 2, 0.2f); }
            if (x.growth > 0.75f) for (int b = 0, n = x.fine ? (hops ? 12 : 3) : 1; b < n; ++b) {
                const float a = x.rng.range(0.0f, kTwoPi), y = h * (hops ? x.rng.range(0.35f, 1.0f) : x.rng.range(0.38f, 0.60f)); const Vec3 p{vx + std::cos(a) * 0.15f * kMetre, y, z + std::sin(a) * 0.24f * kMetre};
                if (hops) { ball(x, p, {0.022f * kMetre, 0.034f * kMetre, 0.022f * kMetre}, mixed(x.def.produceColor, x.rng, 0.05f), 3, 5); continue; }
                // A bunch: narrower towards the bottom.
                if (!x.fine) { ball(x, p, {0.06f * kMetre, 0.11f * kMetre, 0.06f * kMetre}, x.def.produceColor); continue; }
                for (int g = 0; g < 16; ++g) { const float d = float(g) / 16.0f, q = 0.045f * kMetre * (1.0f - d * 0.85f), e = float(g) * 2.4f; x.mb.addFacetedSphere(p + Vec3{std::cos(e) * q, -d * 0.17f * kMetre, std::sin(e) * q}, Vec3{0.014f * kMetre}, 3, 5, mixed(x.def.produceColor, x.rng, 0.08f)); }
            }
        }
    }
}

} // namespace

void build(MeshBuilder& mb, CropType type, int stage, int32_t seed, bool fine) {
    const CropDef& def = cropdb::get(type); const float growth = saturate(float(stage) / float(kStageCount - 1));
    Rng rng(seed); Ctx x{mb, def, growth, rng, fine};
    if (def.form == CropForm::Paddy) { mb.pushSurface(surfaces::Water); mb.addFlatQuad({0, 0.012f, 0}, 1.0f, 1.0f, Color{0.30f, 0.38f, 0.33f, 1.0f}); mb.popSurface(); }
    if (growth <= 0.01f && def.form != CropForm::Trellis && def.form != CropForm::Orchard) return;
    mb.pushSurface(surfaces::Foliage);
    switch (type) {
        case CropType::Wheat: grain(x, 0.95f); break;  case CropType::Barley: grain(x, 0.85f); break;  case CropType::Rye: grain(x, 1.30f); break;  case CropType::Oats: grain(x, 1.05f); break;
        case CropType::Flax: { const float h = 0.8f * kMetre * growth; stand(x, h, palette::hex("5C8260"), growth > 0.6f ? def.produceColor : def.plantColor, growth > 0.6f ? Ears : Blades, 18, 6); break; }
        case CropType::Rice: { const float h = 0.95f * kMetre * growth, ripe = remapf(growth, 0.6f, 1.0f, 0.0f, 1.0f); stand(x, h, palette::hex("5F8F38"), lerp(palette::hex("8CB84C"), def.produceColor, ripe), growth > 0.6f ? Ears : Blades, 16, 6, 0.010f); break; }
        case CropType::Corn: corn(x); break;            case CropType::Sunflower: sunflower(x); break;  case CropType::Onion: onion(x); break;          case CropType::Potato: bush(x, 0.60f, 9, 13, 20, true); break;
        case CropType::Soybean: bush(x, 0.75f, 9, 13, 20, false); break;                                case CropType::Carrot: carrot(x); break;        case CropType::Turnip: case CropType::Beetroot: beet(x); break;
        case CropType::Cabbage: case CropType::Lettuce: cabbage(x); break;                              case CropType::Tomato: tomato(x); break;        case CropType::Pumpkin: pumpkin(x); break;
        case CropType::Strawberry: strawberry(x); break; case CropType::Hops: case CropType::Grapes: trellis(x); break; case CropType::Apples: orchard(x); break;
        default: stand(x, def.matureHeight * 0.95f * kMetre * (0.4f + 0.9f * growth), palette::shade(def.plantColor, 0.12f), palette::tint(def.plantColor, 0.06f), Blades, type == CropType::Pasture ? 26 : 7, 6); break;
    }
    mb.popSurface();
}

} // namespace cityscape::cropmesh
