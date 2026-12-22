#include "sim/opinions.h"

#include <algorithm>

namespace cityscape::opinions {
namespace {

uint32_t scramble(uint32_t v) {
    v = (v ^ (v >> 16)) * 0x45D9F3Bu;
    v = (v ^ (v >> 16)) * 0x45D9F3Bu;
    return v ^ (v >> 16);
}

} // namespace

Opinion of(const BuildingInstance& home, const CoverageFields& fields,
           const UtilityNetworks& networks, const CityState& city) {
    Opinion o;
    const Coord c{int(home.worldCentre.x), int(home.worldCentre.z)};
    auto& s = o.score;
    auto at = [&](Topic t) -> float& { return s[int(t)]; };
    auto capacity = [](float ratio) { return saturate(ratio * 1.25f - 0.25f); };

    at(Topic::Power)  = home.hasPower  ? 1.0f : std::max(0.0f, 0.4f - home.darkFor * 0.1f);
    at(Topic::Water)  = home.hasWater  ? capacity(networks.waterBalance())  : 0.0f;
    at(Topic::Sewage) = home.hasSewage ? capacity(networks.sewageBalance()) : 0.0f;
    // Cover counts for less where help has not been turning up.
    at(Topic::Police)  = saturate(fields.police(c) * 2.4f)    * (1.0f - 0.6f * city.unanswered[0]);
    at(Topic::Fire)    = saturate(fields.fire(c) * 2.4f)      * (1.0f - 0.6f * city.unanswered[1]);
    at(Topic::Health)  = saturate(fields.health(c) * 2.4f)    * (1.0f - 0.6f * city.unanswered[2]);
    at(Topic::Schools) = saturate(fields.education(c) * 2.4f);
    // Nobody misses what has not been thought of yet.
    if (home.offGrid()) at(Topic::Power) = at(Topic::Water) = at(Topic::Sewage) = 1.0f;
    if (city.ages.age < int(Age::Machine)) { at(Topic::Fire) = std::max(at(Topic::Fire), 0.75f); at(Topic::Police) = std::max(at(Topic::Police), 0.6f); at(Topic::Schools) = std::max(at(Topic::Schools), 0.6f); }
    at(Topic::Parks)   = saturate(0.25f + fields.leisure(c) * 1.5f);
    at(Topic::Jobs)    = saturate(1.25f - std::max(0.0f, city.unemployment() - 0.3f) * 2.5f);
    at(Topic::Shops)   = city.shoppingWanted > 0
        ? saturate(float(city.shoppingDone) / float(city.shoppingWanted)) : 0.5f;
    at(Topic::Tax)     = saturate(0.8f - float(city.budget.taxResidential - Budget::kNeutralTax) * 0.075f);
    at(Topic::Air)     = saturate(1.05f - fields.pollution(c) * 1.3f - fields.noise(c) * 0.5f);

    static const float weight[kTopics] = {0.15f, 0.15f, 0.09f, 0.09f, 0.08f, 0.09f, 0.09f, 0.06f, 0.07f, 0.04f, 0.05f, 0.04f};
    float sum = 0.0f, low = 2.0f;
    for (int t = 0; t < kTopics; ++t) {
        sum += s[t] * weight[t];
        if (s[t] < low) { low = s[t]; o.worst = Topic(t); }
    }
    // One thing badly wrong colours how the rest is seen.
    o.overall = saturate(sum - 0.16f * (1.0f - low));
    return o;
}

CityOpinion ofCity(const BuildingRegistry& buildings, const CoverageFields& fields,
                   const UtilityNetworks& networks, const CityState& city) {
    CityOpinion all;
    float lowest[kTopics];
    for (int t = 0; t < kTopics; ++t) { all.home[t] = -1; lowest[t] = kComplainAt; }
    float people = 0.0f, overall = 0.0f;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || b.occupants <= 0) continue;
        const Opinion o = of(b, fields, networks, city);
        const float n = float(b.occupants);
        people += n;
        overall += o.overall * n;
        for (int t = 0; t < kTopics; ++t) {
            all.score[t] += o.score[t] * n;
            if (o.score[t] < kComplainAt) all.unhappy[t] += n;
            if (o.score[t] < lowest[t]) { lowest[t] = o.score[t]; all.home[t] = b.id; }
        }
    }
    if (people <= 0.0f) return all;
    for (int t = 0; t < kTopics; ++t) { all.score[t] /= people; all.unhappy[t] /= people; }
    all.overall = overall / people;
    return all;
}

const char* name(Topic t) {
    static const char* names[kTopics] = {"Power", "Water", "Sewage", "Police", "Fire cover", "Health",
                                         "Schools", "Parks and fun", "Jobs", "Shops", "Tax", "Clean, quiet air"};
    return names[int(t)];
}

std::string complaint(Topic t, uint32_t seed) {
    static const char* lines[kTopics][3] = {
        {"The lights have gone out again.", "I'm cooking by torchlight here.", "We need another power station."},
        {"Nothing comes out of the taps.", "I'm carrying water up the stairs.", "The water pressure is hopeless."},
        {"The drains are backing up.", "It stinks down our street.", "There isn't enough sewage works."},
        {"I never see a police officer.", "I don't feel safe walking home.", "There aren't enough police."},
        {"If this place caught fire, who'd come?", "We're miles from a fire station.", "There aren't enough fire crews."},
        {"It's a long way to see a doctor.", "We could do with a clinic.", "I waited all day to be seen."},
        {"There's no school place for my kids.", "The classes are far too big.", "We need a school round here."},
        {"There's nowhere to take the kids.", "A park would do us good.", "There's nothing to do here."},
        {"I can't find work.", "There aren't enough jobs.", "Half my street is out of work."},
        {"There's nowhere to do the shopping.", "The shops are always packed.", "We need more shops."},
        {"The tax is far too high.", "Where does all my tax go?", "I can't afford this tax bill."},
        {"The air makes my eyes water.", "It's so noisy I can't sleep.", "I'm fed up of the smoke."}};
    return lines[int(t)][scramble(seed) % 3];
}

std::string praise(uint32_t seed) {
    static const char* lines[] = {"I love living here.", "No complaints from me.", "It's a good street, this.",
                                  "The city's coming along nicely.", "We're settled. It suits us."};
    return lines[scramble(seed) % 5];
}

std::string personName(uint32_t seed) {
    static const char* first[] = {"Amira", "Ben", "Carys", "Dev", "Ella", "Femi", "Grace", "Hassan", "Isla", "Jack",
                                  "Kofi", "Lucy", "Mei", "Noah", "Olive", "Priya", "Rhys", "Sofia", "Tom", "Yusuf"};
    static const char* last[] = {"Ahmed", "Baker", "Chen", "Davies", "Evans", "Fraser", "Green", "Hughes", "Iqbal", "Jones",
                                 "Khan", "Lewis", "Murphy", "Novak", "Okafor", "Patel", "Reid", "Singh", "Taylor", "Walker"};
    const uint32_t h = scramble(seed * 2654435761u + 17u);
    return std::string(first[h % 20]) + " " + last[(h >> 8) % 20];
}

} // namespace cityscape::opinions
