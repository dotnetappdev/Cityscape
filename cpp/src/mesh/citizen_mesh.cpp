#include "mesh/citizen_mesh.h"
#include "world/region.h"
#include "mesh/humans.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace cityscape::citizenmesh {
namespace {

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) { return options[size_t(rng.range(0, int(N)))]; }
Color mul(const Color& c, float k) { return {c.r * k, c.g * k, c.b * k, c.a}; }
float bell(float x, float w) { const float t = x / w; return std::exp(-t * t); }

// One cross-section of a limb or body: rx across, rz deep at the front and rb
// at the back. `square` pushes it out towards a box; `fold` creases the cloth.
struct Ring {
    Vec3 at; float rx, rz; Color colour; float rb = -1.0f, square = 0.0f, fold = 0.0f;
    float back() const { return rb < 0.0f ? rz : rb; }
};

// The spine: how the shoulders turn against the hips, and how far the back is
// bent. Applied to everything above the waist as it is built.
struct Spine {
    bool on = false; float waist = 0, neck = 1, turn = 0, stoop = 0, lean = 0;
    Vec3 at(Vec3 p) const {
        if (!on || p.y <= waist) return p;
        const float t = (p.y - waist) / std::max(0.01f, neck - waist), k = smoothstepf(0.0f, 0.9f, std::min(t, 1.0f)) * (t > 1.0f ? std::max(0.0f, 1.0f - (t - 1.0f) * 2.5f) : 1.0f);
        const float a = turn * k, c = std::cos(a), s = std::sin(a);
        Vec3 q{p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
        q.z += stoop * t * t; q.y -= stoop * t * t * 0.35f; q.x += lean * std::sin(std::min(t, 1.0f) * kPi * 0.5f);
        return q;
    }
};
thread_local Spine gSpine;

// Hands a grid of points to the mesh with normals worked out from its shape.
void sheet(MeshBuilder& mb, const std::vector<Vec3>& p, const std::vector<Color>& c, int cols, bool round, const Vec3& pole = {}) {
    const int rows = int(p.size()) / cols;
    std::vector<Vec3> n(p.size());
    for (int i = 0; i < rows; ++i)
        for (int k = 0; k < cols; ++k) {
            const auto at = [&](int r, int q) -> const Vec3& { return p[size_t(r * cols + q)]; };
            const int l = k > 0 ? k - 1 : round ? cols - 2 : 0, r = k + 1 < cols ? k + 1 : round ? 1 : cols - 1;
            const int u = std::max(0, i - 1), d = std::min(rows - 1, i + 1);
            Vec3 across = at(i, r) - at(i, l);
            if (across.length() < 1e-5f) across = at(i == 0 ? std::min(1, rows - 1) : std::max(0, i - 1), r) - at(i == 0 ? std::min(1, rows - 1) : std::max(0, i - 1), l);
            const Vec3 m = cross(at(d, k) - at(u, k), across);
            n[size_t(i * cols + k)] = m.length() > 1e-10f ? m.normalised() : pole;
        }
    mb.addGrid(p, n, c, cols);
}

float spline(float a, float b, float c, float d, float t) {
    return 0.5f * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
}

// A point on the skin over a run of rings, `along` counted in rings.
Ring between(const std::vector<Ring>& r, int lo, int hi, float along) {
    const int i = std::clamp(int(along), lo, std::max(lo, hi - 1)); const float t = clampf(along - float(i), 0.0f, 1.0f);
    const auto g = [&](int k) -> const Ring& { return r[size_t(std::clamp(k, lo, hi))]; };
    const Ring &a = g(i - 1), &b = g(i), &c = g(i + 1), &d = g(i + 2);
    const auto s = [&](auto f) { return spline(f(a), f(b), f(c), f(d), t); };
    Ring o; o.at = {s([](const Ring& q) { return q.at.x; }), s([](const Ring& q) { return q.at.y; }), s([](const Ring& q) { return q.at.z; })};
    const auto size = [&](auto f) { const float lo2 = std::min(f(b), f(c)); return std::max(lo2 * 0.8f, s(f)); };
    o.rx = size([](const Ring& q) { return q.rx; }); o.rz = size([](const Ring& q) { return q.rz; }); o.rb = size([](const Ring& q) { return q.back(); });
    o.square = lerpf(b.square, c.square, t); o.fold = lerpf(b.fold, c.fold, t); o.colour = lerp(b.colour, c.colour, t);
    return o;
}

struct Frame { Vec3 u, w; };
Frame across(const Vec3& run) {
    const Vec3 d = run.length() > 1e-6f ? run.normalised() : Vec3{0, 1, 0};
    Vec3 u = Vec3{1, 0, 0} - d * d.x; u = u.length() < 0.1f ? Vec3{0, 0, 1} : u.normalised();
    return {u, cross(u, d)};
}
Vec3 onRing(const Ring& r, const Frame& f, float ca, float sa, float grow = 1.0f, float out = 0.0f) {
    const float deep = sa * f.w.z >= 0.0f || std::fabs(f.w.z) < 0.2f ? r.rz : r.back(), box = 1.0f + r.square * (1.0f / std::max(std::fabs(ca), std::fabs(sa)) - 1.0f);
    return r.at + f.u * (ca * (r.rx * box * grow + out)) + f.w * (sa * (deep * box * grow + out));
}

// A smooth skin over a run of rings. Two rings at the same place give a hard
// edge between colours, as at a cuff or a belt. Which way is the front follows
// the limb, so `sa` > 0 is always towards +Z for one that hangs down or stands up.
void skin(MeshBuilder& mb, const std::vector<Ring>& rings, int sides) {
    const int last = int(rings.size()) - 1, cuts = sides >= 20 ? 4 : sides >= 14 ? 3 : sides >= 9 ? 2 : 1;
    int from = 0;
    while (from < last) {
        int to = from;
        while (to < last && (rings[size_t(to + 1)].at - rings[size_t(to)].at).length() > 1e-4f) ++to;
        if (to == from) { ++from; continue; }
        std::vector<Vec3> p; std::vector<Color> c; float run = 0; Vec3 prev = rings[size_t(from)].at;
        const int steps = (to - from) * cuts;
        for (int i = 0; i <= steps; ++i) {
            const float a = float(from) + float(i) / float(cuts);
            const Ring r = between(rings, from, to, a);
            const Vec3 way = between(rings, from, to, std::min(float(to), a + 0.25f)).at - between(rings, from, to, std::max(float(from), a - 0.25f)).at;
            const bool down = way.y < 0.0f; const Frame f = across(way);
            run += (r.at - prev).length(); prev = r.at;
            for (int k = 0; k <= sides; ++k) {
                const float t = float(k % sides) / float(sides) * kTwoPi, ca = std::cos(t), sa = std::sin(t);
                float grow = 1.0f, light = 1.0f;
                if (r.fold > 0.0f && sides >= 9) {
                    const float crease = std::sin(run * 150.0f + ca * 2.2f + sa * 1.4f) * (0.6f + 0.4f * std::sin(t * 2.0f + run * 31.0f)) + 0.35f * std::sin(run * 64.0f - t * 3.0f);
                    grow += r.fold * 0.055f * crease; light -= r.fold * 0.10f * std::max(0.0f, -crease);
                }
                (void)down; p.push_back(gSpine.at(onRing(r, f, ca, sa, grow))); c.push_back(mul(r.colour, light));
            }
        }
        const Vec3 d = (rings[size_t(to)].at - rings[size_t(from)].at).normalised();
        sheet(mb, p, c, sides + 1, true, rings[size_t(from)].rx < rings[size_t(to)].rx ? d * -1.0f : d);
        from = to + 1;
        if (from <= last && (rings[size_t(from)].at - rings[size_t(to)].at).length() > 1e-4f) from = to;
    }
}

void blob(MeshBuilder& mb, const Vec3& at, const Vec3& r, const Color& c, int sides) {
    std::vector<Vec3> p, n; std::vector<Color> col;
    const int rows = sides > 7 ? 7 : 4;
    for (int i = 0; i <= rows; ++i) {
        const float a = (float(i) / float(rows) - 0.5f) * kPi, y = std::sin(a), w = std::max(0.001f, std::cos(a));
        for (int k = 0; k <= sides; ++k) {
            const float t = float(k) / float(sides) * kTwoPi; const Vec3 d{std::cos(t) * w, y, std::sin(t) * w};
            p.push_back(gSpine.at(at + Vec3{d.x * r.x, d.y * r.y, d.z * r.z})); n.push_back(Vec3{d.x / r.x, d.y / r.y, d.z / r.z}.normalised()); col.push_back(c);
        }
    }
    mb.addGrid(p, n, col, sides + 1);
}

// --- the head ---------------------------------------------------------------------------

// From chin (-1) to crown (1): width, how far it goes forward, and back.
struct Outline { float y, w, f, b; };
constexpr Outline kHead[] = {{-1.0f, 0.02f, 0.48f, -0.30f}, {-0.965f, 0.30f, 0.70f, -0.02f}, {-0.86f, 0.52f, 0.83f, 0.14f}, {-0.68f, 0.70f, 0.87f, 0.34f},
                             {-0.42f, 0.83f, 0.90f, 0.62f}, {-0.1f, 0.93f, 0.93f, 0.90f}, {0.2f, 0.99f, 0.96f, 1.06f}, {0.45f, 0.985f, 0.94f, 1.08f},
                             {0.68f, 0.86f, 0.78f, 0.94f}, {0.86f, 0.62f, 0.53f, 0.70f}, {0.96f, 0.34f, 0.26f, 0.40f}, {1.0f, 0.02f, 0.0f, 0.06f}};
Outline headAt(float y) {
    const int n = int(std::size(kHead)); int i = 1; while (i < n - 1 && y > kHead[i].y) ++i;
    const float t = clampf((y - kHead[i - 1].y) / (kHead[i].y - kHead[i - 1].y), 0.0f, 1.0f);
    const auto g = [&](int k) -> const Outline& { return kHead[std::clamp(k, 0, n - 1)]; };
    const auto s = [&](auto f) { return spline(f(g(i - 2)), f(g(i - 1)), f(g(i)), f(g(i + 1)), t); };
    return {y, std::max(0.02f, s([](const Outline& o) { return o.w; })), s([](const Outline& o) { return o.f; }), s([](const Outline& o) { return o.b; })};
}

struct Head {
    Vec3 at; float w, h, d;
    float jaw = 1.0f, brow = 1.0f, nose = 1.0f, lips = 1.0f, cheek = 1.0f, eye = 1.0f, noseWide = 1.0f, age = 0.0f;

    // Forward of the plain egg, at `u` across the face and `v` up it.
    float relief(float u, float v) const {
        const float a = std::fabs(u);
        float z = 0.045f * brow * bell(v - 0.21f, 0.10f) * bell(a - 0.3f, 0.42f);
        z -= 0.125f * bell(v - 0.045f, 0.13f) * bell(a - 0.36f, 0.21f);
        z += 0.05f * cheek * bell(v + 0.16f, 0.16f) * bell(a - 0.52f, 0.2f);
        // The nose: a narrow bridge that widens and lifts to the tip.
        if (v < 0.24f && v > -0.42f) {
            const float t = clampf((0.2f - v) / 0.42f, 0.0f, 1.0f), wide = lerpf(0.085f, 0.15f, t * t) * noseWide;
            const float high = v > -0.22f ? (0.03f + 0.25f * std::pow(t, 1.35f)) : 0.28f * smoothstepf(-0.32f, -0.22f, v);
            z += high * nose * bell(u, wide);
            z += 0.085f * nose * bell(v + 0.23f, 0.055f) * bell(a - 0.15f * noseWide, 0.065f);
        }
        z += 0.055f * lips * bell(v + 0.44f, 0.05f) * bell(u, 0.24f) + 0.06f * lips * bell(v + 0.545f, 0.05f) * bell(u, 0.2f);
        z -= 0.03f * bell(v + 0.49f, 0.02f) * bell(u, 0.24f) + 0.035f * bell(v + 0.655f, 0.05f) * bell(u, 0.25f);
        z += 0.06f * bell(v + 0.83f, 0.1f) * bell(u, 0.24f) * (0.6f + 0.4f * jaw);
        // Lines from the nose to the mouth, with the years.
        z -= 0.03f * age * bell(v + 0.36f, 0.15f) * bell(a - (0.24f - (v + 0.3f) * 0.35f), 0.05f);
        return z;
    }
    float width(float y) const { const Outline o = headAt(y); return o.w * lerpf(jaw, 1.0f, smoothstepf(-0.9f, 0.0f, y)) * (1.0f + (cheek - 1.0f) * 0.10f * bell(y + 0.3f, 0.3f)); }
    Vec3 face(float u, float v, float out = 0.0f) const {
        const Outline o = headAt(v); const float s = clampf(u / width(v), -0.999f, 0.999f);
        return at + Vec3{u * w, v * h, (o.f * std::sqrt(1.0f - s * s) + relief(u, v)) * d + out};
    }
    Vec3 round(float y, float ca, float sa, float grow, float out) const {
        const Outline o = headAt(y); const float wide = width(y);
        return at + Vec3{ca * (wide * w * grow + out), y * h, sa * ((sa >= 0 ? o.f : o.b) * d * grow + out)};
    }
};

// A patch that follows the face: a list of places across it, each with a bottom
// and a top.
struct Stripe { float u, lo, hi; };
void patch(MeshBuilder& mb, const Head& hd, const std::vector<Stripe>& s, const Color& c, float out, int rows, float dome = 0.0f) {
    std::vector<Vec3> p; std::vector<Color> col;
    const int cols = int(s.size());
    for (int r = 0; r <= rows; ++r) for (int k = cols - 1; k >= 0; --k) {
        const float t = float(r) / float(rows), mid = std::sin(t * kPi) * std::sin(float(k) / float(cols - 1) * kPi);
        p.push_back(gSpine.at(hd.face(s[size_t(k)].u, lerpf(s[size_t(k)].lo, s[size_t(k)].hi, t), out + dome * mid))); col.push_back(c);
    }
    sheet(mb, p, col, cols, false, {0, 0, 1});
}

void head(MeshBuilder& mb, const Head& hd, const Dye& dye, bool woman, bool beard, int detail, Rng& rng) {
    const Color& tone = dye.c[Dye::Skin];
    const int rows = detail > 1 ? 46 : detail ? 20 : 8, cols = detail > 1 ? 40 : detail ? 20 : 8;
    std::vector<Vec3> p; std::vector<Color> c;
    for (int i = 0; i <= rows; ++i) {
        const float t = float(i) / float(rows), y = i == 0 ? -1.0f : i == rows ? 1.0f : -std::cos(t * kPi) * 0.45f + (t * 2 - 1) * 0.55f;
        for (int k = 0; k <= cols; ++k) {
            // Most of the points go where the features are.
            const float q = float(k) / float(cols) * 2.0f - 1.0f, a = kPi * 0.5f - std::copysign(std::pow(std::fabs(q), detail ? 1.35f : 1.0f), q) * kPi, ca = std::cos(a), sa = std::sin(a);
            Vec3 at = hd.round(y, ca, sa, 1.0f, 0.0f);
            const float u = ca * hd.width(y), front = smoothstepf(0.0f, 0.45f, sa);
            if (detail) at.z += hd.relief(u, y) * hd.d * front;
            // Warmer cheeks and nose, shade under the brow and the chin.
            float k2 = 1.0f - 0.16f * bell(y - 0.07f, 0.10f) * bell(std::fabs(u) - 0.33f, 0.2f) * front - 0.18f * smoothstepf(-0.80f, -1.0f, y) - 0.10f * bell(y + 0.33f, 0.035f) * bell(u, 0.18f) * front;
            p.push_back(gSpine.at(at)); c.push_back(mul(tone, k2));
        }
    }
    mb.pushSurface(surfaces::Skin);
    // The columns run the other way round from a limb's.
    { std::vector<Vec3> q; std::vector<Color> d; for (int i = 0; i <= rows; ++i) for (int k = cols; k >= 0; --k) { q.push_back(p[size_t(i * (cols + 1) + k)]); d.push_back(c[size_t(i * (cols + 1) + k)]); } sheet(mb, q, d, cols + 1, true, {0, 1, 0}); }
    if (!detail) { mb.popSurface(); return; }
    // Ears.
    for (float e : {-1.0f, 1.0f}) {
        const Vec3 at = hd.at + Vec3{e * hd.w * 0.99f, -hd.h * 0.02f, -hd.d * 0.06f};
        blob(mb, at, {hd.w * 0.085f, hd.h * 0.19f, hd.d * 0.15f}, mul(tone, 0.97f), 8);
        blob(mb, at + Vec3{e * hd.w * 0.045f, hd.h * 0.02f, hd.d * 0.01f}, {hd.w * 0.05f, hd.h * 0.12f, hd.d * 0.085f}, mul(tone, 0.80f), 6);
    }
    const auto run = [&](float from, float to, int n, auto lo, auto hi) { std::vector<Stripe> s; for (int i = 0; i <= n; ++i) { const float t = float(i) / float(n), u = lerpf(from, to, t); s.push_back({u, lo(t), hi(t)}); } return s; };
    const int fine = detail > 1 ? 12 : 6;
    // The mouth: a bow above and a fuller lip below, with a line between.
    const Color& lip = dye.c[Dye::Lip]; const float full = 0.05f * hd.lips, half = woman ? 0.25f : 0.27f;
    patch(mb, hd, run(-half, half, fine, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.49f + 0.022f * s * s * s; }, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.49f + 0.022f * s * s * s + full * (1.15f * (1 - s * s) - 0.28f * bell(s, 0.16f)); }), lip, 0.0007f * hd.d / 0.057f, 3);
    patch(mb, hd, run(-half, half, fine, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.49f + 0.022f * s * s * s - full * 1.75f * (1 - s * s * s); }, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.49f + 0.022f * s * s * s; }), mul(lip, 1.06f), 0.0007f * hd.d / 0.057f, 3);
    if (detail > 1) patch(mb, hd, run(-half * 1.02f, half * 1.02f, fine, [&](float t) { return -0.497f + 0.026f * std::pow(std::fabs(t * 2 - 1), 2.5f); }, [&](float t) { return -0.482f + 0.028f * std::pow(std::fabs(t * 2 - 1), 2.5f); }), mul(lip, 0.5f), 0.0012f, 1);
    mb.popSurface();
    // Eyes: a white between two lids, with an iris that looks straight ahead.
    const float open = 0.075f * hd.eye, ex = 0.365f, ew = 0.165f * (0.8f + 0.2f * hd.eye), ey = 0.05f, lift = 0.052f * hd.d;
    for (float e : {-1.0f, 1.0f}) {
        const float a = e < 0 ? -ex - ew : ex - ew, b = a + ew * 2;
        const auto lid = [&](float t, float k) { const float s = t * 2 - 1; return ey + (e * s > 0 ? 0.012f : -0.008f) * std::fabs(s) + k * open * std::pow(std::max(0.0f, 1 - s * s), 0.6f); };
        mb.pushSurface({70, 0, 90, 0});
        patch(mb, hd, run(a, b, fine, [&](float t) { return lid(t, -0.72f); }, [&](float t) { return lid(t, 1.0f); }), palette::hex("E9E5DF"), lift * 0.55f, 4, lift * 0.75f);
        const auto disc = [&](float r, const Color& c, float out) {
            const float cy = ey + open * 0.16f, ry = r * hd.w / hd.h;
            patch(mb, hd, run(e * ex - r, e * ex + r, detail > 1 ? 8 : 4, [&](float t) { const float s = t * 2 - 1; return std::max(cy - ry * std::sqrt(std::max(0.0f, 1 - s * s)), ey - open * 0.66f); }, [&](float t) { const float s = t * 2 - 1; return std::min(cy + ry * std::sqrt(std::max(0.0f, 1 - s * s)), ey + open * 0.95f); }), c, out, 2);
        };
        disc(0.082f * hd.eye, dye.c[Dye::Eye], lift * 1.42f); disc(0.040f * hd.eye, palette::hex("0C0A0B"), lift * 1.52f);
        if (detail > 1) { const float gx = e * ex + 0.026f, gy = ey + open * 0.42f; patch(mb, hd, {{gx - 0.014f, gy - 0.012f, gy + 0.012f}, {gx + 0.014f, gy - 0.012f, gy + 0.012f}}, palette::hex("FFFFFF"), lift * 1.62f, 1); }
        mb.popSurface();
        mb.pushSurface(surfaces::Skin);
        // The upper lid, and the lashes along its edge.
        patch(mb, hd, run(a - 0.01f, b + 0.01f, fine, [&](float t) { return lid(t, 0.90f); }, [&](float t) { return lid(t, 1.0f) + 0.045f; }), mul(tone, 0.88f), lift * 0.75f, 2, lift * 0.7f);
        mb.popSurface();
        patch(mb, hd, run(a - 0.012f, b + 0.012f, fine, [&](float t) { return lid(t, 0.86f); }, [&](float t) { return lid(t, 0.90f) + (woman ? 0.024f : 0.014f); }), palette::hex("1A1412"), lift * 1.05f, 1, lift * 0.75f);
        // Brow.
        const float thick = woman ? 0.022f : 0.036f;
        mb.pushSurface(surfaces::Hair);
        patch(mb, hd, run(e < 0 ? -0.60f : 0.13f, e < 0 ? -0.13f : 0.60f, fine, [&](float t) { const float s = e < 0 ? 1 - t : t; return 0.245f + 0.040f * std::sin(0.35f + s * 2.5f) - 0.014f - thick * (1 - s * 0.75f); }, [&](float t) { const float s = e < 0 ? 1 - t : t; return 0.245f + 0.040f * std::sin(0.35f + s * 2.5f) - 0.014f + thick * (1 - s * 0.7f); }), mul(dye.c[Dye::Hair], 0.85f), 0.0011f, 1);
        mb.popSurface();
    }
    if (detail > 1) {
        for (float e : {-1.0f, 1.0f}) patch(mb, hd, run(e * 0.085f - 0.035f, e * 0.085f + 0.035f, 3, [&](float) { return -0.315f; }, [&](float) { return -0.29f; }), mul(tone, 0.42f), 0.0006f, 1);
    }
    if (beard) {
        // Close to the jaw, joined to a moustache, clear of the mouth.
        const bool trim = rng.chance(0.5f); const float out = (trim ? 0.045f : 0.10f) * hd.d;
        mb.pushSurface(surfaces::Hair);
        std::vector<Vec3> q; std::vector<Color> d; const int n = detail > 1 ? 26 : 14, m = detail > 1 ? 9 : 5;
        for (int r = 0; r <= m; ++r) for (int k = 0; k <= n; ++k) {
            const float a = lerpf(-0.15f, kPi + 0.15f, float(k) / float(n)), side = std::fabs(std::cos(a)), t = float(r) / float(m);
            const float top = lerpf(-0.60f, -0.02f, smoothstepf(0.45f, 1.0f, side)), y = lerpf(-0.99f, top, t), edge = std::sin(clampf(t, 0.0f, 1.0f) * kPi);
            Vec3 at = hd.round(std::max(y, -0.965f), std::cos(a), std::sin(a), 1.0f, out * (0.25f + 0.75f * edge)); at.z += hd.relief(std::cos(a) * hd.width(y), y) * hd.d * smoothstepf(0.0f, 0.45f, std::sin(a)); at.y = hd.at.y + y * hd.h - out * (1 - t) * 0.8f;
            q.push_back(gSpine.at(at)); d.push_back(mul(dye.c[Dye::Hair], 0.86f + 0.16f * float(k % 2)));
        }
        sheet(mb, q, d, n + 1, false, {0, -1, 0});
        patch(mb, hd, run(-0.31f, 0.31f, fine, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.435f - 0.10f * s * s; }, [&](float t) { const float s = std::fabs(t * 2 - 1); return -0.355f - 0.09f * s * s; }), mul(dye.c[Dye::Hair], 0.95f), out * 0.35f, 2, out * 0.4f);
        mb.popSurface();
    }
}

