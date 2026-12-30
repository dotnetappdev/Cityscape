#include "agents/traffic.h"
#include "save/save_game.h"
#include "buildings/building_database.h"

#include <utility>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <type_traits>

namespace fs = std::filesystem;

namespace cityscape {

// Everything here is either a plain number or a run of them, written low byte
// first on every machine the game runs on.
constexpr uint32_t kSaveVersion = 17;     // 17: the mini golf score. 16: weather and clock switches. 14: money in the bank. 13: a home of your own. 12: which country. 11: household books, genes, graves. 2: buses. 3: railways. 4: bands. 5: travel, forces. 6: space. 7: districts, bus lines, funfair, matches, families. 8: disasters, junctions. 9: disaster switches, the player. 10: ages, other worlds

struct SaveAccess {
    struct Out {
        std::vector<uint8_t> bytes;
        template <typename T> void put(const T& v) {
            static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "write fields one at a time");
            const auto* p = reinterpret_cast<const uint8_t*>(&v);
            bytes.insert(bytes.end(), p, p + sizeof(T));
        }
        void put(const std::string& s) { put(uint32_t(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); }
        void put(const Vec3& v) { put(v.x); put(v.y); put(v.z); }
        void put(const Coord& c) { put(int32_t(c.x)); put(int32_t(c.z)); }
        template <typename T> void run(const std::vector<T>& v) {
            put(uint32_t(v.size()));
            const auto* p = reinterpret_cast<const uint8_t*>(v.data());
            bytes.insert(bytes.end(), p, p + v.size() * sizeof(T));
        }
    };
    struct In {
        const uint8_t* at; const uint8_t* end; uint32_t version = 0; bool ok = true;
        bool need(size_t n) { if (size_t(end - at) < n) ok = false; return ok; }
        template <typename T> void get(T& v) { if (need(sizeof(T))) { std::memcpy(&v, at, sizeof(T)); at += sizeof(T); } }
        void get(std::string& s) {
            uint32_t n = 0; get(n);
            if (need(n)) { s.assign(reinterpret_cast<const char*>(at), n); at += n; }
        }
        void get(Vec3& v) { get(v.x); get(v.y); get(v.z); }
        void get(Coord& c) { int32_t x = 0, z = 0; get(x); get(z); c = {x, z}; }
        template <typename T> void run(std::vector<T>& v, size_t expected) {
            uint32_t n = 0; get(n);
            if (n != expected) { ok = false; return; }
            if (need(n * sizeof(T))) { v.resize(n); std::memcpy(v.data(), at, n * sizeof(T)); at += n * sizeof(T); }
        }
    };

    // One list of fields for both directions, so they cannot drift apart.
    template <typename S, typename F> static void state(S& c, uint32_t version, F&& f) {
        f(c.elapsedDays); f(c.clockOffset); f(c.year); f(c.month); f(c.hour); f(c.season01);
        f(c.funds); f(c.happiness); f(c.level); f(c.xp); f(c.xpForNextLevel);
        f(c.population); f(c.jobs); f(c.employed);
        f(c.budget.taxResidential); f(c.budget.taxCommercial); f(c.budget.taxIndustrial);
        for (auto& v : c.budget.funding) f(v);
        for (auto& v : c.budget.loanDaysLeft) f(v);
        for (auto& v : c.unanswered) f(v);
        if (version >= 2) { f(c.budget.cityBuses); f(c.budget.schoolBuses); }
    }
    template <typename B, typename F> static void building(B& b, F&& f) {
        f(b.id); f(b.rotation); f(b.seed); f(b.buildProgress); f(b.staffedJobs); f(b.occupants);
        f(b.visitsToday); f(b.visitsYesterday); f(b.takingsToday); f(b.takingsYesterday);
        f(b.hasPower); f(b.hasWater); f(b.hasSewage); f(b.hasRoadAccess); f(b.darkFor); f(b.condition);
        f(b.onFire); f(b.fireIntensity); f(b.foodStored); f(b.ageDays);
    }

