#include "agents/match_day.h"
#include "render/quality.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
constexpr int kLooks = 5, kPoses = citizenmesh::kPoses;
citizenmesh::Kit kitOf(int sport, int team) {
    const char* tops[4][2] = {{"2466AE", "C8372D"}, {"8E1F2D", "ECEBE4"}, {"F2F0E8", "8D9297"}, {"C32A33", "EFF1F2"}};
    const char* legs[4][2] = {{"F0F0EC", "F0F0EC"}, {"E9E6DC", "1F3F7A"}, {"EDEAE0", "9BA0A5"}, {"1C2A4A", "1B1D22"}};
    const char* hats[4][2] = {{"", ""}, {"8E1F2D", "1F3F7A"}, {"1F6043", "B3382E"}, {"C32A33", "1B1D22"}};
    citizenmesh::Kit k; k.top = palette::hex(tops[sport][team]); k.legs = palette::hex(legs[sport][team]); k.shorts = sport == 0; k.club = sport == 0 ? team + 1 : 0; k.hat = sport == 0 ? 0 : sport == 2 ? 2 : 1; if (k.hat) k.head = palette::hex(hats[sport][team]);
    return k;
}
void fan(MeshBuilder& mb, const Color& top, const Color& skin, const Color& hair, const Color& legs, bool up) {
    // Somebody in the crowd: enough of a person at the distance they are seen.
    const float lift = up ? 0.075f : 0.0f;
    // Limbs and body are rounded, shoulders slope, and there are eyes to look back with.
    const auto limb = [&](const Vec3& a, const Vec3& b, float ra, float rb, const Color& c) { const Vec3 d = (b - a).normalised(), u = cross(d, std::fabs(d.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}).normalised(), w = cross(d, u); const auto on = [&](const Vec3& o, float r, int i) { const float t = float(i) * kPi / 3.0f; return o + (u * std::cos(t) + w * std::sin(t)) * r; }; for (int i = 0; i < 6; ++i) mb.addQuad(on(a, ra, i), on(b, rb, i), on(b, rb, i + 1), on(a, ra, i + 1), c); };
    for (float e : {-1.0f, 1.0f}) { const Vec3 hip{e * 0.015f, 0.035f + lift, 0}, knee = up ? Vec3{e * 0.016f, 0.0f, 0.012f} : Vec3{e * 0.019f, 0.036f, 0.062f}; limb(hip, knee, 0.0165f, 0.0125f, legs); limb(knee, {e * 0.018f, -0.05f, up ? 0.008f : 0.064f}, 0.0125f, 0.009f, legs); }
    mb.addCylinder({0, 0.024f + lift, 0}, 0.030f, 0.038f, 0.078f, 8, top, true); mb.addCylinder({0, 0.102f + lift, 0}, 0.038f, 0.013f, 0.016f, 8, top, true); mb.addCylinder({0, 0.112f + lift, 0}, 0.010f, 0.010f, 0.018f, 6, skin, true);
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.0072f, 0.150f + lift, 0.0215f}, {0.0062f, 0.0032f, 0.002f}, palette::hex("23201E")); mb.addBox({e * 0.0072f, 0.1555f + lift, 0.0212f}, {0.0075f, 0.0014f, 0.002f}, hair); } mb.addBox({0, 0.1365f + lift, 0.0195f}, {0.0085f, 0.0016f, 0.002f}, palette::hex("8A4A43"));
    mb.addFacetedSphere({0, 0.148f + lift, 0.002f}, {0.0185f, 0.0245f, 0.021f}, 5, 7, skin); mb.addFacetedSphere({0, 0.157f + lift, -0.004f}, {0.0205f, 0.0205f, 0.021f}, 4, 7, hair);
    for (float e : {-1.0f, 1.0f}) { const Vec3 shoulder{e * 0.034f, 0.100f + lift, 0}; if (up) { const Vec3 elbow{e * 0.050f, 0.138f + lift, 0.008f}; limb(shoulder, elbow, 0.0100f, 0.0082f, top); limb(elbow, {e * 0.042f, 0.190f + lift, 0.012f}, 0.0078f, 0.0060f, skin); } else { const Vec3 elbow{e * 0.043f, 0.060f, 0.008f}; limb(shoulder, elbow, 0.0100f, 0.0082f, top); limb(elbow, {e * 0.020f, 0.052f, 0.050f}, 0.0078f, 0.0060f, skin); } }
}
float flatLength(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
}

