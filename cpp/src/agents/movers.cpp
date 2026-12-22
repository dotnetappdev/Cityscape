#include "agents/movers.h"
#include "mesh/aircraft_mesh.h"
#include "mesh/landmarks.h"
#include "mesh/military_mesh.h"
#include "mesh/venues.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

void racer(MeshBuilder& mb, const Color& c) {
    mb.pushSurface(surfaces::Paint);
    mb.addBox({0, 0.045f, 0.0f}, {0.07f, 0.035f, 0.42f}, c);
    mb.addBox({0, 0.075f, -0.06f}, {0.055f, 0.05f, 0.2f}, c);
    mb.addBox({0, 0.04f, -0.03f}, {0.16f, 0.03f, 0.17f}, c);
    mb.addBox({0, 0.03f, 0.225f}, {0.19f, 0.01f, 0.045f}, palette::hex("F0F0EC"));
    mb.addBox({0, 0.115f, -0.2f}, {0.16f, 0.012f, 0.045f}, palette::hex("F0F0EC"));
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.078f, 0.09f, -0.2f}, {0.008f, 0.06f, 0.05f}, c);
    mb.addFacetedSphere({0, 0.098f, 0.02f}, {0.018f, 0.02f, 0.022f}, 4, 8, palette::hex("F4C52E"));
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) for (float z : {-0.145f, 0.15f}) {
        mb.pushMatrix(); mb.translate({e * 0.082f, 0.038f, z}); mb.rotateZ(90.0f);
        mb.addCylinder({0, -0.02f, 0}, 0.038f, 0.038f, 0.04f, 12, palette::hex("1B1C1F"), true, true, palette::hex("8A8D90"));
        mb.popMatrix();
    }
}

constexpr float kCycle = 78.0f;         // one landing and one departure
constexpr float kTaxiSpeed = 1.15f, kParked = 16.0f;
float turnTo(float from, float to) { return std::fmod(to - from + 540.0f, 360.0f) - 180.0f; }

} // namespace

void Movers::initialise(int32_t seed) {
    rng_.reseed(seed);
    trains_.initialise(seed ^ 0x7121);
    runways_.clear(); helis_.clear(); wings_.clear(); tracks_.clear(); crossings_.clear(); gate_.clear(); flying_.clear();
    clock_ = 0.0f;
    if (!batch_.empty()) return;
    trains_.addModels(batch_);
    plane_ = batch_.add([](MeshBuilder& mb) { aircraftmesh::airliner(mb, palette::hex("1D5C93")); });
    light_ = batch_.add(aircraftmesh::lightAircraft);
    const Color bodies[] = {palette::hex("E8EBED"), palette::hex("F0C62E"), palette::hex("A9302B"), palette::hex("515A38")};
    const Color trims[]  = {palette::hex("2456B0"), palette::hex("C8302A"), palette::hex("E8E4DA"), palette::hex("3F462C")};
    jet_ = batch_.add([](MeshBuilder& mb) { militarymesh::jet(mb, true); });
    for (int i = 0; i < 4; ++i) heliBody_[i] = batch_.add([&](MeshBuilder& mb) { aircraftmesh::helicopter(mb, bodies[i], trims[i]); });
    rotor_ = batch_.add([](MeshBuilder& mb) {
        for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.rotateY(float(i) * 90.0f); mb.addBox({0.42f, 0, 0}, {0.8f, 0.008f, 0.045f}, palette::hex("34373C")); mb.popMatrix(); }
        mb.addCylinder({0, -0.02f, 0}, 0.04f, 0.03f, 0.04f, 10, palette::hex("55595E"), true);
    });
    tailRotor_ = batch_.add([](MeshBuilder& mb) { mb.addBox(Vec3{}, {0.008f, 0.24f, 0.022f}, palette::hex("34373C")); mb.addBox(Vec3{}, {0.008f, 0.022f, 0.24f}, palette::hex("34373C")); });
    const char* teams[] = {"C8232B", "1E4FA0", "E8892B", "2E8C5A", "20242A", "D9DCDE"};
    for (int i = 0; i < 6; ++i) racer_[i] = batch_.add([&](MeshBuilder& mb) { racer(mb, palette::hex(teams[i])); });
    gateArm_ = batch_.add([](MeshBuilder& mb) {
        for (int i = 0; i < 7; ++i) mb.addBox({0, 0, 0.05f + float(i) * 0.075f}, {0.02f, 0.026f, 0.076f}, i % 2 ? palette::hex("F0F0EA") : palette::hex("CF2B25"));
        mb.addBox({0, 0, -0.06f}, {0.05f, 0.06f, 0.1f}, palette::hex("55595E"));
        mb.addBox({0.012f, 0.03f, 0.5f}, {0.014f, 0.03f, 0.03f}, palette::hex("FF3528").withAlpha(0.0f));
    });
}

