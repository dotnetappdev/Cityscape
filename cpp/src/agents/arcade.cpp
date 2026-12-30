// The machines in the arcade: Brick Basher, Star Raid and Road Racer. Each is
// played on a screen 1.2 across and 0.7 high, drawn on the cabinet itself.
#include "agents/indoors.h"
#include "agents/furniture.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
using namespace indoor;
namespace {
constexpr float kSmall = 0.45f;                       // the screen against the one at home
const char* kNames[] = {"Brick Basher", "Star Raid", "Road Racer"};
Color glow(const char* c) { return palette::hex(c).withAlpha(0.0f); }
Vec2 foeAt(int i, float ex, float ey) { return {-0.42f + 0.12f * float(i % 8) + ex, 0.24f - 0.085f * float(i / 8) - ey}; }
void art(MeshBuilder& mb, const char* const* rows, int high, float cell, const Color& c, float z = 0.010f) {
    for (int y = 0; y < high; ++y) { const int wide = int(std::string(rows[y]).size()); for (int x = 0; x < wide; ++x) if (rows[y][x] != ' ') mb.addBox({(float(x) - float(wide - 1) * 0.5f) * cell, (float(high - 1) * 0.5f - float(y)) * cell, z}, {cell, cell, 0.004f}, c); }
}
}

void Indoors::playOn(int machine, Life& me) {
    if (me.cash < 1) { say("You haven't a dollar for the slot."); return; }
    me.cash -= 1; cues_.push_back(Player::Cue::Cash); game_ = {}; auto& g = game_; g.on = true; g.kind = machine; g.vy = 0; g.brick.fill(1); telly_ = screens_[size_t(machine)]; tellyFace_ = 90; pace_ = 0;
    for (int i = 0; i < 6; ++i) g.cars[size_t(i)] = {0.18f * float(rng_.range(-2, 3)), 0.5f + 0.32f * float(i)};
    say(machine == 0 ? "A and D to move, Space to serve. Esc to stop." : machine == 1 ? "A and D to move, Space to fire. Esc to stop." : "A and D to steer. Mind the traffic. Esc to stop.", 5);
}

