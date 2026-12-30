// ---------------------------------------------------------------------------
//  The airport, the emergency stations and the industrial buildings: the ones
//  people know by sight, so each is modelled as itself.
// ---------------------------------------------------------------------------
#pragma once

#include "math/rng.h"
#include "render/mesh.h"

#include <string>

namespace cityscape::buildingmesh {

// Shared with the rest of the building models.
namespace parts {
void block(MeshBuilder& mb, const Vec3& at, const Vec3& size, int floors, const Color& wall, float density, bool cornice);
void glassBlock(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& glass, const Color& frame);
void clutter(MeshBuilder& mb, const Vec3& foot, float y, Rng& rng);
}

namespace landmarks {
void runway(MeshBuilder& mb, const Vec3& foot);
// Two stands; one has an aircraft on it and the other is left for arrivals.
void apron(MeshBuilder& mb, const Vec3& foot, int32_t seed);
// Which side of the middle the free stand is: -1 or 1, and how far out.
inline float freeStand(int32_t seed) { return (seed & 1) ? -1.45f : 1.45f; }
void departures(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void ferryTerminal(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void harbour(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void terminal(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void hangar(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void controlTower(MeshBuilder& mb, const Vec3& foot, Rng& rng);
// Grazing behind a fence or a wall, or rows of fruit trees.
void field(MeshBuilder& mb, const Vec3& foot, const std::string& id, Rng& rng);
void hotel(MeshBuilder& mb, const Vec3& foot, int floors, Rng& rng);
void charger(MeshBuilder& mb, const Vec3& at, float turn, float m);        // for electric cars
void carPark(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void policeStation(MeshBuilder& mb, const Vec3& foot, int floors, Rng& rng);
void fireStation(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void warehouse(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void factory(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void bigBox(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void coalPlant(MeshBuilder& mb, const Vec3& foot, Rng& rng);
// An open-air bowl with a covered stage, and a park bandstand.
void concertArena(MeshBuilder& mb, const Vec3& foot, Rng& rng);
void bandstand(MeshBuilder& mb, const Vec3& foot, Rng& rng);
// Where the crowd stands and where the band plays, in the building's own frame.
struct StageFloor { float width, depth, front, y, stage, stageY, lights; };
StageFloor stageFloor(bool arena, const Vec3& foot);
void busDepot(MeshBuilder& mb, const Vec3& foot, Rng& rng);
}
} // namespace cityscape::buildingmesh
