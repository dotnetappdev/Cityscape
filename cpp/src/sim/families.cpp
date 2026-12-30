#include "sim/construction.h"
#include "sim/families.h"
#include "world/region.h"
#include "sim/graveyard.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cityscape {
namespace {
uint32_t mix(uint32_t a, uint32_t b) { uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u; h ^= h >> 15; h *= 3266489917u; return h ^ (h >> 13); }
float part(uint32_t a, uint32_t b) { return float(mix(a, b) % 10000u) * 1e-4f; }
const char* kBoys[]  = {"Ben", "Dev", "Femi", "Hassan", "Jack", "Kofi", "Noah", "Rhys", "Tom", "Yusuf", "Aaron", "Callum", "Eli", "George", "Imran", "Leo", "Owen", "Ravi", "Sam", "Daniel", "Marcus", "Oscar", "Theo", "Luca", "Adam"};
const char* kGirls[] = {"Amira", "Carys", "Ella", "Grace", "Isla", "Lucy", "Mei", "Olive", "Priya", "Sofia", "Bea", "Dina", "Freya", "Holly", "Jess", "Kasia", "Maya", "Nia", "Poppy", "Tara", "Zoe", "Alice", "Ruby", "Leila", "Hannah"};
const char* kLast[]  = {"Ahmed", "Baker", "Chen", "Davies", "Evans", "Fraser", "Green", "Hughes", "Iqbal", "Jones", "Khan", "Lewis", "Murphy", "Novak", "Okafor", "Patel", "Reid", "Singh", "Taylor", "Walker",
                        "Adeyemi", "Bell", "Costa", "Doyle", "Ellis", "Ferreira", "Gallagher", "Hill", "Ivanov", "Kowalski"};
std::string nameFor(uint32_t seed, bool male) { return male ? kBoys[seed % std::size(kBoys)] : kGirls[seed % std::size(kGirls)]; }

// Every day you watch is a month, and twelve of them make a year, for everyone.
int grown(float start, double days) { return int(double(start) + days / 288.0); }
constexpr float kNineMonths = 216.0f;
uint32_t seedOf(const BuildingInstance& b, int which, uint32_t turn) { return mix(uint32_t(b.seed) ^ uint32_t(b.id) * 97u ^ turn * 7001u, uint32_t(which)); }
// The chance somebody of this age dies in a year: next to nothing for the young,
// one in thirty at eighty, one in four at a hundred. Nobody sees 111.
float mortality(int age) { return age < 18 ? 0.0f : age >= Families::kOldest ? 12.0f : 0.00022f * std::exp(0.1f * float(age - 30)); }
constexpr int kLeavesHome = 23;
bool isSchool(const BuildingInstance& b) { return b.def && b.isComplete() && b.def->service == ServiceKind::Education && b.def->id != "library"; }
// Which sort of school somebody of this age goes to.
bool suits(const BuildingInstance& b, int age) {
    const std::string& id = b.def->id;
    if (id == "university") return age >= 18; if (id == "school_high") return age >= 11 && age < 18; if (id == "school_primary") return age >= 5 && age < 11;
    return age >= 5 && age < 18;
}
int32_t schoolFor(const BuildingRegistry& all, const BuildingInstance& home, int age, int32_t chosen) {
    const auto& list = all.buildings();
    if (chosen >= 0 && size_t(chosen) < list.size() && isSchool(list[size_t(chosen)]) && suits(list[size_t(chosen)], age)) return chosen;
    int32_t best = -1; float near = 90.0f;
    for (const BuildingInstance& b : list) if (isSchool(b) && suits(b, age)) { const float d = (b.worldCentre - home.worldCentre).length(); if (d < near) { near = d; best = b.id; } }
    return best;
}
}

Genes Genes::from(uint32_t seed, bool male) {
    Genes g; g.male = male; const float tone = region::tone(part(seed, 1));
    for (int k = 0; k < 2; ++k) {
        g.copy[Skin][k] = uint8_t(clampf(tone + (part(seed, 2 + uint32_t(k)) - 0.5f) * 0.10f, 0.0f, 1.0f) * 255.0f);
        const float r = part(seed, 10 + uint32_t(k)), e = part(seed, 14 + uint32_t(k));
        g.copy[Hair][k] = uint8_t(tone > 0.5f ? (r < 0.8f ? 0 : 1) : r < 0.12f ? 0 : r < 0.34f ? 1 : r < 0.60f ? 2 : r < 0.72f ? 3 : 4);
        g.copy[Eyes][k] = uint8_t(tone > 0.5f ? (e < 0.9f ? 0 : 1) : e < 0.34f ? 0 : e < 0.5f ? 1 : e < 0.66f ? 2 : 3);
        g.copy[Build][k] = uint8_t(mix(seed, 20 + uint32_t(k)) & 255u); g.copy[Wits][k] = uint8_t(clampf(0.5f + (part(seed, 24 + uint32_t(k)) + part(seed, 28 + uint32_t(k)) - 1.0f) * 0.6f, 0.0f, 1.0f) * 255.0f);
    }
    return g;
}
Genes Genes::child(const Genes& mother, const Genes& father, uint32_t seed) {
    Genes g; for (int i = 0; i < Count; ++i) { g.copy[i][0] = mother.copy[i][mix(seed, uint32_t(i)) & 1u]; g.copy[i][1] = father.copy[i][mix(seed, 40u + uint32_t(i)) & 1u]; }
    g.male = mix(seed, 99) & 4u; return g;
}
const char* Genes::hairName(int h) { static const char* n[] = {"black", "dark brown", "brown", "auburn", "fair"}; return n[std::clamp(h, 0, 4)]; }
const char* Genes::eyeName(int e) { static const char* n[] = {"brown", "hazel", "green", "blue"}; return n[std::clamp(e, 0, 3)]; }

