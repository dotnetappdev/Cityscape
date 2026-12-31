#include "render/light_map.h"
#include "render/quality.h"
#include "platform/gl.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

void LightMap::rebuild(const WorldGrid& grid, const RoadNetwork& roads,
                       const BuildingRegistry& buildings, const UtilityNetworks& power) {
    const int w = grid.width() * kPerTile, d = grid.depth() * kPerTile;
    const bool fresh = texture_ == 0 || w != width_ || d != depth_;
    width_ = w; depth_ = d; lit_ = 0;
    pixels_.assign(size_t(w) * size_t(d) * 4, 0);
    auto px = [&](int x, int z) { return &pixels_[(size_t(z) * size_t(w) + size_t(x)) * 4]; };

    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            const float h = grid.sampleHeight((float(x) + 0.5f) / kPerTile, (float(z) + 0.5f) / kPerTile);
            px(x, z)[3] = uint8_t(std::clamp((h + 6.0f) / 40.0f * 255.0f + 0.5f, 0.0f, 255.0f));
        }

    const float share = power.powerBalance();
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            // In a shortfall some streets go out along with the buildings.
            if (!roads.hasRoad(c) || !power.streetLit(c, share)) continue;
            for (int j = 0; j < kPerTile; ++j)
                for (int i = 0; i < kPerTile; ++i) px(x * kPerTile + i, z * kPerTile + j)[0] = 255;

            Vec3 at; float facing;
            if (!roads.lampAt(c, at, facing)) continue;
            ++lit_;
            const float cx = at.x * kPerTile, cz = at.z * kPerTile;
            constexpr float kReach = 2.3f * kPerTile;
            for (int pz = int(cz - kReach); pz <= int(cz + kReach); ++pz)
                for (int qx = int(cx - kReach); qx <= int(cx + kReach); ++qx) {
                    if (qx < 0 || pz < 0 || qx >= w || pz >= d) continue;
                    const float dx = (float(qx) + 0.5f - cx) / kReach, dz = (float(pz) + 0.5f - cz) / kReach;
                    const float r2 = dx * dx + dz * dz;
                    if (r2 >= 1.0f) continue;
                    const float fall = (1.0f - r2) * (1.0f - r2);
                    uint8_t& g = px(qx, pz)[1];
                    g = uint8_t(std::min(255.0f, float(g) + fall * 225.0f));
                }
        }

    // Buildings last, and a pixel over their edge, so a wall flush with its
    // plot does not read the pavement's supply instead of its own.
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const bool on = b.hasPower && (b.occupants > 0 || b.staffedJobs > 0 || b.def->residents + b.def->jobs == 0);
        const bool work = b.def->residents == 0;
        const int x0 = b.origin.x * kPerTile - 1, x1 = (b.origin.x + b.sizeX()) * kPerTile + 1;
        const int z0 = b.origin.z * kPerTile - 1, z1 = (b.origin.z + b.sizeZ()) * kPerTile + 1;
        for (int z = std::max(0, z0); z < std::min(d, z1); ++z)
            for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
                uint8_t* p = px(x, z);
                const bool edge = x == x0 || x == x1 - 1 || z == z0 || z == z1 - 1;
                if (edge && buildings.at({x / kPerTile, z / kPerTile})) continue;
                p[0] = on ? 255 : 0;
                p[2] = work ? 255 : 0; if (b.def->id == "mini_golf") p[3] = uint8_t(std::clamp((b.worldCentre.y + 6.0f) / 40.0f * 255.0f + 0.5f, 0.0f, 255.0f));      // it stands up on a wall
            }
        if (const float flood = floodlit && b.hasPower ? floodlit(b) : 0.0f; flood > 0.0f)
            for (int z = std::max(0, z0 - 3); z < std::min(d, z1 + 3); ++z)
                for (int x = std::max(0, x0 - 3); x < std::min(w, x1 + 3); ++x) {
                    const int out = std::max({x0 - x, x - x1 + 1, z0 - z, z - z1 + 1, 0}); float here = flood * (1.0f - float(out) / 5.0f);
                    // Brightest under the lamps themselves, where a venue says where those are.
                    if (pools) { const float a = float(b.rotation) * kPi * 0.5f, wx = (float(x) + 0.5f) / kPerTile - b.worldCentre.x, wz = (float(z) + 0.5f) / kPerTile - b.worldCentre.z; here *= pools(b, wx * std::cos(a) - wz * std::sin(a), wx * std::sin(a) + wz * std::cos(a)); }
                    uint8_t* p = px(x, z); p[1] = std::max(p[1], uint8_t(std::clamp(here, 0.0f, 1.0f) * 255.0f)); if (out == 0 && p[0] == 255) p[0] = 165;      // still counts as having power, and says the light is white
                }
    }

    if (texture_ == 0) gl::GenTextures(1, &texture_);
    gl::ActiveTexture(gl::TEXTURE0 + 3);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
    if (fresh) {
        gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(gl::RGBA8), w, d, 0, gl::RGBA, gl::UNSIGNED_BYTE, pixels_.data());
        for (auto [name, v] : {std::pair{gl::TEXTURE_MIN_FILTER, gl::LINEAR}, {gl::TEXTURE_MAG_FILTER, gl::LINEAR},
                               {gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE}, {gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE}})
            gl::TexParameteri(gl::TEXTURE_2D, name, gl::GLint(v));
    } else {
        gl::TexSubImage2D(gl::TEXTURE_2D, 0, 0, 0, w, d, gl::RGBA, gl::UNSIGNED_BYTE, pixels_.data());
    }
    gl::ActiveTexture(gl::TEXTURE0);
}

void LightMap::apply(const Shader& shader, float homes, float work, float time) const {
    if (texture_ == 0) { applyNone(shader); return; }
    gl::ActiveTexture(gl::TEXTURE0 + 3);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::ActiveTexture(gl::TEXTURE0);
    shader.set("uLightMap", 3);
    shader.set("uLightScale", Vec2{float(kPerTile) / float(width_), float(kPerTile) / float(depth_)});
    shader.set("uWindowsLit", Vec2{homes, work}); shader.set("uRoomTime", time); shader.set("uRoomRays", gQuality.level <= 0 ? 1 : 4);
}

void LightMap::applyNone(const Shader& shader) {
    shader.set("uLightMap", 3);
    shader.set("uLightScale", Vec2{0.0f, 0.0f});
}

} // namespace cityscape
