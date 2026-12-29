#include "render/shadow_map.h"

#include <cmath>

namespace cityscape {

ShadowMap::~ShadowMap() { destroy(); }

bool ShadowMap::create(int resolution) {
    destroy();
    resolution_ = resolution;

    gl::GenTextures(1, &texture_);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(gl::DEPTH_COMPONENT24), resolution, resolution, 0,
                   gl::DEPTH_COMPONENT, gl::FLOAT, nullptr);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::GLint(gl::LINEAR));
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::GLint(gl::LINEAR));
    // Clamped rather than bordered: there is no TexParameterfv in the loader,
    // so the shader treats anything outside the map as lit instead.
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, gl::GLint(gl::CLAMP_TO_EDGE));
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, gl::GLint(gl::CLAMP_TO_EDGE));

    gl::GenFramebuffers(1, &fbo_);
    gl::BindFramebuffer(gl::FRAMEBUFFER, fbo_);
    gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, texture_, 0);
    // Depth only. Without this a core-profile framebuffer with no colour
    // attachment is incomplete.
    gl::DrawBuffer(gl::NONE_);
    gl::ReadBuffer(gl::NONE_);

    const gl::GLenum status = gl::CheckFramebufferStatus(gl::FRAMEBUFFER);
    gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget);

    if (status != gl::FRAMEBUFFER_COMPLETE) {
        destroy();
        return false;
    }
    return true;
}

void ShadowMap::destroy() {
    if (fbo_ != 0)     { gl::DeleteFramebuffers(1, &fbo_); fbo_ = 0; }
    if (texture_ != 0) { gl::DeleteTextures(1, &texture_); texture_ = 0; }
    resolution_ = 0;
}

void ShadowMap::fit(const Vec3& centre, float radius, const Vec3& sunDirection) {
    const Vec3 dir = sunDirection.normalised();
    const bool room = radius < 3.0f;            // a room needs nothing like the depth that a town does
    const float span = room ? radius : std::max(radius, 4.0f);

    // Stand the light far enough back that nothing between it and the box is
    // clipped away: a tower behind the camera still has to cast into view.
    const float back = room ? 4.0f : span * 2.4f + 40.0f;
    const Vec3 eye = centre + dir * back;

    // Any up vector will do except one parallel to the light.
    const Vec3 up = std::fabs(dir.y) > 0.95f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};

    const Mat4 view = Mat4::lookAt(eye, centre, up);
    const Mat4 proj = Mat4::orthographic(-span, span, -span, span, 1.0f, back + span * 2.4f);
    lightViewProjection_ = proj * view; width_ = span * 2.0f;
    // Move it a whole number of texels at a time, or the edges crawl as the camera moves.
    const Vec3 o = lightViewProjection_.transformPoint({0.0f, 0.0f, 0.0f}); const float half = float(resolution_) * 0.5f;
    lightViewProjection_ = Mat4::translation({(std::round(o.x * half) - o.x * half) / half, (std::round(o.y * half) - o.y * half) / half, 0.0f}) * lightViewProjection_;
    depthRange_ = back + span * 2.4f - 1.0f;
}

void ShadowMap::beginDepthPass(bool cullFront) {
    gl::BindFramebuffer(gl::FRAMEBUFFER, fbo_);
    gl::Viewport(0, 0, resolution_, resolution_);
    gl::Clear(gl::DEPTH_BUFFER_BIT);
    // Only back faces write depth. The near surface of a wall is then never
    // the one compared against itself, which removes almost all the acne
    // without needing a large bias that would detach shadows from their feet.
    gl::Enable(gl::CULL_FACE);
    gl::CullFace(cullFront ? gl::FRONT : gl::BACK);
}

void ShadowMap::endDepthPass(int viewportWidth, int viewportHeight) {
    gl::CullFace(gl::BACK);
    gl::BindFramebuffer(gl::FRAMEBUFFER, gl::screenTarget);
    gl::Viewport(0, 0, viewportWidth, viewportHeight);
}

void ShadowMap::bindTexture(gl::GLenum unit) const {
    gl::ActiveTexture(unit);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::ActiveTexture(gl::TEXTURE0);
}

}  // namespace cityscape
