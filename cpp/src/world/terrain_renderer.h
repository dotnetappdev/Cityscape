// ---------------------------------------------------------------------------
//  Terrain meshing.
//
//  The map is split into fixed-size chunks so terraforming or a zone change
//  only re-meshes the square it touched rather than the whole island. Ground
//  and water are separate meshes per chunk because they draw in different
//  passes with different shaders.
// ---------------------------------------------------------------------------
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <cmath>

#include "math/noise.h"
#include "mesh/nature.h"
#include "render/mesh.h"
#include "world/grid.h"
#include "world/terrain.h"

#include <vector>

namespace cityscape {

class RoadNetwork;

class TerrainRenderer {
public:
    static constexpr int kChunkSize = 24;

    void build(const WorldGrid& grid);

    // Scenery density scales how many trees are scattered. Lowering it is the
    // cheapest way to trade detail for frame rate on weak hardware.
    void setSceneryDensity(float d) { sceneryDensity_ = clampf(d, 0.0f, 1.0f); }
    // The sea beyond the edge of the map, out to the horizon.
    void buildOpenSea(const WorldGrid& grid);
    // The streets, for the trees along their pavements.
    // None where `keepOpen` says vehicles come and go.
    void setStreets(const RoadNetwork* roads, std::function<bool(Coord)> keepOpen) { roads_ = roads; keepOpen_ = std::move(keepOpen); }
    void setSeason(float season01)  { season_ = saturate(season01); stock_.clear(); }
    void setHeightScale(float s)    { heightScale_ = s; }

    // Flags the chunk containing a tile for rebuilding on the next refresh.
    void markDirty(const WorldGrid& grid, Coord tile);
    void markAllDirty();
    void refresh(const WorldGrid& grid);

    // Ground draws opaque, water draws blended afterwards.
    void drawGround() const;
    void drawScenery();
    // Where it is being looked at from: trees near there have all their leaves.
    void look(const Vec3& eye) { eye_ = eye; }
    void drawWater() const;

    bool hasWater() const { return hasWater_; }
    int  chunksX()  const { return chunksX_; }
    int  chunksZ()  const { return chunksZ_; }

    static Color terrainColor(TerrainType type, float variation);
    // Grass, meadow and riverbank, which get patchiness rather than a flat
    // colour with speckle on it.
    Color groundColour(const WorldGrid& grid, int x, int z) const;
    Color grassColor(int x, int z, TerrainType type, float slope, float aboveWater) const;

public:
    // Returns true when the change was big enough to need a rebuild.
    bool setSnowCover(float cover) {
        if (std::fabs(cover - snowCover_) < 0.08f) return false;
        snowCover_ = cover;
        return true;
    }
    float snowCover() const { return snowCover_; }

private:

private:
    // One tree out of the stock, and where it stands. Woods are kept in small lots, each
    // baked into one mesh of light trees and drawn tree by tree when somebody is near.
    struct Stood { Mat4 at; uint16_t look; };
    struct Lot { Mesh mesh; std::vector<Stood> trees; Vec3 lo, hi; };
    struct Stock { MeshBuilder light; Mesh far, near; bool made = false, full = false; };
    static constexpr int kLot = 8, kLots = kChunkSize / kLot, kLooks = 8, kStreets = int(TreeKind::Count);     // after the trees: street trees, wide and narrow, then flowers and rocks
    Stock& stock(size_t look, bool full);
    void plant(int x, int z, size_t kind, uint32_t pick, const Mat4& at);

    struct Chunk {
        std::array<Lot, size_t(kLots * kLots)> woods;
        Mesh ground;
        Mesh scenery;
        Mesh water;
        bool dirty = true;
    };

    void buildChunk(const WorldGrid& grid, int cx, int cz, Chunk& chunk);
    void scatterScenery(const WorldGrid& grid, int x, int z, const Tile& tile);

    std::vector<Chunk> chunks_; Chunk* planting_ = nullptr; std::vector<std::unique_ptr<Stock>> stock_; Vec3 eye_{0, 1e9f, 0};
    int  chunksX_ = 0;
    int  chunksZ_ = 0;
    bool hasWater_ = false;

    // Reused between chunk builds so meshing does not churn the allocator.
    MeshBuilder groundBuilder_;
    Noise       groundNoise_{20261219u};
    // Lying snow, 0 to 1. Baked into the ground colour, so the terrain is
    // rebuilt when it changes enough to see rather than every frame.
    float       snowCover_ = 0.0f;
    MeshBuilder sceneryBuilder_;
    MeshBuilder waterBuilder_;

    const RoadNetwork* roads_ = nullptr; std::function<bool(Coord)> keepOpen_;
    float sceneryDensity_ = 1.0f;
    float season_         = 0.35f;
    float heightScale_    = 26.0f;
    Mesh openSea_;
};

} // namespace cityscape
