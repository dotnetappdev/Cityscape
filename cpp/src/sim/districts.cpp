#include "sim/districts.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

const char* Districts::name(Policy p) {
    static const char* n[] = {"Cycle lanes", "No lorries", "Recycling", "Free smoke alarms", "Neighbourhood watch", "Nothing tall", "Save energy"};
    return n[int(p)];
}
const char* Districts::about(Policy p) {
    static const char* n[] = {"Green lanes on every street. More bikes and fewer cars.", "Heavy lorries have to go round. Works pay a little less tax.",
                              "Cleaner air, and people like it.", "Far fewer fires.", "Far fewer break-ins.",
                              "Towers and tall offices will not grow here.", "Homes and businesses use a sixth less electricity."};
    return n[int(p)];
}
float Districts::rate(const District& d, Policy p) {
    const float heads = float(d.people) + float(d.jobs) * 0.5f;
    switch (p) {
        case Policy::CycleLanes:  return float(d.roads) * 0.12f;
        case Policy::Recycling:   return heads * 0.04f;
        case Policy::SmokeAlarms: return heads * 0.02f;
        case Policy::Watch:       return heads * 0.025f;
        case Policy::SaveEnergy:  return heads * 0.03f;
        default:                  return 0.0f;
    }
}
const char* Districts::colour(int which) {
    static const char* c[] = {"2F9E8F", "D9793B", "6C63C7", "C64C7E", "4C8FD6", "B59A2A", "5FA047", "9A6A4F"};
    return c[size_t(which) % 8];
}

namespace {
const char* kNames[] = {"Old Town", "Harbourside", "Kingsmead", "Northgate", "Millbank", "Riverside", "Eastfield", "The Heights", "Priory Park", "Foundry Quarter",
                        "Castle Hill", "St Mary's", "Lakeside", "Chapel Green", "Southbank", "Weavers' Row", "Greenwood", "Market Quarter", "The Wharf", "Fairview"};
}

void Districts::rename(int which) {
    // The next one along that nobody else has.
    int from = which;
    for (int i = 0; i < int(std::size(kNames)); ++i) if (list[which].name == kNames[i]) from = i + 1;
    for (int k = 0; k < int(std::size(kNames)); ++k) {
        const char* n = kNames[size_t(from + k) % std::size(kNames)];
        if (std::none_of(std::begin(list), std::end(list), [&](const District& d) { return d.name == n; })) { list[which].name = n; return; }
    }
}

bool Districts::paint(const WorldGrid& grid, Coord centre, float radius, bool rub) {
    if (width != grid.width() || depth != grid.depth() || of.empty()) { width = grid.width(); depth = grid.depth(); of.assign(size_t(width) * size_t(depth), 0); }
    active = std::clamp(active, 0, kMost - 1);
    if (!rub && list[active].name.empty()) rename(active);
    const uint8_t mark = rub ? 0 : uint8_t(active + 1);
    const int r = int(std::ceil(radius));
    bool any = false;
    for (int z = centre.z - r; z <= centre.z + r; ++z)
        for (int x = centre.x - r; x <= centre.x + r; ++x) {
            const float dx = float(x - centre.x), dz = float(z - centre.z);
            if (!grid.inBounds(x, z) || dx * dx + dz * dz > radius * radius) continue;
            uint8_t& t = of[size_t(z * width + x)];
            any |= t != mark; t = mark;
        }
    return any;
}

void Districts::remove(int which) {
    for (uint8_t& t : of) if (t == uint8_t(which + 1)) t = 0;
    list[which] = District{};
}

void Districts::tally(const RoadNetwork& roads, const BuildingRegistry& buildings) {
    for (District& d : list) d.tiles = d.people = d.jobs = d.roads = 0;
    if (of.empty()) return;
    for (int z = 0; z < depth; ++z)
        for (int x = 0; x < width; ++x)
            if (const int d = at({x, z}); d >= 0) { ++list[d].tiles; list[d].roads += roads.isDrivable({x, z}); }
    for (const BuildingInstance& b : buildings.buildings())
        if (b.def) if (const int d = at(b.origin); d >= 0) { list[d].people += b.occupants; list[d].jobs += b.staffedJobs; }
    for (District& d : list) { d.cost = 0.0f; for (int p = 0; p < kPolicies; ++p) if (d.has(Policy(p))) d.cost += rate(d, Policy(p)); }
}

} // namespace cityscape
