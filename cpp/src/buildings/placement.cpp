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
// Every tile in the box between two corners. Bulldozing works over an area,
// not along a line, so it does not share the road tool's elbow path.
void rectangle(Coord a, Coord b, std::vector<Coord>& out) {
    out.clear();
    const int x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x);
    const int z0 = std::min(a.z, b.z), z1 = std::max(a.z, b.z);
    // A stray drag across the whole map should not stall the frame.
    if ((x1 - x0 + 1) * (z1 - z0 + 1) > 4096) { out.assign(1, b); return; }
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) out.push_back({x, z});
}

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
    carrying_ = -1;
    rotation_ = 0;
    dragging_ = false;
    ghostBuilder_.clear();
    ghostMesh_.upload({}, {});
}

void PlacementController::applyRoadDrag(WorldGrid& grid, RoadNetwork& roads,
                                        BuildingRegistry& registry, CityState& city) {
    if (!tool_ || !tool_->isRoadTool) return;

    if (tool_->id == "rail_track") {
        std::vector<Coord> run;
        for (const Coord& c : dragTiles_) {
            if (int64_t(tool_->cost) > city.funds) break;
            const bool had = roads.rails().has(c);
            if (!had && !roads.rails().place(grid, roads, c)) continue;
            if (!had) { city.funds -= tool_->cost; city.xp += tool_->xpReward; }
            run.push_back(c);
        }
        roads.rails().grade(grid, roads, run);
        roads.markAllDirty();
        roads.refresh(grid);
        registry.reseat(grid);
        registry.refresh(grid);
        return;
    }

    const RoadClass rc = RoadNetwork::classForTool(tool_->id);
    if (rc == RoadClass::None) return;

    int laid = 0;
    std::vector<Coord> fresh;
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
            fresh.push_back(c);
        }
    }
    if (laid > 0) {
        roads.settleWide(grid);
        roads.grade(grid, fresh);
        roads.refresh(grid);
        registry.reseat(grid);
        registry.refresh(grid);
    }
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
    if (special(input, grid, roads, registry, terrain, city)) return;

    // ---- terraforming: hold and sculpt ----
    if (tool_->terrainOp != BuildingDef::TerrainOp::None) {
        const char* verb = tool_->terrainOp == BuildingDef::TerrainOp::Raise  ? "RAISE"
                           : tool_->terrainOp == BuildingDef::TerrainOp::Lower ? "LOWER"
                                                                               : "LEVEL";
        char buffer[128];
        std::snprintf(buffer, sizeof buffer, "%s  -  HOLD TO SCULPT  -  $%d/SEC",
                      verb, tool_->cost);
        status_ = buffer;

        // Held down rather than clicked: sculpting a hill is a continuous
        // action, and one click per bump would be unusable.
        if (input.down(MouseButton::Left) && hover_.valid &&
            int64_t(tool_->cost) <= city.funds) {
            if (applyTerrainBrush(grid, hover_.tile, tool_->terrainOp, 0.085f)) {
                city.funds -= tool_->cost;
                // Roads sit on the heightmap and buildings level the ground
                // they stand on, so both have to be told the ground moved.
                registry.reseat(grid);
                const int reach = int(std::ceil(brushRadius_)) + 2;
                for (int z = hover_.tile.z - reach; z <= hover_.tile.z + reach; ++z)
                    for (int x = hover_.tile.x - reach; x <= hover_.tile.x + reach; ++x) {
                        if (!grid.inBounds(x, z)) continue;
                        roads.markDirty({x, z});
                        registry.markDirty({x, z});
                    }
                roads.refresh(grid);
                registry.refresh(grid);
                terrain.markAllDirty();
                terrain.refresh(grid);
            }
        }
        rebuildGhost(grid, roads, registry, city);
        return;
    }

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
                applyRoadDrag(grid, roads, registry, city);
            } else {
                const ZoneType zone = buildingdb::zoneFor(tool_);
                for (const Coord& c : dragTiles_) {
                    if (!grid.inBounds(c)) continue;
                    Tile& t = grid.at(c);
                    if (t.isWater() || t.hasRoad() || t.isOccupied() || (t.flags & TF_Rail)) continue;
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
        if (input.pressed(MouseButton::Left)) {
            dragging_  = true;
            dragStart_ = hover_.tile;
        }
        if (dragging_) rectangle(dragStart_, hover_.tile, dragTiles_);
        else           dragTiles_.assign(1, hover_.tile);

        char buffer[96];
        std::snprintf(buffer, sizeof buffer, "BULLDOZE  -  %d TILES  -  CLEARS ZONING",
                      int(dragTiles_.size()));
        status_ = buffer;

        if (dragging_ && input.released(MouseButton::Left)) {
            bool any = false;
            for (const Coord& c : dragTiles_) any |= bulldoze(grid, roads, registry, c);
            dragging_ = false;
            if (any) {
                terrain.markAllDirty();
                terrain.refresh(grid);
            }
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
        if (registry.begin(grid, *tool_, hover_.tile, rotation_, registry.freshSeed(*tool_, hover_.tile, seed)) >= 0) {
            city.funds -= tool_->cost;
            city.xp    += tool_->xpReward;
            registry.refresh(grid);
            terrain.markDirty(grid, hover_.tile);
            terrain.refresh(grid);
        }
    }

    rebuildGhost(grid, roads, registry, city);
}


// Tools that build nothing: painting districts, drawing bus lines, moving.
bool PlacementController::special(const InputState& input, WorldGrid& grid, RoadNetwork& roads, BuildingRegistry& registry, TerrainRenderer& terrain, CityState& city) {
    const std::string& id = tool_->id;
    const auto disc = [&](float r) {
        ghostBuilder_.clear();
        const int reach = int(std::ceil(r));
        for (int z = hover_.tile.z - reach; z <= hover_.tile.z + reach; ++z)
            for (int x = hover_.tile.x - reach; x <= hover_.tile.x + reach; ++x) {
                const float dx = float(x - hover_.tile.x), dz = float(z - hover_.tile.z);
                if (grid.inBounds(x, z) && dx * dx + dz * dz <= r * r) ghostBuilder_.addFlatQuad({float(x) + 0.5f, std::max(grid.at(x, z).height, grid.at(x, z).isWater() ? grid.getWaterLevel(x, z) : -99.0f) + 0.07f, float(z) + 0.5f}, 1.0f, 1.0f, Color{1, 1, 1, 1});
            }
        ghostBuilder_.toMesh(ghostMesh_, true);
    };
    if (id == "district_paint" || id == "district_rub") {
        const bool rub = id == "district_rub";
        Districts& d = city.districts;
        if (input.pressed(Key::LeftBracket))  districtRadius_ = std::max(0.5f, districtRadius_ - 1.0f);
        if (input.pressed(Key::RightBracket)) districtRadius_ = std::min(9.5f, districtRadius_ + 1.0f);
        if (input.down(MouseButton::Left)) d.paint(grid, hover_.tile, districtRadius_, rub);
        const std::string& name = d.list[d.active].name;
        status_ = rub ? "Hold to rub out districts. [ and ] change the size" : "Hold to paint " + (name.empty() ? std::string("a new district") : name) + ". [ and ] change the size";
        Color c = rub ? Color{1, 1, 1, 0.4f} : palette::hex(Districts::colour(d.active)); if (!rub) c.a = 0.45f;
        ghostTint_ = c; disc(districtRadius_);
        return true;
    }
    if (id == "bus_line") {
        BusLines& l = city.lines;
        const bool road = roads.isDrivable(hover_.tile);
        const size_t stops = l.drawing >= 0 ? l.line[l.drawing].stops.size() : 0;
        status_ = !road ? "Point at a road to put a bus stop there" : stops == 0 ? "Click to place the first stop" : stops == 1 ? "Click to place the next stop"
                  : l.line[l.drawing].stops.front() == hover_.tile ? "Click to finish the line" : "Click for another stop, or the first stop again to finish";
        if (road && input.pressed(MouseButton::Left)) {
            const BusLines::Added a = l.addStop(roads, hover_.tile);
            if (a == BusLines::Added::Stop) city.funds -= tool_->cost;
        }
        ghostTint_ = road ? kValid : kInvalid; disc(0.4f);
        return true;
    }
    if (id == "move_building") {
        const auto& all = registry.buildings();
        if (carrying_ >= 0 && (size_t(carrying_) >= all.size() || !all[size_t(carrying_)].def)) carrying_ = -1;
        if (carrying_ < 0) {
            const BuildingInstance* b = registry.at(hover_.tile);
            status_ = b ? "Click to pick up the " + b->def->displayName : "Point at a building to move it";
            ghostBuilder_.clear();
            if (b) for (int z = 0; z < b->sizeZ(); ++z) for (int x = 0; x < b->sizeX(); ++x) ghostBuilder_.addFlatQuad({float(b->origin.x + x) + 0.5f, b->worldCentre.y + 0.09f, float(b->origin.z + z) + 0.5f}, 1.0f, 1.0f, Color{1, 1, 1, 1});
            ghostTint_ = kValid; ghostBuilder_.toMesh(ghostMesh_, true);
            if (b && input.pressed(MouseButton::Left)) { carrying_ = b->id; rotation_ = b->rotation; }
            return true;
        }
        const BuildingInstance& b = all[size_t(carrying_)];
        const int fee = std::max(10, b.def->cost / 10);
        const PlacementResult ok = int64_t(fee) > city.funds ? PlacementResult::TooExpensive : registry.validate(*b.def, hover_.tile, rotation_);
        status_ = "Move the " + b.def->displayName + " here  -  $" + std::to_string(fee) + (ok == PlacementResult::Ok ? "" : std::string("  -  ") + describe(ok));
        if (ok == PlacementResult::Ok && input.pressed(MouseButton::Left)) {
            int32_t now = -1;
            if (registry.move(grid, carrying_, hover_.tile, rotation_, now) == PlacementResult::Ok) {
                city.funds -= fee; carrying_ = -1;
                registry.refresh(grid); terrain.markAllDirty(); terrain.refresh(grid);
                return true;
            }
        }
        const BuildingDef* tool = tool_; tool_ = b.def;
        rebuildGhost(grid, roads, registry, city);
        tool_ = tool; ghostTint_ = ok == PlacementResult::Ok ? kValid : kInvalid;
        return true;
    }
    return false;
}

bool PlacementController::applyTerrainBrush(WorldGrid& grid, Coord centre,
                                            BuildingDef::TerrainOp op, float strength) {
    if (!grid.inBounds(centre)) return false;

    const int   r  = int(std::ceil(brushRadius_)) + 1;
    const float cx = float(centre.x) + 0.5f;
    const float cz = float(centre.z) + 0.5f;

    // Levelling works towards whatever is under the middle of the brush, so
    // dragging across a slope cuts a terrace rather than a staircase.
    float target = 0.0f;
    if (op == BuildingDef::TerrainOp::Level) target = grid.at(centre).height;

    bool moved = false;

    // Corners, not tiles: the heightmap is cornered, and editing tiles would
    // tear the ground apart along their shared edges.
    for (int z = centre.z - r; z <= centre.z + r + 1; ++z) {
        for (int x = centre.x - r; x <= centre.x + r + 1; ++x) {
            if (x < 0 || z < 0 || x > grid.width() || z > grid.depth()) continue;

            const float dx = float(x) - cx, dz = float(z) - cz;
            const float d  = std::sqrt(dx * dx + dz * dz);
            if (d > brushRadius_) continue;

            // Smooth falloff, so a brush leaves a hill rather than a plateau
            // with a cliff round it.
            const float t    = 1.0f - d / brushRadius_;
            const float fall = t * t * (3.0f - 2.0f * t);

            const float before = grid.getCorner(x, z);
            float after = before;
            switch (op) {
                case BuildingDef::TerrainOp::Raise: after = before + strength * fall; break;
                case BuildingDef::TerrainOp::Lower: after = before - strength * fall; break;
                case BuildingDef::TerrainOp::Level:
                    after = lerpf(before, target, fall * 0.5f);
                    break;
                case BuildingDef::TerrainOp::Smooth: {
                    const float mean = (grid.getCorner(x - 1, z) + grid.getCorner(x + 1, z) +
                                        grid.getCorner(x, z - 1) + grid.getCorner(x, z + 1)) *
                                       0.25f;
                    after = lerpf(before, mean, fall * 0.5f);
                    break;
                }
                default: break;
            }

            after = clampf(after, -6.0f, 34.0f);
            if (std::fabs(after - before) < 1e-5f) continue;
            grid.setCorner(x, z, after);
            moved = true;
        }
    }

    if (!moved) return false;

    // Tiles follow their corners, and anything that ends up under the sea
    // floods. That is what makes digging a valley fill it with water.
    for (int z = centre.z - r - 1; z <= centre.z + r + 1; ++z) {
        for (int x = centre.x - r - 1; x <= centre.x + r + 1; ++x) {
            if (!grid.inBounds(x, z)) continue;
            Tile& t = grid.at(x, z);

            const float mean = (grid.getCorner(x, z) + grid.getCorner(x + 1, z) +
                                grid.getCorner(x, z + 1) + grid.getCorner(x + 1, z + 1)) *
                               0.25f;
            t.height = mean;

            const bool wasRiver = (t.flags & TF_River) != 0;
            if (mean < WorldGrid::kSeaLevel && !t.hasRoad() && !t.isOccupied()) {
                t.flags |= TF_Water;
                grid.setWaterLevel(x, z, WorldGrid::kSeaLevel);
                t.terrain = mean < WorldGrid::kSeaLevel - 1.2f ? TerrainType::DeepWater
                                                               : TerrainType::ShallowWater;
                t.zone = ZoneType::None;
            } else if (!wasRiver && (t.flags & TF_Water) != 0 &&
                       mean >= WorldGrid::kSeaLevel) {
                // Raised back out of the water: dry land again.
                t.flags &= uint16_t(~TF_Water);
                grid.setWaterLevel(x, z, mean);
                t.terrain = mean < WorldGrid::kSeaLevel + 0.35f ? TerrainType::Beach
                                                                : TerrainType::Grass;
            }
        }
    }
    return true;
}

bool PlacementController::bulldoze(WorldGrid& grid, RoadNetwork& roads,
                                   BuildingRegistry& registry, Coord c) {
    if (!grid.inBounds(c)) return false;
    bool did = false;

    if (registry.demolish(grid, c)) { registry.refresh(grid); did = true; }
    if (roads.remove(grid, c))      { roads.rails().markAllDirty(); roads.refresh(grid); did = true; }
    if (roads.rails().remove(grid, c)) { roads.refresh(grid); did = true; }

    // Clearing a tile clears what it was set aside for too, so a bulldozed
    // area can be zoned for something else straight away.
    Tile& t = grid.at(c);
    if (t.zone != ZoneType::None) { t.zone = ZoneType::None; did = true; }
    if (t.treeDensity > 0)        { t.treeDensity = 0;       did = true; }
    return did;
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
