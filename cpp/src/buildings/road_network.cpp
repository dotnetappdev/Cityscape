#include "buildings/road_network.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

float surfaceWidth(RoadClass rc) {
    switch (rc) {
        case RoadClass::Footpath: return 0.40f;
        case RoadClass::Dirt:     return 0.68f;
        case RoadClass::Street:   return 0.80f;
        case RoadClass::Avenue:   return 0.94f;
        case RoadClass::Highway:  return 1.00f;
        case RoadClass::Bridge:   return 0.80f;
        default:                  return 0.80f;
    }
}

Color surfaceColor(RoadClass rc, float wear) {
    switch (rc) {
        case RoadClass::Footpath: return palette::hex("B0A890");
        case RoadClass::Dirt:     return lerp(palette::hex("8A7352"), palette::hex("6E5B40"), wear);
        case RoadClass::Avenue:   return lerp(palette::Asphalt, palette::AsphaltWorn, wear);
        case RoadClass::Highway:  return lerp(palette::hex("32363B"), palette::AsphaltWorn, wear);
        default:                  return lerp(palette::Asphalt, palette::AsphaltWorn, wear);
    }
}

Vec3 tileCentre(Coord c, float y) {
    return {float(c.x) + 0.5f, y, float(c.z) + 0.5f};
}

} // namespace

void RoadNetwork::initialise(const WorldGrid& grid) {
    grid_  = &grid;
    width_ = grid.width();
    depth_ = grid.depth();
    const size_t n = size_t(width_) * size_t(depth_);

    class_.assign(n, RoadClass::None);
    mask_.assign(n, 0);
    wear_.assign(n, 0.0f);
    traffic_.assign(n, 0.0f);
    tileCount_ = 0;

    chunksX_ = (width_ + kChunkSize - 1) / kChunkSize;
    chunksZ_ = (depth_ + kChunkSize - 1) / kChunkSize;
    chunks_.clear();
    chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    chunkDirty_.assign(size_t(chunksX_) * size_t(chunksZ_), 0);
}

RoadClass RoadNetwork::classAt(Coord c) const {
    return inBounds(c) ? class_[size_t(index(c))] : RoadClass::None;
}

bool RoadNetwork::isDrivable(Coord c) const {
    const RoadClass rc = classAt(c);
    return rc != RoadClass::None && rc != RoadClass::Footpath;
}

bool RoadNetwork::isWalkable(Coord c) const {
    const RoadClass rc = classAt(c);
    // Everything can be walked except the highway, which has no pavement.
    return rc != RoadClass::None && rc != RoadClass::Highway;
}

float RoadNetwork::speedLimit(Coord c) const {
    switch (classAt(c)) {
        case RoadClass::Dirt:    return 3.2f;
        case RoadClass::Street:  return 5.0f;
        case RoadClass::Avenue:  return 7.5f;
        case RoadClass::Highway: return 12.0f;
        case RoadClass::Bridge:  return 5.0f;
        default:                 return 1.4f;
    }
}

float RoadNetwork::capacity(Coord c) const {
    switch (classAt(c)) {
        case RoadClass::Dirt:    return 6.0f;
        case RoadClass::Street:  return 14.0f;
        case RoadClass::Avenue:  return 34.0f;
        case RoadClass::Highway: return 70.0f;
        case RoadClass::Bridge:  return 14.0f;
        default:                 return 4.0f;
    }
}

bool RoadNetwork::allowsFrontage(Coord c) const {
    // Highways have no frontage: buildings cannot connect straight onto one.
    const RoadClass rc = classAt(c);
    return rc != RoadClass::None && rc != RoadClass::Highway;
}

float RoadNetwork::trafficAt(Coord c) const {
    return inBounds(c) ? traffic_[size_t(index(c))] : 0.0f;
}

float RoadNetwork::congestionAt(Coord c) const {
    if (!inBounds(c)) return 0.0f;
    const float cap = capacity(c);
    return cap > 0.0f ? saturate(traffic_[size_t(index(c))] / cap) : 0.0f;
}

