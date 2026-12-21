// ---------------------------------------------------------------------------
//  A* over the road graph.
//
//  One instance is reused for every query: the working arrays are sized once
//  and cleared with a generation stamp, so a path costs no allocation.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/road_network.h"
#include "world/grid.h"

#include <cstdint>
#include <vector>

namespace cityscape {

class Pathfinder {
public:
    void initialise(int width, int depth);

    // Fills `out` with tiles from `from` to `to` inclusive. Returns false if
    // there is no route within the node budget.
    bool find(const RoadNetwork& roads, Coord from, Coord to, bool onFoot,
              std::vector<Coord>& out);

    int lastNodesExplored() const { return lastExplored_; }

private:
    struct Node {
        float    g = 0.0f;
        float    f = 0.0f;
        int32_t  parent = -1;
        uint32_t stamp  = 0;    // which query last touched this node
        bool     closed = false;
        bool     open   = false;
    };

    int index(Coord c) const { return c.z * width_ + c.x; }

    int width_ = 0, depth_ = 0;
    std::vector<Node>    nodes_;
    std::vector<int32_t> open_;      // binary heap of node indices
    uint32_t stamp_ = 0;
    int lastExplored_ = 0;
};

} // namespace cityscape
