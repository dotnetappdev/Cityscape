#include "audio/sound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cityscape {
namespace {

constexpr float kRate = 44100.0f, kStep = 1.0f / kRate, kTau = 6.2831853f;

struct Random {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return float(next() >> 8) / 16777216.0f; }
    float white() { return unit() * 2.0f - 1.0f; }
    float range(float a, float b) { return a + (b - a) * unit(); }
    int   pick(int n) { return int(next() % uint32_t(n)); }
};

// A state-variable filter: low, band and high out of one sweepable cutoff.
struct Filter {
    float a = 0, b = 0, g = 0.1f, k = 1.0f;
    void tune(float hz, float q) { g = std::tan(3.14159265f * std::clamp(hz, 20.0f, 17000.0f) * kStep); k = 1.0f / q; }
    float low = 0, band = 0, high = 0;
    void run(float x) {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2, v3 = x - b;
        const float v1 = a1 * a + a2 * v3, v2 = b + a2 * a + a3 * v3;
        a = 2.0f * v1 - a; b = 2.0f * v2 - b;
        band = v1; low = v2; high = x - k * v1 - v2;
    }
    float bp(float x) { run(x); return band * k; }
    float lp(float x) { run(x); return low; }
    float hp(float x) { run(x); return high; }
};

struct Pink {
    float b0 = 0, b1 = 0, b2 = 0;
    float next(Random& r) { const float w = r.white(); b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.963f * b1 + w * 0.2965164f; b2 = 0.57f * b2 + w * 1.0526913f; return (b0 + b1 + b2 + w * 0.1848f) * 0.22f; }
};

struct Osc { float p = 0; float turn(float hz) { p += hz * kStep; p -= std::floor(p); return p; }
    float sine(float hz) { return std::sin(turn(hz) * kTau); }
    // Saw with its corner rounded, so high notes do not whistle.
    float saw(float hz) { const float d = hz * kStep, t = turn(hz); float v = 2.0f * t - 1.0f; if (t < d) { const float q = t / d; v -= q + q - q * q - 1.0f; } else if (t > 1.0f - d) { const float q = (t - 1.0f) / d; v -= q * q + q + q + 1.0f; } return v; }
};

struct Glide { float v = 0; float to(float target, float rate = 0.00006f) { v += (target - v) * rate; return v; } };

float note(float midi) { return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f); }
float soft(float x) { return std::tanh(x); }

// Formants of five vowels: what makes a buzz into a voice.
constexpr float kVowel[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {300, 2250, 3000}, {570, 840, 2410}, {330, 870, 2240}};

// Somebody talking, or shouting, too far off to make out the words.
struct Voice {
    Osc cord; Filter f1, f2, f3; float pitch = 140, base = 140, env = 0, target = 0, left = 0, pan = 0, breath = 0; int vowel = 0;
    void cast(Random& r) { base = r.unit() < 0.5f ? r.range(95, 145) : r.range(175, 250); pitch = base; pan = r.range(-0.9f, 0.9f); left = r.range(0.0f, 0.8f); }
    float next(Random& r, float excite) {
        left -= kStep;
        if (left <= 0.0f) {
            const bool rest = target > 0.0f ? r.unit() < 0.24f : false;
            target = rest ? 0.0f : r.range(0.45f, 1.0f);
            left = rest ? r.range(0.15f, 1.4f) * (1.1f - excite) : r.range(0.08f, 0.24f);
            vowel = r.pick(5);
            pitch = base * r.range(0.88f, 1.2f) * (1.0f + excite * 0.7f);
            const float s = base > 160.0f ? 1.16f : 1.0f;
            f1.tune(kVowel[vowel][0] * s, 7.0f); f2.tune(kVowel[vowel][1] * s, 9.0f); f3.tune(kVowel[vowel][2] * s, 9.0f);
            breath = r.unit() < 0.3f ? 0.5f : 0.06f;
        }
        env += (target - env) * 0.0011f;
        if (env < 0.002f) return 0.0f;
        const float buzz = cord.saw(pitch) * 0.8f + r.white() * breath;
        return (f1.bp(buzz) + f2.bp(buzz) * 0.55f + f3.bp(buzz) * 0.25f) * env;
    }
};

// A bell, a horn, a click: rings, then frees its place.
struct Ringer { bool on = false; Sfx what{}; float gain = 0, pan = 0, pitch = 1, t = 0; Osc o[6]; Filter f, g; Random r; float hold = 0; };

struct Reverb {
    static constexpr int kLen[4] = {1687, 1931, 2053, 2251};
    std::array<std::vector<float>, 4> line; int at[4] = {}; float damp[4] = {};
    Reverb() { for (int i = 0; i < 4; ++i) line[size_t(i)].assign(size_t(kLen[i] * 2), 0.0f); }
    void run(float x, float decay, float& l, float& r) {
        float v[4];
        for (int i = 0; i < 4; ++i) { v[i] = line[size_t(i)][size_t(at[i])]; damp[i] += (v[i] - damp[i]) * 0.42f; }
        const float sum = (damp[0] + damp[1] + damp[2] + damp[3]) * 0.5f;
        for (int i = 0; i < 4; ++i) { line[size_t(i)][size_t(at[i])] = x + (damp[i] - sum) * decay; if (++at[i] >= int(line[size_t(i)].size())) at[i] = 0; }
        l = v[0] + v[2]; r = v[1] + v[3];
    }
};

struct Stereo { float l = 0, r = 0; void add(float x, float pan) { l += x * std::min(1.0f, 1.0f - pan) ; r += x * std::min(1.0f, 1.0f + pan); } };

} // namespace

