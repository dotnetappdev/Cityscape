#include "sim/coverage_fields.h"

#include <algorithm>
#include <cmath>

namespace cityscape {

void CoverageFields::initialise(const WorldGrid& grid) {
    width_ = grid.width();
    depth_ = grid.depth();
    const size_t n = size_t(width_) * size_t(depth_);
    for (std::vector<float>* f : {&police_, &fire_, &health_, &education_, &leisure_,
                                  &transit_, &pollution_, &noise_, &landValue_, &scratch_})
        f->assign(n, 0.0f);
}

std::vector<float>* CoverageFields::fieldFor(ServiceKind kind) {
    switch (kind) {
        case ServiceKind::Police:    return &police_;
        case ServiceKind::Fire:      return &fire_;
        case ServiceKind::Health:    return &health_;
        case ServiceKind::Education: return &education_;
        case ServiceKind::Leisure:   return &leisure_;
        case ServiceKind::Transit:   return &transit_;
        // Faith contributes to community wellbeing rather than a field of its own.
        case ServiceKind::Faith:     return &leisure_;
        default:                     return nullptr;
    }
}

void CoverageFields::stamp(std::vector<float>& field, const Vec3& worldCentre,
                           float radius, float strength, float falloff) {
    if (radius <= 0.0f) return;
    const Coord centre{int(std::floor(worldCentre.x)), int(std::floor(worldCentre.z))};
    const int r = int(std::ceil(radius));

    for (int dz = -r; dz <= r; ++dz) {
        const int z = centre.z + dz;
        if (z < 0 || z >= depth_) continue;
        for (int dx = -r; dx <= r; ++dx) {
            const int x = centre.x + dx;
            if (x < 0 || x >= width_) continue;

            const float dist = std::sqrt(float(dx * dx + dz * dz));
            if (dist > radius) continue;

            float t = 1.0f - dist / radius;
            if (falloff != 1.0f) t = std::pow(t, falloff);
            field[size_t(z) * size_t(width_) + size_t(x)] += strength * t;
        }
    }
}

void CoverageFields::recalculate(const WorldGrid& grid, const RoadNetwork& roads,
                                 const BuildingRegistry& buildings, float deltaDays) {
    // Noise belongs in this list: it is restamped from its sources every tick,
    // so leaving it out let it accumulate without bound.
    for (std::vector<float>* f : {&police_, &fire_, &health_, &education_,
                                  &leisure_, &transit_, &noise_, &scratch_})
        std::fill(f->begin(), f->end(), 0.0f);

    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        const BuildingDef& def = *b.def;

        // An unstaffed or unpowered station covers nothing.
        float effectiveness = 1.0f;
        if (def.powerDemand > 0.01f && !b.hasPower) effectiveness *= 0.25f;
        if (def.jobs > 0)
            effectiveness *= saturate(0.35f + 0.65f * float(b.staffedJobs) /
                                              float(std::max(1, def.jobs)));

        if (def.service != ServiceKind::None && def.serviceRadius > 0.5f && effectiveness > 0.01f)
            if (std::vector<float>* target = fieldFor(def.service))
                stamp(*target, b.worldCentre, def.serviceRadius,
                      def.serviceStrength * effectiveness * fundingFor(def.service));

        if (def.pollutionPerDay != 0.0f) {
            // Pollution spreads further than service coverage and does not
            // fall off as fast. The strength is set against the 0.12/day
            // decay below so a heavy polluter settles near 0.85 at its centre:
            // at the original scale it reached equilibrium around 9, clamped
            // to a saturated disc forty tiles across, and the whole map read
            // as uninhabitable.
            const float radius = 6.0f + std::fabs(def.pollutionPerDay) * 0.45f;
            stamp(scratch_, b.worldCentre, radius, def.pollutionPerDay * 0.0028f, 1.6f);
        }

        if (def.noisePerDay > 0.0f)
            stamp(noise_, b.worldCentre, 5.0f + def.noisePerDay * 0.6f,
                  def.noisePerDay * 0.04f, 2.2f);
    }

    // Traffic noise, which is why nobody wants to live on the ring road.
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const Coord c{x, z};
            if (!roads.hasRoad(c)) continue;
            const float congestion = roads.congestionAt(c);
            if (congestion < 0.08f) continue;
            stamp(noise_, {float(x) + 0.5f, 0.0f, float(z) + 0.5f}, 3.5f,
                  congestion * 0.2f, 2.4f);
        }

    applyPollutionDiffusion(grid, deltaDays);

    // Service fields are sums of overlapping stations, so clamp them.
    for (std::vector<float>* f : {&police_, &fire_, &health_, &education_, &leisure_, &transit_})
        for (float& v : *f) if (v > 1.0f) v = 1.0f;

    updateLandValue(grid, roads, buildings, deltaDays);
}

