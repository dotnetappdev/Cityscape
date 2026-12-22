#include "agents/boats.h"
#include "mesh/citizen_mesh.h"
#include "mesh/military_mesh.h"
#include "world/gridmath.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cityscape {
namespace boatmesh {
namespace {

// A hull lofted from stern to bow: half-width at the deck and at the waterline,
// deck height, and depth. Open or decked over.
struct Rib { float z, beam, water, sheer; };
void hull(MeshBuilder& mb, const std::vector<Rib>& ribs, float draught, const Color& side, const Color& boot, const Color& deck, float bulwark) {
    const auto ring = [&](const Rib& r) {
        return std::array<Vec3, 7>{Vec3{-r.beam, r.sheer, r.z}, Vec3{-r.water, 0.02f, r.z}, Vec3{-r.water * 0.72f, -draught, r.z}, Vec3{0, -draught * 1.15f, r.z},
                                   Vec3{r.water * 0.72f, -draught, r.z}, Vec3{r.water, 0.02f, r.z}, Vec3{r.beam, r.sheer, r.z}};
    };
    for (size_t i = 0; i + 1 < ribs.size(); ++i) {
        const auto a = ring(ribs[i]), b = ring(ribs[i + 1]);
        for (int k = 0; k < 6; ++k) mb.addQuad(a[size_t(k)], a[size_t(k + 1)], b[size_t(k + 1)], b[size_t(k)], k == 0 || k == 5 ? side : boot);
        // The deck, a little below the rail, and the inside of the rail.
        const float da = ribs[i].sheer - bulwark, db = ribs[i + 1].sheer - bulwark, wa = ribs[i].beam * 0.93f, wb = ribs[i + 1].beam * 0.93f;
        const Vec3 l0{-wa, da, ribs[i].z}, r0{wa, da, ribs[i].z}, l1{-wb, db, ribs[i + 1].z}, r1{wb, db, ribs[i + 1].z};
        mb.addQuad(l0, l1, r1, r0, deck);
        mb.addQuad(a[0], b[0], l1, l0, palette::tint(side, 0.1f));
        mb.addQuad(r0, r1, b[6], a[6], palette::tint(side, 0.1f));
    }
    const auto s = ring(ribs.front());       // the transom
    for (int k = 1; k < 6; ++k) mb.addTriangle(s[0], s[size_t(k + 1)], s[size_t(k)], side);
}
void house(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& wall, bool ports = true) {
    mb.addGroundedBox(at, size, wall);
    mb.addBox(at + Vec3{0, size.y + 0.006f, 0}, {size.x * 1.08f, 0.014f, size.z * 1.06f}, palette::tint(wall, 0.2f));
    if (!ports) return;
    mb.pushSurface(surfaces::Glass);
    mb.addBox(at + Vec3{0, size.y * 0.66f, 0}, {size.x * 1.012f, size.y * 0.3f, size.z * 0.86f}, palette::hex("2B3A44").withAlpha(0.25f));
    mb.addBox(at + Vec3{0, size.y * 0.66f, 0}, {size.x * 0.84f, size.y * 0.3f, size.z * 1.012f}, palette::hex("2B3A44").withAlpha(0.25f));
    mb.popSurface();
}
void crew(MeshBuilder& mb, const Vec3& at, float turn, int32_t seed, CitizenRole role = CitizenRole::Resident, int pose = citizenmesh::kStand) {
    mb.pushMatrix(); mb.translate(at); mb.rotateY(turn); citizenmesh::build(mb, role, seed, pose, 0); mb.popMatrix();
}
} // namespace

float length(BoatKind k) {
    static const float kLong[] = {0.62f, 1.25f, 1.9f, 0.95f, 1.5f, 2.7f, 5.6f, 3.8f, 3.0f};
    return kLong[int(k)];
}

void build(MeshBuilder& mb, BoatKind kind, int32_t seed) {
    if (kind == BoatKind::Destroyer) { militarymesh::destroyer(mb); return; }
    if (kind == BoatKind::Submarine) { militarymesh::submarine(mb); return; }
    Rng rng(seed);
    const Color white = palette::hex("EDEFEF"), wood = palette::hex("A9824F"), dark = palette::hex("2A2E33"), steel = palette::hex("9AA3AA"), red = palette::hex("A8322A");
    const Color paints[] = {palette::hex("1F4F86"), palette::hex("2F6B4C"), palette::hex("8E2B2B"), palette::hex("23272E"), palette::hex("D9A62E")};
    const Color paint = paints[rng.range(0, 5)];
    mb.pushSurface(surfaces::Paint);
    switch (kind) {
        case BoatKind::Rowing:
            hull(mb, {{-0.3f, 0.09f, 0.07f, 0.1f}, {-0.1f, 0.13f, 0.1f, 0.085f}, {0.12f, 0.12f, 0.09f, 0.09f}, {0.32f, 0.01f, 0.006f, 0.13f}}, 0.03f, palette::jitter(wood, rng, 0.06f), palette::shade(wood, 0.3f), palette::shade(wood, 0.12f), 0.07f);
            for (float z : {-0.16f, 0.1f}) mb.addBox({0, 0.07f, z}, {0.22f, 0.012f, 0.05f}, wood);
            mb.popSurface();
            // One rowing, one along for the ride; both sit low in the boat.
            crew(mb, {0, -0.09f, 0.05f}, 180.0f, seed + 3, CitizenRole::Resident, citizenmesh::kWork);
            crew(mb, {0, -0.09f, -0.2f}, 0.0f, seed + 9);
            mb.pushSurface(surfaces::Paint);
            for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({e * 0.12f, 0.1f, 0.0f}); mb.rotateY(e * 12.0f); mb.rotateZ(-e * 14.0f); mb.addBox({e * 0.17f, 0, 0}, {0.36f, 0.01f, 0.01f}, wood); mb.addBox({e * 0.36f, 0, 0}, {0.09f, 0.008f, 0.035f}, wood); mb.popMatrix(); }
            break;
        case BoatKind::Sailing: {
            hull(mb, {{-0.6f, 0.14f, 0.1f, 0.13f}, {-0.2f, 0.2f, 0.15f, 0.12f}, {0.2f, 0.18f, 0.12f, 0.13f}, {0.65f, 0.008f, 0.004f, 0.18f}}, 0.07f, white, paint, palette::hex("C9A878"), 0.015f);
            house(mb, {0, 0.115f, 0.1f}, {0.2f, 0.07f, 0.36f}, white);
            mb.addCylinder({0, 0.1f, 0.14f}, 0.012f, 0.007f, 1.55f, 6, steel, true);
            mb.addBox({0, 0.27f, -0.16f}, {0.014f, 0.014f, 0.6f}, steel);
            // Sails with some belly in them, filled from one side.
            const auto sail = [&](Vec3 tack, Vec3 clew, Vec3 head, float belly, const Color& c) {
                constexpr int n = 5; std::vector<Vec3> p, nn, m; std::vector<Color> col;
                for (int i = 0; i <= n; ++i) for (int k = 0; k <= n; ++k) {
                    const float u = float(k) / float(n), v = float(i) / float(n);
                    const Vec3 q = lerp(lerp(tack, clew, u), head, v) + Vec3{std::sin(u * kPi) * std::sin(std::min(1.0f, v + 0.15f) * kPi) * belly, 0, 0};
                    p.push_back(q); nn.push_back(Vec3{1, 0.1f, 0}.normalised()); m.push_back(Vec3{-1, 0.1f, 0}.normalised()); col.push_back(i == 1 ? palette::shade(c, 0.05f) : c);
                }
                mb.addGrid(p, nn, col, n + 1);
                std::vector<Vec3> back; std::vector<Color> bc;
                for (int i = n; i >= 0; --i) for (int k = 0; k <= n; ++k) { back.push_back(p[size_t(i * (n + 1) + k)]); bc.push_back(c); }
                mb.addGrid(back, m, bc, n + 1);
            };
            mb.popSurface(); mb.pushSurface(surfaces::Plaster);
            const Color cloth = rng.chance(0.7f) ? palette::hex("F4F2EA") : rng.chance(0.5f) ? red : palette::hex("DFC36A");
            sail({0, 0.3f, 0.12f}, {0.06f, 0.3f, -0.44f}, {0, 1.58f, 0.13f}, 0.09f, cloth);
            sail({0, 0.2f, 0.62f}, {0.07f, 0.26f, 0.16f}, {0, 1.36f, 0.15f}, 0.08f, palette::tint(cloth, 0.06f));
            mb.popSurface();
            crew(mb, {0.03f, 0.0f, -0.4f}, 0.0f, seed + 5);
            mb.pushSurface(surfaces::Paint);
            break;
        }
        case BoatKind::Narrowboat: {
            hull(mb, {{-0.95f, 0.1f, 0.08f, 0.13f}, {-0.8f, 0.16f, 0.15f, 0.1f}, {0.7f, 0.16f, 0.15f, 0.1f}, {0.95f, 0.012f, 0.01f, 0.16f}}, 0.05f, dark, dark, palette::shade(wood, 0.1f), 0.02f);
            mb.addGroundedBox({0, 0.08f, -0.04f}, {0.27f, 0.17f, 1.28f}, paint);
            mb.addBox({0, 0.255f, -0.04f}, {0.29f, 0.016f, 1.3f}, palette::shade(paint, 0.3f));
            for (int i = 0; i < 6; ++i) mb.addBox({0, 0.175f, -0.56f + 0.21f * float(i)}, {0.276f, 0.07f, 0.09f}, palette::hex("E9D9A6").withAlpha(0.2f + 0.12f * float(i)));
            for (float y : {0.095f, 0.235f}) mb.addBox({0, y, -0.04f}, {0.275f, 0.012f, 1.284f}, palette::hex("E2B93B"));
            mb.addCylinder({0.05f, 0.26f, 0.3f}, 0.018f, 0.018f, 0.1f, 8, dark, true);
            // Pots of flowers on the roof, as there always are.
            for (int i = 0; i < 4; ++i) { const Vec3 p{-0.05f, 0.262f, -0.4f + 0.17f * float(i)}; mb.addGroundedBox(p, {0.05f, 0.03f, 0.07f}, palette::hex("9A4A34")); mb.addFacetedSphere(p + Vec3{0, 0.045f, 0}, {0.035f, 0.025f, 0.042f}, 3, 7, i % 2 ? palette::hex("D9688F") : palette::hex("5E8C4A")); }
            mb.popSurface(); crew(mb, {0, 0.05f, -0.82f}, 0.0f, seed + 5); mb.pushSurface(surfaces::Paint);
            break;
        }
        case BoatKind::Motorboat:
            hull(mb, {{-0.46f, 0.15f, 0.12f, 0.12f}, {-0.05f, 0.17f, 0.13f, 0.13f}, {0.25f, 0.12f, 0.07f, 0.15f}, {0.5f, 0.008f, 0.004f, 0.18f}}, 0.04f, white, paint, palette::hex("D8D2C4"), 0.03f);
            mb.addGroundedBox({0, 0.1f, 0.14f}, {0.2f, 0.05f, 0.18f}, white);
            mb.pushSurface(surfaces::Glass); mb.pushMatrix(); mb.translate({0, 0.17f, 0.04f}); mb.rotateX(-32.0f); mb.addBox(Vec3{}, {0.21f, 0.08f, 0.01f}, palette::hex("33505F")); mb.popMatrix(); mb.popSurface();
            for (float e : {-0.06f, 0.06f}) mb.addGroundedBox({e, 0.095f, -0.14f}, {0.08f, 0.06f, 0.08f}, paint);
            mb.addGroundedBox({0, 0.04f, -0.5f}, {0.08f, 0.15f, 0.08f}, dark);
            mb.popSurface(); crew(mb, {0.05f, 0.0f, -0.06f}, 0.0f, seed + 5); mb.pushSurface(surfaces::Paint);
            break;
        case BoatKind::Trawler:
            hull(mb, {{-0.72f, 0.18f, 0.14f, 0.19f}, {-0.3f, 0.24f, 0.19f, 0.17f}, {0.25f, 0.23f, 0.17f, 0.2f}, {0.6f, 0.12f, 0.07f, 0.27f}, {0.78f, 0.01f, 0.006f, 0.32f}}, 0.08f, paint, red, palette::hex("9A8462"), 0.07f);
            house(mb, {0, 0.13f, 0.26f}, {0.26f, 0.28f, 0.26f}, white);
            mb.addCylinder({0, 0.42f, 0.2f}, 0.014f, 0.01f, 0.6f, 6, steel, true);
            // The gantry over the stern, with the net on its drum.
            for (float e : {-0.16f, 0.16f}) mb.addCylinder({e, 0.12f, -0.52f}, 0.014f, 0.014f, 0.46f, 6, palette::hex("D9882E"), false);
            mb.addBox({0, 0.58f, -0.52f}, {0.36f, 0.024f, 0.024f}, palette::hex("D9882E"));
            mb.pushMatrix(); mb.translate({-0.13f, 0.2f, -0.34f}); mb.rotateZ(-90.0f); mb.addCylinder(Vec3{}, 0.065f, 0.065f, 0.26f, 12, palette::hex("3F7F6A"), true, true); mb.popMatrix();
            for (int i = 0; i < 4; ++i) mb.addBox({(i % 2 ? 0.08f : -0.08f), 0.15f, -0.08f - float(i / 2) * 0.09f}, {0.1f, 0.05f, 0.07f}, i % 3 ? palette::hex("3A78B5") : palette::hex("D9882E"));
            for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) mb.addFacetedSphere({e * 0.245f, 0.1f, -0.35f + 0.28f * float(i)}, {0.022f, 0.045f, 0.045f}, 4, 8, dark);
            break;
        case BoatKind::Ferry: {
            hull(mb, {{-1.25f, 0.34f, 0.28f, 0.26f}, {-0.7f, 0.42f, 0.36f, 0.25f}, {0.6f, 0.42f, 0.34f, 0.27f}, {1.1f, 0.24f, 0.15f, 0.32f}, {1.38f, 0.01f, 0.006f, 0.38f}}, 0.12f, palette::hex("1F3F73"), red, palette::hex("4E7A5E"), 0.02f);
            house(mb, {0, 0.24f, -0.1f}, {0.7f, 0.22f, 1.9f}, white);
            house(mb, {0, 0.48f, -0.05f}, {0.6f, 0.2f, 1.45f}, white);
            house(mb, {0, 0.7f, 0.5f}, {0.5f, 0.16f, 0.3f}, white);
            mb.addGroundedBox({0, 0.69f, -0.42f}, {0.2f, 0.26f, 0.26f}, red); mb.addBox({0, 0.92f, -0.42f}, {0.205f, 0.06f, 0.265f}, dark);
            mb.addCylinder({0, 0.86f, 0.44f}, 0.014f, 0.008f, 0.36f, 6, steel, true);
            for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 4; ++i) mb.addFacetedSphere({e * 0.36f, 0.58f, -0.62f + 0.3f * float(i)}, {0.045f, 0.045f, 0.12f}, 4, 9, palette::hex("E4702B"));
            for (float e : {-0.2f, 0.0f, 0.2f}) mb.addBox({e, 0.72f, -0.05f}, {0.1f, 0.05f, 0.05f}, wood);
            mb.addBox({0, 0.13f, -0.05f}, {0.862f, 0.03f, 1.3f}, white);
            break;
        }
        default: {
            hull(mb, {{-2.7f, 0.5f, 0.4f, 0.5f}, {-2.1f, 0.62f, 0.56f, 0.46f}, {1.5f, 0.62f, 0.55f, 0.46f}, {2.3f, 0.36f, 0.22f, 0.54f}, {2.85f, 0.012f, 0.008f, 0.64f}}, 0.24f, paint, red, palette::hex("6B4438"), 0.03f);
            const Color boxes[] = {palette::hex("B5452F"), palette::hex("2F6B9E"), palette::hex("3E7F55"), palette::hex("D39A2B"), palette::hex("8B8F94"), palette::hex("6E3F73"), palette::hex("E0DED6")};
            for (int bay = 0; bay < 8; ++bay)
                for (int row = bay == 7 ? 1 : 0; row < (bay == 7 ? 4 : 5); ++row) {
                    const int high = std::max(1, (bay == 7 ? 2 : 4) - (rng.chance(0.4f) ? 1 : 0));
                    for (int k = 0; k < high; ++k) {
                        const Vec3 p{(float(row) - 2.0f) * 0.225f, 0.44f + 0.145f * float(k), -1.25f + 0.43f * float(bay)};
                        const Color c = palette::jitter(boxes[rng.range(0, 7)], rng, 0.05f);
                        mb.addGroundedBox(p, {0.212f, 0.138f, 0.405f}, c);
                    }
                }
            house(mb, {0, 0.44f, -1.9f}, {1.0f, 0.62f, 0.42f}, white);
            house(mb, {0, 1.07f, -1.88f}, {1.2f, 0.16f, 0.34f}, white);
            mb.addGroundedBox({0, 0.44f, -2.35f}, {0.34f, 0.72f, 0.3f}, paint); mb.addBox({0, 1.12f, -2.35f}, {0.345f, 0.12f, 0.305f}, dark);
            mb.addCylinder({0, 1.24f, -1.85f}, 0.025f, 0.012f, 0.5f, 6, steel, true);
            for (float e : {-1.0f, 1.0f}) mb.addFacetedSphere({e * 0.56f, 0.62f, -2.2f}, {0.05f, 0.05f, 0.14f}, 4, 9, palette::hex("E4702B"));
            break;
        }
    }
    mb.popSurface();
}

} // namespace boatmesh

