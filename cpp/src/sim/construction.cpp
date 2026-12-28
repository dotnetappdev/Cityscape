#include "sim/construction.h"
#include "mesh/building_mesh.h"

#include <algorithm>

namespace cityscape::construction {

int crew(const BuildingInstance& b) {
    if (!b.def) return 0;
    return std::clamp(int(3.0f + float(b.def->sizeX * b.def->sizeZ) * 0.8f + buildingmesh::estimateHeight(*b.def) * 1.8f), 4, 26);
}

float hours(const BuildingDef& def) {
    return std::clamp(5.0f + float(def.sizeX * def.sizeZ) * 0.6f + buildingmesh::estimateHeight(def) * 4.0f, 7.0f, 60.0f);
}

int advance(BuildingRegistry& buildings, float hrs, float hourOfDay) {
    int done = 0;
    // A long step takes in nights and days alike; a short one is one or the other.
    const float pace = hrs > 4.0f ? 1.0f : working(hourOfDay) ? 2.0f : 0.0f; if (pace <= 0.0f) return 0;
    for (BuildingInstance& b : buildings.mutableBuildings()) {
        if (!b.def || b.isComplete()) continue;
        // Short-handed, it takes longer, but the firm always has a few of its own.
        const float hands = 0.75f + 0.25f * std::min(1.0f, float(b.staffedJobs) / float(std::max(1, crew(b))));
        b.buildProgress += hrs * pace * hands * (b.onFire ? 0.0f : 1.0f) / hours(*b.def);
        if (b.buildProgress < 1.0f) continue;
        b.buildProgress = 1.0f; b.staffedJobs = 0; b.ageDays = 0.0f; buildings.markDirty(b.origin); ++done;
    }
    return done;
}

const char* stage(float p) {
    return p < 0.14f ? "Clearing the ground" : p < 0.24f ? "Pouring the foundations" : p < 0.55f ? "Putting up the frame" : p < 0.80f ? "Building the walls" : "Finishing off";
}

std::string trade(uint32_t pick, int age, int& wage) {
    static const struct { const char* name; int wage; } kTrades[] = {{"Bricklayer", 30}, {"Builder", 26}, {"Carpenter", 30}, {"Scaffolder", 28}, {"Crane driver", 36}, {"Electrician", 34}, {"Site foreman", 42}, {"Digger driver", 30}, {"Roofer", 28}, {"Builder", 26}};
    static const struct { const char* name; int wage; } kOld[] = {{"Mason", 14}, {"Labourer", 9}, {"Carpenter", 13}, {"Thatcher", 11}};
    if (age < 2) { const auto& t = kOld[pick % 4u]; wage = t.wage; return t.name; }
    const auto& t = kTrades[pick % 10u]; wage = t.wage; return t.name;
}

} // namespace cityscape::construction