int MatchDay::person(int sport, int team, int look, int pose, int detail) {
    int& m = people_[size_t((((sport * 2 + team) * kLooks + look) * kPoses + pose) * 2 + detail)];
    if (m < 0) { const citizenmesh::Kit k = kitOf(sport, team); m = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, CitizenRole::Resident, 8800 + look + team * 5 + sport * 70, pose, detail, &k); }); }
    return m;
}

void MatchDay::begin(Live& g, const BuildingInstance& b, const Matches::Game& m) {
    const Vec3 f{float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f};
    g.sport = m.sport; g.seed = m.seed; g.players.clear(); g.scored = 0; g.party = 0; g.holder = -1; g.flight = -1; g.phase = 0; g.wait = 1.5f; g.line = 0; g.down = 0; g.side = int(m.seed & 1u);
    // Joining part way through: what has happened has happened.
    for (const Matches::Event& e : m.events) g.scored += e.at <= m.through;
    const bool big = b.def->id != "sports_field";
    if (g.sport == Sport::Football) { g.L = f.x * (big ? 0.56f : 0.86f) - 0.12f; g.W = f.z * (big ? 0.46f : 0.78f) - 0.12f; }
    else if (g.sport == Sport::American) { g.L = f.x * 0.60f; g.W = g.L * 0.444f; }
    else if (g.sport == Sport::Hockey) { g.L = f.x * 0.62f; g.W = g.L * 0.46f; }
    else { g.R = std::min(f.x, f.z) * 0.80f; g.home = {-f.x * 0.36f, 0, f.z * 0.36f}; }
    const int each = g.sport == Sport::Hockey ? 6 : g.sport == Sport::Baseball ? 9 : big ? 11 : 7;
    for (int t = 0; t < 2; ++t) for (int i = 0; i < (g.sport == Sport::Baseball && t == 1 ? 3 : each); ++i) {
        Player p; p.team = t; p.slot = i; p.phase = rng_.range(0.0f, 1.0f); p.top = (g.sport == Sport::Hockey ? 1.75f : 1.05f) * rng_.range(0.88f, 1.12f);
        p.at = {rng_.range(-0.4f, 0.4f) * g.L, 0, rng_.range(-0.4f, 0.4f) * g.W}; if (g.sport == Sport::Baseball) p.at = g.home + Vec3{0.8f, 0, -0.8f}; p.want = p.at; g.players.push_back(p);
    }
    g.ball = g.sport == Sport::Baseball ? g.home : Vec3{};
}

// Everybody runs for where they want to be.
void MatchDay::run(Live& g, float dt) {
    for (size_t i = 0; i < g.players.size(); ++i) {
        Player& p = g.players[i];
        Vec3 d = p.want - p.at; d.y = 0; const float far = d.length();
        // Room between them.
        Vec3 push{}; for (size_t k = 0; k < g.players.size(); ++k) if (k != i) { const Vec3 o = p.at - g.players[k].at; const float n = flatLength(o); if (n < 0.13f && n > 1e-4f) push += o * ((0.13f - n) / n * 3.0f); }
        const float want = std::min(p.top, far * 2.6f); p.speed += clampf(want - p.speed, -4.0f * dt, 2.4f * dt);
        const Vec3 step = (far > 0.01f ? d / far * std::min(p.speed * dt, far) : Vec3{}) + push * dt;
        p.at += step;
        const float went = flatLength(step);
        if (went > 0.002f * dt * 60.0f * 0.5f && p.speed > 0.12f) { const float to = std::atan2(step.x, step.z) * kRad2Deg, off = std::fmod(to - p.heading + 540.0f, 360.0f) - 180.0f; p.heading += off * std::min(1.0f, dt * 9.0f); }
        else { p.speed = std::min(p.speed, 0.3f); const Vec3 look = g.ball - p.at; const float off = std::fmod(std::atan2(look.x, look.z) * kRad2Deg - p.heading + 540.0f + 720.0f, 360.0f) - 180.0f; p.heading += off * std::min(1.0f, dt * 4.0f); }
        p.phase += went / (g.sport == Sport::Hockey ? 0.85f : p.speed > 0.42f ? citizenmesh::kRunStride : citizenmesh::kStride * (1.0f + p.speed));
    }
}

