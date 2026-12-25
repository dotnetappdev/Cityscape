// ---------------------------------------------------------------------------
//  Tall buildings, no two alike.
//
//  A tower here is an outline that changes with height, clothed one storey at
//  a time in panes, slab edges and fins, and finished with a top of its own.
//  Twisting, tapering, leaning, stepping and splitting all come from what the
//  outline does on the way up.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"
#include "math/rng.h"

namespace cityscape::skyline {

// Every design, whatever it is used for.
enum class Design { Twist, Sail, Twins, Diagrid, Petals, Shifted, Portal, Shard, Halo, Waves, Forest, Terraces, Discs, Deco, Leaning, Curved, Balconies, Bronze, Count };

// `foot` is the plot, `floor` the height of a storey, `floors` how many.
void build(MeshBuilder& mb, Design design, const Vec3& foot, float floor, int floors, Rng& rng, bool future);

// Lower blocks, a handful of storeys: four ways of doing it.
inline constexpr int kOffices = 4;
void offices(MeshBuilder& mb, int style, const Vec3& foot, float floor, int floors, Rng& rng);

} // namespace cityscape::skyline
