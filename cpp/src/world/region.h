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

} // namespace cityscape::region
