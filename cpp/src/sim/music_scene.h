// ---------------------------------------------------------------------------
//  Talented people, the bands they form, and the shows they put on.
//
//  Everyone in the city may have a gift for something. Those who play or sing
//  find each other and form bands; a stage gives them a show every evening.
//  People buy tickets according to the price, how good the band is and how
//  well known it has become, so a local act can grow into a big draw.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

enum class Genre : uint8_t { Rock = 0, Pop, Folk, Jazz, Electronic, Soul, Count };
const char* genreName(Genre g);

enum class Talent : uint8_t { None = 0, Singing, Guitar, Bass, Drums, Keys, Football, Running, Painting, Cooking, Dancing, Comedy, Inventing, Gardening, Count };
struct Gift { Talent talent = Talent::None; int level = 0; };       // level 1 to 5
Gift giftOf(uint32_t person);
std::string giftText(Gift g);       // "Brilliant on guitar", or empty

// The number that stands for somebody seen on the street.
inline uint32_t personSeed(int index) { return uint32_t(index) * 7919u + 101u; }

struct Band {
    uint32_t seed = 0;
    Genre genre = Genre::Rock;
    float fame = 0.05f;             // 0 unknown, 1 selling out
    int32_t gigs = 0;
    std::vector<uint32_t> members;  // people, singer first
    std::string name() const;
    float skill() const;            // 0 to 1
};

struct MusicScene {
    std::vector<Band> bands;
    int32_t ticketPrice = 12;
    int32_t booked = -1;            // the mayor's choice for tonight, or -1
    int32_t tonight = -1;           // who is playing
    int32_t day = -1;
    int32_t expected = 0, capacity = 0;     // tickets that will go, and that could
    float   sold01 = 0.0f;          // how far through the day's sales
    int32_t lastAudience = 0, lastTakings = 0, lastBand = -1;
    bool    playing = false;
    int     perHour = 0;            // the city's share of what is being sold now
    bool    finished = false;       // set for one update as a show ends
    bool    began = false;

    static constexpr int kCheapest = 2, kDearest = 60;
    static constexpr float kDoors = 9.0f, kOnStage = 20.0f, kCurfew = 23.0f;
    static constexpr float kCityShare = 0.6f;       // the band keeps the rest
    int sold() const { return int(float(expected) * sold01 + 0.5f); }

    void update(int population, float happiness, double clockHours, const BuildingRegistry& buildings);
    // What a band would draw at the present price.
    int demandFor(const Band& b, int population, float happiness) const;
    static int seats(const BuildingInstance& b);      // 0 if it is not a stage
};

} // namespace cityscape
