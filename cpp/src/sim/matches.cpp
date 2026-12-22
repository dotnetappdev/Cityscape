#include "sim/matches.h"
#include "math/rng.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

int Matches::seats(const BuildingInstance& b) {
    if (!b.def || !b.isComplete()) return 0;
    const std::string& id = b.def->id;
    return id == "stadium" ? 900 : id == "american_football" ? 1200 : id == "baseball_park" ? 700 : id == "ice_rink" ? 480 : id == "sports_field" ? 40 : 0;
}
Sport Matches::sportAt(const BuildingInstance& b) { return b.def->id == "american_football" ? Sport::American : b.def->id == "baseball_park" ? Sport::Baseball : b.def->id == "ice_rink" ? Sport::Hockey : Sport::Football; }
// A long afternoon on the city's clock is under a minute of yours.
float Matches::starts(Sport s) { static const float t[] = {13.0f, 14.0f, 11.0f, 17.5f}; return t[int(s)]; }
float Matches::ends(Sport s)   { static const float t[] = {19.0f, 21.0f, 18.0f, 23.0f}; return t[int(s)]; }
const char* Matches::name(Sport s) { static const char* n[] = {"Football", "American football", "Baseball", "Ice hockey"}; return n[int(s)]; }
std::string Matches::homeName(Sport s, const std::string& city) { static const char* n[] = {" United", " Stags", " Kingfishers", " Icebreakers"}; return city + n[int(s)]; }
std::string Matches::awayName(const Game& g) {
    static const char* town[] = {"Millford", "Port Arden", "Ashby", "Wrexley", "Dunmore", "Castle Bay", "Redhill", "Oakhaven", "Stanton", "Larkspur"};
    static const char* tail[][4] = {{" Rovers", " Town", " City", " Albion"}, {" Bulls", " Rams", " Chargers", " Pioneers"}, {" Herons", " Pilots", " Foxes", " Millers"}, {" Wolves", " Blades", " Polar Bears", " Comets"}};
    return std::string(town[g.seed % 10u]) + tail[int(g.sport)][(g.seed / 11u) % 4u];
}
std::string Matches::clockText(const Game& g) {
    const auto n = [](int v) { return std::to_string(v); };
    switch (g.sport) {
        case Sport::Football: return n(std::min(90, 1 + int(g.through * 90.0f))) + " minutes gone";
        case Sport::American: return "Quarter " + n(1 + std::min(3, int(g.through * 4.0f)));
        case Sport::Baseball: return "Inning " + n(1 + std::min(8, int(g.through * 9.0f)));
        default:              return "Period " + n(1 + std::min(2, int(g.through * 3.0f)));
    }
}

void Matches::update(double clock, int population, const BuildingRegistry& buildings) {
    finished = -1; perHour = 0;
    games.erase(std::remove_if(games.begin(), games.end(), [&](const Game& g) { return size_t(g.venue) >= buildings.buildings().size() || seats(buildings.buildings()[size_t(g.venue)]) == 0; }), games.end());
    for (const BuildingInstance& b : buildings.buildings()) if (seats(b) > 0 && !at(b.id)) { Game g; g.venue = b.id; games.push_back(std::move(g)); }
    const int day = int(std::floor(clock / 24.0)); const float hour = float(clock - double(day) * 24.0);
    for (size_t i = 0; i < games.size(); ++i) {
        Game& g = games[i]; const BuildingInstance& b = buildings.buildings()[size_t(g.venue)];
        g.sport = sportAt(b); g.seats = seats(b);
        const int k = int(g.sport); const float from = starts(g.sport), to = ends(g.sport);
        const bool now = hour >= from && hour < to;
        if (now && !g.on) {
            // Today's opponents, and when each side will score. Winning at home
            // is a little easier than losing there.
            g.on = true; g.score[0] = g.score[1] = 0; g.events.clear();
            g.seed = uint32_t(day) * 2654435761u ^ uint32_t(g.venue) * 40503u; g.seed ^= g.seed >> 13;
            Rng rng(int32_t(g.seed & 0x7fffffff));
            const float usual[] = {1.45f, 3.4f, 3.6f, 2.8f};
            for (int side = 0; side < 2; ++side) {
                float t = 0.03f; const float mean = usual[k] * (side == 0 ? 1.12f : 0.95f);
                while ((t += -std::log(std::max(1e-4f, rng.nextFloat())) / mean) < 0.96f) g.events.push_back({t, side, g.sport == Sport::American ? (rng.chance(0.62f) ? 7 : 3) : g.sport == Sport::Baseball && rng.chance(0.2f) ? 2 : 1});
            }
            std::sort(g.events.begin(), g.events.end(), [](const Event& a, const Event& c) { return a.at < c.at; });
            // Two goals never come on top of each other.
            for (size_t e = 1; e < g.events.size(); ++e) if (g.events[e].at < g.events[e - 1].at + 0.12f) g.events.erase(g.events.begin() + std::ptrdiff_t(e--));
        }
        const bool lit = b.hasPower && b.hasRoadAccess;
        if (now) {
            g.through = (hour - from) / (to - from);
            g.score[0] = g.score[1] = 0; for (const Event& e : g.events) if (e.at <= g.through) g.score[e.side] += e.points;
            const int games = won[k] + drawn[k] + lost[k]; const float form = games ? float(won[k] * 2 + drawn[k]) / float(games * 2) : 0.5f;
            const float keen = (float(population) * 0.16f * (g.seats < 100 ? 0.12f : 1.0f) + float(g.seats) * 0.14f) * (0.6f + 0.8f * form) * std::exp((8.0f - float(price)) / 11.0f);
            g.crowd = lit ? std::min(g.seats, int(keen)) : 0;
            perHour += int(float(g.crowd * price) / (to - from));
        } else if (g.on) {
            g.on = false; g.through = 1.0f;
            g.score[0] = g.score[1] = 0; for (const Event& e : g.events) g.score[e.side] += e.points;
            if (g.sport != Sport::Football && g.score[0] == g.score[1]) ++g.score[(g.seed >> 5) & 1u];        // extra time
            if (g.score[0] > g.score[1]) ++won[k]; else if (g.score[0] == g.score[1]) ++drawn[k]; else ++lost[k];
            finished = int(i);
        }
    }
}

} // namespace cityscape