// Football and ice hockey: keep it, pass it, lose it, shoot.
void MatchDay::passing(Live& g, const Matches::Game& m, float dt) {
    const bool ice = g.sport == Sport::Hockey; const float goal = g.L * (ice ? 0.42f : 0.5f);
    static const float eleven[11][2] = {{0.02f, 0}, {0.17f, -0.3f}, {0.17f, 0.3f}, {0.22f, -0.8f}, {0.22f, 0.8f}, {0.40f, -0.35f}, {0.40f, 0.35f}, {0.46f, -0.85f}, {0.46f, 0.85f}, {0.60f, -0.28f}, {0.60f, 0.28f}};
    static const float seven[7][2] = {{0.02f, 0}, {0.2f, -0.45f}, {0.2f, 0.45f}, {0.4f, -0.7f}, {0.4f, 0.0f}, {0.4f, 0.7f}, {0.58f, 0}}; static const float six[6][2] = {{0.09f, 0}, {0.25f, -0.4f}, {0.25f, 0.4f}, {0.5f, -0.6f}, {0.5f, 0.6f}, {0.55f, 0}};
    const int each = int(g.players.size()) / 2; const auto& slots = each == 6 ? six : each == 7 ? seven : eleven;
    if (g.party > 0) {
        // The scorers pile together; the others trudge back.
        g.party -= dt;
        for (Player& p : g.players) p.want = p.team == g.partySide ? Vec3{(g.partySide ? -1.0f : 1.0f) * goal * 0.72f, 0, g.W * 0.3f} + Vec3{std::sin(float(p.slot) * 2.1f), 0, std::cos(float(p.slot) * 2.1f)} * 0.2f : Vec3{(p.team ? 0.5f - slots[p.slot][0] * 0.8f : slots[p.slot][0] * 0.8f - 0.5f) * g.L, 0, slots[p.slot][1] * g.W * 0.5f};
        if (g.party <= 0) { g.ball = {}; g.flight = -1; g.holder = -1; g.wait = 2.4f; g.phase = 1; }
        run(g, dt); return;
    }
    const auto nearest = [&](int team, const Vec3& at, bool keeper) { int best = -1; float d = 1e9f; for (size_t i = 0; i < g.players.size(); ++i) { const Player& p = g.players[i]; if (p.team != team || (!keeper && p.slot == 0)) continue; const float n = flatLength(p.at - at); if (n < d) { d = n; best = int(i); } } return best; };
    // A goal that is due: whoever is best placed shoots, and it goes in.
    int due = 0; for (const Matches::Event& e : m.events) due += e.at <= m.through;
    if (due > g.scored && g.shooter < 0) {
        const int side = m.events[size_t(g.scored)].side; const float way = side ? -1.0f : 1.0f; const int who = nearest(side, {way * goal * 0.6f, 0, 0}, false);
        g.players[size_t(who)].at += (Vec3{way * goal * 0.62f, 0, rng_.range(-0.25f, 0.25f) * g.W} - g.players[size_t(who)].at) * 0.15f;
        g.shooter = who; g.next = -2; send(g, {way * (goal + 0.03f), ice ? 0.03f : 0.08f, rng_.range(-0.05f, 0.05f)}, ice ? 5.5f : 3.6f, ice ? 0.0f : 0.1f);
    }
    for (Player& p : g.players) {
        // Hold the shape, slid towards the ball.
        const float mine = p.team ? -1.0f : 1.0f, push = g.holder >= 0 && g.players[size_t(g.holder)].team == p.team ? 0.12f : -0.05f;
        float x = (slots[p.slot][0] - 0.5f + push) * g.L * mine + g.ball.x * 0.42f, z = slots[p.slot][1] * g.W * 0.45f + g.ball.z * 0.3f;
        if (p.slot == 0) { x = -mine * goal * (ice ? 0.95f : 0.955f); z = clampf(g.ball.z * 0.25f, -0.12f, 0.12f); }
        p.want = {clampf(x, -g.L * 0.48f, g.L * 0.48f), 0, clampf(z, -g.W * 0.46f, g.W * 0.46f)};
    }
    for (int t = 0; t < 2; ++t) { const int c = nearest(t, g.ball, false); if (c >= 0 && c != g.holder) g.players[size_t(c)].want = g.ball; }
    if (g.flight >= 0) {
        g.flight += dt / g.lasts; const float u = std::min(1.0f, g.flight); g.ball = lerp(g.from, g.to, u); g.ball.y = lerpf(g.from.y, g.to.y, u) + g.arc * 4.0f * u * (1.0f - u);
        if (g.next >= 0) g.players[size_t(g.next)].want = g.to;
        if (u >= 1.0f) {
            g.flight = -1;
            if (g.next == -2) { g.partySide = m.events[size_t(g.scored)].side; g.party = 5.5f; ++g.scored; g.shooter = -1; }
            else { g.holder = g.next; g.wait = rng_.range(0.5f, 1.5f); }
        }
    } else if (g.holder < 0) {
        // Kick-off.
        g.wait -= dt; const int side = g.phase ? 1 - g.partySide : int(g.seed & 1u); const int who = nearest(side, {}, false); if (who >= 0) g.players[size_t(who)].want = {side ? 0.06f : -0.06f, 0, 0};
        if (g.wait <= 0 && who >= 0) { g.holder = who; g.wait = 0.4f; }
    } else {
        Player& h = g.players[size_t(g.holder)]; const float way = h.team ? -1.0f : 1.0f;
        h.want = {clampf(h.at.x + way * 0.8f, -goal * 0.92f, goal * 0.92f), 0, h.at.z + std::sin(g.clock * 0.9f + float(g.holder)) * 0.35f};
        const float a = h.heading * kDeg2Rad; const float ahead = ice ? 0.17f : 0.075f; g.ball = h.at + Vec3{std::sin(a), 0, std::cos(a)} * (ahead + (ice ? 0.0f : 0.03f * std::fabs(std::sin(h.phase * kTwoPi)))) + Vec3{0, 0.0f, 0}; g.ball.y = ice ? 0.012f : 0.03f;
        if ((g.wait -= dt) <= 0) {
            const float left = goal - h.at.x * way;
            if (left < g.L * 0.24f && rng_.chance(0.45f)) {      // a shot, saved
                int k = -1; for (size_t i = 0; i < g.players.size(); ++i) if (g.players[i].team != h.team && g.players[i].slot == 0) k = int(i);
                g.next = k; send(g, g.players[size_t(k)].at + Vec3{0, 0.06f, rng_.range(-0.06f, 0.06f)}, ice ? 5.0f : 3.2f, ice ? 0.0f : 0.08f);
            } else {
                int best = -1; float score = -1e9f;
                for (size_t i = 0; i < g.players.size(); ++i) { const Player& p = g.players[i]; if (int(i) == g.holder || p.team != h.team || p.slot == 0) continue; const float d = flatLength(p.at - h.at), v = (p.at.x - h.at.x) * way * 0.8f - std::fabs(d - 1.0f) * 0.7f + rng_.range(-0.7f, 0.7f); if (v > score) { score = v; best = int(i); } }
                const Vec3 to = g.players[size_t(best)].at + Vec3{way * 0.15f, 0, 0}; const int thief = nearest(1 - h.team, (to + h.at) * 0.5f, false);
                g.next = rng_.chance(0.24f) ? thief : best; const float d = flatLength(to - h.at); Vec3 aim = g.next == thief ? g.players[size_t(thief)].at : to; aim.y = 0.03f; send(g, aim, ice ? 4.2f : 2.6f, !ice && d > 1.3f ? 0.28f : 0.0f);
            }
            g.holder = -1; if (g.next < 0) g.next = 0; g.phase = 0;
        }
        if (g.holder < 0 && g.flight < 0) g.flight = 0;
    }
    run(g, dt);
}

