// Aeroplanes and helicopters, nose to +Z with their wheels on y=0.
#pragma once

#include "render/mesh.h"

namespace cityscape::aircraftmesh {

void airliner(MeshBuilder& mb, const Color& brand);      // 2.3 long, 2.3 across
void lightAircraft(MeshBuilder& mb);                     // 1.1 long, 1.6 across
void helicopter(MeshBuilder& mb, const Color& body, const Color& trim);

} // namespace cityscape::aircraftmesh