    static void pack(Out& o, const savegame::Parts& p) {
        const WorldGrid& g = *p.grid;
        o.put(int32_t(g.width())); o.put(int32_t(g.depth())); o.put(g.seed());
        for (const Tile& t : g.rawTiles()) {
            o.put(t.height); o.put(t.terrain); o.put(t.zone); o.put(t.flags);
            o.put(t.fertility); o.put(t.treeDensity); o.put(t.buildingId); o.put(t.roadId);
        }
        o.run(g.rawCorners()); o.run(g.rawWaterLevels());

        o.run(p.roads.class_); o.run(p.roads.deck_); o.run(p.roads.wear_);
        o.run(p.roads.rails_.track_);

        const auto& all = p.buildings.instances_;
        o.put(uint32_t(all.size()));
        for (const BuildingInstance& b : all) {
            o.put(b.def ? b.def->id : std::string());
            if (!b.def) continue;
            o.put(b.origin); o.put(b.frontDoor); o.put(b.worldCentre);
            building(b, [&](const auto& v) { o.put(v); });
        }

        for (const FarmTile& f : p.sim.farms_.farm_) {
            o.put(f.crop);
            if (f.crop == CropType::Fallow) continue;
            o.put(f.growth); o.put(f.health); o.put(f.daysSown); o.put(f.irrigated);
        }
        o.run(p.sim.fields_.pollution_); o.run(p.sim.fields_.landValue_);
        o.put(p.sim.foodStored_); o.put(p.sim.moneyCarry_); o.put(p.sim.lastLoanDay_);
        o.put(int32_t(p.sim.lastTradingDay_));

        const auto& calls = p.sim.emergencies_.incidents_;
        o.put(uint32_t(calls.size()));
        for (const Incident& i : calls) {
            o.put(i.kind); o.put(i.building); o.put(i.road); o.put(i.door); o.put(i.age); o.put(i.work);
        }

        const WeatherState& w = p.weather.state_;
        o.put(w.kind); o.put(w.precipitation); o.put(w.cloud); o.put(w.snowCover); o.put(w.temperature); o.put(w.wind);
        o.put(p.weather.spellDaysLeft_); o.put(p.weather.targetPrecip_); o.put(p.weather.targetCloud_);

        o.put(p.camera.focus); o.put(p.camera.distance); o.put(p.camera.yaw); o.put(p.camera.pitch);
        state(p.city, kSaveVersion, [&](const auto& v) { o.put(v); });
        const MusicScene& m = p.city.music;
        o.put(m.ticketPrice); o.put(m.booked); o.put(m.tonight); o.put(m.day); o.put(m.expected); o.put(m.sold01);
        o.put(m.lastAudience); o.put(m.lastTakings); o.put(m.lastBand); o.put(uint32_t(m.bands.size()));
        for (int i = 0; i < Travel::kPlaces; ++i) { o.put(p.city.travel.price[i]); o.put(p.city.travel.open[i]); }
        o.put(p.city.travel.carried);
        for (int i = 0; i < Forces::kServices; ++i) { o.put(p.city.forces.serving[i]); o.put(p.city.forces.recruiting[i]); }
        o.put(p.city.space.launches); o.put(p.city.space.satellites); o.put(p.city.space.landed); o.put(p.city.space.next); o.put(p.city.space.hold);
        const Districts& ds = p.city.districts;
        o.put(uint8_t(!ds.of.empty())); if (!ds.of.empty()) o.run(ds.of);
        o.put(int32_t(ds.active)); for (const District& v : ds.list) { o.put(v.name); o.put(v.policies); o.put(v.taxShift); }
        for (const BusLine& l : p.city.lines.line) { o.put(l.buses); o.put(uint32_t(l.stops.size())); for (const Coord& c : l.stops) o.put(c); }
        o.put(p.city.fair.price); o.put(p.city.fair.total);
        o.put(p.city.matches.price); for (int i = 0; i < Matches::kSports; ++i) { o.put(p.city.matches.won[i]); o.put(p.city.matches.drawn[i]); o.put(p.city.matches.lost[i]); }
        o.put(p.city.families.weddings); o.put(p.city.families.births); o.put(uint32_t(p.city.families.babies.size())); for (const auto& v : p.city.families.babies) { o.put(v.home); o.put(v.day); }
        familyBooks(std::as_const(p.city.families), [&](const auto& v) { o.put(v); }, [&](uint32_t n) { o.put(n); return n; });
        const Disasters& dz = p.city.disasters;
        o.put(dz.often); o.put(dz.next); o.put(dz.kind); o.put(dz.damaged); o.put(dz.destroyed); o.put(dz.hurt); o.put(dz.total);
        o.put(uint32_t(dz.lost.size())); for (const auto& l : dz.lost) { o.put(l.id); o.put(l.at); o.put(l.rotation); o.put(l.seed); o.put(l.cost); }
        o.put(uint32_t(dz.torn.size())); for (const auto& l : dz.torn) { o.put(l.at); o.put(l.road); }
        o.put(uint8_t(!p.roads.control_.empty())); if (!p.roads.control_.empty()) o.run(p.roads.control_);
        const Life& me = p.city.life; o.put(dz.allowed); o.put(me.seed); o.put(me.cash); o.put(me.skill); o.put(me.shifts); o.put(me.outfit); o.put(me.health); o.put(me.energy); for (int i = 0; i < 8; ++i) o.put(me.best[i]); o.put(me.home); o.put(me.flat); o.put(me.partner); o.put(me.together); o.put(me.close); o.put(me.wear); o.put(me.age); o.put(me.sex); o.put(me.relief); o.put(me.clean); o.put(me.fun); o.put(me.beard); o.put(me.bank); o.put(me.owed); o.put(me.account); o.put(me.interest); o.put(me.car);
        const Ages& ag = p.city.ages; o.put(ag.age); o.put(ag.knowledge); o.put(ag.flags); o.put(ag.bases); o.put(ag.marsFlags); o.put(p.city.region); o.put(p.city.skies.hold); o.put(p.city.skies.allowed); o.put(uint8_t(p.city.skies.stopped)); o.put(me.best[8]);
        for (const Band& b : m.bands) { o.put(b.seed); o.put(b.genre); o.put(b.fame); o.put(b.gigs); o.run(b.members); }
    }

