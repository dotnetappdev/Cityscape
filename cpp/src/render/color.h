// ---------------------------------------------------------------------------
//  Colour, and the palette helpers the mesh factories use.
//
//  The renderer works in gamma space, like the original build did, so the
//  hand-picked sRGB palette values reach the screen unchanged. Doing lighting
//  in linear space would wash the low-poly palette out unless every colour
//  were converted, and the stylised look does not benefit from it.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"

#include <cstdint>

namespace cityscape {

struct Color {
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    // Packs to the RGBA8 the vertex format uses.
    uint32_t packed() const {
        auto to8 = [](float v) -> uint32_t {
            const float c = saturate(v);
            return uint32_t(c * 255.0f + 0.5f);
        };
        return to8(r) | (to8(g) << 8) | (to8(b) << 16) | (to8(a) << 24);
    }

    Color operator*(float s) const { return {r * s, g * s, b * s, a}; }
    Color operator*(const Color& o) const { return {r * o.r, g * o.g, b * o.b, a * o.a}; }
    Color operator+(const Color& o) const { return {r + o.r, g + o.g, b + o.b, a}; }

    // Scales brightness while leaving alpha alone -- alpha carries the
    // emissive mask for lit windows, so it must never be touched by shading.
    Color shaded(float factor) const { return {r * factor, g * factor, b * factor, a}; }

    Color withAlpha(float alpha) const { return {r, g, b, alpha}; }
};

inline Color lerp(const Color& a, const Color& b, float t) {
    return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t)};
}

namespace palette {

// "RRGGBB" or "RRGGBBAA".
constexpr Color hex(const char* s) {
    auto nibble = [](char c) -> int {
        return (c >= '0' && c <= '9') ? c - '0'
             : (c >= 'a' && c <= 'f') ? c - 'a' + 10
             : (c >= 'A' && c <= 'F') ? c - 'A' + 10
             : 0;
    };
    auto byteAt = [&](int i) -> float {
        return float(nibble(s[i]) * 16 + nibble(s[i + 1])) / 255.0f;
    };
    const bool hasAlpha = s[6] != '\0';
    return Color(byteAt(0), byteAt(2), byteAt(4), hasAlpha ? byteAt(6) : 1.0f);
}

// Nudges a colour by a small random amount so rows of identical buildings
// don't read as copy-paste. `amount` is in 0..1 brightness.
inline Color jitter(const Color& base, float amount, float signedUnit) {
    const float f = 1.0f + signedUnit * amount;
    return {saturate(base.r * f), saturate(base.g * f), saturate(base.b * f), base.a};
}

} // namespace palette
} // namespace cityscape
