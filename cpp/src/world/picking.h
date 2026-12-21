// ---------------------------------------------------------------------------
//  Turning a point on screen into a tile on the map.
// ---------------------------------------------------------------------------
#pragma once

#include "render/camera.h"
#include "world/grid.h"

namespace cityscape::picking {

struct Hit {
    bool  valid = false;
    Coord tile{};
    Vec3  point{};
};

// Marches a ray from the camera through the given screen pixel and reports
// where it meets the ground.
Hit pickTerrain(const Camera& camera, const WorldGrid& grid,
                int screenX, int screenY, int screenWidth, int screenHeight);

} // namespace cityscape::picking
