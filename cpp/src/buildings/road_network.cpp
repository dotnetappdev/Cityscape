#include "math/scale.h"
#include "buildings/road_network.h"
#include "mesh/strokes.h"
#include "world/region.h"
#include "math/rng.h"
#include "mesh/nature.h"
#include "world/gridmath.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
namespace {

float surfaceWidth(RoadClass rc) {
    switch (rc) {
        // Narrow enough that the pavement either side is a real feature.
        // At 0.80 a street left a tenth of a tile of kerb and junctions read
        // as bare corners.
        case RoadClass::Footpath: return 0.38f;
        case RoadClass::Dirt:     return 0.66f;
        case RoadClass::Street:   return 0.74f;
        case RoadClass::Avenue:   return 0.80f;
        case RoadClass::Highway:  return 0.95f;
        case RoadClass::Bridge:   return 0.80f;
        case RoadClass::Boulevard: return RoadNetwork::kWideHalf * 2.0f;
        default:                  return 0.74f;
    }
}

Color surfaceColor(RoadClass rc, float wear) {
    switch (rc) {
        case RoadClass::Footpath: return palette::hex("B0A890");
        case RoadClass::Dirt:     return lerp(palette::hex("8A7352"), palette::hex("6E5B40"), wear);
        case RoadClass::Boulevard: case RoadClass::Shoulder:
        case RoadClass::Avenue:   return lerp(palette::Asphalt, palette::AsphaltWorn, wear);
        case RoadClass::Highway:  return lerp(palette::hex("32363B"), palette::AsphaltWorn, wear);
        default:                  return lerp(palette::Asphalt, palette::AsphaltWorn, wear);
    }
}

Vec3 tileCentre(Coord c, float y) {
    return {float(c.x) + 0.5f, y, float(c.z) + 0.5f};
}

} // namespace

void RoadNetwork::initialise(const WorldGrid& grid) {
    cycle_.clear(); control_.clear(); fire_.clear();
    grid_  = &grid;
    width_ = grid.width();
    depth_ = grid.depth();
    const size_t n = size_t(width_) * size_t(depth_);

    class_.assign(n, RoadClass::None);
    deck_.assign(size_t(width_ + 1) * size_t(depth_ + 1), 0.0f);
    mask_.assign(n, 0);
    wear_.assign(n, 0.0f);
    traffic_.assign(n, 0.0f);
    tileCount_ = 0;

    chunksX_ = (width_ + kChunkSize - 1) / kChunkSize;
    chunksZ_ = (depth_ + kChunkSize - 1) / kChunkSize;
    chunks_.clear();
    chunks_.resize(size_t(chunksX_) * size_t(chunksZ_));
    chunkDirty_.assign(size_t(chunksX_) * size_t(chunksZ_), 0);
    rails_.initialise(grid);
    shut_.clear();
}

RoadClass RoadNetwork::classAt(Coord c) const {
    return inBounds(c) ? class_[size_t(index(c))] : RoadClass::None;
}

bool RoadNetwork::isDrivable(Coord c) const {
    const RoadClass rc = classAt(c);
    if (rc == RoadClass::Shoulder) return maskAt(c) != 0;       // only where a street runs in across it
    return rc != RoadClass::None && rc != RoadClass::Footpath;
}

bool RoadNetwork::isWalkable(Coord c) const {
    const RoadClass rc = classAt(c);
    // Everything can be walked except the highway, which has no pavement.
    if (rc == RoadClass::Shoulder) return maskAt(c) != 0;
    return rc != RoadClass::None && rc != RoadClass::Highway;
}

float RoadNetwork::speedLimit(Coord c) const {
    switch (classAt(c)) {
        case RoadClass::Dirt:    return 3.2f;
        case RoadClass::Street:  return 5.0f;
        case RoadClass::Avenue:  return 7.5f;
        case RoadClass::Shoulder: return 5.0f;
        case RoadClass::Boulevard: return 9.5f;
        case RoadClass::Highway: return 12.0f;
        case RoadClass::Bridge:  return 5.0f;
        default:                 return 1.4f;
    }
}

float RoadNetwork::capacity(Coord c) const {
    switch (classAt(c)) {
        case RoadClass::Dirt:    return 6.0f;
        case RoadClass::Street:  return 14.0f;
        case RoadClass::Avenue:  return 34.0f;
        case RoadClass::Shoulder: return 14.0f;
        case RoadClass::Boulevard: return 64.0f;
        case RoadClass::Highway: return 70.0f;
        case RoadClass::Bridge:  return 14.0f;
        default:                 return 4.0f;
    }
}

bool RoadNetwork::allowsFrontage(Coord c) const {
    // Highways have no frontage: buildings cannot connect straight onto one.
    const RoadClass rc = classAt(c);
    return rc != RoadClass::None && rc != RoadClass::Highway;
}

float RoadNetwork::trafficAt(Coord c) const {
    return inBounds(c) ? traffic_[size_t(index(c))] : 0.0f;
}

float RoadNetwork::congestionAt(Coord c) const {
    if (!inBounds(c)) return 0.0f;
    const float cap = capacity(c);
    return cap > 0.0f ? saturate(traffic_[size_t(index(c))] / cap) : 0.0f;
}

void RoadNetwork::reportTraffic(Coord c, float amount) {
    if (!inBounds(c)) return;
    const size_t i = size_t(index(c));
    traffic_[i] += amount;
    // Wear accumulates faster on soft surfaces than on asphalt.
    const float softness = class_[i] == RoadClass::Dirt ? 4.0f : 1.0f;
    wear_[i] = saturate(wear_[i] + amount * 0.0004f * softness);
}

void RoadNetwork::decayTraffic(float deltaTime) {
    const float keep = std::exp(-deltaTime * 0.6f);
    for (float& t : traffic_) t *= keep;
}

// --- wide avenues -----------------------------------------------------------

static const Coord kAround[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};

Coord RoadNetwork::spineOf(Coord c) const {
    if (!isShoulder(c) || maskAt(c) != 0) return c;
    for (const Coord& s : kAround) if (isWide(c + s)) return c + s;
    return c;
}

bool RoadNetwork::isMouth(Coord c, Coord& out) const {
    if (!isShoulder(c)) return false;
    for (const Coord& s : gridmath::kNeighbours4) {
        const Coord spine = c + s, by{c.x - s.x, c.z - s.z}; if (!isWide(spine) || !hasRoad(by) || isShoulder(by)) continue;
        out = {-s.x, -s.z}; if (isWide(by)) return true;
        // Something running alongside is not something running in.
        const Coord on{by.x - s.x, by.z - s.z}, p{by.x + s.z, by.z + s.x}, q{by.x - s.z, by.z - s.x};
        const auto street = [&](Coord n) { return hasRoad(n) && !isShoulder(n); };
        if (street(on) || (!street(p) && !street(q))) return true;
    }
    return false;
}

bool RoadNetwork::paved(Coord c, int sx, int sz) const { return !isWide({c.x + sx, c.z}) && !isWide({c.x, c.z + sz}) && !isWide({c.x + sx, c.z + sz}); }

bool RoadNetwork::roomForWide(const WorldGrid& grid, Coord c) const {
    for (const Coord& s : kAround) {
        const Coord n = c + s; if (!grid.inBounds(n) || rails_.has(n)) return false;
        const Tile& t = grid.at(n); const RoadClass rc = classAt(n);
        if (t.isWater() || t.buildingId >= 0 || rc == RoadClass::Bridge || rc == RoadClass::Highway || ((t.flags & TF_Blocked) != 0 && rc == RoadClass::None)) return false;
    }
    return !rails_.has(c) && !grid.at(c).isWater();
}

void RoadNetwork::settleWide(WorldGrid& grid) {
    const std::vector<RoadClass> before = class_;
    // Anything that was an edge and is now a gap in a road is filled in again.
    const auto mend = [&] {
        for (int pass = 0; pass < 3; ++pass) for (size_t i = 0; i < class_.size(); ++i) {
            if (class_[i] != RoadClass::None || before[i] != RoadClass::Shoulder) continue; const Coord c{int(i) % width_, int(i) / width_};
            for (const Coord& s : {Coord{1, 0}, Coord{0, 1}}) {
                // One side has come to a dead end, and there is a road to be had on the other.
                const auto road = [&](Coord n) { return hasRoad(n) && !isShoulder(n); }; const auto stub = [&](Coord n) { return road(n) && waysAt(n) <= 1; }; const Coord back{-s.x, -s.z};
                const bool a = road(c + s) && road(c + back) && (stub(c + s) || stub(c + back)), a2 = !a && !hasRoad(c + s) && road(c + back) && road(c + s + s) && (stub(c + back) || stub(c + s + s)), b = true;
                if (b && (a || a2)) { place(grid, c, RoadClass::Avenue); if (!a) place(grid, c + s, RoadClass::Avenue); break; }
            }
        }
    };
    for (int pass = 0; pass < 24; ++pass) {
        Coord bad = Coord::invalid(), way{};
        for (int z = 0; z < depth_ && !bad.valid(); ++z) for (int x = 0; x < width_ && !bad.valid(); ++x) {
            const Coord c{x, z}; if (!isWide(c)) continue; int along = 0; Coord in{};
            for (const Coord& s : gridmath::kNeighbours4) if (isWide(c + s)) { ++along; in = s; }
            if (along != 1) continue;                               // only the ends
            const Coord out{-in.x, -in.z}, cap = c + out, next = cap + out; if (!isShoulder(cap)) continue;
            // Something is just beyond, and it is not joined to it. Or a street has run into a corner of it.
            bool cut = maskAt(cap) == 0 && (hasRoad(next) || hasRoad(next + out));
            for (const Coord& s : kAround) { const Coord e = c + s; if (cut || !isShoulder(e) || maskAt(e) != 0) continue; for (const Coord& d : gridmath::kNeighbours4) { const Coord n = e + d; cut = cut || (hasRoad(n) && !isShoulder(n) && !isWide(n) && hasRoad(n + d)); } }
            if (cut) { bad = c; way = out; }
        }
        if (!bad.valid()) break;
        remove(grid, bad);
        for (int i = 0; i < 5; ++i) { const Coord n{bad.x + way.x * i, bad.z + way.z * i}; if (!inBounds(n) || (hasRoad(n) && !isShoulder(n))) break; if (!isShoulder(n) && !place(grid, n, grid.at(n).isWater() ? RoadClass::Bridge : RoadClass::Avenue)) break; }
    }
    mend();
}

void RoadNetwork::setClass(WorldGrid& grid, Coord c, RoadClass rc) {
    const size_t i = size_t(index(c)); if (class_[i] == rc) return; Tile& tile = grid.at(c);
    if (class_[i] == RoadClass::None) ++tileCount_; if (rc == RoadClass::None) { --tileCount_; traffic_[i] = 0.0f; }
    class_[i] = rc; wear_[i] = 0.0f;
    if (rc == RoadClass::None) { tile.flags = uint16_t(tile.flags & ~(TF_Road | TF_Bridge)); tile.roadId = -1; } else { tile.flags |= TF_Road; tile.roadId = int32_t(i); }
    refreshMasksAround(c);
}

bool RoadNetwork::place(WorldGrid& grid, Coord c, RoadClass roadClass) {
    if (!grid.inBounds(c)) return false;
    if (roadClass == RoadClass::Shoulder) return false;
    if (roadClass == RoadClass::Boulevard) {
        if (isWide(c) || grid.at(c).buildingId >= 0) return false;
        // Where the land is too tight for it, an ordinary avenue carries on.
        if (!roomForWide(grid, c)) return isShoulder(c) ? false : place(grid, c, RoadClass::Avenue);
        setClass(grid, c, RoadClass::Boulevard);
        for (const Coord& s : kAround) if (!isWide(c + s)) setClass(grid, c + s, RoadClass::Shoulder);
        return true;
    }
    // A street drawn across a wide avenue joins it on either side.
    if (isWide(c) || isShoulder(c)) return false;

    Tile& tile = grid.at(c);

    // Bridges are the only thing that may cross water.
    const bool overWater = tile.isWater();
    if (overWater && roadClass != RoadClass::Bridge) return false;
    if ((tile.flags & TF_Blocked) != 0 && !overWater) return false;
    if (tile.buildingId >= 0) return false;
    // A street may go over a railway only where the track runs straight, and
    // then only from side to side.
    if (rails_.has(c)) {
        const uint8_t m = rails_.maskAt(c);
        if ((m != 0x3 && m != 0xC) || roadClass == RoadClass::Bridge) return false;
        const bool railX = m == 0x3;
        if (railX ? hasRoad({c.x - 1, c.z}) || hasRoad({c.x + 1, c.z}) : hasRoad({c.x, c.z - 1}) || hasRoad({c.x, c.z + 1})) return false;
    }

    const size_t i = size_t(index(c));
    if (class_[i] == roadClass) return false;

    const bool wasEmpty = class_[i] == RoadClass::None;
    class_[i] = roadClass;
    wear_[i]  = 0.0f;

    tile.flags |= TF_Road;
    if (roadClass == RoadClass::Bridge) tile.flags |= TF_Bridge;
    tile.roadId = int32_t(i);
    if (wasEmpty) ++tileCount_;

    refreshMasksAround(c);
    return true;
}

