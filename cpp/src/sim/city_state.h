// ---------------------------------------------------------------------------
//  The headline numbers the interface shows and the simulation maintains.
// ---------------------------------------------------------------------------
#pragma once

#include "sim/ages.h"
#include "sim/life.h"
#include "sim/bus_lines.h"
#include "sim/districts.h"
#include "sim/disasters.h"
#include "sim/families.h"
#include "sim/funfair.h"
#include "sim/matches.h"
#include "sim/music_scene.h"
#include "sim/space.h"
#include "sim/travel.h"

#include <cstdint>
#include <string>

namespace cityscape {

// What the mayor sets, and what came of it.
enum class Department : uint8_t { Roads = 0, Safety, Health, Education, Leisure, Count };

struct Budget {
    static constexpr int kMaxTax = 20;          // per cent
    static constexpr int kNeutralTax = 9;       // what people expect to pay
    int taxResidential = kNeutralTax, taxCommercial = kNeutralTax, taxIndustrial = kNeutralTax;
    int funding[int(Department::Count)] = {100, 100, 100, 100, 100};   // per cent

    // Buses the city runs, and what each costs an hour. School buses go out
    // for the school run only, and let children live further from school.
    static constexpr int kMostBuses = 12, kBusCost = 6;
    int cityBuses = 3, schoolBuses = 2;

    // Loans: a lump sum now against a fixed payment every day.
    static constexpr int kLoanSize = 10000, kLoanPayment = 125, kLoanDays = 100, kMaxLoans = 3;
    int loanDaysLeft[kMaxLoans] = {};
    int loanCount() const { int n = 0; for (int d : loanDaysLeft) n += d > 0; return n; }

    // The day's accounts, filled in by the simulation.
    int inResidential = 0, inCommercial = 0, inIndustrial = 0, inSales = 0, inTickets = 0, inTravel = 0, inDefence = 0, inSpace = 0, inBuses = 0, inRides = 0, inMatches = 0;
    int out[int(Department::Count)] = {};
    int outUtilities = 0, outOther = 0, outLoans = 0, outPolicies = 0;
};

// What the mayor has asked of the weather, and how it is.
struct Skies {
    int8_t  hold = -1;                  // a WeatherKind to keep to, or -1 to let it change by itself
    uint8_t allowed = 0xFF;             // one bit for each WeatherKind; off means it never comes
    bool    stopped = false;            // the clock stays at the hour it is
    bool    changed = false;            // asked for just now
    // Read back from the weather itself.
    int   now = 0; float ice = 0, wind = 0, temperature = 14, snow = 0;
    bool allows(int k) const { return (allowed >> k) & 1u; }
};

struct CityState {
    Skies skies;
    std::string name = "New Haven";
    uint8_t region = 0;                 // which country it is in: region::Place

    // ---- time ----
    // The simulation's unit of time, which every "per day" rate below is
    // counted in, is one hour on the city's clock. Twenty-four of them make a
    // day you can watch from dawn to dark, and each such day stands for a
    // month, so a year of seasons goes by in twelve.
    static constexpr float kStartHour = 8.0f;
    double  elapsedDays = 0.0;
    double  clockOffset = kStartHour;
    int     year  = 1;
    int     month = 3;     // 1-12; the first year opens in March
    float   hour  = kStartHour;
    float   sunlight = 1.0f;     // what reaches the ground, 0-1; set by the renderer's sky
    // Eight to nine in the morning and three to half past four.
    bool schoolRun() const { return (hour >= 7.8f && hour < 9.1f) || (hour >= 15.0f && hour < 16.5f); }
    float   solarNow = 1.0f;     // share of full output the panels are giving
    float   season01 = 0.3f;

    // ---- money ----
    int64_t funds   = 25000;
    Budget  budget;
    // Shopping: what the city wants to spend in a day, and what the shops sold.
    int     shoppingWanted = 0, shoppingDone = 0;
    float   demandR = 0.5f, demandC = 0.5f, demandI = 0.5f;
    int     incomePerDay = 0;
    int     upkeepPerDay = 0;
    int     balancePerDay() const { return incomePerDay - upkeepPerDay; }

    // ---- people ----
    int population = 0;
    int jobs       = 0;
    int employed   = 0;
    int homeless   = 0;
    float happiness = 0.72f;   // 0-1
    // How often lately a call to the police, fire or ambulance went unmet, 0-1.
    float unanswered[3] = {};

    // ---- music ----
    MusicScene music;

    // ---- going places, and joining up ----
    Travel travel;
    Forces forces;
    SpaceProgram space;
    Districts districts;
    BusLines lines;
    Funfair fair;
    Matches matches;
    Families families;
    Disasters disasters;
    Ages ages;
    Life life;                 // the player, when they go for a walk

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

    std::string clockText() const;
    std::string fundsText() const;
};

} // namespace cityscape
