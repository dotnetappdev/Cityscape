#include "world/terrain.h"
#include "world/gridmath.h"
#include "math/noise.h"
#include "math/rng.h"

#include <algorithm>
#include <deque>
#include <limits>
#include <vector>

namespace cityscape::terrain {
namespace {

constexpr float kBeachBand  = 0.9f;   // world units above sea level that stay sandy
constexpr float kRockHeight = 0.62f;  // fraction of heightScale where rock takes over
constexpr float kSnowHeight = 0.85f;

// 0 at the ocean edge of the map, rising to 1 at the far inland edge.
float inlandFactor(float nx, float nz, int oceanEdge) {
    switch (oceanEdge & 3) {
        case 0:  return 1.0f - nx;   // ocean on +X
        case 1:  return 1.0f - nz;   // ocean on +Z
        case 2:  return nx;          // ocean on -X
        default: return nz;          // ocean on -Z
    }
}

void buildHeightmap(WorldGrid& grid, const TerrainSettings& s,
                    const Noise& land, const Noise& mountain, const Noise& detail) {
    const int w = grid.width(), d = grid.depth();
    const float invW = 1.0f / float(w), invD = 1.0f / float(d);

    for (int z = 0; z <= d; ++z) {
        for (int x = 0; x <= w; ++x) {
            const float nx = float(x) * invW;
            const float nz = float(z) * invD;

            // Warping the sample point is what turns a smooth blobby coast
            // into one with headlands and inlets.
            const Vec2 warped = land.warp(nx * 3.1f, nz * 3.1f, 0.55f, 1.7f);

            const float baseHeight = land.fbm01(warped.x, warped.y, 5, 1.0f);
            const float ridge = mountain.ridged(nx * 2.4f + 31.7f, nz * 2.4f - 12.3f, 4, 1.0f);

            const float inland = inlandFactor(nx, nz, s.oceanEdge);

            // Push the seaward strip below sea level and lift the interior.
            const float shoreMask = smoothstepf(0.0f, 1.0f,
                remapf(inland, s.oceanShare * 0.55f, s.oceanShare + 0.30f, 0.0f, 1.0f));
            float height = lerpf(-0.42f, 0.30f, shoreMask) + (baseHeight - 0.5f) * 0.55f;

            // Mountains only inland, ramped in so they never crowd the coast.
            const float mountainMask = smoothstepf(0.0f, 1.0f,
                remapf(inland, 0.45f, 0.95f, 0.0f, 1.0f));
            height += ridge * s.mountainAmount * 0.85f * mountainMask;

            // Fine detail so nothing looks mathematically smooth up close.
            height += detail.fbm(nx * 14.0f, nz * 14.0f, 3, 1.0f) * 0.035f;

            grid.setCorner(x, z, height * s.heightScale);
        }
    }
}

void trySeedOcean(WorldGrid& grid, std::vector<uint8_t>& seen,
                  std::deque<Coord>& queue, Coord c) {
    if (!grid.inBounds(c)) return;
    const size_t idx = size_t(grid.index(c.x, c.z));
    if (seen[idx]) return;
    if (grid.at(c.x, c.z).height >= WorldGrid::kSeaLevel) return;
    seen[idx] = 1;
    queue.push_back(c);
}

// Flood fill from the border through everything below sea level. Only water
// that can reach the edge is ocean -- the rest is a basin, and becomes a lake.
void floodFillOcean(WorldGrid& grid) {
    const int w = grid.width(), d = grid.depth();
    std::deque<Coord> queue;
    std::vector<uint8_t> seen(size_t(w) * size_t(d), 0);

    for (int x = 0; x < w; ++x) {
        trySeedOcean(grid, seen, queue, {x, 0});
        trySeedOcean(grid, seen, queue, {x, d - 1});
    }
    for (int z = 0; z < d; ++z) {
        trySeedOcean(grid, seen, queue, {0, z});
        trySeedOcean(grid, seen, queue, {w - 1, z});
    }

    while (!queue.empty()) {
        const Coord c = queue.front();
        queue.pop_front();
        grid.at(c).flags |= TF_Water;
        grid.setWaterLevel(c.x, c.z, WorldGrid::kSeaLevel);
        for (const Coord& n : gridmath::kNeighbours4)
            trySeedOcean(grid, seen, queue, c + n);
    }
}

void lowerCornersTo(WorldGrid& grid, Coord c, float target) {
    for (int dz = 0; dz <= 1; ++dz)
        for (int dx = 0; dx <= 1; ++dx)
            if (grid.getCorner(c.x + dx, c.z + dz) > target)
                grid.setCorner(c.x + dx, c.z + dz, target);
}

// Grows one lake from a seed tile: collect connected tiles still inside the
// noise region, set the surface a little above the lowest of them, then sink
// the bed beneath it.
void floodLakeBasin(WorldGrid& grid, const Noise& lakeNoise, std::vector<uint8_t>& visited,
                    Coord seed, float threshold) {
    std::deque<Coord> open;
    std::vector<Coord> members;
    open.push_back(seed);
    visited[size_t(grid.index(seed.x, seed.z))] = 1;

    float lowest = std::numeric_limits<float>::max();

    while (!open.empty() && members.size() < 2600) {
        const Coord c = open.front();
        open.pop_front();
        members.push_back(c);
        lowest = std::min(lowest, grid.at(c.x, c.z).height);

        for (const Coord& step : gridmath::kNeighbours4) {
            const Coord n = c + step;
            if (!grid.inBounds(n)) continue;
            const size_t ni = size_t(grid.index(n.x, n.z));
            if (visited[ni]) continue;
            if (grid.at(n.x, n.z).isWater()) continue;
            if (lakeNoise.fbm01(float(n.x) * 0.035f, float(n.z) * 0.035f, 3, 1.0f) < threshold)
                continue;
            visited[ni] = 1;
            open.push_back(n);
        }
    }

    // Too small to read as a lake -- leave it as a damp hollow instead.
    if (members.size() < 18) return;

    const float surface = lowest + 0.9f;
    for (const Coord& c : members) {
        Tile& t = grid.at(c.x, c.z);
        t.flags |= TF_Water;
        grid.setWaterLevel(c.x, c.z, surface);
        // Dig the bed so the lake has depth rather than being a decal on a hill.
        const float target = surface -
            lerpf(0.6f, 3.2f, saturate(float(members.size() - 18) / 500.0f));
        lowerCornersTo(grid, c, target);
    }
}

// Inland lakes. Two sources: basins below sea level the ocean fill did not
// reach, and noise-selected hollows in the highlands.
void carveLakes(WorldGrid& grid, const TerrainSettings& s, const Noise& lakeNoise) {
    const int w = grid.width(), d = grid.depth();

    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            Tile& t = grid.at(x, z);
            if (t.isWater()) continue;
            if (t.height < WorldGrid::kSeaLevel) {
                t.flags |= TF_Water;
                grid.setWaterLevel(x, z, WorldGrid::kSeaLevel);
            }
        }

