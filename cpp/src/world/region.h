// ---------------------------------------------------------------------------
//  Which country the city is in. It decides the side of the road people drive
//  on, how the streets are painted and signed, and what the police cars, fire
//  engines, ambulances and buses look like.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>

namespace cityscape::region {

enum Place : uint8_t { USA = 0, UK = 1 };
inline Place here = USA;

inline bool uk() { return here == UK; }
// The near kerb is to the right (1) or to the left (-1) of whoever is driving.
inline float side() { return uk() ? -1.0f : 1.0f; }

// Who lives there. For an even spread of 0 to 1, how dark somebody's skin is, 0 to 1:
// under 0.30 is white, over 0.55 black, and Asian, Latin and mixed people are between.
// The shares are those of the 2021 census of England and Wales and the 2020 one of the USA.
inline float tone(float u) {
    const float white = uk() ? 0.817f : 0.616f, black = uk() ? 0.040f : 0.124f;
    if (u < white) return 0.24f * u / white; if (u < 1.0f - black) return 0.34f + 0.16f * (u - white) / (1.0f - black - white); return 0.64f + 0.34f * (u - 1.0f + black) / black;
}

} // namespace cityscape::region