void RoadNetwork::reportTraffic(Coord c, float amount) {
    if (!inBounds(c)) return;
    const size_t i = size_t(index(c));
    traffic_[i] += amount;
    // Wear accumulates faster on soft surfaces than on asphalt.
    const float softness = class_[i] == RoadClass::Dirt ? 4.0f : 1.0f;
    wear_[i] = saturate(wear_[i] + amount * 0.0004f * softness);
}

void RoadNetwork::decayTraffic(float deltaTime) {
    const float keep = std::exp(-deltaTime * 0.6f);
    for (float& t : traffic_) t *= keep;
}

bool RoadNetwork::place(WorldGrid& grid, Coord c, RoadClass roadClass) {
    if (!grid.inBounds(c)) return false;

    Tile& tile = grid.at(c);

    // Bridges are the only thing that may cross water.
    const bool overWater = tile.isWater();
    if (overWater && roadClass != RoadClass::Bridge) return false;
    if ((tile.flags & TF_Blocked) != 0 && !overWater) return false;
    if (tile.buildingId >= 0) return false;

    const size_t i = size_t(index(c));
    if (class_[i] == roadClass) return false;

    const bool wasEmpty = class_[i] == RoadClass::None;
    class_[i] = roadClass;
    wear_[i]  = 0.0f;

    tile.flags |= TF_Road;
    if (roadClass == RoadClass::Bridge) tile.flags |= TF_Bridge;
    tile.roadId = int32_t(i);
    if (wasEmpty) ++tileCount_;

    refreshMasksAround(c);
    return true;
}

bool RoadNetwork::remove(WorldGrid& grid, Coord c) {
    if (!grid.inBounds(c)) return false;
    const size_t i = size_t(index(c));
    if (class_[i] == RoadClass::None) return false;

    class_[i]   = RoadClass::None;
    wear_[i]    = 0.0f;
    traffic_[i] = 0.0f;
    --tileCount_;

    Tile& tile = grid.at(c);
    tile.flags = uint16_t(tile.flags & ~(TF_Road | TF_Bridge));
    tile.roadId = -1;

    refreshMasksAround(c);
    return true;
}

void RoadNetwork::clearAll(WorldGrid& grid) {
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            if (class_[size_t(index({x, z}))] != RoadClass::None) remove(grid, {x, z});
}

void RoadNetwork::markDirty(Coord c) {
    if (!inBounds(c)) return;
    const int cx = c.x / kChunkSize;
    const int cz = c.z / kChunkSize;
    chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx)] = 1;
    // A tile on a chunk seam contributes arms to its neighbour, so that chunk
    // has to be rebuilt too or the junction is drawn only on one side.
    if (c.x % kChunkSize == 0 && cx > 0)
        chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx - 1)] = 1;
    if (c.z % kChunkSize == 0 && cz > 0)
        chunkDirty_[size_t(cz - 1) * size_t(chunksX_) + size_t(cx)] = 1;
    if ((c.x + 1) % kChunkSize == 0 && cx + 1 < chunksX_)
        chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx + 1)] = 1;
    if ((c.z + 1) % kChunkSize == 0 && cz + 1 < chunksZ_)
        chunkDirty_[size_t(cz + 1) * size_t(chunksX_) + size_t(cx)] = 1;
}

void RoadNetwork::refreshMasksAround(Coord c) {
    refreshMask(c);
    for (const Coord& n : gridmath::kNeighbours4) {
        refreshMask(c + n);
        markDirty(c + n);
    }
    markDirty(c);
}

void RoadNetwork::refreshMask(Coord c) {
    if (!inBounds(c)) return;
    const size_t i = size_t(index(c));
    if (class_[i] == RoadClass::None) { mask_[i] = 0; return; }

    uint8_t mask = 0;
    for (int d = 0; d < 4; ++d) {
        const Coord n = c + gridmath::kNeighbours4[size_t(d)];
        if (classAt(n) != RoadClass::None) mask = uint8_t(mask | (1u << d));
    }
    mask_[i] = mask;
}

