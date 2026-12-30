#include "agents/rides.h"
#include "mesh/mini_golf.h"
#include "mesh/citizen_mesh.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
constexpr int kCars = 6, kLooks = 4;
constexpr float kGap = 0.275f;
Mat4 basis(const Vec3& at, const Vec3& right, const Vec3& up, const Vec3& ahead) {
    Mat4 m; const Vec3 c[4] = {right, up, ahead, at};
    for (int i = 0; i < 4; ++i) { m.m[i * 4] = c[i].x; m.m[i * 4 + 1] = c[i].y; m.m[i * 4 + 2] = c[i].z; m.m[i * 4 + 3] = i == 3 ? 1.0f : 0.0f; }
    return m;
}
// Where the front of the train is, in seconds of its cycle.
float train(float clock, bool wooden) { const funfair::Track& t = funfair::track(wooden); const float c = std::fmod(clock, t.lap + funfair::Track::kStop); return t.distanceAt(std::max(0.0f, c - funfair::Track::kStop)); }
constexpr float kPlatform = 1.15f;         // where the first car stops
float dropAt(float clock) {
    const float c = std::fmod(clock, 21.0f); const float top = funfair::kDropHeight - 0.45f;
    if (c < 6.0f) return 0.12f;
    if (c < 15.0f) return lerpf(0.12f, top, smoothstepf(6.0f, 15.0f, c));
    if (c < 17.0f) return top;
    const float fall = c - 17.0f, y = top - 0.5f * 7.8f * fall * fall;     // free fall, then the brakes
    if (y > 1.0f) return y;
    const float hit = std::sqrt((top - 1.0f) / 3.9f), v = 7.8f * hit;
    return 0.12f + 0.88f * std::exp(-(fall - hit) * v / 0.88f);
}
}

const char* Rides::name(int k) { static const char* n[] = {"The Comet", "Big wheel", "Carousel", "Sky drop", "Chair swing", "Dodgems", "Helter-skelter"}; return n[k]; }

