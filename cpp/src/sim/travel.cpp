#include "sim/travel.h"
#include "math/vec.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace cityscape {

const Place& Travel::place(int i) {
    static const Place all[kPlaces] = {
        {"Kingsbridge",  "The capital. Museums, theatres and the big shops.", Ride::Train, 14, 1.0f},
        {"Elmhurst",     "A market town with a castle on the hill.",          Ride::Train, 8,  0.7f},
        {"Peakdale",     "Walking country, and a very good pie shop.",        Ride::Train, 11, 0.6f},
        {"Gull Island",  "Beaches, seals and fish and chips.",                Ride::Ferry, 9,  0.9f},
        {"Port Verrin",  "Across the water. Old streets and seafood.",        Ride::Ferry, 24, 0.7f},
        {"North Skerries","Puffins, and a lighthouse you can stay in.",       Ride::Ferry, 16, 0.4f},
        {"Costa Bella",  "Guaranteed sun, and a pool with a slide.",          Ride::Plane, 90, 0.9f},
        {"Montclair",    "Mountains, and skiing in winter.",                  Ride::Plane, 120, 0.6f},
        {"New Meridian", "The other side of the world. Bring a book.",        Ride::Plane, 260, 0.4f}};
    return all[std::clamp(i, 0, kPlaces - 1)];
}

Travel::Travel() { for (int i = 0; i < kPlaces; ++i) { price[i] = place(i).fair; open[i] = true; } }

void Travel::update(int population, float happiness, float hour, float hours, const BuildingRegistry& buildings) {
    int stations = 0, staff = 0; bool strip = false, agent = false;
    for (int& c : capacity) c = 0;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        stations += b.def->id == "train_station";
        if (b.def->id == "ferry_terminal") capacity[int(Ride::Ferry)] += 70;
        if (b.def->id == "airport_terminal" || b.def->id == "airport_pier") staff += b.staffedJobs;
        strip |= b.def->isRunway();
        agent |= b.def->id == "travel_agent" && b.staffedJobs > 0;
    }
    capacity[int(Ride::Train)] = stations * 80;
    capacity[int(Ride::Plane)] = strip ? staff * 2 : 0;

    // Mostly by day, busiest in the morning and late afternoon.
    const float busy = 0.12f + 0.88f * clampf(std::min(hour - 5.0f, 22.5f - hour) / 2.0f, 0.0f, 1.0f) * (0.7f + 0.3f * std::cos((hour - 9.0f) / 24.0f * 4.0f * kPi));
    float wanted[int(Ride::Count)] = {}, want[kPlaces] = {};
    for (int i = 0; i < kPlaces; ++i) {
        const Place& p = place(i);
        if (!open[i] || capacity[int(p.ride)] <= 0) continue;
        const float dear = float(price[i]) / float(p.fair), take = clampf(1.6f - 0.6f * dear * dear, 0.0f, 1.5f);
        want[i] = float(population) * 0.0085f * p.pull * take * busy * (0.6f + 0.6f * happiness) * (agent ? 1.3f : 1.0f) / (1.0f + float(p.fair) * 0.012f);
        wanted[int(p.ride)] += want[i];
    }
    float money = 0.0f, people = 0.0f;
    for (int i = 0; i < kPlaces; ++i) {
        const int r = int(place(i).ride);
        const float fit = wanted[r] > float(capacity[r]) ? float(capacity[r]) / wanted[r] : 1.0f;
        going[i] = int(want[i] * fit + 0.5f);
        people += want[i] * fit;
        // The city's cut: it owns the stations and terminals, not the airline.
        money += want[i] * fit * float(price[i]) * (place(i).ride == Ride::Plane ? 0.12f : 0.35f);
    }
    perHour = int(money + 0.5f);
    carry += people * hours;
    carried += int64_t(carry); carry -= std::floor(carry);
}

const char* Forces::name(Service s) { static const char* n[] = {"army", "air force", "navy"}; return n[std::clamp(int(s), 0, 2)]; }
Service Forces::of(const BuildingInstance& b) {
    if (!b.def) return Service::Count;
    return b.def->id == "army_base" ? Service::Army : b.def->id == "air_base" ? Service::AirForce : b.def->id == "naval_yard" ? Service::Navy : Service::Count;
}

void Forces::update(int population, float hours, BuildingRegistry& buildings) {
    int bases[kServices] = {};
    for (int& r : room) r = 0;
    for (const BuildingInstance& b : buildings.buildings()) if (const Service s = of(b); s != Service::Count && b.isComplete()) { room[int(s)] += b.def->jobs; ++bases[int(s)]; }
    // Three in ten are between 18 and 35, and a few of those fancy it.
    const float eligible = float(population) * 0.30f;
    float in = 0.0f;
    for (int s = 0; s < kServices; ++s) {
        const float space = float(room[s] - serving[s]), keen = std::max(0.0f, eligible * 0.35f - float(total()));
        float change = recruiting[s] && space > 0.0f ? std::min(space, keen * 0.05f * hours) : 0.0f;
        in += change;
        change -= float(serving[s]) * 0.0012f * hours;                       // some leave every day
        carry[s] += change;
        const int whole = int(carry[s]);
        serving[s] = std::clamp(serving[s] + whole, 0, room[s]);
        carry[s] -= float(whole);
    }
    joined = int(in / std::max(0.01f, hours) * 24.0f + 0.5f);
    for (BuildingInstance& b : buildings.mutableBuildings())
        if (const Service s = of(b); s != Service::Count && bases[int(s)] > 0) b.staffedJobs = std::min(b.def->jobs, serving[int(s)] / bases[int(s)]);
}

int ageOf(uint32_t person) {
    uint32_t h = person * 2654435761u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    const float u = float(h % 1000u) / 1000.0f;
    return 16 + int(68.0f * std::pow(u, 1.35f));
}
bool mayServe(uint32_t person) { const int age = ageOf(person); return age >= Forces::kJoinAt && age < Forces::kLeaveAt && (person * 40503u >> 9) % 100u < 16u; }

} // namespace cityscape
