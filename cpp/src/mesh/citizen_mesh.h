// ---------------------------------------------------------------------------
//  People.
//
//  Built facing +Z and standing on y=0, as smooth jointed bodies: a torso,
//  arms and legs that bend at the elbow and knee, a head with a face and hair.
//  A walk is a set of poses the agent steps through; the stride is as long as
//  the ground covered, so feet do not slide.
// ---------------------------------------------------------------------------
#pragma once

#include <cmath>
#include "math/scale.h"
#include "render/mesh.h"

#include <algorithm>

namespace cityscape {

enum class CitizenRole : uint8_t {
    Resident = 0, Worker, Farmer, Child, Officer,
    Firefighter, Medic, Shopper, Student, Soldier, Sailor, Pilot, Count
};

namespace citizenmesh {

// Overall height in world units.
inline constexpr float kAdultHeight = 0.34f;
inline constexpr float kChildHeight = 0.24f;

// Poses 0 to kWalkPoses-1 are one full stride, left foot then right.
inline constexpr int kWalkPoses = 16, kRun = kWalkPoses;       // and the next sixteen are a run
inline constexpr int kStand = kWalkPoses * 2, kWork = kStand + 1, kCheer = kStand + 2, kPoses = kStand + 3;
// On a bicycle (eight positions of the pedals), and sitting down with the hips
// just above y=0. These are not part of kPoses.
inline constexpr int kRide = 100, kSit = 120, kSitCheer = 121, kBench = 122, kBenchCheer = 123, kDesk = 124, kHandUp = 125;      // a bench is low, with the row below to put your feet on
// Two more ways of standing about: talking with the hands, and on the phone.
inline constexpr int kTalk = 130, kPhone = 131;
// A golf swing, club and all: standing to the ball, up to the top at kSwingTop, through it at
// kSwingHit and round to the finish. Then a putt: to the ball, three back, four through. The ball
// is straight ahead and it goes off to their left; golfBall says how far away, for the last body built.
inline constexpr int kSwing = 200, kSwingTop = 10, kSwingHit = 16, kSwings = 24, kPutt = 230, kPutts = 8;
float golfBall();
// Ground an adult covers in one full stride.
inline constexpr Vec3 kHandle{0.0f, 0.186f, -0.118f};       // of a pram
inline constexpr float kStride = 0.222f * scale::kStreet, kRunStride = 0.47f * scale::kStreet;     // ground covered in one full stride, so that feet stay where they are put
// Two neighbouring poses and how far it is from one to the next.
struct Step { int a, b; float mix; };
inline Step step(float strides, bool run) { const float u = (strides - std::floor(strides)) * float(kWalkPoses); const int i = int(u) % kWalkPoses; return {(run ? kRun : 0) + i, (run ? kRun : 0) + (i + 1) % kWalkPoses, u - std::floor(u)}; }

// What people wear follows the age the city is in: skins, tunics, or what the
// future has in store. Meshes already built do not change.
void setAge(int age);

// What makes one person's body different from another's.
enum class Stage : uint8_t { Toddler = 0, Child, Teen, Adult, Elder, Count };
enum class Arms : uint8_t { Free = 0, Carry, Push };       // holding a baby, or pushing a pram
struct Look { bool woman = false; Stage stage = Stage::Adult; bool expecting = false; Arms arms = Arms::Free; bool keyed = false; uint8_t frame = 1; uint8_t skin = 0; bool middle = false; uint8_t face = 0; bool sporty = false; };     // skin: 0 fair, 1 olive, 2 dark; middle: past forty; face: 1 eyes shut, 2 mouth open
//       // frame: 0 slight, 1 average, 2 broad, 3 heavy

// The colours that belong to a person rather than to a shape. A body built with
// `Look::keyed` carries marks in place of them, and `paint` fills them in, so a
// few hundred shapes serve a city where nobody looks quite like anybody else.
struct Dye { enum { Skin = 0, Hair, Eye, Lip, Top, Legs, Shoe, Inner, Extra, Count }; Color c[Count]; };
Dye dress(uint32_t seed, const Color& skin, const Color& hair, const Color& eye, bool woman, Stage stage);
// What the player has put on, from the wardrobe: 0 for their usual clothes, otherwise the style and, times eight, the colour. Only for bodies built while it is set.
void wearing(int what);
void unshaven(int much);                  // 0 to 3 for the player's chin, or -1 for as the seed has it
// The player's own body: the same person whatever they are dressed as.
Look self(uint32_t seed, int sex);
Color skinColour(float tone);                               // 0 palest, 1 darkest
// The same for a photographed body, where the marks are the first few dyes.
struct Dyes { uint8_t of[16] = {}; };
Dyes dyesOf(const Dye& dye);
inline uint32_t paint(uint32_t packed, const Dye& dye) {
    if ((packed >> 16) & 0xFFu) return packed;              // marks have no blue in them
    const uint32_t r = packed & 0xFFu, g = (packed >> 8) & 0xFFu;
    if (g < 20u || r == 0u) return packed;
    const int which = int(float(r) / float(g) * 10.0f + 0.5f) - 1;
    if (which < 0 || which >= Dye::Count) return packed;
    const float k = float(g) / 204.0f; const Color& c = dye.c[which];
    return Color{std::min(1.0f, c.r * k), std::min(1.0f, c.g * k), std::min(1.0f, c.b * k), 1.0f}.packed();
}
// What somebody's face is doing at a moment: they blink, look about, move their
// lips if they are talking, and now and then notice whoever is at `target`.
// `cheer` runs from -1, fed up, to 1, delighted; `notice` is how likely they are to look.
Mood mood(uint32_t seed, float clock, bool talking, float cheer, float notice, const Vec3& target);
// Which recorded walk somebody has. A body built from the same seed and look walks the same way.
int gaitOf(int32_t seed, const Look& look);
// What they are doing with the rest of themselves: `moving` of the way into a walk, `running`
// of that at a run, and `talking` of the rest with their hands. `phase` counts strides.
motion::Act acting(uint32_t seed, int gait, float phase, float moving, float running, float talking, float clock);
// Sitting, or anything else where the pose stays: they still breathe and shift about.
motion::Act breathing(uint32_t seed, float clock);
void baby(MeshBuilder& mb, const Dye& dye);                 // wrapped up, lying along X
Dye marks();                                                // what a keyed body is painted with
// The right hand of whoever was last built, and a bag of shopping to hang from it.
Vec3 freeHand();
void shopping(MeshBuilder& mb);
// Where a baby lies in the arms of somebody with `Arms::Carry`, for `tall` times the usual height.
Mat4 cradled(bool woman, float tall);
void pram(MeshBuilder& mb, const Color& hood);              // handle towards -Z

// Team colours, worn over whatever they would have had on.
struct Kit { Color top, legs, head; bool shorts = false; int hat = 0; int club = 0; /* 1 home, 2 away, 3 the keeper: footballers */  bool padded = false;   // padded: a space suit
};     // hat: 0 none, 1 helmet, 2 cap

// `detail` 2 has every finger, 1 a face and round limbs; 0 is for people seen
// from far off.
void build(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose = kStand, int detail = 1, const Kit* kit = nullptr, const Look* look = nullptr);

} // namespace citizenmesh
} // namespace cityscape
