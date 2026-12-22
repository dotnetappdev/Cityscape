// ---------------------------------------------------------------------------
//  Bus lines the player draws, stop by stop. Buses go round the stops in
//  order for ever, and fares depend on who lives and works near them.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "world/grid.h"

#include <vector>

namespace cityscape {

struct BusLine {
    std::vector<Coord> stops;
    int32_t buses = 2;
    int riders = 0, fares = 0;          // an hour
    std::vector<int> waiting;           // at each stop, on average
    bool runs() const { return stops.size() >= 2 && buses > 0; }
};

struct BusLines {
    static constexpr int kMost = 6, kMostStops = 16, kMostBuses = 6, kSeats = 34, kFare = 2;
    BusLine line[kMost];
    int32_t drawing = -1;               // the one stops are being added to
    int32_t version = 0;                // goes up when a route changes

    enum class Added { Stop, Finished, TooClose, Full, NoRoad };
    Added addStop(const class RoadNetwork& roads, Coord c);
    bool  startNew();                   // false when every line is taken
    void  finish() { if (drawing >= 0 && line[drawing].stops.size() < 2) remove(drawing); drawing = -1; }
    void  remove(int which) { line[which] = BusLine{}; if (drawing == which) drawing = -1; ++version; }
    void  tally(const BuildingRegistry& buildings, float hour);
    int   fares() const { int n = 0; for (const BusLine& l : line) n += l.fares; return n; }
    int   buses() const { int n = 0; for (const BusLine& l : line) if (l.runs()) n += l.buses; return n; }
    static const char* colour(int which);
};

} // namespace cityscape
