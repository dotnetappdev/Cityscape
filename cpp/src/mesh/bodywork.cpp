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
    const auto flat = [&](float zz, float v, bool open = true) {
        const float W = s_.half.at(zz), S = s_.sill.at(zz), T = s_.top.at(zz), B = std::min(T - 0.01f, s_.belt.at(zz)), R = W * s_.rail.at(zz), g = T - B, d = std::min(s_.drop, g * 0.42f);
        // From the sill, out over the wheels, in at the shoulder, up the glass and over.
        const float xs[9] = {W * 0.895f, W * 0.968f, W, W * 0.982f, W * 0.935f, lerpf(W * 0.905f, R, 0.14f), R, R * 0.79f, 0.0f};
        const float ys[9] = {S, S + (B - S) * 0.16f, lerpf(S, B, 0.55f), lerpf(S, B, 0.86f), B, B + (g - d) * 0.10f, T - d, T - d * 0.36f, T};
        const float bx[9] = {W * 0.985f, W, W, W, W, lerpf(W, R, 0.2f), R, R * 0.90f, 0.0f};
        const float by[9] = {S, S + (B - S) * 0.16f, lerpf(S, B, 0.55f), lerpf(S, B, 0.86f), B, B + (g - d) * 0.10f, T - d, T - d * 0.24f, T};
        static const float at[9] = {0.0f, 0.08f, 0.26f, 0.40f, 0.50f, 0.56f, 0.80f, 0.88f, 1.0f};
        const float *X = s_.box ? bx : xs, *Y = s_.box ? by : ys; v = clampf(v, 0.0f, 1.0f); const auto place = [&](float v) { int i = 0; while (i < 7 && v > at[i + 1]) ++i;
        const float h = at[i + 1] - at[i], t = (v - at[i]) / h, t2 = t * t, t3 = t2 * t;
        const auto curve = [&](const float* a) {
            const auto slope = [&](int k) { if (k == 0) return (a[1] - a[0]) / (at[1] - at[0]); if (k == 8) return a == X ? (a[8] - a[7]) / (at[8] - at[7]) : 0.0f; const float p = (a[k] - a[k - 1]) / (at[k] - at[k - 1]), q = (a[k + 1] - a[k]) / (at[k + 1] - at[k]); return p * q <= 0.0f ? 0.0f : 2 * p * q / (p + q); };
            return a[i] * (2 * t3 - 3 * t2 + 1) + slope(i) * h * (t3 - 2 * t2 + t) + a[i + 1] * (3 * t2 - 2 * t3) + slope(i + 1) * h * (t3 - t2);
        };
        return Vec3{curve(X), curve(Y), zz}; };
        Vec3 p = place(v);
        // Over a wheel the skin starts at the edge of the opening, wherever it has got to by there.
        if (open) for (const Arch& w : s_.arches) if (const float dz = std::fabs(zz - w.z); dz < w.r) if (const float edge = std::min(T - 0.01f, w.y + std::sqrt(w.r * w.r - dz * dz)); p.y < edge) { float lo = v, hi = 1.0f; for (int k = 0; k < 16; ++k) { const float m = (lo + hi) * 0.5f; (place(m).y < edge ? lo : hi) = m; } p = place(hi); p.y = edge; }
        if (s_.lean > 0.0f) p.z -= s_.lean * std::max(0.0f, p.y - 1.0f) * smoothstepf(front() - 1.2f, front(), zz);
        return p;
    };
    const float v = 1.0f - std::min(1.0f, std::fabs(u)); Vec3 p = flat(z, v);
    if (out != 0.0f) {
        const float e = 0.012f, z0 = std::max(back(), z - e), z1 = std::min(front(), z + e), v0 = std::max(0.0f, v - e), v1 = std::min(1.0f, v + e);
        Vec3 n = cross(flat(z, v1, false) - flat(z, v0, false), flat(z1, v, false) - flat(z0, v, false)); if (n.length() > 1e-9f) { n = n.normalised(); if (n.x < 0 && v < 0.9f) n = n * -1.0f; if (v >= 0.9f && n.y < 0) n = n * -1.0f; p += n * out; }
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
    std::vector<float> z; const float a = back(), b = front(), step = detail_ ? 0.13f : 0.30f; const int n = int((b - a) / step) + 1;
    for (int i = 0; i <= n; ++i) z.push_back(lerpf(a, b, float(i) / float(n)));
    for (float e : {0.02f, 0.05f, 0.09f, 0.15f, 0.22f}) { z.push_back(a + e); z.push_back(b - e); }
    for (const Arch& w : s_.arches) { const int k = detail_ ? 16 : 10; for (int i = 0; i <= k; ++i) z.push_back(w.z + w.r * 0.9995f * std::cos(kPi * float(i) / float(k))); z.push_back(w.z - w.r - 0.002f); z.push_back(w.z + w.r + 0.002f); }
    std::sort(z.begin(), z.end()); z.erase(std::unique(z.begin(), z.end(), [](float p, float q) { return q - p < 0.0008f; }), z.end()); z.erase(std::remove_if(z.begin(), z.end(), [&](float p) { return p < a || p > b; }), z.end());
    static const float fine[] = {0.0f, 0.04f, 0.08f, 0.17f, 0.26f, 0.33f, 0.40f, 0.45f, 0.50f, 0.56f, 0.68f, 0.76f, 0.80f, 0.84f, 0.88f, 0.94f, 1.0f}, coarse[] = {0.0f, 0.08f, 0.26f, 0.40f, 0.48f, 0.54f, 0.68f, 0.79f, 0.84f, 0.91f, 1.0f};
    const float* v = detail_ ? fine : coarse; const int half = detail_ ? 17 : 11, cols = half * 2 - 1;
    std::vector<Vec3> p, m; p.reserve(z.size() * size_t(cols)); m.reserve(p.capacity());
    for (float at : z) for (int k = 0; k < cols; ++k) {
        const float u = k < half ? v[k] - 1.0f : 1.0f - v[cols - 1 - k]; const Vec3 here = on(at, u), out = on(at, u, 0.01f) - here; p.push_back(here); m.push_back(out.length() > 1e-6f ? out.normalised() : Vec3{0, 1, 0});
    }
    sheet(p, m, cols, c, false);
    // Kept, so that glass, lamps and lines can be cut out of the very same facets and never sink into them.
    faces_.clear(); ends_[0].clear(); ends_[1].clear(); const size_t C = size_t(cols), R = z.size(); const auto corner = [&](size_t r, size_t k) { return Corner{p[r * C + k], m[r * C + k], z[r], int(k) < half ? v[k] - 1.0f : 1.0f - v[C - 1 - k]}; };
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

float Body::edge(float x, float y, bool nose) const {
    if (!faces_.empty()) {
        // Straight in from ahead (or behind) to whichever facet of the skin is met first.
        const float s = nose ? 1.0f : -1.0f; if (ends_[nose].empty()) for (const auto& f : faces_) if (std::max({f[0].p.z * s, f[1].p.z * s, f[2].p.z * s}) > (nose ? front() : -back()) - 1.3f && std::max({f[0].p.x, f[1].p.x, f[2].p.x}) >= 0.0f) ends_[nose].push_back({f[0].p, f[1].p, f[2].p});
        float best = -1e9f; const float X = std::fabs(x); for (const auto& f : ends_[nose]) {
            const Vec3 &p = f[0], &q = f[1], &r = f[2]; if (X < std::min({p.x, q.x, r.x}) || X > std::max({p.x, q.x, r.x}) || y < std::min({p.y, q.y, r.y}) || y > std::max({p.y, q.y, r.y})) continue;
            const float d = (q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y); if (std::fabs(d) < 1e-9f) continue; const float a = ((X - p.x) * (r.y - p.y) - (r.x - p.x) * (y - p.y)) / d, c = ((q.x - p.x) * (y - p.y) - (X - p.x) * (q.y - p.y)) / d; if (a < -0.001f || c < -0.001f || a + c > 1.001f) continue;
            best = std::max(best, s * (p.z + (q.z - p.z) * a + (r.z - p.z) * c));
        }
        if (X < s_.half.at(nose ? front() : back()) * 0.98f && y < s_.top.at(nose ? front() : back())) best = nose ? front() : -back();
        if (best > -1e8f) return best * s;
    }
    const float end = nose ? front() : back(), far = nose ? end - 1.25f : end + 1.25f; x = std::fabs(x); const auto reach = [&](auto fits) { if (fits(end)) return end; float in = far, out = end; for (int i = 0; i < 14; ++i) { const float m = (in + out) * 0.5f; (fits(m) ? in : out) = m; } return in; };
    const float a = reach([&](float z) { const float S = s_.sill.at(z), B = std::max(S + 0.05f, s_.belt.at(z)), t = clampf((y - S) / (B - S), 0.0f, 1.0f); return s_.half.at(z) * (0.90f + 0.10f * std::sin(std::min(1.0f, t * 1.5f) * 1.5708f) - 0.05f * std::max(0.0f, t - 0.7f) / 0.3f) >= x; }), c = reach([&](float z) { return s_.top.at(z) >= y; });
    return nose ? std::min(a, c) : std::max(a, c);
}

void Body::face(bool nose, float x0, float lo0, float hi0, float x1, float lo1, float hi1, const Color& c, float out, int columns) const {
    const float e = nose ? 1.0f : -1.0f; if (!detail_) columns = std::max(3, columns / 2), out += 0.008f; else columns = std::max(columns, int(std::fabs(x1 - x0) / 0.032f) + 1); std::vector<Vec3> p, n;
    // How far out the skin goes at a height, so that a piece stops at the corner and does not hang off it.
    edge(0, 1, nose); const auto widest = [&](float y) { float w = 0; for (const auto& f : ends_[nose]) for (int i = 0; i < 3; ++i) { const Vec3 &a = f[size_t(i)], &c = f[size_t((i + 1) % 3)]; if ((a.y - y) * (c.y - y) <= 0 && std::fabs(a.y - c.y) > 1e-6f) w = std::max(w, lerpf(a.x, c.x, (y - a.y) / (c.y - a.y))); } return w > 0 ? w - 0.006f : 1e9f; };
    for (int i = 0; i <= columns; ++i) {
        const float t = 1.0f - std::pow(1.0f - float(i) / float(columns), 1.35f), wide = lerpf(x0, x1, t), d = 0.022f;
        for (int k = 0; k < 3; ++k) { const float y = lerpf(lerpf(lo0, lo1, t), lerpf(hi0, hi1, t), float(k) * 0.5f), x = std::min(wide, widest(y)), z = edge(x, y, nose), sx = x + d > widest(y) ? (z - edge(x - d, y, nose)) / d : (edge(x + d, y, nose) - edge(x - d, y, nose)) / (2 * d), sy = (edge(x, y + d, nose) - edge(x, y - d, nose)) / (2 * d); const Vec3 m = Vec3{-sx * e, -sy * e, 1.0f}.normalised(); const Vec3 q{m.x, m.y, m.z * e}; p.push_back(Vec3{x, y, z} + q * out); n.push_back(q); }
    }
    for (float s : {1.0f, -1.0f}) {
        std::vector<Vec3> q = p, m = n; if (s < 0) { for (Vec3& v : q) v.x = -v.x; for (Vec3& v : m) v.x = -v.x; }
        // A quad of a grid runs up its columns; turned so that it looks outward.
        if ((s > 0) != nose) for (size_t i = 0; i < q.size(); i += 3) { std::swap(q[i], q[i + 2]); std::swap(m[i], m[i + 2]); }
        mb_.addGrid(q, m, std::vector<Color>(q.size(), c), 3);
    }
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
