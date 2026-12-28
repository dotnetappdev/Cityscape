#include "world/region.h"
#include "math/scale.h"
#include "agents/street_life.h"
#include "agents/traffic.h"
#include "mesh/citizen_mesh.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

void tube(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c) {
    const Vec3 d = b - a; const float len = d.length();
    if (len < 1e-4f) return;
    mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg);
    mb.addCylinder(Vec3{}, r, r, len, 6, c, false); mb.popMatrix();
}
void wheel(MeshBuilder& mb, const Vec3& hub, float r, float turn) {
    const Color tyre = palette::hex("17181A"), rim = palette::hex("B9BEC2");
    for (int i = 0; i < 18; ++i) {
        const float a = float(i) / 18.0f * kTwoPi, b = float(i + 1) / 18.0f * kTwoPi;
        tube(mb, hub + Vec3{0, std::sin(a), std::cos(a)} * r, hub + Vec3{0, std::sin(b), std::cos(b)} * r, 0.0042f, tyre);
    }
    for (int i = 0; i < 7; ++i) { const float a = turn + float(i) / 7.0f * kTwoPi; tube(mb, hub, hub + Vec3{0, std::sin(a), std::cos(a)} * r, 0.0008f, rim); }
}
// Frame, wheels and pedals, to fit under a rider whose hips are at the origin in z.
void bicycle(MeshBuilder& mb, const Color& paint, float pedal, bool basket) {
    mb.pushMatrix(); mb.scale(scale::kStreet);
    const float r = 0.062f;
    const Vec3 back{0, r + 0.004f, -0.05f}, front{0, r + 0.004f, 0.155f}, crank{0, 0.058f, 0.044f}, seat{0, 0.168f, 0.002f}, head{0, 0.178f, 0.118f}, bars{0, 0.232f, 0.098f};
    const Color steel = palette::hex("8D9499"), black = palette::hex("1D1E21");
    mb.pushSurface(surfaces::Paint);
    wheel(mb, back, r, pedal); wheel(mb, front, r, pedal * 1.1f);
    tube(mb, crank, seat, 0.0042f, paint); tube(mb, crank, head - Vec3{0, 0.02f, 0}, 0.0048f, paint); tube(mb, seat - Vec3{0, 0.018f, 0}, head, 0.0042f, paint);
    for (float e : {-1.0f, 1.0f}) { const Vec3 o{e * 0.008f, 0, 0}; tube(mb, back + o, crank + o, 0.003f, paint); tube(mb, back + o, seat - Vec3{0, 0.02f, 0} + o * 0.5f, 0.0026f, paint); tube(mb, front + o, head - Vec3{0, 0.024f, 0} + o * 0.6f, 0.0032f, steel); }
    tube(mb, head - Vec3{0, 0.03f, 0}, bars, 0.004f, steel); tube(mb, bars - Vec3{0.055f, 0, 0.012f}, bars, 0.0035f, steel); tube(mb, bars, bars + Vec3{0.055f, 0, -0.012f}, 0.0035f, steel);
    mb.addFacetedSphere(seat + Vec3{0, 0.006f, 0}, {0.014f, 0.007f, 0.026f}, 5, 8, black);
    for (int s = 0; s < 2; ++s) { const float a = pedal + float(s) * kPi, e = s ? 1.0f : -1.0f; const Vec3 tip = crank + Vec3{e * 0.012f, std::cos(a) * 0.0255f, std::sin(a) * 0.0255f}; tube(mb, crank + Vec3{e * 0.01f, 0, 0}, tip, 0.0024f, steel); mb.addBox(tip + Vec3{e * 0.008f, 0, 0}, {0.016f, 0.005f, 0.018f}, black); }
    if (basket) { mb.addBox(front + Vec3{0, 0.105f, 0.012f}, {0.056f, 0.038f, 0.04f}, palette::hex("8A6236")); }
    mb.addPanel(front + Vec3{0, 0.088f, 0.012f}, 0.012f, 0.012f, palette::hex("FFF3CF").withAlpha(0.0f));
    mb.popSurface();
    mb.popMatrix();
}
void shelter(MeshBuilder& mb, const Color& line) {
    mb.pushMatrix(); mb.scale(scale::kStreet);
    // Faces the road, which is +Z here. Slim, to leave room to walk past.
    const Color frame = palette::hex("2E3438"), glass = palette::hex("9FB8C2");
    mb.pushSurface(surfaces::Paint);
    for (float e : {-0.19f, 0.19f}) mb.addGroundedBox({e, 0, -0.045f}, {0.012f, 0.44f, 0.012f}, frame);
    mb.addBox({0, 0.445f, -0.005f}, {0.42f, 0.014f, 0.12f}, frame); mb.addBox({0, 0.455f, -0.005f}, {0.40f, 0.008f, 0.11f}, line);
    mb.addBox({0, 0.09f, -0.032f}, {0.3f, 0.01f, 0.035f}, palette::hex("9A7A50"));
    mb.addGroundedBox({0.255f, 0, 0.0f}, {0.012f, 0.56f, 0.012f}, frame); mb.addBox({0.255f, 0.52f, 0.0f}, {0.075f, 0.085f, 0.012f}, line); mb.addBox({0.255f, 0.525f, 0.0f}, {0.05f, 0.028f, 0.015f}, palette::hex("F7F7F4"));
    mb.popSurface();
    mb.addBox({0, 0.25f, -0.047f}, {0.36f, 0.3f, 0.004f}, glass);
    mb.popMatrix();
}
float half(RoadClass r) { return r == RoadClass::Avenue ? 0.43f : r == RoadClass::Boulevard ? RoadNetwork::kWideHalf : r == RoadClass::Highway ? 0.475f : r == RoadClass::Bridge ? 0.40f : r == RoadClass::Dirt ? 0.33f : 0.37f; }

} // namespace

