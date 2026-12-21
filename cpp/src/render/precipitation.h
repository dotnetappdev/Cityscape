#pragma once

#include "render/camera.h"
#include "render/mesh.h"
#include "world/weather.h"

#include <vector>

namespace cityscape {

// Rain and snow around the camera.
//
// There is no point simulating weather over the whole map: only what is near
// enough to see matters. A fixed pool of drops is kept in a box that follows
// the camera, and each one wraps back to the top of the box when it falls out
// of the bottom, so the same few thousand quads cover any view.
class Precipitation {
public:
    void update(const Camera& camera, const WeatherState& weather, float dt);

    bool  active() const { return !mesh_.empty(); }
    void  draw() const { mesh_.draw(); }
    // Rain is drawn more transparent than snow.
    float opacity() const { return opacity_; }

private:
    struct Drop {
        Vec3  position;
        float fall  = 1.0f;
        float drift = 0.0f;
    };

    void reseed(const Vec3& centre, size_t count);

    std::vector<Drop> drops_;
    MeshBuilder       builder_;
    Mesh              mesh_;
    Vec3              centre_{};
    float             radius_  = 18.0f;
    float             height_  = 14.0f;
    float             opacity_ = 0.0f;
    bool              seeded_  = false;
};

}  // namespace cityscape