struct Sound::Engine {
    SoundScene now;
    Random rng;
    // Beds
    Pink pink[3]; Filter wind, wind2, sea[3], seaHiss[3], rainHi, rainLo, hum, works;
    Osc gust, gust2, swell[3];
    Glide gWind, gRain, gSea, gBirds, gCrickets, gTraffic, gCrowd, gSiren, gHeli, gPlane, gTrain, gRace, gRocket, pRocket, gFair, pFair, gRush, gAlarm, gRumble, gWorks, gConcert, gFull, gMusic, gMaster, gMuffle, pSiren, pHeli, pPlane, pTrain, pRace, pConcert;
    float brown = 0;
    // Rain drops
    struct Drop { float env = 0, hz = 0, pan = 0; Osc o; } drops[8];
    // Birds
    struct Bird { float t = 9, wait = 1, dur = 0.1f, f0 = 3000, f1 = 4000, trill = 0, pan = 0, gain = 0; int left = 0, kind = 0; Osc o, m; } birds[5];
    Osc cricket[3], chirp[3];
    // Cars going by
    struct Pass { float t = 9, dur = 5, dir = 1, wait = 0, hz = 60, gain = 0; Filter road, eng; Osc o; } cars[4];
    Voice voices[14], fans[12];
    Filter cheerBand, cheerTop; Glide cheer;
    struct Clap { float env = 0; Filter f; float pan = 0; } claps[10];
    // Machines
    Osc sirenO, sirenLfo, rotor, rotor2, turbine, jet, railBeat, race[2];
    Osc wail[3]; Filter rumbleLow, rumbleMid; float wailAt = 0;
    Osc organ[6]; float organAt = 0, organEnv[3] = {}; Filter rushF;
    Filter rockLow, rockMid, rockHi; float crackle = 0;
    Filter sirenF, heliF, heliF2, planeF, planeF2, railF, railF2, raceF;
    float railT = 0, raceT = 0, hammer = 0, hammerWait = 0.5f; Filter hammerF;
    // The band
    double beat = 0; int step = -1, bar = 0; uint32_t bandSeen = 0xFFFFFFFFu; int genreSeen = -1;
    float kick = 0, kickP = 0, snare = 0, hat = 0, bassEnv = 0, bassHz = 55, leadEnv = 0, leadHz = 440, leadTo = 440, chordEnv = 0, vibrato = 0; bool singing = true;
    float chord[4] = {220, 277, 330, 440}; Osc bass, lead, lead2, chords[8], kickO; Filter bassF, snareF, hatF, gtrF, cab, v1, v2, v3, far1, far2; int vowel = 0;
    std::vector<float> string[4]; size_t stringAt[4] = {}; float stringLen[4] = {200, 200, 200, 200}, stringLast[4] = {};
    int key = 45, progress[4] = {0, 5, 3, 4}; float tempo = 110; bool minor = false; Random song;
    float gap = 0;                     // breath between songs
    // The quiet tune
    double tuneT = 0; int tuneStep = -1; struct Pluck { float env = 0, hz = 220, pan = 0; Osc a, b; } plucks[6]; int pluckAt = 0; Osc pad[6]; float padHz[3] = {110, 138.6f, 164.8f}, padTo[3] = {110, 138.6f, 164.8f}; Filter padF; Glide padG;
    Reverb hall; Ringer shots[16];
    float dcL = 0, dcR = 0, limit = 1; Filter subL, subR;

    Engine() {
        for (Voice& v : voices) v.cast(rng);
        for (Voice& v : fans) v.cast(rng);
        for (int i = 0; i < 3; ++i) swell[i].p = float(i) / 3.0f;
        for (auto& s : string) s.assign(2048, 0.0f);
        for (int i = 0; i < 4; ++i) cars[i].wait = float(i) * 1.7f + 0.5f;
        for (int i = 0; i < 5; ++i) birds[i].wait = float(i) * 0.9f + 0.3f;
        wind.tune(420, 0.8f); wind2.tune(900, 2.4f); rainHi.tune(5200, 0.7f); rainLo.tune(900, 0.8f); hum.tune(150, 0.7f); works.tune(240, 2.0f);
        rockLow.tune(95, 0.8f); rockMid.tune(420, 0.7f); rockHi.tune(1700, 0.8f);
        heliF.tune(260, 1.3f); heliF2.tune(1500, 0.9f); planeF.tune(500, 0.8f); planeF2.tune(2600, 1.2f); railF.tune(320, 1.0f); railF2.tune(1900, 2.0f); raceF.tune(1500, 0.9f);
        subL.tune(42, 0.75f); subR.tune(42, 0.75f);
        cheerBand.tune(1150, 0.9f); cheerTop.tune(2500, 0.8f); snareF.tune(1900, 0.8f); hatF.tune(8200, 0.9f); bassF.tune(620, 1.0f); gtrF.tune(2400, 0.8f); cab.tune(3400, 0.7f); padF.tune(900, 0.7f); sirenF.tune(2300, 0.7f); hammerF.tune(1700, 4.0f);
    }

    void start(Sfx what, float gain, float pan, float pitch) {
        Ringer* s = &shots[0];
        for (Ringer& k : shots) { if (!k.on) { s = &k; break; } if (k.t > s->t) s = &k; }
        *s = Ringer{}; s->on = true; s->what = what; s->gain = gain; s->pan = pan; s->pitch = pitch; s->r.s = rng.next() | 1u;
    }

