#include "agents/trains.h"
#include "agents/traffic.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <unordered_map>

namespace cityscape {
namespace {

int64_t key(Coord c) { return (int64_t(c.x) << 32) ^ uint32_t(c.z); }

void bogies(MeshBuilder& mb, float half) {
    for (float z : {-half * 0.62f, half * 0.62f}) {
        mb.addBox({0, 0.075f, z}, {0.2f, 0.07f, 0.3f}, palette::hex("2A2C30"));
        for (float k : {-0.09f, 0.09f}) for (float e : {-1.0f, 1.0f}) {
            mb.pushMatrix(); mb.translate({e * 0.105f, 0.05f, z + k}); mb.rotateZ(90.0f);
            mb.addCylinder({0, -0.012f, 0}, 0.05f, 0.05f, 0.024f, 12, palette::hex("5A5D61"), true, true, palette::hex("8A8D90"));
            mb.popMatrix();
        }
    }
}

// A coach body: rounded shoulders, a window band, doors. A cab has a raked nose at +Z.
void coach(MeshBuilder& mb, bool cab, const Color& body, const Color& stripe) {
    constexpr float half = 0.62f, w = 0.17f;
    const float nose = cab ? half - 0.16f : half;
    bogies(mb, half);
    mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.26f, (nose - half) * 0.5f}, {w * 2, 0.26f, nose + half}, body);
    mb.addBox({0, 0.165f, (nose - half) * 0.5f}, {w * 2 + 0.006f, 0.05f, nose + half}, stripe);
    for (float e : {-1.0f, 1.0f})                                    // shoulders
        mb.addQuad({e > 0 ? w : -w, 0.39f, e > 0 ? nose : -half}, {e > 0 ? w : -w, 0.39f, e > 0 ? -half : nose},
                   {e > 0 ? w * 0.72f : -w * 0.72f, 0.45f, e > 0 ? -half : nose}, {e > 0 ? w * 0.72f : -w * 0.72f, 0.45f, e > 0 ? nose : -half}, palette::hex("B9BEC2"));
    mb.addQuad({-w * 0.72f, 0.45f, nose}, {w * 0.72f, 0.45f, nose}, {w * 0.72f, 0.45f, -half}, {-w * 0.72f, 0.45f, -half}, palette::hex("C6CBCE"));
    if (cab) {
        const Color yellow = palette::hex("E8BE2C");
        mb.addQuad({-w, 0.14f, half}, {w, 0.14f, half}, {w * 0.92f, 0.27f, half - 0.02f}, {-w * 0.92f, 0.27f, half - 0.02f}, yellow);
        mb.pushSurface(surfaces::Glass);
        mb.addQuad({-w * 0.92f, 0.27f, half - 0.02f}, {w * 0.92f, 0.27f, half - 0.02f}, {w * 0.74f, 0.43f, nose + 0.02f}, {-w * 0.74f, 0.43f, nose + 0.02f}, palette::hex("1F2A33"));
        mb.popSurface();
        for (float e : {-1.0f, 1.0f}) {
            const Vec3 a{e * w, 0.14f, half}, b{e * w * 0.92f, 0.27f, half - 0.02f}, c{e * w * 0.74f, 0.43f, nose + 0.02f}, d{e * w, 0.39f, nose}, f{e * w, 0.14f, nose};
            for (auto t : {std::pair{b, c}, std::pair{c, d}, std::pair{d, f}}) { if (e > 0) mb.addTriangle(a, t.second, t.first, body); else mb.addTriangle(a, t.first, t.second, body); }
            mb.addBox({e * w * 0.66f, 0.18f, half + 0.004f}, {0.06f, 0.03f, 0.012f}, palette::hex("F6F1DC").withAlpha(0.0f));
        }
        mb.addQuad({-w * 0.74f, 0.43f, nose + 0.02f}, {w * 0.74f, 0.43f, nose + 0.02f}, {w * 0.72f, 0.45f, nose}, {-w * 0.72f, 0.45f, nose}, palette::hex("C6CBCE"));
    }
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    for (float e : {-1.0f, 1.0f})
        for (int i = 0; i < 6; ++i) mb.addBox({e * w, 0.31f, -half + 0.13f + float(i) * (nose + half - 0.22f) / 5.0f}, {0.012f, 0.1f, 0.13f}, palette::GlassDay.withAlpha(0.06f));
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) for (float z : {-0.3f, 0.22f}) mb.addBox({e * (w + 0.003f), 0.255f, z}, {0.008f, 0.22f, 0.075f}, palette::shade(stripe, 0.1f));
}

