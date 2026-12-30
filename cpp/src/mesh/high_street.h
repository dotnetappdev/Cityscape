// Fronts of the bank, the cinema and the gym, and the cash machines in the street.
#pragma once
#include "buildings/building_def.h"
#include "render/mesh.h"
#include "math/rng.h"
#include <vector>
namespace cityscape::highstreet {
bool build(MeshBuilder& mb, const std::string& id, const Vec3& foot, float floor, Rng& rng);
// Where a building has cash machines, measured from its middle, facing its front (+z).
std::vector<Vec3> cashMachines(const BuildingDef& def, int32_t seed);
void cashMachine(MeshBuilder& mb);           // in metres, back at z = 0
// A showroom, a workshop, and rows of cars outside, all of the one make.
void dealership(MeshBuilder& mb, const Vec3& foot, float floor, int32_t seed);
void driveIn(MeshBuilder& mb, const Vec3& foot, int32_t seed);       // a cinema for cars
int makeSold(int32_t seed);
}