void MatchDay::gridiron(Live& g, const Matches::Game& m, float dt) {
    int due = 0; for (const Matches::Event& e : m.events) due += e.at <= m.through;
    const float zone = g.L * 0.417f;
    if (g.party > 0) { g.party -= dt; for (Player& p : g.players) p.want = p.team == g.partySide ? Vec3{(g.partySide ? -1.0f : 1.0f) * g.L * 0.455f, 0, 0} + Vec3{std::sin(float(p.slot)), 0, std::cos(float(p.slot))} * 0.24f : Vec3{0, 0, (float(p.slot) - 5) * 0.15f}; if (g.party <= 0) { g.side = 1 - g.partySide; g.line = (g.side ? 0.5f : -0.5f) * zone; g.down = 0; g.phase = 0; g.wait = 3.2f; } run(g, dt); return; }
    if (g.phase == 0) {
        // Line up.
        const float w = g.side ? -1.0f : 1.0f;
        for (Player& p : g.players) { const bool has = p.team == g.side; const float e = has ? -w : w; const int s = p.slot; Vec3 at{g.line + e * 0.09f, 0, (float(s) - 3.0f) * 0.13f}; if (s == 7) at = {g.line + e * (has ? 0.42f : 0.55f), 0, 0}; if (s == 8) at = {g.line + e * (has ? 0.75f : 0.6f), 0, has ? 0.12f : 0.45f}; if (s >= 9) at = {g.line + e * (has ? 0.09f : 0.5f), 0, (s == 9 ? -1.0f : 1.0f) * g.W * 0.4f}; p.want = at; }
        g.ball = {g.line, 0.03f, 0};
        if ((g.wait -= dt) <= 0) { g.phase = 1; g.wait = 0; g.holder = -1; for (size_t i = 0; i < g.players.size(); ++i) if (g.players[i].team == g.side && g.players[i].slot == (rng_.chance(0.5f) ? 8 : 7)) g.holder = int(i); if (g.holder < 0) for (size_t i = 0; i < g.players.size(); ++i) if (g.players[i].team == g.side && g.players[i].slot == 7) g.holder = int(i); }
        run(g, dt); return;
    }
    g.wait += dt; const float w = g.side ? -1.0f : 1.0f; Player& h = g.players[size_t(g.holder)];
    const bool sure = due > g.scored && m.events[size_t(g.scored)].side == g.side;
    if (due > g.scored && !sure && g.wait > 1.0f) { g.side = 1 - g.side; g.phase = 0; g.wait = 1.6f; run(g, dt); return; }      // a turnover first
    // Out of the pocket, then through whatever gap there is.
    h.want = g.wait < 0.9f ? h.at + Vec3{-w * 0.2f, 0, 0} : h.at + Vec3{w * 0.9f, 0, std::sin(g.wait * 1.7f + float(g.down)) * 0.6f - h.at.z * 0.3f};
    if (sure) h.top = 1.5f;
    float near = 1e9f;
    for (size_t i = 0; i < g.players.size(); ++i) { Player& p = g.players[i]; if (int(i) == g.holder) continue; const float d = flatLength(p.at - h.at); if (p.team != g.side) { near = std::min(near, d); p.want = h.at + Vec3{w * (sure ? -0.3f : 0.12f), 0, 0}; } else p.want = h.at + Vec3{w * (0.35f + 0.1f * float(p.slot % 4)), 0, (float(p.slot) - 5.0f) * 0.11f}; }
    const float a = h.heading * kDeg2Rad; g.ball = h.at + Vec3{std::cos(a) * 0.055f, 0.2f, -std::sin(a) * 0.055f};
    if (h.at.x * w > zone + 0.1f && (sure || due > g.scored)) { g.partySide = g.side; g.party = 6.0f; ++g.scored; h.top = 1.05f; }
    else if (!sure && ((near < 0.12f && g.wait > 2.2f) || g.wait > 6.5f || h.at.x * w > zone - 0.1f)) { g.line = clampf(h.at.x, -zone * 0.85f, zone * 0.85f); if (++g.down >= 4) { g.down = 0; g.side = 1 - g.side; } g.phase = 0; g.wait = 3.4f; }
    run(g, dt);
}

