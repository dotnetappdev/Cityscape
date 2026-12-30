#include "mesh/high_street.h"
#include "math/scale.h"
#include "mesh/building_mesh.h"
#include "mesh/skyline.h"
#include <functional>
#include "mesh/age_mesh.h"
#include "mesh/citizen_mesh.h"
#include "mesh/landmarks.h"
#include "mesh/military_mesh.h"
#include "mesh/space_mesh.h"
#include "mesh/nature.h"
#include "mesh/venues.h"

#include <algorithm>
#include <cmath>

namespace cityscape::buildingmesh {
namespace {

constexpr float kFloor = kFloorHeight;

// Vertex alpha is the emissive mask: 1 is ordinary surface, 0 is fully
// emissive. The shader scales it by the night factor, so windows and signs
// light up after dark and behave normally in daylight.
constexpr float kEmissive = 0.0f;

Color lit(const Color& c) { return c.withAlpha(kEmissive); }

// Glass carries a number instead: a pane is lit while its number is below the
// share of windows with a light on. Zero means the shader divides the surface
// into rooms itself, for walls that are glass from end to end.
Color room(const Color& c, float number) { return c.withAlpha(0.1f + 0.85f * number); }
Color shopWindow(const Color& c) { return c.withAlpha(0.06f); }   // on all evening

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) {
    return options[size_t(rng.range(0, int(N)))];
}

// --- shared details -------------------------------------------------------

// Window strip on one wall.
// A stable per-window number, so the same window is the same every frame and
// from every angle without carrying an Rng down through the archetypes.
float windowHash(float a, float b, float c) {
    const float v = std::sin(a * 12.9898f + b * 78.233f + c * 37.719f) * 43758.5453f;
    return v - std::floor(v);
}

// How the windows of the building being drawn are made, so that they all match.
thread_local int gWindows = 0, gLintel = 0; thread_local bool gBrick = false;      // of the wall last put up
thread_local Color gFrame = palette::hex("E3E1DA"), gStone = palette::hex("BDB6A6");
void chooseWindows(int32_t seed) {
    uint32_t h = uint32_t(seed) * 2654435761u; h ^= h >> 13; h *= 1540483477u; h ^= h >> 15; gWindows = int(h % 4u); gLintel = int((h >> 4) % 3u);
    static const Color frames[] = {palette::hex("E9E7E1"), palette::hex("E3E1DA"), palette::hex("E9E7E1"), palette::hex("3B4045"), palette::hex("5A4836"), palette::hex("DAD5C6")}, stones[] = {palette::hex("BDB6A6"), palette::hex("CFC9BB"), palette::hex("A8A196")};
    gFrame = frames[(h >> 8) % 6u]; gStone = stones[(h >> 12) % 3u];
}

void windowRow(MeshBuilder& mb, const Vec3& wallCentre, float wallWidth, float y,
               int count, float windowW, float windowH, const Color& glass, float facing) {
    if (count <= 0) return;
    const float spacing = wallWidth / float(count);

    for (int i = 0; i < count; ++i) {
        const float x = -wallWidth * 0.5f + spacing * (float(i) + 0.5f);

        // No two windows in a building are quite the same. Some rooms are
        // empty, some have the blinds down, some have a light on. A wall of
        // identical panes is the main reason a block reads as a texture
        // rather than as a building with people in it.
        const float r = windowHash(float(i) + wallCentre.x, y, facing + wallCentre.z);
        Color pane = glass;
        if (r < 0.17f)       pane = palette::shade(glass, 0.42f);          // dark, nobody in
        else if (r < 0.28f)  pane = palette::tint(glass, 0.3f);            // blinds
        else if (r < 0.36f)  pane = palette::shiftHue(glass, -26.0f);      // warm room
        else                 pane = palette::jitterBy(glass, r * 2.0f - 1.0f, 0.07f);

        mb.pushMatrix();
        mb.translate(wallCentre + Vec3{0.0f, y, 0.0f});
        mb.rotateY(facing);
        // The along-wall offset has to be applied after the rotation, in the
        // wall's own frame. Applied before, windows on the east and west
        // walls march out into open air instead of spreading along the wall.
        mb.translate(x, 0.0f, 0.0f);

        // Set back in the wall, as far as the eye can tell: a dark line all round where the
        // brick stops, a slim frame, its own bars, and the shade of the wall on the glass.
        const Color frame = gFrame, dark = palette::hex("2B2926"); const float f = std::min(0.017f, windowW * 0.09f), t = f * 0.62f, H = windowH * 0.5f, W = windowW * 0.5f; const bool small = windowH > 0.6f || windowW < 0.14f;
        mb.pushSurface(surfaces::Matt);
        mb.addPanel({0.0f, 0.0f, 0.0030f}, windowW + 0.020f, windowH + 0.020f, dark);
        const auto bar = [&](float cx, float cy, float w, float h, float out = 0.012f) { mb.addBox({cx, cy, out * 0.5f + 0.002f}, {w, h, out}, frame); };
        bar(0, H - f * 0.5f, windowW, f); bar(0, -H + f * 0.6f, windowW, f * 1.2f); for (float e : {-1.0f, 1.0f}) bar(e * (W - f * 0.5f), 0, f, windowH);
        switch (small ? 0 : gWindows) {
            case 1:                                                                        // a sash: the top half stands in front
                bar(0, 0.0f, windowW, f * 1.1f, 0.016f); bar(0, 0, t, windowH - f, 0.010f); break;
            case 2:                                                                        // Georgian, six panes over six
                bar(0, 0.0f, windowW, f, 0.015f); for (float e : {-1.0f, 1.0f}) { bar(e * windowW / 6.0f, 0, t * 0.75f, windowH - f, 0.009f); bar(0, e * H * 0.5f, windowW, t * 0.75f, 0.009f); } break;
            case 3:                                                                        // a modern one: a wide light and a narrow one that opens
                bar(windowW * 0.14f, 0, f * 1.1f, windowH, 0.013f); bar(windowW * 0.32f, H * 0.42f, windowW * 0.36f, f, 0.013f); break;
            default:                                                                       // casements, with a small light over each
                bar(0, 0, f * 1.1f, windowH, 0.013f); if (windowH < 0.6f) bar(0, H * 0.42f, windowW, f * 0.9f, 0.012f); break;
        }
        mb.addPanel({0.0f, H - f - windowH * 0.035f, 0.0072f}, windowW - f * 2.0f, windowH * 0.07f, palette::hex("15181B"));
        mb.popSurface();
        // The pane itself is glass: smooth, strongly reflective at a glancing
        // angle. This is what stops a window reading as a blue sticker.
        mb.pushSurface(surfaces::Glass);
        mb.addPanel({0.0f, 0.0f, 0.0055f}, windowW - f, windowH - f, room(pane, windowHash(r * 91.7f, y, facing)));
        mb.popSurface();
        // Over it a lintel, of stone or of bricks on end, and under it a sill that throws a line of shade.
        if (gLintel == 1 && gBrick) { mb.pushSurface(surfaces::Brick); mb.addBox({0.0f, H + 0.036f, 0.004f}, {windowW + 0.07f, 0.055f, 0.008f}, palette::shade(palette::BrickRed, 0.18f)); mb.popSurface(); }
        else if (gLintel > 0) { mb.pushSurface(surfaces::Plaster); mb.addBox({0.0f, H + 0.038f, 0.006f}, {windowW + 0.09f, 0.058f, 0.012f}, gStone); mb.addBox({0.0f, H + 0.038f, 0.010f}, {0.035f, 0.072f, 0.020f}, gStone); mb.popSurface(); }
        mb.pushSurface(surfaces::Plaster);
        mb.addBox({0.0f, -H - 0.016f, 0.014f}, {windowW + 0.06f, 0.020f, 0.034f}, gStone);
        mb.popSurface();
        mb.popMatrix();
    }
}

// Wraps window rows around all four walls of a rectangular block.
void windowBand(MeshBuilder& mb, const Vec3& foot, float y, float windowH,
                const Color& glass, float density = 1.1f) {
    const int nx = std::max(1, int(foot.x * density + 0.5f));
    const int nz = std::max(1, int(foot.z * density + 0.5f));
    const float w  = std::min(0.34f, foot.x / (float(nx) + 0.6f));
    const float wz = std::min(0.34f, foot.z / (float(nz) + 0.6f));

    windowRow(mb, {0.0f, 0.0f,  foot.z * 0.5f}, foot.x, y, nx, w,  windowH, glass,   0.0f);
    windowRow(mb, {0.0f, 0.0f, -foot.z * 0.5f}, foot.x, y, nx, w,  windowH, glass, 180.0f);
    windowRow(mb, { foot.x * 0.5f, 0.0f, 0.0f}, foot.z, y, nz, wz, windowH, glass,  90.0f);
    windowRow(mb, {-foot.x * 0.5f, 0.0f, 0.0f}, foot.z, y, nz, wz, windowH, glass, 270.0f);
}

void door(MeshBuilder& mb, const Vec3& foot, const Color& color) {
    mb.pushMatrix();
    mb.translate({0.0f, 0.3f, foot.z * 0.5f + 0.03f});
    mb.addBox({0.0f, 0.01f, 0.0f}, {0.42f, 0.62f, 0.03f}, palette::hex("D9D6CC"));
    mb.addPanel({0.0f, 0.0f, 0.017f}, 0.32f, 0.56f, color);
    mb.addBox({0.0f, 0.36f, 0.08f}, {0.52f, 0.04f, 0.2f}, palette::hex("6B6A66"));
    mb.popMatrix();
}

void chimney(MeshBuilder& mb, const Vec3& foot, float roofTop, Rng& rng, const Color& brick) {
    const float x = rng.range(-foot.x * 0.3f, foot.x * 0.3f);
    const float z = rng.range(-foot.z * 0.25f, foot.z * 0.25f);
    mb.addBox({x, roofTop + 0.22f, z}, {0.18f, 0.55f, 0.18f}, brick,
              palette::shade(brick, 0.4f));
}

void rooftopClutter(MeshBuilder& mb, const Vec3& foot, float roofY, Rng& rng) {
    const int units = rng.range(1, 4);
    for (int i = 0; i < units; ++i) {
        const Vec3 p{rng.range(-foot.x * 0.3f, foot.x * 0.3f), roofY,
                     rng.range(-foot.z * 0.3f, foot.z * 0.3f)};
        const Vec3 s{rng.range(0.25f, 0.55f), rng.range(0.14f, 0.3f), rng.range(0.25f, 0.55f)};
        mb.addGroundedBox(p, s, palette::MetalSteel, palette::shade(palette::MetalSteel, 0.15f));
    }
    // A vent stack or two.
    if (rng.chance(0.6f))
        mb.addCylinder({rng.range(-foot.x * 0.3f, foot.x * 0.3f), roofY,
                        rng.range(-foot.z * 0.3f, foot.z * 0.3f)},
                       0.07f, 0.07f, rng.range(0.25f, 0.6f), 6, palette::MetalSteel, true);
}

// --- residential ----------------------------------------------------------

// Saturated warm walls are brick, pale warm ones are render, the rest is
// dressed stone or concrete.
Surface wallSurface(const Color& wall) {
    const float hi = std::max(wall.r, std::max(wall.g, wall.b));
    const float lo = std::min(wall.r, std::min(wall.g, wall.b));
    const float saturation = hi > 0.0f ? (hi - lo) / hi : 0.0f;
    if (saturation > 0.30f) return surfaces::Brick;
    return saturation > 0.09f && hi > 0.6f ? surfaces::Plaster : surfaces::Stone;
}

// A block of building with the dressing that makes it read as architecture
// rather than as a box: a plinth standing proud at pavement level, corners
// taken off, and a cornice oversailing the top.
void massBlock(MeshBuilder& mb, const Vec3& base, const Vec3& size, const Color& wall,
               bool plinth = true, bool cornice = true) {
    gBrick = wallSurface(wall).material == surfaces::Brick.material;
    mb.pushSurface(wallSurface(wall));
    const float chamfer = std::min(0.014f, std::min(size.x, size.z) * 0.02f);        // a corner of brick is square, but not a knife's edge
    float y = base.y;
    float body = size.y;

    if (plinth && size.y > 1.0f) {
        const float ph = std::min(0.28f, size.y * 0.2f);
        const Color plinth_ = palette::shade(wall, 0.18f);
        // The ledge is a sliver seen edge-on, so it keeps the plinth's own
        // colour. Brightened like an ordinary roof it reads as a white slab
        // lying on the ground, which is what the mesh audit was catching.
        mb.addChamferedBox({base.x, y, base.z}, {size.x + 0.05f, ph, size.z + 0.05f},
                           chamfer, plinth_, palette::shade(plinth_, 0.06f));
        y    += ph;
        body -= ph;
    }
    if (cornice) body -= 0.11f;
    body = std::max(0.12f, body);

    mb.addChamferedBox({base.x, y, base.z}, {size.x, body, size.z}, chamfer, wall);

    // Articulation. A flat painted wall is the main thing that reads as
    // amateur: real facades are broken up either horizontally, by a course
    // of stone at every floor, or vertically, by piers standing proud at the
    // corners. Which one a building gets is fixed by its own position and
    // size, so a street has both kinds in it but each building keeps its own.
    const float style  = windowHash(base.x + size.x * 3.1f, base.z - size.z, size.y);
    const int   floors = std::max(1, int(body / kFloor + 0.5f));

    if (style < 0.44f && floors >= 2) {
        for (int f = 1; f < floors; ++f) {
            const float by = y + body * float(f) / float(floors);
            mb.addChamferedBox({base.x, by - 0.026f, base.z},
                               {size.x + 0.018f, 0.038f, size.z + 0.018f}, chamfer,
                               palette::shade(wall, 0.13f));
        }
    } else if (style < 0.76f) {
        // Piers set into the cut corners, so they read as stonework holding
        // the corner rather than as posts bolted onto a box.
        const float px = size.x * 0.5f - 0.031f;
        const float pz = size.z * 0.5f - 0.031f;
        const Color pier = style < 0.6f ? palette::tint(wall, 0.11f)
                                        : palette::shade(wall, 0.11f);
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            mb.addGroundedBox({base.x + px * sx, y, base.z + pz * sz},
                              {0.075f, body, 0.075f}, pier);
        }
    }

    if (cornice) {
        // The rim of the parapet, standing proud of the wall...
        // a moulding, a frieze and a coping, not one slab.
        const Color rim = palette::hex("B5AFA2");
        mb.addChamferedBox({base.x, y + body, base.z}, {size.x + 0.05f, 0.022f, size.z + 0.05f}, chamfer, rim);
        mb.addChamferedBox({base.x, y + body + 0.022f, base.z}, {size.x + 0.010f, 0.064f, size.z + 0.010f}, chamfer, palette::shade(wall, 0.06f));
        mb.addChamferedBox({base.x, y + body + 0.086f, base.z}, {size.x + 0.065f, 0.024f, size.z + 0.065f}, chamfer, rim);
        mb.pushSurface(surfaces::Felt);
        // ...and the roof itself set down inside it, so that seen from above
        // a flat-roofed building reads as a roof with a wall round it rather
        // than as a slab balanced on a box.
        mb.addChamferedBox({base.x, y + body + 0.11f, base.z},
                           {size.x - 0.1f, 0.014f, size.z - 0.1f}, chamfer,
                           palette::hex("77756F"));
        mb.popSurface();
    }
    mb.popSurface();
}

// A slab of floors with real windows on every side, at any position.
void windowedBlock(MeshBuilder& mb, const Vec3& at, const Vec3& size, int floors, const Color& wall,
                   float density, bool cornice) {
    massBlock(mb, at, size, wall, at.y < 0.01f, cornice);
    mb.pushMatrix();
    mb.translate(at);
    for (int f = 0; f < floors; ++f)
        windowBand(mb, {size.x, 0.0f, size.z}, float(f) * kFloor + 0.62f, 0.46f, palette::GlassDay, density);
    mb.popMatrix();
}

// Glass from floor to floor, held in a frame: a dark band at each storey and
// slim fins between the panes.
void curtainWall(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& glass,
                 const Color& frame) {
    mb.pushSurface(surfaces::Glass);
    mb.addGroundedBox(at, size, lit(glass));
    mb.popSurface();
    mb.pushSurface(surfaces::Metal);
    const int floors = std::max(1, int(size.y / kFloor + 0.5f));
    for (int f = 0; f <= floors; ++f)
        mb.addBox({at.x, at.y + size.y * float(f) / float(floors), at.z},
                  {size.x + 0.05f, 0.1f, size.z + 0.05f}, frame);
    auto fins = [&](float width, float depth, bool alongX) {
        const int n = std::max(2, int(width / 0.42f + 0.5f));
        for (int i = 0; i <= n; ++i) {
            const float o = -width * 0.5f + width * float(i) / float(n);
            for (float side : {-0.5f, 0.5f}) {
                const Vec3 p = alongX ? Vec3{at.x + o, at.y + size.y * 0.5f, at.z + depth * side}
                                      : Vec3{at.x + depth * side, at.y + size.y * 0.5f, at.z + o};
                mb.addBox(p, {0.045f, size.y, 0.045f}, frame);
            }
        }
    };
    fins(size.x, size.z, true);
    fins(size.z, size.x, false);
    mb.popSurface();
    mb.pushSurface(surfaces::Felt);
    mb.addGroundedBox({at.x, at.y + size.y, at.z}, {size.x + 0.06f, 0.08f, size.z + 0.06f}, palette::hex("77756F"));
    mb.popSurface();
}

// Hedges, a path to the door and a tree: what is round a house.
void garden(MeshBuilder& mb, const Vec3& foot, float doorX, Rng& rng) {
    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox({doorX, 0.0f, foot.z * 0.45f}, {0.3f, 0.025f, foot.z * 0.12f}, palette::hex("B5AFA2"));
    mb.popSurface();
    mb.pushSurface(surfaces::Foliage);
    const Color hedge = palette::jitter(palette::hex("4E7A3E"), rng, 0.12f);
    const float x = foot.x * 0.485f, z = foot.z * 0.49f;
    if (rng.chance(0.75f)) {
        for (float side : {-1.0f, 1.0f}) {
            const float inner = doorX + side * 0.26f, outer = side * x;
            if ((outer - inner) * side > 0.1f)
                nature::hedge(mb, {(inner + outer) * 0.5f, 0.0f, z}, {std::fabs(outer - inner), 0.16f, 0.075f}, hedge, rng);
        }
        nature::hedge(mb, {-x, 0.0f, 0.0f}, {0.075f, 0.16f, z * 2.0f}, hedge, rng);
    }
    mb.popSurface();
    if (rng.chance(0.6f)) {
        const Vec3 t{foot.x * 0.4f * rng.sign(), 0.0f, -foot.z * 0.4f};
        mb.addCylinder(t, 0.03f, 0.025f, 0.35f, 6, palette::hex("5A4632"), false);
        mb.pushSurface(surfaces::Foliage);
        nature::foliage(mb, t + Vec3{0.0f, 0.5f, 0.0f}, {0.27f, 0.3f, 0.27f}, hedge, rng, 13, true);
        mb.popSurface();
    }
}

