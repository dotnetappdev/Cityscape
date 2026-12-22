#include "mesh/building_mesh.h"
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

        // The reveal: a shallow box standing proud of the wall, with the
        // glass on its face. Flat panes painted straight onto the wall have
        // no thickness and catch no shadow, which is what made the facades
        // look printed on.
        // A painted frame standing proud, the glass on it, and glazing bars.
        const Color frame = palette::hex("D9D6CC");
        mb.pushSurface(surfaces::Matt);
        mb.addBox({0.0f, 0.0f, 0.012f}, {windowW + 0.045f, windowH + 0.045f, 0.024f}, frame);
        mb.addBox({0.0f, 0.0f, 0.030f}, {0.014f, windowH, 0.014f}, frame);
        if (windowH < 0.6f)
            mb.addBox({0.0f, windowH * 0.12f, 0.030f}, {windowW, 0.014f, 0.014f}, frame);
        // Lintel.
        mb.addBox({0.0f, windowH * 0.5f + 0.05f, 0.016f}, {windowW + 0.11f, 0.055f, 0.032f},
                  palette::hex("B9B2A2"));
        mb.popSurface();
        // The pane itself is glass: smooth, strongly reflective at a glancing
        // angle. This is what stops a window reading as a blue sticker.
        mb.pushSurface(surfaces::Glass);
        mb.addPanel({0.0f, 0.0f, 0.027f}, windowW, windowH, room(pane, windowHash(r * 91.7f, y, facing)));
        mb.popSurface();

        // A sill, which catches the sun and throws a line of shadow under it.
        mb.pushSurface(surfaces::Stone);
        mb.addBox({0.0f, -windowH * 0.5f - 0.038f, 0.028f},
                  {windowW + 0.1f, 0.028f, 0.055f}, palette::hex("B9B2A2"));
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
    mb.pushSurface(wallSurface(wall));
    const float chamfer = std::min(0.17f, std::min(size.x, size.z) * 0.13f);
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
                               {size.x + 0.035f, 0.052f, size.z + 0.035f}, chamfer,
                               palette::shade(wall, 0.13f));
        }
    } else if (style < 0.76f) {
        // Piers set into the cut corners, so they read as stonework holding
        // the corner rather than as posts bolted onto a box.
        const float px = size.x * 0.5f - chamfer * 0.34f;
        const float pz = size.z * 0.5f - chamfer * 0.34f;
        const Color pier = style < 0.6f ? palette::tint(wall, 0.11f)
                                        : palette::shade(wall, 0.11f);
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            mb.addGroundedBox({base.x + px * sx, y, base.z + pz * sz},
                              {0.1f, body, 0.1f}, pier);
        }
    }

    if (cornice) {
        // The rim of the parapet, standing proud of the wall...
        mb.addChamferedBox({base.x, y + body, base.z},
                           {size.x + 0.09f, 0.11f, size.z + 0.09f}, chamfer,
                           palette::hex("B5AFA2"));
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
                mb.addGroundedBox({(inner + outer) * 0.5f, 0.0f, z}, {std::fabs(outer - inner), 0.17f, 0.07f}, hedge);
        }
        mb.addGroundedBox({-x, 0.0f, 0.0f}, {0.07f, 0.17f, z * 2.0f}, hedge);
    }
    mb.popSurface();
    if (rng.chance(0.6f)) {
        const Vec3 t{foot.x * 0.4f * rng.sign(), 0.0f, -foot.z * 0.4f};
        mb.addCylinder(t, 0.03f, 0.025f, 0.35f, 6, palette::hex("5A4632"), false);
        mb.pushSurface(surfaces::Foliage);
        mb.pushSurface(surfaces::Leaves); mb.addFacetedSphere(t + Vec3{0.0f, 0.5f, 0.0f}, {0.24f, 0.28f, 0.24f}, 5, 8, hedge, 0.12f, &rng); mb.popSurface();
        mb.popSurface();
    }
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
    mb.addBox({0.0f, 0.31f, 0.0f}, {0.34f, 0.62f, 0.03f}, palette::hex("E8E4DA"));
    mb.addPanel({0.0f, 0.3f, 0.018f}, 0.25f, 0.56f, pick(rng, doors));
    mb.addBox({0.0f, 0.03f, 0.12f}, {0.5f, 0.06f, 0.26f}, palette::hex("9C968A"));
    for (float e : {-0.21f, 0.21f}) mb.addBox({e, 0.4f, 0.21f}, {0.035f, 0.72f, 0.035f}, palette::hex("E8E4DA"));
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, 0.76f, 0.12f}, {0.5f, 0.0f, 0.26f}, 0.16f, roof, true, 0.04f, palette::hex("E8E4DA"), surfaces::Matt);
    mb.popSurface();
    mb.popMatrix();

    // Chimney on the ridge at the quiet end, with pots.
    const Vec3 stack{at.x - side * main.x * 0.36f, h + rise * 0.55f, at.z};
    mb.pushSurface(surfaces::Brick);
    mb.addGroundedBox(stack, {0.17f, rise * 0.45f + 0.3f, 0.2f}, palette::BrickRed);
    mb.popSurface();
    for (float e : {-0.045f, 0.045f})
        mb.addCylinder(stack + Vec3{0.0f, rise * 0.45f + 0.3f, e}, 0.03f, 0.025f, 0.09f, 7, palette::hex("B5673F"), true);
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
    const int floors = std::max(2, def.floors);
    const float h = float(floors) * kFloor;

    // A terrace: two or three narrow units sharing party walls.
    const int units = std::max(2, int(foot.x / 1.1f + 0.5f));
    const float unitW = foot.x / float(units);
    const Color wallOptions[] = {palette::BrickRed, palette::BrickPale, palette::Plaster};

    for (int i = 0; i < units; ++i) {
        const float x = -foot.x * 0.5f + unitW * (float(i) + 0.5f);
        const Color wall = palette::jitter(pick(rng, wallOptions), rng, 0.05f);
        const float unitH = h + rng.range(-0.12f, 0.12f);

        massBlock(mb, {x, 0.0f, 0.0f}, {unitW * 0.96f, unitH, foot.z * 0.9f}, wall, true, false);
        mb.addBox({x, unitH + 0.07f, 0.0f}, {unitW, 0.14f, foot.z * 0.94f}, palette::RoofSlate);

        for (int f = 0; f < floors; ++f) {
            windowRow(mb, {x, 0.0f,  foot.z * 0.45f}, unitW * 0.8f,
                      float(f) * kFloor + 0.62f, 2, 0.24f, 0.4f, palette::GlassDay,   0.0f);
            windowRow(mb, {x, 0.0f, -foot.z * 0.45f}, unitW * 0.8f,
                      float(f) * kFloor + 0.62f, 2, 0.24f, 0.4f, palette::GlassDay, 180.0f);
        }

        mb.pushMatrix();
        mb.translate({x, 0.32f, foot.z * 0.45f + 0.034f});
        mb.addPanel(Vec3{}, 0.26f, 0.6f, palette::shade(palette::Timber, 0.3f));
        mb.popMatrix();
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

void tower(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(8, def.floors);
    const float h = float(floors) * kFloor;
    const Color glasses[] = {palette::hex("7FA9C4"), palette::hex("86B0AE"), palette::hex("8FA0B8"), palette::hex("A8B4B8")};
    const Color glass = palette::jitter(pick(rng, glasses), rng, 0.06f);
    const Color frames[] = {palette::hex("D5D3CC"), palette::hex("4C5259"), palette::hex("8E8272")};
    const Color frame = pick(rng, frames);

    // A stone podium at street scale, so the tower meets the pavement.
    const float podium = 2.0f * kFloor;
    windowedBlock(mb, Vec3{}, {foot.x * 0.94f, podium, foot.z * 0.94f}, 2, palette::jitter(palette::Concrete, rng, 0.05f), 1.4f, true);
    mb.pushSurface(surfaces::Glass);
    mb.addBox({0.0f, 0.42f, foot.z * 0.47f + 0.05f}, {foot.x * 0.42f, 0.84f, 0.05f}, lit(glass));
    mb.popSurface();
    mb.addBox({0.0f, 0.9f, foot.z * 0.47f + 0.22f}, {foot.x * 0.5f, 0.06f, 0.44f}, frame);

    const float up = h - podium;
    float top = podium;
    const int style = rng.range(0, 3);
    if (style == 0) {
        // Offset slabs: two shafts of different heights slipped past each other.
        const float a = up * rng.range(0.74f, 0.86f);
        const float s = rng.sign();
        curtainWall(mb, {s * foot.x * 0.13f, podium, 0.05f * foot.z}, {foot.x * 0.46f, up, foot.z * 0.6f}, glass, frame);
        curtainWall(mb, {-s * foot.x * 0.2f, podium, -0.06f * foot.z}, {foot.x * 0.36f, a, foot.z * 0.7f}, palette::shade(glass, 0.12f), frame);
        top += up;
    } else if (style == 1) {
        // Round, with a ring at every floor and a drum on top.
        const float r = std::min(foot.x, foot.z) * 0.36f;
        mb.pushSurface(surfaces::Glass);
        mb.addCylinder({0.0f, podium, 0.0f}, r, r, up, 28, lit(glass), true);
        mb.popSurface();
        mb.pushSurface(surfaces::Metal);
        const int n = int(up / kFloor);
        for (int f = 0; f <= n; ++f)
            mb.addCylinder({0.0f, podium + up * float(f) / float(n) - 0.05f, 0.0f}, r + 0.035f, r + 0.035f, 0.1f, 28, frame, true, true);
        for (int i = 0; i < 14; ++i) {
            const float a = float(i) / 14.0f * kTwoPi;
            mb.addBox({std::cos(a) * r, podium + up * 0.5f, std::sin(a) * r}, {0.05f, up, 0.05f}, frame);
        }
        mb.popSurface();
        mb.addCylinder({0.0f, podium + up, 0.0f}, r * 0.6f, r * 0.55f, 0.7f, 20, frame, true);
        top += up + 0.7f;
    } else {
        // Stepped back towards the top, each step a terrace.
        const float parts[] = {0.5f, 0.3f, 0.2f};
        float width = 0.72f;
        for (float part : parts) {
            curtainWall(mb, {0.0f, top, 0.0f}, {foot.x * width, up * part, foot.z * width}, glass, frame);
            top += up * part;
            width -= 0.14f;
        }
    }
    mb.addGroundedBox({0.0f, top, 0.0f}, {foot.x * 0.18f, 0.45f, foot.z * 0.2f}, frame);
    if (floors > 14)
        mb.addCylinder({0.0f, top + 0.45f, 0.0f}, 0.045f, 0.012f, rng.range(1.2f, 2.4f), 6, palette::MetalSteel, true);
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
    windowRow(mb, { body.x * 0.5f, 0.0f, 0.0f}, body.z * 0.8f, 0.6f, 1, 0.26f, 0.34f, palette::GlassDay,  90.0f);
    windowRow(mb, {-body.x * 0.5f, 0.0f, 0.0f}, body.z * 0.8f, 0.6f, 1, 0.26f, 0.34f, palette::GlassDay, 270.0f);
    mb.popMatrix();
}

void bigBox(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float h = rng.range(1.5f, 2.0f);
    const Color wall = palette::jitter(palette::Concrete, rng, 0.05f);
    const Color band = palette::jitter(pick(rng, palette::CarBodies), rng, 0.08f);

    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox(Vec3{}, {foot.x * 0.94f, h, foot.z * 0.94f}, wall);
    mb.popSurface();
    mb.addBox({0.0f, h * 0.82f, 0.0f}, {foot.x * 0.95f, 0.18f, foot.z * 0.95f}, band);
    mb.pushSurface(surfaces::Felt);
    mb.addBox({0.0f, h + 0.06f, 0.0f}, {foot.x * 0.98f, 0.12f, foot.z * 0.98f},
              palette::ConcreteDark);
    mb.popSurface();

    // Entrance canopy and glazing.
    mb.addBox({0.0f, h * 0.55f, foot.z * 0.5f + 0.3f}, {foot.x * 0.4f, 0.07f, 0.6f}, band);
    mb.pushMatrix();
    mb.translate({0.0f, 0.5f, foot.z * 0.47f + 0.015f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, foot.x * 0.36f, 0.86f, shopWindow(palette::GlassDay));
    mb.popSurface();
    mb.popMatrix();

    rooftopClutter(mb, foot, h + 0.12f, rng);
}


void officeBlock(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(3, def.floors == 1 ? 5 : def.floors);
    const float h = float(floors) * kFloor;
    const Color frame = palette::jitter(palette::ConcreteDark, rng, 0.05f);
    const Color glass = palette::jitter(palette::GlassDay, rng, 0.07f);

    massBlock(mb, Vec3{}, {foot.x * 0.9f, h, foot.z * 0.9f}, frame);

    // Continuous ribbon glazing reads as "office" instantly.
    for (int f = 0; f < floors; ++f) {
        const float y = float(f) * kFloor + 0.62f;
        struct Face { Vec3 offset; float rotation; float width; };
        const Face faces[] = {
            {{0.0f, y,  foot.z * 0.45f + 0.016f},   0.0f, foot.x * 0.82f},
            {{0.0f, y, -foot.z * 0.45f - 0.016f}, 180.0f, foot.x * 0.82f},
            {{ foot.x * 0.45f + 0.016f, y, 0.0f},  90.0f, foot.z * 0.82f},
            {{-foot.x * 0.45f - 0.016f, y, 0.0f}, 270.0f, foot.z * 0.82f},
        };
        for (const Face& face : faces) {
            mb.pushMatrix();
            mb.translate(face.offset);
            mb.rotateY(face.rotation);
            mb.pushSurface(surfaces::Glass);
            mb.addPanel(Vec3{}, face.width, 0.56f, lit(glass));
            mb.popSurface();
            mb.popMatrix();
        }
    }

    mb.addBox({0.0f, h + 0.07f, 0.0f}, {foot.x * 0.94f, 0.14f, foot.z * 0.94f}, frame);
    rooftopClutter(mb, foot, h + 0.14f, rng);
}

// --- industrial -----------------------------------------------------------

void warehouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float h = rng.range(1.3f, 1.8f);
    const Color wall = palette::jitter(palette::MetalSteel, rng, 0.06f);
    const Color roof = palette::shade(wall, 0.2f);

    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox(Vec3{}, {foot.x * 0.94f, h, foot.z * 0.94f}, wall);
    mb.popSurface();

    // Shallow sawtooth roof, which is what industrial sheds actually look like.
    const int teeth = std::max(2, int(foot.x / 1.4f + 0.5f));
    const float toothW = foot.x * 0.94f / float(teeth);
    for (int i = 0; i < teeth; ++i) {
        const float x = -foot.x * 0.47f + toothW * (float(i) + 0.5f);
        mb.pushSurface(surfaces::Tile);
        mb.addGableRoof({x, h, 0.0f}, {toothW, 0.0f, foot.z * 0.94f}, 0.26f, roof, false, 0.01f);
        mb.popSurface();
    }

    // Roller shutter doors.
    const int doors = std::max(1, int(foot.x / 1.6f + 0.5f));
    for (int i = 0; i < doors; ++i) {
        const float x = -foot.x * 0.5f + foot.x / float(doors) * (float(i) + 0.5f);
        mb.pushMatrix();
        mb.translate({x, 0.44f, foot.z * 0.47f + 0.014f});
        mb.addPanel(Vec3{}, 0.68f, 0.82f, palette::shade(palette::MetalSteel, 0.3f));
        mb.popMatrix();
    }
}

void factory(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float h = rng.range(1.4f, 2.1f);
    const Color wall = palette::jitter(
        rng.chance(0.5f) ? palette::BrickRed : palette::ConcreteDark, rng, 0.07f);

    mb.pushSurface(surfaces::Stone);
    mb.addGroundedBox(Vec3{}, {foot.x * 0.94f, h, foot.z * 0.94f}, wall);
    mb.popSurface();
    mb.addBox({0.0f, h + 0.06f, 0.0f}, {foot.x * 0.97f, 0.12f, foot.z * 0.97f},
              palette::shade(wall, 0.3f));

    // Chimneys -- the visual tell for pollution.
    const int stacks = rng.range(1, 4);
    for (int i = 0; i < stacks; ++i) {
        const Vec3 p{rng.range(-foot.x * 0.3f, foot.x * 0.3f), h,
                     rng.range(-foot.z * 0.3f, foot.z * 0.3f)};
        const float stackH = rng.range(1.1f, 2.6f);
        mb.addCylinder(p, 0.17f, 0.14f, stackH, 7,
                       palette::jitter(palette::BrickRed, rng, 0.08f), true);
        mb.addCylinder(p + Vec3{0.0f, stackH, 0.0f}, 0.16f, 0.16f, 0.1f, 7,
                       palette::shade(palette::BrickRed, 0.4f), true);
    }

    // Storage tanks alongside.
    if (rng.chance(0.6f)) {
        const int tanks = rng.range(1, 3);
        for (int i = 0; i < tanks; ++i) {
            const Vec3 p{foot.x * 0.3f, 0.0f, -foot.z * 0.3f + float(i) * 0.7f};
            mb.addCylinder(p, 0.33f, 0.33f, rng.range(0.6f, 1.0f), 8, palette::MetalSteel, true);
        }
    }

    windowBand(mb, {foot.x * 0.94f, 0.0f, foot.z * 0.94f}, h * 0.6f, 0.3f, palette::GlassDay, 0.9f);
}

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

void waterTower(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float legH  = rng.range(1.6f, 2.4f);
    const float tankR = std::min(foot.x, foot.z) * 0.38f;
    const Color metal = palette::jitter(palette::MetalSteel, rng, 0.05f);

    // Four splayed legs.
    for (int i = 0; i < 4; ++i) {
        mb.pushMatrix();
        mb.rotateY(float(i) * 90.0f + 45.0f);
        mb.translate(tankR * 0.72f, 0.0f, 0.0f);
        mb.rotateZ(5.0f);
        mb.addBox({0.0f, legH * 0.5f, 0.0f}, {0.08f, legH, 0.08f}, metal);
        mb.popMatrix();
    }
    // Cross bracing.
    mb.addCylinder({0.0f, legH * 0.5f, 0.0f}, tankR * 0.7f, tankR * 0.7f, 0.04f, 8,
                   palette::shade(metal, 0.2f), false);

    mb.addCylinder({0.0f, legH, 0.0f}, tankR, tankR, 0.95f, 10, metal, true, true);
    mb.addCone({0.0f, legH + 0.95f, 0.0f}, tankR * 1.02f, 0.4f, 10, palette::shade(metal, 0.15f));
}

void pumpHouse(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(palette::Concrete, rng, 0.05f);
    const float h = rng.range(0.7f, 0.95f);

    mb.addGroundedBox(Vec3{}, {foot.x * 0.78f, h, foot.z * 0.78f}, wall);
    mb.addBox({0.0f, h + 0.05f, 0.0f}, {foot.x * 0.84f, 0.1f, foot.z * 0.84f},
              palette::ConcreteDark);

    // Pipework running out of the side, which makes its purpose legible.
    mb.addCylinder({foot.x * 0.36f, h * 0.45f, 0.0f}, 0.1f, 0.1f, 0.45f, 7,
                   palette::MetalSteel, true);
    mb.pushMatrix();
    mb.translate({foot.x * 0.36f, h * 0.45f, 0.0f});
    mb.rotateZ(90.0f);
    mb.addCylinder(Vec3{}, 0.1f, 0.1f, foot.x * 0.3f, 7, palette::MetalSteel, true);
    mb.popMatrix();

    if (rng.chance(0.5f))
        mb.addCylinder({-foot.x * 0.28f, h, 0.0f}, 0.14f, 0.12f, 0.5f, 6,
                       palette::MetalRust, true);
}

void treatmentWorks(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    // Circular settling tanks, which is how a treatment plant reads from the air.
    const int tanks = std::clamp(int(foot.x * foot.z / 4.5f + 0.5f), 2, 6);
    const float r = std::min(foot.x, foot.z) * 0.22f;

    for (int i = 0; i < tanks; ++i) {
        const float t = float(i) / float(std::max(1, tanks - 1));
        const float x = lerpf(-foot.x * 0.3f, foot.x * 0.3f, t);
        const float z = (i % 2 == 0 ? -1.0f : 1.0f) * foot.z * 0.22f;

        mb.addCylinder({x, 0.0f, z}, r, r, 0.42f, 12, palette::ConcreteDark, false);
        mb.addCylinder({x, 0.4f, z}, r * 0.94f, r * 0.94f, 0.02f, 12,
                       Color{0.32f, 0.4f, 0.36f, 1.0f}, true);
        // The rotating scraper arm.
        mb.addBox({x, 0.48f, z}, {r * 1.9f, 0.05f, 0.08f}, palette::MetalSteel);
        mb.addCylinder({x, 0.42f, z}, 0.07f, 0.07f, 0.22f, 6, palette::MetalSteel, true);
    }

    // Control building.
    mb.addGroundedBox({-foot.x * 0.34f, 0.0f, foot.z * 0.3f},
                      {foot.x * 0.3f, 0.78f, foot.z * 0.3f}, palette::Concrete);
}

// --- power ----------------------------------------------------------------

void powerPlant(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const float h = rng.range(1.8f, 2.4f);
    const Color wall = palette::jitter(palette::ConcreteDark, rng, 0.05f);

    mb.addGroundedBox(Vec3{}, {foot.x * 0.86f, h, foot.z * 0.7f}, wall);
    mb.addBox({0.0f, h + 0.07f, 0.0f}, {foot.x * 0.9f, 0.14f, foot.z * 0.74f},
              palette::shade(wall, 0.25f));

    // Turbine hall roof.
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, h + 0.14f, 0.0f}, {foot.x * 0.86f, 0.0f, foot.z * 0.7f}, 0.4f,
                    palette::MetalSteel, foot.x >= foot.z, 0.04f);
    mb.popSurface();

    // Two tall stacks with banding.
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * foot.x * 0.3f;
        const float z = -foot.z * 0.34f;
        const float stackH = 4.2f;       // smoke is drawn from here
        mb.addCylinder({x, 0.0f, z}, 0.3f, 0.22f, stackH, 10, palette::Concrete, false);
        for (int b = 1; b <= 3; ++b)
            mb.addCylinder({x, stackH * float(b) / 4.0f, z}, 0.26f, 0.26f, 0.22f, 10,
                           palette::hex("C23B3B"), false);
        mb.addCylinder({x, stackH, z}, 0.23f, 0.23f, 0.08f, 10,
                       palette::shade(palette::Concrete, 0.4f), true);
    }

    // Coal yard and switchgear.
    mb.addGroundedBox({0.0f, 0.0f, foot.z * 0.38f},
                      {foot.x * 0.7f, 0.3f, foot.z * 0.2f}, palette::hex("2E2A28"));
}

