#include "agents/mind.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace { enum { Hungry, Tired, Bored, Lonely }; float smooth(float a, float b, float x) { return smoothstepf(a, b, x); } }

void Mind::born(uint32_t seed, CitizenRole role) {
    const auto part = [&](int k) { uint32_t h = seed * 2654435761u + uint32_t(k) * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return float(h % 1000u) * 0.001f; };
    for (int i = 0; i < kNeeds; ++i) need[i] = 0.1f + 0.6f * part(i);
    early = (part(4) - 0.5f) * 5.0f; thrifty = part(5); sporty = part(6); homebody = part(7);
    if (role == CitizenRole::Child) early = 0.0f;
}
void Mind::pass(float h) {
    const float rate[] = {0.10f, 0.055f, 0.085f, 0.06f};
    for (int i = 0; i < kNeeds; ++i) need[i] = std::min(1.0f, need[i] + rate[i] * h);
    notAgain = std::max(0.0f, notAgain - h);
}
float Mind::opinionOf(int32_t place) const { for (const Memory& m : memory) if (m.place == place && place >= 0) return m.liked; return 0.0f; }

void Mind::did(const Spot& p, float h, Rng& rng) {
    const auto ease = [&](int n, float by) { need[n] = std::max(0.0f, need[n] - by); };
    switch (p.want) {
        case Want::Home:    ease(Tired, 0.16f * h); ease(Hungry, 0.35f); worked = 0.0f; break;
        case Want::Work:    worked += h; need[Tired] = std::min(1.0f, need[Tired] + 0.05f * h); ease(Lonely, 0.1f); break;
        case Want::Learn:   worked += h; ease(Lonely, 0.35f); break;
        case Want::Eat:     ease(Hungry, 0.95f); ease(Lonely, 0.15f); break;
        case Want::Shop:    ease(Bored, 0.3f); ease(Hungry, 0.25f); break;
        case Want::Park:    ease(Bored, 0.5f); ease(Lonely, 0.2f); break;
        case Want::Rides:   ease(Bored, 1.0f); ease(Lonely, 0.3f); break;
        case Want::Match:   ease(Bored, 0.9f); ease(Lonely, 0.5f); break;
        case Want::Concert: ease(Bored, 0.9f); ease(Lonely, 0.5f); break;
        case Want::Quiet:   ease(Bored, 0.25f); ease(Lonely, 0.25f); break;
        default: break;
    }
    if (p.want == Want::Home || p.want == Want::Work || p.id < 0) return;
    // How it went depends on the place and on them, and they remember.
    const float went = clampf(0.25f + 0.3f * (p.pull - 1.0f) + rng.range(-0.75f, 0.65f), -1.0f, 1.0f);
    for (Memory& m : memory) if (m.place == p.id) { m.liked = m.liked * 0.6f + went * 0.4f; return; }
    memory[remembered++ % 4] = {p.id, went, p.name};
}

std::string Mind::doing(bool inside) const {
    const std::string at = where.empty() ? std::string() : (inside ? " at the " : " to the ") + where;
    if (chatting > 0.0f) return "Stopped to talk to " + friendName;
    switch (want) {
        case Want::Home:    return inside ? "At home" : "Going home";
        case Want::Work:    return inside ? "At work" + at : where.empty() ? std::string("Going to work") : "Going to work at the " + where;
        case Want::Learn:   return inside ? "In class" + at : "On the way" + at;
        case Want::Eat:     return inside ? "Eating" + at : "Going for a bite" + at;
        case Want::Shop:    return inside ? "Shopping" + at : "Off" + at;
        case Want::Park:    return inside ? "Taking it easy" + at : "Heading" + at;
        case Want::Rides:   return inside ? "On the rides" + at : "Off" + at;
        case Want::Match:   return inside ? "Watching the match" : "Going to the match";
        case Want::Concert: return inside ? "At the concert" : "Going to see a band";
        case Want::Quiet:   return inside ? "Having a quiet moment" : "Going" + at;
        default:            return "Out for a walk";
    }
}
std::string Mind::thought(float hour, bool wet) const {
    int most = 0; for (int i = 1; i < kNeeds; ++i) if (need[i] > need[most]) most = i;
    if (chatting > 0.0f) return "It's good to see " + friendName + ".";
    const float liked = opinionOf(going);
    if (want != Want::Home && want != Want::Work && liked > 0.35f) return "I liked it last time.";
    if (want == Want::Home) return wet ? "I'm not staying out in this." : hour > 21.0f || hour < 5.0f ? "It's late. Bed." : need[Tired] > 0.6f ? "I'm worn out." : "I'll put my feet up.";
    if (want == Want::Work) return hour > 9.5f && worked < 0.1f ? "I'm late!" : "Somebody has to pay the rent.";
    if (want == Want::Learn) return "I hope there isn't a test.";
    if (want == Want::Eat) return need[Hungry] > 0.75f ? "I'm starving." : "I could eat something.";
    if (want == Want::Match) return "Come on, we've got to win today!";
    if (want == Want::Rides) return "I'm going on the big one this time.";
    if (want == Want::Concert) return "I know the drummer.";
    if (want == Want::Shop) return thrifty > 0.6f ? "Only what's on the list." : "I deserve something nice.";
    if (most == Lonely && need[Lonely] > 0.6f) return "I haven't talked to anyone all day.";
    if (most == Bored && need[Bored] > 0.6f) return "There's nothing on at home.";
    return wet ? "I should have brought an umbrella." : "Lovely day for it.";
}