    if (s.lakeAmount <= 0.01f) return;

    const float threshold = lerpf(0.80f, 0.56f, saturate(s.lakeAmount));
    std::vector<uint8_t> visited(size_t(w) * size_t(d), 0);

    for (int z = 2; z < d - 2; ++z)
        for (int x = 2; x < w - 2; ++x) {
            const size_t idx = size_t(grid.index(x, z));
            if (visited[idx]) continue;
            if (grid.at(x, z).isWater()) continue;
            if (lakeNoise.fbm01(float(x) * 0.035f, float(z) * 0.035f, 3, 1.0f) < threshold) continue;
            if (grid.at(x, z).height < WorldGrid::kSeaLevel + 1.5f) continue;
            floodLakeBasin(grid, lakeNoise, visited, {x, z}, threshold);
        }
}

Coord findRiverSource(const WorldGrid& grid, const TerrainSettings& s, Rng& rng) {
    float best = -std::numeric_limits<float>::max();
    Coord bestCoord = Coord::invalid();

    // Sample a handful of candidates and take the highest dry one.
    for (int i = 0; i < 40; ++i) {
        const int x = rng.range(6, grid.width() - 6);
        const int z = rng.range(6, grid.depth() - 6);
        const Tile t = grid.get(x, z);
        if (t.isWater()) continue;
        if (t.height < s.heightScale * 0.30f) continue;

        const float score = t.height + rng.range(0.0f, 2.0f);
        if (score > best) { best = score; bestCoord = {x, z}; }
    }
    return bestCoord;
}

// Rivers start high, walk downhill with momentum so they meander instead of
// zig-zagging, and widen as they go. They stop on reaching existing water.
bool carveOneRiver(WorldGrid& grid, Coord source, Rng& rng) {
    std::vector<Coord> path;
    path.reserve(256);
    Coord current = source;
    Vec2 momentum{};
    bool reachedWater = false;

    for (int step = 0; step < 900; ++step) {
        path.push_back(current);

        if (grid.get(current).isWater() && step > 2) { reachedWater = true; break; }

        // Steepest descent, nudged by the direction already being travelled.
        Coord next = Coord::invalid();
        float bestScore = std::numeric_limits<float>::max();
        const float currentHeight = grid.get(current).height;

        for (const Coord& offset : gridmath::kNeighbours8) {
            const Coord cand = current + offset;
            if (!grid.inBounds(cand)) continue;

            const float h = grid.get(cand).height;
            const Vec2 dir = Vec2{float(offset.x), float(offset.z)}.normalised();
            const float score = h - dot(dir, momentum) * 0.55f + rng.range(-0.12f, 0.12f);
            if (score < bestScore) { bestScore = score; next = cand; }
        }

        if (!next.valid()) break;

        // Stuck in a pit: flood it slightly and stop rather than giving up.
        if (grid.get(next).height >= currentHeight + 0.35f) {
            Tile& pit = grid.at(current.x, current.z);
            pit.flags |= TF_Water;
            grid.setWaterLevel(current.x, current.z, currentHeight + 0.4f);
            break;
        }

        const Vec2 moved =
            Vec2{float(next.x - current.x), float(next.z - current.z)}.normalised();
        momentum = lerp(momentum, moved, 0.45f);
        current = next;
    }

    if (path.size() < 14) return false;

    // Carve the channel: wider and deeper the further downstream.
    for (size_t i = 0; i < path.size(); ++i) {
        const float t = float(i) / float(path.size() - 1);
        const float width = lerpf(0.8f, 2.6f, t);
        const float depth = lerpf(0.5f, 2.1f, t);
        const int r = int(std::ceil(width));

        const Coord c = path[i];
        const float surface = grid.get(c).height;

        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                const float dist = std::sqrt(float(dx * dx + dz * dz));
                if (dist > width) continue;

                const Coord n{c.x + dx, c.z + dz};
                if (!grid.inBounds(n)) continue;

                const float falloff = 1.0f - (dist / std::max(width, 0.001f));
                const float bed = surface - depth * falloff;

                Tile& tile = grid.at(n.x, n.z);
                if (!tile.isWater()) {
                    tile.flags |= uint16_t(TF_Water | TF_River);
                    grid.setWaterLevel(n.x, n.z, surface - depth * 0.25f);
                } else {
                    tile.flags |= TF_River;
                }
                lowerCornersTo(grid, n, bed);
            }
    }

