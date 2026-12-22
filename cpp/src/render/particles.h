// ---------------------------------------------------------------------------
//  Fire, smoke, spray and flashing lights: soft sprites that face the camera.
//
//  Nothing is remembered from frame to frame. Where each puff is follows from
//  the clock, so a hundred of them cost a hundred quads and no bookkeeping.
// ---------------------------------------------------------------------------
#pragma once

#include "render/camera.h"
#include "render/mesh.h"

#include <vector>

namespace cityscape {

class Particles {
public:
    void begin(const Camera& camera, float time);
    // `glow` 1 adds light, 0 covers what is behind it, as smoke does.
    void sprite(const Vec3& at, float size, const Color& colour, float glow, float seed);
    void smoke(const Vec3& from, float amount, float rise, float dark, int seed);
    void fire(const Vec3& centre, float width, float depth, float height, float strength, int seed);
    void spray(const Vec3& from, const Vec3& to, int seed);
    void draw();
    bool empty() const { return vertices_.empty(); }

private:
    Vec3 right_{}, up_{};
    float time_ = 0.0f;
    std::vector<Vertex>   vertices_;
    std::vector<uint32_t> indices_;
    Mesh mesh_;
};

} // namespace cityscape
