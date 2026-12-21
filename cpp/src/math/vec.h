// ---------------------------------------------------------------------------
//  Small vector / matrix types.
//
//  Hand-rolled rather than pulled from a library: the engine only needs a
//  modest set of operations and keeping them here means the project builds
//  with nothing but a compiler and SDL2.
// ---------------------------------------------------------------------------
#pragma once

#include <cmath>
#include <algorithm>

namespace cityscape {

constexpr float kPi      = 3.14159265358979323846f;
constexpr float kTwoPi   = kPi * 2.0f;
constexpr float kHalfPi  = kPi * 0.5f;
constexpr float kDeg2Rad = kPi / 180.0f;
constexpr float kRad2Deg = 180.0f / kPi;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float e0, float e1, float x) {
    const float t = saturate((x - e0) / (e1 - e0 + 1e-20f));
    return t * t * (3.0f - 2.0f * t);
}
// Maps x from one range to another and clamps to the destination.
inline float remapf(float x, float inMin, float inMax, float outMin, float outMax) {
    const float t = saturate((x - inMin) / (inMax - inMin + 1e-20f));
    return outMin + (outMax - outMin) * t;
}
inline float repeatf(float t, float length) {
    return clampf(t - std::floor(t / length) * length, 0.0f, length);
}

// --- Vec2 -----------------------------------------------------------------
struct Vec2 {
    float x = 0.0f, y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}
    explicit constexpr Vec2(float s) : x(s), y(s) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s)       const { return {x * s, y * s}; }
    Vec2 operator/(float s)       const { return {x / s, y / s}; }
    Vec2 operator*(const Vec2& o) const { return {x * o.x, y * o.y}; }
    Vec2 operator-()              const { return {-x, -y}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s)       { x *= s;  y *= s;  return *this; }

    float length()        const { return std::sqrt(x * x + y * y); }
    float lengthSquared() const { return x * x + y * y; }
    Vec2  normalised()    const { const float l = length(); return l > 1e-20f ? *this / l : Vec2{}; }
};

inline float dot(const Vec2& a, const Vec2& b)   { return a.x * b.x + a.y * b.y; }
inline float cross(const Vec2& a, const Vec2& b) { return a.x * b.y - a.y * b.x; }
inline Vec2  lerp(const Vec2& a, const Vec2& b, float t) {
    return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t)};
}
inline float distance(const Vec2& a, const Vec2& b) { return (a - b).length(); }

// --- Vec3 -----------------------------------------------------------------
struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    explicit constexpr Vec3(float s) : x(s), y(s), z(s) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s)       const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s)       const { return {x / s, y / s, z / s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator-()              const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s)       { x *= s;  y *= s;  z *= s;  return *this; }

    float length()        const { return std::sqrt(x * x + y * y + z * z); }
    float lengthSquared() const { return x * x + y * y + z * z; }
    Vec3  normalised()    const { const float l = length(); return l > 1e-20f ? *this / l : Vec3{}; }
    Vec2  xz()            const { return {x, z}; }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) {
    return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t)};
}
inline float distance(const Vec3& a, const Vec3& b) { return (a - b).length(); }
inline Vec3 minv(const Vec3& a, const Vec3& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
inline Vec3 maxv(const Vec3& a, const Vec3& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}

// --- Vec4 -----------------------------------------------------------------
struct Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;

    constexpr Vec4() = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}

    Vec4 operator+(const Vec4& o) const { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    Vec4 operator-(const Vec4& o) const { return {x - o.x, y - o.y, z - o.z, w - o.w}; }
    Vec4 operator*(float s)       const { return {x * s, y * s, z * s, w * s}; }
    Vec3 xyz()                    const { return {x, y, z}; }
};

inline Vec4 lerp(const Vec4& a, const Vec4& b, float t) {
    return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t), lerpf(a.w, b.w, t)};
}

