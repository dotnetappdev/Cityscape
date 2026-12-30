#pragma once

#include "math/rng.h"
#include "math/vec.h"
#include "render/color.h"

namespace cityscape {
struct SaveAccess;

// What the sky is doing.
//
// Weather is not random minute to minute: it settles into a spell that lasts
// hours and then changes, and which spells are likely depends on the time of
// year. Snow only falls when it is cold enough for it, which is what ties the
// look of the city to its calendar.
enum class WeatherKind : uint8_t { Clear = 0, Cloudy, Rain, Storm, Snow, Fog, Ice, Wind, Count };

enum class SeasonName : uint8_t { Spring = 0, Summer, Autumn, Winter };

struct WeatherState {
    WeatherKind kind = WeatherKind::Clear;
    // 0 nothing falling, 1 as hard as it gets.
    float precipitation = 0.0f;
    // 0 no cover, 1 overcast. Drives how much of the sun gets through.
    float cloud = 0.0f;
    // Lying snow, 0 to 1. Builds while it snows and melts when it warms up.
    float snowCover = 0.0f;
    // Frost on the ground and ice on the roads and ponds, 0 to 1.
    float ice = 0.0f;
    // Degrees C, near enough for deciding rain against snow.
    float temperature = 14.0f;
    Vec3  wind{0.6f, 0.0f, 0.25f};
};

class WeatherSystem {
    friend struct SaveAccess;
public:
    explicit WeatherSystem(uint32_t seed = 1u) : rng_(seed) {}

    // `season01` runs 0 at the start of spring to 1 at the end of winter.
    // `days` is how much time has passed since the last call.
    // `seconds` is real time, for changes somebody is waiting to see.
    void tick(float season01, float days, float seconds = 0.0f);
    // Keeps to one kind, or none for -1, and leaves out those not in `allowed`.
    void rule(int hold, uint8_t allowed, bool changed);

    const WeatherState& state() const { return state_; }
    SeasonName season() const;
    // 0 in deep winter, 1 at midsummer. Drives leaf colour and daylight.
    float warmth() const;

    // How much of the sun gets through, and how grey the daylight is.
    float sunFactor() const;
    Color skyTint() const;
    // Mist and rain shorten the view.
    float fogBoost() const;

    // For tests and for loading a save.
    void force(WeatherKind kind, float precipitation, float lyingSnow = -1.0f);

private:
    void chooseSpell(float season01);
    void begin(WeatherKind kind);
    int hold_ = -1; uint8_t allowed_ = 0xFF; float hurry_ = 0.0f;

    WeatherState state_;
    Rng          rng_;
    float        spellDaysLeft_ = 0.0f;
    float        targetPrecip_  = 0.0f;
    float        targetCloud_   = 0.0f;
};

}  // namespace cityscape