    return reachedWater || path.size() > 40;
}

int carveRivers(WorldGrid& grid, const TerrainSettings& s, Rng& rng) {
    int carved = 0, attempts = 0;
    const int wanted = std::clamp(s.riverCount, 0, 8);

    while (carved < wanted && attempts < wanted * 14) {
        ++attempts;
        const Coord source = findRiverSource(grid, s, rng);
        if (!source.valid()) continue;
        if (carveOneRiver(grid, source, rng)) ++carved;
    }
    return carved;
}

bool isRiverAdjacent(const WorldGrid& grid, Coord c) {
    for (const Coord& offset : gridmath::kNeighbours8) {
        const Coord n = c + offset;
        if (grid.inBounds(n) && (grid.get(n).flags & TF_River) != 0) return true;
    }
    return false;
}

void classifyTerrain(WorldGrid& grid, const TerrainSettings& s,
                     const Noise& forest, const Noise& detail) {
    const float rockLine = s.heightScale * kRockHeight;
    const float snowLine = s.heightScale * kSnowHeight;

    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            Tile& t = grid.at(x, z);

            if (t.isWater()) {
                t.terrain = grid.waterDepthAt(x, z) > 2.2f
                          ? TerrainType::DeepWater : TerrainType::ShallowWater;
                t.treeDensity = 0;
                continue;
            }

            const float h = t.height;
            const float slope = grid.slopeAt(x, z);

            // Steep ground is unbuildable whatever it is made of.
            if (slope > 2.4f) t.flags |= TF_Blocked;

            if (h > snowLine) {
                t.terrain = TerrainType::Snow;
            } else if (h > rockLine || slope > 2.0f) {
                t.terrain = TerrainType::Rock;
            } else if (h < WorldGrid::kSeaLevel + kBeachBand && grid.isWaterAdjacent({x, z})) {
                t.terrain = TerrainType::Beach;
            } else {
                const float forestField =
                    forest.fbm01(float(x) * 0.028f, float(z) * 0.028f, 4, 1.0f);
                const float bias = lerpf(0.72f, 0.42f, saturate(s.forestAmount));

                if (forestField > bias && slope < 1.6f) {
                    t.terrain = TerrainType::Forest;
                    const int density = int((forestField - bias) /
                                            std::max(0.001f, 1.0f - bias) * 255.0f + 0.5f);
                    t.treeDensity = uint8_t(std::clamp(density, 40, 255));
                } else {
                    const float meadowField =
                        detail.fbm01(float(x) * 0.05f + 60.0f, float(z) * 0.05f - 20.0f, 3, 1.0f);
                    t.terrain = meadowField > 0.58f ? TerrainType::Meadow : TerrainType::Grass;
                    t.treeDensity = forestField > bias * 0.82f
                                  ? uint8_t(std::clamp(int(forestField * 60.0f + 0.5f), 0, 255))
                                  : uint8_t(0);
                }
            }

            // Riverbanks read differently and are the best farmland.
            if ((t.flags & TF_River) == 0 && t.terrain != TerrainType::Rock &&
                isRiverAdjacent(grid, {x, z}))
                t.terrain = TerrainType::Riverbank;
        }
}

