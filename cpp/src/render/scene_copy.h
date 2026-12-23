// ---------------------------------------------------------------------------
//  A half-size picture of the solid world, with its depth, for the water to
//  look into: what it mirrors, and the bed seen through the shallows.
// ---------------------------------------------------------------------------
#pragma once

#include "platform/gl.h"
#include "render/shader.h"

namespace cityscape {

class SceneCopy {
public:
    // Matches the window; false if the driver will not give us the target.
    bool begin(int width, int height, float size = 0.5f);
    void end(int width, int height);
    void apply(const Shader& shader) const;
    bool valid() const { return fbo_ != 0; }

private:
    uint32_t fbo_ = 0, colour_ = 0, depth_ = 0;
    int width_ = 0, height_ = 0;
    bool failed_ = false;
};

} // namespace cityscape
