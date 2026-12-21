#include "buildings/placement.h"
#include "buildings/building_database.h"
#include "mesh/building_mesh.h"
#include "world/gridmath.h"
#include "world/terrain_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cityscape {
namespace {

const Color kValid   {0.40f, 1.00f, 0.55f, 0.55f};
const Color kInvalid {1.00f, 0.35f, 0.30f, 0.55f};

// The tiles a drag from `a` to `b` covers. Roads are laid in straight runs
// with one elbow, which is what a player expects from a click-drag.
void elbowPath(Coord a, Coord b, std::vector<Coord>& out) {
    out.clear();
    const int dx = std::abs(b.x - a.x);
    const int dz = std::abs(b.z - a.z);
    const int sx = b.x >= a.x ? 1 : -1;
    const int sz = b.z >= a.z ? 1 : -1;

    // Travel along the longer axis first, so the corner lands at the far end
    // and the run reads as one road rather than two.
    if (dx >= dz) {
        for (int x = a.x; x != b.x + sx; x += sx) out.push_back({x, a.z});
        for (int z = a.z + sz; z != b.z + sz; z += sz) out.push_back({b.x, z});
    } else {
        for (int z = a.z; z != b.z + sz; z += sz) out.push_back({a.x, z});
        for (int x = a.x + sx; x != b.x + sx; x += sx) out.push_back({x, b.z});
    }
}

} // namespace

void PlacementController::setTool(const BuildingDef* def) {
    tool_ = def;
    rotation_ = 0;
    dragging_ = false;
    ghostBuilder_.clear();
    ghostMesh_.upload({}, {});
}

void PlacementController::applyRoadDrag(WorldGrid& grid, RoadNetwork& roads, CityState& city) {
    if (!tool_ || !tool_->isRoadTool) return;

    const RoadClass rc = RoadNetwork::classForTool(tool_->id);
    if (rc == RoadClass::None) return;

    int laid = 0;
    for (const Coord& c : dragTiles_) {
        if (!grid.inBounds(c)) continue;
        // Water needs a bridge, which the bridge tool places explicitly; any
        // other road simply skips the wet tiles rather than failing the drag.
        const RoadClass use = grid.at(c).isWater() ? RoadClass::Bridge : rc;
        if (use == RoadClass::Bridge && rc != RoadClass::Bridge &&
            tool_->id != "road_bridge")
            continue;
        if (int64_t(tool_->cost) > city.funds) break;
        if (roads.place(grid, c, use)) {
            city.funds -= tool_->cost;
            city.xp    += tool_->xpReward;
            ++laid;
        }
    }
    if (laid > 0) roads.refresh(grid);
}

void PlacementController::update(const InputState& input, const Camera& camera,
                                 bool pointerOverUi, WorldGrid& grid, RoadNetwork& roads,
                                 BuildingRegistry& registry, TerrainRenderer& terrain,
                                 CityState& city, int screenWidth, int screenHeight) {
    hover_ = picking::pickTerrain(camera, grid, input.mouseX, input.mouseY,
                                  screenWidth, screenHeight);
    status_.clear();

    if (pointerOverUi || !hover_.valid || !tool_) {
        dragging_ = false;
        ghostBuilder_.clear();
        ghostMesh_.upload({}, {});
        return;
    }

    if (input.pressed(Key::R)) rotate();

    // ---- roads and zones: click and drag ----
    if (tool_->isRoadTool || tool_->isZoneTool) {
        if (input.pressed(MouseButton::Left)) {
            dragging_  = true;
            dragStart_ = hover_.tile;
        }

        if (dragging_) elbowPath(dragStart_, hover_.tile, dragTiles_);
        else           dragTiles_.assign(1, hover_.tile);

        if (dragging_ && input.released(MouseButton::Left)) {
            if (tool_->isRoadTool) {
                applyRoadDrag(grid, roads, city);
            } else {
                const ZoneType zone = buildingdb::zoneFor(tool_);
                for (const Coord& c : dragTiles_) {
                    if (!grid.inBounds(c)) continue;
                    Tile& t = grid.at(c);
                    if (t.isWater() || t.hasRoad() || t.isOccupied()) continue;
                    if (int64_t(tool_->cost) > city.funds) break;
                    if (t.zone == zone) continue;
                    t.zone = zone;
                    city.funds -= tool_->cost;
                }
            }
            dragging_ = false;
            terrain.markAllDirty();
            terrain.refresh(grid);
        }

        char buffer[128];
        std::snprintf(buffer, sizeof buffer, "%s  -  %d TILES  -  $%d",
                      tool_->displayName.c_str(), int(dragTiles_.size()),
                      tool_->cost * int(dragTiles_.size()));
        status_ = buffer;
        rebuildGhost(grid, roads, registry, city);
        return;
    }

    // ---- demolition ----
    if (tool_->category == BuildCategory::Demolish) {
        status_ = "DEMOLISH";
        if (input.pressed(MouseButton::Left)) {
            if (registry.demolish(grid, hover_.tile)) {
                registry.refresh(grid);
            } else if (roads.remove(grid, hover_.tile)) {
                roads.refresh(grid);
            }
            terrain.markDirty(grid, hover_.tile);
            terrain.refresh(grid);
        }
        rebuildGhost(grid, roads, registry, city);
        return;
    }

    // ---- a single building ----
    const PlacementResult result =
        registry.validate(*tool_, hover_.tile, rotation_, city.level, int(city.funds));
    status_ = tool_->displayName + "  -  $" + std::to_string(tool_->cost) +
              "  -  " + describe(result);

    if (result == PlacementResult::Ok && input.pressed(MouseButton::Left)) {
        const int32_t seed = int32_t(uint32_t(hover_.tile.x) * 73856093u ^
                                     uint32_t(hover_.tile.z) * 19349663u);
        if (registry.place(grid, *tool_, hover_.tile, rotation_, seed) >= 0) {
            city.funds -= tool_->cost;
            city.xp    += tool_->xpReward;
            registry.refresh(grid);
            terrain.markDirty(grid, hover_.tile);
            terrain.refresh(grid);
        }
    }

    rebuildGhost(grid, roads, registry, city);
}

