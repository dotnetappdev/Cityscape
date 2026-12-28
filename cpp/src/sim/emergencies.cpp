#include "sim/emergencies.h"
#include "agents/traffic.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace cityscape {
namespace {

constexpr float kTilesPerHour = 32.0f;     // sirens on, about 4 tiles a second at 1x

ServiceKind serviceFor(Trouble k) {
    return k == Trouble::Crime ? ServiceKind::Police : k == Trouble::Fire ? ServiceKind::Fire : ServiceKind::Health;
}

bool isStation(const BuildingInstance& b, Trouble k) {
    return b.def && b.isComplete() && b.def->service == serviceFor(k) && b.def->jobs > 0;
}

} // namespace

void Emergencies::initialise(const WorldGrid& grid, int32_t seed) {
    pathfinder_.initialise(grid.width(), grid.depth());
    rng_.reseed(seed);
    incidents_.clear();
    responders_.clear(); credit_.clear(); volunteer_ = {};
    nextId_ = 1;
    for (int k = 0; k < int(Trouble::Count); ++k) answered_[k] = missed_[k] = 0;
}

Incident* Emergencies::find(int id) {
    for (Incident& i : incidents_) if (i.id == id) return &i;
    return nullptr;
}

bool Emergencies::begin(Trouble kind, BuildingRegistry& buildings, int32_t building) {
    if (building < 0 || size_t(building) >= buildings.mutableBuildings().size()) return false;
    BuildingInstance& b = buildings.mutableBuildings()[size_t(building)];
    if (!b.def || !b.isComplete() || !b.frontDoor.valid()) return false;
    for (const Incident& i : incidents_) if (i.building == building && !i.over) return false;

    Incident call;
    call.id = nextId_++;
    call.kind = kind;
    call.building = building;
    // The door is in the middle of the front, and the road is just beyond it.
    const float a = float(b.rotation) * 90.0f * kDeg2Rad;
    const Vec3 out{std::sin(a), 0.0f, std::cos(a)};
    call.door = b.worldCentre + out * (float(b.def->sizeZ) * 0.5f + 0.05f);
    const Vec3 kerb = b.worldCentre + out * (float(b.def->sizeZ) * 0.5f + 0.5f);
    call.road = {int(std::floor(kerb.x)), int(std::floor(kerb.z))};
    call.work = kind == Trouble::Crime ? rng_.range(0.8f, 1.6f) : rng_.range(0.6f, 1.1f);
    if (kind == Trouble::Fire) { b.onFire = true; b.fireIntensity = 0.38f; }
    incidents_.push_back(call);

    if (announce) {
        std::string where = b.def->displayName;
        where[0] = char(std::tolower(where[0]));
        const std::string a = std::string("aeiou").find(where[0]) != std::string::npos ? "an " : "a ";
        if (kind == Trouble::Fire)         announce("Fire!", (a == "an " ? "An " : "A ") + where + " is burning", b.worldCentre, 3);
        else if (kind == Trouble::Crime)   announce("Break-in", "Someone called from " + a + where, b.worldCentre, 2);
        else                               announce("Ambulance called", "Someone is ill at " + a + where, b.worldCentre, 2);
    }
    return true;
}

