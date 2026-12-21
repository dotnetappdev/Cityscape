#include "tools/showcase.h"
#include "mesh/nature.h"
#include "mesh/building_mesh.h"
#include "buildings/building_database.h"

#include <algorithm>

namespace cityscape::showcase {
namespace {

// A plain slab for the subjects to stand on, so their silhouettes are not
// confused with terrain behind them.
void addGround(MeshBuilder& mb, float width, float depth) {
    mb.addFlatQuad({width * 0.5f - 0.5f, 0.0f, 0.0f}, width + 6.0f, depth,
                   palette::hex("7B9E5C"));
}

} // namespace

bool build(const std::string& name, MeshBuilder& mb, float& widthOut) {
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
            if (d.isZoneTool || d.isRoadTool) continue;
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
