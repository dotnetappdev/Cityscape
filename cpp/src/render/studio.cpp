#include "render/studio.h"
#include "render/shaders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cityscape {
namespace {
void texture(uint32_t& id, gl::GLenum format, int w, int h, gl::GLenum layout, gl::GLenum type, gl::GLenum filter) {
    if (id == 0) gl::GenTextures(1, &id);
    gl::ActiveTexture(gl::TEXTURE0); gl::BindTexture(gl::TEXTURE_2D, id);
    gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(format), w, h, 0, layout, type, nullptr);
    for (auto [n, v] : {std::pair{gl::TEXTURE_MIN_FILTER, filter}, {gl::TEXTURE_MAG_FILTER, filter}, {gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE}, {gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE}}) gl::TexParameteri(gl::TEXTURE_2D, n, gl::GLint(v));
}
void hand(int unit, uint32_t id) { gl::ActiveTexture(gl::TEXTURE0 + gl::GLenum(unit)); gl::BindTexture(gl::TEXTURE_2D, id); gl::ActiveTexture(gl::TEXTURE0); }
}

uint32_t Studio::target() { return gl::screenTarget; }

bool Studio::build(std::string& error) {
    gl::GenVertexArrays(1, &vao_);
    return shade_.build("corners", shaders::kLensVS, shaders::kCornerFS, error) && soften_.build("soften", shaders::kLensVS, shaders::kSoftenFS, error) &&
           apply_.build("apply", shaders::kLensVS, shaders::kApplyFS, error) && spread_.build("glow", shaders::kLensVS, shaders::kGlowFS, error) && final_.build("final", shaders::kLensVS, shaders::kFinalFS, error);
}

void Studio::full(const Shader&) const { gl::BindVertexArray(vao_); gl::DrawArrays(gl::TRIANGLES, 0, 3); gl::BindVertexArray(0); }

bool Studio::make(Pass& p, int w, int h, gl::GLenum format, gl::GLenum type) {
    if (p.w == w && p.h == h && p.fbo) return true;
    p.w = w; p.h = h; texture(p.texture, format, w, h, gl::RGBA, type, gl::LINEAR); if (!p.fbo) gl::GenFramebuffers(1, &p.fbo);
    gl::BindFramebuffer(gl::FRAMEBUFFER, p.fbo); gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, p.texture, 0);
    return gl::CheckFramebufferStatus(gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE;
}

bool Studio::begin(int width, int height, int samples) {
    gl::screenTarget = gl::windowTarget; on_ = false; if (failed_ || samples <= 0) return false;
    gl::GLint most = 1; gl::GetIntegerv(gl::MAX_SAMPLES, &most); samples = std::clamp(samples, 1, std::max(1, int(most)));
    if (width != w_ || height != h_ || samples != samples_) {
        w_ = width; h_ = height; samples_ = samples; bool ok = true;
        texture(colour_, gl::RGBA16F, w_, h_, gl::RGBA, gl::HALF_FLOAT, gl::LINEAR); texture(depth_, gl::DEPTH_COMPONENT24, w_, h_, gl::DEPTH_COMPONENT, gl::FLOAT, gl::NEAREST);
        if (!one_) gl::GenFramebuffers(1, &one_);
        gl::BindFramebuffer(gl::FRAMEBUFFER, one_); gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, colour_, 0); gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, depth_, 0);
        ok = gl::CheckFramebufferStatus(gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE;
        if (!many_) { gl::GenFramebuffers(1, &many_); gl::GenRenderbuffers(1, &manyColour_); gl::GenRenderbuffers(1, &manyDepth_); }
        while (gl::GetError() != 0) {}
        gl::BindRenderbuffer(gl::RENDERBUFFER, manyColour_); gl::RenderbufferStorageMultisample(gl::RENDERBUFFER, samples_, gl::RGBA16F, w_, h_);
        gl::BindRenderbuffer(gl::RENDERBUFFER, manyDepth_); gl::RenderbufferStorageMultisample(gl::RENDERBUFFER, samples_, gl::DEPTH_COMPONENT24, w_, h_);
        gl::BindFramebuffer(gl::FRAMEBUFFER, many_); gl::FramebufferRenderbuffer(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::RENDERBUFFER, manyColour_); gl::FramebufferRenderbuffer(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::RENDERBUFFER, manyDepth_);
        ok = ok && gl::CheckFramebufferStatus(gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE && gl::GetError() == 0;
        ok = ok && make(corner_, w_, h_, gl::RGBA8, gl::UNSIGNED_BYTE) && make(corner2_, w_, h_, gl::RGBA8, gl::UNSIGNED_BYTE);
        for (int i = 0; i < 5; ++i) ok = ok && make(glow_[i], std::max(2, w_ >> (i + 1)), std::max(2, h_ >> (i + 1)), gl::RGBA16F, gl::HALF_FLOAT);
        if (!ok) { failed_ = true; gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget); std::fprintf(stderr, "graphics : this card would not make the picture buffer, so the plainer one is used\n"); return false; }
    }
    gl::screenTarget = many_; gl::BindFramebuffer(gl::FRAMEBUFFER, many_); gl::Viewport(0, 0, w_, h_); return on_ = true;
}