namespace {
// How far from the shore each needs to stay, how fast it goes, how tall it is.
constexpr int   kRoom[]  = {1, 2, 1, 2, 2, 3, 5, 4, 4};
constexpr float kPace[]  = {0.22f, 0.5f, 0.3f, 1.1f, 0.55f, 0.75f, 0.6f, 0.95f, 0.6f};
constexpr bool  kLow[]   = {true, false, true, true, false, false, false, false, false};
}

void Boats::initialise(int32_t seed) {
    rng_.reseed(seed);
    fleet_.clear(); bodies_.clear(); print_ = 0; clock_ = 0.0f;
    if (!batch_.empty()) return;
    for (int k = 0; k < int(BoatKind::Count); ++k)
        for (int v = 0; v < 3; ++v) models_[k][v] = batch_.add([&](MeshBuilder& mb) { boatmesh::build(mb, BoatKind(k), 900 + k * 37 + v * 11); });
}

void Boats::survey(const WorldGrid& grid, const BuildingRegistry& buildings) {
    width_ = grid.width(); depth_ = grid.depth();
    const size_t n = size_t(width_) * size_t(depth_);
    room_.assign(n, 0); bridge_.assign(n, 0); bodyOf_.assign(n, -1); bodies_.clear();
    std::vector<Coord> edge;
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const Tile& t = grid.at(x, z);
            const size_t i = size_t(z * width_ + x);
            const bool wet = t.isWater() && t.buildingId < 0;
            bridge_[i] = wet && (t.hasRoad() || (t.flags & TF_Rail));
            room_[i] = wet ? 9 : 0;
            if (!wet) edge.push_back({x, z});
        }
    // Steps from the bank. Open sea carries on past the edge of the map.
    for (size_t q = 0; q < edge.size(); ++q) {
        const int here = room_[size_t(edge[q].z * width_ + edge[q].x)];
        if (here >= 8) continue;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            const Coord c{edge[q].x + dx, edge[q].z + dz};
            if (!grid.inBounds(c) || room_[size_t(c.z * width_ + c.x)] <= here + 1) continue;
            room_[size_t(c.z * width_ + c.x)] = uint8_t(here + 1);
            edge.push_back(c);
        }
    }
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            if (room_[size_t(z * width_ + x)] == 0 || bodyOf_[size_t(z * width_ + x)] >= 0) continue;
            Body body; const int id = int(bodies_.size());
            body.tiles.push_back({x, z}); bodyOf_[size_t(z * width_ + x)] = id;
            for (size_t q = 0; q < body.tiles.size(); ++q) {
                const Coord at = body.tiles[q];
                body.widest = std::max(body.widest, room(at));
                body.sea |= at.x == 0 || at.z == 0 || at.x == width_ - 1 || at.z == depth_ - 1;
                for (const Coord& s : gridmath::kNeighbours4) {
                    const Coord c = at + s;
                    if (!grid.inBounds(c) || room(c) == 0 || bodyOf_[size_t(c.z * width_ + c.x)] >= 0) continue;
                    // A weir or a step in the river is as good as a wall.
                    if (std::fabs(grid.getWaterLevel(c) - grid.getWaterLevel(at)) > 0.3f) continue;
                    bodyOf_[size_t(c.z * width_ + c.x)] = id; body.tiles.push_back(c);
                }
            }
            bodies_.push_back(std::move(body));
        }
    for (const BuildingInstance& b : buildings.buildings()) {
        const bool pier = b.def && b.def->id == "ferry_terminal", yard = b.def && b.def->id == "naval_yard";
        if (!b.def || (b.def->id != "dock" && !pier && !yard) || !b.isComplete()) continue;
        for (int reach = 1, done = 0; reach < 9 && !done; ++reach)
            for (int z = b.origin.z - reach; z < b.origin.z + b.sizeZ() + reach && !done; ++z)
                for (int x = b.origin.x - reach; x < b.origin.x + b.sizeX() + reach && !done; ++x)
                    if (grid.inBounds(x, z) && room({x, z}) >= (pier ? 3 : yard ? 4 : 2)) { Body& w = bodies_[size_t(bodyOf_[size_t(z * width_ + x)])]; (pier ? w.piers : yard ? w.yards : w.docks).push_back({x, z}); done = 1; }
    }
}

