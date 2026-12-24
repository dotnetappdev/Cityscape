#include "farming/farming_system.h"
#include "mesh/crop_mesh.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace cityscape {
namespace {

const FarmTile kEmptyFarmTile{};

float moveTowards(float current, float target, float maxDelta) {
    const float delta = target - current;
    if (std::fabs(delta) <= maxDelta) return target;
    return current + (delta > 0.0f ? maxDelta : -maxDelta);
}

} // namespace

void FarmingSystem::initialise(const WorldGrid& grid, int32_t seed) {
    width_ = grid.width();
    depth_ = grid.depth();
    seed_  = seed;
    farm_.assign(size_t(width_) * size_t(depth_), FarmTile{});

    chunksX_ = (width_ + kChunkSize - 1) / kChunkSize;
    chunksZ_ = (depth_ + kChunkSize - 1) / kChunkSize;
    chunks_.clear();
    chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    chunkDirty_.assign(size_t(chunksX_) * size_t(chunksZ_), 0);
}

const FarmTile& FarmingSystem::at(Coord c) const {
    return inBounds(c) ? farm_[size_t(index(c))] : kEmptyFarmTile;
}

bool FarmingSystem::isSown(Coord c) const {
    return at(c).crop != CropType::Fallow;
}

uint8_t FarmingSystem::stageFor(float growth) {
    const int stage = int(saturate(growth) * float(cropmesh::kStageCount - 1) + 0.5f);
    return uint8_t(std::clamp(stage, 0, cropmesh::kStageCount - 1));
}

void FarmingSystem::markDirty(Coord c) {
    if (chunksX_ <= 0 || !inBounds(c)) return;
    chunkDirty_[size_t(c.z / kChunkSize) * size_t(chunksX_) + size_t(c.x / kChunkSize)] = 1;
}

bool FarmingSystem::trySow(WorldGrid& grid, Coord c, CropType crop, Season season,
                           int playerLevel, std::string& reason) {
    reason.clear();
    if (!grid.inBounds(c)) { reason = "Outside the map"; return false; }

    const Tile& t = grid.at(c);
    if (t.zone != ZoneType::Farmland) { reason = "Not farmland"; return false; }
    if (t.buildingId >= 0)            { reason = "Something is built here"; return false; }
    if ((t.flags & TF_Rail) || t.hasRoad()) { reason = "There is a track or a road here"; return false; }
    if (t.isWater())                  { reason = "Under water"; return false; }

    const CropDef& def = cropdb::get(crop);
    if (def.requiredLevel > playerLevel) { reason = "Not unlocked yet"; return false; }
    if (!cropdb::canSow(crop, season))   { reason = "Wrong season for this crop"; return false; }
    if (float(t.fertility) / 255.0f < def.minFertility) {
        reason = "Soil is too poor for this crop";
        return false;
    }

    FarmTile& f = farm_[size_t(index(c))];
    f.crop     = crop;
    f.growth   = 0.0f;
    f.health   = 1.0f;
    f.daysSown = 0.0f;
    f.renderedStage = 255;
    markDirty(c);
    return true;
}

// Every farmland tile reachable from `c` without crossing anything else.
std::vector<Coord> FarmingSystem::fieldAt(const WorldGrid& grid, Coord c) const {
    std::vector<Coord> field;
    if (!grid.inBounds(c) || grid.at(c).zone != ZoneType::Farmland) return field;

    std::vector<uint8_t> seen(size_t(width_) * size_t(depth_), 0);
    std::deque<Coord> queue{c};
    seen[size_t(index(c))] = 1;

    // Capped so one enormous contiguous region cannot stall a click.
    while (!queue.empty() && field.size() < 4096) {
        const Coord current = queue.front();
        queue.pop_front();
        field.push_back(current);

        for (const Coord& step : gridmath::kNeighbours4) {
            const Coord n = current + step;
            if (!inBounds(n)) continue;
            const size_t ni = size_t(index(n));
            if (seen[ni]) continue;
            const Tile& t = grid.at(n);
            if (t.zone != ZoneType::Farmland || t.buildingId >= 0 || t.isWater()) continue;
            seen[ni] = 1;
            queue.push_back(n);
        }
    }
    return field;
}

int FarmingSystem::sowField(WorldGrid& grid, Coord seedTile, CropType crop, Season season,
                            int playerLevel, std::string& reason) {
    int sown = 0;
    std::string ignored;
    for (const Coord& c : fieldAt(grid, seedTile))
        if (trySow(grid, c, crop, season, playerLevel, ignored)) ++sown;

    if (sown == 0 && reason.empty())
        reason = ignored.empty() ? "Nothing here can be sown" : ignored;
    return sown;
}

float FarmingSystem::seasonGrowthFactor(Season season) {
    switch (season) {
        case Season::Spring: return 1.0f;
        case Season::Summer: return 1.15f;
        case Season::Autumn: return 0.7f;
        default:             return 0.12f;   // winter very nearly stops growth
    }
}