// Four panels, a light over it, a handle, a letterbox and a number. Its foot is at 0.
void frontDoor(MeshBuilder& mb, const Color& leaf) {
    const Color white = palette::hex("E8E4DA"), brass = palette::hex("B79A55"); mb.pushSurface(surfaces::Matt);
    for (float e : {-1.0f, 1.0f}) mb.addBox({e * 0.143f, 0.335f, 0.006f}, {0.024f, 0.67f, 0.030f}, white); mb.addBox({0, 0.658f, 0.006f}, {0.31f, 0.024f, 0.034f}, white); mb.addBox({0, 0.562f, 0.004f}, {0.27f, 0.016f, 0.026f}, white);
    mb.addPanel({0, 0.306f, 0.004f}, 0.262f, 0.50f, leaf);
    for (float e : {-1.0f, 1.0f}) for (int k = 0; k < 2; ++k) { const float y = k ? 0.435f : 0.185f, h = k ? 0.18f : 0.17f; mb.addPanel({e * 0.058f, y, 0.0062f}, 0.088f, h, palette::shade(leaf, 0.45f)); mb.addPanel({e * 0.058f, y - 0.003f, 0.0078f}, 0.074f, h - 0.016f, palette::tint(leaf, 0.05f)); }
    mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addPanel({0, 0.608f, 0.004f}, 0.262f, 0.076f, room(palette::GlassDay, 0.4f)); mb.popSurface();
    mb.pushSurface(surfaces::Metal); mb.addBox({0.105f, 0.300f, 0.012f}, {0.010f, 0.034f, 0.018f}, brass); mb.addBox({0, 0.322f, 0.008f}, {0.062f, 0.014f, 0.006f}, brass); mb.addBox({0, 0.460f, 0.008f}, {0.022f, 0.022f, 0.008f}, brass); mb.popSurface();
}

// Homes built round an L or a T with crossing gables, a porch or a bay.
void homeShape(MeshBuilder& mb, const Vec3& foot, int floors, Rng& rng, const Color& wall,
               const Color& roof, float roofPitch) {
    // Set back by slightly different amounts, but always square to the road.
    mb.pushMatrix();
    mb.translate({foot.x * rng.range(-0.03f, 0.03f), 0.0f, foot.z * rng.range(-0.05f, 0.02f)});

    const float h = float(floors) * kFloor - 0.08f;
    const float side = rng.sign();
    const Vec3 main{foot.x * rng.range(0.68f, 0.76f), h, foot.z * rng.range(0.44f, 0.52f)};
    const Vec3 at{0.0f, 0.0f, -foot.z * 0.08f};
    const float rise = main.z * 0.5f * roofPitch;
    const Surface skin = wallSurface(wall);

    massBlock(mb, at, main, wall, true, false);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof(at + Vec3{0.0f, h, 0.0f}, main, rise, roof, false, 0.1f, wall, skin);
    mb.popSurface();

    // The front wing, its own gable facing the street.
    const Vec3 wing{main.x * rng.range(0.4f, 0.48f), h, foot.z * rng.range(0.3f, 0.36f)};
    const Vec3 wingAt{at.x + side * (main.x - wing.x) * 0.5f, 0.0f, at.z + main.z * 0.5f + wing.z * 0.32f};
    massBlock(mb, wingAt, wing, wall, true, false);
    mb.pushSurface(surfaces::Tile);
    const float wingRise = std::min(rise * 0.94f, wing.x * 0.5f * roofPitch * 1.15f);
    // Runs back into the main roof, so the two meet in valleys.
    mb.addGableRoof(wingAt + Vec3{0.0f, h, -wing.z * 0.28f}, {wing.x, 0.0f, wing.z * 1.5f}, wingRise, roof,
                    true, 0.09f, wall, skin);
    mb.popSurface();

    const float wingFront = wingAt.z + wing.z * 0.5f;
    for (int f = 0; f < floors; ++f) {
        const float y = float(f) * kFloor + 0.6f;
        const int across = std::max(2, int(main.x / 0.55f));
        windowRow(mb, {at.x, 0.0f, at.z - main.z * 0.5f}, main.x * 0.9f, y, across, 0.26f, 0.38f, palette::GlassDay, 180.0f);
        for (float e : {-1.0f, 1.0f})
            windowRow(mb, {at.x + e * main.x * 0.5f, 0.0f, at.z}, main.z * 0.8f, y, 1, 0.26f, 0.38f, palette::GlassDay, e > 0 ? 90.0f : 270.0f);
        if (f > 0 || floors == 1)
            windowRow(mb, {wingAt.x, 0.0f, wingFront}, wing.x * 0.8f, y, 1, 0.34f, 0.4f, palette::GlassDay, 0.0f);
        // The stretch of main wall beside the wing.
        const float gapW = main.x - wing.x;
        if (f > 0) windowRow(mb, {at.x - side * wing.x * 0.5f, 0.0f, at.z + main.z * 0.5f}, gapW * 0.9f, y,
                             std::max(1, int(gapW / 0.5f)), 0.26f, 0.38f, palette::GlassDay, 0.0f);
    }
    if (floors > 1) {
        // A bay window at the foot of the wing, with its own little roof.
        const Vec3 bay{wing.x * 0.6f, 0.78f, 0.16f};
        mb.pushSurface(skin);
        mb.addChamferedBox({wingAt.x, 0.0f, wingFront + 0.05f}, bay, 0.08f, wall);
        mb.popSurface();
        windowRow(mb, {wingAt.x, 0.0f, wingFront + 0.05f + bay.z * 0.5f}, bay.x * 0.92f, 0.52f, 2, 0.18f, 0.36f, palette::GlassDay, 0.0f);
        mb.pushSurface(surfaces::Tile);
        mb.addHipRoof({wingAt.x, 0.78f, wingFront + 0.05f}, bay, 0.13f, roof, 0.2f, 0.05f);
        mb.popSurface();
    }

    // Front door beside the wing, under a porch on posts.
    const float doorX = at.x - side * wing.x * 0.5f;
    const float front = at.z + main.z * 0.5f;
    const Color doors[] = {palette::hex("8C2F2A"), palette::hex("27496B"), palette::hex("2F5B44"), palette::hex("3A3A3C")};
    mb.pushMatrix();
    mb.translate({doorX, 0.0f, front + 0.028f});
    const Color leaf = pick(rng, doors); frontDoor(mb, leaf);
    mb.addBox({0.0f, 0.03f, 0.12f}, {0.5f, 0.06f, 0.26f}, palette::hex("9C968A")); mb.addBox({0.0f, 0.015f, 0.27f}, {0.5f, 0.03f, 0.09f}, palette::hex("8E887C"));
    for (float e : {-0.21f, 0.21f}) { mb.addBox({e, 0.4f, 0.21f}, {0.026f, 0.72f, 0.026f}, palette::hex("E8E4DA")); mb.addBox({e, 0.085f, 0.21f}, {0.042f, 0.05f, 0.042f}, palette::hex("D6D2C6")); mb.addBox({e, 0.735f, 0.21f}, {0.042f, 0.03f, 0.042f}, palette::hex("D6D2C6")); }
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, 0.76f, 0.12f}, {0.5f, 0.0f, 0.26f}, 0.16f, roof, true, 0.04f, palette::hex("E8E4DA"), surfaces::Matt);
    mb.popSurface();
    mb.popMatrix();

    // Chimney on the ridge at the quiet end, with pots.
    const Vec3 stack{at.x - side * main.x * 0.36f, h + rise * 0.55f, at.z};
    mb.pushSurface(surfaces::Brick);
    const float tall = rise * 0.45f + 0.27f; mb.addGroundedBox(stack, {0.155f, tall, 0.21f}, palette::BrickRed);
    // Courses stepping out at the top, lead round the foot, mortar, and pots.
    mb.addGroundedBox(stack + Vec3{0, tall - 0.075f, 0}, {0.175f, 0.022f, 0.23f}, palette::shade(palette::BrickRed, 0.08f)); mb.addGroundedBox(stack + Vec3{0, tall - 0.028f, 0}, {0.180f, 0.028f, 0.235f}, palette::shade(palette::BrickRed, 0.12f));
    mb.popSurface(); mb.pushSurface(surfaces::Plaster); mb.addGroundedBox(stack + Vec3{0, tall, 0}, {0.150f, 0.018f, 0.205f}, palette::hex("8D8A82"));
    for (float e : {-0.055f, 0.055f}) { mb.addCylinder(stack + Vec3{0.0f, tall + 0.014f, e}, 0.030f, 0.024f, 0.085f, 10, palette::hex("B5673F"), true); mb.addCylinder(stack + Vec3{0.0f, tall + 0.090f, e}, 0.030f, 0.030f, 0.014f, 10, palette::hex("A85C36"), true); mb.addCylinder(stack + Vec3{0.0f, tall + 0.105f, e}, 0.020f, 0.020f, 0.002f, 8, palette::hex("1E1B19"), true); }
    mb.popSurface();
    // Rainwater pipes at the corners of the main range, and an aerial on some.
    mb.pushSurface(surfaces::Matt); for (float e : {-1.0f, 1.0f}) { mb.addCylinder({at.x + e * main.x * 0.475f, 0.0f, at.z - main.z * 0.5f - 0.016f}, 0.011f, 0.011f, h, 6, palette::hex("2A2B2D"), false); }
    if (rng.chance(0.5f)) { const Vec3 a = stack + Vec3{0.0f, tall, 0.085f}; mb.addBox(a + Vec3{0, 0.17f, 0}, {0.008f, 0.34f, 0.008f}, palette::hex("7E8286")); mb.addBox(a + Vec3{0.05f, 0.33f, 0}, {0.26f, 0.006f, 0.006f}, palette::hex("7E8286")); for (int k = 0; k < 6; ++k) mb.addBox(a + Vec3{-0.07f + 0.045f * float(k), 0.33f, 0}, {0.004f, 0.004f, 0.10f}, palette::hex("7E8286")); }
    mb.popSurface();
    mb.popMatrix();
    garden(mb, foot, doorX, rng);
}

void cottage(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color walls[] = {palette::Plaster, palette::hex("E9DFCB"), palette::BrickPale, palette::BrickRed};
    const Color wall = palette::jitter(pick(rng, walls), rng, 0.06f);
    const Color roof = palette::jitter(rng.chance(0.25f) ? palette::hex("9C8656") : rng.chance(0.5f) ? palette::RoofTile : palette::RoofSlate, rng, 0.07f);
    homeShape(mb, foot, 1, rng, wall, roof, 1.15f);
}


void house(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const Color walls[] = {palette::Plaster, palette::BrickPale, palette::BrickRed, palette::hex("D9CDB4")};
    const Color wall = palette::jitter(pick(rng, walls), rng, 0.06f);
    const Color roof = palette::jitter(rng.chance(0.5f) ? palette::RoofTile : palette::RoofSlate, rng, 0.06f);
    homeShape(mb, foot, std::max(1, def.floors), rng, wall, roof, 1.0f);
}

void townhouse(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(2, def.floors); const float h = float(floors) * kFloor - 0.05f;
    // A terrace: narrow houses sharing party walls, stepped a little, under slate, each
    // with a bay at the front, a door beside it, and a chimney between it and the next.
    const int units = std::max(2, int(foot.x / 1.35f + 0.5f)); const float w = foot.x / float(units), deep = foot.z * 0.74f, z0 = -foot.z * 0.04f, front = z0 + deep * 0.5f;
    const Color wallOptions[] = {palette::BrickRed, palette::BrickPale, palette::Plaster, palette::hex("8C5A44")}, doors[] = {palette::hex("8C2F2A"), palette::hex("27496B"), palette::hex("2F5B44"), palette::hex("2B2C30"), palette::hex("C79A2E")}; const Color all = pick(rng, wallOptions), slate = palette::jitter(palette::RoofSlate, rng, 0.05f);
    for (int i = 0; i < units; ++i) {
        const float x = -foot.x * 0.5f + w * (float(i) + 0.5f), up = h + 0.05f * float((i * 5) % 3); const Color wall = palette::jitter(rng.chance(0.75f) ? all : pick(rng, wallOptions), rng, 0.05f); const float s = i % 2 ? -1.0f : 1.0f;      // handed in pairs, doors side by side
        massBlock(mb, {x, 0, z0}, {w, up, deep}, wall, true, false); mb.pushSurface(surfaces::Tile); mb.addGableRoof({x, up, z0}, {w, 0, deep}, deep * 0.36f, slate, false, 0.05f, wall, wallSurface(wall)); mb.popSurface();
        // The bay, two floors of it, with a little hipped roof.
        const float bx = x - s * w * 0.20f, bw = w * 0.46f, bh = kFloor * 0.93f; mb.pushSurface(wallSurface(wall)); mb.addGroundedBox({bx, 0, front + 0.08f}, {bw, bh, 0.20f}, wall); mb.popSurface(); mb.pushSurface(surfaces::Tile); mb.addHipRoof({bx, bh, front + 0.08f}, {bw, 0, 0.20f}, 0.12f, slate, 0.2f, 0.03f); mb.popSurface();
        windowRow(mb, {bx, 0, front + 0.18f}, bw * 0.94f, 0.57f, 2, bw * 0.40f, 0.46f, palette::GlassDay, 0.0f);
        for (int f = 1; f < floors; ++f) windowRow(mb, {x, 0, front}, w * 0.86f, float(f) * kFloor + 0.60f, 2, 0.27f, 0.46f, palette::GlassDay, 0.0f);
        for (int f = 0; f < floors; ++f) windowRow(mb, {x, 0, z0 - deep * 0.5f}, w * 0.86f, float(f) * kFloor + 0.60f, 2, 0.25f, 0.40f, palette::GlassDay, 180.0f);
        if (i == 0 || i == units - 1) for (int f = 0; f < floors; ++f) windowRow(mb, {x + (i ? 0.5f : -0.5f) * w, 0, z0}, deep * 0.8f, float(f) * kFloor + 0.60f, 1, 0.24f, 0.38f, palette::GlassDay, i ? 90.0f : 270.0f);
        // Door, step, railings and a patch of garden.
        const float dx = x + s * w * 0.27f; mb.pushMatrix(); mb.translate({dx, 0.05f, front + 0.027f}); frontDoor(mb, pick(rng, doors)); mb.popMatrix(); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({dx, 0, front + 0.10f}, {0.40f, 0.05f, 0.20f}, palette::hex("ADA798")); mb.addFlatQuad({dx, 0.012f, front + 0.30f}, 0.30f, 0.24f, palette::hex("A9A395")); mb.popSurface();
        const float edge = std::min(foot.z * 0.49f, front + 0.46f); mb.pushSurface(surfaces::Brick); for (float e : {-1.0f, 1.0f}) { const float a = e < 0 ? x - w * 0.5f : dx + 0.17f, c = e < 0 ? dx - 0.17f : x + w * 0.5f; if (c - a > 0.05f) mb.addGroundedBox({(a + c) * 0.5f, 0, edge}, {c - a, 0.14f, 0.05f}, palette::shade(wall, 0.05f)); } mb.popSurface();
        // Shared stack on the party wall, one pot to a fireplace.
        if (i + 1 < units || units == 1) { const Vec3 st{x + w * 0.5f, up - 0.05f, z0}; const float tall = deep * 0.18f + 0.46f; mb.pushSurface(surfaces::Brick); mb.addGroundedBox(st, {0.17f, tall, 0.44f}, palette::BrickRed); mb.addGroundedBox(st + Vec3{0, tall - 0.05f, 0}, {0.20f, 0.03f, 0.47f}, palette::shade(palette::BrickRed, 0.1f)); mb.popSurface(); for (int k = 0; k < 4; ++k) mb.addCylinder(st + Vec3{0, tall, -0.15f + 0.10f * float(k)}, 0.030f, 0.024f, 0.09f, 9, palette::hex("B5673F"), true); }
        mb.pushSurface(surfaces::Matt); mb.addCylinder({x + w * 0.5f - 0.02f, 0, front + 0.016f}, 0.012f, 0.012f, up, 6, palette::hex("2A2B2D"), false); mb.popSurface();
    }
}

void apartmentBlock(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(3, def.floors);
    const Color walls[] = {palette::Concrete, palette::BrickPale, palette::Plaster, palette::BrickRed};
    const Color wall = palette::jitter(pick(rng, walls), rng, 0.05f);
    const Color accent = palette::jitter(rng.chance(0.5f) ? palette::hex("5E656C") : palette::hex("C9BFA9"), rng, 0.05f);
    const float side = rng.sign();

    // An L round a courtyard: a long range on the street, a taller wing
    // running back from one end, and a glazed stair where they meet.
    const Vec3 street{foot.x * 0.92f, float(floors) * kFloor, foot.z * 0.46f};
    const Vec3 streetAt{0.0f, 0.0f, foot.z * 0.21f};
    const int back = floors + rng.range(0, 3);
    const Vec3 wing{foot.x * 0.42f, float(back) * kFloor, foot.z * 0.62f};
    const Vec3 wingAt{side * foot.x * 0.25f, 0.0f, -foot.z * 0.16f};
    windowedBlock(mb, streetAt, street, floors, wall, 1.5f, true);
    windowedBlock(mb, wingAt, wing, back, accent, 1.5f, true);
    curtainWall(mb, {-side * foot.x * 0.05f, 0.0f, -foot.z * 0.08f},
                {foot.x * 0.2f, float(floors) * kFloor + 0.5f, foot.z * 0.2f}, palette::GlassDay, palette::hex("4A4F55"));

    // Balconies in stacks, each with a slab, glass and a rail.
    const float face = streetAt.z + street.z * 0.5f;
    for (int f = 1; f < floors; ++f)
        for (float x : {-0.31f, 0.31f}) {
            const float y = float(f) * kFloor + 0.3f;
            const Vec3 p{foot.x * x, y, face + 0.13f};
            mb.addBox(p, {0.7f, 0.05f, 0.28f}, palette::hex("CFCBC1"));
            mb.pushSurface(surfaces::Glass);
            mb.addBox(p + Vec3{0.0f, 0.15f, 0.13f}, {0.68f, 0.24f, 0.015f}, lit(palette::hex("9DB9C6")));
            mb.popSurface();
            mb.addBox(p + Vec3{0.0f, 0.28f, 0.13f}, {0.7f, 0.02f, 0.03f}, palette::hex("4A4F55"));
        }

    // The way in.
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0.0f, 0.36f, face + 0.03f}, {0.62f, 0.72f, 0.03f}, shopWindow(palette::GlassDay));
    mb.popSurface();
    mb.addBox({0.0f, 0.78f, face + 0.18f}, {0.86f, 0.05f, 0.4f}, palette::hex("4A4F55"));
    mb.pushMatrix();
    mb.translate(wingAt);
    rooftopClutter(mb, wing * 0.9f, wing.y + 0.05f, rng);
    mb.popMatrix();
}

// --- commercial -----------------------------------------------------------