void locomotive(MeshBuilder& mb) {
    const Color body = palette::hex("2E4F3C"), yellow = palette::hex("E8BE2C");
    constexpr float half = 0.62f;
    bogies(mb, half);
    mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.13f, 0}, {0.34f, 0.05f, half * 2}, palette::hex("2A2C30"));
    mb.addBox({0, 0.29f, -0.06f}, {0.27f, 0.27f, 0.92f}, body);
    mb.addBox({0, 0.32f, half - 0.17f}, {0.34f, 0.33f, 0.26f}, body);
    mb.addBox({0, 0.2f, half - 0.035f}, {0.335f, 0.1f, 0.02f}, yellow);
    mb.addBox({0, 0.2f, -half + 0.05f}, {0.275f, 0.1f, 0.1f}, yellow);
    mb.addBox({0, 0.445f, -0.1f}, {0.12f, 0.04f, 0.5f}, palette::hex("3B3F44"));
    mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0, 0.4f, half - 0.036f}, {0.29f, 0.1f, 0.02f}, palette::hex("1F2A33"));
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.171f, 0.4f, half - 0.17f}, {0.01f, 0.1f, 0.14f}, palette::hex("1F2A33"));
    mb.popSurface();
    for (int i = 0; i < 8; ++i) for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.137f, 0.3f, -0.42f + float(i) * 0.1f}, {0.008f, 0.16f, 0.06f}, palette::shade(body, 0.25f));
    for (float e : {-1.0f, 1.0f}) {
        mb.addBox({e * 0.12f, 0.26f, half - 0.02f}, {0.05f, 0.035f, 0.02f}, palette::hex("F6F1DC").withAlpha(0.0f));
        mb.addBox({e * 0.165f, 0.23f, -0.12f}, {0.008f, 0.09f, 0.94f}, palette::hex("9FA4A8"));
    }
}

