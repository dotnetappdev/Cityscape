#include "agents/countryside.h"
#include "mesh/vehicle_mesh.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
float hash(int a, int b) { const float v = std::sin(float(a) * 12.9898f + float(b) * 78.233f) * 43758.5453f; return v - std::floor(v); }

void limb(MeshBuilder& mb, const Vec3& a, const Vec3& b, float ra, float rb, const Color& c) {
    const Vec3 d = b - a; const float len = d.length();
    mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg);
    mb.addCylinder(Vec3{}, ra, rb, len, 7, c, true); mb.popMatrix();
}
// Something on four legs, head down to graze or up to look at you.
void beast(MeshBuilder& mb, float s, const Color& coat, const Color& patch, const Color& face, bool wool, bool grazing, float neck, Rng& rng) {
    mb.pushMatrix(); mb.scale(s * 0.62f); mb.pushSurface(surfaces::Foliage);
    const float belly = wool ? 0.42f : 0.46f;
    for (float x : {-0.12f, 0.12f}) for (float z : {-0.3f, 0.28f}) { limb(mb, {x, belly, z}, {x, 0.2f, z + 0.01f}, 0.055f, 0.034f, wool ? face : coat); limb(mb, {x, 0.21f, z + 0.01f}, {x, 0.0f, z}, 0.032f, 0.036f, wool ? face : palette::shade(coat, 0.2f)); }
    mb.addFacetedSphere({0, 0.6f, 0.0f}, {0.21f, 0.2f, 0.46f}, 8, 14, coat, wool ? 0.03f : 0.0f, wool ? &rng : nullptr);
    mb.addFacetedSphere({0, 0.63f, 0.26f}, {0.18f, 0.19f, 0.22f}, 7, 12, coat, wool ? 0.03f : 0.0f, wool ? &rng : nullptr);
    if (!wool) for (int i = 0; i < 4; ++i) { const float e = rng.sign(); mb.addFacetedSphere({e * 0.13f, rng.range(0.58f, 0.72f), rng.range(-0.3f, 0.3f)}, {0.1f, rng.range(0.07f, 0.12f), rng.range(0.09f, 0.16f)}, 5, 9, patch); }
    const Vec3 poll = grazing ? Vec3{0, 0.32f - neck * 0.1f, 0.62f + neck * 0.2f} : Vec3{0, 0.84f + neck, 0.52f + neck * 0.4f};
    limb(mb, {0, 0.66f, 0.36f}, poll, 0.13f, 0.08f, coat);
    const Vec3 nose = poll + (grazing ? Vec3{0, -0.2f, 0.1f} : Vec3{0, -0.08f, 0.22f});
    limb(mb, poll, nose, 0.085f, 0.055f, face); mb.addFacetedSphere(nose, {0.058f, 0.045f, 0.05f}, 5, 8, wool ? palette::shade(face, 0.2f) : palette::hex("C99A8C"));
    for (float e : {-1.0f, 1.0f}) { mb.addFacetedSphere(poll + Vec3{e * 0.12f, 0.02f, -0.02f}, {0.065f, 0.022f, 0.035f}, 4, 7, face); if (!wool && neck < 0.05f) limb(mb, poll + Vec3{e * 0.05f, 0.05f, 0}, poll + Vec3{e * 0.1f, 0.14f, 0.03f}, 0.014f, 0.004f, palette::hex("E3DCC8")); }
    limb(mb, {0, 0.72f, -0.44f}, {0, wool ? 0.5f : 0.3f, -0.5f}, 0.018f, wool ? 0.03f : 0.012f, neck > 0.05f ? patch : coat);
    mb.popSurface(); mb.popMatrix();
}
}

