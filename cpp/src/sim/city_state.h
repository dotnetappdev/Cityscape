// ---------------------------------------------------------------------------
//  The headline numbers the interface shows and the simulation maintains.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>

namespace cityscape {

struct CityState {
    std::string name = "New Haven";

    // ---- time ----
    double  elapsedDays = 0.0;
    int     year  = 1;
    int     month = 1;     // 1-12
    int     day   = 1;     // 1-30, a tidy calendar beats a realistic one here
    float   season01 = 0.3f;

    // ---- money ----
    int64_t funds   = 25000;
    int     incomePerDay = 0;
    int     upkeepPerDay = 0;
    int     balancePerDay() const { return incomePerDay - upkeepPerDay; }

    // ---- people ----
    int population = 0;
    int jobs       = 0;
    int employed   = 0;
    int homeless   = 0;
    float happiness = 0.72f;   // 0-1

    // ---- networks ----
    // Share of the buildings that need each service and have it. This is the
    // number the meters show: ample supply means nothing to a district the
    // network does not reach.
    float powerServed = 1.0f, waterServed = 1.0f, sewageServed = 1.0f;

    float powerSupplied = 0.0f, powerDemanded = 0.0f;
    float waterSupplied = 0.0f, waterDemanded = 0.0f;
    float sewageCapacity = 0.0f, sewageProduced = 0.0f;

    // ---- progression ----
    int level = 1;
    int xp    = 0;
    int xpForNextLevel = 500;

    float unemployment() const {
        return population > 0 ? float(population - employed) / float(population) : 0.0f;
    }

    // Ratio of supply to demand, clamped. 1 means fully served.
    static float coverage(float supplied, float demanded) {
        if (demanded <= 0.001f) return 1.0f;
        const float r = supplied / demanded;
        return r > 1.0f ? 1.0f : r;
    }

    std::string dateText() const;
    std::string fundsText() const;
};

} // namespace cityscape