void Movers::follow(const WorldGrid& grid, const RoadNetwork& roads, const BuildingRegistry& buildings) {
    mapWidth_ = float(grid.width()); mapDepth_ = float(grid.depth());
    trains_.follow(roads, buildings);
    tracks_.clear();
    std::vector<Runway> strips;
    std::vector<Heli> fleet;
    std::vector<Wing> wings;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const float a = float(b.rotation) * 90.0f * kDeg2Rad;
        const Vec3 fx{std::cos(a), 0, -std::sin(a)}, fz{std::sin(a), 0, std::cos(a)}, foot{float(b.def->sizeX), 0, float(b.def->sizeZ)};
        if (b.def->isRunway()) {
            Runway r{b.id, b.worldCentre, fx, foot.x, float(b.id % 7) * 9.0f, false, {}, {}, {}};
            // The nearest free stand on an apron laid alongside.
            float best = 1.0e9f;
            for (const BuildingInstance& p : buildings.buildings()) {
                if (!p.def || p.def->id != "airport_apron" || !p.isComplete()) continue;
                const float pa = float(p.rotation) * 90.0f * kDeg2Rad;
                const Vec3 px{std::cos(pa), 0, -std::sin(pa)}, pz{std::sin(pa), 0, std::cos(pa)};
                if (std::fabs(dot(px, fx)) < 0.9f) continue;
                const Vec3 stand = p.worldCentre + px * buildingmesh::landmarks::freeStand(p.seed) + pz * 0.2f;
                const float away = (stand - b.worldCentre).length();
                if (away > foot.x * 0.5f + 8.0f || away >= best) continue;
                best = away;
                r.hasStand = true; r.stand = stand; r.nose = pz;
                r.taxi = stand - pz * (0.2f + float(p.def->sizeZ) * 0.5f - 0.42f);
            }
            for (const Runway& o : runways_) if (o.id == b.id) r.clock = o.clock;
            strips.push_back(r);
        } else if (b.def->id == "race_track") tracks_.push_back({b.worldCentre, foot, a});
        if (b.def->id == "air_base") {
            Wing w{b.id, b.worldCentre + fz * militarymesh::airStripZ({foot.x - 0.14f, 0, foot.z - 0.14f}), fx, fz * -1.0f, foot.x, float(b.id % 5) * 11.0f};
            for (const Wing& o : wings_) if (o.id == b.id) w.clock = o.clock;
            wings.push_back(w);
        }
        const bool deck = b.def->id == "hospital", pad = b.def->id == "helipad", police = b.def->id == "police_station";
        if (deck || pad || police) {
            Heli h{};
            h.base = b.id;
            h.livery = police ? 0 : deck ? 1 : 2;
            h.pad = b.worldCentre + Vec3{0, 0.06f, 0};
            if (deck) h.pad = b.worldCentre + fx * (foot.x * 0.22f) + fz * (-foot.z * 0.24f) + Vec3{0, float(std::max(4, b.def->floors)) * 1.05f + 0.58f, 0};
            if (police) h.pad = b.worldCentre + Vec3{0, float(std::max(2, b.def->floors)) * 1.05f + 0.25f, 0};
            h.at = h.pad;
            h.wait = rng_.range(3.0f, 14.0f);
            for (const Heli& o : helis_) if (o.base == b.id) { h = o; }
            fleet.push_back(h);
        }
        if (b.def->id == "army_base")
            for (int i = 0; i < 2; ++i) {
                const Vec3 pad = militarymesh::armyPad({foot.x - 0.14f, 0, foot.z - 0.14f}, i);
                Heli h{}; h.base = -(b.id * 2 + i + 2); h.livery = 3;
                h.pad = b.worldCentre + fx * pad.x + fz * pad.z + Vec3{0, pad.y, 0}; h.at = h.pad; h.wait = rng_.range(3.0f, 10.0f) + float(i) * 9.0f;
                for (const Heli& o : helis_) if (o.base == h.base) h = o;
                fleet.push_back(h);
            }
    }
    runways_ = std::move(strips);
    helis_ = std::move(fleet);
    wings_ = std::move(wings);
    crossings_.clear();
    roads.rails().forEach([&](Coord c) { if (roads.hasRoad(c)) crossings_.push_back(c); });
    gate_.resize(crossings_.size() * 2, 0.0f);
}