void Indoors::arcadeGame(const Player::Controls& c, Life& me, float dt) {
    auto& g = game_; const int which = g.kind; if (which == 0) tellyGame(c, me, dt);
    else {
        const auto miss = [&] { cues_.push_back(Player::Cue::Miss); if (--g.lives <= 0) { g.on = false; say("Game over. You scored " + std::to_string(g.score) + ".", 6); } };
        g.t += dt; me.fun = std::min(100.0f, me.fun + 2.5f * dt); const float edge = which == 1 ? 0.55f : 0.40f; g.bat = clampf(g.bat + c.side * (which == 1 ? 0.95f : 0.80f) * dt + c.turn * 0.012f, -edge, edge);
        if (which == 1) {
            // They march across, drop a row at each edge, and shoot back.
            int left = 0; float lo = 9, hi = -9; for (int i = 0; i < 24; ++i) if (g.brick[size_t(i)]) { ++left; const Vec2 p = foeAt(i, g.ex, g.ey); lo = std::min(lo, p.x); hi = std::max(hi, p.x); if (p.y < -0.22f) { g.ey = 0; miss(); return; } }
            if (!left) { ++g.level; for (int i = 0; i < 24; ++i) g.brick[size_t(i)] = 1; g.ex = g.ey = 0; g.shotY = g.foeY = -9; cues_.push_back(Player::Cue::Goal); say("Wave " + std::to_string(g.level) + "!", 3); return; }
            g.ex += g.dir * (0.07f + 0.02f * float(g.level) + 0.006f * float(24 - left)) * dt; if ((hi > 0.56f && g.dir > 0) || (lo < -0.56f && g.dir < 0)) { g.dir = -g.dir; g.ey += 0.045f; }
            if ((c.use || c.jump) && g.shotY < -1) { g.shotX = g.bat; g.shotY = -0.25f; cues_.push_back(Player::Cue::Step); }
            if (g.shotY > -1) { g.shotY += 1.1f * dt; if (g.shotY > 0.36f) g.shotY = -9; for (int i = 0; i < 24 && g.shotY > -1; ++i) if (g.brick[size_t(i)]) { const Vec2 p = foeAt(i, g.ex, g.ey); if (std::fabs(p.x - g.shotX) < 0.046f && std::fabs(p.y - g.shotY) < 0.034f) { g.brick[size_t(i)] = 0; g.score += (30 - 10 * (i / 8)) * g.level; g.shotY = -9; cues_.push_back(Player::Cue::Kick); } } }
            if (g.foeY < -1) { if (rng_.chance(std::min(1.0f, dt * (0.7f + 0.25f * float(g.level))))) { int n = rng_.range(0, left); for (int i = 0; i < 24; ++i) if (g.brick[size_t(i)] && n-- == 0) { const Vec2 p = foeAt(i, g.ex, g.ey); g.foeX = p.x; g.foeY = p.y; } } }
            else { g.foeY -= (0.42f + 0.05f * float(g.level)) * dt; if (std::fabs(g.foeX - g.bat) < 0.05f && std::fabs(g.foeY + 0.29f) < 0.03f) { g.foeY = -9; miss(); } else if (g.foeY < -0.36f) g.foeY = -9; }
        } else {
            // The road comes at you, a little faster all the time.
            const float fast = std::min(1.25f, 0.42f + 0.012f * g.t); g.level = 1 + int(g.t / 15.0f); g.ey = std::fmod(g.ey + fast * dt, 0.20f);
            for (Vec2& q : g.cars) { q.y -= fast * dt * 0.75f; if (q.y < -0.44f) { float top = 0.4f; for (const Vec2& o : g.cars) top = std::max(top, o.y); q = {0.18f * float(rng_.range(-2, 3)), top + rng_.range(0.26f, 0.42f)}; g.score += 10 * g.level; } if (std::fabs(q.x - g.bat) < 0.085f && std::fabs(q.y + 0.24f) < 0.115f) { q.y = -9; cues_.push_back(Player::Cue::Kick); miss(); if (!g.on) break; } }
        }
        if (c.back && g.on) { g.on = false; if (g.score) say("You scored " + std::to_string(g.score) + ".", 4); }
    }
    view_.title = kNames[which]; view_.detail = (which == 1 ? "Wave " : "Level ") + std::to_string(g.level) + ", " + std::to_string(std::max(0, g.lives)) + (g.lives == 1 ? " life left" : " lives left"); view_.score = g.score; view_.prompt = ""; view_.hint = which == 2 ? "A D or mouse to steer   Esc to stop" : which == 1 ? "A D or mouse to move   Space or E to fire   Esc to stop" : "A D or mouse to move   Space or E to serve   Esc to stop";
    if (!g.on) {
        // Tickets out of the slot, swapped at the desk without the walk.
        channel_ = 0; const int won = std::min(6, g.score / 250); me.cash += won; const bool record = g.score > best_[size_t(which)]; if (record) best_[size_t(which)] = g.score;
        if (g.score > 0) say("You scored " + std::to_string(g.score) + (record ? ", the best today." : ".") + (won ? " Your tickets are worth " + std::string("$") + std::to_string(won) + "." : ""), 6);
    }
}

