// ---------------------------------------------------------------------------
//  Roads: the data, the geometry, and the graph traffic drives on.
//
//  Each tile stores a class and a four-bit connection mask, and the mesh for a
//  tile is chosen from that mask -- so dragging a road automatically produces
//  corners, T-junctions and crossroads without the player placing a single
//  special piece.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/rail_network.h"
#include "render/mesh.h"
#include "world/grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cityscape {
struct SaveAccess;

enum class RoadClass : uint8_t {
    None = 0, Footpath, Dirt, Street, Avenue, Highway, Bridge,
    // A wide avenue is three squares across. Traffic keeps to the middle one, the
    // spine; the outer lanes and the pavements spread over a shoulder either side.
    Boulevard, Shoulder, Count
};

class RoadNetwork {
    friend struct SaveAccess;
public:
    static constexpr int   kChunkSize  = 24;
    static constexpr float kSurfaceLift = 0.045f;
    static constexpr float kKerb = 0.036f;             // how far the pavement stands up

    void initialise(const WorldGrid& grid);
    // Streets with a painted cycle lane, one byte a tile. Rebuilds what changed.
    void setCycleLanes(const std::vector<uint8_t>& lanes);
    bool hasCycleLane(Coord c) const { return !cycle_.empty() && inBounds(c) && cycle_[size_t(index(c))] != 0; }

    // --- wide avenues: two lanes each way and one in the middle to turn from ---
    static constexpr float kLaneTurn = 0.0f, kLaneInner = 0.395f, kLaneOuter = 0.79f, kWideHalf = 0.99f, kWideWalk = 1.25f;
    bool  isWide(Coord c) const { return classAt(c) == RoadClass::Boulevard; }
    bool  isShoulder(Coord c) const { return classAt(c) == RoadClass::Shoulder; }
    // Where traffic bound for this tile actually goes: the middle of a wide avenue, for its edges.
    Coord spineOf(Coord c) const;
    // Whether the road through a junction running along x (or z) is a wide one.
    bool  wideAlong(Coord c, bool alongX) const { return isWide(c) && (alongX ? isWide({c.x + 1, c.z}) || isWide({c.x - 1, c.z}) : isWide({c.x, c.z + 1}) || isWide({c.x, c.z - 1})); }
    // Tidies wide avenues that stop short of what they were meant to join: the last
    // squares become an ordinary avenue that does.
    void  settleWide(WorldGrid& grid);
    // How much further back than usual to stop for a junction, coming along x (or z).
    float setBack(Coord c, bool alongX) const { return wideAlong(c, !alongX) ? kWideHalf - 0.37f : 0.0f; }
    // How far from the middle people walk, beside the road that runs along x (or z).
    float walkLane(Coord c, bool alongX, float usual) const { return wideAlong(c, alongX) ? kWideWalk : usual; }

    int tileCount() const { return tileCount_; }

    // The railway shares the ground with the streets, so it is kept here.
    RailNetwork&       rails()       { return rails_; }
    const RailNetwork& rails() const { return rails_; }
    // Level crossings with a train coming. Set afresh every step.
    void openCrossings() { shut_.clear(); }
    void closeCrossing(Coord c) { shut_.push_back(c); }
    bool isCrossingShut(Coord c) const { for (const Coord& s : shut_) if (s == c) return true; return false; }

    RoadClass classAt(Coord c) const;
    bool  hasRoad(Coord c)    const { return classAt(c) != RoadClass::None; }
    // Which ways out this tile has, as the four-bit mask the mesh is chosen from.
    uint8_t maskAt(Coord c) const;

    // True where four ways meet on a road big enough to be worth islanding.
    // Traffic circulates round these instead of stopping at lights, so the
    // agents need to know as well as the mesh builder.
    bool isRoundabout(Coord c) const;
    static constexpr float kRoundaboutRadius = 0.17f;
    // What the player has asked for at a junction, if anything.
    enum class Junction : uint8_t { Automatic = 0, Lights, Roundabout, GiveWay };
    struct Control { Junction kind = Junction::Automatic; int favour = 0, length = 0; };    // favour: 1 east-west, 2 north-south. length: 1 quick, 2 long
    Control controlAt(Coord c) const { const uint8_t v = inBounds(c) && !control_.empty() ? control_[size_t(index(c))] : uint8_t(0); return {Junction(v & 3u), (v >> 2) & 3, (v >> 4) & 3}; }
    void setControl(Coord c, const Control& to);
    int  waysAt(Coord c) const { const uint8_t m = maskAt(c); return int(m & 1u) + int((m >> 1) & 1u) + int((m >> 2) & 1u) + int((m >> 3) & 1u); }
    bool isJunction(Coord c) const { return isDrivable(c) && waysAt(c) >= 3; }
    // A crossroads with lights on it.
    bool isSignalised(Coord c) const;
    bool  isDrivable(Coord c) const;
    bool  isWalkable(Coord c) const;
    float speedLimit(Coord c) const;
    float capacity(Coord c)   const;
    bool  allowsFrontage(Coord c) const;

