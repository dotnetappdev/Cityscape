#include "agents/pathfinder.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

// Manhattan distance scaled by the fastest traversal cost in the game, so the
// heuristic never overestimates and A* stays admissible.
constexpr float kBestCostPerTile = 1.0f / 12.0f;

float heuristic(Coord a, Coord b) {
    return float(gridmath::manhattan(a, b)) * kBestCostPerTile;
}

} // namespace

void Pathfinder::initialise(int width, int depth) {
    width_ = width;
    depth_ = depth;
    nodes_.assign(size_t(width) * size_t(depth), Node{});
    open_.clear();
    open_.reserve(1024);
    stamp_ = 0;
}

bool Pathfinder::find(const RoadNetwork& roads, Coord from, Coord to, bool onFoot,
                      std::vector<Coord>& out) {
    from = roads.spineOf(from); to = roads.spineOf(to);
    out.clear();
    lastExplored_ = 0;
    if (nodes_.empty()) return false;
    if (from.x < 0 || from.z < 0 || from.x >= width_ || from.z >= depth_) return false;
    if (to.x   < 0 || to.z   < 0 || to.x   >= width_ || to.z   >= depth_) return false;
    if (from == to) { out.push_back(from); return true; }

    // Bumping the stamp invalidates every node without touching the array.
    ++stamp_;
    open_.clear();

    auto touch = [&](int i) -> Node& {
        Node& n = nodes_[size_t(i)];
        if (n.stamp != stamp_) {
            n.stamp  = stamp_;
            n.g      = 0.0f;
            n.f      = 0.0f;
            n.parent = -1;
            n.closed = false;
            n.open   = false;
        }
        return n;
    };

    auto less = [&](int32_t a, int32_t b) {
        // std::push_heap builds a max-heap, so invert to pop the cheapest.
        return nodes_[size_t(a)].f > nodes_[size_t(b)].f;
    };

    const int startIndex = index(from);
    Node& start = touch(startIndex);
    start.g = 0.0f;
    start.f = heuristic(from, to);
    start.open = true;
    open_.push_back(startIndex);
    std::push_heap(open_.begin(), open_.end(), less);

    constexpr int kNodeBudget = 24000;
    const int goalIndex = index(to);

    while (!open_.empty()) {
        std::pop_heap(open_.begin(), open_.end(), less);
        const int32_t currentIndex = open_.back();
        open_.pop_back();

        Node& current = nodes_[size_t(currentIndex)];
        if (current.closed) continue;        // a stale heap entry
        current.closed = true;
        current.open   = false;
        ++lastExplored_;

        if (currentIndex == goalIndex) {
            for (int32_t i = currentIndex; i >= 0; i = nodes_[size_t(i)].parent)
                out.push_back({i % width_, i / width_});
            std::reverse(out.begin(), out.end());
            return true;
        }

        if (lastExplored_ > kNodeBudget) break;

        const Coord c{currentIndex % width_, currentIndex / width_};
        const float currentG = current.g;

        roads.forEachNeighbour(c, onFoot, [&](Coord n) {
            const int ni = index(n);
            Node& neighbour = touch(ni);
            if (neighbour.closed) return;

            const float step = roads.traversalCost(n, onFoot);
            if (step >= 1e8f) return;        // impassable for this traveller

            const float g = currentG + step;
            if (neighbour.open && g >= neighbour.g) return;

            neighbour.g      = g;
            neighbour.f      = g + heuristic(n, to);
            neighbour.parent = currentIndex;
            neighbour.open   = true;
            open_.push_back(ni);
            std::push_heap(open_.begin(), open_.end(), less);
        });
    }

    return false;
}

} // namespace cityscape
