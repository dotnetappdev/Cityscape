// ---------------------------------------------------------------------------
//  What the power grid lights up, as a texture over the whole map.
//
//  Red: a building or street here has electricity. Green: light falling from
//  street lamps. Blue: a workplace rather than a home. Alpha: how high the ground
//  is, so lamplight stops short of the rooftops. The world shader reads
//  it, so any number of lamps costs the same as one, and a district that loses
//  its supply goes dark because there is nothing in the texture to see by.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "render/shader.h"
#include "sim/utility_networks.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace cityscape {

class LightMap {
public:
    // How brightly somewhere is floodlit, 0 to 1. Asked of every building.
    std::function<float(const BuildingInstance&)> floodlit;
    // How much of that reaches a place in the plot, in the building's own space.
    std::function<float(const BuildingInstance&, float, float)> pools;
    static constexpr int kPerTile = 4;

    void rebuild(const WorldGrid& grid, const RoadNetwork& roads,
                 const BuildingRegistry& buildings, const UtilityNetworks& power);
    // Texture unit 3.
    void apply(const Shader& shader, float homes, float work, float time = 0.0f) const;
    static void applyNone(const Shader& shader);
    int litLamps() const { return lit_; }

private:
    uint32_t texture_ = 0;
    int width_ = 0, depth_ = 0, lit_ = 0;
    std::vector<uint8_t> pixels_;
};

} // namespace cityscape