bool Boats::fits(BoatKind k, Coord c) const {
    if (c.x < 0 || c.z < 0 || c.x >= width_ || c.z >= depth_) return false;
    const size_t i = size_t(c.z * width_ + c.x);
    return room_[i] >= kRoom[int(k)] && (kLow[int(k)] || !bridge_[i]);
}

bool Boats::route(Boat& b, Coord to) {
    const Coord from{int(std::floor(b.at.x)), int(std::floor(b.at.z))};
    if (!fits(b.kind, to) || from == to) return false;
    std::vector<int32_t> back(size_t(width_) * size_t(depth_), -2);
    std::vector<Coord> q{to};
    back[size_t(to.z * width_ + to.x)] = -1;
    bool found = false;
    for (size_t k = 0; k < q.size() && !found; ++k)
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            const Coord c{q[k].x + dx, q[k].z + dz};
            if ((!fits(b.kind, c) && !(c == from)) || back[size_t(c.z * width_ + c.x)] != -2) continue;
            if (bodyOf_[size_t(c.z * width_ + c.x)] != b.body) continue;
            back[size_t(c.z * width_ + c.x)] = q[k].z * width_ + q[k].x;
            if (c == from) { found = true; break; }
            q.push_back(c);
        }
    if (!found) return false;
    b.way.clear(); b.next = 0;
    for (int32_t at = back[size_t(from.z * width_ + from.x)]; at >= 0; at = back[size_t(at)]) b.way.push_back({at % width_, at / width_});
    return !b.way.empty();
}

