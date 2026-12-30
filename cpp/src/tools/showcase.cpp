#include "tools/showcase.h"
#include "agents/boats.h"
#include "mesh/citizen_mesh.h"
#include "mesh/humans.h"
#include "mesh/vehicle_mesh.h"
#include "mesh/nature.h"
#include "mesh/building_mesh.h"
#include "mesh/crop_mesh.h"
#include "farming/crop_def.h"
#include "buildings/building_database.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cityscape::showcase {
namespace {

// A plain slab for the subjects to stand on, so their silhouettes are not
// confused with terrain behind them.
void addGround(MeshBuilder& mb, float width, float depth) {
    mb.addFlatQuad({width * 0.5f - 0.5f, 0.0f, 0.0f}, width + 6.0f, depth,
                   palette::hex("7B9E5C"));
}

} // namespace

// Builds every definition at several seeds and reports any mesh whose extent
// is wildly out of proportion to its footprint, or whose vertices are not
// finite. A single stray vertex produces one enormous triangle, which is
// obvious on screen but almost impossible to attribute by eye.
// Every closed primitive must have its faces pointing outwards. Ones wound the
// other way are culled, and a building simply loses its roof: no crash, no
// warning, just a town of open boxes.
int auditWinding() {
    int problems = 0;
    const Color c{0.5f, 0.5f, 0.5f, 1.0f};
    auto check = [&](const char* name, const Vec3& inside, auto build) {
        MeshBuilder m;
        build(m);
        const auto& v = m.vertices();
        int bad = 0;
        for (size_t i = 0; i + 2 < v.size(); i += 3) {
            const Vec3 g = (v[i].position + v[i + 1].position + v[i + 2].position) * (1.0f / 3.0f) - inside;
            const Vec3 n = v[i].normal;
            if (g.x * n.x + g.y * n.y + g.z * n.z < -1e-5f) ++bad;
        }
        if (bad > 0) {
            std::printf("  %-18s %d faces inside out\n", name, bad);
            ++problems;
        }
    };
    const Vec3 mid{0.0f, 0.5f, 0.0f}, low{0.0f, 0.2f, 0.0f}, o{};
    check("box",       mid, [&](MeshBuilder& m) { m.addGroundedBox(o, {1, 1, 1}, c); });
    check("chamfered", mid, [&](MeshBuilder& m) { m.addChamferedBox(o, {1, 1, 1}, 0.1f, c); });
    for (bool z : {false, true}) {
        check("gable",      low, [&](MeshBuilder& m) { m.addGableRoof(o, {1, 0, 1}, 0.6f, c, z); });
        check("gable+wall", low, [&](MeshBuilder& m) { m.addGableRoof(o, {1, 0, 1}, 0.6f, c, z, 0.05f, c); });
    }
    check("hip",      low, [&](MeshBuilder& m) { m.addHipRoof(o, {1, 0, 1}, 0.6f, c); });
    check("pyramid",  low, [&](MeshBuilder& m) { m.addPyramid(o, {1, 0, 1}, 0.6f, c); });
    check("cylinder", mid, [&](MeshBuilder& m) { m.addCylinder(o, 0.5f, 0.4f, 1.0f, 8, c, true, true); });
    check("cone",     low, [&](MeshBuilder& m) { m.addCone(o, 0.5f, 1.0f, 8, c); });
    check("sphere",   o,   [&](MeshBuilder& m) { m.addFacetedSphere(o, {0.5f, 0.5f, 0.5f}, 4, 8, c); });
    return problems;
}

int auditBuildings() {
    int problems = auditWinding();
    MeshBuilder probe;

    for (const BuildingDef& def : buildingdb::all()) {
        if (def.isZoneTool || def.isCityTool || def.isRoadTool) continue;

        for (int s = 0; s < 6; ++s) {
            probe.clear();
            buildingmesh::build(probe, def, 7000 + s * 991);
            if (probe.empty()) {
                std::printf("  %-18s seed %d: produced no geometry\n", def.id.c_str(), s);
                ++problems;
                continue;
            }

            Vec3 lo = probe.vertices()[0].position;
            Vec3 hi = lo;
            bool finite = true;
            for (const Vertex& v : probe.vertices()) {
                if (!std::isfinite(v.position.x) || !std::isfinite(v.position.y) ||
                    !std::isfinite(v.position.z)) { finite = false; break; }
                lo = minv(lo, v.position);
                hi = maxv(hi, v.position);
            }
            if (!finite) {
                std::printf("  %-18s seed %d: non-finite vertex\n", def.id.c_str(), s);
                ++problems;
                continue;
            }

            // Hunt for large, very pale, near-ground triangles: the signature
            // of a stray slab sitting in the street.
            const auto& idx = probe.indices();
            const auto& vtx = probe.vertices();
            for (size_t t = 0; t + 2 < idx.size(); t += 3) {
                const Vertex& a = vtx[idx[t]];
                const Vertex& b = vtx[idx[t + 1]];
                const Vertex& c = vtx[idx[t + 2]];
                if (a.position.y > 0.3f || b.position.y > 0.3f || c.position.y > 0.3f) continue;
                const float area = cross(b.position - a.position,
                                         c.position - a.position).length() * 0.5f;
                if (area < 1.2f) continue;
                if (def.id == "swimming_pool") continue;   // white poolside tiles, on purpose
                const uint32_t col = a.color;
                const int r = int(col & 0xFF), g = int((col >> 8) & 0xFF),
                          bl = int((col >> 16) & 0xFF);
                if (r > 215 && g > 215 && bl > 215) {
                    std::printf("  %-18s seed %d: pale ground triangle, area %.1f, rgb %d,%d,%d\n",
                                def.id.c_str(), s, area, r, g, bl);
                    ++problems;
                    break;
                }
            }

            const Vec3 size = hi - lo;
            // A building may overhang its plot a little -- canopies, roof
            // eaves, chimneys -- but not by multiples of it.
            const float allowedX = float(def.sizeX) * 2.0f + 4.0f;
            const float allowedZ = float(def.sizeZ) * 2.0f + 4.0f;
            const float allowedY = 32.0f;
            if (size.x > allowedX || size.z > allowedZ || size.y > allowedY) {
                std::printf("  %-18s seed %d: extent %.1f x %.1f x %.1f for a %dx%d plot\n",
                            def.id.c_str(), s, size.x, size.y, size.z, def.sizeX, def.sizeZ);
                ++problems;
            }
        }
    }
    std::printf("audit: %d problem%s\n", problems, problems == 1 ? "" : "s");
    return problems;
}