void wagon(MeshBuilder& mb, int kind, Rng& rng) {
    constexpr float half = 0.62f;
    bogies(mb, half);
    mb.addBox({0, 0.13f, 0}, {0.3f, 0.045f, half * 2}, palette::hex("33363B"));
    const Color boxes[] = {palette::hex("2F6FB5"), palette::hex("A83A32"), palette::hex("C9822F"), palette::hex("4F7F3A"), palette::hex("B5B8BE")};
    if (kind == 0) {                                                 // containers, two to a wagon
        for (float z : {-0.31f, 0.31f}) {
            const Color c = boxes[rng.range(0, 5)];
            mb.addGroundedBox({0, 0.155f, z}, {0.32f, 0.3f, 0.59f}, c);
            for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 6; ++i) mb.addBox({e * 0.16f, 0.305f, z - 0.24f + float(i) * 0.095f}, {0.01f, 0.27f, 0.03f}, palette::shade(c, 0.14f));
        }
    } else if (kind == 1) {                                          // coal hopper
        const Color c = palette::hex("5C4A40");
        for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.155f, 0.28f, 0}, {0.02f, 0.26f, half * 1.94f}, c); mb.addBox({0, 0.28f, e * half * 0.96f}, {0.31f, 0.26f, 0.02f}, c);
            for (int i = 0; i < 6; ++i) mb.addBox({e * 0.168f, 0.28f, -0.5f + float(i) * 0.2f}, {0.012f, 0.26f, 0.025f}, palette::shade(c, 0.2f)); }
        mb.pushSurface(surfaces::Ground);
        for (int i = 0; i < 5; ++i) mb.addFacetedSphere({0, 0.36f, -0.46f + float(i) * 0.23f}, {0.14f, 0.075f, 0.17f}, 4, 9, palette::hex("1C1B1D"), 0.12f, &rng);
        mb.popSurface();
    } else if (kind == 2) {                                          // tank
        mb.pushMatrix(); mb.translate({0, 0.31f, -half * 0.94f}); mb.rotateX(90.0f);
        mb.pushSurface(surfaces::Metal); mb.addCylinder(Vec3{}, 0.15f, 0.15f, half * 1.88f, 18, palette::hex("B9BEC2"), true, true, palette::hex("B9BEC2")); mb.popSurface();
        mb.popMatrix();
        mb.addBox({0, 0.47f, 0}, {0.09f, 0.03f, 0.14f}, palette::hex("4A4D51"));
        mb.addBox({0, 0.31f, 0}, {0.304f, 0.03f, 1.1f}, palette::hex("D0452F"));
    } else {                                                         // timber
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 4 - r; ++k) {
            mb.pushMatrix(); mb.translate({(float(k) - float(3 - r) * 0.5f) * 0.078f, 0.195f + float(r) * 0.067f, -half * 0.9f}); mb.rotateX(90.0f);
            mb.addCylinder(Vec3{}, 0.039f, 0.036f, half * 1.8f, 9, palette::jitter(palette::hex("7A5B3C"), rng, 0.08f), true, true, palette::hex("D9B98A"));
            mb.popMatrix();
        }
        for (float z : {-0.45f, 0.0f, 0.45f}) for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.165f, 0.27f, z}, {0.018f, 0.26f, 0.022f}, palette::hex("4A4D51"));
    }
}

} // namespace

void Trains::initialise(int32_t seed) { rng_.reseed(seed); trains_.clear(); stations_ = 0; }

void Trains::addModels(ActorBatch& batch) {
    const Color bodies[] = {palette::hex("E6E8E9"), palette::hex("27507E"), palette::hex("8E2430")};
    const Color stripes[] = {palette::hex("1F7A6A"), palette::hex("E6E8E9"), palette::hex("E3D9C2")};
    Rng rng(4711);
    for (int i = 0; i < 3; ++i) {
        cab_[i]   = batch.add([&](MeshBuilder& mb) { coach(mb, true, bodies[i], stripes[i]); });
        coach_[i] = batch.add([&](MeshBuilder& mb) { coach(mb, false, bodies[i], stripes[i]); });
    }
    loco_ = batch.add([&](MeshBuilder& mb) { locomotive(mb); });
    for (int i = 0; i < 4; ++i) wagon_[i] = batch.add([&](MeshBuilder& mb) { wagon(mb, i, rng); });
}