float RoadNetwork::surfaceY(Coord c) const {
    if (!grid_ || !inBounds(c)) return 0.0f;
    if (class_[size_t(index(c))] == RoadClass::Bridge)
        return grid_->getWaterLevel(c.x, c.z) + 0.55f;
    return grid_->get(c.x, c.z).height + kSurfaceLift;
}

float RoadNetwork::neighbourSurfaceY(const WorldGrid& grid, Coord n) const {
    if (classAt(n) == RoadClass::Bridge) return grid.getWaterLevel(n.x, n.z) + 0.55f;
    return grid.get(n.x, n.z).height + kSurfaceLift;
}

void RoadNetwork::refresh(const WorldGrid& grid) {
    grid_ = &grid;
    for (size_t i = 0; i < chunkDirty_.size(); ++i)
        if (chunkDirty_[i]) {
            rebuildChunk(grid, int(i));
            chunkDirty_[i] = 0;
        }
}

void RoadNetwork::rebuildChunk(const WorldGrid& grid, int chunkIndex) {
    const int cx = chunkIndex % chunksX_;
    const int cz = chunkIndex / chunksX_;
    const int minX = cx * kChunkSize, minZ = cz * kChunkSize;
    const int maxX = std::min(minX + kChunkSize, width_);
    const int maxZ = std::min(minZ + kChunkSize, depth_);

    builder_.clear();
    for (int z = minZ; z < maxZ; ++z)
        for (int x = minX; x < maxX; ++x) {
            const size_t i = size_t(index({x, z}));
            if (class_[i] == RoadClass::None) continue;
            buildTile(grid, {x, z}, class_[i], mask_[i], wear_[i]);
        }

    builder_.toMesh(chunks_[size_t(chunkIndex)]);
}

float RoadNetwork::drapeY(float x, float z, float lift) const {
    if (drapeFlat_ || drapeGrid_ == nullptr) return drapeFlatY_ + lift;
    return drapeGrid_->sampleHeight(x, z) + kSurfaceLift + lift;
}

void RoadNetwork::addDrapedRect(float cx, float cz, float sx, float sz, float lift,
                                const Color& col) {
    const float hx = sx * 0.5f, hz = sz * 0.5f;
    builder_.addQuad({cx - hx, drapeY(cx - hx, cz - hz, lift), cz - hz},
                     {cx - hx, drapeY(cx - hx, cz + hz, lift), cz + hz},
                     {cx + hx, drapeY(cx + hx, cz + hz, lift), cz + hz},
                     {cx + hx, drapeY(cx + hx, cz - hz, lift), cz - hz}, col);
}

void RoadNetwork::buildTile(const WorldGrid& grid, Coord c, RoadClass rc,
                            uint8_t mask, float wear) {
    float y = grid.get(c.x, c.z).height + kSurfaceLift;

    drapeGrid_  = &grid;
    drapeFlat_  = false;
    drapeFlatY_ = y;

    // Bridges sit on the water surface on piers rather than on the riverbed.
    if (rc == RoadClass::Bridge) {
        y = grid.getWaterLevel(c.x, c.z) + 0.55f;
        drapeFlat_  = true;      // a bridge deck really is level
        drapeFlatY_ = y;
        buildBridgeStructure(grid, c, y);
    }

    const Vec3 centre = tileCentre(c, y);
    const Color surface = surfaceColor(rc, wear);
    const float width = surfaceWidth(rc);

    // The carriageway: a central patch, plus an arm reaching towards each
    // connected neighbour. That is what turns a dragged line into junctions.
    addDrapedRect(centre.x, centre.z, width, width, 0.0f, surface);

    for (int d = 0; d < 4; ++d) {
        if ((mask & (1u << d)) == 0) continue;
        const Coord step = gridmath::kNeighbours4[size_t(d)];

        const Vec3 dir{float(step.x), 0.0f, float(step.z)};
        const Vec3 perp{-dir.z, 0.0f, dir.x};
        const float half = width * 0.5f;

        const Vec3 inner = centre + dir * half;
        const Vec3 outer = centre + dir * 0.5f;

        // Each corner sits on the ground. The outer pair land exactly on the
        // tile edge, which is the heightmap row the neighbour starts from, so
        // the carriageway is continuous without matching heights by hand.
        builder_.addQuad(drape(inner - perp * half), drape(inner + perp * half),
                         drape(outer + perp * half), drape(outer - perp * half), surface);
    }

    buildMarkings(c, rc, mask, centre, width);
    buildKerbs(c, rc, mask, centre, width, y);
}