// Clean and compact: two turbine houses with tall intakes, a steel stack each,
// a gas holder, and the yard of transformers that every power station has.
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

void church(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color stone = palette::jitter(palette::hex("D8CFB8"), rng, 0.04f);
    const Color roof  = palette::hex("4A6B5A");
    constexpr float navH = 1.5f;

    // Nave.
    mb.addGroundedBox({0.0f, 0.0f, -foot.z * 0.1f},
                      {foot.x * 0.5f, navH, foot.z * 0.78f}, stone);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, navH, -foot.z * 0.1f},
                    {foot.x * 0.5f, 0.0f, foot.z * 0.78f}, 0.8f, roof, true, 0.1f);
    mb.popSurface();

    // Tower and spire.
    constexpr float towerH = 2.8f;
    const Vec3 towerPos{0.0f, 0.0f, foot.z * 0.36f};
    mb.addGroundedBox(towerPos, {foot.x * 0.3f, towerH, foot.x * 0.3f}, stone);
    mb.pushSurface(surfaces::Tile);
    mb.addPyramid(towerPos + Vec3{0.0f, towerH, 0.0f},
                  {foot.x * 0.33f, 0.0f, foot.x * 0.33f}, 1.5f, roof);
    mb.popSurface();

    // Cross.
    mb.addBox(towerPos + Vec3{0.0f, towerH + 1.7f,  0.0f},
              {0.035f, 0.42f, 0.035f}, palette::MetalSteel);
    mb.addBox(towerPos + Vec3{0.0f, towerH + 1.78f, 0.0f},
              {0.22f, 0.035f, 0.035f}, palette::MetalSteel);

    // Arched windows along the nave.
    for (int i = 0; i < 3; ++i) {
        const float z = -foot.z * 0.32f + float(i) * foot.z * 0.22f;
        mb.pushMatrix();
        mb.translate({foot.x * 0.25f + 0.015f, 0.8f, z});
        mb.rotateY(90.0f);
        mb.addPanel(Vec3{}, 0.22f, 0.7f, lit(palette::hex("6B5A9E")));
        mb.popMatrix();
        mb.pushMatrix();
        mb.translate({-foot.x * 0.25f - 0.015f, 0.8f, z});
        mb.rotateY(270.0f);
        mb.addPanel(Vec3{}, 0.22f, 0.7f, lit(palette::hex("6B5A9E")));
        mb.popMatrix();
    }

    // Rose window in the tower face.
    mb.pushMatrix();
    mb.translate(towerPos + Vec3{0.0f, 1.6f, foot.x * 0.15f + 0.016f});
    mb.addPanel(Vec3{}, 0.34f, 0.34f, lit(palette::hex("8C5A9E")));
    mb.popMatrix();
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
    mb.addFlatQuad({foot.x * 0.14f, 0.036f, cz}, foot.x * 0.54f, foot.z * 0.17f, palette::hex("56803F"));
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
    mb.addFlatQuad({0.0f, 0.03f, t * 0.15f}, w - t * 2.1f, d - t * 2.4f, palette::hex("55803F"));
    mb.popSurface();
    mb.addFlatQuad({0.0f, 0.036f, t * 0.15f}, 0.22f, d - t * 2.4f, palette::hex("CFC4AC"));
    mb.addFlatQuad({0.0f, 0.036f, t * 0.4f}, w - t * 2.1f, 0.2f, palette::hex("CFC4AC"));
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) {
        const Vec3 p{x * (w * 0.5f - t * 1.6f), 0.0f, t * 0.35f + z * (d * 0.5f - t * 1.9f)};
        mb.addCylinder(p, 0.05f, 0.04f, 0.5f, 6, palette::TrunkBrown, false);
        mb.pushSurface(surfaces::Leaves);
        mb.addFacetedSphere(p + Vec3{0.0f, 0.72f, 0.0f}, {0.34f, 0.38f, 0.34f}, 5, 9, palette::LeafSummer, 0.1f, &rng);
        mb.popSurface();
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

void policeStation(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    constexpr float h = 1.35f;
    const Color wall = palette::jitter(palette::hex("5A6472"), rng, 0.04f);
    const Vec3 body{foot.x * 0.88f, 0.0f, foot.z * 0.84f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall);
    mb.addBox({0.0f, h + 0.06f, 0.0f}, {foot.x * 0.92f, 0.12f, foot.z * 0.88f},
              palette::ConcreteDark);
    windowBand(mb, body, 0.7f, 0.36f, palette::GlassDay, 1.0f);

    // Blue lamp over the door.
    mb.addBox({0.0f, 0.34f, foot.z * 0.42f + 0.014f}, {0.36f, 0.66f, 0.03f},
              palette::shade(wall, 0.4f));
    mb.addFacetedSphere({0.0f, 0.92f, foot.z * 0.44f}, Vec3{0.1f}, 2, 6,
                        lit(palette::hex("3A6FD4")));

    // Blue stripe.
    mb.pushMatrix();
    mb.translate({0.0f, h * 0.84f, foot.z * 0.42f + 0.016f});
    mb.addPanel(Vec3{}, foot.x * 0.8f, 0.12f, lit(palette::hex("2F6FB5")));
    mb.popMatrix();
}

void fireStation(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    constexpr float h = 1.5f;
    const Color wall = palette::jitter(palette::BrickRed, rng, 0.05f);

    mb.addGroundedBox(Vec3{}, {foot.x * 0.9f, h, foot.z * 0.84f}, wall);
    mb.addBox({0.0f, h + 0.06f, 0.0f}, {foot.x * 0.94f, 0.12f, foot.z * 0.88f},
              palette::ConcreteDark);

    // Appliance bay doors -- the defining feature.
    const int bays = std::max(1, int(foot.x / 1.5f + 0.5f));
    for (int i = 0; i < bays; ++i) {
        const float x = -foot.x * 0.5f + foot.x / float(bays) * (float(i) + 0.5f);
        mb.pushMatrix();
        mb.translate({x, 0.52f, foot.z * 0.42f + 0.015f});
        mb.addPanel(Vec3{}, std::min(1.0f, foot.x / float(bays) * 0.78f), 0.96f,
                    palette::hex("E8E2D6"));
        mb.popMatrix();
    }

    // Hose-drying tower.
    mb.addGroundedBox({foot.x * 0.36f, 0.0f, -foot.z * 0.3f}, {0.52f, h + 1.2f, 0.52f},
                      palette::shade(wall, 0.08f));
    mb.addBox({foot.x * 0.36f, h + 1.26f, -foot.z * 0.3f}, {0.6f, 0.1f, 0.6f},
              palette::ConcreteDark);
}



// --- transport ------------------------------------------------------------

void runway(MeshBuilder& mb, const Vec3& foot) {
    const Color white = palette::hex("ECECE4");
    mb.pushSurface(surfaces::Ground);
    mb.addFlatQuad({0.0f, 0.022f, 0.0f}, foot.x, foot.z, palette::hex("6C8A4C"));
    mb.popSurface();
    mb.pushSurface(surfaces::Asphalt);
    mb.addFlatQuad({0.0f, 0.03f, 0.0f}, foot.x * 0.99f, foot.z * 0.52f, palette::hex("3B3D41"));
    mb.popSurface();
    mb.pushSurface(surfaces::RoadPaint);
    for (float e : {-1.0f, 1.0f}) {
        mb.addFlatQuad({0.0f, 0.037f, e * foot.z * 0.245f}, foot.x * 0.97f, 0.05f, white);
        for (int i = 0; i < 8; ++i) if (i != 3 && i != 4) mb.addFlatQuad({e * foot.x * 0.455f, 0.037f, (float(i) - 3.5f) * 0.17f}, 0.62f, 0.09f, white);     // threshold
        for (float z : {-0.32f, 0.32f}) mb.addFlatQuad({e * foot.x * 0.33f, 0.037f, z}, 0.75f, 0.17f, white);        // aiming point
        // The number: 09 one way and 27 the other, near enough at this size.
        for (float z : {-0.12f, 0.12f}) { mb.addFlatQuad({e * foot.x * 0.4f, 0.037f, z}, 0.3f, 0.035f, white); mb.addFlatQuad({e * foot.x * 0.4f + e * 0.13f, 0.037f, z}, 0.035f, 0.15f, white); }
    }
    for (int i = 0; i < 9; ++i) mb.addFlatQuad({(float(i) - 4.0f) * foot.x * 0.068f, 0.037f, 0.0f}, 0.45f, 0.06f, white);
    mb.popSurface();
    // Lights down both edges, and the approach bars.
    mb.pushSurface(surfaces::Lamp);
    for (float x = -foot.x * 0.48f; x <= foot.x * 0.48f; x += 0.7f)
        for (float e : {-1.0f, 1.0f}) mb.addBox({x, 0.055f, e * foot.z * 0.275f}, {0.05f, 0.05f, 0.05f}, palette::hex("F6F2DC"));
    mb.popSurface();
    // Windsock.
    mb.addCylinder({foot.x * 0.3f, 0.0f, foot.z * 0.42f}, 0.016f, 0.012f, 0.6f, 6, white, false);
    for (int i = 0; i < 4; ++i) mb.addBox({foot.x * 0.3f + 0.06f + float(i) * 0.075f, 0.57f - float(i) * 0.012f, foot.z * 0.42f}, {0.076f, 0.085f - float(i) * 0.013f, 0.085f - float(i) * 0.013f}, i % 2 ? white : palette::hex("E0562A"));
}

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
    const Color coats[] = {palette::hex("2D4F86"), palette::hex("7A2F45"), palette::hex("4A4F57"), palette::hex("B98A3A")};
    for (int i = 0; i < 9; ++i) {
        const Vec3 p{rng.range(-0.44f, 0.44f) * foot.x, 0.15f, back + rng.range(0.16f, 0.44f)};
        mb.addGroundedBox(p, {0.05f, 0.13f, 0.04f}, palette::hex("2C3442"));
        mb.addGroundedBox(p + Vec3{0, 0.13f, 0}, {0.065f, 0.11f, 0.045f}, coats[i % 4]);
        mb.addFacetedSphere(p + Vec3{0, 0.275f, 0}, {0.03f, 0.034f, 0.03f}, 3, 8, i % 3 ? palette::hex("D9A07A") : palette::hex("6E4A34"));
    }
    for (float x : {-0.28f, 0.0f, 0.28f}) mb.addBox({foot.x * x, 0.24f, back + 0.5f}, {0.4f, 0.03f, 0.1f}, palette::hex("6B4A30"));
}

