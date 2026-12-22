#include "mesh/nature.h"

#include <cmath>

namespace cityscape::nature {
namespace {

void buildOak(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.6f, 4.4f);
    const float trunkR = rng.range(0.1f, 0.17f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.07f);
    const Color leaf = seasonalLeaf(season01, rng);

    mb.addCylinder(Vec3{}, trunkR * 1.25f, trunkR, height * 0.52f, 6, bark, false);

    // Two or three overlapping blobs read as a broad, lumpy canopy.
    const int blobs = rng.range(2, 4);
    for (int i = 0; i < blobs; ++i) {
        const Vec3 offset{rng.bell() * 0.38f,
                          height * 0.60f + float(i) * 0.26f + rng.range(0.0f, 0.18f),
                          rng.bell() * 0.38f};
        // Blobs overlap rather than sitting apart, so the crown reads as one
        // lumpy mass instead of a stack of separate balls.
        const float r = rng.range(0.80f, 1.12f) * (1.0f - float(i) * 0.09f);
        mb.pushSurface(surfaces::Leaves);
    mb.addFacetedSphere(offset, {r, r * rng.range(0.78f, 1.0f), r}, 4, 8, leaf, 0.05f, &rng);
    mb.popSurface();
    }
}

void buildPine(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.4f, 6.2f);
    const Color bark   = palette::jitter(palette::shade(palette::TrunkBrown, 0.15f), rng, 0.06f);
    const Color needle = palette::jitter(palette::LeafPine, rng, 0.07f);

    // The trunk stops inside the crown. Running it the full height leaves a
    // bare pole sticking out of the top, which is what the first render test
    // showed.
    mb.addCylinder(Vec3{}, 0.15f, 0.08f, height * 0.55f, 5, bark, false);

    // Stacked cones, each smaller and narrower than the one below. `t`
    // reaches 1 on the last tier so the topmost cone is a proper apex.
    const int tiers = rng.range(4, 7);
    for (int i = 0; i < tiers; ++i) {
        const float t = float(i) / float(tiers - 1);
        const float y = height * lerpf(0.18f, 0.74f, t);
        const float radius = lerpf(1.05f, 0.26f, t) * rng.range(0.92f, 1.08f);
        const float coneHeight = lerpf(1.3f, 1.05f, t);
        mb.pushSurface(surfaces::Leaves);
    mb.addCone({0.0f, y, 0.0f}, radius, coneHeight, 7,
                   i % 2 == 0 ? needle : palette::shade(needle, 0.08f));
    mb.popSurface();
    }
}

void buildBirch(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(3.0f, 4.6f);
    const Color bark = palette::jitter(palette::hex("E8E4DA"), rng, 0.04f);
    const Color leaf = seasonalLeaf(std::min(0.95f, season01 + 0.08f), rng);

    mb.addCylinder(Vec3{}, 0.09f, 0.065f, height * 0.68f, 6, bark, false);

    // The dark flecks that make a birch read as a birch.
    for (int i = 0; i < 5; ++i) {
        const float y = rng.range(0.3f, height * 0.6f);
        const float a = rng.range(0.0f, 360.0f);
        mb.pushMatrix();
        mb.rotateY(a);
        mb.addBox({0.085f, y, 0.0f}, {0.012f, 0.05f, 0.09f}, palette::hex("3A3630"));
        mb.popMatrix();
    }

    mb.pushSurface(surfaces::Leaves);
    mb.addFacetedSphere({0.0f, height * 0.78f, 0.0f}, {0.86f, 1.12f, 0.86f},
                        4, 8, leaf, 0.06f, &rng);
    mb.popSurface();
}

void buildWillow(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.8f, 3.8f);
    const Color bark = palette::jitter(palette::TrunkPale, rng, 0.06f);
    const Color leaf = palette::shiftHue(seasonalLeaf(season01, rng), 12.0f);

    mb.addCylinder(Vec3{}, 0.2f, 0.14f, height * 0.45f, 6, bark, false);
    // A domed crown, not a flat disc: flattened too far it reads as a
    // tabletop and the fronds below it read as legs.
    mb.pushSurface(surfaces::Leaves);
    mb.addFacetedSphere({0.0f, height * 0.66f, 0.0f}, {1.25f, 0.92f, 1.25f},
                        3, 8, leaf, 0.07f, &rng);
    mb.popSurface();

    // Fronds sweep outward as they fall, overlapping into a skirt rather than
    // hanging as separate sticks.
    const int fronds = rng.range(14, 22);
    for (int i = 0; i < fronds; ++i) {
        const float a = float(i) / float(fronds) * 360.0f + rng.range(-9.0f, 9.0f);
        const float r = rng.range(0.78f, 1.18f);
        const float len = rng.range(0.9f, 1.8f);
        mb.pushMatrix();
        mb.rotateY(a);
        mb.translate(r, height * 0.62f - len * 0.42f, 0.0f);
        // Positive Z rotation swings the lower end away from the trunk.
        mb.rotateZ(rng.range(9.0f, 24.0f));
        mb.addBox(Vec3{}, {0.17f, len, 0.17f}, palette::shade(leaf, 0.12f));
        mb.popMatrix();
    }
}