void Countryside::initialise(int32_t seed) {
    rng_.reseed(seed); machines_.clear(); print_ = 0;
    if (!batch_.empty()) return;
    for (int i = 0; i < 2; ++i) tractor_[i] = batch_.add([&](MeshBuilder& mb) { vehiclemesh::build(mb, VehicleKind::Tractor, 71 + i * 5); });
    combine_ = batch_.add([](MeshBuilder& mb) { mb.scale(0.72f); vehiclemesh::build(mb, VehicleKind::Harvester, 5); });
    plough_ = batch_.add([](MeshBuilder& mb) {
        mb.scale(scale::kStreet);
        const Color red = palette::hex("B5352F"), steel = palette::hex("9AA1A6");
        mb.pushSurface(surfaces::Paint); mb.addBox({0, 0.17f, -0.62f}, {0.5f, 0.03f, 0.05f}, red); mb.addBox({0, 0.17f, -0.76f}, {0.5f, 0.03f, 0.03f}, red); mb.addBox({0, 0.18f, -0.52f}, {0.04f, 0.03f, 0.24f}, red);
        for (int i = 0; i < 6; ++i) { mb.pushMatrix(); mb.translate({(float(i) - 2.5f) * 0.09f, 0.075f, -0.66f - 0.05f * float(i % 2)}); mb.rotateZ(90.0f); mb.rotateX(18.0f); mb.addCylinder({0, -0.006f, 0}, 0.07f, 0.07f, 0.012f, 14, steel, true, true); mb.popMatrix(); }
        mb.popSurface();
    });
    Rng r(9);
    const Color white = palette::hex("EDEAE2"), black = palette::hex("25211E"), brown = palette::hex("7A4A2E");
    cow_[0] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.36f, white, black, black, false, true, 0, r); });
    cow_[1] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.36f, white, black, white, false, false, 0, r); });
    cow_[2] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.35f, brown, brown, white, false, true, 0, r); });
    cow_[3] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.24f, brown, white, white, false, false, 0, r); });
    sheep_[0] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.24f, palette::hex("E6DFCF"), white, black, true, true, 0, r); });
    sheep_[1] = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.24f, palette::hex("EAE4D6"), white, palette::hex("D8CDB8"), true, false, 0, r); });
    horse_ = batch_.add([&](MeshBuilder& mb) { beast(mb, 0.40f, palette::hex("6B3F26"), palette::hex("2A1B12"), palette::hex("6B3F26"), false, false, 0.12f, r); });
    hen_ = batch_.add([](MeshBuilder& mb) { mb.scale(0.6f); const Color c = palette::hex("B5652F"); mb.addFacetedSphere({0, 0.05f, 0}, {0.026f, 0.026f, 0.036f}, 5, 9, c); mb.addFacetedSphere({0, 0.082f, 0.032f}, Vec3{0.014f}, 4, 7, c); mb.addBox({0, 0.098f, 0.032f}, {0.004f, 0.012f, 0.016f}, palette::hex("C8302A")); mb.addBox({0, 0.081f, 0.049f}, {0.005f, 0.005f, 0.01f}, palette::hex("E2B93B")); mb.addBox({0, 0.075f, -0.034f}, {0.012f, 0.034f, 0.012f}, palette::shade(c, 0.2f)); for (float e : {-0.01f, 0.01f}) mb.addBox({e, 0.014f, 0}, {0.004f, 0.028f, 0.004f}, palette::hex("E2B93B")); });
}

void Countryside::follow(const WorldGrid& grid, const BuildingRegistry& buildings) {
    // Farms and field tiles, counted: nothing to do while neither changes.
    size_t print = 17;
    const auto field = [&](int x, int z) { if (!grid.inBounds(x, z)) return false; const Tile& t = grid.at(x, z); return t.zone == ZoneType::Farmland && t.buildingId < 0 && !t.hasRoad() && !t.isWater() && !(t.flags & TF_Rail); };
    std::vector<Coord> yards;
    for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.isComplete() && (b.def->id == "farmhouse" || b.def->id == "barn")) { yards.push_back({int(b.worldCentre.x), int(b.worldCentre.z)}); print = print * 31 + size_t(b.id); }
    for (int z = 0; z < grid.depth(); ++z) for (int x = 0; x < grid.width(); ++x) if (field(x, z)) print = print * 33 + size_t(z * grid.width() + x);
    if (print == print_) return;
    print_ = print;
    machines_.clear();
    std::vector<char> worked(size_t(grid.width()) * size_t(grid.depth()), 0);
    for (const Coord& y : yards) {
        if (machines_.size() >= 14) break;
        // The nearest strip of field nobody is on yet, three tiles wide or more.
        Coord start = Coord::invalid(); int near = 1 << 30;
        for (int dz = -12; dz <= 12; ++dz) for (int dx = -12; dx <= 12; ++dx) {
            const int x = y.x + dx, z = y.z + dz;
            if (!field(x, z) || !field(x + 1, z) || !field(x - 1, z) || worked[size_t(z * grid.width() + x)]) continue;
            if (dx * dx + dz * dz < near) { near = dx * dx + dz * dz; start = {x, z}; }
        }
        if (!start.valid()) continue;
        Machine m; bool right = true;
        int x0 = start.x, x1 = start.x, z = start.z;
        while (field(x0 - 1, z) && start.x - x0 < 9) --x0;
        while (field(x1 + 1, z) && x1 - start.x < 9) ++x1;
        for (int rows = 0; rows < 7; ++rows, ++z) {
            // As much of the row above as carries on into this one.
            int a = x0, b = x1;
            while (a <= b && !field(a, z)) ++a;
            int e = a; while (e <= b && field(e, z) && !worked[size_t(z * grid.width() + e)]) ++e;
            b = e - 1;
            if (b - a < 2) break;
            x0 = a; x1 = b;
            for (int x = a; x <= b; ++x) worked[size_t(z * grid.width() + x)] = 1;
            for (float lane : {0.27f, 0.73f}) {          // two passes to a tile
                const float l = float(a) + 0.35f, r = float(b) + 0.65f, at = float(z) + lane;
                m.way.push_back({right ? l : r, 0, at}); m.way.push_back({right ? r : l, 0, at});
                right = !right;
            }
        }
        if (m.way.size() < 4) continue;
        // Back again the way it came, so it never has to jump.
        for (size_t i = m.way.size(); i-- > 1;) m.way.push_back(m.way[i - 1]);
        for (size_t i = 1; i < m.way.size(); ++i) m.length += (m.way[i] - m.way[i - 1]).length();
        m.kind = int(machines_.size()) % 2; m.along = rng_.range(0.0f, m.length);
        machines_.push_back(std::move(m));
    }
}