void shop(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    // Flats or a stockroom over the shop, as on any high street.
    const int floors = std::max(1, def.floors) + (rng.chance(0.55f) ? 1 : 0);
    const float h = float(floors) * kFloor + 0.12f;
    const Color walls[] = {palette::Plaster, palette::BrickPale, palette::BrickRed, palette::hex("D9CDB4")};
    const Color fronts[] = {palette::hex("2F5B44"), palette::hex("27496B"), palette::hex("8C2F2A"),
                            palette::hex("3A3A3C"), palette::hex("B98A2E")};
    const Color wall = palette::jitter(pick(rng, walls), rng, 0.05f);
    const Color front = pick(rng, fronts);
    const Vec3 body{foot.x * 0.94f, h, foot.z * 0.74f};
    const Vec3 at{0.0f, 0.0f, foot.z * 0.09f};
    const float face = at.z + body.z * 0.5f;

    // A low stockroom behind, so the block steps down at the back.
    massBlock(mb, {-foot.x * 0.14f, 0.0f, -foot.z * 0.34f}, {foot.x * 0.6f, 0.86f, foot.z * 0.26f}, wall, true, true);
    const bool pitched = floors > 1 && rng.chance(0.55f);
    massBlock(mb, at, body, wall, false, !pitched);
    if (pitched) {
        mb.pushSurface(surfaces::Tile);
        mb.addGableRoof(at + Vec3{0.0f, h, 0.0f}, body, body.z * 0.38f, palette::jitter(palette::RoofSlate, rng, 0.06f), false, 0.08f, wall, wallSurface(wall));
        mb.popSurface();
    } else {
        // A stepped gable hides the flat roof from the street.
        mb.pushSurface(wallSurface(wall));
        mb.addGroundedBox({0.0f, h, face - 0.06f}, {body.x * 0.9f, 0.2f, 0.1f}, wall);
        mb.addGroundedBox({0.0f, h + 0.2f, face - 0.06f}, {body.x * 0.42f, 0.17f, 0.1f}, wall);
        mb.popSurface();
        mb.pushMatrix(); mb.translate(at); rooftopClutter(mb, body * 0.8f, h, rng); mb.popMatrix();
    }

    // Shopfronts: timber surround, stall riser, big panes, a recessed door
    // and a sign, repeated for every unit in a parade.
    const int units = std::max(1, int(foot.x / 1.8f + 0.3f));
    const float uw = body.x / float(units);
    for (int u = 0; u < units; ++u) {
        const Color paint = units > 1 ? pick(rng, fronts) : front;
        mb.pushMatrix();
        mb.translate({-body.x * 0.5f + uw * (float(u) + 0.5f), 0.0f, face});
        mb.addBox({0.0f, 0.47f, 0.02f}, {uw * 0.94f, 0.94f, 0.05f}, paint);
        const float dx = uw * 0.3f * (u % 2 == 0 ? 1.0f : -1.0f), glassW = uw * 0.54f, gx = -dx * 0.55f;
        mb.pushSurface(surfaces::Glass);
        mb.addPanel({gx, 0.48f, 0.05f}, glassW, 0.56f, shopWindow(palette::GlassDay));
        mb.addPanel({dx, 0.4f, 0.05f}, 0.24f, 0.66f, shopWindow(palette::GlassDay));
        mb.popSurface();
        for (float m : {-1.0f / 6.0f, 1.0f / 6.0f}) mb.addBox({gx + glassW * m, 0.48f, 0.055f}, {0.025f, 0.56f, 0.02f}, paint);
        mb.addBox({0.0f, 1.0f, 0.05f}, {uw * 0.94f, 0.17f, 0.09f}, palette::shade(paint, 0.25f));
        mb.addPanel({0.0f, 1.0f, 0.097f}, uw * 0.6f, 0.07f, lit(palette::hex("F2E9D2")));
        // A striped awning, sloping, not a shelf.
        if (rng.chance(0.65f)) {
            const int stripes = std::max(5, int(uw / 0.16f));
            for (int i = 0; i < stripes; ++i) {
                const float a = -uw * 0.45f + uw * 0.9f * float(i) / float(stripes), b = a + uw * 0.9f / float(stripes);
                const Color c = i % 2 == 0 ? paint : palette::hex("EFEAE0");
                mb.addQuad({a, 0.7f, 0.42f}, {b, 0.7f, 0.42f}, {b, 0.9f, 0.08f}, {a, 0.9f, 0.08f}, c);
                mb.addQuad({a, 0.9f, 0.08f}, {b, 0.9f, 0.08f}, {b, 0.7f, 0.42f}, {a, 0.7f, 0.42f}, c.shaded(0.7f));
                mb.addQuad({a, 0.64f, 0.42f}, {b, 0.64f, 0.42f}, {b, 0.7f, 0.42f}, {a, 0.7f, 0.42f}, c.shaded(0.92f));
            }
        }
        mb.popMatrix();
    }
    mb.pushMatrix();
    mb.translate(at);
    for (int f = 1; f < floors; ++f)
        windowBand(mb, {body.x, 0.0f, body.z}, float(f) * kFloor + 0.66f, 0.46f, palette::GlassDay, 1.35f);
    windowRow(mb, { body.x * 0.5f, 0.0f, 0.0f}, body.z * 0.8f, 0.6f, 2, 0.26f, 0.34f, palette::GlassDay,  90.0f);
    windowRow(mb, {-body.x * 0.5f, 0.0f, 0.0f}, body.z * 0.8f, 0.6f, 2, 0.26f, 0.34f, palette::GlassDay, 270.0f);
    windowRow(mb, {0.0f, 0.0f, -body.z * 0.5f}, body.x * 0.96f, 0.62f, std::max(3, int(body.x / 0.9f)), 0.24f, 0.32f, palette::GlassDay, 180.0f);
    // Round the back: drainpipes, a yard door, the bins, and daylight let in through the roof.
    const Color drain = palette::hex("3B4044");
    for (float e : {-0.5f, 0.5f}) for (float q : {-0.49f, 0.44f}) mb.addCylinder({e * (body.x + 0.05f), 0.0f, q * body.z}, 0.028f, 0.028f, h, 7, drain, false);
    if (!pitched) for (int i = 0; i < 2; ++i) { mb.addGroundedBox({body.x * (0.16f + 0.2f * float(i)), h, -body.z * 0.2f}, {0.34f, 0.10f, 0.46f}, palette::hex("DAD7CE")); mb.pushSurface(surfaces::Glass); mb.addGroundedBox({body.x * (0.16f + 0.2f * float(i)), h + 0.10f, -body.z * 0.2f}, {0.28f, 0.05f, 0.40f}, shopWindow(palette::GlassDay)); mb.popSurface(); }
    mb.popMatrix();
    const float yard = -foot.z * 0.47f; mb.addGroundedBox({-foot.x * 0.24f, 0.0f, yard - 0.012f}, {0.32f, 0.66f, 0.03f}, front);
    windowRow(mb, {-foot.x * 0.06f, 0.0f, yard}, foot.x * 0.30f, 0.52f, 2, 0.24f, 0.24f, palette::GlassDay, 180.0f);
    const Color bins[] = {palette::hex("2D4F39"), palette::hex("2B3F66"), palette::hex("34383B")};
    for (int i = 0; i < 3; ++i) { const Vec3 p{foot.x * 0.24f + 0.26f * float(i), 0.0f, -foot.z * 0.33f}; if (p.x > foot.x * 0.46f) break; mb.addGroundedBox(p, {0.2f, 0.32f, 0.22f}, bins[i]); mb.addBox(p + Vec3{0.0f, 0.335f, 0.0f}, {0.22f, 0.035f, 0.25f}, palette::shade(bins[i], 0.3f)); }
}



// --- industrial -----------------------------------------------------------



// --- farm -----------------------------------------------------------------

void barn(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::BrickRed, rng, 0.08f);
    const Color roof = palette::jitter(palette::RoofSlate, rng, 0.06f);
    const float h = rng.range(1.1f, 1.45f);
    const Vec3 body{foot.x * 0.9f, 0.0f, foot.z * 0.9f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall);

    // Gambrel roof: a shallow lower pitch and a steeper upper one, which is
    // the classic barn silhouette.
    constexpr float lowerRise = 0.32f;
    constexpr float upperFraction = 0.56f;
    const bool ridgeAlongZ = foot.x >= foot.z;

    mb.pushSurface(surfaces::Tile);

    mb.addGableRoof({0.0f, h, 0.0f}, body, lowerRise, roof, ridgeAlongZ, 0.1f);
    mb.popSurface();

    // The upper pitch has to start where the lower slope has already narrowed
    // to the upper roof's width. Started at the lower ridge instead, its eaves
    // hang in mid-air and the barn sprouts a pair of dark wings twice its own
    // width -- which is exactly what it was doing.
    const float upperBase = h + lowerRise * (1.0f - upperFraction);
    const Vec3 upperFootprint = ridgeAlongZ
        ? Vec3{body.x * upperFraction, 0.0f, body.z}
        : Vec3{body.x, 0.0f, body.z * upperFraction};
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, upperBase, 0.0f}, upperFootprint, 0.52f, roof,
                    ridgeAlongZ, 0.02f);
    mb.popSurface();

    // Big sliding door with cross-bracing.
    const float doorW = std::min(1.1f, foot.x * 0.5f);
    mb.pushMatrix();
    mb.translate({0.0f, 0.5f, foot.z * 0.45f + 0.014f});
    mb.addPanel(Vec3{}, doorW, 0.92f, palette::shade(wall, 0.3f));
    mb.addPanel({0.0f, 0.0f, 0.004f}, doorW * 0.9f, 0.07f, palette::Plaster);
    mb.popMatrix();
}

void farmhouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::Plaster, rng, 0.06f);
    const Color roof = palette::jitter(palette::RoofTile, rng, 0.07f);
    const float h = rng.range(1.0f, 1.25f);
    const Vec3 body{foot.x * 0.8f, 0.0f, foot.z * 0.8f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall, true, false);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, h, 0.0f}, body, 0.62f, roof, foot.x >= foot.z, 0.12f);
    mb.popSurface();

    // Lean-to porch along the front.
    mb.addBox({0.0f, 0.86f, foot.z * 0.42f + 0.2f},
              {foot.x * 0.74f, 0.05f, 0.42f}, palette::Timber);
    for (int i = 0; i < 3; ++i) {
        const float x = float(i - 1) * foot.x * 0.3f;
        mb.addBox({x, 0.43f, foot.z * 0.42f + 0.38f}, {0.06f, 0.86f, 0.06f}, palette::Timber);
    }

    windowBand(mb, body, 0.58f, 0.34f, palette::GlassDay, 0.85f);
    door(mb, body, palette::shade(palette::Timber, 0.3f));
    chimney(mb, foot, h, rng, palette::BrickRed);
}

void silo(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const int count = std::max(1, int(foot.x / 1.1f + 0.5f));
    const float radius = std::min(foot.x / (float(count) * 2.2f), foot.z * 0.42f);

    for (int i = 0; i < count; ++i) {
        const float x = count == 1 ? 0.0f
                                   : -foot.x * 0.5f + foot.x / float(count) * (float(i) + 0.5f);
        const float h = rng.range(2.2f, 3.4f);
        const Color body = palette::jitter(palette::Concrete, rng, 0.05f);

        mb.addCylinder({x, 0.0f, 0.0f}, radius, radius, h, 10, body, false);
        // Corrugation rings.
        for (int r = 1; r < 5; ++r)
            mb.addCylinder({x, h * float(r) / 5.0f, 0.0f}, radius * 1.03f, radius * 1.03f,
                           0.03f, 10, palette::shade(body, 0.12f), false);
        mb.addCone({x, h, 0.0f}, radius * 1.06f, radius * 0.75f, 10, palette::MetalSteel);
    }
}

void greenhouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    const Color glass = palette::hex("BFE0DC");
    const Color frame = palette::MetalSteel;
    const float h = 0.9f;
    const Vec3 body{foot.x * 0.9f, 0.0f, foot.z * 0.9f};

    // Low knee wall, glazed body, and a roof made of two shallow slopes.
    mb.addGroundedBox(Vec3{}, {foot.x * 0.92f, 0.22f, foot.z * 0.92f}, palette::ConcreteDark);
    mb.addGroundedBox({0.0f, 0.22f, 0.0f}, {body.x, h, body.z}, glass, glass);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, 0.22f + h, 0.0f}, body, 0.42f, glass, foot.x >= foot.z, 0.04f);
    mb.popSurface();

    // Frame members, so it does not read as a block of jelly.
    const int bays = std::max(2, int(foot.x / 0.8f + 0.5f));
    for (int i = 0; i <= bays; ++i) {
        const float x = -foot.x * 0.45f + foot.x * 0.9f * float(i) / float(bays);
        mb.addBox({x, 0.22f + h * 0.5f, 0.0f}, {0.035f, h, foot.z * 0.91f}, frame);
    }
    mb.addBox({0.0f, 0.22f + h + 0.42f, 0.0f}, {foot.x * 0.92f, 0.04f, 0.04f}, frame);
}

void windmill(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float baseR = std::min(foot.x, foot.z) * 0.33f;
    const float h = rng.range(2.6f, 3.4f);
    const Color body = palette::jitter(palette::Plaster, rng, 0.05f);

    mb.addCylinder(Vec3{}, baseR, baseR * 0.66f, h, 10, body, false);   // tapered tower
    mb.addCone({0.0f, h, 0.0f}, baseR * 0.78f, 0.6f, 10, palette::RoofSlate);  // cap

    // Sails. The blades spin by rotating a child transform at runtime; the
    // static mesh still needs a believable set.
    const Vec3 hub{0.0f, h * 0.84f, baseR * 0.8f};
    mb.addCylinder(hub, 0.09f, 0.09f, 0.18f, 6, palette::Timber, true);

    for (int i = 0; i < 4; ++i) {
        mb.pushMatrix();
        mb.translate(hub + Vec3{0.0f, 0.0f, 0.12f});
        mb.rotateZ(float(i) * 90.0f + 18.0f);
        mb.translate(0.0f, 1.15f, 0.0f);
        mb.addBox(Vec3{}, {0.1f, 2.1f, 0.035f}, palette::Timber);
        mb.addBox({0.16f, 0.0f, 0.01f}, {0.22f, 1.9f, 0.012f}, palette::Plaster);
        mb.popMatrix();
    }

    windowRow(mb, {0.0f, 0.0f, -baseR}, baseR * 1.2f, h * 0.45f, 1, 0.2f, 0.3f,
              palette::GlassDay, 180.0f);
}


// --- utilities ------------------------------------------------------------

// A pointed or round-headed window in a wall facing z, with its stone surround.
void arched(MeshBuilder& mb, const Vec3& at, float w, float h, const Color& glass, const Color& trim, bool pointed = false) {
    const auto shape = [&](float g, float z, const Color& c, const Surface& s) { const float x = w * 0.5f + g, y0 = -h * 0.5f - g, spring = h * 0.5f - w * (pointed ? 0.8f : 0.5f), rise = w * (pointed ? 0.8f : 0.5f) + g; mb.pushSurface(s); std::vector<Vec3> p{{-x, y0, z}, {x, y0, z}}; const int n = 8; for (int i = 0; i <= n; ++i) { const float a = kPi * float(i) / float(n); const float px = std::cos(a) * x; p.push_back({px, spring + (pointed ? (1 - std::pow(std::fabs(px) / x, 1.5f)) : std::sin(a)) * rise, z}); } for (size_t i = 1; i + 1 < p.size(); ++i) mb.addTriangle(at + p[0], at + p[i], at + p[i + 1], c); mb.popSurface(); };
    shape(0.045f, 0.006f, trim, surfaces::Stone); shape(0.0f, 0.012f, glass, surfaces::Glass);
}
void eachSide(MeshBuilder& mb, const Vec3& at, const std::function<void(int)>& draw) { for (int s = 0; s < 4; ++s) { mb.pushMatrix(); mb.translate(at); mb.rotateY(float(s) * 90.0f); draw(s); mb.popMatrix(); } }
void railing(MeshBuilder& mb, const Vec3& a, const Vec3& b, float h, const Color& c) {
    const Vec3 d = b - a; const float l = d.length(); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(-d.z, d.x) * kRad2Deg); for (float y : {0.5f, 1.0f}) mb.addBox({l * 0.5f, h * y, 0}, {l, h * 0.06f, h * 0.06f}, c); const int n = std::max(1, int(l / (h * 1.4f))); for (int i = 0; i <= n; ++i) mb.addGroundedBox({l * float(i) / float(n), 0, 0}, {h * 0.07f, h, h * 0.07f}, c); mb.popMatrix();
}
// Railings right round a plot with a gap at the front for the gate.
void compound(MeshBuilder& mb, const Vec3& foot, float h, float gate, const Color& c) { const float x = foot.x * 0.485f, z = foot.z * 0.485f; railing(mb, {-x, 0, -z}, {x, 0, -z}, h, c); railing(mb, {-x, 0, -z}, {-x, 0, z}, h, c); railing(mb, {x, 0, -z}, {x, 0, z}, h, c); railing(mb, {-x, 0, z}, {-gate, 0, z}, h, c); railing(mb, {gate, 0, z}, {x, 0, z}, h, c); }
void pipeRun(MeshBuilder& mb, const Vec3& a, const Vec3& b, float r, const Color& c) { const Vec3 d = b - a; const float l = d.length(); mb.pushSurface(surfaces::Metal); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / l, -1, 1)) * kRad2Deg); mb.addCylinder({}, r, r, l, 12, c, true, true); for (float t : {0.0f, 0.5f, 1.0f}) mb.addCylinder({0, l * t - r * 0.2f, 0}, r * 1.35f, r * 1.35f, r * 0.4f, 12, c, true, true); mb.popMatrix(); mb.popSurface(); }

void pumpHouse(MeshBuilder& mb, const Vec3& foot, Rng& rng, int style) {
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.02f, foot.z * 0.36f}, foot.x * 0.9f, foot.z * 0.24f, palette::hex("9C978C")); mb.popSurface(); const Color blue = palette::hex("2F6E9E"), stone = palette::hex("D6CCB6"), iron = palette::hex("2F3437"); const float w = foot.x * 0.66f, d = foot.z * 0.52f, z = -foot.z * 0.08f;
    if (style == 0) {
        // The Victorians built them like chapels.
        const Color brick = palette::jitter(palette::hex(rng.chance(0.5f) ? "9A4F3A" : "B08455"), rng, 0.04f); const float h = 1.25f; mb.pushSurface(surfaces::Brick); mb.addGroundedBox({0, 0, z}, {w, h, d}, brick); mb.popSurface(); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, z}, {w + 0.06f, 0.16f, d + 0.06f}, palette::shade(stone, 0.2f)); mb.addBox({0, h - 0.04f, z}, {w + 0.08f, 0.09f, d + 0.08f}, stone); mb.popSurface();
        mb.pushSurface(surfaces::Tile); mb.addGableRoof({0, h, z}, {w, 0, d}, 0.72f, palette::hex("4E555C"), true, 0.07f, brick); mb.popSurface(); mb.addGroundedBox({0, h + 0.62f, z}, {0.3f, 0.26f, d * 0.5f}, palette::hex("5B6268"));
        eachSide(mb, {0, 0, z}, [&](int s) { const float len = s % 2 ? d : w, off = (s % 2 ? w : d) * 0.5f; const int n = s % 2 ? 3 : 2; for (int i = 0; i < n; ++i) { const float x = (float(i) - float(n - 1) * 0.5f) * len / float(n) * (n == 2 ? 1.25f : 1.0f); arched(mb, {x, 0.70f, off}, 0.24f, 0.72f, palette::hex("6C8490").withAlpha(0.3f), stone); mb.addBox({x, 0.62f, off + 0.018f}, {0.018f, 0.55f, 0.012f}, iron); mb.addBox({x, 0.66f, off + 0.018f}, {0.23f, 0.018f, 0.012f}, iron); } for (float e : {-0.5f, 0.5f}) { mb.pushSurface(surfaces::Brick); mb.addGroundedBox({e * (len - 0.1f), 0, off + 0.02f}, {0.13f, h, 0.05f}, palette::shade(brick, 0.1f)); mb.popSurface(); } if (s == 0) { mb.addGroundedBox({0, 0, off + 0.015f}, {0.36f, 0.70f, 0.03f}, palette::hex("27523F")); mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({0, h + 0.28f, off + 0.01f}, {0.12f, 0.12f, 0.02f}, 5, 14, palette::hex("6C8490").withAlpha(0.3f)); mb.popSurface(); } });
        const Vec3 c{w * 0.5f + 0.24f, 0, z - d * 0.3f}; mb.pushSurface(surfaces::Brick); mb.addGroundedBox(c, {0.42f, 0.5f, 0.42f}, palette::shade(brick, 0.1f)); mb.addCylinder(c + Vec3{0, 0.5f, 0}, 0.17f, 0.12f, 2.3f, 12, brick, true); mb.popSurface(); mb.addCylinder(c + Vec3{0, 2.72f, 0}, 0.16f, 0.16f, 0.1f, 12, stone, true, true);
    } else {
        // Modern: brick below, louvres above, a roof that oversails.
        const Color wall = palette::jitter(palette::hex("8A5B47"), rng, 0.04f), clad = palette::hex("56636B"); const float h = 1.05f; mb.pushSurface(surfaces::Brick); mb.addGroundedBox({0, 0, z}, {w, 0.6f, d}, wall); mb.popSurface(); mb.pushSurface(surfaces::Metal); mb.addGroundedBox({0, 0.6f, z}, {w - 0.03f, h - 0.6f, d - 0.03f}, clad); eachSide(mb, {0, 0, z}, [&](int s) { const float len = s % 2 ? d : w, off = (s % 2 ? w : d) * 0.5f; for (int i = 0; i < 5; ++i) { mb.pushMatrix(); mb.translate({0, 0.67f + 0.075f * float(i), off}); mb.rotateX(35); mb.addBox({}, {len * 0.86f, 0.012f, 0.06f}, palette::tint(clad, 0.25f)); mb.popMatrix(); } });
        const Vec3 a{-w * 0.56f, h + 0.05f, z + d * 0.64f}, b{w * 0.56f, h + 0.05f, z + d * 0.64f}, c{w * 0.56f, h + 0.34f, z - d * 0.60f}, e{-w * 0.56f, h + 0.34f, z - d * 0.60f}, t{0, 0.05f, 0}; mb.addQuad(a + t, b + t, c + t, e + t, palette::hex("6E777D")); mb.addQuad(e, c, b, a, clad); mb.addQuad(a, b, b + t, a + t, clad); mb.addQuad(b, c, c + t, b + t, clad); mb.addQuad(c, e, e + t, c + t, clad); mb.addQuad(e, a, a + t, e + t, clad); mb.addGroundedBox({0, h, z - d * 0.28f}, {w * 0.98f, 0.24f, d * 0.4f}, clad); mb.popSurface();
        mb.addGroundedBox({-w * 0.24f, 0, z + d * 0.5f + 0.01f}, {0.5f, 0.72f, 0.03f}, blue); mb.addBox({-w * 0.24f, 0.36f, z + d * 0.5f + 0.03f}, {0.012f, 0.70f, 0.01f}, iron); mb.addBox({w * 0.24f, 0.46f, z + d * 0.5f + 0.012f}, {0.3f, 0.2f, 0.02f}, palette::hex("F1F3F2")); mb.addBox({w * 0.24f, 0.46f, z + d * 0.5f + 0.024f}, {0.24f, 0.05f, 0.01f}, blue);
    }
    // The mains coming up, with their valves.
    for (int i = 0; i < 2; ++i) { const float x = -foot.x * 0.40f + 0.0f, y = 0.20f, zz = foot.z * (0.10f + 0.16f * float(i)); (void)x; const Vec3 a{-w * 0.5f, y, zz - 0.2f}, b{-foot.x * 0.44f, y, zz - 0.2f}; pipeRun(mb, b, a, 0.085f, blue); pipeRun(mb, b - Vec3{0, 0.2f, 0}, b, 0.085f, blue); const Vec3 v = lerp(a, b, 0.5f); mb.addCylinder(v, 0.03f, 0.03f, 0.24f, 7, iron, false); mb.addCylinder(v + Vec3{0, 0.24f, 0}, 0.10f, 0.10f, 0.02f, 12, palette::hex("B5302A"), true, true); }
    compound(mb, foot, 0.42f, 0.42f, iron); for (float x : {0.36f, 0.42f}) { mb.pushSurface(surfaces::Foliage); nature::foliage(mb, {foot.x * x, 0.22f, foot.z * (x > 0.4f ? 0.1f : 0.38f)}, {0.2f, 0.2f, 0.2f}, palette::hex("5C8A42"), rng, 9); mb.popSurface(); }
}

