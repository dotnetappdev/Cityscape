#include "ui/ui_renderer.h"
#include "platform/gl.h"

#include <algorithm>
#include <cstddef>

namespace cityscape {
namespace {

const char* kUiVS = R"GLSL(
#version 330 core

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;

uniform mat4 uProjection;

out vec2 vTexCoord;
out vec4 vColor;

void main() {
    vTexCoord = aTexCoord;
    vColor    = aColor;
    gl_Position = uProjection * vec4(aPosition, 0.0, 1.0);
}
)GLSL";

const char* kUiFS = R"GLSL(
#version 330 core

in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uFont;

out vec4 FragColor;

void main() {
    // A negative u marks a plain coloured quad, so panels and glyphs can
    // share one batch and one draw call.
    if (vTexCoord.x < 0.0) {
        FragColor = vColor;
    } else {
        float coverage = texture(uFont, vTexCoord).r;
        if (coverage < 0.5) discard;          // keep glyph edges hard
        FragColor = vColor;
    }
}
)GLSL";

} // namespace

bool UiRenderer::initialise(std::string& error) {
    if (!shader_.build("ui", kUiVS, kUiFS, error)) return false;

    gl::GenVertexArrays(1, &vao_);
    gl::GenBuffers(1, &vbo_);
    gl::GenBuffers(1, &ebo_);

    // The font atlas is single-channel coverage, tinted per vertex.
    const PixelFont& font = PixelFont::instance();
    gl::GenTextures(1, &fontTexture_);
    gl::BindTexture(gl::TEXTURE_2D, fontTexture_);
    gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
    gl::TexImage2D(gl::TEXTURE_2D, 0, gl::R8, font.atlasWidth(), font.atlasHeight(), 0,
                   gl::RED, gl::UNSIGNED_BYTE, font.atlas().data());
    // Nearest filtering: this is a pixel font and it must stay crisp at any
    // integer scale rather than turning to mush.
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::NEAREST);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::NEAREST);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE);
    gl::BindTexture(gl::TEXTURE_2D, 0);

    return true;
}

