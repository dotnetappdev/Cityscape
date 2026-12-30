#include "buildings/building_registry.h"
#include "mesh/building_mesh.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {


const char* describe(PlacementResult result) {
    switch (result) {
        case PlacementResult::Ok:               return "Ready to build";
        case PlacementResult::OutOfBounds:      return "Outside the map";
        case PlacementResult::Occupied:         return "Something is already here";
        case PlacementResult::TooSteep:         return "The ground is too steep";
        case PlacementResult::OnWater:          return "This cannot be built on water";
        case PlacementResult::NotOnWater:       return "This must be built on water";
        case PlacementResult::NoWaterAdjacency: return "This must be beside water";
        case PlacementResult::NoRoadAccess:     return "No road connection";
        case PlacementResult::TooExpensive:     return "You cannot afford this";
        case PlacementResult::Locked:           return "Not unlocked yet";
        case PlacementResult::TooNearHomes:     return "Too close to homes. Build airports out of town, by the water";
        case PlacementResult::NeedsRunway:      return "This goes at an airport. Build a runway first, then this beside it";
        case PlacementResult::TooNoisy:         return "Too close to the runway for anyone to live";
    }
    return "Cannot build here";
}

void BuildingRegistry::initialise(const WorldGrid& grid, const RoadNetwork& roads) {
    grid_  = &grid;
    roads_ = &roads;
    instances_.clear();
    liveCount_ = 0;

    chunksX_ = (grid.width() + kChunkSize - 1) / kChunkSize;
    chunksZ_ = (grid.depth() + kChunkSize - 1) / kChunkSize;
    chunks_.clear();
    chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    chunkDirty_.assign(size_t(chunksX_) * size_t(chunksZ_), 0);
}

PlacementResult BuildingRegistry::airportRules(const BuildingDef& def, Coord origin, int sx, int sz) const {
    constexpr int kQuiet = 10, kBeside = 12;    // tiles of clear ground round a runway; how far an airport spreads
    const bool strip = def.isLoud(), home = def.residents > 0;
    if (!strip && !home && !def.isAirside()) return PlacementResult::Ok;
    int homes = 0; bool runway = false;
    for (const BuildingInstance& b : instances_) {
        if (!b.def) continue;
        // The gap between the two footprints.
        const int gx = std::max({0, origin.x - (b.origin.x + b.sizeX()), b.origin.x - (origin.x + sx)});
        const int gz = std::max({0, origin.z - (b.origin.z + b.sizeZ()), b.origin.z - (origin.z + sz)});
        const int gap = std::max(gx, gz);
        if (strip && b.def->residents > 0 && gap < kQuiet) ++homes;
        if (b.def->isLoud() && home && gap < kQuiet - 2) return PlacementResult::TooNoisy;
        if (b.def->isRunway()) runway |= gap <= kBeside;
    }
    // A farmhouse or two can be lived with. A street cannot.
    if (strip && homes > 2) return PlacementResult::TooNearHomes;
    if (def.isAirside() && !runway) return PlacementResult::NeedsRunway;
    return PlacementResult::Ok;
}

PlacementResult BuildingRegistry::validate(const BuildingDef& def, Coord origin,
                                           int rotation, int playerLevel, int funds) const {
    if (!grid_ || !roads_) return PlacementResult::OutOfBounds;
    if (def.requiredLevel > playerLevel || def.age > age) return PlacementResult::Locked;
    if (def.cost > funds)                return PlacementResult::TooExpensive;

    const int sx = (rotation % 2 == 0) ? def.sizeX : def.sizeZ;
    const int sz = (rotation % 2 == 0) ? def.sizeZ : def.sizeX;

    if (!grid_->inBounds(origin, sx, sz)) return PlacementResult::OutOfBounds;

    if (const PlacementResult airport = airportRules(def, origin, sx, sz); airport != PlacementResult::Ok) return airport;

    bool anyWater = false;
    bool allWater = true;

    for (int z = origin.z; z < origin.z + sz; ++z)
        for (int x = origin.x; x < origin.x + sx; ++x) {
            const Tile t = grid_->get(x, z);
            if (t.buildingId >= 0)       return PlacementResult::Occupied;
            if (roads_->hasRoad({x, z}) || (t.flags & TF_Rail) != 0) return PlacementResult::Occupied;
            if (t.isWater()) anyWater = true; else allWater = false;
            if ((t.flags & TF_Blocked) != 0 && !def.placeOnWater)
                return PlacementResult::TooSteep;
        }

    if (anyWater && !def.placeOnWater)  return PlacementResult::OnWater;
    if (def.placeOnWater && !anyWater)  return PlacementResult::NotOnWater;

    if (def.requiresFlat && !allWater &&
        grid_->maxSlopeInFootprint(origin, sx, sz) > def.maxSlope)
        return PlacementResult::TooSteep;

    if (def.requiresWaterAdjacency && !anyWater) {
        bool nearWater = false;
        for (int z = origin.z; z < origin.z + sz && !nearWater; ++z)
            for (int x = origin.x; x < origin.x + sx; ++x)
                if (grid_->isWaterAdjacent({x, z})) { nearWater = true; break; }
        if (!nearWater) return PlacementResult::NoWaterAdjacency;
    }

    if (def.requiresRoad) {
        Coord road;
        if (!tryFindFrontage(origin, sx, sz, road)) return PlacementResult::NoRoadAccess;
    }

    return PlacementResult::Ok;
}

