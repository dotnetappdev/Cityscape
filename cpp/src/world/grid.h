// ---------------------------------------------------------------------------
//  The map.
//
//  Holds per-tile data plus the corner heightmap the terrain mesh is built
//  from. Tile (x,z) spans world x..x+1 / z..z+1 and its corners are heightmap
//  samples (x,z) through (x+1,z+1), so the mesh and the simulation never
//  disagree about where the ground is.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"

#include <cstdint>
#include <vector>

namespace cityscape {

enum class TerrainType : uint8_t {
    DeepWater = 0, ShallowWater, Beach, Grass, Meadow,
    Forest, Soil, Rock, Snow, Riverbank, Count
};

// What the player has painted on a tile. Zones are demand-driven: the player
// paints intent, and the simulation grows buildings when demand and services
// allow.
enum class ZoneType : uint8_t {
    None = 0, ResidentialLow, ResidentialMedium, ResidentialHigh,
    CommercialLow, CommercialHigh, Industrial, Farmland, Park, Office, Count
};

enum TileFlags : uint16_t {
    TF_None      = 0,
    TF_Water     = 1u << 0,
    TF_River     = 1u << 1,
    TF_Coast     = 1u << 2,
    TF_Road      = 1u << 3,
    TF_Occupied  = 1u << 4,
    TF_Powered   = 1u << 5,
    TF_Watered   = 1u << 6,
    TF_Sewered   = 1u << 7,
    TF_Blocked   = 1u << 8,   // cliff, protected land
    TF_Irrigated = 1u << 9,
    TF_Bridge    = 1u << 10,
    TF_Runway    = 1u << 11,
    TF_Rail      = 1u << 12,
};

struct Coord {
    int x = 0, z = 0;
    constexpr Coord() = default;
    constexpr Coord(int x_, int z_) : x(x_), z(z_) {}
    bool operator==(const Coord& o) const { return x == o.x && z == o.z; }
    bool operator!=(const Coord& o) const { return !(*this == o); }
    Coord operator+(const Coord& o) const { return {x + o.x, z + o.z}; }
    Coord operator-(const Coord& o) const { return {x - o.x, z - o.z}; }

    // A negative coordinate is never a real tile, so it doubles as "none".
    static constexpr Coord invalid() { return Coord{-1, -1}; }
    bool valid() const { return x >= 0 && z >= 0; }

    Vec3 centre(float y = 0.0f) const { return {float(x) + 0.5f, y, float(z) + 0.5f}; }
};

// Deliberately a plain struct in a flat array: the simulation sweeps the whole
// grid several times a second, and this keeps it in cache instead of chasing
// pointers across a few hundred thousand heap objects.
struct Tile {
    float       height = 0.0f;        // world-space Y at the tile centre
    TerrainType terrain = TerrainType::Grass;
    ZoneType    zone = ZoneType::None;
    uint16_t    flags = TF_None;
    uint8_t     fertility = 0;        // 0-255, drives crop yield
    uint8_t     treeDensity = 0;      // 0-255, scenery and lumber
    int32_t     buildingId = -1;      // index into BuildingRegistry, or -1
    int32_t     roadId = -1;          // index into RoadNetwork, or -1

    bool isWater()    const { return (flags & TF_Water) != 0; }
    bool hasRoad()    const { return (flags & TF_Road) != 0; }
    bool isOccupied() const { return (flags & TF_Occupied) != 0; }
    bool isBuildable() const {
        return (flags & (TF_Water | TF_Blocked | TF_Occupied | TF_Rail)) == 0;
    }
};

class WorldGrid {
public:
    // Height at sea level. Anything below this connected to the edge is ocean.
    static constexpr float kSeaLevel = 0.0f;

    WorldGrid(int width, int depth, int32_t seed);

    int     width() const { return width_; }
    int     depth() const { return depth_; }
    int32_t seed()  const { return seed_; }

