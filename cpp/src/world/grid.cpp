#include "world/grid.h"

#include <algorithm>
#include <limits>

namespace cityscape {

WorldGrid::WorldGrid(int width, int depth, int32_t seed)
    : width_(std::max(16, width)), depth_(std::max(16, depth)), seed_(seed) {
    tiles_.assign(size_t(width_) * size_t(depth_), Tile{});
    corners_.assign(size_t(width_ + 1) * size_t(depth_ + 1), 0.0f);
    waterLevel_.assign(size_t(width_) * size_t(depth_), 0.0f);
}

Tile WorldGrid::get(int x, int z) const {
    if (!inBounds(x, z)) {
        Tile edge;
        edge.terrain = TerrainType::DeepWater;
        edge.flags   = TF_Water | TF_Blocked;
        return edge;
    }
    return tiles_[size_t(index(x, z))];
}

float WorldGrid::getCorner(int x, int z) const {
    x = std::clamp(x, 0, width_);
    z = std::clamp(z, 0, depth_);
    return corners_[size_t(z) * size_t(width_ + 1) + size_t(x)];
}

void WorldGrid::setCorner(int x, int z, float height) {
    if (x < 0 || z < 0 || x > width_ || z > depth_) return;
    corners_[size_t(z) * size_t(width_ + 1) + size_t(x)] = height;
}

float WorldGrid::waterDepthAt(int x, int z) const {
    if (!inBounds(x, z)) return 0.0f;
    const Tile& t = tiles_[size_t(index(x, z))];
    if (!t.isWater()) return 0.0f;
    return std::max(0.0f, waterLevel_[size_t(index(x, z))] - t.height);
}

void WorldGrid::rebuildTileHeights() {
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            tiles_[size_t(index(x, z))].height =
                (getCorner(x, z) + getCorner(x + 1, z) +
                 getCorner(x, z + 1) + getCorner(x + 1, z + 1)) * 0.25f;
}

float WorldGrid::sampleHeight(float worldX, float worldZ) const {
    const float fx = clampf(worldX, 0.0f, float(width_));
    const float fz = clampf(worldZ, 0.0f, float(depth_));
    const int x0 = int(std::floor(fx));
    const int z0 = int(std::floor(fz));
    const float tx = fx - float(x0);
    const float tz = fz - float(z0);

    const float h00 = getCorner(x0,     z0);
    const float h10 = getCorner(x0 + 1, z0);
    const float h01 = getCorner(x0,     z0 + 1);
    const float h11 = getCorner(x0 + 1, z0 + 1);

    return lerpf(lerpf(h00, h10, tx), lerpf(h01, h11, tx), tz);
}

float WorldGrid::slopeAt(int x, int z) const {
    const float a = getCorner(x, z);
    const float b = getCorner(x + 1, z);
    const float c = getCorner(x, z + 1);
    const float d = getCorner(x + 1, z + 1);
    return std::max(std::max(a, b), std::max(c, d)) -
           std::min(std::min(a, b), std::min(c, d));
}

float WorldGrid::maxSlopeInFootprint(Coord origin, int sizeX, int sizeZ) const {
    float lowest  =  std::numeric_limits<float>::max();
    float highest = -std::numeric_limits<float>::max();
    for (int z = origin.z; z <= origin.z + sizeZ; ++z)
        for (int x = origin.x; x <= origin.x + sizeX; ++x) {
            const float h = getCorner(x, z);
            lowest  = std::min(lowest, h);
            highest = std::max(highest, h);
        }
    return highest - lowest;
}

float WorldGrid::averageCornerHeight(Coord origin, int sizeX, int sizeZ) const {
    double sum = 0.0;
    int count = 0;
    for (int z = origin.z; z <= origin.z + sizeZ; ++z)
        for (int x = origin.x; x <= origin.x + sizeX; ++x) {
            sum += double(getCorner(x, z));
            ++count;
        }
    return count > 0 ? float(sum / double(count)) : 0.0f;
}

void WorldGrid::levelFootprintTo(Coord origin, int sizeX, int sizeZ, float height) {
    for (int z = origin.z; z <= origin.z + sizeZ; ++z)
        for (int x = origin.x; x <= origin.x + sizeX; ++x) {
            // A corner shared with a road belongs to the road. Moving it bent
            // the carriageway and pushed the ground up through the tarmac.
            bool road = false;
            for (int tz = z - 1; tz <= z; ++tz)
                for (int tx = x - 1; tx <= x; ++tx)
                    if (inBounds(tx, tz) && at(tx, tz).hasRoad()) road = true;
            if (!road) setCorner(x, z, height);
        }
    rebuildTileHeights();
}

float WorldGrid::highestAdjacentWaterLevel(Coord origin, int sizeX, int sizeZ) const {
    float highest = -std::numeric_limits<float>::max();
    for (int z = origin.z - 1; z <= origin.z + sizeZ; ++z)
        for (int x = origin.x - 1; x <= origin.x + sizeX; ++x) {
            if (!inBounds(x, z)) continue;
            if (!at(x, z).isWater()) continue;
            highest = std::max(highest, getWaterLevel(x, z));
        }
    return highest;
}

float WorldGrid::averageWaterLevel(Coord origin, int sizeX, int sizeZ) const {
    double sum = 0.0;
    int count = 0;
    for (int z = origin.z; z < origin.z + sizeZ; ++z)
        for (int x = origin.x; x < origin.x + sizeX; ++x) {
            if (!inBounds(x, z) || !at(x, z).isWater()) continue;
            sum += double(getWaterLevel(x, z));
            ++count;
        }
    return count > 0 ? float(sum / double(count)) : kSeaLevel;
}

float WorldGrid::levelFootprint(Coord origin, int sizeX, int sizeZ) {
    const float target = averageCornerHeight(origin, sizeX, sizeZ);
    for (int z = origin.z; z <= origin.z + sizeZ; ++z)
        for (int x = origin.x; x <= origin.x + sizeX; ++x)
            setCorner(x, z, target);
    rebuildTileHeights();
    return target;
}

bool WorldGrid::isWaterAdjacent(Coord c) const {
    static const int dx[] = {1, -1, 0, 0};
    static const int dz[] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i)
        if (get(c.x + dx[i], c.z + dz[i]).isWater()) return true;
    return false;
}

