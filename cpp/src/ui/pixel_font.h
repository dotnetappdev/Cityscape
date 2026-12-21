// ---------------------------------------------------------------------------
//  A 5x7 bitmap font, drawn by hand.
//
//  A smooth vector face is exactly wrong for this front end: the character of
//  1980s type comes from visible pixels. Rather than ship a font file -- this
//  project has no asset files at all -- the glyphs are written out as pixel
//  maps and rasterised into a texture at startup.
//
//  Five by seven is the classic arcade cell: wide enough for readable
//  letterforms, small enough that a whole alphabet fits in a few dozen lines.
// ---------------------------------------------------------------------------
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cityscape {

class PixelFont {
public:
    static constexpr int kGlyphWidth  = 5;
    static constexpr int kGlyphHeight = 7;
    // Columns of blank space between glyphs.
    static constexpr int kTracking    = 1;

    static const PixelFont& instance();

    // Width and height of a line of text, in font pixels, at scale 1.
    void measure(const std::string& text, int& width, int& height) const;
    int  measureWidth(const std::string& text) const;

    // The atlas: one row of glyph cells, 8-bit coverage. Upload as a single
    // channel texture and tint it in the shader.
    const std::vector<uint8_t>& atlas() const { return atlas_; }
    int atlasWidth()  const { return atlasWidth_; }
    int atlasHeight() const { return atlasHeight_; }

    // Returns false for a character the font does not carry.
    bool glyphCell(char c, int& cellX) const;

    int glyphCount() const { return int(order_.size()); }

private:
    PixelFont();

    void add(char c, const char* r0, const char* r1, const char* r2, const char* r3,
             const char* r4, const char* r5, const char* r6);
    void buildAtlas();

    using Bitmap = std::array<const char*, kGlyphHeight>;

    std::unordered_map<char, Bitmap> glyphs_;
    std::unordered_map<char, int>    cellOf_;
    std::vector<char>                order_;

    std::vector<uint8_t> atlas_;
    int atlasWidth_  = 0;
    int atlasHeight_ = 0;
};

} // namespace cityscape