bool RoadNetwork::remove(WorldGrid& grid, Coord c) {
    if (!grid.inBounds(c)) return false;
    const size_t i = size_t(index(c));
    if (class_[i] == RoadClass::None) return false;
    if (isShoulder(c)) { for (const Coord& s : kAround) if (isWide(c + s)) return remove(grid, c + s); }
    if (isWide(c)) {
        setClass(grid, c, RoadClass::None);
        const auto beside = [&](Coord n) { for (const Coord& s : kAround) if (isWide(n + s)) return true; return false; };
        if (beside(c)) setClass(grid, c, RoadClass::Shoulder);
        for (const Coord& s : kAround) if (isShoulder(c + s) && !beside(c + s)) setClass(grid, c + s, RoadClass::None);
        return true;
    }

    class_[i]   = RoadClass::None;
    wear_[i]    = 0.0f;
    traffic_[i] = 0.0f;
    --tileCount_;

    Tile& tile = grid.at(c);
    tile.flags = uint16_t(tile.flags & ~(TF_Road | TF_Bridge));
    tile.roadId = -1;

    refreshMasksAround(c);
    return true;
}

void RoadNetwork::clearAll(WorldGrid& grid) {
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            if (class_[size_t(index({x, z}))] != RoadClass::None) setClass(grid, {x, z}, RoadClass::None);
}

void RoadNetwork::markDirty(Coord c) {
    if (!inBounds(c)) return;
    const int cx = c.x / kChunkSize;
    const int cz = c.z / kChunkSize;
    chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx)] = 1;
    // A tile on a chunk seam contributes arms to its neighbour, so that chunk
    // has to be rebuilt too or the junction is drawn only on one side.
    if (c.x % kChunkSize == 0 && cx > 0)
        chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx - 1)] = 1;
    if (c.z % kChunkSize == 0 && cz > 0)
        chunkDirty_[size_t(cz - 1) * size_t(chunksX_) + size_t(cx)] = 1;
    if ((c.x + 1) % kChunkSize == 0 && cx + 1 < chunksX_)
        chunkDirty_[size_t(cz) * size_t(chunksX_) + size_t(cx + 1)] = 1;
    if ((c.z + 1) % kChunkSize == 0 && cz + 1 < chunksZ_)
        chunkDirty_[size_t(cz + 1) * size_t(chunksX_) + size_t(cx)] = 1;
}

void RoadNetwork::refreshMasksAround(Coord c) {
    refreshMask(c);
    for (const Coord& n : gridmath::kNeighbours4) {
        refreshMask(c + n);
        markDirty(c + n);
    }
    // Whether a street runs in across a wide avenue's edge depends on what is a little further off.
    bool wide = false; for (int z = -3; z <= 3 && !wide; ++z) for (int x = -3; x <= 3; ++x) wide = wide || isWide({c.x + x, c.z + z});
    if (wide) for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) { const Coord n{c.x + x, c.z + z}; if (hasRoad(n)) { refreshMask(n); markDirty(n); } }
    markDirty(c);
}

void RoadNetwork::refreshMask(Coord c) {
    if (!inBounds(c)) return;
    const size_t i = size_t(index(c));
    if (class_[i] == RoadClass::None) { mask_[i] = 0; return; }

    uint8_t mask = 0;
    for (int d = 0; d < 4; ++d) {
        const Coord n = c + gridmath::kNeighbours4[size_t(d)];
        if (classAt(n) == RoadClass::None) continue;
        // Shoulders join only what runs in across them.
        Coord out; const Coord s = gridmath::kNeighbours4[size_t(d)];
        if (isShoulder(c)) { if (!isMouth(c, out) || !(s == out || s == Coord{-out.x, -out.z})) continue; }
        else if (isShoulder(n)) { if (!isMouth(n, out) || !(s == out || s == Coord{-out.x, -out.z})) continue; }
        mask = uint8_t(mask | (1u << d));
    }
    mask_[i] = mask;
}

void RoadNetwork::markAllDirty() { rails_.markAllDirty(); std::fill(chunkDirty_.begin(), chunkDirty_.end(), uint8_t(1)); }

float RoadNetwork::deckYAt(Coord c, float x, float z) const {
    const float tx = clampf(x - float(c.x), 0.0f, 1.0f), tz = clampf(z - float(c.z), 0.0f, 1.0f);
    const size_t w = size_t(width_ + 1), i = size_t(c.z) * w + size_t(c.x);
    return lerpf(lerpf(deck_[i], deck_[i + 1], tx), lerpf(deck_[i + w], deck_[i + w + 1], tx), tz);
}

RoadNetwork::GradeReport RoadNetwork::gradeReport(const WorldGrid& grid) const {
    GradeReport r;
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const Coord c{x, z};
            if (!hasRoad(c)) continue;
            const float y = surfaceY(c);
            for (const Coord& n : {Coord{x + 1, z}, Coord{x, z + 1}})
                if (hasRoad(n)) r.steepest = std::max(r.steepest, std::fabs(surfaceY(n) - y));
            if (!isBridge(c) && y < grid.highestAdjacentWaterLevel(c, 1, 1)) ++r.flooded;
        }
    return r;
}

void RoadNetwork::grade(WorldGrid& grid, const std::vector<Coord>& movable) {
    constexpr float kMaxStep     = 0.10f;   // rise per tile: about one in ten
    constexpr float kFreeboard   = 0.30f;   // road above the water beside it
    constexpr float kBridgeClear = 0.55f;

    struct Node { Coord c; float y; float floor; bool moves; };
    std::vector<Node> nodes;
    std::vector<int>  at(size_t(width_) * size_t(depth_), -1);

    auto addNode = [&](Coord c, bool moves) {
        if (!hasRoad(c)) return;
        int& slot = at[size_t(index(c))];
        if (slot >= 0) { nodes[size_t(slot)].moves |= moves; return; }
        slot = int(nodes.size());
        const bool  bridge = isBridge(c);
        const float water  = bridge ? grid.getWaterLevel(c.x, c.z)
                                    : grid.highestAdjacentWaterLevel(c, 1, 1);
        const float floor  = water + (bridge ? kBridgeClear : kFreeboard);
        const float y = moves ? (bridge ? floor : grid.averageCornerHeight(c, 1, 1))
                              : surfaceY(c) - kSurfaceLift;
        nodes.push_back({c, moves ? std::max(y, floor) : y, floor, moves});
    };
    // Everything joined to the new road eases with it. Pinning the old roads
    // instead forced the whole height difference into the last tile or two.
    for (const Coord& c : movable) addNode(c, true);
    for (size_t k = 0; k < nodes.size(); ++k) {
        const Coord c = nodes[k].c;
        for (const Coord& d : gridmath::kNeighbours4) addNode(c + d, true);
    }

    // Ease each road into the average of what it joins, never below water...
    std::vector<float> next(nodes.size());
    for (int pass = 0; pass < 60; ++pass) {
        for (size_t i = 0; i < nodes.size(); ++i) {
            const Node& n = nodes[i];
            next[i] = n.y;
            if (!n.moves) continue;
            float sum = n.y; int count = 1;
            for (const Coord& d : gridmath::kNeighbours4) {
                const Coord m = n.c + d;
                const int j = inBounds(m) ? at[size_t(index(m))] : -1;
                if (j >= 0) { sum += nodes[size_t(j)].y; ++count; }
            }
            next[i] = std::max(n.floor, sum / float(count));
        }
        for (size_t i = 0; i < nodes.size(); ++i) nodes[i].y = next[i];
    }
    // ...then hold it to the steepest grade allowed: cut the high side and
    // fill the low side evenly while there is room to cut...
    for (int pass = 0; pass < 300; ++pass) {
        bool changed = false;
        for (size_t i = 0; i < nodes.size(); ++i)
            for (const Coord& d : {Coord{1, 0}, Coord{0, 1}}) {
                const Coord m = nodes[i].c + d;
                const int j = inBounds(m) ? at[size_t(index(m))] : -1;
                if (j < 0) continue;
                Node& hi = nodes[i].y > nodes[size_t(j)].y ? nodes[i] : nodes[size_t(j)];
                Node& lo = &hi == &nodes[i] ? nodes[size_t(j)] : nodes[i];
                const float over = hi.y - lo.y - kMaxStep;
                if (over <= 1e-3f) continue;
                hi.y = std::max(hi.floor, hi.y - over * 0.5f);
                lo.y += over * 0.5f;
                changed = true;
            }
        if (!changed) break;
    }
    // ...and finish by raising only, which can never put a road back under
    // the river.
    for (int pass = 0; pass < 400; ++pass) {
        bool changed = false;
        for (Node& n : nodes) {
            if (!n.moves) continue;
            for (const Coord& d : gridmath::kNeighbours4) {
                const Coord m = n.c + d;
                const int j = inBounds(m) ? at[size_t(index(m))] : -1;
                if (j < 0) continue;
                const float least = nodes[size_t(j)].y - kMaxStep;
                if (n.y < least - 1e-4f) { n.y = least; changed = true; }
            }
        }
        if (!changed) break;
    }

    // Corners are shared, so each takes the mean of the road tiles round it.
    // Along a straight that comes out level from kerb to kerb.
    const int w1 = width_ + 1;
    std::vector<uint8_t> fixed(deck_.size(), 0);
    std::vector<Coord>   edges;
    for (const Node& n : nodes)
        for (int dz = 0; dz <= 1; ++dz)
            for (int dx = 0; dx <= 1; ++dx) {
                const int x = n.c.x + dx, z = n.c.z + dz;
                const size_t k = size_t(z) * size_t(w1) + size_t(x);
                if (fixed[k]) continue;
                fixed[k] = 1;
                float sum = 0.0f; int count = 0;
                bool land = false, moves = false;
                for (int tz = z - 1; tz <= z; ++tz)
                    for (int tx = x - 1; tx <= x; ++tx) {
                        const Coord t{tx, tz};
                        if (!inBounds(t)) continue;
                        const int j = at[size_t(index(t))];
                        if (j < 0) continue;
                        const Node& o = nodes[size_t(j)];
                        sum += o.y; ++count;
                        moves |= o.moves;
                        land  |= !isBridge(t);
                    }
                if (!moves || count == 0) continue;
                const float y = sum / float(count);
                deck_[k] = y;
                if (land) grid.setCorner(x, z, y);
                edges.push_back({x, z});
            }

    // Batter the banks back, so a cutting is a slope and not a trench.
    std::vector<uint8_t> near(deck_.size(), 0);
    std::vector<Coord>   banks;
    constexpr int kBank = 3;
    for (const Coord& e : edges)
        for (int z = std::max(0, e.z - kBank); z <= std::min(depth_, e.z + kBank); ++z)
            for (int x = std::max(0, e.x - kBank); x <= std::min(width_, e.x + kBank); ++x) {
                const size_t k = size_t(z) * size_t(w1) + size_t(x);
                if (near[k] || fixed[k]) continue;
                near[k] = 1;
                bool locked = false;
                for (int tz = z - 1; tz <= z; ++tz)
                    for (int tx = x - 1; tx <= x; ++tx) {
                        const Coord t{tx, tz};
                        if (!inBounds(t)) continue;
                        const Tile& tile = grid.at(t);
                        locked |= tile.isOccupied() || tile.hasRoad() || tile.isWater();
                    }
                if (!locked) banks.push_back({x, z});
            }
    for (int pass = 0; pass < 8; ++pass)
        for (const Coord& b : banks) {
            const float mean = 0.25f * (grid.getCorner(std::max(0, b.x - 1), b.z) +
                                        grid.getCorner(std::min(width_, b.x + 1), b.z) +
                                        grid.getCorner(b.x, std::max(0, b.z - 1)) +
                                        grid.getCorner(b.x, std::min(depth_, b.z + 1)));
            grid.setCorner(b.x, b.z, lerpf(grid.getCorner(b.x, b.z), mean, 0.6f));
        }

    grid.rebuildTileHeights();
    for (const Node& n : nodes) markDirty(n.c);
}

float RoadNetwork::surfaceY(Coord c) const {
    if (!grid_ || !inBounds(c)) return 0.0f;
    if (class_[size_t(index(c))] == RoadClass::Bridge)
        return deckYAt(c, float(c.x) + 0.5f, float(c.z) + 0.5f) + kSurfaceLift;
    return grid_->get(c.x, c.z).height + kSurfaceLift;
}