    float shot(Ringer& s) {
        const float t = s.t; s.t += kStep;
        const auto end = [&](float at) { if (t > at) s.on = false; };
        const auto ring = [&](float rate) { return std::exp(-t * rate); };
        switch (s.what) {
            case Sfx::Click: end(0.06f); return (s.o[0].sine(1500 * s.pitch) * 0.5f + s.o[1].sine(2300 * s.pitch) * 0.25f) * ring(90) * 0.5f;
            case Sfx::Error: end(0.32f); s.f.tune(900, 0.8f); return s.f.lp(s.o[0].saw(t < 0.13f ? 196.0f : 147.0f)) * (t < 0.11f || t > 0.14f ? 0.34f : 0.0f) * (t > 0.14f ? std::exp(-(t - 0.14f) * 12) : 1.0f);
            case Sfx::Build: {                                      // a load set down, then hammers
                end(1.3f); s.f.tune(330, 1.4f); s.g.tune(2100, 5.0f);
                float v = (s.o[0].sine(70 - t * 60) * 0.9f + s.f.bp(s.r.white()) * 1.6f) * ring(14);
                for (float at : {0.42f, 0.66f, 0.9f}) if (t > at) v += (s.o[1].sine(1240) * 0.2f + s.g.bp(s.r.white()) * 0.9f) * std::exp(-(t - at) * 42);
                return v * 0.55f;
            }
            case Sfx::Road: end(0.7f); s.f.tune(700 + 500 * std::sin(t * 9.0f), 0.9f); return s.f.bp(s.r.white()) * std::min(1.0f, t * 12.0f) * ring(4.5f) * 1.1f;
            case Sfx::Demolish: {                                   // a crack, a roar and the rubble settling
                end(3.2f); s.f.tune(90 + 700 * ring(2.2f), 0.8f); s.g.tune(1500, 1.0f);
                const float bits = s.r.unit() < 0.0016f * ring(0.7f) * 8 ? 1.0f : 0.0f; s.hold = std::max(s.hold * 0.9985f, bits);
                return soft(s.f.lp(s.r.white()) * 3.6f * ring(1.7f) + s.o[0].sine(46 - t * 5) * ring(2.6f) * 0.9f) * 0.8f + s.g.bp(s.r.white()) * s.hold * 0.5f;
            }
            case Sfx::Plant: end(0.5f); s.f.tune(3100, 0.7f); return s.f.bp(s.r.white()) * (std::exp(-t * 16) + (t > 0.16f ? std::exp(-(t - 0.16f) * 20) : 0)) * 0.6f;
            case Sfx::Roll: {                                       // a heavy ball on boards
                end(2.4f); s.f.tune(150 + 40 * t, 1.6f); s.g.tune(620, 2.0f); const float swell = std::min(1.0f, t * 9) * std::min(1.0f, (2.4f - t) * 2.5f), bump = 0.8f + 0.2f * std::sin(t * 58.0f);
                return (s.f.bp(s.r.white()) * 2.0f + s.g.bp(s.r.white()) * 0.16f) * swell * bump * 0.55f + s.o[0].sine(74 - 8 * t) * 0.6f * std::exp(-t * 16);
            }
            case Sfx::Pins: {                                       // ten bottles of maple, all at once
                end(1.5f); s.f.tune(1500, 3.0f); s.g.tune(2700, 5.0f); float v = s.f.bp(s.r.white()) * 1.4f * ring(22) + s.o[0].sine(180 - 60 * t) * 0.5f * ring(26);
                static const float when[] = {0.0f, 0.025f, 0.05f, 0.085f, 0.13f, 0.18f, 0.27f, 0.38f, 0.55f}; for (int i = 0; i < 9; ++i) if (t > when[i]) { const float q = t - when[i]; v += (s.g.bp(s.r.white()) * 0.55f + s.o[1 + i % 2].sine(880.0f + 130.0f * float((i * 5) % 7)) * 0.16f) * std::exp(-q * (34.0f + 3.0f * float(i))) * (1.0f - 0.07f * float(i)); } return v * 0.8f;
            }
            case Sfx::Cash: {
                end(1.1f); const float d = t > 0.12f ? std::exp(-(t - 0.12f) * 6) : 0.0f;
                s.f.tune(4200, 1.0f);
                return s.f.bp(s.r.white()) * ring(40) * 0.7f + (s.o[0].sine(2093) + s.o[1].sine(3136) * 0.7f + s.o[2].sine(5588) * 0.35f) * d * 0.2f;
            }
            case Sfx::Fanfare: {
                end(2.4f); static constexpr float at[] = {0, 0.15f, 0.3f, 0.45f}, nn[] = {60, 64, 67, 72}; float v = 0; s.f.tune(2600, 0.8f);
                for (int i = 0; i < 4; ++i) if (t > at[i]) v += s.o[i].saw(note(nn[i])) * std::min(1.0f, (t - at[i]) * 40) * std::exp(-(t - at[i]) * (i == 3 ? 1.6f : 3.0f));
                return s.f.lp(v) * 0.24f;
            }
            case Sfx::Bell: {                                       // hum, prime, tierce, quint, nominal
                end(6.0f); static constexpr float part[] = {0.5f, 1.0f, 1.2f, 1.5f, 2.0f, 2.74f}, amp[] = {0.5f, 0.7f, 0.5f, 0.25f, 0.6f, 0.3f}, fall[] = {0.5f, 0.9f, 1.2f, 1.6f, 1.5f, 3.0f};
                float v = 0; for (int i = 0; i < 6; ++i) v += s.o[i].sine(330 * s.pitch * part[i]) * amp[i] * std::exp(-t * fall[i]);
                return (v + s.r.white() * ring(120) * 0.3f) * 0.3f;
            }
            case Sfx::ShipHorn: { end(3.4f); const float e = std::min(1.0f, t * 3.0f) * std::clamp((3.2f - t) * 3.0f, 0.0f, 1.0f); s.f.tune(420, 1.1f); return s.f.lp(s.o[0].saw(82 * s.pitch) + s.o[1].saw(82.7f * s.pitch) + s.o[2].saw(123 * s.pitch) * 0.6f) * e * 0.42f; }
            case Sfx::TrainHorn: { end(1.7f); const bool two = t > 0.75f; const float e = two ? std::clamp((1.6f - t) * 8, 0.0f, 1.0f) * std::min(1.0f, (t - 0.75f) * 30) : std::min(1.0f, t * 30) * std::clamp((0.68f - t) * 20, 0.0f, 1.0f); s.f.tune(1700, 0.8f); const float hz = two ? 311 : 370; return s.f.lp(s.o[0].saw(hz) + s.o[1].saw(hz * 1.26f) * 0.7f) * e * 0.26f; }
            case Sfx::CarHorn: { end(0.42f); const float e = std::min(1.0f, t * 60) * std::clamp((0.38f - t) * 30, 0.0f, 1.0f); s.f.tune(2300, 1.0f); return s.f.lp(s.o[0].saw(415 * s.pitch) + s.o[1].saw(523 * s.pitch)) * e * 0.2f; }
            case Sfx::Thunder: { end(6.5f); s.hold += (s.r.white() - s.hold) * 0.012f; s.f.tune(60 + 900 * ring(3.0f), 0.7f); const float roll = 0.55f + 0.45f * std::sin(t * 7.0f + std::sin(t * 3.1f) * 3.0f); return soft((s.f.lp(s.r.white()) * 2.4f * ring(0.75f) * roll + s.hold * 6.0f * ring(0.5f) * roll) * std::min(1.0f, t * 80)) * 0.9f; }
            case Sfx::Cheer: case Sfx::Applause: s.on = false; return 0.0f;      // handled by the crowd itself
            case Sfx::SchoolBell: { end(1.6f); return (s.o[0].sine(2100) + s.o[1].sine(3350) * 0.6f + s.o[2].sine(4720) * 0.3f) * (0.55f + 0.45f * (s.o[3].sine(17) > 0 ? 1.0f : -1.0f)) * std::clamp((1.5f - t) * 8, 0.0f, 1.0f) * 0.13f; }
            case Sfx::Boom: end(1.6f); s.f.tune(70 + 1500 * ring(30), 0.7f); return soft((s.f.lp(s.r.white()) * 4.0f * ring(7) + s.o[0].sine(52 - t * 12) * ring(6)) * std::min(1.0f, t * 900)) * 0.9f;
            case Sfx::Scream: {
                // A trainful of people going over the top at once.
                end(2.6f); float v = 0; const float env = std::min(1.0f, t * 5) * std::min(1.0f, (2.6f - t) * 1.2f);
                for (int k = 0; k < 3; ++k) { const float hz = (620.0f + 190.0f * float(k)) * (1.0f + 0.28f * std::exp(-t * 2.2f)) * (1.0f - t * 0.07f) * (1.0f + 0.02f * std::sin(t * (31.0f + 5.0f * float(k)))); v += s.o[k].sine(hz) + 0.4f * s.o[k + 1 < 4 ? k + 1 : 3].sine(hz * 2.02f); }
                s.f.tune(1500, 1.2f); return (v * 0.09f + s.f.bp(s.r.white()) * 0.28f) * env * 0.8f;
            }
            case Sfx::Splash: end(0.9f); s.f.tune(600 + 2600 * ring(5), 0.9f); return s.f.bp(s.r.white()) * std::min(1.0f, t * 60) * ring(5) * 0.9f;
            default: s.on = false; return 0.0f;
        }
    }

