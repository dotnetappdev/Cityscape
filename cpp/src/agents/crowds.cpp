#include "mesh/high_street.h"
#include "agents/crowds.h"
#include "render/quality.h"
#include "mesh/citizen_mesh.h"
#include "mesh/landmarks.h"
#include "mesh/military_mesh.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
constexpr int kLooks = 20;
constexpr CitizenRole kRoles[kLooks] = {CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident,
                                        CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Resident, CitizenRole::Shopper, CitizenRole::Shopper, CitizenRole::Child, CitizenRole::Student,
                                        CitizenRole::Soldier, CitizenRole::Soldier, CitizenRole::Sailor, CitizenRole::Sailor, CitizenRole::Pilot, CitizenRole::Medic};
constexpr int kCivilians = 14;
float hash(int a, int b) { const float v = std::sin(float(a) * 12.9898f + float(b) * 78.233f) * 43758.5453f; return v - std::floor(v); }
Mat4 place(const BuildingInstance& b, const Vec3& local, float turn) {
    const float a = float(b.rotation) * 90.0f * kDeg2Rad;
    return Mat4::translation(b.worldCentre) * Mat4::rotationY(a) * Mat4::translation(local) * Mat4::rotationY(turn * kDeg2Rad);
}
}

int Crowds::person(int look, int pose, int detail) {
    const size_t at = size_t((look * citizenmesh::kPoses + pose) * 2 + detail);
    if (models_.empty()) models_.assign(size_t(kLooks * citizenmesh::kPoses * 2), -1);
    if (models_[at] < 0) models_[at] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, kRoles[look], 40000 + look * 613, pose, detail); });
    return models_[at];
}

