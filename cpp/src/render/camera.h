// ---------------------------------------------------------------------------
//  Orbiting city camera.
//
//  Keeps a focus point on the ground and orbits around it, the way city
//  builders expect: drag to pan, wheel to zoom, and a tilt that flattens as
//  you pull back so the skyline stays readable from high up.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"

namespace cityscape {

class Camera {
public:
    void setViewport(int width, int height) {
        width_  = width  > 0 ? width  : 1;
        height_ = height > 0 ? height : 1;
    }

    void setFocus(const Vec3& focus) { focus_ = focus; }
    void setDistance(float d)        { distance_ = clampf(d, minDistance_, maxDistance_); }
    void setYaw(float degrees)       { yaw_ = degrees; }
    void setPitch(float degrees)     { pitch_ = clampf(degrees, 8.0f, 85.0f); }
    void setDistanceLimits(float lo, float hi) { minDistance_ = lo; maxDistance_ = hi; }

    const Vec3& focus()  const { return focus_; }
    float distance()     const { return distance_; }
    float yaw()          const { return yaw_; }
    float pitch()        const { return pitch_; }
    float aspect()       const { return float(width_) / float(height_); }

    void orbit(float yawDelta, float pitchDelta) {
        yaw_ = repeatf(yaw_ + yawDelta, 360.0f);
        setPitch(pitch_ + pitchDelta);
    }

    void zoom(float notches) {
        // Multiplicative so zooming feels the same at every scale.
        // Coming in also drops the view from a plan towards the street, which
        // is what keeps the city from looking like a board game.
        const float before = pitchAt(distance_);
        setDistance(distance_ * std::pow(0.88f, notches));
        setPitch(pitch_ + pitchAt(distance_) - before);
    }

    static float pitchAt(float distance) {
        const float t = clampf(std::log(distance / 6.0f) / std::log(180.0f / 6.0f), 0.0f, 1.0f);
        return lerpf(12.0f, 54.0f, t);
    }

    // Pans across the ground in the direction the camera is facing, scaled by
    // distance so the city moves the same amount on screen at any zoom.
    void pan(float right, float forward) {
        const float yawRad = yaw_ * kDeg2Rad;
        const Vec3 fwd{-std::sin(yawRad), 0.0f, -std::cos(yawRad)};
        const Vec3 rgt{ std::cos(yawRad), 0.0f, -std::sin(yawRad)};
        const float scale = distance_ * 0.0016f;
        focus_ += (rgt * right + fwd * forward) * scale;
    }

    void clampFocus(float minX, float maxX, float minZ, float maxZ) {
        focus_.x = clampf(focus_.x, minX, maxX);
        focus_.z = clampf(focus_.z, minZ, maxZ);
    }

    Vec3 eye() const {
        const float yawRad   = yaw_ * kDeg2Rad;
        const float pitchRad = pitch_ * kDeg2Rad;
        const float horizontal = std::cos(pitchRad) * distance_;
        return {
            focus_.x + std::sin(yawRad) * horizontal,
            focus_.y + std::sin(pitchRad) * distance_,
            focus_.z + std::cos(yawRad) * horizontal,
        };
    }

    Mat4 view() const { return Mat4::lookAt(eye(), focus_, Vec3{0.0f, 1.0f, 0.0f}); }

    Mat4 projection() const {
        // The far plane follows the zoom so precision stays usable close in
        // without clipping the horizon when pulled right out.
        const float farZ = std::max(600.0f, distance_ * 6.0f);
        return Mat4::perspective(fovY_ * kDeg2Rad, aspect(), 0.5f, farZ);
    }

    Mat4 viewProjection() const { return projection() * view(); }

private:
    Vec3  focus_{0.0f, 0.0f, 0.0f};
    float distance_    = 90.0f;
    float yaw_         = 35.0f;
    float pitch_       = 38.0f;
    float fovY_        = 52.0f;
    float minDistance_ = 12.0f;
    float maxDistance_ = 420.0f;
    int   width_       = 1600;
    int   height_      = 900;
};

} // namespace cityscape