void StreetLife::initialise(const WorldGrid& grid, int32_t seed) {
    rng_.reseed(seed); finder_.initialise(grid.width(), grid.depth()); bikes_.clear(); stops_.clear();
}

void StreetLife::follow(const WorldGrid& grid, const RoadNetwork& roads, const Districts& districts, const BusLines& lines, int people) {
    streets_.clear(); lanes_.clear();
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            if (!roads.isDrivable(c) || roads.classAt(c) == RoadClass::Highway) continue;
            streets_.push_back(c);
            if (districts.has(c, Policy::CycleLanes)) lanes_.push_back(c);
        }
    const float share = streets_.empty() ? 0.0f : float(lanes_.size()) / float(streets_.size());
    const int want = streets_.size() < 12 ? 0 : std::min({90, people / 60 + int(float(people) * 0.045f * share), int(streets_.size()) / 6});
    while (int(bikes_.size()) > want) bikes_.pop_back();
    while (int(bikes_.size()) < want) { Bike b; b.id = nextId_++; b.look = rng_.range(0, kLooks); b.top = rng_.range(0.95f, 1.45f); b.retry = rng_.range(0.0f, 2.0f); bikes_.push_back(std::move(b)); }
    for (Bike& b : bikes_) for (const Coord& c : b.path) if (!roads.isDrivable(c)) { b.path.clear(); break; }

    stops_.clear();
    std::vector<Coord> path;
    for (int l = 0; l < BusLines::kMost; ++l) {
        const BusLine& line = lines.line[l];
        for (size_t i = 0; i < line.stops.size(); ++i) {
            const Coord c = line.stops[i];
            if (!roads.isDrivable(c)) continue;
            // On the side the bus pulls up.
            Vec3 way{0, 0, 1};
            const uint8_t m = roads.maskAt(c); if (m & 3u) way = {1, 0, 0};
            if (line.stops.size() > 1) { const Coord from = line.stops[(i + line.stops.size() - 1) % line.stops.size()]; if (finder_.find(roads, from, c, false, path) && path.size() > 1) { const Coord p = path[path.size() - 2]; way = {float(c.x - p.x), 0, float(c.z - p.z)}; } }
            const Vec3 kerb = Vec3{-way.z, 0, way.x} * region::side();
            Vec3 at = c.centre() + kerb * (half(roads.classAt(c)) + 0.075f) - way * 0.1f; at.y = roads.walkYAt(at.x, at.z);
            stops_.push_back({at, std::atan2(-kerb.x, -kerb.z), l, i < line.waiting.size() ? line.waiting[i] : 0});
        }
    }
}