std::vector<Vec3> Movers::taxiRoute(const Runway& r) {
    // Along the runway to the end, off it, down the taxiway and on to the stand.
    const Vec3 end = r.centre + r.axis * (r.length * 0.45f);
    const Vec3 out = r.nose * dot(r.taxi - r.centre, r.nose);
    return {r.centre + r.axis * (0.36f * r.length), end, end + out, r.taxi, r.stand};
}
float Movers::cycle(const Runway& r) {
    if (!r.hasStand) return kCycle;
    float d = 0.0f; const std::vector<Vec3> way = taxiRoute(r);
    for (size_t i = 1; i < way.size(); ++i) d += (way[i] - way[i - 1]).length();
    return kCycle - 14.5f + 2.0f * d / kTaxiSpeed + kParked;
}

bool Movers::plane(const Runway& r, const WorldGrid& grid, Flying& f) const {
    float t = std::fmod(r.clock, cycle(r));
    const float L = r.length;
    float s = 0.0f, up = 0.0f, pitch = 0.0f, turn = 0.0f;
    if (r.hasStand && t >= 23.5f) {
        const std::vector<Vec3> way = taxiRoute(r);
        float total = 0.0f;
        for (size_t i = 1; i < way.size(); ++i) total += (way[i] - way[i - 1]).length();
        const auto along = [&](float d) {
            d = clampf(d, 0.0f, total);
            for (size_t i = 1; i < way.size(); ++i) {
                const float leg = (way[i] - way[i - 1]).length();
                if (d <= leg || i + 1 == way.size()) return lerp(way[i - 1], way[i], leg > 0.0f ? std::min(1.0f, d / leg) : 1.0f);
                d -= leg;
            }
            return way.back();
        };
        // Averaged over its own length, so corners are swept, not snapped.
        const auto smooth = [&](float d) { Vec3 q{}; for (int k = -3; k <= 3; ++k) q += along(d + float(k) * 0.22f); return q / 7.0f; };
        const float ride = total / kTaxiSpeed;
        const float k = t - 23.5f;
        if (k < ride * 2.0f + kParked) {
            const bool in = k < ride, parked = !in && k < ride + kParked;
            const float d = in ? k * kTaxiSpeed : parked ? total : total - (k - ride - kParked) * kTaxiSpeed;
            Vec3 at = parked ? way.back() : smooth(d), dir = smooth(std::min(total, d + 0.3f)) - smooth(std::max(0.0f, d - 0.3f));
            const float leg = (way[4] - way[3]).length();
            // Pushed back off the stand tail first, then away under its own power.
            const bool backing = !in && !parked && d > total - leg;
            if (parked || dir.length() < 0.01f) dir = r.nose;
            else if (!in && !backing) dir = dir * -1.0f;
            f.at = at;
            f.at.y = grid.sampleHeight(at.x, at.z) + 0.04f;
            f.heading = std::atan2(dir.x, dir.z) * kRad2Deg;
            f.pitch = f.roll = 0.0f; f.lights = !parked; f.contrail = false;
            return true;
        }
        t = 38.0f + k - ride * 2.0f - kParked;       // lined up again: go
    }
    if (t < 17.0f) {                                    // down the glide path
        const float q = 1.0f - t / 17.0f;
        s = -0.36f * L - 82.0f * (0.6f * q + 0.4f * q * q);
        const float away = -0.36f * L - s;
        up = away < 5.0f ? away * away * 0.018f : 0.45f + (away - 5.0f) * 0.18f;
        pitch = away < 5.0f ? 5.0f * (1.0f - away / 5.0f) - 2.0f : -2.5f;
    } else if (t < 23.5f) { const float q = 1.0f - (t - 17.0f) / 6.5f; s = L * (0.36f - 0.72f * q * q); }
    else if (t < 28.0f)   { s = 0.36f * L; turn = 180.0f * std::clamp((t - 24.0f) / 3.6f, 0.0f, 1.0f); }
    else if (t < 38.0f)   { s = 0.36f * L; turn = 180.0f; }
    else if (t < 46.0f)   { const float q = (t - 38.0f) / 8.0f; s = L * (0.36f - 0.68f * q * q); turn = 180.0f; pitch = q > 0.85f ? (q - 0.85f) * 50.0f : 0.0f; }
    else if (t < 67.0f)   {
        const float k = t - 46.0f;
        s = -0.32f * L - k * (0.17f * L + 0.16f * k); turn = 180.0f;
        up = 0.11f * std::pow(k, 1.75f);
        pitch = std::min(12.0f, 7.5f + k * 2.0f);
    } else return false;
    f.at = r.centre + r.axis * s;
    const float ground = grid.sampleHeight(clampf(f.at.x, 0.0f, mapWidth_), clampf(f.at.z, 0.0f, mapDepth_));
    f.at.y = std::max(r.centre.y + 0.04f + up, up > 1.0f ? ground + 1.2f : -1.0e9f);
    f.heading = std::atan2(r.axis.x, r.axis.z) * kRad2Deg + turn;
    f.pitch = pitch; f.roll = 0.0f; f.lights = true; f.contrail = false;
    return true;
}