void RoadNetwork::buildMarkings(Coord c, RoadClass rc, uint8_t mask,
                                const Vec3& centre, float width) {
    (void)c;
    if (rc == RoadClass::Footpath || rc == RoadClass::Dirt) return;

    constexpr float kMarkLift = 0.012f;
    const Color paint = palette::RoadMarking;

    const bool ns = (mask & (1u << 1)) != 0 || (mask & (1u << 3)) != 0;
    const bool ew = (mask & (1u << 0)) != 0 || (mask & (1u << 2)) != 0;

    if (ns && ew) {
        // Stop lines, rather than a centre line running through a junction.
        for (int d = 0; d < 4; ++d) {
            if ((mask & (1u << d)) == 0) continue;
            const Coord step = gridmath::kNeighbours4[size_t(d)];
            const Vec3 dir{float(step.x), 0.0f, float(step.z)};
            const Vec3 perp{-dir.z, 0.0f, dir.x};
            const Vec3 p = centre + dir * (width * 0.46f);
            builder_.addQuad(drape(p - perp * (width * 0.46f) - dir * 0.03f, kMarkLift),
                             drape(p + perp * (width * 0.46f) - dir * 0.03f, kMarkLift),
                             drape(p + perp * (width * 0.46f) + dir * 0.03f, kMarkLift),
                             drape(p - perp * (width * 0.46f) + dir * 0.03f, kMarkLift), paint);
        }
        return;
    }

    // Dashed centre line along the road's axis.
    const bool alongX = ew;
    const int dashes = rc == RoadClass::Highway ? 3 : 2;
    const float dashLen = 0.9f / (float(dashes) * 2.0f);

    for (int i = 0; i < dashes; ++i) {
        const float offset = -0.45f + (float(i) * 2.0f + 0.5f) * dashLen;
        const Vec3 p = centre + (alongX ? Vec3{offset, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, offset});
        addDrapedRect(p.x, p.z, alongX ? dashLen : 0.05f, alongX ? 0.05f : dashLen,
                      kMarkLift, paint);
    }

    // Avenues get a planted median; highways get solid edge lines.
    if (rc == RoadClass::Avenue) {
        addDrapedRect(centre.x, centre.z, alongX ? 1.0f : 0.14f, alongX ? 0.14f : 1.0f,
                      kMarkLift, palette::hex("4A7A3A"));
    } else if (rc == RoadClass::Highway) {
        const float edge = width * 0.42f;
        const Vec3 a = centre + (alongX ? Vec3{0.0f, 0.0f,  edge} : Vec3{ edge, 0.0f, 0.0f});
        const Vec3 b = centre + (alongX ? Vec3{0.0f, 0.0f, -edge} : Vec3{-edge, 0.0f, 0.0f});
        addDrapedRect(a.x, a.z, alongX ? 1.0f : 0.045f, alongX ? 0.045f : 1.0f, kMarkLift, paint);
        addDrapedRect(b.x, b.z, alongX ? 1.0f : 0.045f, alongX ? 0.045f : 1.0f, kMarkLift, paint);
    }
}