float RoadNetwork::surfaceYAt(float worldX, float worldZ) const {
    if (!grid_) return 0.0f;
    const Coord c{int(std::floor(worldX)), int(std::floor(worldZ))};

    // A bridge follows its own deck, not the riverbed.
    if (inBounds(c) && class_[size_t(index(c))] == RoadClass::Bridge)
        return deckYAt(c, worldX, worldZ) + kSurfaceLift;

    // Everywhere else the carriageway is draped on the heightfield, so the
    // only height that puts a vehicle on the road rather than through it is
    // the one sampled at the point the vehicle is actually standing. Taking
    // the next tile's single height instead dropped traffic a whole tile's
    // worth of fall on a slope.
    const float ground = grid_->sampleHeight(worldX, worldZ);
    const bool onRoad = inBounds(c) && class_[size_t(index(c))] != RoadClass::None;
    return onRoad ? ground + kSurfaceLift : ground;
}

float RoadNetwork::walkYAt(float worldX, float worldZ) const {
    const float road = surfaceYAt(worldX, worldZ);
    const Coord c{int(std::floor(worldX)), int(std::floor(worldZ))};
    if (!grid_ || !inBounds(c)) return road;
    const RoadClass rc = class_[size_t(index(c))];
    if (rc == RoadClass::Shoulder) {
        const float x = worldX - float(c.x) - 0.5f, z = worldZ - float(c.z) - 0.5f; const uint8_t m = maskAt(c);
        return paved(c, x < 0 ? -1 : 1, z < 0 ? -1 : 1) && !(m != 0 && std::fabs(m & 3u ? z : x) < 0.37f) ? road + kKerb : road;
    }
    if (rc != RoadClass::Street && rc != RoadClass::Avenue) return road;
    const float half = surfaceWidth(rc) * 0.5f;
    const Vec2 at{worldX - float(c.x) - 0.5f, worldZ - float(c.z) - 0.5f};
    bool kerb = std::fabs(at.x) > half && std::fabs(at.y) > half;
    for (int d = 0; d < 4; ++d) {
        const Coord s = gridmath::kNeighbours4[size_t(d)];
        kerb = kerb || ((maskAt(c) & (1u << d)) == 0 && at.x * float(s.x) + at.y * float(s.z) > half);
    }
    return kerb ? road + kKerb : road;
}

float RoadNetwork::neighbourSurfaceY(const WorldGrid& grid, Coord n) const {
    if (classAt(n) == RoadClass::Bridge) return grid.getWaterLevel(n.x, n.z) + 0.55f;
    return grid.get(n.x, n.z).height + kSurfaceLift;
}

void RoadNetwork::refresh(const WorldGrid& grid) {
    grid_ = &grid;
    for (size_t i = 0; i < chunkDirty_.size(); ++i)
        if (chunkDirty_[i]) {
            rebuildChunk(grid, int(i));
            chunkDirty_[i] = 0;
        }
    rails_.refresh(grid, *this);
}

void RoadNetwork::rebuildChunk(const WorldGrid& grid, int chunkIndex) {
    const int cx = chunkIndex % chunksX_;
    const int cz = chunkIndex / chunksX_;
    const int minX = cx * kChunkSize, minZ = cz * kChunkSize;
    const int maxX = std::min(minX + kChunkSize, width_);
    const int maxZ = std::min(minZ + kChunkSize, depth_);

    builder_.clear();
    for (int z = minZ; z < maxZ; ++z)
        for (int x = minX; x < maxX; ++x) {
            const size_t i = size_t(index({x, z}));
            if (class_[i] == RoadClass::None) continue;
            buildTile(grid, {x, z}, class_[i], mask_[i], wear_[i]);
        }

    // Everything was laid as tarmac; sort out which bits are something else.
    const uint32_t paint = palette::RoadMarking.packed(), slab = palette::Pavement.packed(), kerb = palette::KerbFace.packed(), yellow = palette::RoadYellow.packed(), red = palette::FireKerb.packed();
    builder_.resurface([&](uint32_t colour, const Surface& s) {
        if (s.material != surfaces::AsphaltTex) return s;
        return colour == paint || colour == yellow ? surfaces::RoadPaint : colour == slab || colour == kerb || colour == red ? (age_ >= 2 ? surfaces::Sidewalk : surfaces::Paving) : s;
    });
    builder_.toMesh(chunks_[size_t(chunkIndex)]);
}

bool RoadNetwork::isRoundabout(Coord c) const {
    if (!inBounds(c) || age_ < 2) return false;
    const RoadClass rc = classAt(c);
    if (rc != RoadClass::Street && rc != RoadClass::Avenue) return false;

    const uint8_t m = mask_[size_t(index(c))];
    int ways = 0;
    for (int d = 0; d < 4; ++d) ways += (m & (1u << d)) != 0 ? 1 : 0;
    if (ways < 4) return false;
    if (const Junction j = controlAt(c).kind; j != Junction::Automatic) return j == Junction::Roundabout;

    // In America lights are the rule, and a roundabout is something you ask for.
    if (!region::uk()) return false;
    // In Britain where avenues meet always gets one, and so do some of the streets, picked by
    // position so the answer never changes under the same map.
    if (rc == RoadClass::Avenue) return true;
    const uint32_t h = (uint32_t(c.x) * 2654435761u) ^ (uint32_t(c.z) * 2246822519u);
    return ((h >> 11) % 3u) == 0u;
}

bool RoadNetwork::isSignalised(Coord c) const {
    if (age_ < 2) return false;
    const RoadClass rc = classAt(c);
    if (const Junction j = controlAt(c).kind; j != Junction::Automatic) return j == Junction::Lights && (rc == RoadClass::Street || rc == RoadClass::Avenue || rc == RoadClass::Boulevard) && waysAt(c) >= 3;
    if (rc == RoadClass::Boulevard) return waysAt(c) == 4 || (waysAt(c) == 3 && wideAlong(c, true) && wideAlong(c, false));
    return (rc == RoadClass::Street || rc == RoadClass::Avenue) && maskAt(c) == 0xF &&
           !isRoundabout(c) && !isAllWayStop(c);
}

uint8_t RoadNetwork::maskAt(Coord c) const {
    if (!inBounds(c)) return 0;
    return mask_[size_t(index(c))];
}

float RoadNetwork::drapeY(float x, float z, float lift) const {
    if (drapeFlat_) return deckYAt(drapeTile_, x, z) + kSurfaceLift + lift;
    if (drapeGrid_ == nullptr) return drapeFlatY_ + lift;
    return drapeGrid_->sampleHeight(x, z) + kSurfaceLift + lift;
}

void RoadNetwork::addDrapedRect(float cx, float cz, float sx, float sz, float lift,
                                const Color& col) {
    const float hx = sx * 0.5f, hz = sz * 0.5f;
    builder_.addQuad({cx - hx, drapeY(cx - hx, cz - hz, lift), cz - hz},
                     {cx - hx, drapeY(cx - hx, cz + hz, lift), cz + hz},
                     {cx + hx, drapeY(cx + hx, cz + hz, lift), cz + hz},
                     {cx + hx, drapeY(cx + hx, cz - hz, lift), cz - hz}, col);
}


namespace {
// Enough to read as a curve at the scale a city is viewed from, and cheap
// enough to put on every bend in a large town.
constexpr int   kArcSegments = 7;
constexpr float kKerbHeight  = RoadNetwork::kKerb;
constexpr float kUkRaise     = RoadNetwork::kPostHead.y / scale::kStreet;
// Small enough that traffic swinging wide round it still clears the kerb.
constexpr float kRoundaboutRadius = RoadNetwork::kRoundaboutRadius;
}  // namespace

Vec3 RoadNetwork::arcPoint(const Vec3& pivot, float angle, float radius, float lift) const {
    const float x = pivot.x + std::cos(angle) * radius;
    const float z = pivot.z + std::sin(angle) * radius;
    return {x, drapeY(x, z, lift), z};
}

void RoadNetwork::addGroundQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                                const Color& col) {
    // Walking an arc one way or the other flips the winding, and a
    // backface-culled road surface is a hole in the map. Decide from the
    // geometry rather than trusting the caller.
    const float turn = (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
    if (turn <= 0.0f) builder_.addQuad(a, b, c, d, col);
    else              builder_.addQuad(d, c, b, a, col);
}

void RoadNetwork::addArcBand(const Vec3& pivot, float a0, float a1, float rIn, float rOut,
                             float lift, const Color& col) {
    if (rOut <= rIn) return;
    for (int i = 0; i < kArcSegments; ++i) {
        const float b0 = lerpf(a0, a1, float(i) / kArcSegments);
        const float b1 = lerpf(a0, a1, float(i + 1) / kArcSegments);
        addGroundQuad(arcPoint(pivot, b0, rIn, lift), arcPoint(pivot, b0, rOut, lift),
                      arcPoint(pivot, b1, rOut, lift), arcPoint(pivot, b1, rIn, lift), col);
    }
}

void RoadNetwork::addArcKerb(const Vec3& pivot, float a0, float a1, float rMid, float kerbW) {
    if (rMid <= 0.01f || kerbW <= 0.02f) return;
    const float rIn = std::max(0.0f, rMid - kerbW * 0.5f), rOut = rMid + kerbW * 0.5f;

    // The top of the kerb, draped like the road beside it.
    addArcBand(pivot, a0, a1, rIn, rOut, kKerbHeight, palette::Pavement);

    // Its faces. Wound both ways: which one the road is on depends on whether
    // this is the inside or the outside of the turn.
    for (int i = 0; i < kArcSegments; ++i) {
        const float b0 = lerpf(a0, a1, float(i) / kArcSegments);
        const float b1 = lerpf(a0, a1, float(i + 1) / kArcSegments);
        for (float r : {rIn, rOut}) {
            if (r <= 0.01f) continue;
            const Vec3 p0 = arcPoint(pivot, b0, r), p1 = arcPoint(pivot, b1, r);
            const Vec3 q0 = arcPoint(pivot, b0, r, kKerbHeight);
            const Vec3 q1 = arcPoint(pivot, b1, r, kKerbHeight);
            builder_.addQuad(p0, p1, q1, q0, palette::KerbFace);
            builder_.addQuad(q0, q1, p1, p0, palette::KerbFace);
        }
    }
}

void RoadNetwork::addRoundaboutIsland(const Vec3& centre, float radius) {
    const float ground = drapeY(centre.x, centre.z);

    builder_.pushMatrix();
    builder_.translate(centre.x, ground, centre.z);

    // A kerbed ring standing proud, filled with grass, with something
    // planted in it to break the skyline of the junction.
    builder_.addCylinder(Vec3{}, radius, radius * 0.95f, kKerbHeight + 0.045f, 14,
                         palette::tint(palette::Pavement, 0.14f), false);
    builder_.addCylinder({0.0f, kKerbHeight + 0.028f, 0.0f}, radius * 0.86f, radius * 0.86f,
                         0.016f, 14, palette::hex("6FA050"), true);
    builder_.addCylinder({0.0f, kKerbHeight + 0.04f, 0.0f}, 0.024f, 0.019f, 0.17f, 5,
                         palette::hex("5A4632"), false);
    { Rng leaves(int32_t(radius * 1000.0f) + 17); builder_.pushMatrix(); builder_.translate({0.0f, kKerbHeight + 0.24f, 0.0f}); builder_.scale(0.45f); nature::foliage(builder_, {}, {0.26f, 0.30f, 0.26f}, palette::hex("4A7A40"), leaves, 26, true); builder_.popMatrix(); }
    builder_.popMatrix();

    // The give-way ring, in world space. Built under the transform above it
    // came out facing the wrong way round half the circle and vanished.
    const float rIn = radius + 0.055f, rOut = radius + 0.095f;
    for (int i = 0; i < 14; ++i) {
        const float a0 = float(i) / 14.0f * kTwoPi;
        const float a1 = a0 + kTwoPi / 14.0f * 0.58f;
        addGroundQuad(arcPoint(centre, a0, rIn,  0.013f), arcPoint(centre, a0, rOut, 0.013f),
                      arcPoint(centre, a1, rOut, 0.013f), arcPoint(centre, a1, rIn,  0.013f),
                      palette::RoadMarking);
    }
}

void RoadNetwork::stencil(const std::string& text, const Vec3& middle, const Vec3& along, const Vec3& up, const Color& col) {
    const float wide = float(text.size()) * 4.0f - 1.0f;
    strokes(text, [&](float x0, float y0, float x1, float y1) {
        const auto at = [&](float x, float y) { return drape(middle + along * ((x - wide * 0.5f) / wide) + up * (y / 5.0f - 0.5f), 0.0135f); };
        addGroundQuad(at(x0, y0), at(x1, y0), at(x1, y1), at(x0, y1), col);
    });
}

// A post on the far corner with an arm out over the road, the lights hung from it
// in yellow cases, and the name of the street you are crossing.
// The British kind: a post at the line, a black head on a white-edged board facing
// each way, and nothing over the road.
static void ukSignal(MeshBuilder& mb) {
    mb.scale(scale::kStreet); const Color pole = palette::hex("3B4046"), black = palette::hex("15181B");
    mb.addCylinder(Vec3{}, 0.020f, 0.017f, 0.76f, 8, pole, true);
    for (int back = 0; back < 2; ++back) {
        mb.pushMatrix(); if (back) mb.rotateY(180.0f); mb.translate(0.0f, kUkRaise, 0.0f);
        mb.addBox({0.0f, 0.60f, 0.026f}, {0.128f, 0.300f, 0.008f}, palette::hex("E9EBEC")); mb.addBox({0.0f, 0.60f, 0.040f}, {0.112f, 0.284f, 0.036f}, black);
        for (float y : {0.688f, 0.600f, 0.512f}) { mb.addPanel({0.0f, y, 0.0590f}, 0.070f, 0.070f, palette::hex("23272B")); mb.addBox({0.0f, y + 0.037f, 0.074f}, {0.072f, 0.007f, 0.034f}, palette::hex("0D0F11")); }
        mb.popMatrix();
    }
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.032f, 0.345f, 0.0f}, {0.022f, 0.105f, 0.055f}, black);
}