bool StreetLife::route(const RoadNetwork& roads, Bike& b) {
    if (streets_.empty()) return false;
    const bool on = b.path.size() >= 2;
    for (int k = 0; k < 5; ++k) {
        const auto any = [&] { const auto& from = !lanes_.empty() && rng_.chance(0.75f) ? lanes_ : streets_; return from[size_t(rng_.range(0, int(from.size())))]; };
        const Coord a = on ? b.path.back() : any(), to = any();
        const int far = gridmath::manhattan(a, to);
        std::vector<Coord> found;
        if (far < 5 || far > 45 || !finder_.find(roads, a, to, false, found) || found.size() < 4) continue;
        if (on) {
            if (found[1] == b.path[b.path.size() - 2]) continue;
            const size_t keep = std::min<size_t>(b.path.size(), 4);
            std::vector<Coord> joined(b.path.end() - std::ptrdiff_t(keep), b.path.end());
            b.s -= float(b.path.size() - keep); joined.insert(joined.end(), found.begin() + 1, found.end()); b.path = std::move(joined);
        } else { b.path = std::move(found); b.s = 0.2f; b.speed = 0; }
        return true;
    }
    return false;
}

void StreetLife::update(const RoadNetwork& roads, const Traffic& traffic, const Vec3& eye, float dt) {
    if (batch_.empty()) {
        const char* paints[] = {"C8372D", "2B62A8", "1F2326", "2E8B57", "E8E4DA", "E0A021", "6B4E9B", "3D9DB5"};
        for (int l = 0; l < kLooks; ++l)
            for (int t = 0; t < kTurns; ++t) {
                const int id = batch_.add([&](MeshBuilder& mb) {
                    bicycle(mb, palette::hex(paints[l]), float(t) / float(kTurns) * kTwoPi, l % 3 == 0);
                    citizenmesh::build(mb, l == 5 ? CitizenRole::Student : CitizenRole::Resident, 9100 + l * 37, citizenmesh::kRide + t, 1);
                });
                if (l == 0 && t == 0) bikes0_ = id;
            }
        for (int l = 0; l < BusLines::kMost; ++l) shelter_[l] = batch_.add([&](MeshBuilder& mb) { shelter(mb, palette::hex(BusLines::colour(l))); });
        for (int i = 0; i < 6; ++i) people_[i] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, i == 4 ? CitizenRole::Student : CitizenRole::Resident, 5200 + i * 53); });
    }
    batch_.begin();
    for (Bike& b : bikes_) {
        if (b.path.size() < 2 || b.s > float(b.path.size()) - 2.2f) {
            b.retry -= dt;
            if (b.retry <= 0.0f && !route(roads, b)) { b.retry = rng_.range(0.4f, 1.6f); if (b.path.size() < 2 || b.s > float(b.path.size()) - 1.3f) b.path.clear(); }
            if (b.path.size() < 2) continue;
        }
        const int here = std::clamp(int(std::floor(b.s + 0.5f)), 0, int(b.path.size()) - 1); int next = std::min(here + 1, int(b.path.size()) - 1);
        float want = b.top * 0.68f;
        const Coord a = b.path[size_t(here)]; Coord n = b.path[size_t(next)]; if (roads.isShoulder(n) && here + 2 < int(b.path.size())) { n = b.path[size_t(++next)]; }
        const float line = float(next) - 0.62f - (roads.isJunction(n) ? roads.setBack(n, a.x != n.x) : 0.0f) - b.s;
        if (next > here && line > -0.02f && line < 0.4f && ((roads.isSignalised(n) && traffic.signal(roads, n, a.x == n.x) != Traffic::Light::Green) || roads.isCrossingShut(n))) want = 0.0f;
        if (traffic.kerbTaken(b.at, b.heading)) want = 0.0f;
        // Hang back behind anyone slower.
        for (const Bike& o : bikes_) {
            const float h = b.heading * kDeg2Rad; const Vec3 d{o.at.x - b.at.x, 0, o.at.z - b.at.z}; const float ahead = d.x * std::sin(h) + d.z * std::cos(h);
            if (&o != &b && ahead > 0.0f && ahead < 0.24f && d.length() < 0.25f && std::fabs(o.heading - b.heading) < 40.0f) want = std::min(want, o.speed * 0.9f);
        }
        b.speed += clampf(want - b.speed, -2.2f * dt, 0.7f * dt); b.speed = std::max(0.0f, b.speed);
        b.s += b.speed * dt; b.turned += b.speed * dt / (0.21f * scale::kStreet);
        b.lane += clampf(half(roads.isWide(a) ? RoadClass::Street : roads.classAt(a)) - 0.055f - b.lane, -0.12f * dt, 0.12f * dt);
        const Vec3 f = Traffic::lanePoint(roads, b.path, b.s + 0.055f, b.lane), r = Traffic::lanePoint(roads, b.path, b.s - 0.055f, b.lane);
        b.at = (f + r) * 0.5f; const float fy = roads.surfaceYAt(f.x, f.z), ry = roads.surfaceYAt(r.x, r.z); b.at.y = (fy + ry) * 0.5f;
        if ((f - r).length() > 0.012f) b.heading = std::atan2(f.x - r.x, f.z - r.z) * kRad2Deg;
        if ((b.at - eye).length() > 85.0f) continue;
        const int turn = ((int(std::floor(b.turned * float(kTurns))) % kTurns) + kTurns) % kTurns;
        batch_.place(bikes0_ + b.look * kTurns + turn, Mat4::translation(b.at) * Mat4::rotationY(b.heading * kDeg2Rad) * Mat4::rotationX(-std::atan2(fy - ry, 0.11f)));
    }
    int k = 0;
    for (const Stop& s : stops_) {
        const Mat4 t = Mat4::translation(s.at) * Mat4::rotationY(s.facing);
        batch_.place(shelter_[s.line], t);
        if ((s.at - eye).length() > 60.0f) { k += 5; continue; }
        for (int i = 0; i < s.waiting; ++i, ++k) batch_.place(people_[k % 6], t * Mat4::translation({(-0.14f + 0.1f * float(i)) * scale::kStreet, 0, 0.007f + 0.012f * float(k % 3)}) * Mat4::rotationY(float(k * 37 % 90 - 45) * kDeg2Rad));
    }
    batch_.upload();
}