    // --- a band, playing live --------------------------------------------------
    void learnSong(uint32_t band, int genre, int number) {
        song.s = (band * 2654435761u + uint32_t(number) * 40503u + uint32_t(genre) * 97u) | 1u;
        for (int i = 0; i < 4; ++i) song.next();
        key = 40 + song.pick(8);
        minor = song.unit() < (genre == int(Genre::Rock) || genre == int(Genre::Electronic) ? 0.6f : 0.25f);
        static constexpr int runs[6][4] = {{0, 5, 3, 4}, {0, 4, 5, 3}, {5, 3, 0, 4}, {0, 3, 4, 3}, {1, 4, 0, 5}, {0, 2, 3, 4}};
        std::memcpy(progress, runs[genre == int(Genre::Jazz) ? 4 : song.pick(6)], sizeof progress);
        static constexpr float pace[] = {132, 116, 98, 124, 126, 88};
        tempo = pace[genre] * song.range(0.92f, 1.08f);
    }
    int degree(int d) const { static constexpr int maj[] = {0, 2, 4, 5, 7, 9, 11}, mn[] = {0, 2, 3, 5, 7, 8, 10}; const int o = d >= 0 ? d / 7 : -((6 - d) / 7); return (minor ? mn : maj)[d - o * 7] + 12 * o; }

    void sixteenth(int genre) {
        const int s = step % 16; bar = step / 16;
        const int root = progress[size_t(bar % 4)];
        const bool chorus = (bar / 8) % 2 == 1, swing = genre == int(Genre::Jazz), club = genre == int(Genre::Electronic), quiet = genre == int(Genre::Folk);
        // Drums
        if (!quiet || bar % 8 >= 2) {
            const bool k = club ? s % 4 == 0 : swing ? s == 0 || s == 10 : s == 0 || s == 8 || (chorus && s == 10) || (s == 6 && song.unit() < 0.35f);
            if (k) { kick = quiet ? 0.5f : 1.0f; kickP = 1.0f; }
            if (s == 4 || s == 12) snare = quiet ? 0.35f : swing ? 0.4f : 1.0f;
            if (s % (club ? 4 : 2) == (club ? 2 : 0)) hat = s % 4 == 0 ? 0.7f : 0.45f;
            if (bar % 8 == 7 && s >= 12) snare = 0.75f;
        }
        // Bass walks under jazz and sits on the root elsewhere.
        if (swing ? s % 4 == 0 : club ? s % 4 == 2 : s % (chorus ? 2 : 4) == 0) { const int d = swing ? root + (s / 4) * 2 - (s == 12 ? 1 : 0) : s == 14 ? root + 4 : root; bassHz = note(float(key - 12 + degree(d))); bassEnv = 1.0f; }
        // Chords
        if (quiet || genre == int(Genre::Pop) ? s % 4 == 0 || s == 6 || s == 14 : swing || genre == int(Genre::Soul) ? s == 6 || s == 14 : s % 2 == 0) {
            chordEnv = s % 8 == 0 ? 1.0f : 0.7f;
            for (int i = 0; i < 4; ++i) { chord[i] = note(float(key + 12 + degree(root + i * 2 - (i == 3 && !swing ? 6 - 7 : 0)))); if (quiet || genre == int(Genre::Pop)) pluckString(i, chord[i], 0.6f); }
        }
        // The tune, with rests to breathe in.
        singing = bar % 16 < 14 && !(genre == int(Genre::Electronic) && !chorus);
        if (s % (chorus ? 2 : 4) == 0) {
            if (song.unit() < (chorus ? 0.72f : 0.62f)) {
                static constexpr int hop[] = {0, 2, 4, 5, 7, 4, 2, 1};
                leadTo = note(float(key + 24 + degree(root + hop[song.pick(8)]))); leadEnv = 1.0f; vowel = song.pick(5);
                v1.tune(kVowel[vowel][0] * 1.08f, 6); v2.tune(kVowel[vowel][1] * 1.08f, 8); v3.tune(kVowel[vowel][2] * 1.05f, 8);
            } else if (song.unit() < 0.5f) leadEnv = 0.0f;
        }
    }
    void pluckString(int i, float hz, float hard) { stringLen[i] = std::min(2000.0f, kRate / hz); for (int k = 0; k < int(stringLen[i]) + 2; ++k) string[i][size_t((stringAt[i] + size_t(k)) % 2048)] = rng.white() * hard; stringLast[i] = 0; }
    float strings() {
        float v = 0;
        for (int i = 0; i < 4; ++i) { const size_t w = stringAt[i], back = (w + 1) % 2048; (void)back;
            const size_t rd = (w + 2048 - size_t(0)) % 2048; const float x = string[i][rd]; const float y = (x + stringLast[i]) * 0.4975f; stringLast[i] = x; string[i][(w + size_t(stringLen[i])) % 2048] = y; stringAt[i] = (w + 1) % 2048; v += x; }
        return v;
    }

    float band(int genre) {
        if (now.band != bandSeen || genre != genreSeen) { bandSeen = now.band; genreSeen = genre; learnSong(bandSeen, genre, 0); beat = 0; step = -1; gap = 0; }
        if (gap > 0.0f) { gap -= kStep; return 0.0f; }
        beat += double(tempo) / 60.0 * 4.0 / double(kRate);
        // Off-beats late when it swings.
        const double lean = genre == int(Genre::Jazz) && (step % 4 == 1 || step % 4 == 3) ? 0.3 : 0.0;
        if (int(beat - lean) > step) {
            ++step;
            if (step >= 16 * 48) { learnSong(bandSeen, genre, 1 + int(beat) % 7 + int(rng.pick(40))); beat = 0; step = -1; gap = 4.5f; cheer.v = 1.3f; return 0.0f; }
            sixteenth(genre);
        }
        kick *= 0.99984f; kickP *= 0.9991f; snare *= 0.99972f; hat *= genre == int(Genre::Jazz) ? 0.9997f : 0.9989f; bassEnv *= 0.99994f; chordEnv *= genre == int(Genre::Rock) ? 0.99997f : 0.99988f;
        const float kd = kickO.sine(46 + 120 * kickP * kickP) * kick * 1.05f;
        const float sd = snareF.bp(rng.white()) * snare * 0.9f + lead2.sine(190) * snare * snare * 0.25f;
        const float hh = hatF.hp(rng.white()) * hat * 0.16f;
        const float bs = bassF.lp(genre == int(Genre::Jazz) || genre == int(Genre::Folk) ? bass.sine(bassHz) * 1.3f : bass.saw(bassHz)) * bassEnv * 0.6f;
        float ch = 0;
        if (genre == int(Genre::Rock)) { for (int i = 0; i < 3; ++i) ch += chords[i].saw(chord[i] * 0.5f); ch = cab.lp(soft(ch * 2.6f)) * chordEnv * 0.34f; }
        else if (genre == int(Genre::Folk) || genre == int(Genre::Pop)) { ch = strings() * 0.42f; if (genre == int(Genre::Pop)) for (int i = 0; i < 3; ++i) ch += chords[i].sine(chord[i]) * 0.05f; }
        else if (genre == int(Genre::Electronic)) { for (int i = 0; i < 6; ++i) ch += chords[i].saw(chord[i % 3] * (i < 3 ? 1.004f : 0.996f)); gtrF.tune(500 + 3200 * (1.0f - kick), 1.2f); ch = gtrF.lp(ch) * 0.13f * (1.0f - kick * 0.7f); }
        else for (int i = 0; i < 4; ++i) ch += (chords[i].sine(chord[i]) + chords[i + 4].sine(chord[i] * 2.0f) * 0.3f) * chordEnv * 0.11f;       // electric piano
        // Someone singing, or a saxophone taking the verse.
        leadHz += (leadTo - leadHz) * 0.0009f; leadEnv *= 0.99997f;
        float v = 0;
        if (leadEnv > 0.02f) {
            vibrato += kStep * 5.4f * kTau; const float hz = leadHz * (1.0f + 0.011f * std::sin(vibrato));
            const float buzz = lead.saw(hz) + rng.white() * 0.05f, env = std::min(1.0f, leadEnv * 1.6f);
            v = singing ? (v1.bp(buzz) + v2.bp(buzz) * 0.75f + v3.bp(buzz) * 0.4f) * env * 0.85f : gtrF.lp(soft(buzz * 1.5f)) * env * 0.2f;
        }
        return soft((kd + sd + hh + bs + ch + v) * 0.72f);
    }

