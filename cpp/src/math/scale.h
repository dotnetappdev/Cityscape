// ---------------------------------------------------------------------------
//  One scale for the whole city. A square of the map is 8.6 metres, which makes
//  a street a square wide: two lanes of 3.2 metres and a pavement either side,
//  as in a British or American town.
//
//  Most things were first drawn larger than that, each to its own measure. They
//  keep the sizes they were drawn at, and are stood down to this one as they are
//  built, so there is a single place to say how big a person or a car is.
// ---------------------------------------------------------------------------
#pragma once

namespace cityscape::scale {

inline constexpr float kMetre  = 1.0f / 8.6f;
// People, vehicles, and whatever stands in the street, against how they are drawn.
inline constexpr float kStreet = 0.6f;
inline constexpr float kTree   = 0.55f;

// The building being drawn, against its own drawing. Cars and people that are
// part of a building come out the same size as those outside it.
inline thread_local float gPlot = 1.0f;
inline float inPlot() { return kStreet / gPlot; }

} // namespace cityscape::scale