void Emergencies::strike(const BuildingRegistry& buildings, BuildingRegistry& target,
                         const CoverageFields& fields, const CityState& city, float hours) {
    int open[int(Trouble::Count)] = {};
    for (const Incident& i : incidents_) if (!i.over) ++open[int(i.kind)];
    const int most = 1 + city.population / 700;

    const auto& all = buildings.buildings();
    if (all.empty()) return;
    // Sampled rather than walked: a handful of tries, each worth more.
    const int tries = 6;
    const float worth = float(all.size()) / float(tries) * hours;
    for (int i = 0; i < tries; ++i) {
        const BuildingInstance& b = all[size_t(rng_.range(0, int(all.size())))];
        if (!b.def || !b.isComplete() || b.occupants + b.staffedJobs <= 0) continue;
        const Coord c{int(b.worldCentre.x), int(b.worldCentre.z)};
        // Patrols put burglars off and inspections catch bad wiring, so cover
        // prevents as well as cures.
        const float fire  = 0.00013f * (1.5f - fields.fire(c)) * (b.def->category == BuildCategory::Industry ? 2.0f : 1.0f) * (2.0f - b.condition) * (city.districts.has(c, Policy::SmokeAlarms) ? 0.35f : 1.0f);
        const float crime = 0.00019f * (1.6f - fields.police(c)) * (1.0f + city.unemployment()) * (city.districts.has(c, Policy::Watch) ? 0.4f : 1.0f);
        const float ill   = 0.000016f * float(b.occupants + b.staffedJobs) * (1.4f - 0.5f * fields.health(c));
        if (open[int(Trouble::Fire)] < most && rng_.chance(fire * worth))
            { if (begin(Trouble::Fire, target, b.id)) ++open[int(Trouble::Fire)]; }
        else if (open[int(Trouble::Crime)] < most && rng_.chance(crime * worth))
            { if (begin(Trouble::Crime, target, b.id)) ++open[int(Trouble::Crime)]; }
        else if (open[int(Trouble::Medical)] < most && rng_.chance(ill * worth))
            { if (begin(Trouble::Medical, target, b.id)) ++open[int(Trouble::Medical)]; }
    }
}

void Emergencies::reach(const RoadNetwork& roads, const BuildingRegistry& buildings, Incident& call) const {
    // A pump house faces the water. Crews pull up on whatever road it has.
    if (!roads.hasRoad(call.road)) {
        const BuildingInstance& b = buildings.buildings()[size_t(call.building)];
        call.road = b.frontDoor;
        const Vec3 road{float(call.road.x) + 0.5f, b.worldCentre.y, float(call.road.z) + 0.5f};
        call.door = {clampf(road.x, float(b.origin.x), float(b.origin.x + b.sizeX())), b.worldCentre.y,
                     clampf(road.z, float(b.origin.z), float(b.origin.z + b.sizeZ()))};
    }
    call.road = roads.spineOf(call.road);
}

bool Emergencies::withYou(const Incident& call) const {
    if (!volunteer_.on || !volunteer_.stopped || volunteer_.kind != call.kind) return false;
    const auto near = [&](float x, float z) { return std::hypot(volunteer_.at.x - x, volunteer_.at.z - z) < 1.35f; };
    return near(float(call.road.x) + 0.5f, float(call.road.z) + 0.5f) || near(call.door.x, call.door.z);
}

int Emergencies::claim(Trouble kind, const Vec3& from) {
    Incident* best = nullptr; float least = 1e9f;
    for (Incident& i : incidents_) if (!i.over && i.kind == kind) { const float d = std::hypot(i.door.x - from.x, i.door.z - from.z) + (i.sent > 0 ? 40.0f : 0.0f); if (d < least) { least = d; best = &i; } }
    if (!best) return 0; best->yours = true; return best->id;
}

bool Emergencies::dispatch(const RoadNetwork& roads, const BuildingRegistry& buildings, Incident& call) {
    reach(roads, buildings, call);
    // Nearest first, by straight line; the route decides if it can get there.
    std::vector<std::pair<int, const BuildingInstance*>> near;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!isStation(b, call.kind) || b.staffedJobs <= 0 || !b.hasPower || !b.frontDoor.valid()) continue;
        int out = 0;
        for (const Responder& r : responders_) out += r.station == b.id;
        const int fleet = b.def->serviceRadius > 20.0f ? 4 : 2;
        if (out < fleet) near.push_back({gridmath::manhattan(b.frontDoor, call.road), &b});
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < near.size() && i < 3; ++i) {
        Responder r;
        r.kind = call.kind;
        r.station = near[i].second->id;
        r.incident = call.id;
        r.id = nextCrew_++;
        if (!pathfinder_.find(roads, near[i].second->frontDoor, call.road, false, r.path)) continue;
        r.position = {float(r.path[0].x) + 0.5f, 0.0f, float(r.path[0].z) + 0.5f};
        responders_.push_back(std::move(r));
        ++call.sent;
        return true;
    }
    return false;
}

