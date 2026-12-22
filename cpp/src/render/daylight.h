// ---------------------------------------------------------------------------
//  Where the sun and moon are, and what that does to the light.
//
//  Worked out from the hour and the season alone: long evenings in June, dark
//  by four in December.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"
#include "render/color.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

struct Daylight {
    float height = 1.0f;          // of the sun: 1 overhead, 0 on the horizon, below 0 set
    float day    = 1.0f;          // 1 full daylight, 0 full night
    float glow   = 0.0f;          // how orange the horizon is
    Vec3  sun{0.0f, 1.0f, 0.0f};  // towards the sun, even when it is down
    Vec3  light{0.0f, 1.0f, 0.0f};// towards whichever of sun and moon is casting shadows
    bool  moonlit = false;
    float strength = 1.0f;        // of that light; reaches zero as the two swap over
    float homes = 0.0f, work = 0.0f;   // share of windows with a light on

    // `season01` is 0 at the start of spring.
    static Daylight at(float hour, float season01) {
        Daylight d;
        const float length = 12.0f + 4.0f * std::sin(season01 * kTwoPi);
        const float rise = 12.5f - length * 0.5f;
        float h = hour - rise;
        if (h < 0.0f) h += 24.0f;
        const bool up = h < length;
        const float t = up ? h / length : (h - length) / (24.0f - length);
        const float a = t * kPi;
        const float top = 0.72f + 0.2f * std::sin(season01 * kTwoPi);
        const Vec3 arc = Vec3{-std::cos(a), std::sin(a) * top * 1.25f, 0.45f}.normalised();
        d.height = up ? std::sin(a) * top : -std::sin(a);
        d.sun    = up ? arc : Vec3{-arc.x, -arc.y, 0.45f}.normalised();
        d.light  = arc;
        d.moonlit = !up;
        d.day    = ease(-0.22f, 0.16f, d.height);
        d.glow   = std::exp(-d.height * d.height * 38.0f);
        d.strength = ease(0.0f, up ? 0.2f : 0.3f, std::fabs(d.height));

        // People come home, put the lights on, and go to bed.
        const float evening = ease(16.0f, 19.5f, hour) * (1.0f - ease(21.8f, 24.0f, hour));
        const float morning = ease(5.5f, 7.0f, hour) * (1.0f - ease(8.0f, 9.5f, hour));
        d.homes = 0.07f + 0.63f * evening + 0.4f * morning;
        d.work  = 0.16f + 0.5f * ease(6.5f, 8.5f, hour) * (1.0f - ease(18.0f, 21.0f, hour));
        return d;
    }

    static float ease(float lo, float hi, float v) {
        const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
};

} // namespace cityscape