void Movers::update(const WorldGrid& grid, RoadNetwork& roads, const BuildingRegistry& buildings,
                    const Emergencies& emergencies, float dt) {
    (void)buildings;
    roads_ = &roads;
    clock_ += dt;
    batch_.begin();
    trains_.update(roads, dt);
    trains_.place(batch_);

    // Gates either side of each crossing, on the driver's left.
    gate_.resize(crossings_.size() * 2, 0.0f);
    for (size_t i = 0; i < crossings_.size(); ++i) {
        const Coord c = crossings_[i];
        float& g = gate_[i * 2];
        g = clampf(g + (roads.isCrossingShut(c) ? dt : -dt) * 1.1f, 0.0f, 1.0f);
        const bool roadX = roads.maskAt(c) == 0x3;
        for (float e : {-1.0f, 1.0f}) {
            const Vec3 go = roadX ? Vec3{e, 0, 0} : Vec3{0, 0, e}, left{go.z, 0, -go.x};
            Vec3 p{float(c.x) + 0.5f, 0, float(c.z) + 0.5f};
            p = p - go * 0.4f + left * 0.46f;
            p.y = roads.surfaceYAt(p.x, p.z) + 0.2f;
            const float facing = std::atan2(-left.x, -left.z);
            batch_.place(gateArm_, Mat4::translation(p) * Mat4::rotationY(facing) * Mat4::rotationX(-(1.0f - g) * 82.0f * kDeg2Rad));
        }
    }

    // Aeroplanes.
    flying_.clear();
    for (Runway& r : runways_) {
        r.clock += dt;
        Flying f;
        if (!plane(r, grid, f)) continue;
        const int model = int(r.clock / cycle(r)) % 4 == 3 ? light_ : plane_;
        batch_.place(model, Mat4::translation(f.at) * Mat4::rotationY(f.heading * kDeg2Rad) * Mat4::rotationX(-f.pitch * kDeg2Rad));
        flying_.push_back(f);
    }
    {
        // One going over, high up, every couple of minutes, wherever you are.
        const float every = 110.0f, t = std::fmod(clock_ + 40.0f, every) / 60.0f;
        if (t < 1.0f && mapWidth_ > 0.0f) {
            const float a = float(int((clock_ + 40.0f) / every) * 97 % 360) * kDeg2Rad;
            const Vec3 dir{std::sin(a), 0, std::cos(a)}, side{dir.z, 0, -dir.x};
            Flying f{Vec3{mapWidth_ * 0.5f, 44.0f, mapDepth_ * 0.5f} + dir * ((t - 0.5f) * mapWidth_ * 3.0f) + side * 18.0f, a * kRad2Deg, 0.0f, 0.0f, true, true};
            batch_.place(plane_, Mat4::translation(f.at) * Mat4::rotationY(a));
            flying_.push_back(f);
        }
    }

    // Fighter jets, two at a time: off the strip, a wide circuit, and home.
    for (Wing& w : wings_) {
        w.clock += dt;
        const float round = 64.0f, t0 = std::fmod(w.clock, round);
        const float up = std::max(0.0f, w.centre.y) + 0.05f, h = 13.0f;
        const auto at = [&](float along, float out, float high) { return w.centre + w.axis * along + w.side * out + Vec3{0, up - w.centre.y + high, 0}; };
        const float L = w.length;
        const Vec3 way[] = {at(-L * 0.42f, 0, 0), at(-L * 0.34f, 0, 0), at(L * 0.1f, 0, 0), at(L * 0.45f, 0, 0.35f), at(L * 0.45f + 14, 0, 6), at(L + 26, 8, h), at(L + 34, 34, h + 5), at(L + 6, 58, h + 7), at(-L - 10, 56, h + 5), at(-L - 38, 34, h), at(-L - 36, 8, 8.5f), at(-L - 18, 0, 4.2f), at(-L * 0.62f, 0, 0.5f), at(-L * 0.36f, 0, 0), at(L * 0.05f, 0, 0), at(L * 0.3f, 0, 0)};
        constexpr int n = int(std::size(way));
        static const float when[] = {0, 1.2f, 3.6f, 5.0f, 6.8f, 9.2f, 12.4f, 16.0f, 21.0f, 25.0f, 28.0f, 30.4f, 34.0f, 35.6f, 38.6f, 42.5f};
        for (int k = 0; k < 2; ++k) {
            const float t = t0 - float(k) * 0.9f;
            if (t < 0.0f || t > when[n - 1]) continue;
            const auto fly = [&](float q) {
                q = clampf(q, 0.0f, when[n - 1]); int i = 0; while (i < n - 2 && q > when[i + 1]) ++i;
                const Vec3 p0 = way[std::max(0, i - 1)], p1 = way[i], p2 = way[i + 1], p3 = way[std::min(n - 1, i + 2)];
                const float dt0 = std::max(0.1f, when[i + 1] - when[std::max(0, i - 1)]), dt1 = when[i + 1] - when[i], dt2 = std::max(0.1f, when[std::min(n - 1, i + 2)] - when[i]);
                const float u = (q - when[i]) / dt1, u2 = u * u, u3 = u2 * u; const Vec3 m0 = (p2 - p0) * (dt1 / dt0), m1 = (p3 - p1) * (dt1 / dt2);
                return p1 * (2 * u3 - 3 * u2 + 1) + m0 * (u3 - 2 * u2 + u) + p2 * (3 * u2 - 2 * u3) + m1 * (u3 - u2);
            };
            Vec3 p = fly(t); const Vec3 a = fly(t - 0.12f), b = fly(t + 0.12f), c = fly(t + 0.5f);
            const Vec3 v = b - a, v2 = c - b; if (v.length() < 0.001f) continue;
            const float head = std::atan2(v.x, v.z), pitch = std::atan2(v.y, std::hypot(v.x, v.z)), bend = std::remainder(std::atan2(v2.x, v2.z) - head, kTwoPi);
            const Vec3 left{std::cos(head), 0, -std::sin(head)};
            p += left * (k ? -0.42f : 0.42f) * (1.0f + std::min(2.0f, (p.y - up) * 0.3f));
            p.y = std::max(p.y, grid.sampleHeight(clampf(p.x, 0.0f, mapWidth_), clampf(p.z, 0.0f, mapDepth_)) + (p.y - up > 2.0f ? 2.5f : 0.03f));
            const float bank = p.y - up > 1.0f ? clampf(-bend * 3.2f, -1.25f, 1.25f) : 0.0f;
            batch_.place(jet_, Mat4::translation(p + Vec3{0, p.y - up < 0.3f ? -0.02f : 0.0f, 0}) * Mat4::rotationY(head) * Mat4::rotationX(-pitch) * Mat4::rotationZ(bank));
            Flying f{p, head * kRad2Deg, pitch * kRad2Deg, bank * kRad2Deg, true, false, true};
            flying_.push_back(f);
        }
    }

    // Helicopters.
    for (Heli& h : helis_) {
        const Trouble duty = h.livery == 0 ? Trouble::Crime : Trouble::Medical;
        const Incident* call = nullptr;
        if (h.livery < 2) for (const Incident& i : emergencies.incidents()) if (i.kind == duty && !i.over) { call = &i; break; }
        if (!h.out) {
            h.wait -= dt * (call ? 6.0f : 1.0f);
            h.at = h.pad;
            h.spin += dt * (h.wait < 3.0f ? (3.0f - std::max(0.0f, h.wait)) * 420.0f : std::max(0.0f, h.wait - 18.0f) * 200.0f);
            if (h.wait <= 0.0f) { h.out = true; h.legs = 3; h.target = h.pad + Vec3{0, 7.0f, 0}; }
        } else {
            h.spin += dt * 1300.0f;
            Vec3 goal = h.target;
            const Vec3 to = goal - h.at;
            const Vec3 flat{to.x, 0, to.z};
            if (h.legs > 0 && to.length() < 1.6f) {
                --h.legs;
                if (h.legs == 0) h.target = h.pad + Vec3{0, 5.0f, 0};
                else {
                    const Vec3 mid = call ? call->door : h.pad;
                    const float a = rng_.range(0.0f, kTwoPi), d = call ? 2.5f : rng_.range(12.0f, 30.0f);
                    h.target = {clampf(mid.x + std::sin(a) * d, 4.0f, mapWidth_ - 4.0f), 0, clampf(mid.z + std::cos(a) * d, 4.0f, mapDepth_ - 4.0f)};
                    h.target.y = std::max(grid.sampleHeight(h.target.x, h.target.z), 0.0f) + (call ? 7.5f : 12.0f);
                }
            } else if (h.legs == 0 && flat.length() < 0.5f) h.target = h.pad;      // straight down on to it
            const bool landing = h.legs == 0 && h.target.y < h.pad.y + 1.0f;
            Vec3 want = (h.target - h.at) * 0.55f;
            const float top = landing ? 1.3f : 6.0f, v = want.length();
            if (v > top) want = want * (top / v);
            // Climb clear before going anywhere, and stay above the rooftops.
            if (!landing && h.at.y < h.pad.y + 3.0f && h.legs > 0) want = {0, 2.2f, 0};
            const Vec3 push = (want - h.velocity) * std::min(1.0f, dt * 1.1f);
            h.velocity = h.velocity + push;
            h.at = h.at + h.velocity * dt;
            const float speed = Vec3{h.velocity.x, 0, h.velocity.z}.length();
            if (speed > 0.5f) h.heading += turnTo(h.heading, std::atan2(h.velocity.x, h.velocity.z) * kRad2Deg) * std::min(1.0f, dt * 1.6f);
            h.tiltX += (std::min(speed * 2.4f, 14.0f) - h.tiltX) * std::min(1.0f, dt * 2.0f);
            if (landing && (h.at - h.pad).length() < 0.12f) { h.out = false; h.wait = rng_.range(22.0f, 45.0f); h.velocity = {}; h.tiltX = 0.0f; }
        }
        const Mat4 t = Mat4::translation(h.at) * Mat4::rotationY(h.heading * kDeg2Rad) * Mat4::rotationX(h.tiltX * kDeg2Rad);
        batch_.place(heliBody_[h.livery], t);
        batch_.place(rotor_, t * Mat4::translation({0, 0.54f, -0.02f}) * Mat4::rotationY(std::fmod(h.spin, 360.0f) * kDeg2Rad));
        batch_.place(tailRotor_, t * Mat4::translation({0.03f, 0.47f, -0.95f}) * Mat4::rotationX(std::fmod(h.spin * 2.3f, 360.0f) * kDeg2Rad));
    }

    // Racing.
    for (const Track& k : tracks_)
        for (int i = 0; i < 6; ++i) {
            const float lap = 15.0f + float(i) * 0.16f, u = clock_ / lap - float(i) * 0.03f + std::sin(clock_ * 0.23f + float(i) * 2.0f) * 0.006f;
            const float across = std::sin(clock_ * 0.5f + float(i) * 1.7f) * 0.1f;
            const Vec3 a = venues::trackPoint(k.foot, u, across), b = venues::trackPoint(k.foot, u + 0.004f, across);
            const float cs = std::cos(k.turn), sn = std::sin(k.turn);
            auto world = [&](const Vec3& p) { return k.centre + Vec3{p.x * cs + p.z * sn, 0.045f, -p.x * sn + p.z * cs}; };
            const Vec3 p = world(a), q = world(b);
            batch_.place(racer_[i], Mat4::translation(p) * Mat4::rotationY(std::atan2(q.x - p.x, q.z - p.z)));
        }
    batch_.upload();
}