HarvestReport FarmingSystem::tickDay(WorldGrid& grid, float days, Season season,
                                     float rainfall01, bool frost) {
    HarvestReport report;
    const float seasonFactor = seasonGrowthFactor(season);

    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const size_t i = size_t(index({x, z}));
            FarmTile& f = farm_[i];

            if (f.crop == CropType::Fallow) {
                // Fallow ground slowly recovers fertility.
                Tile& rest = grid.at(x, z);
                if (rest.zone == ZoneType::Farmland && rest.fertility < 240)
                    rest.fertility = uint8_t(std::min(255,
                        int(rest.fertility) + int(std::ceil(days * 0.8f))));
                continue;
            }

            const Coord c{x, z};
            // Track, a road or a building laid over a field ends the crop.
            if (const Tile& over = grid.at(c); (over.flags & TF_Rail) || over.hasRoad() || over.buildingId >= 0) {
                f = FarmTile{};
                markDirty(c);
                continue;
            }
            Tile& tile = grid.at(x, z);
            if (tile.zone != ZoneType::Farmland || tile.buildingId >= 0) {
                // The land was rezoned or built on underneath the crop.
                clearTile(c);
                continue;
            }

            const CropDef& def = cropdb::get(f.crop);
            f.irrigated = irrigationCheck && irrigationCheck(c);

            // Water satisfaction: rain plus irrigation against the demand.
            const float supply = rainfall01 * 1.3f + (f.irrigated ? 1.4f : 0.0f) +
                                 (tile.terrain == TerrainType::Riverbank ? 0.35f : 0.0f);
            const float satisfaction = saturate(supply / std::max(0.2f, def.waterDemand));

            f.health = moveTowards(f.health, lerpf(0.15f, 1.0f, satisfaction), days * 0.22f);

            // Frost kills tender crops outright.
            if (frost && def.frostTender && f.growth < 1.0f) {
                f.health -= days * 0.6f;
                if (f.health <= 0.0f) { clearTile(c); continue; }
            }

            const float fertility = float(tile.fertility) / 255.0f;
            f.daysSown += days;

            if (f.growth < 1.0f) {
                const float rate = (1.0f / std::max(1.0f, def.growthDays)) *
                                   lerpf(0.45f, 1.25f, fertility) *
                                   lerpf(0.30f, 1.00f, f.health) *
                                   seasonFactor;
                f.growth = saturate(f.growth + rate * days);
                if (stageFor(f.growth) != f.renderedStage) markDirty(c);
            } else {
                const float yield = def.yieldPerTile * lerpf(0.4f, 1.15f, fertility) * f.health;
                report.food  += yield;
                report.value += yield * def.unitPrice;
                ++report.tiles;
                report.crop = f.crop;

                // Cropping takes something out of the soil; legumes put it back.
                const int drain = f.crop == CropType::Soybean
                                ? -3 : int(def.yieldPerTile * 0.25f + 0.5f);
                tile.fertility = uint8_t(std::clamp(int(tile.fertility) - drain, 0, 255));

                if (def.perennial) {
                    // Comes back without resowing, but starts part grown.
                    f.growth = 0.35f;
                    f.daysSown = 0.0f;
                } else {
                    f.crop = CropType::Fallow;
                    f.growth = 0.0f;
                }
                markDirty(c);
            }
        }

    return report;
}

void FarmingSystem::clearTile(Coord c) {
    if (!inBounds(c)) return;
    farm_[size_t(index(c))] = FarmTile{};
    markDirty(c);
}

void FarmingSystem::clearAll() {
    std::fill(farm_.begin(), farm_.end(), FarmTile{});
    std::fill(chunkDirty_.begin(), chunkDirty_.end(), uint8_t(1));
}

int FarmingSystem::cultivatedTiles() const {
    int count = 0;
    for (const FarmTile& f : farm_) if (f.crop != CropType::Fallow) ++count;
    return count;
}

float FarmingSystem::projectedDailyFood(const WorldGrid& grid) const {
    float total = 0.0f;
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const FarmTile& f = farm_[size_t(index({x, z}))];
            if (f.crop == CropType::Fallow) continue;
            const CropDef& def = cropdb::get(f.crop);
            const float fertility = float(grid.get(x, z).fertility) / 255.0f;
            // What one tile yields, spread over the days it takes to get there.
            total += def.yieldPerTile * lerpf(0.4f, 1.15f, fertility) * f.health /
                     std::max(1.0f, def.growthDays);
        }
    return total;
}

bool FarmingSystem::refresh(const WorldGrid& grid, int most) {
    for (size_t i = 0; i < chunkDirty_.size(); ++i)
        if (chunkDirty_[i]) {
            if (most-- == 0) return true;
            rebuildChunk(grid, int(i));
            chunkDirty_[i] = 0;
        }
    return false;
}

void FarmingSystem::rebuildChunk(const WorldGrid& grid, int chunkIndex) {
    const int cx = chunkIndex % chunksX_;
    const int cz = chunkIndex / chunksX_;
    const int minX = cx * kChunkSize, minZ = cz * kChunkSize;
    const int maxX = std::min(minX + kChunkSize, width_);
    const int maxZ = std::min(minZ + kChunkSize, depth_);

    builder_.clear();

    for (int z = minZ; z < maxZ; ++z)
        for (int x = minX; x < maxX; ++x) {
            FarmTile& f = farm_[size_t(index({x, z}))];
            if (f.crop == CropType::Fallow) { f.renderedStage = 255; continue; }

            const uint8_t stage = stageFor(f.growth);
            f.renderedStage = stage;

            const float y = grid.get(x, z).height;
            builder_.pushMatrix();
            builder_.translate(float(x) + 0.5f, y + 0.02f, float(z) + 0.5f);
            // Seeded from the tile so a field is varied but stable: re-meshing
            // must not reshuffle every plant.
            cropmesh::build(builder_, f.crop, stage,
                            seed_ ^ int32_t(uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u));
            builder_.popMatrix();
        }

    builder_.toMesh(chunks_[size_t(chunkIndex)]);
}

void FarmingSystem::draw() const {
    for (const Mesh& m : chunks_) m.drawIfSeen();
}

} // namespace cityscape
