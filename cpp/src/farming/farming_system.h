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
    void draw() const;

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

    MeshBuilder builder_;
    int32_t seed_ = 0;
};

} // namespace cityscape