// --- Mat4 -----------------------------------------------------------------
// Column-major, matching what OpenGL expects, so m[column * 4 + row].
struct Mat4 {
    float m[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

    static Mat4 identity() { return Mat4{}; }

    static Mat4 translation(const Vec3& t) {
        Mat4 r;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }

    static Mat4 scaling(const Vec3& s) {
        Mat4 r;
        r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z;
        return r;
    }

    static Mat4 rotationX(float radians) {
        Mat4 r; const float c = std::cos(radians), s = std::sin(radians);
        r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c;
        return r;
    }
    static Mat4 rotationY(float radians) {
        Mat4 r; const float c = std::cos(radians), s = std::sin(radians);
        r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
        return r;
    }
    static Mat4 rotationZ(float radians) {
        Mat4 r; const float c = std::cos(radians), s = std::sin(radians);
        r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c;
        return r;
    }

    static Mat4 perspective(float fovYRadians, float aspect, float nearZ, float farZ) {
        Mat4 r{};
        const float f = 1.0f / std::tan(fovYRadians * 0.5f);
        for (float& v : r.m) v = 0.0f;
        r.m[0]  = f / aspect;
        r.m[5]  = f;
        r.m[10] = (farZ + nearZ) / (nearZ - farZ);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
        return r;
    }

    static Mat4 orthographic(float left, float right, float bottom, float top,
                             float nearZ, float farZ) {
        Mat4 r{};
        for (float& v : r.m) v = 0.0f;
        r.m[0]  =  2.0f / (right - left);
        r.m[5]  =  2.0f / (top - bottom);
        r.m[10] = -2.0f / (farZ - nearZ);
        r.m[12] = -(right + left) / (right - left);
        r.m[13] = -(top + bottom) / (top - bottom);
        r.m[14] = -(farZ + nearZ) / (farZ - nearZ);
        r.m[15] =  1.0f;
        return r;
    }

    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        const Vec3 f = (target - eye).normalised();
        Vec3 s = cross(f, up);
        // Guard against a camera looking straight down the up axis, which
        // would otherwise collapse the basis and blank the screen.
        if (s.lengthSquared() < 1e-12f) s = cross(f, Vec3{0.0f, 0.0f, 1.0f});
        s = s.normalised();
        const Vec3 u = cross(s, f);

        Mat4 r;
        r.m[0] = s.x; r.m[4] = s.y; r.m[8]  = s.z;  r.m[12] = -dot(s, eye);
        r.m[1] = u.x; r.m[5] = u.y; r.m[9]  = u.z;  r.m[13] = -dot(u, eye);
        r.m[2] =-f.x; r.m[6] =-f.y; r.m[10] =-f.z;  r.m[14] =  dot(f, eye);
        r.m[3] = 0.0f;r.m[7] = 0.0f;r.m[11] = 0.0f; r.m[15] =  1.0f;
        return r;
    }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r{};
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) sum += m[k * 4 + row] * o.m[c * 4 + k];
                r.m[c * 4 + row] = sum;
            }
        return r;
    }

    Vec4 operator*(const Vec4& v) const {
        return {
            m[0] * v.x + m[4] * v.y + m[8]  * v.z + m[12] * v.w,
            m[1] * v.x + m[5] * v.y + m[9]  * v.z + m[13] * v.w,
            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
            m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w,
        };
    }

    // Transforms a position (w = 1), discarding the perspective divide.
    Vec3 transformPoint(const Vec3& p) const { return (*this * Vec4(p, 1.0f)).xyz(); }
    // Transforms a direction (w = 0), so translation is ignored.
    Vec3 transformDirection(const Vec3& d) const { return (*this * Vec4(d, 0.0f)).xyz(); }

    Mat4 transposed() const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) r.m[row * 4 + c] = m[c * 4 + row];
        return r;
    }

    // General inverse. Used for the camera and for normal matrices, neither of
    // which is per-vertex, so clarity beats micro-optimisation here.
    Mat4 inverted() const;
};

} // namespace cityscape
