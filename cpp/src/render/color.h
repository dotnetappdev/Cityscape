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
#include "math/rng.h"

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

// --- HSV, used by the jitter and hue-shift helpers ---
struct Hsv { float h = 0.0f, s = 0.0f, v = 0.0f; };

inline Hsv toHsv(const Color& c) {
    const float mx = std::max(c.r, std::max(c.g, c.b));
    const float mn = std::min(c.r, std::min(c.g, c.b));
    const float d  = mx - mn;

    Hsv out;
    out.v = mx;
    out.s = mx > 1e-6f ? d / mx : 0.0f;
    if (d < 1e-6f) return out;                    // grey: hue is undefined

    if      (mx == c.r) out.h = (c.g - c.b) / d + (c.g < c.b ? 6.0f : 0.0f);
    else if (mx == c.g) out.h = (c.b - c.r) / d + 2.0f;
    else                out.h = (c.r - c.g) / d + 4.0f;
    out.h /= 6.0f;
    return out;
}

inline Color fromHsv(const Hsv& hsv, float alpha = 1.0f) {
    const float h = repeatf(hsv.h, 1.0f) * 6.0f;
    const float s = saturate(hsv.s);
    const float v = saturate(hsv.v);

    const int   i = int(std::floor(h));
    const float f = h - float(i);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - s * f);
    const float t = v * (1.0f - s * (1.0f - f));

    switch (i % 6) {
        case 0:  return {v, t, p, alpha};
        case 1:  return {q, v, p, alpha};
        case 2:  return {p, v, t, alpha};
        case 3:  return {p, q, v, alpha};
        case 4:  return {t, p, v, alpha};
        default: return {v, p, q, alpha};
    }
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

// Darken towards black, keeping alpha.
inline Color shade(const Color& c, float amount) {
    const float k = 1.0f - saturate(amount);
    return {c.r * k, c.g * k, c.b * k, c.a};
}

// Lighten towards white, keeping alpha.
inline Color tint(const Color& c, float amount) {
    const float k = saturate(amount);
    return {c.r + (1.0f - c.r) * k, c.g + (1.0f - c.g) * k, c.b + (1.0f - c.b) * k, c.a};
}

// Shift hue only -- for crop variants and clothing runs.
inline Color shiftHue(const Color& c, float degrees) {
    Hsv hsv = toHsv(c);
    hsv.h = repeatf(hsv.h + degrees / 360.0f, 1.0f);
    return fromHsv(hsv, c.a);
}

// Small per-instance variation from an explicit signed amount in -1..1.
// Without this every house of a given type is identical and a city of four
// hundred of them looks like a spreadsheet.
inline Color jitterBy(const Color& c, float signedUnit, float amount = 0.06f) {
    const float d = signedUnit * amount;
    Hsv hsv = toHsv(c);
    hsv.h = repeatf(hsv.h + d * 0.35f, 1.0f);
    hsv.s = saturate(hsv.s + d * 0.5f);
    hsv.v = saturate(hsv.v + d);
    return fromHsv(hsv, c.a);
}

// Small per-instance variation drawn from a stream. Equivalent to jitterBy
// with a bell-distributed amount.
inline Color jitter(const Color& c, Rng& rng, float amount = 0.06f) {
    return jitterBy(c, rng.bell(), amount);
}

// ---- terrain and ground ----
inline constexpr Color GrassLow     = hex("5E8C4A");
inline constexpr Color GrassHigh    = hex("76A157");
inline constexpr Color GrassDry     = hex("A3A357");
inline constexpr Color Soil         = hex("6B4F3A");
inline constexpr Color SoilRich     = hex("4F3A2A");
inline constexpr Color Sand         = hex("D8C9A3");
inline constexpr Color Rock         = hex("8A8A93");
inline constexpr Color RockDark     = hex("64646E");
inline constexpr Color Snow         = hex("EEF2F6");
inline constexpr Color RiverBed     = hex("5A6B5A");
inline constexpr Color WaterShallow = hex("5CAFB8");
inline constexpr Color WaterDeep    = hex("123A5C");