// Home again: on the way they are facing if a street leads round, and only
// where it does not by turning in the road.
void Emergencies::homeward(const RoadNetwork& roads, Responder& r) {
    r.state = Responder::State::Returning; r.arrived = false; ++r.trip;
    const size_t here = std::min(size_t(r.along + 0.5f), r.path.size() - 1);
    if (here > 0) {
        const Coord from = r.path[here], back = r.path[here - 1], home = r.path.front(); std::vector<Coord> best;
        for (const Coord& step : gridmath::kNeighbours4) {
            const Coord n = from + step; std::vector<Coord> round;
            if (n == back || !roads.isDrivable(n) || !pathfinder_.find(roads, n, home, false, round) || round.size() < 2 || round[1] == from || round.size() > 90) continue;
            if (best.empty() || round.size() < best.size()) best = std::move(round);
        }
        if (!best.empty()) {
            // A few tiles of where they have been, so the line they are on does not shift.
            const size_t keep = std::min<size_t>(here, 3); r.along -= float(here - keep);
            r.path = std::vector<Coord>(r.path.begin() + std::ptrdiff_t(here - keep), r.path.begin() + std::ptrdiff_t(here + 1)); r.path.insert(r.path.end(), best.begin(), best.end());
            return;
        }
    }
    r.path.resize(here + 1);
    std::reverse(r.path.begin(), r.path.end());
    r.along = 0.0f;
}

void Emergencies::burnDown(WorldGrid& grid, BuildingRegistry& buildings, BuildingInstance& b) {
    const ZoneType was = b.def->isGrowable ? b.def->growsIn : ZoneType::None;
    const Coord at = b.origin;
    const int sx = b.sizeX(), sz = b.sizeZ();
    if (announce) announce("Burnt down", "No crew reached the " + b.def->displayName + " in time", b.worldCentre, 3);
    b.onFire = false;
    buildings.demolish(grid, at);
    // The plot is still zoned, so somebody will build there again.
    if (was != ZoneType::None)
        for (int z = at.z; z < at.z + sz; ++z)
            for (int x = at.x; x < at.x + sx; ++x)
                if (grid.inBounds(x, z)) grid.at(x, z).zone = was;
}