void Crowds::update(const WorldGrid& grid, const BuildingRegistry& buildings, const MusicScene& music, float hour, bool wet, const Vec3& eye, float dt) {
    using namespace citizenmesh;
    clock_ += dt;
    count_ = 0;
    batch_.begin();
    if (gear_[0] < 0) {
        const Color wood = palette::hex("B5562B"), black = palette::hex("1B1C1F"), chrome = palette::hex("C9CED2");
        const auto guitar = [](MeshBuilder& mb, const Color& c, float neck) {
            mb.pushSurface(surfaces::Paint); mb.pushMatrix(); mb.translate({-0.01f, 0.175f, 0.05f}); mb.rotateZ(24.0f);
            mb.addFacetedSphere({-0.03f, 0, 0}, {0.034f, 0.03f, 0.009f}, 5, 10, c); mb.addFacetedSphere({0.012f, 0, 0}, {0.024f, 0.023f, 0.009f}, 5, 10, c);
            mb.addBox({0.05f + neck * 0.5f, 0, 0.002f}, {neck, 0.009f, 0.007f}, palette::hex("4A2E1C")); mb.addBox({0.058f + neck, 0, 0.002f}, {0.022f, 0.016f, 0.007f}, palette::hex("2A1B12"));
            mb.popMatrix(); mb.popSurface();
        };
        gear_[0] = batch_.add([&](MeshBuilder& mb) { mb.addCylinder({0, 0, 0.09f}, 0.004f, 0.004f, 0.27f, 6, chrome, false); mb.addCylinder({0, 0, 0.09f}, 0.035f, 0.03f, 0.008f, 10, black, true); mb.addFacetedSphere({0, 0.278f, 0.082f}, Vec3{0.011f}, 5, 8, black); });
        gear_[1] = batch_.add([&](MeshBuilder& mb) { guitar(mb, wood, 0.11f); });
        gear_[2] = batch_.add([&](MeshBuilder& mb) { guitar(mb, palette::hex("23476E"), 0.15f); });
        gear_[3] = batch_.add([&](MeshBuilder& mb) {            // the kit, in front of whoever is playing it
            const Color shell = palette::hex("9E1F2B"), skin = palette::hex("ECE8DE"), brass = palette::hex("D6A93C");
            mb.pushMatrix(); mb.translate({0, 0.075f, 0.2f}); mb.rotateX(90.0f); mb.addCylinder(Vec3{}, 0.075f, 0.075f, 0.09f, 18, shell, true, true, skin); mb.popMatrix();
            for (const Vec3& t : {Vec3{-0.055f, 0.15f, 0.2f}, Vec3{0.05f, 0.15f, 0.2f}, Vec3{0.12f, 0.07f, 0.1f}, Vec3{-0.11f, 0.09f, 0.1f}}) mb.addCylinder(t, 0.036f, 0.036f, 0.045f, 14, shell, true, false, skin);
            for (const Vec3& t : {Vec3{-0.15f, 0.24f, 0.17f}, Vec3{0.15f, 0.25f, 0.18f}, Vec3{-0.17f, 0.16f, 0.06f}}) { mb.addCylinder({t.x, 0, t.z}, 0.004f, 0.004f, t.y, 5, chrome, false); mb.addCylinder(t, 0.052f, 0.012f, 0.007f, 16, brass, true, true); }
        });
        gear_[4] = batch_.add([&](MeshBuilder& mb) { mb.addBox({0, 0.17f, 0.11f}, {0.25f, 0.022f, 0.075f}, black); mb.addBox({0, 0.183f, 0.12f}, {0.23f, 0.006f, 0.045f}, palette::hex("F2F0EA")); for (float e : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({0, 0.085f, 0.11f}); mb.rotateZ(e * 38.0f); mb.addBox(Vec3{}, {0.008f, 0.2f, 0.008f}, chrome); mb.popMatrix(); } });
    }

    const float tempo = 2.0f;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const float away = (b.worldCentre - eye).length();
        const int seats = MusicScene::seats(b);
        if (seats > 0) {
            if (away > 130.0f || music.capacity <= 0) continue;
            const bool arena = b.def->id == "concert_arena";
            const float full = clampf(float(music.expected) / float(music.capacity), 0.0f, 1.0f);
            // They come in over the last two hours before the show.
            const float inside = music.playing ? 1.0f : clampf((hour - 18.0f) / 2.0f, 0.0f, 1.0f) * (hour < MusicScene::kOnStage + 0.2f ? 1.0f : 0.0f) * (music.tonight >= 0 ? 1.0f : 0.0f);
            const buildingmesh::landmarks::StageFloor floor = buildingmesh::landmarks::stageFloor(arena, {float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f});
            const int most = arena ? (away < 45.0f ? 300 : 150) : 42, here = int(float(most) * full * inside);
            const int across = std::max(4, int(std::sqrt(float(most) * floor.width / floor.depth))), rows = (most + across - 1) / across;
            for (int i = 0; i < here; ++i) {
                // Front rows fill first, and nobody stands in line.
                const int row = i / across, col = i % across;
                const float x = (float(col) + 0.5f + (hash(i, 3) - 0.5f) * 0.7f) / float(across) - 0.5f, z = (float(row) + 0.5f + (hash(i, 7) - 0.5f) * 0.7f) / float(rows);
                const float beat = clock_ * tempo + hash(i, 1) * 0.12f, keen = hash(i, 11);
                const float hop = music.playing && keen > 0.45f ? std::fabs(std::sin(beat * kPi)) * 0.035f * keen : 0.0f;
                const bool arms = music.playing && std::fmod(clock_ * 0.09f + keen * 1.7f + hash(i, 5) * 0.15f, 1.0f) < 0.5f;
                batch_.place(person(i * 7 % kCivilians, arms ? kCheer : kStand, 0),
                             place(b, {x * floor.width, floor.y + hop, floor.front + z * floor.depth}, 180.0f + (hash(i, 9) - 0.5f) * 40.0f + (music.playing ? std::sin(beat * kPi) * 5.0f : 0.0f)));
                ++count_;
            }
            if (music.playing && music.tonight >= 0) {
                const Band& band = music.bands[size_t(music.tonight)];
                const int n = int(band.members.size()), fine = away < 40.0f ? 1 : 0;
                for (int i = 0; i < n; ++i) {
                    const Talent t = giftOf(band.members[size_t(i)]).talent;
                    const float bob = std::fabs(std::sin((clock_ * tempo * 0.5f + float(i) * 0.2f) * kPi)) * 0.012f;
                    Vec3 at{0, floor.stageY + bob, floor.stage + 0.24f};
                    if (t == Talent::Drums) at = {0, floor.stageY + 0.08f, floor.stage - 0.34f};
                    if (t == Talent::Guitar) at.x = -floor.width * 0.17f;
                    if (t == Talent::Bass) at.x = floor.width * 0.17f;
                    if (t == Talent::Keys) at = {-floor.width * 0.3f, floor.stageY, floor.stage - 0.1f};
                    const float sway = std::sin(clock_ * 1.7f + float(i)) * 12.0f;
                    const Mat4 m = place(b, at, t == Talent::Drums || t == Talent::Keys ? 0.0f : sway);
                    const bool moment = t == Talent::Singing && std::fmod(clock_, 9.0f) > 6.5f;
                    batch_.place(person(int(band.members[size_t(i)] % 10u), moment ? kCheer : t == Talent::Singing ? kStand : kWork, fine), m);
                    batch_.place(gear_[t == Talent::Singing ? 0 : t == Talent::Guitar ? 1 : t == Talent::Bass ? 2 : t == Talent::Drums ? 3 : 4], m);
                }
            } else if (arena && hour >= 17.5f && hour < MusicScene::kOnStage && music.tonight >= 0 && !wet) {
                // The queue at the gates.
                const int waiting = int(26.0f * full * clampf((hour - 17.5f) * 1.5f, 0.0f, 1.0f));
                for (int i = 0; i < waiting; ++i, ++count_)
                    batch_.place(person(i * 5 % kCivilians, kStand, away < 25.0f ? 1 : 0), place(b, {-1.2f + 1.2f * float(i % 3) + (hash(i, 2) - 0.5f) * 0.14f, 0.03f, float(b.def->sizeZ) * 0.5f - 0.16f - 0.15f * float(i / 3) * 0.55f}, 180.0f + (hash(i, 4) - 0.5f) * 50.0f));
            }
            continue;
        }
        const std::string& id = b.def->id;
        const int fine = away < 24.0f * gQuality.reach ? 1 : 0;
        const auto stride = [&](int look, float phase, float dist, const Mat4& at) { const Step s = step(dist / kStride + phase, false); if (fine) { const int a = person(look, s.a, fine), c = person(look, s.b, fine); batch_.place(a, c, s.mix, at); } else batch_.place(person(look, s.a, fine), at); };
        // Passengers out to the parked plane and back, along the green path.
        if (id == "airport_apron" && away < 70.0f && hour > 5.0f && hour < 23.0f) {
            for (int side = 0; side < 2; ++side) {
                const float x = (side ? 1.45f : -1.45f) - 0.72f, z0 = float(b.def->sizeZ) * 0.5f + 0.1f, z1 = -0.42f, len = z0 - z1 + 0.32f;
                const bool parked = (x + 0.72f) * buildingmesh::landmarks::freeStand(b.seed) < 0.0f;
                if (!parked) continue;
                const float cycle = 46.0f, t = std::fmod(clock_ + hash(b.id, side) * cycle, cycle); const bool boarding = t < cycle * 0.5f; const float u = boarding ? t : t - cycle * 0.5f;
                for (int i = 0; i < 12; ++i) {
                    float d = u * 0.42f - float(i) * 0.24f; if (d < 0.0f || d > len) continue;
                    const float walked = d; if (!boarding) d = len - d;
                    const float leg = z0 - z1; const bool turned = d > leg;
                    const Vec3 at = turned ? Vec3{x + (d - leg), 0.045f + (d - leg) * 0.5f, z1} : Vec3{x + (hash(i, 6) - 0.5f) * 0.12f, 0.045f, z0 - d};
                    const float face = turned ? (boarding ? 90.0f : -90.0f) : boarding ? 180.0f : 0.0f;
                    stride((i * 5 + side) % kCivilians, hash(i, 1), walked, place(b, at, face)); ++count_;
                }
            }
            continue;
        }
        if (const Service force = Forces::of(b); force != Service::Count && away < 110.0f) {
            const Vec3 f{float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f};
            const int look = force == Service::Army ? 14 : force == Service::Navy ? 16 : 18, here = b.staffedJobs;
            // Drill on the square: a squad in step, up and down, wheeling at each end.
            if (force != Service::AirForce && hour >= 8.0f && hour < 17.0f) {
                const Vec3 sq = force == Service::Army ? militarymesh::paradeGround(f) : Vec3{f.x * 0.02f, 0.045f, f.z * 0.2f};
                const int ranks = std::clamp(here / 12, 0, force == Service::Army ? 6 : 3), files = 4; const float reach = force == Service::Army ? f.x * 0.11f : f.x * 0.06f;
                const float lap = reach * 4.0f + 4.0f, d = std::fmod(clock_ * 0.32f, lap); const bool back = d > lap * 0.5f; const float u = back ? d - lap * 0.5f : d, run = std::min(u, reach * 2.0f); const bool marking = u > reach * 2.0f;
                const float x = (back ? 1.0f : -1.0f) * (reach - run), turn = marking ? (back ? -90.0f : 90.0f) + clampf((u - reach * 2.0f) / 1.6f, 0.0f, 1.0f) * 180.0f : back ? -90.0f : 90.0f;
                for (int i = 0; i < ranks; ++i) for (int k = 0; k < files; ++k, ++count_)
                    { const Mat4 spot = place(b, sq + Vec3{x + (float(i) - float(ranks - 1) * 0.5f) * 0.2f, 0, (float(k) - 1.5f) * 0.19f}, turn); if (marking && u > reach * 2.0f + 1.6f) batch_.place(person(look + (i + k) % 2, kStand, fine), spot); else stride(look + (i + k) % 2, 0.0f, clock_ * 0.32f, spot); }
            }
            // Sentries at the gate, crews by their machines.
            const float gate = force == Service::Army ? -f.x * 0.1f : force == Service::AirForce ? f.x * 0.12f : f.x * 0.08f;
            if (here > 4) for (float e : {-0.5f, 0.5f}) { batch_.place(person(force == Service::AirForce ? 14 : look, kStand, fine), place(b, {gate + e, 0.04f, f.z * 0.5f - 0.14f}, 0.0f)); ++count_; }
            for (int i = 0; i < std::min(10, here / 8); ++i, ++count_)
                batch_.place(person(force == Service::AirForce && i % 2 ? 19 : look + i % 2, i % 3 ? kStand : kWork, fine), place(b, {(hash(b.id, i) - 0.5f) * f.x * 0.7f, 0.045f, force == Service::Army ? -f.z * 0.2f + hash(i, 2) * 0.3f : force == Service::AirForce ? f.z * (0.0f + 0.12f * hash(i, 3)) : -f.z * 0.44f}, hash(i, 5) * 360.0f));
            continue;
        }
        // Somebody at the cash machine, and now and then somebody waiting.
        if (away < 26.0f && hour > 6.5f && hour < 23.0f) { int k = 0; for (const Vec3& p : highstreet::cashMachines(*b.def, b.seed)) { ++k; const int turn = int(clock_ / 14.0f + hash(b.id, k) * 5.0f); const float busy = hash(turn, b.id * 3 + k); if (busy > 0.45f) continue; for (int q = 0; q < (busy < 0.13f ? 2 : 1); ++q, ++count_) batch_.place(person((turn * 7 + q * 5 + b.id) % kCivilians, q ? kStand : kWork, away < 9.0f * gQuality.reach ? 2 : 1), place(b, p + Vec3{0.02f * float(q), 0.004f, 0.105f + 0.11f * float(q)}, 180.0f)); } }
        // Squares, parks and markets by day, in twos and threes.
        const bool square = id == "plaza", park = id == "park_small" || id == "playground", market = id == "market", station = id == "airport_terminal" || id == "airport_pier" || id == "bus_depot" || id == "ferry_terminal" || id == "travel_agent";
        if ((!square && !park && !market && !station) || away > 60.0f || wet || !b.hasRoadAccess) continue;
        const float day = clampf(std::min(hour - 7.5f, 20.5f - hour) / 2.0f, 0.0f, 1.0f);
        const int groups = int((market ? 9.0f : square ? 7.0f : station ? 6.0f : 4.0f) * day);
        for (int g = 0; g < groups; ++g) {
            const float w = float(b.def->sizeX) - 0.5f, d = float(b.def->sizeZ) - 0.5f;
            const int slot = int(clock_ / 40.0f + hash(b.id, g) * 9.0f);        // people move on now and then
            Vec3 c{(hash(b.id * 3 + g, slot) - 0.5f) * w, 0.04f, station ? d * 0.5f - 0.1f : (hash(b.id * 5 + g, slot + 3) - 0.5f) * d};
            if (square && std::hypot(c.x, c.z) < 0.55f) c.x += c.x < 0.0f ? -0.6f : 0.6f;       // not in the fountain
            const int n = 1 + int(hash(g, b.id + slot) * 3.0f);
            for (int i = 0; i < n; ++i, ++count_) {
                const float a = float(i) / float(n) * kTwoPi + hash(g, slot) * kTwoPi, r = n > 1 ? 0.085f : 0.0f;
                const bool talks = n > 1 && std::fmod(clock_ * 0.4f + float(i) / float(n) + hash(g, 2), 1.0f) < 1.0f / float(n);
                batch_.place(person((g * 5 + i * 3 + b.id) % kCivilians, talks ? kWork : kStand, away < 24.0f * gQuality.reach ? 1 : 0), place(b, c + Vec3{std::sin(a) * r, 0, std::cos(a) * r}, a * kRad2Deg + 180.0f));
            }
        }
    }
    (void)grid;
    batch_.upload();
}

