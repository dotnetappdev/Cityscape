// Bases for the army, the air force and the navy, and what they drive, fly
// and sail.
#pragma once

#include "math/rng.h"
#include "render/mesh.h"

namespace cityscape::militarymesh {

void tank(MeshBuilder& mb);                              // nose to +Z, 1.0 long
void armyTruck(MeshBuilder& mb);
void jet(MeshBuilder& mb, bool flying);                  // 1.5 long
void destroyer(MeshBuilder& mb);                         // 3.8 long, floating at y=0
void submarine(MeshBuilder& mb);                         // 3.0 long, awash at y=0

void armyBase(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void airBase(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void navalYard(MeshBuilder& mb, const Vec3& foot, Rng& rng);

// Where things stand, in each base's own frame, for the parts that move.
Vec3 armyPad(const Vec3& foot, int which);               // two helicopter pads
Vec3 paradeGround(const Vec3& foot);                     // middle of the square
float airStripZ(const Vec3& foot);                       // the strip runs along x
} // namespace cityscape::militarymesh
