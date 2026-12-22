// ---------------------------------------------------------------------------
//  Who lives in each home, who they are to each other, and what they do.
//
//  A household is worked out from the building it lives in, so it is the same
//  every time anyone asks. People get older as the years go by, children grow
//  up and find work, and weddings and births are remembered.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <string>
#include <vector>

namespace cityscape {

struct Member {
    std::string first, job;             // job in words: "Nurse", "At school", "Retired"
    int age = 30, wage = 0;             // dollars a week
    bool child = false;
    int32_t work = -1;                  // the building they work in
};
struct Household {
    std::string surname; std::vector<Member> members; int income = 0;
    std::string nameOf(size_t i) const { return members[i].first + " " + surname; }
    // "Sam, partner" and so on, as seen by member `i`.
    std::string relation(size_t i, size_t other) const;
};

struct Families {
    struct Birth { int32_t home; float day; };
    int32_t weddings = 0, births = 0;
    std::vector<Birth> babies;                          // the last few dozen
    std::string news, detail; Vec3 place{};             // for one update

    static int homesIn(const BuildingInstance& b) { return b.occupants > 0 ? 1 + (b.occupants - 1) / 4 : 0; }
    Household at(const BuildingRegistry& buildings, int32_t home, int which, double day) const;
    void update(double day, float hours, int population, const BuildingRegistry& buildings);
    static std::string jobTitle(const BuildingDef& def, uint32_t pick, int& wage);
};

} // namespace cityscape
