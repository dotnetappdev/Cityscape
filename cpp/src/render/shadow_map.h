#pragma once

#include "math/vec.h"
#include "platform/gl.h"

namespace cityscape {

// A single directional shadow map.
//
// The city is lit by one sun, so one depth buffer rendered from the sun's
// direction is all that is needed. The map does not cover the whole world:
// it is fitted to a box around whatever the camera is looking at, which keeps
// the resolution where it can be seen. Everything outside that box is treated
// as lit, which is correct for the far distance under fog.
class ShadowMap {
public:
    ShadowMap() = default;
    ~ShadowMap();

    ShadowMap(const ShadowMap&)            = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Allocates the depth texture and its framebuffer. Returns false if the
    // driver will not give us one, in which case the caller carries on
    // without shadows rather than failing to start.
    bool create(int resolution = 2048);
    void destroy();

    bool valid() const { return fbo_ != 0; }
    int  resolution() const { return resolution_; }
    float depthRange() const { return depthRange_; }   // world units over 0..1
    float width() const { return width_; }          // across, in the world

    // Points the light at a box of the given radius around `centre`, looking
    // along `sunDirection` (which points from the ground towards the sun).
    void fit(const Vec3& centre, float radius, const Vec3& sunDirection);

    // Binds the framebuffer and clears it. Draw the scene after this with a
    // depth-only shader, then call endDepthPass().
    // `cullFront` keeps acne off a shadow map; a height map wants top faces.
    void beginDepthPass(bool cullFront = true);
    void endDepthPass(int viewportWidth, int viewportHeight);

    void bindTexture(gl::GLenum unit) const;

    const Mat4& lightViewProjection() const { return lightViewProjection_; }

private:
    gl::GLuint fbo_        = 0;
    gl::GLuint texture_    = 0;
    int    resolution_ = 0;
    float  depthRange_ = 1.0f;
    float width_ = 1.0f;
    Mat4   lightViewProjection_ = Mat4::identity();
};

}  // namespace cityscape
