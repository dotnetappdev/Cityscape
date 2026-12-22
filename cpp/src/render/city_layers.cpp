#include "render/city_layers.h"
#include "platform/gl.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

const char* CityLayers::name(CityLayer l) {
    static const char* names[] = {"Normal view", "Water pipes", "Sewers", "Power cables", "Police", "Fire cover", "Health",
                                  "Schools", "Parks and fun", "Land value", "Pollution", "Traffic", "Districts"};
    return names[int(l)];
}
const char* CityLayers::about(CityLayer l) {
    static const char* text[] = {"", "Blue pipes have water in them. Grey ones are dry.", "Green sewers drain to a works. Grey ones go nowhere.",
                                 "Yellow cables are live. Grey ones are dead.", "Where the police can get to.", "Where a fire engine can get to.",
                                 "How near a doctor is.", "How near a school is.", "How near there is something to do.",
                                 "What people would pay to live there.", "Smoke and dirt in the air.", "How busy each street is.", "Parts of the city with their own rules."};
    return text[int(l)];
}

void CityLayers::buildPipes(CityLayer layer, const WorldGrid& grid, const RoadNetwork& roads,
                            const BuildingRegistry& buildings, const UtilityNetworks& net) {
    mb_.clear();
    const bool water = layer == CityLayer::Water, sewer = layer == CityLayer::Sewage;
    const float down = water ? 0.55f : sewer ? 0.95f : 0.3f, r = water ? 0.075f : sewer ? 0.12f : 0.032f;
    const Color live = palette::hex(water ? "3FA9F5" : sewer ? "6FBF4A" : "FFD23F"), dead = palette::hex("7A7F86");
    auto served = [&](Coord c) { return water ? net.isWatered(c) : sewer ? net.isSewered(c) : net.isPowered(c); };

    // A run of pipe between two points, glowing if it is in use.
    auto run = [&](const Vec3& a, const Vec3& b, float radius, const Color& c) {
        const Vec3 d = b - a;
        const float len = d.length();
        if (len < 0.01f) return;
        mb_.pushMatrix();
        mb_.translate(a);
        mb_.rotateY(std::atan2(d.x, d.z) * kRad2Deg);
        mb_.rotateX(std::acos(clampf(d.y / len, -1.0f, 1.0f)) * kRad2Deg);
        mb_.addCylinder(Vec3{}, radius, radius, len, 8, c, false);
        mb_.popMatrix();
    };
    auto under = [&](float x, float z) { return Vec3{x, roads.surfaceYAt(x, z) - down, z}; };

    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            const Coord c{x, z};
            if (!roads.hasRoad(c)) continue;
            const Color k = (served(c) ? live : dead).withAlpha(served(c) ? 0.35f : 1.0f);
            const Vec3 mid = under(float(x) + 0.5f, float(z) + 0.5f);
            const uint8_t m = roads.maskAt(c);
            int ways = 0;
            for (int d = 0; d < 4; ++d) {
                if (!(m & (1u << d))) continue;
                ++ways;
                const Coord s = gridmath::kNeighbours4[size_t(d)];
                const Vec3 edge = under(float(x) + 0.5f + float(s.x) * 0.5f, float(z) + 0.5f + float(s.z) * 0.5f);
                run(mid, edge, r, k);
                if (!water && !sewer) run(mid + Vec3{0.06f, 0.05f, 0.06f}, edge + Vec3{0.06f, 0.05f, 0.06f}, r * 0.8f, k);
            }
            // A chamber wherever pipes join, with a manhole over the sewers.
            if (ways != 2 || (x + z) % 5 == 0) {
                mb_.addFacetedSphere(mid, {r * 1.7f, r * 1.7f, r * 1.7f}, 5, 10, k);
                if (sewer) run(mid, mid + Vec3{0.0f, down, 0.0f}, r * 0.55f, k);
            }
        }

    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const bool source = water ? b.def->waterProduced > 0.01f : sewer ? b.def->sewageCapacity > 0.01f : b.def->powerProduced > 0.01f || b.def->id == "power_substation";
        const bool needs  = water ? b.def->waterDemand > 0.01f : sewer ? b.def->sewageOutput > 0.01f : b.def->powerDemand > 0.01f;
        const bool has    = water ? b.hasWater : sewer ? b.hasSewage : b.hasPower;
        if (!source && !needs) continue;
        const Color k = source ? live.withAlpha(0.0f) : has ? live.withAlpha(0.35f) : palette::hex("E5484D").withAlpha(0.15f);
        const Vec3 foot = b.worldCentre + Vec3{0.0f, 0.05f, 0.0f};
        const Vec3 low{b.worldCentre.x, b.worldCentre.y - down, b.worldCentre.z};
        if (b.frontDoor.valid()) run(low, under(float(b.frontDoor.x) + 0.5f, float(b.frontDoor.z) + 0.5f), r * (source ? 1.3f : 0.5f), k);
        run(low, foot, r * (source ? 1.3f : 0.5f), k);
        // Works and pumps stand out; everything else is a small tap.
        if (source) mb_.addBox(foot + Vec3{0.0f, 0.12f, 0.0f}, {float(b.sizeX()) * 0.9f, 0.24f, float(b.sizeZ()) * 0.9f}, live.withAlpha(0.45f));
        else mb_.addBox(foot + Vec3{0.0f, 0.06f, 0.0f}, Vec3{has ? 0.2f : 0.42f}, k);
    }
    mb_.toMesh(pipes_, true);
}

