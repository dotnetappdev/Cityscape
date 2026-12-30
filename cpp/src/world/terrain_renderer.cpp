#include "world/terrain_renderer.h"
#include "render/shader.h"
#include "mesh/nature.h"
#include "buildings/road_network.h"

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
        case TerrainType::DeepWater:    base = palette::hex("4A4638"); spread = 0.05f; break;
        case TerrainType::ShallowWater: base = palette::hex("6B6149"); spread = 0.05f; break;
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
    buildOpenSea(grid);
}

void TerrainRenderer::buildOpenSea(const WorldGrid& grid) {
    waterBuilder_.clear();
    const float w = float(grid.width()), d = float(grid.depth()), y = WorldGrid::kSeaLevel, far = 1500.0f;
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Color deep{0.1f, 0.25f, 0.35f, 1.0f};
    auto sheet = [&](float x0, float z0, float x1, float z1) {
        waterBuilder_.addSmoothTriangle({Vec3{x0, y, z0}, {x0, y, z1}, {x1, y, z1}}, {up, up, up}, {deep, deep, deep});
        waterBuilder_.addSmoothTriangle({Vec3{x0, y, z0}, {x1, y, z1}, {x1, y, z0}}, {up, up, up}, {deep, deep, deep});
    };
    sheet(-far, -far, w + far, 0.0f);
    sheet(-far, d, w + far, d + far);
    sheet(-far, 0.0f, 0.0f, d);
    sheet(w, 0.0f, w + far, d);
    waterBuilder_.toMesh(openSea_);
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

Color TerrainRenderer::groundColour(const WorldGrid& grid, int x, int z) const {
        const Tile& tile = grid.at(x, z);
        const float h00 = grid.getCorner(x, z),     h10 = grid.getCorner(x + 1, z);
        const float h01 = grid.getCorner(x, z + 1), h11 = grid.getCorner(x + 1, z + 1);
        const float slope = std::max(std::fabs(h00 - h11), std::fabs(h10 - h01));
        Color color = isGrassy(tile.terrain)
                          ? grassColor(x, z, tile.terrain, slope,
                                       (h00 + h11) * 0.5f - WorldGrid::kSeaLevel)
                          : terrainColor(tile.terrain, tileVariation(x, z));
        // Worked land is bare earth between the rows, not meadow.
        if (tile.zone == ZoneType::Farmland)
            color = cityscape::lerp(color, palette::jitterBy(palette::Soil, tileVariation(x, z), 0.07f),
                                    0.72f);
        // Built-up land is yards and paving, not lawn. Streets take it too,
        // so the verge beside a kerb matches the block behind it.
        const bool urban = tile.zone == ZoneType::CommercialHigh ||
                           tile.zone == ZoneType::CommercialLow ||
                           tile.zone == ZoneType::ResidentialHigh ||
                           tile.zone == ZoneType::Industrial || tile.zone == ZoneType::Office;
        if (urban || tile.isOccupied())
            color = cityscape::lerp(color, palette::hex("8F8A80"), urban ? 0.85f : 0.55f);
        return color;
    }

void TerrainRenderer::buildChunk(const WorldGrid& grid, int cx, int cz, Chunk& chunk) {
    groundBuilder_.clear();
    groundBuilder_.setSurface(surfaces::Ground);
    sceneryBuilder_.clear(); planting_ = &chunk; for (Lot& lot : chunk.woods) lot.trees.clear();
    waterBuilder_.clear();

    const int x0 = cx * kChunkSize;
    const int z0 = cz * kChunkSize;
    const int x1 = std::min(x0 + kChunkSize, grid.width());
    const int z1 = std::min(z0 + kChunkSize, grid.depth());

    auto tileColor = [&](int x, int z) { return groundColour(grid, x, z); };
    auto cornerWater = [&](int x, int z) {
        // Levels differ from tile to tile down a river. Meeting at the corners
        // makes one sloping sheet instead of a flight of steps.
        float sum = 0.0f; int n = 0;
        for (int dz = -1; dz <= 0; ++dz)
            for (int dx = -1; dx <= 0; ++dx)
                if (grid.inBounds(x + dx, z + dz) && grid.at(x + dx, z + dz).isWater()) {
                    sum += grid.getWaterLevel(x + dx, z + dz); ++n;
                }
        if (n > 0) return sum / float(n);
        // Past the bank: the level of the nearest water there is.
        for (int dz = -2; dz <= 1; ++dz)
            for (int dx = -2; dx <= 1; ++dx)
                if (grid.inBounds(x + dx, z + dz) && grid.at(x + dx, z + dz).isWater()) {
                    sum += grid.getWaterLevel(x + dx, z + dz); ++n;
                }
        return n > 0 ? sum / float(n) : WorldGrid::kSeaLevel;
    };
    auto cornerDepth = [&](int x, int z) {
        return saturate((cornerWater(x, z) - grid.getCorner(x, z)) / 2.2f);
    };
    auto cornerColor = [&](int x, int z) {
        Color sum{0.0f, 0.0f, 0.0f, 1.0f};
        int n = 0;
        for (int dz = -1; dz <= 0; ++dz)
            for (int dx = -1; dx <= 0; ++dx) {
                if (!grid.inBounds(x + dx, z + dz)) continue;
                const Color c = tileColor(x + dx, z + dz);
                sum.r += c.r; sum.g += c.g; sum.b += c.b;
                ++n;
            }
        const float k = 1.0f / float(std::max(1, n));
        return Color{sum.r * k, sum.g * k, sum.b * k, 1.0f};
    };
    auto cornerNormal = [&](int x, int z) {
        const int xa = std::max(0, x - 1), xb = std::min(grid.width(), x + 1);
        const int za = std::max(0, z - 1), zb = std::min(grid.depth(), z + 1);
        const float gx = (grid.getCorner(xb, z) - grid.getCorner(xa, z)) / float(std::max(1, xb - xa));
        const float gz = (grid.getCorner(x, zb) - grid.getCorner(x, za)) / float(std::max(1, zb - za));
        return Vec3{-gx, 1.0f, -gz}.normalised();
    };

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


            // Wound counter-clockwise seen from above so the face normal
            // points at the sky; the split follows the shorter diagonal so a
            // saddle tile keeps its shape instead of folding the wrong way.
            // Colour and normal are both blended at the corners, so the ground
            // rolls instead of showing the grid it is built on.
            const Color c00 = cornerColor(x, z),     c10 = cornerColor(x + 1, z);
            const Color c01 = cornerColor(x, z + 1), c11 = cornerColor(x + 1, z + 1);
            const Vec3 n00 = cornerNormal(x, z),     n10 = cornerNormal(x + 1, z);
            const Vec3 n01 = cornerNormal(x, z + 1), n11 = cornerNormal(x + 1, z + 1);
            if (std::fabs(h00 - h11) <= std::fabs(h10 - h01)) {
                groundBuilder_.addSmoothTriangle({p00, p01, p11}, {n00, n01, n11}, {c00, c01, c11});
                groundBuilder_.addSmoothTriangle({p00, p11, p10}, {n00, n11, n10}, {c00, c11, c10});
            } else {
                groundBuilder_.addSmoothTriangle({p00, p01, p10}, {n00, n01, n10}, {c00, c01, c10});
                groundBuilder_.addSmoothTriangle({p01, p11, p10}, {n01, n11, n10}, {c01, c11, c10});
            }

            scatterScenery(grid, x, z, tile);

            // The sheet runs one tile past the last wet one and slides under the
            // bank, so the shore follows the ground and not the tile grid.
            bool wet = tile.isWater();
            for (int dz = -1; dz <= 1 && !wet; ++dz)
                for (int dx = -1; dx <= 1 && !wet; ++dx)
                    wet = grid.inBounds(x + dx, z + dz) && grid.at(x + dx, z + dz).isWater();
            if (wet) {
                // Alpha carries depth for the water shader to tint with.

                const Vec3 w00{float(x),     cornerWater(x, z), float(z)};
                const Vec3 w10{float(x + 1), cornerWater(x + 1, z), float(z)};
                const Vec3 w11{float(x + 1), cornerWater(x + 1, z + 1), float(z + 1)};
                const Vec3 w01{float(x),     cornerWater(x, z + 1), float(z + 1)};
                const Vec3 up{0.0f, 1.0f, 0.0f};
                const Color d00{1, 1, 1, cornerDepth(x, z)},     d10{1, 1, 1, cornerDepth(x + 1, z)};
                const Color d01{1, 1, 1, cornerDepth(x, z + 1)}, d11{1, 1, 1, cornerDepth(x + 1, z + 1)};
                waterBuilder_.addSmoothTriangle({w00, w01, w11}, {up, up, up}, {d00, d01, d11});
                waterBuilder_.addSmoothTriangle({w00, w11, w10}, {up, up, up}, {d00, d11, d10});
            }
        }
    }

    groundBuilder_.toMesh(chunk.ground);
    sceneryBuilder_.toMesh(chunk.scenery);
    for (Lot& lot : chunk.woods) {
        sceneryBuilder_.clear(); lot.lo = Vec3{1e9f}; lot.hi = Vec3{-1e9f};
        for (const Stood& s : lot.trees) { sceneryBuilder_.pushMatrix(); sceneryBuilder_.apply(s.at); sceneryBuilder_.append(stock(s.look, false).light); sceneryBuilder_.popMatrix(); const Vec3 p{s.at.m[12], s.at.m[13], s.at.m[14]}; lot.lo = minv(lot.lo, p); lot.hi = maxv(lot.hi, p); }
        sceneryBuilder_.toMesh(lot.mesh);
    }
    waterBuilder_.toMesh(chunk.water);
}

