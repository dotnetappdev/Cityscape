#include "world/weather.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

namespace {
// Seasonal mean temperature, in degrees C. Peaks at midsummer, bottoms out in
// the depths of winter: a temperate climate, UK or northern US.
float seasonTemperature(float season01) {
    const float phase = (season01 - 0.125f) * kTwoPi;
    return 10.5f + std::sin(phase) * 10.5f;
}
}  // namespace

SeasonName WeatherSystem::season() const {
    // Worked out from temperature rather than the calendar, so a cold spring
    // behaves like a late winter for anything that reads this.
    if (state_.temperature < 3.5f)  return SeasonName::Winter;
    if (state_.temperature < 12.0f) return SeasonName::Spring;
    if (state_.temperature < 18.0f) return SeasonName::Autumn;
    return SeasonName::Summer;
}

float WeatherSystem::warmth() const {
    return clampf((state_.temperature + 2.0f) / 26.0f, 0.0f, 1.0f);
}

void WeatherSystem::force(WeatherKind kind, float precipitation, float lyingSnow) {
    if (kind == WeatherKind::Ice || kind == WeatherKind::Wind) { begin(kind); state_.ice = kind == WeatherKind::Ice ? 1.0f : 0.0f; state_.cloud = targetCloud_; state_.precipitation = 0.0f; spellDaysLeft_ = 1.0f; return; }
    if (kind != WeatherKind::Snow) state_.ice = 0.0f;
    if (lyingSnow >= 0.0f) state_.snowCover = clampf(lyingSnow, 0.0f, 1.0f);
    state_.kind = kind;
    targetPrecip_ = precipitation;
    state_.precipitation = precipitation;
    targetCloud_ = precipitation > 0.0f ? 0.9f : 0.15f;
    state_.cloud = targetCloud_;
    spellDaysLeft_ = 1.0f;
}

void WeatherSystem::begin(WeatherKind kind) {
    state_.kind = kind; targetPrecip_ = kind == WeatherKind::Rain ? rng_.range(0.45f, 0.8f) : kind == WeatherKind::Storm ? 1.0f : kind == WeatherKind::Snow ? rng_.range(0.6f, 0.95f) : 0.0f;
    static const float cloud[] = {0.08f, 0.7f, 0.85f, 1.0f, 0.9f, 0.65f, 0.12f, 0.45f}; targetCloud_ = cloud[int(kind)];
    const float turn = rng_.range(0.0f, kTwoPi), blow = kind == WeatherKind::Wind ? rng_.range(2.8f, 3.6f) : kind == WeatherKind::Storm ? rng_.range(1.8f, 2.4f) : kind == WeatherKind::Fog || kind == WeatherKind::Ice ? 0.2f : rng_.range(0.3f, 1.3f); state_.wind = {std::cos(turn) * blow, 0.0f, std::sin(turn) * blow};
}

void WeatherSystem::rule(int hold, uint8_t allowed, bool changed) {
    allowed_ = allowed; if (hold == hold_ && !changed) return;
    hold_ = hold; hurry_ = 9.0f;
    if (hold >= 0) begin(WeatherKind(hold)); else spellDaysLeft_ = 0.0f;
}

void WeatherSystem::chooseSpell(float season01) {
    const float t = seasonTemperature(season01);

    // Roll against a seasonal distribution rather than picking uniformly:
    // most days are dry, winter is wetter and greyer than summer.
    const float wet  = clampf(0.5f - (t - 10.0f) * 0.018f, 0.2f, 0.62f);
    const float roll = rng_.nextFloat();

    if (roll > wet) {
        // Dry. Still sometimes overcast.
        state_.kind  = rng_.nextFloat() < 0.45f ? WeatherKind::Cloudy : WeatherKind::Clear;
        targetPrecip_ = 0.0f;
        targetCloud_  = state_.kind == WeatherKind::Cloudy ? rng_.range(0.45f, 0.8f)
                                                           : rng_.range(0.0f, 0.22f);
    } else if (t < 4.0f && rng_.nextFloat() < 0.30f) {
        begin(WeatherKind::Ice);
    } else if (rng_.nextFloat() < 0.16f) {
        begin(WeatherKind::Wind);
    } else if (t < 1.5f) {
        state_.kind   = WeatherKind::Snow;
        targetPrecip_ = rng_.range(0.3f, 1.0f);
        targetCloud_  = rng_.range(0.75f, 1.0f);
    } else if (rng_.nextFloat() < 0.16f && t > 12.0f) {
        state_.kind   = WeatherKind::Storm;
        targetPrecip_ = rng_.range(0.75f, 1.0f);
        targetCloud_  = 1.0f;
    } else if (rng_.nextFloat() < 0.12f) {
        state_.kind   = WeatherKind::Fog;
        targetPrecip_ = 0.0f;
        targetCloud_  = rng_.range(0.5f, 0.75f);
    } else {
        state_.kind   = WeatherKind::Rain;
        targetPrecip_ = rng_.range(0.25f, 0.85f);
        targetCloud_  = rng_.range(0.7f, 0.95f);
    }

    // A spell lasts hours, not minutes.
    spellDaysLeft_ = rng_.range(0.25f, 1.6f);
    if (state_.kind != WeatherKind::Ice && state_.kind != WeatherKind::Wind) state_.wind = {rng_.range(-1.4f, 1.4f), 0.0f, rng_.range(-1.4f, 1.4f)};
    // Whatever has been switched off comes out as a dry day instead.
    if (!((allowed_ >> int(state_.kind)) & 1u)) begin(rng_.nextFloat() < 0.5f ? WeatherKind::Cloudy : WeatherKind::Clear);
}