void Studio::shade(const Camera& camera, const Vec3& sun, float sunny, int samples) {
    if (!on_ || samples <= 0) return;
    gl::BindFramebuffer(gl::READ_FRAMEBUFFER, many_); gl::BindFramebuffer(gl::DRAW_FRAMEBUFFER, one_); gl::BlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, gl::DEPTH_BUFFER_BIT, gl::NEAREST);
    gl::Disable(gl::DEPTH_TEST); gl::Disable(gl::CULL_FACE); gl::Disable(gl::BLEND); gl::DepthMask(gl::FALSE_);
    const Vec2 texel{1.0f / float(w_), 1.0f / float(h_)}; const Mat4 vp = camera.viewProjection();
    gl::BindFramebuffer(gl::FRAMEBUFFER, corner_.fbo); shade_.bind(); hand(0, depth_); shade_.set("uDepth", 0); shade_.set("uTexel", texel); shade_.set("uInverse", vp.inverted()); shade_.set("uViewProjection", vp); shade_.set("uEye", camera.drawnEye()); shade_.set("uSun", sun.normalised()); shade_.set("uSunny", sunny); shade_.set("uSamples", samples); full(shade_);
    for (int i = 0; i < 2; ++i) { gl::BindFramebuffer(gl::FRAMEBUFFER, i ? corner_.fbo : corner2_.fbo); soften_.bind(); hand(0, i ? corner2_.texture : corner_.texture); hand(1, depth_); soften_.set("uPicture", 0); soften_.set("uDepth", 1); soften_.set("uNear", camera.nearPlane()); soften_.set("uFar", camera.farPlane()); soften_.set("uStep", i ? Vec2{0.0f, texel.y} : Vec2{texel.x, 0.0f}); full(soften_); }
    gl::BindFramebuffer(gl::FRAMEBUFFER, many_); gl::Enable(gl::BLEND); gl::BlendFunc(gl::ZERO, gl::SRC_COLOR); apply_.bind(); hand(0, corner_.texture); apply_.set("uPicture", 0); full(apply_);
    gl::Disable(gl::BLEND); gl::Enable(gl::DEPTH_TEST); gl::Enable(gl::CULL_FACE); gl::DepthMask(gl::TRUE_);
}