// Finds an adjacent road a building may front onto -- so, not a highway.
bool BuildingRegistry::tryFindFrontage(Coord origin, int sx, int sz, Coord& road) const {
    auto consider = [&](Coord c) {
        if (roads_->allowsFrontage(c)) { road = c; return true; }
        return false;
    };
    for (int x = origin.x - 1; x <= origin.x + sx; ++x) {
        if (consider({x, origin.z - 1}))  return true;
        if (consider({x, origin.z + sz})) return true;
    }
    for (int z = origin.z - 1; z <= origin.z + sz; ++z) {
        if (consider({origin.x - 1, z}))  return true;
        if (consider({origin.x + sx, z})) return true;
    }
    return false;
}

namespace {
// The height a plot is levelled to.
float plotLevel(const WorldGrid& grid, Coord origin, int sx, int sz) {
    float target = grid.averageCornerHeight(origin, sx, sz);
    // Beside a street, the floor is at street level: the mean of the
    // corners the plot shares with it.
    float street = 0.0f; int shared = 0;
    for (int z = origin.z; z <= origin.z + sz; ++z)
        for (int x = origin.x; x <= origin.x + sx; ++x)
            for (int k = 0; k < 4; ++k) {
                const Coord t{x - (k & 1), z - (k >> 1)};
                if (!grid.inBounds(t) || !grid.at(t).hasRoad()) continue;
                street += grid.getCorner(x, z); ++shared;
                break;
            }
    if (shared > 0) target = street / float(shared) + 0.02f;
    const float water = grid.highestAdjacentWaterLevel(origin, sx, sz);
    if (water > -1e30f) target = std::max(target, water + 0.12f);
    return target;
}
}  // namespace

void BuildingRegistry::reseat(WorldGrid& grid) {
    for (BuildingInstance& b : instances_) {
        if (!b.def || b.def->placeOnWater) continue;
        const float target = plotLevel(grid, b.origin, b.sizeX(), b.sizeZ());
        if (std::fabs(target - grid.averageCornerHeight(b.origin, b.sizeX(), b.sizeZ())) < 0.01f) continue;
        grid.levelFootprintTo(b.origin, b.sizeX(), b.sizeZ(), target);
        b.worldCentre.y = target;
        markDirty(b.origin);
    }
}

int32_t BuildingRegistry::freshSeed(const BuildingDef& def, Coord origin, int32_t seed) const {
    const int ways = buildingmesh::styles(def); if (ways < 2) return seed;
    int32_t best = seed; float least = 1e9f;
    for (int t = 0; t < ways * 3; ++t) {
        const int32_t s = int32_t((uint32_t(seed) + uint32_t(t) * 7919u) & 0x7FFFFFFFu); const int look = buildingmesh::lookOf(def, s); float same = 0.0f;
        for (const BuildingInstance& b : instances_) if (b.def && buildingmesh::styles(*b.def) > 1 && buildingmesh::lookOf(*b.def, b.seed) == look) { const float dx = float(b.origin.x - origin.x), dz = float(b.origin.z - origin.z); same += 1.0f / (4.0f + std::sqrt(dx * dx + dz * dz)); }
        if (same < least - 1e-6f) { least = same; best = s; }
    }
    return best;
}

