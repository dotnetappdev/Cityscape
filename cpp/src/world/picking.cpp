#include "world/picking.h"

#include <algorithm>
#include <cmath>

namespace cityscape::picking {

Hit pickTerrain(const Camera& camera, const WorldGrid& grid,
                int screenX, int screenY, int screenWidth, int screenHeight) {
    Hit hit;
    if (screenWidth <= 0 || screenHeight <= 0) return hit;

    // Screen pixel to normalised device coordinates. The Y axis flips: the
    // window counts down from the top, clip space counts up from the bottom.
    const float ndcX = (float(screenX) / float(screenWidth)) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (float(screenY) / float(screenHeight)) * 2.0f;

    const Mat4 inverse = camera.viewProjection().inverted();
    const Vec4 nearPoint = inverse * Vec4{ndcX, ndcY, -1.0f, 1.0f};
    const Vec4 farPoint  = inverse * Vec4{ndcX, ndcY,  1.0f, 1.0f};
    if (std::fabs(nearPoint.w) < 1e-9f || std::fabs(farPoint.w) < 1e-9f) return hit;

    const Vec3 origin = nearPoint.xyz() / nearPoint.w;
    const Vec3 target = farPoint.xyz() / farPoint.w;
    const Vec3 direction = (target - origin).normalised();

    // The ground is a heightmap rather than a plane, so march the ray and
    // stop at the first step that ends below the terrain, then bisect.
    constexpr float kStep = 0.6f;
    constexpr float kMaxDistance = 2200.0f;

    const auto high = [&](float x, float z) { const Vec3 on = bend::from({x, 0, z}); return grid.sampleHeight(on.x, on.z); };
    float travelled = 0.0f;
    Vec3 previous = origin;
    float previousGap = previous.y - high(previous.x, previous.z);

    while (travelled < kMaxDistance) {
        travelled += kStep;
        const Vec3 current = origin + direction * travelled;
        const float gap = current.y - high(current.x, current.z);

        if (previousGap > 0.0f && gap <= 0.0f) {
            // Bisect between the last point above and this one below, which
            // lands on the surface far more precisely than the step size.
            Vec3 lo = previous, hi = current;
            for (int i = 0; i < 18; ++i) {
                const Vec3 mid = (lo + hi) * 0.5f;
                if (mid.y - high(mid.x, mid.z) > 0.0f) lo = mid;
                else                                                hi = mid;
            }
            const Vec3 point = bend::from((lo + hi) * 0.5f);
            const Coord tile{int(std::floor(point.x)), int(std::floor(point.z))};
            if (!grid.inBounds(tile)) return hit;

            hit.valid = true;
            hit.tile  = tile;
            hit.point = point;
            return hit;
        }

        previous = current;
        previousGap = gap;
    }

    return hit;
}

} // namespace cityscape::picking