// ---- plants ----
inline constexpr Color TrunkBrown   = hex("5A3F2B");
inline constexpr Color TrunkPale    = hex("7C6244");
inline constexpr Color LeafSpring   = hex("5F7F3A");
inline constexpr Color LeafSummer   = hex("44632E");
inline constexpr Color LeafAutumn   = hex("A8642C");
inline constexpr Color LeafPine     = hex("2B4631");
inline constexpr Color BushGreen    = hex("57853F");
inline constexpr Color FlowerPink   = hex("D9789B");
inline constexpr Color FlowerYellow = hex("E8C54A");

// ---- built environment ----
inline constexpr Color Asphalt      = hex("3E4044");
inline constexpr Color AsphaltWorn  = hex("4A4D52");
inline constexpr Color RoadMarking  = hex("E4E2D6");
inline constexpr Color RoadYellow   = hex("E3A51C");
inline constexpr Color FireKerb     = hex("B8241C");
inline constexpr Color Pavement     = hex("9A9A94");
inline constexpr Color KerbFace     = hex("83837D");   // the kerb's vertical face
inline constexpr Color Concrete     = hex("B6B4AC");
inline constexpr Color ConcreteDark = hex("8C8A82");
inline constexpr Color BrickRed     = hex("9E5240");
inline constexpr Color BrickPale    = hex("C08A6E");
inline constexpr Color Plaster      = hex("E0D7C4");
inline constexpr Color Timber       = hex("8B6A45");
inline constexpr Color RoofSlate    = hex("474B55");
inline constexpr Color RoofTile     = hex("9B4F3C");
inline constexpr Color RoofThatch   = hex("C2A765");
inline constexpr Color GlassDay     = hex("7FA9C4");
inline constexpr Color GlassNight   = hex("F2D98A");
inline constexpr Color MetalSteel   = hex("A7ADB5");
inline constexpr Color MetalRust    = hex("8A5A3C");

// ---- agents ----
// Roughly what is parked outside: white, black, greys and silver first.
inline constexpr Color CarBodies[] = {
    hex("E4E5E3"), hex("23262A"), hex("7B8086"), hex("B4B8BB"),
    hex("4A5058"), hex("274B7E"), hex("8F2A28"), hex("DADCDA"),
    hex("35516B"), hex("1D1F22"), hex("6E2F3A"), hex("3C5A48"),
    hex("A39A88"), hex("4F7FA8"), hex("B5523A")
};
inline constexpr Color ClothingTops[] = {
    hex("C2452F"), hex("2F5FA8"), hex("4F8C3F"), hex("D9A23A"),
    hex("7A4F9E"), hex("3F9E96"), hex("B5604F"), hex("40455C")
};
inline constexpr Color ClothingLegs[] = {
    hex("3A4252"), hex("2E3038"), hex("5A4A3A"), hex("46506B"), hex("6B6256")
};
inline constexpr Color SkinTones[] = {
    hex("DDAE86"), hex("CB9468"), hex("B07B4F"), hex("8A5A36"),
    hex("5E3A22"), hex("3E2617"), hex("E6BC9A")
};
inline constexpr Color HairTones[] = {
    hex("2B2119"), hex("4A3524"), hex("7A5230"), hex("B8893F"),
    hex("D9C48A"), hex("8C8C8C"), hex("E2E2E2"), hex("7A3B2B")
};

// ---- UI chrome ----
inline constexpr Color UiPanel       = hex("12161C");
inline constexpr Color UiPanelRaised = hex("1B212A");
inline constexpr Color UiPanelEdge   = hex("2E3742");
inline constexpr Color UiText        = hex("E8EEF4");
inline constexpr Color UiTextDim     = hex("9AA7B4");
inline constexpr Color UiAccent      = hex("46B0E0");
inline constexpr Color UiAccentWarm  = hex("E0A046");
inline constexpr Color UiPositive    = hex("5BC27A");
inline constexpr Color UiWarning     = hex("E0B33A");
inline constexpr Color UiDanger      = hex("E05A4A");
inline constexpr Color UiFocusRing   = hex("FFD24A");

} // namespace palette
} // namespace cityscape
