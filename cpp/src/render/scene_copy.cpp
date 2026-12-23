#include "render/scene_copy.h"

#include <algorithm>

namespace cityscape {

bool SceneCopy::begin(int width, int height, float size) {
    if (failed_) return false;
    const int w = std::max(16, int(float(width) * size)), h = std::max(16, int(float(height) * size));
    if (w != width_ || h != height_) {
        if (fbo_ == 0) {
            gl::GenFramebuffers(1, &fbo_);
            gl::GenTextures(1, &colour_);
            gl::GenTextures(1, &depth_);
        }
        width_ = w; height_ = h;
        auto prepare = [](uint32_t texture, gl::GLenum filter) {
            gl::BindTexture(gl::TEXTURE_2D, texture);
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::GLint(filter));
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::GLint(filter));
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, gl::GLint(gl::CLAMP_TO_EDGE));
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, gl::GLint(gl::CLAMP_TO_EDGE));
        };
        gl::ActiveTexture(gl::TEXTURE0);
        prepare(colour_, gl::LINEAR);
        gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(gl::RGBA8), w, h, 0, gl::RGBA, gl::UNSIGNED_BYTE, nullptr);
        prepare(depth_, gl::NEAREST);
        gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(gl::DEPTH_COMPONENT24), w, h, 0, gl::DEPTH_COMPONENT, gl::FLOAT, nullptr);
        gl::BindFramebuffer(gl::FRAMEBUFFER, fbo_);
        gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, colour_, 0);
        gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, depth_, 0);
        if (gl::CheckFramebufferStatus(gl::FRAMEBUFFER) != gl::FRAMEBUFFER_COMPLETE) {
            failed_ = true;
            gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget);
            return false;
        }
    }
    gl::BindFramebuffer(gl::FRAMEBUFFER, fbo_);
    gl::Viewport(0, 0, width_, height_);
    gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);
    return true;
}

void SceneCopy::end(int width, int height) {
    gl::BindFramebuffer(gl::FRAMEBUFFER, gl::screenTarget);
    gl::Viewport(0, 0, width, height);
}

void SceneCopy::apply(const Shader& shader) const {
    shader.set("uHasScene", fbo_ != 0 && !failed_ ? 1.0f : 0.0f);
    shader.set("uScene", 4);
    shader.set("uSceneDepth", 5);
    if (fbo_ == 0 || failed_) return;
    gl::ActiveTexture(gl::TEXTURE0 + 4);
    gl::BindTexture(gl::TEXTURE_2D, colour_);
    gl::ActiveTexture(gl::TEXTURE0 + 5);
    gl::BindTexture(gl::TEXTURE_2D, depth_);
    gl::ActiveTexture(gl::TEXTURE0);
}

} // namespace cityscape