void Boats::follow(const WorldGrid& grid, const BuildingRegistry& buildings) {
    // The shape of the water, its bridges and its docks, boiled down to a number.
    uint32_t print = 2166136261u;
    for (size_t i = 0; i < grid.rawTiles().size(); ++i) { const Tile& t = grid.rawTiles()[i]; if (t.isWater()) print = (print ^ uint32_t(i * 4 + (t.hasRoad() ? 1 : 0) + ((t.flags & TF_Rail) ? 2 : 0))) * 16777619u; }
    for (const BuildingInstance& b : buildings.buildings()) if (b.def && (b.def->id == "dock" || b.def->id == "ferry_terminal" || b.def->id == "naval_yard")) print = (print ^ uint32_t(b.id + 7)) * 16777619u;
    if (print == print_) return;
    print_ = print;
    survey(grid, buildings);

    // Whoever still has water under them stays; the rest are made up.
    std::vector<Boat> keep;
    std::vector<std::array<int, int(BoatKind::Count)>> have(bodies_.size());
    for (auto& h : have) h.fill(0);
    for (Boat& b : fleet_) {
        const Coord c{int(std::floor(b.at.x)), int(std::floor(b.at.z))};
        if (!fits(b.kind, c)) continue;
        b.body = bodyOf_[size_t(c.z * width_ + c.x)]; b.way.clear(); b.next = 0;
        ++have[size_t(b.body)][size_t(b.kind)];
        keep.push_back(std::move(b));
    }
    fleet_ = std::move(keep);
    for (size_t i = 0; i < bodies_.size() && fleet_.size() < 40; ++i) {
        const Body& w = bodies_[i];
        const int area = int(w.tiles.size()), docks = int(w.docks.size()), piers = int(w.piers.size()), yards = int(w.yards.size());
        std::array<int, int(BoatKind::Count)> want{};
        if (w.sea) want = {0, std::clamp(area / 900, 0, 6), 0, std::clamp(area / 1500, 0, 4), std::clamp(area / 2500, 0, 3) + docks * 2, std::min(6, piers * 2) + (piers == 0 && area > 6000), area > 3000 ? 1 + (docks > 0) : 0, std::min(4, yards * 2), std::min(4, yards * 2)};
        else if (area >= 25) want = {std::clamp(area / 60, 1, 3), std::clamp(area / 130, 0, 3), w.widest <= 3 && area > 60 ? std::clamp(area / 120, 1, 3) : 0, 0, docks, w.widest >= 3 ? std::min(3, piers) : 0, 0, 0, 0};
        for (int k = 0; k < int(BoatKind::Count); ++k)
            for (int made = have[i][size_t(k)], tries = 0; made < want[size_t(k)] && tries < 60; ++tries) {
                const Coord c = w.tiles[size_t(rng_.range(0, area))];
                if (!fits(BoatKind(k), c)) continue;
                Boat b{BoatKind(k), rng_.range(0, 3), int32_t(i), {float(c.x) + 0.5f, grid.getWaterLevel(c), float(c.z) + 0.5f}, rng_.range(0.0f, 360.0f), 0.0f, rng_.range(0.0f, 5.0f), rng_.range(0.0f, 9.0f), 0.0f, {}, 0};
                fleet_.push_back(std::move(b)); ++made;
            }
    }
}

