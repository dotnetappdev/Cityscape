#include "mesh/lettering.h"
#include "ui/ui_font_data.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace cityscape::lettering {
namespace {
struct P { float x, y; };
struct Letter { std::vector<std::array<P, 3>> face; std::vector<std::array<P, 2>> edge; float wide = 0; };
float field(int x, int y) { if (x < 0 || y < 0 || x >= uifont::kWidth || y >= uifont::kHeight) return 0; const char h = uifont::kPixels[size_t(y) * uifont::kWidth + size_t(x)]; return float(h <= '9' ? h - '0' : h - 'a' + 10) / 15.0f; }

// Traces the outline out of the distance field, a square at a time.
const Letter& letter(char c) {
    static std::unordered_map<char, Letter> known; if (const auto it = known.find(c); it != known.end()) return it->second;
    Letter l; if (c < 32 || c > 126) c = '?'; const uifont::Glyph& g = uifont::kGlyphs[c - 32]; constexpr float kCap = 0.727f * float(uifont::kEm); const float base = float(uifont::kPad) + uifont::kAscent; l.wide = g.advance / kCap;
    const auto to = [&](float x, float y) { return P{(x - float(uifont::kPad)) / kCap, (base - y) / kCap}; };
    for (int y = 0; y + 1 < uifont::kCell; ++y) {
        int run = -1; const auto flush = [&](int end) { if (run < 0) return; const P a = to(float(run), float(y + 1)), b = to(float(end), float(y + 1)), d = to(float(end), float(y)), e = to(float(run), float(y)); l.face.push_back({a, b, d}); l.face.push_back({a, d, e}); run = -1; };
        for (int x = 0; x + 1 < g.w; ++x) {
            const float v[4] = {field(g.x + x, g.y + y) - 0.5f, field(g.x + x + 1, g.y + y) - 0.5f, field(g.x + x + 1, g.y + y + 1) - 0.5f, field(g.x + x, g.y + y + 1) - 0.5f}; const P q[4] = {{float(x), float(y)}, {float(x + 1), float(y)}, {float(x + 1), float(y + 1)}, {float(x), float(y + 1)}};
            int in = 0; for (float s : v) in += s > 0; if (in == 4) { if (run < 0) run = x; continue; } flush(x); if (!in) continue;
            std::vector<P> poly; std::vector<P> cut; for (int k = 0; k < 4; ++k) { const int n = (k + 1) % 4; if (v[k] > 0) poly.push_back(q[k]); if ((v[k] > 0) != (v[n] > 0)) { const float u = v[k] / (v[k] - v[n]); const P m{q[k].x + (q[n].x - q[k].x) * u, q[k].y + (q[n].y - q[k].y) * u}; poly.push_back(m); cut.push_back(m); if (cut.size() == 2 && v[k] <= 0) std::swap(cut[0], cut[1]); } }
            for (size_t k = 2; k < poly.size(); ++k) l.face.push_back({to(poly[0].x, poly[0].y), to(poly[k].x, poly[k].y), to(poly[k - 1].x, poly[k - 1].y)});
            for (size_t k = 0; k + 1 < cut.size(); k += 2) l.edge.push_back({to(cut[k].x, cut[k].y), to(cut[k + 1].x, cut[k + 1].y)});
        }
        flush(g.w - 1);
    }
    return known[c] = std::move(l);
}
}

void write(MeshBuilder& mb, const std::string& text, float height, float room, const Color& c, const std::function<Vec3(float, float, bool)>& at, bool sides) {
    float wide = 0; for (char q : text) wide += letter(q).wide; if (wide <= 0) return; const float gap = 0.045f; wide += gap * float(text.size() - 1);
    // Condensed a little before it is made any smaller.
    const float fit = room > 0 ? std::min(1.0f, room / (wide * height)) : 1.0f, sx = height * std::max(fit, fit / std::max(fit, 0.80f)) * (fit < 0.80f ? fit : 1.0f) , sy = height * (fit < 0.80f ? fit / 0.80f : 1.0f), across = fit < 0.80f ? height * fit : std::min(sx, height * fit);
    const Vec3 o = at(0, 0, true), out = o - at(0, 0, false), n = cross(at(1, 0, true) - o, at(0, 1, true) - o); const bool turned = dot(n, out) < 0; float x = -wide * 0.5f;
    for (char q : text) {
        const Letter& l = letter(q); const auto put = [&](const P& p, bool front) { return at((x + p.x) * across, (p.y - 0.5f) * sy, front); };
        for (const auto& t : l.face) { const Vec3 a = put(t[0], true), b = put(t[1], true), d = put(t[2], true); if (turned) mb.addTriangle(a, d, b, c); else mb.addTriangle(a, b, d, c); }
        if (sides) for (const auto& e : l.edge) { const Vec3 a = put(e[0], true), b = put(e[1], true), d = put(e[1], false), f = put(e[0], false); mb.addQuad(a, b, d, f, c); mb.addQuad(b, a, f, d, c); }
        x += l.wide + gap;
    }
}

} // namespace cityscape::lettering