std::string Families::jobTitle(const BuildingDef& d, uint32_t pick, int& wage) {
    struct Job { const char* title; int wage; };
    const auto one = [&](std::initializer_list<Job> jobs) { const Job& j = *(jobs.begin() + pick % jobs.size()); wage = j.wage + int(pick / 7u % 9u) * 10; return std::string(j.title); };
    const std::string& id = d.id;
    const auto has = [&](const char* s) { return id.find(s) != std::string::npos; };
    if (has("space"))    return one({{"Rocket engineer", 1450}, {"Flight controller", 1300}, {"Welder", 820}, {"Astronomer", 1100}});
    if (has("airport") || has("control_tower") || has("hangar") || has("runway")) return one({{"Pilot", 1600}, {"Baggage handler", 520}, {"Cabin crew", 640}, {"Aircraft engineer", 1050}, {"Air traffic controller", 1400}});
    if (id == "mini_golf") return one({{"Greenkeeper", 460}, {"Ticket seller", 400}, {"Ice cream seller", 390}}); if (id == "bowling") return one({{"Lane attendant", 420}, {"Pinsetter mechanic", 640}, {"Cook", 460}}); if (id == "cinema" || id == "multiplex" || id == "drive_in") return one({{"Projectionist", 610}, {"Usher", 410}, {"Popcorn seller", 400}});
    if (id == "arcade") return one({{"Change desk", 410}, {"Games mechanic", 620}}); if (has("amusement") || id == "funfair" || id == "thrill_park") return one({{"Ride operator", 460}, {"Ticket seller", 430}, {"Mechanic", 690}});
    if (id == "stadium" || has("ball") || has("ice_rink") || has("sports")) return one({{"Groundskeeper", 510}, {"Coach", 880}, {"Physio", 790}, {"Steward", 430}});
    if (has("train") || has("bus") || has("ferry")) return one({{"Driver", 720}, {"Conductor", 560}, {"Mechanic", 690}});
    if (has("concert") || has("bandstand")) return one({{"Sound engineer", 760}, {"Promoter", 820}, {"Lighting technician", 700}});
    if (has("town_hall") || has("city_hall")) return one({{"Planner", 840}, {"Clerk", 560}, {"Accountant", 910}});
    switch (d.service) {
        case ServiceKind::Police:    return one({{"Police officer", 820}, {"Detective", 1040}, {"Call handler", 540}});
        case ServiceKind::Fire:      return one({{"Firefighter", 800}, {"Watch manager", 980}});
        case ServiceKind::Health:    return one({{"Nurse", 780}, {"Doctor", 1500}, {"Paramedic", 760}, {"Porter", 490}, {"Surgeon", 2100}});
        case ServiceKind::Education: return one({{"Teacher", 810}, {"Teaching assistant", 480}, {"Caretaker", 500}, {"Head teacher", 1300}});
        case ServiceKind::Faith:     return one({{"Minister", 600}, {"Organist", 380}});
        default: break;
    }
    if (d.growsIn == ZoneType::CommercialLow || d.growsIn == ZoneType::CommercialHigh || d.archetype == BuildingArchetype::Shop || d.archetype == BuildingArchetype::BigBox)
        return has("bakery") ? one({{"Baker", 540}, {"Shop assistant", 430}}) : has("cafe") || has("restaurant") || has("pub") ? one({{"Chef", 640}, {"Waiter", 420}, {"Barista", 430}}) : one({{"Shop assistant", 430}, {"Shop manager", 720}, {"Butcher", 560}, {"Hairdresser", 480}, {"Florist", 460}, {"Cashier", 420}});
    if (d.growsIn == ZoneType::Office || d.archetype == BuildingArchetype::OfficeBlock || d.archetype == BuildingArchetype::Tower) return one({{"Accountant", 940}, {"Software developer", 1250}, {"Solicitor", 1400}, {"Office manager", 780}, {"Designer", 860}, {"Receptionist", 480}});
    if (d.category == BuildCategory::Farming) return one({{"Farmer", 620}, {"Farmhand", 470}, {"Vet", 1050}});
    if (d.category == BuildCategory::Power || d.category == BuildCategory::WaterWorks) return one({{"Electrician", 860}, {"Plant operator", 790}, {"Engineer", 1060}});
    if (d.category == BuildCategory::Industry || d.growsIn == ZoneType::Industrial) return one({{"Machinist", 660}, {"Fork-lift driver", 560}, {"Factory hand", 510}, {"Supervisor", 840}, {"Welder", 740}});
    return one({{"Clerk", 520}, {"Cleaner", 400}, {"Manager", 860}});
}

std::string Household::relation(size_t i, size_t o) const {
    const Member &me = members[i], &them = members[o]; const auto parent = [](const Member& m) { return m.woman ? "mother" : "father"; };
    const bool meKid = me.slot >= 4 && me.slot != 9, themKid = them.slot >= 4 && them.slot != 9;
    if (themKid && meKid) return them.woman ? "sister" : "brother";
    if (themKid) return them.age == 0 ? "the baby" : std::string(me.slot == 9 ? "grand" : "") + (them.woman ? "daughter, " : "son, ") + std::to_string(them.age);
    if (them.slot == 9) return meKid ? (them.woman ? "grandmother" : "grandfather") : parent(them);
    if (meKid) return parent(them);
    if (me.slot == 9) return them.woman ? "daughter" : "son";
    return them.woman ? "wife" : "husband";
}

