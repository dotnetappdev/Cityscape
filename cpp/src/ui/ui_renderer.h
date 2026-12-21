// ---------------------------------------------------------------------------
//  Immediate-mode 2D drawing for the HUD and menus.
//
//  Everything the interface draws -- panels, buttons, text, the minimap -- is
//  batched into a single vertex buffer and issued as one draw call per frame.
// ---------------------------------------------------------------------------
#pragma once

#include "render/color.h"
#include "render/shader.h"
#include "ui/pixel_font.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

enum class TextAlign : uint8_t { Left = 0, Centre, Right };

class UiRenderer {
public:
    bool initialise(std::string& error);
    void shutdown();

    // Screen size in pixels. Call once per frame before drawing.
    void begin(int width, int height);
    void end();

    void rect(float x, float y, float w, float h, const Color& color);
    // A one-pixel-ish outline drawn as four thin rectangles.
    void frame(float x, float y, float w, float h, float thickness, const Color& color);
    // Panel with a raised edge, which is how every box in the UI is drawn.
    void panel(float x, float y, float w, float h, const Color& fill, const Color& edge);

    void text(float x, float y, float scale, const Color& color, const std::string& s,
              TextAlign align = TextAlign::Left);
    // Text with a dark drop shadow, for labels over the world.
    void textShadowed(float x, float y, float scale, const Color& color, const std::string& s,
                      TextAlign align = TextAlign::Left);

    float textWidth(const std::string& s, float scale) const;
    float textHeight(float scale) const {
        return float(PixelFont::kGlyphHeight) * scale;
    }

    int screenWidth()  const { return width_; }
    int screenHeight() const { return height_; }

private:
    struct UiVertex {
        float    x = 0.0f, y = 0.0f;
        float    u = 0.0f, v = 0.0f;   // u < 0 marks an untextured quad
        uint32_t color = 0xFFFFFFFFu;
    };

    void quad(float x, float y, float w, float h,
              float u0, float v0, float u1, float v1, uint32_t color);

    Shader   shader_;
    uint32_t vao_ = 0, vbo_ = 0, ebo_ = 0;
    uint32_t fontTexture_ = 0;
    uint32_t vertexCapacity_ = 0, indexCapacity_ = 0;

    std::vector<UiVertex> vertices_;
    std::vector<uint32_t> indices_;

    int width_ = 1, height_ = 1;
};

} // namespace cityscape
