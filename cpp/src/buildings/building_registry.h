// ---------------------------------------------------------------------------
//  Every building that exists in the city: the instances, the placement
//  rules, and the batched geometry.
//
//  Instances are meshed per terrain chunk rather than one draw call each, so a
//  city of several thousand buildings still draws in a few hundred calls.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"
#include "buildings/road_network.h"
#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <limits>
#include <vector>

namespace cityscape {
struct SaveAccess;

enum class PlacementResult : uint8_t {
    Ok = 0,
    OutOfBounds,
    Occupied,
    TooSteep,
    OnWater,
    NotOnWater,
    NoWaterAdjacency,
    NoRoadAccess,
    TooExpensive,
    Locked,
    TooNearHomes,
    NeedsRunway,
    TooNoisy,
};

const char* describe(PlacementResult result);

struct BuildingInstance {
    int32_t            id    = -1;
    const BuildingDef* def   = nullptr;
    Coord              origin{};
    int                rotation = 0;    // 0-3, quarter turns
    int32_t            seed     = 0;

    float buildProgress = 1.0f;
    bool  isComplete() const { return buildProgress >= 1.0f; }

    int staffedJobs = 0;
    int occupants   = 0;

    // Shops: today's trade so far, and yesterday's for the record.
    int visitsToday = 0, visitsYesterday = 0;
    int takingsToday = 0, takingsYesterday = 0;
    // Candles and buckets: nothing here is on the mains.
    bool offGrid() const { return def && def->age < 2 && def->powerDemand <= 0.01f; }
    bool isShop() const {
        return def && (def->archetype == BuildingArchetype::Shop ||
                       def->archetype == BuildingArchetype::BigBox ||
                       def->archetype == BuildingArchetype::Market);
    }

    bool hasPower      = false;
    bool hasWater      = false;
    bool hasSewage     = false;
    bool hasRoadAccess = false;
    float darkFor = 0.0f;       // hours since the power went off

    float condition = 1.0f;
    bool  onFire = false;
    float fireIntensity = 0.0f;

    float foodStored = 0.0f;
    float ageDays    = 0.0f;

    Coord frontDoor = Coord::invalid();   // adjacent road tile, or invalid
    Vec3  worldCentre{};

    // A quarter turn swaps the footprint's axes.
    int sizeX() const { return (rotation % 2 == 0) ? def->sizeX : def->sizeZ; }
    int sizeZ() const { return (rotation % 2 == 0) ? def->sizeZ : def->sizeX; }
};

class BuildingRegistry {
    friend struct SaveAccess;
public:
    int age = 4;                 // nothing from later than this can be built
    static constexpr int kChunkSize = 24;

    void initialise(const WorldGrid& grid, const RoadNetwork& roads);

    const std::vector<BuildingInstance>& buildings() const { return instances_; }
    // The simulation writes service flags back onto the instances each tick.
    std::vector<BuildingInstance>& mutableBuildings() { return instances_; }
    int liveCount() const { return liveCount_; }

    // Airports go away from homes and in one piece: Ok, or what is wrong.
    PlacementResult airportRules(const BuildingDef& def, Coord origin, int sx, int sz) const;
    PlacementResult validate(const BuildingDef& def, Coord origin, int rotation,
                             int playerLevel = std::numeric_limits<int>::max(),
                             int funds = std::numeric_limits<int>::max()) const;

    // Places a building, returning its id or -1. `levelGround` flattens the
    // footprint; loading a save passes false, because re-levelling terrain
    // that was already levelled would melt the city a little more each load.
    void markDirty(Coord c);
    // Re-levels plots whose street has been regraded.
    void reseat(WorldGrid& grid);
    // A seed whose building looks least like the ones already standing round about.
    int32_t freshSeed(const BuildingDef& def, Coord origin, int32_t seed) const;
    int32_t place(WorldGrid& grid, const BuildingDef& def, Coord origin, int rotation,
                  int32_t seed, bool levelGround = true);
    // The same, but only as a building site: it goes up over the days that follow.
    int32_t begin(WorldGrid& grid, const BuildingDef& def, Coord origin, int rotation, int32_t seed) { const int32_t id = place(grid, def, origin, rotation, seed); if (id >= 0) instances_[size_t(id)].buildProgress = 0.0f; return id; }

    // Picks a building up and puts it down somewhere else, people and all.
    // Returns why not, with the building left where it was.
    PlacementResult move(WorldGrid& grid, int32_t id, Coord origin, int rotation, int32_t& newId);
    bool demolish(WorldGrid& grid, Coord c);

    const BuildingInstance* at(Coord c) const;
    BuildingInstance*       mutableAt(Coord c);

    void refresh(const WorldGrid& grid);
    void draw() const;

private:

    void rebuildChunk(const WorldGrid& grid, int chunkIndex);
    bool tryFindFrontage(Coord origin, int sizeX, int sizeZ, Coord& road) const;

    const RoadNetwork* roads_ = nullptr;
    const WorldGrid*   grid_  = nullptr;

    std::vector<BuildingInstance> instances_;
    std::vector<Mesh>             chunks_;
    std::vector<uint8_t>          chunkDirty_;
    int chunksX_ = 0, chunksZ_ = 0;
    int liveCount_ = 0;

    MeshBuilder builder_;
};

} // namespace cityscape