void terminal(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    constexpr float h = 1.6f;
    const Color wall = palette::jitter(palette::Concrete, rng, 0.04f);

    mb.addGroundedBox(Vec3{}, {foot.x * 0.92f, h, foot.z * 0.7f}, wall);

    // Sweeping curved roof approximated with angled slabs.
    constexpr int ribs = 7;
    for (int i = 0; i < ribs; ++i) {
        const float t = float(i) / float(ribs - 1);
        const float x = lerpf(-foot.x * 0.46f, foot.x * 0.46f, t);
        const float lift = std::sin(t * kPi) * 0.4f;
        mb.addBox({x, h + 0.1f + lift, 0.0f},
                  {foot.x * 0.92f / float(ribs), 0.1f, foot.z * 0.78f},
                  palette::MetalSteel, palette::tint(palette::MetalSteel, 0.1f));
    }

    // Glazed curtain wall facing the apron.
    mb.pushMatrix();
    mb.translate({0.0f, h * 0.55f, -foot.z * 0.35f - 0.018f});
    mb.rotateY(180.0f);
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, foot.x * 0.86f, h * 0.84f, lit(palette::GlassDay));
    mb.popSurface();
    mb.popMatrix();

    // Landside glazing and a drop-off canopy.
    mb.pushMatrix();
    mb.translate({0.0f, h * 0.5f, foot.z * 0.35f + 0.018f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, foot.x * 0.86f, h * 0.7f, lit(palette::GlassDay));
    mb.popSurface();
    mb.popMatrix();
    mb.addBox({0.0f, h * 0.72f, foot.z * 0.5f + 0.35f},
              {foot.x * 0.8f, 0.08f, 0.7f}, wall);

    // Jet bridges reaching out.
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * foot.x * 0.26f;
        mb.addBox({x, h * 0.6f, -foot.z * 0.58f},
                  {0.34f, 0.34f, foot.z * 0.3f}, palette::MetalSteel);
    }
}

