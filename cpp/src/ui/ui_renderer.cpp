#include "ui/ui_renderer.h"
#include "platform/gl.h"
#include "ui/ui_font_data.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace cityscape {
namespace {

enum Mode { kBox = 0, kText = 1, kImage = 2, kFlat = 3 };

const char* kUiVS = R"GLSL(
#version 330 core
layout(location = 0) in vec4 aPosUv;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aLocal;
layout(location = 3) in vec3 aShape;
uniform mat4 uProjection;
out vec2 vUv; out vec4 vColor; out vec4 vLocal; flat out vec3 vShape;
void main() {
    vUv = aPosUv.zw; vColor = aColor; vLocal = aLocal; vShape = aShape;
    gl_Position = uProjection * vec4(aPosUv.xy, 0.0, 1.0);
}
)GLSL";

const char* kUiFS = R"GLSL(
#version 330 core
in vec2 vUv; in vec4 vColor; in vec4 vLocal; flat in vec3 vShape;
uniform sampler2D uFont;
uniform sampler2D uImage;
uniform float uFontRange;      // atlas pixels from 0 to 1 in the field
out vec4 FragColor;
void main() {
    vec2 grad = fwidth(vUv);
    if (vShape.z < 0.5) {
        vec2 q = abs(vLocal.xy) - vLocal.zw + vShape.x;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vShape.x;
        if (vShape.y > 0.0) d = abs(d + vShape.y * 0.5) - vShape.y * 0.5;
        FragColor = vec4(vColor.rgb, vColor.a * clamp(0.5 - d, 0.0, 1.0));
    } else if (vShape.z < 1.5) {
        float d = texture(uFont, vUv).r - 0.5;
        float perPixel = max(grad.x * float(textureSize(uFont, 0).x),
                             grad.y * float(textureSize(uFont, 0).y)) / uFontRange;
        FragColor = vec4(vColor.rgb, vColor.a * clamp(d / max(perPixel, 1e-4) + 0.5, 0.0, 1.0));
    } else if (vShape.z < 2.5) {
        FragColor = texture(uImage, vUv) * vColor;
    } else {
        FragColor = vColor;
    }
}
)GLSL";

const uifont::Glyph& glyphFor(char c) {
    const int i = int(static_cast<unsigned char>(c)) - 32;
    return uifont::kGlyphs[i >= 0 && i < 95 ? i : '?' - 32];
}

} // namespace

bool UiRenderer::initialise(std::string& error) {
    if (!shader_.build("ui", kUiVS, kUiFS, error)) return false;
    gl::GenVertexArrays(1, &vao_);
    gl::GenBuffers(1, &vbo_);
    gl::GenBuffers(1, &ebo_);

    std::vector<uint8_t> field(size_t(uifont::kWidth) * size_t(uifont::kHeight));
    for (size_t i = 0; i < field.size(); ++i) {
        const char h = uifont::kPixels[i];
        field[i] = uint8_t((h <= '9' ? h - '0' : h - 'a' + 10) * 17);
    }
    gl::GenTextures(1, &font_);
    gl::BindTexture(gl::TEXTURE_2D, font_);
    gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
    gl::TexImage2D(gl::TEXTURE_2D, 0, gl::R8, uifont::kWidth, uifont::kHeight, 0, gl::RED,
                   gl::UNSIGNED_BYTE, field.data());
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::LINEAR);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::LINEAR);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE);
    gl::BindTexture(gl::TEXTURE_2D, 0);
    return true;
}

void UiRenderer::shutdown() {
    if (font_) { gl::DeleteTextures(1, &font_); font_ = 0; }
    if (ebo_)  { gl::DeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (vbo_)  { gl::DeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_)  { gl::DeleteVertexArrays(1, &vao_); vao_ = 0; }
    shader_.release();
}

void UiRenderer::begin(int width, int height) {
    width_  = std::max(1, width);
    height_ = std::max(1, height);
    vertices_.clear();
    indices_.clear();
}

void UiRenderer::quad(const UiVertex (&v)[4]) {
    const uint32_t b = uint32_t(vertices_.size());
    vertices_.insert(vertices_.end(), v, v + 4);
    for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) indices_.push_back(b + i);
}

void UiRenderer::box(float x, float y, float w, float h, float radius, const Color& fill) {
    outline(x, y, w, h, radius, 0.0f, fill);
}

void UiRenderer::outline(float x, float y, float w, float h, float radius, float t,
                         const Color& color) {
    if (w <= 0.0f || h <= 0.0f) return;
    const float hx = w * 0.5f, hy = h * 0.5f, cx = x + hx, cy = y + hy;
    const float r = std::min(radius, std::min(hx, hy));
    const uint32_t c = color.packed();
    const float ex = hx + 1.0f, ey = hy + 1.0f;     // room for the soft edge
    UiVertex v[4];
    const float sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i)
        v[i] = {cx + sx[i] * ex, cy + sy[i] * ey, 0, 0, c, sx[i] * ex, sy[i] * ey, hx, hy, r, t, kBox};
    quad(v);
}

void UiRenderer::line(float x0, float y0, float x1, float y1, float t, const Color& color) {
    const float dx = x1 - x0, dy = y1 - y0, len = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
    const float ux = dx / len, uy = dy / len, hx = len * 0.5f + t * 0.5f, hy = t * 0.5f;
    const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f, ex = hx + 1.0f, ey = hy + 1.0f;
    const uint32_t c = color.packed();
    UiVertex v[4];
    const float sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i) {
        const float lx = sx[i] * ex, ly = sy[i] * ey;
        v[i] = {cx + ux * lx - uy * ly, cy + uy * lx + ux * ly, 0, 0, c, lx, ly, hx, hy, hy, 0, kBox};
    }
    quad(v);
}