void Indoors::drawGame() {
    const auto scaled = [](auto&& f) { return [f](MeshBuilder& mb) { mb.scale(M * kSmall); f(mb); }; };
    for (int m = 0; m < 3; ++m) {
        const Mat4 t = Mat4::translation(screens_[size_t(m)] * M) * Mat4::rotationY(90.0f * kDeg2Rad); const bool live = game_.on && game_.kind == m; const auto put = [&](uint64_t key, float x, float y, const std::function<void(MeshBuilder&)>& build) { batch_.place(thing(2300 + key, build), t * Mat4::translation(Vec3{x, y, 0} * (M * kSmall))); };
        put(uint64_t(m), 0, 0, scaled([m](MeshBuilder& mb) { mb.addBox({}, {1.29f, 0.78f, 0.004f}, glow(m == 0 ? "101832" : m == 1 ? "05060E" : "2F7A3A")); if (m == 1) for (int i = 0; i < 40; ++i) mb.addBox({-0.6f + 1.2f * float((i * 37) % 100) / 100.0f, -0.35f + 0.7f * float((i * 61) % 100) / 100.0f, 0.004f}, {0.006f, 0.006f, 0.002f}, glow("8FA0C8")); if (m == 2) { mb.addBox({0, 0, 0.003f}, {0.98f, 0.78f, 0.004f}, glow("3A3D44")); for (float e : {-0.48f, 0.48f}) mb.addBox({e, 0, 0.005f}, {0.02f, 0.78f, 0.004f}, glow("F4F4F0")); } }));
        const float clock = clock_; const auto& g = game_;
        if (m == 0) { static const char* row[] = {"E2483A", "F09A2E", "F2D544", "4CB85C"}; for (int i = 0; i < 40; ++i) if (!live || g.brick[size_t(i)]) { const int r = i / 10; put(uint64_t(10 + r), -0.54f + 0.12f * float(i % 10), 0.27f - 0.05f * float(r), scaled([r](MeshBuilder& mb) { mb.addBox({0, 0, 0.008f}, {0.112f, 0.042f, 0.004f}, glow(row[r])); })); }
            const float bat = live ? g.bat : 0.35f * std::sin(clock), bx = live ? g.ballX : 0.35f * std::sin(clock), by = live ? g.ballY : -0.25f + 0.28f * std::fabs(std::sin(clock * 1.7f)); put(15, bat, -0.292f, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.008f}, {0.20f, 0.022f, 0.004f}, glow("F4F6FA")); })); put(16, bx, by, scaled([](MeshBuilder& mb) { mb.addCylinder({0, 0, 0}, 0, 0, 0, 3, kWhite, false); mb.addBox({0, 0, 0.010f}, {0.022f, 0.022f, 0.004f}, glow("FFFFFF")); mb.addBox({0, 0, 0.010f}, {0.030f, 0.012f, 0.004f}, glow("FFFFFF")); mb.addBox({0, 0, 0.010f}, {0.012f, 0.030f, 0.004f}, glow("FFFFFF")); }));
        } else if (m == 1) {
            const int step = int(clock * 2.0f) % 2; for (int i = 0; i < 24; ++i) if (!live || g.brick[size_t(i)]) { const int r = i / 8; const Vec2 p = foeAt(i, live ? g.ex : 0.08f * std::sin(clock * 0.7f), live ? g.ey : 0.0f); put(uint64_t(20 + r * 2 + step), p.x, p.y, scaled([r, step](MeshBuilder& mb) { static const char* a[3][2][6] = {{{"  ##  ", " #### ", "## ## ", "######", " #  # ", "#    #"}, {"  ##  ", " #### ", "## ## ", "######", "  ##  ", " #  # "}}, {{"#    #", " #### ", "# ## #", "######", "# ## #", "  ##  "}, {"#    #", "##### ", "# ## #", "######", " #### ", "#    #"}}, {{" #### ", "######", "#    #", "######", " #  # ", "##  ##"}, {" #### ", "######", "#    #", "######", "  ##  ", " #  # "}}}; static const char* hue[] = {"FF5AA8", "5AD0FF", "7BE36A"}; art(mb, a[r][step], 6, 0.012f, glow(hue[r])); })); }
            put(30, live ? g.bat : 0.3f * std::sin(clock * 0.8f), -0.29f, scaled([](MeshBuilder& mb) { static const char* ship[] = {"   #   ", "  ###  ", " ##### ", "#######", "## # ##"}; art(mb, ship, 5, 0.013f, glow("F2F5FF")); })); if (live && g.shotY > -1) put(31, g.shotX, g.shotY, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.010f}, {0.008f, 0.045f, 0.004f}, glow("FFE14A")); })); if (live && g.foeY > -1) put(32, g.foeX, g.foeY, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.010f}, {0.010f, 0.035f, 0.004f}, glow("FF6A3A")); }));
        } else {
            const float roll = live ? g.ey : std::fmod(clock * 0.4f, 0.20f); for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) { const float y = 0.33f - 0.20f * float(k) - roll; if (y > -0.35f) put(40, -0.27f + 0.18f * float(i), y, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.005f}, {0.010f, 0.08f, 0.003f}, glow("D8D8D0")); })); }
            const auto motor = [&](uint64_t key, float x, float y, const char* c) { if (y < 0.33f && y > -0.35f) put(key, x, y, scaled([c](MeshBuilder& mb) { mb.addBox({0, 0, 0.008f}, {0.078f, 0.135f, 0.004f}, glow(c)); mb.addBox({0, 0.068f, 0.008f}, {0.056f, 0.014f, 0.004f}, glow(c)); mb.addBox({0, 0.026f, 0.011f}, {0.056f, 0.028f, 0.003f}, glow("1A2430")); mb.addBox({0, -0.036f, 0.011f}, {0.056f, 0.020f, 0.003f}, glow("1A2430")); for (float a : {-0.044f, 0.044f}) for (float b : {-0.042f, 0.042f}) mb.addBox({a, b, 0.007f}, {0.012f, 0.032f, 0.003f}, glow("0A0A0A")); })); };
            static const char* hue[] = {"3C8CE0", "F0C52E", "E8E8E8", "8A4FD0", "F08030", "38B8A0"}; for (int i = 0; i < 6; ++i) motor(uint64_t(50 + i), live ? g.cars[size_t(i)].x : 0.18f * float((i * 2) % 5 - 2), live ? g.cars[size_t(i)].y : 0.4f - std::fmod(clock * 0.3f + 0.16f * float(i), 0.9f), hue[i]); motor(60, live ? g.bat : 0.0f, -0.24f, "E02A24");
        }
    }
}
} // namespace cityscape