// Pollution persists and drifts. Trees and parks absorb it, so replanting
// actually cleans a district up over several seasons rather than instantly.
void CoverageFields::applyPollutionDiffusion(const WorldGrid& grid, float deltaDays) {
    const float decay = std::exp(-deltaDays * 0.12f);

    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const size_t i = size_t(z) * size_t(width_) + size_t(x);
            float value = pollution_[i] * decay + scratch_[i] * deltaDays;

            const Tile t = grid.get(x, z);
            if (t.terrain == TerrainType::Forest)
                value -= deltaDays * 0.035f * (float(t.treeDensity) / 255.0f + 0.4f);
            else if (t.treeDensity > 40)
                value -= deltaDays * 0.012f;
            if (t.zone == ZoneType::Park) value -= deltaDays * 0.03f;
            if (t.isWater())              value -= deltaDays * 0.02f;

            pollution_[i] = saturate(value);
        }

    // One blur pass so pollution bleeds across the map instead of sitting in discs.
    blur(pollution_, 0.22f);
    blur(noise_, 0.3f);
}

void CoverageFields::blur(std::vector<float>& field, float amount) {
    scratch_ = field;
    for (int z = 1; z < depth_ - 1; ++z)
        for (int x = 1; x < width_ - 1; ++x) {
            const size_t i = size_t(z) * size_t(width_) + size_t(x);
            const float neighbours = scratch_[i - 1] + scratch_[i + 1] +
                                     scratch_[i - size_t(width_)] + scratch_[i + size_t(width_)];
            field[i] = lerpf(scratch_[i], neighbours * 0.25f, amount);
        }
}

float CoverageFields::desirability(const WorldGrid& grid, const RoadNetwork& roads,
                                   Coord c) const {
    if (!grid.inBounds(c)) return 0.0f;
    const Tile t = grid.get(c);

    float score = 0.32f;
    score += leisure(c)   * 0.16f;
    score += education(c) * 0.12f;
    score += health(c)    * 0.10f;
    score += police(c)    * 0.08f;
    score += fire(c)      * 0.05f;
    score += transit(c)   * 0.09f;

    score -= pollution(c) * 0.34f;
    score -= noise(c)     * 0.16f;

    // Natural amenity: water views and greenery are worth real money.
    if ((t.flags & TF_Coast) != 0) score += 0.10f;
    if ((t.flags & TF_River) != 0) score += 0.04f;
    if (t.terrain == TerrainType::Forest || t.terrain == TerrainType::Meadow) score += 0.05f;
    if (t.terrain == TerrainType::Rock   || t.terrain == TerrainType::Snow)   score -= 0.08f;

    // Being on a busy road is noisy; being near one is convenient.
    score -= roads.congestionAt(c) * 0.12f;

    return saturate(score);
}

void CoverageFields::updateLandValue(const WorldGrid& grid, const RoadNetwork& roads,
                                     const BuildingRegistry& buildings, float deltaDays) {
    const float rate = 1.0f - std::exp(-deltaDays * 0.18f);

    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const size_t i = size_t(z) * size_t(width_) + size_t(x);
            const Coord c{x, z};

            float target = desirability(grid, roads, c);

            // Explicit bonuses from landmarks that are meant to be felt.
            if (const BuildingInstance* b = buildings.at(c))
                if (b->isComplete()) target += b->def->landValueBonus * 0.004f;

            landValue_[i] = saturate(lerpf(landValue_[i], target, rate));
        }

    blur(landValue_, 0.18f);
}

float CoverageFields::crimeRisk(const WorldGrid& grid, Coord c) const {
    if (!grid.inBounds(c)) return 0.0f;
    const Tile t = grid.get(c);
    if (t.zone == ZoneType::None && t.buildingId < 0) return 0.0f;

    const float density = (t.zone == ZoneType::ResidentialHigh ||
                           t.zone == ZoneType::CommercialHigh) ? 0.9f : 0.5f;
    const float deprivation = 1.0f - landValue(c);
    return saturate((density * 0.5f + deprivation * 0.5f) - police(c) * 0.85f);
}

float CoverageFields::fireRisk(const BuildingRegistry& buildings, Coord c) const {
    const BuildingInstance* b = buildings.at(c);
    if (!b || !b->isComplete()) return 0.0f;

    float basis = 0.25f;
    if (b->def->category == BuildCategory::Industry)   basis = 0.75f;
    else if (b->def->growsIn == ZoneType::Industrial)  basis = 0.70f;
    else if (b->def->floors >= 8)                      basis = 0.45f;

    if (!b->hasWater) basis += 0.2f;
    basis *= lerpf(1.4f, 0.15f, fire(c));
    return saturate(basis);
}

// Average over tiles that are actually part of the city, so empty wilderness
// does not drag every statistic towards zero.
float CoverageFields::cityAverage(const WorldGrid& grid,
                                  const std::vector<float>& field) const {
    double sum = 0.0;
    int count = 0;
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const Tile t = grid.get(x, z);
            if (t.zone == ZoneType::None && t.buildingId < 0 && !t.hasRoad()) continue;
            sum += double(field[size_t(z) * size_t(width_) + size_t(x)]);
            ++count;
        }
    return count > 0 ? float(sum / double(count)) : 0.0f;
}

} // namespace cityscape
