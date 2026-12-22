// ---------------------------------------------------------------------------
//  Seeing what is normally hidden: the pipes and cables under the streets, and
//  maps of how well each part of the city is served.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "render/shader.h"
#include "sim/city_simulation.h"

#include <cstdint>
#include <vector>

namespace cityscape {

enum class CityLayer : uint8_t {
    Normal = 0, Water, Sewage, Power,                       // things under the ground
    Police, Fire, Health, Schools, Parks, LandValue, Pollution, Traffic, Districts,   // maps
    Count
};

class CityLayers {
public:
    static const char* name(CityLayer l);
    static const char* about(CityLayer l);
    static bool underground(CityLayer l) { return l >= CityLayer::Water && l <= CityLayer::Power; }
    static bool isMap(CityLayer l) { return l >= CityLayer::Police; }

    // Pipes or cables for one network, laid under every street it could reach.
    void buildPipes(CityLayer layer, const WorldGrid& grid, const RoadNetwork& roads,
                    const BuildingRegistry& buildings, const UtilityNetworks& networks);
    void drawPipes() const { pipes_.draw(); }

    // A colour over every tile, red for poor to green for good (or, with
    // `safe`, orange to blue).
    void buildMap(CityLayer layer, const WorldGrid& grid, const RoadNetwork& roads,
                  const CoverageFields& fields, const Districts& districts);
    // Texture unit 6.
    void applyMap(const Shader& shader, float strength, bool safe, const WorldGrid& grid) const;

private:
    Mesh pipes_;
    MeshBuilder mb_;
    uint32_t texture_ = 0;
    bool coloured_ = false;       // the map holds colours, not scores
    int width_ = 0, depth_ = 0;
    std::vector<uint8_t> pixels_;
};

} // namespace cityscape
