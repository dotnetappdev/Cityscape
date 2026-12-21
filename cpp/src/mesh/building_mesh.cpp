#include "mesh/building_mesh.h"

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
        mb.addPanel({0.0f, 0.0f, 0.027f}, windowW, windowH, lit(pane));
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

void cottage(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    const Color wall = palette::jitter(rng.chance(0.5f) ? palette::Plaster : palette::Timber, rng, 0.07f);
    const Color roof = palette::jitter(rng.chance(0.4f) ? palette::RoofThatch : palette::RoofTile, rng, 0.07f);

    const float h = rng.range(0.85f, 1.05f);
    const Vec3 body{foot.x * 0.86f, 0.0f, foot.z * 0.86f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall, true, false);
    mb.pushSurface(surfaces::Tile);
    mb.addGableRoof({0.0f, h, 0.0f}, body, rng.range(0.5f, 0.75f), roof, foot.x < foot.z,
                    0.08f, wall, wallSurface(wall));
    mb.popSurface();
    door(mb, body, palette::shade(palette::Timber, 0.3f));
    windowBand(mb, body, h * 0.55f, 0.3f, palette::GlassDay, 0.8f);
    chimney(mb, foot, h, rng, palette::BrickRed);
}


void house(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(1, def.floors);
    const Color wallOptions[] = {palette::Plaster, palette::BrickPale,
                                 palette::BrickRed, palette::Timber};
    const Color wall = palette::jitter(pick(rng, wallOptions), rng, 0.07f);
    const Color roof = palette::jitter(rng.chance(0.5f) ? palette::RoofTile : palette::RoofSlate, rng, 0.06f);

    const float h = float(floors) * kFloor;
    const Vec3 body{foot.x * 0.88f, 0.0f, foot.z * 0.88f};
    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall, true, false);

    // A small porch or side wing breaks up the box.
    if (rng.chance(0.55f)) {
        const float wingX = foot.x * rng.range(0.3f, 0.45f);
        const float wingZ = foot.z * rng.range(0.3f, 0.45f);
        const Vec3 p{foot.x * 0.3f * rng.sign(), 0.0f, foot.z * 0.3f * rng.sign()};
        massBlock(mb, p, {wingX, h * 0.72f, wingZ}, palette::shade(wall, 0.06f), false, false);
        mb.pushSurface(surfaces::Tile);
        mb.addGableRoof(p + Vec3{0.0f, h * 0.72f, 0.0f}, {wingX, 0.0f, wingZ},
                        0.38f, roof, wingX < wingZ, 0.05f, palette::shade(wall, 0.06f),
                        wallSurface(wall));
        mb.popSurface();
    }

    mb.pushSurface(surfaces::Tile);

    mb.addGableRoof({0.0f, h, 0.0f}, body, rng.range(0.55f, 0.85f), roof, foot.x < foot.z,
                    0.08f, wall, wallSurface(wall));
    mb.popSurface();

    for (int f = 0; f < floors; ++f)
        windowBand(mb, body, float(f) * kFloor + 0.6f, 0.36f, palette::GlassDay, 0.9f);

    door(mb, body, palette::shade(palette::Timber, 0.25f));
    chimney(mb, foot, h, rng, palette::BrickRed);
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
    const float h = float(floors) * kFloor;
    const Color wallOptions[] = {palette::Concrete, palette::BrickPale, palette::Plaster};
    const Color wall = palette::jitter(pick(rng, wallOptions), rng, 0.05f);
    const Vec3 body{foot.x * 0.92f, 0.0f, foot.z * 0.92f};

    // Stepped massing: a taller core with a lower wing.
    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall);
    if (rng.chance(0.6f) && floors > 4) {
        const float coreH = h * rng.range(1.1f, 1.35f);
        massBlock(mb, {foot.x * 0.18f, 0.0f, 0.0f},
                  {foot.x * 0.45f, coreH, foot.z * 0.6f}, palette::shade(wall, 0.06f),
                  false, true);
        rooftopClutter(mb, foot * 0.5f, coreH, rng);
    }

    for (int f = 0; f < floors; ++f) {
        windowBand(mb, body, float(f) * kFloor + 0.62f, 0.44f, palette::GlassDay, 1.2f);

        // Balconies on alternate floors.
        if (f % 2 == 1) {
            mb.addBox({0.0f, float(f) * kFloor + 0.42f, foot.z * 0.5f + 0.12f},
                      {foot.x * 0.7f, 0.05f, 0.26f}, palette::ConcreteDark);
            mb.addBox({0.0f, float(f) * kFloor + 0.62f, foot.z * 0.5f + 0.24f},
                      {foot.x * 0.7f, 0.36f, 0.03f}, palette::MetalSteel);
        }
    }

    mb.pushSurface(surfaces::Felt);
    mb.addBox({0.0f, h + 0.06f, 0.0f}, {foot.x * 0.96f, 0.12f, foot.z * 0.96f},
              palette::ConcreteDark);
    mb.popSurface();
    rooftopClutter(mb, foot, h + 0.12f, rng);
}