    float trafficAt(Coord c)    const;
    float congestionAt(Coord c) const;
    void  reportTraffic(Coord c, float amount);
    void  decayTraffic(float deltaTime);

    bool place(WorldGrid& grid, Coord c, RoadClass roadClass);
    bool remove(WorldGrid& grid, Coord c);
    void clearAll(WorldGrid& grid);

    // Cost of moving onto a tile, in seconds. Congestion makes a tile
    // expensive, which is what makes traffic route around a jam rather than
    // queueing into it forever.
    float traversalCost(Coord c, bool onFoot) const;
    void  forEachNeighbour(Coord c, bool onFoot, const std::function<void(Coord)>& visit) const;

    // Cuts and fills the land so roads run at a gentle grade, clear of water,
    // with bridges meeting the banks. Only `movable` tiles change; roads
    // already there and ground under buildings are what it ties in to.
    void  grade(WorldGrid& grid, const std::vector<Coord>& movable);
    void  markAllDirty();
    void  markDirty(Coord c);
    // Steepest step between neighbouring road tiles, and how many land tiles
    // sit below the water beside them.
    struct GradeReport { float steepest = 0.0f; int flooded = 0; };
    GradeReport gradeReport(const WorldGrid& grid) const;

    // Where a street lamp stands on this tile, if it has one, and which way
    // its arm reaches. Every third tile of a straight street, sides alternating.
    bool  lampAt(Coord c, Vec3& base, float& facing) const;
    // A tree at the back of the pavement; `side` is 0 or 1.
    bool  treeAt(Coord c, int side, Vec3& base) const;
    // Which side cars are left on, down a quiet street: 1 or -1, or 0 where nobody may.
    int   parkSide(Coord c) const;
    // A space at the kerb. A car in it faces the way that side drives.
    static constexpr int kBays = 2;
    bool  bayAt(Coord c, int bay, Vec3& at, float& heading) const;
    float halfWidthAt(Coord c) const;                    // of the carriageway, kerb to centre
    // Kerbs kept clear for the fire engine, one bit a side in the order of the four
    // neighbours. Painted red, and nobody parks there.
    void  setFireLanes(const std::vector<uint8_t>& sides);
    bool  isFireLane(Coord c, int d) const { return age_ >= 2 && !fire_.empty() && inBounds(c) && (fire_[size_t(index(c))] >> d & 1u); }
    // A fire hydrant at the kerb; `side` is 0 or 1, as for trees.
    bool  hydrantAt(Coord c, int side, Vec3& base) const;
    // The octagon that faces whoever comes up the stem of a T.
    bool  isAllWayStop(Coord c) const;
    bool  stopSignAt(Coord c, int d, Vec3& base, float& facing) const;
    // The heads of a signal, from the foot of its post: over the lane, and on the post.
    static constexpr Vec3 kMastHead{-0.285f, 0.31f, 0.0f}, kPostHead{0.0f, 0.02f, 0.0f};
    // The signal that faces traffic arriving along arm `d` of a junction: on
    // the far corner, with an arm out over the lane.
    bool  signalAt(Coord c, int d, Vec3& base, float& facing) const;
    // Its heads, one to a lane and one on the post. Returns how many.
    int   signalHeads(Coord c, int d, Vec3 out[4]) const;
    float surfaceY(Coord c) const;
    // Dirt tracks and cobbles have no lamps, lights or roundabouts.
    void setAge(int age) { if (age != age_) { age_ = age; markAllDirty(); } }
    bool  isBridge(Coord c) const { return classAt(c) == RoadClass::Bridge; }
    // The height of whatever a vehicle is standing on at an exact position:
    // the draped carriageway, a bridge deck, or bare ground. Per-tile heights
    // are not enough now that roads follow the terrain between tiles.
    float surfaceYAt(float worldX, float worldZ) const;
    // The same for somebody on foot, who steps up on to the pavement.
    float walkYAt(float worldX, float worldZ) const;

    void refresh(const WorldGrid& grid);   // rebuilds any dirty chunks
    void draw() const;

    static RoadClass classForTool(const std::string& buildingId);

private:
    void  refreshMasksAround(Coord c);
    void  refreshMask(Coord c);
    void  setClass(WorldGrid& grid, Coord c, RoadClass rc);
    bool  roomForWide(const WorldGrid& grid, Coord c) const;
    // Whether a side street runs in across this shoulder from direction `out`.
    bool  isMouth(Coord c, Coord& out) const;
    // Which quarters of a shoulder are carriageway, and whether a point on it is pavement.
    bool  paved(Coord c, int sx, int sz) const;
    void  buildWide(const WorldGrid& grid, Coord c, RoadClass rc, uint8_t mask, float wear);
    void  addCrossing(const Vec3& centre, const Vec3& out, float from, float reach, bool lights);
    void  addBeacon(const Vec3& at);
    void  rebuildChunk(const WorldGrid& grid, int index);
    void  buildTile(const WorldGrid& grid, Coord c, RoadClass rc, uint8_t mask, float wear);
    void  buildMarkings(Coord c, RoadClass rc, uint8_t mask, const Vec3& centre, float width);
    void  buildKerbs(Coord c, RoadClass rc, uint8_t mask, const Vec3& centre, float width, float y);

