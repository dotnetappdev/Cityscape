#include "mesh/bodywork.h"

#include <algorithm>
#include <cmath>

namespace cityscape::bodywork {

Line::Line(std::initializer_list<std::pair<float, float>> points) {
    for (const auto& p : points) { z_.push_back(p.first); v_.push_back(p.second); }
    const size_t n = z_.size(); m_.assign(n, 0.0f); std::vector<float> d(n, 0.0f);
    for (size_t i = 0; i + 1 < n; ++i) d[i] = (v_[i + 1] - v_[i]) / std::max(1e-5f, z_[i + 1] - z_[i]);
    for (size_t i = 1; i + 1 < n; ++i) if (d[i - 1] * d[i] > 0.0f) { const float a = z_[i] - z_[i - 1], b = z_[i + 1] - z_[i], w0 = 2 * b + a, w1 = b + 2 * a; m_[i] = (w0 + w1) / (w0 / d[i - 1] + w1 / d[i]); }
    if (n > 1) { m_[0] = d[0]; m_[n - 1] = d[n - 2]; }
}

float Line::at(float z) const {
    if (z_.empty()) return 0.0f; if (z <= z_.front()) return v_.front(); if (z >= z_.back()) return v_.back();
    const size_t i = size_t(std::upper_bound(z_.begin(), z_.end(), z) - z_.begin()) - 1; const float h = z_[i + 1] - z_[i], t = (z - z_[i]) / h, t2 = t * t, t3 = t2 * t;
    return v_[i] * (2 * t3 - 3 * t2 + 1) + m_[i] * h * (t3 - 2 * t2 + t) + v_[i + 1] * (3 * t2 - 2 * t3) + m_[i + 1] * h * (t3 - t2);
}

Body::Body(MeshBuilder& mb, Shape s, int detail) : mb_(mb), s_(std::move(s)), detail_(detail) {}

Vec3 Body::on(float z, float u, float out) const {
    const auto flat = [&](float zz, float v) {
        const float W = s_.half.at(zz), S = s_.sill.at(zz), T = s_.top.at(zz), B = std::min(T - 0.01f, s_.belt.at(zz)), R = W * s_.rail.at(zz), g = T - B, d = std::min(s_.drop, g * 0.42f);
        // From the sill, out over the wheels, in at the shoulder, up the glass and over.
        const float xs[9] = {W * 0.93f, W * 0.985f, W, W * 0.985f, W * 0.955f, lerpf(W * 0.93f, R, 0.12f), R, R * 0.80f, 0.0f};
        const float ys[9] = {S, S + (B - S) * 0.16f, lerpf(S, B, 0.55f), lerpf(S, B, 0.86f), B, B + (g - d) * 0.10f, T - d, T - d * 0.32f, T};
        const float bx[9] = {W * 0.985f, W, W, W, W, lerpf(W, R, 0.2f), R, R * 0.90f, 0.0f};
        const float by[9] = {S, S + (B - S) * 0.16f, lerpf(S, B, 0.55f), lerpf(S, B, 0.86f), B, B + (g - d) * 0.10f, T - d, T - d * 0.24f, T};
        static const float at[9] = {0.0f, 0.08f, 0.26f, 0.40f, 0.50f, 0.56f, 0.80f, 0.88f, 1.0f};
        const float *X = s_.box ? bx : xs, *Y = s_.box ? by : ys; v = clampf(v, 0.0f, 1.0f); int i = 0; while (i < 7 && v > at[i + 1]) ++i;
        const float h = at[i + 1] - at[i], t = (v - at[i]) / h, t2 = t * t, t3 = t2 * t;
        const auto curve = [&](const float* a) {
            const auto slope = [&](int k) { if (k == 0) return (a[1] - a[0]) / (at[1] - at[0]); if (k == 8) return a == X ? (a[8] - a[7]) / (at[8] - at[7]) : 0.0f; const float p = (a[k] - a[k - 1]) / (at[k] - at[k - 1]), q = (a[k + 1] - a[k]) / (at[k + 1] - at[k]); return p * q <= 0.0f ? 0.0f : 2 * p * q / (p + q); };
            return a[i] * (2 * t3 - 3 * t2 + 1) + slope(i) * h * (t3 - 2 * t2 + t) + a[i + 1] * (3 * t2 - 2 * t3) + slope(i + 1) * h * (t3 - t2);
        };
        Vec3 p{curve(X), curve(Y), zz};
        for (const Arch& w : s_.arches) if (const float dz = std::fabs(zz - w.z); dz < w.r) p.y = std::max(p.y, std::min(T - 0.01f, w.y + std::sqrt(w.r * w.r - dz * dz)));
        if (s_.lean > 0.0f) p.z -= s_.lean * std::max(0.0f, p.y - 1.0f) * smoothstepf(front() - 1.2f, front(), zz);
        return p;
    };
    const float v = 1.0f - std::min(1.0f, std::fabs(u)); Vec3 p = flat(z, v);
    if (out != 0.0f) {
        const float e = 0.012f, z0 = std::max(back(), z - e), z1 = std::min(front(), z + e), v0 = std::max(0.0f, v - e), v1 = std::min(1.0f, v + e);
        Vec3 n = cross(flat(z, v1) - flat(z, v0), flat(z1, v) - flat(z0, v)); if (n.length() > 1e-9f) { n = n.normalised(); if (n.x < 0 && v < 0.9f) n = n * -1.0f; if (v >= 0.9f && n.y < 0) n = n * -1.0f; p += n * out; }
    }
    if (u < 0.0f) p.x = -p.x; return p;
}

float Body::up(float z, float height) const {
    float lo = 0.0f, hi = 1.0f; for (int i = 0; i < 18; ++i) { const float m = (lo + hi) * 0.5f; (on(z, 1.0f - m).y < height ? lo : hi) = m; } return 1.0f - (lo + hi) * 0.5f;
}

void Body::sheet(const std::vector<Vec3>& p, const std::vector<Vec3>& n, int columns, const Color& c, bool flip) const {
    if (!flip) { mb_.addGrid(p, n, std::vector<Color>(p.size(), c), columns); return; }
    std::vector<Vec3> q(p.size()), m(n.size()); const size_t rows = p.size() / size_t(columns);
    for (size_t r = 0; r < rows; ++r) for (size_t k = 0; k < size_t(columns); ++k) { q[r * size_t(columns) + k] = p[r * size_t(columns) + size_t(columns) - 1 - k]; m[r * size_t(columns) + k] = n[r * size_t(columns) + size_t(columns) - 1 - k]; }
    mb_.addGrid(q, m, std::vector<Color>(q.size(), c), columns);
}

void Body::skin(const Color& c) {
    // Places along it: evenly, closer together at the ends, and round every wheel opening.
    std::vector<float> z; const float a = back(), b = front(), step = detail_ ? 0.16f : 0.46f; const int n = int((b - a) / step) + 1;
    for (int i = 0; i <= n; ++i) z.push_back(lerpf(a, b, float(i) / float(n)));
    for (float e : {0.02f, 0.05f, 0.09f}) { z.push_back(a + e); z.push_back(b - e); }
    for (const Arch& w : s_.arches) { const int k = detail_ ? 14 : 6; for (int i = 0; i <= k; ++i) z.push_back(w.z + w.r * 0.9995f * std::cos(kPi * float(i) / float(k))); z.push_back(w.z - w.r - 0.002f); z.push_back(w.z + w.r + 0.002f); }
    std::sort(z.begin(), z.end()); z.erase(std::unique(z.begin(), z.end(), [](float p, float q) { return q - p < 0.0008f; }), z.end()); z.erase(std::remove_if(z.begin(), z.end(), [&](float p) { return p < a || p > b; }), z.end());
    static const float fine[] = {0.0f, 0.04f, 0.08f, 0.17f, 0.26f, 0.33f, 0.40f, 0.45f, 0.50f, 0.56f, 0.68f, 0.76f, 0.80f, 0.84f, 0.88f, 0.94f, 1.0f}, coarse[] = {0.0f, 0.08f, 0.26f, 0.42f, 0.50f, 0.58f, 0.80f, 0.90f, 1.0f};
    const float* v = detail_ ? fine : coarse; const int half = detail_ ? 17 : 9, cols = half * 2 - 1;
    std::vector<Vec3> p, m; p.reserve(z.size() * size_t(cols)); m.reserve(p.capacity());
    for (float at : z) for (int k = 0; k < cols; ++k) {
        const float u = k < half ? v[k] - 1.0f : 1.0f - v[cols - 1 - k]; const Vec3 here = on(at, u), out = on(at, u, 0.01f) - here; p.push_back(here); m.push_back(out.length() > 1e-6f ? out.normalised() : Vec3{0, 1, 0});
    }
    sheet(p, m, cols, c, false);
    // Kept, so that glass, lamps and lines can be cut out of the very same facets and never sink into them.
    faces_.clear(); const size_t C = size_t(cols), R = z.size(); const auto corner = [&](size_t r, size_t k) { return Corner{p[r * C + k], m[r * C + k], z[r], int(k) < half ? v[k] - 1.0f : 1.0f - v[C - 1 - k]}; };
    for (size_t r = 0; r + 1 < R; ++r) for (size_t k = 0; k + 1 < C; ++k) { const Corner A = corner(r, k), B = corner(r + 1, k), D = corner(r + 1, k + 1), E = corner(r, k + 1); faces_.push_back({A, B, D}); faces_.push_back({A, D, E}); }
    // Closed off at both ends, rounding into the sides.
    for (int e = 0; e < 2; ++e) {
        const float at = e ? b : a; const Vec3 axis{0, 0, e ? 1.0f : -1.0f}, mid{0, (s_.sill.at(at) + s_.top.at(at)) * 0.5f, on(at, up(at, (s_.sill.at(at) + s_.top.at(at)) * 0.5f)).z}; const size_t row = e ? R - 1 : 0;
        const auto outer = [&](int k) { return Corner{p[row * C + size_t(k)], (m[row * C + size_t(k)] + axis * 0.8f).normalised(), 0, 0}; }; const auto inner = [&](int k) { Corner q = outer(k); q.p = mid + (q.p - mid) * 0.72f; q.n = axis; return q; };
        for (int k = 0; k < cols; ++k) {
            const int j = (k + 1) % cols; const Corner q = outer(k), r = outer(j), t = inner(j), w = inner(k); const Corner o{mid, axis, 0, 0};
            if (e) { cut({r, q, w}, c); cut({r, w, t}, c); cut({t, w, o}, c); } else { cut({q, r, t}, c); cut({q, t, w}, c); cut({w, t, o}, c); }
        }
    }
}

void Body::cut(const std::vector<Corner>& q, const Color& c, float out) const {
    if (q.size() < 3) return; std::vector<Vec3> p(4), n(4);
    for (size_t i = 1; i + 1 < q.size(); i += 2) {
        const Corner &A = q[0], &B = q[i], &D = q[i + 1], &E = i + 2 < q.size() ? q[i + 2] : q[i + 1];
        // A grid of one: its quad runs a, b, d, e.
        p = {A.p + A.n * out, E.p + E.n * out, B.p + B.n * out, D.p + D.n * out}; n = {A.n, E.n, B.n, D.n}; mb_.addGrid(p, n, std::vector<Color>(4, c), 2);
    }
}

// Keeps what is on the inner side of each edge of a four-cornered outline.
template <class F> static std::vector<Body::Corner> clip(std::vector<Body::Corner> q, const std::array<std::pair<float, float>, 4>& edge, F flat) {
    float area = 0; for (int i = 0; i < 4; ++i) { const auto &a = edge[size_t(i)], &b = edge[size_t((i + 1) % 4)]; area += a.first * b.second - b.first * a.second; } const float w = area < 0 ? -1.0f : 1.0f;
    for (int i = 0; i < 4 && !q.empty(); ++i) {
        const auto &a = edge[size_t(i)], &b = edge[size_t((i + 1) % 4)]; const auto in = [&](const Body::Corner& c) { const std::pair<float, float> f = flat(c); return w * ((b.first - a.first) * (f.second - a.second) - (b.second - a.second) * (f.first - a.first)); };
        std::vector<Body::Corner> r; for (size_t k = 0; k < q.size(); ++k) { const Body::Corner &c = q[k], &d = q[(k + 1) % q.size()]; const float x = in(c), y = in(d); if (x >= 0) r.push_back(c); if ((x < 0) != (y < 0)) { const float t = x / (x - y); r.push_back({c.p + (d.p - c.p) * t, (c.n + (d.n - c.n) * t).normalised(), lerpf(c.z, d.z, t), lerpf(c.u, d.u, t)}); } } q = std::move(r);
    }
    return q;
}

void Body::side(const At& a, const At& b, const At& c, const At& d, const Color& colour, float out, int) const {
    const std::array<std::pair<float, float>, 4> edge{{{a.z, a.y}, {b.z, b.y}, {c.z, c.y}, {d.z, d.y}}}; const float z0 = std::min({a.z, b.z, c.z, d.z}), z1 = std::max({a.z, b.z, c.z, d.z}), y0 = std::min({a.y, b.y, c.y, d.y}), y1 = std::max({a.y, b.y, c.y, d.y});
    for (const auto& f : faces_) {
        if (std::min({f[0].p.z, f[1].p.z, f[2].p.z}) > z1 || std::max({f[0].p.z, f[1].p.z, f[2].p.z}) < z0 || std::min({f[0].p.y, f[1].p.y, f[2].p.y}) > y1 || std::max({f[0].p.y, f[1].p.y, f[2].p.y}) < y0) continue;
        if (std::fabs(f[0].n.x + f[1].n.x + f[2].n.x) < 0.30f) continue;
        cut(clip({f[0], f[1], f[2]}, edge, [](const Corner& q) { return std::pair<float, float>{q.p.z, q.p.y}; }), colour, out);
    }
}

void Body::over(float z0, float z1, float u0, float u1, const Color& colour, float out, int) const {
    const std::array<std::pair<float, float>, 4> edge{{{z0, -u0}, {z1, -u1}, {z1, u1}, {z0, u0}}}; const float lo = std::min(z0, z1), hi = std::max(z0, z1);
    for (const auto& f : faces_) { if (std::min({f[0].z, f[1].z, f[2].z}) > hi || std::max({f[0].z, f[1].z, f[2].z}) < lo) continue; cut(clip({f[0], f[1], f[2]}, edge, [](const Corner& q) { return std::pair<float, float>{q.z, q.u}; }), colour, out); }
}

void Body::seam(float z0, float y0, float z1, float y1, const Color& c, float wide) const { side({z0 - wide * 0.5f, y0}, {z0 + wide * 0.5f, y0}, {z1 + wide * 0.5f, y1}, {z1 - wide * 0.5f, y1}, c, 0.006f, 1); }

void spin(MeshBuilder& mb, const Vec3& hub, const std::vector<Vec2>& ring, int sides, const Color& c, bool flip) {
    const float e = flip ? -1.0f : 1.0f; std::vector<Vec3> p, n; const int cols = int(ring.size());
    for (int i = 0; i <= sides; ++i) {
        const float a = float(i) / float(sides) * kTwoPi, y = std::sin(a), z = std::cos(a);
        for (int k = 0; k < cols; ++k) {
            const Vec2 &q = ring[size_t(k)], &f = ring[size_t(std::max(0, k - 1))], &g = ring[size_t(std::min(cols - 1, k + 1))]; const float dx = g.x - f.x, dr = g.y - f.y, l = std::max(1e-6f, std::hypot(dx, dr));
            p.push_back(hub + Vec3{q.x * e, q.y * y, q.y * z}); n.push_back({dr / l * e, -dx / l * y, -dx / l * z});
        }
    }
    if (flip) for (int i = 0; i <= sides; ++i) { std::reverse(p.begin() + i * cols, p.begin() + (i + 1) * cols); std::reverse(n.begin() + i * cols, n.begin() + (i + 1) * cols); }
    mb.addGrid(p, n, std::vector<Color>(p.size(), c), cols);
}

} // namespace cityscape::bodywork