void TerrainRenderer::scatterScenery(const WorldGrid& grid, int x, int z, const Tile& tile) {
    if (roads_ && tile.hasRoad() && sceneryDensity_ > 0.0f) for (int side = 0; side < 2; ++side) {
        Vec3 at; if (!roads_->treeAt({x, z}, side, at)) continue;
        // Kept narrow in front of a building, let go beside open ground.
        const Vec3 out{at.x - (float(x) + 0.5f), 0, at.z - (float(z) + 0.5f)}; const bool alongX = std::fabs(out.z) > 0.45f; const float e = (alongX ? out.z : out.x) > 0 ? 1.0f : -1.0f;
        const Coord by{x + (alongX ? 0 : int(e)), z + (alongX ? int(e) : 0)}; const bool built = grid.inBounds(by) && grid.at(by).isOccupied(); if (built && keepOpen_ && keepOpen_(by)) continue;
        Rng own(int32_t(uint32_t(x) * 83492791u ^ uint32_t(z) * 73856093u ^ uint32_t(side) * 977u)); if (built && own.chance(0.35f)) continue;
        plant(x, z, size_t(kStreets + (built ? 1 : 0)), own.nextUInt(), Mat4::translation(at) * Mat4::rotationY(alongX ? (e > 0 ? 0.0f : kPi) : (e > 0 ? kPi * 0.5f : -kPi * 0.5f)));
    }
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

        // Slight scale variation so a stand of one species still has a varied
        // skyline rather than looking stamped.
        const Mat4 at = Mat4::translation({ox, grid.sampleHeight(ox, oz), oz}) * Mat4::rotationY(rng.range(0.0f, kTwoPi)), sized = Mat4::scaling(Vec3{rng.range(0.82f, 1.18f)}); plant(x, z, size_t(kind), rng.nextUInt(), at * sized);
    }

    // Loose dressing: boulders on bare rock, wildflowers across the meadows.
    if (tile.terrain == TerrainType::Rock && rng.chance(0.10f * sceneryDensity_)) {
        const float ox = float(x) + rng.range(0.25f, 0.75f);
        const float oz = float(z) + rng.range(0.25f, 0.75f);
        const Mat4 at = Mat4::translation({ox, grid.sampleHeight(ox, oz), oz}) * Mat4::rotationY(rng.range(0.0f, kTwoPi)); plant(x, z, size_t(kStreets + 3), rng.nextUInt(), at * Mat4::scaling(Vec3{rng.range(0.7f, 1.6f)}));
    } else if (tile.terrain == TerrainType::Meadow && rng.chance(0.14f * sceneryDensity_)) {
        const float ox = float(x) + rng.range(0.25f, 0.75f);
        const float oz = float(z) + rng.range(0.25f, 0.75f);
        plant(x, z, size_t(kStreets + 2), rng.nextUInt(), Mat4::translation({ox, grid.sampleHeight(ox, oz), oz}) * Mat4::rotationY(rng.range(0.0f, kTwoPi)));
    }
}

