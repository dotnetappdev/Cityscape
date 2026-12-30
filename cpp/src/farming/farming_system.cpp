#include "farming/farming_system.h"
#include "mesh/crop_mesh.h"
#include "platform/gl.h"
#include "render/shader.h"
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

Mat4 FarmingSystem::lie(const WorldGrid& grid, int x, int z) {
    const float a = grid.getCorner(x, z), b = grid.getCorner(x + 1, z), c = grid.getCorner(x, z + 1), d = grid.getCorner(x + 1, z + 1);
    Mat4 m = Mat4::translation({float(x) + 0.5f, (a + b + c + d) * 0.25f + 0.008f, float(z) + 0.5f}); m.m[1] = (b + d - a - c) * 0.5f; m.m[9] = (c + d - a - b) * 0.5f; return m;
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

            builder_.pushMatrix(); builder_.apply(lie(grid, x, z));
            // Seeded from the tile so a field is varied but stable: re-meshing
            // must not reshuffle every plant.
            cropmesh::build(builder_, f.crop, stage,
                            seed_ ^ int32_t(uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u), false);
            builder_.popMatrix();
        }

    builder_.toMesh(chunks_[size_t(chunkIndex)]);

    // The earth: the same two triangles as the ground it covers, a hair above them.
    builder_.clear(); Surface tilth = surfaces::Foliage; tilth.material = surfaces::TilthTex; builder_.pushSurface(tilth); if (earth_.size() != chunks_.size()) earth_.resize(chunks_.size());
    for (int z = minZ; z < maxZ; ++z) for (int x = minX; x < maxX; ++x) {
        const CropType crop = farm_[size_t(index({x, z}))].crop; const Tile& on = grid.at(x, z); if (crop == CropType::Pasture || crop == CropType::Rice || (crop == CropType::Fallow && on.zone != ZoneType::Farmland) || on.isOccupied() || on.hasRoad() || on.isWater()) continue;
        const float a = grid.getCorner(x, z), b = grid.getCorner(x + 1, z), c = grid.getCorner(x, z + 1), d = grid.getCorner(x + 1, z + 1), up = 0.006f, fx = float(x), fz = float(z); const Vec3 p{fx, a + up, fz}, q{fx + 1, b + up, fz}, r{fx, c + up, fz + 1}, s{fx + 1, d + up, fz + 1}, n = Vec3{(a + c - b - d) * 0.5f, 1.0f, (a + b - c - d) * 0.5f}.normalised();
        const Color earth = lerp(palette::hex("6B4C34"), palette::hex("7D5F45"), float((uint32_t(x / 5) * 7u + uint32_t(z / 5) * 13u) % 8u) / 8.0f);
        if (std::fabs(a - d) <= std::fabs(b - c)) { builder_.addSmoothTriangle({p, r, s}, {n, n, n}, {earth, earth, earth}); builder_.addSmoothTriangle({p, s, q}, {n, n, n}, {earth, earth, earth}); }
        else { builder_.addSmoothTriangle({p, r, q}, {n, n, n}, {earth, earth, earth}); builder_.addSmoothTriangle({r, s, q}, {n, n, n}, {earth, earth, earth}); }
    }
    builder_.popSurface(); builder_.toMesh(earth_[size_t(chunkIndex)]);
}

void FarmingSystem::draw(const WorldGrid& grid) {
    constexpr float kNear = 7.0f; const Shader* shader = Shader::bound(); gl::Disable(gl::CULL_FACE);                       // a leaf has two sides
    for (size_t i = 0; i < chunks_.size(); ++i) {
        if (i < earth_.size() && !earth_[i].empty()) earth_[i].drawIfSeen();
        if (chunks_[i].empty()) continue; const int x0 = int(i) % chunksX_ * kChunkSize, z0 = int(i) / chunksX_ * kChunkSize; const float far = std::hypot(eye_.x - clampf(eye_.x, float(x0), float(x0 + kChunkSize)), eye_.z - clampf(eye_.z, float(z0), float(z0 + kChunkSize)));
        const float ground = grid.get(std::min(x0 + kChunkSize / 2, width_ - 1), std::min(z0 + kChunkSize / 2, depth_ - 1)).height; if (!shader || far > kNear || eye_.y - ground > kNear) { chunks_[i].drawIfSeen(); continue; }
        for (int z = z0; z < std::min(z0 + kChunkSize, depth_); ++z) for (int x = x0; x < std::min(x0 + kChunkSize, width_); ++x) {
            const FarmTile& f = farm_[size_t(index({x, z}))]; if (f.crop == CropType::Fallow) continue; const float y = grid.get(x, z).height; if (!Mesh::sees({float(x) - 0.1f, y, float(z) - 0.1f}, {float(x) + 1.1f, y + 0.7f, float(z) + 1.1f})) continue;
            const uint32_t h = (uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u ^ uint32_t(seed_)) * 2654435761u; const bool fine = std::hypot(eye_.x - float(x) - 0.5f, eye_.z - float(z) - 0.5f) < 4.5f && eye_.y - y < 4.5f; const size_t which = ((size_t(f.crop) * cropmesh::kStageCount + stageFor(f.growth)) * 3 + (h >> 10) % 3u) * 2 + (fine ? 1 : 0);
            if (models_.size() <= which) models_.resize(which + 1); if (!models_[which]) { models_[which] = std::make_unique<Mesh>(); builder_.clear(); cropmesh::build(builder_, f.crop, stageFor(f.growth), int32_t(which / 2) * 977 + 31, fine); builder_.toMesh(*models_[which]); }
            // Rows run the same way all over a field, so a square may only be turned end for end.
            shader->set("uModel", lie(grid, x, z) * Mat4::rotationY(h >> 20 & 1u ? kPi : 0.0f)); models_[which]->draw();
        }
        shader->set("uModel", Mat4::identity());
    }
    gl::Enable(gl::CULL_FACE);
}

} // namespace cityscape