void RoadNetwork::addTrafficSignal(const Vec3& pos, float facing, const std::string& street, const Vec3* heads, int count) {
    const float ground = drapeY(pos.x, pos.z, kKerbHeight);

    builder_.pushMatrix();
    builder_.translate(pos.x, ground, pos.z);
    builder_.rotateY(facing);
    if (region::uk()) { ukSignal(builder_); builder_.popMatrix(); return; }

    const Color pole = palette::hex("8B9196"), house = palette::hex("E0A41E"), black = palette::hex("15181B");
    const float mast = kMastHead.y + 0.60f * scale::kStreet + 0.115f;
    builder_.addCylinder(Vec3{}, 0.020f, 0.016f, 0.035f, 8, pole, true);
    builder_.addCylinder(Vec3{}, 0.013f, 0.009f, mast + 0.02f, 8, pole, true);
    float reach = 0.0f; for (int i = 0; i < count; ++i) reach = std::max(reach, -heads[i].x);
    builder_.addBox({-reach * 0.55f, mast, 0.0f}, {reach * 1.12f, count > 2 ? 0.016f : 0.011f, 0.011f}, pole);

    const auto head = [&](const Vec3& at, bool hung) {
        builder_.pushMatrix(); builder_.translate(at); builder_.scale(scale::kStreet);
        if (hung) builder_.addBox({0.0f, 0.770f, 0.0f}, {0.014f, 0.10f, 0.014f}, pole);
        builder_.addBox({0.0f, 0.60f, 0.026f}, {0.128f, 0.300f, 0.008f}, black);
        builder_.addBox({0.0f, 0.60f, 0.018f}, {0.104f, 0.276f, 0.040f}, house);
        for (float y : {0.688f, 0.600f, 0.512f}) {
            builder_.addBox({0.0f, y, 0.044f}, {0.100f, 0.084f, 0.028f}, house);
            builder_.addPanel({0.0f, y, 0.0590f}, 0.070f, 0.070f, palette::hex("23272B"));
            builder_.addBox({0.0f, y + 0.037f, 0.074f}, {0.072f, 0.007f, 0.034f}, black);      // a hood
        }
        builder_.popMatrix();
    };
    for (int i = 0; i < count; ++i) head(heads[i], i > 0);

    // The green blade, read by whoever is waiting.
    if (!street.empty()) {
        const float k = 0.0078f, wide = (float(street.size()) * 4.0f - 1.0f) * k, x = kMastHead.x * 0.46f, y = mast - 0.038f;
        builder_.addBox({x, y, 0.004f}, {wide + 0.026f, 0.058f, 0.006f}, palette::hex("1C6B3F"));
        strokes(street, [&](float x0, float y0, float x1, float y1) { builder_.addPanel({x - wide * 0.5f + (x0 + x1) * 0.5f * k, y + ((y0 + y1) * 0.5f - 2.5f) * k, 0.0078f}, (x1 - x0) * k, (y1 - y0) * k, palette::hex("F4F5F2")); });
    }
    // The box for people on foot, lower down and facing across the road.
    builder_.scale(scale::kStreet);
    for (float e : {-1.0f, 1.0f}) builder_.addBox({e * 0.032f, 0.345f, 0.0f}, {0.022f, 0.105f, 0.055f}, black);

    builder_.popMatrix();
}

void RoadNetwork::addStopSign(const Vec3& pos, float facing) {
    builder_.pushMatrix(); builder_.translate(pos.x, drapeY(pos.x, pos.z, kKerbHeight), pos.z); builder_.rotateY(facing);
    const Color post = palette::hex("8B9196"), red = palette::hex("B41F1A"), white = palette::hex("F1F1EC"); const float y = 0.285f;
    if (region::uk()) {                                          // give way: a triangle on its point
        builder_.addCylinder(Vec3{}, 0.0055f, 0.0055f, 0.33f, 6, palette::hex("7C8287"), true);
        const auto three = [&](float r, float z, const Color& c, bool back) { const Vec3 a{-r * 0.87f, y + r * 0.5f, z}, b{r * 0.87f, y + r * 0.5f, z}, d{0, y - r, z}; if (back) builder_.addTriangle(b, a, d, c); else builder_.addTriangle(a, d, b, c); };
        three(0.066f, 0.0075f, red, false); three(0.045f, 0.0085f, white, false); three(0.066f, 0.0060f, palette::hex("7C8287"), true);
        const float k = 0.0024f; int row = 0; for (const char* word : {"GIVE", "WAY"}) { const std::string s = word; const float w = float(s.size()) * 4.0f - 1.0f; strokes(s, [&](float x0, float y0, float x1, float y1) { builder_.addPanel({((x0 + x1) * 0.5f - w * 0.5f) * k, y + 0.012f - 0.016f * float(row) + ((y0 + y1) * 0.5f - 2.5f) * k, 0.0094f}, (x1 - x0) * k, (y1 - y0) * k, palette::hex("16181A")); }); ++row; }
        builder_.popMatrix(); return;
    }
    builder_.addCylinder(Vec3{}, 0.0055f, 0.0055f, 0.33f, 6, post, true);
    const auto eight = [&](float r, float z, const Color& c, bool back) { const auto at = [&](int i) { const float a = (float(i) + 0.5f) * kTwoPi / 8.0f; return Vec3{std::cos(a) * r, y + std::sin(a) * r, z}; }; for (int i = 0; i < 8; ++i) if (back) builder_.addTriangle({0, y, z}, at(i + 1), at(i), c); else builder_.addTriangle({0, y, z}, at(i), at(i + 1), c); };
    eight(0.052f, 0.0075f, white, false); eight(0.047f, 0.0085f, red, false); eight(0.052f, 0.0060f, post, true);
    const float k = 0.0046f; strokes("STOP", [&](float x0, float y0, float x1, float y1) { builder_.addPanel({((x0 + x1) * 0.5f - 7.5f) * k, y + ((y0 + y1) * 0.5f - 2.5f) * k * 1.2f, 0.0096f}, (x1 - x0) * k, (y1 - y0) * k * 1.2f, white); });
    builder_.popMatrix();
}

void RoadNetwork::addHydrant(const Vec3& pos, float facing) {
    builder_.pushMatrix(); builder_.translate(pos.x, drapeY(pos.x, pos.z, kKerbHeight), pos.z); builder_.rotateY(facing);
    if (region::uk()) {                                          // under a lid in the pavement, with a yellow plate to say where
        builder_.addBox({0, 0.0015f, 0}, {0.05f, 0.003f, 0.035f}, palette::hex("5A5D5F")); builder_.addGroundedBox({0, 0, -0.045f}, {0.012f, 0.085f, 0.010f}, palette::hex("9FA3A5")); builder_.addBox({0, 0.075f, -0.039f}, {0.034f, 0.040f, 0.004f}, palette::hex("E8C21E"));
        for (float e : {-0.007f, 0.007f}) builder_.addBox({e, 0.078f, -0.0365f}, {0.0035f, 0.020f, 0.002f}, palette::hex("16181A")); builder_.addBox({0, 0.078f, -0.0365f}, {0.014f, 0.0035f, 0.002f}, palette::hex("16181A")); builder_.popMatrix(); return;
    }
    const Color red = palette::hex("C42A20"), cap = palette::hex("E8E6DE");
    builder_.addCylinder(Vec3{}, 0.0175f, 0.0175f, 0.008f, 10, red, true); builder_.addCylinder({0, 0.008f, 0}, 0.0115f, 0.0110f, 0.062f, 10, red, true); builder_.addCylinder({0, 0.068f, 0}, 0.0145f, 0.0140f, 0.007f, 10, red, true);
    builder_.addCylinder({0, 0.075f, 0}, 0.0120f, 0.0045f, 0.014f, 10, cap, true); builder_.addCylinder({0, 0.088f, 0}, 0.0035f, 0.0035f, 0.006f, 6, cap, true);
    for (float e : {-1.0f, 1.0f}) builder_.addBox({e * 0.0145f, 0.050f, 0}, {0.010f, 0.012f, 0.012f}, cap); builder_.addBox({0, 0.046f, 0.0145f}, {0.017f, 0.017f, 0.010f}, cap);
    builder_.popMatrix();
}

// The one spine a plain stretch of shoulder lies along, as the way to it.
static bool besideSpine(const RoadNetwork& roads, Coord c, Coord& in) {
    if (!roads.isShoulder(c) || roads.maskAt(c) != 0) return false; int n = 0;
    for (const Coord& s : gridmath::kNeighbours4) if (roads.isWide(c + s)) { in = s; ++n; }
    if (n != 1) return false;
    for (int e : {-1, 1}) if (!roads.isWide({c.x + in.x + in.z * e, c.z + in.z + in.x * e})) return false;
    return true;
}

bool RoadNetwork::lampAt(Coord c, Vec3& base, float& facing) const {
    if (age_ < 2) return false;
    if (Coord in; besideSpine(*this, c, in)) {
        if ((in.x != 0 ? c.z : c.x) % 3 != 1) return false; const Vec3 way{float(in.x), 0, float(in.z)};
        base = tileCentre(c, 0.0f) - way * 0.055f; base.y = surfaceYAt(base.x, base.z); facing = std::atan2(way.x, way.z) * kRad2Deg; return true;
    }
    const RoadClass rc = classAt(c);
    if (rc != RoadClass::Street && rc != RoadClass::Avenue && rc != RoadClass::Highway &&
        rc != RoadClass::Bridge) return false;
    const uint8_t mask = maskAt(c);
    const bool alongX = mask == 0x3, alongZ = mask == 0xC;
    if (!alongX && !alongZ) return false;
    const int run = alongX ? c.x : c.z;
    if (run % 3 != 1) return false;
    const float side = (run / 3) % 2 == 0 ? 1.0f : -1.0f;
    const float out = side * 0.455f;
    base = tileCentre(c, 0.0f) + (alongX ? Vec3{0.0f, 0.0f, out} : Vec3{out, 0.0f, 0.0f});
    base.y = surfaceYAt(base.x, base.z);
    facing = alongX ? (side > 0.0f ? 180.0f : 0.0f) : (side > 0.0f ? 270.0f : 90.0f);
    return true;
}

// An ordinary street or avenue with nothing but more of the same at either end.
static bool plainStretch(const RoadNetwork& roads, RoadClass rc, uint8_t mask) { (void)roads; return (rc == RoadClass::Street || rc == RoadClass::Avenue) && (mask == 0x3 || mask == 0xC); }
static uint32_t scatterOf(Coord c, uint32_t salt) { uint32_t h = uint32_t(c.x) * 73856093u ^ uint32_t(c.z) * 19349663u ^ salt * 83492791u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; return h ^ h >> 16; }

bool RoadNetwork::treeAt(Coord c, int side, Vec3& base) const {
    if (Coord in; age_ >= 2 && inBounds(c) && side == 0 && besideSpine(*this, c, in)) {
        if (scatterOf(c, 11u) % 100u >= 70u) return false; const Vec3 way{float(in.x), 0, float(in.z)}, along{way.z, 0, way.x};
        base = tileCentre(c, 0.0f) - way * 0.46f + along * (float(scatterOf(c, 5u) % 100u) * 0.0024f - 0.12f); base.y = walkYAt(base.x, base.z); return true;
    }
    if (age_ < 2 || !inBounds(c) || !plainStretch(*this, classAt(c), maskAt(c)) || scatterOf(c, 11u + uint32_t(side)) % 100u >= 62u) return false;
    const bool alongX = maskAt(c) == 0x3; const float e = side ? 1.0f : -1.0f; const Vec3 ahead = alongX ? Vec3{1, 0, 0} : Vec3{0, 0, 1}, out = alongX ? Vec3{0, 0, e} : Vec3{e, 0, 0};
    if (Vec3 hydrant; hydrantAt(c, side, hydrant)) return false;
    // Not where it would hide the lights, and not on top of a lamp post.
    for (int s : {-1, 1}) if (const Coord n{c.x + int(ahead.x) * s, c.z + int(ahead.z) * s}; !inBounds(n) || isJunction(n)) return false;
    Vec3 lamp; float facing; if (lampAt(c, lamp, facing) && dot(lamp - tileCentre(c, 0.0f), out) > 0.0f) return false;
    base = tileCentre(c, 0.0f) + out * 0.480f + ahead * (float(scatterOf(c, 5u + uint32_t(side)) % 100u) * 0.0024f - 0.12f); base.y = walkYAt(base.x, base.z);
    return true;
}