std::vector<StreetLife::Rider> StreetLife::riders() const {
    std::vector<Rider> out;
    for (const Bike& b : bikes_) if (b.path.size() >= 2) out.push_back({b.id, b.at, b.heading});
    return out;
}

void StreetLife::buildRoutes(const RoadNetwork& roads, const BusLines& lines) {
    mb_.clear();
    std::vector<Coord> path;
    for (int l = 0; l < BusLines::kMost; ++l) {
        const BusLine& line = lines.line[l];
        const Color c = palette::hex(BusLines::colour(l));
        const size_t n = line.stops.size(), legs = n < 2 ? 0 : lines.drawing == l ? n - 1 : n;
        const float side = 0.06f + 0.05f * float(l);
        for (size_t i = 0; i < legs; ++i) {
            if (!finder_.find(roads, line.stops[i], line.stops[(i + 1) % n], false, path) || path.size() < 2) continue;
            Vec3 last{}; bool have = false;
            for (float s = 0.0f; s <= float(path.size()) - 1.0f; s += 0.125f) {
                Vec3 p = Traffic::lanePoint(roads, path, s, side); p.y = roads.surfaceYAt(p.x, p.z) + 0.09f;
                if (have) { const Vec3 d = p - last; const float len = Vec3{d.x, 0, d.z}.length(); if (len > 0.001f && len < 0.5f) { const Vec3 w = Vec3{d.z, 0, -d.x} / len * 0.055f; mb_.addQuad(last - w, p - w, p + w, last + w, c); mb_.addQuad(last + w, p + w, p - w, last - w, c); } }
                last = p; have = true;
            }
        }
        for (const Coord& s : line.stops) { const Vec3 p{float(s.x) + 0.5f, roads.surfaceY(s) + 0.1f, float(s.z) + 0.5f}; mb_.addCylinder(p, 0.36f, 0.36f, 0.05f, 24, c, true); mb_.addCylinder(p + Vec3{0, 0.05f, 0}, 0.22f, 0.22f, 0.02f, 20, palette::hex("FFFFFF"), true); }
    }
    mb_.toMesh(routes_, true);
}

} // namespace cityscape