void buildPoplar(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(4.2f, 6.4f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.05f);
    const Color leaf = seasonalLeaf(season01, rng);

    mb.addCylinder(Vec3{}, 0.12f, 0.08f, height * 0.3f, 5, bark, false);
    // Tall narrow column of foliage.
    mb.pushSurface(surfaces::Leaves);
    mb.addFacetedSphere({0.0f, height * 0.62f, 0.0f}, {0.52f, height * 0.42f, 0.52f},
                        4, 8, leaf, 0.07f, &rng);
    mb.popSurface();
}

void buildPalm(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(3.2f, 5.0f);
    const Color bark  = palette::jitter(palette::hex("8A7A5C"), rng, 0.06f);
    const Color frond = palette::jitter(palette::hex("4E8F42"), rng, 0.07f);
    const float lean = rng.range(-9.0f, 9.0f);

    mb.pushMatrix();
    mb.rotateZ(lean);

    // Segmented trunk, so it curves slightly rather than being a straight pole.
    constexpr int segments = 6;
    for (int i = 0; i < segments; ++i) {
        const float t = float(i) / float(segments);
        mb.pushMatrix();
        mb.translate(std::sin(t * 2.2f) * 0.12f, height * t, 0.0f);
        mb.addCylinder(Vec3{}, lerpf(0.16f, 0.1f, t), lerpf(0.15f, 0.09f, t),
                       height / float(segments) * 1.05f, 6, bark, false);
        mb.popMatrix();
    }

    const int fronds = rng.range(6, 9);
    for (int i = 0; i < fronds; ++i) {
        const float a = float(i) / float(fronds) * 360.0f + rng.range(-10.0f, 10.0f);
        mb.pushMatrix();
        mb.translate(std::sin(2.2f) * 0.12f, height, 0.0f);
        mb.rotateY(a);
        mb.rotateZ(rng.range(18.0f, 42.0f));
        mb.translate(0.7f, 0.0f, 0.0f);
        mb.addBox(Vec3{}, {1.5f, 0.05f, 0.34f}, frond, palette::tint(frond, 0.12f));
        mb.popMatrix();
    }
    mb.popMatrix();
}

void buildDeadTree(MeshBuilder& mb, Rng& rng) {
    const float height = rng.range(2.2f, 3.6f);
    const Color bark = palette::jitter(palette::hex("6A5F52"), rng, 0.08f);

    mb.addCylinder(Vec3{}, 0.14f, 0.07f, height, 5, bark, false);

    const int branches = rng.range(3, 6);
    for (int i = 0; i < branches; ++i) {
        const float a = rng.range(0.0f, 360.0f);
        const float y = rng.range(height * 0.4f, height * 0.9f);
        const float len = rng.range(0.5f, 1.1f);
        mb.pushMatrix();
        mb.rotateY(a);
        mb.translate(0.0f, y, 0.0f);
        mb.rotateZ(rng.range(-55.0f, -25.0f));
        mb.translate(len * 0.5f, 0.0f, 0.0f);
        mb.addBox(Vec3{}, {len, 0.06f, 0.06f}, bark);
        mb.popMatrix();
    }
}

void buildAppleTree(MeshBuilder& mb, Rng& rng, float season01) {
    const float height = rng.range(2.2f, 3.0f);
    const Color bark = palette::jitter(palette::TrunkBrown, rng, 0.06f);
    const Color leaf = seasonalLeaf(season01, rng);

    mb.addCylinder(Vec3{}, 0.11f, 0.09f, height * 0.45f, 6, bark, false);
    mb.pushSurface(surfaces::Leaves);
    mb.addFacetedSphere({0.0f, height * 0.78f, 0.0f}, {0.78f, 0.68f, 0.78f},
                        3, 6, leaf, 0.05f, &rng);
    mb.popSurface();

    // Fruit appears only in the back half of the year.
    if (season01 > 0.5f && season01 < 0.9f) {
        const int apples = rng.range(4, 9);
        const Color apple = rng.chance(0.3f) ? palette::hex("D8C24A") : palette::hex("C43A33");
        for (int i = 0; i < apples; ++i) {
            const Vec3 p{rng.bell() * 0.62f,
                         height * 0.78f + rng.bell() * 0.4f,
                         rng.bell() * 0.62f};
            mb.addFacetedSphere(p, Vec3{0.085f}, 2, 4, apple);
        }
    }
}

} // namespace