void Trains::follow(const RoadNetwork& roads, const BuildingRegistry& buildings) {
    roads_ = &roads;
    const RailNetwork& rail = roads.rails();
    std::vector<Coord> all;
    std::vector<std::pair<Coord, Coord>> platforms;      // corners of each station, one tile out
    stations_ = 0;
    for (const BuildingInstance& b : buildings.buildings())
        if (b.def && b.def->id == "train_station") {
            platforms.push_back({{b.origin.x - 1, b.origin.z - 1}, {b.origin.x + b.sizeX(), b.origin.z + b.sizeZ()}});
            ++stations_;
        }
    const int w = 4096;
    (void)w;
    std::unordered_map<int64_t, int> seen;
    auto spread = [&](Coord from, std::unordered_map<int64_t, Coord>& back, std::vector<Coord>& order) {
        std::deque<Coord> q{from};
        back[key(from)] = from;
        while (!q.empty()) {
            const Coord c = q.front(); q.pop_front();
            order.push_back(c);
            const uint8_t m = rail.maskAt(c);
            for (int d = 0; d < 4; ++d) {
                if (!(m & (1u << d))) continue;
                const Coord n = c + gridmath::kNeighbours4[size_t(d)];
                if (back.count(key(n))) continue;
                back[key(n)] = c;
                q.push_back(n);
            }
        }
    };

    std::vector<Train> old = std::move(trains_);
    trains_.clear();
    rail.forEach([&](Coord start) {
        if (seen.count(key(start))) return;
        std::unordered_map<int64_t, Coord> back; std::vector<Coord> order;
        spread(start, back, order);
        for (const Coord& c : order) seen[key(c)] = 1;
        if (order.size() < 9) return;

        Train t;
        bool ends = false;
        for (const Coord& c : order) { const uint8_t m = rail.maskAt(c); ends |= (m & (m - 1)) == 0; }
        if (!ends) {
            // A circle: go round it.
            Coord prev = start, at = start;
            for (size_t i = 0; i < order.size() + 2; ++i) {
                t.path.push_back(at);
                Coord next = at;
                const uint8_t m = rail.maskAt(at);
                // Straight on where there is a choice.
                const Coord ahead = at + (at - prev);
                if (!(at == prev) && rail.has(ahead)) next = ahead;
                else for (int d = 0; d < 4; ++d) if (m & (1u << d)) { const Coord n = at + gridmath::kNeighbours4[size_t(d)]; if (!(n == prev)) { next = n; break; } }
                prev = at; at = next;
                if (at == start) { t.loop = true; break; }
            }
        }
        if (!t.loop) {
            // The two ends furthest apart.
            std::unordered_map<int64_t, Coord> b2; std::vector<Coord> o2;
            spread(order.back(), b2, o2);
            t.path.clear();
            for (Coord c = o2.back();; c = b2[key(c)]) { t.path.push_back(c); if (c == b2[key(c)]) break; }
        }
        for (const auto& p : platforms) {
            float sum = 0.0f; int n = 0;
            for (size_t i = 0; i < t.path.size(); ++i) {
                const Coord c = t.path[i];
                if (c.x >= p.first.x && c.x <= p.second.x && c.z >= p.first.z && c.z <= p.second.z) { sum += float(i); ++n; }
            }
            if (n >= 2) t.stops.push_back(sum / float(n));
        }
        std::sort(t.stops.begin(), t.stops.end());
        t.freight = t.stops.size() < 2 && rng_.chance(t.stops.empty() ? 1.0f : 0.4f);
        t.cars = std::clamp(int((float(t.path.size()) - 2.0f) * 0.45f / kCar), 2, t.freight ? 9 : 5);
        t.livery = rng_.range(0, 3);
        for (int i = 0; i < t.cars; ++i) t.wagons.push_back(rng_.range(0, 4));
        t.s = length(t) * 0.5f + 0.5f;
        // If it was already running here, it carries on from where it was.
        for (const Train& o : old)
            if (o.path == t.path) { t.s = o.s; t.speed = o.speed; t.wait = o.wait; t.way = o.way; t.passed = o.passed; t.freight = o.freight; t.livery = o.livery; t.wagons = o.wagons; t.cars = o.cars; }
        trains_.push_back(std::move(t));
    });
}

Trains::Pose Trains::pose(const Train& t, float s) const {
    const float n = float(t.path.size());
    auto on = [&](float u) {
        Vec3 p;
        if (t.loop) {
            // Run the path on past its own end so the join is as smooth as the rest.
            u = std::fmod(std::fmod(u, n) + n, n);
            std::vector<Coord> bit;
            const int k = int(u);
            for (int i = -1; i <= 2; ++i) bit.push_back(t.path[size_t((k + i + int(n)) % int(n))]);
            p = Traffic::lanePoint(*roads_, bit, u - float(k) + 1.0f, 0.0f);
        } else p = Traffic::lanePoint(*roads_, t.path, clampf(u, 0.0f, n - 1.0f), 0.0f);
        p.y = roads_->rails().heightAt(p.x, p.z);
        return p;
    };
    const Vec3 a = on(s + 0.36f), b = on(s - 0.36f);
    const float flat = std::max(0.02f, Vec3{a.x - b.x, 0, a.z - b.z}.length());
    return {(a + b) * 0.5f, std::atan2(a.x - b.x, a.z - b.z) * kRad2Deg, std::atan2(a.y - b.y, flat) * kRad2Deg};
}