void tower(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(8, def.floors);
    const float h = float(floors) * kFloor;
    const Color glass = palette::jitter(palette::GlassDay, rng, 0.08f);
    const Color frame = palette::jitter(palette::ConcreteDark, rng, 0.05f);

    // Setbacks every few floors give the tower a profile instead of a slab.
    const int sections = rng.range(2, 4);
    float y = 0.0f;
    float shrink = 1.0f;

    for (int s = 0; s < sections; ++s) {
        const float sectionH = h / float(sections) * rng.range(0.85f, 1.15f);
        const Vec3 size{foot.x * 0.9f * shrink, sectionH, foot.z * 0.9f * shrink};
        massBlock(mb, {0.0f, y, 0.0f}, size, frame, s == 0, true);

        const int bands = std::max(1, int(sectionH / kFloor + 0.5f));
        for (int f = 0; f < bands; ++f)
            windowBand(mb, {size.x, 0.0f, size.z}, y + float(f) * kFloor + 0.6f, 0.7f, glass, 1.5f);

        y += sectionH;
        shrink *= rng.range(0.76f, 0.9f);
    }

    // Crown.
    mb.addBox({0.0f, y + 0.1f, 0.0f}, {foot.x * 0.5f, 0.2f, foot.z * 0.5f}, frame);
    mb.addCylinder({0.0f, y + 0.2f, 0.0f}, 0.05f, 0.03f, rng.range(0.8f, 2.2f), 5,
                   palette::MetalSteel, true);
}

// --- commercial -----------------------------------------------------------

