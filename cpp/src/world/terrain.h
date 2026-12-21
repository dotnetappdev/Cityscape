// ---------------------------------------------------------------------------
//  Map generation.
//
//  Builds a playable map: a coastline with bays, highlands inland, inland
//  lakes, and rivers carved from the hills down to the sea. Fertility is
//  derived from fresh water and flat ground, so the good farmland ends up in
//  the river valleys -- which is what pushes the player to settle there.
// ---------------------------------------------------------------------------
#pragma once

#include "world/grid.h"

#include <cstdint>
#include <memory>

namespace cityscape {

// Knobs for map generation, surfaced in the new-city screen.
struct TerrainSettings {
    int32_t seed  = 20261219;
    int     width = 192;
    int     depth = 192;

    float heightScale = 26.0f;    // vertical scale of the land, in world units
    float oceanShare  = 0.22f;    // fraction of the map taken by ocean  [0, 0.6]
    float mountainAmount = 0.45f; // [0, 1]
    float lakeAmount     = 0.35f; // [0, 1]
    int   riverCount     = 3;     // rivers to carve from highlands to sea [0, 8]
    float forestAmount   = 0.5f;  // [0, 1]
    int   oceanEdge      = 2;     // 0=+X 1=+Z 2=-X 3=-Z
};

struct GenerationReport {
    int   riversCarved = 0;
    float waterShare   = 0.0f;
    Coord startingSite = Coord::invalid();
};

namespace terrain {

std::unique_ptr<WorldGrid> generate(const TerrainSettings& settings,
                                    GenerationReport* report = nullptr);

// Picks a sensible starting spot: flat, fertile, dry, near fresh water and
// not in a corner. The camera opens here.
Coord findStartingSite(const WorldGrid& grid);

} // namespace terrain
} // namespace cityscape
