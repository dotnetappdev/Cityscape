#include "agents/building_sites.h"
#include "mesh/building_mesh.h"
#include "mesh/citizen_mesh.h"
#include "render/quality.h"
#include "sim/construction.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace cityscape {
namespace {

constexpr int kLooks = 8, kSteps = 36;
constexpr float kStorey = 0.36f;                 // three metres and a bit
constexpr float kDug = 0.14f, kPoured = 0.24f, kTopped = 0.80f;
float hash(int a, int b) { const float v = std::sin(float(a) * 12.9898f + float(b) * 78.233f) * 43758.5453f; return v - std::floor(v); }
Mat4 onPlot(const BuildingInstance& b, const Vec3& local, float turn) {
    return Mat4::translation(b.worldCentre) * Mat4::rotationY(float(b.rotation) * 90.0f * kDeg2Rad) * Mat4::translation(local) * Mat4::rotationY(turn * kDeg2Rad);
}
bool living(const Surface& s) { return s.material == surfaces::Leaves.material || s.material == surfaces::LeafCardTex || s.material == surfaces::NeedleCardTex || s.material == surfaces::Ground.material || (s.roughness == surfaces::Foliage.roughness && s.specular == surfaces::Foliage.specular && s.material == 0); }

// The line round the outside of a set of points, anticlockwise.
std::vector<Vec3> around(std::vector<Vec3> p) {
    for (Vec3& q : p) q.y = 0.0f;
    std::sort(p.begin(), p.end(), [](const Vec3& a, const Vec3& b) { return a.x != b.x ? a.x < b.x : a.z < b.z; });
    if (p.size() < 3) return {}; std::vector<Vec3> h(p.size() * 2); size_t k = 0; const auto turn = [](const Vec3& o, const Vec3& a, const Vec3& b) { return (a.x - o.x) * (b.z - o.z) - (a.z - o.z) * (b.x - o.x); };
    for (const Vec3& q : p) { while (k >= 2 && turn(h[k - 2], h[k - 1], q) <= 1e-5f) --k; h[k++] = q; }
    for (size_t i = p.size() - 1, t = k + 1; i-- > 0;) { while (k >= t && turn(h[k - 2], h[k - 1], p[i]) <= 1e-5f) --k; h[k++] = p[i]; }
    h.resize(k > 1 ? k - 1 : 0); return h;
}
std::vector<Vec3> grown(const std::vector<Vec3>& p, float by) {
    if (p.empty()) return p; Vec3 m{}; for (const Vec3& q : p) m += q; m = m / float(p.size()); std::vector<Vec3> out;
    const size_t n = p.size(); for (size_t i = 0; i < n; ++i) {
        const Vec3 a = (p[i] - p[(i + n - 1) % n]).normalised(), b = (p[(i + 1) % n] - p[i]).normalised(); Vec3 o{a.z + b.z, 0, -(a.x + b.x)}; o = o.normalised(); if (dot(o, p[i] - m) < 0) o = o * -1.0f;
        const float c = std::max(0.5f, std::fabs(o.x * a.z - o.z * a.x)); out.push_back(p[i] + o * (by / c));
    }
    return out;
}
bool within(const std::vector<Vec3>& p, float x, float z) { for (size_t i = 0; i < p.size(); ++i) { const Vec3 &a = p[i], &b = p[(i + 1) % p.size()]; if ((b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x) < 0) return false; } return p.size() > 2; }

const Color kYellow = palette::hex("E2A81C"), kSteel = palette::hex("8C9398"), kConcrete = palette::hex("B4B1A9"), kPlank = palette::hex("B08A55"), kDirt = palette::hex("6E5638");

void bar(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c) {
    const Vec3 d = b - a; const float l = d.length(); if (l < 1e-4f) return; mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / l, -1.0f, 1.0f)) * kRad2Deg); mb.addBox({0, l * 0.5f, 0}, {r * 2, l, r * 2}, c); mb.popMatrix();
}
// A run of open steelwork, `w` across: four rails and the zigzag between them.
void lattice(MeshBuilder& mb, const Vec3& a, const Vec3& b, float w, const Color& c) {
    const Vec3 d = (b - a).normalised(), u = std::fabs(d.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, s = cross(d, u).normalised(); const Vec3 off[4] = {u * w + s * w, u * w - s * w, u * -w - s * w, u * -w + s * w};
    for (const Vec3& o : off) bar(mb, a + o * 0.5f, b + o * 0.5f, 0.006f, c); const float l = (b - a).length(); const int n = std::max(1, int(l / (w * 1.5f)));
    for (int i = 0; i < n; ++i) for (int k = 0; k < 4; ++k) { const Vec3 p = a + d * (l * float(i) / float(n)), q = a + d * (l * float(i + 1) / float(n)); const int j = (k + 1) & 3; if ((i + k) & 1) bar(mb, p + off[k] * 0.5f, q + off[j] * 0.5f, 0.0035f, c); else bar(mb, p + off[j] * 0.5f, q + off[k] * 0.5f, 0.0035f, c); }
}

void digger(MeshBuilder& mb, bool dug) {
    const Color dark = palette::hex("24272A"); mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.12f, -0.02f}, {0.26f, 0.09f, 0.30f}, kYellow); mb.addBox({0.02f, 0.18f, -0.13f}, {0.22f, 0.06f, 0.09f}, kYellow); mb.addBox({-0.07f, 0.215f, 0.06f}, {0.11f, 0.12f, 0.14f}, kYellow); mb.popSurface();
    mb.pushSurface(surfaces::Glass); mb.addBox({-0.07f, 0.22f, 0.065f}, {0.114f, 0.085f, 0.135f}, palette::hex("4B5C66")); mb.popSurface();
    // Boom, stick and bucket: reaching down into the hole, or tucked up full.
    const Vec3 root{0.05f, 0.13f, 0.10f}, elbow = dug ? Vec3{0.05f, 0.42f, 0.36f} : Vec3{0.05f, 0.36f, 0.44f}, wrist = dug ? Vec3{0.05f, 0.22f, 0.44f} : Vec3{0.05f, 0.05f, 0.62f};
    mb.pushSurface(surfaces::Paint); bar(mb, root, elbow, 0.021f, kYellow); bar(mb, elbow, wrist, 0.016f, kYellow); mb.popSurface(); mb.pushSurface(surfaces::Chrome); bar(mb, root + Vec3{0, 0.02f, 0.05f}, (root + elbow) * 0.5f + Vec3{0, 0.035f, 0.02f}, 0.007f, kSteel); mb.popSurface();
    mb.addBox(wrist + (dug ? Vec3{0, -0.03f, -0.03f} : Vec3{0, -0.03f, -0.01f}), {0.09f, 0.07f, 0.07f}, dark); mb.addBox(wrist + (dug ? Vec3{0, 0.012f, -0.03f} : Vec3{0, -0.062f, -0.01f}), {0.075f, 0.02f, 0.055f}, kDirt);
}

} // namespace

