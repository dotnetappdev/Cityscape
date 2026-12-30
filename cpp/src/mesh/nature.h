// ---------------------------------------------------------------------------
//  Trees, bushes, rocks and flowers.
//
//  Every one is generated, and the seed is derived from the tile it stands on,
//  so a given map always grows the same forest -- but no two trees in it are
//  identical.
//
//  These emit into a caller-supplied builder at its current transform, so a
//  whole chunk of forest becomes one mesh rather than one draw call per tree.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"
#include "world/grid.h"

namespace cityscape {

enum class TreeKind : uint8_t {
    Oak = 0, Pine, Birch, Willow, Poplar, Palm, DeadTree, AppleTree, Count
};

namespace nature {

// `season01` drives canopy colour: fresh green in spring, deep green in
// summer, orange in autumn, bare towards winter.
// `fine` is for close to; otherwise the same tree to look at, of a quarter the pieces.
void buildTree(MeshBuilder& mb, TreeKind kind, int32_t seed, float season01 = 0.35f, bool fine = true);

// A young plane or lime for a pavement: a clear trunk to walk under, in a square of
// earth, its crown leaning `away` from the wall behind. Full size already.
void buildStreetTree(MeshBuilder& mb, int32_t seed, bool narrow, const Vec3& away, float season01 = 0.35f, bool fine = true);

// Canopy colour for the time of year.
// A clipped hedge, `size` long and thick with its foot at `foot`: soft-edged, and not quite straight.
void hedge(MeshBuilder& mb, const Vec3& foot, const Vec3& size, const Color& c, Rng& rng);
Color seasonalLeaf(float season01, Rng& rng);

// A mass of leaves: a dark heart with sprays of foliage all over it. `twoSided`
// where the mesh is drawn with back faces culled, as buildings are.
void foliage(MeshBuilder& mb, const Vec3& centre, const Vec3& radii, const Color& leaf, Rng& rng, int sprays, bool twoSided = false, float grain = 1.0f);

void buildBush(MeshBuilder& mb, int32_t seed);
void buildRock(MeshBuilder& mb, int32_t seed, float scale = 1.0f, bool fine = true);
void buildFlowerPatch(MeshBuilder& mb, int32_t seed, bool fine = true);

// Which tree suits a tile, given its terrain and how high and wet it is.
TreeKind kindForTile(TerrainType terrain, float height, float heightScale, Rng& rng);

} // namespace nature
} // namespace cityscape
