// ---------------------------------------------------------------------------
//  The per-tile fields the simulation reasons about: service coverage,
//  pollution, noise and land value.
//
//  Land value chases desirability rather than snapping to it, so a new park
//  lifts a neighbourhood over a season and a new refinery sinks it over one.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "buildings/road_network.h"
#include "world/grid.h"

#include <functional>
#include <vector>

namespace cityscape {
struct SaveAccess;

class CoverageFields {
    friend struct SaveAccess;
public:
    void initialise(const WorldGrid& grid);

    // Runs on the slow tick. Stamping a few hundred radial sources over a
    // 192x192 grid is cheap, but it is not frame work.
    // Department funding, 1 = full. Set by the simulation from the budget.
    std::function<float(ServiceKind)> funding;
    float fundingFor(ServiceKind k) const { return funding ? funding(k) : 1.0f; }
    void recalculate(const WorldGrid& grid, const RoadNetwork& roads,
                     const BuildingRegistry& buildings, float deltaDays);

    float police(Coord c)    const { return sample(police_, c); }
    float fire(Coord c)      const { return sample(fire_, c); }
    float health(Coord c)    const { return sample(health_, c); }
    float education(Coord c) const { return sample(education_, c); }
    float leisure(Coord c)   const { return sample(leisure_, c); }
    float transit(Coord c)   const { return sample(transit_, c); }
    float pollution(Coord c) const { return sample(pollution_, c); }
    float noise(Coord c)     const { return sample(noise_, c); }
    float landValue(Coord c) const { return sample(landValue_, c); }

    // High where there are people, low where there is policing.
    float crimeRisk(const WorldGrid& grid, Coord c) const;
    // Industry and dense, unserved blocks burn.
    float fireRisk(const BuildingRegistry& buildings, Coord c) const;

    // How much a household or business wants to be on this tile: the
    // composite land value chases and zone growth is gated on.
    float desirability(const WorldGrid& grid, const RoadNetwork& roads, Coord c) const;

    float cityAverage(const WorldGrid& grid, const std::vector<float>& field) const;
    float averagePollution(const WorldGrid& grid) const { return cityAverage(grid, pollution_); }
    float averageLandValue(const WorldGrid& grid) const { return cityAverage(grid, landValue_); }

    const std::vector<float>& landValueField() const { return landValue_; }
    const std::vector<float>& pollutionField() const { return pollution_; }

private:
    int  index(Coord c) const { return c.z * width_ + c.x; }
    bool inBounds(Coord c) const {
        return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_;
    }
    float sample(const std::vector<float>& field, Coord c) const {
        return inBounds(c) ? field[size_t(index(c))] : 0.0f;
    }

    std::vector<float>* fieldFor(ServiceKind kind);

    // falloff above 1 concentrates the effect near the source, which is right
    // for pollution and noise.
    void stamp(std::vector<float>& field, const Vec3& worldCentre,
               float radius, float strength, float falloff = 1.0f);
    void applyPollutionDiffusion(const WorldGrid& grid, float deltaDays);
    void blur(std::vector<float>& field, float amount);
    void updateLandValue(const WorldGrid& grid, const RoadNetwork& roads,
                         const BuildingRegistry& buildings, float deltaDays);

    int width_ = 0, depth_ = 0;
    std::vector<float> police_, fire_, health_, education_, leisure_, transit_;
    std::vector<float> pollution_, noise_, landValue_, scratch_;
};

} // namespace cityscape
