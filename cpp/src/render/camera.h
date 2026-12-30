// ---------------------------------------------------------------------------
//  Orbiting city camera.
//
//  Keeps a focus point on the ground and orbits around it, the way city
//  builders expect: drag to pan, wheel to zoom, and a tilt that flattens as
//  you pull back so the skyline stays readable from high up.
// ---------------------------------------------------------------------------
#pragma once

#include "math/bend.h"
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
        focus_ = bend::from(bend::to(focus_) + (rgt * right + fwd * forward) * scale);
    }

    void clampFocus(float minX, float maxX, float minZ, float maxZ) {
        focus_.x = clampf(focus_.x, minX, maxX);
        focus_.z = clampf(focus_.z, minZ, maxZ);
    }

    // Sitting on something that moves: the view is whatever it is.
    void ride(const Vec3& eye, const Vec3& forward, const Vec3& up) { riding_ = true; rideEye_ = eye; rideForward_ = forward; rideUp_ = up; }
    void stepOff() { riding_ = false; }
    bool riding() const { return riding_; }
    void setLens(float degrees) { fovY_ = clampf(degrees, 12.0f, 70.0f); }
    float lens() const { return fovY_; }

    // Where the eye is on the grid, and where it is in the world as drawn.
    Vec3 eye() const { return riding_ ? rideEye_ : bend::from(drawnEye()); }
    Vec3 drawnEye() const {
        if (riding_) return bend::to(rideEye_);
        const Vec3 focus = bend::to(focus_);
        const float yawRad   = yaw_ * kDeg2Rad;
        const float pitchRad = pitch_ * kDeg2Rad;
        const float horizontal = std::cos(pitchRad) * distance_;
        return {
            focus.x + std::sin(yawRad) * horizontal,
            focus.y + std::sin(pitchRad) * distance_,
            focus.z + std::cos(yawRad) * horizontal,
        };
    }

    // How much of the downward look is done by shifting the lens instead of
    // tilting the camera. A tilted wide lens makes upright walls lean outwards
    // near the edges of the screen; a shifted one keeps them upright, which is
    // how buildings are photographed. Fades out towards a straight-down plan.
    float lensShift() const {
        if (riding_) return 0.0f;
        const float fade = clampf((85.0f - pitch_) / 30.0f, 0.0f, 1.0f);
        return std::min(pitch_ * 0.9f, 34.0f) * fade;
    }

    Mat4 view() const {
        if (riding_) return Mat4::lookAt(drawnEye(), drawnEye() + bend::turn(rideEye_, rideForward_), bend::on ? bend::turn(rideEye_, rideUp_) : rideUp_);
        const float yawRad = yaw_ * kDeg2Rad;
        const float tilt   = (pitch_ - lensShift()) * kDeg2Rad;
        const Vec3 forward{-std::sin(yawRad) * std::cos(tilt), -std::sin(tilt), -std::cos(yawRad) * std::cos(tilt)};
        return Mat4::lookAt(drawnEye(), drawnEye() + forward, Vec3{0.0f, 1.0f, 0.0f});
    }

    Mat4 projection() const {
        // The far plane follows the zoom so precision stays usable close in
        // without clipping the horizon when pulled right out.
        const float farZ = farPlane();
        Mat4 p = Mat4::perspective((riding_ ? 66.0f : fovY_) * kDeg2Rad, aspect(), nearPlane(), farZ);
        // Keep the focus centred, and the same size, under the shifted lens.
        const float shift = lensShift() * kDeg2Rad;
        p.m[0] *= std::cos(shift);
        p.m[5] *= std::cos(shift);
        p.m[9]  = -p.m[5] * std::tan(shift);
        return p;
    }

    float nearPlane() const { return riding_ ? 0.03f : distance_ < 1.5f ? 0.05f : distance_ < 9.0f ? 0.2f : 0.5f; }
    float farPlane() const { return std::max(1600.0f, distance_ * 8.0f); }
    Mat4 viewProjection() const { return projection() * view(); }

private:
    bool  riding_ = false;
    Vec3  rideEye_{}, rideForward_{0, 0, 1}, rideUp_{0, 1, 0};
    Vec3  focus_{0.0f, 0.0f, 0.0f};
    float distance_    = 90.0f;
    float yaw_         = 35.0f;
    float pitch_       = 38.0f;
    float fovY_        = 42.0f;
    float minDistance_ = 12.0f;
    float maxDistance_ = 420.0f;
    int   width_       = 1600;
    int   height_      = 900;
};

} // namespace cityscape
