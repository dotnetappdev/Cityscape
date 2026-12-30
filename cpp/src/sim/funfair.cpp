#include "sim/funfair.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

int Funfair::holds(const BuildingInstance& b) {
    if (!b.def || !b.isComplete()) return 0;
    return b.def->id == "thrill_park" ? 340 : b.def->id == "amusement_park" ? 260 : b.def->id == "funfair" ? 80 : 0;
}

void Funfair::tally(int population, float happiness, float hour, float days, const BuildingRegistry& buildings) {
    room = 0;
    for (const BuildingInstance& b : buildings.buildings()) if (b.hasPower && b.hasRoadAccess) room += holds(b);
    visitors = perHour = 0;
    if (room == 0 || !open(hour)) return;
    const float busy = std::exp(-std::pow((hour - 16.0f) / 4.5f, 2.0f));
    // Some are from town and some have come a long way for it.
    const float keen = (float(population) * 0.045f + float(room) * 0.12f) * (0.5f + happiness * 0.7f) * busy;
    visitors = std::min(room, int(keen * std::exp((7.0f - float(price)) / 9.0f)));
    perHour = visitors * price;
    carry_ += float(visitors) * days;
    const int whole = int(carry_); total += whole; carry_ -= float(whole);
}

} // namespace cityscape
