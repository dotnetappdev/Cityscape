// ---------------------------------------------------------------------------
//  Immediate-mode 2D drawing for the interface.
//
//  Everything is batched into one draw call: rounded boxes, lines and text are
//  all distance fields worked out in the shader, so they stay sharp at any
//  size, which is what lets the player scale the interface freely.
// ---------------------------------------------------------------------------
#pragma once

#include "render/color.h"
#include "render/shader.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

enum class TextAlign : uint8_t { Left = 0, Centre, Right };

class UiRenderer {
public:
    bool initialise(std::string& error);
    void shutdown();
    void setImage(uint32_t texture) { image_ = texture; }

    void begin(int width, int height);
    void end();

    // Filled box with rounded corners, optionally outlined.
    void box(float x, float y, float w, float h, float radius, const Color& fill);
    void outline(float x, float y, float w, float h, float radius, float thickness,
                 const Color& color);
    void circle(float cx, float cy, float r, const Color& c) { box(cx - r, cy - r, r * 2, r * 2, r, c); }
    void line(float x0, float y0, float x1, float y1, float thickness, const Color& color);
    void triangle(float ax, float ay, float bx, float by, float cx, float cy, const Color& color);
    // Part of the image atlas, in 0..1 coordinates.
    void image(float x, float y, float w, float h, float u0, float v0, float u1, float v1,
               const Color& tint);

    // `size` is the em height in pixels; `cy` is the middle of the capitals.
    void text(float x, float cy, float size, const Color& color, const std::string& s,
              TextAlign align = TextAlign::Left);
    float textWidth(const std::string& s, float size) const;
    // Breaks a string into lines no wider than `width`.
    std::vector<std::string> wrap(const std::string& s, float size, float width) const;

    int screenWidth()  const { return width_; }
    int screenHeight() const { return height_; }

private:
    struct UiVertex {
        float x, y, u, v;
        uint32_t color;
        float lx, ly, hx, hy;      // position within a box, and its half size
        float radius, edge, mode;  // edge: outline thickness, 0 for filled
    };
    void quad(const UiVertex (&v)[4]);

    Shader   shader_;
    uint32_t vao_ = 0, vbo_ = 0, ebo_ = 0, font_ = 0, image_ = 0;
    std::vector<UiVertex> vertices_;
    std::vector<uint32_t> indices_;
    int width_ = 1, height_ = 1;
};

} // namespace cityscape