enum class Hair { Bald, Short, Side, Crop, Bob, Long, Bun, Tail, Curly, Afro, Plaits, Fringe, Quiff, TopKnot, Receding, Waves, Count };

// Hair is a shell outside the skull, combed into strands, that tucks inside it
// along the hairline.
void hair(MeshBuilder& mb, const Head& hd, Hair style, const Color& c, int detail) {
    if (style == Hair::Bald) return;
    const bool falls = style == Hair::Long || style == Hair::Bob || style == Hair::Fringe || style == Hair::Waves, curly = style == Hair::Curly || style == Hair::Afro;
    const float from = style == Hair::Long ? -1.75f : style == Hair::Waves ? -1.35f : style == Hair::Fringe ? -1.05f : style == Hair::Receding ? -0.50f : style == Hair::Bob ? -0.92f : curly ? -0.55f : -0.62f;
    const float thick = style == Hair::Afro ? 0.62f : curly ? 0.26f : style == Hair::Waves ? 0.22f : style == Hair::Quiff ? 0.10f : style == Hair::Receding ? 0.05f : style == Hair::Crop ? 0.045f : style == Hair::Short ? 0.10f : falls ? 0.13f : style == Hair::Side ? 0.12f : 0.085f;
    const float line = style == Hair::Bob ? 0.36f : style == Hair::Fringe ? 0.25f : style == Hair::Receding ? 0.86f : style == Hair::Side ? 0.50f : 0.55f;
    const int rows = detail > 1 ? 26 : detail ? 13 : 6, cols = detail > 1 ? 48 : detail ? 24 : 10;
    std::vector<Vec3> p; std::vector<Color> col;
    for (int i = 0; i <= rows; ++i) {
        const float t = float(i) / float(rows);
        for (int k = 0; k <= cols; ++k) {
            const float a = float(k % cols) / float(cols) * kTwoPi + kPi * 0.5f, ca = std::cos(a), sa = std::sin(a), side = std::fabs(ca);
            // Where it stops: over the forehead, round the temples, down behind the ears.
            const float part = style == Hair::Side ? ca * 0.10f : 0.0f;
            const float edge = falls ? lerpf(line + part, from, smoothstepf(0.46f, -0.02f, sa)) : sa > 0.0f ? lerpf(line + part + 0.03f * std::sin(ca * 9.0f), -0.12f, smoothstepf(0.70f, 1.0f, side)) : lerpf(-0.12f, from, smoothstepf(0.0f, 0.6f, -sa));
            const float y = i == rows ? 1.0f : lerpf(edge, 1.0f, std::pow(t, 0.85f)), in = i == 0 ? 0.0f : smoothstepf(0.0f, 0.16f, t);
            const float strand = std::sin(a * (curly ? 9.0f : 21.0f) + y * (curly ? 9.0f : 2.4f) + part * 20.0f) * (style == Hair::Afro ? 0.08f : 0.5f) + std::sin(a * 37.0f + y * (curly ? 13.0f : 1.3f)) * 0.3f + (curly ? std::sin(y * 17.0f + a * 4.0f) * (style == Hair::Afro ? 0.10f : 0.6f) : 0.0f);
            const float up = smoothstepf(0.35f, 0.95f, y);
            float out = thick * (1.0f + 0.13f * strand) * (style == Hair::Side ? 1.0f + 0.7f * up * smoothstepf(-0.6f, 0.7f, ca) : style == Hair::Short ? 1.0f + 0.8f * up : 1.0f);
            if (style == Hair::Quiff) out *= 1.0f + 2.6f * up * smoothstepf(-0.2f, 0.9f, sa);
            if (style == Hair::Waves) out *= 1.0f + 0.30f * std::sin(y * 11.0f + a * 3.0f);
            if (falls) out *= 1.0f + 0.35f * bell(y + 0.35f, 0.5f);
            out = lerpf(-0.03f, out, in);
            Vec3 at;
            if (y > -0.45f || !falls) { at = hd.round(std::max(y, -0.62f), ca, sa, 1.0f, out * hd.w); at.y = hd.at.y + y * hd.h; }
            else {
                // Below the jaw it hangs from there, and lies back over the shoulders.
                at = hd.round(-0.45f, ca, sa, 1.0f, out * hd.w); at.y = hd.at.y + y * hd.h; const float d = -0.45f - y;
                at.x = hd.at.x + (at.x - hd.at.x) * (1.0f + d * 0.16f); at.z = hd.at.z + (at.z - hd.at.z) * (sa > 0 ? 1.0f - d * 0.5f : 1.0f + d * 0.10f) - d * 0.12f * hd.d;
                
            }
            at.y += (out * up * 0.85f) * hd.h * 0.8f;
            p.push_back(gSpine.at(at)); col.push_back(mul(c, (0.94f + 0.13f * strand) * lerpf(0.80f, 1.0f, up) * (i == 0 ? 0.7f : 1.0f)));
        }
    }
    mb.pushSurface(surfaces::Hair);
    sheet(mb, p, col, cols + 1, true, {0, 1, 0});
    const int s = detail > 1 ? 16 : detail ? 10 : 6;
    if (style == Hair::TopKnot) { blob(mb, hd.at + Vec3{0, hd.h * 1.16f, -hd.d * 0.22f}, {hd.w * 0.36f, hd.h * 0.28f, hd.d * 0.32f}, mul(c, 0.96f), s); }
    if (style == Hair::Plaits) for (float e : {-1.0f, 1.0f}) {
        std::vector<Ring> r; for (int i = 0; i <= 9; ++i) { const float t = float(i) / 9.0f, bead = 1.0f + 0.28f * std::fabs(std::sin(t * 14.0f)); r.push_back({hd.at + Vec3{e * hd.w * (0.86f + 0.22f * t), hd.h * (-0.15f - 1.75f * t), hd.d * (-0.34f + 0.20f * t)}, hd.w * 0.15f * bead * (1.0f - 0.35f * t), hd.d * 0.13f * bead * (1.0f - 0.35f * t), mul(c, 0.88f + 0.12f * float(i % 2))}); }
        r.push_back({r.back().at + Vec3{0, -hd.h * 0.12f, 0}, 0.001f, 0.001f, c}); skin(mb, r, s);
    }
    if (style == Hair::Bun) blob(mb, hd.at + Vec3{0, hd.h * 0.66f, -hd.d * 1.02f}, {hd.w * 0.46f, hd.h * 0.36f, hd.d * 0.42f}, mul(c, 0.96f), s);
    if (style == Hair::Tail) {
        const auto at = [&](float y, float z) { return hd.at + Vec3{0, hd.h * y, -hd.d * z}; };
        skin(mb, {{at(0.44f, 0.92f), hd.w * 0.13f, hd.d * 0.13f, c}, {at(0.40f, 1.22f), hd.w * 0.24f, hd.d * 0.22f, c}, {at(0.05f, 1.48f), hd.w * 0.30f, hd.d * 0.25f, c, -1, 0, 0.6f}, {at(-0.6f, 1.46f), hd.w * 0.26f, hd.d * 0.21f, mul(c, 0.94f), -1, 0, 0.6f}, {at(-1.2f, 1.30f), hd.w * 0.14f, hd.d * 0.12f, mul(c, 0.9f)}, {at(-1.45f, 1.24f), 0.002f, 0.002f, c}}, s);
    }
    mb.popSurface();
}

int gAge = 3;

} // namespace

void setAge(int age) { gAge = age; }

Color skinColour(float t) {
    static const Color ramp[] = {palette::hex("F0C6A6"), palette::hex("DFAE88"), palette::hex("C68E63"), palette::hex("A06C45"), palette::hex("77492D"), palette::hex("4E301F")};
    t = clampf(t, 0.0f, 1.0f) * 5.0f; const int i = std::min(4, int(t)); return lerp(ramp[i], ramp[i + 1], t - float(i));
}

Dyes dyesOf(const Dye& d) { Dyes o; if (humans::ready()) for (int i = 0; i < Dye::Count; ++i) o.of[i + 1] = humans::tint(d.c[i]); return o; }

Dye marks() { Dye d; for (int i = 0; i < Dye::Count; ++i) d.c[i] = {0.08f * float(i + 1), 0.8f, 0.0f}; return d; }

Dye dress(uint32_t seed, const Color& skinTone, const Color& hairTone, const Color& eye, bool woman, Stage stage) {
    Rng rng(int32_t(seed & 0x7FFFFFFFu)); Dye d;
    d.c[Dye::Skin] = skinTone; d.c[Dye::Hair] = hairTone; d.c[Dye::Eye] = eye;
    d.c[Dye::Lip] = lerp(mul(skinTone, 0.92f), palette::hex(woman ? "B0413F" : "A4514A"), woman ? (rng.chance(0.3f) ? 0.7f : 0.45f) : 0.32f);
    const Color tops[] = {palette::hex("ECE8E0"), palette::hex("2C3E5C"), palette::hex("71859B"), palette::hex("96403A"), palette::hex("3E5F4A"), palette::hex("BD9A4E"), palette::hex("5B4B6E"), palette::hex("B4AC9D"),
                          palette::hex("2E3036"), palette::hex("BC7A86"), palette::hex("4E7F9E"), palette::hex("836750"), palette::hex("6C7F5E"), palette::hex("A85F3C"), palette::hex("8FA9B8")};
    const Color bright[] = {palette::hex("D9534A"), palette::hex("3F88C5"), palette::hex("DDA63C"), palette::hex("4FA36C"), palette::hex("8A62B0"), palette::hex("E58AA8"), palette::hex("EDEAE2")};
    const Color denims[] = {palette::hex("33415C"), palette::hex("4A5F80"), palette::hex("2A2C32"), palette::hex("8B7B60"), palette::hex("4B4E55"), palette::hex("54443A"), palette::hex("5F7391")};
    d.c[Dye::Top] = stage <= Stage::Child ? pick(rng, bright) : pick(rng, tops); d.c[Dye::Legs] = pick(rng, denims);
    d.c[Dye::Shoe] = rng.chance(0.4f) ? palette::hex("E6E3DC") : rng.chance(0.5f) ? palette::hex("2A2523") : palette::hex("5C3D28");
    d.c[Dye::Inner] = rng.chance(0.55f) ? palette::hex("E9E5DD") : pick(rng, tops); d.c[Dye::Extra] = pick(rng, bright);
    if (gAge == 0) {
        const Color hides[] = {palette::hex("8A6038"), palette::hex("6B4A2E"), palette::hex("A5835A"), palette::hex("594332"), palette::hex("7D6F5C")};
        d.c[Dye::Top] = d.c[Dye::Legs] = pick(rng, hides); d.c[Dye::Shoe] = palette::hex("4A3423"); d.c[Dye::Inner] = d.c[Dye::Extra] = palette::hex("8A7355");
    } else if (gAge == 1) {
        const Color wool[] = {palette::hex("7B3B2E"), palette::hex("3F5A46"), palette::hex("37496B"), palette::hex("8C6F3D"), palette::hex("6E5876"), palette::hex("9A8F78"), palette::hex("5C4A3A")}, hose[] = {palette::hex("5B4B3B"), palette::hex("6D6656"), palette::hex("3E3A36")};
        d.c[Dye::Top] = d.c[Dye::Extra] = pick(rng, wool); d.c[Dye::Legs] = woman ? d.c[Dye::Top] : pick(rng, hose); d.c[Dye::Shoe] = palette::hex("3E2A1C"); d.c[Dye::Inner] = palette::hex("E3D8C0");
    } else if (gAge >= 4 && rng.chance(0.35f)) {
        const Color suits[] = {palette::hex("DDE3E6"), palette::hex("2F8FA6"), palette::hex("C9582F"), palette::hex("3B4170"), palette::hex("9FAAB1")};
        d.c[Dye::Top] = d.c[Dye::Legs] = pick(rng, suits); d.c[Dye::Shoe] = palette::hex("F2F4F5");
    }
    return d;
}

static void drawBaby(MeshBuilder& mb, const Dye& dye);
static void drawPram(MeshBuilder& mb, const Color& hood);
static int gWear = 0, gBeard = -1;
void unshaven(int much) { gBeard = much; }
void wearing(int what) { gWear = what; }
Look self(uint32_t seed, int sex) { Rng rng(int32_t(seed & 0x7FFFFFFF)); (void)rng.chance(0.14f); Look l; l.woman = rng.chance(0.5f); if (sex) l.woman = sex == 2; l.stage = Stage::Adult; return l; }