Household Families::at(const BuildingRegistry& buildings, int32_t home, int which, double day) const {
    Household h; const auto& all = buildings.buildings();
    if (home < 0 || size_t(home) >= all.size() || !all[size_t(home)].def) return h;
    const BuildingInstance& b = all[size_t(home)];
    if (const auto it = books.find(key(home, which)); it != books.end() && it->second.seed == uint32_t(b.seed)) { h.books = it->second; h.known = true; }
    h.books.home = home; h.books.which = which;
    const Account& a = h.books; const uint32_t s = seedOf(b, which, a.turn); const double here = h.known ? std::max(0.0, day - double(a.from)) : 0.0; const int years = int(here / 288.0);
    h.surname = kLast[mix(s, 1) % std::size(kLast)]; h.careful = part(s, 70); h.kind = part(s, 71); h.bold = part(s, 72);
    // Couples with children, couples, people on their own, and grandparents.
    const uint32_t kind = mix(s, 2) % 100u;
    const bool fresh = a.turn > 0;                          // moved in since: people starting out
    const int elder = kind >= 92 && !fresh ? 1 : 0, base = fresh ? 23 + int(mix(s, 3) % (a.founded ? 2u : 12u)) : kind >= 62 && kind < 74 ? 66 + int(mix(s, 3) % 14u) : 24 + int(mix(s, 3) % 26u), adults = (kind < 74 && !a.founded) || a.wed ? 2 : 1;
    const int kids = fresh ? (a.founded || kind >= 74 || base < 27 ? 0 : int(mix(s, 4) % 2u)) : base > 60 || (kind >= 74 && !(kind >= 84 && kind < 92)) ? 0 : kind >= 84 ? 1 : int(mix(s, 4) % 4u);
    const auto employ = [&](Member& m, uint32_t k) {
        if (m.age > 66) { m.job = "Retired"; return; }
        const bool booked = h.known && k < 2;
        if (booked) { if (a.idle[k] >= 0.0f) { m.job = "Looking for work"; return; } m.work = a.work[k]; if (m.work < 0 || size_t(m.work) >= all.size() || !all[size_t(m.work)].def || all[size_t(m.work)].staffedJobs <= 0) { m.work = -1; m.job = "Looking for work"; return; } }
        else {
            if (mix(s, 40 + k) % 100u < 7u) { m.job = "Looking for work"; return; }
            // The nearest of a handful of places that have a vacancy.
            float best = 1e9f;
            for (uint32_t t = 0; t < 14u; ++t) { const BuildingInstance& w = all[mix(s, 100 + k * 16 + t) % all.size()]; if (!w.def || w.staffedJobs <= 0 || !w.frontDoor.valid()) continue; const float d = (w.worldCentre - b.worldCentre).length() / (1.0f + float(w.staffedJobs) * 0.02f); if (d < best) { best = d; m.work = w.id; } }
            if (m.work < 0) { m.job = "Looking for work"; return; }
        }
        if (const BuildingInstance& w = all[size_t(m.work)]; !w.isComplete()) m.job = construction::trade(mix(s, 60 + k), buildings.age, m.wage); else m.job = jobTitle(*w.def, mix(s, 60 + k), m.wage);
        if (booked) m.wage += m.wage * a.skill[k] * 6 / 100;
        if (m.expecting && a.due - float(day) < 24.0f) m.job += ", on leave";
        h.income += m.wage;
    };
    const auto learn = [&](Member& m, float learned) {
        m.child = m.age < 18; m.learned = learned;
        if (m.age < 5) { m.job = m.age == 0 ? "A new baby" : m.age < 3 ? "Learning to walk and talk" : "Too young for school"; return true; }
        if (m.child || (m.age < 21 && learned > 0.62f)) {
            m.work = schoolFor(buildings, b, m.age, a.school);
            if (m.work >= 0) { m.job = m.age >= 18 ? "At university" : now.age < 2 ? "Taught by the elders" : m.age < 11 ? "At primary school" : "At high school"; return true; }
            if (m.child) { m.job = now.age < 2 ? "Helping at home" : "No school to go to"; return true; }
        }
        return false;
    };
    const bool manFirst = mix(s, 8) & 1u;
    for (int i = 0; i < adults; ++i) {
        Member m; m.slot = i; m.woman = (i == 0) != manFirst; m.genes = Genes::from(mix(s, 30u + uint32_t(i)), !m.woman); m.first = nameFor(mix(s, 20u + uint32_t(i)), !m.woman);
        if (a.founded) { if (i == 0) { m.genes = a.founder; m.woman = !a.founder.male; m.first = nameFor(a.founderSeed, a.founder.male); } else { m.woman = a.founder.male; m.genes = Genes::from(mix(s, 30u + uint32_t(i)), !m.woman); m.first = nameFor(mix(s, 20u + uint32_t(i)), !m.woman); } }
        m.age = base + years + (i ? int(mix(s, 5) % 7u) - 3 : 0); m.expecting = m.woman && a.due >= 0.0f; m.learned = clampf(0.25f + m.genes.wits() * 0.7f, 0.0f, 1.0f); employ(m, uint32_t(i)); h.members.push_back(std::move(m));
    }
    // The children take after both parents, whether or not both are still about.
    h.mum = h.members[0].woman ? h.members[0].genes : adults > 1 ? h.members[1].genes : Genes::from(mix(s, 31), false); h.dad = !h.members[0].woman ? h.members[0].genes : adults > 1 ? h.members[1].genes : Genes::from(mix(s, 31), true);
    for (int i = 0; i < kids; ++i) {
        Member m; m.slot = 4 + i; const uint32_t me = mix(s, 50u + uint32_t(i)); m.genes = Genes::child(h.mum, h.dad, me); m.woman = !m.genes.male; m.first = nameFor(mix(me, 1), m.genes.male);
        m.age = grown(float(int(mix(s, 6 + uint32_t(i)) % uint32_t(std::clamp(base - 21, 2, 17)))), here);
        if (m.age > kLeavesHome) continue;                       // grown up and gone
        if (!learn(m, clampf(m.genes.wits() * 0.6f + part(me, 2) * 0.45f, 0.0f, 1.0f))) employ(m, uint32_t(4 + i));
        h.members.push_back(std::move(m));
    }
    if (elder) { Member m; m.slot = 9; m.woman = mix(s, 9) & 1u; m.genes = m.woman ? Genes::child(Genes::from(mix(s, 90), false), h.mum, mix(s, 91)) : Genes::child(h.dad, Genes::from(mix(s, 90), true), mix(s, 91)); m.genes.male = !m.woman; m.first = nameFor(mix(s, 29), !m.woman); m.age = std::max(67, base + 27 + years); m.job = "Retired"; h.members.push_back(std::move(m)); }
    int slot = 12;
    for (const Birth& n : babies) if (n.home == home && n.which == which) {
        Member m; m.slot = slot++; m.genes = n.genes; m.woman = !n.genes.male; m.first = nameFor(n.seed, n.genes.male); m.age = grown(0.0f, day - double(n.day));
        const float years = clampf(float(day - double(n.day)) / 288.0f - 5.0f, 0.5f, 13.0f); if (!learn(m, clampf(n.learned * 13.0f / years, 0.0f, 1.0f))) employ(m, uint32_t(m.slot)); h.members.push_back(std::move(m));
    }
    // No two in a house with the same name.
    for (size_t i = 1; i < h.members.size(); ++i) for (uint32_t t = 1; t < 9u && std::any_of(h.members.begin(), h.members.begin() + long(i), [&](const Member& o) { return o.first == h.members[i].first; }); ++t) h.members[i].first = nameFor(mix(s, 800u + uint32_t(h.members[i].slot) * 9u + t), !h.members[i].woman);
    if (a.gone) {
        for (const Member& m : h.members) if (m.slot < 12 && (a.gone >> m.slot & 1u)) h.income -= m.wage;
        h.members.erase(std::remove_if(h.members.begin(), h.members.end(), [&](const Member& m) { return m.slot < 12 && (a.gone >> m.slot & 1u); }), h.members.end());
    }
    return h;
}

