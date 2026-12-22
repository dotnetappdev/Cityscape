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

    // Pushes the heightmap around under the brush. Public because the map
    // tools and the render tests sculpt without going through the mouse.
    bool applyTerrainBrush(WorldGrid& grid, Coord centre, BuildingDef::TerrainOp op,
                           float strength);
    // Set when a building has been picked up to move.
    int32_t carrying() const { return carrying_; }
    void setBrushRadius(float r) { brushRadius_ = r; }

private:
    void rebuildGhost(const WorldGrid& grid, const RoadNetwork& roads,
                      const BuildingRegistry& registry, const CityState& city);
    void applyRoadDrag(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry,
                       CityState& city);
    // Clears whatever is on a tile: building, road, zoning and scenery.
    bool bulldoze(WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry, Coord c);

    bool special(const InputState& input, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry, TerrainRenderer& terrain, CityState& city);
    int32_t carrying_ = -1;
    float districtRadius_ = 3.5f;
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
    // How wide the terraforming brush is, in tiles.
    float brushRadius_ = 2.6f;
};

} // namespace cityscape
