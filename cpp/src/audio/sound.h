// ---------------------------------------------------------------------------
//  Everything you hear, made from nothing as it plays: wind, waves, rain,
//  birds, traffic, sirens, aircraft, trains, bells, crowds, and whichever
//  local band is on stage tonight.
//
//  The game describes what is going on near the camera once a frame. The
//  audio thread glides towards that description, so nothing ever clicks.
// ---------------------------------------------------------------------------
#pragma once

#include "sim/music_scene.h"

#include <atomic>
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cityscape {

// How loud each thing is where the listener is, 0 to 1.
struct SoundScene {
    float wind = 0, rain = 0, sea = 0, birds = 0, crickets = 0, traffic = 0, crowd = 0;
    float siren = 0, sirenPan = 0;
    int   sirenKind = 0;                // 0 police, 1 fire, 2 ambulance
    float helicopter = 0, helicopterPan = 0;
    float plane = 0, planePan = 0, planePower = 0;
    float train = 0, trainPan = 0;
    float racing = 0, racingPan = 0;
    float rocket = 0, rocketPan = 0;
    float alarm = 0, rumble = 0;                    // air raid siren, and the ground or the wind
    float fair = 0, fairPan = 0, fairRush = 0;     // organ, and wheels on rails
    float works = 0;                    // factories and building sites
    float concert = 0, concertPan = 0;
    float concertCrowd = 0;             // how full the place is
    uint32_t band = 0;                  // decides their songs
    int   genre = 0;                    // Genre
    float muffle = 0;                   // 0 close up, 1 far off or behind a menu
    float music = 0;                    // the quiet tune under it all
    float master = 1;
};

enum class Sfx : uint8_t {
    Click = 0, Error, Build, Road, Demolish, Plant, Cash, Fanfare, Bell, ShipHorn, TrainHorn, CarHorn, Thunder, Cheer, Applause, SchoolBell, Splash, Boom, Scream, Roll, Pins, Count
};

class Sound {
public:
    Sound();
    ~Sound();
    void set(const SoundScene& scene);
    void play(Sfx what, float gain = 1.0f, float pan = 0.0f, float pitch = 1.0f);

    // Silence, while the window is out of sight.
    void quiet(bool on) { quiet_ = on; }

    // Runs on the audio thread: interleaved stereo.
    void render(float* out, int frames);
    // While recording, keeps a copy of everything played.
    void tape(bool on) { std::lock_guard<std::mutex> hold(tapeLock_); taping_ = on; tape_.clear(); }
    std::vector<float> taped() { std::lock_guard<std::mutex> hold(tapeLock_); std::vector<float> t; t.swap(tape_); return t; }
    static void callback(float* out, int frames, void* self) { static_cast<Sound*>(self)->render(out, frames); }

    // Writes a tour of every sound to a WAV file and prints the level of each.
    // False if anything came out silent, clipped or not a number.
    static bool tour(const std::string& path);

private:
    struct Engine;
    std::unique_ptr<Engine> engine_;
    std::mutex lock_, tapeLock_; std::vector<float> tape_; bool taping_ = false;
    std::atomic<bool> quiet_{false};
    SoundScene pending_;
    struct Shot { Sfx what; float gain, pan, pitch; };
    std::vector<Shot> shots_;
};

} // namespace cityscape