void treatmentWorks(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    // Settling tanks: a low wall, a channel round the rim, a turning bridge to walk
    // out on. Digesters under green domes, beds, and somewhere for the people.
    const Color wall = palette::hex("A9A69C"), rust = palette::hex("7B8489"), rail = palette::hex("D9C23C"), brick = palette::jitter(palette::hex("9B5B45"), rng, 0.04f); const int tanks = std::clamp(int(foot.x * foot.z / 4.5f + 0.5f), 2, 5); const float r = std::min(std::min(foot.x, foot.z) * 0.20f, foot.x * (tanks > 2 ? 0.14f : 0.20f));
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.02f, foot.z * 0.02f}, foot.x * 0.95f, foot.z * 0.09f, palette::hex("8E8B84")); mb.addFlatQuad({-foot.x * 0.33f, 0.021f, foot.z * 0.26f}, foot.x * 0.27f, foot.z * 0.40f, palette::hex("8E8B84")); mb.popSurface();
    for (int i = 0; i < tanks; ++i) {
        const bool rear = i % 2 == 0; const int row = i / 2; const Vec3 c{rear ? foot.x * (-0.30f + 0.30f * float(row)) : foot.x * (0.02f + 0.30f * float(row)), 0, (rear ? -0.27f : 0.27f) * foot.z}; mb.pushSurface(surfaces::OldConcrete); mb.addCylinder(c, r, r, 0.15f, 36, wall, false); mb.popSurface();
        const Color water = palette::hex(i % 3 == 2 ? "5C5A3E" : "4E6A62"); const int n = 36; for (int k = 0; k < n; ++k) { const float a = float(k) * kTwoPi / n, b = float(k + 1) * kTwoPi / n; const Vec3 u{std::cos(a), 0, std::sin(a)}, v{std::cos(b), 0, std::sin(b)}, y{0, 0.15f, 0}, deep{0, 0.10f, 0}; mb.pushSurface(surfaces::OldConcrete); mb.addQuad(c + v * r + y, c + u * r + y, c + u * r * 0.95f + y, c + v * r * 0.95f + y, palette::tint(wall, 0.1f)); mb.addQuad(c + v * r * 0.95f + y, c + u * r * 0.95f + y, c + u * r * 0.95f + deep, c + v * r * 0.95f + deep, wall); mb.addQuad(c + v * r * 0.86f + y * 0.93f, c + u * r * 0.86f + y * 0.93f, c + u * r * 0.84f + y * 0.93f, c + v * r * 0.84f + y * 0.93f, palette::tint(wall, 0.2f)); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addTriangle(c + deep, c + v * r * 0.95f + deep, c + u * r * 0.95f + deep, water.withAlpha(1.0f)); mb.popSurface(); }
        mb.pushMatrix(); mb.translate(c); mb.rotateY(rng.range(0.0f, 360.0f)); mb.pushSurface(surfaces::Metal); mb.addBox({r * 0.48f, 0.185f, 0}, {r * 1.04f, 0.014f, 0.075f}, rust); for (float e : {-0.036f, 0.036f}) railing(mb, {0, 0.19f, e}, {r, 0.19f, e}, 0.105f, rail); mb.addCylinder({}, 0.055f, 0.055f, 0.25f, 14, rust, true); mb.addBox({r * 0.99f, 0.17f, 0}, {0.07f, 0.05f, 0.10f}, palette::hex("2F6E9E")); mb.popSurface(); mb.popMatrix();
    }
    // Digesters.
    for (int i = 0; i < 2; ++i) { const Vec3 c{foot.x * 0.37f, 0, foot.z * (-0.34f + 0.23f * float(i))}; const float q = std::min(foot.x, foot.z) * 0.095f; mb.pushSurface(surfaces::Metal); mb.addCylinder(c, q, q, 0.46f, 24, palette::hex("4F7B62"), false); for (float y : {0.12f, 0.24f, 0.36f}) mb.addCylinder(c + Vec3{0, y, 0}, q * 1.015f, q * 1.015f, 0.012f, 24, palette::hex("3E634F"), true, true); mb.addFacetedSphere(c + Vec3{0, 0.45f, 0}, {q * 1.0f, q * 0.42f, q * 1.0f}, 7, 24, palette::hex("DDE2DF")); mb.popSurface(); pipeRun(mb, c + Vec3{0, 0.45f + q * 0.4f, 0}, c + Vec3{-q * 1.4f, 0.45f + q * 0.4f, 0}, 0.014f, rail); pipeRun(mb, c + Vec3{-q * 1.4f, 0, 0}, c + Vec3{-q * 1.4f, 0.45f + q * 0.4f, 0}, 0.014f, rail); }
    // The control room: brick, windows, a pitched roof, an aerial.
    const float w = foot.x * 0.20f, d = foot.z * 0.15f; const Vec3 h{-foot.x * 0.34f, 0, foot.z * 0.18f}; mb.pushSurface(surfaces::Brick); mb.addGroundedBox(h, {w, 0.40f, d}, brick); mb.popSurface(); mb.pushSurface(surfaces::Tile); mb.addHipRoof(h + Vec3{0, 0.40f, 0}, {w + 0.05f, 0, d + 0.05f}, 0.20f, palette::hex("515860")); mb.popSurface(); eachSide(mb, h, [&](int s) { const float len = s % 2 ? d : w, off = (s % 2 ? w : d) * 0.5f; const int n = s % 2 ? 2 : 3; for (int i = 0; i < n; ++i) { const float x = len * ((float(i) + 0.5f) / float(n) - 0.5f); if (s == 0 && i == 1) { mb.addGroundedBox({x, 0, off + 0.004f}, {0.085f, 0.24f, 0.012f}, palette::hex("2F6E9E")); continue; } mb.addBox({x, 0.25f, off + 0.002f}, {0.115f, 0.145f, 0.010f}, palette::hex("ECE9E0")); mb.pushSurface(surfaces::Glass); mb.addBox({x, 0.25f, off + 0.006f}, {0.095f, 0.125f, 0.010f}, palette::GlassDay.withAlpha(0.1f + 0.85f * rng.range(0.0f, 1.0f))); mb.popSurface(); } });
    // Filter beds, and the main running across to the river.
    for (int i = 0; i < 3; ++i) { const Vec3 b{-foot.x * 0.34f, 0, foot.z * (0.32f + 0.055f * float(i))}; mb.pushSurface(surfaces::OldConcrete); mb.addGroundedBox(b, {foot.x * 0.24f, 0.06f, foot.z * 0.045f}, wall); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addFlatQuad(b + Vec3{0, 0.0615f, 0}, foot.x * 0.225f, foot.z * 0.034f, palette::hex("53706A")); mb.popSurface(); }
    pipeRun(mb, {-foot.x * 0.45f, 0.06f, 0.0f}, {foot.x * 0.45f, 0.06f, 0.0f}, 0.032f, palette::hex("2F6E9E")); compound(mb, foot, 0.17f, 0.24f, palette::hex("5A6166")); for (int i = 0; i < 9; ++i) { mb.pushSurface(surfaces::Foliage); nature::foliage(mb, {foot.x * (-0.46f + 0.115f * float(i)), 0.10f, -foot.z * 0.465f}, {0.13f, 0.12f, 0.09f}, palette::hex("4F7C3B"), rng, 7); mb.popSurface(); }
}

void waterTower(MeshBuilder& mb, const Vec3& foot, Rng& rng, int style) {
    const float R = std::min(foot.x, foot.z) * 0.36f; const Color steels[] = {palette::hex("C9D6DC"), palette::hex("E4E6E3"), palette::hex("8FB0BF"), palette::hex("7F9A86")}; const Color c = steels[rng.range(0, 4)], dark = palette::hex("4A5258");
    if (style == 0) {
        // Legs and braces, a tank with a rounded belly, a walkway round it and a tin hat.
        const float h = rng.range(1.9f, 2.5f); mb.pushSurface(surfaces::Metal); std::vector<Vec3> lo, hi; for (int i = 0; i < 6; ++i) { const float a = float(i) * kTwoPi / 6; lo.push_back({std::cos(a) * R * 1.05f, 0, std::sin(a) * R * 1.05f}); hi.push_back({std::cos(a) * R * 0.88f, h, std::sin(a) * R * 0.88f}); } for (size_t i = 0; i < 6; ++i) { const size_t j = (i + 1) % 6; pipeRun(mb, lo[i], hi[i], 0.035f, dark); for (int t = 0; t < 2; ++t) { const float u = 0.5f * float(t), v = u + 0.5f; pipeRun(mb, lerp(lo[i], hi[i], u), lerp(lo[j], hi[j], v), 0.010f, dark); pipeRun(mb, lerp(lo[j], hi[j], u), lerp(lo[i], hi[i], v), 0.010f, dark); pipeRun(mb, lerp(lo[i], hi[i], v), lerp(lo[j], hi[j], v), 0.016f, dark); } }
        mb.addFacetedSphere({0, h + 0.10f, 0}, {R, 0.42f, R}, 9, 30, c); mb.addCylinder({0, h + 0.10f, 0}, R, R, 0.80f, 30, c, false); for (float y : {0.30f, 0.60f}) mb.addCylinder({0, h + y, 0}, R * 1.012f, R * 1.012f, 0.02f, 30, palette::shade(c, 0.2f), true, true); mb.addCone({0, h + 0.90f, 0}, R * 1.08f, 0.42f, 30, palette::shade(c, 0.35f)); mb.addFacetedSphere({0, h + 1.34f, 0}, Vec3{0.05f}, 5, 8, dark); mb.addCylinder({0, h + 0.08f, 0}, R * 1.16f, R * 1.16f, 0.025f, 30, dark, true, true); mb.addCylinder({}, 0.075f, 0.075f, h, 12, c, false); mb.popSurface();
        for (int i = 0; i < 20; ++i) { const float a = float(i) * kTwoPi / 20, b = float(i + 1) * kTwoPi / 20; railing(mb, {std::cos(a) * R * 1.15f, h + 0.10f, std::sin(a) * R * 1.15f}, {std::cos(b) * R * 1.15f, h + 0.10f, std::sin(b) * R * 1.15f}, 0.15f, dark); }
        for (float e : {-0.05f, 0.05f}) pipeRun(mb, {R * 1.12f, 0, e}, {R * 1.12f, h + 0.9f, e}, 0.008f, dark); for (int i = 0; i < 26; ++i) mb.addBox({R * 1.12f, 0.1f + float(i) * (h + 0.8f) / 26, 0}, {0.012f, 0.012f, 0.10f}, dark);
    } else if (style == 1) {
        // The American one: a ball on a flared stem, with the town's stripe round it.
        const float h = rng.range(2.3f, 2.9f), q = R * 1.05f; const Color stripe = palette::hex(rng.chance(0.5f) ? "2F6E9E" : "B5382E"); mb.pushSurface(surfaces::Paint); const int n = 14; for (int i = 0; i < n; ++i) { const auto w = [&](float u) { return R * (0.20f + 0.55f * std::pow(1 - u, 5.0f) + 0.35f * std::pow(u, 7.0f)); }; const float u = float(i) / n, v = float(i + 1) / n; mb.addCylinder({0, h * u, 0}, w(u), w(v), h / n + 0.001f, 26, c, false); } mb.addFacetedSphere({0, h + q * 0.62f, 0}, {q, q * 0.78f, q}, 16, 34, c); mb.addCylinder({0, h + q * 0.50f, 0}, q * 1.004f, q * 1.012f, q * 0.10f, 34, stripe, true, true); mb.addCylinder({0, h + q * 0.60f, 0}, q * 1.012f, q * 1.004f, q * 0.04f, 34, stripe, true, true); mb.addCylinder({0, h + q * 1.38f, 0}, 0.10f, 0.10f, 0.08f, 12, dark, true); mb.popSurface(); mb.addFacetedSphere({0, h + q * 1.38f + 0.14f, 0}, Vec3{0.035f}, 5, 7, palette::hex("FF4B3A").withAlpha(0.0f)); mb.addGroundedBox({0, 0, R * 0.72f}, {0.18f, 0.36f, 0.08f}, dark);
    } else {
        // The old brick one: arches up the sides and an iron tank for a hat.
        const Color brick = palette::jitter(palette::hex("9A5A42"), rng, 0.04f), stone = palette::hex("D3C8AF"); const float h = 2.3f, q = R * 0.86f; mb.pushSurface(surfaces::Brick); mb.addCylinder({}, q * 1.06f, q, h, 8, brick, false); mb.popSurface(); mb.pushSurface(surfaces::Stone); for (float y : {0.0f, 0.78f, 1.54f, 2.24f}) mb.addCylinder({0, y, 0}, q * 1.13f, q * 1.10f, 0.08f, 8, stone, true, true); mb.popSurface();
        for (int s = 0; s < 8; ++s) { mb.pushMatrix(); mb.rotateY(float(s) * 45 + 22.5f); const auto face = [&](float y) { return q * (1.06f - 0.06f * y / h) + 0.012f; }; for (int l = 0; l < 3; ++l) if (l || s != 7) arched(mb, {0, 0.44f + 0.76f * float(l), face(0.24f + 0.76f * float(l))}, 0.15f, 0.42f, palette::hex("5F7680").withAlpha(0.35f), stone); else mb.addGroundedBox({0, 0.08f, face(0.1f)}, {0.24f, 0.5f, 0.03f}, palette::hex("27523F")); mb.popMatrix(); }
        mb.pushSurface(surfaces::Metal); const Color tank = palette::hex("5E7A6A"); mb.addCylinder({0, h, 0}, q * 1.16f, q * 1.16f, 0.62f, 24, tank, false, true); for (int i = 0; i < 24; ++i) { const float a = float(i) * kTwoPi / 24; mb.addGroundedBox({std::cos(a) * q * 1.16f, h, std::sin(a) * q * 1.16f}, {0.02f, 0.62f, 0.02f}, palette::shade(tank, 0.25f)); } mb.addCone({0, h + 0.62f, 0}, q * 1.24f, 0.55f, 24, palette::hex("4E555C")); mb.addCylinder({0, h + 1.12f, 0}, 0.012f, 0.008f, 0.5f, 6, dark, true); mb.popSurface();
    }
    if (rng.chance(0.5f)) compound(mb, foot, 0.3f, 0.3f, dark);
}