static void draw(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose, int detail, const Kit* kit, const Look* look);
// Drawn at their own size, and stood down to the city's.
void baby(MeshBuilder& mb, const Dye& dye) { mb.pushMatrix(); mb.scale(scale::inPlot()); drawBaby(mb, dye); mb.popMatrix(); }
void pram(MeshBuilder& mb, const Color& hood) { mb.pushMatrix(); mb.scale(scale::inPlot()); drawPram(mb, hood); mb.popMatrix(); }
void build(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose, int detail, const Kit* kit, const Look* look) { mb.pushMatrix(); mb.scale(scale::inPlot()); draw(mb, role, seed, pose, detail, kit, look); mb.popMatrix(); }

static void drawBaby(MeshBuilder& mb, const Dye& dye) {
    if (humans::ready()) {
        // A real one, on its back, tucked in to the chest.
        using namespace humans; const bool keyed = dye.c[Dye::Skin].packed() == marks().c[Dye::Skin].packed(); const auto mark = [&](int which) { return keyed ? uint8_t(which + 1) : tint(dye.c[which]); };
        Shape b; b.baby = 1; b.young = 0; b.smile = 0.3f; b.weight = 0.55f; Outfit w; w.top = Top::LongSleeve; w.legs = Legs::Joggers; w.shoes = -1; w.cut = Cut::Crop; w.skin = mark(Dye::Skin); w.hair = w.brow = mark(Dye::Hair); w.topTint = w.legsTint = mark(Dye::Extra);
        Stance st; st.still = true; for (int i = 0; i < 2; ++i) { st.arm[i] = 0.75f; st.elbow[i] = 1.0f; st.inward[i] = 0.25f; st.splay[i] = 0.18f; }
        mb.pushMatrix(); mb.translate({-0.070f, 0.004f, 0}); mb.rotateY(-90.0f); mb.rotateX(-90.0f); mb.scale(0.166f); humans::build(mb, b, w, st, 1); mb.popMatrix();
        const Spine was = gSpine; gSpine = {}; const Color wrap = lerp(dye.c[Dye::Extra], palette::hex("F4F0E8"), 0.55f), fold = mul(wrap, 0.90f); mb.pushSurface(surfaces::Cloth);
        skin(mb, {{{-0.074f, -0.004f, 0}, 0.004f, 0.004f, wrap}, {{-0.068f, -0.002f, 0}, 0.016f, 0.017f, wrap, -1, 0, 0.8f}, {{-0.030f, 0.001f, 0}, 0.023f, 0.027f, fold, -1, 0, 1.0f}, {{0.000f, 0.002f, 0}, 0.024f, 0.028f, wrap, -1, 0, 0.8f}, {{0.013f, 0.002f, 0}, 0.024f, 0.029f, fold}, {{0.017f, 0.002f, 0}, 0.018f, 0.022f, fold}}, 14);
        mb.popSurface(); gSpine = was; return;
    }
    const Spine was = gSpine; gSpine = {};
    const Color wrap = lerp(dye.c[Dye::Extra], palette::hex("F4F0E8"), 0.55f), fold = mul(wrap, 0.93f);
    mb.pushSurface(surfaces::Cloth);
    skin(mb, {{{-0.066f, -0.004f, 0}, 0.004f, 0.004f, wrap}, {{-0.060f, -0.003f, 0}, 0.014f, 0.016f, wrap, -1, 0, 0.8f}, {{-0.025f, 0, 0}, 0.023f, 0.026f, fold, -1, 0, 1.0f}, {{0.012f, 0.002f, 0}, 0.025f, 0.028f, wrap, -1, 0, 0.8f}, {{0.034f, 0.002f, 0}, 0.020f, 0.022f, fold}, {{0.040f, 0.002f, 0}, 0.012f, 0.012f, fold}}, 12);
    // A knitted hat.
    blob(mb, {0.066f, 0.005f, 0}, {0.0215f, 0.0225f, 0.0225f}, dye.c[Dye::Extra], 12);
    mb.popSurface();
    // The face, looking up.
    mb.pushSurface(surfaces::Skin);
    blob(mb, {0.056f, 0.0085f, 0}, {0.021f, 0.0205f, 0.0195f}, dye.c[Dye::Skin], 12);
    blob(mb, {0.054f, 0.0295f, 0}, {0.003f, 0.0025f, 0.003f}, mul(dye.c[Dye::Skin], 0.97f), 6);
    blob(mb, {0.045f, 0.0258f, 0}, {0.0014f, 0.0016f, 0.0045f}, dye.c[Dye::Lip], 6);
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) blob(mb, {0.060f, 0.0268f, e * 0.0075f}, {0.0008f, 0.0016f, 0.0036f}, palette::hex("2A1C16"), 6);
    gSpine = was;
}

Mat4 cradled(bool woman, float tall) {
    const float h = kAdultHeight * scale::kStreet * (woman ? 0.943f : 1.017f) * tall;
    return Mat4::translation({0.012f * h, 0.722f * h, 0.128f * h}) * Mat4::rotationY(-0.10f) * Mat4::rotationZ(0.24f) * Mat4::rotationX(-0.38f) * Mat4::scaling({0.66f, 0.66f, 0.66f});
}

static void drawPram(MeshBuilder& mb, const Color& hood) {
    const Color frame = palette::hex("3A3E44"), tyre = palette::hex("1C1D20");
    mb.pushSurface(surfaces::Cloth);
    // The cot: a shallow boat, open on top, with a hood at the pushing end.
    const auto shell = [&](float grow, const Color& c, bool out) {
        std::vector<Vec3> p; std::vector<Color> col;
        for (int i = 0; i <= 8; ++i) for (int k = 0; k <= 8; ++k) { const float z = -0.062f + 0.124f * float(i) / 8.0f, end = std::sqrt(std::max(0.02f, 1.0f - std::pow(std::fabs(z) / 0.068f, 4.0f))), a = (out ? 1.0f : -1.0f) * (float(k) / 8.0f - 0.5f) * kPi; p.push_back({std::sin(a) * 0.036f * end * grow, 0.120f - std::cos(a) * 0.036f * end * grow, z * grow}); col.push_back(c); }
        sheet(mb, p, col, 9, false, {0, 1, 0});
    };
    shell(1.0f, hood, false); shell(0.95f, palette::hex("E9E4DA"), true);
    for (int side = 0; side < 2; ++side) {
        std::vector<Vec3> p; std::vector<Color> col;
        for (int i = 0; i <= 6; ++i) for (int k = 0; k <= 10; ++k) { const float a = float(i) / 6.0f * 1.75f, b = (side ? -1.0f : 1.0f) * (float(k) / 10.0f - 0.5f) * kPi, r = side ? 0.0385f : 0.040f; p.push_back({std::sin(b) * r, 0.120f + std::cos(b) * std::sin(a) * r * 1.35f, -0.018f - std::cos(b) * std::cos(a) * r * 1.15f}); col.push_back(mul(hood, 0.9f + 0.1f * float(i % 2))); }
        sheet(mb, p, col, 11, false, {0, 1, 0});
    }
    mb.popSurface(); mb.pushSurface(surfaces::Paint);
    for (float e : {-1.0f, 1.0f}) {
        const auto rod = [&](const Vec3& a, const Vec3& b) { skin(mb, {{a, 0.0022f, 0.0022f, frame}, {b, 0.0022f, 0.0022f, frame}}, 6); };
        rod({e * 0.034f, 0.024f, 0.055f}, {e * 0.034f, 0.105f, -0.045f}); rod({e * 0.034f, 0.024f, -0.055f}, {e * 0.034f, 0.105f, 0.045f}); rod({e * 0.034f, 0.105f, -0.045f}, {e * 0.034f, 0.186f, -0.118f});
        for (float z : {-0.055f, 0.055f}) { mb.pushMatrix(); mb.translate({e * 0.038f - 0.004f, 0.024f, z}); mb.rotateZ(-90.0f); mb.addCylinder({}, 0.024f, 0.024f, 0.008f, 14, tyre, true, true); mb.addCylinder({0, -0.001f, 0}, 0.013f, 0.013f, 0.010f, 10, palette::hex("B9BEC4"), true, true); mb.popMatrix(); }
    }
    skin(mb, {{{-0.036f, 0.186f, -0.118f}, 0.003f, 0.003f, tyre}, {{0.036f, 0.186f, -0.118f}, 0.003f, 0.003f, tyre}}, 7);
    mb.popSurface();
}

namespace {
thread_local Vec3 gHand;
// A bag hanging straight down from a hand: two loops of handle and a soft body.
void hang(MeshBuilder& mb, const Vec3& hand, float k, const Color& body, const Color& trim) {
    const Vec3 at = hand + Vec3{0.006f, -0.040f, 0.004f} * k; const auto P = [&](float y) { return at + Vec3{0, y * k, 0}; };
    for (float e : {-1.0f, 1.0f}) skin(mb, {{at + Vec3{e * 0.003f, 0.002f, -0.006f} * k, 0.0030f * k, 0.0030f * k, trim}, {at + Vec3{e * 0.012f, -0.050f, -0.040f} * k, 0.0030f * k, 0.0030f * k, trim}}, 5), skin(mb, {{at + Vec3{e * 0.003f, 0.002f, 0.006f} * k, 0.0030f * k, 0.0030f * k, trim}, {at + Vec3{e * 0.012f, -0.050f, 0.040f} * k, 0.0030f * k, 0.0030f * k, trim}}, 5);
    skin(mb, {{P(-0.202f), 0.002f * k, 0.004f * k, body}, {P(-0.200f), 0.026f * k, 0.070f * k, body}, {P(-0.185f), 0.030f * k, 0.076f * k, body}, {P(-0.120f), 0.029f * k, 0.074f * k, body}, {P(-0.060f), 0.018f * k, 0.070f * k, body}, {P(-0.044f), 0.013f * k, 0.069f * k, trim}, {P(-0.046f), 0.004f * k, 0.060f * k, trim}}, 12);
}
// A baseball cap: six panels sewn to a button, a stitched band, and a peak that curves down at the sides.
void baseball(MeshBuilder& mb, const Head& hd, const Color& c, int sides) {
    const int cols = std::max(12, sides * 2), rows = sides > 12 ? 12 : 6; const auto at = [&](float a, float y, float w) { return hd.at + Vec3{std::sin(a) * hd.w * w, y * hd.h, -0.04f * hd.d + std::cos(a) * hd.d * w * 1.03f}; };
    std::vector<Vec3> p; std::vector<Color> col;
    for (int i = 0; i <= rows; ++i) for (int k = 0; k <= cols; ++k) {
        const float t = float(i) / float(rows), a = float(cols - k) / float(cols) * kTwoPi, seam = std::fabs(std::remainder(a, kTwoPi / 6.0f)), groove = std::exp(-seam * seam / 0.0035f), front = std::max(0.0f, std::cos(a)), up = std::sin(std::pow(t, 0.92f) * kPi * 0.5f), w = 1.10f * std::pow(std::max(0.0f, std::cos(std::pow(t, 1.12f) * kPi * 0.5f)), 0.62f) * (1.0f - 0.014f * groove * (1 - t));
        p.push_back(at(a, 0.30f + (0.84f + 0.07f * front * (1 - t)) * up, w + 0.002f)); col.push_back(mul(c, (1.0f - 0.22f * groove) * (i == 0 ? 0.72f : 1.0f) * (0.95f + 0.05f * std::sin(a * 9.0f + t * 7.0f))));
    }
    sheet(mb, p, col, cols + 1, false, {0, 1, 0});
    skin(mb, {{hd.at + Vec3{0, hd.h * 1.125f, -0.04f * hd.d}, hd.w * 0.09f, hd.w * 0.09f, mul(c, 0.8f)}, {hd.at + Vec3{0, hd.h * 1.165f, -0.04f * hd.d}, hd.w * 0.06f, hd.w * 0.06f, mul(c, 0.8f)}, {hd.at + Vec3{0, hd.h * 1.175f, -0.04f * hd.d}, 0.0001f, 0.0001f, mul(c, 0.8f)}}, 8);
    for (int side = 0; side < 2; ++side) {
        std::vector<Vec3> q; std::vector<Color> tone; const int across = 14, out = 6;
        for (int i = 0; i <= out; ++i) for (int k = 0; k <= across; ++k) { const float v = float(i) / float(out), u = 1.0f - float(k) / float(across) * 2.0f, a = u * 1.12f; Vec3 b = at(a, 0.42f, 1.085f); const float reach = std::sqrt(std::max(0.0f, 1.0f - std::pow(std::fabs(u), 2.6f))); b.z += v * reach * hd.d * 0.80f; b.x *= 1.0f - 0.05f * v; b.y -= hd.h * (0.13f * u * u * (0.35f + 0.65f * v) + 0.05f * v) + (side ? hd.h * 0.022f : 0.0f); q.push_back(b); tone.push_back(side ? mul(c, 0.55f) : mul(c, std::fmod(v * 6.0f + 0.5f, 1.0f) < 0.14f ? 0.80f : 1.0f)); }
        if (!side) for (int i = 0; i <= out; ++i) std::reverse(q.begin() + i * (across + 1), q.begin() + (i + 1) * (across + 1)); sheet(mb, q, tone, across + 1, false, side ? Vec3{0, -1, 0} : Vec3{0, 1, 0});
    }
}
// What goes on their head and what they carry, whichever sort of body it is.
struct Dressed { CitizenRole role; const Kit* kit; Head hd; int sides, pose; int32_t seed; bool old, woman, elder, tight, real; Color top, extra, shoe; float base, trunk; };
void carry(MeshBuilder& mb, const Dressed& is, Rng& rng) {
    const CitizenRole role = is.role; const Kit* kit = is.kit; const Head& hd = is.hd; const int sides = is.sides, pose = is.pose; const int32_t seed = is.seed; const bool old = is.old, woman = is.woman, elder = is.elder; const Color top = is.top, extra = is.extra, shoe = is.shoe; const float base = is.base, trunk = is.trunk;
    const auto Y = [&](float y) { return base + (y - 0.525f) * trunk; };
    // --- hats and things carried ---
    const auto crown = [&](float y, float w, float d) { return Ring{hd.at + Vec3{0, y * hd.h, -0.04f * hd.d}, w * hd.w, d * hd.d, {}}; };
    const auto hat = [&](std::vector<Ring> r, const Color& c) { for (Ring& k : r) k.colour = c; skin(mb, r, sides); };
    if (pose >= kRide && pose < kSit && seed % 3 != 0) hat({crown(0.3f, 1.16f, 1.2f), crown(0.62f, 1.2f, 1.3f), crown(1.0f, 0.98f, 1.1f), crown(1.24f, 0.5f, 0.6f), crown(1.28f, 0.02f, 0.02f)}, palette::hex(seed % 2 ? "E8E9E6" : "2A2D33"));
    if (kit && kit->hat == 1) hat({crown(-0.35f, 1.26f, 1.16f), crown(0.2f, 1.36f, 1.34f), crown(0.75f, 1.2f, 1.22f), crown(1.12f, 0.66f, 0.7f), crown(1.24f, 0.02f, 0.02f)}, kit->head);
    if (kit && kit->hat == 2) baseball(mb, hd, kit->head, sides);
    // Nothing modern in the hand or on the head before its time: a plain cap at most.
    if (old) {
        if (gAge == 1 && !woman && rng.chance(0.35f)) hat({crown(0.40f, 1.14f, 1.18f), crown(0.62f, 1.20f, 1.26f), crown(0.95f, 1.02f, 1.08f), crown(1.16f, 0.4f, 0.44f), crown(1.20f, 0.02f, 0.02f)}, top);
        return;
    }
    switch (role) {
        case CitizenRole::Farmer: {
            const Color straw = palette::hex("C9AE6C");
            hat({crown(0.52f, 1.9f, 1.85f), crown(0.46f, 2.05f, 2.0f), crown(0.55f, 1.12f, 1.12f)}, palette::shade(straw, -0.05f));
            hat({crown(0.5f, 1.14f, 1.14f), crown(0.62f, 1.14f, 1.14f)}, palette::hex("6B4630"));
            hat({crown(0.62f, 1.12f, 1.12f), crown(1.05f, 0.98f, 0.98f), crown(1.2f, 0.72f, 0.75f), crown(1.22f, 0.02f, 0.02f)}, straw);
            break;
        }
        case CitizenRole::Worker:
        case CitizenRole::Firefighter: {
            const Color shell = role == CitizenRole::Worker ? palette::hex("F0C22E") : palette::hex("E4C83E");
            hat({crown(0.36f, 1.42f, role == CitizenRole::Worker ? 1.5f : 1.65f), crown(0.42f, 1.2f, 1.2f), crown(0.75f, 1.14f, 1.14f), crown(1.05f, 0.88f, 0.9f), crown(1.22f, 0.5f, 0.52f), crown(1.27f, 0.02f, 0.02f)}, shell);
            break;
        }
        case CitizenRole::Soldier:      // a beret, pulled to one side
            hat({crown(0.42f, 1.12f, 1.14f), crown(0.6f, 1.14f, 1.16f)}, palette::hex("2A2D22"));
            skin(mb, {{hd.at + Vec3{0.0f, hd.h * 0.58f, 0}, hd.w * 1.14f, hd.d * 1.14f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.22f, hd.h * 0.86f, 0}, hd.w * 1.26f, hd.d * 1.22f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.3f, hd.h * 1.0f, 0}, hd.w * 0.9f, hd.d * 0.9f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.3f, hd.h * 1.04f, 0}, 0.001f, 0.001f, palette::hex("7A2B2B")}}, sides);
            break;
        case CitizenRole::Sailor:       // a flat white cap with a dark band
            hat({crown(0.44f, 1.14f, 1.14f), crown(0.66f, 1.14f, 1.14f)}, palette::hex("1B2540"));
            hat({crown(0.66f, 1.14f, 1.14f), crown(0.8f, 1.4f, 1.38f), crown(0.96f, 1.36f, 1.34f), crown(1.0f, 0.02f, 0.02f)}, palette::hex("F4F5F6"));
            break;
        case CitizenRole::Pilot:        // helmet with its visor up
            hat({crown(-0.2f, 1.2f, 1.1f), crown(0.3f, 1.3f, 1.28f), crown(0.8f, 1.12f, 1.12f), crown(1.12f, 0.6f, 0.62f), crown(1.2f, 0.02f, 0.02f)}, palette::hex("D9DCDD"));
            skin(mb, {{hd.at + Vec3{0, hd.h * 0.42f, hd.d * 0.62f}, hd.w * 0.95f, hd.d * 0.7f, palette::hex("1C2328")}, {hd.at + Vec3{0, hd.h * 0.8f, hd.d * 0.5f}, hd.w * 0.9f, hd.d * 0.68f, palette::hex("1C2328")}}, sides);
            break;
        case CitizenRole::Officer: {
            const Color cloth = palette::hex("171D2B");
            hat({crown(0.44f, 1.15f, 1.15f), crown(0.6f, 1.16f, 1.16f), crown(0.62f, 1.1f, 1.1f)}, palette::hex("E8EAEC"));
            hat({crown(0.6f, 1.14f, 1.14f), crown(0.72f, 1.13f, 1.13f), crown(0.95f, 1.45f, 1.42f), crown(1.06f, 1.35f, 1.32f), crown(1.12f, 0.02f, 0.02f)}, cloth);
            skin(mb, {{hd.at + Vec3{0, hd.h * 0.50f, hd.d * 0.7f}, hd.w * 0.95f, 0.004f, palette::hex("0E1118")}, {hd.at + Vec3{0, hd.h * 0.45f, hd.d * 1.28f}, hd.w * 0.7f, 0.003f, palette::hex("0E1118")}}, 8);
            break;
        }
        case CitizenRole::Student: {
            const Color pack = extra;
            skin(mb, {{{0, Y(0.6f), -0.093f}, 0.02f, 0.01f, pack}, {{0, Y(0.61f), -0.085f}, 0.058f, 0.034f, pack}, {{0, Y(0.72f), -0.088f}, 0.058f, 0.036f, pack}, {{0, Y(0.8f), -0.078f}, 0.044f, 0.026f, pack}, {{0, Y(0.815f), -0.074f}, 0.004f, 0.004f, pack}}, sides);
            for (float e : {-1.0f, 1.0f}) skin(mb, {{{e * 0.05f, Y(0.65f), 0.066f}, 0.009f, 0.005f, pack}, {{e * 0.055f, Y(0.775f), 0.066f}, 0.009f, 0.006f, pack}, {{e * 0.052f, Y(0.83f), -0.004f}, 0.009f, 0.008f, pack}, {{e * 0.045f, Y(0.79f), -0.06f}, 0.009f, 0.006f, pack}}, 5);
            break;
        }
        case CitizenRole::Resident:
            if (is.real || (!woman && rng.chance(0.12f) && !elder && is.tight)) {
                static const char* cloths[] = {"1E2A44", "24262A", "5B6168", "7A6A4C", "5A2328", "2F4A3A", "C9C4B6", "3C4F6B"}; baseball(mb, hd, palette::hex(cloths[uint32_t(seed) % 8u]), sides);
            }
            break;
        case CitizenRole::Shopper:
            if (is.real) break;     // theirs hangs from the hand
            // A shoulder bag on its strap.
            skin(mb, {{{0.118f, Y(0.47f), 0.0f}, 0.012f, 0.03f, shoe}, {{0.12f, Y(0.475f), 0.0f}, 0.019f, 0.046f, shoe}, {{0.12f, Y(0.55f), 0.0f}, 0.016f, 0.042f, shoe}, {{0.119f, Y(0.555f), 0.0f}, 0.003f, 0.01f, shoe}}, 8);
            break;
        default: break;
    }
}

} // namespace