bool RoadNetwork::hydrantAt(Coord c, int side, Vec3& base) const {
    if (age_ < 2 || !inBounds(c) || !plainStretch(*this, classAt(c), maskAt(c))) return false;
    const uint32_t h = scatterOf(c, 41u); if (h % 9u != 0u || int(h >> 9 & 1u) != side) return false;
    const bool alongX = maskAt(c) == 0x3; const float e = side ? 1.0f : -1.0f;
    for (int s : {-1, 1}) if (const Coord n{c.x + (alongX ? s : 0), c.z + (alongX ? 0 : s)}; !inBounds(n) || isJunction(n)) return false;
    base = tileCentre(c, 0.0f) + (alongX ? Vec3{0.22f, 0, e} * 1.0f : Vec3{e, 0, 0.22f}); const float out = halfWidthAt(c) + 0.026f; if (alongX) base.z = float(c.z) + 0.5f + e * out; else base.x = float(c.x) + 0.5f + e * out;
    base.y = walkYAt(base.x, base.z); return true;
}

bool RoadNetwork::isAllWayStop(Coord c) const {
    if (age_ < 2 || !inBounds(c) || rails_.has(c)) return false;
    if (const Junction j = controlAt(c).kind; j != Junction::Automatic) return j == Junction::GiveWay && waysAt(c) >= 3;
    // Where two quiet streets cross, some corners make do with signs.
    if (region::uk()) return false;
    if (classAt(c) != RoadClass::Street || maskAt(c) != 0xF || scatterOf(c, 53u) % 4u != 0u) return false;
    for (const Coord& s : gridmath::kNeighbours4) if (classAt(c + s) != RoadClass::Street || isJunction(c + s)) return false;
    return true;
}

bool RoadNetwork::stopSignAt(Coord c, int d, Vec3& base, float& facing) const {
    // At a T, the stem stops. Ask for stop signs at a junction, and everybody does.
    const bool all = isAllWayStop(c); if (age_ < 2 || !inBounds(c) || (all ? waysAt(c) < 3 : waysAt(c) != 3) || isSignalised(c) || rails_.has(c)) return false;
    const RoadClass rc = classAt(c); if (rc != RoadClass::Street && rc != RoadClass::Avenue && rc != RoadClass::Boulevard) return false;
    const uint8_t m = maskAt(c); if (!(m & (1u << d)) || (!all && (m & (1u << (d ^ 1))))) return false;       // only the stem has nothing opposite
    const Coord step = gridmath::kNeighbours4[size_t(d)]; if (classAt(c + step) == RoadClass::Dirt || isJunction(c + step)) return false;
    const Vec3 out{float(step.x), 0.0f, float(step.z)}, right = Vec3{out.z, 0.0f, -out.x} * region::side();
    base = tileCentre(c, 0.0f) + out * (0.468f + setBack(c, step.x != 0)) + right * (wideAlong(c, step.x != 0) ? kWideHalf + 0.08f : 0.450f); base.y = walkYAt(base.x, base.z); facing = std::atan2(out.x, out.z) * kRad2Deg; return true;
}

void RoadNetwork::setFireLanes(const std::vector<uint8_t>& sides) {
    if (sides == fire_) return;
    for (size_t i = 0; i < class_.size(); ++i) if ((i < sides.size() ? sides[i] : 0) != (i < fire_.size() ? fire_[i] : 0)) markDirty({int(i) % width_, int(i) / width_});
    fire_ = sides;
}

int RoadNetwork::parkSide(Coord c) const {
    if (age_ < 2 || !inBounds(c) || classAt(c) != RoadClass::Street || hasCycleLane(c)) return 0;
    const uint8_t mask = maskAt(c); if (mask != 0x3 && mask != 0xC) return 0; const bool alongX = mask == 0x3;
    // Clear of the corners, where people cross.
    for (int s : {-1, 1}) { const Coord n{c.x + (alongX ? s : 0), c.z + (alongX ? 0 : s)}; if (!inBounds(n) || isJunction(n) || !isDrivable(n) || isBridge(n) || classAt(n) != RoadClass::Street) return 0; }
    return scatterOf({alongX ? c.z : c.x, alongX ? 3 : 5}, 29u) & 1u ? 1 : -1;      // the same side all the way along
}

bool RoadNetwork::bayAt(Coord c, int bay, Vec3& at, float& heading) const {
    const int side = parkSide(c); if (side == 0) return false;
    // Three to every two tiles: one in each, and one across the join.
    const bool alongX = maskAt(c) == 0x3; const Vec3 ahead = alongX ? Vec3{1, 0, 0} : Vec3{0, 0, 1}, out = alongX ? Vec3{0, 0, float(side)} : Vec3{float(side), 0, 0};
    const bool even = ((alongX ? c.x : c.z) & 1) == 0; if (bay == 1 && !even) return false; const int s = bay == 0 && even ? -1 : 1;
    if (parkSide({c.x + int(ahead.x) * s, c.z + int(ahead.z) * s}) != side) return false;
    // Never in a fire lane, or beside a hydrant.
    const auto kept = [&](Coord n) { Vec3 h; return isFireLane(n, (alongX ? 2 : 0) + (side > 0 ? 0 : 1)) || hydrantAt(n, side > 0 ? 1 : 0, h); };
    if (kept(c) || (bay == 1 && kept({c.x + int(ahead.x), c.z + int(ahead.z)}))) return false;
    at = tileCentre(c, 0.0f) + ahead * (bay == 1 ? 0.5f : even ? -0.1667f : 0.1667f) + out * (halfWidthAt(c) - 0.108f); at.y = surfaceYAt(at.x, at.z);
    const Vec3 way = Vec3{out.z, 0, -out.x} * region::side(); heading = std::atan2(way.x, way.z) * kRad2Deg;
    return true;
}

float RoadNetwork::halfWidthAt(Coord c) const { return surfaceWidth(classAt(c)) * 0.5f; }

bool RoadNetwork::signalAt(Coord c, int d, Vec3& base, float& facing) const {
    if (!isSignalised(c) || (maskAt(c) & (1u << d)) == 0) return false;
    const Coord step = gridmath::kNeighbours4[size_t(d)];
    const Vec3 out{float(step.x), 0.0f, float(step.z)};
    const Vec3 right = Vec3{out.z, 0.0f, -out.x} * region::side();         // the kerb side of somebody driving in
    // Over there on the far corner in America; at the line, on the near one, in Britain.
    base = tileCentre(c, 0.0f) - out * ((0.455f + setBack(c, step.x != 0)) * region::side()) + right * (wideAlong(c, step.x != 0) ? kWideHalf + 0.085f : 0.455f);
    base.y = walkYAt(base.x, base.z);
    facing = std::atan2(out.x, out.z) * kRad2Deg;
    return true;
}

int RoadNetwork::signalHeads(Coord c, int d, Vec3 out[4]) const {
    out[0] = kPostHead; if (region::uk()) return 1;
    if (!wideAlong(c, d < 2)) { out[1] = kMastHead; return 2; }
    const float post = kWideHalf + 0.085f; int n = 1; for (float lane : {kLaneOuter, kLaneInner, kLaneTurn}) out[n++] = {lane - post, kMastHead.y, 0.0f}; return n;
}

void RoadNetwork::addStreetLamp(const Vec3& pos, float facing) {
    builder_.pushMatrix();
    builder_.translate(pos.x, drapeY(pos.x, pos.z), pos.z);
    builder_.rotateY(facing);
    builder_.scale(scale::kStreet);
    const Color pole = palette::hex("454B52");
    builder_.addCylinder(Vec3{}, 0.02f, 0.013f, 1.0f, 6, pole, true);
    builder_.addCylinder(Vec3{}, 0.032f, 0.026f, 0.13f, 6, pole, true);
    builder_.addBox({0.0f, 1.0f, 0.1f}, {0.018f, 0.018f, 0.22f}, pole);
    builder_.addBox({0.0f, 1.002f, 0.22f}, {0.06f, 0.03f, 0.13f}, pole);
    builder_.pushSurface(surfaces::Lamp);
    builder_.addBox({0.0f, 0.982f, 0.22f}, {0.052f, 0.018f, 0.115f}, palette::hex("F3E7C8"));
    builder_.popSurface();
    builder_.popMatrix();
}

void RoadNetwork::addPavedCorner(const Vec3& pivot, float a0, float a1, float radius) {
    if (radius <= 0.01f) return;
    // Fill the whole rounded corner with pavement, then skirt it, so no
    // slivers of grass survive between the kerbstones.
    addKerbReturn(pivot, pivot, a0, a1, radius, palette::Pavement, kKerbHeight);
    for (int i = 0; i < kArcSegments; ++i) {
        const float b0 = lerpf(a0, a1, float(i) / kArcSegments);
        const float b1 = lerpf(a0, a1, float(i + 1) / kArcSegments);
        const Vec3 p0 = arcPoint(pivot, b0, radius), p1 = arcPoint(pivot, b1, radius);
        const Vec3 q0 = arcPoint(pivot, b0, radius, kKerbHeight);
        const Vec3 q1 = arcPoint(pivot, b1, radius, kKerbHeight);
        builder_.addQuad(p0, p1, q1, q0, palette::KerbFace);
        builder_.addQuad(q0, q1, p1, p0, palette::KerbFace);
    }
}

void RoadNetwork::addKerbStrip(const Vec3& from, const Vec3& to, const Vec3& inward,
                               float kerbW, bool red) {
    if (kerbW <= 0.02f) return;
    constexpr int kSteps = 4;
    const Vec3 half = inward * (kerbW * 0.5f);

    auto at = [&](float t, float side, float lift) {
        const float x = lerpf(from.x, to.x, t) + half.x * side;
        const float z = lerpf(from.z, to.z, t) + half.z * side;
        return Vec3{x, drapeY(x, z, lift), z};
    };

    for (int i = 0; i < kSteps; ++i) {
        const float t0 = float(i) / kSteps, t1 = float(i + 1) / kSteps;
        // The top of the kerb.
        addGroundQuad(at(t0, -1.0f, kKerbHeight), at(t0, 1.0f, kKerbHeight),
                      at(t1, 1.0f, kKerbHeight), at(t1, -1.0f, kKerbHeight), palette::Pavement);
        const Color face = red ? palette::FireKerb : palette::KerbFace;
        if (red) addGroundQuad(at(t0, 1.0f - 0.034f / kerbW, kKerbHeight + 0.0015f), at(t0, 1.0f, kKerbHeight + 0.0015f), at(t1, 1.0f, kKerbHeight + 0.0015f), at(t1, 1.0f - 0.034f / kerbW, kKerbHeight + 0.0015f), face);
        // The face the road sees. Both windings, because which way round it
        // ends up depends on which edge of the tile this run is on.
        const Vec3 a = at(t0, 1.0f, 0.0f), b = at(t1, 1.0f, 0.0f);
        const Vec3 c = at(t1, 1.0f, kKerbHeight), d = at(t0, 1.0f, kKerbHeight);
        builder_.addQuad(a, b, c, d, face);
        builder_.addQuad(d, c, b, a, face);
    }
}

void RoadNetwork::addKerbReturn(const Vec3& corner, const Vec3& pivot, float a0, float a1,
                                float radius, const Color& col, float lift) {
    // Fan from the inside corner out to the arc, so the notch between two
    // arms of a junction is filled except for the rounded bit by the kerb.
    if (radius <= 0.01f) return;
    const Vec3 inner{corner.x, drapeY(corner.x, corner.z, lift), corner.z};
    for (int i = 0; i < kArcSegments; ++i) {
        const Vec3 p0 = arcPoint(pivot, lerpf(a0, a1, float(i) / kArcSegments), radius, lift);
        const Vec3 p1 = arcPoint(pivot, lerpf(a0, a1, float(i + 1) / kArcSegments), radius, lift);
        const float turn = (p0.x - inner.x) * (p1.z - inner.z) -
                           (p0.z - inner.z) * (p1.x - inner.x);
        if (turn <= 0.0f) builder_.addTriangle(inner, p0, p1, col);
        else              builder_.addTriangle(inner, p1, p0, col);
    }
}

bool RoadNetwork::isBend(uint8_t mask, int& d0, int& d1) {
    int found[4]; int n = 0;
    for (int d = 0; d < 4; ++d)
        if ((mask & (1u << d)) != 0 && n < 4) found[n++] = d;
    if (n != 2) return false;
    const Coord a = gridmath::kNeighbours4[size_t(found[0])];
    const Coord b = gridmath::kNeighbours4[size_t(found[1])];
    if (a.x * b.x + a.z * b.z != 0) return false;   // straight through, not a bend
    d0 = found[0];
    d1 = found[1];
    return true;
}

