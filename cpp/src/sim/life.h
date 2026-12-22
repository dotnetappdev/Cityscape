// What the player has when they are living in the city rather than running it.
#pragma once
#include <cstdint>

namespace cityscape {

struct Life {
    uint32_t seed = 4711;                    // who you are: decides the face and the clothes
    int32_t  cash = 60, skill = 0, shifts = 0, outfit = 0;
    float    health = 100.0f, energy = 100.0f;
    int32_t  best[8] = {};                   // best score at each sport
};

} // namespace cityscape
