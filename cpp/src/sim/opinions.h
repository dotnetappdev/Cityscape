// ---------------------------------------------------------------------------
//  What people think of the place, and what they complain about.
//
//  Every home is scored on what it actually gets: the police cover on its own
//  street, whether its own drains work. The city's rating is those homes added
//  up, so the average can only be raised by fixing something for somebody.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "sim/city_state.h"
#include "sim/coverage_fields.h"
#include "sim/utility_networks.h"

#include <cstdint>
#include <string>

namespace cityscape {

enum class Topic : uint8_t {
    Power = 0, Water, Sewage, Police, Fire, Health, Schools, Parks, Jobs, Shops, Tax, Air, Count
};
inline constexpr int kTopics = int(Topic::Count);

struct Opinion {
    float score[kTopics] = {};      // 0 dreadful, 1 perfectly happy
    float overall = 1.0f;
    Topic worst = Topic::Power;
    float stars() const { return 1.0f + 4.0f * overall; }
};

struct CityOpinion {
    float score[kTopics] = {};      // averaged over residents
    float unhappy[kTopics] = {};    // share of residents who would complain
    int32_t home[kTopics] = {};     // a home that has it worst, or -1
    float overall = 0.7f;
    float stars() const { return 1.0f + 4.0f * overall; }
};

namespace opinions {

// Below this a resident says something about it.
inline constexpr float kComplainAt = 0.45f;

Opinion of(const BuildingInstance& home, const CoverageFields& fields,
           const UtilityNetworks& networks, const CityState& city);
CityOpinion ofCity(const BuildingRegistry& buildings, const CoverageFields& fields,
                   const UtilityNetworks& networks, const CityState& city);

const char* name(Topic t);
// In their own words. `seed` picks between a few ways of putting it.
std::string complaint(Topic t, uint32_t seed);
std::string praise(uint32_t seed);
std::string personName(uint32_t seed);

} // namespace opinions
} // namespace cityscape