void RoadNetwork::buildBend(Coord c, RoadClass rc, int d0, int d1,
                            const Vec3& centre, float width, const Color& surface) {
    (void)c;
    const Coord s0 = gridmath::kNeighbours4[size_t(d0)];
    const Coord s1 = gridmath::kNeighbours4[size_t(d1)];
    const Vec3 u{float(s0.x), 0.0f, float(s0.z)};
    const Vec3 v{float(s1.x), 0.0f, float(s1.z)};

    // The road turns about the tile corner between the two ways out, so the
    // centre line is a quarter circle of radius half a tile. Entering and
    // leaving at the edge midpoints, it meets its neighbours exactly.
    const Vec3 pivot = centre + (u + v) * 0.5f;
    const float a0 = std::atan2(-u.z, -u.x);
    float a1 = std::atan2(-v.z, -v.x);
    while (a1 - a0 >  kPi) a1 -= kTwoPi;
    while (a1 - a0 < -kPi) a1 += kTwoPi;

    const float half = width * 0.5f;
    const float rIn  = std::max(0.0f, 0.5f - half);
    const float rOut = 0.5f + half;

    addArcBand(pivot, a0, a1, rIn, rOut, 0.0f, surface);

    if (hasCycleLane(c)) for (float r : {0.5f - half + 0.066f, 0.5f + half - 0.066f}) addArcBand(pivot, a0, a1, r - 0.056f, r + 0.056f, 0.010f, palette::hex("3A7A52"));
    // Lane markings follow the curve rather than cutting the corner.
    if (rc != RoadClass::Footpath && rc != RoadClass::Dirt) {
        if (region::uk()) for (int i = 0; i < 3; ++i) addArcBand(pivot, lerpf(a0, a1, (float(i) + 0.18f) / 3.0f), lerpf(a0, a1, (float(i) + 0.82f) / 3.0f), 0.489f, 0.511f, 0.012f, palette::RoadMarking);
        else for (float r : {0.4725f, 0.5125f}) addArcBand(pivot, a0, a1, r, r + 0.015f, 0.012f, palette::RoadYellow);
    }

    if (rc != RoadClass::Dirt && rc != RoadClass::Footpath && rc != RoadClass::Highway) {
        const float kerbW = (1.0f - width) * 0.5f;
        addArcKerb(pivot, a0, a1, rOut + kerbW * 0.5f, kerbW);
        if (rIn > kerbW * 0.5f) addArcKerb(pivot, a0, a1, rIn - kerbW * 0.5f, kerbW);
    }
}

// Streets are named one way across the map and avenues the other.
static const char* kStreets[] = {"MAIN ST", "OAK ST", "ELM ST", "PARK ST", "LAKE ST", "HILL ST", "MAPLE ST", "MILL ST", "GRANT ST", "CEDAR ST", "RIVER ST", "UNION ST"};
static const char* kAvenues[] = {"FIRST AVE", "PINE AVE", "GRAND AVE", "BAY AVE", "STATE AVE", "LINDEN AVE", "MARKET AVE", "SUNSET AVE", "OCEAN AVE", "FULTON AVE", "TRAIL AVE", "CENTER AVE"};

// The striped post with an orange globe that stands either side of a zebra.
void RoadNetwork::addBeacon(const Vec3& at) {
    builder_.pushMatrix(); builder_.translate(at.x, drapeY(at.x, at.z, kKerbHeight), at.z);
    for (int i = 0; i < 8; ++i) builder_.addCylinder({0, 0.032f * float(i), 0}, 0.0058f, 0.0058f, 0.032f, 7, i % 2 ? palette::hex("16181A") : palette::hex("F0F0EC"), i == 7);
    builder_.pushSurface(surfaces::Lamp); builder_.addFacetedSphere({0, 0.272f, 0}, Vec3{0.018f, 0.018f, 0.018f}, 10, 18, palette::hex("F39A1E")); builder_.popSurface(); builder_.popMatrix();
}

void RoadNetwork::addCrossing(const Vec3& centre, const Vec3& out, float from, float reach, bool lights) {
    const Vec3 over{-out.z, 0, out.x}; const int n = std::max(8, int(std::lround(reach * 2.0f / 0.085f)));
    const auto at = [&](float o, float a) { return drape(centre + out * o + over * a, 0.013f); };
    if (region::uk() && lights) {                                // two rows of studs, not stripes
        for (int i = 0; i < n; ++i) { const float a = lerpf(-reach, reach, (float(i) + 0.5f) / float(n)); for (float o : {from - 0.008f, from + 0.120f}) addGroundQuad(at(o, a - 0.018f), at(o, a + 0.018f), at(o + 0.016f, a + 0.018f), at(o + 0.016f, a - 0.018f), palette::RoadMarking); }
        return;
    }
    for (int i = 0; i < n; ++i) { const float a = lerpf(-reach, reach, (float(i) + 0.5f) / float(n)); addGroundQuad(at(from, a - 0.025f), at(from, a + 0.025f), at(from + 0.13f, a + 0.025f), at(from + 0.13f, a - 0.025f), palette::RoadMarking); }
}

// A square of a wide avenue: tarmac all over, then pavement on whatever is not road.
void RoadNetwork::buildWide(const WorldGrid& grid, Coord c, RoadClass rc, uint8_t mask, float wear) {
    (void)grid; const Vec3 centre = tileCentre(c, 0.0f); const Color surface = surfaceColor(rc, wear), white = palette::RoadMarking, yellow = region::uk() ? palette::RoadMarking : palette::RoadYellow;
    for (float x : {-0.25f, 0.25f}) for (float z : {-0.25f, 0.25f}) addDrapedRect(centre.x + x, centre.z + z, 0.5f, 0.5f, 0.0f, surface);

    if (rc == RoadClass::Shoulder) {
        const float edge = 0.01f;                                   // where the kerb runs, out from the middle of the square
        const auto slab = [&](float x0, float z0, float x1, float z1) {
            if (x0 > x1) std::swap(x0, x1); if (z0 > z1) std::swap(z0, z1); const int nx = std::max(1, int(std::ceil((x1 - x0) / 0.26f))), nz = std::max(1, int(std::ceil((z1 - z0) / 0.26f)));
            for (int i = 0; i < nx; ++i) for (int k = 0; k < nz; ++k) addDrapedRect(centre.x + lerpf(x0, x1, (float(i) + 0.5f) / float(nx)), centre.z + lerpf(z0, z1, (float(k) + 0.5f) / float(nz)), (x1 - x0) / float(nx), (z1 - z0) / float(nz), kKerbHeight, palette::Pavement);
        };
        const auto face = [&](Vec3 a, Vec3 b, const Vec3& back, bool red) {
            red = red && !region::uk(); const Color col = red ? palette::FireKerb : palette::KerbFace; const Vec3 in = back * 0.034f;
            for (int i = 0; i < 4; ++i) {
                const Vec3 p = centre + a + (b - a) * (float(i) * 0.25f), q = centre + a + (b - a) * (float(i + 1) * 0.25f); const Vec3 p0 = drape(p), q0 = drape(q), p1 = drape(p, kKerbHeight), q1 = drape(q, kKerbHeight);
                builder_.addQuad(p0, q0, q1, p1, col); builder_.addQuad(p1, q1, q0, p0, col);
                if (red) addGroundQuad(drape(p, kKerbHeight + 0.0015f), drape(q, kKerbHeight + 0.0015f), drape(q + in, kKerbHeight + 0.0015f), drape(p + in, kKerbHeight + 0.0015f), col);
            }
        };
        // A rounded corner of pavement at (x, z), spreading towards (sx, sz).
        const auto round = [&](float x, float z, float sx, float sz, float r) {
            const float a0 = sx > 0 ? kPi : 0.0f; float a1 = sz > 0 ? -kPi * 0.5f : kPi * 0.5f; if (a0 - a1 > kPi) a1 += kTwoPi;
            addPavedCorner(centre + Vec3{x + sx * r, 0, z + sz * r}, a0, a1, r);
        };
        Coord out; const bool mouth = mask != 0 && isMouth(c, out);
        if (mouth) {
            // A street runs in here: pavement either side of it, rounded at the corner.
            const Vec3 o{float(out.x), 0, float(out.z)}, u{o.z, 0, o.x}; constexpr float half = 0.37f, r = 0.13f;
            for (float e : {-1.0f, 1.0f}) {
                const Vec3 a = u * (e * half) + o * (r - edge), b = u * (e * 0.5f) + o * 0.5f; slab(a.x, a.z, b.x, b.z);
                const Vec3 k = u * (e * half) - o * edge; round(k.x, k.z, u.x * e + o.x, u.z * e + o.z, r);
                face(u * (e * half) + o * (r - edge), u * (e * half) + o * 0.5f, u * e, false);
            }
            if (age_ >= 2 && !isWide({c.x - out.x * 2, c.z - out.z * 2})) {
                const Vec3 spine = centre - o; const bool lights = isSignalised({c.x - out.x, c.z - out.z}); addCrossing(spine, o, 0.985f, 0.34f, lights); if (region::uk() && !lights) for (float e : {-1.0f, 1.0f}) addBeacon(spine + o * 1.05f + Vec3{o.z, 0, o.x} * (e * 0.44f)); const Vec3 in = Vec3{o.z, 0, -o.x} * region::side();         // the near side of whoever drives in
                const auto line = [&](float f0, float f1, float a0, float a1, const Color& col) { addGroundQuad(drape(spine + o * f0 + in * a0, 0.012f), drape(spine + o * f0 + in * a1, 0.012f), drape(spine + o * f1 + in * a1, 0.012f), drape(spine + o * f1 + in * a0, 0.012f), col); };
                if (region::uk() && !lights) for (int k = 0; k < 4; ++k) for (float f0 : {1.180f, 1.222f}) line(f0, f0 + 0.018f, 0.040f + 0.079f * float(k), 0.090f + 0.079f * float(k), white); else line(1.202f, 1.238f, 0.035f, 0.348f, white); for (float s : {-0.020f, 0.020f}) line(1.26f, 1.5f, s - 0.0075f, s + 0.0075f, yellow);
            }
            return;
        }
        // Quarter by quarter: whichever are not within reach of a spine are pavement.
        for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
            if (!paved(c, sx, sz)) continue; const bool roadX = !paved(c, -sx, sz), roadZ = !paved(c, sx, -sz);
            // The kerb stands a little back towards the spine's side of the middle.
            const float x0 = roadX ? -edge * float(sx) : 0.0f, z0 = roadZ ? -edge * float(sz) : 0.0f, x1 = 0.5f * float(sx), z1 = 0.5f * float(sz); const float fx = float(sx), fz = float(sz);
            const auto red = [&](int dx, int dz) { for (int d = 0; d < 4; ++d) if (gridmath::kNeighbours4[size_t(d)] == Coord{dx, dz}) return isFireLane(c, d); return false; };
            if (roadX && roadZ) {
                constexpr float r = 0.20f; slab(x0 + fx * r, z0, x1, z1); slab(x0, z0 + fz * r, x0 + fx * r, z1); round(x0, z0, fx, fz, r);
                face({x0, 0, z0 + fz * r}, {x0, 0, z1}, {fx, 0, 0}, red(sx, 0)); face({x0 + fx * r, 0, z0}, {x1, 0, z0}, {0, 0, fz}, red(0, sz));
            } else {
                slab(x0, z0, x1, z1);
                if (roadX) face({x0, 0, z0}, {x0, 0, z1}, {fx, 0, 0}, red(sx, 0)); if (roadZ) face({x0, 0, z0}, {x1, 0, z0}, {0, 0, fz}, red(0, sz));
            }
        }
        // What a fire lane says, in the outside lane.
        if (Coord in; besideSpine(*this, c, in)) for (int d = 0; d < 4; ++d) if (gridmath::kNeighbours4[size_t(d)] == Coord{-in.x, -in.z} && isFireLane(c, d)) {
            const Vec3 o{-float(in.x), 0, -float(in.z)}, read{-o.z, 0, o.x}; const bool even = ((in.x != 0 ? c.z : c.x) & 1) == 0;
            if (region::uk()) { for (float q : {0.022f, 0.046f}) { const Vec3 l = centre - o * q; addDrapedRect(l.x, l.z, in.x != 0 ? 0.010f : 1.0f, in.x != 0 ? 1.0f : 0.010f, 0.012f, palette::RoadYellow); } continue; }
            const Vec3 l = centre - o * 0.115f; addDrapedRect(l.x, l.z, in.x != 0 ? 0.014f : 1.0f, in.x != 0 ? 1.0f : 0.014f, 0.012f, palette::FireKerb);
            stencil(even ? "FIRE LANE" : "NO PARKING", centre - o * 0.062f, read * (even ? 0.66f : 0.74f), o * 0.066f, white);
        }
        Vec3 lamp; float facing; if (lampAt(c, lamp, facing)) addStreetLamp(lamp, facing);
        return;
    }

    // The spine. At a junction, the crossings, the lights and nothing else.
    const int ways = waysAt(c);
    if (ways >= 3) {
        for (int d = 0; d < 4; ++d) {
            if (!(mask & (1u << d))) continue; const Coord s = gridmath::kNeighbours4[size_t(d)]; const Vec3 o{float(s.x), 0, float(s.z)};
            if (age_ >= 2 && isWide(c + s)) addCrossing(centre, o, 0.365f + setBack(c, s.x != 0), 0.95f, isSignalised(c));
            Vec3 at, heads[4]; float facing;
            if (signalAt(c, d, at, facing)) { const int n = signalHeads(c, d, heads); addTrafficSignal(at, facing, d < 2 ? kAvenues[size_t(c.x * 5 + 3) % 12] : kStreets[size_t(c.z * 5 + 1) % 12], heads, n); }
            if (stopSignAt(c, d, at, facing)) addStopSign(at, facing);
        }
        return;
    }
    if ((mask & 3u) != 0 && (mask & 12u) != 0) return;            // a bend is left plain
    const bool alongX = (mask & 3u) != 0; const Vec3 f = alongX ? Vec3{1, 0, 0} : Vec3{0, 0, 1}, side = (alongX ? Vec3{0, 0, 1} : Vec3{-1, 0, 0}) * region::side();       // `side` is the near side of somebody going along `f`
    const auto wideAt = [&](int i) { return isWide({c.x + int(f.x) * i, c.z + int(f.z) * i}); };
    const auto ahead = [&](int e) { for (int i = 1; i <= 4; ++i) { const Coord n{c.x + int(f.x) * i * e, c.z + int(f.z) * i * e}; if (!isWide(n)) return 9; if (waysAt(n) >= 3) return i; } return 9; };
    const int up = ahead(1), down = ahead(-1); if (!wideAt(1) && !wideAt(-1)) return;
    // Keep the paint clear of crossings.
    float lo = -0.5f, hi = 0.5f; const auto trim = [&](int e, int far) { if (far != 1) return 0.5f; const Coord n{c.x + int(f.x) * e, c.z + int(f.z) * e}; return 1.0f - 0.60f - setBack(n, alongX); };
    hi = trim(1, up); lo = -trim(-1, down); if (!wideAt(1)) hi = std::min(hi, 0.3f); if (!wideAt(-1)) lo = std::max(lo, -0.3f);
    const auto strip = [&](float a, float b, float at, float w, const Color& col) { if (b - a < 0.02f) return; const auto p = [&](float l, float s) { return drape(centre + f * l + side * s, 0.012f); }; addGroundQuad(p(a, at - w), p(a, at + w), p(b, at + w), p(b, at - w), col); };
    const float t = 0.0085f, turn = 0.1975f;
    for (float e : {-1.0f, 1.0f}) {
        // Between the lanes going the same way, broken white; solid close to a junction.
        const int far = e > 0 ? up : down; if (far == 1) strip(lo, hi, e * 0.5925f, t, white); else for (float s : {-0.36f, 0.14f}) strip(std::max(lo, s), std::min(hi, s + 0.22f), e * 0.5925f, t, white);
        // Beside the turning lane: yellow, solid outside and broken inside; by a junction, a white line to queue behind.
        if (far <= 2) strip(lo, hi, e * turn, t * 1.2f, white);
        else if ((e > 0 ? down : up) <= 2) for (float s : {-0.018f, 0.018f}) strip(lo, hi, e * turn + s, t, yellow);
        else { strip(lo, hi, e * (turn + 0.018f), t, yellow); for (float s : {-0.36f, 0.14f}) strip(std::max(lo, s), std::min(hi, s + 0.22f), e * (turn - 0.018f), t, yellow); }
        // A line to stop at, across all three, and arrows to say which is which.
        if (far != 1) continue; const float end = e > 0 ? hi : -lo; const auto p = [&](float l, float s) { return drape(centre + f * (e * l) + side * (e * s), 0.012f); };
        addGroundQuad(p(end - 0.018f, -0.17f), p(end - 0.018f, 0.95f), p(end + 0.018f, 0.95f), p(end + 0.018f, -0.17f), white);
        const auto arrow = [&](float at, int bend) {
            const float b = end - 0.42f; if (b < -0.62f) return; const auto quad = [&](float l0, float s0, float l1, float s1) { addGroundQuad(p(l0, at + s0), p(l0, at + s1), p(l1, at + s1), p(l1, at + s0), white); };
            const auto tip = [&](float l, float s, float dl, float ds) { const Vec3 x = p(l + dl * 0.085f, at + s + ds * 0.085f), y = p(l + ds * 0.050f, at + s - dl * 0.050f), z = p(l - ds * 0.050f, at + s + dl * 0.050f); builder_.addTriangle(x, y, z, white); builder_.addTriangle(x, z, y, white); };
            if (bend == 0) { quad(b, -0.012f, b + 0.20f, 0.012f); tip(b + 0.20f, 0, 1, 0); }
            else { quad(b, -0.012f, b + 0.20f, 0.012f); quad(b + 0.176f, 0.0f, b + 0.20f, float(bend) * 0.045f); tip(b + 0.188f, float(bend) * 0.045f, 0, float(bend)); }
        };
        const Coord n{c.x + int(f.x) * int(e), c.z + int(f.z) * int(e)}; const auto armTo = [&](const Vec3& w) { for (int d = 0; d < 4; ++d) { const Coord s = gridmath::kNeighbours4[size_t(d)]; if (std::fabs(float(s.x) - w.x) + std::fabs(float(s.z) - w.z) < 0.1f) return (maskAt(n) >> d & 1u) != 0; } return false; };
        if (armTo(side * -e)) arrow(0.0f, -1); if (armTo(f * e)) arrow(kLaneInner, 0); arrow(kLaneOuter, armTo(side * e) ? 1 : 0);
    }
}