void hangar(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color metal = palette::jitter(palette::MetalSteel, rng, 0.04f);
    constexpr float h = 1.9f;

    mb.addGroundedBox(Vec3{}, {foot.x * 0.94f, h, foot.z * 0.94f}, metal);

    // Barrel roof from stacked slabs.
    constexpr int ribs = 9;
    for (int i = 0; i < ribs; ++i) {
        const float t = (float(i) + 0.5f) / float(ribs);
        const float x = lerpf(-foot.x * 0.47f, foot.x * 0.47f, t);
        const float liftAmount = std::sin(t * kPi) * 0.75f;
        mb.addBox({x, h + liftAmount * 0.5f, 0.0f},
                  {foot.x * 0.94f / float(ribs), liftAmount, foot.z * 0.96f},
                  palette::shade(metal, 0.1f), palette::tint(metal, 0.08f));
    }

    // The enormous sliding door.
    mb.pushMatrix();
    mb.translate({0.0f, h * 0.5f, foot.z * 0.47f + 0.016f});
    mb.addPanel(Vec3{}, foot.x * 0.86f, h * 0.9f, palette::shade(metal, 0.22f));
    mb.popMatrix();
    for (int i = 1; i < 5; ++i) {
        const float x = -foot.x * 0.43f + foot.x * 0.86f * float(i) / 5.0f;
        mb.addBox({x, h * 0.5f, foot.z * 0.47f + 0.02f}, {0.03f, h * 0.9f, 0.01f},
                  palette::shade(metal, 0.35f));
    }
}

