// ---------------------------------------------------------------------------
//  Deterministic PRNG (xorshift128).
//
//  Determinism matters: the whole map, every building's colour jitter and
//  every citizen's name comes from a seed, so the same seed must always
//  rebuild the same city. This is a direct port of the C# original, with the
//  same constants and the same stream, so saved seeds stay compatible.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <vector>

namespace cityscape {

class Rng {
public:
    explicit Rng(int32_t seed = 1337) { reseed(seed); }

    void reseed(int32_t seed) {
        seed_ = seed;
        uint32_t s = static_cast<uint32_t>(seed);
        x_ = mix(s); y_ = mix(s); z_ = mix(s); w_ = mix(s);
        if ((x_ | y_ | z_ | w_) == 0u) x_ = 0x9E3779B9u;
    }

    int32_t seed() const { return seed_; }

    uint32_t nextUInt() {
        const uint32_t t = x_ ^ (x_ << 11);
        x_ = y_; y_ = z_; z_ = w_;
        w_ = w_ ^ (w_ >> 19) ^ t ^ (t >> 8);
        return w_;
    }

    // Uniform float in [0,1).
    float nextFloat() { return float(nextUInt() >> 8) * (1.0f / 16777216.0f); }

    float range(float min, float max) { return min + (max - min) * nextFloat(); }

    // Uniform int in [minInclusive, maxExclusive).
    int range(int minInclusive, int maxExclusive) {
        if (maxExclusive <= minInclusive) return minInclusive;
        const uint32_t span = uint32_t(maxExclusive - minInclusive);
        return minInclusive + int(nextUInt() % span);
    }

    bool chance(float probability) { return nextFloat() < probability; }

    // Random sign, handy for jitter.
    float sign() { return (nextUInt() & 1u) == 0u ? -1.0f : 1.0f; }

    // Bell-ish distribution in [-1,1] without a sqrt or log.
    float bell() { return (nextFloat() + nextFloat() + nextFloat()) * (2.0f / 3.0f) - 1.0f; }

    template <typename T>
    const T& pick(const std::vector<T>& items) { return items[size_t(range(0, int(items.size())))]; }

    template <typename T>
    void shuffle(std::vector<T>& list) {
        for (int i = int(list.size()) - 1; i > 0; --i) {
            const int j = range(0, i + 1);
            std::swap(list[size_t(i)], list[size_t(j)]);
        }
    }

    // A derived stream, so subsystems can branch without disturbing each other.
    Rng branch(int salt) const {
        uint32_t s = uint32_t(seed_) ^ (uint32_t(salt) * 0x9E3779B9u);
        return Rng(int32_t(mix(s)));
    }

private:
    static uint32_t mix(uint32_t& s) {
        s += 0x9E3779B9u;
        uint32_t z = s;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    }

    uint32_t x_ = 0, y_ = 0, z_ = 0, w_ = 0;
    int32_t  seed_ = 0;
};

} // namespace cityscape
