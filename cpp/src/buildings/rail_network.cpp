#include "buildings/rail_network.h"
#include "buildings/road_network.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {
constexpr float kBed = 0.05f, kSleeper = 0.075f, kRail = 0.105f, kGauge = 0.105f;   // heights, and half the gauge
Vec3 armOf(int d) { const Coord s = gridmath::kNeighbours4[size_t(d)]; return {float(s.x), 0.0f, float(s.z)}; }
} // namespace

void RailNetwork::initialise(const WorldGrid& grid) {
    grid_ = &grid;
    width_ = grid.width(); depth_ = grid.depth(); count_ = 0;
    track_.assign(size_t(width_) * size_t(depth_), 0);
    chunksX_ = (width_ + kChunk - 1) / kChunk; chunksZ_ = (depth_ + kChunk - 1) / kChunk;
    chunks_.clear(); chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    dirty_.assign(chunks_.size(), 0);
}

bool RailNetwork::crossing(Coord c) const { return roads_->hasRoad(c); }

uint8_t RailNetwork::maskAt(Coord c) const {
    if (!has(c)) return 0;
    // On a crossing the track only goes straight over.
    uint8_t allowed = 0xF;
    if (roads_ && roads_->hasRoad(c)) allowed = roads_->maskAt(c) == 0x3 ? 0xC : 0x3;
    uint8_t m = 0;
    for (int d = 0; d < 4; ++d) {
        if (!(allowed & (1u << d))) continue;
        const Coord n = c + gridmath::kNeighbours4[size_t(d)];
        if (!has(n)) continue;
        if (roads_ && roads_->hasRoad(n)) {            // and neighbours respect that too
            const bool alongX = d < 2;
            if ((roads_->maskAt(n) == 0x3) == alongX) continue;
        }
        m = uint8_t(m | (1u << d));
    }
    return m;
}

const char* RailNetwork::refuses(const WorldGrid& grid, const RoadNetwork& roads, Coord c) const {
    if (!grid.inBounds(c)) return "Off the edge of the map";
    const Tile& t = grid.at(c);
    if (t.buildingId >= 0) return "There is a building in the way";
    if (roads.hasRoad(c)) {
        const RoadClass rc = roads.classAt(c);
        if (rc == RoadClass::Bridge) return "Cannot cross a bridge";
        if (roads.isWide(c) || roads.isShoulder(c)) return "Cannot cross a wide avenue";
        if (roads.maskAt(c) != 0x3 && roads.maskAt(c) != 0xC) return "Can only cross a straight street";
    }
    return nullptr;
}

void RailNetwork::touch(Coord c) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const Coord n{c.x + dx, c.z + dz};
            if (in(n)) dirty_[size_t(n.z / kChunk) * size_t(chunksX_) + size_t(n.x / kChunk)] = 1;
        }
}

bool RailNetwork::place(WorldGrid& grid, const RoadNetwork& roads, Coord c) {
    roads_ = &roads;
    if (has(c) || refuses(grid, roads, c)) return false;
    track_[at(c)] = 1;
    ++count_;
    Tile& t = grid.at(c);
    t.flags |= TF_Rail;
    t.zone = ZoneType::None;
    t.treeDensity = 0;
    touch(c);
    return true;
}

bool RailNetwork::remove(WorldGrid& grid, Coord c) {
    if (!has(c)) return false;
    track_[at(c)] = 0;
    --count_;
    grid.at(c).flags = uint16_t(grid.at(c).flags & ~TF_Rail);
    touch(c);
    return true;
}

void RailNetwork::grade(WorldGrid& grid, const RoadNetwork& roads, const std::vector<Coord>& run) {
    if (run.size() < 2) return;
    std::vector<float> h;
    for (const Coord& c : run) {
        float y = grid.averageCornerHeight(c, 1, 1);
        if (grid.at(c).isWater()) y = std::max(y, grid.getWaterLevel(c) + 0.55f);     // the viaduct's deck
        h.push_back(y);
    }
    auto held = [&](size_t i) { return roads.hasRoad(run[i]) || grid.at(run[i]).isWater(); };
    for (int pass = 0; pass < 60; ++pass)
        for (size_t i = 1; i + 1 < h.size(); ++i)
            if (!held(i)) h[i] = lerpf(h[i], (h[i - 1] + h[i + 1]) * 0.5f, 0.6f);
    for (size_t i = 0; i < run.size(); ++i) {
        const Coord c = run[i];
        if (held(i)) continue;
        for (int k = 0; k < 4; ++k) {
            const int x = c.x + (k & 1), z = c.z + (k >> 1);
            // A corner shared with a street, a building or a river stays put.
            bool fixed = false;
            float sum = 0.0f; int n = 0;
            for (int q = 0; q < 4; ++q) {
                const Coord t{x - (q & 1), z - (q >> 1)};
                if (!grid.inBounds(t)) continue;
                fixed |= grid.at(t).hasRoad() || grid.at(t).isOccupied() || grid.at(t).isWater();
                for (size_t j = i > 1 ? i - 2 : 0; j < std::min(run.size(), i + 3); ++j) if (run[j] == t) { sum += h[j]; ++n; }
            }
            if (!fixed && n > 0) grid.setCorner(x, z, sum / float(n));
        }
    }
    grid.rebuildTileHeights();
    for (const Coord& c : run) touch(c);
}