void church(MeshBuilder& mb, const Vec3& foot, Rng& rng, int style) {
    const float w = foot.x * 0.44f, d = foot.z * 0.66f, z = -foot.z * 0.12f, front = z + d * 0.5f; const Color panes = lit(palette::hex("6E5AA0")), iron = palette::hex("3A3F44");
    mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, 0.022f, foot.z * 0.42f}, 0.6f, foot.z * 0.16f, palette::hex("A39C8E")); mb.popSurface();
    const auto cross = [&](const Vec3& at, float s, const Color& c) { mb.addGroundedBox(at, {s * 0.10f, s, s * 0.10f}, c); mb.addBox(at + Vec3{0, s * 0.66f, 0}, {s * 0.55f, s * 0.10f, s * 0.10f}, c); };
    const auto crenels = [&](const Vec3& at, float s, const Color& c) { eachSide(mb, at, [&](int) { for (int i = 0; i < 5; ++i) if (i % 2 == 0) mb.addGroundedBox({(float(i) - 2) * s / 5, 0, s * 0.5f - 0.04f}, {s / 5, 0.16f, 0.08f}, c); }); };
    if (style == 2) {
        // New England: white boards, tall clear windows, a columned porch, a slender steeple in stages.
        const Color white = palette::hex("F0F0EA"), shingle = palette::hex("4B5157"); const float h = 1.55f; mb.addGroundedBox({0, 0, z}, {w + 0.08f, 0.2f, d + 0.08f}, palette::hex("8E877B")); mb.addGroundedBox({0, 0.2f, z}, {w, h - 0.2f, d}, white); for (int i = 0; i < 15; ++i) mb.addBox({0, 0.25f + float(i) * 0.087f, z}, {w + 0.012f, 0.010f, d + 0.012f}, palette::shade(white, 0.12f)); mb.pushSurface(surfaces::Tile); mb.addGableRoof({0, h, z}, {w, 0, d}, 0.75f, shingle, true, 0.09f, white); mb.popSurface();
        for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.translate({e * w * 0.5f, 0.92f, z + d * (-0.36f + 0.24f * float(i))}); mb.rotateY(e * 90); arched(mb, {0, 0, 0}, 0.24f, 0.88f, palette::hex("8FA9B4").withAlpha(0.3f), white); mb.addBox({0, 0, 0.018f}, {0.014f, 0.8f, 0.01f}, white); for (float y : {-0.25f, -0.05f, 0.15f}) mb.addBox({0, y, 0.018f}, {0.23f, 0.014f, 0.01f}, white); for (float s : {-0.17f, 0.17f}) mb.addBox({s, -0.04f, 0.012f}, {0.08f, 0.8f, 0.02f}, palette::hex("2F4A3C")); mb.popMatrix(); }
        mb.addGroundedBox({0, 0, front + 0.3f}, {w * 0.86f, 0.2f, 0.62f}, palette::hex("8E877B")); for (float x : {-0.38f, -0.13f, 0.13f, 0.38f}) mb.addCylinder({x * w, 0.2f, front + 0.5f}, 0.055f, 0.045f, 1.15f, 14, white, true, true); mb.addBox({0, 1.40f, front + 0.3f}, {w * 0.88f, 0.12f, 0.6f}, white); mb.pushSurface(surfaces::Tile); mb.addGableRoof({0, 1.46f, front + 0.3f}, {w * 0.88f, 0, 0.6f}, 0.36f, shingle, true, 0.04f, white); mb.popSurface(); mb.addGroundedBox({0, 0.2f, front + 0.01f}, {0.36f, 0.72f, 0.03f}, palette::hex("8C2F2A"));
        const Vec3 t{0, 0, front - w * 0.24f}; mb.addGroundedBox(t + Vec3{0, 1.4f, 0}, {w * 0.42f, 1.3f, w * 0.42f}, white); mb.addBox(t + Vec3{0, 2.70f, 0}, {w * 0.48f, 0.07f, w * 0.48f}, white); eachSide(mb, t + Vec3{0, 2.40f, 0}, [&](int s) { if (s == 0) { mb.addFacetedSphere({0, 0.02f, w * 0.21f}, {0.13f, 0.13f, 0.02f}, 5, 16, palette::hex("22262A")); mb.addBox({0, 0.06f, w * 0.21f + 0.025f}, {0.012f, 0.09f, 0.01f}, palette::hex("E0C060")); mb.addBox({0.03f, 0.02f, w * 0.21f + 0.025f}, {0.07f, 0.012f, 0.01f}, palette::hex("E0C060")); } });
        mb.addCylinder(t + Vec3{0, 2.73f, 0}, w * 0.17f, w * 0.17f, 0.62f, 8, white, true); for (int i = 0; i < 8; ++i) { mb.pushMatrix(); mb.translate(t + Vec3{0, 3.03f, 0}); mb.rotateY(float(i) * 45 + 22.5f); mb.addBox({0, 0, w * 0.158f}, {0.09f, 0.40f, 0.02f}, palette::hex("333A40")); mb.popMatrix(); } mb.addCylinder(t + Vec3{0, 3.35f, 0}, w * 0.20f, w * 0.19f, 0.06f, 8, white, true, true); mb.pushSurface(surfaces::Metal); mb.addCone(t + Vec3{0, 3.41f, 0}, w * 0.165f, 1.9f, 8, rng.chance(0.5f) ? white : palette::hex("6E8C80")); mb.popSurface(); cross(t + Vec3{0, 5.25f, 0}, 0.3f, palette::hex("C9A84A")); return;
    }
    const Color stones[] = {palette::hex("CFC4AA"), palette::hex("A9A294"), palette::hex("B99F78"), palette::hex("8F8C86")}; const Color stone = palette::jitter(stones[rng.range(0, 4)], rng, 0.03f), trim = palette::tint(stone, 0.22f), tiles = style == 0 ? palette::hex("4F565E") : palette::jitter(palette::hex("9A5238"), rng, 0.04f); const float h = 1.45f; const bool gothic = style == 0;
    // Nave, chancel and an aisle with a lean-to, buttresses between the windows.
    mb.pushSurface(surfaces::Stone); mb.addGroundedBox({0, 0, z}, {w, h, d}, stone); mb.addGroundedBox({0, 0, z - d * 0.5f - 0.32f}, {w * 0.7f, h * 0.74f, 0.7f}, stone); mb.addGroundedBox({0, 0, z}, {w + 0.10f, 0.18f, d + 0.10f}, palette::shade(stone, 0.12f)); for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 5; ++i) { const float at = z + d * (-0.48f + 0.24f * float(i)); mb.addGroundedBox({e * (w * 0.5f + 0.07f), 0, at}, {0.16f, h * 0.62f, 0.14f}, stone); mb.addGroundedBox({e * (w * 0.5f + 0.04f), h * 0.62f, at}, {0.09f, h * 0.26f, 0.12f}, stone); } mb.popSurface();
    mb.pushSurface(surfaces::Tile); mb.addGableRoof({0, h, z}, {w, 0, d}, gothic ? 1.05f : 0.72f, tiles, true, 0.08f, stone); mb.addGableRoof({0, h * 0.74f, z - d * 0.5f - 0.32f}, {w * 0.7f, 0, 0.7f}, gothic ? 0.7f : 0.48f, tiles, true, 0.06f, stone); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.translate({e * w * 0.5f, 0.84f, z + d * (-0.36f + 0.24f * float(i))}); mb.rotateY(e * 90); arched(mb, {0, 0, 0}, 0.22f, gothic ? 0.86f : 0.62f, panes, trim, gothic); mb.addBox({0, -0.08f, 0.018f}, {0.016f, 0.6f, 0.01f}, trim); mb.popMatrix(); }
    { mb.pushMatrix(); mb.translate({0, 0.72f, z - d * 0.5f - 0.67f}); mb.rotateY(180); arched(mb, {0, 0, 0}, 0.40f, 0.86f, panes, trim, gothic); mb.popMatrix(); }
    const float s = w * (gothic ? 0.44f : 0.56f), th = gothic ? 2.7f : 2.45f; const Vec3 t = gothic ? Vec3{w * 0.5f * rng.sign(), 0, front - s * 0.35f} : Vec3{0, 0, front + s * 0.32f}; mb.pushSurface(surfaces::Stone); mb.addGroundedBox(t, {s, th, s}, stone); for (float y : {0.0f, th * 0.42f, th * 0.70f, th}) mb.addBox(t + Vec3{0, y + 0.03f, 0}, {s + 0.07f, 0.06f, s + 0.07f}, trim); for (float x : {-1.0f, 1.0f}) for (float q : {-1.0f, 1.0f}) mb.addGroundedBox(t + Vec3{x * s * 0.5f, 0, q * s * 0.5f}, {0.15f, th * 0.72f, 0.15f}, stone);
    if (gothic) { for (float x : {-1.0f, 1.0f}) for (float q : {-1.0f, 1.0f}) { mb.addGroundedBox(t + Vec3{x * s * 0.46f, th, q * s * 0.46f}, {0.10f, 0.22f, 0.10f}, trim); mb.addPyramid(t + Vec3{x * s * 0.46f, th + 0.22f, q * s * 0.46f}, {0.11f, 0, 0.11f}, 0.26f, trim); } } else { crenels(t + Vec3{0, th + 0.06f, 0}, s + 0.04f, trim); } mb.popSurface();
    if (gothic) { mb.pushSurface(rng.chance(0.5f) ? surfaces::Stone : surfaces::Tile); mb.addCone(t + Vec3{0, th + 0.05f, 0}, s * 0.52f, 2.3f, 8, rng.chance(0.5f) ? palette::shade(stone, 0.06f) : palette::hex("5F8374")); mb.popSurface(); cross(t + Vec3{0, th + 2.25f, 0}, 0.28f, iron); for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.translate(t + Vec3{0, th + 0.5f, 0}); mb.rotateY(float(i) * 90); mb.addBox({0, 0, s * 0.42f}, {0.10f, 0.22f, 0.12f}, trim); mb.popMatrix(); } } else { mb.pushSurface(surfaces::Tile); mb.addPyramid(t + Vec3{0, th + 0.04f, 0}, {s * 0.84f, 0, s * 0.84f}, 0.34f, tiles); mb.popSurface(); mb.addCylinder(t + Vec3{0, th + 0.1f, 0}, 0.012f, 0.010f, 1.0f, 6, iron, true); mb.addBox(t + Vec3{0.13f, th + 0.98f, 0}, {0.26f, 0.16f, 0.008f}, palette::hex("F2F2EE")); mb.addBox(t + Vec3{0.13f, th + 0.98f, 0}, {0.26f, 0.035f, 0.012f}, palette::hex("C22A2A")); mb.addBox(t + Vec3{0.13f, th + 0.98f, 0}, {0.035f, 0.16f, 0.012f}, palette::hex("C22A2A")); }
    eachSide(mb, t, [&](int side) { arched(mb, {0, th * 0.84f, s * 0.5f}, s * 0.34f, th * 0.20f, palette::hex("2E3236"), trim, gothic); for (int i = 0; i < 4; ++i) mb.addBox({0, th * 0.78f + 0.055f * float(i), s * 0.5f + 0.02f}, {s * 0.30f, 0.014f, 0.02f}, trim); if (side == 0) { mb.addFacetedSphere({0, th * 0.58f, s * 0.5f + 0.005f}, {0.13f, 0.13f, 0.02f}, 5, 18, palette::hex("1F3B63")); mb.addBox({0, th * 0.58f + 0.04f, s * 0.5f + 0.03f}, {0.012f, 0.09f, 0.01f}, palette::hex("E0C060")); } });
    // The west door, under a porch.
    if (gothic) { arched(mb, {0, 0.42f, front}, 0.42f, 0.84f, palette::hex("4A3122"), trim, true); arched(mb, {0, 1.42f, front}, 0.46f, 0.72f, panes, trim, true); } else arched(mb, t + Vec3{0, 0.38f, s * 0.5f}, 0.36f, 0.74f, palette::hex("4A3122"), trim);
    for (int i = 0; i < 9; ++i) { const float x = foot.x * (i % 2 ? 0.36f : -0.38f) + rng.range(-0.1f, 0.1f), q = foot.z * (-0.4f + 0.09f * float(i)); mb.pushSurface(surfaces::Stone); mb.addGroundedBox({x, 0, q}, {0.13f, rng.range(0.15f, 0.24f), 0.035f}, palette::jitter(palette::hex("9B978C"), rng, 0.05f)); mb.popSurface(); }
}

// Clean and compact: two turbine houses with tall intakes.
void gasPlant(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color clad = palette::jitter(palette::hex("C7CDD1"), rng, 0.03f), blue = palette::hex("3E6E96");
    for (int i = 0; i < 2; ++i) {
        const float x = foot.x * (i == 0 ? -0.27f : 0.09f);
        mb.pushSurface(surfaces::Metal);
        mb.addGroundedBox({x, 0.0f, -foot.z * 0.08f}, {foot.x * 0.28f, 1.15f, foot.z * 0.66f}, clad);
        mb.popSurface();
        mb.addBox({x, 0.95f, -foot.z * 0.08f}, {foot.x * 0.285f, 0.13f, foot.z * 0.665f}, blue);
        // Air intake, stepped up over the roof.
        mb.addGroundedBox({x, 1.15f, foot.z * 0.1f}, {foot.x * 0.24f, 0.62f, foot.z * 0.22f}, palette::tint(clad, 0.2f));
        for (int k = 0; k < 4; ++k)
            mb.addBox({x, 1.27f + 0.13f * float(k), foot.z * 0.21f + 0.012f}, {foot.x * 0.2f, 0.05f, 0.02f}, palette::hex("4C545B"));
        mb.pushSurface(surfaces::Metal);
        mb.addCylinder({x, 0.0f, -foot.z * 0.42f}, 0.17f, 0.15f, 3.1f, 16, palette::MetalSteel, false);
        mb.addCylinder({x, 3.0f, -foot.z * 0.42f}, 0.19f, 0.19f, 0.12f, 16, blue, true);
        mb.addBox({x, 0.7f, -foot.z * 0.41f}, {0.24f, 0.34f, 0.3f}, clad);
        mb.popSurface();
    }
    // Gas holder and its pipework.
    const Vec3 tank{foot.x * 0.37f, 0.0f, -foot.z * 0.28f};
    mb.pushSurface(surfaces::Metal);
    mb.addCylinder(tank, 0.34f, 0.34f, 0.95f, 16, palette::hex("DDE1E3"), false);
    mb.addCone(tank + Vec3{0.0f, 0.95f, 0.0f}, 0.35f, 0.14f, 16, palette::hex("DDE1E3"));
    mb.popSurface();
    mb.addBox({foot.x * 0.22f, 0.3f, tank.z}, {foot.x * 0.2f, 0.07f, 0.07f}, palette::hex("D8B23A"));
    // Transformers behind a fence line.
    for (int k = 0; k < 3; ++k) {
        const Vec3 p{foot.x * 0.36f, 0.0f, foot.z * (0.0f + 0.15f * float(k))};
        mb.addGroundedBox(p, {0.36f, 0.32f, 0.24f}, palette::hex("7C8A86"));
        for (float e : {-0.1f, 0.0f, 0.1f})
            mb.addCylinder(p + Vec3{e, 0.32f, 0.0f}, 0.022f, 0.016f, 0.2f, 6, palette::hex("6B4436"), true);
    }
    mb.addGroundedBox({-foot.x * 0.2f, 0.0f, foot.z * 0.38f}, {foot.x * 0.4f, 0.6f, 0.42f}, palette::hex("B9A58A"));
    windowRow(mb, {-foot.x * 0.2f, 0.0f, foot.z * 0.38f + 0.21f}, foot.x * 0.38f, 0.34f, 4, 0.2f, 0.24f, palette::GlassDay, 0.0f);
}

// Waist-in profile of a cooling tower, narrowest around 60% of the way up.
float hyperbolicRadius(float t) {
    return lerpf(1.0f, 0.72f, std::sin(saturate(t) * kPi * 0.62f)) + t * t * 0.22f;
}

void coolingTower(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    // Hyperbolic towers approximated by stacked rings -- unmistakably nuclear.
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * foot.x * 0.24f;
        const float z = -foot.z * 0.2f;
        const float h = rng.range(3.6f, 4.4f);
        constexpr int rings = 7;

        for (int r = 0; r < rings; ++r) {
            const float t0 = float(r) / float(rings);
            const float t1 = float(r + 1) / float(rings);
            const float r0 = hyperbolicRadius(t0) * foot.x * 0.2f;
            const float r1 = hyperbolicRadius(t1) * foot.x * 0.2f;
            mb.addCylinder({x, h * t0, z}, r0, r1, h / float(rings), 12,
                           palette::jitter(palette::Concrete, rng, 0.03f), false);
        }
    }

    // Reactor containment dome.
    mb.addCylinder({foot.x * 0.22f, 0.0f, foot.z * 0.3f}, 0.68f, 0.68f, 1.1f, 12,
                   palette::Concrete, false);
    mb.addFacetedSphere({foot.x * 0.22f, 1.1f, foot.z * 0.3f}, {0.68f, 0.5f, 0.68f}, 3, 12,
                        palette::hex("C2D4C7"));

    mb.addGroundedBox({-foot.x * 0.28f, 0.0f, foot.z * 0.32f},
                      {foot.x * 0.34f, 0.9f, foot.z * 0.26f}, palette::ConcreteDark);
}

void solarArray(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    const int rows = std::max(2, int(foot.z / 0.9f + 0.5f));
    const int cols = std::max(2, int(foot.x / 1.2f + 0.5f));
    const Color panel = palette::hex("1E3356");
    const Color frame = palette::MetalSteel;

    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const float x = -foot.x * 0.5f + foot.x / float(cols) * (float(c) + 0.5f);
            const float z = -foot.z * 0.5f + foot.z / float(rows) * (float(r) + 0.5f);

            mb.pushMatrix();
            mb.translate({x, 0.32f, z});
            mb.rotateX(-28.0f);
            mb.addBox(Vec3{}, {foot.x / float(cols) * 0.88f, 0.03f, foot.z / float(rows) * 0.6f},
                      panel, palette::tint(panel, 0.12f));
            mb.popMatrix();

            mb.addBox({x, 0.16f, z}, {0.05f, 0.32f, 0.05f}, frame);
        }

    // Inverter cabin.
    mb.addGroundedBox({foot.x * 0.4f, 0.0f, foot.z * 0.42f}, {0.5f, 0.5f, 0.4f},
                      palette::Concrete);
}

void windTurbine(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)foot;
    const float h = rng.range(4.2f, 5.6f);
    const Color white = palette::hex("EEF2F6");

    mb.addCylinder(Vec3{}, 0.22f, 0.1f, h, 10, white, false);
    mb.addCylinder(Vec3{}, 0.36f, 0.34f, 0.12f, 10, palette::Concrete, true);

    mb.pushMatrix();
    mb.translate(0.0f, h, 0.0f);
    mb.addBox({0.0f, 0.06f, -0.08f}, {0.2f, 0.18f, 0.6f}, white);   // nacelle

    // Blades, 120 degrees apart.
    for (int i = 0; i < 3; ++i) {
        mb.pushMatrix();
        mb.translate(0.0f, 0.06f, 0.22f);
        mb.rotateZ(float(i) * 120.0f);
        mb.translate(0.0f, 1.5f, 0.0f);
        mb.addBox(Vec3{}, {0.13f, 2.9f, 0.03f}, white, palette::shade(white, 0.1f));
        mb.popMatrix();
    }
    mb.addCylinder({0.0f, 0.06f, 0.2f}, 0.09f, 0.06f, 0.1f, 6, white, true);
    mb.popMatrix();
}

void hydroDam(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color concrete = palette::jitter(palette::Concrete, rng, 0.04f);
    constexpr float h = 2.2f;

    // Dam wall, battered on the downstream face.
    mb.addGroundedBox(Vec3{}, {foot.x * 0.96f, h, foot.z * 0.55f}, concrete);
    mb.pushMatrix();
    mb.translate(0.0f, 0.0f, -foot.z * 0.32f);
    mb.rotateX(-12.0f);
    mb.addGroundedBox(Vec3{}, {foot.x * 0.96f, h * 0.95f, foot.z * 0.25f},
                      palette::shade(concrete, 0.1f));
    mb.popMatrix();

    // Roadway along the crest.
    mb.addBox({0.0f, h + 0.08f, 0.0f}, {foot.x, 0.16f, foot.z * 0.62f}, palette::Asphalt);
    for (int i = 0; i <= 6; ++i) {
        const float x = -foot.x * 0.5f + foot.x * float(i) / 6.0f;
        mb.addBox({x, h + 0.34f, foot.z * 0.3f}, {0.07f, 0.4f, 0.07f}, concrete);
    }

    // Spillway gates and powerhouse.
    for (int i = 0; i < 3; ++i) {
        const float x = float(i - 1) * foot.x * 0.28f;
        mb.addBox({x, h * 0.42f, -foot.z * 0.28f},
                  {foot.x * 0.18f, h * 0.7f, 0.1f}, palette::MetalRust);
    }
    mb.addGroundedBox({foot.x * 0.34f, 0.0f, -foot.z * 0.5f},
                      {foot.x * 0.26f, 0.8f, foot.z * 0.35f}, palette::MetalSteel);
}


// --- civic ----------------------------------------------------------------