void Crowds::effects(Particles& p, const BuildingRegistry& buildings, const MusicScene& music, float night) const {
    if (!music.playing) return;
    const Color hues[] = {{1.0f, 0.25f, 0.35f, 1}, {0.3f, 0.5f, 1.0f, 1}, {0.8f, 0.3f, 1.0f, 1}, {1.0f, 0.7f, 0.2f, 1}, {0.25f, 1.0f, 0.75f, 1}};
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!MusicScene::seats(b) || !b.isComplete()) continue;
        const bool arena = b.def->id == "concert_arena";
        const auto floor = buildingmesh::landmarks::stageFloor(arena, {float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f});
        const int beams = arena ? 9 : 3;
        for (int i = 0; i < beams; ++i) {
            // Beams sweep out over the crowd; the colour changes on the bar.
            const float x = floor.width * (float(i) / float(beams - 1) - 0.5f) * 0.95f, swing = std::sin(clock_ * 0.9f + float(i) * 0.8f), dip = 0.5f + 0.3f * std::sin(clock_ * 0.53f + float(i));
            const Vec3 from{x, floor.lights, floor.stage + 0.1f}, dir = Vec3{swing * 0.75f, -dip, 1.0f}.normalised();
            Color c = hues[size_t(i + int(clock_ / 4.0f)) % 5];
            const int steps = arena ? 16 : 7;
            for (int k = 0; k < steps; ++k) {
                const float t = float(k) / float(steps), out = 0.2f + t * (arena ? 4.6f : 1.8f);
                const Vec3 q = from + dir * out;
                if (q.y < 0.1f) break;
                c.a = 0.17f * (1.0f - t) * (0.35f + 0.65f * night);
                p.sprite(place(b, q, 0).transformPoint({0, 0, 0}), 0.1f + t * 0.42f, c, 1.0f, -1.0f);
            }
            c.a = 0.95f; p.sprite(place(b, from, 0).transformPoint({0, 0, 0}), 0.16f, c, 1.0f, -1.0f);
        }
        if (arena && std::fmod(clock_, 38.0f) < 7.0f)
            for (int i = 0; i < 90; ++i) {
                const float t = std::fmod(clock_, 38.0f) / 7.0f, fall = 2.6f * (1.0f - t) + 0.4f * hash(i, 2);
                Color c = hues[i % 5]; c.a = 0.9f * (1.0f - t * t);
                p.sprite(place(b, {(hash(i, 5) - 0.5f) * floor.width + std::sin(clock_ * 2.0f + float(i)) * 0.1f, std::max(0.1f, fall), floor.front + hash(i, 8) * floor.depth}, 0).transformPoint({0, 0, 0}), 0.035f, c, 0.0f, -1.0f);
            }
    }
}

} // namespace cityscape
