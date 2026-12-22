// ---------------------------------------------------------------------------
//  Where people go for a day out or a holiday, and who has joined up.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <cstdint>

namespace cityscape {

enum class Ride : uint8_t { Train = 0, Ferry, Plane, Count };

struct Place { const char* name; const char* about; Ride ride; int fair; float pull; };      // fair: what people expect to pay

struct Travel {
    static constexpr int kPlaces = 9;
    static const Place& place(int i);
    int32_t price[kPlaces];
    bool    open[kPlaces];
    int32_t going[kPlaces] = {};        // travellers an hour, at the moment
    int64_t carried = 0;                // since the city began
    int32_t perHour = 0;                // what the city takes
    int32_t capacity[int(Ride::Count)] = {};
    float   carry = 0.0f;

    Travel();
    void update(int population, float happiness, float hour, float hours, const BuildingRegistry& buildings);
    static int cheapest(int i) { return place(i).fair / 4 > 0 ? place(i).fair / 4 : 1; }
    static int dearest(int i) { return place(i).fair * 3; }
};

// The army, the air force and the navy. Anyone of eighteen or over may sign
// up; a base has room for so many.
enum class Service : uint8_t { Army = 0, AirForce, Navy, Count };
struct Forces {
    static constexpr int kServices = int(Service::Count), kJoinAt = 18, kLeaveAt = 55;
    int32_t serving[kServices] = {}, room[kServices] = {};
    bool    recruiting[kServices] = {true, true, true};
    float   carry[kServices] = {};
    int32_t joined = 0;                 // in the last day or so
    int total() const { return serving[0] + serving[1] + serving[2]; }
    void update(int population, float hours, BuildingRegistry& buildings);
    static const char* name(Service s);
    // Which service a building belongs to, or Count.
    static Service of(const BuildingInstance& b);
};

int ageOf(uint32_t person);             // 6 to 84
bool mayServe(uint32_t person);         // old enough, young enough, and willing

} // namespace cityscape
