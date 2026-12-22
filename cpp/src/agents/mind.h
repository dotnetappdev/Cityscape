// ---------------------------------------------------------------------------
//  What goes on in somebody's head.
//
//  Everyone has a home, most have a job or a school, and all of them get
//  hungry, tired, bored and lonely as the day goes on. When they finish one
//  thing they weigh up everything they could do next: how badly they need it,
//  how far it is, whether it is open, the weather, and how it went last time.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "math/rng.h"
#include "mesh/citizen_mesh.h"
#include "sim/funfair.h"
#include "sim/matches.h"
#include "sim/music_scene.h"

#include <string>
#include <vector>

namespace cityscape {

enum class Want : uint8_t { Home = 0, Work, Learn, Eat, Shop, Park, Rides, Match, Concert, Quiet, Stroll, Count };

// Somewhere to go: what it is good for, and the way in.
struct Spot {
    int32_t id = -1; Want want = Want::Home; Coord road; Vec3 door{}; float pull = 1.0f, opens = 0.0f, shuts = 24.0f; bool indoors = true; std::string name;
};

struct Mind {
    static constexpr int kNeeds = 4;                       // hungry, tired, bored, lonely
    float need[kNeeds] = {0.3f, 0.2f, 0.3f, 0.3f};
    int32_t work = -1;                                     // where they work or learn, or -1
    float early = 0.0f;                                    // hours before or after everybody else
    float thrifty = 0.5f, sporty = 0.5f, homebody = 0.5f;  // what sort of person they are
    Want  want = Want::Stroll; int32_t going = -1; std::string where;
    float worked = 0.0f;                                   // hours today
    struct Memory { int32_t place = -1; float liked = 0.0f; std::string name; };
    Memory memory[4]; int remembered = 0;
    std::string friendName; float chatting = 0.0f, notAgain = 0.0f;

    void born(uint32_t seed, CitizenRole role);
    void pass(float hours);                                // time goes by
    void did(const Spot& p, float hours, Rng& rng);       // and does them good
    float opinionOf(int32_t place) const;
    std::string thought(float hour, bool wet) const;
    std::string doing(bool inside) const;
};

// Everything the city has to offer, sorted by what it is for.
struct Spots {
    std::vector<Spot> of[size_t(Want::Count)];
    const Spot* find(int32_t id) const;
    void gather(const BuildingRegistry& buildings, const Matches& matches, const MusicScene& music, float hour);
};

struct Outing { const Spot* place = nullptr; Want want = Want::Stroll; float score = 0.0f; };
Outing decide(const Mind& mind, const Spots& places, int32_t home, Coord here, CitizenRole role, float hour, bool wet, Rng& rng);
float hoursAt(Want w, const Mind& mind, float hour, Rng& rng);

} // namespace cityscape
