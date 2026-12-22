#include "sim/families.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
uint32_t mix(uint32_t a, uint32_t b) { uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u; h ^= h >> 15; h *= 3266489917u; return h ^ (h >> 13); }
const char* kFirst[] = {"Amira", "Ben", "Carys", "Dev", "Ella", "Femi", "Grace", "Hassan", "Isla", "Jack", "Kofi", "Lucy", "Mei", "Noah", "Olive", "Priya", "Rhys", "Sofia", "Tom", "Yusuf",
                        "Aaron", "Bea", "Callum", "Dina", "Eli", "Freya", "George", "Holly", "Imran", "Jess", "Kasia", "Leo", "Maya", "Nia", "Owen", "Poppy", "Ravi", "Sam", "Tara", "Zoe"};
const char* kLast[] = {"Ahmed", "Baker", "Chen", "Davies", "Evans", "Fraser", "Green", "Hughes", "Iqbal", "Jones", "Khan", "Lewis", "Murphy", "Novak", "Okafor", "Patel", "Reid", "Singh", "Taylor", "Walker",
                       "Adeyemi", "Bell", "Costa", "Doyle", "Ellis", "Ferreira", "Gallagher", "Hill", "Ivanov", "Kowalski"};
}

std::string Families::jobTitle(const BuildingDef& d, uint32_t pick, int& wage) {
    struct Job { const char* title; int wage; };
    const auto one = [&](std::initializer_list<Job> jobs) { const Job& j = *(jobs.begin() + pick % jobs.size()); wage = j.wage + int(pick / 7u % 9u) * 10; return std::string(j.title); };
    const std::string& id = d.id;
    const auto has = [&](const char* s) { return id.find(s) != std::string::npos; };
    if (has("space"))    return one({{"Rocket engineer", 1450}, {"Flight controller", 1300}, {"Welder", 820}, {"Astronomer", 1100}});
    if (has("airport") || has("control_tower") || has("hangar") || has("runway")) return one({{"Pilot", 1600}, {"Baggage handler", 520}, {"Cabin crew", 640}, {"Aircraft engineer", 1050}, {"Air traffic controller", 1400}});
    if (has("amusement") || id == "funfair") return one({{"Ride operator", 460}, {"Ticket seller", 430}, {"Mechanic", 690}});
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
    const Member &me = members[i], &them = members[o];
    if (them.age > 64 && !me.child && me.age < them.age - 18) return "parent";
    if (them.child) return me.child ? "aged " + std::to_string(them.age) : them.age == 0 ? "the baby" : "aged " + std::to_string(them.age);
    if (me.child) return them.age > 64 ? "grandparent" : "parent";
    return me.age > 64 && them.age < me.age - 18 ? "grown-up child" : "partner";
}

