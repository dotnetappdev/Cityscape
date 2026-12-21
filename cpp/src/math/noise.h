// ---------------------------------------------------------------------------
//  Seedable gradient noise, ported from the C# original so a seed produces
//  the same landscape in both versions.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"
#include "math/rng.h"

#include <array>

namespace cityscape {

class Noise {
public:
    explicit Noise(int32_t seed);

    // 2D gradient noise, roughly in [-1,1].
    float sample(float x, float y) const;
    float sample01(float x, float y) const { return sample(x, y) * 0.5f + 0.5f; }

    // Fractal Brownian motion -- the bread and butter of the heightmap. Each
    // octave halves the amplitude and roughly doubles the frequency.
    float fbm(float x, float y, int octaves, float frequency = 1.0f,
              float lacunarity = 2.03f, float gain = 0.5f) const;
    float fbm01(float x, float y, int octaves, float frequency = 1.0f,
                float lacunarity = 2.03f, float gain = 0.5f) const {
        return fbm(x, y, octaves, frequency, lacunarity, gain) * 0.5f + 0.5f;
    }

    // Ridged noise -- absolute value inverted. Produces the sharp spines that
    // read as mountain ranges rather than rolling hills.
    float ridged(float x, float y, int octaves, float frequency = 1.0f,
                 float lacunarity = 2.07f, float gain = 0.5f) const;

    // Domain warping. Feeding noise through itself removes the "grid of blobs"
    // feel and gives coastlines their wandering, bay-and-headland shape.
    Vec2 warp(float x, float y, float strength, float frequency) const;

private:
    static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
    static float grad(int hash, float x, float y);

    std::array<int, 512> perm_{};
};

} // namespace cityscape