void Studio::finish(float glow, const Vec4& lens) {
    if (!on_) return; on_ = false; gl::screenTarget = gl::windowTarget;
    gl::BindFramebuffer(gl::READ_FRAMEBUFFER, many_); gl::BindFramebuffer(gl::DRAW_FRAMEBUFFER, one_); gl::BlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, gl::COLOR_BUFFER_BIT, gl::NEAREST);
    gl::Disable(gl::DEPTH_TEST); gl::Disable(gl::CULL_FACE); gl::Disable(gl::BLEND);
    // Down through five sizes, each softer, then back up adding them together.
    spread_.bind(); spread_.set("uPicture", 0);
    for (int i = 0; i < 5; ++i) { gl::BindFramebuffer(gl::FRAMEBUFFER, glow_[i].fbo); gl::Viewport(0, 0, glow_[i].w, glow_[i].h); hand(0, i ? glow_[i - 1].texture : colour_); spread_.set("uTexel", Vec2{1.0f / float(i ? glow_[i - 1].w : w_), 1.0f / float(i ? glow_[i - 1].h : h_)}); spread_.set("uFirst", i ? 0.0f : 1.0f); full(spread_); }
    gl::Enable(gl::BLEND); gl::BlendFunc(gl::ONE, gl::ONE); spread_.set("uFirst", 0.0f);
    for (int i = 3; i >= 0; --i) { gl::BindFramebuffer(gl::FRAMEBUFFER, glow_[i].fbo); gl::Viewport(0, 0, glow_[i].w, glow_[i].h); hand(0, glow_[i + 1].texture); spread_.set("uTexel", Vec2{0.5f / float(glow_[i + 1].w), 0.5f / float(glow_[i + 1].h)}); full(spread_); }
    gl::Disable(gl::BLEND); gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget); gl::Viewport(0, 0, w_, h_);
    final_.bind(); hand(0, colour_); hand(1, glow_[0].texture); final_.set("uPicture", 0); final_.set("uGlow", 1); final_.set("uAmount", glow); hand(2, depth_); final_.set("uDepth", 2); final_.set("uLens", lens); final_.set("uTexel", Vec2{1.0f / float(w_), 1.0f / float(h_)}); full(final_);
    gl::Enable(gl::DEPTH_TEST); gl::Enable(gl::CULL_FACE); gl::Clear(gl::DEPTH_BUFFER_BIT);
}

bool Turf::build(std::string& error) { gl::GenVertexArrays(1, &vao_); return shader.build("turf", shaders::kTurfVS, shaders::kVertexColorLitFS, error); }

void Turf::map(int width, int depth, const float* heights, const uint32_t* tiles) {
    const auto fill = [](uint32_t& id, gl::GLenum format, int w, int d, gl::GLenum layout, gl::GLenum type, const void* data) {
        texture(id, format, w, d, layout, type, gl::NEAREST); gl::BindTexture(gl::TEXTURE_2D, id); gl::TexSubImage2D(gl::TEXTURE_2D, 0, 0, 0, w, d, layout, type, data);
    };
    w_ = width; d_ = depth; fill(heights_, gl::R32F, w_ + 1, d_ + 1, gl::RED, gl::FLOAT, heights); fill(tiles_, gl::RGBA8, w_, d_, gl::RGBA, gl::UNSIGNED_BYTE, tiles);
}

void Turf::draw(const Vec3& centre, float radius, int blades, float time, const Vec3& wind, const Mat4& viewProjection) const {
    if (!heights_ || blades <= 0) return;
    hand(11, heights_); hand(12, tiles_); shader.set("uHeights", 11); shader.set("uTiles", 12); shader.set("uCentre", Vec2{centre.x, centre.z}); shader.set("uRadius", radius); shader.set("uAcross", blades); shader.set("uTime", time); shader.set("uWind", Vec2{wind.x, wind.z}); shader.set("uViewProjection", viewProjection); shader.set("uSize", Vec2{float(w_), float(d_)});
    gl::Disable(gl::CULL_FACE); gl::BindVertexArray(vao_); gl::DrawArrays(gl::TRIANGLES, 0, gl::GLsizei(blades) * blades * 9); gl::BindVertexArray(0); gl::Enable(gl::CULL_FACE);
}

} // namespace cityscape