void MatchDay::diamond(Live& g, const Matches::Game& m, float dt) {
    // The home side is in the field; three of the visitors bat, and wait.
    const Vec3 h = g.home; const float base = g.R * 0.25f; const Vec3 bags[4] = {h + Vec3{base, 0, 0}, h + Vec3{base, 0, -base}, h + Vec3{0, 0, -base}, h}, mound = h + Vec3{base * 0.5f, 0, -base * 0.5f};
    const float R = g.R; const Vec3 spots[9] = {mound, h + Vec3{-0.13f, 0, 0.13f}, bags[0] + Vec3{0.05f, 0, -0.14f}, bags[1] + Vec3{0.16f, 0, 0.12f}, bags[1] + Vec3{-0.2f, 0, -0.1f}, bags[2] + Vec3{0.14f, 0, -0.05f}, h + Vec3{R * 0.70f, 0, -R * 0.2f}, h + Vec3{R * 0.54f, 0, -R * 0.54f}, h + Vec3{R * 0.2f, 0, -R * 0.70f}};
    int due = 0; for (const Matches::Event& e : m.events) due += e.at <= m.through;
    for (Player& p : g.players) if (p.team == 0) p.want = spots[p.slot];
    Player& bat = g.players[9]; g.players[10].want = h + Vec3{base * 0.75f, 0, 0.2f}; g.players[11].want = h + Vec3{base * 1.0f, 0, 0.2f};
    g.wait -= dt; g.party = std::max(0.0f, g.party - dt);
    if (g.flight >= 0) { g.flight += dt / g.lasts; const float u = std::min(1.0f, g.flight); g.ball = lerp(g.from, g.to, u); g.ball.y += g.arc * 4.0f * u * (1.0f - u); if (u >= 1.0f) g.flight = -1; }
    const Vec3 plate = h + Vec3{0.06f, 0, 0.055f};
    switch (g.phase) {
        case 0: bat.want = plate; g.ball = mound + Vec3{0.04f, 0.2f, 0}; if (g.wait <= 0) { g.phase = 1; send(g, h + Vec3{0, 0.12f, 0}, 5.0f, 0.02f); } break;
        case 1: bat.want = plate; if (g.flight < 0) {
                const bool homer = due > g.scored; const float a = rng_.range(-1.42f, -0.15f), r = homer ? R * 1.12f : R * rng_.range(0.3f, 0.86f);
                if (!homer && rng_.chance(0.35f)) { g.phase = 0; g.wait = 2.6f; break; }        // a swing and a miss
                g.to = h + Vec3{std::cos(a) * r, 0.02f, std::sin(a) * r}; send(g, g.to, homer ? 2.6f : 2.9f, homer ? 1.6f : rng_.range(0.2f, 0.9f)); g.phase = homer ? 4 : 2; g.down = 0; if (homer) { g.partySide = m.events[size_t(g.scored)].side; g.party = 6.5f; ++g.scored; }
            } break;
        case 2: { bat.want = bags[0]; bat.top = 1.25f; int who = 2; float d = 1e9f; for (int i = 0; i < 9; ++i) if (i != 1) { const float n = flatLength(g.players[size_t(i)].at - g.to); if (n < d) { d = n; who = i; } } g.players[size_t(who)].want = g.to; g.players[size_t(who)].top = 1.35f; g.holder = who; if (g.flight < 0 && d < 0.09f) { g.phase = 3; send(g, bags[0] + Vec3{0, 0.15f, 0}, 3.6f, 0.12f); } break; }
        case 3: bat.want = bags[0]; if (g.flight < 0) { g.phase = 0; g.wait = 3.0f; } break;
        default: bat.top = 0.95f; bat.want = bags[g.down]; if (flatLength(bat.at - bags[g.down]) < 0.06f && ++g.down > 3) { g.phase = 0; g.wait = 2.5f; g.down = 0; } break;
    }
    run(g, dt);
}

