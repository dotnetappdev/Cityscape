// The amusement park's takings: who comes, what they pay, and when it is open.
#pragma once

#include "buildings/building_registry.h"

#include <cstdint>

namespace cityscape {

struct Funfair {
    static constexpr int kCheapest = 2, kDearest = 24;
    int32_t price = 7, total = 0;
    int visitors = 0, room = 0, perHour = 0;        // visitors an hour, and the most it can take
    static bool open(float hour) { return hour >= 10.0f && hour < 22.5f; }
    static int  holds(const BuildingInstance& b);
    void tally(int population, float happiness, float hour, float days, const BuildingRegistry& buildings);
private:
    float carry_ = 0;
};

} // namespace cityscape
