#include "sim/bus_lines.h"
#include "buildings/road_network.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

const char* BusLines::colour(int which) {
    static const char* c[] = {"E23D3D", "2F7FE0", "F0A818", "2FA35A", "9A4FD0", "E0609A"};
    return c[size_t(which) % 6];
}

bool BusLines::startNew() {
    finish();
    for (int i = 0; i < kMost; ++i) if (line[i].stops.empty()) { line[i] = BusLine{}; drawing = i; return true; }
    return false;
}

BusLines::Added BusLines::addStop(const RoadNetwork& roads, Coord c) {
    if (!roads.isDrivable(c)) return Added::NoRoad;
    if (drawing < 0 && !startNew()) return Added::Full;
    BusLine& l = line[drawing];
    if (l.stops.size() >= 2 && l.stops.front() == c) { drawing = -1; return Added::Finished; }
    for (const Coord& s : l.stops) if (std::abs(s.x - c.x) + std::abs(s.z - c.z) < 3) return Added::TooClose;
    if (l.stops.size() >= size_t(kMostStops)) return Added::Full;
    l.stops.push_back(c); ++version;
    return Added::Stop;
}

void BusLines::tally(const BuildingRegistry& buildings, float hour) {
    // Busy at eight and five, quiet at night.
    const auto peak = [&](float at, float wide) { const float d = (hour - at) / wide; return std::exp(-d * d); };
    const float busy = 0.12f + 0.55f * peak(8.3f, 1.5f) + 0.55f * peak(17.3f, 1.8f) + 0.45f * peak(12.8f, 4.0f);
    for (BusLine& l : line) {
        l.riders = l.fares = 0; l.waiting.assign(l.stops.size(), 0);
        if (!l.runs()) continue;
        float wanted = 0.0f;
        for (size_t i = 0; i < l.stops.size(); ++i) {
            float near = 0.0f;
            for (const BuildingInstance& b : buildings.buildings()) {
                if (!b.def) continue;
                const float dx = b.worldCentre.x - float(l.stops[i].x) - 0.5f, dz = b.worldCentre.z - float(l.stops[i].z) - 0.5f, d = std::sqrt(dx * dx + dz * dz);
                if (d < 7.0f) near += float(b.occupants + b.staffedJobs) * (1.0f - d / 7.0f);
            }
            wanted += near;
            l.waiting[i] = std::clamp(int(near * busy * 0.05f + 0.4f), 0, 4);
        }
        // Few people wait for a bus that hardly ever comes.
        const float often = std::min(1.0f, float(l.buses) * 5.0f / float(l.stops.size() + 2));
        l.riders = int(std::min(wanted * 0.10f * busy * (0.4f + 0.6f * often), float(l.buses * kSeats)));
        l.fares = l.riders * kFare;
    }
}

} // namespace cityscape