// The seat of the city: a stone hall of two storeys with corner pavilions, a
// colonnade over the steps, and a clock tower with a lit face on every side.
void townHall(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color stone = palette::jitter(palette::hex("D9CFB6"), rng, 0.03f);
    const Color trim = palette::tint(stone, 0.25f), slate = palette::hex("4F6B62");
    const float h = 2.0f * kFloor + 0.2f, front = foot.z * 0.32f;
    const Vec3 body{foot.x * 0.9f, h, foot.z * 0.62f};
    const Vec3 at{0.0f, 0.0f, front - body.z * 0.5f - 0.12f};

    auto range = [&](const Vec3& where, const Vec3& size, float roof) {
        windowedBlock(mb, where, size, 2, stone, 1.25f, true);
        mb.pushSurface(surfaces::Tile);
        mb.addHipRoof({where.x, where.y + size.y + 0.1f, where.z}, {size.x, 0.0f, size.z}, roof, slate, 0.5f, 0.05f);
        mb.popSurface();
    };
    range(at, body, 0.55f);
    for (float e : {-1.0f, 1.0f})
        range({e * (body.x * 0.5f - 0.4f), 0.0f, at.z}, {0.9f, h + 0.35f, body.z + 0.3f}, 0.7f);

    // Steps, columns, pediment.
    mb.pushSurface(surfaces::Stone);
    const float face = at.z + body.z * 0.5f;
    for (int i = 0; i < 4; ++i)
        mb.addGroundedBox({0.0f, 0.0f, face + 0.31f}, {foot.x * 0.42f + 0.1f * float(4 - i), 0.05f * float(i + 1), 0.62f + 0.12f * float(3 - i)}, trim);
    const float width = foot.x * 0.4f;
    for (int i = 0; i < 6; ++i) {
        const float x = -width * 0.5f + width * float(i) / 5.0f;
        mb.addCylinder({x, 0.2f, face + 0.46f}, 0.068f, 0.055f, 1.56f, 12, trim, true);
        mb.addBox({x, 1.78f, face + 0.46f}, {0.16f, 0.06f, 0.16f}, trim);
    }
    mb.addBox({0.0f, 1.89f, face + 0.28f}, {width + 0.24f, 0.18f, 0.58f}, trim);
    mb.popSurface();
    mb.addGableRoof({0.0f, 1.98f, face + 0.28f}, {width + 0.2f, 0.0f, 0.56f}, 0.42f, slate, true, 0.05f, stone, surfaces::Stone);
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0.0f, 0.62f, face + 0.03f}, {0.5f, 0.86f, 0.05f}, shopWindow(palette::GlassDay));
    mb.popSurface();

    // The tower.
    const float base = h + 0.45f, tw = 0.86f, shaft = 1.9f;
    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox({0.0f, base - 0.5f, at.z}, {tw + 0.16f, 0.5f, tw + 0.16f}, trim);
    mb.addGroundedBox({0.0f, base, at.z}, {tw, shaft, tw}, stone);
    mb.addBox({0.0f, base + shaft * 0.5f, at.z}, {tw + 0.1f, 0.07f, tw + 0.1f}, trim);
    mb.addBox({0.0f, base + shaft + 0.04f, at.z}, {tw + 0.2f, 0.12f, tw + 0.2f}, trim);
    mb.popSurface();
    for (int s = 0; s < 4; ++s) {
        mb.pushMatrix();
        mb.translate({0.0f, base + shaft * 0.76f, at.z});
        mb.rotateY(float(s) * 90.0f);
        mb.translate({0.0f, 0.0f, tw * 0.5f});
        mb.addBox({0.0f, 0.0f, 0.01f}, {0.64f, 0.64f, 0.03f}, trim);
        mb.addPanel({0.0f, 0.0f, 0.03f}, 0.52f, 0.52f, palette::hex("F1EAD2").withAlpha(0.35f));
        const Color hand = palette::hex("22262B");
        mb.addBox({0.0f, 0.09f, 0.036f}, {0.03f, 0.2f, 0.01f}, hand);
        mb.addBox({0.06f, -0.03f, 0.036f}, {0.14f, 0.03f, 0.01f}, hand);
        for (int k = 0; k < 12; ++k) {
            const float a = float(k) * kPi / 6.0f;
            mb.addBox({std::sin(a) * 0.22f, std::cos(a) * 0.22f, 0.034f}, {0.026f, 0.026f, 0.008f}, hand);
        }
        // Belfry louvres below.
        mb.addPanel({0.0f, -0.92f, 0.006f}, 0.26f, 0.5f, palette::hex("3A3D40"));
        mb.popMatrix();
    }
    mb.pushSurface(surfaces::Tile);
    mb.addHipRoof({0.0f, base + shaft + 0.1f, at.z}, {tw + 0.12f, 0.0f, tw + 0.12f}, 1.25f, slate, 0.02f, 0.05f);
    mb.popSurface();
    mb.addCylinder({0.0f, base + shaft + 1.3f, at.z}, 0.02f, 0.015f, 0.6f, 6, palette::hex("C9A74A"), true);
    mb.addBox({0.17f, base + shaft + 1.78f, at.z}, {0.32f, 0.18f, 0.012f}, palette::hex("B3382E"));
}

void civicHall(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const float h = std::max(1.4f, float(def.floors) * kFloor);
    const Color stone = palette::jitter(palette::Plaster, rng, 0.04f);
    const Color roof  = palette::RoofSlate;
    const Vec3 body{foot.x * 0.9f, 0.0f, foot.z * 0.9f};

    mb.addGroundedBox(Vec3{}, {body.x, h, body.z}, stone);
    mb.pushSurface(surfaces::Tile);
    mb.addHipRoof({0.0f, h, 0.0f}, body, 0.5f, roof, 0.45f, 0.12f);
    mb.popSurface();

    // Portico: steps, columns and a pediment. This is what reads as civic.
    const float porchZ = foot.z * 0.5f + 0.28f;
    mb.addBox({0.0f, 0.06f, porchZ}, {foot.x * 0.6f, 0.12f, 0.56f}, palette::ConcreteDark);
    mb.addBox({0.0f, 0.16f, porchZ + 0.1f}, {foot.x * 0.52f, 0.1f, 0.4f}, palette::Concrete);

    const int columns = std::max(4, int(foot.x * 0.9f + 0.5f));
    for (int i = 0; i < columns; ++i) {
        const float x = -foot.x * 0.26f +
                        foot.x * 0.52f * float(i) / float(std::max(1, columns - 1));
        mb.addCylinder({x, 0.2f, porchZ}, 0.075f, 0.07f, h * 0.78f, 8, stone, true);
    }
    mb.addBox({0.0f, 0.2f + h * 0.78f, porchZ}, {foot.x * 0.58f, 0.14f, 0.5f}, stone);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, 0.27f + h * 0.78f, porchZ}, {foot.x * 0.58f, 0.0f, 0.5f},
                    0.3f, roof, false, 0.05f);
    mb.popSurface();

    for (int f = 0; f < std::max(1, def.floors); ++f)
        windowBand(mb, body, float(f) * kFloor + 0.66f, 0.46f, palette::GlassDay, 0.9f);

    // Clock cupola.
    if (rng.chance(0.7f)) {
        mb.addCylinder({0.0f, h + 0.5f, 0.0f}, 0.26f, 0.24f, 0.5f, 8, stone, true);
        mb.addCone({0.0f, h + 1.0f, 0.0f}, 0.3f, 0.45f, 8, palette::hex("4A6B5A"));
        mb.pushMatrix();
        mb.translate({0.0f, h + 0.72f, 0.25f});
        mb.addPanel(Vec3{}, 0.26f, 0.26f, lit(palette::hex("F2EDD9")));
        mb.popMatrix();
    }
}

// A low range with a pitched roof, which is what most schools are made of.
void pitchedRange(MeshBuilder& mb, const Vec3& at, const Vec3& size, int floors, const Color& wall, const Color& roof, float rise, bool alongZ) {
    windowedBlock(mb, at, size, floors, wall, 1.25f, false);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof(at + Vec3{0.0f, size.y, 0.0f}, {size.x, 0.0f, size.z}, rise, roof, alongZ, 0.07f, wall, wallSurface(wall));
    mb.popSurface();
}

void primarySchool(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::BrickRed, rng, 0.05f), roof = palette::RoofSlate;
    const float h = kFloor + 0.1f, d = foot.z * 0.26f;
    pitchedRange(mb, {0.0f, 0.0f, -foot.z * 0.28f}, {foot.x * 0.9f, h, d}, 1, wall, roof, 0.5f, false);
    pitchedRange(mb, {-foot.x * 0.31f, 0.0f, foot.z * 0.02f}, {foot.x * 0.26f, h, foot.z * 0.38f}, 1, wall, roof, 0.45f, true);
    // A taller hall in the middle, with its bell turret.
    pitchedRange(mb, {foot.x * 0.06f, 0.0f, -foot.z * 0.22f}, {foot.x * 0.28f, h * 1.35f, foot.z * 0.42f}, 1, wall, roof, 0.55f, true);
    mb.addBox({foot.x * 0.06f, h * 1.35f + 0.62f, -foot.z * 0.22f}, {0.2f, 0.26f, 0.2f}, palette::hex("E9E5DA"));
    mb.addCone({foot.x * 0.06f, h * 1.35f + 0.75f, -foot.z * 0.22f}, 0.17f, 0.22f, 8, palette::hex("4A6B5A"));
    // The playground: hopscotch, a climbing frame, and painted games.
    mb.pushSurface(surfaces::Asphalt);
    mb.addFlatQuad({foot.x * 0.12f, 0.03f, foot.z * 0.26f}, foot.x * 0.66f, foot.z * 0.4f, palette::hex("5E6266"));
    mb.popSurface();
    const Color paint[] = {palette::hex("E6B63A"), palette::hex("D6543A"), palette::hex("3C8FC0"), palette::hex("58A65C")};
    for (int i = 0; i < 8; ++i) mb.addFlatQuad({-foot.x * 0.1f + float(i % 2) * 0.09f * float(i % 3 != 0), 0.037f, foot.z * 0.12f + float(i) * 0.085f}, 0.08f, 0.075f, paint[i % 4]);
    for (int k = 0; k < 2; ++k)
        for (float e : {-0.16f, 0.16f}) mb.addGroundedBox({foot.x * 0.3f + float(k) * 0.4f - 0.2f, 0.0f, foot.z * 0.3f + e}, {0.025f, 0.34f, 0.025f}, paint[2]);
    mb.addBox({foot.x * 0.3f, 0.34f, foot.z * 0.3f + 0.16f}, {0.42f, 0.025f, 0.025f}, paint[1]);
    mb.addBox({foot.x * 0.3f, 0.34f, foot.z * 0.3f - 0.16f}, {0.42f, 0.025f, 0.025f}, paint[1]);
    for (int i = 0; i < 5; ++i) mb.addBox({foot.x * 0.3f - 0.18f + float(i) * 0.09f, 0.34f, foot.z * 0.3f}, {0.018f, 0.018f, 0.34f}, paint[0]);
    for (float x = -0.46f; x <= 0.46f; x += 0.06f) if (std::fabs(x) > 0.05f) mb.addGroundedBox({foot.x * x, 0.0f, foot.z * 0.48f}, {0.02f, 0.2f, 0.02f}, palette::hex("2C5E8E"));
    mb.addBox({0.0f, 0.17f, foot.z * 0.48f}, {foot.x * 0.92f, 0.015f, 0.015f}, palette::hex("2C5E8E"));
}

void highSchool(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::hex("C9B48F"), rng, 0.04f), trim = palette::hex("2F5E84");
    const float h = 3.0f * kFloor;
    const Vec3 main{foot.x * 0.92f, h, foot.z * 0.24f}, at{0.0f, 0.0f, -foot.z * 0.3f};
    windowedBlock(mb, at, main, 3, wall, 1.5f, true);
    windowedBlock(mb, {-foot.x * 0.34f, 0.0f, -foot.z * 0.02f}, {foot.x * 0.22f, 2.0f * kFloor, foot.z * 0.36f}, 2, wall, 1.4f, true);
    // Glazed stair and entrance, with coloured panels.
    curtainWall(mb, at + Vec3{foot.x * 0.05f, 0.0f, main.z * 0.5f + 0.14f}, {foot.x * 0.2f, h + 0.3f, 0.34f}, palette::GlassDay, trim);
    mb.addBox({foot.x * 0.05f, 0.62f, at.z + main.z * 0.5f + 0.5f}, {foot.x * 0.28f, 0.06f, 0.5f}, trim);
    // Sports hall with a barrel roof.
    const Vec3 hall{foot.x * 0.3f, 0.0f, foot.z * 0.0f};
    mb.addGroundedBox(hall, {foot.x * 0.3f, 1.3f, foot.z * 0.32f}, palette::hex("D8D5CC"));
    mb.pushSurface(surfaces::Metal);
    for (int i = 0; i < 8; ++i) {
        const float a = kPi * (float(i) + 0.5f) / 8.0f, r = foot.x * 0.15f;
        mb.pushMatrix();
        mb.translate(hall + Vec3{std::cos(a) * r, 1.28f + std::sin(a) * r * 0.42f, 0.0f});
        mb.rotateZ((a * kRad2Deg - 90.0f) * 0.55f);
        mb.addBox(Vec3{}, {r * 0.46f, 0.05f, foot.z * 0.34f}, trim);
        mb.popMatrix();
    }
    mb.popSurface();
    // Courts and a running track along the front.
    const float cz = foot.z * 0.33f;
    mb.addFlatQuad({foot.x * 0.14f, 0.03f, cz}, foot.x * 0.62f, foot.z * 0.26f, palette::hex("A8513A"));
    mb.addFlatQuad({foot.x * 0.14f, 0.036f, cz}, foot.x * 0.54f, foot.z * 0.17f, palette::hex("4C6B39"));
    for (float e : {-0.12f, -0.1f, 0.1f, 0.12f}) mb.addFlatQuad({foot.x * 0.14f, 0.037f, cz + foot.z * e}, foot.x * 0.6f, 0.014f, palette::hex("EDE9DE"));
    mb.addFlatQuad({foot.x * 0.14f, 0.042f, cz}, 0.016f, foot.z * 0.17f, palette::hex("EDE9DE"));
}

void university(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color stone = palette::jitter(palette::hex("CDBD98"), rng, 0.03f), lead = palette::hex("5B7568"), trim = palette::tint(stone, 0.3f);
    const float h = 2.0f * kFloor + 0.15f, t = std::min(foot.x, foot.z) * 0.17f, w = foot.x * 0.9f, d = foot.z * 0.9f;
    // Four ranges round a quad.
    auto range = [&](float x, float z, float sx, float sz) {
        windowedBlock(mb, {x, 0.0f, z}, {sx, h, sz}, 2, stone, 1.3f, true);
        mb.pushSurface(surfaces::Tile);
        mb.addHipRoof({x, h + 0.05f, z}, {sx, 0.0f, sz}, 0.42f, palette::RoofSlate, 0.7f, 0.05f);
        mb.popSurface();
    };
    range(0.0f, -d * 0.5f + t * 0.5f, w, t);
    range(-w * 0.5f + t * 0.5f, 0.0f, t, d - t);
    range(w * 0.5f - t * 0.5f, 0.0f, t, d - t);
    range(-w * 0.29f, d * 0.5f - t * 0.5f, w * 0.42f, t);
    range(w * 0.29f, d * 0.5f - t * 0.5f, w * 0.42f, t);
    // The gate tower over the way in, pinnacles and all.
    mb.pushSurface(surfaces::Stone);
    for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({e * w * 0.063f, 0.0f, d * 0.5f - t * 0.5f}, {w * 0.05f, h + 1.7f, t * 1.15f}, stone);
    mb.addBox({0.0f, h * 0.5f + 1.45f, d * 0.5f - t * 0.5f}, {w * 0.1f, h + 0.5f, t * 1.1f}, stone);
    mb.addBox({0.0f, h + 1.74f, d * 0.5f - t * 0.5f}, {w * 0.19f, 0.09f, t * 1.25f}, trim);
    for (float e : {-1.0f, 1.0f}) for (float k : {-1.0f, 1.0f}) mb.addCone({e * w * 0.082f, h + 1.78f, d * 0.5f - t * 0.5f + k * t * 0.52f}, 0.075f, 0.42f, 6, trim);
    mb.popSurface();
    mb.addPanel({0.0f, h + 1.2f, d * 0.5f + t * 0.06f}, 0.36f, 0.36f, palette::hex("F1EAD2").withAlpha(0.35f));
    // The library: a drum and dome on the far side of the lawn.
    const Vec3 lib{0.0f, 0.0f, -d * 0.5f + t * 0.95f};
    mb.pushSurface(surfaces::Stone);
    mb.addCylinder(lib, t * 0.72f, t * 0.72f, h + 0.75f, 24, stone, true);
    for (int i = 0; i < 14; ++i) {
        const float a = float(i) / 14.0f * kTwoPi;
        mb.addCylinder(lib + Vec3{std::cos(a) * t * 0.8f, 0.0f, std::sin(a) * t * 0.8f}, 0.055f, 0.045f, h + 0.6f, 10, trim, true);
    }
    mb.addCylinder(lib + Vec3{0.0f, h + 0.6f, 0.0f}, t * 0.88f, t * 0.88f, 0.14f, 24, trim, true);
    mb.popSurface();
    mb.pushSurface(surfaces::Metal);
    for (int i = 0; i < 6; ++i) {
        const float a0 = float(i) / 6.0f * kPi * 0.5f, a1 = float(i + 1) / 6.0f * kPi * 0.5f, r = t * 0.7f;
        mb.addCylinder(lib + Vec3{0.0f, h + 0.74f + std::sin(a0) * r, 0.0f}, std::cos(a0) * r, std::max(0.03f, std::cos(a1) * r), (std::sin(a1) - std::sin(a0)) * r, 24, lead, false);
    }
    mb.popSurface();
    mb.addCylinder(lib + Vec3{0.0f, h + 0.72f + t * 0.7f, 0.0f}, 0.07f, 0.05f, 0.3f, 10, trim, true);
    // Lawn, paths and trees.
    mb.pushSurface(surfaces::Ground);
    mb.addFlatQuad({0.0f, 0.03f, t * 0.15f}, w - t * 2.1f, d - t * 2.4f, palette::hex("4C6B39"));
    mb.popSurface();
    mb.addFlatQuad({0.0f, 0.036f, t * 0.15f}, 0.22f, d - t * 2.4f, palette::hex("CFC4AC"));
    mb.addFlatQuad({0.0f, 0.036f, t * 0.4f}, w - t * 2.1f, 0.2f, palette::hex("CFC4AC"));
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) {
        const Vec3 p{x * (w * 0.5f - t * 1.6f), 0.0f, t * 0.35f + z * (d * 0.5f - t * 1.9f)};
        mb.addCylinder(p, 0.05f, 0.04f, 0.5f, 6, palette::TrunkBrown, false);
        nature::foliage(mb, p + Vec3{0.0f, 0.72f, 0.0f}, {0.36f, 0.4f, 0.36f}, palette::LeafSummer, rng, 14, true);
    }
}