    // Draping. A road tile is not flat: its surface follows the terrain under
    // it, or the ground falls away beneath the downhill edge and the
    // carriageway hangs in the air like a diving board. These hold whatever
    // the tile being built needs, so the helpers below can sample it.
    int age_ = 4;
    const WorldGrid* drapeGrid_ = nullptr;
    bool             drapeFlat_ = false;   // bridges: a level deck, not terrain
    float            drapeFlatY_ = 0.0f;
    Coord            drapeTile_{};

    // Ground height at a world position, plus the surface lift.
    float drapeY(float x, float z, float lift = 0.0f) const;
    Vec3  drape(const Vec3& p, float lift = 0.0f) const {
        return {p.x, drapeY(p.x, p.z, lift), p.z};
    }
    // An axis-aligned patch whose four corners each sit on the ground.
    void  addDrapedRect(float cx, float cz, float sx, float sz, float lift, const Color& col);

    // Curves. A road that turns should turn, not step: a bend is an arc
    // swept about the tile corner it turns around, and a junction's inner
    // angles are rounded off the same way a real kerb return is.
    Vec3  arcPoint(const Vec3& pivot, float angle, float radius, float lift = 0.0f) const;
    // A quad wound so it faces the sky whichever way round the caller gave it.
    void  addGroundQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                        const Color& col);
    void  addArcBand(const Vec3& pivot, float a0, float a1, float rIn, float rOut,
                     float lift, const Color& col);
    void  addArcKerb(const Vec3& pivot, float a0, float a1, float rMid, float kerbW);
    // A kerb that follows the ground along a straight run. A flat slab on a
    // slope is half buried at one end and hanging at the other, which is what
    // broke the pavement into pieces.
    void  addKerbStrip(const Vec3& from, const Vec3& to, const Vec3& inward, float kerbW, bool red = false);
    // The island in the middle of a roundabout, kerbed and planted.
    void  addRoundaboutIsland(const Vec3& centre, float radius);
    // A signal head on a pole, facing the given heading in degrees.
    void  addTrafficSignal(const Vec3& pos, float facing, const std::string& street, const Vec3* heads, int count);
    void  addStopSign(const Vec3& pos, float facing);
    void  addHydrant(const Vec3& pos, float facing);
    // Letters laid on the road. `along` runs the way they are read, `up` to their tops; both in metres of map.
    void  stencil(const std::string& text, const Vec3& middle, const Vec3& along, const Vec3& up, const Color& col);
    void  addStreetLamp(const Vec3& pos, float facing);
    // A junction's rounded corner, paved all the way in.
    void  addPavedCorner(const Vec3& pivot, float a0, float a1, float radius);
    // The wedge left over in a junction's corner, with its inner angle rounded.
    void  addKerbReturn(const Vec3& corner, const Vec3& pivot, float a0, float a1,
                        float radius, const Color& col, float lift);
    // True when the tile is a plain bend, and the two ways out if so.
    static bool isBend(uint8_t mask, int& d0, int& d1);
    void  buildBend(Coord c, RoadClass rc, int d0, int d1, const Vec3& centre,
                    float width, const Color& surface);
    void  buildBridgeStructure(const WorldGrid& grid, Coord c, float deckY);
    float neighbourSurfaceY(const WorldGrid& grid, Coord n) const;

    int index(Coord c) const { return c.z * width_ + c.x; }
    bool inBounds(Coord c) const {
        return c.x >= 0 && c.z >= 0 && c.x < width_ && c.z < depth_;
    }

    int width_ = 0, depth_ = 0;
    std::vector<RoadClass> class_;
    // Bridge deck height at each heightmap corner a bridge touches.
    std::vector<float>     deck_;
    float deckYAt(Coord c, float x, float z) const;
    void  addDrapedPrism(float x0, float z0, float x1, float z1, float lo, float hi,
                         const Color& col);
    std::vector<uint8_t>   cycle_, control_, fire_;
    std::vector<uint8_t>   mask_;
    std::vector<float>     wear_;      // 0-1, rises with traffic, drives the worn look
    std::vector<float>     traffic_;   // smoothed volume per tile, for the overlay

    RailNetwork rails_;
    std::vector<Coord> shut_;
    std::vector<Mesh>    chunks_;
    std::vector<uint8_t> chunkDirty_;
    int chunksX_ = 0, chunksZ_ = 0;
    int tileCount_ = 0;

    MeshBuilder builder_;
    const WorldGrid* grid_ = nullptr;   // borrowed, for geometry queries
};

} // namespace cityscape