void controlTower(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    constexpr float shaftH = 4.2f;
    const float r = std::min(foot.x, foot.z) * 0.22f;
    const Color concrete = palette::Concrete;

    mb.addCylinder(Vec3{}, r * 1.35f, r, shaftH, 10, concrete, false);

    // Cab: wider than the shaft, with raked glazing all round.
    mb.addCylinder({0.0f, shaftH, 0.0f}, r * 1.5f, r * 1.9f, 0.62f, 10,
                   palette::ConcreteDark, false);
    mb.addCylinder({0.0f, shaftH + 0.1f, 0.0f}, r * 1.55f, r * 1.95f, 0.46f, 10,
                   lit(palette::GlassDay), false);
    mb.addCylinder({0.0f, shaftH + 0.62f, 0.0f}, r * 2.0f, r * 1.7f, 0.18f, 10,
                   palette::ConcreteDark, true);

    // Radar and aerials.
    mb.addCylinder({0.0f, shaftH + 0.8f, 0.0f}, 0.05f, 0.04f, 0.5f, 6,
                   palette::MetalSteel, true);
    mb.pushMatrix();
    mb.translate(0.0f, shaftH + 1.3f, 0.0f);
    mb.rotateZ(28.0f);
    mb.addBox(Vec3{}, {0.7f, 0.05f, 0.3f}, palette::MetalSteel);
    mb.popMatrix();
}

