// ---------------------------------------------------------------------------
//  The space programme: a rocket goes up every few days, its booster comes
//  back to land, and the satellite it leaves behind earns its keep.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <cstdint>

namespace cityscape {

struct SpaceProgram {
    static constexpr float kIdle = -1000.0f, kVent = -18.0f, kSplit = 15.0f, kLanding = 36.0f, kDown = 54.0f, kOver = 84.0f;
    static constexpr int   kPay = 9;            // an hour from each satellite
    static constexpr int   kMostEarning = 40;   // the market has its limits

    int32_t launches = 0, satellites = 0, landed = 0;
    int32_t centre = -1;            // the building, or -1
    double  next = -1.0;            // when, on the city's clock in hours
    float   flight = kIdle;         // seconds from lift-off; below nought is the countdown
    bool    hold = false;           // set by the mayor: no launches

    enum class News : uint8_t { None, Countdown, LiftOff, Deployed, Landed };
    News news = News::None;         // for one update

    bool flying() const { return flight > kIdle + 1.0f; }
    int  perHour() const { return (satellites < kMostEarning ? satellites : kMostEarning) * kPay; }
    // Real seconds, sped up no more than the traffic is.
    void update(double clock, float seconds, const BuildingRegistry& buildings);
    void launchNow(double clock) { if (centre >= 0 && !flying()) next = clock; }
};

} // namespace cityscape
