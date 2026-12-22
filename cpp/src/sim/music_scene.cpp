#include "sim/music_scene.h"
#include "math/vec.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
uint32_t mix(uint32_t h) { h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; return h ^ (h >> 16); }
bool musical(Talent t) { return t >= Talent::Singing && t <= Talent::Keys; }
}

const char* genreName(Genre g) {
    static const char* n[] = {"Rock", "Pop", "Folk", "Jazz", "Electronic", "Soul"};
    return n[std::clamp(int(g), 0, int(Genre::Count) - 1)];
}

Gift giftOf(uint32_t person) {
    const uint32_t h = mix(person * 2246822519u + 3266489917u);
    if (h % 100 < 42) return {};
    const int level = std::min(5, 1 + int((h >> 8) % 3) + int((h >> 12) % 3 == 0) + int((h >> 16) % 5 == 0));
    return {Talent(1 + int((h >> 20) % uint32_t(int(Talent::Count) - 1))), level};
}

std::string giftText(Gift g) {
    if (g.talent == Talent::None) return {};
    static const char* how[] = {"Learning to", "Can", "Good at", "Very good at", "Brilliant at"};
    static const char* plain[] = {"", "sing", "play guitar", "play bass", "drum", "play keys", "play football", "run", "paint", "cook", "dance", "tell jokes", "invent things", "grow anything"};
    static const char* doing[] = {"", "singing", "the guitar", "the bass", "the drums", "the keyboard", "football", "running", "painting", "cooking", "dancing", "comedy", "inventing", "gardening"};
    return std::string(how[g.level - 1]) + " " + (g.level <= 2 ? plain : doing)[int(g.talent)];
}

std::string Band::name() const {
    static const char* a[] = {"Midnight", "Velvet", "Electric", "Paper", "Northern", "Wild", "Lonely", "Golden", "Broken", "Silver", "Concrete", "Distant", "Crooked", "Sunday", "Neon", "Restless"};
    static const char* b[] = {"Foxes", "Harbour", "Lanterns", "Pigeons", "Tramlines", "Parade", "Weather", "Allotment", "Rooftops", "Kettles", "Satellites", "Bakery", "Arcade", "Crossing", "Marmalade", "Roundabout"};
    const uint32_t h = mix(seed);
    const std::string x = a[h % 16], y = b[(h >> 6) % 16];
    switch ((h >> 12) % 3) { case 0: return "The " + x + " " + y; case 1: return x + " " + y; default: return y + " at " + (x == "Midnight" || x == "Sunday" ? x : "Dawn"); }
}

float Band::skill() const {
    if (members.empty()) return 0.3f;
    float s = 0.0f;
    for (uint32_t m : members) s += float(giftOf(m).level);
    return clampf(s / float(members.size()) / 4.0f, 0.2f, 1.0f);
}

int MusicScene::seats(const BuildingInstance& b) {
    if (!b.def) return 0;
    return b.def->id == "concert_arena" ? 520 : b.def->id == "bandstand" ? 70 : 0;
}

int MusicScene::demandFor(const Band& b, int population, float happiness) const {
    // A quarter of the city might go out; the price and the name decide.
    const float worth = 6.0f + 22.0f * b.skill() * (0.35f + 0.9f * b.fame);
    const float value = clampf(1.55f - float(ticketPrice) / worth, 0.0f, 1.35f);
    return int(float(population) * 0.24f * (0.3f + 0.7f * b.fame + 0.25f * b.skill()) * value * (0.55f + 0.6f * happiness));
}

void MusicScene::update(int population, float happiness, double clockHours, const BuildingRegistry& buildings) {
    finished = began = false;
    // One band for every hundred and fifty people or so, up to eight.
    const int wanted = population < 60 ? int(bands.size()) : std::clamp(population / 150 + 1, 1, 8);
    if (int(bands.size()) < wanted) {
        std::vector<uint32_t> taken;
        for (const Band& b : bands) taken.insert(taken.end(), b.members.begin(), b.members.end());
        const auto find = [&](Talent t) {
            for (int i = 0; i < 2000; ++i) {
                const uint32_t p = personSeed(i);
                if (giftOf(p).talent == t && std::find(taken.begin(), taken.end(), p) == taken.end()) { taken.push_back(p); return p; }
            }
            return 0u;
        };
        while (int(bands.size()) < wanted) {
            Band b;
            b.seed = mix(uint32_t(bands.size()) * 977u + 4241u);
            b.genre = Genre(int(bands.size()) % int(Genre::Count));
            for (Talent t : {Talent::Singing, Talent::Guitar, Talent::Bass, Talent::Drums, Talent::Keys}) {
                if (t == Talent::Guitar && b.genre == Genre::Electronic) continue;
                if (t == Talent::Keys && b.genre == Genre::Rock) continue;
                if (const uint32_t who = find(t)) b.members.push_back(who);
            }
            b.fame = 0.04f + 0.1f * b.skill();
            bands.push_back(std::move(b));
        }
    }

    capacity = 0;
    for (const BuildingInstance& b : buildings.buildings()) // Stages bring their own generators, so a power cut does not stop a show.
        if (b.isComplete() && !b.onFire) capacity += seats(b);

    const int today = int(clockHours / 24.0);
    const float hour = float(std::fmod(clockHours, 24.0));
    if (today != day) {                        // a new bill goes up
        day = today; sold01 = 0.0f; tonight = -1;
        if (!bands.empty()) {
            if (booked >= 0 && booked < int(bands.size())) tonight = booked;
            else {
                // Whoever has waited longest, leaning towards the better known.
                float best = -1.0e9f;
                for (size_t i = 0; i < bands.size(); ++i) { const float s = bands[i].fame * 2.0f - float(bands[i].gigs) * 0.12f + float(mix(uint32_t(today) * 31u + uint32_t(i)) % 100) * 0.004f - (int(i) == lastBand ? 0.8f : 0.0f); if (s > best) { best = s; tonight = int(i); } }
            }
        }
    }
    if (tonight >= int(bands.size())) tonight = -1;
    const bool on = tonight >= 0 && capacity > 0;
    if (hour < kOnStage) expected = on ? std::min(capacity, demandFor(bands[size_t(tonight)], population, happiness)) : 0;
    sold01 = on ? std::max(sold01, clampf((hour - kDoors) / (kOnStage - kDoors), 0.0f, 1.0f)) : 0.0f;
    perHour = on && hour >= kDoors && hour < kOnStage ? int(float(expected * ticketPrice) * kCityShare / (kOnStage - kDoors)) : 0;

    const bool now = on && hour >= kOnStage && hour < kCurfew && expected > 0;
    if (now && !playing) began = true;
    if (!now && playing && lastBand != -2 && tonight >= 0) {
        Band& b = bands[size_t(tonight)];
        const float full = capacity > 0 ? clampf(float(expected) / float(capacity), 0.0f, 1.0f) : 0.0f;
        b.fame = clampf(b.fame + (1.0f - b.fame) * (0.02f + 0.10f * full * b.skill()), 0.0f, 1.0f);
        ++b.gigs;
        lastAudience = expected; lastTakings = int(float(expected * ticketPrice) * kCityShare); lastBand = tonight;
        finished = true;
    }
    playing = now;
}

} // namespace cityscape