void MatchDay::update(const BuildingRegistry& buildings, const Matches& matches, float hour, const Vec3& eye, float dt) {
    if (batch_.empty()) {
        people_.assign(size_t(4 * 2 * kLooks * kPoses * 2), -1);
        const char *skins[] = {"E9C4A3", "C99A74", "8A5A3C", "F0D2B6", "6B4630"}, *hairs[] = {"2A1D16", "5A3B28", "1A1614", "B08A50", "8A8680"};
        const char* colours[] = {"2466AE", "3A78A8", "1E4A7C", "33363D", "CFC8B8", "A8845E", "8E1F2D", "C8372D", "4C7A55", "93BCC6"};
        for (int u = 0; u < 2; ++u) for (int i = 0; i < 10; ++i) fans_[u][i] = batch_.add([&](MeshBuilder& mb) { fan(mb, palette::hex(colours[i]), palette::hex(skins[i % 5]), palette::hex(hairs[(i * 3) % 5]), palette::hex(i % 2 ? "33415C" : "2B2D33"), u == 1); });
        // Close to, the people in the seats are as real as anyone else.
        for (int d = 0; d < 2; ++d) for (int u = 0; u < 2; ++u) for (int i = 0; i < 10; ++i) seated_[d][u][i] = batch_.add([&](MeshBuilder& mb) { citizenmesh::Kit k; k.top = palette::hex(colours[i]); k.legs = palette::hex(i % 2 ? "33415C" : "2B2D33"); citizenmesh::build(mb, i % 4 == 3 ? CitizenRole::Shopper : CitizenRole::Resident, 9400 + i * 131, u ? citizenmesh::kBenchCheer : citizenmesh::kBench, d, nullptr); });
        ball_[0] = batch_.add([](MeshBuilder& mb) { mb.addFacetedSphere({}, Vec3{0.026f}, 7, 10, palette::hex("F7F7F2")); }); ball_[1] = batch_.add([](MeshBuilder& mb) { mb.addFacetedSphere({}, {0.02f, 0.02f, 0.034f}, 6, 9, palette::hex("7A3F20")); }); ball_[2] = batch_.add([](MeshBuilder& mb) { mb.addFacetedSphere({}, Vec3{0.014f}, 6, 8, palette::hex("FAFAF5")); }); ball_[3] = batch_.add([](MeshBuilder& mb) { mb.addCylinder({}, 0.018f, 0.018f, 0.012f, 10, palette::hex("15161A"), true); });
        stick_ = batch_.add([](MeshBuilder& mb) { const Color wood = palette::hex("C9A468"); mb.pushMatrix(); mb.translate({0.055f, 0.015f, 0.17f}); mb.rotateX(-42.0f); mb.addGroundedBox({}, {0.009f, 0.24f, 0.009f}, wood); mb.popMatrix(); mb.addBox({0.03f, 0.012f, 0.175f}, {0.07f, 0.018f, 0.008f}, palette::hex("23262B")); });
        bat_ = batch_.add([](MeshBuilder& mb) { mb.pushMatrix(); mb.translate({0.05f, 0.24f, 0.0f}); mb.rotateX(-35.0f); mb.addCylinder({}, 0.006f, 0.012f, 0.2f, 7, palette::hex("D9B77A"), true); mb.popMatrix(); });
        for (int l = 0; l < 4; ++l) for (int p = 0; p < citizenmesh::kWalkPoses; ++p) skater_[l][p] = batch_.add([&](MeshBuilder& mb) { citizenmesh::build(mb, l == 3 ? CitizenRole::Child : CitizenRole::Resident, 8300 + l * 29, p, 1); });
    }
    clock_ += dt; batch_.begin(); noise_ = Noise{}; watching_ = 0;
    live_.erase(std::remove_if(live_.begin(), live_.end(), [&](const Live& l) { const Matches::Game* m = matches.at(l.venue); return !m || !m->on; }), live_.end());
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || b.def->archetype != BuildingArchetype::Stadium || (b.worldCentre - eye).length() > 120.0f) continue;
        const float far = (b.worldCentre - eye).length();
        const Mat4 frame = Mat4::translation(b.worldCentre) * Mat4::rotationY(float(b.rotation) * 90.0f * kDeg2Rad);
        const Matches::Game* m = matches.at(b.id);
        Live* g = nullptr;
        if (m && m->on) {
            for (Live& l : live_) if (l.venue == b.id) g = &l;
            if (!g) { live_.emplace_back(); g = &live_.back(); g->venue = b.id; g->seed = ~m->seed; }
            if (g->seed != m->seed) begin(*g, b, *m);
            g->frame = frame; g->centre = b.worldCentre; g->clock += dt; const float before = g->party;
            if (dt > 0) { if (g->sport == Sport::American) gridiron(*g, *m, dt); else if (g->sport == Sport::Baseball) diamond(*g, *m, dt); else passing(*g, *m, dt); }
            const int s = int(g->sport); const bool ice = g->sport == Sport::Hockey; const int detail = far < 24.0f * gQuality.reach ? 1 : 0;
            for (const Player& p : g->players) {
                const bool joy = g->party > 0 && p.team == g->partySide && g->sport != Sport::Baseball && p.speed < 0.45f;
                const int pose = joy ? citizenmesh::kCheer : p.speed > 0.1f ? 0 : (g->sport == Sport::Baseball && (p.slot == 0) ? citizenmesh::kWork : citizenmesh::kStand);
                const Mat4 t = frame * Mat4::translation(p.at + Vec3{0, 0.036f + (joy ? 0.03f * std::fabs(std::sin(g->clock * 8.0f + float(p.slot))) : 0.0f), 0}) * Mat4::rotationY(p.heading * kDeg2Rad) * Mat4::rotationX(ice ? 0.16f : 0.0f);
                if (pose == 0) { const citizenmesh::Step q = citizenmesh::step(p.phase, !ice && p.speed > 0.42f); const int from = person(s, p.team, p.slot % kLooks, q.a, detail), to = person(s, p.team, p.slot % kLooks, q.b, detail); batch_.place(from, to, q.mix, t); }
                else batch_.place(person(s, p.team, p.slot % kLooks, pose, detail), t);
                if (ice && stick_ >= 0) batch_.place(stick_, t); if (g->sport == Sport::Baseball && p.team == 1 && p.slot == 0 && g->phase < 2) batch_.place(bat_, t);
            }
            batch_.place(ball_[s], frame * Mat4::translation(g->ball + Vec3{0, 0.036f, 0}) * Mat4::rotationX(g->clock * (ice ? 0.0f : 9.0f)));
            const float near = 1.0f / (1.0f + far * far / 700.0f) * saturate(float(m->crowd) / 260.0f + 0.1f);
            if (near > noise_.level) { noise_.level = near; noise_.at = b.worldCentre; noise_.cheer = g->party > 0 && before <= 0; }
        } else if (b.def->id == "ice_rink" && hour > 9.0f && hour < 17.0f && far < 70.0f) {
            // Nobody playing: anyone can have a go on the ice.
            const float L = (float(b.def->sizeX) - 0.14f) * 0.62f, W = L * 0.46f;
            for (int i = 0; i < 16; ++i) { const float pace = 0.55f + 0.11f * float(i % 5), r = 0.62f + 0.06f * float(i % 6), a = clock_ * pace / (L * 0.38f) + float(i) * 2.4f; const Vec3 p{std::cos(a) * L * 0.42f * r / 0.8f, 0.036f, std::sin(a) * W * 0.40f * r / 0.8f}; const float h = std::atan2(-std::sin(a) * L * 0.42f, std::cos(a) * W * 0.40f); batch_.place(skater_[i % 4][citizenmesh::step(clock_ * pace * 0.9f + float(i) * 0.31f, false).a], skater_[i % 4][citizenmesh::step(clock_ * pace * 0.9f + float(i) * 0.31f, false).b], citizenmesh::step(clock_ * pace * 0.9f + float(i) * 0.31f, false).mix, frame * Mat4::translation(p) * Mat4::rotationY(h) * Mat4::rotationX(0.08f)); }
        }
        // The crowd.
        if (far > 95.0f) continue;
        auto& seats = seats_[b.id]; if (seats.empty()) seats = venues::seats(b.def->id, {float(b.def->sizeX) - 0.14f, 0, float(b.def->sizeZ) - 0.14f});
        if (seats.empty()) continue;
        float full = m ? (m->on ? float(m->crowd) / float(std::max(1, m->seats)) : 0.0f) : hour > 9.0f && hour < 21.0f ? 0.4f : 0.0f;
        const int most = far < 45.0f ? 900 : 500; const float thin = std::min(1.0f, float(most) / float(seats.size()));
        for (size_t i = 0; i < seats.size(); ++i) {
            const uint32_t r = uint32_t(i) * 2654435761u ^ uint32_t(b.id) * 97u; if (float((r >> 8) % 1000u) * 0.001f >= full * thin) continue;
            ++watching_;
            // A corner of the ground is the visitors'.
            const bool visitor = seats[i].at.x > 0 && seats[i].at.z > 0 && i % 5 == 0; int look = visitor ? 7 : int((r >> 18) % 10u); if (look == 7 && !visitor) look = 0;
            const bool joy = g && g->party > 0.6f && ((r >> 4) % 8u) != 0 && (visitor == (g->partySide == 1)), wave = g && std::fabs(std::fmod(clock_ * 3.0f, 60.0f) - (seats[i].at.x + seats[i].at.z) - 8.0f) < 0.7f, stir = std::sin(clock_ * 0.7f + float(r % 628u) * 0.01f) > 0.985f;
            const float off = (frame.transformPoint(seats[i].at) - eye).length(); const int up = joy || wave || stir ? 1 : 0;
            batch_.place(off < 5.0f * gQuality.reach ? seated_[1][up][look] : off < 9.0f * gQuality.reach ? seated_[0][up][look] : fans_[up][look], frame * Mat4::translation(seats[i].at + Vec3{0, joy ? 0.02f * std::fabs(std::sin(clock_ * 7.0f + float(r % 7u))) : 0.0f, 0}) * Mat4::rotationY(seats[i].facing * kDeg2Rad));
        }
    }
    batch_.upload();
}

bool MatchDay::ball(int32_t venue, Vec3& at) const { for (const Live& l : live_) if (l.venue == venue) { at = l.frame.transformPoint(l.ball); return true; } return false; }

} // namespace cityscape