// Fertility combines fresh water nearby, flat ground and a little noise. The
// shape of this function is the shape of where the player will want to farm.
void computeFertility(WorldGrid& grid, const TerrainSettings& s, const Noise& detail) {
    const int w = grid.width(), d = grid.depth();
    constexpr int kFar = 9999;

    // Chebyshev distance transform to the nearest fresh water, two sweeps.
    std::vector<int> dist(size_t(w) * size_t(d), kFar);
    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            const Tile t = grid.get(x, z);
            bool fresh = t.isWater() && (t.flags & TF_River) != 0;
            // Lakes above sea level count as fresh too.
            if (t.isWater() && grid.getWaterLevel(x, z) > WorldGrid::kSeaLevel + 0.5f) fresh = true;
            if (fresh) dist[size_t(grid.index(x, z))] = 0;
        }

    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(grid.index(x, z));
            if (x > 0)            dist[i] = std::min(dist[i], dist[i - 1] + 1);
            if (z > 0)            dist[i] = std::min(dist[i], dist[i - size_t(w)] + 1);
            if (x > 0 && z > 0)   dist[i] = std::min(dist[i], dist[i - size_t(w) - 1] + 1);
        }
    for (int z = d - 1; z >= 0; --z)
        for (int x = w - 1; x >= 0; --x) {
            const size_t i = size_t(grid.index(x, z));
            if (x < w - 1)              dist[i] = std::min(dist[i], dist[i + 1] + 1);
            if (z < d - 1)              dist[i] = std::min(dist[i], dist[i + size_t(w)] + 1);
            if (x < w - 1 && z < d - 1) dist[i] = std::min(dist[i], dist[i + size_t(w) + 1] + 1);
        }

    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            Tile& t = grid.at(x, z);
            if (t.isWater()) { t.fertility = 0; continue; }

            const float moisture = saturate(1.0f - float(dist[size_t(grid.index(x, z))]) / 34.0f);
            const float flatness = saturate(1.0f - grid.slopeAt(x, z) / 1.8f);
            const float altitudePenalty = saturate(
                1.0f - std::max(0.0f, t.height - s.heightScale * 0.42f) / (s.heightScale * 0.4f));
            const float grain =
                detail.fbm01(float(x) * 0.06f - 11.0f, float(z) * 0.06f + 33.0f, 3, 1.0f);

            float fertility = moisture * 0.42f + flatness * 0.26f +
                              altitudePenalty * 0.16f + grain * 0.16f;

            if (t.terrain == TerrainType::Riverbank) fertility += 0.18f;
            if (t.terrain == TerrainType::Meadow)    fertility += 0.10f;
            if (t.terrain == TerrainType::Beach)     fertility -= 0.30f;
            if (t.terrain == TerrainType::Rock ||
                t.terrain == TerrainType::Snow)      fertility -= 0.55f;

            t.fertility = uint8_t(std::clamp(int(fertility * 255.0f + 0.5f), 0, 255));
        }
}