void PlacementController::rebuildGhost(const WorldGrid& grid, const RoadNetwork& roads,
                                       const BuildingRegistry& registry,
                                       const CityState& city) {
    ghostBuilder_.clear();
    if (!tool_ || !hover_.valid) { ghostMesh_.upload({}, {}); return; }

    constexpr float lift = 0.06f;

    if (tool_->isRoadTool || tool_->isZoneTool) {
        bool anyBlocked = false;
        for (const Coord& c : dragTiles_) {
            if (!grid.inBounds(c)) { anyBlocked = true; continue; }
            const Tile& t = grid.at(c);
            const bool blocked = t.isOccupied() ||
                                 (t.isWater() && tool_->isZoneTool) ||
                                 ((t.flags & TF_Blocked) != 0);
            if (blocked) anyBlocked = true;
            ghostBuilder_.addFlatQuad({float(c.x) + 0.5f, t.height + lift, float(c.z) + 0.5f},
                                      0.92f, 0.92f, Color{1.0f, 1.0f, 1.0f, 1.0f});
        }
        ghostTint_ = anyBlocked ? kInvalid : kValid;
        ghostBuilder_.toMesh(ghostMesh_, true);
        return;
    }

    if (tool_->category == BuildCategory::Demolish) {
        const BuildingInstance* inst = registry.at(hover_.tile);
        const bool anything = inst != nullptr || roads.hasRoad(hover_.tile);
        const Coord origin = inst ? inst->origin : hover_.tile;
        const int sx = inst ? inst->sizeX() : 1;
        const int sz = inst ? inst->sizeZ() : 1;

        for (int z = origin.z; z < origin.z + sz; ++z)
            for (int x = origin.x; x < origin.x + sx; ++x) {
                if (!grid.inBounds(x, z)) continue;
                ghostBuilder_.addFlatQuad({float(x) + 0.5f, grid.at(x, z).height + lift,
                                           float(z) + 0.5f},
                                          0.92f, 0.92f, Color{1.0f, 1.0f, 1.0f, 1.0f});
            }
        ghostTint_ = anything ? kInvalid : Color{1.0f, 1.0f, 1.0f, 0.25f};
        ghostBuilder_.toMesh(ghostMesh_, true);
        return;
    }

    // A real preview of the building itself, so the player can see the
    // footprint and the massing before committing.
    const PlacementResult result =
        registry.validate(*tool_, hover_.tile, rotation_, city.level, int(city.funds));
    ghostTint_ = result == PlacementResult::Ok ? kValid : kInvalid;

    const int sx = (rotation_ % 2 == 0) ? tool_->sizeX : tool_->sizeZ;
    const int sz = (rotation_ % 2 == 0) ? tool_->sizeZ : tool_->sizeX;
    const float groundY = grid.averageCornerHeight(hover_.tile, sx, sz);

    ghostBuilder_.pushMatrix();
    ghostBuilder_.translate(float(hover_.tile.x) + float(sx) * 0.5f, groundY + lift,
                            float(hover_.tile.z) + float(sz) * 0.5f);
    ghostBuilder_.rotateY(float(rotation_) * 90.0f);
    buildingmesh::build(ghostBuilder_, *tool_, 12345);
    ghostBuilder_.popMatrix();

    ghostBuilder_.toMesh(ghostMesh_, true);
}

} // namespace cityscape
