// ---------------------------------------------------------------------------
//  Fields: sowing, growth, harvest and the geometry of a growing crop.
//
//  Crops are drawn at a handful of discrete stages and the field is only
//  re-meshed when a tile crosses into a new stage, so a hundred acres of
//  wheat does not rebuild its geometry every frame.
// ---------------------------------------------------------------------------
#pragma once

#include "farming/crop_def.h"
#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cityscape {
struct SaveAccess;

struct FarmTile {
    CropType crop = CropType::Fallow;
    float    growth = 0.0f;      // 0-1
    float    health = 1.0f;      // 0-1, falls without water or in a frost
    float    daysSown = 0.0f;
    bool     irrigated = false;
    uint8_t  renderedStage = 255;   // 255 means nothing drawn yet

    bool readyToHarvest() const { return growth >= 1.0f && health > 0.15f; }
};

struct HarvestReport {
    float    food  = 0.0f;
    float    value = 0.0f;
    int      tiles = 0;
    CropType crop  = CropType::Fallow;
};

class FarmingSystem {
    friend struct SaveAccess;
public:
    // True where a crop is growing on this tile.
    bool isSown(Coord c) const;

    static constexpr int kChunkSize = 10;

    void initialise(const WorldGrid& grid, int32_t seed);

    // Whether a tile is reached by the water main, which the utility network
    // answers.
    std::function<bool(Coord)> irrigationCheck;

    const FarmTile& at(Coord c) const;

    bool trySow(WorldGrid& grid, Coord c, CropType crop, Season season,
                int playerLevel, std::string& reason);
    // Sows the whole contiguous field containing `seed`. Returns tiles sown.
    int  sowField(WorldGrid& grid, Coord seed, CropType crop, Season season,
                  int playerLevel, std::string& reason);
    std::vector<Coord> fieldAt(const WorldGrid& grid, Coord c) const;

    HarvestReport tickDay(WorldGrid& grid, float days, Season season,
                          float rainfall01, bool frost);

    void clearTile(Coord c);
    void clearAll();

    int   cultivatedTiles() const;
    float projectedDailyFood(const WorldGrid& grid) const;

    // Redraws what has grown, up to `most` blocks of it. True if there is more to do.
    bool refresh(const WorldGrid& grid, int most = -1);
    // One of every crop, all brought on to the same point, for pictures and tests.
    void bringOn(float growth) { const auto& all = cropdb::all(); for (size_t i = 0; i < farm_.size(); ++i) if (farm_[i].crop != CropType::Fallow) { const size_t x = i % size_t(width_), z = i / size_t(width_); farm_[i].growth = growth; farm_[i].crop = all[1 + (x / 5 * 7 + z / 5 * 3) % (all.size() - 1)].type; } std::fill(chunkDirty_.begin(), chunkDirty_.end(), 1); }
    // Where it is being looked at from: fields close by are drawn plant by plant.
    void look(const Vec3& eye) { eye_ = eye; }
    void draw(const WorldGrid& grid);

    static float seasonGrowthFactor(Season season);

private:
    int  index(Coord c) const { return c.z * width_ + c.x; }
    bool inBounds(Coord c) const {
        return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_;
    }
    void markDirty(Coord c);
    void rebuildChunk(const WorldGrid& grid, int chunkIndex);
    static uint8_t stageFor(float growth);

    int width_ = 0, depth_ = 0;
    std::vector<FarmTile> farm_;

    std::vector<Mesh>    chunks_;
    std::vector<uint8_t> chunkDirty_;
    int chunksX_ = 0, chunksZ_ = 0;

    static Mat4 lie(const WorldGrid& grid, int x, int z);   // a square laid along the slope it is on
    std::vector<Mesh> earth_;                               // the ploughed ground under each chunk
    MeshBuilder builder_; Vec3 eye_{1e9f, 0, 1e9f};
    std::vector<std::unique_ptr<Mesh>> models_;         // a square of each crop, at each stage, three ways
    int32_t seed_ = 0;
};

} // namespace cityscape