void markCoast(WorldGrid& grid) {
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            Tile& t = grid.at(x, z);
            if (t.isWater()) continue;
            if (grid.isWaterAdjacent({x, z})) t.flags |= TF_Coast;
        }
}

float waterShare(const WorldGrid& grid) {
    size_t count = 0;
    for (const Tile& t : grid.rawTiles()) if (t.isWater()) ++count;
    const size_t total = grid.rawTiles().size();
    return total > 0 ? float(count) / float(total) : 0.0f;
}

} // namespace

Coord findStartingSite(const WorldGrid& grid) {
    Coord best{grid.width() / 2, grid.depth() / 2};
    float bestScore = -std::numeric_limits<float>::max();
    constexpr int margin = 12;

    for (int z = margin; z < grid.depth() - margin; z += 2)
        for (int x = margin; x < grid.width() - margin; x += 2) {
            const Tile t = grid.get(x, z);
            if (t.isWater() || (t.flags & TF_Blocked) != 0) continue;

            const float flat = 1.0f - saturate(grid.maxSlopeInFootprint({x, z}, 6, 6) / 3.0f);
            if (flat < 0.35f) continue;

            const float fertility = float(t.fertility) / 255.0f;
            const float centreBias = 1.0f - distance(
                Vec2{float(x) / float(grid.width()), float(z) / float(grid.depth())},
                Vec2{0.5f, 0.5f}) * 1.4f;

            float waterBonus = 0.0f;
            for (const Coord& n : gridmath::disc({x, z}, 10.0f))
                if (grid.inBounds(n) && grid.get(n).isWater()) { waterBonus = 1.0f; break; }

            const float score = flat * 2.0f + fertility * 1.4f +
                                centreBias * 1.1f + waterBonus * 0.8f;
            if (score > bestScore) { bestScore = score; best = {x, z}; }
        }
    return best;
}

std::unique_ptr<WorldGrid> generate(const TerrainSettings& s, GenerationReport* report) {
    auto grid = std::make_unique<WorldGrid>(s.width, s.depth, s.seed);

    Rng rng(s.seed);
    const Noise landNoise(s.seed);
    const Noise mountainNoise(s.seed + 7717);
    const Noise lakeNoise(s.seed + 4421);
    const Noise forestNoise(s.seed + 9133);
    const Noise detailNoise(s.seed + 2203);

    buildHeightmap(*grid, s, landNoise, mountainNoise, detailNoise);
    grid->rebuildTileHeights();

    floodFillOcean(*grid);
    carveLakes(*grid, s, lakeNoise);
    const int rivers = carveRivers(*grid, s, rng);

    grid->rebuildTileHeights();
    classifyTerrain(*grid, s, forestNoise, detailNoise);
    computeFertility(*grid, s, detailNoise);
    markCoast(*grid);

    if (report) {
        report->riversCarved = rivers;
        report->waterShare   = waterShare(*grid);
        report->startingSite = findStartingSite(*grid);
    }
    return grid;
}

} // namespace cityscape::terrain