void Trains::update(RoadNetwork& roads, float dt) {
    roads_ = &roads;
    roads.openCrossings();
    for (Train& t : trains_) {
        const float n = float(t.path.size()), half = length(t) * 0.5f;
        const float lo = half - 0.1f, hi = n - 1.0f - half + 0.1f;
        if (t.wait > 0.0f) t.wait -= dt;
        else {
            // The next place to stop: a station, or the end of the line.
            float gap = 1.0e9f, stop = -1.0f;
            for (float s : t.stops) {
                const float at = t.loop ? s : clampf(s, lo, std::max(lo, hi));
                float d = (at - t.s) * float(t.way);
                if (t.loop) d = std::fmod(d + n * 2.0f, n);
                if (d > -0.02f && d < gap && at != t.passed) { gap = std::max(0.0f, d); stop = at; }
            }
            bool end = false;
            if (!t.loop) { const float d = t.way > 0 ? hi - t.s : t.s - lo; if (d <= gap) { gap = std::max(0.0f, d); end = true; stop = -1.0f; } }
            const float top = t.freight ? 2.6f : 4.2f;
            const float want = std::min(top, std::sqrt(2.0f * 1.1f * gap) + 0.06f);
            t.speed += clampf(want - t.speed, -2.0f * dt, 0.8f * dt);
            const float go = std::min(t.speed * dt, gap);
            t.s += go * float(t.way);
            if (t.loop) t.s = std::fmod(t.s + n, n);
            if (gap - go < 0.015f) {
                t.speed = 0.0f;
                if (end) { t.way = -t.way; t.wait = 5.0f; t.passed = -1.0f; }
                else { t.wait = 6.0f; t.passed = stop; }
            } else if (stop < 0.0f || gap > 2.0f) t.passed = gap > 2.0f && t.passed >= 0.0f && std::fabs(t.s - t.passed) > 1.5f ? -1.0f : t.passed;
        }
        // Shut the gates ahead, under and just behind.
        const float reach = 3.0f + t.speed * 1.6f;
        for (int i = int(std::floor(t.s - half - (t.way > 0 ? 0.6f : reach))); i <= int(std::ceil(t.s + half + (t.way > 0 ? reach : 0.6f))); ++i) {
            const int k = t.loop ? ((i % int(n)) + int(n)) % int(n) : i;
            if (k < 0 || k >= int(n)) continue;
            if (roads.hasRoad(t.path[size_t(k)])) roads.closeCrossing(t.path[size_t(k)]);
        }
    }
}

void Trains::place(ActorBatch& batch) const {
    if (!roads_) return;
    for (const Train& t : trains_) {
        const float front = t.s + length(t) * 0.5f - kCar * 0.5f;
        for (int i = 0; i < t.cars; ++i) {
            const Pose p = pose(t, front - float(i) * kCar);
            const bool last = i == t.cars - 1, lead = i == 0;
            const bool flip = t.freight ? t.way < 0 : last && !lead;
            const int model = t.freight ? ((t.way > 0 ? lead : last) ? loco_ : wagon_[t.wagons[size_t(i)]]) : lead || last ? cab_[t.livery] : coach_[t.livery];
            batch.place(model, Mat4::translation(p.at) * Mat4::rotationY((p.heading + (flip ? 180.0f : 0.0f)) * kDeg2Rad) * Mat4::rotationX((flip ? p.pitch : -p.pitch) * kDeg2Rad));
        }
    }
}

void Trains::eachFront(const std::function<void(const Vec3&, float, bool)>& f) const {
    if (!roads_) return;
    for (const Train& t : trains_) {
        const Pose p = pose(t, t.s + float(t.way) * (length(t) * 0.5f - kCar * 0.5f));
        f(p.at, p.heading + (t.way < 0 ? 180.0f : 0.0f), t.freight);
    }
}

} // namespace cityscape