void TerrainRenderer::drawGround() const {
    for (const Chunk& c : chunks_) c.ground.drawIfSeen();
}

TerrainRenderer::Stock& TerrainRenderer::stock(size_t look, bool full) {
    if (stock_.size() <= look) stock_.resize(look + 1);
    if (!stock_[look]) stock_[look] = std::make_unique<Stock>();
    Stock& s = *stock_[look]; const size_t kind = look / size_t(kLooks); const int32_t seed = int32_t(1000 + look * 97);
    const auto make = [&](MeshBuilder& mb, bool fine) { if (int(kind) == kStreets + 3) nature::buildRock(mb, seed, 1.0f, fine); else if (int(kind) == kStreets + 2) nature::buildFlowerPatch(mb, seed, fine); else if (int(kind) >= kStreets) nature::buildStreetTree(mb, seed, int(kind) > kStreets, {0, 0, -1}, season_, fine); else nature::buildTree(mb, TreeKind(kind), seed, season_, fine); };
    if (!s.made) { s.made = true; make(s.light, false); s.light.toMesh(s.far); }
    if (full && !s.full) { s.full = true; MeshBuilder mb; make(mb, true); mb.toMesh(s.near); }
    return s;
}

void TerrainRenderer::plant(int x, int z, size_t kind, uint32_t pick, const Mat4& at) {
    planting_->woods[size_t((z % kChunkSize) / kLot * kLots + (x % kChunkSize) / kLot)].trees.push_back({at, uint16_t(kind * size_t(kLooks) + (pick >> 8) % uint32_t(kLooks))});
}

