// ---------------------------------------------------------------------------
//  Everything afloat: rowing boats and sails on the lakes, narrowboats on the
//  rivers, and motor boats, trawlers, ferries and container ships at sea.
//  They keep to water deep and wide enough for them, go under a bridge only
//  if they fit, and call at docks.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_registry.h"
#include "math/rng.h"
#include "render/actor_batch.h"
#include "render/particles.h"
#include "world/grid.h"

#include <cstdint>
#include <vector>

namespace cityscape {

enum class BoatKind : uint8_t { Rowing = 0, Sailing, Narrowboat, Motorboat, Trawler, Ferry, Container, Destroyer, Submarine, Count };

namespace boatmesh {
void build(MeshBuilder& mb, BoatKind kind, int32_t seed);    // floating at y=0, bow to +Z
float length(BoatKind kind);
}

class Boats {
public:
    void initialise(int32_t seed);
    // Finds the water again and keeps a fleet to suit it. Cheap when nothing
    // has changed.
    void follow(const WorldGrid& grid, const BuildingRegistry& buildings);
    void update(const WorldGrid& grid, float dt, float wind);
    void draw() const { batch_.draw(); }
    // Wakes, funnel smoke and navigation lights.
    void effects(Particles& p, float night) const;

    int count() const { return int(fleet_.size()); }
    int countOf(BoatKind k) const;
    // How many are off the deep water they need: a check, always nought.
    int aground(const WorldGrid& grid) const;
    struct Sighting { BoatKind kind; Vec3 at; };
    std::vector<Sighting> sightings() const;

private:
    struct Boat {
        BoatKind kind; int look; int32_t body; Vec3 at; float heading, speed, wait, phase; float sunk = 0;
        std::vector<Coord> way; size_t next = 0;
    };
    struct Body { std::vector<Coord> tiles; int widest = 0; bool sea = false; std::vector<Coord> docks, piers, yards; };

    bool fits(BoatKind k, Coord c) const;
    bool route(Boat& b, Coord to);
    void survey(const WorldGrid& grid, const BuildingRegistry& buildings);
    int  room(Coord c) const { return c.x < 0 || c.z < 0 || c.x >= width_ || c.z >= depth_ ? 9 : room_[size_t(c.z * width_ + c.x)]; }

    ActorBatch batch_;
    int models_[int(BoatKind::Count)][3] = {};
    std::vector<Boat> fleet_;
    std::vector<Body> bodies_;
    std::vector<uint8_t> room_;         // tiles to the nearest shore, up to 9
    std::vector<uint8_t> bridge_;
    std::vector<int32_t> bodyOf_;
    uint32_t print_ = 0;                // of the map the survey was made from
    int width_ = 0, depth_ = 0;
    float clock_ = 0.0f;
    Rng rng_{1};
};

} // namespace cityscape