// One moment of a swing: how far round the hands are, how far round the club, and the shoulders.
struct Swung { float hands, club, turn, sway; };
static Swung swung(int pose) {
    if (pose >= kPutt) { static const float a[] = {0, -8, -16, -24, 9, 18, 25, 29}; const float v = a[std::clamp(pose - kPutt, 0, kPutts - 1)]; return {v, v, v * 0.35f, 0}; }
    static const float k[][5] = {{0, 0, 0, 0, 0}, {3, -34, -46, -24, -0.006f}, {6, -72, -122, -54, -0.012f}, {10, -122, -232, -92, -0.014f}, {12, -96, -206, -58, 0.0f}, {14, -40, -112, -16, 0.012f}, {16, 5, 0, 14, 0.022f}, {18, 48, 62, 40, 0.028f}, {20, 96, 142, 66, 0.032f}, {23, 136, 238, 92, 0.036f}};
    const float at = float(pose - kSwing); for (int i = 0; i < 9; ++i) if (at <= k[i + 1][0]) { const float u = (at - k[i][0]) / (k[i + 1][0] - k[i][0]); return {lerpf(k[i][1], k[i + 1][1], u), lerpf(k[i][2], k[i + 1][2], u), lerpf(k[i][3], k[i + 1][3], u), lerpf(k[i][4], k[i + 1][4], u)}; } return {136, 238, 92, 0.036f};
}
static thread_local float gGolfBall = 0.1f; float golfBall() { return gGolfBall * scale::kStreet; }
Vec3 freeHand() { return gHand * scale::kStreet; }
void shopping(MeshBuilder& mb) { gSpine = {}; mb.pushSurface(surfaces::Paint); hang(mb, {}, kAdultHeight * scale::kStreet, palette::hex("E9E4D8"), palette::hex("C8584A")); mb.popSurface(); }