int32_t BuildingRegistry::place(WorldGrid& grid, const BuildingDef& def, Coord origin,
                                int rotation, int32_t seed, bool levelGround) {
    const int sx = (rotation % 2 == 0) ? def.sizeX : def.sizeZ;
    const int sz = (rotation % 2 == 0) ? def.sizeZ : def.sizeX;
    if (!grid.inBounds(origin, sx, sz)) return -1;

    BuildingInstance inst;
    inst.id       = int32_t(instances_.size());
    inst.def      = &def;
    inst.origin   = origin;
    inst.rotation = rotation & 3;
    inst.seed     = seed;

    // Levelling makes the footprint flat. On load the ground is already as it
    // was left, so re-levelling would compound its own rounding every time.
    float groundY;
    if (def.placeOnWater) {
        // A dock stands on the water, not on the bed beneath it. Built at the
        // bed height its deck and shed end up submerged, with the water
        // surface cutting across them.
        groundY = grid.averageWaterLevel(origin, sx, sz);
    } else if (levelGround) {
        // Averaging the corners of a riverside plot can drop it below the
        // water beside it, which leaves the building standing in the river
        // with the water surface cutting across its walls. Keep the levelled
        // ground just clear of any water it touches.
        const float target = plotLevel(grid, origin, sx, sz);
        grid.levelFootprintTo(origin, sx, sz, target);
        groundY = target;
    } else {
        groundY = grid.averageCornerHeight(origin, sx, sz);
    }

    inst.worldCentre = {float(origin.x) + float(sx) * 0.5f, groundY,
                        float(origin.z) + float(sz) * 0.5f};

    for (int z = origin.z; z < origin.z + sz; ++z)
        for (int x = origin.x; x < origin.x + sx; ++x) {
            Tile& t = grid.at(x, z);
            t.buildingId = inst.id;
            t.flags |= TF_Occupied;
        }

    Coord road;
    if (tryFindFrontage(origin, sx, sz, road)) {
        inst.frontDoor     = road;
        inst.hasRoadAccess = true;
    }

    instances_.push_back(inst);
    ++liveCount_;
    markDirty(origin);
    markDirty({origin.x + sx - 1, origin.z + sz - 1});
    return inst.id;
}

PlacementResult BuildingRegistry::move(WorldGrid& grid, int32_t id, Coord origin, int rotation, int32_t& newId) {
    newId = -1;
    if (id < 0 || size_t(id) >= instances_.size() || !instances_[size_t(id)].def) return PlacementResult::OutOfBounds;
    const BuildingInstance was = instances_[size_t(id)];
    demolish(grid, was.origin);
    const PlacementResult ok = validate(*was.def, origin, rotation);
    const bool good = ok == PlacementResult::Ok;
    // Back exactly where it stood if the new place will not do.
    BuildingInstance& slot = instances_[size_t(id)];
    if (!good) {
        slot = was; ++liveCount_;
        for (int z = was.origin.z; z < was.origin.z + was.sizeZ(); ++z)
            for (int x = was.origin.x; x < was.origin.x + was.sizeX(); ++x) { Tile& t = grid.at(x, z); t.buildingId = id; t.flags |= TF_Occupied; }
        return ok;
    }
    newId = place(grid, *was.def, origin, rotation, was.seed);
    BuildingInstance& now = instances_[size_t(newId)];
    BuildingInstance keep = was;
    keep.id = newId; keep.origin = now.origin; keep.rotation = now.rotation; keep.worldCentre = now.worldCentre;
    keep.frontDoor = now.frontDoor; keep.hasRoadAccess = now.hasRoadAccess;
    now = keep;
    return PlacementResult::Ok;
}

bool BuildingRegistry::demolish(WorldGrid& grid, Coord c) {
    if (!grid.inBounds(c)) return false;
    const int32_t id = grid.at(c).buildingId;
    if (id < 0 || size_t(id) >= instances_.size()) return false;

    BuildingInstance& inst = instances_[size_t(id)];
    if (!inst.def) return false;

    const int sx = inst.sizeX(), sz = inst.sizeZ();
    for (int z = inst.origin.z; z < inst.origin.z + sz; ++z)
        for (int x = inst.origin.x; x < inst.origin.x + sx; ++x) {
            if (!grid.inBounds(x, z)) continue;
            Tile& t = grid.at(x, z);
            t.buildingId = -1;
            t.flags = uint16_t(t.flags & ~TF_Occupied);
        }

    markDirty(inst.origin);
    markDirty({inst.origin.x + sx - 1, inst.origin.z + sz - 1});
    // The slot is left in place so ids stay stable; a null def marks it dead.
    inst.def = nullptr;
    --liveCount_;
    return true;
}

const BuildingInstance* BuildingRegistry::at(Coord c) const {
    if (!grid_ || !grid_->inBounds(c)) return nullptr;
    const int32_t id = grid_->at(c).buildingId;
    if (id < 0 || size_t(id) >= instances_.size()) return nullptr;
    const BuildingInstance& inst = instances_[size_t(id)];
    return inst.def ? &inst : nullptr;
}