void dock(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color timber = palette::jitter(palette::Timber, rng, 0.06f);

    // Decking out over the water on piles.
    mb.addBox({0.0f, 0.22f, 0.0f}, {foot.x * 0.94f, 0.14f, foot.z * 0.94f},
              timber, palette::tint(timber, 0.08f));

    const int pilesX = std::max(2, int(foot.x / 1.2f + 0.5f));
    const int pilesZ = std::max(2, int(foot.z / 1.2f + 0.5f));
    for (int i = 0; i < pilesX; ++i)
        for (int j = 0; j < pilesZ; ++j) {
            const float x = -foot.x * 0.42f +
                            foot.x * 0.84f * float(i) / float(std::max(1, pilesX - 1));
            const float z = -foot.z * 0.42f +
                            foot.z * 0.84f * float(j) / float(std::max(1, pilesZ - 1));
            mb.addCylinder({x, -1.2f, z}, 0.09f, 0.09f, 1.45f, 6,
                           palette::shade(timber, 0.3f), false);
        }

    // Warehouse shed and a crane.
    mb.addGroundedBox({-foot.x * 0.22f, 0.29f, 0.0f},
                      {foot.x * 0.42f, 1.1f, foot.z * 0.62f}, palette::MetalSteel);
    mb.addCylinder({foot.x * 0.3f, 0.29f, 0.0f}, 0.12f, 0.1f, 2.2f, 6,
                   palette::MetalRust, false);
    mb.pushMatrix();
    mb.translate({foot.x * 0.3f, 2.4f, 0.0f});
    mb.rotateZ(-14.0f);
    mb.addBox({0.9f, 0.0f, 0.0f}, {1.9f, 0.1f, 0.12f}, palette::MetalRust);
    mb.popMatrix();

    // Bollards.
    for (int i = 0; i < 3; ++i)
        mb.addCylinder({-foot.x * 0.3f + float(i) * foot.x * 0.3f, 0.29f, foot.z * 0.42f},
                       0.07f, 0.06f, 0.2f, 6, palette::hex("2E2E33"), true);
}

