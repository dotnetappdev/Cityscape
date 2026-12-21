// ---------------------------------------------------------------------------
//  Roads: the data, the geometry, and the graph traffic drives on.
//
//  Each tile stores a class and a four-bit connection mask, and the mesh for a
//  tile is chosen from that mask -- so dragging a road automatically produces
//  corners, T-junctions and crossroads without the player placing a single
//  special piece.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cityscape {

enum class RoadClass : uint8_t {
    None = 0, Footpath, Dirt, Street, Avenue, Highway, Bridge, Count
};

class RoadNetwork {
public:
    static constexpr int   kChunkSize  = 24;
    static constexpr float kSurfaceLift = 0.045f;

    void initialise(const WorldGrid& grid);

    int tileCount() const { return tileCount_; }

    RoadClass classAt(Coord c) const;
    bool  hasRoad(Coord c)    const { return classAt(c) != RoadClass::None; }
    bool  isDrivable(Coord c) const;
    bool  isWalkable(Coord c) const;
    float speedLimit(Coord c) const;
    float capacity(Coord c)   const;
    bool  allowsFrontage(Coord c) const;

    float trafficAt(Coord c)    const;
    float congestionAt(Coord c) const;
    void  reportTraffic(Coord c, float amount);
    void  decayTraffic(float deltaTime);

    bool place(WorldGrid& grid, Coord c, RoadClass roadClass);
    bool remove(WorldGrid& grid, Coord c);
    void clearAll(WorldGrid& grid);

    // Cost of moving onto a tile, in seconds. Congestion makes a tile
    // expensive, which is what makes traffic route around a jam rather than
    // queueing into it forever.
    float traversalCost(Coord c, bool onFoot) const;
    void  forEachNeighbour(Coord c, bool onFoot, const std::function<void(Coord)>& visit) const;

    float surfaceY(Coord c) const;

    void refresh(const WorldGrid& grid);   // rebuilds any dirty chunks
    void draw() const;

    static RoadClass classForTool(const std::string& buildingId);

private:
    void  markDirty(Coord c);
    void  refreshMasksAround(Coord c);
    void  refreshMask(Coord c);
    void  rebuildChunk(const WorldGrid& grid, int index);
    void  buildTile(const WorldGrid& grid, Coord c, RoadClass rc, uint8_t mask, float wear);
    void  buildMarkings(Coord c, RoadClass rc, uint8_t mask, const Vec3& centre, float width);
    void  buildKerbs(Coord c, RoadClass rc, uint8_t mask, const Vec3& centre, float width, float y);

    // Draping. A road tile is not flat: its surface follows the terrain under
    // it, or the ground falls away beneath the downhill edge and the
    // carriageway hangs in the air like a diving board. These hold whatever
    // the tile being built needs, so the helpers below can sample it.
    const WorldGrid* drapeGrid_ = nullptr;
    bool             drapeFlat_ = false;   // bridges: a level deck, not terrain
    float            drapeFlatY_ = 0.0f;

    // Ground height at a world position, plus the surface lift.
    float drapeY(float x, float z, float lift = 0.0f) const;
    Vec3  drape(const Vec3& p, float lift = 0.0f) const {
        return {p.x, drapeY(p.x, p.z, lift), p.z};
    }
    // An axis-aligned patch whose four corners each sit on the ground.
    void  addDrapedRect(float cx, float cz, float sx, float sz, float lift, const Color& col);
    void  buildBridgeStructure(const WorldGrid& grid, Coord c, float deckY);
    float neighbourSurfaceY(const WorldGrid& grid, Coord n) const;

    int index(Coord c) const { return c.z * width_ + c.x; }
    bool inBounds(Coord c) const {
        return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_;
    }

    int width_ = 0, depth_ = 0;
    std::vector<RoadClass> class_;
    std::vector<uint8_t>   mask_;
    std::vector<float>     wear_;      // 0-1, rises with traffic, drives the worn look
    std::vector<float>     traffic_;   // smoothed volume per tile, for the overlay

    std::vector<Mesh>    chunks_;
    std::vector<uint8_t> chunkDirty_;
    int chunksX_ = 0, chunksZ_ = 0;
    int tileCount_ = 0;

    MeshBuilder builder_;
    const WorldGrid* grid_ = nullptr;   // borrowed, for geometry queries
};

} // namespace cityscape