bool build(const std::string& name, MeshBuilder& mb, float& widthOut, float& depthOut) {
    depthOut = 1.0f;
    if (name == "audit") {
        auditBuildings();
        widthOut = 1.0f;
        return true;
    }

    if (name.rfind("cast", 0) == 0) {
        // Everybody in people/cast.bin; "cast1" is the second lot of ten, facing.
        // "cast@9" is number nine alone.
        const bool one = name.size() > 5 && name[4] == '@'; const int from = one ? std::atoi(name.c_str() + 5) : std::atoi(name.c_str() + 4) * 10, to = std::min(humans::castCount(), from + (one ? 1 : 10)); float x = 0.12f;
        for (int i = from; i < to; ++i) { humans::Outfit w; w.cast = i; w.castDress = w.castHair = name.find('+') == std::string::npos ? 0 : std::atoi(name.c_str() + name.find('+')); if (name.find(',') != std::string::npos) w.castHair = std::atoi(name.c_str() + name.find(',') + 1); humans::Stance st; st.still = true; for (int s = 0; s < 2; ++s) { st.elbow[s] = 0.25f; st.splay[s] = 0.10f; } mb.pushMatrix(); mb.translate({x, 0, 0.1f}); mb.scale(0.52f); humans::build(mb, {}, w, st, 2); mb.popMatrix(); x += 0.235f; }
        widthOut = one ? 0.24f : x; depthOut = 0.2f; return true;
    }
    if (name.rfind("vehicle:", 0) == 0) {
        // The kinds asked for by number, each from in front and from behind.
        float x = 0.0f, deepest = 0.0f; size_t at = 8; int each = 0;
        while (at < name.size()) {
            const int k = std::atoi(name.c_str() + at); at = name.find(',', at); at = at == std::string::npos ? name.size() : at + 1;
            const float l = vehiclemesh::rawLength(VehicleKind(k)) * 0.408f;
            for (int v = 0; v < 2; ++v) { x += l * 0.46f + 0.05f; mb.pushMatrix(); mb.translate({x, 0.0f, 0.5f}); mb.rotateY(v ? 145.0f : 35.0f); vehiclemesh::gCrewed = !v; vehiclemesh::build(mb, VehicleKind(k), vehiclemesh::seedFor(VehicleKind(k), each, 1 + each % 5), name.back() == '-' ? 0 : 1); mb.popMatrix(); x += l * 0.46f + 0.05f; } ++each;
            deepest = std::max(deepest, l);
        }
        widthOut = x; depthOut = 1.0f;
        return true;
    }
    if (name == "vehicles") {
        // Every kind, two of each, nose to the camera.
        const int n = int(VehicleKind::Count);
        for (int k = 0; k < n; ++k)
            for (int v = 0; v < 2; ++v) {
                mb.pushMatrix();
                mb.translate({float(k % 9) * 0.85f + 0.6f + float(v) * 0.4f, 0.0f, float(k / 9) * 2.3f + 1.3f});
                vehiclemesh::build(mb, VehicleKind(k), 3000 + k * 131 + v * 17);
                mb.popMatrix();
            }
        widthOut = 8.4f; depthOut = 7.2f;
        return true;
    }
    if (name == "people") {
        // Two rows of people, the back row walking.
        for (int i = 0; i < 18; ++i) {
            const bool back = i >= 9;
            mb.pushMatrix();
            mb.translate({float(i % 9) * 0.24f + 0.2f, 0.0f, back ? 0.2f : 0.75f});
            mb.rotateY(back ? 55.0f : float(i % 3 - 1) * 16.0f);
            citizenmesh::build(mb, CitizenRole(i % 9), 6000 + ((i % 9) * 8 + (back ? 3 : 1)) * 97, back ? i % 9 + 1 : citizenmesh::kStand, 1);
            mb.popMatrix();
        }
        widthOut = 2.3f; depthOut = 1.0f;
        return true;
    }
    if (name.rfind("detail", 0) == 0) {
        // The same eight people at one level of detail: detail0, detail1 or detail2.
        const int d = name.back() - '0'; static const CitizenRole roles[] = {CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Officer, CitizenRole::Worker, CitizenRole::Child, CitizenRole::Shopper, CitizenRole::Resident, CitizenRole::Medic};
        for (int i = 0; i < 8; ++i) { mb.pushMatrix(); mb.translate({float(i) * 0.105f + 0.08f, roles[i] == CitizenRole::Child ? 0.055f : 0.0f, 0.5f}); mb.rotateY(float(i % 3 - 1) * 20.0f); citizenmesh::build(mb, roles[i], 6000 + i * 97, citizenmesh::kStand, d); mb.popMatrix(); }
        widthOut = 0.9f; depthOut = 1.0f; return true;
    }
    if (name.rfind("clip:", 0) == 0) {
        // One recording in eight moments, side on or as the camera turns: "clip:walk:16_15,talk:18_08", a row each.
        std::string list = name.substr(5); int row = 0;
        while (!list.empty()) {
            const size_t cut = list.find(','); std::string one = list.substr(0, cut); list = cut == std::string::npos ? "" : list.substr(cut + 1); const bool side = one[0] != '/'; if (!side) one = one.substr(1);
            motion::Kind kind = one.rfind("run", 0) == 0 ? motion::Kind::Run : one.rfind("stand", 0) == 0 ? motion::Kind::Stand : one.rfind("talk", 0) == 0 ? motion::Kind::Talk : motion::Kind::Walk; const int c = motion::find(kind, one.c_str()); if (c < 0) { std::fprintf(stderr, "no clip %s\n", one.c_str()); return false; }
            citizenmesh::Look l; l.woman = row % 2; MeshBuilder body; citizenmesh::build(body, CitizenRole::Resident, 700 + row * 37, citizenmesh::kStand, 2, nullptr, &l); motion::Posed posed;
            for (int i = 0; i < 8; ++i) { motion::Act act; act.add(c, float(i) / 8.0f, 1); motion::bend(body.features.rig, act, posed); std::vector<Vertex> v = body.vertices(); motion::carry(body.features.rig, posed, v); mb.pushMatrix(); mb.translate({float(i) * 1.9f + 1.0f, 4.3f - float(row) * 4.3f, 0.5f}); mb.rotateY(side ? 80.0f : 20.0f); mb.scale(12.0f); mb.addModel(v, body.indices()); mb.popMatrix(); }
            ++row;
        }
        widthOut = 15.3f; depthOut = 1.0f; return true;
    }
    if (name.rfind("stroll:", 0) == 0) {
        // A line of people at one moment, going past a still camera as the game would move them: "stroll:3.2" is 3.2 seconds in.
        const float now = std::strtof(name.c_str() + 7, nullptr); mb.addFlatQuad({7.5f, 0, 0}, 40, 14, palette::hex("8F938F"));
        struct Who { int seed; bool woman; citizenmesh::Stage stage; bool expecting; int kind; float x, z; }; using citizenmesh::Stage; static const Who all[] = {{737, true, Stage::Adult, false, 0, -1.5f, 0.6f}, {811, false, Stage::Adult, false, 0, 1.2f, 1.8f}, {902, false, Stage::Elder, false, 0, 3.4f, -0.6f}, {955, true, Stage::Adult, true, 0, 5.4f, 1.0f}, {1003, false, Stage::Adult, false, 1, -6.5f, -1.8f}, {848, false, Stage::Adult, false, 2, 10.6f, 0.4f}, {774, true, Stage::Adult, false, 2, 12.6f, 0.4f}};
        for (const Who& w : all) {
            MeshBuilder one; citizenmesh::Look l; l.woman = w.woman; l.stage = w.stage; l.expecting = w.expecting; citizenmesh::build(one, CitizenRole::Resident, w.seed, citizenmesh::kStand, 2, nullptr, &l); const motion::Rig& rig = one.features.rig; const int gait = citizenmesh::gaitOf(w.seed, l), run = motion::runs(uint32_t(w.seed));
            const float phase = w.kind == 0 ? now / motion::seconds(gait) : now / motion::seconds(run), go = w.kind == 0 ? motion::stride(gait) * rig.leg * phase * 12.0f : w.kind == 1 ? motion::stride(run) * rig.leg * phase * 12.0f : 0.0f; const float turnOf = 0.5f + 0.5f * clampf(std::sin(now * kPi / 4.0f + 0.4f) * 3.0f, -1, 1), says = w.kind == 2 ? (w.seed == 848 ? turnOf : 1.0f - turnOf) : 0.0f; const bool talks = says > 0.6f;
            Mood m = citizenmesh::mood(uint32_t(w.seed), now, talks, 0.4f, 0, {}); const motion::Act act = citizenmesh::acting(uint32_t(w.seed), gait, phase, w.kind < 2 ? 1.0f : 0.0f, w.kind == 1 ? 1.0f : 0.0f, says, now);
            std::vector<Vertex> v = one.vertices(); const Features* f = &one.features; const float share = 1; express(v, &f, &share, 1, m, {0, 0.2f, 5}); motion::Posed posed; motion::bend(rig, act, posed); motion::carry(rig, posed, v);
            mb.pushMatrix(); mb.translate({w.x + go, 0, w.z}); mb.rotateY(w.kind < 2 ? 90.0f : w.seed == 848 ? 65.0f : -65.0f); mb.scale(12.0f); mb.addModel(v, one.indices()); mb.popMatrix();
        }
        widthOut = 15.0f; depthOut = 1.0f; return true;
    }
    if (name.rfind("mood:", 0) == 0) {
        // Four people at one moment, just as the game would have them: two talking, two listening. "mood:3.2" is 3.2 seconds in.
        const float now = std::strtof(name.c_str() + 5, nullptr);
        for (int i = 0; i < 4; ++i) {
            MeshBuilder one; citizenmesh::Look l; l.woman = i % 2; citizenmesh::build(one, CitizenRole::Resident, i == 0 ? 774 : i == 1 ? 737 : i == 2 ? 848 : 811, i % 3 ? citizenmesh::kStand : citizenmesh::kTalk, 2, nullptr, &l); const float yaw = float(i) * -14.0f + 21.0f, a = yaw * kDeg2Rad;
            const Mood m = citizenmesh::mood(uint32_t(i) * 77u + 3u, now, i % 3 == 0, i == 1 ? 0.8f : i == 2 ? -0.5f : 0.3f, 0.8f, {}); std::vector<Vertex> v = one.vertices(); const Features* f = &one.features; const float all = 1.0f; express(v, &f, &all, 1, m, {-std::sin(a) * 1.0f, 0.33f, std::cos(a) * 1.0f});
            const float top = f->centre[0].y; mb.pushMatrix(); mb.translate({float(i) * 0.82f + 0.4f, 1.0f, 0.5f}); mb.rotateY(yaw); mb.scale(12.0f); mb.translate({0, -top, 0}); mb.addModel(v, one.indices()); mb.popMatrix();
        }
        widthOut = 3.26f; depthOut = 1.0f; return true;
    }
    if (name.rfind("heads", 0) == 0) {
        // Six people close to, five times over: at rest, smiling, cross, talking, and with their eyes shut looking aside. "heads3" is one row.
        const int row = name.size() > 5 ? name[5] - '0' : 0; static const CitizenRole roles[] = {CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Officer, CitizenRole::Resident, CitizenRole::Resident};
        for (int i = 0; i < 6; ++i) {
            MeshBuilder one; citizenmesh::Look l; l.woman = i % 2; l.stage = i == 5 ? citizenmesh::Stage::Elder : citizenmesh::Stage::Adult; citizenmesh::build(one, roles[i], (name.size() > 6 ? 900 : 700) + i * 37, citizenmesh::kStand, 2, nullptr, &l);
            Mood m; m.target = {0, 0.33f, 5}; m.looks = row == 4 ? 0.0f : 1.0f; if (row == 1) m.w[Features::Grin] = 0.85f; if (row == 2) m.w[Features::Cross] = 0.9f; if (row == 3) { m.w[i % 2 ? Features::Open : Features::Purse] = 0.8f; m.w[Features::Brows] = 0.7f; } if (row == 4) m.w[Features::Blink] = 1.0f; if (row == 5) { m.looks = 0; m.yaw = i % 2 ? 0.45f : -0.45f; m.pitch = -0.1f; }
            std::vector<Vertex> v = one.vertices(); const Features* f = &one.features; const float all = 1.0f; const float yaw = row == 6 ? 65.0f : row == 7 ? 180.0f : float(i % 3 - 1) * 22.0f; const float a = yaw * kDeg2Rad; const Vec3 t{-std::sin(a) * 5.0f, 0.33f, std::cos(a) * 5.0f}; express(v, &f, &all, 1, m, t);
            const float top = f->centre[0].y; mb.pushMatrix(); mb.translate({float(i) * 0.75f + 0.4f, 1.0f, 0.5f}); mb.rotateY(yaw); mb.scale(12.0f); mb.translate({0, -top, 0}); std::vector<Vertex> w; std::vector<uint32_t> o; mb.addModel(v, one.indices()); mb.popMatrix();
        }
        widthOut = 4.6f; depthOut = 1.0f; return true;
    }
    if (name == "joints") {
        // Bent every way a body bends, close to: elbows, shoulders, hips and knees.
        static const int poses[] = {citizenmesh::kWork, citizenmesh::kTalk, citizenmesh::kPhone, citizenmesh::kSit, citizenmesh::kHandUp, citizenmesh::kCheer, citizenmesh::kRun + 5, citizenmesh::kRide + 1, 4};
        for (int i = 0; i < 18; ++i) { citizenmesh::Look l; l.woman = i >= 9; const citizenmesh::Kit kit{palette::hex("C02B33"), palette::hex("3A4A78"), palette::hex("C02B33"), true}; mb.pushMatrix(); mb.translate({float(i % 9) * 1.75f + 1.2f, i < 9 ? 4.3f : 0.0f, 0.5f}); mb.rotateY(i % 9 >= 3 ? 60.0f : 25.0f); mb.scale(12.0f); if (poses[i % 9] >= citizenmesh::kSit && poses[i % 9] < citizenmesh::kTalk) mb.translate({0, 0.10f, 0}); citizenmesh::build(mb, CitizenRole::Resident, 700 + (i % 9) * 37, poses[i % 9], 2, i % 2 ? &kit : nullptr, &l); mb.popMatrix(); }
        widthOut = 16.0f; depthOut = 1.0f; return true;
    }
    if (name == "moving") {
        // Holding a baby from four sides, pushing a pram, then a stride and a run frame by frame.
        for (int i = 0; i < 6; ++i) {
            citizenmesh::Look l; l.woman = i % 2 == 1; l.arms = i < 4 ? citizenmesh::Arms::Carry : citizenmesh::Arms::Push; mb.pushMatrix(); mb.translate({0.15f + float(i) * 0.26f, 0, 0.75f}); mb.rotateY(i == 0 ? 0.0f : i == 1 ? 40.0f : i == 2 ? -50.0f : i == 3 ? 20.0f : i == 4 ? 75.0f : -60.0f);
            citizenmesh::build(mb, CitizenRole::Resident, 700 + i * 37, i < 3 ? citizenmesh::kStand : 3 + i, 2, nullptr, &l); const citizenmesh::Dye d = citizenmesh::dress(5 + i, citizenmesh::skinColour(0.1f + 0.2f * float(i)), palette::hex("4A3526"), palette::hex("4A3526"), l.woman, citizenmesh::Stage::Toddler);
            if (i < 4) { MeshBuilder b; citizenmesh::baby(b, d); std::vector<Vertex> v = b.vertices(); const Mat4 at = citizenmesh::cradled(l.woman, 1.0f); for (Vertex& p : v) { const Vec3 n = p.normal; p.position = at.transformPoint(p.position); p.normal = (at.transformPoint(n) - at.transformPoint({})).normalised(); } mb.addModel(v, b.indices()); }
            else { mb.translate({0, 0, 0.19f}); citizenmesh::pram(mb, palette::hex("35566B")); mb.translate({0, 0.128f, 0}); mb.rotateY(90.0f); mb.scale(0.86f); citizenmesh::baby(mb, d); }
            mb.popMatrix();
        }
        for (int i = 0; i < 16; ++i) { mb.pushMatrix(); mb.translate({float(i % 8) * 0.20f + 0.1f, 0, i < 8 ? 0.30f : -0.15f}); mb.rotateY(90.0f); citizenmesh::build(mb, CitizenRole::Resident, 700, (i < 8 ? 0 : citizenmesh::kRun) + (i % 8) * 2, 2); mb.popMatrix(); }
        widthOut = 1.7f; depthOut = 1.0f; return true;
    }
    if (name == "doing") {
        // Uniforms, kits, sitting and riding in front; the plainer shapes used far away behind.
        static const citizenmesh::Kit home{palette::hex("C02B33"), palette::hex("F0F0F0"), palette::hex("C02B33"), true};
        for (int i = 0; i < 24; ++i) {
            const int k = i % 12; mb.pushMatrix(); mb.translate({float(k) * 0.16f + 0.1f, 0.0f, i < 12 ? 0.75f : 0.25f}); mb.rotateY(i < 12 ? (k >= 7 ? 65.0f : float(k % 3 - 1) * 20.0f) : 30.0f);
            static const CitizenRole roles[] = {CitizenRole::Officer, CitizenRole::Firefighter, CitizenRole::Medic, CitizenRole::Worker, CitizenRole::Soldier, CitizenRole::Farmer};
            if (i < 6) citizenmesh::build(mb, roles[i], 6000 + i * 97, citizenmesh::kStand, 2);
            else if (i == 6) citizenmesh::build(mb, CitizenRole::Resident, 6500, citizenmesh::kCheer, 2, &home);
            else if (i == 7) citizenmesh::build(mb, CitizenRole::Resident, 6501, 3, 2, &home);
            else if (i == 8) citizenmesh::build(mb, CitizenRole::Resident, 6590, citizenmesh::kSit, 2);
            else if (i == 9) citizenmesh::build(mb, CitizenRole::Resident, 6700, citizenmesh::kRide + 1, 2);
            else if (i == 10) citizenmesh::build(mb, CitizenRole::Shopper, 6810, 5, 2);
            else if (i == 11) citizenmesh::build(mb, CitizenRole::Resident, 6907, 8, 2);
            else citizenmesh::build(mb, CitizenRole::Resident, 6000 + k * 97, k, k < 6 ? 1 : 0);
            mb.popMatrix();
        }
        widthOut = 2.0f; depthOut = 1.0f; return true;
    }
    if (name == "variety") {
        // Two rows of the people you might pass in the street.
        for (int i = 0; i < 26; ++i) {
            citizenmesh::Look l; l.keyed = true; l.woman = i % 2; l.frame = uint8_t((i * 7 / 2) % 4); l.stage = i % 13 == 5 ? citizenmesh::Stage::Elder : i % 13 == 9 ? citizenmesh::Stage::Teen : citizenmesh::Stage::Adult; const uint32_t s = uint32_t(i) * 7919u + 77u; l.skin = uint8_t(s % 97u > 53u ? 2 : s % 97u > 29u ? 1 : 0); l.middle = i % 3 == 1;
            static const char* hairs[] = {"17120F", "33241A", "5A3D26", "7E3B20", "B48A4E", "17120F"}; const citizenmesh::Dye d = citizenmesh::dress(s, citizenmesh::skinColour(float(s % 97u) / 97.0f), palette::hex(l.stage == citizenmesh::Stage::Elder ? "BFBDB8" : hairs[s % 97u > 50 ? 0 : s % 6u]), palette::hex(s % 3u ? "3E2618" : "4A6E8C"), l.woman, l.stage);
            MeshBuilder one; citizenmesh::build(one, i % 5 == 3 ? CitizenRole::Shopper : CitizenRole::Resident, 6000 + (i % 16) * 97, i % 7 == 4 ? citizenmesh::kTalk : citizenmesh::kStand, 2, nullptr, &l);
            std::vector<Vertex> v = one.vertices(); const citizenmesh::Dyes dy = citizenmesh::dyesOf(d); for (Vertex& p : v) { if (p.surface.material < 21) p.color = citizenmesh::paint(p.color, d); else if (p.surface.metalness < 16) p.surface.metalness = dy.of[p.surface.metalness]; }
            const float tall = 0.94f + 0.12f * float(s % 31u) / 31.0f; mb.pushMatrix(); mb.translate({float(i % 13) * 0.155f + 0.1f, i < 13 ? 0.0f : 0.0f, i < 13 ? 0.75f : 0.32f}); mb.rotateY(float(i % 3 - 1) * 16.0f); mb.scale(Vec3{1.0f, tall, 1.0f});
            for (const uint32_t k : one.indices()) (void)k; mb.addModel(v, one.indices()); mb.popMatrix();
        }
        widthOut = 2.06f; depthOut = 1.0f; return true;
    }
    if (name == "portraits" || name == "stages") {
        // Everybody at every time of life, or six faces close to.
        const bool close = name == "portraits"; float x = 0.12f;
        for (int i = 0; i < (close ? 7 : 11); ++i) {
            citizenmesh::Look l; l.woman = i % 2; l.stage = close ? (i == 4 ? citizenmesh::Stage::Child : i == 5 ? citizenmesh::Stage::Elder : citizenmesh::Stage::Adult) : citizenmesh::Stage(std::min(4, i / 2)); if (i == 10) { l.woman = true; l.stage = citizenmesh::Stage::Adult; l.arms = citizenmesh::Arms::Push; } if (!close && i == 7) l.expecting = true;
            mb.pushMatrix(); mb.translate({x, close && i == 4 ? 0.09f : 0.0f, 0.5f}); mb.rotateY(close ? float(i % 3 - 1) * 24.0f : i == 10 ? 60.0f : float(i % 3 - 1) * 14.0f);
            citizenmesh::build(mb, l.stage == citizenmesh::Stage::Child && !close ? CitizenRole::Student : CitizenRole::Resident, 700 + i * 37, !close && i == 6 ? citizenmesh::kPhone : !close && i == 10 ? 2 : citizenmesh::kStand, 2, nullptr, &l);
            if (i == 10) { mb.translate({0, 0, 0.19f}); citizenmesh::pram(mb, palette::hex("35566B")); mb.translate({0, 0.128f, 0.0f}); mb.rotateY(90.0f); citizenmesh::baby(mb, citizenmesh::dress(5, citizenmesh::skinColour(0.3f), {}, {}, false, citizenmesh::Stage::Toddler)); }
            mb.popMatrix(); x += close ? 0.11f : 0.17f;
        }
        widthOut = x; depthOut = 1.0f; return true;
    }
    if (name == "boats") {
        float x = 0.5f;
        for (int k = 0; k < int(BoatKind::Count); ++k) {
            x += boatmesh::length(BoatKind(k)) * 0.3f + 0.3f;
            mb.pushMatrix(); mb.translate({x, 0.0f, 2.0f}); mb.rotateY(-42.0f); boatmesh::build(mb, BoatKind(k), 900 + k * 37); mb.popMatrix();
            x += boatmesh::length(BoatKind(k)) * 0.5f;
        }
        widthOut = x + 1.0f; depthOut = 4.0f;
        return true;
    }
    if (name.rfind("tree:", 0) == 0) {
        // Two of a kind near to; 8 is a street tree, 9 a bush, 10 a rock, 11 flowers.
        const int k = std::atoi(name.c_str() + 5); addGround(mb, 6.0f, 6.0f);
        for (int v = 0; v < 2; ++v) { mb.pushMatrix(); mb.translate(2.1f + float(v) * 1.8f, 0.0f, 3.0f); if (k == 10) nature::buildRock(mb, 70 + v); else if (k == 11) nature::buildFlowerPatch(mb, 73 + v); else if (k == 9) nature::buildBush(mb, 77 + v); else if (k == 8) nature::buildStreetTree(mb, 41 + v, v > 0, {}); else nature::buildTree(mb, TreeKind(k), 1000 + k * 97 + v * 13, 0.35f); mb.popMatrix(); }
        widthOut = 6.0f; depthOut = 6.0f; return true;
    }
    if (name == "trees") {
        constexpr int   kKinds  = int(TreeKind::Count);
        constexpr float spacing = 4.0f;
        constexpr int   perKind = 3;

        const float width = float(kKinds * perKind) * spacing;
        addGround(mb, width, 14.0f);

        int slot = 0;
        for (int k = 0; k < kKinds; ++k)
            for (int v = 0; v < perKind; ++v, ++slot) {
                mb.pushMatrix();
                mb.translate(float(slot) * spacing, 0.0f, 0.0f);
                // Fixed seeds so the same variants appear every run and a
                // change to the factory shows up rather than being lost in noise.
                nature::buildTree(mb, TreeKind(k), 1000 + k * 97 + v * 13, 0.35f);
                mb.popMatrix();
            }
        widthOut = width;
        return true;
    }

    if (name == "buildings") {
        // One of every archetype, laid out in rows. Each uses the first
        // definition in the catalogue that references it, so footprints and
        // storey counts are the ones the game actually places.
        const BuildingDef* perArchetype[int(BuildingArchetype::Count)] = {};
        for (const BuildingDef& d : buildingdb::all()) {
            if (d.isZoneTool || d.isCityTool || d.isRoadTool) continue;
            const size_t a = size_t(d.archetype);
            // Prefer the largest example: a big footprint shows more of the
            // recipe than a one-tile version of the same thing.
            if (!perArchetype[a] || d.footprintArea() > perArchetype[a]->footprintArea())
                perArchetype[a] = &d;
        }

        constexpr float cell = 7.0f;
        constexpr int   perRow = 7;
        int slot = 0;
        float maxX = 0.0f, maxZ = 0.0f;
        for (const BuildingDef* d : perArchetype) {
            if (!d) continue;
            const float x = float(slot % perRow) * cell;
            const float z = float(slot / perRow) * cell;
            maxX = std::max(maxX, x);
            maxZ = std::max(maxZ, z);
            mb.pushMatrix();
            mb.translate(x, 0.0f, z);
            buildingmesh::build(mb, *d, 4100 + slot * 37);
            mb.popMatrix();
            ++slot;
        }

        // Ground slab under the whole grid.
        mb.addFlatQuad({maxX * 0.5f, -0.01f, maxZ * 0.5f},
                       maxX + cell, maxZ + cell, palette::hex("7B9E5C"));
        widthOut = maxX + cell;
        depthOut = maxZ + cell;
        return true;
    }

    // "def:<id>" renders one definition on its own, at several seeds. Far
    // easier than hunting an archetype down in a city.
    if (name.rfind("one:", 0) == 0) {
        const BuildingDef* def = buildingdb::get(name.substr(4));
        if (!def) return false;
        widthOut = float(def->sizeX) + 1.0f; depthOut = float(def->sizeZ) + 1.0f;
        mb.pushMatrix();
        mb.translate(widthOut * 0.5f, 0.0f, depthOut * 0.5f);
        buildingmesh::build(mb, *def, 5711);
        mb.addFlatQuad({0.0f, -0.01f, 0.0f}, widthOut, depthOut, palette::hex("7B9E5C"));
        mb.popMatrix();
        return true;
    }
    if (name.rfind("ways:", 0) == 0) {
        // Every way of building one thing, side by side.
        const BuildingDef* def = buildingdb::get(name.substr(5)); if (!def) return false; const int ways = buildingmesh::styles(*def), row = ways > 6 ? (ways + 1) / 2 : ways; const float cell = float(std::max(def->sizeX, def->sizeZ)) * 1.12f;
        for (int w = 0; w < ways; ++w) { int32_t seed = 5500; while (buildingmesh::styleOf(*def, seed) != w) ++seed; mb.pushMatrix(); mb.translate((float(w % row) + 0.5f) * cell, 0.0f, (0.5f + float(w / row)) * cell); buildingmesh::build(mb, *def, seed); mb.popMatrix(); }
        widthOut = float(row) * cell; depthOut = cell * float((ways + row - 1) / row); mb.addFlatQuad({widthOut * 0.5f, -0.01f, depthOut * 0.5f}, widthOut + 1.0f, depthOut + 1.0f, palette::hex("7B9E5C")); return true;
    }
    if (name.rfind("def:", 0) == 0) {
        const std::string id = name.substr(4);
        const BuildingDef* def = buildingdb::get(id);
        if (!def) return false;

        const float cell = float(std::max(def->sizeX, def->sizeZ)) + 3.0f;
        constexpr int variants = 4;
        for (int v = 0; v < variants; ++v) {
            mb.pushMatrix();
            mb.translate(float(v) * cell, 0.0f, 0.0f);
            buildingmesh::build(mb, *def, 5500 + v * 211);
            mb.popMatrix();
        }
        mb.addFlatQuad({float(variants - 1) * cell * 0.5f, -0.01f, 0.0f},
                       float(variants) * cell, cell, palette::hex("7B9E5C"));
        widthOut = float(variants) * cell;
        depthOut = cell;
        return true;
    }

    if (name.rfind("crop:", 0) == 0) {
        // One crop close to: "crop:Wheat", or "crop:Wheat:2" for the third stage.
        const std::string rest = name.substr(5); const size_t cut = rest.find(':'); const int stage = cut == std::string::npos ? cropmesh::kStageCount - 1 : std::atoi(rest.c_str() + cut + 1);
        for (const CropDef& def : cropdb::all()) if (def.displayName == rest.substr(0, cut)) { for (int i = 0; i < 2; ++i) { mb.addFlatQuad({float(i) + 0.5f, 0.002f, 0.5f}, 1.0f, 1.0f, palette::Soil); mb.pushMatrix(); mb.translate({float(i) + 0.5f, 0, 0.5f}); cropmesh::build(mb, def.type, stage, 41 + i, i == 0); mb.popMatrix(); } }
        widthOut = 2.0f; depthOut = 1.0f; return true;
    }
    if (name == "hedge") { Rng rng(5); nature::hedge(mb, {0.5f, 0, 0.3f}, {0.8f, 0.16f, 0.075f}, palette::hex("4E7A3E"), rng); nature::hedge(mb, {0.1f, 0, 0.6f}, {0.075f, 0.16f, 0.6f}, palette::hex("4E7A3E"), rng); widthOut = 1.0f; depthOut = 0.8f; return true; }
    if (name == "crops") {
        // Every crop at full growth, one tile each, on a strip of soil.
        // One long row: a crop is built for a single tile, so it is shown at
        // tile scale rather than blown up to fill a showcase cell.
        const auto& crops = cropdb::all();
        constexpr float cell = 1.15f;
        const int perRow = int(crops.size());

        int slot = 0;
        float maxX = 0.0f, maxZ = 0.0f;
        for (const CropDef& def : crops) {
            const float x = float(slot % perRow) * cell;
            const float z = float(slot / perRow) * cell;
            maxX = std::max(maxX, x);
            maxZ = std::max(maxZ, z);

            // A ploughed tile under each, so a crop is seen in a field rather
            // than floating on nothing.
            mb.addFlatQuad({x, 0.01f, z}, cell * 0.96f, cell * 0.96f,
                           palette::jitterBy(palette::Soil, float((slot % 5) - 2) * 0.4f, 0.05f));
            mb.pushMatrix();
            mb.translate(x, 0.0f, z);
            cropmesh::build(mb, def.type, cropmesh::kStageCount - 1, 2200 + slot * 61);
            mb.popMatrix();
            ++slot;
        }

        widthOut = maxX + cell;
        depthOut = maxZ + cell;
        return true;
    }

    if (name == "growth") {
        // One crop through every stage, which is the only way to see that the
        // stages actually progress rather than jumping.
        const CropType shown[] = {CropType::Onion, CropType::Wheat, CropType::Corn,
                                  CropType::Pumpkin, CropType::Grapes};
        constexpr float cell = 1.15f;
        int row = 0;
        for (CropType type : shown) {
            for (int stage = 0; stage < cropmesh::kStageCount; ++stage) {
                const float x = float(stage) * cell;
                const float z = float(row) * cell;
                mb.addFlatQuad({x, 0.01f, z}, cell * 0.96f, cell * 0.96f, palette::Soil);
                mb.pushMatrix();
                mb.translate(x, 0.0f, z);
                cropmesh::build(mb, type, stage, 3300 + row * 37);
                mb.popMatrix();
            }
            ++row;
        }
        widthOut = float(cropmesh::kStageCount) * cell;
        depthOut = float(row) * cell;
        return true;
    }

    if (name == "rocks") {
        constexpr int   count   = 10;
        constexpr float spacing = 2.4f;
        const float width = float(count) * spacing;
        addGround(mb, width, 8.0f);
        for (int i = 0; i < count; ++i) {
            mb.pushMatrix();
            mb.translate(float(i) * spacing, 0.0f, 0.0f);
            nature::buildRock(mb, 500 + i * 31, 1.0f + float(i) * 0.12f);
            mb.popMatrix();
        }
        widthOut = width;
        return true;
    }

    if (name == "flowers") {
        constexpr int   count   = 10;
        constexpr float spacing = 1.6f;
        const float width = float(count) * spacing;
        addGround(mb, width, 6.0f);
        for (int i = 0; i < count; ++i) {
            mb.pushMatrix();
            mb.translate(float(i) * spacing, 0.0f, 0.0f);
            nature::buildFlowerPatch(mb, 800 + i * 17);
            mb.popMatrix();
        }
        widthOut = width;
        return true;
    }

    return false;
}

} // namespace cityscape::showcase
