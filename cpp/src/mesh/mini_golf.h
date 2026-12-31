// The mini golf course: nine holes, described once for the mesh and for the game.
// A hole is a few strips of felt with boards round the outside, and things in the
// way. Everything is in the plot's own space; x across, z down it.
#pragma once

#include "render/mesh.h"

#include <vector>

namespace cityscape::minigolf {

struct Rect { float x0, z0, x1, z1; bool holds(float x, float z, float in = 0) const { return x > x0 + in && x < x1 - in && z > z0 + in && z < z1 - in; } };
struct Peg  { float x, z, r; };
enum class Feature { None, Windmill, Bridge, Castle, Volcano, Lighthouse };
struct Hole { const char* name; int par; std::vector<Rect> felt, boxes, water; std::vector<Peg> pegs; Vec3 tee, cup, at; Feature feature = Feature::None; };

constexpr float kFloor = 0.050f, kBall = 0.0062f, kCup = 0.0145f;
const std::vector<Hole>& holes();

extern float gClock;                       // turns the sails and moves the barrier; the rides wind it on
Mat4  sails(float clock);                  // where the windmill's sails are, and the barrier
Mat4  barrier(float clock);
void  sailsMesh(MeshBuilder& mb);
void  barrierMesh(MeshBuilder& mb);

// Rolls a ball for a moment. What it touched on the way.
enum class Hit { None, Wall, Water, Cup };
Hit   roll(const Hole& h, Vec3& ball, Vec3& vel, float clock, float dt);

float light(float x, float z);             // how well lit a place on the course is after dark, 0 to 1
void  build(MeshBuilder& mb, const Vec3& foot, Rng& rng);

} // namespace cityscape::minigolf