    // The same list for writing and reading, so the two cannot drift apart.
    template <typename F, typename V, typename C> static void familyBooks(F& f, V&& v, C&& count) {
        v(f.deaths);
        for (auto& b : f.babies) { v(b.which); v(b.learned); v(b.seed); v(b.genes.male); for (auto& g : b.genes.copy) { v(g[0]); v(g[1]); } }
        const auto account = [&](auto& a) { v(a.home); v(a.which); v(a.seed); v(a.turn); v(a.gone); v(a.from); v(a.work[0]); v(a.work[1]); v(a.school); v(a.savings); v(a.due); v(a.idle[0]); v(a.idle[1]); v(a.paidOn); v(a.overtime); v(a.spent); for (auto& l : a.late) v(l); v(a.off); v(a.skill[0]); v(a.skill[1]); v(a.mood); v(a.starred); v(a.wed); v(a.founded); v(a.founderSeed); v(a.founder.male); for (auto& g : a.founder.copy) { v(g[0]); v(g[1]); } for (auto& d : a.diary) { v(d.what); v(d.who); v(d.money); v(d.day); } };
        const uint32_t homes = count(uint32_t(f.books.size()));
        if constexpr (std::is_const_v<F>) { (void)homes; for (const auto& [k, a] : f.books) { (void)k; account(a); } }
        else for (uint32_t i = 0; i < homes; ++i) { Account a; account(a); if (!std::isfinite(a.savings) || !std::isfinite(a.due) || !std::isfinite(a.from)) { a.savings = 0; a.due = -1; a.from = 0; } for (auto& d : a.diary) if (int(d.what) >= int(Moment::Count)) d.what = Moment::None; f.books[Families::key(a.home, a.which)] = a; }
        const uint32_t stones = count(uint32_t(f.graves.size())); if constexpr (!std::is_const_v<F>) f.graves.resize(stones);
        for (auto& g : f.graves) { v(g.place); v(g.age); v(g.day); v(g.name); }
    }