void Movers::lights(Particles& p, float night) const {
    const bool blink = std::fmod(clock_, 1.1f) < 0.12f;
    auto lamp = [&](const Vec3& at, float size, const Color& c) { p.sprite(at, size, c, 1.0f, -1.0f); };
    for (const Flying& f : flying_) {
        const float a = f.heading * kDeg2Rad;
        const Vec3 fwd{std::sin(a), 0, std::cos(a)}, left{fwd.z, 0, -fwd.x};
        if (f.jet) {
            const float climb = std::sin(f.pitch * kDeg2Rad);
            for (float e : {-0.05f, 0.05f}) for (int i = 0; i < 6; ++i) lamp(f.at - (fwd + Vec3{0, climb, 0}) * (0.66f + 0.075f * float(i)) + left * e + Vec3{0, 0.24f, 0}, 0.1f - 0.011f * float(i), i < 2 ? Color{0.7f, 0.8f, 1.0f, 0.9f} : Color{1.0f, 0.55f, 0.2f, 0.65f});
            for (int i = 0; i < 14; ++i) p.sprite(f.at - (fwd + Vec3{0, climb, 0}) * (1.2f + float(i) * 0.5f) + Vec3{0, 0.22f, 0}, 0.1f + 0.03f * float(i), Color{0.8f, 0.81f, 0.83f, 0.16f * (1.0f - float(i) / 14.0f)}, 0.0f, float(i));
            continue;
        }
        lamp(f.at + left * 1.1f + fwd * -0.4f + Vec3{0, 0.32f, 0}, 0.10f + 0.1f * night, Color{1.0f, 0.15f, 0.1f, 0.9f});
        lamp(f.at - left * 1.1f + fwd * -0.4f + Vec3{0, 0.32f, 0}, 0.10f + 0.1f * night, Color{0.15f, 1.0f, 0.35f, 0.9f});
        if (blink) lamp(f.at + Vec3{0, 0.2f, 0}, 0.35f, Color{1.0f, 1.0f, 1.0f, 0.9f});
        if (!f.contrail) lamp(f.at + fwd * 1.05f + Vec3{0, 0.2f, 0}, 0.2f + 0.4f * night, Color{1.0f, 0.95f, 0.8f, 0.7f});
        else for (int i = 0; i < 40; ++i)
            for (float e : {-0.42f, 0.42f}) {
                const float back = 1.0f + float(i) * 1.25f;
                p.sprite(f.at - fwd * back + left * e + Vec3{0, 0.2f, 0}, 0.16f + float(i) * 0.03f, Color{0.95f, 0.96f, 0.98f, 0.34f * (1.0f - float(i) / 40.0f)}, 0.0f, float(i) * 0.7f);
            }
    }
    for (const Heli& h : helis_) {
        if (!h.out && h.wait > 3.0f) continue;
        if (blink) lamp(h.at + Vec3{0, 0.06f, 0}, 0.3f, Color{1.0f, 0.2f, 0.15f, 0.9f});
        if (h.livery == 0 && night > 0.4f && h.out) {
            // The searchlight's pool on the ground.
            lamp(h.at + Vec3{0, 0.1f, 0}, 0.14f, Color{1, 1, 1, 0.8f});
        }
    }
    trains_.eachFront([&](const Vec3& at, float heading, bool freight) {
        const float a = heading * kDeg2Rad;
        const Vec3 fwd{std::sin(a), 0, std::cos(a)}, side{fwd.z, 0, -fwd.x};
        for (float e : {-0.11f, 0.11f}) lamp(at + fwd * 0.64f + side * e + Vec3{0, 0.2f, 0}, 0.07f + 0.16f * night, Color{1.0f, 0.95f, 0.8f, 0.8f});
        if (freight) for (int i = 0; i < 6; ++i) {
            const float t = std::fmod(clock_ * 0.8f + float(i) / 6.0f, 1.0f);
            p.sprite(at - fwd * (0.1f + t * 0.8f) + Vec3{0, 0.48f + t * 0.7f, 0}, 0.07f + 0.2f * t, Color{0.3f, 0.3f, 0.31f, 0.35f * (1.0f - t)}, 0.0f, float(i) * 3.0f + t);
        }
    });
    for (size_t i = 0; i < crossings_.size(); ++i) {
        if (gate_[i * 2] < 0.05f) continue;
        const bool one = std::fmod(clock_, 0.9f) < 0.45f;
        const Coord c = crossings_[i];
        lamp({float(c.x) + (one ? 0.12f : 0.88f), 0.45f + (roads_ ? roads_->surfaceYAt(float(c.x) + 0.5f, float(c.z) + 0.5f) : 0.0f), float(c.z) + (one ? 0.12f : 0.88f)}, 0.14f, Color{1.0f, 0.15f, 0.1f, 1.0f});
    }
}

std::vector<Movers::Noise> Movers::noises() const {
    std::vector<Noise> out;
    for (const Flying& f : flying_) if (f.lights) out.push_back({NoiseKind::Plane, f.at, f.contrail ? 0.15f : f.jet || f.pitch > 1.0f ? 1.0f : 0.45f});
    for (const Heli& h : helis_) if (h.out || h.wait < 2.5f) out.push_back({NoiseKind::Helicopter, h.at, 1.0f});
    trains_.eachFront([&](const Vec3& at, float, bool) { out.push_back({NoiseKind::Train, at, 1.0f}); });
    for (const Track& t : tracks_) out.push_back({NoiseKind::Racing, t.centre, 1.0f});
    return out;
}

} // namespace cityscape
