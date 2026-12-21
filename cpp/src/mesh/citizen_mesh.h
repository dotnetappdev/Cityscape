// ---------------------------------------------------------------------------
//  People.
//
//  Citizens are built facing +Z and standing on y=0. At city-builder zoom a
//  bob and a leg swing is all the walk cycle anyone can see, so the model is
//  deliberately simple and the motion is done by the agent.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

namespace cityscape {

enum class CitizenRole : uint8_t {
    Resident = 0, Worker, Farmer, Child, Officer,
    Firefighter, Medic, Shopper, Student, Count
};

namespace citizenmesh {

// Overall height in world units. A citizen is deliberately small against a
// house: at this zoom, true scale would make them invisible specks.
inline constexpr float kAdultHeight = 0.34f;
inline constexpr float kChildHeight = 0.22f;

void build(MeshBuilder& mb, CitizenRole role, int32_t seed);

} // namespace citizenmesh
} // namespace cityscape