// --- money ---------------------------------------------------------------------------

const char* Families::billName(int bill) const {
    static const char* modern[] = {"Rent", "Electricity", "Gas", "Water", "Phone and internet", "Food", "School things"};
    if (now.age < 2 && bill == int(Bill::Gas)) return "Firewood";
    if (now.age == 2 && bill == int(Bill::Phone)) return "Telephone";
    return modern[std::clamp(bill, 0, kBills - 1)];
}
int Families::incoming(const Household& h, int age) {
    float week = float(h.income); int pension = 0, young = 0; for (const Member& m : h.members) { pension += m.job == "Retired"; young += m.child; }
    static const float worth[] = {0.40f, 0.62f, 0.90f, 1.0f, 1.0f}; const float k = worth[std::clamp(age, 0, 4)];
    // Overtime runs for the month they chose to do it.
    float month = (week * 4.33f + 960.0f * float(pension) + 90.0f * float(young)) * k + h.books.overtime;
    if (h.income == 0 && pension == 0) month += 640.0f * k;       // what the city gives people with nothing
    return int(month);
}
void Families::bills(const Household& h, const BuildingInstance& b, int (&out)[kBills]) const {
    static const float worth[] = {0.40f, 0.62f, 0.90f, 1.0f, 1.0f}; const float k = worth[std::clamp(now.age, 0, 4)], n = float(h.members.size()), cold = now.winter;
    int pupils = 0, tots = 0, busy = 0; for (const Member& m : h.members) { pupils += m.child && m.age >= 5 && m.work >= 0; tots += m.age < 5; busy += m.wage > 0; }
    const float rent = 470.0f + 130.0f * n + float(h.income) * 4.33f * (0.33f + float(now.tax) * 0.01f);
    const auto put = [&](Bill w, float v) { out[int(w)] = int(v * k + 0.5f); };
    put(Bill::Rent, rent); put(Bill::Food, 225.0f * n); put(Bill::School, 34.0f * float(pupils) + (busy > 1 ? 210.0f * float(tots) : 0.0f));
    put(Bill::Electricity, now.age < 2 || !b.hasPower ? 0.0f : (46.0f + 15.0f * n) * (0.9f + 0.35f * cold) * (now.age > 3 ? 1.6f : 1.0f));
    put(Bill::Gas, now.age > 3 ? 0.0f : (24.0f + 9.0f * n) * (0.5f + 2.1f * cold));          // heating; by the Space Age it is all electric
    put(Bill::Water, now.age < 2 || !b.hasWater ? 0.0f : 21.0f + 10.0f * n);
    put(Bill::Phone, now.age < 2 ? 0.0f : now.age == 2 ? 18.0f : 48.0f);
    for (int i : {int(Bill::Electricity), int(Bill::Gas), int(Bill::Phone)}) if (h.books.off & (1 << i)) out[i] = 0;
}
int Families::owed(const Household& h, const BuildingInstance& b) const {
    int due[kBills]; Household on = h; on.books.off = 0; bills(on, b, due); int sum = 0; for (int i = 0; i < kBills; ++i) sum += due[i] * int(h.books.late[i]); return sum;
}
const char* Families::grade(float l) { return l > 0.82f ? "A" : l > 0.64f ? "B" : l > 0.46f ? "C" : l > 0.28f ? "D" : "E"; }

Account& Families::open(const BuildingRegistry& buildings, int32_t home, int which, double day) {
    const BuildingInstance& b = buildings.buildings()[size_t(home)]; Account& a = books[key(home, which)];
    if (a.home == home && a.seed == uint32_t(b.seed)) return a;
    // New people. The books start from what they arrived with.
    a = {}; books.erase(key(home, which)); const Household h = at(buildings, home, which, day);
    Account n; n.home = home; n.which = which; n.seed = uint32_t(b.seed);
    n.from = float(day); const uint32_t s = seedOf(b, which, 0);
    n.savings = float(int((200.0f + 5200.0f * h.careful * h.careful) * (0.5f + part(s, 73)))); n.mood = uint8_t(50 + mix(s, 74) % 30u);
    for (const Member& m : h.members) if (m.slot < 2) { n.work[m.slot] = m.work; if (m.work < 0 && m.job != "Retired") n.idle[m.slot] = float(day); n.skill[m.slot] = int8_t(m.genes.wits() * 3.0f); }
    // Life was already going on when we got here.
    if (canTry(h) && part(s, 75) < 0.16f) n.due = float(day) + 5.0f + part(s, 76) * 205.0f;
    return books[key(home, which)] = n;
}

void Families::tell(const Household& h, const BuildingInstance& b, const std::string& title, bool important) {
    (void)important; news = title; detail = "The " + h.surname + " family"; place = b.worldCentre;
}

