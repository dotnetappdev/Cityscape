// ---------------------------------------------------------------------------
//  Real bodies.
//
//  An anatomical body with photographed skin and clothes, from MakeHuman's
//  public-domain assets (see people/LICENCE.md). A figure is shaped by its sex,
//  age, build and features, dressed, and bent into a pose by its skeleton. The
//  result is ordinary geometry, so everything that draws people draws these.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cityscape::humans {

inline constexpr int kFaces = 20;
enum class Top : uint8_t { Tee, WhiteTee, LongSleeve, Shirt, Striped, Jacket, Suit, Blouse, FittedTee, Work, None };
enum class Legs : uint8_t { Jeans, DarkJeans, SuitTrousers, Joggers, Shorts, ShortSkirt, Skirt, LongSkirt, Dungarees, KitShorts, None };
enum class Cut : uint8_t { Bald, Afro, Bob, Fringe, Braid, Long, Ponytail, Swept, Crop, Curls, Tousled, Count };

// Who they are. The same shape always gives the same person.
struct Shape {
    bool woman = false, expecting = false;
    float baby = 0, child = 0, young = 1, old = 0;             // how much of each time of life
    float weight = 0.5f, muscle = 0.0f, african = 0, asian = 0, smile = 0.25f, blink = 0, talk = 0;
    float face[kFaces] = {};                                   // -1 to 1
    uint64_t key() const;
};
// A tint of 0 leaves a texture as it was photographed; see `tint`.
struct Outfit {
    Top top = Top::Tee; Legs legs = Legs::Jeans; int shoes = 0; Cut cut = Cut::Crop; int brows = 0, eyes = 0; bool lashes = false; int beard = 0;            // 1 to 3: a day's growth, stubble, a beard
    uint8_t skin = 0, skinLayer = 0, hair = 0, brow = 0, topTint = 0, legsTint = 0, shoeTint = 0, sock = 0; float padding = 0.0f;
    float hem = 0.0f;                                          // how far down a skirt comes, 0 knee to 1 ankle; or shorts, 0 knee to 1 hip
    int castDress = 0, castHair = 0;                           // for them: 0 as photographed, 1 to 3 other colours; a footballer's team
    int cast = -1;                                             // a whole photographed person, from `castFor`, in place of all of the above
    float brim = 9.0f;                                         // hair above this is under a hat
};
struct Stance {
    float swing[2] = {}, knee[2] = {}, arm[2] = {}, elbow[2] = {}, inward[2] = {}, splay[2] = {};
    float turn = 0, stoop = 0, sway = 0, apart = 0, headTurn = 0; bool sitting = false, riding = false, still = false; float hips = 0, pedal = 0;
    bool gait = false; float foot[2] = {}, toe[2] = {}, list = 0, hop = 0, look = 0;    // in a stride: each foot's own angle; look: head down
    const motion::Frame* recorded = nullptr; bool busy = false;   // a moment of a recording, in place of all but the reaching; busy: only the legs
    // A hand that is on something: where, which way the elbow goes, the way the
    // fingers point, the way the palm faces, and how far they close. Out of 1.
    struct Reach { bool on = false; Vec3 to, elbow, fingers, palm; float close = 0.5f; } reach[2];      // hips: fixed height, if sitting or riding
};
// Where things ended up, for putting on hats and bags. Heights are out of 1.
struct Placed { Vec3 head; float headW = 0.045f, headH = 0.065f, headD = 0.055f; float hips = 0.5f; bool ok = false; Vec3 hand[2]; };

bool load(const std::vector<std::string>& places);             // true if the bodies were found
bool ready();
void bind(int unit);                                           // the textures, sent to the card the first time; uses three units
const float* headBox();
bool fine();                              // whether the close-up cloth and hair were found                                        // the part of a skin the sharper pictures of faces cover

// Whole people, photographed in their own clothes (people/cast.bin). -1 if there is
// nobody of that sex, age (0 toddler to 4 elder) and skin (0 fair to 2 dark) with that
// job; an empty job is anybody in their ordinary clothes.
int castFor(bool woman, int stage, int skin, const std::string& job, uint32_t seed);
int castCount();
bool castDyes(int who);                                     // whether their hair may be another colour
const float* castKeys(int& many);                          // for each, four numbers: the colour of what they wear on top, and see `uDress`
void castLayers(int& colours, int& folds);                 // where their pictures start

// Which skin photograph is nearest, and an index that stands for a colour.
int skinLayer(bool woman, float tone, float age);
uint8_t tint(const Color& c);

// `detail` 0 to 2. Feet on y=0, facing +Z, one unit tall.
Placed build(MeshBuilder& mb, const Shape& shape, const Outfit& wear, const Stance& pose, int detail);

// Adds a strip of plain cloth round the clothes between two heights (of 1), as on
// a high-visibility jacket.
struct Band { float from, to; Color colour; };
Placed build(MeshBuilder& mb, const Shape& shape, const Outfit& wear, const Stance& pose, int detail, const std::vector<Band>& bands);

} // namespace cityscape::humans