static void draw(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose, int detail, const Kit* kit, const Look* look) {
    Rng rng(seed);
    const bool old = gAge < 2 && !kit && role < CitizenRole::Soldier; const CitizenRole trade = role;
    if (old && role != CitizenRole::Child) role = role == CitizenRole::Student ? CitizenRole::Child : CitizenRole::Resident;
    const bool young = role == CitizenRole::Child || (role == CitizenRole::Student && rng.chance(0.5f));
    const Stage stage = look ? look->stage : young ? Stage::Child : role == CitizenRole::Student ? Stage::Teen : role == CitizenRole::Resident && rng.chance(0.14f) && !(kit && (kit->shorts || kit->hat)) ? Stage::Elder : Stage::Adult;
    const bool child = stage <= Stage::Child, coin = rng.chance(0.5f), woman = look ? look->woman : coin, elder = stage == Stage::Elder, keyed = look && look->keyed;
    const bool uniform = role == CitizenRole::Officer || role == CitizenRole::Firefighter || role == CitizenRole::Medic || role == CitizenRole::Worker || role >= CitizenRole::Soldier;
    float tall = kAdultHeight * (woman ? rng.range(0.915f, 0.97f) : rng.range(0.98f, 1.055f));
    tall *= stage == Stage::Toddler ? 0.53f : stage == Stage::Child ? rng.range(0.68f, 0.78f) : stage == Stage::Teen ? 0.93f : elder ? 0.96f : 1.0f;
    static const float kFrames[] = {0.89f, 1.0f, 1.11f, 1.25f}; const float any = rng.range(0.93f, 1.17f);
    const float wide = child ? (keyed && look->frame == 3 ? 1.13f : keyed && look->frame == 0 ? 0.95f : 1.03f) : (keyed ? kFrames[look->frame & 3] : any) * (stage == Stage::Teen ? 0.93f : 1.0f);
    const int sides = detail > 1 ? 24 : detail > 0 ? 15 : 7, limb = detail > 1 ? 16 : detail > 0 ? 10 : 5;

    // --- colours and wardrobe ---
    const float tone = region::tone(rng.range(0.0f, 1.0f)); const bool dark = tone > 0.55f;
    const Color natural[] = {palette::hex("1E1712"), palette::hex("2F221A"), palette::hex("4A3424"), palette::hex("6E4A2C"), palette::hex("A67C45"), palette::hex("7A3B24"), palette::hex("8A6236")}, eyes[] = {palette::hex("3E2618"), palette::hex("52351F"), palette::hex("4A6E8C"), palette::hex("5E7350"), palette::hex("33201A")};
    Color hairOwn = elder ? palette::hex(rng.chance(0.5f) ? "BFBDB8" : "8E8C88") : dark ? natural[rng.range(0, 2)] : pick(rng, natural); const Color eyeOwn = dark ? eyes[rng.range(0, 2)] : pick(rng, eyes);
    const uint32_t wardrobe = uint32_t(rng.range(1, 1 << 30));
    const Dye dye = keyed ? marks() : dress(wardrobe, skinColour(tone), hairOwn, eyeOwn, woman, stage);
    const Color skinTone = dye.c[Dye::Skin], hairTone = dye.c[Dye::Hair];
    Color top = dye.c[Dye::Top], legs = dye.c[Dye::Legs], shoe = dye.c[Dye::Shoe], inner = dye.c[Dye::Inner]; const Color extra = dye.c[Dye::Extra];
    enum { Trousers, Shorts, Skirt, Dress } lower = Trousers;
    enum { Tee, Shirt, Jumper, Jacket, Coat } upper = rng.chance(0.3f) ? Tee : rng.chance(0.35f) ? Shirt : rng.chance(0.35f) ? Jumper : rng.chance(0.65f) ? Jacket : Coat;
    if (!uniform && role != CitizenRole::Farmer) {
        if (woman && rng.chance(child ? 0.35f : 0.42f)) lower = rng.chance(0.5f) ? Dress : Skirt;
        else if (rng.chance(child ? 0.4f : 0.10f)) lower = Shorts;
    }
    if (look && look->expecting && lower == Skirt) lower = Dress;
    if (pose >= kRide && pose < kTalk && (lower == Dress || lower == Skirt)) { if (lower == Dress) legs = top; lower = Trousers; }
    if (lower == Dress) { legs = top; if (upper == Coat || upper == Jumper || upper == Shirt) upper = Tee; }
    const Color band = palette::hex("E7ECEC");
    bool vest = false;
    switch (role) {
        case CitizenRole::Officer:     top = palette::hex("1C2536"); legs = palette::hex("1A1E28"); shoe = palette::hex("15161A"); upper = Shirt; vest = true; break;
        case CitizenRole::Firefighter: top = palette::hex("A8824C"); legs = palette::hex("A8824C"); shoe = palette::hex("1C1C1E"); upper = Shirt; vest = true; break;
        case CitizenRole::Medic:       top = palette::hex("2C6B4F"); legs = palette::hex("24563F"); shoe = palette::hex("1C1C1E"); upper = Shirt; vest = true; break;
        case CitizenRole::Worker:      top = rng.chance(0.5f) ? palette::hex("D9682A") : palette::hex("BCC92E"); legs = palette::hex("333C4C"); shoe = palette::hex("7A5230"); upper = Shirt; vest = true; break;
        case CitizenRole::Soldier:     top = palette::hex("5B6140"); legs = palette::hex("535839"); shoe = palette::hex("3A2E22"); upper = Shirt; break;
        case CitizenRole::Sailor:      top = palette::hex("F0F1F2"); legs = palette::hex("1B2540"); shoe = palette::hex("15161A"); upper = Shirt; break;
        case CitizenRole::Pilot:       top = palette::hex("4C5A48"); legs = palette::hex("4C5A48"); shoe = palette::hex("1C1C1E"); upper = Shirt; break;
        case CitizenRole::Farmer:      upper = Shirt; legs = palette::hex("4A5F80"); shoe = palette::hex("3E4A34"); break;
        case CitizenRole::Student:     if (stage <= Stage::Teen) { top = palette::hex("27406B"); upper = Jumper; inner = palette::hex("F0EFEA"); legs = palette::hex("4B4E55"); if (lower == Dress) lower = Skirt; } break;
        default: break;
    }
    if (old && gAge == 0) { lower = pose >= kRide && pose < kTalk ? Shorts : Dress; upper = Tee; legs = top; }
    else if (old) { if (woman && (pose < kRide || pose >= kTalk)) { lower = Dress; legs = top; upper = Tee; } else { lower = Trousers; upper = trade == CitizenRole::Farmer ? Shirt : Coat; } }
    if (kit) { top = kit->top; legs = kit->legs; lower = kit->shorts ? Shorts : Trousers; upper = kit->shorts ? Tee : Shirt; shoe = palette::hex("1B1C20"); }

    // --- the pose ---
    const float legScale = stage == Stage::Toddler ? 0.78f : stage == Stage::Child ? 0.92f : 1.0f, headScale = stage == Stage::Toddler ? 1.62f : stage == Stage::Child ? 1.30f : stage == Stage::Teen ? 1.06f : 1.0f;
    const float thigh = 0.243f * legScale, shin = 0.240f * legScale, ankle = 0.04f;
    float swing[2] = {0.05f, -0.03f}, knee[2] = {0.10f, 0.03f}, arm[2] = {-0.03f, 0.06f}, elbow[2] = {0.24f, 0.30f}, inward[2] = {0.05f, 0.05f}, splay[2] = {0.12f, 0.12f};
    float turn = 0.0f, tilt = 0.0f, sway = pose == kStand || pose >= kTalk ? (seed & 1 ? 0.010f : -0.010f) : 0.0f;
    const float zip = elder ? 0.72f : 1.0f;
    float foot[2] = {}, curl[2] = {}, list = 0.0f, hop = 0.0f, lean = 0.0f; const bool strides = pose < kStand;
    if (strides) {
        // How a thigh, a knee and a foot turn through one stride, from the heel
        // coming down, in degrees every twentieth of the way: measured from
        // people walking and running.
        static const float kThigh[2][20] = {{23, 21, 17, 13, 8, 3, -2, -7, -11, -14, -16, -16, -12, -4, 7, 17, 24, 27, 27, 25}, {28, 26, 21, 13, 4, -5, -14, -21, -24, -21, -12, 2, 16, 29, 39, 44, 45, 42, 37, 32}};
        static const float kKnee[2][20] = {{4, 9, 15, 18, 17, 13, 9, 6, 5, 7, 13, 25, 40, 54, 61, 60, 49, 32, 15, 5}, {17, 28, 38, 41, 36, 28, 21, 20, 28, 48, 72, 92, 103, 102, 90, 72, 50, 31, 17, 12}};
        static const float kFoot[2][20] = {{20, 8, 0, 0, 0, 0, 0, -1, -4, -11, -23, -42, -60, -66, -55, -36, -16, 0, 11, 18}, {5, 1, 0, 0, -5, -17, -32, -48, -62, -72, -75, -70, -58, -42, -26, -12, -2, 5, 8, 7}};
        const int run = pose >= kRun; const float phase = float(pose % kWalkPoses) / float(kWalkPoses), ease = run ? 1.0f : zip;
        const auto read = [](const float* t, float p) { const float u = (p - std::floor(p)) * 20.0f; const int k = int(u) % 20; const float f = u - std::floor(u), a = t[(k + 19) % 20], b = t[k], c = t[(k + 1) % 20], d = t[(k + 2) % 20]; return (b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)))) * kDeg2Rad; };
        for (int s = 0; s < 2; ++s) {
            const float p = phase + 0.5f * float(s), round = std::cos(p * kTwoPi), at = p - std::floor(p);
            swing[s] = read(kThigh[run], p) * ease; knee[s] = std::max(0.02f, read(kKnee[run], p) * (run ? 1.0f : 0.5f + 0.5f * ease)); foot[s] = read(kFoot[run], p) * ease; curl[s] = at < (run ? 0.42f : 0.62f) ? 0.95f : 0.25f;
            // Each arm swings with the other leg.
            arm[s] = run ? -0.12f - 0.52f * round : 0.04f - 0.33f * ease * round; elbow[s] = run ? 1.55f - 0.22f * round : 0.24f + 0.13f * (1.0f - round); inward[s] = run ? 0.30f : 0.04f;
        }
        const float round = phase * kTwoPi; turn = -(run ? 0.17f : 0.10f * zip) * std::cos(round); sway = -(run ? 0.004f : 0.013f) * std::sin(round); list = -(run ? 0.05f : 0.07f) * std::sin(round); lean = run ? 0.13f : 0.02f;
        // Running, there is a moment with both feet off the ground.
        const float half = std::fmod(phase * 2.0f, 1.0f); if (run && half > 0.76f) hop = 0.028f * std::sin((half - 0.76f) / 0.24f * kPi);
    } else if (pose == kWork) {
        swing[0] = 0.2f; swing[1] = -0.22f; knee[0] = 0.18f; knee[1] = 0.08f;
        arm[0] = 0.75f; arm[1] = 0.55f; elbow[0] = 0.75f; elbow[1] = 0.95f; turn = 0.12f;
    } else if (pose == kTalk) { arm[0] = 0.30f; elbow[0] = 1.35f; inward[0] = -0.05f; arm[1] = 0.16f; elbow[1] = 1.0f; inward[1] = 0.25f; turn = 0.08f; }
    else if (pose == kPhone) { arm[1] = 0.42f; elbow[1] = 1.70f; inward[1] = 0.35f; arm[0] = 0.02f; turn = -0.05f; }
    else if (pose >= kSit) {
        for (int s = 0; s < 2; ++s) { const bool low = pose == kBench || pose == kBenchCheer; swing[s] = low ? 2.00f : 1.42f; knee[s] = low ? 1.86f : 1.32f; if (pose >= kDesk) { const bool high = pose == kHandUp && s == 0; arm[s] = high ? 2.95f : 0.98f; elbow[s] = high ? 0.12f : 0.92f; inward[s] = high ? 0.0f : 0.22f; } else { const bool up = pose == kSitCheer || pose == kBenchCheer; arm[s] = up ? 2.75f - 0.2f * float(s) : low ? 0.80f : 0.62f; elbow[s] = up ? 0.2f : 0.62f; } }
    } else if (pose >= kRide) {
        // Feet on the pedals: work back from each to the hip and the knee.
        const float a = float(pose - kRide) / 8.0f * kTwoPi;
        for (int s = 0; s < 2; ++s) {
            const float f = a + float(s) * kPi, y = -0.355f + std::cos(f) * 0.075f, z = 0.13f + std::sin(f) * 0.075f;
            const float d = clampf(std::sqrt(y * y + z * z), 0.1f, (thigh + shin) * 0.998f);
            const float A = std::acos(clampf((thigh * thigh + d * d - shin * shin) / (2 * thigh * d), -1.0f, 1.0f)), B = std::acos(clampf((shin * shin + d * d - thigh * thigh) / (2 * shin * d), -1.0f, 1.0f));
            swing[s] = std::atan2(z, -y) + A; knee[s] = A + B; arm[s] = 1.05f; elbow[s] = 0.1f;
        }
    }
    else if (pose == kCheer) { arm[0] = 2.55f; arm[1] = 2.8f; elbow[0] = 0.35f; elbow[1] = 0.2f; swing[0] = 0.08f; swing[1] = -0.06f; }
    if (look && look->arms == Arms::Carry) { arm[0] = 0.10f; elbow[0] = 1.40f; inward[0] = 0.55f; arm[1] = 0.22f; elbow[1] = 1.25f; inward[1] = 0.75f; turn *= 0.4f; }
    if (look && look->arms == Arms::Push) { for (int s = 0; s < 2; ++s) { arm[s] = 0.34f; elbow[s] = 0.80f; inward[s] = 0.10f; } turn = 0; }

    if (humans::ready()) {
        // --- a real body, dressed and posed ---
        using namespace humans; Shape b; b.woman = woman; b.expecting = look && look->expecting; Rng face(seed * 31 + 7);
        switch (stage) { case Stage::Toddler: b.baby = 0.62f; b.child = 0.38f; b.young = 0; break; case Stage::Child: b.baby = 0.14f; b.child = 0.86f; b.young = 0; break; case Stage::Teen: b.child = 0.36f; b.young = 0.64f; break; case Stage::Elder: b.young = 0.18f; b.old = 0.82f; break; default: { const bool mid = keyed ? look->middle : face.chance(0.35f); b.old = mid ? 0.32f : 0.04f; b.young = 1.0f - b.old; } }
        const int shade = keyed ? look->skin : tone > 0.55f ? 2 : tone > 0.30f ? 1 : 0; const bool east = shade < 2 && face.chance(shade == 1 ? 0.45f : 0.12f);
        b.african = shade == 2 ? face.range(0.72f, 0.95f) : shade == 1 ? 0.12f : 0.0f; b.asian = shade == 2 ? 0.05f : east ? face.range(0.7f, 0.95f) : shade == 1 ? 0.18f : 0.0f;
        static const float kWeights[] = {0.34f, 0.50f, 0.62f, 0.80f}; b.weight = child ? (keyed ? 0.40f + 0.06f * float(look->frame) : 0.48f) : keyed ? kWeights[look->frame & 3] : clampf(0.5f + (wide - 1.0f) * 1.5f, 0.32f, 0.8f); b.muscle = child ? 0.0f : face.range(0.0f, woman ? 0.25f : 0.65f);
        for (float& v : b.face) { v = (face.range(-1.0f, 1.0f) + face.range(-1.0f, 1.0f)) * 0.36f * (child ? 0.5f : 1.0f); } for (int k = 0; k < 5; ++k) b.face[k] *= 0.55f; for (int k : {9, 10, 14, 15, 16}) b.face[k] *= 0.75f; if (woman && !child) { b.face[4] -= 0.18f; b.face[6] += 0.16f; b.face[7] += 0.10f; b.face[9] -= 0.28f; b.face[10] -= 0.16f; b.face[11] += 0.16f; } b.face[12] += east ? 0.15f : 0.0f; b.smile = face.range(0.05f, pose == kCheer || pose == kSitCheer || pose == kBenchCheer ? 0.9f : 0.42f); 

        Outfit w; const auto mark = [&](int which, const Color& c) { return keyed ? uint8_t(which + 1) : tint(c); };
        w.skinLayer = uint8_t(skinLayer(woman, shade == 2 ? 0.7f : shade == 1 ? 0.4f : 0.1f, elder ? 70.0f : b.old > 0.2f ? 50.0f : 25.0f)); w.skin = mark(Dye::Skin, skinTone); w.hair = w.brow = mark(Dye::Hair, hairTone); w.lashes = woman; if (!woman && stage >= Stage::Adult) { const uint32_t grows = (uint32_t(seed) * 2654435761u >> 11) % 10u; w.beard = gBeard >= 0 ? gBeard : role == CitizenRole::Soldier || role == CitizenRole::Sailor || role == CitizenRole::Officer ? 0 : grows < 3 ? 0 : grows < 6 ? 1 : grows < 8 ? 2 : 3; } w.brows = woman ? face.range(0, 2) * 2 : face.range(0, 3);
        w.eyes = shade == 2 || east ? 0 : keyed ? int(uint32_t(seed) / 97u % 5u) % 4 : face.range(0, 4); w.topTint = mark(Dye::Top, top); w.legsTint = mark(Dye::Legs, legs); w.shoeTint = mark(Dye::Shoe, shoe); w.sock = woman && !child ? uint8_t(0) : tint(palette::hex(face.chance(0.6f) ? "DCDDD9" : "3A3D44")); w.hem = woman && !child ? face.range(0.2f, 0.55f) : 0.1f; w.shoes = woman ? (face.chance(0.4f) ? 1 : face.chance(0.5f) ? 0 : 4) : face.range(0, 5);
        const bool asIs = face.chance(0.6f);                  // jeans the colour jeans are
        const auto dyed = [&](Top t, const Color& a, Legs l, const Color& c) { w.top = t; w.legs = l; w.topTint = tint(a); w.legsTint = tint(c); };
        std::vector<Band> strips; const auto visible = [&] { strips = {{0.640f, 0.655f, band}, {0.715f, 0.730f, band}}; };
        if (kit) { w.top = kit->shorts ? Top::Tee : Top::LongSleeve; w.legs = kit->shorts ? Legs::KitShorts : Legs::Joggers; w.hem = 0.15f; w.sock = tint(kit->top); if (kit->padded) { w.legs = Legs::SuitTrousers; w.padding = 0.42f; w.skin = tint(kit->top); w.shoes = 0; } w.topTint = tint(kit->top); w.legsTint = tint(kit->legs); w.shoeTint = tint(kit->padded ? palette::hex("C9CBCC") : palette::hex("1B1C20")); }
        else if (old && gAge == 0) { w.top = woman ? Top::FittedTee : Top::Tee; w.legs = pose >= kRide && pose < kTalk ? Legs::Shorts : Legs::Skirt; w.legsTint = w.topTint; w.hem = 0.05f; w.shoes = -1; }
        else if (old) { w.top = Top::LongSleeve; if (woman && (pose < kRide || pose >= kTalk)) { w.legs = Legs::LongSkirt; w.legsTint = w.topTint; w.hem = 0.85f; } else w.legs = trade == CitizenRole::Farmer ? Legs::Dungarees : Legs::Jeans; w.shoes = 1; }
        else switch (role) {
            case CitizenRole::Officer:     dyed(Top::Shirt, palette::hex("26324A"), Legs::DarkJeans, palette::hex("20242E")); visible(); break;
            case CitizenRole::Firefighter: dyed(Top::LongSleeve, palette::hex("A8824C"), Legs::Jeans, palette::hex("9C7845")); visible(); break;
            case CitizenRole::Medic:       dyed(woman ? Top::FittedTee : Top::Tee, palette::hex("2C6B4F"), Legs::Jeans, palette::hex("24463A")); visible(); break;
            case CitizenRole::Worker:      dyed(Top::LongSleeve, top, Legs::Jeans, palette::hex("3A4456")); visible(); break;
            case CitizenRole::Soldier:     dyed(Top::Shirt, palette::hex("5B6140"), Legs::DarkJeans, palette::hex("535839")); break;
            case CitizenRole::Sailor:      dyed(Top::LongSleeve, palette::hex("E8EAEC"), Legs::Jeans, palette::hex("1F2A48")); break;
            case CitizenRole::Pilot:       dyed(Top::Shirt, palette::hex("4C5A48"), Legs::DarkJeans, palette::hex("4C5A48")); break;
            case CitizenRole::Farmer:      w.top = Top::Work; w.legs = Legs::Dungarees; w.legsTint = 0; break;
            case CitizenRole::Student:     if (stage <= Stage::Teen) { dyed(Top::LongSleeve, palette::hex("2C4676"), lower == Skirt ? Legs::Skirt : lower == Shorts ? Legs::Shorts : Legs::Jeans, palette::hex("4B4E55")); break; } [[fallthrough]];
            default: {
                const uint32_t cut = uint32_t(seed) / 97u;
                if (woman) {
                    static const Top tops[] = {Top::FittedTee, Top::Blouse, Top::LongSleeve, Top::FittedTee, Top::Jacket, Top::Blouse, Top::Striped, Top::FittedTee}; w.top = tops[cut % 8u];
                    if (lower == Dress || b.expecting) { w.top = cut % 2u ? Top::FittedTee : Top::LongSleeve; w.legs = cut % 3u ? Legs::Skirt : Legs::LongSkirt; w.legsTint = w.topTint; w.hem = w.legs == Legs::LongSkirt ? 0.8f : 0.0f; } else if (lower == Skirt) { w.legs = w.top == Top::Blouse ? Legs::ShortSkirt : Legs::Skirt; w.hem = 0.1f; } else if (lower == Shorts) w.legs = Legs::Shorts; else w.legs = w.top == Top::Blouse && cut % 3u ? Legs::SuitTrousers : cut % 5u == 3 ? Legs::Joggers : Legs::Jeans;
                } else {
                    static const Top tops[] = {Top::Tee, Top::Shirt, Top::LongSleeve, Top::Jacket, Top::WhiteTee, Top::Striped, Top::Suit, Top::Shirt}; w.top = child ? (cut % 2u ? Top::Tee : Top::LongSleeve) : tops[cut % 8u];
                    w.legs = lower == Shorts ? Legs::Shorts : w.top == Top::Suit ? Legs::SuitTrousers : w.top == Top::Shirt ? Legs::DarkJeans : Legs::Jeans;
                }
                if ((w.legs == Legs::Jeans || w.legs == Legs::DarkJeans || w.legs == Legs::Shorts) && asIs) w.legsTint = 0;
                if (w.top == Top::Suit) { if (cut & 8u) w.topTint = 0; w.legsTint = w.topTint; } if (w.top == Top::Jacket && cut & 8u) w.topTint = 0; if (w.top == Top::WhiteTee && cut & 8u) w.topTint = 0;
                if (gWear) {
                    static const char* cloth[] = {"2F5D8C", "8C3A32", "3F7A55", "2B2E36", "C9A24A", "6A4A78", "D9D6CC", "2E7E86"}; const Color a = palette::hex(cloth[(gWear / 8) % 8]), dark = palette::hex("2A2D35");
                    switch (gWear % 8) {
                        case 1: dyed(woman ? Top::FittedTee : Top::Tee, a, Legs::Jeans, a); w.legsTint = 0; break;
                        case 2: if (woman) dyed(Top::Blouse, a, Legs::SuitTrousers, dark); else { dyed(Top::Suit, dark, Legs::SuitTrousers, dark); if (gWear / 8 % 2) w.topTint = w.legsTint = 0; } break;
                        case 3: dyed(woman ? Top::FittedTee : Top::Tee, a, Legs::Joggers, dark); w.hem = 0; break;
                        case 4: dyed(Top::Jacket, a, Legs::DarkJeans, dark); w.legsTint = 0; break;
                        default: dyed(Top::Striped, a, Legs::Joggers, palette::shade(a, -0.12f)); break;
                    }
                }
            }
        }
        if (w.top == Top::Shirt && w.legs == Legs::Shorts) w.top = Top::Tee;
        if (pose >= kRide && pose < kTalk && (w.legs == Legs::Skirt || w.legs == Legs::LongSkirt)) w.legs = Legs::Jeans;
        const bool capped = role == CitizenRole::Officer || role == CitizenRole::Firefighter || role == CitizenRole::Worker || role == CitizenRole::Farmer || role >= CitizenRole::Soldier || (kit && kit->hat) || (pose >= kRide && pose < kSit);
        if (woman) { static const Cut cuts[] = {Cut::Long, Cut::Bob, Cut::Ponytail, Cut::Swept, Cut::Braid, Cut::Long, Cut::Ponytail, Cut::Bob}; w.cut = cuts[(uint32_t(seed) / 97u + (shade == 2 ? 3u : 0u)) % 8u]; if (shade == 2 && face.chance(0.45f)) w.cut = Cut::Afro; if (elder) w.cut = face.chance(0.5f) ? Cut::Bob : Cut::Curls; if (stage == Stage::Toddler) w.cut = Cut::Bob; if (capped) w.cut = face.chance(0.6f) ? Cut::Ponytail : Cut::Bob; }
        else { static const Cut cuts[] = {Cut::Swept, Cut::Crop, Cut::Tousled, Cut::Curls}; w.cut = shade == 2 ? (face.chance(0.6f) ? Cut::Tousled : face.chance(0.5f) ? Cut::Afro : Cut::Bald) : cuts[face.range(0, 4)]; if (!child && face.chance(elder ? 0.35f : 0.10f)) w.cut = Cut::Bald; if (capped && w.cut != Cut::Bald) w.cut = Cut::Tousled; }
        if (kit && kit->club) { w.cast = castFor(false, 3, uint32_t(seed) % 5u == 4u ? 2 : 0, "football", uint32_t(seed)); w.castDress = kit->club; }
        if (!kit && !old && !gWear && !(look && look->expecting) && stage != Stage::Toddler) {
            // Somebody real, if there is anybody who fits.
            const int years = stage == Stage::Teen || uniform || role == CitizenRole::Farmer ? 3 : int(stage); static const char* jobs[] = {"officer", "firefighter", "medic", "worker", "soldier", "sailor", "pilot"}; const char* job = role == CitizenRole::Officer ? jobs[0] : role == CitizenRole::Firefighter ? jobs[1] : role == CitizenRole::Medic ? jobs[2] : role == CitizenRole::Worker ? jobs[3] : role == CitizenRole::Soldier ? jobs[4] : role == CitizenRole::Sailor ? jobs[5] : role == CitizenRole::Pilot ? jobs[6] : role == CitizenRole::Farmer ? "farmer" : "";
            const uint32_t pick = uint32_t(seed) * 31u + 7u + (look ? look->frame * 7919u : 0u), more = (pick ^ pick >> 13) * 2246822519u; if (look && look->sporty) w.cast = castFor(woman, years, shade, "sport", pick);
            if (w.cast < 0) w.cast = castFor(woman, years, shade, job, pick);
            w.castHair = int(more >> 27 & 3u); if (!*job) w.castDress = int(more >> 21 & 3u);
        }
        const bool peaked = w.cast < 0 && !capped && !old && !kit && !woman && role == CitizenRole::Resident && !child && !elder && face.chance(0.10f); if (capped || peaked) w.brim = 0.40f; 

        Stance st; for (int k = 0; k < 2; ++k) { st.swing[k] = swing[k]; st.knee[k] = knee[k]; st.arm[k] = arm[k]; st.elbow[k] = elbow[k]; st.inward[k] = inward[k]; st.splay[k] = splay[k]; }
        st.gait = strides; for (int k = 0; k < 2; ++k) { st.foot[k] = foot[k]; st.toe[k] = curl[k]; } st.list = list; st.hop = hop;
        st.turn = turn; st.sway = strides ? sway : sway * 0.7f; st.still = pose == kStand || pose >= kTalk; st.apart = woman ? 0.015f : 0.05f; st.stoop = (elder ? 0.16f : 0.0f) + lean; st.headTurn = pose == kTalk || pose == kPhone ? 0.0f : st.still ? face.range(-0.25f, 0.25f) : 0.0f;
        st.sitting = pose >= kSit && pose < kTalk; st.riding = pose >= kRide && pose < kSit; st.hips = st.sitting ? 0.075f : 0.545f; if (st.riding) st.pedal = float(pose - kRide) / 8.0f * kTwoPi;
        if (look && look->arms == Arms::Carry) {
            // The head in the crook of the left arm, that forearm round the
            // outside, and the other hand underneath.
            st.reach[1] = {true, {-0.005f, 0.655f, 0.150f}, {0.75f, -1.0f, -0.25f}, {-0.96f, 0.02f, -0.20f}, {0.10f, 0.45f, -0.88f}, 0.75f};
            st.reach[0] = {true, {-0.085f, 0.610f, 0.150f}, {-0.70f, -1.0f, -0.35f}, {0.86f, 0.20f, 0.10f}, {-0.10f, 0.86f, -0.50f}, 0.60f};
            st.stoop -= 0.05f; st.look = 0.16f; st.headTurn = 0.22f;
        } else if (look && look->arms == Arms::Push) for (int k = 0; k < 2; ++k) { const float e = k ? 1.0f : -1.0f; st.reach[k] = {true, {e * 0.080f, kHandle.y / tall + 0.012f, (0.19f + kHandle.z) / tall - 0.035f}, {e * 0.7f, -1.0f, -0.5f}, {-e * 0.15f, -0.25f, 1.0f}, {0.0f, -1.0f, -0.30f}, 1.5f}; }
        // Both hands round a club, wherever the swing has got to. Lengths are out of the body's own height.
        const bool golfing = pose >= kSwing && pose < kPutt + kPutts, putter = pose >= kPutt; Vec3 shaft, across, toe, grip; float club = 0;
        if (golfing) {
            const Swung q = swung(pose); const float a = q.hands * kDeg2Rad, b = q.club * kDeg2Rad; const Vec3 start = putter ? Vec3{0, 0.500f, 0.205f} : Vec3{0, 0.468f, 0.230f}, line = putter ? Vec3{0, -0.93f, 0.367f} : Vec3{0, -0.86f, 0.51f}, X{1, 0, 0};
            const Vec3 centre{q.sway, 0.795f, 0.105f}, down = start - Vec3{0, 0.795f, 0.105f}; grip = centre + down * std::cos(a) + X * (down.length() * std::sin(a) * 0.94f) + Vec3{0, 0, -0.075f * (1 - std::cos(a))}; shaft = (line * std::cos(b) + X * std::sin(b)).normalised(); across = (X * std::cos(b) - line * std::sin(b)).normalised(); toe = cross(shaft, across); club = (start.y - 0.012f) / -line.y; gGolfBall = (start.z + line.z * club + 0.010f) * tall;
            for (int k = 0; k < 2; ++k) {
                // The left hand at the top of the grip, the right below it, palms towards each other.
                const float e = k ? 1.0f : -1.0f, mid = (a + b) * 0.5f; const Vec3 t = X * std::cos(mid) - (down.normalised() * std::sin(mid)), out = down.normalised() * std::cos(a) + X * std::sin(a), palm = t * -e, on = grip + shaft * (k ? 0.012f : 0.058f), hd = (out * 0.55f + shaft * 0.75f + Vec3{0, 0, 0.12f}).normalised();
                st.reach[k] = {true, on - hd * 0.046f - palm * 0.013f, {e * 0.55f, -1.0f, -0.25f}, hd, palm, 1.15f};
            }
            st.turn = q.turn * kDeg2Rad / 0.9f; st.stoop = (putter ? 0.66f : 0.56f) - 0.36f * smoothstepf(30.0f, 130.0f, q.hands); st.still = true; st.apart = putter ? 0.09f : 0.17f; st.sway = q.sway; const float round = smoothstepf(20.0f, 120.0f, q.hands); st.headTurn = 1.2f * round; st.look = 0.42f * (1 - round); for (int k = 0; k < 2; ++k) { st.swing[k] = 0.24f; st.knee[k] = 0.42f; } st.knee[0] += 0.40f * round; st.swing[0] += 0.05f * round;
        }
        motion::Frame recorded; const bool hands = look && look->arms != Arms::Free;
        if (strides && motion::ready()) { Look who; if (look) who = *look; who.woman = woman; who.stage = stage; recorded = motion::sample(pose >= kRun ? motion::runs(uint32_t(seed)) : gaitOf(seed, who), float(pose % kWalkPoses) / float(kWalkPoses)); st.recorded = &recorded; st.busy = hands; }
        mb.pushMatrix(); mb.scale(tall); const Placed at = humans::build(mb, b, w, st, detail, strips);
        if (golfing) {
            // The club goes where the hands really are.
            if (at.hand[0].y > 0 && !putter) { const Vec3 mid = (at.hand[0] + at.hand[1]) * 0.5f, meant = (st.reach[0].to + st.reach[1].to) * 0.5f, off = mid - meant; if (off.length() > 0.02f) grip = grip + off; }
            const auto slab = [&](const Vec3& o, const Vec3& x, const Vec3& y, const Vec3& z, const Color& c) { const auto p = [&](float a, float b, float d) { return o + x * a + y * b + z * d; }; const auto face = [&](const Vec3& a, const Vec3& b, const Vec3& d, const Vec3& e) { if (dot(cross(b - a, d - a), (a + d) * 0.5f - o) < 0) { mb.addTriangle(a, d, b, c); mb.addTriangle(a, e, d, c); } else { mb.addTriangle(a, b, d, c); mb.addTriangle(a, d, e, c); } }; for (float s : {-0.5f, 0.5f}) { face(p(s, -0.5f, -0.5f), p(s, 0.5f, -0.5f), p(s, 0.5f, 0.5f), p(s, -0.5f, 0.5f)); face(p(-0.5f, s, -0.5f), p(0.5f, s, -0.5f), p(0.5f, s, 0.5f), p(-0.5f, s, 0.5f)); face(p(-0.5f, -0.5f, s), p(0.5f, -0.5f, s), p(0.5f, 0.5f, s), p(-0.5f, 0.5f, s)); } };
            const auto rod = [&](float from, float to, float r0, float r1, const Color& c) { const int n = 9; for (int i = 0; i < n; ++i) { const auto rim = [&](int k, float s, float r) { const float a = kTwoPi * float(k % n) / float(n); return grip + shaft * s + (across * std::cos(a) + toe * std::sin(a)) * r; }; const Vec3 a = rim(i, from, r0), b = rim(i + 1, from, r0), d = rim(i + 1, to, r1), e = rim(i, to, r1); mb.addTriangle(a, d, b, c); mb.addTriangle(a, e, d, c); mb.addTriangle(a, b, d, c); mb.addTriangle(a, d, e, c); } };
            const size_t before = mb.vertices().size(); mb.pushSurface(surfaces::Metal); rod(0.10f, club, 0.0036f, 0.0026f, palette::hex("C9CED3")); mb.popSurface(); mb.pushSurface(surfaces::Matt); rod(-0.035f, 0.115f, 0.0072f, 0.0056f, palette::hex("17181B")); mb.popSurface();
            const float lean = putter ? 0.93f : 0.86f, lie = putter ? 0.367f : 0.51f; Vec3 out = toe * lean + shaft * lie, up = toe * lie - shaft * lean; const Vec3 end = grip + shaft * club; mb.pushSurface(surfaces::Metal); if (putter) slab(end + out * 0.012f + up * 0.002f, across * 0.012f, up * 0.017f, out * 0.066f, palette::hex("8E959B")); else { slab(end + out * 0.014f + up * 0.004f, (across * 0.92f - up * 0.35f) * 0.008f, (up * 0.92f + across * -0.35f) * 0.032f, out * 0.048f, palette::hex("B4BAC0")); } mb.popSurface();
            if (detail > 1) { auto& ties = mb.features.rig.ties; ties.resize(mb.vertices().size()); for (size_t i = before; i < ties.size(); ++i) ties[i] = {{uint8_t(mb.features.rig.hand[1]), 0, 0, 0}, {255, 0, 0, 0}}; }
        }
        Head hd; hd.at = at.head - Vec3{0, at.headH * (capped || peaked ? 0.05f : 0.0f), 0}; hd.w = at.headW * 1.07f; hd.h = at.headH * 1.03f; hd.d = at.headD * 1.07f; gSpine = {};
        const size_t worn = mb.vertices().size(); mb.pushSurface(surfaces::Cloth); carry(mb, {w.cast >= 0 || (role == CitizenRole::Resident && !peaked) ? CitizenRole::Child : role, kit, hd, detail > 1 ? 20 : detail > 0 ? 12 : 7, pose, seed, old, woman, elder, true, true, top, extra, shoe, at.hips, child ? 0.95f : 1.0f}, rng);
        if (role == CitizenRole::Shopper && !old && !kit && st.reach[1].on == false && pose != kPhone && pose < kRide) hang(mb, at.hand[1], 1.0f, shoe, shoe);
        // Whatever is on the head goes where the head goes.
        if (detail > 1) { const Vec3 h = mb.matrix().transformPoint(at.head); const float r = (mb.matrix().transformPoint(at.head + Vec3{0, at.headH, 0}) - h).length() * 2.1f; const auto& v = mb.vertices(); for (size_t i = worn; i < v.size(); ++i) if ((v[i].position - h).length() < r) mb.features.head.push_back({uint32_t(i), 1.0f});
            // Bags and tools go with the nearer hand, or the back if neither is near.
            motion::Rig& rig = mb.features.rig; rig.ties.resize(v.size()); const Vec3 hands[2] = {mb.matrix().transformPoint(at.hand[0]), mb.matrix().transformPoint(at.hand[1])}; const float tallNow = (mb.matrix().transformPoint({0, 1, 0}) - mb.matrix().transformPoint({})).length(); size_t chest = 0; for (size_t b = 0; b < rig.bones.size(); ++b) if (rig.bones[b].clip == motion::Chest) chest = b;
            for (size_t i = worn; i < v.size(); ++i) { size_t b = (v[i].position - h).length() < r ? size_t(rig.head) : chest; if (b == chest) { const float d0 = (v[i].position - hands[0]).length(), d1 = (v[i].position - hands[1]).length(); if (std::min(d0, d1) < 0.26f * tallNow && v[i].position.y < hands[d1 < d0].y + 0.10f * tallNow) b = size_t(rig.hand[d1 < d0]); } rig.ties[i] = {{uint8_t(b), 0, 0, 0}, {255, 0, 0, 0}}; } }
        mb.popSurface(); gHand = at.hand[0] * tall;
        if (pose == kPhone && gAge > 2 && !old) { mb.pushSurface(surfaces::Paint); mb.addBox(at.hand[1] + Vec3{-0.012f, 0.045f, 0.012f}, {0.008f, 0.050f, 0.026f}, palette::hex("16181C")); mb.popSurface(); }
        mb.popMatrix(); return;
    }
    // Stand on whichever foot is lowest.
    Vec3 hip[2], kneeAt[2], ankleAt[2], toe[2];
    float lowest = 1e9f; const bool still = pose == kStand || pose >= kTalk;
    for (int s = 0; s < 2; ++s) {
        const float e = s ? 1.0f : -1.0f, x = e * 0.047f * wide, t = swing[s], c = swing[s] - knee[s], q = clampf(c * 0.75f, -0.8f, 0.3f), out = still ? 0.045f : 0.0f;
        hip[s]     = {x, 0.0f, 0.0f};
        kneeAt[s]  = hip[s] + Vec3{e * out * 0.25f, -std::cos(t), std::sin(t)} * thigh;
        ankleAt[s] = kneeAt[s] + Vec3{e * (out * 0.4f - 0.03f * (woman ? 1.0f : 0.4f)), -std::cos(c), std::sin(c)} * shin;
        toe[s]     = Vec3{e * (still ? 0.22f : 0.08f), std::sin(q), std::cos(q)}.normalised();
        lowest = std::min({lowest, (ankleAt[s] + toe[s] * 0.085f).y - ankle * 0.9f, (ankleAt[s] - toe[s] * 0.025f).y - ankle});
    }
    const float base = pose >= kSit && pose < kTalk ? 0.06f : pose >= kRide && pose < kTalk ? 0.555f : -lowest;             // height of the hips
    const float trunk = child ? 0.95f : 1.0f; const Vec3 up{0, base, 0};
    // Everything above the hips keeps its place relative to them.
    const auto Y = [&](float y) { return base + (y - 0.525f) * trunk; };
    const float headH = 0.0705f * headScale, crownAt = 0.04f + thigh + shin + (0.862f - 0.525f) * trunk + headH * 2.0f;
    mb.pushMatrix();
    mb.scale(tall / crownAt);
    gSpine = {true, Y(0.60f), Y(0.82f), turn, elder ? 0.017f : 0.0f, sway}; (void)tilt;
    mb.pushSurface(surfaces::Cloth);

    // --- legs ---
    const bool bare = lower != Trousers, thighBare = bare && lower != Shorts;
    const float build = std::sqrt(wide), calf = child ? 0.88f : 1.0f;
    for (int s = 0; s < 2; ++s) {
        const Vec3 h = hip[s] + up, k = kneeAt[s] + up, a = ankleAt[s] + up; const float e = s ? 1.0f : -1.0f;
        const float loose = woman ? 1.03f : 1.13f;
        const Color shinC = bare ? skinTone : legs, dim = mul(legs, 0.86f);
        const auto R = [&](const Vec3& at, float x, float f, float b, const Color& c, float fold = 0.0f) { return Ring{at, x * build, f * build, c, b * build, 0.0f, fold}; };
        std::vector<Ring> leg{R(h + Vec3{-e * 0.004f, 0.012f, 0}, 0.044f, 0.050f, 0.054f, dim), R(lerp(h, k, 0.14f), 0.0475f, 0.052f, 0.056f, legs, 0.25f), R(lerp(h, k, 0.40f), 0.0425f, 0.049f, 0.046f, legs, 0.15f)};
        if (lower == Shorts) {
            const Vec3 cut = lerp(h, k, 0.70f); leg.push_back(R(cut, 0.047f, 0.050f, 0.049f, legs, 0.4f)); leg.push_back(R(cut + Vec3{0, 0.004f, 0}, 0.034f, 0.037f, 0.036f, mul(skinTone, 0.75f))); skin(mb, leg, limb); leg.clear();
            mb.pushSurface(surfaces::Skin); leg.push_back(R(cut + Vec3{0, 0.02f, 0}, 0.0355f, 0.038f, 0.037f, mul(skinTone, 0.72f)));
        } else if (thighBare) { mb.pushSurface(surfaces::Skin); for (Ring& r : leg) r.colour = mul(skinTone, 0.7f), r.rx *= 0.86f, r.rz *= 0.8f, r.rb *= 0.8f, r.fold = 0; leg.push_back(R(lerp(h, k, 0.7f), 0.035f, 0.039f, 0.037f, mul(skinTone, 0.92f))); }
        else { mb.pushSurface(surfaces::Cloth); leg.push_back(R(lerp(h, k, 0.72f), 0.036f * loose, 0.040f * loose, 0.040f * loose, legs, 0.3f)); }
        if (bare) {
            leg.push_back(R(k + Vec3{0, 0.012f, 0.002f}, 0.0275f, 0.032f, 0.029f, skinTone)); leg.push_back(R(k + Vec3{0, -0.012f, 0.002f}, 0.0265f, 0.030f, 0.027f, mul(skinTone, 0.94f)));
            leg.push_back(R(lerp(k, a, 0.28f), 0.0285f * calf, 0.024f, 0.036f * calf, skinTone)); leg.push_back(R(lerp(k, a, 0.55f), 0.0235f * calf, 0.022f, 0.027f * calf, skinTone));
            leg.push_back(R(lerp(k, a, 0.88f), 0.0155f, 0.0165f, 0.0175f, skinTone));
            if (!old || gAge) { const Vec3 cuff = lerp(k, a, 0.86f); leg.push_back(R(cuff + Vec3{0, -0.012f, 0}, 0.0160f, 0.0170f, 0.018f, skinTone)); }
            leg.push_back(R(a + Vec3{0, -0.006f, 0}, 0.0165f, 0.019f, 0.019f, skinTone));
        } else {
            leg.push_back(R(k + Vec3{0, 0.008f, 0.002f}, 0.0325f * loose, 0.0365f * loose, 0.034f * loose, legs, 0.7f)); leg.push_back(R(k + Vec3{0, -0.028f, 0}, 0.031f * loose, 0.033f * loose, 0.036f * loose, legs, 0.7f));
            leg.push_back(R(lerp(k, a, 0.38f), 0.0305f * loose, 0.030f * loose, 0.036f * loose, legs, 0.3f)); leg.push_back(R(lerp(k, a, 0.72f), 0.0265f * loose, 0.028f * loose, 0.030f * loose, legs, 0.5f));
            leg.push_back(R(lerp(k, a, 0.93f), 0.0265f * loose, 0.030f * loose, 0.030f * loose, legs, 1.0f)); leg.push_back(R(lerp(k, a, 1.03f), 0.0255f * loose, 0.030f * loose, 0.029f * loose, mul(legs, 0.92f), 0.4f)); leg.push_back(R(lerp(k, a, 1.03f), 0.010f, 0.010f, 0.010f, mul(legs, 0.5f)));
        }
        skin(mb, leg, limb); mb.popSurface();
        // A shoe on its sole: heel, instep, ball and toe.
        const Vec3 f = toe[s], side = cross(Vec3{0, 1, 0}, f).normalised(), d = cross(f, side).normalised();
        const auto at = [&](float along, float high) { return a + f * along + d * (high - ankle); };
        mb.pushSurface({150, 0, 60, 0}); const float fs = (child ? 0.92f : 1.0f) * (woman ? 0.93f : 1.0f);
        skin(mb, {{at(-0.036f, 0.020f), 0.0005f, 0.0005f, shoe}, {at(-0.034f, 0.021f), 0.013f, 0.014f, shoe}, {at(-0.026f, 0.025f), 0.0185f, 0.024f, shoe}, {at(-0.004f, 0.027f), 0.0195f, 0.028f, shoe}, {at(0.018f, 0.024f), 0.0200f, 0.0235f, shoe},
                  {at(0.045f, 0.016f), 0.0220f, 0.0150f, shoe}, {at(0.072f * fs, 0.0125f), 0.0215f, 0.0115f, shoe}, {at(0.090f * fs, 0.0105f), 0.0145f, 0.0085f, shoe}, {at(0.097f * fs, 0.0095f), 0.0005f, 0.0005f, shoe}}, limb);
        if (detail > 0 && gAge > 0) { const Color sole = mul(palette::hex("B9B4AA"), 0.7f); skin(mb, {{at(-0.039f, 0.0042f), 0.0005f, 0.0005f, sole}, {at(-0.036f, 0.0042f), 0.014f, 0.0042f, sole}, {at(-0.020f, 0.0042f), 0.0205f, 0.0042f, sole}, {at(0.015f, 0.0042f), 0.0190f, 0.0042f, sole}, {at(0.050f, 0.0042f), 0.0240f, 0.0042f, sole}, {at(0.078f * fs, 0.0042f), 0.0215f, 0.0042f, sole}, {at(0.099f * fs, 0.0042f), 0.0005f, 0.0005f, sole}}, limb); }
        mb.popSurface();
    }

    // --- body ---
    const bool grown = stage >= Stage::Teen, she = woman && grown;
    const float stout = clampf((wide - 1.0f) / 0.17f, -0.4f, 1.5f), belly = (look && look->expecting ? 0.080f : 0.0f) + std::max(0.0f, stout) * 0.015f + (elder ? 0.006f : 0.0f) + (child ? 0.006f : 0.0f), slim = child ? 0.92f : stage == Stage::Teen ? 0.95f : 1.0f;
    // Height, half width, front, back, how square: the figure under the clothes.
    struct Slice { float y, w, f, b, sq; };
    const Slice him[] = {{0.485f, 0.060f, 0.040f, 0.052f, 0}, {0.525f, 0.087f, 0.054f, 0.068f, 0.1f}, {0.565f, 0.083f, 0.053f, 0.056f, 0.1f}, {0.610f, 0.078f, 0.054f, 0.046f, 0.1f}, {0.665f, 0.084f, 0.058f, 0.050f, 0.15f}, {0.720f, 0.094f, 0.064f, 0.056f, 0.2f},
                         {0.760f, 0.100f, 0.064f, 0.057f, 0.2f}, {0.785f, 0.104f, 0.054f, 0.053f, 0.1f}, {0.806f, 0.100f, 0.040f, 0.046f, 0}, {0.828f, 0.066f, 0.035f, 0.040f, 0}, {0.846f, 0.038f, 0.031f, 0.036f, 0}};
    const Slice her[] = {{0.485f, 0.062f, 0.040f, 0.054f, 0}, {0.525f, 0.094f, 0.053f, 0.072f, 0.05f}, {0.565f, 0.086f, 0.050f, 0.056f, 0}, {0.615f, 0.066f, 0.046f, 0.040f, 0}, {0.665f, 0.073f, 0.052f, 0.044f, 0}, {0.712f, 0.082f, 0.066f, 0.050f, 0.05f},
                         {0.738f, 0.086f, 0.077f, 0.052f, 0.1f}, {0.772f, 0.091f, 0.060f, 0.051f, 0}, {0.802f, 0.089f, 0.039f, 0.044f, 0}, {0.826f, 0.058f, 0.033f, 0.037f, 0}, {0.846f, 0.033f, 0.027f, 0.031f, 0}};
    const Slice* shape = she ? her : him; constexpr int kSlices = 11;
    const auto figure = [&](float y) {
        std::vector<Ring> r; for (int i = 0; i < kSlices; ++i) r.push_back({{0, shape[i].y, 0}, shape[i].w, shape[i].f, {}, shape[i].b, shape[i].sq});
        int i = 0; while (i < kSlices - 2 && y > shape[i + 1].y) ++i;
        Ring o = between(r, 0, kSlices - 1, float(i) + clampf((y - shape[i].y) / (shape[i + 1].y - shape[i].y), 0.0f, 1.0f));
        const float trunkW = lerpf(1.0f, wide, 1.0f - smoothstepf(0.76f, 0.84f, y)) * slim;
        o.rx *= trunkW; o.rz = o.rz * trunkW + belly * bell(y - 0.625f, 0.082f); o.rb *= trunkW; o.at = {0, Y(y), 0}; return o;
    };
    const auto wear = [&](float y, float ease, const Color& c, float fold = 0.0f, float loose = 0.0f) { Ring r = figure(y); r.rx = r.rx * ease + loose; r.rz = r.rz * ease + loose; r.rb = r.rb * ease + loose; r.colour = c; r.fold = fold; return r; };
    // A strip down the front that lies on whatever is being worn.
    const auto front = [&](std::initializer_list<Vec3> edge, const Color& c, float ease, float loose, float out, float x0 = 0.0f) {      // y, half width, unused
        std::vector<Vec3> p; std::vector<Color> col; const std::vector<Vec3> e(edge); const int cols = detail > 1 ? 7 : 5, cuts = detail > 1 ? 4 : 2;
        for (size_t i = 0; i + 1 < e.size(); ++i) for (int q = 0; q < cuts + (i + 2 == e.size()); ++q) {
            const float t = float(q) / float(cuts), y = lerpf(e[i].x, e[i + 1].x, t), half = lerpf(e[i].y, e[i + 1].y, t), mid = x0 + lerpf(e[i].z, e[i + 1].z, t); const Ring r = wear(y, ease, c, 0, loose);
            for (int k = cols - 1; k >= 0; --k) { const float x = mid + half * (float(k) / float(cols - 1) * 2 - 1), s = clampf(x / r.rx, -0.98f, 0.98f); p.push_back(gSpine.at({x, r.at.y, r.rz * std::sqrt(1 - s * s) + out})); col.push_back(c); }
        }
        sheet(mb, p, col, cols, false, {0, 0, 1});
    };
    if (lower == Skirt || lower == Dress) {
        // Cloth that hangs, and swings with the stride.
        const float drop = lower == Dress ? 0.29f : 0.33f, kick = 0.022f * std::fabs(std::sin(float(strides ? pose % kWalkPoses : 0) / float(kWalkPoses) * kTwoPi)), flare = pose < kWalkPoses ? 0.118f + kick * 1.6f : 0.100f;
        const Vec3 swingBy{0, 0, 0.0f}; std::vector<Ring> cloth{{{0, base + (drop - 0.525f), 0}, 0.098f * wide + 0.004f, flare, mul(legs, 0.93f), flare, 0, 1.1f}, {{0, base + (0.40f - 0.525f), 0}, 0.103f * wide, 0.086f + kick * 0.8f, legs, 0.090f + kick * 0.8f, 0, 0.8f}, {{0, base + (0.46f - 0.525f), 0}, 0.102f * wide, 0.072f + kick * 0.4f, legs, 0.080f + kick * 0.4f, 0, 0.5f}};
        (void)swingBy; const bool under = lower == Skirt && (upper == Tee || upper == Jumper); if (under) cloth.push_back(wear(0.538f, 1.0f, legs));
        for (float y : {0.525f, 0.565f, 0.60f, 0.632f}) if (!under) cloth.push_back(wear(y, y > 0.61f ? 1.0f : 1.04f, legs, 0.3f, y > 0.61f ? 0.0f : 0.003f));
        skin(mb, {{cloth[0].at + Vec3{0, 0.05f, 0}, 0.03f, 0.03f, mul(legs, 0.35f)}, {cloth[0].at + Vec3{0, 0.0004f, 0}, cloth[0].rx * 0.985f, cloth[0].rz * 0.985f, mul(legs, 0.55f), cloth[0].rb * 0.985f}}, sides);
        skin(mb, cloth, sides);
    } else {
        std::vector<Ring> seat{{{0, Y(0.462f), 0}, 0.008f, 0.012f, mul(legs, 0.7f)}, {{0, Y(0.474f), 0}, 0.050f * wide, 0.034f, mul(legs, 0.8f), 0.046f}};
        const float waist = upper == Shirt ? 0.592f : upper == Tee ? 0.535f : upper == Jumper ? 0.550f : 0.520f;
        for (float y : {0.495f, 0.525f, 0.565f, 0.592f}) if (y <= waist + 1e-4f) seat.push_back(wear(y, 1.03f, legs, 0.25f));
        if (waist < 0.59f) seat.push_back(wear(waist, 1.02f, legs));
        skin(mb, seat, sides);
        if (detail > 0 && !old && upper == Shirt && !kit) { const Color belt = mul(palette::hex("2B211A"), 1.0f); skin(mb, {wear(0.577f, 1.075f, belt), wear(0.591f, 1.075f, belt)}, sides); front({{0.578f, 0.009f, 0}, {0.590f, 0.009f, 0}}, palette::hex("B7AA86"), 1.075f, 0, 0.0016f); }
    }
    const bool heavy = upper == Jacket || upper == Coat;
    const float ease = heavy ? 1.10f : upper == Jumper ? 1.07f : 1.035f, loose = heavy ? 0.004f : upper == Tee || upper == Jumper ? 0.003f : 0.0015f, hem = upper == Coat ? 0.36f : upper == Jacket ? 0.515f : upper == Shirt ? 0.586f : upper == Jumper ? 0.545f : 0.530f, crease = heavy ? 0.5f : upper == Jumper ? 0.6f : 0.75f;
    std::vector<Ring> torso;
    const auto add = [&](float y, const Color& c, float fold) { torso.push_back(wear(y, ease, c, fold, loose)); };
    const bool dressed = lower == Dress && upper != Jacket;
    if (upper == Coat) { Ring r = wear(0.525f, ease, mul(top, 0.92f), 0.8f, loose + 0.006f); r.at.y = base + (hem - 0.525f); r.rx += 0.006f; r.rz += 0.016f; r.rb += 0.012f; torso.push_back(r); r.at.y = base + (0.45f - 0.525f); r.colour = top; r.fold = 0.5f; torso.push_back(r); }
    if (!dressed) { if (upper != Coat) add(hem, mul(top, 0.90f), 0.35f); if (hem < 0.55f) add(0.565f, top, crease); }
    add(0.605f, top, crease);
    if (vest) { add(0.632f, top, 0); add(0.632f, band, 0); add(0.650f, band, 0); add(0.650f, top, 0); }
    add(0.665f, top, crease * 0.7f); add(0.712f, top, crease * 0.4f);
    if (vest) { add(0.722f, top, 0); add(0.722f, band, 0); add(0.740f, band, 0); add(0.740f, top, 0); }
    add(0.755f, top, crease * 0.25f); add(0.782f, top, 0.1f); add(0.806f, top, 0); add(0.824f, top, 0);
    const bool scoop = upper == Tee && she && !old;
    add(scoop ? 0.832f : 0.838f, mul(top, 0.95f), 0);
    // The edge of the neck, standing just clear of it.
    { Ring r = torso.back(); r.rx *= 0.93f; r.rz *= 0.93f; r.rb *= 0.93f; r.at.y += 0.0015f; r.colour = mul(top, 0.7f); torso.push_back(r); }
    if (!uniform && !kit && !old && detail > 0 && role != CitizenRole::Farmer && (upper == Tee || upper == Jumper) && uint32_t(seed) / 97u % 3u == 0) {
        // Hoops, or one broad band across the chest, woven into the cloth.
        const bool broad = uint32_t(seed) / 97u % 2u; const Color dyed = broad ? inner : extra;
        for (float y = broad ? 0.690f : 0.625f; y < (broad ? 0.70f : 0.780f); y += 0.040f) {
            const float to = y + (broad ? 0.056f : 0.018f), lo = Y(y), hi = Y(to); size_t at = 0; while (at < torso.size() && torso[at].at.y < lo) ++at;
            size_t end = at; while (end < torso.size() && torso[end].at.y < hi) { torso[end].colour = dyed; ++end; }
            const Ring b0 = wear(y, ease, top, crease * 0.4f, loose), b1 = wear(to, ease, top, crease * 0.4f, loose); Ring c0 = b0, c1 = b1; c0.colour = c1.colour = dyed;
            torso.insert(torso.begin() + long(end), {c1, b1}); torso.insert(torso.begin() + long(at), {b0, c0});
        }
    }
    skin(mb, torso, sides);
    if (detail > 0) {
        if (heavy) {
            // Open at the front over a shirt, with lapels, and a tie now and then.
            front({{hem + 0.02f, 0.020f, 0}, {0.62f, 0.017f, 0}, {0.72f, 0.022f, 0}, {0.80f, 0.034f, 0}, {0.834f, 0.034f, 0}}, inner, ease, loose, 0.0040f);
            for (float e : {-1.0f, 1.0f}) front({{0.615f, 0.003f, e * 0.018f}, {0.70f, 0.012f, e * 0.030f}, {0.765f, 0.017f, e * 0.043f}, {0.80f, 0.010f, e * 0.040f}, {0.834f, 0.006f, e * 0.034f}}, mul(top, 0.80f), ease, loose, 0.0052f);
            if (!woman && !old && seed % 3 == 0) front({{0.60f, 0.0015f, 0}, {0.625f, 0.0105f, 0}, {0.74f, 0.0075f, 0}, {0.818f, 0.0045f, 0}, {0.820f, 0.0075f, 0}, {0.838f, 0.0075f, 0}}, mul(extra, 0.7f), ease, loose, 0.0062f);
        } else if (upper == Shirt && !vest && !kit && !old) {
            front({{hem, 0.0065f, 0}, {0.70f, 0.0065f, 0}, {0.835f, 0.0065f, 0}}, mul(top, 0.90f), ease, loose, 0.0010f);
            if (detail > 1) for (float y : {0.60f, 0.64f, 0.68f, 0.72f, 0.76f, 0.80f}) front({{y, 0.0022f, 0}, {y + 0.0045f, 0.0022f, 0}}, mul(palette::hex("EDE8DC"), 0.95f), ease, loose, 0.0020f);
        }
        if (upper == Shirt || heavy) {
            // A collar, turned down.
            const Color col = heavy ? inner : top; Ring a = wear(0.835f, 1.0f, col), b = a, c = a; a.at.y = Y(0.856f); a.rx = 0.0315f * (she ? 0.86f : 1.0f); a.rz = 0.031f; a.rb = 0.034f; b.at.y = Y(0.847f); b.rx = 0.042f * (she ? 0.88f : 1.0f); b.rz = 0.040f; b.rb = 0.042f; c.at.y = Y(0.832f); c.rx = 0.053f * (she ? 0.88f : 1.0f); c.rz = 0.046f; c.rb = 0.046f; c.colour = mul(col, 0.9f);
            skin(mb, {c, b, a}, sides);
        }
        if (!vest && !old && seed % 4 == 1 && upper != Coat && !child) front({{0.735f, 0.014f, 0.045f}, {0.765f, 0.014f, 0.045f}}, mul(top, 0.86f), ease, loose, 0.0014f);
    }
    if (!uniform && !kit && !old && detail > 0 && role != CitizenRole::Farmer) {
        const uint32_t cut = uint32_t(seed) / 97u;
        if ((upper == Tee || upper == Jumper) && cut % 3u == 0) {
            // Its stripes were woven in with the cloth, above.
        } else if (upper == Jumper && cut % 3u == 1) {
            // A hood lying on the back, and a pocket across the front.
            skin(mb, {{{0, Y(0.780f), -0.056f}, 0.030f, 0.010f, mul(top, 0.86f)}, {{0, Y(0.805f), -0.062f}, 0.056f, 0.022f, mul(top, 0.92f)}, {{0, Y(0.838f), -0.050f}, 0.058f, 0.026f, top}, {{0, Y(0.856f), -0.036f}, 0.044f, 0.018f, mul(top, 0.8f)}, {{0, Y(0.858f), -0.034f}, 0.004f, 0.004f, mul(top, 0.6f)}}, limb);
            front({{0.585f, 0.050f, 0}, {0.625f, 0.044f, 0}, {0.650f, 0.032f, 0}}, mul(top, 0.86f), ease, loose, 0.0020f); for (float e : {-1.0f, 1.0f}) front({{0.755f, 0.0018f, e * 0.014f}, {0.825f, 0.0018f, e * 0.012f}}, palette::hex("E9E5DC"), ease, loose, 0.0028f);
        }
        if (heavy && cut % 4u == 2) { Ring a = wear(0.822f, 1.0f, extra, 0.8f, 0.004f), b{{0, Y(0.850f), 0.002f}, 0.050f, 0.048f, extra, 0.046f, 0, 1.0f}, c{{0, Y(0.868f), 0.002f}, 0.042f, 0.040f, mul(extra, 0.85f), 0.040f}; a.rx = 0.060f; a.rz = 0.052f; a.rb = 0.050f; skin(mb, {a, b, c}, sides); front({{0.700f, 0.013f, 0.022f}, {0.825f, 0.014f, 0.020f}}, extra, ease, loose, 0.0060f); }
    }
    if (role == CitizenRole::Farmer) {
        // Dungarees: a bib and two straps.
        front({{0.585f, 0.060f, 0}, {0.66f, 0.052f, 0}, {0.735f, 0.044f, 0}}, legs, ease, loose, 0.0032f); front({{0.685f, 0.022f, 0}, {0.72f, 0.022f, 0}}, mul(legs, 0.85f), ease, loose, 0.0044f);
        for (float e : {-1.0f, 1.0f}) front({{0.725f, 0.007f, e * 0.036f}, {0.79f, 0.007f, e * 0.042f}, {0.826f, 0.007f, e * 0.042f}}, legs, ease, loose, 0.0040f);
    }

    // --- arms ---
    const bool shortSleeve = upper == Tee || role == CitizenRole::Medic;
    const float reach = child ? 0.92f : 1.0f, brawn = (she ? 0.86f : 1.0f) * (child ? 0.92f : 1.0f) * std::sqrt(wide), shoulder = (she ? 0.083f : 0.097f) * slim * (0.6f + 0.4f * wide);
    const Spine spine = gSpine; const Vec3 shAt[2] = {spine.at({-shoulder, Y(0.780f), -0.002f}), spine.at({shoulder, Y(0.780f), -0.002f})}; gSpine = {};
    for (int s = 0; s < 2; ++s) {
        const float e = s ? 1.0f : -1.0f, f = arm[s], g = arm[s] + elbow[s], puff = heavy ? 1.15f : upper == Jumper ? 1.08f : 1.0f;
        const Vec3 sh = shAt[s];
        const Vec3 el = sh + Vec3{e * splay[s], -std::cos(f), std::sin(f)}.normalised() * 0.168f * reach;
        const Vec3 wr = el + Vec3{-e * inward[s], -std::cos(g), std::sin(g)}.normalised() * 0.140f * reach;
        const Vec3 along = (wr - el).normalised(), upperWay = (el - sh).normalised(); const Color sleeve = top, lowerArm = shortSleeve ? skinTone : sleeve;
        const auto R = [&](const Vec3& at, float x, float z, const Color& c, float fold = 0.0f) { return Ring{at, x * brawn, z * brawn, c, -1, 0, fold}; };
        std::vector<Ring> a{R(sh + Vec3{-e * 0.040f, 0.022f, 0}, 0.003f, 0.010f, sleeve), R(sh + Vec3{-e * 0.020f, 0.016f, 0}, 0.014f * puff, 0.026f * puff, sleeve), R(sh + Vec3{e * 0.001f, 0.004f, 0}, 0.0225f * puff, 0.0305f * puff, sleeve), R(sh + upperWay * 0.034f, 0.0262f * puff, 0.0310f * puff, sleeve, 0.3f)};
        if (shortSleeve) {
            const Vec3 cuff = lerp(sh, el, 0.52f); a.push_back(R(cuff, 0.0275f, 0.0300f, sleeve, 0.5f)); a.push_back(R(cuff - upperWay * 0.002f, 0.020f, 0.022f, mul(skinTone, 0.6f))); skin(mb, a, limb); a.clear();
            mb.pushSurface(surfaces::Skin); a.push_back(R(cuff - upperWay * 0.014f, 0.0235f, 0.0255f, mul(skinTone, 0.8f))); a.push_back(R(lerp(sh, el, 0.68f), 0.0230f, 0.0245f, skinTone));
        } else { mb.pushSurface(surfaces::Cloth); a.push_back(R(lerp(sh, el, 0.60f), 0.0238f * puff, 0.0262f * puff, sleeve, 0.4f)); }
        a.push_back(R(el - upperWay * 0.010f, 0.0205f * puff, 0.0215f * puff, lowerArm, shortSleeve ? 0.0f : 1.0f)); a.push_back(R(el + along * 0.012f, 0.0215f * puff, 0.0215f * puff, lowerArm, shortSleeve ? 0.0f : 0.9f));
        a.push_back(R(lerp(el, wr, 0.30f), 0.0215f * puff, 0.0225f * puff, lowerArm, shortSleeve ? 0.0f : 0.35f)); a.push_back(R(lerp(el, wr, 0.70f), 0.0165f * puff, 0.0175f * puff, lowerArm, shortSleeve ? 0.0f : 0.4f));
        if (!shortSleeve) { a.push_back(R(lerp(el, wr, 0.95f), 0.0160f * puff, 0.0180f * puff, mul(sleeve, 0.92f))); a.push_back(R(lerp(el, wr, 0.95f), 0.008f, 0.009f, mul(sleeve, 0.45f))); skin(mb, a, limb); a.clear(); mb.popSurface(); mb.pushSurface(surfaces::Skin); a.push_back(R(lerp(el, wr, 0.88f), 0.0115f, 0.0140f, mul(skinTone, 0.8f))); }
        a.push_back(R(wr, 0.0108f, 0.0145f, skinTone));
        // The hand hangs with its thumb to the front: palm, four fingers, thumb.
        const float hs = (she ? 0.92f : 1.0f) * (child ? 0.95f : 1.0f); const Frame hf = across(along * -1.0f); Vec3 deep = hf.w, flat = hf.u * -e;      // `deep` is towards the thumb, `flat` towards the palm
        if (std::fabs(deep.z) < 0.2f && deep.y < 0) deep = deep * -1.0f;
        a.push_back({wr + along * 0.020f * hs, 0.0098f * hs, 0.0195f * hs, skinTone}); a.push_back({wr + along * 0.040f * hs + flat * 0.001f, 0.0088f * hs, 0.0205f * hs, skinTone});
        if (detail > 1) {
            a.push_back({wr + along * 0.049f * hs + flat * 0.002f, 0.0060f * hs, 0.0190f * hs, mul(skinTone, 0.92f)}); a.push_back({wr + along * 0.053f * hs + flat * 0.002f, 0.001f, 0.015f * hs, mul(skinTone, 0.85f)}); skin(mb, a, limb);
            static const float lengths[] = {0.040f, 0.046f, 0.043f, 0.034f};
            for (int q = 0; q < 4; ++q) {
                const Vec3 k0 = wr + along * 0.044f * hs + deep * ((1.5f - float(q)) * 0.0098f * hs) + flat * 0.001f; const float n = lengths[q] * hs, curl = 0.28f + 0.09f * float(q), w = (q == 3 ? 0.0044f : 0.0051f) * hs;
                const Vec3 d1 = (along + flat * curl * 0.6f).normalised(), d2 = (along + flat * curl * 1.9f).normalised(), k1 = k0 + d1 * n * 0.52f, k2 = k1 + d2 * n * 0.48f;
                skin(mb, {{k0, w, w, skinTone}, {lerp(k0, k1, 0.5f), w * 0.96f, w * 0.96f, skinTone}, {k1, w * 0.98f, w * 0.98f, mul(skinTone, 0.95f)}, {lerp(k1, k2, 0.6f), w * 0.86f, w * 0.86f, skinTone}, {k2, w * 0.15f, w * 0.15f, mul(skinTone, 1.03f)}}, 8);
            }
        } else { a.push_back({wr + along * 0.062f * hs + flat * 0.006f, 0.0072f, 0.0165f * hs, skinTone}); a.push_back({wr + along * 0.082f * hs + flat * 0.014f, 0.0050f, 0.0105f, skinTone}); a.push_back({wr + along * 0.088f * hs + flat * 0.016f, 0.001f, 0.003f, skinTone}); skin(mb, a, limb); }
        if (detail > 0) { const Vec3 t0 = wr + along * 0.012f * hs + deep * 0.012f * hs, t1 = t0 + (along + deep * 0.8f + flat * 0.25f).normalised() * 0.024f * hs, t2 = t1 + (along + deep * 0.15f + flat * 0.4f).normalised() * 0.020f * hs; skin(mb, {{t0, 0.0072f * hs, 0.0078f * hs, skinTone}, {t1, 0.0058f * hs, 0.0060f * hs, skinTone}, {lerp(t1, t2, 0.65f), 0.0050f * hs, 0.0050f * hs, skinTone}, {t2, 0.0008f, 0.0008f, skinTone}}, 7); }
        mb.popSurface();
        if (pose == kPhone && s == 1 && !old && gAge > 2) { mb.pushSurface(surfaces::Paint); mb.addBox(wr + along * 0.055f + flat * 0.012f, {0.008f, 0.050f, 0.026f}, palette::hex("16181C")); mb.popSurface(); }
    }
    gSpine = spine;

    // --- neck and head ---
    Head hd; hd.w = 0.0480f * headScale; hd.h = headH; hd.d = 0.0605f * headScale; hd.at = {0, Y(0.862f) + headH * 0.98f, 0.007f};
    if (woman) { hd.jaw = 0.90f; hd.brow = 0.35f; hd.nose = 0.86f; hd.lips = 1.25f; hd.eye = 1.10f; hd.noseWide = 0.9f; } else { hd.jaw = 1.07f; hd.brow = 1.15f; }
    hd.jaw *= 1.0f + 0.05f * stout; hd.nose *= rng.range(0.85f, 1.12f); hd.noseWide *= rng.range(0.9f, 1.25f); hd.lips *= rng.range(0.85f, 1.25f); hd.cheek = rng.range(0.7f, 1.4f); const float face = rng.range(0.93f, 1.08f); hd.w *= face; hd.h *= rng.range(0.96f, 1.04f) / std::sqrt(face); hd.eye *= rng.range(0.92f, 1.10f); hd.brow *= rng.range(0.6f, 1.3f);
    if (child) { hd.jaw = stage == Stage::Toddler ? 0.97f : 0.93f; hd.brow = 0.1f; hd.nose *= 0.62f; hd.eye = 1.28f; hd.cheek = 1.7f; hd.lips *= 0.95f; } else if (stage == Stage::Teen) { hd.brow *= 0.6f; hd.nose *= 0.92f; }
    if (elder) { hd.age = 1.0f; hd.eye *= 0.92f; }
    mb.pushSurface(surfaces::Skin); const float nk = (she ? 0.84f : child ? 0.80f : 1.0f) * (child ? 1.05f : 1.0f);
    { const Color shadow = mul(skinTone, 0.80f); const Vec3 nape = hd.at + Vec3{0, -headH * 0.30f, -0.010f}; skin(mb, {{{0, Y(0.812f), -0.004f}, 0.060f * nk, 0.030f, skinTone, 0.030f}, {{0, Y(0.832f), -0.004f}, 0.040f * nk, 0.030f * nk, skinTone, 0.032f}, {{0, Y(0.852f), -0.003f}, 0.0300f * nk, 0.0290f * nk, skinTone}, {lerp(Vec3{0, Y(0.86f), -0.003f}, nape, 0.35f), 0.0285f * nk, 0.0280f * nk, shadow}, {nape, 0.0290f * nk, 0.0280f * nk, shadow}}, limb); }
    mb.popSurface();
    const bool hatted = role == CitizenRole::Officer || role == CitizenRole::Firefighter || role == CitizenRole::Worker || role == CitizenRole::Farmer || role >= CitizenRole::Soldier || (kit && kit->hat);
    Hair style;
    if (woman) { const Hair s[] = {Hair::Long, Hair::Bob, Hair::Bun, Hair::Tail, Hair::Waves, Hair::Curly, Hair::Afro, Hair::Plaits, Hair::Fringe, Hair::TopKnot, Hair::Crop}; style = s[(uint32_t(seed) / 97u + uint32_t(rng.range(0, 3))) % 11u]; if (elder && (style == Hair::Long || style == Hair::Plaits)) style = Hair::Bob; if (child && style == Hair::Crop) style = Hair::Plaits; }
    else style = !child && rng.chance(elder ? 0.3f : 0.10f) ? Hair::Bald : !child && rng.chance(elder ? 0.5f : 0.10f) ? Hair::Receding : rng.chance(0.15f) ? Hair::Curly : rng.chance(0.13f) ? Hair::Afro : rng.chance(0.18f) ? Hair::Quiff : rng.chance(0.06f) ? Hair::Bun : rng.chance(0.3f) ? Hair::Crop : rng.chance(0.5f) ? Hair::Short : Hair::Side;
    if (stage == Stage::Toddler) style = woman ? Hair::Bob : Hair::Short;
    if (hatted && style != Hair::Bald) style = woman ? (style == Hair::Bob ? Hair::Bob : Hair::Tail) : Hair::Crop;
    const bool beard = !woman && stage >= Stage::Adult && role != CitizenRole::Soldier && role != CitizenRole::Sailor && rng.chance(gAge < 2 ? 0.6f : 0.25f);
    head(mb, hd, dye, woman, beard, detail, rng);
    // Something on their head, now and then.
    enum { NoHat, Beanie, Turban, SunHat } wearing = NoHat; const float luck = rng.range(0.0f, 1.0f);
    if (!hatted && !kit && !old && role != CitizenRole::Student) wearing = luck < 0.08f ? Beanie : !woman && grown && luck < 0.13f ? Turban : luck > 0.965f && !child ? SunHat : NoHat;
    if (wearing == Beanie || wearing == SunHat) { if (style == Hair::Afro || style == Hair::Curly || style == Hair::TopKnot || style == Hair::Quiff || style == Hair::Bun) style = woman ? Hair::Bob : Hair::Crop; }
    if (wearing != Turban) hair(mb, hd, style, hairTone, detail);
    if (wearing != NoHat) {
        const auto band2 = [&](float y, float w, float d, float z = -0.04f) { return Ring{hd.at + Vec3{0, y * hd.h, z * hd.d}, w * hd.w, d * hd.d, extra}; };
        if (wearing == Beanie) { Ring a = band2(0.34f, 1.18f, 1.20f), b = band2(0.56f, 1.20f, 1.22f); a.colour = b.colour = mul(extra, 0.82f); skin(mb, {a, b, band2(0.56f, 1.14f, 1.17f), band2(0.90f, 1.00f, 1.04f), band2(1.18f, 0.62f, 0.66f), band2(1.30f, 0.02f, 0.02f)}, sides); if (seed & 2) blob(mb, hd.at + Vec3{0, hd.h * 1.38f, 0}, Vec3{hd.w * 0.26f}, inner, 9); }
        if (wearing == SunHat) { const Color straw = palette::hex("CDB47A"); const auto band2 = [&](float y, float w, float d) { return Ring{hd.at + Vec3{0, y * hd.h, -0.04f * hd.d}, w * hd.w, d * hd.d, straw}; }; Ring r = band2(0.52f, 1.75f, 1.75f), q = band2(0.47f, 1.84f, 1.84f); skin(mb, {q, r, band2(0.55f, 1.16f, 1.16f)}, sides); Ring t0 = band2(0.54f, 1.17f, 1.17f), t1 = band2(0.68f, 1.16f, 1.16f); t0.colour = t1.colour = extra; skin(mb, {t0, t1}, sides); skin(mb, {band2(0.68f, 1.14f, 1.14f), band2(1.08f, 0.96f, 0.98f), band2(1.20f, 0.5f, 0.5f), band2(1.22f, 0.02f, 0.02f)}, sides); }
        if (wearing == Turban) { std::vector<Ring> r{band2(0.26f, 1.10f, 1.12f, -0.10f)}; for (int i = 0; i < 6; ++i) { Ring w = band2(0.36f + 0.17f * float(i), (1.22f - 0.03f * float(i * i)) , (1.30f - 0.035f * float(i * i)), -0.06f); w.colour = mul(extra, i % 2 ? 0.86f : 1.0f); r.push_back(w); } r.push_back(band2(1.36f, 0.05f, 0.05f, -0.06f)); skin(mb, r, sides); }
    }
    if ((elder ? seed % 3 != 0 : rng.chance(0.16f) && !child) && detail > 0 && gAge > 1) {
        // Spectacles.
        mb.pushSurface(surfaces::Metal); const Color rim = palette::hex("4A4238");
        for (float e : {-1.0f, 1.0f}) { std::vector<Ring> r; for (int i = 0; i <= 12; ++i) { const float a = float(i) / 12.0f * kTwoPi; r.push_back({hd.face(e * 0.37f, 0.03f, hd.d * 0.17f) + Vec3{std::cos(a) * hd.w * 0.24f, std::sin(a) * hd.h * 0.14f, -std::fabs(std::cos(a)) * 0.001f}, 0.0009f, 0.0009f, rim}); } skin(mb, r, 5); }
        mb.popSurface();
    }

    carry(mb, {role, kit, hd, sides, pose, seed, old, woman, elder, style != Hair::Curly && style != Hair::Afro && wearing == NoHat, false, top, extra, shoe, base, trunk}, rng);
    mb.popSurface(); mb.popMatrix(); gSpine = {};
}