void shop(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(1, def.floors);
    const float h = float(floors) * kFloor;
    const Color wallOptions[] = {palette::Plaster, palette::BrickPale, palette::Concrete};
    const Color wall = palette::jitter(pick(rng, wallOptions), rng, 0.06f);
    const Color awning = palette::jitter(pick(rng, palette::CarBodies), rng, 0.1f);
    const Vec3 body{foot.x * 0.92f, 0.0f, foot.z * 0.92f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall);

    // Full-height shopfront glazing at street level.
    mb.pushMatrix();
    mb.translate({0.0f, 0.46f, foot.z * 0.46f + 0.015f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, foot.x * 0.78f, 0.78f, lit(palette::GlassDay));
    mb.popSurface();
    mb.popMatrix();

    // Awning over the pavement.
    mb.addBox({0.0f, 0.96f, foot.z * 0.5f + 0.2f}, {foot.x * 0.86f, 0.06f, 0.42f}, awning);

    // Sign band.
    mb.pushMatrix();
    mb.translate({0.0f, 1.16f, foot.z * 0.46f + 0.02f});
    mb.addPanel(Vec3{}, foot.x * 0.7f, 0.22f, lit(awning));
    mb.popMatrix();

    for (int f = 1; f < floors; ++f)
        windowBand(mb, body, float(f) * kFloor + 0.6f, 0.4f, palette::GlassDay, 1.1f);

    mb.pushSurface(surfaces::Felt);
    mb.addBox({0.0f, h + 0.05f, 0.0f}, {foot.x * 0.96f, 0.1f, foot.z * 0.96f},
              palette::ConcreteDark);
    mb.popSurface();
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
    mb.addPanel(Vec3{}, foot.x * 0.36f, 0.86f, lit(palette::GlassDay));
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
        const float stackH = rng.range(3.4f, 4.6f);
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

void schoolBlock(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    const int floors = std::max(2, def.floors);
    const float h = std::max(1.1f, float(floors) * kFloor * 0.85f);
    const Color wall = palette::jitter(palette::BrickPale, rng, 0.05f);

    // An L-shaped plan with a flat roof.
    mb.addGroundedBox({0.0f, 0.0f, -foot.z * 0.14f},
                      {foot.x * 0.9f, h, foot.z * 0.52f}, wall);
    mb.addGroundedBox({-foot.x * 0.28f, 0.0f, foot.z * 0.26f},
                      {foot.x * 0.34f, h, foot.z * 0.44f}, wall);

    mb.addBox({0.0f, h + 0.06f, -foot.z * 0.14f},
              {foot.x * 0.93f, 0.12f, foot.z * 0.55f}, palette::ConcreteDark);
    mb.addBox({-foot.x * 0.28f, h + 0.06f, foot.z * 0.26f},
              {foot.x * 0.37f, 0.12f, foot.z * 0.47f}, palette::ConcreteDark);

    // Long classroom window ribbons.
    for (int f = 0; f < floors; ++f) {
        const float y = float(f) * (h / float(floors)) + h / float(floors) * 0.55f;
        mb.pushMatrix();
        mb.translate({0.0f, y, -foot.z * 0.14f + foot.z * 0.26f + 0.016f});
        mb.pushSurface(surfaces::Glass);
        mb.addPanel(Vec3{}, foot.x * 0.8f, 0.4f, lit(palette::GlassDay));
        mb.popSurface();
        mb.popMatrix();
    }

    // Ball court out front.
    mb.addFlatQuad({foot.x * 0.22f, 0.03f, foot.z * 0.3f},
                   foot.x * 0.4f, foot.z * 0.35f, palette::hex("5A7A8C"));
    mb.addBox({foot.x * 0.22f, 0.5f, foot.z * 0.42f}, {0.5f, 0.05f, 0.05f},
              palette::MetalSteel);
}

void hospital(MeshBuilder& mb, const Vec3& foot, const BuildingDef& def, Rng& rng) {
    (void)rng;
    const int floors = std::max(2, def.floors == 1 ? 3 : def.floors);
    const float h = float(floors) * kFloor;
    const Color wall = palette::hex("E8EDF0");
    const Vec3 body{foot.x * 0.9f, 0.0f, foot.z * 0.68f};

    massBlock(mb, Vec3{}, {body.x, h, body.z}, wall);
    // Lower wing.
    mb.addGroundedBox({0.0f, 0.0f, foot.z * 0.36f},
                      {foot.x * 0.6f, h * 0.45f, foot.z * 0.3f}, palette::shade(wall, 0.06f));

    for (int f = 0; f < floors; ++f)
        windowBand(mb, body, float(f) * kFloor + 0.62f, 0.44f, palette::GlassDay, 1.3f);

    mb.addBox({0.0f, h + 0.07f, 0.0f}, {foot.x * 0.94f, 0.14f, foot.z * 0.72f},
              palette::ConcreteDark);

    // Red cross on the facade.
    mb.pushMatrix();
    mb.translate({0.0f, h * 0.78f, foot.z * 0.34f + 0.018f});
    mb.addPanel(Vec3{}, 0.5f, 0.16f, lit(palette::hex("D43A33")));
    mb.addPanel({0.0f, 0.0f, 0.002f}, 0.16f, 0.5f, lit(palette::hex("D43A33")));
    mb.popMatrix();

    // Helipad, so it reads as a hospital from above too.
    mb.addFlatQuad({foot.x * 0.22f, h + 0.15f, 0.0f}, 1.1f, 1.1f, palette::hex("3A4046"));
    mb.addFlatQuad({foot.x * 0.22f, h + 0.16f, 0.0f}, 0.62f, 0.14f, palette::hex("E8EDF0"));
    mb.addFlatQuad({foot.x * 0.22f, h + 0.16f, 0.0f}, 0.14f, 0.62f, palette::hex("E8EDF0"));

    // Ambulance canopy.
    mb.addBox({0.0f, h * 0.32f, foot.z * 0.5f + 0.25f},
              {foot.x * 0.45f, 0.07f, 0.52f}, palette::Concrete);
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

void stadium(MeshBuilder& mb, const Vec3& foot, Rng& rng) {
    (void)rng;
    // Pitch.
    mb.addFlatQuad({0.0f, 0.05f, 0.0f}, foot.x * 0.56f, foot.z * 0.56f, palette::hex("4A8C3A"));
    // Mown stripes.
    constexpr int stripes = 7;
    for (int i = 0; i < stripes; i += 2) {
        const float z = -foot.z * 0.28f + foot.z * 0.56f * float(i) / float(stripes);
        mb.addFlatQuad({0.0f, 0.055f, z + foot.z * 0.28f / float(stripes)},
                       foot.x * 0.56f, foot.z * 0.56f / float(stripes), palette::hex("55A043"));
    }

    // Tiered bowl around it. Four straight stands rather than a true ellipse:
    // cheaper, and it reads the same from any playing distance.
    const Color concrete = palette::Concrete;
    for (int t = 0; t < 3; ++t) {
        const float inset = 0.56f + float(t) * 0.1f;
        const float y = float(t) * 0.55f;
        constexpr float ringH = 0.55f;

        mb.addGroundedBox({0.0f, y,  foot.z * inset * 0.5f + 0.1f},
                          {foot.x * (inset + 0.12f), ringH, foot.z * 0.1f}, concrete);
        mb.addGroundedBox({0.0f, y, -foot.z * inset * 0.5f - 0.1f},
                          {foot.x * (inset + 0.12f), ringH, foot.z * 0.1f}, concrete);
        mb.addGroundedBox({ foot.x * inset * 0.5f + 0.1f, y, 0.0f},
                          {foot.x * 0.1f, ringH, foot.z * inset}, concrete);
        mb.addGroundedBox({-foot.x * inset * 0.5f - 0.1f, y, 0.0f},
                          {foot.x * 0.1f, ringH, foot.z * inset}, concrete);
    }

    // Floodlight pylons at the corners.
    for (int i = 0; i < 4; ++i) {
        const float sx = (i < 2 ? -1.0f : 1.0f) * foot.x * 0.42f;
        const float sz = (i % 2 == 0 ? -1.0f : 1.0f) * foot.z * 0.42f;
        mb.addCylinder({sx, 0.0f, sz}, 0.1f, 0.07f, 3.4f, 6, palette::MetalSteel, false);
        mb.addBox({sx, 3.5f, sz}, {0.7f, 0.3f, 0.1f}, lit(palette::hex("F2EDD0")));
    }
}


// --- transport ------------------------------------------------------------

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
        mb.addFacetedSphere(p + Vec3{0.0f, 1.15f * s, 0.0f}, Vec3{0.55f * s}, 3, 6,
                            leaf, 0.04f, &rng);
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
        case BuildingArchetype::PowerPlant:     powerPlant(mb, foot, rng); break;
        case BuildingArchetype::CoolingTower:   coolingTower(mb, foot, rng); break;
        case BuildingArchetype::SolarArray:     solarArray(mb, foot, rng); break;
        case BuildingArchetype::WindTurbine:    windTurbine(mb, foot, rng); break;
        case BuildingArchetype::HydroDam:       hydroDam(mb, foot, rng); break;
        case BuildingArchetype::CivicHall:      civicHall(mb, foot, def, rng); break;
        case BuildingArchetype::Church:         church(mb, foot, rng); break;
        case BuildingArchetype::SchoolBlock:    schoolBlock(mb, foot, def, rng); break;
        case BuildingArchetype::Hospital:       hospital(mb, foot, def, rng); break;
        case BuildingArchetype::PoliceStation:  policeStation(mb, foot, rng); break;
        case BuildingArchetype::FireStation:    fireStation(mb, foot, rng); break;
        case BuildingArchetype::Stadium:        stadium(mb, foot, rng); break;
        case BuildingArchetype::Terminal:       terminal(mb, foot, rng); break;
        case BuildingArchetype::Hangar:         hangar(mb, foot, rng); break;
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
        case BuildingArchetype::Stadium:      return 3.9f;
        default: break;
    }
    return std::max(1.2f, float(std::max(1, def.floors)) * kFloorHeight + 0.6f);
}

} // namespace cityscape::buildingmesh