void RoadNetwork::buildTile(const WorldGrid& grid, Coord c, RoadClass rc,
                            uint8_t mask, float wear) {
    builder_.setSurface(rc == RoadClass::Dirt ? surfaces::Ground : surfaces::Asphalt);
    float y = grid.get(c.x, c.z).height + kSurfaceLift;

    drapeGrid_  = &grid;
    drapeFlat_  = false;
    drapeFlatY_ = y;

    // Bridges sit on the water surface on piers rather than on the riverbed.
    if (rc == RoadClass::Bridge) {
        y = surfaceY(c);
        drapeFlat_  = true;
        drapeTile_  = c;
        drapeFlatY_ = y;
        buildBridgeStructure(grid, c, y);
    }

    if (rc == RoadClass::Boulevard || rc == RoadClass::Shoulder) { buildWide(grid, c, rc, mask, wear); return; }

    const Vec3 centre = tileCentre(c, y);
    const Color surface = surfaceColor(rc, wear);
    const float width = surfaceWidth(rc);

    // A bend is a curve, not two arms meeting at a right angle.
    int bendA = 0, bendB = 0;
    if (isBend(mask, bendA, bendB) && rc != RoadClass::Bridge) {
        buildBend(c, rc, bendA, bendB, centre, width, surface);
        return;
    }

    // The carriageway: a central patch, plus an arm reaching towards each
    // connected neighbour. That is what turns a dragged line into junctions.
    addDrapedRect(centre.x, centre.z, width, width, 0.0f, surface);

    for (int d = 0; d < 4; ++d) {
        if ((mask & (1u << d)) == 0) continue;
        const Coord step = gridmath::kNeighbours4[size_t(d)];

        const Vec3 dir{float(step.x), 0.0f, float(step.z)};
        const Vec3 perp{-dir.z, 0.0f, dir.x};
        const float half = width * 0.5f;

        const Vec3 inner = centre + dir * half;
        const Vec3 outer = centre + dir * 0.5f;

        // Each corner sits on the ground. The outer pair land exactly on the
        // tile edge, which is the heightmap row the neighbour starts from, so
        // the carriageway is continuous without matching heights by hand.
        builder_.addQuad(drape(inner - perp * half), drape(inner + perp * half),
                         drape(outer + perp * half), drape(outer - perp * half), surface);
    }

    // Round off the inside angle wherever two arms meet, the way a kerb
    // return does, instead of leaving a square notch at every junction.
    const float half = width * 0.5f;
    const float ret  = 0.5f - half;
    // Four ways in, on a road big enough to carry traffic, gets lights.
    const bool island     = isRoundabout(c);
    const bool signalised = isSignalised(c);
    if (island) addRoundaboutIsland(centre, kRoundaboutRadius);
    if (ret > 0.02f) {
        for (int d = 0; d < 4; ++d)
        for (int e = d + 1; e < 4; ++e) {
            if ((mask & (1u << d)) == 0 || (mask & (1u << e)) == 0) continue;
            const Coord sa = gridmath::kNeighbours4[size_t(d)];
            const Coord sb = gridmath::kNeighbours4[size_t(e)];
            const Vec3 u{float(sa.x), 0.0f, float(sa.z)};
            const Vec3 v{float(sb.x), 0.0f, float(sb.z)};
            if (std::fabs(u.x * v.x + u.z * v.z) > 0.5f) continue;   // opposite, no corner

            const Vec3 pivot = centre + (u + v) * 0.5f;
            const Vec3 inner = centre + u * half + v * half;
            const float b0 = std::atan2(-u.z, -u.x);
            float b1 = std::atan2(-v.z, -v.x);
            while (b1 - b0 >  kPi) b1 -= kTwoPi;
            while (b1 - b0 < -kPi) b1 += kTwoPi;

            addKerbReturn(inner, pivot, b0, b1, ret, surface, 0.0f);

            if (rc != RoadClass::Dirt && rc != RoadClass::Footpath &&
                rc != RoadClass::Highway) {
                addPavedCorner(pivot, b0, b1, ret);
            }
        }
    }

    // A roundabout has no stop lines across it: painting the junction
    // markings boxed the island in with a white square.
    if (signalised)
        for (int d = 0; d < 4; ++d) {
            Vec3 at; float facing;
            if (!signalAt(c, d, at, facing)) continue;
            Vec3 heads[4]; const int count = signalHeads(c, d, heads);
            addTrafficSignal(at, facing, d < 2 ? kAvenues[size_t(c.x * 5 + 3) % 12] : kStreets[size_t(c.z * 5 + 1) % 12], heads, count);
        }
    for (int d = 0; d < 4; ++d) { Vec3 at; float facing; if (stopSignAt(c, d, at, facing)) addStopSign(at, facing); }
    if (rc != RoadClass::Dirt && rc != RoadClass::Footpath && age_ >= 2 && waysAt(c) >= 3)
        for (int d = 0; d < 4; ++d) {
            // Somewhere to cross each arm: broad white bars, the way the traffic runs.
            if (!(mask & (1u << d)) || classAt(c + gridmath::kNeighbours4[size_t(d)]) == RoadClass::Dirt || isJunction(c + gridmath::kNeighbours4[size_t(d)])) continue;
            const Coord s = gridmath::kNeighbours4[size_t(d)]; const Vec3 out{float(s.x), 0, float(s.z)}, over{-out.z, 0, out.x};
            addCrossing(centre, out, 0.365f, width * 0.5f - 0.03f, signalised);
            if (region::uk() && !signalised) for (float e : {-1.0f, 1.0f}) addBeacon(centre + out * 0.43f + over * (e * 0.455f));
        }
    if (!island) buildMarkings(c, rc, mask, centre, width);
    buildKerbs(c, rc, mask, centre, width, y);

    Vec3 lamp; float facing = 0.0f;
    if (lampAt(c, lamp, facing)) addStreetLamp(lamp, facing);
}

void RoadNetwork::setControl(Coord c, const Control& to) {
    if (!inBounds(c)) return;
    if (control_.size() != class_.size()) control_.assign(class_.size(), 0);
    control_[size_t(index(c))] = uint8_t(uint32_t(to.kind) | uint32_t(to.favour & 3) << 2 | uint32_t(to.length & 3) << 4);
    markDirty(c); for (const Coord& s : gridmath::kNeighbours4) if (inBounds(c + s)) markDirty(c + s);
}

void RoadNetwork::setCycleLanes(const std::vector<uint8_t>& lanes) {
    if (lanes == cycle_) return;
    const size_t n = class_.size();
    for (size_t i = 0; i < n; ++i) if ((i < lanes.size() && lanes[i]) != (i < cycle_.size() && cycle_[i])) markDirty({int(i) % width_, int(i) / width_});
    cycle_ = lanes;
}

