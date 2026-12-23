// ---------------------------------------------------------------------------
//  Who lives in each home, who they are to each other, and how they get by.
//
//  A household starts out worked out from the building it lives in. From then on
//  it keeps its own books: wages come in once a month (a day you can watch),
//  the bills go out, and whatever life brings has to be dealt with by the
//  people it happens to, in the way that people like them would.
//
//  Children take after both parents, go to school, and leave with whatever they
//  learned there.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace cityscape {

// Two copies of everything, one from each parent. Which sex a child is comes
// down to the father.
struct Genes {
    enum { Skin = 0, Hair, Eyes, Build, Wits, Count };
    uint8_t copy[Count][2] = {}; bool male = false;
    static Genes from(uint32_t seed, bool male);
    static Genes child(const Genes& mother, const Genes& father, uint32_t seed);
    float tone() const { return float(copy[Skin][0] + copy[Skin][1]) / 510.0f; }     // skin is a blend
    int   hair() const { return copy[Hair][0] < copy[Hair][1] ? copy[Hair][0] : copy[Hair][1]; }     // darker wins: black, dark, brown, auburn, fair
    int   eyes() const { return copy[Eyes][0] < copy[Eyes][1] ? copy[Eyes][0] : copy[Eyes][1]; }     // brown, hazel, green, blue
    float wits() const { return float(copy[Wits][0] + copy[Wits][1]) / 510.0f; }
    static const char* hairName(int h); static const char* eyeName(int e);
};

enum class Bill : uint8_t { Rent = 0, Electricity, Gas, Water, Phone, Food, School, Count };
inline constexpr int kBills = int(Bill::Count);

// Things that happen, and what they did about it.
enum class Moment : uint8_t {
    None = 0, PaidUp, Saved, UsedSavings, Overtime, CutBack, AskedFamily, PaidLate, CutOff, Reconnected, Helped,
    LostJob, NewJob, Retrained, Promoted, TurnedDown, BoilerFixed, BoilerSelf, BoilerLeft, SawDoctor, WorkedIll, RestedIll,
    HomeworkHelp, Tutor, LeftToIt, HandedIn, KeptIt, NeighbourHelped, Expecting, Born, Wed, StartedSchool, MovedUp, ToUniversity, LeftSchool, Graduated, MovedOut, NoSchool, Holiday, Waiting, PaymentPlan, Died, FirstHome, Hungry, Count
};
struct Account {
    int32_t home = -1, which = 0; uint32_t seed = 0;        // the building's, so a new house means new people
    uint32_t turn = 0, gone = 0; float from = 0.0f;         // how many families before them, who has died (a bit each), and when they moved in
    int32_t work[2] = {-1, -1}, school = -1;                // a school picked for the children, or -1 for the nearest
    float savings = 0.0f, due = -1.0f, idle[2] = {-1.0f, -1.0f}, paidOn = -1.0f;    // the day a baby is due, or work might turn up
    float overtime = 0.0f, spent = 0.0f;
    uint8_t late[kBills] = {}, off = 0;                     // months behind, and what has been cut off (a bit each)
    int8_t  skill[2] = {}; uint8_t mood = 62; bool starred = false, wed = false, founded = false;
    Genes founder; uint32_t founderSeed = 0;                // somebody who grew up here, in a home of their own
    static constexpr int kDiary = 6;
    struct Note { Moment what = Moment::None; uint8_t who = 0; int32_t money = 0; float day = 0; } diary[kDiary];
    void note(Moment m, float day, int who = 0, int money = 0) { for (int i = kDiary - 1; i > 0; --i) diary[i] = diary[i - 1]; diary[0] = {m, uint8_t(who), money, day}; }
    int behind() const { int n = 0; for (uint8_t v : late) n += v; return n; }
};

struct Member {
    std::string first, job;             // job in words: "Nurse", "At primary school", "Retired"
    int age = 30, wage = 0, slot = 0;   // dollars a week; and which place in the household is theirs
    bool child = false, woman = false, expecting = false;
    int32_t work = -1;                  // the building they work or learn in
    float learned = 0.0f;               // 0 to 1, how school is going or went
    Genes genes;
};
struct Household {
    std::string surname; std::vector<Member> members; int income = 0;
    Genes mum, dad;                                         // whether or not both are still about
    bool known = false; Account books;                      // once the first month has gone by
    std::string nameOf(size_t i) const { return members[i].first + " " + surname; }
    // "Sam, partner" and so on, as seen by member `i`.
    std::string relation(size_t i, size_t other) const;
    // How careful, kind and bold they are as a family, 0 to 1.
    float careful = 0.5f, kind = 0.5f, bold = 0.5f;
};

struct Families {
    struct Birth { int32_t home = -1, which = 0; float day = 0.0f, learned = 0.0f; Genes genes; uint32_t seed = 0; };
    struct Conditions { int population = 0, age = 3, tax = 9; float winter = 0.0f; bool hospital = true; };
    // Everybody who has died, and where they lie. `place` is -1 until there is room.
    struct Grave { int32_t place = -1; int32_t age = 0; float day = 0.0f; std::string name; };
    static constexpr int kOldest = 110;
    std::vector<Grave> graves; int32_t deaths = 0;
    static int plots(const BuildingInstance& b);            // how many a graveyard has room for, or 0
    int buried(int32_t place) const; int waiting() const;
    int32_t weddings = 0, births = 0;
    std::vector<Birth> babies;                          // every child born here who still lives at home
    std::unordered_map<uint64_t, Account> books;
    Conditions now;
    std::string news, detail; Vec3 place{};             // for one update

    // The town at a glance, worked out as each month's bills go round.
    struct Tally { int homes = 0, behind = 0, cutOff = 0, expecting = 0, looking = 0, pupils = 0, unplaced = 0; double savings = 0; };
    Tally tally, counting;

    static uint64_t key(int32_t home, int which) { return (uint64_t(uint32_t(home)) << 16) | uint32_t(which & 0xFFFF); }
    static int homesIn(const BuildingInstance& b) { return b.occupants > 0 ? 1 + (b.occupants - 1) / 4 : 0; }
    Household at(const BuildingRegistry& buildings, int32_t home, int which, double day) const;
    void update(double day, float hours, const Conditions& c, const BuildingRegistry& buildings);
    static std::string jobTitle(const BuildingDef& def, uint32_t pick, int& wage);

    // What a month costs them, bill by bill.
    void bills(const Household& h, const BuildingInstance& b, int (&out)[kBills]) const;
    static int incoming(const Household& h, int age);       // a month, wages and pensions
    const char* billName(int bill) const;
    std::string say(const Account::Note& n, const Household& h) const;

    // What the mayor can do for them.
    bool canTry(const Household& h) const;
    void tryForBaby(int32_t home, int which, double day);
    int  owed(const Household& h, const BuildingInstance& b) const;
    void settle(int32_t home, int which, double day);
    void nextSchool(const BuildingRegistry& buildings, int32_t home, int which, double day);
    void star(int32_t home, int which);
    static const char* grade(float learned);

private:
    void vacate(Account& a, double day);
    std::vector<Birth> leaving_;                            // grown up, and looking for somewhere
    void bury(const BuildingRegistry& buildings);
    void month(const BuildingRegistry& buildings, const BuildingInstance& b, int which, double day);
    void tell(const Household& h, const BuildingInstance& b, const std::string& title, bool important);
    Account& open(const BuildingRegistry& buildings, int32_t home, int which, double day);
    std::vector<uint64_t> round_; size_t next_ = 0; float owing_ = 0.0f; double toldAt_ = -100.0;
};

} // namespace cityscape