void TerrainRenderer::drawScenery() {
    constexpr float kNear = 7.0f; const Shader* shader = Shader::bound(); bool moved = false;
    for (Chunk& c : chunks_) {
        c.scenery.drawIfSeen();
        for (Lot& lot : c.woods) {
            if (lot.trees.empty()) continue; const Vec3 nearest{clampf(eye_.x, lot.lo.x, lot.hi.x), clampf(eye_.y, lot.lo.y, lot.hi.y + 2.0f), clampf(eye_.z, lot.lo.z, lot.hi.z)};
            if (!shader || (eye_ - nearest).length() > kNear) { if (moved) shader->set("uModel", Mat4::identity()), moved = false; lot.mesh.drawIfSeen(); continue; }
            for (const Stood& s : lot.trees) {
                const Vec3 p{s.at.m[12], s.at.m[13], s.at.m[14]}; if (!Mesh::sees(p - Vec3{1.6f, 0.2f, 1.6f}, p + Vec3{1.6f, 4.4f, 1.6f})) continue; const bool full = (eye_ - p - Vec3{0, clampf(eye_.y - p.y, 0.0f, 2.0f), 0}).length() < kNear;
                Stock& tree = stock(s.look, full); shader->set("uModel", s.at); moved = true; (full ? tree.near : tree.far).draw();
            }
        }
    }
    if (moved) shader->set("uModel", Mat4::identity());
}

void TerrainRenderer::drawWater() const {
    openSea_.draw();
    for (const Chunk& c : chunks_) c.water.drawIfSeen();
}

} // namespace cityscape