int gaitOf(int32_t seed, const Look& look) { return motion::gait(uint32_t(seed), look.woman, int(look.stage), look.expecting, look.frame == 3); }

motion::Act breathing(uint32_t seed, float clock) { motion::Act a; if (!motion::ready()) return a; const int c = motion::pick(motion::Kind::Stand, seed); a.add(c, clock / motion::seconds(c) + float(seed % 97u) / 97.0f, 1.0f); a.whole = false; return a; }

motion::Act acting(uint32_t seed, int gait, float phase, float moving, float running, float talking, float clock) {
    motion::Act a; if (!motion::ready()) return a; moving = clampf(moving, 0, 1); running = clampf(running, 0, 1); talking = clampf(talking, 0, 1);
    const int stand = motion::pick(motion::Kind::Stand, seed), talk = motion::pick(motion::Kind::Talk, seed + 3u); const float own = float(seed % 97u) / 97.0f;
    // Three at once is the most, so the least of four goes.
    std::pair<int, float> all[4] = {{0, (1 - moving) * (1 - talking)}, {1, (1 - moving) * talking}, {2, moving * (1 - running)}, {3, moving * running}}; std::sort(std::begin(all), std::end(all), [](const auto& x, const auto& y) { return x.second > y.second; });
    for (int i = 0; i < 3; ++i) if (all[i].second > 0.004f) switch (all[i].first) { case 0: a.add(stand, clock / motion::seconds(stand) + own, all[i].second); break; case 1: a.add(talk, clock / motion::seconds(talk) + own, all[i].second); break; case 2: a.add(gait, phase, all[i].second); break; default: a.add(motion::runs(seed), phase, all[i].second); }
    return a;
}