void Emergencies::update(WorldGrid& grid, const RoadNetwork& roads, BuildingRegistry& buildings,
                         const CoverageFields& fields, CityState& city, float hours) {
    if (hours <= 0.0f) return;
    hours_ += hours;
    strike(buildings, buildings, fields, city, hours);

    for (float& u : city.unanswered) u = std::max(0.0f, u - hours * 0.02f);
    auto finish = [&](Incident& call, bool helped) {
        call.over = true; if (helped && withYou(call)) credit_.push_back(call.id);
        ++(helped ? answered_ : missed_)[int(call.kind)];
        float& u = city.unanswered[int(call.kind)];
        u = helped ? std::max(0.0f, u - 0.1f) : std::min(1.0f, u + 0.34f);
        for (Responder& r : responders_)
            if (r.incident == call.id && r.state != Responder::State::Returning) {
                homeward(roads, r);
            }
    };

    for (Incident& call : incidents_) {
        if (call.over) continue;
        call.age += hours;
        BuildingInstance& b = buildings.mutableBuildings()[size_t(call.building)];
        if (!b.def) { finish(call, false); continue; }
        if (!roads.hasRoad(call.road)) reach(roads, buildings, call);
        const int here = call.onScene + (withYou(call) ? 2 : 0);       // you put your back into it

        const int wanted = call.kind == Trouble::Fire && b.fireIntensity > 0.5f ? 2 : 1;
        if (call.sent < wanted && call.age >= call.nextTry && !(call.yours && volunteer_.on && call.age < 4.0f) && !withYou(call)) {
            const bool first = call.sent == 0;
            const bool went = dispatch(roads, buildings, call);
            if (!went && first && call.nextTry == 0.0f && announce) {
                static const char* none[] = {"No police free to go. Build a police post nearer",
                                             "No fire engine free to go. Build a fire post nearer",
                                             "No ambulance free to go. Build a clinic nearer"};
                announce("Nobody can come", none[int(call.kind)], b.worldCentre, 3);
            }
            call.nextTry = call.age + 0.5f;
        }

        if (call.kind == Trouble::Fire) {
            b.fireIntensity += hours * (here > 0 ? -0.28f * float(here) : 0.13f);
            b.fireIntensity = std::min(b.fireIntensity, 1.0f);
            b.condition -= std::max(0.0f, b.fireIntensity) * 0.075f * hours;
            if (b.fireIntensity <= 0.0f) {
                b.onFire = false; b.fireIntensity = 0.0f;
                b.condition = std::max(b.condition, 0.05f);
                finish(call, true);
                if (announce) announce("Fire out", "The crew saved the " + b.def->displayName, b.worldCentre, 1);
            } else if (b.condition <= 0.0f) {
                burnDown(grid, buildings, b);
                finish(call, false);
            } else if (b.fireIntensity > 0.85f && here == 0 && incidents_.size() < 12 && rng_.chance(0.035f * hours)) {
                // Left to itself it reaches the house next door.
                const Coord n{b.origin.x + rng_.range(-3, b.sizeX() + 3), b.origin.z + rng_.range(-3, b.sizeZ() + 3)};
                const BuildingInstance* next = buildings.at(n);
                if (next && next->id != b.id && !next->onFire) { begin(Trouble::Fire, buildings, next->id); break; }
            }
            continue;
        }
        if (here > 0) call.work -= hours * float(here);
        if (call.work <= 0.0f) finish(call, true);
        else if (call.age > (call.kind == Trouble::Crime ? 6.0f : 8.0f) + (call.yours ? 3.0f : 0.0f) && here == 0) {
            if (announce) {
                if (call.kind == Trouble::Crime) announce("They got away", "Police did not reach the " + b.def->displayName + " in time", b.worldCentre, 2);
                else announce("No ambulance came", "They had to make their own way to be seen", b.worldCentre, 2);
            }
            if (call.kind == Trouble::Crime) city.funds -= 150;
            finish(call, false);
        }
    }

    // Drive.
    for (Responder& r : responders_) {
        const float end = float(r.path.size()) - 1.0f;
        if (r.state != Responder::State::Working && !r.driven) {
            const float pace = r.state == Responder::State::Going ? 1.0f : 0.6f;
            r.along = std::min(end, r.along + hours * kTilesPerHour * pace);
        }
        // Near the middle of the road, past whatever is pulled over.
        if (!r.driven) {
            const Vec3 f = Traffic::lanePoint(roads, r.path, std::min(end, r.along + 0.3f), 0.09f);
            const Vec3 b = Traffic::lanePoint(roads, r.path, std::max(0.0f, r.along - 0.3f), 0.09f);
            r.position = (f + b) * 0.5f;
            r.position.y = (roads.surfaceYAt(f.x, f.z) + roads.surfaceYAt(b.x, b.z)) * 0.5f;
            if ((f - b).length() > 0.05f) r.heading = std::atan2(f.x - b.x, f.z - b.z) * kRad2Deg;
        }

        if ((r.along >= end - 0.06f || r.arrived) && r.state == Responder::State::Going) {
            r.state = Responder::State::Working;
            if (Incident* call = find(r.incident)) ++call->onScene;
        }
    }
    responders_.erase(std::remove_if(responders_.begin(), responders_.end(), [](const Responder& r) {
        return r.state == Responder::State::Returning && r.along >= float(r.path.size()) - 1.06f; }), responders_.end());
    incidents_.erase(std::remove_if(incidents_.begin(), incidents_.end(), [](const Incident& i) { return i.over; }), incidents_.end());
    buildings.refresh(grid);
}

} // namespace cityscape