    // Slow, bright and sparse: something to build a town to.
    void tune(Stereo& out, float level) {
        if (level < 0.001f) return;
        tuneT += double(kStep) * 1.15;
        if (int(tuneT * 2.0) > tuneStep) {
            tuneStep = int(tuneT * 2.0);
            static constexpr int chordsAt[4][3] = {{57, 61, 64}, {54, 57, 61}, {50, 54, 57}, {52, 56, 59}};
            static constexpr int scale[] = {69, 71, 73, 76, 78, 81, 83, 85};
            if (tuneStep % 16 == 0) for (int i = 0; i < 3; ++i) padTo[i] = note(float(chordsAt[(tuneStep / 16) % 4][i]));
            if (rng.unit() < (tuneStep % 2 == 0 ? 0.42f : 0.18f)) { Pluck& p = plucks[pluckAt++ % 6]; p.env = rng.range(0.4f, 0.9f); p.hz = note(float(scale[rng.pick(8)])); p.pan = rng.range(-0.5f, 0.5f); }
        }
        float pd = 0;
        for (int i = 0; i < 3; ++i) { padHz[i] += (padTo[i] - padHz[i]) * 0.00004f; pd += pad[i].saw(padHz[i] * 1.002f) + pad[i + 3].saw(padHz[i] * 0.998f); }
        out.add(padF.lp(pd) * 0.028f * level, 0.0f);
        for (Pluck& p : plucks) { p.env *= 0.99996f; out.add((p.a.sine(p.hz) + p.b.sine(p.hz * 2.0f) * 0.25f * p.env) * p.env * p.env * 0.16f * level, p.pan); }
    }

