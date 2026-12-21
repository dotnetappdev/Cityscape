#include "math/noise.h"

#include <cmath>

namespace cityscape {

Noise::Noise(int32_t seed) {
    // Permutation table from the seed (Fisher-Yates on 0..255).
    int p[256];
    for (int i = 0; i < 256; ++i) p[i] = i;

    Rng rng(seed);
    for (int i = 255; i > 0; --i) {
        const int j = rng.range(0, i + 1);
        const int tmp = p[i]; p[i] = p[j]; p[j] = tmp;
    }
    for (int i = 0; i < 512; ++i) perm_[size_t(i)] = p[i & 255];
}

float Noise::grad(int hash, float x, float y) {
    // 8 gradient directions is enough here and cheaper than the classic 12.
    switch (hash & 7) {
        case 0:  return  x + y;
        case 1:  return -x + y;
        case 2:  return  x - y;
        case 3:  return -x - y;
        case 4:  return  x;
        case 5:  return -x;
        case 6:  return  y;
        default: return -y;
    }
}

float Noise::sample(float x, float y) const {
    const int xi = int(std::floor(x)) & 255;
    const int yi = int(std::floor(y)) & 255;
    const float xf = x - std::floor(x);
    const float yf = y - std::floor(y);

    const float u = fade(xf);
    const float v = fade(yf);

    const int aa = perm_[size_t(perm_[size_t(xi)]     + yi)];
    const int ab = perm_[size_t(perm_[size_t(xi)]     + yi + 1)];
    const int ba = perm_[size_t(perm_[size_t(xi + 1)] + yi)];
    const int bb = perm_[size_t(perm_[size_t(xi + 1)] + yi + 1)];

    const float x1 = lerpf(grad(aa, xf, yf),        grad(ba, xf - 1.0f, yf),        u);
    const float x2 = lerpf(grad(ab, xf, yf - 1.0f), grad(bb, xf - 1.0f, yf - 1.0f), u);
    return lerpf(x1, x2, v) * 1.4f;
}

float Noise::fbm(float x, float y, int octaves, float frequency,
                 float lacunarity, float gain) const {
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = frequency;
    for (int i = 0; i < octaves; ++i) {
        sum  += sample(x * freq, y * freq) * amp;
        norm += amp;
        amp  *= gain;
        freq *= lacunarity;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

float Noise::ridged(float x, float y, int octaves, float frequency,
                    float lacunarity, float gain) const {
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = frequency;
    for (int i = 0; i < octaves; ++i) {
        const float n = 1.0f - std::fabs(sample(x * freq, y * freq));
        sum  += n * n * amp;
        norm += amp;
        amp  *= gain;
        freq *= lacunarity;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

Vec2 Noise::warp(float x, float y, float strength, float frequency) const {
    const float wx = sample(x * frequency + 11.3f, y * frequency -  4.7f);
    const float wy = sample(x * frequency -  7.1f, y * frequency + 19.2f);
    return {x + wx * strength, y + wy * strength};
}

} // namespace cityscape
