#include "audio/listener.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

void Listener::hear(Sound& sound, const Camera& camera, const WorldGrid& grid, const RoadNetwork& roads, const BuildingRegistry& buildings,
                    const CitySimulation& sim, const CityState& city, const AgentManager& agents, const Movers& movers, const Boats& boats,
                    const Crowds& crowds, const Rockets& rockets, const Rides& rides, const MatchDay& matchDay, const WeatherState& sky, float day, bool inMenu, bool running, float effects, float music, float dt) {
    const Vec3 ear = camera.focus(), eye = camera.eye();
    Vec3 ahead = ear - eye; ahead.y = 0.0f; ahead = ahead.length() > 0.01f ? ahead.normalised() : Vec3{0, 0, 1};
    const Vec3 right{-ahead.z, 0, ahead.x};
    const float high = camera.distance();
    // Height softens everything: from far up the city is a murmur.
    const float close = clampf(1.15f - high / 95.0f, 0.12f, 1.0f);
    const auto gain = [&](const Vec3& at, float reach) { const float d = std::hypot(at.x - ear.x, at.z - ear.z) + std::max(0.0f, high - 14.0f) * 0.35f; return 1.0f / (1.0f + (d / reach) * (d / reach)); };
    const auto pan = [&](const Vec3& at) { const Vec3 d = at - ear; return clampf(dot(Vec3{d.x, 0, d.z}, right) / (8.0f + high * 0.4f), -0.95f, 0.95f); };

    // The lie of the land changes slowly, so it is only looked at now and then.
    if ((sinceLook_ += dt) > 0.4f) {
        sinceLook_ = 0.0f;
        const int reach = std::clamp(int(6.0f + high * 0.22f), 6, 22), step = std::max(1, reach / 7);
        float wet = 0, trees = 0, road = 0, n = 0;
        for (int z = -reach; z <= reach; z += step)
            for (int x = -reach; x <= reach; x += step) {
                const Coord c{int(ear.x) + x, int(ear.z) + z};
                if (x * x + z * z > reach * reach) continue;
                ++n;
                if (!grid.inBounds(c)) { wet += 1.0f; continue; }
                const Tile& t = grid.at(c);
                if (t.hasRoad()) road += 0.6f + roads.congestionAt(c) * 1.4f;
                else if (t.isWater()) wet += grid.getWaterLevel(c) < 0.08f ? 1.0f : 0.25f;       // lakes only lap
                else if (!t.isOccupied()) trees += 0.35f + float(t.treeDensity) / 255.0f;
            }
        n = std::max(1.0f, n);
        sea_ = clampf(wet / n * 1.9f, 0.0f, 1.0f); green_ = clampf(trees / n * 1.7f, 0.0f, 1.0f); streets_ = clampf(road / n * 3.2f, 0.0f, 1.0f);
        works_ = 0.0f; hasChurch_ = hasSchool_ = false;
        float nearChurch = 1e9f, nearSchool = 1e9f;
        for (const BuildingInstance& b : buildings.buildings()) {
            if (!b.def) continue;
            const float d = (b.worldCentre - ear).length();
            if (!b.isComplete() && d < 40.0f) works_ += gain(b.worldCentre, 7.0f);
            else if ((b.def->category == BuildCategory::Industry || b.def->growsIn == ZoneType::Industrial) && b.staffedJobs > 0) works_ += gain(b.worldCentre, 6.0f) * 0.6f;
            if (b.def->archetype == BuildingArchetype::Church && d < nearChurch) { nearChurch = d; church_ = b.worldCentre; hasChurch_ = true; }
            if (b.def->archetype == BuildingArchetype::SchoolBlock && d < nearSchool) { nearSchool = d; school_ = b.worldCentre; hasSchool_ = true; }
        }
        people_ = 0.0f;
        for (int i = 0; i < agents.personCount(); ++i) { const AgentManager::Person p = agents.person(i); if (p.valid) people_ += gain(p.at, 5.0f); }
    }

    SoundScene s;
    s.master = effects > 0.001f || music > 0.001f ? 1.0f : 0.0f;
    s.music = music * (inMenu ? 1.0f : 0.75f);
    if (!inMenu) {
        const float cold = clampf(sky.snowCover * 1.5f, 0.0f, 1.0f), dry = 1.0f - clampf(sky.precipitation * 2.0f, 0.0f, 1.0f);
        s.wind = clampf(0.16f + sky.wind.length() * 0.35f + high / 260.0f, 0.0f, 1.0f) * 0.55f;
        s.rain = sky.kind == WeatherKind::Snow ? 0.0f : clampf(sky.precipitation, 0.0f, 1.0f) * 0.8f;
        s.sea = sea_ * (0.35f + 0.65f * close);
        const float dawn = std::exp(-std::pow((city.hour - 6.5f) / 1.6f, 2.0f));
        s.birds = green_ * clampf(day * 0.7f + dawn, 0.0f, 1.0f) * dry * (1.0f - cold * 0.8f) * (0.3f + 0.7f * close);
        s.crickets = green_ * (1.0f - day) * dry * (1.0f - cold) * close * (city.season01 > 0.1f && city.season01 < 0.62f ? 1.0f : 0.1f);
        if (running) {
            const float awake = 0.22f + 0.78f * clampf(std::min(city.hour - 5.0f, 23.5f - city.hour) / 2.5f, 0.0f, 1.0f);
            s.traffic = streets_ * awake * (0.3f + 0.6f * close) * clampf(float(agents.vehicleCount()) / 25.0f, 0.0f, 1.0f);
            s.crowd = clampf(people_ * 0.10f, 0.0f, 0.8f) * close * awake;
            s.works = clampf(works_, 0.0f, 1.0f) * awake * close;
            for (const Responder& r : sim.emergencies().responders()) {
                if (r.state != Responder::State::Going) continue;
                const float g = gain(r.position, 16.0f);
                if (g > s.siren) { s.siren = g; s.sirenPan = pan(r.position); s.sirenKind = r.kind == Trouble::Crime ? 0 : r.kind == Trouble::Fire ? 1 : 2; }
            }
            if (ownSiren >= 0) { s.siren = 0.62f; s.sirenPan = 0; s.sirenKind = ownSiren; }
            for (const Movers::Noise& n : movers.noises()) {
                const float g = gain(n.at, n.kind == Movers::NoiseKind::Plane ? 20.0f : n.kind == Movers::NoiseKind::Train ? 7.0f : 11.0f);
                switch (n.kind) {
                    case Movers::NoiseKind::Plane: if (g * (0.4f + 0.6f * n.power) > s.plane) { s.plane = g * (0.4f + 0.6f * n.power); s.planePan = pan(n.at); s.planePower = n.power; } break;
                    case Movers::NoiseKind::Helicopter: if (g > s.helicopter) { s.helicopter = g; s.helicopterPan = pan(n.at); } break;
                    case Movers::NoiseKind::Train: if (g > s.train) { s.train = g; s.trainPan = pan(n.at); } break;
                    default: if (g * 0.8f > s.racing) { s.racing = g * 0.8f; s.racingPan = pan(n.at); } break;
                }
            }
            if (rockets.power() > 0.0f) { Vec3 at = rockets.where(); const float up = at.y; at.y = 0; s.rocket = rockets.power() * gain(at, 42.0f) / (1.0f + up * 0.02f); s.rocketPan = pan(rockets.where()); }
            // Two cracks as the booster comes down through the speed of sound.
            for (float t : {SpaceProgram::kDown - 7.0f, SpaceProgram::kDown - 6.65f}) if (lastFlight_ < t && city.space.flight >= t && lastFlight_ > 0.0f) sound.play(Sfx::Boom, 0.9f * effects);
            lastFlight_ = city.space.flight;
            if (const Rides::Noise& n = rides.noise(); n.any) {
                const float g = gain(n.at, 9.0f); s.fair = g * 0.7f; s.fairPan = pan(n.at); s.fairRush = g * n.rush; s.crowd = std::max(s.crowd, std::min(0.8f, g * 0.7f));
                if (n.screams) sound.play(Sfx::Scream, 0.8f * g * effects, s.fairPan);
            }
            if (const MatchDay::Noise& n = matchDay.noise(); n.level > 0.02f) {
                const float g = gain(n.at, 13.0f) * std::min(1.0f, n.level * 1.6f); s.crowd = std::max(s.crowd, g * 0.85f);
                if (n.cheer) { sound.play(Sfx::Cheer, g * effects, pan(n.at)); sound.play(Sfx::Applause, g * 0.7f * effects, pan(n.at)); }
            }
            if (const Disasters& d = city.disasters; d.active()) {
                if (d.shelters && d.t < 12.0f) s.alarm = 0.75f * std::min(1.0f, 12.0f - d.t);
                const float near = gain(d.at, d.kind == Calamity::Flood ? 40.0f : 26.0f);
                if (d.raging()) s.rumble = d.kind == Calamity::Tornado ? near : d.kind == Calamity::Earthquake ? std::max(0.35f, near) * std::min(1.0f, d.shake() * 1.4f) : d.kind == Calamity::Flood ? 0.45f * near * std::min(1.0f, d.surge) : d.kind == Calamity::Meteor && d.t < 3.0f ? 0.3f + 0.25f * d.t : d.kind == Calamity::Wildfire ? 0.35f * near : 0.0f;
                if (d.struck) { sound.play(d.kind == Calamity::Meteor ? Sfx::Boom : Sfx::Thunder, effects); if (d.kind == Calamity::Meteor) sound.play(Sfx::Thunder, effects); }
            }
            if (engine > 0.0f) {
                if (engineKind == 0) { if (engine * 0.42f > s.racing) { s.racing = engine * 0.42f; s.racingPan = 0; } }
                else if (engineKind == 1) { s.helicopter = std::max(s.helicopter, engine * 0.7f); s.helicopterPan = 0; }
                else { s.plane = std::max(s.plane, 0.25f + engine * 0.6f); s.planePan = 0; s.planePower = engine; }
            }
            s.plane *= 0.75f; s.train *= 0.8f; s.siren *= 0.8f;
        }
        const MusicScene& m = city.music;
        if (m.playing && m.tonight >= 0 && m.tonight < int(m.bands.size())) {
            const Band& b = m.bands[size_t(m.tonight)];
            for (const BuildingInstance& v : buildings.buildings()) {
                if (!MusicScene::seats(v) || !v.isComplete()) continue;
                const float g = gain(v.worldCentre, MusicScene::seats(v) > 200 ? 15.0f : 7.0f);
                if (g <= s.concert) continue;
                s.concert = g; s.concertPan = pan(v.worldCentre); s.muffle = clampf(1.0f - g * 1.25f, 0.0f, 1.0f);
            }
            s.band = b.seed; s.genre = int(b.genre);
            s.concertCrowd = m.capacity > 0 ? clampf(float(m.expected) / float(m.capacity), 0.0f, 1.0f) : 0.0f;
            s.music *= 1.0f - clampf(s.concert * 4.0f, 0.0f, 1.0f);          // one tune at a time
        }
        if (m.playing != playing_) { if (s.concert > 0.02f || playing_) sound.play(Sfx::Cheer, 1.6f * effects); playing_ = m.playing; }
        if (crowds.count() > 0) s.crowd = std::max(s.crowd, clampf(float(crowds.count()) / 160.0f, 0.0f, 0.5f) * close * (m.playing ? 0.4f : 1.0f));

        // Things that happen now and then.
        if (running) {
            const int hour = int(city.hour);
            if (hour != lastHour_) {
                if (lastHour_ >= 0 && hasChurch_ && hour >= 7 && hour <= 21 && (hour % 3 == 0)) sound.play(Sfx::Bell, gain(church_, 18.0f) * 0.9f * effects, pan(church_));
                lastHour_ = hour;
            }
            if (city.schoolRun() != schoolRun_) { schoolRun_ = city.schoolRun(); if (schoolRun_ && hasSchool_) sound.play(Sfx::SchoolBell, gain(school_, 10.0f) * effects, pan(school_)); }
            if (movers.crossingShut() != gates_) {
                gates_ = movers.crossingShut();
                if (gates_) for (const Movers::Noise& n : movers.noises()) if (n.kind == Movers::NoiseKind::Train) { sound.play(Sfx::TrainHorn, gain(n.at, 14.0f) * 0.7f * effects, pan(n.at)); break; }
            }
            if ((horn_ -= dt * (0.4f + s.traffic * 2.0f)) < 0.0f) { horn_ = rng_.range(9.0f, 26.0f); if (s.traffic > 0.15f && day > 0.2f) sound.play(Sfx::CarHorn, s.traffic * 0.7f * effects, rng_.range(-0.8f, 0.8f), rng_.range(0.85f, 1.15f)); }
            if ((ship_ -= dt) < 0.0f) {
                ship_ = rng_.range(35.0f, 80.0f);
                for (const Boats::Sighting& b : boats.sightings()) if (b.kind == BoatKind::Container || b.kind == BoatKind::Ferry) { const float g = gain(b.at, 30.0f); if (g > 0.1f) { sound.play(Sfx::ShipHorn, g * 0.55f * effects, pan(b.at), b.kind == BoatKind::Ferry ? 1.35f : 1.0f); break; } }
            }
            if (sky.kind == WeatherKind::Storm && (thunder_ -= dt) < 0.0f) { thunder_ = rng_.range(7.0f, 22.0f); sound.play(Sfx::Thunder, rng_.range(0.35f, 1.0f) * effects, rng_.range(-0.7f, 0.7f)); }
        }
        for (float* v : {&s.wind, &s.rain, &s.sea, &s.birds, &s.crickets, &s.traffic, &s.crowd, &s.siren, &s.helicopter, &s.plane, &s.train, &s.rocket, &s.alarm, &s.rumble, &s.fair, &s.fairRush, &s.racing, &s.works, &s.concert, &s.concertCrowd}) *v *= effects;
    }
    sound.set(s);
}

} // namespace cityscape