    void frame(float& L, float& R) {
        Stereo dry, wet;
        const float aW = gWind.to(now.wind), aRain = gRain.to(now.rain), aSea = gSea.to(now.sea), aBird = gBirds.to(now.birds), aCr = gCrickets.to(now.crickets), aT = gTraffic.to(now.traffic), aC = gCrowd.to(now.crowd);
        // Air
        const float g1 = 0.55f + 0.45f * gust.sine(0.071f), g2 = 0.5f + 0.5f * gust2.sine(0.19f), p0 = pink[0].next(rng), p1 = pink[1].next(rng), p2 = pink[2].next(rng);
        if (aW > 0.001f) dry.add((wind.lp(p0) * (0.5f + g1 * 0.8f) + wind2.bp(p1) * g1 * g2 * 0.5f) * aW * 0.8f, 0.3f * (g2 - 0.5f));
        // Sea: three swells, each drawing up, breaking and hissing back.
        if (aSea > 0.001f) for (int i = 0; i < 3; ++i) {
            const float u = swell[i].turn(0.105f + 0.017f * float(i)), rise = u < 0.4f ? u / 0.4f : std::exp(-(u - 0.4f) * 5.2f), hiss = u > 0.38f ? std::exp(-(u - 0.38f) * 7.0f) : 0.0f;
            if ((int(u * 4096) & 63) == 0) { sea[i].tune(180 + 520 * rise, 0.7f); seaHiss[i].tune(2600, 0.6f); }
            const float n = i == 0 ? p1 : i == 1 ? p2 : p0;
            dry.add((sea[i].lp(n) * (0.15f + rise * rise) * 0.95f + seaHiss[i].bp(rng.white()) * hiss * 0.2f) * aSea * 0.75f, 0.55f * float(i - 1));
        }
        if (aRain > 0.001f) {
            dry.add((rainHi.bp(rng.white()) * 0.32f + rainLo.bp(p2) * 0.3f) * aRain, 0.0f);
            for (Drop& d : drops) { if (d.env < 0.01f) { if (rng.unit() < 0.0009f * aRain) { d.env = rng.range(0.2f, 1.0f); d.hz = rng.range(900, 3800); d.pan = rng.range(-1, 1); } } else { d.env *= 0.9962f; d.hz *= 1.00006f; dry.add(d.o.sine(d.hz) * d.env * 0.09f * aRain, d.pan); } }
        }
        // Birds, each kind with its own way of singing.
        if (aBird > 0.001f) for (int i = 0; i < 5; ++i) {
            Bird& b = birds[i];
            if (b.t >= b.dur) {
                b.wait -= kStep;
                if (b.wait <= 0.0f) {
                    if (b.left <= 0) { b.kind = i % 4; b.left = b.kind == 0 ? 3 + rng.pick(4) : b.kind == 1 ? 2 : b.kind == 2 ? 6 + rng.pick(8) : 3; b.pan = rng.range(-0.9f, 0.9f); b.gain = rng.range(0.3f, 1.0f); }
                    b.t = 0; --b.left;
                    switch (b.kind) {
                        case 0: b.dur = rng.range(0.07f, 0.16f); b.f0 = rng.range(2600, 4200); b.f1 = b.f0 * rng.range(0.75f, 1.4f); b.trill = 0; b.wait = b.left ? rng.range(0.03f, 0.12f) : rng.range(1.5f, 5.0f); break;     // blackbird
                        case 1: b.dur = 0.24f; b.f0 = b.left ? 3900 : 3050; b.f1 = b.f0 * 0.98f; b.trill = 0; b.wait = b.left ? 0.06f : rng.range(2.0f, 6.0f); break;                                                               // great tit
                        case 2: b.dur = 0.045f; b.f0 = 5200; b.f1 = 4100; b.trill = 0; b.wait = b.left ? 0.035f : rng.range(2.5f, 7.0f); break;                                                                                         // wren
                        default: b.dur = b.left == 1 ? 0.5f : 0.28f; b.f0 = 520; b.f1 = 470; b.trill = 0; b.wait = b.left ? 0.16f : rng.range(4.0f, 9.0f); break;                                                                       // wood pigeon
                    }
                }
            } else {
                const float u = b.t / b.dur; b.t += kStep;
                const float hz = b.f0 + (b.f1 - b.f0) * u, e = std::sin(u * 3.14159f);
                dry.add(b.o.sine(hz) * e * e * b.gain * aBird * (b.kind == 3 ? 0.16f : 0.085f), b.pan); wet.add(b.o.p * 0.0f + std::sin(b.o.p * kTau) * e * b.gain * aBird * 0.03f, b.pan);
            }
        }
        if (aCr > 0.001f) for (int i = 0; i < 3; ++i) { const float c = chirp[i].turn(0.9f + 0.23f * float(i)), on = c < 0.32f ? std::max(0.0f, std::sin(c / 0.32f * kTau * 4.0f)) : 0.0f; dry.add(cricket[i].sine(4300 + 310 * float(i)) * on * on * aCr * 0.035f, 0.7f * float(i - 1)); }
        // Traffic: the hum of all of it, and single cars going past.
        if (aT > 0.001f) {
            brown = brown * 0.998f + rng.white() * 0.02f;
            dry.add(hum.lp(brown) * aT * 1.8f, 0.0f);
            for (int i = 0; i < 4; ++i) {
                Pass& c = cars[i];
                if (c.t >= c.dur) { c.wait -= kStep * (0.4f + aT * 1.6f); if (c.wait <= 0.0f) { c.t = 0; c.dur = rng.range(2.6f, 5.0f); c.dir = rng.unit() < 0.5f ? -1.0f : 1.0f; c.hz = rng.unit() < 0.2f ? rng.range(38, 52) : rng.range(62, 105); c.gain = rng.range(0.4f, 1.0f); c.wait = rng.range(0.8f, 5.0f); } continue; }
                const float x = (c.t / c.dur) * 2.0f - 1.0f; c.t += kStep;
                const float near = 1.0f / (1.0f + 14.0f * x * x), ends = std::min(1.0f, (1.0f - std::fabs(x)) * 5.0f), doppler = 1.0f - 0.07f * x / std::sqrt(0.04f + x * x);
                if ((int(c.t * kRate) & 127) == 0) { c.road.tune(420 + 1300 * near, 0.7f); c.eng.tune(260 + 500 * near, 1.0f); }
                dry.add((c.road.bp(rng.white()) * 0.55f + c.eng.lp(c.o.saw(c.hz * doppler)) * 0.35f) * near * ends * c.gain * aT * 0.55f, c.dir * x * 0.85f);
            }
        }
        // People: talk on the street, and the crowd at a show.
        if (aC > 0.001f) for (Voice& v : voices) { const float s = v.next(rng, 0.12f) * aC * 0.16f; dry.add(s, v.pan); wet.add(s * 0.35f, v.pan); }

        // Machines
        const float aS = gSiren.to(now.siren), aH = gHeli.to(now.helicopter), aP = gPlane.to(now.plane), aR = gTrain.to(now.train), aX = gRace.to(now.racing), aK = gWorks.to(now.works);
        if (aS > 0.001f) { const float l = sirenLfo.turn(now.sirenKind == 1 ? 0.9f : now.sirenKind == 2 ? 0.42f : 2.6f), hz = now.sirenKind == 1 ? (l < 0.5f ? 440.0f : 585.0f) : 640 + 620 * (l < 0.5f ? l * 2 : 2 - l * 2); const float s = sirenF.lp(soft(sirenO.saw(hz) * 1.6f)) * aS * 0.24f, p = pSiren.to(now.sirenPan, 0.0002f); dry.add(s, p); wet.add(s * 0.5f, p); }
        if (aH > 0.001f) { const float c = rotor.turn(11.5f), chop = std::exp(-c * 7.0f) + 0.18f; const float s = (heliF.lp(p1) * chop * 2.6f + heliF2.bp(rng.white()) * chop * 0.4f + rotor2.saw(168) * 0.03f) * aH * 0.7f; dry.add(s, pHeli.to(now.helicopterPan, 0.0002f)); }
        if (aP > 0.001f) { const float pw = now.planePower; if ((rng.next() & 63u) == 0) { planeF.tune(260 + 700 * pw, 0.7f); planeF2.tune(1700 + 1500 * pw, 1.0f); } const float s = (planeF.lp(p2) * 1.7f + planeF2.bp(rng.white()) * 0.3f * (0.4f + pw) + turbine.sine(1350 + 900 * pw) * 0.02f + jet.sine(74 + 30 * pw) * 0.12f) * aP; dry.add(s, pPlane.to(now.planePan, 0.0002f)); wet.add(s * 0.2f, 0); }
        if (aR > 0.001f) {        // wheels over the joints, two by two
            railT += kStep; if (railT > 0.92f) railT -= 0.92f;
            float c = 0; for (float at : {0.0f, 0.12f, 0.46f, 0.58f}) if (railT >= at) c = std::max(c, std::exp(-(railT - at) * 38.0f));
            const float s = (railF.lp(p0) * (0.7f + c * 2.0f) + railF2.bp(rng.white()) * c * 0.45f) * aR * 0.7f; dry.add(s, pTrain.to(now.trainPan, 0.0002f));
        }
        if (const float aQ = gRocket.to(now.rocket, 0.00012f); aQ > 0.001f) {
            // A roar you feel, and the crackle that rides on top of it.
            crackle *= 0.9975f; if (rng.unit() < 0.0035f) crackle = rng.range(0.4f, 1.5f);
            const float w = rng.white(), s = soft((rockLow.lp(w) * 5.0f + rockMid.bp(p1) * 1.9f + rockHi.bp(w) * crackle * 1.3f) * 1.1f) * aQ * 0.95f, p = pRocket.to(now.rocketPan, 0.0002f);
            dry.add(s, p * 0.6f); wet.add(s * 0.4f, p);
        }
        if (const float aW = gAlarm.to(now.alarm, 0.0001f); aW > 0.001f) {
            // Two horns winding up and down together, a third apart.
            wailAt += kStep; if (wailAt > 9.0f) wailAt -= 9.0f; const float up = wailAt < 4.0f ? 1.0f - std::exp(-wailAt * 1.1f) : std::exp(-(wailAt - 4.0f) * 0.55f), hz = 190.0f + 290.0f * up;
            const float s = soft((wail[0].saw(hz) * 0.5f + wail[1].saw(hz * 1.2f) * 0.45f) * 0.9f) * aW * 0.24f * (0.35f + 0.65f * up); dry.add(s, 0.0f); wet.add(s * 0.9f, 0.2f);
        }
        if (const float aG = gRumble.to(now.rumble, 0.00015f); aG > 0.001f) {
            rumbleLow.tune(70, 0.9f); rumbleMid.tune(260 + 160 * wail[2].sine(0.31f), 0.6f); const float s = soft((rumbleLow.lp(rng.white()) * 6.0f + rumbleMid.bp(p1) * 2.6f) * 1.2f) * aG * 0.9f; dry.add(s, 0.0f); wet.add(s * 0.3f, 0.0f);
        }
        if (const float aO = gFair.to(now.fair, 0.0003f), aR = gRush.to(now.fairRush, 0.0008f); aO > 0.001f || aR > 0.001f) {
            // A fairground organ playing a waltz of its own, and the train.
            static const int tune[] = {67, 0, 72, 76, 0, 74, 72, 0, 69, 67, 0, 0, 65, 0, 69, 74, 0, 72, 71, 0, 67, 72, 0, 0, 76, 0, 79, 77, 0, 76, 74, 0, 72, 69, 0, 0, 71, 0, 74, 79, 0, 77, 76, 74, 71, 72, 0, 0};
            static const int bass[] = {48, 53, 50, 55, 48, 53, 55, 48, 48, 50, 53, 55, 48, 53, 55, 48};
            organAt += kStep * 5.4f; if (organAt >= 48.0f) organAt -= 48.0f;
            const int n = int(organAt), bar = n / 3; const float in = organAt - float(n); int k = n; while (k > 0 && tune[k] == 0) --k;
            const float hz = 440.0f * std::exp2((float(tune[k]) - 69.0f) / 12.0f), b = 440.0f * std::exp2((float(bass[bar]) - 69.0f) / 12.0f);
            const float held = organAt - float(k), lead = std::min(1.0f, held * 25.0f) * std::max(0.25f, 1.0f - held * 0.3f), wob = 1.0f + 0.004f * organ[5].sine(6.1f);
            const float mel = organ[0].sine(hz * wob) + 0.5f * organ[1].sine(hz * 2.0f * wob) + 0.22f * organ[2].sine(hz * 3.0f);
            const float beat = std::min(1.0f, in * 40.0f) * std::exp(-in * (n % 3 ? 7.0f : 3.0f)), low = n % 3 ? 0.55f * (organ[3].sine(b * 2.0f) + organ[4].sine(b * 2.52f)) : organ[3].sine(b);
            rushF.tune(500 + 1500 * aR, 0.8f);
            const float s = (mel * lead * 0.13f + low * beat * 0.16f) * aO * 0.5f + rushF.bp(p1) * aR * 0.7f, p = pFair.to(now.fairPan, 0.0002f);
            dry.add(s, p); wet.add(s * 0.35f, p);
        }
        if (aX > 0.001f) { raceT += kStep; const float lap = std::fmod(raceT, 4.2f) / 4.2f, rev = std::fmod(raceT * 0.9f, 1.0f); const float x = lap * 2 - 1, near = 1.0f / (1.0f + 9 * x * x); const float hz = (120 + 170 * rev) * (1.0f - 0.12f * x / std::sqrt(0.05f + x * x)); const float s = raceF.lp(soft(race[0].saw(hz) * 1.5f + race[1].saw(hz * 0.502f))) * (0.25f + near) * aX * 0.3f; dry.add(s, std::clamp(pRace.to(now.racingPan, 0.0002f) + x * 0.4f, -1.0f, 1.0f)); }
        if (aK > 0.001f) { hammerWait -= kStep; if (hammerWait <= 0) { hammer = 1; hammerWait = rng.unit() < 0.7f ? 0.42f : rng.range(1.0f, 3.5f); } hammer *= 0.9987f; dry.add((works.bp(p1) * 0.7f + hammerF.bp(rng.white()) * hammer * 0.7f) * aK * 0.4f, 0.25f); }

        // The show
        const float aB = gConcert.to(now.concert), full = gFull.to(now.concertCrowd), far = gMuffle.to(now.muffle), pB = pConcert.to(now.concertPan, 0.0002f);
        if (aB > 0.001f) {
            const float b = band(std::clamp(now.genre, 0, int(Genre::Count) - 1));
            if ((step & 15) == 0 || far1.g < 0.0001f) { const float hz = 15000.0f * std::pow(0.045f, far); far1.tune(hz, 0.7f); far2.tune(hz, 0.7f); }
            const float s = far1.lp(b) * aB * 0.62f; dry.add(s, pB * 0.7f); wet.add(s * (0.35f + 0.4f * far), pB);
        }
        const float roar = cheer.to(aB > 0.02f ? 0.16f + 0.1f * std::sin(raceT * 0.0f + gust.p * kTau * 3.0f) : 0.0f, 0.00001f);
        if (roar > 0.004f) {
            const float size = std::max(full, 0.25f) * (aB > 0.02f ? std::min(1.0f, aB * 1.5f) : 1.0f);
            float v = (cheerBand.bp(rng.white()) * 0.55f + cheerTop.bp(rng.white()) * 0.22f) * roar;
            dry.add(v * size * 0.55f, pB * 0.5f);
            for (Voice& f : fans) { const float s = f.next(rng, 0.85f) * roar * size * 0.24f; dry.add(s, std::clamp(f.pan * 0.8f + pB * 0.4f, -1.0f, 1.0f)); wet.add(s * 0.6f, f.pan); }
            for (Clap& c : claps) { if (c.env < 0.02f) { if (rng.unit() < 0.0007f * std::min(1.5f, roar * 2.0f)) { c.env = rng.range(0.3f, 1.0f); c.f.tune(rng.range(900, 2100), 2.2f); c.pan = rng.range(-0.9f, 0.9f); } } else { c.env *= 0.9958f; dry.add(c.f.bp(rng.white()) * c.env * size * std::min(1.0f, roar) * 0.55f, c.pan); } }
        }

        const float aM = gMusic.to(now.music); tune(wet, aM * 0.7f); 
        for (Ringer& s : shots) if (s.on) { const float v = shot(s) * s.gain; dry.add(v, s.pan); wet.add(v * (s.what == Sfx::Bell || s.what == Sfx::ShipHorn || s.what == Sfx::Thunder || s.what == Sfx::Fanfare ? 0.6f : 0.12f), s.pan); }

        float rl, rr; hall.run((wet.l + wet.r) * 0.32f, 0.8f, rl, rr);
        const float m = gMaster.to(now.master, 0.0006f);
        L = (dry.l + wet.l * 0.5f + rl * 0.34f) * m; R = (dry.r + wet.r * 0.5f + rr * 0.34f) * m;
        // No rumble below hearing, and a limiter that leans in rather than chops.
        dcL += (L - dcL) * 0.0025f; dcR += (R - dcR) * 0.0025f; L = subL.hp(L - dcL); R = subR.hp(R - dcR);
        const float peak = std::max(std::fabs(L), std::fabs(R)) * limit;
        if (peak > 0.89f) limit *= 0.89f / peak; else limit += (1.0f - limit) * 0.00004f;
        L *= limit; R *= limit;
    }
};