void CityLayers::buildMap(CityLayer layer, const WorldGrid& grid, const RoadNetwork& roads, const CoverageFields& f, const Districts& districts) {
    coloured_ = layer == CityLayer::Districts;
    const int w = grid.width(), d = grid.depth();
    const bool fresh = texture_ == 0 || w != width_ || d != depth_;
    width_ = w; depth_ = d;
    pixels_.assign(size_t(w) * size_t(d) * 4, 0);
    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x) {
            const Coord c{x, z};
            float v = 0.0f, show = 1.0f;
            switch (layer) {
                case CityLayer::Police:    v = f.police(c) * 2.0f; break;
                case CityLayer::Fire:      v = f.fire(c) * 2.0f; break;
                case CityLayer::Health:    v = f.health(c) * 2.0f; break;
                case CityLayer::Schools:   v = f.education(c) * 2.0f; break;
                case CityLayer::Parks:     v = f.leisure(c) * 1.7f; break;
                case CityLayer::LandValue: v = f.landValue(c); break;
                case CityLayer::Pollution: v = 1.0f - f.pollution(c) * 1.5f; show = saturate(f.pollution(c) * 6.0f); break;
                case CityLayer::Traffic:   v = 1.0f - roads.congestionAt(c) * 1.6f; show = roads.hasRoad(c) ? 1.0f : 0.0f; break;
                default: show = 0.0f; break;
            }
            uint8_t* p = &pixels_[(size_t(z) * size_t(w) + size_t(x)) * 4];
            if (coloured_) {
                const int which = districts.at(c);
                if (which < 0) continue;
                bool edge = false;
                for (const Coord& s : gridmath::kNeighbours4) edge |= districts.at(c + s) != which;
                const Color k = palette::hex(Districts::colour(which)); const float dim = edge ? 1.0f : 0.72f;
                p[0] = uint8_t(k.r * 255 * dim); p[1] = uint8_t(k.g * 255 * dim); p[2] = uint8_t(k.b * 255 * dim); p[3] = edge ? 255 : 170;
                continue;
            }
            p[0] = uint8_t(saturate(v) * 255.0f);
            p[1] = uint8_t(show * 255.0f);
        }
    if (texture_ == 0) gl::GenTextures(1, &texture_);
    gl::ActiveTexture(gl::TEXTURE0 + 6);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
    if (fresh) {
        gl::TexImage2D(gl::TEXTURE_2D, 0, gl::GLint(gl::RGBA8), w, d, 0, gl::RGBA, gl::UNSIGNED_BYTE, pixels_.data());
        for (auto [name, v] : {std::pair{gl::TEXTURE_MIN_FILTER, gl::LINEAR}, {gl::TEXTURE_MAG_FILTER, gl::LINEAR},
                               {gl::TEXTURE_WRAP_S, gl::CLAMP_TO_EDGE}, {gl::TEXTURE_WRAP_T, gl::CLAMP_TO_EDGE}})
            gl::TexParameteri(gl::TEXTURE_2D, name, gl::GLint(v));
    } else gl::TexSubImage2D(gl::TEXTURE_2D, 0, 0, 0, w, d, gl::RGBA, gl::UNSIGNED_BYTE, pixels_.data());
    gl::ActiveTexture(gl::TEXTURE0);
}

void CityLayers::applyMap(const Shader& shader, float strength, bool safe, const WorldGrid& grid) const {
    shader.set("uFieldMap", 6);
    shader.set("uFieldScale", Vec2{1.0f / float(grid.width()), 1.0f / float(grid.depth())});
    shader.set("uFieldStrength", texture_ == 0 ? 0.0f : strength);
    shader.set("uFieldColoured", coloured_ ? 1.0f : 0.0f);
    shader.set("uFieldSafe", safe ? 1.0f : 0.0f);
    if (texture_ == 0) return;
    gl::ActiveTexture(gl::TEXTURE0 + 6);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::ActiveTexture(gl::TEXTURE0);
}

} // namespace cityscape