void Boats::update(const WorldGrid& grid, float dt, float wind) {
    clock_ += dt;
    batch_.begin();
    int routes = 0;
    for (Boat& b : fleet_) {
        const float pace = kPace[int(b.kind)] * (b.kind == BoatKind::Sailing ? 0.6f + 0.8f * wind : 1.0f);
        float want = 0.0f;
        if (b.wait > 0.0f) b.wait -= dt;
        else if (b.next >= b.way.size()) {
            // Somewhere else to go; working boats call at the docks. One search
            // a frame is plenty.
            if (routes < 1) {
                ++routes;
                const Body& w = bodies_[size_t(b.body)];
                const bool works = b.kind == BoatKind::Trawler || b.kind == BoatKind::Ferry || b.kind >= BoatKind::Destroyer;
                const std::vector<Coord>& home = b.kind == BoatKind::Ferry ? w.piers : b.kind >= BoatKind::Destroyer ? w.yards : w.docks;
                bool docking = works && !home.empty() && rng_.chance(b.kind == BoatKind::Ferry ? 0.7f : b.kind >= BoatKind::Destroyer ? 0.3f : 0.5f), ok = false;
                for (int t = 0; t < 12 && !ok; ++t) {
                    Coord to = w.tiles[size_t(rng_.range(0, int(w.tiles.size())))];
                    if (docking) { to = home[size_t(rng_.range(0, int(home.size())))]; docking = false; }
                    ok = fits(b.kind, to) && route(b, to);
                    if (ok) break;
                    if (t > 3) t += 4;       // a hopeless spot: do not search all night
                }
                if (!ok) b.wait = 6.0f;
            }
        } else {
            // Steer for a point some way ahead, but only if the line to it is clear.
            const auto clear = [&](Coord to) {
                const Vec3 d{float(to.x) + 0.5f - b.at.x, 0, float(to.z) + 0.5f - b.at.z};
                const int n = int(d.length() * 2.0f) + 1;
                for (int i = 1; i <= n; ++i) { const float t = float(i) / float(n); if (!fits(b.kind, {int(std::floor(b.at.x + d.x * t)), int(std::floor(b.at.z + d.z * t))})) return false; }
                return true;
            };
            size_t ahead = b.next;
            while (ahead + 1 < b.way.size() && ahead < b.next + 5 && clear(b.way[ahead + 1])) ++ahead;
            const Vec3 to{float(b.way[ahead].x) + 0.5f - b.at.x, 0, float(b.way[ahead].z) + 0.5f - b.at.z};
            const float off = std::fmod(std::atan2(to.x, to.z) * kRad2Deg - b.heading + 540.0f, 360.0f) - 180.0f;
            const float swing = 70.0f / (0.8f + boatmesh::length(b.kind));
            b.heading += clampf(off, -swing * dt, swing * dt);
            // Slow right down to come about, and gently in to the end.
            want = pace * clampf(1.15f - std::fabs(off) / 60.0f, 0.0f, 1.0f);
            if (ahead + 1 == b.way.size()) want = std::min(want, 0.08f + to.length() * 0.5f);
            for (size_t k = b.next; k < b.way.size() && k <= ahead; ++k) {
                const Vec3 g{float(b.way[k].x) + 0.5f - b.at.x, 0, float(b.way[k].z) + 0.5f - b.at.z};
                if (g.length() < 0.6f) b.next = k + 1;
            }
            if (b.next >= b.way.size()) b.wait = rng_.range(4.0f, b.kind == BoatKind::Rowing ? 20.0f : 14.0f);
        }
        b.speed += clampf(want - b.speed, -0.4f * dt, 0.25f * dt);
        const float a = b.heading * kDeg2Rad;
        const Vec3 step = b.at + Vec3{std::sin(a), 0, std::cos(a)} * (b.speed * dt);
        // Never up the beach, whatever the helm says.
        if (fits(b.kind, {int(std::floor(step.x)), int(std::floor(step.z))})) { b.at.x = step.x; b.at.z = step.z; }
        else { b.speed = 0.0f; b.next = b.way.size(); }
        const Coord c{int(std::floor(b.at.x)), int(std::floor(b.at.z))};
        b.at.y += (grid.getWaterLevel(c) - b.at.y) * std::min(1.0f, dt * 2.0f);
        // Small boats dance; big ones barely stir.
        const float size = boatmesh::length(b.kind), sway = (bodies_[size_t(b.body)].sea ? 1.0f : 0.4f) * (0.5f + wind) / (0.6f + size);
        b.phase += dt * 1.9f / std::sqrt(0.6f + size);
        const float roll = std::sin(b.phase * 1.3f) * 3.6f * sway + (b.kind == BoatKind::Sailing ? 9.0f * std::min(1.0f, b.speed / 0.5f) : 0.0f), pitch = std::sin(b.phase) * 2.6f * sway - (b.kind == BoatKind::Motorboat ? b.speed * 5.0f : 0.0f);
        // Submarines go under once they are well out, and come up to turn for home.
        if (b.kind == BoatKind::Submarine) { const bool deep = room(c) >= 7 && std::fmod(b.phase * 0.02f + float(b.look) * 0.3f, 1.0f) > 0.45f && b.speed > 0.2f; b.sunk += ((deep ? 0.72f : 0.0f) - b.sunk) * std::min(1.0f, dt * 0.35f); }
        batch_.place(models_[int(b.kind)][b.look], Mat4::translation(b.at + Vec3{0, -b.sunk + std::sin(b.phase * 0.9f) * 0.03f * sway, 0}) * Mat4::rotationY(a) * Mat4::rotationX(pitch * kDeg2Rad) * Mat4::rotationZ(-roll * kDeg2Rad));
    }
    batch_.upload();
}