const Spot* Spots::find(int32_t id) const { for (const auto& list : of) for (const Spot& p : list) if (p.id == id) return &p; return nullptr; }

void Spots::gather(const BuildingRegistry& buildings, const Matches& matches, const MusicScene& music, float hour) {
    for (auto& list : of) list.clear();
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete() || !b.frontDoor.valid()) continue;
        const float a = float(b.rotation) * 90.0f * kDeg2Rad; const Vec3 out{std::sin(a), 0, std::cos(a)}; const float half = float(b.def->sizeZ) * 0.5f;
        Spot p; p.id = b.id; p.door = b.worldCentre + out * (half - 0.04f); const Vec3 kerb = b.worldCentre + out * (half + 0.5f); p.road = {int(std::floor(kerb.x)), int(std::floor(kerb.z))};
        p.name = b.def->displayName; if (!p.name.empty()) p.name[0] = char(std::tolower(p.name[0]));
        const std::string& id = b.def->id;
        const auto add = [&](Want w, float pull, float opens, float shuts, bool indoors) { Spot q = p; q.want = w; q.pull = pull; q.opens = opens; q.shuts = shuts; q.indoors = indoors; of[size_t(w)].push_back(std::move(q)); };
        if (b.occupants > 0) add(Want::Home, 1, 0, 24, true);
        if (b.staffedJobs > 0) add(Want::Work, 1.0f + float(b.staffedJobs) * 0.03f, 0, 24, true);
        if (b.def->service == ServiceKind::Education && b.def->id != "library") add(Want::Learn, 1, 7.5f, 16.5f, true);
        if (b.isShop()) { add(Want::Shop, 1.0f + float(b.def->jobs) * 0.05f, 7.5f, 21.0f, true); if (id.find("cafe") != std::string::npos || id.find("restaurant") != std::string::npos || id.find("pub") != std::string::npos || id.find("bakery") != std::string::npos || id.find("market") != std::string::npos || b.id % 3 == 0) add(Want::Eat, 1.2f, 7.0f, 23.0f, true); }
        if (b.def->service == ServiceKind::Faith) add(Want::Quiet, 1, 7, 20, true);
        if (Funfair::holds(b)) { if (b.hasPower) add(Want::Rides, 1.7f, 10, 21.5f, false); }
        else if (const Matches::Game* g = matches.at(b.id)) { if (g->on && g->through < 0.8f && b.hasPower) add(Want::Match, 1.6f, 0, 24, false); }
        else if (MusicScene::seats(b)) { if (music.playing || (hour > 18.0f && hour < 20.5f)) add(Want::Concert, 1.5f, 17.5f, 22.5f, false); }
        else if (b.def->service == ServiceKind::Leisure) add(Want::Park, 1.1f, 6.5f, 21.5f, false);
    }
}

