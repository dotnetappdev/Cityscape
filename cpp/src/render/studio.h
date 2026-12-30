// ---------------------------------------------------------------------------
//  The picture before it reaches the window.
//
//  On a capable card the world is drawn into a buffer of its own, with more
//  range than a screen has and every edge sampled several times. Corners and
//  creases are then shaded from the depth of what was drawn, bright things spill
//  a little light, and the result goes to the window.
// ---------------------------------------------------------------------------
#pragma once

#include "platform/gl.h"
#include "render/camera.h"
#include "render/shader.h"

#include <string>

namespace cityscape {

class Studio {
public:
    bool build(std::string& error);
    // Directs drawing here. False if the card will not do it, and then everything goes to the window as before.
    bool begin(int width, int height, int samples);
    // After the solid world, before anything see-through: shade the corners.
    void shade(const Camera& camera, const Vec3& sun, float sunny, int samples);
    // Glow, and out to the window.
    void finish(float glow, const Vec4& lens = {});
    static uint32_t target();           // what is being drawn to: this, or the window

private:
    struct Pass { uint32_t fbo = 0, texture = 0; int w = 0, h = 0; };
    bool make(Pass& p, int w, int h, gl::GLenum format, gl::GLenum type);
    void full(const Shader& s) const;
    Shader shade_, soften_, apply_, spread_, final_;
    uint32_t many_ = 0, manyColour_ = 0, manyDepth_ = 0, one_ = 0, colour_ = 0, depth_ = 0, vao_ = 0;
    int w_ = 0, h_ = 0, samples_ = 0; bool on_ = false, failed_ = false;
    Pass corner_, corner2_, glow_[5];
};

// Blades of grass round the camera, worked out by the card from a map of the ground.
class Turf {
public:
    bool build(std::string& error);
    // Heights at the corners, and for each tile its colour and how thickly it grows.
    void map(int width, int depth, const float* heights, const uint32_t* tiles);
    bool ready() const { return heights_ != 0; }
    void draw(const Vec3& centre, float radius, int blades, float time, const Vec3& wind, const Mat4& viewProjection) const;
    Shader shader;
private:
    uint32_t heights_ = 0, tiles_ = 0, vao_ = 0; int w_ = 0, d_ = 0;
};

} // namespace cityscape