// --- open space -----------------------------------------------------------

void park(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    // Lawn, a winding path, trees and benches, built here rather than scattered
    // as separate objects, so a park is one mesh and one draw call.
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f,
                   palette::hex("63993F"));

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
        mb.pushSurface(surfaces::Leaves); mb.addFacetedSphere(p + Vec3{0.0f, 1.15f * s, 0.0f}, Vec3{0.55f * s}, 3, 6,
                            leaf, 0.04f, &rng); mb.popSurface();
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
                        palette::hex("6FA83F"));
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
    mb.addBox({0.0f, 0.2f,  foot.z * 0.48f}, {foot.x * 0.96f, 0.4f, 0.1f}, palette::BushGreen);
    mb.addBox({0.0f, 0.2f, -foot.z * 0.48f}, {foot.x * 0.96f, 0.4f, 0.1f}, palette::BushGreen);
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

void busDepot(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f, palette::Asphalt);

    // Canopy on columns over the stands.
    mb.addBox({0.0f, 1.5f, 0.0f}, {foot.x * 0.9f, 0.1f, foot.z * 0.6f}, palette::MetalSteel);
    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -1.0f : 1.0f) * foot.x * 0.38f;
        const float z = (i % 2 == 0 ? -1.0f : 1.0f) * foot.z * 0.24f;
        mb.addCylinder({x, 0.0f, z}, 0.08f, 0.08f, 1.5f, 6, palette::MetalSteel, false);
    }

    // Bay markings.
    const int bays = std::max(2, int(foot.x / 1.3f + 0.5f));
    for (int i = 1; i < bays; ++i) {
        const float x = -foot.x * 0.45f + foot.x * 0.9f * float(i) / float(bays);
        mb.addFlatQuad({x, 0.045f, 0.0f}, 0.07f, foot.z * 0.7f, palette::RoadMarking);
    }

    // Ticket office.
    mb.addGroundedBox({0.0f, 0.0f, -foot.z * 0.4f},
                      {foot.x * 0.4f, 0.9f, foot.z * 0.18f}, palette::Concrete);
}