Household Families::at(const BuildingRegistry& buildings, int32_t home, int which, double day) const {
    Household h; const auto& all = buildings.buildings();
    if (home < 0 || size_t(home) >= all.size() || !all[size_t(home)].def) return h;
    const BuildingInstance& b = all[size_t(home)];
    const uint32_t s = mix(uint32_t(b.seed) ^ uint32_t(home) * 97u, uint32_t(which));
    const int years = int(day / 288.0);
    h.surname = kLast[mix(s, 1) % std::size(kLast)];
    // Couples with children, couples, people on their own, and grandparents.
    const uint32_t kind = mix(s, 2) % 100u;
    const int adults = kind < 74 ? 2 : 1, elder = kind >= 92 ? 1 : 0, base = kind >= 62 && kind < 74 ? 66 + int(mix(s, 3) % 14u) : 24 + int(mix(s, 3) % 26u);
    const int kids = base > 60 || kind >= 74 ? (kind >= 84 && kind < 92 ? 1 : 0) : int(mix(s, 4) % 4u);
    uint32_t used = 0; const auto name = [&](uint32_t k) { uint32_t n = mix(s, 20 + k) % uint32_t(std::size(kFirst)); if (n == used) n = (n + 7) % uint32_t(std::size(kFirst)); used = n; return std::string(kFirst[n]); };
    const auto employ = [&](Member& m, uint32_t k) {
        if (m.age > 66) { m.job = "Retired"; return; }
        if (mix(s, 40 + k) % 100u < 7u) { m.job = "Looking for work"; return; }
        // The nearest of a handful of places that have a vacancy.
        float best = 1e9f;
        for (uint32_t t = 0; t < 14u; ++t) { const BuildingInstance& w = all[mix(s, 100 + k * 16 + t) % all.size()]; if (!w.def || w.staffedJobs <= 0 || !w.frontDoor.valid()) continue; const float d = (w.worldCentre - b.worldCentre).length() / (1.0f + float(w.staffedJobs) * 0.02f); if (d < best) { best = d; m.work = w.id; } }
        if (m.work < 0) { m.job = "Looking for work"; return; }
        m.job = jobTitle(*all[size_t(m.work)].def, mix(s, 60 + k), m.wage); h.income += m.wage;
    };
    for (int i = 0; i < adults; ++i) { Member m; m.first = name(uint32_t(i)); m.age = base + years + (i ? int(mix(s, 5) % 7u) - 3 : 0); employ(m, uint32_t(i)); h.members.push_back(std::move(m)); }
    for (int i = 0; i < kids; ++i) {
        Member m; m.first = name(uint32_t(4 + i)); m.age = 1 + int(mix(s, 6 + uint32_t(i)) % uint32_t(std::clamp(base - 21, 2, 17))) + years; m.child = m.age < 18;
        if (m.age > 24) continue;                       // grown up and gone
        if (m.child) m.job = m.age < 5 ? "Too young for school" : "At school"; else employ(m, uint32_t(4 + i));
        h.members.push_back(std::move(m));
    }
    if (elder) { Member m; m.first = name(9); m.age = std::clamp(base + 27 + years, 67, 97); m.job = "Retired"; h.members.push_back(std::move(m)); }
    if (which == 0) for (const Birth& n : babies) if (n.home == home) { Member m; m.first = name(12u + uint32_t(int(n.day) % 7)); m.age = int((day - double(n.day)) / 288.0); m.child = true; m.job = m.age < 5 ? "Too young for school" : "At school"; h.members.push_back(std::move(m)); }
    return h;
}

void Families::update(double day, float hours, int population, const BuildingRegistry& buildings) {
    news.clear();
    if (population < 40) return;
    // About one of either every couple of days in a town of a thousand.
    const uint32_t roll = mix(uint32_t(day * 64.0), uint32_t(births * 31 + weddings)); const float chance = float(population) * 2.6e-5f * hours;
    if (float(roll % 100000u) * 1e-5f >= std::min(0.5f, chance)) return;
    std::vector<int32_t> homes; int32_t church = -1;
    for (const BuildingInstance& b : buildings.buildings()) { if (b.def && b.occupants > 1) homes.push_back(b.id); if (b.def && b.def->service == ServiceKind::Faith && b.isComplete()) church = b.id; }
    if (homes.size() < 2) return;
    const int32_t home = homes[mix(roll, 3) % homes.size()], other = homes[mix(roll, 4) % homes.size()];
    const Household a = at(buildings, home, 0, day), c = at(buildings, other, 1, day);
    if (a.members.empty() || c.members.empty()) return;
    if (roll & 1024u) {
        births++; babies.push_back({home, float(day)}); if (babies.size() > 48) babies.erase(babies.begin());
        const Household now = at(buildings, home, 0, day);
        news = "Baby " + now.members.back().first + " is born"; detail = "The " + a.surname + " family has a new arrival"; place = buildings.buildings()[size_t(home)].worldCentre;
    } else {
        weddings++;
        news = a.nameOf(0) + " marries " + c.nameOf(0); detail = church >= 0 ? "Everyone is off to the church" : "A quiet do at the town hall"; place = buildings.buildings()[size_t(church >= 0 ? church : home)].worldCentre;
    }
}

} // namespace cityscape