void Rides::update(const BuildingRegistry& buildings, const Funfair& fair, float hour, const Vec3& eye, float dt) {
    if (batch_.empty()) {
        for (int i = 0; i < 2; ++i) { car_[i] = batch_.add([&](MeshBuilder& mb) { funfair::coasterCar(mb, i == 0); }); frame_[i] = batch_.add([&](MeshBuilder& mb) { funfair::wheelFrame(mb, funfair::layout(i == 0).wheelRadius); }); }
        const char* paints[] = {"D0342C", "2C6FB5", "E0A021", "2A9D8F"}; const char* coats[] = {"F1ECE2", "5A3B28", "C9A98A", "2B2B2E"};
        for (int i = 0; i < 4; ++i) { gondola_[i] = batch_.add([&](MeshBuilder& mb) { funfair::gondola(mb, palette::hex(paints[i])); }); dodgem_[i] = batch_.add([&](MeshBuilder& mb) { funfair::dodgem(mb, palette::hex(paints[(i + 1) % 4])); }); horse_[i] = batch_.add([&](MeshBuilder& mb) { funfair::horse(mb, palette::hex(coats[i]), palette::hex(paints[i])); }); }
        top_ = batch_.add([](MeshBuilder& mb) { funfair::carouselTop(mb); }); ring_ = batch_.add([](MeshBuilder& mb) { funfair::dropRing(mb); }); swingTop_ = batch_.add([](MeshBuilder& mb) { funfair::swingTop(mb); }); chair_ = batch_.add([](MeshBuilder& mb) { funfair::chair(mb); });
        for (int i = 0; i < 8; ++i) { const CitizenRole role = i % 4 == 2 ? CitizenRole::Child : i % 4 == 3 ? CitizenRole::Student : CitizenRole::Resident; const int seed = 7300 + i * 61;
            sit_[i] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, role, seed, citizenmesh::kSit, 1); }); cheer_[i] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, role, seed, citizenmesh::kSitCheer, 1); }); stand_[i] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, role, seed, citizenmesh::kStand, 1); }); }
        for (int l = 0; l < kLooks; ++l) for (int p = 0; p < citizenmesh::kWalkPoses; ++p) { const int id = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, l == 3 ? CitizenRole::Child : CitizenRole::Resident, 7900 + l * 43, p, 1); }); if (l == 0 && p == 0) walk_ = id; }
    }
    going_ = Funfair::open(hour) && fair.visitors > 0;
    if (going_) clock_ += dt;
    batch_.begin(); parks_.clear(); riding_ = 0; noise_ = Noise{};
    // The windmill and the little boat at the mini golf never stop.
    minigolf::gClock = std::fmod(minigolf::gClock + dt, 6283.185f); for (const BuildingInstance& b : buildings.buildings()) if (b.def && b.isComplete() && b.def->id == "mini_golf" && (b.worldCentre - eye).length() < 60.0f) { if (sails_ < 0) { sails_ = batch_.add([](MeshBuilder& mb) { minigolf::sailsMesh(mb); }); boat_ = batch_.add([](MeshBuilder& mb) { minigolf::barrierMesh(mb); }); } const Mat4 on = Mat4::translation(b.worldCentre) * Mat4::rotationY(float(b.rotation) * 90.0f * kDeg2Rad); batch_.place(sails_, on * minigolf::sails(minigolf::gClock)); batch_.place(boat_, on * minigolf::barrier(minigolf::gClock)); }
    float nearest = 1.0e9f;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!Funfair::holds(b)) continue;
        Park k; k.id = b.id; k.centre = b.worldCentre; k.angle = float(b.rotation) * 90.0f * kDeg2Rad; k.frame = Mat4::translation(b.worldCentre) * Mat4::rotationY(k.angle); k.wooden = b.def->id == "thrill_park"; k.big = k.wooden || b.def->id == "amusement_park"; if (k.wooden) k.frame = k.frame * Mat4::translation({0, 0, funfair::kFront});
        k.busy = !going_ || !b.hasPower ? 0.0f : saturate(0.35f + 0.9f * float(fair.visitors) / float(std::max(1, fair.room)));
        parks_.push_back(k);
        const float far = (k.centre - eye).length();
        if (far > 130.0f) continue;
        const funfair::Layout l = funfair::layout(k.big);
        const auto put = [&](int model, const Mat4& m) { batch_.place(model, k.frame * m); };
        int who = int(k.id) * 5;
        const auto rider = [&](const Mat4& m, bool cheer) { ++who; if (float((who * 37) % 100) * 0.01f >= k.busy) return; ++riding_; put((cheer ? cheer_ : sit_)[who % 8], m); };
        const float c = clock_;

        if (l.coaster) {
            const funfair::Track& t = funfair::track(k.wooden); const float s = train(c, k.wooden) + kPlatform;
            for (int i = 0; i < kCars; ++i) {
                const auto p = t.at(s - float(i) * kGap); const Vec3 side = cross(p.up, p.along).normalised();
                const Mat4 m = basis(p.at, side, p.up, p.along); put(car_[i ? 1 : 0], m);
                // Whoever is behind the camera has the front row to themselves.
                if (i == 0 && (k.frame.transformPoint(p.at) - eye).length() < 0.6f) continue;
                for (float e : {-0.04f, 0.04f}) rider(m * Mat4::translation({e, 0.025f, -0.025f}), p.along.y < -0.25f || p.speed > 3.0f);
            }
            const auto p = t.at(s);
            if (far < nearest) { noise_.rush = going_ ? saturate((p.speed - 0.5f) / 3.5f) : 0.0f; noise_.screams = going_ && p.along.y < -0.45f && t.at(lastTrain_).along.y >= -0.45f; }
            lastTrain_ = s;
        }
        if (far < nearest) { nearest = far; noise_.any = k.busy > 0.0f; noise_.at = k.centre; }
        {
            const float turn = c * 0.16f, h = funfair::hub(l);
            put(frame_[k.big ? 0 : 1], Mat4::translation(l.wheel + Vec3{0, h, 0}) * Mat4::rotationZ(turn));
            for (int i = 0; i < 16; ++i) { const float a = turn + float(i) / 16.0f * kTwoPi; const Mat4 m = Mat4::translation(l.wheel + Vec3{std::cos(a) * l.wheelRadius, h + std::sin(a) * l.wheelRadius, 0}) * Mat4::rotationZ(0.05f * std::sin(c * 0.9f + float(i))); put(gondola_[i % 4], m); for (float e : {-1.0f, 1.0f}) rider(m * Mat4::translation({e * 0.07f, -0.32f, 0}) * Mat4::rotationY(-e * kPi * 0.5f), false); }
        }
        {
            const float turn = -c * 0.55f; const Mat4 m = Mat4::translation(l.carousel) * Mat4::rotationY(turn); put(top_, m);
            for (int i = 0; i < 12; ++i) { const float a = float(i) / 12.0f * kTwoPi, r = i % 2 ? 0.56f : 0.82f; const Mat4 h = m * Mat4::translation({std::cos(a) * r, 0.36f + 0.045f * std::sin(c * 2.6f + float(i) * 1.7f), std::sin(a) * r}) * Mat4::rotationY(-a); put(horse_[i % 4], h); rider(h * Mat4::translation({0, -0.01f, -0.005f}), false); }
        }
        {
            const float speed = 0.5f + 0.5f * std::sin(c * 0.13f - 1.2f), out = going_ ? 0.18f + 0.5f * speed : 0.0f; static float spin = 0; spin += going_ ? dt * (0.4f + 1.1f * speed) : 0.0f;
            const Mat4 m = Mat4::translation(l.swing + Vec3{0, 1.9f, 0}) * Mat4::rotationZ(0.05f) * Mat4::rotationY(spin); put(swingTop_, m);
            for (int i = 0; i < 12; ++i) { const Mat4 h = m * Mat4::rotationY(float(i) / 12.0f * kTwoPi) * Mat4::translation({0.7f, -0.03f, 0}) * Mat4::rotationZ(out) * Mat4::rotationY(0.0f) * Mat4::rotationY(kPi); put(chair_, h); rider(h * Mat4::translation({0, -0.955f, 0}), speed > 0.7f); }
        }
        if (l.tower) { const float y = dropAt(c); const Mat4 m = Mat4::translation(l.drop + Vec3{0, y, 0}); put(ring_, m); const bool falling = std::fmod(c, 21.0f) > 16.6f && y > 0.6f; for (int i = 0; i < 8; ++i) rider(m * Mat4::rotationY(float(i) / 8.0f * kTwoPi) * Mat4::translation({0, 0.045f, 0.31f}), falling); }
        if (l.dodgems) for (int i = 0; i < 6; ++i) { const float f = 0.35f + 0.07f * float(i % 3), o = float(i) * 1.9f; const auto at = [&](float q) { return Vec3{0.52f * std::sin(q * f * 1.3f + o), 0.07f, 0.4f * std::sin(q * f * 1.9f + o * 1.7f)}; }; const Vec3 p = at(c), d = at(c + 0.12f) - p; const Mat4 m = Mat4::translation(l.cars + p) * Mat4::rotationY(std::atan2(d.x, d.z)); put(dodgem_[i % 4], m); rider(m * Mat4::translation({0, 0.055f, -0.03f}), false); }
        if (l.slide && k.busy > 0.0f) for (int i = 0; i < 3; ++i) { const float u = std::fmod(c * 0.17f + float(i) / 3.0f, 1.0f); const Vec3 p = funfair::slideAt(u), n = funfair::slideAt(std::min(1.0f, u + 0.01f)) - p; rider(Mat4::translation(l.helter + p) * Mat4::rotationY(std::atan2(n.x, n.z)) * Mat4::translation({0, 0.0f, 0}), i == 1); }

        if (k.busy <= 0.0f || far > 70.0f) continue;
        // Queues, shuffling forward.
        struct Line { Vec3 from, step; int most; };
        const std::vector<Line> queues = k.big ? std::vector<Line>{{{0.9f, 0.03f, 0.52f}, {-0.16f, 0, 0.0f}, 12}, {{-3.1f, 0.03f, 3.35f}, {0.14f, 0, 0.05f}, 7}, {{0.55f, 0.03f, 2.75f}, {0.03f, 0, 0.15f}, 6}, {{2.35f, 0.03f, 2.05f}, {-0.13f, 0, 0.05f}, 6}, {{3.6f, 0.03f, 3.0f}, {-0.05f, 0, -0.15f}, 6}, {{0.35f, 0.03f, 4.95f}, {0.02f, 0, 0.0f}, 1}}
                                               : std::vector<Line>{{{-0.9f, 0.03f, -0.4f}, {0.15f, 0, 0.05f}, 6}, {{0.7f, 0.03f, 0.1f}, {-0.05f, 0, 0.15f}, 4}};
        int n = 0;
        for (const Line& q : queues) for (int i = 0; i < int(float(q.most) * k.busy + 0.5f); ++i, ++n) { const Vec3 p = q.from + q.step * float(i) + Vec3{0.02f * std::sin(float(n) * 5.0f), 0, 0.02f * std::cos(float(n) * 3.0f)}; put(stand_[(n * 3 + 1) % 8], Mat4::translation(p) * Mat4::rotationY(std::atan2(-q.step.x, -q.step.z) + 0.25f * std::sin(c * 0.4f + float(n) * 2.0f))); }
        // And everyone strolling between them, round and round the park.
        const std::vector<Vec3> walkBig{{0, 0.03f, 4.3f}, {-1.15f, 0.03f, 3.8f}, {-1.3f, 0.03f, 2.6f}, {-1.1f, 0.03f, 0.75f}, {0.3f, 0.03f, 0.62f}, {1.45f, 0.03f, 0.75f}, {1.35f, 0.03f, 2.2f}, {1.1f, 0.03f, 3.6f}}, walkSmall{{0, 0.03f, 1.9f}, {-0.9f, 0.03f, 0.9f}, {-0.1f, 0.03f, 0.1f}, {0.2f, 0.03f, 1.0f}};
        const auto& way = k.big ? walkBig : walkSmall; float round = 0; for (size_t i = 0; i < way.size(); ++i) round += (way[(i + 1) % way.size()] - way[i]).length();
        const int strolling = int((k.big ? 24.0f : 7.0f) * k.busy);
        for (int i = 0; i < strolling; ++i) {
            const float dir = i % 2 ? 1.0f : -1.0f, pace = 0.2f + 0.02f * float(i % 4); float d = std::fmod(c * pace * dir + float(i) * 1.37f, round); if (d < 0) d += round;
            size_t j = 0; float len = 0; while (d > (len = (way[(j + 1) % way.size()] - way[j]).length())) { d -= len; j = (j + 1) % way.size(); }
            const Vec3 a = way[j], b2 = way[(j + 1) % way.size()], ahead = (b2 - a) * (dir / len); const Vec3 p = a + (b2 - a) * (d / len) + Vec3{ahead.z, 0, -ahead.x} * (0.09f + 0.09f * float(i % 3));
            const int look = i % kLooks; const float stride = citizenmesh::kStride * (look == 3 ? 0.7f : 1.0f); const citizenmesh::Step q = citizenmesh::step(c * pace / stride + float(i) * 0.31f, false);
            batch_.place(walk_ + look * citizenmesh::kWalkPoses + q.a, walk_ + look * citizenmesh::kWalkPoses + q.b, q.mix, k.frame * Mat4::translation(p) * Mat4::rotationY(std::atan2(ahead.x, ahead.z)));
        }
    }
    batch_.upload();
}