void market(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    mb.addFlatQuad({0.0f, 0.035f, 0.0f}, foot.x * 0.96f, foot.z * 0.96f,
                   palette::hex("BCB6A8"));

    const Color canopies[] = {palette::hex("C23B3B"), palette::hex("2F6FB5"),
                              palette::hex("E8B23A"), palette::hex("4F8C3F")};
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

void build(MeshBuilder& mb, const BuildingDef& def, int32_t seed) {
    Rng rng(seed);

    // Footprint in world units, inset slightly so neighbouring buildings
    // never touch.
    const Vec3 foot{float(def.sizeX) - 0.14f, 0.0f, float(def.sizeZ) - 0.14f};

    switch (def.archetype) {
        case BuildingArchetype::Cottage:        cottage(mb, foot, rng); break;
        case BuildingArchetype::House:          house(mb, foot, def, rng); break;
        case BuildingArchetype::Townhouse:      townhouse(mb, foot, def, rng); break;
        case BuildingArchetype::ApartmentBlock: apartmentBlock(mb, foot, def, rng); break;
        case BuildingArchetype::Tower:          tower(mb, foot, def, rng); break;
        case BuildingArchetype::Shop:           shop(mb, foot, def, rng); break;
        case BuildingArchetype::BigBox:         bigBox(mb, foot, rng); break;
        case BuildingArchetype::OfficeBlock:    officeBlock(mb, foot, def, rng); break;
        case BuildingArchetype::Warehouse:      warehouse(mb, foot, rng); break;
        case BuildingArchetype::Factory:        factory(mb, foot, rng); break;
        case BuildingArchetype::Barn:           barn(mb, foot, rng); break;
        case BuildingArchetype::Farmhouse:      farmhouse(mb, foot, rng); break;
        case BuildingArchetype::Silo:           silo(mb, foot, rng); break;
        case BuildingArchetype::Greenhouse:     greenhouse(mb, foot, rng); break;
        case BuildingArchetype::Windmill:       windmill(mb, foot, rng); break;
        case BuildingArchetype::WaterTower:     waterTower(mb, foot, rng); break;
        case BuildingArchetype::PumpHouse:      pumpHouse(mb, foot, rng); break;
        case BuildingArchetype::TreatmentWorks: treatmentWorks(mb, foot, rng); break;
        case BuildingArchetype::PowerPlant:     if (def.id == "power_gas") gasPlant(mb, foot, rng);
                                                else powerPlant(mb, foot, rng);
                                                break;
        case BuildingArchetype::CoolingTower:   coolingTower(mb, foot, rng); break;
        case BuildingArchetype::SolarArray:     solarArray(mb, foot, rng); break;
        case BuildingArchetype::WindTurbine:    windTurbine(mb, foot, rng); break;
        case BuildingArchetype::HydroDam:       hydroDam(mb, foot, rng); break;
        case BuildingArchetype::CivicHall:      if (def.id == "town_hall") townHall(mb, foot, rng);
                                                else if (def.id == "university") university(mb, foot, rng);
                                                else civicHall(mb, foot, def, rng);
                                                break;
        case BuildingArchetype::Church:         church(mb, foot, rng); break;
        case BuildingArchetype::SchoolBlock:    if (def.id == "school_high") highSchool(mb, foot, rng);
                                                else primarySchool(mb, foot, rng);
                                                break;
        case BuildingArchetype::Hospital:       hospital(mb, foot, def, rng); break;
        case BuildingArchetype::PoliceStation:  policeStation(mb, foot, rng); break;
        case BuildingArchetype::FireStation:    fireStation(mb, foot, rng); break;
        case BuildingArchetype::Stadium:        if (!venues::build(mb, def.id, foot, rng)) park(mb, foot, rng); break;
        case BuildingArchetype::Terminal:       if (def.id == "train_station") railwayStation(mb, foot, rng); else terminal(mb, foot, rng); break;
        case BuildingArchetype::Hangar:         if (def.id == "runway") runway(mb, foot); else if (def.id == "helipad") heliport(mb, foot); else hangar(mb, foot, rng); break;
        case BuildingArchetype::ControlTower:   controlTower(mb, foot, rng); break;
        case BuildingArchetype::Dock:           dock(mb, foot, rng); break;
        case BuildingArchetype::Park:           park(mb, foot, rng); break;
        case BuildingArchetype::Plaza:          plaza(mb, foot, rng); break;
        case BuildingArchetype::Playground:     playground(mb, foot, rng); break;
        case BuildingArchetype::Cemetery:       cemetery(mb, foot, rng); break;
        case BuildingArchetype::Monument:       monument(mb, foot, rng); break;
        case BuildingArchetype::Lighthouse:     lighthouse(mb, foot, rng); break;
        case BuildingArchetype::BusDepot:       busDepot(mb, foot, rng); break;
        case BuildingArchetype::Market:         market(mb, foot, rng); break;
        default:                                house(mb, foot, def, rng); break;
    }
}

float estimateHeight(const BuildingDef& def) {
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
        case BuildingArchetype::Hangar:       return def.id == "runway" || def.id == "helipad" ? 0.4f : 2.0f;
        default: break;
    }
    return std::max(1.2f, float(std::max(1, def.floors)) * kFloorHeight + 0.6f);
}

} // namespace cityscape::buildingmesh