void hospital(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    (void)rng;
    const bool small = foot.x < 3.0f;
    const int floors = small ? 2 : std::max(4, def.floors);
    const float h = float(floors) * kFloor;
    const Color wall = palette::hex("E4E6E3"), blue = palette::hex("2C6E9B"), red = palette::hex("D43A33");
    // Wards in a slab; the glazed front with the lifts and stairs in.
    const Vec3 slab{foot.x * 0.92f, h, foot.z * 0.36f}, at{0.0f, 0.0f, -foot.z * 0.24f};
    windowedBlock(mb, at, slab, floors, wall, 1.5f, true);
    for (int f = 1; f < floors; ++f) mb.addBox({at.x, float(f) * kFloor + 0.04f, at.z + slab.z * 0.5f + 0.01f}, {slab.x, 0.07f, 0.03f}, blue);
    curtainWall(mb, at + Vec3{-foot.x * 0.24f, 0.0f, slab.z * 0.5f + foot.z * 0.07f}, {foot.x * 0.2f, h + 0.45f, foot.z * 0.15f}, palette::GlassDay, blue);
    // Outpatients and casualty: a lower block with a deep canopy.
    windowedBlock(mb, {foot.x * 0.1f, 0.0f, foot.z * 0.14f}, {foot.x * 0.66f, kFloor * (small ? 1.0f : 2.0f), foot.z * 0.36f}, small ? 1 : 2, wall, 1.3f, true);
    mb.addBox({foot.x * 0.12f, 0.72f, foot.z * 0.40f}, {foot.x * 0.46f, 0.07f, foot.z * 0.18f}, red);
    for (float e : {-1.0f, 1.0f}) mb.addGroundedBox({foot.x * 0.12f + e * foot.x * 0.2f, 0.0f, foot.z * 0.47f}, {0.05f, 0.7f, 0.05f}, palette::MetalSteel);
    // The cross, on the front and lit.
    const float s = small ? 0.42f : 0.7f;
    mb.pushMatrix();
    mb.translate({foot.x * 0.24f, h - s * 0.62f, at.z + slab.z * 0.5f + 0.05f});
    mb.addBox(Vec3{}, {s * 1.25f, s * 1.25f, 0.03f}, palette::hex("F6F7F6"));
    mb.addPanel({0.0f, 0.0f, 0.02f}, s, s * 0.32f, lit(red));
    mb.addPanel({0.0f, 0.0f, 0.021f}, s * 0.32f, s, lit(red));
    mb.popMatrix();
    // Helicopter deck on legs over the roof.
    const float pad = small ? 0.62f : 1.3f, y = h + (small ? 0.2f : 0.5f);
    const Vec3 deck{foot.x * 0.22f, y, at.z};
    if (!small) for (float e : {-1.0f, 1.0f}) for (float k : {-1.0f, 1.0f}) mb.addBox(deck + Vec3{e * pad * 0.35f, -0.25f, k * pad * 0.3f}, {0.07f, 0.5f, 0.07f}, palette::MetalSteel);
    mb.addCylinder(deck, pad * 0.56f, pad * 0.56f, 0.07f, 24, palette::hex("3E6A4B"), true);
    mb.addCylinder(deck + Vec3{0.0f, 0.066f, 0.0f}, pad * 0.45f, pad * 0.45f, 0.01f, 24, palette::hex("E9E9E2"), true);
    mb.addCylinder(deck + Vec3{0.0f, 0.07f, 0.0f}, pad * 0.4f, pad * 0.4f, 0.012f, 24, palette::hex("3E6A4B"), true);
    for (float e : {-1.0f, 1.0f}) mb.addFlatQuad(deck + Vec3{e * pad * 0.13f, 0.09f, 0.0f}, pad * 0.07f, pad * 0.42f, palette::hex("F1F1EA"));
    mb.addFlatQuad(deck + Vec3{0.0f, 0.09f, 0.0f}, pad * 0.24f, pad * 0.07f, palette::hex("F1F1EA"));
}





// --- transport ------------------------------------------------------------


void heliport(MeshBuilder& mb, const Vec3& foot) {
    mb.pushSurface(surfaces::Asphalt);
    mb.addFlatQuad({0.0f, 0.03f, 0.0f}, foot.x * 0.94f, foot.z * 0.94f, palette::hex("4A4D52"));
    mb.popSurface();
    mb.addCylinder({0.0f, 0.0f, 0.0f}, 0.66f, 0.66f, 0.045f, 28, palette::hex("E9E9E2"), true);
    mb.addCylinder({0.0f, 0.0f, 0.0f}, 0.60f, 0.60f, 0.05f, 28, palette::hex("3E6A4B"), true);
    for (float e : {-1.0f, 1.0f}) mb.addFlatQuad({e * 0.17f, 0.056f, 0.0f}, 0.09f, 0.52f, palette::hex("F1F1EA"));
    mb.addFlatQuad({0.0f, 0.056f, 0.0f}, 0.3f, 0.09f, palette::hex("F1F1EA"));
    mb.pushSurface(surfaces::Lamp);
    for (int i = 0; i < 10; ++i) { const float a = float(i) / 10.0f * kTwoPi; mb.addBox({std::cos(a) * 0.72f, 0.045f, std::sin(a) * 0.72f}, {0.045f, 0.05f, 0.045f}, palette::hex("F6E9A8")); }
    mb.popSurface();
    windowedBlock(mb, {-foot.x * 0.34f, 0.0f, -foot.z * 0.36f}, {0.5f, 0.9f, 0.42f}, 1, palette::hex("D9DCDD"), 1.2f, true);
}

// A red-brick station with a canopy, its platform along the back.
void railwayStation(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::hex("9C4F3C"), rng, 0.03f), stone = palette::hex("D8CFBA"), iron = palette::hex("2E5B4B");
    const float back = -foot.z * 0.5f;
    mb.pushSurface(surfaces::Paving);
    mb.addGroundedBox({0.0f, 0.0f, back + 0.3f}, {foot.x * 0.99f, 0.15f, 0.6f}, palette::hex("A7A498"));
    mb.popSurface();
    mb.addBox({0.0f, 0.153f, back + 0.09f}, {foot.x * 0.98f, 0.008f, 0.05f}, palette::hex("EBC83A"));
    pitchedRange(mb, {0.0f, 0.0f, 0.14f}, {foot.x * 0.62f, kFloor + 0.15f, 0.86f}, 1, wall, palette::RoofSlate, 0.42f, false);
    for (float e : {-1.0f, 1.0f}) pitchedRange(mb, {e * foot.x * 0.33f, 0.0f, 0.18f}, {0.86f, kFloor + 0.55f, 1.02f}, 1, wall, palette::RoofSlate, 0.5f, true);
    // Clock over the door.
    mb.addBox({0.0f, kFloor + 0.32f, 0.6f}, {0.44f, 0.5f, 0.1f}, stone);
    mb.addPanel({0.0f, kFloor + 0.34f, 0.655f}, 0.3f, 0.3f, palette::hex("F1EAD2").withAlpha(0.35f));
    mb.addBox({0.0f, kFloor + 0.39f, 0.662f}, {0.022f, 0.11f, 0.008f}, palette::hex("22262B"));
    mb.addBox({0.04f, kFloor + 0.34f, 0.662f}, {0.09f, 0.022f, 0.008f}, palette::hex("22262B"));
    mb.addBox({0.0f, 0.72f, 0.72f}, {1.5f, 0.05f, 0.34f}, iron);
    // The canopy over the platform, on iron columns.
    mb.pushSurface(surfaces::Metal);
    mb.addBox({0.0f, 0.86f, back + 0.34f}, {foot.x * 0.9f, 0.045f, 0.62f}, palette::hex("5F6E70"));
    mb.popSurface();
    for (int i = 0; i < 30; ++i) mb.addBox({-foot.x * 0.445f + foot.x * 0.89f * (float(i) + 0.5f) / 30.0f, 0.81f, back + 0.035f}, {0.07f, i % 2 ? 0.08f : 0.11f, 0.014f}, palette::hex("EFE9DA"));
    for (int i = 0; i < 6; ++i) mb.addCylinder({-foot.x * 0.4f + foot.x * 0.8f * float(i) / 5.0f, 0.15f, back + 0.2f}, 0.022f, 0.018f, 0.7f, 8, iron, true);
    // People waiting for the train.
    for (int i = 0; i < 9; ++i) {
        mb.pushMatrix();
        mb.translate({rng.range(-0.44f, 0.44f) * foot.x, 0.15f, back + rng.range(0.16f, 0.44f)});
        mb.rotateY(180.0f + rng.range(-50.0f, 50.0f));
        citizenmesh::build(mb, i % 3 == 2 ? CitizenRole::Shopper : CitizenRole::Resident, rng.range(1, 90000), citizenmesh::kStand, 1);
        mb.popMatrix();
    }
    for (float x : {-0.28f, 0.0f, 0.28f}) mb.addBox({foot.x * x, 0.24f, back + 0.5f}, {0.4f, 0.03f, 0.1f}, palette::hex("6B4A30"));
}





// --- open space -----------------------------------------------------------

void park(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    // Lawn, a winding path, trees and benches, built here rather than scattered
    // as separate objects, so a park is one mesh and one draw call.
    mb.pushSurface(surfaces::Ground);
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f,
                   palette::hex("587A40"));
    mb.popSurface();

    constexpr int steps = 7;
    for (int i = 0; i < steps; ++i) {
        const float t = float(i) / float(steps - 1);
        const float x = lerpf(-foot.x * 0.46f, foot.x * 0.46f, t);
        const float z = std::sin(t * kPi * 1.4f) * foot.z * 0.2f;
        mb.addFlatQuad({x, 0.045f, z}, foot.x / float(steps) * 1.3f, 0.34f,
                       palette::hex("B0A890"));
    }

    const int trees = std::clamp(int(foot.x * foot.z * 0.45f + 0.5f), 2, 9);
    for (int i = 0; i < trees; ++i) {
        const Vec3 p{rng.range(-foot.x * 0.42f, foot.x * 0.42f), 0.0f,
                     rng.range(-foot.z * 0.42f, foot.z * 0.42f)};
        const float s = rng.range(0.5f, 0.8f);
        const Color leaf = palette::jitter(palette::LeafSummer, rng, 0.08f);

        mb.addCylinder(p, 0.08f * s, 0.06f * s, 0.9f * s, 5, palette::TrunkBrown, false);
        nature::foliage(mb, p + Vec3{0.0f, 1.15f * s, 0.0f}, Vec3{0.58f * s}, leaf, rng, 16, true);
    }

    for (int i = 0; i < 2; ++i) {
        const Vec3 p{rng.range(-foot.x * 0.3f, foot.x * 0.3f), 0.1f,
                     rng.range(-foot.z * 0.3f, foot.z * 0.3f)};
        mb.pushMatrix();
        mb.translate(p);
        mb.rotateY(rng.range(0.0f, 360.0f));
        mb.addBox(Vec3{}, {0.52f, 0.05f, 0.16f}, palette::Timber);
        mb.addBox({0.0f, 0.14f, -0.07f}, {0.52f, 0.22f, 0.04f}, palette::Timber);
        mb.popMatrix();
    }
}

void plaza(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    // Paving laid as a checker so it does not read as a flat grey slab.
    const int tilesX = std::max(2, int(foot.x + 0.5f));
    const int tilesZ = std::max(2, int(foot.z + 0.5f));
    for (int i = 0; i < tilesX; ++i)
        for (int j = 0; j < tilesZ; ++j) {
            const float x = -foot.x * 0.5f + foot.x / float(tilesX) * (float(i) + 0.5f);
            const float z = -foot.z * 0.5f + foot.z / float(tilesZ) * (float(j) + 0.5f);
            const Color c = (i + j) % 2 == 0 ? palette::hex("C2BCAE") : palette::hex("B2ACA0");
            mb.addFlatQuad({x, 0.035f, z}, foot.x / float(tilesX), foot.z / float(tilesZ), c);
        }

    // Fountain in the middle.
    mb.addCylinder({0.0f, 0.04f, 0.0f}, 0.62f, 0.62f, 0.24f, 12, palette::Concrete, false);
    mb.addCylinder({0.0f, 0.26f, 0.0f}, 0.56f, 0.56f, 0.02f, 12,
                   Color{0.36f, 0.6f, 0.68f, 1.0f}, true);
    mb.addCylinder({0.0f, 0.28f, 0.0f}, 0.12f, 0.08f, 0.5f, 8, palette::Concrete, true);
    mb.addFacetedSphere({0.0f, 0.82f, 0.0f}, Vec3{0.14f}, 2, 6, palette::Concrete);

    // Planters and lamps.
    for (int i = 0; i < 4; ++i) {
        mb.pushMatrix();
        mb.rotateY(float(i) * 90.0f + 45.0f);
        mb.translate(foot.x * 0.33f, 0.0f, 0.0f);
        mb.addGroundedBox(Vec3{}, {0.4f, 0.2f, 0.4f}, palette::ConcreteDark);
        mb.addFacetedSphere({0.0f, 0.3f, 0.0f}, Vec3{0.22f}, 2, 5, palette::BushGreen);
        mb.popMatrix();
    }
}

void playground(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.94f, foot.z * 0.94f,
                   palette::hex("C4A878"));

    // Swings.
    mb.addBox({-foot.x * 0.22f, 0.62f, 0.0f}, {0.05f, 1.24f, 0.05f}, palette::MetalSteel);
    mb.addBox({ foot.x * 0.22f, 0.62f, 0.0f}, {0.05f, 1.24f, 0.05f}, palette::MetalSteel);
    mb.addBox({0.0f, 1.22f, 0.0f}, {foot.x * 0.5f, 0.05f, 0.05f}, palette::MetalSteel);
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -0.2f : 0.2f);
        mb.addBox({x, 0.85f, 0.0f}, {0.015f, 0.68f, 0.015f}, palette::hex("3A3A3A"));
        mb.addBox({x, 0.5f,  0.0f}, {0.22f, 0.04f, 0.12f},   palette::hex("C23B3B"));
    }

    // Slide and a climbing frame.
    mb.addGroundedBox({foot.x * 0.3f, 0.0f, foot.z * 0.26f}, {0.42f, 0.8f, 0.42f},
                      palette::hex("E8B23A"));
    mb.pushMatrix();
    mb.translate({foot.x * 0.3f, 0.6f, foot.z * 0.26f - 0.5f});
    mb.rotateX(34.0f);
    mb.addBox(Vec3{}, {0.3f, 0.04f, 0.95f}, palette::hex("4FA8D4"));
    mb.popMatrix();

    mb.addFacetedSphere({-foot.x * 0.26f, 0.2f, -foot.z * 0.26f}, Vec3{0.26f}, 2, 6,
                        palette::hex("5F8146"));
}

void cemetery(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f,
                   palette::hex("5A7A48"));

    const int rows = std::max(2, int(foot.z / 0.7f + 0.5f));
    const int cols = std::max(2, int(foot.x / 0.6f + 0.5f));
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            if (rng.chance(0.18f)) continue;
            const float x = -foot.x * 0.42f +
                            foot.x * 0.84f * float(c) / float(std::max(1, cols - 1));
            const float z = -foot.z * 0.42f +
                            foot.z * 0.84f * float(r) / float(std::max(1, rows - 1));
            const Color stone = palette::jitter(palette::hex("B8B4AC"), rng, 0.06f);

            mb.pushMatrix();
            mb.translate({x, 0.0f, z});
            mb.rotateY(rng.range(-6.0f, 6.0f));
            mb.addGroundedBox(Vec3{}, {0.2f, rng.range(0.24f, 0.38f), 0.06f}, stone);
            mb.popMatrix();
        }

    // Boundary hedge.
    for (float e : {-1.0f, 1.0f}) nature::hedge(mb, {0.0f, 0.0f, e * foot.z * 0.48f}, {foot.x * 0.96f, 0.22f, 0.1f}, palette::BushGreen, rng);
}

void monument(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    const Color stone = palette::hex("D8D2C2");

    // Stepped plinth.
    mb.addGroundedBox(Vec3{}, {foot.x * 0.9f, 0.18f, foot.z * 0.9f}, palette::ConcreteDark);
    mb.addGroundedBox({0.0f, 0.18f, 0.0f}, {foot.x * 0.7f, 0.16f, foot.z * 0.7f},
                      palette::Concrete);
    mb.addGroundedBox({0.0f, 0.34f, 0.0f}, {foot.x * 0.46f, 0.5f, foot.z * 0.46f}, stone);

    // Obelisk.
    mb.addCylinder({0.0f, 0.84f, 0.0f}, foot.x * 0.16f, foot.x * 0.09f, 3.6f, 4, stone, false);
    mb.pushSurface(surfaces::Tile);
    mb.addPyramid({0.0f, 4.44f, 0.0f}, {foot.x * 0.19f, 0.0f, foot.x * 0.19f}, 0.5f,
                  lit(palette::hex("E0C54A")));
    mb.popSurface();

    // Inscription panel.
    mb.pushMatrix();
    mb.translate({0.0f, 0.58f, foot.z * 0.23f + 0.012f});
    mb.addPanel(Vec3{}, foot.x * 0.3f, 0.26f, palette::hex("8C8578"));
    mb.popMatrix();
}

void lighthouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    constexpr float h = 4.4f;
    const float r = std::min(foot.x, foot.z) * 0.26f;

    // Banded tower.
    constexpr int bands = 6;
    for (int i = 0; i < bands; ++i) {
        const float t0 = float(i) / float(bands);
        const float t1 = float(i + 1) / float(bands);
        const Color c = i % 2 == 0 ? palette::hex("F0EDE4") : palette::hex("C23B3B");
        mb.addCylinder({0.0f, h * t0, 0.0f}, lerpf(r, r * 0.6f, t0), lerpf(r, r * 0.6f, t1),
                       h / float(bands), 10, c, false);
    }

    // Gallery and lamp room.
    mb.addCylinder({0.0f, h, 0.0f}, r * 0.85f, r * 0.85f, 0.08f, 10,
                   palette::ConcreteDark, true);
    mb.addCylinder({0.0f, h + 0.08f, 0.0f}, r * 0.6f, r * 0.6f, 0.52f, 8,
                   lit(palette::hex("F2E6A0")), false);
    mb.addCone({0.0f, h + 0.6f, 0.0f}, r * 0.72f, 0.42f, 8, palette::hex("2E3A44"));

    // Keeper's cottage.
    mb.addGroundedBox({foot.x * 0.3f, 0.0f, foot.z * 0.3f}, {0.7f, 0.7f, 0.6f},
                      palette::Plaster);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({foot.x * 0.3f, 0.7f, foot.z * 0.3f}, {0.7f, 0.0f, 0.6f}, 0.3f,
                    palette::RoofSlate, true);
    mb.popSurface();
}


void market(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f,
                   palette::hex("BCB6A8"));

    const Color canopies[] = {palette::hex("C23B3B"), palette::hex("2F6FB5"),
                              palette::hex("E8B23A"), palette::hex("4A6E38")};
    const Color produce[]  = {palette::hex("E08430"), palette::hex("C8332C"),
                              palette::hex("9FC27F"), palette::hex("C9A36A")};

    // Rows of striped stalls -- the most recognisable market shape there is.
    const int stalls = std::clamp(int(foot.x * foot.z / 2.2f + 0.5f), 3, 10);
    for (int i = 0; i < stalls; ++i) {
        const float x = rng.range(-foot.x * 0.36f, foot.x * 0.36f);
        const float z = rng.range(-foot.z * 0.36f, foot.z * 0.36f);
        const Color canopy = pick(rng, canopies);

        mb.pushMatrix();
        mb.translate({x, 0.0f, z});
        mb.rotateY(rng.chance(0.5f) ? 0.0f : 90.0f);

        // Table and legs.
        mb.addBox({0.0f, 0.4f, 0.0f}, {0.8f, 0.05f, 0.5f}, palette::Timber);
        for (int l = 0; l < 4; ++l) {
            const float lx = (l < 2 ? -0.35f : 0.35f);
            const float lz = (l % 2 == 0 ? -0.2f : 0.2f);
            mb.addBox({lx, 0.2f, lz}, {0.04f, 0.4f, 0.04f}, palette::Timber);
        }
        // Striped awning.
        mb.addBox({0.0f, 0.95f, 0.0f}, {0.9f, 0.04f,  0.6f}, canopy);
        mb.addBox({0.0f, 0.95f, 0.0f}, {0.9f, 0.045f, 0.2f}, palette::Plaster);
        mb.addBox({-0.4f, 0.68f, -0.25f}, {0.03f, 0.55f, 0.03f}, palette::Timber);
        mb.addBox({ 0.4f, 0.68f,  0.25f}, {0.03f, 0.55f, 0.03f}, palette::Timber);

        // Produce piled on the table.
        for (int p = 0; p < 4; ++p) {
            const Vec3 pp{rng.range(-0.3f, 0.3f), 0.46f, rng.range(-0.16f, 0.16f)};
            mb.addFacetedSphere(pp, Vec3{0.05f}, 2, 4, pick(rng, produce));
        }
        mb.popMatrix();
    }
}

} // namespace