    static bool unpack(In& in, savegame::Parts p, const std::string& name) {
        int32_t w = 0, d = 0, seed = 0;
        in.get(w); in.get(d); in.get(seed);
        if (!in.ok || w < 16 || d < 16 || w > 2048 || d > 2048) return false;
        const size_t n = size_t(w) * size_t(d), corners = size_t(w + 1) * size_t(d + 1);

        // Read all of it into fresh objects before the running city is touched.
        auto grid = std::make_unique<WorldGrid>(w, d, seed);
        for (Tile& t : grid->rawTiles()) {
            in.get(t.height); in.get(t.terrain); in.get(t.zone); in.get(t.flags);
            in.get(t.fertility); in.get(t.treeDensity); in.get(t.buildingId); in.get(t.roadId);
        }
        in.run(grid->rawCorners(), corners); in.run(grid->rawWaterLevels(), n);
        std::vector<RoadClass> classes; std::vector<float> deck, wear;
        in.run(classes, n); in.run(deck, corners); in.run(wear, n);
        std::vector<uint8_t> track(n, 0);
        if (in.version >= 3) in.run(track, n);

        uint32_t count = 0; in.get(count);
        if (!in.ok || count > n) return false;
        std::vector<BuildingInstance> all(count);
        std::vector<int32_t> lost;
        for (uint32_t i = 0; i < count && in.ok; ++i) {
            BuildingInstance& b = all[i];
            b.id = int32_t(i);
            std::string id; in.get(id);
            if (id.empty()) continue;
            in.get(b.origin); in.get(b.frontDoor); in.get(b.worldCentre);
            building(b, [&](auto& v) { in.get(v); });
            b.id = int32_t(i);
            b.def = buildingdb::get(id);
            if (!b.def) lost.push_back(b.id);
        }
        std::vector<FarmTile> farm(n);
        for (FarmTile& f : farm) {
            in.get(f.crop);
            if (f.crop == CropType::Fallow) continue;
            in.get(f.growth); in.get(f.health); in.get(f.daysSown); in.get(f.irrigated);
        }
        std::vector<float> pollution, value;
        in.run(pollution, n); in.run(value, n);
        float food = 0.0f, carry = 0.0f; double loanDay = 0.0; int32_t trading = 0;
        in.get(food); in.get(carry); in.get(loanDay); in.get(trading);
        uint32_t callCount = 0; in.get(callCount);
        if (!in.ok || callCount > 1000) return false;
        std::vector<Incident> calls(callCount);
        for (Incident& i : calls) {
            in.get(i.kind); in.get(i.building); in.get(i.road); in.get(i.door); in.get(i.age); in.get(i.work);
        }
        WeatherState sky; float spell = 0.0f, rain = 0.0f, cloud = 0.0f;
        in.get(sky.kind); in.get(sky.precipitation); in.get(sky.cloud); in.get(sky.snowCover); in.get(sky.temperature); in.get(sky.wind);
        in.get(spell); in.get(rain); in.get(cloud);
        CameraPose pose;
        in.get(pose.focus); in.get(pose.distance); in.get(pose.yaw); in.get(pose.pitch);
        CityState city; std::vector<uint8_t> control;
        city.name = name;
        state(city, in.version, [&](auto& v) { in.get(v); });
        if (in.version >= 4) {
            MusicScene& m = city.music; uint32_t bands = 0;
            in.get(m.ticketPrice); in.get(m.booked); in.get(m.tonight); in.get(m.day); in.get(m.expected); in.get(m.sold01);
            in.get(m.lastAudience); in.get(m.lastTakings); in.get(m.lastBand); in.get(bands);
            if (!in.ok || bands > 64) return false;
            if (in.version >= 5) {
                for (int i = 0; i < Travel::kPlaces; ++i) { in.get(city.travel.price[i]); in.get(city.travel.open[i]); city.travel.price[i] = std::clamp(city.travel.price[i], Travel::cheapest(i), Travel::dearest(i)); }
                in.get(city.travel.carried);
                for (int i = 0; i < Forces::kServices; ++i) { in.get(city.forces.serving[i]); in.get(city.forces.recruiting[i]); if (city.forces.serving[i] < 0) return false; }
            }
            if (in.version >= 6) { SpaceProgram& v = city.space; in.get(v.launches); in.get(v.satellites); in.get(v.landed); in.get(v.next); in.get(v.hold); }
            if (in.version >= 7) {
                Districts& ds = city.districts; uint8_t any = 0; in.get(any);
                if (any) { in.run(ds.of, n); ds.width = w; ds.depth = d; for (uint8_t& t : ds.of) if (t > Districts::kMost) t = 0; }
                int32_t active = 0; in.get(active); ds.active = std::clamp(int(active), 0, Districts::kMost - 1);
                for (District& v : ds.list) { in.get(v.name); in.get(v.policies); in.get(v.taxShift); v.taxShift = std::clamp(v.taxShift, -Districts::kMostShift, Districts::kMostShift); }
                for (BusLine& l : city.lines.line) {
                    uint32_t stops = 0; in.get(l.buses); in.get(stops);
                    if (!in.ok || stops > uint32_t(BusLines::kMostStops)) return false;
                    l.buses = std::clamp(l.buses, 0, BusLines::kMostBuses); l.stops.resize(stops);
                    for (Coord& c : l.stops) { in.get(c); if (c.x < 0 || c.z < 0 || c.x >= w || c.z >= d) return false; }
                }
                city.lines.version = 1; in.get(city.fair.price); in.get(city.fair.total); city.fair.price = std::clamp(city.fair.price, Funfair::kCheapest, Funfair::kDearest);
                const auto readFamilies = [&] { Families& fm = city.families; uint32_t many = 0; in.get(fm.weddings); in.get(fm.births); in.get(many); if (many > 200000) { in.ok = false; return; } fm.babies.resize(many); for (auto& v : fm.babies) { in.get(v.home); in.get(v.day); v.genes = Genes::from(uint32_t(v.home) * 31u + uint32_t(v.day), uint32_t(v.day) & 1u); v.seed = uint32_t(v.home) * 131u + uint32_t(v.day); } if (in.version >= 11) familyBooks(fm, [&](auto& v) { in.get(v); }, [&](uint32_t) { uint32_t n = 0; in.get(n); if (n > 200000) in.ok = false; return in.ok ? n : 0u; }); };
                Matches& mt = city.matches; in.get(mt.price); mt.price = std::clamp(mt.price, Matches::kCheapest, Matches::kDearest); for (int i = 0; i < Matches::kSports; ++i) { in.get(mt.won[i]); in.get(mt.drawn[i]); in.get(mt.lost[i]); }
                readFamilies();
            }
            if (in.version >= 8) {
                Disasters& dz = city.disasters; uint32_t many = 0; uint8_t any = 0;
                in.get(dz.often); in.get(dz.next); in.get(dz.kind); in.get(dz.damaged); in.get(dz.destroyed); in.get(dz.hurt); in.get(dz.total); in.get(many);
                if (!in.ok || many > n || int(dz.kind) >= kCalamities) return false;
                dz.often = std::clamp(dz.often, 0, 2); dz.lost.resize(many); for (auto& l : dz.lost) { in.get(l.id); in.get(l.at); in.get(l.rotation); in.get(l.seed); in.get(l.cost); l.rotation &= 3; }
                in.get(many); if (!in.ok || many > n) return false;
                dz.torn.resize(many); for (auto& l : dz.torn) { in.get(l.at); in.get(l.road); if (int(l.road) >= int(RoadClass::Count)) return false; }
                in.get(any); if (any) in.run(control, n);
            }
            if (in.version >= 9) {
                Life& me = city.life; in.get(city.disasters.allowed); in.get(me.seed); in.get(me.cash); in.get(me.skill); in.get(me.shifts); in.get(me.outfit); in.get(me.health); in.get(me.energy); for (int i = 0; i < 8; ++i) in.get(me.best[i]);
                if (in.version >= 13) { in.get(me.home); in.get(me.flat); in.get(me.partner); in.get(me.together); in.get(me.close); in.get(me.wear); in.get(me.age); in.get(me.sex); in.get(me.relief); in.get(me.clean); in.get(me.fun); for (float* v : {&me.close, &me.relief, &me.clean, &me.fun}) *v = std::isfinite(*v) ? clampf(*v, 0.0f, 100.0f) : 50.0f; me.wear = std::clamp(me.wear, 0, 63); }
                if (in.version >= 14) { in.get(me.beard); in.get(me.bank); in.get(me.owed); in.get(me.account); in.get(me.interest); me.beard = std::isfinite(me.beard) ? clampf(me.beard, 0, 100) : 0; if (!std::isfinite(me.interest)) me.interest = 0; me.bank = std::max(0, me.bank); me.owed = std::max(0, me.owed); }
                if (in.version >= 15) { in.get(me.car); if (me.car < 0 || (me.car - 1) / 16 >= int(VehicleKind::Count) || (me.car - 1) % 16 >= Traffic::kVariants) me.car = 0; }
                me.health = std::isfinite(me.health) ? clampf(me.health, 1.0f, 100.0f) : 100.0f; me.energy = std::isfinite(me.energy) ? clampf(me.energy, 0.0f, 100.0f) : 100.0f; me.skill = std::clamp(me.skill, 0, 5);
            }
            if (in.version >= 10) { Ages& ag = city.ages; in.get(ag.age); in.get(ag.knowledge); in.get(ag.flags); in.get(ag.bases); in.get(ag.marsFlags); ag.age = std::clamp(ag.age, 0, kAges - 1); if (!std::isfinite(ag.knowledge)) ag.knowledge = 0; }
            if (in.version >= 12) { in.get(city.region); city.region = std::min<uint8_t>(city.region, 1); }
            if (in.version >= 16) { uint8_t still = 0; in.get(city.skies.hold); in.get(city.skies.allowed); in.get(still); if (in.version >= 17) in.get(city.life.best[8]); city.skies.stopped = still != 0; city.skies.hold = std::clamp<int8_t>(city.skies.hold, -1, int8_t(WeatherKind::Count) - 1); }
            m.bands.resize(bands);
            for (Band& b : m.bands) {
                in.get(b.seed); in.get(b.genre); in.get(b.fame); in.get(b.gigs);
                uint32_t n = 0; in.get(n);
                if (!in.ok || n > 12) return false;
                b.members.resize(n);
                for (uint32_t& who : b.members) in.get(who);
            }
            const int most = int(bands);
            if (m.tonight >= most || m.booked >= most || m.lastBand >= most) return false;
            m.ticketPrice = std::clamp(m.ticketPrice, MusicScene::kCheapest, MusicScene::kDearest);
        }
        if (!in.ok) return false;

        // A building this version no longer has leaves an empty plot.
        for (Tile& t : grid->rawTiles())
            if (t.buildingId >= 0 && (t.buildingId >= int32_t(count) || !all[size_t(t.buildingId)].def)) {
                t.buildingId = -1;
                t.flags = uint16_t(t.flags & ~TF_Occupied);
            }

        p.roads.initialise(*grid);
        p.buildings.initialise(*grid, p.roads);
        p.sim.initialise(*grid, p.roads, seed ^ 0x51A7);
        p.grid = std::move(grid);
        WorldGrid& g = *p.grid;

        p.roads.class_ = std::move(classes);
        p.roads.deck_ = std::move(deck);
        p.roads.wear_ = std::move(wear);
        p.roads.control_ = std::move(control);
        for (int z = 0; z < d; ++z)
            for (int x = 0; x < w; ++x) {
                if (p.roads.class_[size_t(z) * size_t(w) + size_t(x)] != RoadClass::None) ++p.roads.tileCount_;
                p.roads.refreshMask({x, z});
            }
        p.roads.rails_.track_ = std::move(track);
        for (uint8_t t : p.roads.rails_.track_) p.roads.rails_.count_ += t != 0;
        p.roads.markAllDirty();

        p.buildings.instances_ = std::move(all);
        for (const BuildingInstance& b : p.buildings.instances_) p.buildings.liveCount_ += b.def != nullptr;
        std::fill(p.buildings.chunkDirty_.begin(), p.buildings.chunkDirty_.end(), uint8_t(1));

        p.sim.farms_.farm_ = std::move(farm);
        std::fill(p.sim.farms_.chunkDirty_.begin(), p.sim.farms_.chunkDirty_.end(), uint8_t(1));
        p.sim.fields_.pollution_ = std::move(pollution);
        p.sim.fields_.landValue_ = std::move(value);
        p.sim.foodStored_ = food;
        p.sim.moneyCarry_ = carry;
        p.sim.lastLoanDay_ = loanDay;
        p.sim.lastTradingDay_ = trading;
        p.sim.zones_.recountZones(g);
        for (Incident& i : calls) {
            // Whoever was on the way sets off again from the station.
            if (i.building < 0 || i.building >= int32_t(count) || !p.buildings.instances_[size_t(i.building)].def) continue;
            i.id = p.sim.emergencies_.nextId_++;
            i.nextTry = i.age;
            p.sim.emergencies_.incidents_.push_back(i);
        }
        p.weather.state_ = sky;
        p.weather.spellDaysLeft_ = spell; p.weather.targetPrecip_ = rain; p.weather.targetCloud_ = cloud;
        p.camera = pose;
        p.city = city;
        return true;
    }
};

namespace savegame {
namespace {

constexpr char     kMagic[8] = {'C', 'I', 'T', 'Y', 'S', 'A', 'V', 'E'};
std::string override_;

uint64_t checksum(const uint8_t* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

std::string env(const char* name) { const char* v = std::getenv(name); return v ? v : ""; }

// The part at the front of the file that the load screen reads.
void header(SaveAccess::Out& o, const Parts& p, bool automatic) {
    o.put(p.city.name); o.put(int32_t(p.city.population)); o.put(int32_t(p.city.year)); o.put(int32_t(p.city.month));
    o.put(p.city.hour); o.put(p.city.funds); o.put(int64_t(std::time(nullptr))); o.put(uint8_t(automatic));
}
void header(SaveAccess::In& in, SaveInfo& i) {
    int32_t v = 0; uint8_t a = 0;
    in.get(i.name); in.get(v); i.population = v; in.get(v); i.year = v; in.get(v); i.month = v;
    in.get(i.hour); in.get(i.funds); in.get(i.savedAt); in.get(a); i.automatic = a != 0;
}

bool load(const std::string& path, std::vector<uint8_t>& bytes, std::string& error) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) { error = "The file could not be opened."; return false; }
    bytes.assign(std::istreambuf_iterator<char>(in), {});
    uint32_t version = 0; uint64_t sum = 0;
    if (bytes.size() < 20 || std::memcmp(bytes.data(), kMagic, 8) != 0) { error = "This is not a Cityscape save."; return false; }
    std::memcpy(&version, bytes.data() + 8, 4);
    std::memcpy(&sum, bytes.data() + 12, 8);
    if (version > kSaveVersion) { error = "This was saved by a newer version of the game."; return false; }
    if (sum != checksum(bytes.data() + 20, bytes.size() - 20)) { error = "The file is damaged."; return false; }
    return true;
}

} // namespace

void setFolder(const std::string& path) { override_ = path; }

std::string folder() {
    fs::path base;
    if (!override_.empty()) base = fs::u8path(override_);
    else {
#if defined(_WIN32)
        base = fs::path(env("APPDATA")) / "Cityscape";
#elif defined(__APPLE__)
        base = fs::path(env("HOME")) / "Library" / "Application Support" / "Cityscape";
#else
        const std::string xdg = env("XDG_DATA_HOME");
        base = (xdg.empty() ? fs::path(env("HOME")) / ".local" / "share" : fs::path(xdg)) / "cityscape";
#endif
        base /= "cities";
    }
    std::error_code ignored;
    fs::create_directories(base, ignored);
    return base.u8string();
}

std::string pathFor(const std::string& cityName, bool automatic) {
    std::string safe;
    for (char c : cityName) safe += std::isalnum(uint8_t(c)) || uint8_t(c) >= 128 || c == '-' ? c : '_';
    if (safe.empty()) safe = "city";
    return (fs::u8path(folder()) / fs::u8path(safe + (automatic ? ".auto.city" : ".city"))).u8string();
}

bool write(const std::string& path, const Parts& parts, bool automatic, std::string& error) {
    SaveAccess::Out body;
    header(body, parts, automatic);
    SaveAccess::pack(body, parts);
    const uint64_t sum = checksum(body.bytes.data(), body.bytes.size());

    const fs::path target = fs::u8path(path), part = fs::u8path(path + ".part");
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out.write(kMagic, 8);
        out.write(reinterpret_cast<const char*>(&kSaveVersion), 4);
        out.write(reinterpret_cast<const char*>(&sum), 8);
        out.write(reinterpret_cast<const char*>(body.bytes.data()), std::streamsize(body.bytes.size()));
        out.flush();
        if (!out) { error = "The disk may be full, or the folder is read only."; std::error_code e; fs::remove(part, e); return false; }
    }
    std::error_code failed;
    fs::rename(part, target, failed);
    if (failed) { error = failed.message(); return false; }
    return true;
}

