// ---------------------------------------------------------------------------
//  Block capitals as a handful of bars, for paint on roads, signs and the sides
//  of vehicles.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace cityscape {

// Letters three wide and five high, a bit for each square, top row first.
inline uint16_t glyphOf(char c) {
    switch (c) {
        case 'A': return 0b010'101'111'101'101; case 'B': return 0b110'101'110'101'110; case 'C': return 0b011'100'100'100'011; case 'D': return 0b110'101'101'101'110;
        case 'E': return 0b111'100'110'100'111; case 'F': return 0b111'100'110'100'100; case 'G': return 0b011'100'101'101'011; case 'H': return 0b101'101'111'101'101;
        case 'I': return 0b111'010'010'010'111; case 'J': return 0b001'001'001'101'111; case '0': return 0b111'101'101'101'111; case '1': return 0b010'110'010'010'111; case '2': return 0b111'001'111'100'111; case '3': return 0b111'001'111'001'111; case '4': return 0b101'101'111'001'001; case '5': return 0b111'100'111'001'111;
        case '6': return 0b111'100'111'101'111; case '7': return 0b111'001'001'001'001; case '8': return 0b111'101'111'101'111; case '9': return 0b111'101'111'001'111; case '+': return 0b000'010'111'010'000; case '=': return 0b000'111'000'111'000; case '-': return 0b000'000'111'000'000; case 'Z': return 0b111'001'010'100'111; case 'X': return 0b101'101'010'101'101;
        case 'K': return 0b101'101'110'101'101; case 'L': return 0b100'100'100'100'111; case 'M': return 0b101'111'111'101'101;
        case 'N': return 0b111'101'101'101'101; case 'O': return 0b111'101'101'101'111; case 'P': return 0b111'101'111'100'100; case 'R': return 0b110'101'110'101'101;
        case 'S': return 0b111'100'111'001'111; case 'T': return 0b111'010'010'010'010; case 'U': return 0b101'101'101'101'111; case 'V': return 0b101'101'101'101'010;
        case 'W': return 0b101'101'111'111'101; case 'Y': return 0b101'101'010'010'010; default: return 0;
    }
}
// Every bar of the letters, as a run of squares: from (x0, y0) to (x1, y1), measured from the bottom left in letter squares.
inline void strokes(const std::string& text, const std::function<void(float, float, float, float)>& bar) {
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == 'N') { const float x = float(i) * 4.0f; bar(x, 0, x + 0.85f, 5); bar(x + 2.15f, 0, x + 3, 5); for (int k = 0; k < 4; ++k) bar(x + 0.7f + 0.4f * float(k), 3.3f - 1.05f * float(k), x + 1.12f + 0.4f * float(k), 4.9f - 1.05f * float(k)); continue; }
        const uint16_t g = glyphOf(text[i]); const auto on = [&](int x, int y) { return x >= 0 && x < 3 && y >= 0 && y < 5 && (g >> ((4 - y) * 3 + 2 - x) & 1); }; const float at = float(i) * 4.0f;
        for (int x = 0; x < 3; ++x) for (int y = 0; y < 5;) { if (!on(x, y)) { ++y; continue; } int e = y; while (on(x, e)) ++e; if (e - y > 1) bar(at + float(x), 5.0f - float(e), at + float(x) + 1.0f, 5.0f - float(y)); y = e; }
        for (int y = 0; y < 5; ++y) for (int x = 0; x < 3; ++x) if (on(x, y) && !on(x, y - 1) && !on(x, y + 1)) bar(at + float(x), 4.0f - float(y), at + float(x) + 1.0f, 5.0f - float(y));
    }
}

} // namespace cityscape