BuildingInstance* BuildingRegistry::mutableAt(Coord c) {
    return const_cast<BuildingInstance*>(at(c));
}

void BuildingRegistry::markDirty(Coord c) {
    if (chunksX_ <= 0) return;
    const int cx = std::clamp(c.x / kChunkSize, 0, chunksX_ - 1);
    const int cz = std::clamp(c.z / kChunkSize, 0, chunksZ_ - 1);
    chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx)] = 1;
}

void BuildingRegistry::refresh(const WorldGrid& grid) {
    grid_ = &grid;
    // Mini golf has to be dead level, so it sits at the height of its highest corner, on a wall.
    for (BuildingInstance& b : instances_) if (b.def && b.def->id == "mini_golf") for (int z = 0; z <= b.sizeZ(); ++z) for (int x = 0; x <= b.sizeX(); ++x) b.worldCentre.y = std::max(b.worldCentre.y, grid.getCorner(b.origin.x + x, b.origin.z + z));
    for (size_t i = 0; i < chunkDirty_.size(); ++i)
        if (chunkDirty_[i]) {
            rebuildChunk(grid, int(i));
            chunkDirty_[i] = 0;
        }
}

void BuildingRegistry::rebuildChunk(const WorldGrid& grid, int chunkIndex) {
    const int cx = chunkIndex % chunksX_;
    const int cz = chunkIndex / chunksX_;
    const int minX = cx * kChunkSize, minZ = cz * kChunkSize;
    const int maxX = minX + kChunkSize, maxZ = minZ + kChunkSize;

    builder_.clear();

    for (const BuildingInstance& inst : instances_) {
        if (!inst.def || !inst.isComplete()) continue;       // sites are drawn by themselves
        // A building belongs to the chunk holding its origin, so one that
        // straddles a seam is still emitted exactly once.
        if (inst.origin.x < minX || inst.origin.x >= maxX) continue;
        if (inst.origin.z < minZ || inst.origin.z >= maxZ) continue;

        const int sx = inst.sizeX(), sz = inst.sizeZ();
        const float groundY = inst.worldCentre.y;

        builder_.pushMatrix();
        builder_.translate(float(inst.origin.x) + float(sx) * 0.5f, groundY,
                           float(inst.origin.z) + float(sz) * 0.5f);
        builder_.rotateY(float(inst.rotation) * 90.0f);
        // Foundations, where the ground drops away under one side.
        if (!inst.def->placeOnWater) {
            float lowest = groundY;
            for (int z = 0; z <= sz; ++z)
                for (int x = 0; x <= sx; ++x)
                    lowest = std::min(lowest, grid.getCorner(inst.origin.x + x, inst.origin.z + z));
            const float drop = groundY - lowest;
            const float most = inst.def->id == "mini_golf" ? 0.998f : 0.9f; if (drop > 0.03f) {
                builder_.pushSurface(surfaces::Stone);
                builder_.addGroundedBox({0.0f, -drop - 0.05f, 0.0f},
                                        {float(inst.def->sizeX) * most, drop + 0.05f,
                                         float(inst.def->sizeZ) * most}, palette::ConcreteDark);
                builder_.popSurface();
                // Turfed over, so it reads as a raised lawn behind a low wall.
                builder_.pushSurface(surfaces::Ground);
                builder_.addFlatQuad({0.0f, 0.006f, 0.0f}, float(inst.def->sizeX) * most, float(inst.def->sizeZ) * most,
                                     palette::hex("7C8A48"));
                builder_.popSurface();
            }
        }
        const size_t first = builder_.indices().size();
        buildingmesh::build(builder_, *inst.def, inst.seed);
        builder_.popMatrix();
        // A later neighbour can pull up a corner this plot shares with it.
        if (!inst.def->placeOnWater) {
            float highest = groundY;
            for (int z = 0; z <= sz; ++z)
                for (int x = 0; x <= sx; ++x)
                    highest = std::max(highest, grid.getCorner(inst.origin.x + x, inst.origin.z + z));
            if (highest > groundY + 0.012f)
                builder_.drape(first, groundY, inst.def->id == "car_dealer" || inst.def->id == "drive_in" || inst.def->id == "car_park" ? 0.0f : 0.07f, [&](float x, float z) { return grid.sampleHeight(x, z) - groundY; });
        }
    }

    builder_.split(0.7f);
    builder_.toMesh(chunks_[size_t(chunkIndex)]);
}

void BuildingRegistry::draw() const {
    for (const Mesh& m : chunks_) m.drawIfSeen();
}

} // namespace cityscape