// A month in the life of one household: pay day, the bills, and whatever else.
void Families::month(const BuildingRegistry& buildings, const BuildingInstance& b, int which, double day) {
    Account& a = open(buildings, b.id, which, day); Household h = at(buildings, b.id, which, day);
    if (std::none_of(h.members.begin(), h.members.end(), [](const Member& m) { return m.age >= 18; })) { vacate(a, day); return; }
    const float today = float(day); const uint32_t roll = mix(mix(uint32_t(b.id) * 7919u + uint32_t(which), uint32_t(day / 24.0)), a.seed);
    const auto chance = [&](uint32_t k, float p) { return part(roll, k) < p; };
    const auto mood = [&](int by) { a.mood = uint8_t(std::clamp(int(a.mood) + by, 5, 98)); };
    int adults = 0, working = 0, pupils = 0; bool elderly = false; for (const Member& m : h.members) { adults += m.slot < 2; working += m.wage > 0; pupils += m.child && m.age >= 5; elderly |= m.slot == 9; }

    // --- the end of a life ---
    for (const Member& m : h.members) {
        const float risk = mortality(m.age) / 12.0f * (now.hospital ? 1.0f : 1.6f) * (m.slot == 9 && !h.known ? 0.0f : 1.0f);
        if (!chance(uint32_t(80 + m.slot), risk) || m.slot >= 12) continue;
        a.gone |= 1u << m.slot; ++deaths; graves.push_back({-1, m.age, today, m.first + " " + h.surname}); a.note(Moment::Died, today, m.slot, m.age); mood(-24);
        if (m.expecting) a.due = -1.0f;
        if (a.starred || m.age >= 100 || day - toldAt_ > 14.0) { toldAt_ = day; news = m.first + " " + h.surname + " has died, aged " + std::to_string(m.age); detail = "They will be missed"; place = b.worldCentre; }
        if (std::none_of(h.members.begin(), h.members.end(), [&](const Member& o) { return o.age >= 18 && !(o.slot < 12 && (a.gone >> o.slot & 1u)); })) {
            // Nobody grown up is left. Any children go to relations, and somebody new moves in.
            vacate(a, day); return;
        }
        break;
    }
    if (a.gone) { h = at(buildings, b.id, which, day); if (h.members.empty()) return; adults = 0; for (const Member& m : h.members) adults += m.slot < 2; }

    // Some give up a big house when the children have gone, or move for work.
    { bool old = true, kids = false; for (const Member& m : h.members) { old &= m.age > 66; kids |= m.child; }
      if (!a.starred && a.due < 0.0f && chance(90, old ? 0.0050f : kids ? 0.0004f : 0.0014f)) { vacate(a, day); return; } }

    // --- work: what they do about losing it, finding it, and being offered more ---
    for (const Member& m : h.members) {
        if (m.slot > 1 || m.job == "Retired") continue; const int k = m.slot; const float able = 0.35f + m.genes.wits() * 0.35f + float(a.skill[k]) * 0.05f;
        if (m.work < 0) {
            if (a.idle[k] < 0.0f) { a.idle[k] = today; a.work[k] = -1; a.note(Moment::LostJob, today, k); mood(-14); continue; }        // the place closed
            const float waited = today - a.idle[k];
            if (chance(uint32_t(10 + k), able * 0.30f + std::min(0.3f, waited * 0.0015f))) {
                float best = 1e9f; int32_t found = -1; const auto& all = buildings.buildings();
                for (uint32_t t = 0; t < 18u; ++t) { const BuildingInstance& w = all[mix(roll, 200u + uint32_t(k) * 20u + t) % all.size()]; if (!w.def || w.staffedJobs <= 0 || !w.frontDoor.valid()) continue; const float d = (w.worldCentre - b.worldCentre).length(); if (d < best) { best = d; found = w.id; } }
                if (found >= 0) { a.work[k] = found; a.idle[k] = -1.0f; a.note(Moment::NewJob, today, k); mood(12); }
            } else if (waited > 70.0f && a.skill[k] < 6 && h.bold + h.careful > 0.9f) { ++a.skill[k]; a.idle[k] = today - 30.0f; a.note(Moment::Retrained, today, k); mood(4); }
        } else if (chance(uint32_t(14 + k), 0.0125f - m.genes.wits() * 0.005f)) { a.idle[k] = today; a.work[k] = -1; a.note(Moment::LostJob, today, k); mood(-16); }
        else if (a.skill[k] < 9 && chance(uint32_t(16 + k), 0.004f + m.genes.wits() * 0.010f)) {
            // More money for longer hours. Worth it, or not?
            const float want = 0.35f + 0.4f * h.bold + (a.behind() ? 0.5f : 0.0f) - (pupils ? 0.25f * h.kind : 0.0f) - float(a.mood < 35) * 0.2f;
            if (want > 0.45f) { ++a.skill[k]; a.note(Moment::Promoted, today, k); mood(5); } else { a.note(Moment::TurnedDown, today, k); mood(3); }
        }
    }

    // --- the bills ---
    h = at(buildings, b.id, which, day);
    int due[kBills]; bills(h, b, due); const int in = incoming(h, now.age); a.overtime = 0.0f; int all = 0; for (int v : due) all += v;
    a.savings += float(in);
    if (a.savings < float(all)) {
        // Short this month. What would people like these do?
        const float gap = float(all) - a.savings; const bool can = working > 0;
        struct Way { Moment what; float score, brings; } ways[] = {
            {Moment::Overtime,    can ? 0.55f + 0.35f * h.careful - (pupils ? 0.15f * h.kind : 0.0f) : -1.0f, 0.30f * float(h.income) * 4.33f / float(std::max(1, working))},
            {Moment::CutBack,     0.45f + 0.45f * h.careful, float(due[int(Bill::Food)]) * 0.35f + float(due[int(Bill::Phone)])},
            {Moment::AskedFamily, 0.30f + 0.35f * h.kind + (elderly ? 0.2f : 0.0f) - (a.diary[0].what == Moment::AskedFamily ? 0.6f : 0.0f), std::min(gap, 420.0f)},
            {Moment::PaidLate,    0.55f - 0.45f * h.careful, 0.0f}};
        const Way* best = &ways[3]; for (const Way& w : ways) if (w.score * (w.brings >= gap ? 1.25f : 1.0f) + part(roll, 30u + uint32_t(w.what)) * 0.15f > best->score * (best->brings >= gap ? 1.25f : 1.0f)) best = &w;
        a.savings += best->brings; a.note(best->what, today, 0, int(best->what == Moment::PaidLate ? gap : best->brings)); mood(best->what == Moment::PaidLate ? -3 : -6);
    }
    // Careful people keep the roof on and the lights lit; others put it off.
    const Bill sensible[] = {Bill::Food, Bill::Rent, Bill::Electricity, Bill::Gas, Bill::Water, Bill::School, Bill::Phone}, careless[] = {Bill::Food, Bill::Phone, Bill::Rent, Bill::School, Bill::Water, Bill::Gas, Bill::Electricity};
    bool allPaid = true; const bool forgets = h.careful < 0.22f && chance(33, 0.05f);
    for (int i = 0; i < kBills; ++i) {
        const int w = int((h.careful > 0.35f ? sensible : careless)[i]); if (!due[w]) continue;
        if (a.savings >= float(due[w]) && !(forgets && (w == int(Bill::Electricity) || w == int(Bill::Water)))) a.savings -= float(due[w]);
        else if (w == int(Bill::Food)) { a.savings = 0; mood(-9); a.note(Moment::Hungry, today); allPaid = false; }      // nobody sells food on credit
        else { a.late[w] = uint8_t(std::min(9, a.late[w] + 1)); allPaid = false; if (forgets) a.note(Moment::PaidLate, today, 0, due[w]); }
    }
    // Then what they owe from before, a month at a time.
    Household on = h; on.books.off = 0; int full[kBills]; bills(on, b, full);
    for (int w = 0; w < kBills; ++w) while (a.late[w] && a.savings > float(full[w]) * 1.4f) { a.savings -= float(full[w]); --a.late[w]; }
    for (int w : {int(Bill::Electricity), int(Bill::Gas), int(Bill::Phone)}) {
        const uint8_t bit = uint8_t(1 << w);
        if (!(a.off & bit) && a.late[w] >= 3) { a.off |= bit; a.note(Moment::CutOff, today, w); mood(-12); if (a.starred) tell(h, b, std::string(billName(w)) + " cut off at number " + std::to_string(which + 1), true); }
        else if ((a.off & bit) && a.late[w] == 0) { a.off &= uint8_t(~bit); a.note(Moment::Reconnected, today, w); mood(9); }
    }
    if (a.late[int(Bill::Rent)] >= 4) { a.late[int(Bill::Rent)] = 2; a.note(Moment::PaymentPlan, today); }

    // --- what is left over ---
    if (allPaid && !a.behind()) {
        const float spare = a.savings - float(all) * 0.5f;
        if (spare > 0.0f) { const float spend = spare * lerpf(1.0f, 0.42f, h.careful); a.savings -= spend; a.spent = spend; mood(a.mood < 62 ? 2 : 0); }
        if (a.savings > 4200.0f && chance(35, 0.02f + 0.03f * h.bold)) { a.savings -= 1300.0f; a.note(Moment::Holiday, today); mood(14); }
    } else mood(-4);

    // --- life happens, and they deal with it ---
    const uint32_t event = mix(roll, 40) % 1000u;
    if (a.mood > 66 && chance(36, 0.35f)) mood(-1);            // people get used to things
    if (event < 20) {                                           // the boiler, or the roof
        const float skilled = h.bold * 0.5f + h.members[0].genes.wits() * 0.5f;
        if (skilled > 0.62f) { a.savings -= 60.0f; a.note(Moment::BoilerSelf, today, 0, 60); mood(3); }
        else if (a.savings > 520.0f) { a.savings -= 380.0f; a.note(Moment::BoilerFixed, today, 0, 380); mood(-2); }
        else { a.note(Moment::BoilerLeft, today); mood(-9); }
    } else if (event < 48) {                                    // somebody is poorly
        const int who = int(mix(roll, 41) % h.members.size()); const bool worker = h.members[size_t(who)].wage > 0; const float pay = float(h.members[size_t(who)].wage) * 1.1f;
        if (worker && (a.savings < pay || h.careful < 0.25f)) { a.note(Moment::WorkedIll, today, who); mood(-8); } else if (h.careful + part(roll, 42) * 0.4f > 0.6f) { if (worker) a.savings -= pay * 0.4f; a.note(Moment::SawDoctor, today, who); mood(-1); } else { if (worker) a.savings -= pay; a.note(Moment::RestedIll, today, who, int(worker ? pay : 0)); mood(-3); }
    } else if (event < 52) { if (h.kind * 0.7f + h.careful * 0.3f > 0.34f) { a.note(Moment::HandedIn, today, 0, 85); mood(4); } else { a.savings += 85.0f; a.note(Moment::KeptIt, today, 0, 85); mood(-2); } }
    else if (event < 66 && h.kind > 0.5f) { a.note(Moment::NeighbourHelped, today); mood(6); }

    // --- the children ---
    int slot = 12; bool eased = false;
    for (Birth& n : babies) {
        if (n.home != b.id || n.which != which) continue; const int me = slot++; const int age = grown(0.0f, day - double(n.day)), was = grown(0.0f, std::max(0.0, day - 24.0 - double(n.day)));
        size_t i = 0; while (i < h.members.size() && h.members[i].slot != me) ++i; if (i == h.members.size()) continue; const Member& kid = h.members[i];
        if (kid.work >= 0 && kid.child) {
            // Nature, a quiet home, and somebody to help with it.
            float gain = (0.022f + 0.050f * kid.genes.wits() + 0.012f * float(a.mood) * 0.01f) / 12.0f;
            if (!eased && n.learned < 0.055f * float(age - 5) && chance(uint32_t(50 + me), 0.12f)) {
                eased = true; if (h.kind + float(working < adults) * 0.3f > 0.55f) { gain += 0.012f; a.note(Moment::HomeworkHelp, today, me); mood(2); } else if (a.savings > 900.0f) { gain += 0.016f; a.savings -= 120.0f; a.note(Moment::Tutor, today, me, 120); } else a.note(Moment::LeftToIt, today, me);
            }
            n.learned = std::min(1.0f, n.learned + gain);
        }
        if (was == age) continue;
        if (age == 5) a.note(kid.work >= 0 ? Moment::StartedSchool : Moment::NoSchool, today, me); else if (age == 11 && kid.work >= 0) a.note(Moment::MovedUp, today, me);
        else if (age == 18) a.note(kid.job == "At university" ? Moment::ToUniversity : Moment::LeftSchool, today, me); else if (age == 21 && n.learned > 0.62f) a.note(Moment::Graduated, today, me);
        if (a.starred && age == 5) tell(h, b, h.nameOf(i) + (kid.work >= 0 ? " starts school" : " has no school to go to"), true);
        if (age > kLeavesHome) { a.note(Moment::MovedOut, today, me); if (leaving_.size() < 60) leaving_.push_back(n); n.home = -1; }
    }

    // --- love, and babies ---
    if (a.due >= 0.0f && std::none_of(h.members.begin(), h.members.end(), [](const Member& m) { return m.slot < 2 && m.woman; })) a.due = -1.0f;
    if (a.due >= 0.0f && today >= a.due) {
        Birth n; n.home = b.id; n.which = which; n.day = today; n.seed = mix(roll, 60); n.genes = Genes::child(h.mum, h.dad, n.seed);
        babies.push_back(n); ++births; a.due = -1.0f; a.note(Moment::Born, today, slot); mood(18); a.savings -= std::min(a.savings, 260.0f);
        if (a.starred || day - toldAt_ > 5.0) { toldAt_ = day; const Household with = at(buildings, b.id, which, day); news = "Baby " + with.members.back().first + " is born"; detail = std::string("A ") + (n.genes.male ? "boy" : "girl") + " for " + h.members[0].first + (adults > 1 ? " and " + h.members[1].first : std::string()) + " " + h.surname; place = b.worldCentre; }
    } else if (a.due < 0.0f && canTry(h)) {
        int young = 0, little = 0; for (const Member& m : h.members) { young += m.slot >= 4 && m.slot != 9; little += m.age < 2; }
        // They weigh it up: can we afford it, have we room, are we happy?
        const float ready = 0.16f - 0.05f * float(young) - 0.09f * float(little) + (a.mood > 60 ? 0.05f : -0.05f) + (a.savings > float(all) * 0.6f ? 0.05f : -0.07f * h.careful) - (a.behind() ? 0.08f : 0.0f);
        if (chance(61, ready * 0.22f)) { a.due = today + kNineMonths; a.note(Moment::Expecting, today); mood(8); if (a.starred) tell(h, b, "The " + h.surname + " family are expecting", true); }
        else if (young == 0 && a.savings < float(all) * 0.3f && h.careful > 0.6f && chance(62, 0.05f)) a.note(Moment::Waiting, today);
    }
    if (adults == 1 && !a.wed && !a.gone && (a.turn == 0 || a.founded || h.members[0].age < 45) && h.members[0].slot == 0 && h.members[0].age < 60 && chance(63, 0.022f)) {
        a.wed = true; a.work[1] = -1; a.idle[1] = -1.0f; books[key(b.id, which)] = a; ++weddings; mood(16);
        const Household with = at(buildings, b.id, which, day); const uint32_t s = seedOf(b, which, a.turn); const auto& list = buildings.buildings();
        for (uint32_t t = 0; t < 20u && a.work[1] < 0; ++t) { const BuildingInstance& w = list[mix(s, 700u + t) % list.size()]; if (w.def && w.staffedJobs > 0 && w.frontDoor.valid()) a.work[1] = w.id; }
        if (a.work[1] < 0) a.idle[1] = today;
        a.note(Moment::Wed, today, 1);
        if (with.members.size() > 1 && (a.starred || day - toldAt_ > 5.0)) { toldAt_ = day; int32_t church = -1; for (const BuildingInstance& c : list) if (c.def && c.def->service == ServiceKind::Faith && c.isComplete() && !plots(c)) church = c.id; news = with.nameOf(0) + " marries " + with.members[1].first; detail = church >= 0 ? "Everyone is off to the church" : "A quiet do at the town hall"; place = church >= 0 ? list[size_t(church)].worldCentre : b.worldCentre; }
    }

    ++counting.homes; counting.behind += a.behind() > 0; counting.cutOff += a.off != 0; counting.expecting += a.due >= 0.0f; counting.looking += (a.idle[0] >= 0.0f) + (a.idle[1] >= 0.0f); counting.savings += double(a.savings);
    for (const Member& m : h.members) if (m.child && m.age >= 5) { ++counting.pupils; counting.unplaced += m.work < 0; }
    a.savings = clampf(a.savings, 0.0f, 250000.0f); a.paidOn = today;
}