void WeatherSystem::tick(float season01, float days, float seconds) {
    const bool hurry = hurry_ > 0.0f && seconds > 0.0f;
    if (days <= 0.0f && !hurry) return;

    state_.temperature = seasonTemperature(season01) + std::sin(season01 * 97.0f) * 1.5f;
    if (state_.kind == WeatherKind::Snow || state_.kind == WeatherKind::Ice) state_.temperature = std::min(state_.temperature, state_.kind == WeatherKind::Ice ? -5.0f : -1.0f);

    if (hold_ < 0) { spellDaysLeft_ -= days; if (spellDaysLeft_ <= 0.0f || !((allowed_ >> int(state_.kind)) & 1u)) chooseSpell(season01); }

    // Ease towards the spell's target so weather arrives and clears rather
    // than switching on between one frame and the next.
    // Unless somebody has just asked for it, and is watching.
    const float quick = hurry ? seconds : 0.0f; hurry_ = std::max(0.0f, hurry_ - seconds);
    const float rate = clampf(days * 6.0f + quick * 0.9f, 0.0f, 1.0f);
    state_.precipitation += (targetPrecip_ - state_.precipitation) * rate;
    state_.cloud         += (targetCloud_  - state_.cloud)         * rate;

    // Snow settles while it falls and melts once it is above freezing. Rain
    // washes it away faster than a thaw alone would.
    if (state_.kind == WeatherKind::Snow) {
        state_.snowCover += state_.precipitation * days * 1.4f;
    } else if (state_.temperature > 1.0f) {
        const float melt = (state_.temperature - 1.0f) * 0.1f +
                           (state_.kind == WeatherKind::Rain ? state_.precipitation * 0.3f : 0.0f);
        state_.snowCover -= melt * days;
    }
    if (quick > 0.0f) state_.snowCover += state_.kind == WeatherKind::Snow ? quick * 0.11f : state_.temperature > 1.0f ? -quick * 0.22f : 0.0f;
    state_.snowCover = clampf(state_.snowCover, 0.0f, 1.0f);
    // Ice forms on a still, freezing day, slowly in snow, and goes when it thaws or is rained on.
    const float freeze = state_.kind == WeatherKind::Ice ? 1.0f : state_.temperature < 0.0f ? 0.25f : -std::min(1.5f, 0.2f + state_.temperature * 0.12f);
    state_.ice = clampf(state_.ice + freeze * (days * 1.6f + quick * 0.16f), 0.0f, state_.kind == WeatherKind::Ice ? 1.0f : state_.temperature < 0.0f ? std::max(0.45f, state_.ice) : 1.0f);
}

float WeatherSystem::sunFactor() const {
    // Cloud takes the edge off the sun; heavy rain takes most of it.
    return clampf(1.0f - state_.cloud * 0.55f - state_.precipitation * 0.22f, 0.22f, 1.0f);
}

Color WeatherSystem::skyTint() const {
    // Overcast is not just darker, it is greyer and slightly blue-green.
    const Color clear{0.62f, 0.76f, 0.9f, 1.0f};
    const Color grey {0.56f, 0.59f, 0.62f, 1.0f};
    Color c = lerp(clear, grey, clampf(state_.cloud, 0.0f, 1.0f));
    if (state_.kind == WeatherKind::Snow)
        c = lerp(c, Color{0.78f, 0.80f, 0.84f, 1.0f}, 0.5f);
    return c;
}

float WeatherSystem::fogBoost() const {
    if (state_.kind == WeatherKind::Fog) return 0.055f;
    return state_.precipitation * 0.016f + state_.cloud * 0.004f;
}

}  // namespace cityscape