int BuildingSites::person(int look, int pose, int detail) {
    const size_t at = size_t((look * citizenmesh::kPoses + pose) * 2 + detail); if (models_.empty()) models_.assign(size_t(kLooks * citizenmesh::kPoses * 2), -1);
    if (models_[at] < 0) models_[at] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, CitizenRole::Worker, 71000 + look * 457, pose, detail); });
    return models_[at];
}

// Draws a site as it stands at its present step.
void BuildingSites::raise(const WorldGrid& grid, const BuildingInstance& b, Site& s, int age) {
    const BuildingDef& def = *b.def; const float hx = float(def.sizeX) * 0.5f - 0.05f, hz = float(def.sizeZ) * 0.5f - 0.05f; const bool old = age < 2, afloat = def.placeOnWater;
    if (s.v.empty()) {
        MeshBuilder whole; buildingmesh::build(whole, def, b.seed); s.v = whole.vertices(); s.i = whole.indices(); s.height = 0; for (const Vertex& q : s.v) if (!living(q.surface)) s.height = std::max(s.height, q.position.y);
        s.height = std::min(s.height, std::max(0.4f, buildingmesh::estimateHeight(def) * 1.25f));
    }
    // Where the walls cross a level.
    const auto outline = [&](float y) {
        std::vector<Vec3> p; for (size_t k = 0; k + 2 < s.i.size(); k += 3) {
            const Vertex* t[3] = {&s.v[s.i[k]], &s.v[s.i[k + 1]], &s.v[s.i[k + 2]]}; if (living(t[0]->surface)) continue;
            for (int e = 0; e < 3; ++e) { const Vec3 &a = t[e]->position, &c = t[(e + 1) % 3]->position; if ((a.y > y) == (c.y > y)) continue; const Vec3 q = a + (c - a) * ((y - a.y) / (c.y - a.y)); if (std::fabs(q.x) < hx - 0.02f && std::fabs(q.z) < hz - 0.02f) p.push_back(q); }
        }
        return around(std::move(p));
    };
    const float p = (float(s.step) + 0.5f) / float(kSteps); const bool building = s.height > 0.42f;
    if (s.wall.empty() && building) { s.wall = outline(std::min(0.30f, s.height * 0.4f)); if (s.wall.size() < 3) s.wall = {{-hx * 0.7f, 0, -hz * 0.7f}, {hx * 0.7f, 0, -hz * 0.7f}, {hx * 0.7f, 0, hz * 0.7f}, {-hx * 0.7f, 0, hz * 0.7f}}; }
    s.tall = building && !old && s.height > 1.7f;
    MeshBuilder mb; const float cut = !building ? (p > 0.6f ? 99.0f : 0.0f) : p < kPoured ? 0.0f : p < kTopped ? std::max(0.10f, s.height * (p - kPoured) / (kTopped - kPoured)) : 99.0f;
    s.top = std::min(cut, s.height); s.deck = 0.0f;

    // The ground: bare earth, and a fence round it with a way in at the front.
    if (!afloat) {
        mb.pushSurface(surfaces::Ground); const Mat4 stand = onPlot(b, {}, 0.0f); const Color earth = p > 0.9f ? palette::hex("7A6C48") : kDirt; const int nx = def.sizeX * 3, nz = def.sizeZ * 3;
        const auto lie = [&](int i, int k) { const Vec3 q{lerpf(-hx, hx, float(i) / float(nx)), 0, lerpf(-hz, hz, float(k) / float(nz))}, w = stand.transformPoint(q); return Vec3{q.x, std::max(0.010f, grid.sampleHeight(w.x, w.z) - b.worldCentre.y + 0.012f), q.z}; };
        for (int i = 0; i < nx; ++i) for (int k = 0; k < nz; ++k) mb.addQuad(lie(i, k), lie(i, k + 1), lie(i + 1, k + 1), lie(i + 1, k), earth); mb.popSurface();
        Rng rng(b.seed ^ 0x5173);
        if (!old) {
            const Color board = palette::hex(b.seed % 3 == 0 ? "2D6AA3" : b.seed % 3 == 1 ? "D8D9D4" : "3C7A4F"); mb.pushSurface(surfaces::Paint);
            const auto run = [&](Vec3 a, Vec3 c) { const float l = (c - a).length(); if (l < 0.05f) return; const Vec3 d = (c - a) / l; const int n = std::max(1, int(l / 0.24f)); for (int i = 0; i < n; ++i) { const Vec3 m = a + d * (l * (float(i) + 0.5f) / float(n)); const bool x = std::fabs(d.x) > 0.5f; const float w = l / float(n) - 0.006f; mb.addBox({m.x, 0.115f, m.z}, x ? Vec3{w, 0.20f, 0.010f} : Vec3{0.010f, 0.20f, w}, board); } };
            const float gate = std::min(0.30f, hx * 0.5f); run({-hx, 0, -hz}, {hx, 0, -hz}); run({-hx, 0, -hz}, {-hx, 0, hz}); run({hx, 0, -hz}, {hx, 0, hz}); run({-hx, 0, hz}, {-gate, 0, hz}); run({gate, 0, hz}, {hx, 0, hz});
            mb.addBox({gate + 0.13f, 0.155f, hz + 0.008f}, {0.16f, 0.10f, 0.006f}, palette::hex("F2C21A")); mb.addBox({gate + 0.13f, 0.17f, hz + 0.012f}, {0.12f, 0.018f, 0.004f}, palette::hex("1E2022")); mb.addBox({gate + 0.13f, 0.14f, hz + 0.012f}, {0.09f, 0.012f, 0.004f}, palette::hex("1E2022")); mb.popSurface();
        }
        // What has been delivered, along the back and in one corner.
        if (p > 0.10f && p < 0.92f) {
            const float x0 = -hx + 0.16f, z0 = -hz + 0.13f; mb.pushSurface(old ? surfaces::Matt : surfaces::Brick);
            if (hx > 0.6f) for (int i = 0; i < (p < 0.6f ? 3 : 1); ++i) mb.addGroundedBox({x0 + float(i) * 0.17f, 0.02f, z0}, {0.12f, 0.09f + 0.03f * float(i % 2), 0.10f}, old ? palette::hex("9B958A") : palette::hex("A04A34"));
            mb.popSurface(); for (int i = 0; i < 5; ++i) mb.addBox({hx - 0.13f, 0.02f + 0.013f * float(i / 2), -hz + 0.30f + 0.022f * float(i % 2)}, {0.018f, 0.012f, 0.34f}, kPlank);
            mb.pushSurface(surfaces::Ground); mb.addCone({hx - 0.15f, 0.008f, hz - 0.17f}, 0.10f, 0.075f, 12, palette::hex("C9AE74")); mb.popSurface();
        }
        if (!old && (hx > 0.9f || hz > 0.9f)) {            // the site hut, and the smallest room
            mb.pushSurface(surfaces::Paint); mb.addGroundedBox({-hx + 0.14f, 0.02f, hz - 0.36f}, {0.20f, 0.23f, 0.46f}, palette::hex("D9DCDA")); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addBox({-hx + 0.242f, 0.15f, hz - 0.46f}, {0.006f, 0.07f, 0.12f}, palette::hex("3B4A55")); mb.popSurface();
            mb.addBox({-hx + 0.242f, 0.11f, hz - 0.26f}, {0.006f, 0.17f, 0.08f}, palette::hex("5C646B")); mb.pushSurface(surfaces::Paint); mb.addGroundedBox({hx - 0.09f, 0.01f, 0.05f}, {0.10f, 0.22f, 0.10f}, palette::hex("2F6FB5")); mb.addGroundedBox({hx - 0.09f, 0.23f, 0.05f}, {0.106f, 0.02f, 0.106f}, palette::hex("E9ECEC")); mb.popSurface();
        }
        if (building && p < kPoured) {
            // Trenches along the lines of the walls, and then concrete.
            const std::vector<Vec3> in = grown(s.wall, 0.01f); const float full = clampf(p / kDug, 0.0f, 1.0f);
            for (size_t i = 0; i < in.size(); ++i) { const Vec3 a = in[i], c = in[(i + 1) % in.size()]; const float l = (c - a).length(); if (l < 0.03f || float(i) / float(in.size()) > full) continue; mb.pushMatrix(); mb.translate((a + c) * 0.5f); mb.rotateY(std::atan2(c.x - a.x, c.z - a.z) * kRad2Deg); mb.pushSurface(p < kDug ? surfaces::Ground : surfaces::Stone); mb.addBox({0, 0.013f, 0}, {0.075f, 0.008f, l + 0.06f}, p < kDug ? palette::hex("33271A") : kConcrete); mb.popSurface(); mb.popMatrix(); }
            if (p < kDug) { mb.pushSurface(surfaces::Ground); for (int i = 0; i < 3; ++i) mb.addCone({(rng.nextFloat() - 0.5f) * hx * 1.5f, 0.008f, -hz + 0.34f + rng.nextFloat() * 0.15f}, 0.11f + 0.05f * rng.nextFloat(), 0.09f + 0.04f * rng.nextFloat(), 11, palette::hex("7B6142")); mb.popSurface(); }
        }
    }

    // The part that is there so far: everything below the line, with the insides of the walls showing.
    if (cut > 0.0f) {
        const auto add = [&](const Vertex& a, const Vertex& c, const Vertex& d, bool inside) {
            auto& v = mb.mutableVertices(); static_cast<void>(v); std::vector<Vertex> three{a, c, d}; std::vector<uint32_t> order{0, 1, 2};
            if (inside) { order = {0, 2, 1}; for (Vertex& q : three) { q.normal = q.normal * -1.0f; q.color = palette::hex(old ? "8C7A5E" : "A9A59C").packed(); q.surface = old ? surfaces::Matt : surfaces::Stone; } }
            mb.addModel(three, order);
        };
        const std::vector<Vec3> plot = grown(s.wall, 0.16f);       // the garden comes last
        if (cut > 90.0f) mb.addModel(s.v, s.i);
        else for (size_t k = 0; k + 2 < s.i.size(); k += 3) {
            const Vertex* t[3] = {&s.v[s.i[k]], &s.v[s.i[k + 1]], &s.v[s.i[k + 2]]}; if (living(t[0]->surface)) continue;
            { const Vec3 m = (t[0]->position + t[1]->position + t[2]->position) / 3.0f; if (m.y < 1.0f && !within(plot, m.x, m.z)) continue; }
            const bool up[3] = {t[0]->position.y > cut, t[1]->position.y > cut, t[2]->position.y > cut}; const int n = int(up[0]) + int(up[1]) + int(up[2]); if (n == 3) continue;
            const bool wall = std::fabs(t[0]->normal.y) < 0.5f && std::max({t[0]->position.y, t[1]->position.y, t[2]->position.y}) > cut - kStorey * 1.6f;
            if (n == 0) { add(*t[0], *t[1], *t[2], false); if (wall) add(*t[0], *t[1], *t[2], true); continue; }
            Vertex poly[4]; int m = 0;
            for (int e = 0; e < 3; ++e) { const Vertex &a = *t[e], &c = *t[(e + 1) % 3]; if (!up[e]) poly[m++] = a; if (up[e] != up[(e + 1) % 3]) { Vertex q = up[e] ? c : a; const float u = (cut - a.position.y) / (c.position.y - a.position.y); q.position = a.position + (c.position - a.position) * u; q.normal = (a.normal + (c.normal - a.normal) * u).normalised(); poly[m++] = q; } }
            for (int j = 1; j + 1 < m; ++j) { add(poly[0], poly[j], poly[j + 1], false); if (wall) add(poly[0], poly[j], poly[j + 1], true); }
        }
    }
    // Tanks, stands and masts have no floors.
    using A = BuildingArchetype; const A k = def.archetype; const bool floors = k <= A::OfficeBlock || k == A::Warehouse || k == A::Factory || k == A::Barn || k == A::Farmhouse || (k >= A::CivicHall && k <= A::FireStation) || k == A::Terminal || k == A::Hangar || k == A::BusDepot || k == A::Market;
    if (building && floors && p >= kDug && p < kTopped) {
        // Floors up to where the walls have got to, and the frame standing up out of them.
        const Color frame = old || s.height < 1.3f ? palette::hex("A9824E") : s.height < 3.0f ? palette::hex("8E3B2C") : kConcrete; const float r = s.height < 1.3f ? 0.009f : s.height < 3.0f ? 0.013f : 0.019f; const float reach = std::min(s.height * 0.97f, cut + (s.tall ? kStorey * 2.0f : kStorey * 1.1f));
        for (float y = 0.0f; y < std::max(0.01f, reach); y += kStorey) {
            const bool last = y + kStorey * 2.0f > cut; if (!last && y > 0.1f) continue;          // hidden by the walls
            const std::vector<Vec3> edge = y < 0.1f ? grown(s.wall, -0.02f) : grown(outline(y), -0.03f); if (edge.size() < 3) break;
            Vec3 m{}; for (const Vec3& q : edge) m += q; m = m / float(edge.size()); const float lift = y < 0.1f ? 0.028f : y, thick = 0.035f;
            if (y <= cut + 0.02f || s.tall) {
                mb.pushSurface(s.height < 1.3f && y > 0.1f ? surfaces::Matt : surfaces::Stone); const Color c = s.height < 1.3f && y > 0.1f ? kPlank : kConcrete;
                for (size_t i = 0; i < edge.size(); ++i) { const Vec3 a = edge[i], d = edge[(i + 1) % edge.size()]; const Vec3 up{0, lift, 0}, dn{0, lift - thick, 0}; Vec3 A{a.x, 0, a.z}, D{d.x, 0, d.z}, M{m.x, 0, m.z}; mb.addTriangle(M + up, D + up, A + up, c); mb.addTriangle(M + dn, A + dn, D + dn, c); mb.addQuad(A + dn, A + up, D + up, D + dn, c); mb.addQuad(D + dn, D + up, A + up, A + dn, c); }
                mb.popSurface(); if (y <= cut + 0.02f) s.deck = lift;
            }
            if (y > reach - 0.05f) break; if (y < 0.1f && cut > kStorey * 1.6f) continue;       // lost inside by now
            // Posts, round the edge and across the middle, and beams along their heads.
            const float head = std::min(kStorey, reach - y); const std::vector<Vec3> in = grown(edge, -0.03f); float x0 = 9, x1 = -9, z0 = 9, z1 = -9; for (const Vec3& q : in) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
            const int nx = std::max(1, int((x1 - x0) / 0.62f)), nz = std::max(1, int((z1 - z0) / 0.62f)); const Vec3 foot{0, lift, 0}, top{0, lift + head, 0};
            Vec3 set{99, 0, 99}; for (const Vec3& q : in) { if (std::hypot(q.x - set.x, q.z - set.z) < 0.30f) continue; set = q; bar(mb, Vec3{q.x, 0, q.z} + foot, Vec3{q.x, 0, q.z} + top, r, frame); }
            for (int i = 0; i <= nx; ++i) for (int k = 0; k <= nz; ++k) { const float x = lerpf(x0, x1, float(i) / float(nx)), z = lerpf(z0, z1, float(k) / float(nz)); if (within(in, x, z)) bar(mb, Vec3{x, 0, z} + foot, Vec3{x, 0, z} + top, r, frame); }
            if (head > kStorey * 0.95f) for (size_t i = 0; i < in.size(); ++i) { const Vec3 a = in[i], d = in[(i + 1) % in.size()]; bar(mb, Vec3{a.x, 0, a.z} + top, Vec3{d.x, 0, d.z} + top, r * 0.8f, frame); }
        }
    }
    // Scaffolding up to the working level, coming down again at the end.
    if (building && p >= kPoured && !afloat) {
        const float full = cut > 90.0f ? s.height * clampf((1.0f - p) / (1.0f - kTopped) * 1.15f, 0.0f, 1.0f) : cut + 0.20f, low = s.tall ? std::max(0.0f, full - 1.45f) : 0.0f; const Color pole = old ? palette::hex("8A6B42") : kSteel; const float lift = 0.225f;
        // Up a tower it hugs whatever the walls do at that height.
        std::vector<Vec3> line = s.tall ? outline(std::max(0.12f, std::min(full, s.height) - 0.45f)) : s.wall; if (line.size() < 3) line = s.wall;
        const std::vector<Vec3> in = grown(line, 0.045f), out = grown(line, 0.125f); if (full > 0.25f) for (size_t i = 0; i < in.size(); ++i) {
            const Vec3 a = in[i], d = in[(i + 1) % in.size()], a2 = out[i], d2 = out[(i + 1) % out.size()]; const float l = (d - a).length(); if (l < 0.02f) continue; const int n = std::max(1, int(l / 0.26f));
            for (int k = 0; k < n; ++k) { const float u = float(k) / float(n); for (const Vec3& q : {a + (d - a) * u, a2 + (d2 - a2) * u}) if (std::fabs(q.x) < hx + 0.04f && std::fabs(q.z) < hz + 0.04f) mb.addBox({q.x, (low + full + 0.06f) * 0.5f, q.z}, {0.0075f, full + 0.06f - low, 0.0075f}, pole); }
            for (float y = std::ceil((low + 0.01f) / lift) * lift; y < full + 0.01f; y += lift) {
                const Vec3 h{0, y, 0}, rail{0, y + 0.10f, 0}; mb.addQuad(a + h, d + h, d2 + h, a2 + h, kPlank); mb.addQuad(a2 + h, d2 + h, d + h, a + h, kPlank); bar(mb, a2 + rail, d2 + rail, 0.0035f, pole); bar(mb, a2 + h, d2 + h, 0.0045f, pole);
            }
            if (s.tall && i % 2 == 0) { mb.addQuad(a2 + Vec3{0, low, 0}, d2 + Vec3{0, low, 0}, d2 + Vec3{0, low + 0.62f, 0}, a2 + Vec3{0, low + 0.62f, 0}, palette::hex("2F8A63")); mb.addQuad(a2 + Vec3{0, low + 0.62f, 0}, d2 + Vec3{0, low + 0.62f, 0}, d2 + Vec3{0, low, 0}, a2 + Vec3{0, low, 0}, palette::hex("2F8A63")); }        // netting
        }
    }
    // A tower crane beside anything tall, in the corner with most room.
    s.mastTop = 0.0f;
    if (s.tall && p >= kDug && p < 0.90f) {
        float best = -1; for (const Vec3& c : {Vec3{hx - 0.13f, 0, -hz + 0.13f}, Vec3{-hx + 0.13f, 0, -hz + 0.13f}}) { float near = 9; for (const Vec3& q : s.wall) near = std::min(near, std::hypot(q.x - c.x, q.z - c.z)); if (near > best) { best = near; s.mast = c; } }
        s.mastTop = s.height + 0.85f; mb.pushSurface(surfaces::Stone); mb.addGroundedBox({s.mast.x, 0.01f, s.mast.z}, {0.24f, 0.05f, 0.24f}, kConcrete); mb.popSurface(); mb.pushSurface(surfaces::Paint); lattice(mb, {s.mast.x, 0.05f, s.mast.z}, {s.mast.x, s.mastTop, s.mast.z}, 0.085f, kYellow); mb.popSurface();
    }
    const Mat4 stand = onPlot(b, {}, 0.0f); for (Vertex& q : mb.mutableVertices()) { q.position = stand.transformPoint(q.position); q.normal = stand.transformDirection(q.normal); }
    mb.toMesh(s.mesh, true);
}