float RailNetwork::heightAt(float x, float z) const {
    const Coord c{int(std::floor(x)), int(std::floor(z))};
    if (!grid_ || !in(c)) return 0.0f;
    if (roads_ && roads_->hasRoad(c)) return roads_->surfaceYAt(x, z) + 0.012f;
    float y = grid_->sampleHeight(x, z);
    if (grid_->at(c).isWater()) y = std::max(y, grid_->getWaterLevel(c) + 0.55f);
    else for (const Coord& s : gridmath::kNeighbours4)                    // ramp on to a viaduct
        if (in(c + s) && has(c + s) && grid_->at(c + s).isWater()) {
            const float along = s.x != 0 ? (x - float(c.x) - 0.5f) * float(s.x) : (z - float(c.z) - 0.5f) * float(s.z);
            y = lerpf(y, std::max(y, grid_->getWaterLevel(c + s) + 0.55f), saturate(along + 0.5f));
        }
    return y + kRail;
}

// One way through a tile, from arm `from` to arm `to`.
void RailNetwork::piece(Coord c, int from, int to, bool flush) {
    const Vec3 mid{float(c.x) + 0.5f, 0.0f, float(c.z) + 0.5f}, a = armOf(from), b = armOf(to);
    const bool straight = std::fabs(a.x * b.x + a.z * b.z) > 0.5f;
    const int steps = straight ? 4 : 7;
    auto point = [&](float t, Vec3& p, Vec3& side) {
        Vec3 dir;
        if (straight) { p = mid + a * (0.5f - t); dir = a * -1.0f; }
        else {
            const Vec3 pivot = mid + (a + b) * 0.5f;
            const float ang = t * kPi * 0.5f;
            p = pivot - b * (0.5f * std::cos(ang)) - a * (0.5f * std::sin(ang));
            dir = (b * std::sin(ang) - a * std::cos(ang)).normalised();
        }
        side = {dir.z, 0.0f, -dir.x};
    };
    auto on = [&](const Vec3& p, const Vec3& side, float across, float lift) {
        Vec3 q = p + side * across;
        q.y = heightAt(clampf(q.x, float(c.x) + 0.001f, float(c.x) + 0.999f), clampf(q.z, float(c.z) + 0.001f, float(c.z) + 0.999f)) - kRail + lift;
        return q;
    };
    auto quad = [&](const Vec3& p, const Vec3& q, const Vec3& r, const Vec3& s, const Color& k) {
        const Vec3 n = cross(q - p, r - p);
        if (n.y >= 0.0f) mb_.addQuad(p, q, r, s, k); else mb_.addQuad(s, r, q, p, k);
    };
    const Color stone = palette::hex("7C756B"), steel = palette::hex("A4A6A8"), rust = palette::hex("6B4A36"), wood = palette::hex("574738");
    for (int i = 0; i < steps; ++i) {
        Vec3 p, s, q, t;
        point(float(i) / float(steps), p, s);
        point(float(i + 1) / float(steps), q, t);
        if (!flush) {
            mb_.pushSurface(surfaces::Ground);
            quad(on(p, s, -0.19f, kBed), on(p, s, 0.19f, kBed), on(q, t, 0.19f, kBed), on(q, t, -0.19f, kBed), stone);
            for (float e : {-1.0f, 1.0f}) quad(on(p, s, e * 0.19f, kBed), on(p, s, e * 0.29f, 0.004f), on(q, t, e * 0.29f, 0.004f), on(q, t, e * 0.19f, kBed), palette::shade(stone, 0.12f));
            mb_.popSurface();
        } else {
            // Timber decking level with the street.
            const float lift = kRail - 0.004f;
            quad(on(p, s, -0.2f, lift), on(p, s, 0.2f, lift), on(q, t, 0.2f, lift), on(q, t, -0.2f, lift), palette::hex("4A4038"));
        }
        mb_.pushSurface(surfaces::Metal);
        for (float e : {-kGauge, kGauge}) {
            const float w = 0.011f, top = kRail + (flush ? 0.004f : 0.0f);
            quad(on(p, s, e - w, top), on(p, s, e + w, top), on(q, t, e + w, top), on(q, t, e - w, top), steel);
            if (!flush) for (float k : {-w, w}) {
                const Vec3 u0 = on(p, s, e + k, kSleeper), u1 = on(q, t, e + k, kSleeper), v1 = on(q, t, e + k, top), v0 = on(p, s, e + k, top);
                mb_.addQuad(u0, u1, v1, v0, rust); mb_.addQuad(v0, v1, u1, u0, rust);
            }
        }
        mb_.popSurface();
    }
    if (flush) return;
    const int ties = straight ? 7 : 6;
    for (int i = 0; i < ties; ++i) {
        Vec3 p, s;
        point((float(i) + 0.5f) / float(ties), p, s);
        const Vec3 at = on(p, s, 0.0f, kBed + 0.012f);
        mb_.pushMatrix();
        mb_.translate(at);
        mb_.rotateY(std::atan2(-s.z, s.x) * kRad2Deg);
        mb_.addBox(Vec3{}, {0.33f, 0.026f, 0.055f}, palette::shade(wood, float((c.x * 7 + c.z * 5 + i * 3) % 5) * 0.05f));
        mb_.popMatrix();
    }
}

