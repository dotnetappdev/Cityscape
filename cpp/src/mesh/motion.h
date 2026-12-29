// ---------------------------------------------------------------------------
//  Recorded movement.
//
//  How real people walk, run, stand about and talk, from the Carnegie Mellon
//  motion capture library (see people/LICENCE.md). A recording says which way
//  each bone points; a `Rig` belongs to one built body and says how to bend it
//  that way, whatever its size and however it was standing when it was built.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape {

struct Vertex;

namespace motion {

struct Quat { float w = 1, x = 0, y = 0, z = 0; };
Quat operator*(const Quat& a, const Quat& b);
Vec3 turn(const Quat& q, const Vec3& v);
inline Quat back(const Quat& q) { return {q.w, -q.x, -q.y, -q.z}; }
Quat between(const Vec3& from, const Vec3& to);              // the shortest turn
Quat towards(Quat a, Quat b, float u);
Quat of(const Vec3& x, const Vec3& y, const Vec3& z);        // from three columns

// The bones a recording has, in order.
enum { Hips, Waist, Chest, Neck, Head, ClavicleR, ArmR, ForearmR, HandR, ThighR, ShinR, FootR, ToesR, ClavicleL, ArmL, ForearmL, HandL, ThighL, ShinL, FootL, ToesL, kBones };
struct Frame { Quat q[kBones]; Vec3 hip; float air = 0; };   // hip and air are out of the length of a leg

bool load(const std::string& path);
bool ready();
enum class Kind : uint8_t { Walk, Run, Stand, Talk, Count };
int count(Kind k);
int find(Kind k, const char* name);                          // -1 if there is none
float stride(int clip);                                      // ground covered in one cycle, in lengths of a leg
float seconds(int clip);                                     // how long it lasts
Frame sample(int clip, float at);                            // `at` runs 0 to 1 and round again
int pick(Kind k, uint32_t seed);

// Who walks how: by age and sex, and then by chance.
int gait(uint32_t seed, bool woman, int stage, bool expecting, bool heavy);
int runs(uint32_t seed);
// How long one stride is against the usual one (`citizenmesh::kStride`).
float reach(int clip);

// What a body is doing: up to three recordings at once, each with a share. If
// not `whole`, the body keeps the pose it was built in, and only breathes and
// shifts from the waist up as the first recording does.
struct Act { int clip[3] = {-1, -1, -1}; float at[3] = {}, share[3] = {}; bool whole = true; float arms = 1; bool on() const { return clip[0] >= 0; } void add(int c, float u, float s) { for (int i = 0; i < 3; ++i) if (clip[i] < 0) { clip[i] = c; at[i] = u; share[i] = s; return; } } };

struct Rig {
    struct Bone { int parent = -1, clip = -1; Vec3 joint, at; Quat base, fit; };      // joint: before any bending; at: as built
    std::vector<Bone> bones; struct Tie { uint8_t bone[4] = {255, 0, 0, 0}, share[4] = {}; }; std::vector<Tie> ties;
    float leg = 1; Vec3 under[2][3]; int foot[2] = {}, toes[2] = {}, hand[2] = {}, head = 0; bool on = false;
    struct Hang { uint32_t front, back; }; std::vector<Hang> hangs; int legs[2][3] = {}; float thick[3] = {};      // a skirt's corners, and the legs it has to go round
};
struct Posed { struct Move { Quat q; Vec3 t; float m[9]; }; std::vector<Move> move; };      // from as built to as bent, for each bone
void bend(const Rig& rig, const Act& act, Posed& out);
void carry(const Rig& rig, const Posed& posed, std::vector<Vertex>& v);
Vec3 handAt(const Rig& rig, const Act& act, int side, const Vec3& built);

} // namespace motion
} // namespace cityscape