void BuildingSites::update(const WorldGrid& grid, const BuildingRegistry& buildings, int age, float hour, const Vec3& eye, float dt) {
    using namespace citizenmesh; clock_ += dt; workers_ = 0; batch_.begin();
    if (crane_ < 0) {
        crane_ = batch_.add([](MeshBuilder& mb) {              // everything above the slewing ring; the jib runs along +z
            mb.pushSurface(surfaces::Paint); mb.addCylinder({0, 0, 0}, 0.055f, 0.055f, 0.03f, 12, palette::hex("3A3F44"), true); mb.addGroundedBox({0.075f, 0.0f, 0.05f}, {0.075f, 0.12f, 0.085f}, palette::hex("E9ECEC"));
            lattice(mb, {0, 0.07f, -0.60f}, {0, 0.07f, 2.05f}, 0.075f, kYellow); lattice(mb, {0, 0.03f, 0}, {0, 0.40f, 0}, 0.06f, kYellow); bar(mb, {0, 0.40f, 0}, {0, 0.11f, 1.55f}, 0.0035f, palette::hex("33383C")); bar(mb, {0, 0.40f, 0}, {0, 0.11f, -0.55f}, 0.0035f, palette::hex("33383C")); mb.popSurface();
            mb.pushSurface(surfaces::Stone); mb.addBox({0, 0.02f, -0.52f}, {0.13f, 0.16f, 0.15f}, kConcrete); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addBox({0.076f, 0.07f, 0.055f}, {0.077f, 0.05f, 0.08f}, palette::hex("41525E")); mb.popSurface();
        });
        cable_ = batch_.add([](MeshBuilder& mb) { mb.addBox({0, -0.5f, 0}, {0.005f, 1.0f, 0.005f}, palette::hex("222528")); });
        load_ = batch_.add([](MeshBuilder& mb) { mb.addBox({0, -0.02f, 0}, {0.03f, 0.04f, 0.03f}, kYellow); for (float x : {-0.09f, 0.09f}) bar(mb, {0, -0.04f, 0}, {x, -0.13f, 0}, 0.002f, palette::hex("222528")); for (int i = 0; i < 3; ++i) mb.addBox({0, -0.142f - 0.02f * float(i), 0}, {0.30f, 0.016f, 0.05f}, i == 1 ? palette::hex("8E3B2C") : kSteel); });
        tracks_ = batch_.add([](MeshBuilder& mb) { const Color rubber = palette::hex("1D1F21"); for (float e : {-0.105f, 0.105f}) mb.addChamferedBox({e, 0.0f, 0}, {0.06f, 0.075f, 0.36f}, 0.012f, rubber); mb.addBox({0, 0.055f, 0}, {0.17f, 0.04f, 0.20f}, palette::hex("3A3D40")); });
        digger_[0] = batch_.add([](MeshBuilder& mb) { digger(mb, false); }); digger_[1] = batch_.add([](MeshBuilder& mb) { digger(mb, true); });
        mixer_ = batch_.add([](MeshBuilder& mb) { mb.pushSurface(surfaces::Paint); mb.pushMatrix(); mb.translate({0, 0.09f, 0}); mb.rotateX(38.0f); mb.addCylinder({0, -0.02f, 0}, 0.042f, 0.026f, 0.085f, 12, palette::hex("D9682A"), true, true); mb.popMatrix(); mb.popSurface(); for (float e : {-0.045f, 0.045f}) bar(mb, {e, 0, 0}, {e, 0.09f, 0}, 0.005f, palette::hex("3A3D40")); mb.addBox({0, 0.02f, -0.03f}, {0.09f, 0.015f, 0.05f}, palette::hex("3A3D40")); });
        bricks_ = batch_.add([](MeshBuilder& mb) { mb.pushSurface(surfaces::Brick); mb.addBox({0, 0.105f, 0.045f}, {0.05f, 0.026f, 0.03f}, palette::hex("A04A34")); mb.popSurface(); });
    }
    for (auto& [id, s] : open_) s.seen = false;
    int redone = 0; const bool busy = construction::working(hour);
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || b.isComplete()) continue; const float away = (b.worldCentre - eye).length();
        auto [it, fresh] = open_.try_emplace(b.id); Site& s = it->second; s.seen = true; if (!fresh && s.seed != b.seed) s = Site{}; s.seed = b.seed; s.seen = true;
        const auto began = std::chrono::steady_clock::now(); const int before = redone;
        const int step = std::clamp(int(b.buildProgress * float(kSteps)), 0, kSteps - 1); if (step != s.step && (s.step < 0 || redone < 2) && (away < 220.0f || s.step < 0)) { s.step = step; raise(grid, b, s, age); ++redone; }
        if (redone != before) slowest_ = std::max(slowest_, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count());
        if (away > 80.0f * gQuality.reach) continue;
        const float hx = float(b.def->sizeX) * 0.5f - 0.05f, hz = float(b.def->sizeZ) * 0.5f - 0.05f, p = b.buildProgress; const int fine = away < 22.0f * gQuality.reach ? 1 : 0; const float t = clock_ + float(b.id % 97) * 3.1f; const bool afloat = b.def->placeOnWater;
        if (s.mastTop > 0.0f) {
            // Swings round to the lorry, lowers, lifts, and swings back over the work.
            const float u = std::fmod(t, 26.0f), slew = !busy ? 0.0f : u < 6.0f ? smoothstepf(0, 6, u) : u < 13.0f ? 1.0f : u < 19.0f ? 1.0f - smoothstepf(13, 19, u) : 0.0f, down = !busy ? 0.35f : u > 7.0f && u < 12.0f ? 1.0f - std::fabs(u - 9.5f) / 2.5f : u > 20.0f && u < 25.0f ? 0.6f * (1.0f - std::fabs(u - 22.5f) / 2.5f) : 0.0f;
            const float home = std::atan2(-s.mast.x, -s.mast.z) * kRad2Deg, turn = home + (s.mast.x > 0 ? 1.0f : -1.0f) * (busy ? slew * 96.0f : 0.0f); batch_.place(crane_, onPlot(b, {s.mast.x, s.mastTop, s.mast.z}, turn));
            const float out = clampf(std::hypot(s.mast.x, s.mast.z), 0.5f, 1.9f), clearTop = s.mastTop - s.top, length = u < 13.0f && busy ? lerpf(0.30f, s.mastTop - 0.25f, down) : lerpf(0.30f, std::max(0.32f, clearTop - 0.24f), down);
            const Mat4 trolley = onPlot(b, {s.mast.x, s.mastTop + 0.035f, s.mast.z}, turn) * Mat4::translation({0, 0, out}); batch_.place(cable_, trolley * Mat4::scaling({1, length, 1})); batch_.place(load_, trolley * Mat4::translation({0, -length, 0}));
        }
        if (p < kPoured && !afloat && age >= 2 && hx > 0.4f) {
            const float u = std::fmod(t, 9.0f), scoop = !busy ? 0.0f : u < 3.0f ? smoothstepf(0, 3, u) : u < 6.0f ? 1.0f : 1.0f - smoothstepf(6.0f, 7.5f, u), swing = !busy ? 0.0f : smoothstepf(2.5f, 4.5f, u) * (1.0f - smoothstepf(6.5f, 8.5f, u)); const Vec3 at{-hx * 0.35f, 0.012f, hz * 0.30f};
            batch_.place(tracks_, onPlot(b, at, 160.0f)); batch_.place(digger_[0], digger_[1], scoop, onPlot(b, at, 160.0f + swing * 100.0f));
        }
        if (!busy || afloat) continue;
        // The crew. Some fetch and carry round the outside, each on a beat of their own; the rest are up where the work is.
        const int most = std::min(construction::crew(b), std::max(3, b.staffedJobs)), n = std::min(most, away < 40.0f ? 16 : 7); const std::vector<Vec3> ring = s.wall.empty() ? std::vector<Vec3>{} : grown(s.wall, 0.17f);
        for (int i = 0; i < n; ++i) {
            const int look = (i * 3 + b.id) % kLooks; const float a = hash(b.id, i * 7 + 1), c = hash(b.id, i * 7 + 2), beat = 11.0f + 5.0f * a, u = std::fmod(t + c * beat, beat); ++workers_;
            const bool aloft = s.deck > 0.1f && i % 2 == 1 && p < kTopped; Vec3 A, B;
            if (aloft) {
                // On the top floor, on lines that do not cross.
                Vec3 lo{9, 0, 9}, hi{-9, 0, -9}; for (const Vec3& q : s.wall) { lo = minv(lo, q); hi = maxv(hi, q); } const float lane = (float(i / 2) + 0.7f) / (float(n / 2) + 0.7f), z = lerpf(lo.z + 0.14f, hi.z - 0.14f, lane); const float mx = (lo.x + hi.x) * 0.5f, w = (hi.x - lo.x) * 0.5f - 0.15f; if (w < 0.05f) continue;
                A = {mx - w * (0.4f + 0.55f * a), s.deck, z}; B = {mx + w * (0.4f + 0.55f * c), s.deck, z}; const std::vector<Vec3> safe = grown(s.wall, -0.09f); if (!within(safe, A.x, A.z) || !within(safe, B.x, B.z)) continue;
            } else {
                const int side = i % 4; const float along = 0.12f + 0.5f * a; const float ox = hx - 0.05f - 0.028f * float(i / 4), oz = hz - 0.05f - 0.028f * float(i / 4); float inx = 0.17f, inz = 0.17f; for (const Vec3& q : ring) { inx = std::max(inx, std::fabs(q.x)); inz = std::max(inz, std::fabs(q.z)); }
                // Down the strip between the scaffolding and the fence.
                const float sx = std::min(ox, std::max(inx, ox - 0.12f)), sz = std::min(oz, std::max(inz, oz - 0.12f)); if (side == 0) { A = {-hx * along, 0, sz}; B = {hx * (0.15f + 0.5f * c), 0, sz}; } else if (side == 1) { A = {sx, 0, -hz * along}; B = {sx, 0, hz * (0.1f + 0.4f * c)}; } else if (side == 2) { A = {hx * along, 0, -sz}; B = {-hx * (0.1f + 0.4f * c), 0, -sz}; } else { A = {-sx, 0, hz * along * 0.4f}; B = {-sx, 0, -hz * (0.2f + 0.5f * c)}; }
                A.y = B.y = 0.012f;
            }
            const Vec3 d = B - A; const float l = std::max(0.02f, d.length()), pace = 0.17f, walk = std::min(l / pace, beat * 0.32f), v = l / walk, face = std::atan2(d.x, d.z) * kRad2Deg; const float hold = beat * 0.5f - walk;
            const bool there = u < beat * 0.5f; const float w = there ? u : u - beat * 0.5f; const Vec3 from = there ? A : B; const float way = there ? face : face + 180.0f;
            if (w < walk) { const float go = w * v; const Step q = citizenmesh::step(go / kStride + a, false); const Mat4 m = onPlot(b, from + d * ((there ? 1.0f : -1.0f) * go / l), way); if (fine) batch_.place(person(look, q.a, 1), person(look, q.b, 1), q.mix, m); else batch_.place(person(look, q.a, 0), m); if (there && !aloft && i % 3 == 0) batch_.place(bricks_, m); }
            else { const float turnTo = way + 90.0f * smoothstepf(walk, walk + 0.6f, w) * (a > 0.5f ? 1.0f : -1.0f); const bool hammer = c < 0.75f && w - walk > 0.6f && hold - (w - walk) > 0.4f; const Vec3 at = there ? B : A; if (hammer) { const float knock = 0.5f + 0.5f * std::sin(t * (5.0f + 2.0f * a)); batch_.place(person(look, kWork, fine), person(look, kStand, fine), knock * 0.45f, onPlot(b, at, turnTo)); } else batch_.place(person(look, kStand, fine), onPlot(b, at, turnTo)); }
        }
        if (p > kDug && p < kTopped && hx > 0.6f) batch_.place(mixer_, onPlot(b, {hx - 0.32f, 0.012f, hz - 0.12f}, 200.0f));
    }
    for (auto it = open_.begin(); it != open_.end();) it = it->second.seen ? std::next(it) : open_.erase(it);
    batch_.upload();
}

void BuildingSites::draw() const { for (const auto& [id, s] : open_) s.mesh.drawIfSeen(); batch_.draw(); }

} // namespace cityscape