Outing decide(const Mind& m, const Spots& places, int32_t home, Coord here, CitizenRole role, float hour, bool wet, Rng& rng) {
    const bool child = role == CitizenRole::Child || role == CitizenRole::Student;
    const float h = std::fmod(hour - m.early + 24.0f, 24.0f), night = std::max(smooth(20.5f, 23.0f, h), 1.0f - smooth(5.0f, 7.0f, h));
    float urge[int(Want::Count)] = {};
    const auto u = [&](Want w) -> float& { return urge[int(w)]; };
    u(Want::Home)    = std::pow(m.need[Tired], 1.6f) * 0.85f + night * 1.3f + (wet ? 0.3f : 0.0f) + m.homebody * 0.12f;
    u(Want::Work)    = !child && m.work >= 0 && m.worked < 5.0f ? smooth(6.5f, 8.5f, h) * (1.0f - smooth(15.0f, 18.0f, h)) * 0.95f : 0.0f;
    u(Want::Learn)   = child && m.worked < 4.0f ? smooth(7.0f, 8.2f, hour) * (1.0f - smooth(12.5f, 15.0f, hour)) * 1.2f : 0.0f;
    u(Want::Eat)     = std::pow(m.need[Hungry], 1.3f) * 1.45f;
    u(Want::Shop)    = 0.48f + 0.4f * m.need[Bored] * (1.0f - m.thrifty * 0.6f);
    u(Want::Park)    = 0.9f * m.need[Bored] + 0.25f * m.need[Lonely];
    u(Want::Rides)   = 0.85f * m.need[Bored] + (child ? 0.25f : 0.0f) - m.thrifty * 0.15f;
    u(Want::Match)   = 0.72f * m.sporty + 0.2f * m.need[Lonely];
    u(Want::Concert) = 0.35f + 0.5f * m.need[Bored] + (1.0f - m.homebody) * 0.25f;
    u(Want::Quiet)   = 0.12f + 0.25f * m.homebody;
    u(Want::Stroll)  = 0.25f + 0.2f * m.need[Bored];
    if (wet) for (Want w : {Want::Park, Want::Rides, Want::Match, Want::Stroll}) u(w) *= 0.45f;
    for (Want w : {Want::Shop, Want::Park, Want::Rides, Want::Quiet, Want::Stroll}) u(w) *= 1.0f - night * 0.85f;

    Outing best;
    for (int w = 0; w < int(Want::Count); ++w) {
        if (urge[w] <= 0.02f) continue;
        const auto& list = places.of[w];
        const float mood = rng.range(0.85f, 1.15f);
        if (Want(w) == Want::Stroll) { if (urge[w] * mood > best.score) best = {nullptr, Want::Stroll, urge[w] * mood}; continue; }
        const bool fixed = Want(w) == Want::Home || Want(w) == Want::Work;
        for (int k = 0; k < (fixed ? 1 : std::min(9, int(list.size()))); ++k) {
            const Spot* p = nullptr;
            if (fixed) { const int32_t id = Want(w) == Want::Home ? home : m.work; for (const Spot& q : list) if (q.id == id) { p = &q; break; } }
            else p = &list[size_t(int(list.size()) <= 9 ? k : rng.range(0, int(list.size())))];
            if (!p || hour < p->opens || hour >= p->shuts) continue;
            const float far = float(gridmath::manhattan(here, p->road));
            // Nobody crosses town for a sandwich, but they will for a match.
            const float bother = Want(w) == Want::Home ? 0.002f : Want(w) == Want::Work || Want(w) == Want::Match || Want(w) == Want::Rides || Want(w) == Want::Concert ? 0.006f : 0.011f;
            const float score = (urge[w] * (0.75f + 0.25f * p->pull) + 0.35f * m.opinionOf(p->id)) * mood - far * bother - (p->id == m.going ? 0.3f : 0.0f);
            if (score > best.score) best = {p, Want(w), score};
        }
    }
    return best;
}

float hoursAt(Want w, const Mind& m, float hour, Rng& rng) {
    switch (w) {
        case Want::Home:    return hour > 20.0f || hour < 6.0f ? rng.range(5.0f, 8.0f) : rng.range(0.8f, 1.0f + 2.0f * m.need[1]);
        case Want::Work:    return rng.range(2.0f, 4.0f);
        case Want::Learn:   return rng.range(2.0f, 4.0f);
        case Want::Eat:     return rng.range(0.7f, 1.4f);
        case Want::Shop:    return rng.range(0.5f, 1.3f);
        case Want::Match:   return rng.range(2.5f, 4.0f);
        case Want::Rides:   return rng.range(1.5f, 3.0f);
        case Want::Concert: return rng.range(1.5f, 2.5f);
        default:            return rng.range(0.8f, 1.8f);
    }
}

} // namespace cityscape