void UiRenderer::shutdown() {
    if (fontTexture_) { gl::DeleteTextures(1, &fontTexture_); fontTexture_ = 0; }
    if (ebo_) { gl::DeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (vbo_) { gl::DeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_) { gl::DeleteVertexArrays(1, &vao_); vao_ = 0; }
    shader_.release();
}

void UiRenderer::begin(int width, int height) {
    width_  = std::max(1, width);
    height_ = std::max(1, height);
    vertices_.clear();
    indices_.clear();
}

void UiRenderer::quad(float x, float y, float w, float h,
                      float u0, float v0, float u1, float v1, uint32_t color) {
    const uint32_t base = uint32_t(vertices_.size());
    vertices_.push_back({x,     y,     u0, v0, color});
    vertices_.push_back({x + w, y,     u1, v0, color});
    vertices_.push_back({x + w, y + h, u1, v1, color});
    vertices_.push_back({x,     y + h, u0, v1, color});
    indices_.push_back(base); indices_.push_back(base + 1); indices_.push_back(base + 2);
    indices_.push_back(base); indices_.push_back(base + 2); indices_.push_back(base + 3);
}

void UiRenderer::rect(float x, float y, float w, float h, const Color& color) {
    quad(x, y, w, h, -1.0f, -1.0f, -1.0f, -1.0f, color.packed());
}

void UiRenderer::frame(float x, float y, float w, float h, float t, const Color& color) {
    rect(x, y, w, t, color);
    rect(x, y + h - t, w, t, color);
    rect(x, y + t, t, h - t * 2.0f, color);
    rect(x + w - t, y + t, t, h - t * 2.0f, color);
}

void UiRenderer::panel(float x, float y, float w, float h,
                       const Color& fill, const Color& edge) {
    rect(x, y, w, h, fill);
    frame(x, y, w, h, 2.0f, edge);
    // A lighter top edge gives the box a direction of light without needing
    // a gradient or a texture.
    rect(x + 2.0f, y + 2.0f, w - 4.0f, 1.0f, palette::tint(edge, 0.25f));
}

void UiRenderer::text(float x, float y, float scale, const Color& color,
                      const std::string& s, TextAlign align) {
    const PixelFont& font = PixelFont::instance();
    const uint32_t packed = color.packed();

    const float totalWidth = textWidth(s, scale);
    float penX = x;
    if (align == TextAlign::Centre) penX -= totalWidth * 0.5f;
    else if (align == TextAlign::Right) penX -= totalWidth;

    float penY = y;
    const float atlasW = float(font.atlasWidth());
    const float atlasH = float(font.atlasHeight());

    for (char c : s) {
        if (c == '\n') {
            penX = x;
            if (align == TextAlign::Centre) penX -= totalWidth * 0.5f;
            else if (align == TextAlign::Right) penX -= totalWidth;
            penY += (float(PixelFont::kGlyphHeight) + 2.0f) * scale;
            continue;
        }

        int cellX = 0;
        if (font.glyphCell(c, cellX)) {
            const float u0 = float(cellX) / atlasW;
            const float u1 = float(cellX + PixelFont::kGlyphWidth) / atlasW;
            quad(penX, penY,
                 float(PixelFont::kGlyphWidth) * scale,
                 float(PixelFont::kGlyphHeight) * scale,
                 u0, 0.0f, u1, atlasH / atlasH, packed);
        }
        penX += float(PixelFont::kGlyphWidth + PixelFont::kTracking) * scale;
    }
}

void UiRenderer::textShadowed(float x, float y, float scale, const Color& color,
                              const std::string& s, TextAlign align) {
    text(x + scale, y + scale, scale, Color{0.0f, 0.0f, 0.0f, 0.65f}, s, align);
    text(x, y, scale, color, s, align);
}

float UiRenderer::textWidth(const std::string& s, float scale) const {
    return float(PixelFont::instance().measureWidth(s)) * scale;
}

void UiRenderer::end() {
    if (indices_.empty()) return;

    // Pixel coordinates with the origin at the top-left, which is how the
    // layout code thinks about the screen.
    const Mat4 projection = Mat4::orthographic(0.0f, float(width_),
                                               float(height_), 0.0f, -1.0f, 1.0f);

    gl::Disable(gl::DEPTH_TEST);
    gl::Enable(gl::BLEND);
    gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);
    gl::Disable(gl::CULL_FACE);

    gl::BindVertexArray(vao_);

    const auto vertexBytes = gl::GLsizeiptr(vertices_.size() * sizeof(UiVertex));
    const auto indexBytes  = gl::GLsizeiptr(indices_.size() * sizeof(uint32_t));

    gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
    if (vertices_.size() > vertexCapacity_) {
        gl::BufferData(gl::ARRAY_BUFFER, vertexBytes, vertices_.data(), gl::DYNAMIC_DRAW);
        vertexCapacity_ = uint32_t(vertices_.size());
    } else {
        gl::BufferSubData(gl::ARRAY_BUFFER, 0, vertexBytes, vertices_.data());
    }

    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, ebo_);
    if (indices_.size() > indexCapacity_) {
        gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, indexBytes, indices_.data(), gl::DYNAMIC_DRAW);
        indexCapacity_ = uint32_t(indices_.size());
    } else {
        gl::BufferSubData(gl::ELEMENT_ARRAY_BUFFER, 0, indexBytes, indices_.data());
    }

    constexpr auto stride = gl::GLsizei(sizeof(UiVertex));
    gl::VertexAttribPointer(0, 2, gl::FLOAT, gl::FALSE_, stride,
                            reinterpret_cast<const void*>(offsetof(UiVertex, x)));
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(1, 2, gl::FLOAT, gl::FALSE_, stride,
                            reinterpret_cast<const void*>(offsetof(UiVertex, u)));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(2, 4, gl::UNSIGNED_BYTE, gl::TRUE_, stride,
                            reinterpret_cast<const void*>(offsetof(UiVertex, color)));
    gl::EnableVertexAttribArray(2);

    shader_.bind();
    shader_.set("uProjection", projection);
    gl::ActiveTexture(gl::TEXTURE0);
    gl::BindTexture(gl::TEXTURE_2D, fontTexture_);
    shader_.set("uFont", 0);

    gl::DrawElements(gl::TRIANGLES, gl::GLsizei(indices_.size()), gl::UNSIGNED_INT, nullptr);

    gl::BindVertexArray(0);
    gl::Disable(gl::BLEND);
    gl::Enable(gl::DEPTH_TEST);
    gl::Enable(gl::CULL_FACE);
}

} // namespace cityscape