void UiRenderer::triangle(float ax, float ay, float bx, float by, float cx, float cy,
                          const Color& color) {
    const uint32_t c = color.packed();
    const UiVertex v[4] = {{ax, ay, 0, 0, c, 0, 0, 0, 0, 0, 0, kFlat},
                           {bx, by, 0, 0, c, 0, 0, 0, 0, 0, 0, kFlat},
                           {cx, cy, 0, 0, c, 0, 0, 0, 0, 0, 0, kFlat},
                           {cx, cy, 0, 0, c, 0, 0, 0, 0, 0, 0, kFlat}};
    quad(v);
}

void UiRenderer::image(float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                       const Color& tint) {
    const uint32_t c = tint.packed();
    const UiVertex v[4] = {{x, y, u0, v0, c, 0, 0, 0, 0, 0, 0, kImage},
                           {x + w, y, u1, v0, c, 0, 0, 0, 0, 0, 0, kImage},
                           {x + w, y + h, u1, v1, c, 0, 0, 0, 0, 0, 0, kImage},
                           {x, y + h, u0, v1, c, 0, 0, 0, 0, 0, 0, kImage}};
    quad(v);
}

float UiRenderer::textWidth(const std::string& s, float size) const {
    float w = 0.0f;
    for (char c : s) w += glyphFor(c).advance;
    return w * size / float(uifont::kEm);
}

void UiRenderer::text(float x, float cy, float size, const Color& color, const std::string& s,
                      TextAlign align) {
    const float k = size / float(uifont::kEm);
    if (align == TextAlign::Centre)     x -= textWidth(s, size) * 0.5f;
    else if (align == TextAlign::Right) x -= textWidth(s, size);
    // Capitals are 0.727 of an em; sit their middle on cy.
    const float top = cy + size * 0.3635f - (uifont::kAscent + float(uifont::kPad)) * k;
    const uint32_t c = color.packed();
    for (char ch : s) {
        const uifont::Glyph& g = glyphFor(ch);
        const float x0 = x - float(uifont::kPad) * k, x1 = x0 + float(g.w) * k;
        const float y1 = top + float(uifont::kCell) * k;
        const float u0 = float(g.x) / uifont::kWidth, u1 = float(g.x + g.w) / uifont::kWidth;
        const float v0 = float(g.y) / uifont::kHeight, v1 = float(g.y + uifont::kCell) / uifont::kHeight;
        const UiVertex v[4] = {{x0, top, u0, v0, c, 0, 0, 0, 0, 0, 0, kText},
                               {x1, top, u1, v0, c, 0, 0, 0, 0, 0, 0, kText},
                               {x1, y1, u1, v1, c, 0, 0, 0, 0, 0, 0, kText},
                               {x0, y1, u0, v1, c, 0, 0, 0, 0, 0, 0, kText}};
        if (ch != ' ') quad(v);
        x += g.advance * k;
    }
}

std::vector<std::string> UiRenderer::wrap(const std::string& s, float size, float width) const {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        const std::string joined = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(joined, size) > width) { lines.push_back(line); line = word; }
        else line = joined;
        word.clear();
    };
    for (char c : s) { if (c == ' ') flush(); else word += c; }
    flush();
    if (!line.empty()) lines.push_back(line);
    return lines;
}

void UiRenderer::end() {
    if (indices_.empty()) return;
    const Mat4 projection = Mat4::orthographic(0.0f, float(width_), float(height_), 0.0f, -1.0f, 1.0f);
    gl::Disable(gl::DEPTH_TEST);
    gl::Disable(gl::CULL_FACE);
    gl::Enable(gl::BLEND);
    gl::BlendFunc(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA);

    gl::BindVertexArray(vao_);
    gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
    gl::BufferData(gl::ARRAY_BUFFER, gl::GLsizeiptr(vertices_.size() * sizeof(UiVertex)),
                   vertices_.data(), gl::DYNAMIC_DRAW);
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, ebo_);
    gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::GLsizeiptr(indices_.size() * sizeof(uint32_t)),
                   indices_.data(), gl::DYNAMIC_DRAW);

    constexpr auto stride = gl::GLsizei(sizeof(UiVertex));
    auto attrib = [&](int i, int n, gl::GLenum type, bool norm, size_t offset) {
        gl::VertexAttribPointer(gl::GLuint(i), n, type, norm ? gl::TRUE_ : gl::FALSE_, stride,
                                reinterpret_cast<const void*>(offset));
        gl::EnableVertexAttribArray(gl::GLuint(i));
    };
    attrib(0, 4, gl::FLOAT, false, offsetof(UiVertex, x));
    attrib(1, 4, gl::UNSIGNED_BYTE, true, offsetof(UiVertex, color));
    attrib(2, 4, gl::FLOAT, false, offsetof(UiVertex, lx));
    attrib(3, 3, gl::FLOAT, false, offsetof(UiVertex, radius));

    shader_.bind();
    shader_.set("uProjection", projection);
    shader_.set("uFontRange", float(uifont::kPad) * 2.0f);
    gl::ActiveTexture(gl::TEXTURE1);
    gl::BindTexture(gl::TEXTURE_2D, image_);
    shader_.set("uImage", 1);
    gl::ActiveTexture(gl::TEXTURE0);
    gl::BindTexture(gl::TEXTURE_2D, font_);
    shader_.set("uFont", 0);
    gl::DrawElements(gl::TRIANGLES, gl::GLsizei(indices_.size()), gl::UNSIGNED_INT, nullptr);

    gl::BindVertexArray(0);
    gl::Disable(gl::BLEND);
    gl::Enable(gl::DEPTH_TEST);
    gl::Enable(gl::CULL_FACE);
}

} // namespace cityscape
