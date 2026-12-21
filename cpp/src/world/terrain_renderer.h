// ---------------------------------------------------------------------------
//  Terrain meshing.
//
//  The map is split into fixed-size chunks so terraforming or a zone change
//  only re-meshes the square it touched rather than the whole island. Ground
//  and water are separate meshes per chunk because they draw in different
//  passes with different shaders.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"
#include "world/grid.h"

#include <vector>

namespace cityscape {

class TerrainRenderer {
public:
    static constexpr int kChunkSize = 24;

    void build(const WorldGrid& grid);

    // Flags the chunk containing a tile for rebuilding on the next refresh.
    void markDirty(const WorldGrid& grid, Coord tile);
    void markAllDirty();
    void refresh(const WorldGrid& grid);

    // Ground draws opaque, water draws blended afterwards.
    void drawGround() const;
    void drawWater() const;

    bool hasWater() const { return hasWater_; }
    int  chunksX()  const { return chunksX_; }
    int  chunksZ()  const { return chunksZ_; }

    static Color terrainColor(TerrainType type, float variation);

private:
    struct Chunk {
        Mesh ground;
        Mesh water;
        bool dirty = true;
    };

    void buildChunk(const WorldGrid& grid, int cx, int cz, Chunk& chunk);

    std::vector<Chunk> chunks_;
    int  chunksX_ = 0;
    int  chunksZ_ = 0;
    bool hasWater_ = false;

    // Reused between chunk builds so meshing does not churn the allocator.
    MeshBuilder groundBuilder_;
    MeshBuilder waterBuilder_;
};

} // namespace cityscape