void RoadNetwork::buildMarkings(Coord c, RoadClass rc, uint8_t mask,
                                const Vec3& centre, float width) {
    (void)c;
    if (rc == RoadClass::Footpath || rc == RoadClass::Dirt) return;

    constexpr float kMarkLift = 0.012f;
    const Color paint = palette::RoadMarking;

    // The neighbour order is east, west, then +z, -z, so the two axes are
    // bits 0|1 and bits 2|3. Pairing them any other way makes every straight
    // tile think it is a junction and paint stop lines across itself.
    const bool ew = (mask & (1u << 0)) != 0 || (mask & (1u << 1)) != 0;
    const bool ns = (mask & (1u << 2)) != 0 || (mask & (1u << 3)) != 0;

    // Nothing is painted inside a junction. Lines on all four sides of the
    // crossing made a white box; a stop line belongs on the approach.
    if (ns && ew) return;

    auto waysAt = [&](Coord n) {
        const uint8_t m = maskAt(n);
        return int(m & 1u) + int((m >> 1) & 1u) + int((m >> 2) & 1u) + int((m >> 3) & 1u);
    };
    for (int d = 0; d < 4; ++d) {
        const Coord step = gridmath::kNeighbours4[size_t(d)];
        const Coord n = c + step;
        if ((mask & (1u << d)) == 0 || waysAt(n) < 3 || isRoundabout(n)) continue;
        if (classAt(n) == RoadClass::Dirt) continue;
        // Across the right-hand lane only: the side traffic arrives on.
        const Vec3 dir{float(step.x), 0.0f, float(step.z)};
        const Vec3 left = Vec3{-dir.z, 0.0f, dir.x} * region::side();
        const Vec3 p = centre + dir * 0.40f;
        const float in = 0.035f, out = width * 0.47f;
        if (region::uk() && !isSignalised(n)) {                  // a double broken line: give way
            for (float o : {-0.022f, 0.022f}) for (int k = 0; k < 4; ++k) { const float a = lerpf(in, out, (float(k) + 0.14f) / 4.0f), b = lerpf(in, out, (float(k) + 0.86f) / 4.0f); addGroundQuad(drape(p + left * a + dir * (o - 0.009f), kMarkLift), drape(p + left * b + dir * (o - 0.009f), kMarkLift), drape(p + left * b + dir * (o + 0.009f), kMarkLift), drape(p + left * a + dir * (o + 0.009f), kMarkLift), paint); }
            continue;
        }
        addGroundQuad(drape(p + left * in  - dir * 0.018f, kMarkLift),
                      drape(p + left * out - dir * 0.018f, kMarkLift),
                      drape(p + left * out + dir * 0.018f, kMarkLift),
                      drape(p + left * in  + dir * 0.018f, kMarkLift), paint);
    }

    const bool alongX = ew;
    if (hasCycleLane(c) && rc != RoadClass::Highway) {
        const float mid = width * 0.5f - 0.066f, wide = 0.112f;
        for (float side : {-1.0f, 1.0f}) {
            const float o = side * mid, l = side * (mid - wide * 0.5f - 0.008f);
            addDrapedRect(centre.x + (alongX ? 0.0f : o), centre.z + (alongX ? o : 0.0f), alongX ? 1.0f : wide, alongX ? wide : 1.0f, 0.010f, palette::hex("3A7A52"));
            for (float d : {-0.32f, 0.0f, 0.32f}) addDrapedRect(centre.x + (alongX ? d : l), centre.z + (alongX ? l : d), alongX ? 0.2f : 0.016f, alongX ? 0.016f : 0.2f, 0.014f, paint);
            if ((c.x + c.z) % 4 == 0) {
                // A bicycle, more or less: two wheels and a frame.
                const auto dot = [&](float a, float b, float sa, float sb) { addDrapedRect(centre.x + (alongX ? a : o + b), centre.z + (alongX ? o + b : a), alongX ? sa : sb, alongX ? sb : sa, 0.016f, paint); };
                for (float a : {-0.07f, 0.07f}) { dot(a, -0.02f, 0.05f, 0.008f); dot(a, 0.02f, 0.05f, 0.008f); dot(a - 0.024f, 0.0f, 0.008f, 0.04f); dot(a + 0.024f, 0.0f, 0.008f, 0.04f); }
                dot(0.0f, 0.0f, 0.1f, 0.009f); dot(0.03f, 0.0f, 0.009f, 0.05f);
            }
        }
    }
    // A fire lane: a red line out from the kerb, and what it says inside it.
    if (mask == 0x3 || mask == 0xC) for (int k = 0; k < 2; ++k) {
        const int d = (alongX ? 2 : 0) + k; if (!isFireLane(c, d) || hasCycleLane(c)) continue;
        const Coord s = gridmath::kNeighbours4[size_t(d)]; const Vec3 out{float(s.x), 0, float(s.z)};
        if (region::uk()) { for (float q : {0.026f, 0.050f}) { const Vec3 l = centre + out * (width * 0.5f - q); addDrapedRect(l.x, l.z, alongX ? 1.0f : 0.010f, alongX ? 0.010f : 1.0f, kMarkLift, palette::RoadYellow); } continue; }      // double yellows
        const Vec3 line = centre + out * (width * 0.5f - 0.112f);
        addDrapedRect(line.x, line.z, alongX ? 1.0f : 0.014f, alongX ? 0.014f : 1.0f, kMarkLift, palette::FireKerb);
        // Read from the road, looking at the kerb.
        const Vec3 read{-out.z, 0, out.x}; const bool even = ((alongX ? c.x : c.z) & 1) == 0;
        stencil(even ? "FIRE LANE" : "NO PARKING", centre + out * (width * 0.5f - 0.056f), read * (even ? 0.66f : 0.74f), out * 0.066f, paint);
    }
    bool nearLights = false; for (int d = 0; d < 4; ++d) if (mask & (1u << d)) nearLights = nearLights || waysAt(c + gridmath::kNeighbours4[size_t(d)]) >= 3;
    // Yellow down the middle: broken where you may pass, a solid pair where you may not.
    const Color middle = region::uk() ? palette::RoadMarking : palette::RoadYellow; if (region::uk()) nearLights = false;
    const int dashes = rc == RoadClass::Highway || rc == RoadClass::Avenue || nearLights ? 0 : region::uk() ? 3 : 2;
    const float dashLen = 0.9f / (float(std::max(1, dashes)) * 2.0f);

    if (parkSide(c) == 0) for (int i = 0; i < dashes; ++i) {
        const float offset = -0.45f + (float(i) * 2.0f + 0.5f) * dashLen;
        const Vec3 p = centre + (alongX ? Vec3{offset, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, offset});
        addDrapedRect(p.x, p.z, alongX ? dashLen : 0.022f, alongX ? 0.022f : dashLen,
                      kMarkLift, middle);
    }

    // Avenues and highways get the pair all the way; highways get white edges too.
    if (rc == RoadClass::Avenue || rc == RoadClass::Highway || (nearLights && parkSide(c) == 0)) {
        for (float side : {-0.020f, 0.020f})
            addDrapedRect(centre.x + (alongX ? 0.0f : side), centre.z + (alongX ? side : 0.0f),
                          alongX ? 1.0f : 0.015f, alongX ? 0.015f : 1.0f, kMarkLift, middle);
    }
    if (rc == RoadClass::Highway) {
        const float edge = width * 0.42f;
        const Vec3 a = centre + (alongX ? Vec3{0.0f, 0.0f,  edge} : Vec3{ edge, 0.0f, 0.0f});
        const Vec3 b = centre + (alongX ? Vec3{0.0f, 0.0f, -edge} : Vec3{-edge, 0.0f, 0.0f});
        addDrapedRect(a.x, a.z, alongX ? 1.0f : 0.024f, alongX ? 0.024f : 1.0f, kMarkLift, paint);
        addDrapedRect(b.x, b.z, alongX ? 1.0f : 0.024f, alongX ? 0.024f : 1.0f, kMarkLift, paint);
    }
}

void RoadNetwork::buildKerbs(Coord c, RoadClass rc, uint8_t mask,
                             const Vec3& centre, float width, float y) {
    (void)c; (void)y;
    if (rc == RoadClass::Dirt || rc == RoadClass::Footpath || rc == RoadClass::Highway) return;

    const float half  = width * 0.5f;
    const float kerbW = (1.0f - width) * 0.5f;
    if (kerbW <= 0.02f) return;

    for (int d = 0; d < 4; ++d) {
        if ((mask & (1u << d)) != 0) continue;   // road this way, so no kerb
        const Coord step = gridmath::kNeighbours4[size_t(d)];
        const Vec3 dir{float(step.x), 0.0f, float(step.z)};
        const Vec3 along{-dir.z, 0.0f, dir.x};
        const Vec3 line = centre + dir * (half + kerbW * 0.5f);
        // Run the full width of the tile so it meets its neighbours' kerbs.
        Vec3 h; const bool lane = isFireLane(c, d), hydrant = hydrantAt(c, d % 2 == 0 ? 1 : 0, h) && ((mask == 0x3) == (d >= 2));
        addKerbStrip(line - along * 0.5f, line + along * 0.5f, dir * -1.0f, kerbW, (lane || hydrant) && !region::uk());
        if (hydrant) addHydrant(h, std::atan2(-dir.x, -dir.z) * kRad2Deg);
    }
}

void RoadNetwork::addDrapedPrism(float x0, float z0, float x1, float z1, float lo, float hi,
                                 const Color& col) {
    const Vec3 a0{x0, drapeY(x0, z0, lo), z0}, b0{x1, drapeY(x1, z0, lo), z0};
    const Vec3 c0{x1, drapeY(x1, z1, lo), z1}, d0{x0, drapeY(x0, z1, lo), z1};
    const Vec3 up{0.0f, hi - lo, 0.0f};
    const Vec3 a1 = a0 + up, b1 = b0 + up, c1 = c0 + up, d1 = d0 + up;
    builder_.addQuad(d1, c1, b1, a1, col);
    builder_.addQuad(a0, b0, c0, d0, col.shaded(0.7f));
    builder_.addQuad(d0, c0, c1, d1, col);
    builder_.addQuad(b0, a0, a1, b1, col);
    builder_.addQuad(c0, b0, b1, c1, col.shaded(0.92f));
    builder_.addQuad(a0, d0, d1, a1, col.shaded(0.92f));
}

void RoadNetwork::buildBridgeStructure(const WorldGrid& grid, Coord c, float deckY) {
    const float bed = grid.get(c.x, c.z).height;
    const Vec3 centre = tileCentre(c, deckY);
    const float x = float(c.x), z = float(c.z);

    builder_.pushSurface(surfaces::OldConcrete);
    addDrapedPrism(x, z, x + 1.0f, z + 1.0f, -0.2f, -0.02f, palette::Concrete);

    // A parapet wherever the deck does not carry on into another road.
    constexpr float t = 0.07f;
    if (!hasRoad({c.x + 1, c.z})) addDrapedPrism(x + 1 - t, z, x + 1, z + 1, -0.02f, 0.13f, palette::Concrete);
    if (!hasRoad({c.x - 1, c.z})) addDrapedPrism(x, z, x + t, z + 1, -0.02f, 0.13f, palette::Concrete);
    if (!hasRoad({c.x, c.z + 1})) addDrapedPrism(x, z + 1 - t, x + 1, z + 1, -0.02f, 0.13f, palette::Concrete);
    if (!hasRoad({c.x, c.z - 1})) addDrapedPrism(x, z, x + 1, z + t, -0.02f, 0.13f, palette::Concrete);

    // A pier every few tiles, down to the bed.
    if (((c.x + c.z) % 3) == 0) {
        const float height = deckY - bed;
        if (height > 0.4f)
            builder_.addCylinder({centre.x, bed, centre.z}, 0.17f, 0.15f, height - 0.2f, 10,
                                 palette::ConcreteDark, false);
    }
    builder_.popSurface();
}

float RoadNetwork::traversalCost(Coord c, bool onFoot) const {
    const RoadClass rc = classAt(c);
    if (rc == RoadClass::None) return onFoot ? 2.6f : 1e9f;   // off-road: walkable, undrivable
    if (!onFoot && rc == RoadClass::Footpath) return 1e9f;

    const float speed = onFoot ? std::min(1.6f, speedLimit(c)) : speedLimit(c);
    const float base  = 1.0f / std::max(0.2f, speed);
    // Congestion is squared so a nearly-full road becomes sharply unattractive
    // and traffic diverts before it gridlocks.
    const float jam = congestionAt(c);
    return base * (1.0f + jam * jam * 4.0f);
}

void RoadNetwork::forEachNeighbour(Coord c, bool onFoot,
                                   const std::function<void(Coord)>& visit) const {
    for (const Coord& step : gridmath::kNeighbours4) {
        const Coord n = c + step;
        if (!inBounds(n) || (hasRoad(c) && !(maskAt(c) >> (&step - &gridmath::kNeighbours4[0]) & 1u))) continue;
        if (onFoot ? isWalkable(n) : isDrivable(n)) visit(n);
    }
}

void RoadNetwork::draw() const {
    for (const Mesh& m : chunks_) m.drawIfSeen();
    rails_.draw();
}

RoadClass RoadNetwork::classForTool(const std::string& buildingId) {
    if (buildingId == "road_dirt")    return RoadClass::Dirt;
    if (buildingId == "road_street")  return RoadClass::Street;
    if (buildingId == "road_avenue")  return RoadClass::Avenue;
    if (buildingId == "road_boulevard") return RoadClass::Boulevard;
    if (buildingId == "road_highway") return RoadClass::Highway;
    if (buildingId == "road_bridge")  return RoadClass::Bridge;
    if (buildingId == "path_foot")    return RoadClass::Footpath;
    return RoadClass::None;
}

} // namespace cityscape
