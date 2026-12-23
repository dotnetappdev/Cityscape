// ---------------------------------------------------------------------------
//  Railway track.
//
//  Laid tile by tile like a road but quite separate from it: nothing fronts
//  onto a railway and no pipes run along one. It may cross a straight street
//  at right angles, which makes a level crossing.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"
#include "world/grid.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace cityscape {
struct SaveAccess;
class RoadNetwork;

class RailNetwork {
    friend struct SaveAccess;
public:
    void initialise(const WorldGrid& grid);
    bool has(Coord c) const { return in(c) && track_[at(c)] != 0; }
    int  count() const { return count_; }
    template <typename F> void forEach(F&& f) const {
        for (int z = 0; z < depth_; ++z) for (int x = 0; x < width_; ++x) if (track_[at({x, z})]) f(Coord{x, z});
    }
    // Which ways the track leads from here, in kNeighbours4 order.
    uint8_t maskAt(Coord c) const;

    // Why track cannot go here, or null if it can.
    const char* refuses(const WorldGrid& grid, const RoadNetwork& roads, Coord c) const;
    bool place(WorldGrid& grid, const RoadNetwork& roads, Coord c);
    bool remove(WorldGrid& grid, Coord c);
    // Eases the ground under a newly laid run, so trains do not climb steps.
    void grade(WorldGrid& grid, const RoadNetwork& roads, const std::vector<Coord>& run);

    // Top of the rail.
    float heightAt(float x, float z) const;
    bool  isCrossing(Coord c) const { return has(c) && roads_ && crossing(c); }

    void markAllDirty() { std::fill(dirty_.begin(), dirty_.end(), uint8_t(1)); }
    void refresh(const WorldGrid& grid, const RoadNetwork& roads);
    void draw() const { for (const Mesh& m : chunks_) m.drawIfSeen(); }

private:
    static constexpr int kChunk = 24;
    bool   in(Coord c) const { return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_; }
    size_t at(Coord c) const { return size_t(c.z) * size_t(width_) + size_t(c.x); }
    bool   crossing(Coord c) const;
    void   touch(Coord c);
    void   buildTile(Coord c);
    void   piece(Coord c, int from, int to, bool flush);
    void   viaduct(Coord c);

    int width_ = 0, depth_ = 0, count_ = 0, chunksX_ = 0, chunksZ_ = 0;
    std::vector<uint8_t> track_, dirty_;
    std::vector<Mesh> chunks_;
    MeshBuilder mb_;
    const WorldGrid* grid_ = nullptr;
    const RoadNetwork* roads_ = nullptr;
};

} // namespace cityscape