Mood mood(uint32_t seed, float clock, bool talking, float cheer, float notice, const Vec3& target) {
    // Nothing is remembered from one frame to the next: it all comes from who they are and what time it is.
    const auto h = [&](int slot, int which) { uint32_t x = seed * 2654435761u ^ uint32_t(slot) * 2246822519u ^ uint32_t(which) * 3266489917u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16; return float(x & 0xFFFFFFu) / 16777216.0f; };
    const auto slot = [&](float length, int which, float& in) { const float t = clock / length + h(0, which) * 64.0f; const float f = std::floor(t); in = (t - f) * length; return int(f); };
    Mood m; m.target = target; float in = 0;
    { const float every = 2.6f + 2.4f * h(1, 1); const int s = slot(every, 2, in); const auto shut = [](float x) { return x < 0 || x > 0.30f ? 0.0f : x < 0.09f ? smoothstepf(0.0f, 0.09f, x) : x < 0.12f ? 1.0f : 1.0f - smoothstepf(0.12f, 0.30f, x); }; const float at = h(s, 3) * (every - 0.9f); m.w[Features::Blink] = std::max(shut(in - at), h(s, 4) < 0.15f ? shut(in - at - 0.36f) : 0.0f); }
    // Eyes jump from one thing to the next and then rest.
    { const float every = 1.1f + 0.7f * h(1, 5); const int s = slot(every, 6, in); const float u = smoothstepf(0.0f, 0.07f, in); m.yaw = lerpf(h(s - 1, 7), h(s, 7), u) * 0.62f - 0.31f; m.pitch = lerpf(h(s - 1, 8), h(s, 8), u) * 0.22f - 0.13f; }
    if (notice > 0) { const float every = 6.5f + 3.0f * h(1, 9); const int s = slot(every, 10, in); if (h(s, 11) < notice) { const float till = every * (0.55f + 0.35f * h(s, 12)); m.looks = smoothstepf(0.0f, 0.45f, in) * (1.0f - smoothstepf(till, till + 0.6f, in)); } }
    { const float every = 5.0f + 3.0f * h(1, 13); const int s = slot(every, 14, in); const float swell = smoothstepf(0.0f, 0.7f, in) * (1.0f - smoothstepf(every - 0.9f, every, in)), warm = 0.25f + 0.5f * h(1, 15);
      m.w[Features::Grin] = clampf(swell * (std::max(0.0f, cheer) * (0.45f + 0.45f * h(s, 16)) + m.looks * warm * (cheer > -0.25f ? 0.7f : 0.0f)), 0.0f, 0.85f); m.w[Features::Cross] = clampf(swell * std::max(0.0f, -cheer) * (0.5f + 0.5f * h(s, 17)), 0.0f, 0.8f); m.w[Features::Brows] = swell * (h(s, 18) < 0.25f ? 0.30f * h(s, 19) : 0.0f) * (cheer < -0.2f ? 0.0f : 1.0f); m.tilt = swell * (h(s, 20) - 0.5f) * 0.14f; }
    m.w[Features::Brows] += 0.30f * m.looks * (1.0f - m.looks) * 2.0f;                      // a flicker of recognition
    m.nod = 0.018f * std::sin(clock * 0.7f + h(1, 21) * 6.0f);
    if (talking) {
        // Syllables, five or so a second, in phrases with a breath between.
        const int s = slot(0.19f, 22, in); const float u = smoothstepf(0.0f, 0.19f, in); float gap = 0; const int phrase = slot(2.9f, 23, gap); const float says = smoothstepf(0.0f, 0.15f, gap) * (1.0f - smoothstepf(2.2f + 0.5f * h(phrase, 24), 2.4f + 0.5f * h(phrase, 24), gap));
        const auto open = [&](int k) { return h(k, 25) < 0.22f ? 0.02f : 0.18f + 0.62f * h(k, 26); }; const auto round = [&](int k) { return h(k, 27) < 0.35f ? 0.75f * h(k, 28) : 0.0f; };
        m.w[Features::Open] = says * lerpf(open(s - 1), open(s), u); m.w[Features::Purse] = says * lerpf(round(s - 1), round(s), u); m.w[Features::Brows] += says * 0.35f * std::max(0.0f, std::sin(clock * 1.9f + h(1, 29) * 6.0f) - 0.35f); m.nod += says * 0.05f * std::sin(clock * 3.3f + h(1, 30) * 6.0f); m.w[Features::Grin] *= 0.6f;
    }
    return m;
}

} // namespace cityscape::citizenmesh