// Track over water stands on brick arches.
void RailNetwork::viaduct(Coord c) {
    const float deck = heightAt(float(c.x) + 0.5f, float(c.z) + 0.5f) - kRail, bed = grid_->averageCornerHeight(c, 1, 1);
    const Vec3 mid{float(c.x) + 0.5f, deck, float(c.z) + 0.5f};
    const bool alongX = (maskAt(c) & 0x3) != 0;
    const Color brick = palette::hex("8A5140");
    mb_.pushSurface(surfaces::Brick);
    mb_.addBox(mid + Vec3{0, -0.09f, 0}, alongX ? Vec3{1.0f, 0.17f, 0.66f} : Vec3{0.66f, 0.17f, 1.0f}, brick);
    for (float e : {-1.0f, 1.0f}) mb_.addBox(mid + (alongX ? Vec3{0, 0.06f, e * 0.31f} : Vec3{e * 0.31f, 0.06f, 0}), alongX ? Vec3{1.0f, 0.16f, 0.05f} : Vec3{0.05f, 0.16f, 1.0f}, palette::tint(brick, 0.1f));
    if (deck - bed > 0.25f) mb_.addGroundedBox({mid.x, bed - 0.1f, mid.z}, alongX ? Vec3{0.26f, deck - bed, 0.58f} : Vec3{0.58f, deck - bed, 0.26f}, palette::shade(brick, 0.08f));
    mb_.popSurface();
}

void RailNetwork::buildTile(Coord c) {
    const uint8_t m = maskAt(c);
    const bool flush = roads_->hasRoad(c);
    if (grid_->at(c).isWater()) viaduct(c);
    int arms[4], n = 0;
    for (int d = 0; d < 4; ++d) if (m & (1u << d)) arms[n++] = d;
    if (n == 0) { piece(c, 0, 1, flush); return; }
    if (n == 1) {
        piece(c, arms[0] & ~1, arms[0] | 1, flush);
        // Buffers at the end of the line.
        const Vec3 out = armOf(arms[0]) * -0.42f, mid{float(c.x) + 0.5f, 0, float(c.z) + 0.5f};
        const float y = heightAt(mid.x + out.x, mid.z + out.z);
        const bool x = std::fabs(out.x) > 0.1f;
        mb_.addBox({mid.x + out.x, y + 0.1f, mid.z + out.z}, x ? Vec3{0.05f, 0.09f, 0.36f} : Vec3{0.36f, 0.09f, 0.05f}, palette::hex("B5302A"));
        for (float e : {-0.11f, 0.11f}) mb_.addGroundedBox({mid.x + out.x + (x ? 0.0f : e), y - 0.05f, mid.z + out.z + (x ? e : 0.0f)}, {0.05f, 0.16f, 0.05f}, palette::hex("3A3D42"));
        return;
    }
    bool drew = false;
    if ((m & 0x3) == 0x3) { piece(c, 0, 1, flush); drew = true; }
    if ((m & 0xC) == 0xC) { piece(c, 2, 3, flush); drew = true; }
    if (!drew || n == 3)
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j) if (arms[i] / 2 != arms[j] / 2) piece(c, arms[i], arms[j], flush);
}

void RailNetwork::refresh(const WorldGrid& grid, const RoadNetwork& roads) {
    grid_ = &grid; roads_ = &roads;
    for (size_t i = 0; i < dirty_.size(); ++i) {
        if (!dirty_[i]) continue;
        dirty_[i] = 0;
        mb_.clear();
        const int cx = int(i) % chunksX_, cz = int(i) / chunksX_;
        for (int z = cz * kChunk; z < std::min(depth_, (cz + 1) * kChunk); ++z)
            for (int x = cx * kChunk; x < std::min(width_, (cx + 1) * kChunk); ++x)
                if (has({x, z})) buildTile({x, z});
        mb_.toMesh(chunks_[i]);
    }
}

} // namespace cityscape