std::vector<Vec3> Countryside::working() const { std::vector<Vec3> v; for (const Machine& m : machines_) if (m.busy) v.push_back(m.at); return v; }

void Countryside::update(const WorldGrid& grid, const BuildingRegistry& buildings, float hour, int month, const Vec3& eye, float dt) {
    clock_ += dt; animals_ = 0;
    batch_.begin();
    const bool light = hour >= 6.0f && hour < 20.0f, harvest = month >= 8 && month <= 10;
    for (size_t i = 0; i < machines_.size(); ++i) {
        Machine& m = machines_[i];
        m.busy = light;
        if (light) m.along = std::fmod(m.along + dt * 0.55f, m.length);
        const auto at = [&](float d) { d = std::fmod(d + m.length, m.length); for (size_t k = 1; k < m.way.size(); ++k) { const float leg = (m.way[k] - m.way[k - 1]).length(); if (d <= leg) return lerp(m.way[k - 1], m.way[k], leg > 0 ? d / leg : 0.0f); d -= leg; } return m.way.back(); };
        Vec3 p{}, q{};
        for (int k = -2; k <= 2; ++k) { p += at(m.along + float(k) * 0.1f); q += at(m.along + 0.22f + float(k) * 0.1f); }
        p = p / 5.0f; q = q / 5.0f;
        if ((q - p).length() > 0.02f) m.heading = std::atan2(q.x - p.x, q.z - p.z);
        p.y = grid.sampleHeight(p.x, p.z) + 0.02f; m.at = p;
        const float a = grid.sampleHeight(p.x + std::sin(m.heading) * 0.2f, p.z + std::cos(m.heading) * 0.3f), b = grid.sampleHeight(p.x - std::sin(m.heading) * 0.3f, p.z - std::cos(m.heading) * 0.3f);
        const Mat4 t = Mat4::translation(p) * Mat4::rotationY(m.heading) * Mat4::rotationX(-std::atan2(a - b, 0.6f)) * Mat4::scaling({0.95f, 0.95f, 0.95f});
        if (harvest && i % 2 == 0) batch_.place(combine_, t);
        else { batch_.place(tractor_[m.kind], t); batch_.place(plough_, t); }
    }
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete() || (b.worldCentre - eye).length() > 110.0f) continue;
        const std::string& id = b.def->id;
        const bool cows = id == "pasture_cows", sheep = id == "pasture_sheep", horses = id == "stable", hens = id == "farmhouse";
        if (!cows && !sheep && !horses && !hens) continue;
        const int n = cows ? 8 : sheep ? 14 : horses ? 2 : 5;
        for (int i = 0; i < n; ++i, ++animals_) {
            // Each wanders between spots of its own, standing a while at each.
            const float slow = hens ? 9.0f : 26.0f, u = clock_ / slow + hash(b.id, i) * 7.0f, move = clampf((u - std::floor(u)) * (hens ? 3.0f : 4.0f), 0.0f, 1.0f); const int k = int(u);
            const float w = float(b.sizeX()) - 0.7f, d = float(b.sizeZ()) - 0.7f;
            const auto spot = [&](int s) { return hens ? Vec3{(hash(b.id + i, s) - 0.5f) * w, 0, d * 0.5f * (0.8f + 0.3f * hash(i, s + 9))} : Vec3{(hash(b.id * 7 + i * 3, s) - 0.5f) * w, 0, (hash(b.id * 5 + i, s + 17) - 0.5f) * d}; };
            const Vec3 from = spot(k), to = spot(k + 1), at = b.worldCentre + lerp(from, to, move), run = to - from;
            const float turn = std::atan2(run.x, run.z);
            const bool still = move >= 1.0f;
            const int model = cows ? cow_[still ? (i % 4 == 3 ? 3 : i % 2 * 2) : 1] : sheep ? sheep_[still && i % 3 ? 0 : 1] : horses ? horse_ : hen_;
            batch_.place(model, Mat4::translation({at.x, std::max(b.worldCentre.y + 0.03f, grid.sampleHeight(at.x, at.z)), at.z}) * Mat4::rotationY(turn + (still ? std::sin(clock_ * 0.2f + float(i)) * 0.25f : 0.0f)));
        }
    }
    batch_.upload();
}

void Countryside::effects(Particles& p) const {
    for (const Machine& m : machines_) {
        if (!m.busy) continue;
        const Vec3 back{-std::sin(m.heading), 0, -std::cos(m.heading)};
        for (int i = 0; i < 5; ++i) { const float t = std::fmod(clock_ * 0.7f + float(i) / 5.0f, 1.0f); p.sprite(m.at + back * (0.5f + t * 0.8f) + Vec3{0, 0.06f + t * 0.2f, 0}, 0.1f + 0.22f * t, Color{0.62f, 0.52f, 0.38f, 0.3f * (1.0f - t)}, 0.0f, float(i) + t); }
    }
}

} // namespace cityscape
