// ---------------------------------------------------------------------------
//  Grid helpers shared by generation, pathfinding and placement.
// ---------------------------------------------------------------------------
#pragma once

#include "world/grid.h"

#include <array>
#include <cmath>
#include <vector>

namespace cityscape::gridmath {

inline constexpr std::array<Coord, 4> kNeighbours4 = {
    Coord{ 1,  0}, Coord{-1,  0}, Coord{ 0,  1}, Coord{ 0, -1}
};

inline constexpr std::array<Coord, 8> kNeighbours8 = {
    Coord{ 1,  0}, Coord{-1,  0}, Coord{ 0,  1}, Coord{ 0, -1},
    Coord{ 1,  1}, Coord{ 1, -1}, Coord{-1,  1}, Coord{-1, -1}
};

inline int manhattan(Coord a, Coord b) {
    return std::abs(a.x - b.x) + std::abs(a.z - b.z);
}

inline int chebyshev(Coord a, Coord b) {
    return std::max(std::abs(a.x - b.x), std::abs(a.z - b.z));
}

inline float euclidean(Coord a, Coord b) {
    const float dx = float(a.x - b.x), dz = float(a.z - b.z);
    return std::sqrt(dx * dx + dz * dz);
}

// Every coordinate within `radius` of `centre`, nearest first is not
// guaranteed -- callers that care sort the result themselves.
inline std::vector<Coord> disc(Coord centre, float radius) {
    std::vector<Coord> out;
    const int r = int(std::ceil(radius));
    const float r2 = radius * radius;
    out.reserve(size_t(r * r * 4));
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx)
            if (float(dx * dx + dz * dz) <= r2)
                out.push_back({centre.x + dx, centre.z + dz});
    return out;
}

} // namespace cityscape::gridmath