bool WorldGrid::isRoadAdjacent(Coord c) const {
    static const int dx[] = {1, -1, 0, 0};
    static const int dz[] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i)
        if (get(c.x + dx[i], c.z + dz[i]).hasRoad()) return true;
    return false;
}

bool WorldGrid::tryFindAdjacentRoad(Coord origin, int sizeX, int sizeZ, Coord& road) const {
    // Walk the ring just outside the footprint and take the first road found.
    for (int x = origin.x - 1; x <= origin.x + sizeX; ++x) {
        if (get(x, origin.z - 1).hasRoad())     { road = {x, origin.z - 1};     return true; }
        if (get(x, origin.z + sizeZ).hasRoad()) { road = {x, origin.z + sizeZ}; return true; }
    }
    for (int z = origin.z - 1; z <= origin.z + sizeZ; ++z) {
        if (get(origin.x - 1, z).hasRoad())     { road = {origin.x - 1, z};     return true; }
        if (get(origin.x + sizeX, z).hasRoad()) { road = {origin.x + sizeX, z}; return true; }
    }
    return false;
}

void WorldGrid::setFlag(Coord c, uint16_t flag, bool on) {
    if (!inBounds(c)) return;
    Tile& t = at(c);
    if (on) t.flags |= flag;
    else    t.flags = uint16_t(t.flags & ~flag);
}

bool WorldGrid::hasFlag(Coord c, uint16_t flag) const {
    return inBounds(c) && (at(c).flags & flag) != 0;
}

} // namespace cityscape