Sound::Sound() : engine_(std::make_unique<Engine>()) { shots_.reserve(64); }
Sound::~Sound() = default;

void Sound::set(const SoundScene& scene) { std::lock_guard<std::mutex> hold(lock_); pending_ = scene; }
void Sound::play(Sfx what, float gain, float pan, float pitch) { std::lock_guard<std::mutex> hold(lock_); if (shots_.size() < 32) shots_.push_back({what, gain, pan, pitch}); }

void Sound::render(float* out, int frames) {
    Engine& e = *engine_;
    // Never wait for the game: if it is busy, carry on with what we had.
    if (std::unique_lock<std::mutex> hold(lock_, std::try_to_lock); hold.owns_lock()) {
        e.now = pending_; if (quiet_) e.now.master = 0.0f;
        for (const Shot& s : shots_) { if (s.what == Sfx::Cheer || s.what == Sfx::Applause) e.cheer.v = std::max(e.cheer.v, s.gain); else e.start(s.what, s.gain, s.pan, s.pitch); }
        shots_.clear();
    }
    for (int i = 0; i < frames; ++i) {
        float l = 0, r = 0; e.frame(l, r);
        out[i * 2] = std::isfinite(l) ? l : 0.0f; out[i * 2 + 1] = std::isfinite(r) ? r : 0.0f;
    }
    std::lock_guard<std::mutex> hold(tapeLock_); if (taping_) tape_.insert(tape_.end(), out, out + size_t(frames) * 2);
}