bool read(const std::string& path, Parts parts, std::string& error) {
    std::vector<uint8_t> bytes;
    if (!load(path, bytes, error)) return false;
    SaveAccess::In in{bytes.data() + 20, bytes.data() + bytes.size()};
    std::memcpy(&in.version, bytes.data() + 8, 4);
    SaveInfo info;
    header(in, info);
    if (!in.ok || !SaveAccess::unpack(in, parts, info.name)) { error = "The file is damaged."; return false; }
    return true;
}

std::vector<SaveInfo> list() {
    std::vector<SaveInfo> all;
    std::error_code ignored;
    for (const auto& entry : fs::directory_iterator(fs::u8path(folder()), ignored)) {
        if (entry.path().extension() != ".city") continue;
        std::vector<uint8_t> bytes; std::string error;
        SaveInfo info;
        info.path = entry.path().u8string();
        if (!load(info.path, bytes, error)) continue;
        SaveAccess::In in{bytes.data() + 20, bytes.data() + bytes.size()};
        header(in, info);
        if (in.ok) all.push_back(info);
    }
    std::sort(all.begin(), all.end(), [](const SaveInfo& a, const SaveInfo& b) { return a.savedAt > b.savedAt; });
    return all;
}

bool remove(const std::string& path) { std::error_code e; return fs::remove(fs::u8path(path), e); }

} // namespace savegame
} // namespace cityscape
