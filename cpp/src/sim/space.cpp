#include "sim/space.h"

#include <cmath>

namespace cityscape {

void SpaceProgram::update(double clock, float seconds, const BuildingRegistry& buildings) {
    news = News::None;
    centre = -1;
    for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.def->id == "space_centre" && b.isComplete() && !b.onFire) { centre = b.id; break; }
    if (centre < 0) { flight = kIdle; next = -1.0; return; }
    if (next < 0.0) next = std::floor(clock / 24.0) * 24.0 + 24.0 + 11.0;          // tomorrow, late morning
    if (!flying()) {
        if (hold || clock < next) return;
        flight = kVent; news = News::Countdown;
        return;
    }
    const float was = flight;
    flight += seconds;
    const auto passed = [&](float t) { return was < t && flight >= t; };
    if (passed(0.0f)) { ++launches; news = News::LiftOff; }
    if (passed(kLanding - 4.0f)) { ++satellites; news = News::Deployed; }
    if (passed(kDown)) { ++landed; news = News::Landed; }
    if (flight >= kOver) {
        flight = kIdle;
        // Every three days, each time at a different hour of the day.
        next = std::floor(clock / 24.0) * 24.0 + 72.0 + 8.0 + double((launches * 5) % 13);
    }
}

} // namespace cityscape
