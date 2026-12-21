#include "world/terrain_renderer.h"
#include "mesh/nature.h"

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

// Ground cover is not one colour with speckle on it. Real grass drifts
// between lush and parched over tens of metres, dries out on high ground and
// on anything steep enough to shed water, and stays green in the hollows.
// These are the tones it moves between.
namespace {
const Color kGrassLush = palette::hex("4C7342");
const Color kGrassMid  = palette::hex("67834E");
const Color kGrassDry  = palette::hex("8C8B5B");
const Color kGrassWorn = palette::hex("756E4E");

bool isGrassy(TerrainType t) {
    return t == TerrainType::Grass || t == TerrainType::Meadow ||
           t == TerrainType::Riverbank;
}
}  // namespace

Color TerrainRenderer::grassColor(int x, int z, TerrainType type, float slope,
                                  float aboveWater) const {
    const float fx = float(x), fz = float(z);

    // Two scales of patchiness: broad bands of drier and greener ground, and
    // a finer break-up on top so no two neighbours match exactly.
    const float broad = groundNoise_.fbm01(fx, fz, 3, 0.055f);
    const float fine  = groundNoise_.fbm01(fx + 311.0f, fz - 197.0f, 2, 0.21f);
    float dryness = broad * 0.68f + fine * 0.32f;

    // Low ground near the water table stays green; high ground burns off.
    dryness += cityscape::clampf(aboveWater * 0.055f, -0.18f, 0.3f);
    dryness = cityscape::clampf(dryness, 0.0f, 1.0f);

    Color c = dryness < 0.5f ? cityscape::lerp(kGrassLush, kGrassMid, dryness * 2.0f)
                             : cityscape::lerp(kGrassMid, kGrassDry, (dryness - 0.5f) * 2.0f);

    // Anything steep sheds its soil, so the cover thins and the ground shows.
    c = cityscape::lerp(c, kGrassWorn, cityscape::clampf((slope - 0.35f) * 1.1f, 0.0f, 0.55f));

    if (type == TerrainType::Riverbank) c = cityscape::lerp(c, kGrassLush, 0.35f);

    // Lying snow. It settles on the flat and blows off anything steep, and
    // never quite covers: a little of the ground always shows through.
    if (snowCover_ > 0.01f) {
        const float holds = cityscape::clampf(1.0f - slope * 1.6f, 0.15f, 1.0f);
        const Color lying = palette::jitterBy(palette::hex("EAEEF2"),
                                              tileVariation(z, x) * 2.0f - 1.0f, 0.035f);
        c = cityscape::lerp(c, lying, cityscape::clampf(snowCover_ * holds * 0.94f, 0.0f, 0.94f));
    }

    // A last touch of per-tile noise so the facets do not line up in rows.
    return palette::jitterBy(c, tileVariation(x, z) * 2.0f - 1.0f, 0.03f);
}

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
    return palette::jitterBy(base, variation * 2.0f - 1.0f, spread);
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
    groundBuilder_.setSurface(surfaces::Matt);
    groundBuilder_.setSurface(surfaces::Matt);
    sceneryBuilder_.clear();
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

            // Steepest drop across the tile, as a slope.
            const float slope = std::max(std::fabs(h00 - h11), std::fabs(h10 - h01));
            Color color = isGrassy(tile.terrain)
                              ? grassColor(x, z, tile.terrain, slope,
                                           (h00 + h11) * 0.5f - WorldGrid::kSeaLevel)
                              : terrainColor(tile.terrain, tileVariation(x, z));
            // Worked land is bare earth between the rows, not meadow. Without
            // this a field reads as grass with something scattered on it.
            if (tile.zone == ZoneType::Farmland)
                color = cityscape::lerp(color,
                                      palette::jitterBy(palette::Soil, tileVariation(x, z), 0.07f),
                                      0.72f);

            // Wound counter-clockwise seen from above so the face normal
            // points at the sky; the split follows the shorter diagonal so a
            // saddle tile keeps its shape instead of folding the wrong way.
            // The two halves of a tile are shaded very slightly apart. Flat
            // ground otherwise reads as a grid of identical lozenges.
            const float half = (tileVariation(x * 7 + 1, z * 3 + 5) - 0.5f) * 0.045f;
            const Color ca = palette::jitterBy(color,  half, 1.0f);
            const Color cb = palette::jitterBy(color, -half, 1.0f);
            if (std::fabs(h00 - h11) <= std::fabs(h10 - h01)) {
                groundBuilder_.addTriangle(p00, p01, p11, ca);
                groundBuilder_.addTriangle(p00, p11, p10, cb);
            } else {
                groundBuilder_.addTriangle(p00, p01, p10, ca);
                groundBuilder_.addTriangle(p01, p11, p10, cb);
            }

            scatterScenery(grid, x, z, tile);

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
    sceneryBuilder_.toMesh(chunk.scenery);
    waterBuilder_.toMesh(chunk.water);
}