void Rides::effects(Particles& p, float night) const {
    if (night < 0.05f || !going_) return;
    for (const Park& k : parks_) {
        if (k.busy <= 0.0f) continue;
        const funfair::Layout l = funfair::layout(k.big); const auto at = [&](const Vec3& v) { return k.frame.transformPoint(v); };
        const Color hues[] = {{1.0f, 0.35f, 0.4f, 1}, {0.4f, 0.65f, 1.0f, 1}, {1.0f, 0.8f, 0.35f, 1}, {0.5f, 1.0f, 0.7f, 1}};
        const float turn = clock_ * 0.16f, h = funfair::hub(l);
        // Bulbs along every spoke and round the rim, running outwards.
        for (int i = 0; i < 16; ++i) for (int q = 1; q <= 4; ++q) { const float a = turn + float(i) / 16.0f * kTwoPi, r = l.wheelRadius * float(q) / 4.0f, on = 0.45f + 0.55f * (std::fmod(clock_ * 3.0f - float(q) + 40.0f, 4.0f) < 1.6f); Color c = hues[(i / 2 + int(clock_ * 0.4f)) % 4]; c.a = 0.95f * night * on; p.sprite(at(l.wheel + Vec3{std::cos(a) * r, h + std::sin(a) * r, 0.24f}), 0.34f, c, 1.0f, -1.0f); c = lerp(c, Color{1, 1, 1, c.a}, 0.7f); p.sprite(at(l.wheel + Vec3{std::cos(a) * r, h + std::sin(a) * r, 0.25f}), 0.1f, c, 1.0f, -1.0f); }
        for (int i = 0; i < 32; ++i) { const float a = turn + float(i) / 32.0f * kTwoPi; Color c = hues[(i + int(clock_ * 5.0f)) % 4]; c.a = 0.8f * night; p.sprite(at(l.wheel + Vec3{std::cos(a) * l.wheelRadius, h + std::sin(a) * l.wheelRadius, 0.24f}), 0.22f, c, 1.0f, -1.0f); }
        for (int i = 0; i < 20; ++i) { const float a = float(i) / 20.0f * kTwoPi - clock_ * 0.55f; p.sprite(at(l.carousel + Vec3{std::cos(a) * 1.1f, 0.93f, std::sin(a) * 1.1f}), 0.2f, Color{1.0f, 0.85f, 0.5f, 0.9f * night}, 1.0f, -1.0f); p.sprite(at(l.swing + Vec3{std::cos(a) * 0.8f, 1.87f, std::sin(a) * 0.8f}), 0.17f, Color{0.6f, 1.0f, 0.9f, 0.8f * night}, 1.0f, -1.0f); }
        p.sprite(at(l.carousel + Vec3{0, 0.7f, 0}), 3.0f, Color{1.0f, 0.75f, 0.4f, 0.4f * night}, 1.0f, -1.0f);
        if (l.tower) for (int i = 0; i < 18; ++i) { Color c = hues[(i / 2 + int(clock_ * 6)) % 4]; c.a = 0.85f * night; p.sprite(at(l.drop + Vec3{0, 0.4f + 0.23f * float(i), 0}), 0.42f, c, 1.0f, -1.0f); }
        if (l.coaster) {
            const funfair::Track& t = funfair::track(k.wooden);
            for (size_t i = 0; i < t.points.size(); i += 10) { Color c = hues[(i / 40 + size_t(clock_ * 3.0f)) % 4]; c.a = 0.85f * night; p.sprite(at(t.points[i].at - t.points[i].up * 0.1f), 0.17f, c, 1.0f, -1.0f); }
            p.sprite(at({0, 1.1f, 0.2f}), 2.6f, Color{1.0f, 0.6f, 0.3f, 0.35f * night}, 1.0f, -1.0f);
        }
        if (k.big) for (float x : {-0.8f, -0.4f, 0.0f, 0.4f, 0.8f}) p.sprite(at({x, 1.25f, 4.9f}), 0.6f, Color{1.0f, 0.5f, 0.75f, 0.5f * night}, 1.0f, -1.0f);
    }
}

bool Rides::seat(int32_t building, int kind, Vec3& eye, Vec3& forward, Vec3& up) const {
    for (const Park& k : parks_) {
        if (k.id != building) continue;
        const funfair::Layout l = funfair::layout(k.big);
        if (kind == Coaster && l.coaster) {
            const auto p = funfair::track(k.wooden).at(train(clock_, k.wooden) + kPlatform + 0.03f);
            eye = k.frame.transformPoint(p.at + p.up * 0.235f); forward = k.frame.transformDirection((p.along - p.up * 0.12f).normalised()); up = k.frame.transformDirection(p.up); return true;
        }
        if (kind == Wheel) {
            const float a = clock_ * 0.16f, look = clock_ * 0.05f;
            eye = k.frame.transformPoint(l.wheel + Vec3{std::cos(a) * l.wheelRadius, funfair::hub(l) + std::sin(a) * l.wheelRadius - 0.1f, 0.2f}); forward = Vec3{std::sin(look), -0.2f, std::cos(look)}.normalised(); up = {0, 1, 0}; return true;
        }
    }
    return false;
}

} // namespace cityscape
