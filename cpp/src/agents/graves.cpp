#include "agents/graves.h"
#include "mesh/citizen_mesh.h"
#include "sim/graveyard.h"

#include <cmath>
#include <unordered_map>

namespace cityscape {

void Graves::update(const BuildingRegistry& buildings, const Families& families, double day, float hour, int age, const Vec3& eye) {
    stones_ = mourners_ = 0;
    if (madeFor_ != age) {
        madeFor_ = age; batch_ = ActorBatch{};
        const Color stone[] = {palette::hex("A9A79F"), palette::hex("8E8B82"), palette::hex("5C5E62"), palette::hex("C9C5BA"), palette::hex("9A948A"), palette::hex("75736C")};
        for (int i = 0; i < 6; ++i) stone_[i] = batch_.add([&](MeshBuilder& mb) { mb.scale(scale::kStreet);
            const Color c = stone[i]; mb.pushSurface(age == 0 ? surfaces::Stone : surfaces::Stone); mb.pushMatrix(); mb.rotateX(float(i % 3 - 1) * 3.0f); mb.rotateZ(float(i % 2) * 3.0f - 1.5f);
            if (age == 0) { mb.addPyramid({0, 0, 0}, {0.07f, 0, 0.05f}, 0.10f + 0.02f * float(i), c); mb.addGroundedBox({}, {0.06f, 0.07f, 0.045f}, c); }
            else if (i == 1) { mb.addGroundedBox({}, {0.022f, 0.155f, 0.018f}, c); mb.addBox({0, 0.105f, 0}, {0.085f, 0.020f, 0.017f}, c); mb.addGroundedBox({}, {0.075f, 0.018f, 0.045f}, c); }
            else if (i == 4 && age > 1) { mb.addGroundedBox({}, {0.12f, 0.05f, 0.03f}, c); mb.addBox({0, 0.055f, 0}, {0.10f, 0.06f, 0.012f}, c); }
            else {
                // A slab with a round top.
                const float w = 0.088f, h = i == 2 ? 0.115f : 0.085f, d = 0.018f; mb.addGroundedBox({}, {w, h, d}, c); mb.addGroundedBox({}, {w * 1.25f, 0.014f, d * 1.8f}, c);
                if (i != 2) { mb.pushMatrix(); mb.translate({0, h, -d * 0.5f}); mb.rotateX(90.0f); mb.addCylinder({}, w * 0.5f, w * 0.5f, d, 16, c, true, true); mb.popMatrix(); }
                for (int r = 0; r < 3; ++r) mb.addPanel({0, h * (0.80f - 0.2f * float(r)), d * 0.5f + 0.0008f}, w * (r ? 0.5f : 0.66f), 0.006f, c.shaded(0.45f));
            }
            mb.popMatrix(); mb.popSurface();
        });
        mound_ = batch_.add([](MeshBuilder& mb) { mb.scale(scale::kStreet); mb.pushSurface(surfaces::Ground); mb.addFacetedSphere({0, 0.0f, 0.115f}, {0.052f, 0.022f, 0.10f}, 5, 12, palette::hex("5B4431")); mb.popSurface(); });
        const Color petals[] = {palette::hex("D9485A"), palette::hex("F1E9DC"), palette::hex("E3B23C")};
        for (int i = 0; i < 3; ++i) flowers_[i] = batch_.add([&](MeshBuilder& mb) { mb.scale(scale::kStreet); mb.pushSurface(surfaces::Foliage); mb.addCone({0, 0, 0.045f}, 0.016f, 0.03f, 7, palette::hex("4B7A3C")); for (int k = 0; k < 7; ++k) { const float a = float(k) * 0.9f; mb.addFacetedSphere({std::cos(a) * 0.014f, 0.030f + 0.006f * float(k % 3), 0.045f + std::sin(a) * 0.014f}, Vec3{0.0075f}, 3, 6, petals[i]); } mb.popSurface(); });
        urn_ = batch_.add([](MeshBuilder& mb) { mb.scale(scale::kStreet); mb.pushSurface(surfaces::Stone); mb.pushMatrix(); mb.rotateX(-30.0f); mb.addGroundedBox({}, {0.06f, 0.035f, 0.012f}, palette::hex("4A4C50")); mb.popMatrix(); mb.popSurface(); mb.addPanel({0, 0.018f, 0.016f}, 0.04f, 0.010f, palette::hex("C9AE6C")); });
        coffin_ = batch_.add([](MeshBuilder& mb) { mb.scale(scale::kStreet); mb.pushSurface(surfaces::Paint); mb.addChamferedBox({0, 0.03f, 0.18f}, {0.10f, 0.055f, 0.30f}, 0.012f, palette::hex("6B4428")); mb.popSurface(); mb.addFacetedSphere({0, 0.092f, 0.18f}, {0.03f, 0.012f, 0.06f}, 4, 10, palette::hex("EDE6DA")); });
        for (int i = 0; i < 6; ++i) people_[i] = batch_.add([&](MeshBuilder& mb) {
            citizenmesh::Look l; l.woman = i % 2; l.stage = i == 4 ? citizenmesh::Stage::Elder : i == 5 ? citizenmesh::Stage::Child : citizenmesh::Stage::Adult; citizenmesh::Kit k; k.top = palette::hex("191A1E"); k.legs = palette::hex("141519");
            citizenmesh::build(mb, CitizenRole::Resident, 3300 + i * 71, citizenmesh::kStand, 1, age > 1 ? &k : nullptr, &l); });
    }
    batch_.begin();
    std::unordered_map<int32_t, int> next; const auto& all = buildings.buildings();
    for (const Families::Grave& g : families.graves) {
        if (g.place < 0 || size_t(g.place) >= all.size()) continue; const BuildingInstance& b = all[size_t(g.place)];
        if (!b.def) continue; const int i = next[g.place]++; Vec3 at;
        if ((b.worldCentre - eye).length() > 75.0f || !graveyard::plot(*b.def, i, at)) continue;
        const bool ashes = b.def->id == "crematorium", ring = b.def->id == "barrow"; const float since = float(day) - g.day, face = ring ? std::atan2(at.x, at.z) * kRad2Deg : 0.0f;
        const Mat4 here = Mat4::translation(b.worldCentre) * Mat4::rotationY(float(b.rotation) * 90.0f * kDeg2Rad), t = here * Mat4::translation(at + Vec3{0, 0.045f, 0}) * Mat4::rotationY(face * kDeg2Rad);
        const uint32_t pick = uint32_t(i) * 2654435761u >> 16; ++stones_;
        if (ashes) batch_.place(urn_, t); else batch_.place(stone_[pick % 6u], t);
        if (!ashes && !ring && since > 20.0f && since < 200.0f) batch_.place(mound_, t);
        if (since < 260.0f ? true : pick % 9u == 0) batch_.place(flowers_[pick % 3u], t * Mat4::translation({0, 0, since < 200.0f && !ashes && !ring ? 0.17f : 0.0f}));
        // The funeral is late the next morning.
        const bool today = since > 0.0f && since < 48.0f && int(day / 24.0) == int(double(g.day) / 24.0) + 1 && hour > 10.5f && hour < 13.0f;
        if (!today) continue;
        if (!ashes) batch_.place(coffin_, t);
        const int n = 7 + int(pick % 5u); mourners_ += n;
        for (int k = 0; k < n; ++k) {
            const float a = (float(k) / float(n) * 290.0f + 35.0f) * kDeg2Rad, r = 0.30f + 0.05f * float((k * 7) % 3); const Vec3 p{std::sin(a) * r, 0, 0.18f + std::cos(a) * r};
            batch_.place(people_[k % 6], t * Mat4::translation(p) * Mat4::rotationY(a + kPi));
        }
    }
    batch_.upload();
}

} // namespace cityscape
