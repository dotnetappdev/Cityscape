// ---------------------------------------------------------------------------
//  Match days: who is playing at each ground, the score as it goes, and how
//  many people paid to watch.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <string>
#include <vector>

namespace cityscape {

enum class Sport : uint8_t { Football = 0, American, Baseball, Hockey, Count };

struct Matches {
    static constexpr int kCheapest = 2, kDearest = 40, kSports = int(Sport::Count);
    struct Event { float at; int side, points; };       // at: how far through, 0 to 1
    struct Game {
        int32_t venue = -1; Sport sport = Sport::Football; uint32_t seed = 0;
        bool on = false; float through = 0;
        int score[2] = {}, crowd = 0, seats = 0;
        std::vector<Event> events;
    };
    int32_t price = 8;
    int32_t won[kSports] = {}, drawn[kSports] = {}, lost[kSports] = {};
    std::vector<Game> games;                            // one for each ground
    int perHour = 0;
    int finished = -1;                                  // the game that has just ended, for one update

    void update(double clock, int population, const BuildingRegistry& buildings);
    const Game* at(int32_t building) const { for (const Game& g : games) if (g.venue == building) return &g; return nullptr; }
    static int   seats(const BuildingInstance& b);      // 0 if nobody plays there
    static Sport sportAt(const BuildingInstance& b);
    static float starts(Sport s);
    static float ends(Sport s);
    static const char* name(Sport s);
    static std::string homeName(Sport s, const std::string& city);
    static std::string awayName(const Game& g);
    static std::string clockText(const Game& g);        // "63 minutes gone"
};

} // namespace cityscape