Color seasonalLeaf(float season01, Rng& rng) {
    Color c;
    if (season01 < 0.25f)
        c = lerp(palette::LeafSpring, palette::LeafSummer, season01 / 0.25f);
    else if (season01 < 0.55f)
        c = palette::LeafSummer;
    else if (season01 < 0.8f)
        c = lerp(palette::LeafSummer, palette::LeafAutumn, (season01 - 0.55f) / 0.25f);
    else
        c = lerp(palette::LeafAutumn, palette::shade(palette::LeafAutumn, 0.35f),
                 (season01 - 0.8f) / 0.2f);
    return palette::jitter(c, rng, 0.08f);
}

void buildTree(MeshBuilder& mb, TreeKind kind, int32_t seed, float season01) {
    // Leaves scatter light rather than reflecting it; without this a canopy
    // reads as painted plastic under a low sun.
    mb.pushSurface(surfaces::Foliage);
    Rng rng(seed);
    switch (kind) {
        case TreeKind::Pine:      buildPine(mb, rng); break;
        case TreeKind::Birch:     buildBirch(mb, rng, season01); break;
        case TreeKind::Willow:    buildWillow(mb, rng, season01); break;
        case TreeKind::Poplar:    buildPoplar(mb, rng, season01); break;
        case TreeKind::Palm:      buildPalm(mb, rng); break;
        case TreeKind::DeadTree:  buildDeadTree(mb, rng); break;
        case TreeKind::AppleTree: buildAppleTree(mb, rng, season01); break;
        default:                  buildOak(mb, rng, season01); break;
    }
    mb.popSurface();
}

// Low scrub used to dress parks, verges and untended farmland.
void buildBush(MeshBuilder& mb, int32_t seed) {
    Rng rng(seed);
    const Color c = palette::jitter(palette::BushGreen, rng, 0.08f);

    const int blobs = rng.range(2, 4);
    for (int i = 0; i < blobs; ++i) {
        const Vec3 p{rng.bell() * 0.22f, rng.range(0.14f, 0.3f), rng.bell() * 0.22f};
        const float r = rng.range(0.22f, 0.4f);
        mb.addFacetedSphere(p, {r, r * 0.8f, r}, 2, 5, c, 0.04f, &rng);
    }
}

// Boulders. Also used as the quarry's visible stone.
void buildRock(MeshBuilder& mb, int32_t seed, float scale) {
    Rng rng(seed);
    const Color c = palette::jitter(palette::Rock, rng, 0.1f);

    const int lumps = rng.range(1, 4);
    for (int i = 0; i < lumps; ++i) {
        const Vec3 p = Vec3{rng.bell() * 0.3f, rng.range(0.05f, 0.25f), rng.bell() * 0.3f} * scale;
        const Vec3 r = Vec3{rng.range(0.25f, 0.5f), rng.range(0.18f, 0.38f),
                            rng.range(0.25f, 0.5f)} * scale;
        mb.addFacetedSphere(p, r, 2, 5, c, 0.07f * scale, &rng);
    }
}

// A clump of wildflowers -- cheap scenery that sells the meadows.
void buildFlowerPatch(MeshBuilder& mb, int32_t seed) {
    Rng rng(seed);
    const Color stem = palette::hex("5A8C3F");
    const Color petals[] = {palette::FlowerPink, palette::FlowerYellow,
                            palette::hex("B98BD9"), palette::hex("E8E8E8")};

    const int count = rng.range(5, 11);
    for (int i = 0; i < count; ++i) {
        const Vec3 p{rng.bell() * 0.4f, 0.0f, rng.bell() * 0.4f};
        const float h = rng.range(0.12f, 0.26f);
        mb.addBox(p + Vec3{0.0f, h * 0.5f, 0.0f}, {0.018f, h, 0.018f}, stem);
        mb.addFacetedSphere(p + Vec3{0.0f, h, 0.0f}, Vec3{0.045f}, 2, 4,
                            petals[rng.range(0, 4)]);
    }
}

TreeKind kindForTile(TerrainType terrain, float height, float heightScale, Rng& rng) {
    // Palms only right at the waterline, conifers take over with altitude, and
    // the broadleaves fill the temperate middle.
    if (terrain == TerrainType::Beach) return TreeKind::Palm;

    const float altitude = heightScale > 0.0f ? saturate(height / heightScale) : 0.0f;
    if (altitude > 0.52f) return rng.chance(0.85f) ? TreeKind::Pine : TreeKind::DeadTree;

    if (terrain == TerrainType::Riverbank)
        return rng.chance(0.5f) ? TreeKind::Willow : TreeKind::Poplar;

    const float roll = rng.nextFloat();
    if (altitude > 0.34f) return roll < 0.55f ? TreeKind::Pine : TreeKind::Birch;
    if (roll < 0.46f) return TreeKind::Oak;
    if (roll < 0.66f) return TreeKind::Birch;
    if (roll < 0.80f) return TreeKind::Poplar;
    if (roll < 0.92f) return TreeKind::Pine;
    return TreeKind::AppleTree;
}

} // namespace cityscape::nature