void RoadNetwork::buildKerbs(Coord c, RoadClass rc, uint8_t mask,
                             const Vec3& centre, float width, float y) {
    (void)c; (void)y;
    if (rc == RoadClass::Dirt || rc == RoadClass::Footpath || rc == RoadClass::Highway) return;

    const float half  = width * 0.5f;
    const float kerbW = (1.0f - width) * 0.5f;
    if (kerbW <= 0.02f) return;

    for (int d = 0; d < 4; ++d) {
        if ((mask & (1u << d)) != 0) continue;   // road this way, so no kerb
        const Coord step = gridmath::kNeighbours4[size_t(d)];
        const Vec3 dir{float(step.x), 0.0f, float(step.z)};
        const Vec3 pos = centre + dir * (half + kerbW * 0.5f);

        builder_.addGroundedBox({pos.x, drapeY(pos.x, pos.z) - 0.02f, pos.z},
                                {std::fabs(dir.x) > 0.5f ? kerbW : 1.0f, 0.07f,
                                 std::fabs(dir.z) > 0.5f ? kerbW : 1.0f},
                                palette::Pavement);
    }
}

void RoadNetwork::buildBridgeStructure(const WorldGrid& grid, Coord c, float deckY) {
    const float bed = grid.get(c.x, c.z).height;
    const Vec3 centre = tileCentre(c, deckY);

    builder_.addBox(centre + Vec3{0.0f, -0.09f, 0.0f}, {0.9f, 0.12f, 1.0f}, palette::Concrete);

    // Parapets along the sides that the deck does not continue across.
    const bool alongX = hasRoad(c + Coord{1, 0}) || hasRoad(c + Coord{-1, 0});
    if (alongX) {
        builder_.addBox(centre + Vec3{0.0f, 0.12f,  0.46f}, {1.0f, 0.22f, 0.07f}, palette::Concrete);
        builder_.addBox(centre + Vec3{0.0f, 0.12f, -0.46f}, {1.0f, 0.22f, 0.07f}, palette::Concrete);
    } else {
        builder_.addBox(centre + Vec3{ 0.46f, 0.12f, 0.0f}, {0.07f, 0.22f, 1.0f}, palette::Concrete);
        builder_.addBox(centre + Vec3{-0.46f, 0.12f, 0.0f}, {0.07f, 0.22f, 1.0f}, palette::Concrete);
    }

    // A pier every few tiles, down to the bed.
    if (((c.x * 7 + c.z * 13) % 3) == 0) {
        const float height = deckY - bed;
        if (height > 0.2f)
            builder_.addCylinder({centre.x, bed, centre.z}, 0.17f, 0.15f, height - 0.1f, 8,
                                 palette::ConcreteDark, false);
    }
}

float RoadNetwork::traversalCost(Coord c, bool onFoot) const {
    const RoadClass rc = classAt(c);
    if (rc == RoadClass::None) return onFoot ? 2.6f : 1e9f;   // off-road: walkable, undrivable
    if (!onFoot && rc == RoadClass::Footpath) return 1e9f;

    const float speed = onFoot ? std::min(1.6f, speedLimit(c)) : speedLimit(c);
    const float base  = 1.0f / std::max(0.2f, speed);
    // Congestion is squared so a nearly-full road becomes sharply unattractive
    // and traffic diverts before it gridlocks.
    const float jam = congestionAt(c);
    return base * (1.0f + jam * jam * 4.0f);
}

void RoadNetwork::forEachNeighbour(Coord c, bool onFoot,
                                   const std::function<void(Coord)>& visit) const {
    for (const Coord& step : gridmath::kNeighbours4) {
        const Coord n = c + step;
        if (!inBounds(n)) continue;
        if (onFoot ? isWalkable(n) : isDrivable(n)) visit(n);
    }
}

void RoadNetwork::draw() const {
    for (const Mesh& m : chunks_) m.draw();
}

RoadClass RoadNetwork::classForTool(const std::string& buildingId) {
    if (buildingId == "road_dirt")    return RoadClass::Dirt;
    if (buildingId == "road_street")  return RoadClass::Street;
    if (buildingId == "road_avenue")  return RoadClass::Avenue;
    if (buildingId == "road_highway") return RoadClass::Highway;
    if (buildingId == "road_bridge")  return RoadClass::Bridge;
    if (buildingId == "path_foot")    return RoadClass::Footpath;
    return RoadClass::None;
}

} // namespace cityscape
