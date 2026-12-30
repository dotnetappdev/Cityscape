// What the player has when they are living in the city rather than running it.
#pragma once
#include <cstdint>

namespace cityscape {

struct Life {
    uint32_t seed = 4711;                    // who you are: decides the face and the clothes
    int32_t  cash = 60, skill = 0, shifts = 0, outfit = 0;
    float    health = 100.0f, energy = 100.0f;
    int32_t  best[8] = {};                   // best score at each sport
    int32_t  home = -1, flat = 0;            // the building you live in, and which door in it
    uint32_t partner = 0; int32_t together = 0; float close = 0;     // who you are seeing, if they live with you, and how it is going
    int32_t  wear = 0, age = 25, sex = 0;    // what is on from the wardrobe; sex: 0 as the seed has it, 1 a man, 2 a woman
    float    relief = 85, clean = 85, fun = 70;                      // the rest of what a body needs, out of 100
    float    beard = 0;                      // how long since a shave
    int32_t  bank = 0, owed = 0, account = 0; float interest = 0;    // money put by, money borrowed, and whether there is an account
    int32_t  car = 0;                        // the one you own: 1 + its kind * 16 + which
    int      unshaven() const { return beard < 25 ? 0 : beard < 55 ? 1 : beard < 90 ? 2 : 3; }

    // As the day goes by.
    void pass(float dt) { beard = beard < 100 ? beard + dt * 0.06f : 100; interest += float(bank) * dt * 0.00003f; if (interest >= 1) { bank += int32_t(interest); interest -= float(int32_t(interest)); } relief = relief > dt * 0.16f ? relief - dt * 0.16f : 0; clean = clean > dt * 0.10f ? clean - dt * 0.10f : 0; fun = fun > dt * 0.12f ? fun - dt * 0.12f : 0; }
};

} // namespace cityscape