// Towers are as tall as ever: more storeys of the right height, not fewer.
int storeys(const BuildingDef& def) {
    using A = BuildingArchetype; const bool high = def.archetype == A::Tower || def.archetype == A::OfficeBlock || def.archetype == A::ApartmentBlock;
    return high && def.id != "airport_hotel" ? std::max(def.floors, int(float(def.floors) * 1.7f + 0.5f)) : def.floors;
}

// How far each building is stood down from the size it is drawn at. It is given
// more room to match, so it still fills its plot: a house is as wide as before,
// with a storey the height of a storey. Whatever other parts of the game line
// themselves up with, such as a runway or a pitch, stays as it was.
float standing(const BuildingDef& def) {
    if (!def.parts.empty()) return 1.0f;
    using A = BuildingArchetype;
    if (agemesh::height(def.id) > 0) return def.sizeX * def.sizeZ > 8 ? 0.7f : 0.5f;
    switch (def.archetype) {
        case A::Cottage: case A::House: case A::Townhouse: case A::ApartmentBlock: case A::Farmhouse: return 0.42f;
        case A::Tower: return def.id == "airport_hotel" ? 0.6f : 0.42f;
        case A::OfficeBlock: case A::Shop: return 0.45f;
        case A::CivicHall: case A::SchoolBlock: case A::Hospital: case A::Barn: case A::Greenhouse: case A::PumpHouse: case A::SolarArray: return 0.5f;
        case A::Church: case A::BigBox: case A::Warehouse: case A::Factory: case A::Silo: case A::Windmill: case A::WaterTower:
        case A::PoliceStation: case A::FireStation: case A::Plaza: case A::Playground: case A::Cemetery: case A::Monument: case A::BusDepot: case A::Market: return 0.6f;
        case A::Park: return def.id == "orchard" || def.id.rfind("pasture_", 0) == 0 ? 0.7f : 0.6f;
        case A::PowerPlant: case A::ControlTower: case A::Lighthouse: return 0.8f;
        default: return def.id == "storm_shelter" ? 0.6f : 1.0f;
    }
}

// Which way of building it a given one uses.
static const std::vector<skyline::Design>& designs(const BuildingDef& def) {
    using D = skyline::Design;
    static const std::vector<D> science{D::Twist, D::Sail, D::Twins, D::Diagrid, D::Petals, D::Shifted, D::Portal, D::Shard, D::Halo, D::Leaning}, garden{D::Waves, D::Forest, D::Terraces, D::Discs, D::Shifted, D::Twist}, homes{D::Balconies, D::Waves, D::Forest, D::Curved, D::Deco, D::Balconies, D::Twist, D::Terraces}, offices{D::Deco, D::Leaning, D::Curved, D::Bronze, D::Diagrid, D::Twins, D::Shifted, D::Portal, D::Shard, D::Sail, D::Petals};
    return def.id == "grow_space_spire" ? science : def.id == "grow_space_garden" ? garden : def.residents > 40 ? homes : offices;
}
static bool isTall(const BuildingDef& def) { return def.archetype == BuildingArchetype::Tower && def.id != "airport_hotel" && def.parts.empty(); }
int styles(const BuildingDef& def) {
    if (!def.parts.empty() || !def.like.empty()) return 1; if (isTall(def)) return int(designs(def).size());
    switch (def.archetype) { case BuildingArchetype::OfficeBlock: return skyline::kOffices; case BuildingArchetype::Church: case BuildingArchetype::WaterTower: return 3; case BuildingArchetype::PumpHouse: return 2; default: return 1; }
}
int styleOf(const BuildingDef& def, int32_t seed) { uint32_t h = uint32_t(seed) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return int(h % uint32_t(styles(def))); }
int lookOf(const BuildingDef& def, int32_t seed) { return isTall(def) ? int(designs(def)[size_t(styleOf(def, seed))]) : 100 + int(def.archetype) * 10 + styleOf(def, seed); }

namespace {
void tall(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, int32_t seed, Rng& rng) {
    const bool future = def.id == "grow_space_spire" || def.id == "grow_space_garden"; const float f = future ? 0.60f : kFloor; const int floors = std::max(8, int(float(future ? def.floors * 2 + 6 : def.floors) * rng.range(0.86f, 1.14f)));
    skyline::build(mb, designs(def)[size_t(styleOf(def, seed))], foot, f, floors, rng, future);
}
}

namespace { void draw(MeshBuilder& mb, const BuildingDef& def, int32_t seed, const Vec3& foot); }

// What is behind the windows: 1 desks, 2 a living room, 3 shelves, 4 a class, 5 beds, 0 leave the glass plain.
static int roomsIn(const BuildingDef& d) {
    using A = BuildingArchetype; if (d.id == "bank") return 1; if (d.id == "bowling") return 8; if (d.id == "arcade") return 9; if (d.id == "gym") return 10; if (d.id == "cinema" || d.id == "multiplex") return 11;
    switch (d.archetype) {
        case A::Cottage: case A::House: case A::Townhouse: case A::ApartmentBlock: case A::Farmhouse: return 2;
        case A::Shop: case A::BigBox: case A::Market: return 3;
        case A::SchoolBlock: return 4;
        case A::Hospital: return 5;
        case A::Tower: return d.residents > 0 && d.jobs < d.residents ? 2 : 1;
        case A::OfficeBlock: case A::CivicHall: case A::PoliceStation: case A::Terminal: case A::Factory: return 1;
        default: return 0;
    }
}

void build(MeshBuilder& mb, const BuildingDef& def, int32_t seed) {
    const float k = standing(def), was = scale::gPlot; scale::gPlot = k;
    // Footprint in world units, inset slightly so neighbouring buildings
    // never touch.
    const Vec3 foot{(float(def.sizeX) - 0.14f) / k, 0.0f, (float(def.sizeZ) - 0.14f) / k};
    mb.pushMatrix(); mb.scale(k); mb.setRooms(roomsIn(def));
    const int floors = storeys(def); if (floors != def.floors) { BuildingDef taller = def; taller.floors = floors; draw(mb, taller, seed, foot); } else draw(mb, def, seed, foot);
    mb.setRooms(0); mb.popMatrix(); scale::gPlot = was;
    for (const Vec3& p : highstreet::cashMachines(def, seed)) { mb.pushMatrix(); mb.translate(p + Vec3{0, 0.004f, 0}); mb.scale(scale::kMetre); highstreet::cashMachine(mb); mb.popMatrix(); }
}

namespace {
void draw(MeshBuilder& mb, const BuildingDef& def, int32_t seed, const Vec3& foot) {
    Rng rng(seed); chooseWindows(seed);
    if (!def.parts.empty()) {
        using S = ModPart::Shape;
        for (const ModPart& p : def.parts) {
            mb.pushMatrix(); mb.translate(p.at); mb.rotateY(p.turn);
            const Vec3 s = p.size;
            switch (p.shape) {
                case S::Stone:    mb.pushSurface(surfaces::Stone); mb.addGroundedBox({}, s, p.colour); mb.popSurface(); break;
                case S::Brick:    mb.pushSurface(surfaces::Brick); mb.addGroundedBox({}, s, p.colour); mb.popSurface(); break;
                case S::Window:   mb.pushSurface(surfaces::Glass); mb.addGroundedBox({}, s, p.colour.withAlpha(0.06f)); mb.popSurface(); break;
                case S::Light:    mb.addGroundedBox({}, s, p.colour.withAlpha(0.0f)); break;
                case S::Cylinder: mb.scale(Vec3{s.x, 1.0f, s.z}); mb.addCylinder({}, 0.5f, 0.5f, s.y, 22, p.colour, true); break;
                case S::Ball:     mb.addFacetedSphere({0, s.y * 0.5f, 0}, s * 0.5f, 9, 16, p.colour); break;
                case S::Roof:     { const float x = s.x * 0.5f, z = s.z * 0.5f; const Vec3 top{0, s.y, 0}, c[4] = {{-x, 0, z}, {x, 0, z}, {x, 0, -z}, {-x, 0, -z}}; mb.pushSurface(surfaces::Metal); for (int i = 0; i < 4; ++i) mb.addTriangle(c[i], c[(i + 1) % 4], top, p.colour); mb.popSurface(); break; }
                case S::Tree:     mb.addCylinder({}, 0.04f, 0.03f, s.y * 0.4f, 7, palette::TrunkBrown, false); nature::foliage(mb, {0, s.y * 0.65f, 0}, {s.x * 0.5f, s.y * 0.4f, s.z * 0.5f}, p.colour, rng, 26, true); break;
                default:          mb.addGroundedBox({}, s, p.colour); break;
            }
            mb.popMatrix();
        }
        return;
    }
    if (!def.like.empty()) { BuildingDef look = def; look.id = def.like; look.like.clear(); draw(mb, look, seed, foot); return; }
    if (def.id == "drive_in") { highstreet::driveIn(mb, foot, seed); return; }
    if (def.id == "car_dealer") { highstreet::dealership(mb, foot, kFloor, seed); return; }
    if (def.id == "grow_space_spire" || def.id == "grow_space_garden") { tall(mb, foot, def, seed, rng); return; }
    if (agemesh::build(mb, def, foot, rng)) return;
    if (def.id == "storm_shelter") {
        // Low, thick and half buried, with a siren on a mast.
        const Color concrete = palette::hex("A5A39B"), dark = palette::hex("6E7276"), amber = palette::hex("E0A021");
        mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, 0.02f, 0}, foot.x, foot.z, palette::hex("74884E")); mb.popSurface();
        mb.pushSurface(surfaces::OldConcrete);
        mb.addGroundedBox({-0.3f, 0, -0.15f}, {1.9f, 0.62f, 1.2f}, concrete); mb.addGroundedBox({-0.3f, 0.62f, -0.15f}, {1.6f, 0.14f, 0.95f}, palette::shade(concrete, 0.05f)); mb.addGroundedBox({-0.3f, 0, 0.62f}, {0.8f, 0.5f, 0.4f}, concrete);
        for (float e : {-1.0f, 1.0f}) {                      // turf banked up against the sides
            const Color turf = palette::hex("7D8F56"); const float in = -0.3f + e * 0.94f, out = -0.3f + e * (e < 0 ? 1.12f : 1.28f);
            const Vec3 a{in, 0.5f, 0.45f}, b{in, 0.5f, -0.75f}, c{out, 0.02f, -0.75f}, d{out, 0.02f, 0.45f};
            if (e > 0) mb.addQuad(a, d, c, b, turf); else mb.addQuad(b, c, d, a, turf);
            for (float z : {0.45f, -0.75f}) { const Vec3 t{in, 0.5f, z}, f{in, 0.02f, z}, o{out, 0.02f, z}; mb.addTriangle(t, f, o, turf); mb.addTriangle(t, o, f, turf); }
        }
        mb.popSurface();
        mb.addBox({-0.3f, 0.22f, 0.825f}, {0.5f, 0.42f, 0.02f}, dark); mb.addBox({-0.3f, 0.22f, 0.84f}, {0.02f, 0.4f, 0.01f}, amber); mb.addBox({-0.3f, 0.56f, 0.83f}, {0.6f, 0.1f, 0.02f}, amber.withAlpha(0.05f));
        const Vec3 m{1.05f, 0, -0.35f}; mb.addCylinder(m, 0.045f, 0.03f, 2.3f, 10, dark, true);
        for (float y : {2.05f, 2.28f}) for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.translate(m + Vec3{0, y, 0}); mb.rotateY(float(i) * 90.0f + (y > 2.2f ? 45.0f : 0.0f)); mb.rotateX(90.0f); mb.addCylinder({0, 0.03f, 0}, 0.03f, 0.11f, 0.2f, 12, amber, false); mb.addCylinder({0, 0.225f, 0}, 0.11f, 0.04f, 0.004f, 12, palette::hex("2A2D31"), false); mb.popMatrix(); }
        for (int i = 0; i < 3; ++i) { const float a = float(i) * kTwoPi / 3.0f; mb.addBox(m + Vec3{std::cos(a) * 0.09f, 2.62f, std::sin(a) * 0.09f}, {0.05f, 0.05f, 0.05f}, palette::hex("E8E9E6")); } mb.addCylinder(m + Vec3{0, 2.3f, 0}, 0.008f, 0.008f, 0.34f, 5, dark, false);
        mb.addGroundedBox({1.05f, 0, 0.45f}, {0.4f, 0.4f, 0.4f}, dark);
        return;
    }

    switch (def.archetype) {
        case BuildingArchetype::Cottage:        cottage(mb, foot, rng); break;
        case BuildingArchetype::House:          house(mb, foot, def, rng); break;
        case BuildingArchetype::Townhouse:      townhouse(mb, foot, def, rng); break;
        case BuildingArchetype::ApartmentBlock: apartmentBlock(mb, foot, def, rng); break;
        case BuildingArchetype::Tower:          if (def.id == "airport_hotel") landmarks::hotel(mb, foot, def.floors, rng); else tall(mb, foot, def, seed, rng); break;
        case BuildingArchetype::Shop:           if (!highstreet::build(mb, def.id, foot, kFloor, rng)) shop(mb, foot, def, rng); break;
        case BuildingArchetype::BigBox:         landmarks::bigBox(mb, foot, rng); break;
        case BuildingArchetype::OfficeBlock:    skyline::offices(mb, styleOf(def, seed), foot, kFloor, std::max(3, def.floors == 1 ? 5 : def.floors), rng); break;
        case BuildingArchetype::Warehouse:      landmarks::warehouse(mb, foot, rng); break;
        case BuildingArchetype::Factory:        landmarks::factory(mb, foot, rng); break;
        case BuildingArchetype::Barn:           barn(mb, foot, rng); break;
        case BuildingArchetype::Farmhouse:      farmhouse(mb, foot, rng); break;
        case BuildingArchetype::Silo:           silo(mb, foot, rng); break;
        case BuildingArchetype::Greenhouse:     greenhouse(mb, foot, rng); break;
        case BuildingArchetype::Windmill:       windmill(mb, foot, rng); break;
        case BuildingArchetype::WaterTower:     waterTower(mb, foot, rng, styleOf(def, seed)); break;
        case BuildingArchetype::PumpHouse:      pumpHouse(mb, foot, rng, styleOf(def, seed)); break;
        case BuildingArchetype::TreatmentWorks: treatmentWorks(mb, foot, rng); break;
        case BuildingArchetype::PowerPlant:     if (def.id == "power_gas") gasPlant(mb, foot, rng);
                                                else landmarks::coalPlant(mb, foot, rng);
                                                break;
        case BuildingArchetype::CoolingTower:   coolingTower(mb, foot, rng); break;
        case BuildingArchetype::SolarArray:     solarArray(mb, foot, rng); break;
        case BuildingArchetype::WindTurbine:    windTurbine(mb, foot, rng); break;
        case BuildingArchetype::HydroDam:       hydroDam(mb, foot, rng); break;
        case BuildingArchetype::CivicHall:      if (def.id == "town_hall") townHall(mb, foot, rng);
                                                else if (def.id == "university") university(mb, foot, rng);
                                                else civicHall(mb, foot, def, rng);
                                                break;
        case BuildingArchetype::Church:         church(mb, foot, rng, styleOf(def, seed)); break;
        case BuildingArchetype::SchoolBlock:    if (def.id == "school_high") highSchool(mb, foot, rng);
                                                else primarySchool(mb, foot, rng);
                                                break;
        case BuildingArchetype::Hospital:       hospital(mb, foot, def, rng); break;
        case BuildingArchetype::PoliceStation:  landmarks::policeStation(mb, foot, def.floors, rng); break;
        case BuildingArchetype::FireStation:    landmarks::fireStation(mb, foot, rng); break;
        case BuildingArchetype::Stadium:        if (def.id == "concert_arena") landmarks::concertArena(mb, foot, rng); else if (def.id == "bandstand") landmarks::bandstand(mb, foot, rng); else if (!venues::build(mb, def.id, foot, rng)) park(mb, foot, rng); break;
        case BuildingArchetype::Terminal:       if (def.id == "train_station") railwayStation(mb, foot, rng); else if (def.id == "airport_pier") landmarks::departures(mb, foot, rng); else landmarks::terminal(mb, foot, rng); break;
        case BuildingArchetype::Hangar:         if (def.id.rfind("runway", 0) == 0) landmarks::runway(mb, foot); else if (def.id == "airport_apron") landmarks::apron(mb, foot, seed); else if (def.id == "helipad") heliport(mb, foot); else if (def.id == "space_centre") spacemesh::centre(mb, foot, rng); else if (def.id == "army_base") militarymesh::armyBase(mb, foot, rng); else if (def.id == "air_base") militarymesh::airBase(mb, foot, rng); else if (def.id == "naval_yard") militarymesh::navalYard(mb, foot, rng); else landmarks::hangar(mb, foot, rng); break;
        case BuildingArchetype::ControlTower:   landmarks::controlTower(mb, foot, rng); break;
        case BuildingArchetype::Dock:           if (def.id == "ferry_terminal") landmarks::ferryTerminal(mb, foot, rng); else landmarks::harbour(mb, foot, rng); break;
        case BuildingArchetype::Park:           if (def.id.rfind("pasture_", 0) == 0 || def.id == "orchard") landmarks::field(mb, foot, def.id, rng); else park(mb, foot, rng); break;
        case BuildingArchetype::Plaza:          if (def.id == "car_park") landmarks::carPark(mb, foot, rng); else plaza(mb, foot, rng); break;
        case BuildingArchetype::Playground:     playground(mb, foot, rng); break;
        case BuildingArchetype::Cemetery:       cemetery(mb, foot, rng); break;
        case BuildingArchetype::Monument:       monument(mb, foot, rng); break;
        case BuildingArchetype::Lighthouse:     lighthouse(mb, foot, rng); break;
        case BuildingArchetype::BusDepot:       landmarks::busDepot(mb, foot, rng); break;
        case BuildingArchetype::Market:         market(mb, foot, rng); break;
        default:                                house(mb, foot, def, rng); break;
    }
}
} // namespace

namespace parts {
void block(MeshBuilder& mb, const Vec3& at, const Vec3& size, int floors, const Color& wall, float density, bool cornice) { windowedBlock(mb, at, size, floors, wall, density, cornice); }
void glassBlock(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& glass, const Color& frame) { curtainWall(mb, at, size, glass, frame); }
void clutter(MeshBuilder& mb, const Vec3& foot, float y, Rng& rng) { rooftopClutter(mb, foot, y, rng); }
}

static float drawnHeight(const BuildingDef& def) {
    if (const float h = agemesh::height(def.id); h > 0) return h;
    if (!def.parts.empty()) { float top = 0.3f; for (const ModPart& p : def.parts) top = std::max(top, p.at.y + p.size.y); return top; }
    // Rough, but good enough for camera framing and placement previews. The
    // tall outliers are the ones worth getting roughly right.
    switch (def.archetype) {
        case BuildingArchetype::WindTurbine:  return 8.5f;
        case BuildingArchetype::CoolingTower: return 5.0f;
        case BuildingArchetype::Lighthouse:   return 5.4f;
        case BuildingArchetype::ControlTower: return 5.2f;
        case BuildingArchetype::Monument:     return 5.0f;
        case BuildingArchetype::Church:       return 4.5f;
        case BuildingArchetype::Windmill:     return 4.2f;
        case BuildingArchetype::Silo:         return 3.6f;
        case BuildingArchetype::PowerPlant:   return 4.6f;
        case BuildingArchetype::WaterTower:   return 3.4f;
        case BuildingArchetype::Stadium:      return def.sizeX > 5 ? 2.6f : 0.6f;
        case BuildingArchetype::Hangar:       return def.id.rfind("runway", 0) == 0 || def.id == "helipad" || def.id == "airport_apron" ? 0.4f : 2.0f;
        default: break;
    }
    return std::max(1.2f, float(std::max(1, storeys(def))) * kFloorHeight + 0.6f);
}

float estimateHeight(const BuildingDef& def) { return drawnHeight(def) * standing(def); }

} // namespace cityscape::buildingmesh