bool Sound::tour(const std::string& path) {
    struct Stop { const char* name; float seconds; SoundScene scene; int shot; };
    std::vector<Stop> stops;
    const auto add = [&](const char* name, float s, auto&& fill, int shot = -1) { Stop k{name, s, {}, shot}; fill(k.scene); stops.push_back(k); };
    add("birds and wind", 7, [](SoundScene& s) { s.wind = 0.5f; s.birds = 1; });
    add("sea", 12, [](SoundScene& s) { s.sea = 1; s.wind = 0.2f; });
    add("rain", 6, [](SoundScene& s) { s.rain = 1; }, int(Sfx::Thunder));
    add("street", 9, [](SoundScene& s) { s.traffic = 1; s.crowd = 0.25f; });
    add("busy crowd", 7, [](SoundScene& s) { s.crowd = 1; });
    add("crickets", 5, [](SoundScene& s) { s.crickets = 1; });
    add("police", 5, [](SoundScene& s) { s.siren = 1; s.traffic = 0.3f; });
    add("fire engine", 5, [](SoundScene& s) { s.siren = 1; s.sirenKind = 1; });
    add("helicopter", 5, [](SoundScene& s) { s.helicopter = 1; });
    add("aeroplane", 5, [](SoundScene& s) { s.plane = 1; s.planePower = 1; });
    add("train", 5, [](SoundScene& s) { s.train = 1; });
    add("racing", 6, [](SoundScene& s) { s.racing = 1; });
    add("works", 5, [](SoundScene& s) { s.works = 1; });
    add("rocket", 7, [](SoundScene& s) { s.rocket = 1; });
    add("disaster siren", 9, [](SoundScene& s) { s.alarm = 1; }); add("tornado", 6, [](SoundScene& s) { s.rumble = 1; });
    add("fairground", 12, [](SoundScene& s) { s.fair = 1; s.fairRush = 0.4f; });
    static const char* genres[] = {"rock band", "pop band", "folk band", "jazz band", "electronic act", "soul band"};
    for (int g = 0; g < int(Genre::Count); ++g) add(genres[g], 14, [g](SoundScene& s) { s.concert = 1; s.concertCrowd = 0.9f; s.genre = g; s.band = uint32_t(g) * 77u + 5u; }, g == 0 ? int(Sfx::Cheer) : -1);
    add("quiet tune", 14, [](SoundScene& s) { s.music = 1; });
    static const char* shots[] = {"click", "error", "build", "road", "demolish", "plant", "cash", "fanfare", "bell", "ship horn", "train horn", "car horn", "thunder", "cheer", "applause", "school bell", "splash", "sonic boom", "scream"};
    for (int i = 0; i < int(Sfx::Count); ++i) add(shots[i], i == int(Sfx::Bell) || i == int(Sfx::Demolish) || i == int(Sfx::ShipHorn) || i == int(Sfx::Cheer) ? 4.0f : 2.0f, [](SoundScene&) {}, i);

    Sound sound; std::vector<int16_t> pcm; bool fine = true;
    float block[512];
    for (const Stop& k : stops) {
        sound.set(k.scene);
        if (k.shot >= 0) sound.play(Sfx(k.shot));
        double sum = 0; float peak = 0; int64_t n = 0; bool finite = true;
        for (int left = int(k.seconds * kRate); left > 0; left -= 256) {
            sound.render(block, 256);
            for (float v : block) { finite = finite && std::isfinite(v); peak = std::max(peak, std::fabs(v)); sum += double(v) * double(v); ++n; pcm.push_back(int16_t(std::clamp(v, -1.0f, 1.0f) * 32000.0f)); }
        }
        const double rms = std::sqrt(sum / double(n)), db = 20.0 * std::log10(rms + 1e-9);
        const bool ok = finite && peak < 1.0f && db > -62.0;
        fine = fine && ok;
        std::printf("sound    : %-16s %6.1f dB, peak %.2f%s\n", k.name, db, double(peak), ok ? "" : "  <-- WRONG");
    }
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
        const uint32_t bytes = uint32_t(pcm.size() * 2), riff = 36 + bytes, fmt = 16, rate = uint32_t(kRate), per = rate * 4; const uint16_t one = 1, two = 2, four = 4, bits = 16;
        std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmt, 4, 1, f); std::fwrite(&one, 2, 1, f); std::fwrite(&two, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&per, 4, 1, f); std::fwrite(&four, 2, 1, f); std::fwrite(&bits, 2, 1, f);
        std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f); std::fwrite(pcm.data(), 2, pcm.size(), f); std::fclose(f);
    } else fine = false;
    return fine;
}

} // namespace cityscape
