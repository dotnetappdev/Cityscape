// ---------------------------------------------------------------------------
//  Power, water and sewerage.
//
//  Each producer spreads its reach along the road network, so running a pipe
//  means running a road, and a district cut off from the mains goes dark.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "world/grid.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace cityscape {

class UtilityNetworks {
public:
    std::function<bool(Coord)> savesEnergy;      // districts that have agreed to
    void initialise(const WorldGrid& grid, const RoadNetwork& roads);

    // Rebuilt a few times a second rather than every frame: utilities do not
    // change between one frame and the next.
    void recalculate(const WorldGrid& grid, const RoadNetwork& roads,
                     BuildingRegistry& buildings, float brownoutRatio = 1.0f);

    float powerSupply()    const { return powerSupply_; }
    float powerDemand()    const { return powerDemand_; }
    float waterSupply()    const { return waterSupply_; }
    float waterDemand()    const { return waterDemand_; }
    float sewageCapacity() const { return sewageCapacity_; }
    float sewageOutput()   const { return sewageOutput_; }

    // The share of buildings that need each service and actually have it.
    // Supply can be ample while a district sits outside the network's reach,
    // and that is the number a player needs to see.
    float powerServed()  const { return powerServed_; }
    float waterServed()  const { return waterServed_; }
    float sewageServed() const { return sewageServed_; }

    float powerBalance()  const { return ratio(powerSupply_, powerDemand_); }
    float waterBalance()  const { return ratio(waterSupply_, waterDemand_); }
    float sewageBalance() const { return ratio(sewageCapacity_, sewageOutput_); }

    // Conditions that move supply and demand through the day. `sunlight` is
    // what the panels see; `useOfPower` rises in the evening.
    void setConditions(float sunlight, float useOfPower, float lampLoad) {
        sunlight_ = sunlight; use_ = useOfPower; lampLoad_ = lampLoad;
    }
    // Panels charge batteries, which give this much back after dark.
    static float solarOutput(float sunlight) { return 0.45f + 0.55f * sunlight; }
    float solarNow() const { return solarOutput(sunlight_); }
    // Whether the lamps on this road tile are on, given a share of the demand
    // being met. Blocks go out together, the way a feeder trips.
    bool streetLit(Coord c, float share) const;
    bool isPowered(Coord c) const { return sample(powered_, c); }
    bool isWatered(Coord c) const { return sample(watered_, c); }
    bool isSewered(Coord c) const { return sample(sewered_, c); }
    bool hasIrrigation(Coord c) const;

    const std::vector<uint8_t>& powerField()  const { return powered_; }
    const std::vector<uint8_t>& waterField()  const { return watered_; }
    const std::vector<uint8_t>& sewageField() const { return sewered_; }

private:
    static float ratio(float supply, float demand) {
        return demand <= 0.01f ? 1.0f : saturate(supply / demand);
    }
    bool sample(const std::vector<uint8_t>& field, Coord c) const {
        return inBounds(c) && field[size_t(index(c))] != 0;
    }
    int  index(Coord c) const { return c.z * width_ + c.x; }
    bool inBounds(Coord c) const {
        return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_;
    }

    void spread(const WorldGrid& grid, const RoadNetwork& roads,
                const BuildingInstance& producer, float radius,
                std::vector<uint8_t>& field);
    bool footprintTouches(const BuildingInstance& b, const std::vector<uint8_t>& field) const;

    int width_ = 0, depth_ = 0;

    std::vector<uint8_t>  powered_, watered_, sewered_;
    std::vector<uint32_t> visitStamp_;
    std::vector<int32_t>  distance_;
    std::vector<Coord>    frontier_;
    uint32_t stamp_ = 0;

    float sunlight_ = 1.0f, use_ = 1.0f, lampLoad_ = 0.0f;
    float powerSupply_ = 0.0f, powerDemand_ = 0.0f;
    float waterSupply_ = 0.0f, waterDemand_ = 0.0f;
    float sewageCapacity_ = 0.0f, sewageOutput_ = 0.0f;
    float powerServed_ = 1.0f, waterServed_ = 1.0f, sewageServed_ = 1.0f;
};

} // namespace cityscape