void Families::update(double day, float hours, const Conditions& c, const BuildingRegistry& buildings) {
    news.clear(); now = c;
    if (next_ >= round_.size()) {
        // Everybody's month has come round: look at who there is, and start again.
        if (!round_.empty()) { tally = counting; std::vector<uint64_t> gone; for (const auto& [k, a] : books) { const auto& all = buildings.buildings(); if (size_t(a.home) >= all.size() || !all[size_t(a.home)].def || uint32_t(all[size_t(a.home)].seed) != a.seed || a.which >= std::max(1, homesIn(all[size_t(a.home)]))) gone.push_back(k); } for (uint64_t k : gone) books.erase(k); }
        babies.erase(std::remove_if(babies.begin(), babies.end(), [&](const Birth& b) { return b.home < 0 || !books.count(key(b.home, b.which)); }), babies.end());
        counting = {}; round_.clear(); next_ = 0; for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.isComplete()) for (int i = 0; i < homesIn(b); ++i) round_.push_back(key(b.id, i));
        // A new town's first books are opened at once.
        if (books.empty()) {
            for (uint64_t k : round_) open(buildings, int32_t(k >> 16), int(k & 0xFFFFu), day);
            // Somebody was here before them.
            if (graves.empty()) for (const BuildingInstance& b : buildings.buildings()) for (int i = 0, n = plots(b) * 2 / 5; i < n; ++i) { const uint32_t w = mix(uint32_t(b.id), uint32_t(i)); graves.push_back({b.id, 48 + int(w % 50u), float(day) - 300.0f - float(n - i) * 40.0f, nameFor(mix(w, 2), w & 1u) + " " + kLast[mix(w, 3) % std::size(kLast)]}); }
        }
    }
    bury(buildings);
    owing_ = std::min(owing_ + float(round_.size()) * hours / 24.0f, 400.0f);
    while (owing_ >= 1.0f && next_ < round_.size()) {
        owing_ -= 1.0f; const uint64_t k = round_[next_++]; const auto& all = buildings.buildings(); const size_t home = size_t(k >> 16);
        if (home < all.size() && all[home].def && homesIn(all[home]) > int(k & 0xFFFFu)) month(buildings, all[home], int(k & 0xFFFFu), day);
    }
}

