#include "world/terrain_renderer.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// A cheap, stable per-tile hash. Used to vary tile colour so large stretches
// of one terrain type do not read as a flat sheet of colour.
float tileVariation(int x, int z) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFu) / 65535.0f;
}

} // namespace

Color TerrainRenderer::terrainColor(TerrainType type, float variation) {
    // Hand-picked palette. Kept in gamma space to match the original build.
    Color base;
    float spread = 0.05f;
    switch (type) {
        case TerrainType::DeepWater:    base = palette::hex("1C3B55"); spread = 0.03f; break;
        case TerrainType::ShallowWater: base = palette::hex("2E6E7E"); spread = 0.03f; break;
        case TerrainType::Beach:        base = palette::hex("D8C89A"); spread = 0.04f; break;
        case TerrainType::Grass:        base = palette::hex("6E9B52"); spread = 0.07f; break;
        case TerrainType::Meadow:       base = palette::hex("87A94F"); spread = 0.07f; break;
        case TerrainType::Forest:       base = palette::hex("3F6B3A"); spread = 0.08f; break;
        case TerrainType::Soil:         base = palette::hex("7A5A3C"); spread = 0.06f; break;
        case TerrainType::Rock:         base = palette::hex("7E7A74"); spread = 0.06f; break;
        case TerrainType::Snow:         base = palette::hex("E8ECEF"); spread = 0.02f; break;
        case TerrainType::Riverbank:    base = palette::hex("6F8A4A"); spread = 0.06f; break;
        default:                        base = palette::hex("6E9B52"); break;
    }
    // variation is 0..1; centre it so tiles go both lighter and darker.
    return palette::jitter(base, spread, variation * 2.0f - 1.0f);
}

void TerrainRenderer::build(const WorldGrid& grid) {
    chunksX_ = (grid.width() + kChunkSize - 1) / kChunkSize;
    chunksZ_ = (grid.depth() + kChunkSize - 1) / kChunkSize;
    chunks_.clear();
    chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    markAllDirty();
    refresh(grid);
}

void TerrainRenderer::markAllDirty() {
    for (Chunk& c : chunks_) c.dirty = true;
}

void TerrainRenderer::markDirty(const WorldGrid& grid, Coord tile) {
    if (!grid.inBounds(tile)) return;
    const int cx = tile.x / kChunkSize;
    const int cz = tile.z / kChunkSize;
    if (cx < 0 || cz < 0 || cx >= chunksX_ || cz >= chunksZ_) return;
    chunks_[size_t(cz) * size_t(chunksX_) + size_t(cx)].dirty = true;

    // A tile on a chunk seam contributes to its neighbour's edge triangles, so
    // that chunk has to be rebuilt too or a crack appears along the boundary.
    if (tile.x % kChunkSize == 0 && cx > 0)
        chunks_[size_t(cz) * size_t(chunksX_) + size_t(cx - 1)].dirty = true;
    if (tile.z % kChunkSize == 0 && cz > 0)
        chunks_[size_t(cz - 1) * size_t(chunksX_) + size_t(cx)].dirty = true;
}

void TerrainRenderer::refresh(const WorldGrid& grid) {
    hasWater_ = false;
    for (int cz = 0; cz < chunksZ_; ++cz)
        for (int cx = 0; cx < chunksX_; ++cx) {
            Chunk& chunk = chunks_[size_t(cz) * size_t(chunksX_) + size_t(cx)];
            if (chunk.dirty) {
                buildChunk(grid, cx, cz, chunk);
                chunk.dirty = false;
            }
            if (!chunk.water.empty()) hasWater_ = true;
        }
}

void TerrainRenderer::buildChunk(const WorldGrid& grid, int cx, int cz, Chunk& chunk) {
    groundBuilder_.clear();
    waterBuilder_.clear();

    const int x0 = cx * kChunkSize;
    const int z0 = cz * kChunkSize;
    const int x1 = std::min(x0 + kChunkSize, grid.width());
    const int z1 = std::min(z0 + kChunkSize, grid.depth());

    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            const Tile& tile = grid.at(x, z);

            const float h00 = grid.getCorner(x,     z);
            const float h10 = grid.getCorner(x + 1, z);
            const float h01 = grid.getCorner(x,     z + 1);
            const float h11 = grid.getCorner(x + 1, z + 1);

            const Vec3 p00{float(x),     h00, float(z)};
            const Vec3 p10{float(x + 1), h10, float(z)};
            const Vec3 p11{float(x + 1), h11, float(z + 1)};
            const Vec3 p01{float(x),     h01, float(z + 1)};

            const Color color = terrainColor(tile.terrain, tileVariation(x, z));

            // Wound counter-clockwise seen from above so the face normal
            // points at the sky; the split follows the shorter diagonal so a
            // saddle tile keeps its shape instead of folding the wrong way.
            if (std::fabs(h00 - h11) <= std::fabs(h10 - h01)) {
                groundBuilder_.addTriangle(p00, p01, p11, color);
                groundBuilder_.addTriangle(p00, p11, p10, color);
            } else {
                groundBuilder_.addTriangle(p00, p01, p10, color);
                groundBuilder_.addTriangle(p01, p11, p10, color);
            }

            if (tile.isWater()) {
                const float surface = grid.getWaterLevel(x, z);
                // Alpha carries depth for the water shader to tint with.
                const float depth = saturate(grid.waterDepthAt(x, z) / 4.0f);
                const Color waterColor{1.0f, 1.0f, 1.0f, depth};
                const Vec3 w00{float(x),     surface, float(z)};
                const Vec3 w10{float(x + 1), surface, float(z)};
                const Vec3 w11{float(x + 1), surface, float(z + 1)};
                const Vec3 w01{float(x),     surface, float(z + 1)};
                waterBuilder_.addQuad(w00, w01, w11, w10, waterColor);
            }
        }
    }

    groundBuilder_.toMesh(chunk.ground);
    waterBuilder_.toMesh(chunk.water);
}

void TerrainRenderer::drawGround() const {
    for (const Chunk& c : chunks_) c.ground.draw();
}

void TerrainRenderer::drawWater() const {
    for (const Chunk& c : chunks_) c.water.draw();
}

} // namespace cityscape
