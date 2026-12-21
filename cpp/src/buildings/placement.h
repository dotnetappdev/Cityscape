// ---------------------------------------------------------------------------
//  The build tools: what the player is holding, where it would go, and what
//  happens when they click.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"
#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "platform/platform.h"
#include "render/camera.h"
#include "render/mesh.h"
#include "sim/city_state.h"
#include "world/grid.h"
#include "world/picking.h"

#include <string>
#include <vector>

namespace cityscape {

class TerrainRenderer;

class PlacementController {
public:
    void setTool(const BuildingDef* def);
    const BuildingDef* tool() const { return tool_; }

    void rotate() { rotation_ = (rotation_ + 1) & 3; }
    int  rotation() const { return rotation_; }

    bool hasHover() const { return hover_.valid; }
    Coord hoverTile() const { return hover_.tile; }

    // One line describing what would happen, for the status bar.
    const std::string& statusLine() const { return status_; }

    void update(const InputState& input, const Camera& camera, bool pointerOverUi,
                WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                TerrainRenderer& terrain, CityState& city,
                int screenWidth, int screenHeight);

    // The translucent preview. Empty when there is nothing to show.
    const Mesh& ghost() const { return ghostMesh_; }
    Color       ghostTint() const { return ghostTint_; }
    bool        hasGhost() const { return !ghostMesh_.empty(); }

private:
    void rebuildGhost(const WorldGrid& grid, const RoadNetwork& roads,
                      const BuildingRegistry& registry, const CityState& city);
    void applyRoadDrag(WorldGrid& grid, RoadNetwork& roads, CityState& city);

    const BuildingDef* tool_ = nullptr;
    int rotation_ = 0;

    picking::Hit hover_;
    bool  dragging_ = false;
    Coord dragStart_{};

    std::string status_;
    Color ghostTint_{1.0f, 1.0f, 1.0f, 0.55f};

    MeshBuilder ghostBuilder_;
    Mesh        ghostMesh_;
    std::vector<Coord> dragTiles_;
};

} // namespace cityscape