// An empty home goes to somebody who grew up in the city, if anyone is looking.
void Families::vacate(Account& a, double day) {
    for (Birth& n : babies) if (n.home == a.home && n.which == a.which) n.home = -1;
    Account n; n.home = a.home; n.which = a.which; n.seed = a.seed; n.turn = a.turn + 1; n.from = float(day); n.savings = 1700.0f; n.idle[0] = n.idle[1] = float(day) - 40.0f;
    if (!leaving_.empty()) { n.founded = true; n.founder = leaving_.front().genes; n.founderSeed = leaving_.front().seed; n.skill[0] = int8_t(leaving_.front().learned * 5.0f); leaving_.erase(leaving_.begin()); n.note(Moment::FirstHome, float(day)); }
    a = n;
}

// --- the dead --------------------------------------------------------------------------

int Families::plots(const BuildingInstance& b) {
    if (!b.def || !b.isComplete()) return 0; const std::string& id = b.def->id;
    if (id != "barrow" && id != "cemetery" && id != "cemetery_large" && id != "crematorium") return 0;
    static std::unordered_map<std::string, int> room; const auto it = room.find(id); return it != room.end() ? it->second : room[id] = graveyard::capacity(*b.def);
}
int Families::buried(int32_t place) const { int n = 0; for (const Grave& g : graves) n += g.place == place; return n; }
int Families::waiting() const { int n = 0; for (const Grave& g : graves) n += g.place < 0; return n; }
void Families::bury(const BuildingRegistry& buildings) {
    if (graves.empty() || (graves.back().place >= 0 && graves.front().place >= 0 && !waiting())) return;
    std::vector<std::pair<int32_t, int>> room;
    for (const BuildingInstance& b : buildings.buildings()) if (const int n = plots(b) - (plots(b) ? buried(b.id) : 0); n > 0) room.push_back({b.id, n});
    size_t at = 0; for (Grave& g : graves) if (g.place < 0) { while (at < room.size() && !room[at].second) ++at; if (at == room.size()) break; g.place = room[at].first; --room[at].second; }
    // The oldest stones are cleared away in the end.
    if (graves.size() > 6000) graves.erase(graves.begin(), graves.begin() + 1000);
}