void TerrainRenderer::scatterScenery(const WorldGrid& grid, int x, int z, const Tile& tile) {
    if (tile.isWater() || tile.isOccupied() || tile.hasRoad()) return;
    // Zoned land is managed land: a tree standing in the middle of a sown
    // field is wrong, and it hides the crop underneath it.
    if (tile.zone != ZoneType::None) return;
    if (sceneryDensity_ <= 0.0f) return;

    // A tree is far wider than the tile it stands on, so one planted beside a
    // street or a wall hangs over it. Keeping a one-tile margin around
    // anything built is what stops a town filling up with trees growing
    // through its own roofs.
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const Tile n = grid.get(x + dx, z + dz);
            if (n.isOccupied() || n.hasRoad() || n.zone != ZoneType::None) return;
        }

    // One stream per tile, seeded from the coordinates, so the same map always
    // grows the same forest no matter which chunk is rebuilt or when.
    Rng rng(int32_t(uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u));

    const float density = float(tile.treeDensity) / 255.0f * sceneryDensity_;
    if (density > 0.01f && rng.chance(density)) {
        const float ox = float(x) + rng.range(0.18f, 0.82f);
        const float oz = float(z) + rng.range(0.18f, 0.82f);
        const TreeKind kind =
            nature::kindForTile(tile.terrain, tile.height, heightScale_, rng);

        sceneryBuilder_.pushMatrix();
        sceneryBuilder_.translate(ox, grid.sampleHeight(ox, oz), oz);
        sceneryBuilder_.rotateY(rng.range(0.0f, 360.0f));
        // Slight scale variation so a stand of one species still has a varied
        // skyline rather than looking stamped.
        sceneryBuilder_.scale(rng.range(0.82f, 1.18f));
        nature::buildTree(sceneryBuilder_, kind, rng.nextUInt() & 0x7FFFFFFF, season_);
        sceneryBuilder_.popMatrix();
    }

    // Loose dressing: boulders on bare rock, wildflowers across the meadows.
    if (tile.terrain == TerrainType::Rock && rng.chance(0.10f * sceneryDensity_)) {
        const float ox = float(x) + rng.range(0.25f, 0.75f);
        const float oz = float(z) + rng.range(0.25f, 0.75f);
        sceneryBuilder_.pushMatrix();
        sceneryBuilder_.translate(ox, grid.sampleHeight(ox, oz), oz);
        sceneryBuilder_.rotateY(rng.range(0.0f, 360.0f));
        nature::buildRock(sceneryBuilder_, rng.nextUInt() & 0x7FFFFFFF, rng.range(0.7f, 1.6f));
        sceneryBuilder_.popMatrix();
    } else if (tile.terrain == TerrainType::Meadow && rng.chance(0.14f * sceneryDensity_)) {
        const float ox = float(x) + rng.range(0.25f, 0.75f);
        const float oz = float(z) + rng.range(0.25f, 0.75f);
        sceneryBuilder_.pushMatrix();
        sceneryBuilder_.translate(ox, grid.sampleHeight(ox, oz), oz);
        nature::buildFlowerPatch(sceneryBuilder_, rng.nextUInt() & 0x7FFFFFFF);
        sceneryBuilder_.popMatrix();
    }
}

void TerrainRenderer::drawGround() const {
    for (const Chunk& c : chunks_) c.ground.draw();
}

void TerrainRenderer::drawScenery() const {
    for (const Chunk& c : chunks_) c.scenery.draw();
}

void TerrainRenderer::drawWater() const {
    for (const Chunk& c : chunks_) c.water.draw();
}

} // namespace cityscape