    // --- bounds ---
    bool inBounds(int x, int z) const { return x >= 0 && z >= 0 && x < width_ && z < depth_; }
    bool inBounds(Coord c) const { return inBounds(c.x, c.z); }
    bool inBounds(Coord origin, int sizeX, int sizeZ) const {
        return origin.x >= 0 && origin.z >= 0 &&
               origin.x + sizeX <= width_ && origin.z + sizeZ <= depth_;
    }

    int index(int x, int z) const { return z * width_ + x; }

    // --- tiles ---
    Tile&       at(int x, int z)       { return tiles_[size_t(index(x, z))]; }
    const Tile& at(int x, int z) const { return tiles_[size_t(index(x, z))]; }
    Tile&       at(Coord c)            { return at(c.x, c.z); }
    const Tile& at(Coord c) const      { return at(c.x, c.z); }

    // Bounds-checked read. Out-of-range reads return a blocked water tile so
    // callers sweeping neighbours never need an explicit edge case.
    Tile get(int x, int z) const;
    Tile get(Coord c) const { return get(c.x, c.z); }

    std::vector<Tile>&       rawTiles()       { return tiles_; }
    const std::vector<Tile>& rawTiles() const { return tiles_; }

    // --- heightmap ---
    float getCorner(int x, int z) const;
    void  setCorner(int x, int z, float height);
    std::vector<float>&       rawCorners()       { return corners_; }
    const std::vector<float>& rawCorners() const { return corners_; }

    // Water surface height covering a tile. Oceans sit at sea level, but a
    // hill lake or a river running down a valley has its own surface, so each
    // water tile carries one rather than sharing a global plane.
    float getWaterLevel(int x, int z) const {
        return inBounds(x, z) ? waterLevel_[size_t(index(x, z))] : kSeaLevel;
    }
    float getWaterLevel(Coord c) const { return getWaterLevel(c.x, c.z); }
    void  setWaterLevel(int x, int z, float level) {
        if (inBounds(x, z)) waterLevel_[size_t(index(x, z))] = level;
    }
    std::vector<float>&       rawWaterLevels()       { return waterLevel_; }
    const std::vector<float>& rawWaterLevels() const { return waterLevel_; }

    float waterDepthAt(int x, int z) const;

    // Recomputes every tile's centre height from its four corners. Called
    // after generation and after any terraforming the player does.
    void rebuildTileHeights();

    // Bilinear height at any world position -- agents use this to stay glued
    // to the ground as they walk and drive between tile centres.
    float sampleHeight(float worldX, float worldZ) const;
    float sampleHeight(const Vec3& world) const { return sampleHeight(world.x, world.z); }

    // Steepest height difference across a tile -- blocks building on cliffs.
    float slopeAt(int x, int z) const;
    float maxSlopeInFootprint(Coord origin, int sizeX, int sizeZ) const;

    // Flattens a footprint to its average height and returns that height.
    float levelFootprint(Coord origin, int sizeX, int sizeZ);
    // Flattens a footprint to an explicit height.
    void  levelFootprintTo(Coord origin, int sizeX, int sizeZ, float height);
    // Highest water surface on or touching a footprint, or -inf if it is dry.
    float highestAdjacentWaterLevel(Coord origin, int sizeX, int sizeZ) const;
    // Mean water surface over the water tiles of a footprint.
    float averageWaterLevel(Coord origin, int sizeX, int sizeZ) const;
    // Average of the corner heights under a footprint, changing nothing.
    float averageCornerHeight(Coord origin, int sizeX, int sizeZ) const;

    bool isWaterAdjacent(Coord c) const;
    bool isRoadAdjacent(Coord c) const;
    bool tryFindAdjacentRoad(Coord origin, int sizeX, int sizeZ, Coord& road) const;

    void setFlag(Coord c, uint16_t flag, bool on);
    bool hasFlag(Coord c, uint16_t flag) const;

private:
    int                width_ = 0;
    int                depth_ = 0;
    int32_t            seed_  = 0;
    std::vector<Tile>  tiles_;
    std::vector<float> corners_;     // (width+1) * (depth+1)
    std::vector<float> waterLevel_;  // water surface height per tile
};

} // namespace cityscape