void Boats::effects(Particles& p, float night) const {
    for (const Boat& b : fleet_) {
        const float a = b.heading * kDeg2Rad, size = boatmesh::length(b.kind);
        const Vec3 fwd{std::sin(a), 0, std::cos(a)}, side{fwd.z, 0, -fwd.x};
        const float go = std::min(1.0f, b.speed / 0.5f);
        if (go > 0.15f && b.kind != BoatKind::Rowing && b.sunk < 0.4f) {
            // Foam at the bow, and a spreading trail astern.
            const float beam = size * 0.12f + 0.05f;
            for (int i = 0; i < 9; ++i) {
                const float t = float(i) / 9.0f, back = size * (0.42f + t * 1.3f);
                for (float e : {-1.0f, 1.0f})
                    p.sprite(b.at - fwd * back + side * (e * beam * (0.5f + t * 1.5f)) + Vec3{0, 0.03f, 0}, 0.07f + size * 0.035f + t * 0.1f, Color{0.92f, 0.96f, 0.98f, 0.30f * go * (1.0f - t)}, 0.0f, float(i) * 1.7f + e + b.phase * 0.05f);
            }
            for (float e : {-1.0f, 1.0f}) p.sprite(b.at + fwd * (size * 0.4f) + side * (e * beam * 0.5f) + Vec3{0, 0.03f, 0}, 0.05f + size * 0.03f, Color{0.95f, 0.98f, 1.0f, 0.34f * go}, 0.0f, e * 3.0f);
        }
        if (b.kind == BoatKind::Container || b.kind == BoatKind::Ferry) {
            const bool ship = b.kind == BoatKind::Container;
            const Vec3 funnel = b.at - fwd * (ship ? 2.35f : 0.42f) + Vec3{0, ship ? 1.2f : 0.98f, 0};
            for (int i = 0; i < 6; ++i) { const float t = std::fmod(clock_ * 0.35f + float(i) / 6.0f, 1.0f); p.sprite(funnel - fwd * t * 0.9f + Vec3{0, t * 0.8f, 0}, 0.07f + 0.26f * t, Color{0.36f, 0.36f, 0.37f, 0.28f * (1.0f - t) * (0.3f + go)}, 0.0f, float(i) + t); }
        }
        if (night > 0.25f && b.kind != BoatKind::Rowing && b.sunk < 0.2f) {
            const float up = size * 0.1f + 0.14f;
            p.sprite(b.at + side * (size * 0.12f) + Vec3{0, up, 0}, 0.1f, Color{0.2f, 1.0f, 0.4f, 0.8f * night}, 1.0f, -1.0f);
            p.sprite(b.at - side * (size * 0.12f) + Vec3{0, up, 0}, 0.1f, Color{1.0f, 0.2f, 0.12f, 0.8f * night}, 1.0f, -1.0f);
            p.sprite(b.at + Vec3{0, b.kind == BoatKind::Sailing ? 1.66f : up * 2.2f, 0}, 0.13f, Color{1.0f, 0.96f, 0.85f, 0.9f * night}, 1.0f, -1.0f);
        }
    }
}

int Boats::countOf(BoatKind k) const { return int(std::count_if(fleet_.begin(), fleet_.end(), [&](const Boat& b) { return b.kind == k; })); }
int Boats::aground(const WorldGrid& grid) const {
    int n = 0;
    for (const Boat& b : fleet_) n += !grid.inBounds(int(b.at.x), int(b.at.z)) || !grid.at(int(b.at.x), int(b.at.z)).isWater() || !fits(b.kind, {int(b.at.x), int(b.at.z)});
    return n;
}
std::vector<Boats::Sighting> Boats::sightings() const { std::vector<Sighting> s; for (const Boat& b : fleet_) s.push_back({b.kind, b.at}); return s; }

} // namespace cityscape
