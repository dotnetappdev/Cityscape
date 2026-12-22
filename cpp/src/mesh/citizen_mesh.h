// ---------------------------------------------------------------------------
//  People.
//
//  Built facing +Z and standing on y=0, as smooth jointed bodies: a torso,
//  arms and legs that bend at the elbow and knee, a head with a face and hair.
//  A walk is a set of poses the agent steps through; the stride is as long as
//  the ground covered, so feet do not slide.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

namespace cityscape {

enum class CitizenRole : uint8_t {
    Resident = 0, Worker, Farmer, Child, Officer,
    Firefighter, Medic, Shopper, Student, Soldier, Sailor, Pilot, Count
};

namespace citizenmesh {

// Overall height in world units.
inline constexpr float kAdultHeight = 0.34f;
inline constexpr float kChildHeight = 0.24f;

// Poses 0 to kWalkPoses-1 are one full stride, left foot then right.
inline constexpr int kWalkPoses = 12;
inline constexpr int kStand = kWalkPoses, kWork = kWalkPoses + 1, kCheer = kWalkPoses + 2, kPoses = kWalkPoses + 3;
// On a bicycle (eight positions of the pedals), and sitting down with the hips
// just above y=0. These are not part of kPoses.
inline constexpr int kRide = 100, kSit = 120, kSitCheer = 121;
// Ground an adult covers in one full stride.
inline constexpr float kStride = 0.30f;

// What people wear follows the age the city is in: skins, tunics, or what the
// future has in store. Meshes already built do not change.
void setAge(int age);

// Team colours, worn over whatever they would have had on.
struct Kit { Color top, legs, head; bool shorts = false; int hat = 0; };     // hat: 0 none, 1 helmet, 2 cap

// `detail` 1 has a face and round limbs; 0 is for people seen from far off.
void build(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose = kStand, int detail = 1, const Kit* kit = nullptr);

} // namespace citizenmesh
} // namespace cityscape
