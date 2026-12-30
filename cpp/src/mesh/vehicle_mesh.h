// ---------------------------------------------------------------------------
//  Everything that moves.
//
//  Vehicles are built facing +Z, so an agent only has to point its transform
//  down the road and the model faces the right way.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

namespace cityscape {

enum class VehicleKind : uint8_t {
    Car = 0, Van, Pickup, Bus, Truck, Tractor,
    PoliceCar, FireEngine, Ambulance, Taxi, Harvester,
    Hatchback, Estate, Suv, Sports, Motorbike, SchoolBus, BoxTruck, Tipper, Tanker, Refuse,
    // The front half of an articulated lorry, and what it can pull.
    TractorUnit, TrailerContainer, TrailerTanker, TrailerCurtain, TrailerTimber,
    // From other ages.
    HorseCart, VintageCar, HoverCar, Count
};

namespace vehiclemesh {

// `detail` 0 is for vehicles that are part of a building, parked for good.
void build(MeshBuilder& mb, VehicleKind kind, int32_t seed, int detail = 1);

// The makes of car there are, and a seed that gives one of a make: `which` for another colour.
int makes();
inline bool gCrewed = false;                          // whether to build it with somebody in it
int32_t seedOf(VehicleKind kind, int variant);        // the ones in the streets
bool electric(VehicleKind kind, int32_t seed);
bool sporty(VehicleKind kind, int32_t seed);
const char* modelOf(VehicleKind kind, int make);
int makeOf(VehicleKind kind, int32_t seed);
const char* makeName(int make);
Color makeColour(int make);
int32_t seedFor(VehicleKind kind, int make, int which);

// The wheels of the vehicle built last: which corners they are, whether they
// steer, where the hub is and how big.
struct Wheel { uint32_t from, to; bool steers; Vec3 hub; float radius; };
const std::vector<Wheel>& turning();

// Rough length in world units, for spacing agents along a road.
float length(VehicleKind kind);
// The modelled length, before the display scale is applied.
float rawLength(VehicleKind kind);

} // namespace vehiclemesh
} // namespace cityscape