// --- the mayor lends a hand ------------------------------------------------------------

bool Families::canTry(const Household& h) const {
    if (h.members.size() < 2 || h.members[1].slot != 1 || h.books.due >= 0.0f || h.members.size() > 7) return false;
    if (h.members[0].slot != 0) return false;
    for (int i = 0; i < 2; ++i) if (h.members[size_t(i)].woman && (h.members[size_t(i)].age < 19 || h.members[size_t(i)].age > 44)) return false;
    return h.members[0].woman != h.members[1].woman;
}
void Families::tryForBaby(int32_t home, int which, double day) { const auto it = books.find(key(home, which)); if (it == books.end() || it->second.due >= 0.0f) return; it->second.due = float(day) + kNineMonths; it->second.note(Moment::Expecting, float(day)); }
void Families::settle(int32_t home, int which, double day) { const auto it = books.find(key(home, which)); if (it == books.end()) return; Account& a = it->second; for (uint8_t& v : a.late) v = 0; a.off = 0; a.mood = uint8_t(std::min(98, a.mood + 15)); a.note(Moment::Helped, float(day)); }
void Families::star(int32_t home, int which) { const auto it = books.find(key(home, which)); if (it != books.end()) it->second.starred = !it->second.starred; }
void Families::nextSchool(const BuildingRegistry& buildings, int32_t home, int which, double day) {
    const auto it = books.find(key(home, which)); if (it == books.end()) return;
    const Household h = at(buildings, home, which, day); std::vector<int32_t> fit; int32_t now2 = -1;
    for (const Member& m : h.members) if (m.child && m.age >= 5) { now2 = m.work; for (const BuildingInstance& b : buildings.buildings()) if (isSchool(b) && suits(b, m.age)) fit.push_back(b.id); break; }
    if (fit.empty()) return;
    const auto at2 = std::find(fit.begin(), fit.end(), now2); it->second.school = at2 == fit.end() || at2 + 1 == fit.end() ? fit.front() : *(at2 + 1);
}

std::string Families::say(const Account::Note& n, const Household& h) const {
    std::string who = "They"; for (const Member& m : h.members) if (m.slot == int(n.who)) who = m.first; if (who == "They" && n.who >= 4) who = "Their eldest";
    const std::string sum = "$" + std::to_string(n.money), bill = billName(n.who); const std::string any = n.who < h.members.size() ? h.members[n.who].first : who;
    switch (n.what) {
        case Moment::Overtime:     return "Short this month, so worked overtime for " + sum;
        case Moment::CutBack:      return "Money was tight. They cut back and saved " + sum;
        case Moment::AskedFamily:  return "Borrowed " + sum + " from family to get by";
        case Moment::PaidLate:     return "Put off paying " + sum;
        case Moment::CutOff:       return bill + " cut off after three months unpaid";
        case Moment::Reconnected:  return bill + " is back on";
        case Moment::Helped:       return "The city cleared what they owed";
        case Moment::LostJob:      return who + " lost their job";
        case Moment::NewJob:       return who + " found a new job";
        case Moment::Retrained:    return who + " went on a course to learn a new trade";
        case Moment::Promoted:     return who + " took a promotion";
        case Moment::TurnedDown:   return who + " turned down longer hours to be at home";
        case Moment::BoilerFixed:  return now.age < 2 ? "The roof leaked. Paid " + sum + " to mend it" : "The boiler broke. Paid " + sum + " to fix it";
        case Moment::BoilerSelf:   return now.age < 2 ? "The roof leaked. They mended it themselves" : "The boiler broke. They fixed it themselves";
        case Moment::BoilerLeft:   return now.age < 2 ? "The roof leaks and they can't afford to mend it" : "The boiler broke and they can't afford to fix it";
        case Moment::SawDoctor:    return any + " felt ill and saw a doctor";
        case Moment::WorkedIll:    return any + " was ill but couldn't afford a day off";
        case Moment::RestedIll:    return any + " was ill and stayed in bed";
        case Moment::HomeworkHelp: return "Helped " + who + " catch up with homework";
        case Moment::Tutor:        return "Paid " + sum + " for a tutor for " + who;
        case Moment::LeftToIt:     return who + " is falling behind at school";
        case Moment::HandedIn:     return "Found a wallet with " + sum + " in it and handed it in";
        case Moment::KeptIt:       return "Found a wallet with " + sum + " in it and kept it";
        case Moment::NeighbourHelped: return "Did the shopping for a neighbour who was unwell";
        case Moment::Expecting:    return "There's a baby on the way";
        case Moment::Born:         return who + " was born";
        case Moment::Wed:          return "Got married";
        case Moment::StartedSchool:return who + "'s first day at school";
        case Moment::MovedUp:      return who + " moved up to high school";
        case Moment::ToUniversity: return who + " got into university";
        case Moment::LeftSchool:   return who + " left school to find work";
        case Moment::Graduated:    return who + " graduated";
        case Moment::MovedOut:     return "Their eldest moved out";
        case Moment::NoSchool:     return who + " is five, and there's no school to go to";
        case Moment::Holiday:      return "Saved up and went on holiday";
        case Moment::Waiting:      return "Would like a baby, but want to save up first";
        case Moment::Hungry:       return "Went without meals to make the money last";
        case Moment::FirstHome:    return "Grew up in the city and got a first home here";
        case Moment::Died:         return "They lost somebody, aged " + std::to_string(n.money);
        case Moment::PaymentPlan:  return "Agreed a plan with the landlord to catch up";
        default: return "";
    }
}

} // namespace cityscape
