#include "mesh/crop_mesh.h"

#include <algorithm>
#include <cmath>

namespace cityscape::cropmesh {
namespace {

// Scatter positions inside one tile, jittered off a grid so rows still read.
Vec3 plantPosition(int index, int count, Rng& rng, bool rows) {
    const int perSide = std::max(1, int(std::ceil(std::sqrt(float(count)))));
    const int gx = index % perSide;
    const int gz = index / perSide;
    const float step = 1.0f / float(perSide);

    const float x = (float(gx) + 0.5f) * step - 0.5f;
    const float z = (float(gz) + 0.5f) * step - 0.5f;

    // Rows keep their spacing along the row but jitter across it.
    const float jx = rows ? rng.bell() * step * 0.12f : rng.bell() * step * 0.3f;
    const float jz = rng.bell() * step * 0.3f;

    return {x + jx, 0.0f, z + jz};
}

void buildGrain(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.01f) return;

    const int count = def.plantsPerTile;
    const float ripeness = remapf(growth, 0.55f, 1.0f, 0.0f, 1.0f);
    const Color stalk = lerp(palette::hex("6E9B45"), def.plantColor, ripeness);
    const Color head  = def.produceColor;

    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float h = def.matureHeight * growth * rng.range(0.85f, 1.12f);
        const float lean = rng.range(-7.0f, 7.0f);

        mb.pushMatrix();
        mb.translate(p);
        mb.rotateZ(lean);
        mb.addBox({0.0f, h * 0.5f, 0.0f}, {0.035f, h, 0.035f},
                  palette::jitter(stalk, rng, 0.08f));

        if (growth > 0.62f) {
            const float headLen = lerpf(0.04f, 0.14f, ripeness);
            mb.addBox({0.0f, h + headLen * 0.45f, 0.0f}, {0.045f, headLen, 0.045f},
                      palette::jitter(head, rng, 0.07f));
        }
        mb.popMatrix();
    }
}

void buildRoot(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.01f) return;

    const int count = def.plantsPerTile;
    const bool showBulb = growth > 0.45f;
    const float bulbScale = remapf(growth, 0.45f, 1.0f, 0.0f, 1.0f);

    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float h = def.matureHeight * growth * rng.range(0.85f, 1.15f);

        mb.pushMatrix();
        mb.translate(p);

        // Leaf fan: a few flat blades splaying out of the crown.
        const int blades = rng.range(3, 6);
        for (int b = 0; b < blades; ++b) {
            mb.pushMatrix();
            mb.rotateY(float(b) / float(blades) * 360.0f + rng.range(-20.0f, 20.0f));
            mb.rotateZ(rng.range(14.0f, 38.0f));
            mb.translate(0.0f, h * 0.45f, 0.0f);
            mb.addBox(Vec3{}, {0.028f, h * 0.9f, 0.055f},
                      palette::jitter(def.plantColor, rng, 0.07f));
            mb.popMatrix();
        }

        // The bulb pushing up out of the ridge. Onions sit proud of the soil,
        // which is exactly how you spot them from the air.
        if (showBulb) {
            const float r = lerpf(0.03f, 0.085f, bulbScale) * rng.range(0.9f, 1.15f);
            const float squash = def.type == CropType::Onion ? 0.95f : 0.7f;
            mb.addFacetedSphere({0.0f, r * squash * 0.75f, 0.0f}, {r, r * squash, r}, 2, 6,
                                palette::jitter(def.produceColor, rng, 0.06f));

            // Onions get the papery neck where the leaves meet the bulb.
            if (def.type == CropType::Onion && growth > 0.8f)
                mb.addCylinder({0.0f, r * squash * 1.2f, 0.0f}, r * 0.45f, r * 0.2f, 0.06f, 5,
                               palette::tint(def.produceColor, 0.2f), false);
        }
        mb.popMatrix();
    }
}

void buildLeafy(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.01f) return;

    const int count = def.plantsPerTile;
    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float r = def.matureHeight * growth * rng.range(0.8f, 1.2f);

        mb.pushMatrix();
        mb.translate(p);

        const int leaves = rng.range(4, 7);
        for (int l = 0; l < leaves; ++l) {
            mb.pushMatrix();
            mb.rotateY(float(l) / float(leaves) * 360.0f + rng.range(-15.0f, 15.0f));
            mb.translate(r * 0.45f, r * 0.25f, 0.0f);
            mb.rotateZ(rng.range(-28.0f, -8.0f));
            mb.addBox(Vec3{}, {r * 0.95f, 0.025f, r * 0.75f},
                      palette::jitter(def.plantColor, rng, 0.06f));
            mb.popMatrix();
        }

        // Tight head in the middle once it hearts up.
        if (growth > 0.5f) {
            const float hr = lerpf(0.04f, r * 0.62f, remapf(growth, 0.5f, 1.0f, 0.0f, 1.0f));
            mb.addFacetedSphere({0.0f, hr * 0.85f, 0.0f}, {hr, hr * 0.9f, hr}, 2, 6,
                                palette::jitter(def.produceColor, rng, 0.05f));
        }
        mb.popMatrix();
    }
}

void buildVine(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.01f) return;

    const int count = def.plantsPerTile;
    const bool staked = def.matureHeight > 0.6f;

    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float h = def.matureHeight * growth * rng.range(0.88f, 1.1f);

        mb.pushMatrix();
        mb.translate(p);

        if (staked) {
            // Cane plus a bushy column of foliage climbing it.
            mb.addBox({0.06f, def.matureHeight * 0.55f, 0.0f},
                      {0.02f, def.matureHeight * 1.1f, 0.02f}, palette::Timber);
            mb.addFacetedSphere({0.0f, h * 0.55f, 0.0f}, {0.17f, h * 0.5f, 0.17f}, 3, 6,
                                palette::jitter(def.plantColor, rng, 0.07f), 0.03f, &rng);
        } else {
            mb.addFacetedSphere({0.0f, h * 0.35f, 0.0f}, {0.26f, h * 0.4f, 0.26f}, 2, 6,
                                palette::jitter(def.plantColor, rng, 0.07f), 0.03f, &rng);
        }

        if (growth > 0.68f) {
            const bool pumpkin = def.type == CropType::Pumpkin;
            const int fruits = pumpkin ? 1 : rng.range(2, 5);
            const float fr = pumpkin
                ? lerpf(0.08f, 0.2f, remapf(growth, 0.68f, 1.0f, 0.0f, 1.0f))
                : rng.range(0.035f, 0.06f);

            for (int f = 0; f < fruits; ++f) {
                const Vec3 fp = staked
                    ? Vec3{rng.bell() * 0.13f, h * rng.range(0.3f, 0.8f), rng.bell() * 0.13f}
                    : Vec3{rng.bell() * 0.22f, fr * 0.8f, rng.bell() * 0.22f};

                mb.addFacetedSphere(fp, {fr, fr * (pumpkin ? 0.78f : 1.0f), fr}, 2, 6,
                                    palette::jitter(def.produceColor, rng, 0.05f));

                // A stub of stalk, which is most of what makes a pumpkin readable.
                if (pumpkin)
                    mb.addBox(fp + Vec3{0.0f, fr * 0.85f, 0.0f}, {0.03f, 0.07f, 0.03f},
                              palette::hex("5F7A33"));
            }
        }
        mb.popMatrix();
    }
}

void buildTall(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.01f) return;

    const int count = def.plantsPerTile;
    const bool sunflower = def.type == CropType::Sunflower;

    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float h = def.matureHeight * growth * rng.range(0.88f, 1.12f);

        mb.pushMatrix();
        mb.translate(p);
        mb.rotateY(rng.range(0.0f, 360.0f));
        mb.addBox({0.0f, h * 0.5f, 0.0f}, {0.035f, h, 0.035f},
                  palette::jitter(def.plantColor, rng, 0.05f));

        const int leaves = std::clamp(int(h * 3.0f + 0.5f), 2, 7);
        for (int l = 0; l < leaves; ++l) {
            const float t = float(l + 1) / float(leaves + 1);
            mb.pushMatrix();
            mb.translate(0.0f, h * t, 0.0f);
            mb.rotateY(float(l) * 97.0f);
            mb.rotateZ(rng.range(-38.0f, -12.0f));
            mb.translate(0.17f, 0.0f, 0.0f);
            mb.addBox(Vec3{}, {0.34f, 0.018f, 0.1f},
                      palette::jitter(def.plantColor, rng, 0.08f));
            mb.popMatrix();
        }

        if (sunflower) {
            if (growth > 0.72f) {
                // The head faces roughly south-east, as a real field does.
                mb.pushMatrix();
                mb.translate(0.0f, h, 0.0f);
                mb.rotateX(22.0f);
                mb.addCylinder(Vec3{}, 0.16f, 0.16f, 0.035f, 9,
                               palette::hex("4A3A20"), true, false);
                constexpr int petals = 12;
                for (int pt = 0; pt < petals; ++pt) {
                    mb.pushMatrix();
                    mb.rotateY(float(pt) / float(petals) * 360.0f);
                    mb.translate(0.22f, 0.012f, 0.0f);
                    mb.addBox(Vec3{}, {0.17f, 0.012f, 0.06f},
                              palette::jitter(def.produceColor, rng, 0.05f));
                    mb.popMatrix();
                }
                mb.popMatrix();
            }
        } else if (growth > 0.66f) {
            // Corn cobs tucked against the stem.
            const int cobs = rng.range(1, 3);
            for (int c = 0; c < cobs; ++c) {
                mb.pushMatrix();
                mb.translate(0.0f, h * rng.range(0.45f, 0.68f), 0.0f);
                mb.rotateY(rng.range(0.0f, 360.0f));
                mb.translate(0.07f, 0.0f, 0.0f);
                mb.rotateZ(-18.0f);
                mb.addCylinder({0.0f, -0.08f, 0.0f}, 0.045f, 0.035f, 0.2f, 6,
                               palette::jitter(def.produceColor, rng, 0.05f), true, false);
                mb.popMatrix();
            }
            mb.addBox({0.0f, h + 0.08f, 0.0f}, {0.05f, 0.16f, 0.05f}, palette::hex("C2A865"));
        }
        mb.popMatrix();
    }
}

void buildOrchard(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    const int count = std::max(1, def.plantsPerTile);
    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);

        mb.pushMatrix();
        mb.translate(p);
        mb.scale(lerpf(0.3f, 1.0f, growth));
        mb.rotateY(rng.range(0.0f, 360.0f));

        const float h = def.matureHeight;
        mb.addCylinder(Vec3{}, 0.1f, 0.08f, h * 0.42f, 6,
                       palette::jitter(palette::TrunkBrown, rng, 0.06f), false);
        mb.addFacetedSphere({0.0f, h * 0.72f, 0.0f}, {0.6f, 0.5f, 0.6f}, 3, 6,
                            palette::jitter(def.plantColor, rng, 0.07f), 0.04f, &rng);

        if (growth > 0.8f)
            for (int f = 0; f < 6; ++f)
                mb.addFacetedSphere({rng.bell() * 0.45f, h * 0.72f + rng.bell() * 0.3f,
                                     rng.bell() * 0.45f},
                                    Vec3{0.06f}, 2, 4, def.produceColor);
        mb.popMatrix();
    }
}

void buildPaddy(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    // Standing water across the whole tile, sitting just above the soil.
    mb.addFlatQuad({0.0f, 0.045f, 0.0f}, 0.98f, 0.98f, Color{0.38f, 0.56f, 0.52f, 1.0f});
    if (growth <= 0.02f) return;

    const int count = def.plantsPerTile;
    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, true);
        const float h = def.matureHeight * growth * rng.range(0.85f, 1.15f);

        mb.pushMatrix();
        mb.translate(p + Vec3{0.0f, 0.04f, 0.0f});
        const int blades = rng.range(3, 6);
        for (int b = 0; b < blades; ++b) {
            mb.pushMatrix();
            mb.rotateY(float(b) / float(blades) * 360.0f + rng.range(-18.0f, 18.0f));
            mb.rotateZ(rng.range(8.0f, 26.0f));
            mb.translate(0.0f, h * 0.5f, 0.0f);
            mb.addBox(Vec3{}, {0.016f, h, 0.03f},
                      palette::jitter(def.plantColor, rng, 0.07f));
            mb.popMatrix();
        }
        if (growth > 0.75f)
            mb.addBox({0.0f, h * 0.95f, 0.0f}, {0.04f, 0.1f, 0.04f},
                      palette::jitter(def.produceColor, rng, 0.05f));
        mb.popMatrix();
    }
}

void buildTrellis(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    constexpr int rows = 3;
    const float h = def.matureHeight;

    for (int r = 0; r < rows; ++r) {
        const float z = (float(r) + 0.5f) / float(rows) - 0.5f;

        for (int postIndex = 0; postIndex < 3; ++postIndex) {
            const float x = float(postIndex) / 2.0f - 0.5f;
            mb.addBox({x, h * 0.5f, z}, {0.035f, h, 0.035f}, palette::Timber);
        }
        mb.addBox({0.0f, h * 0.92f, z}, {1.0f, 0.012f, 0.012f}, palette::MetalSteel);

        if (growth <= 0.05f) continue;

        const int clumps = std::max(2, def.plantsPerTile / rows);
        for (int c = 0; c < clumps; ++c) {
            const float x = (float(c) + 0.5f) / float(clumps) - 0.5f;
            const float ch = h * growth;
            mb.addFacetedSphere({x, ch * 0.62f, z}, {0.15f, ch * 0.42f, 0.13f}, 3, 5,
                                palette::jitter(def.plantColor, rng, 0.07f), 0.03f, &rng);

            if (growth > 0.75f) {
                const int bunches = rng.range(1, 4);
                for (int b = 0; b < bunches; ++b)
                    mb.addFacetedSphere({x + rng.bell() * 0.08f, ch * rng.range(0.4f, 0.75f),
                                         z + rng.bell() * 0.07f},
                                        {0.045f, 0.07f, 0.045f}, 2, 5,
                                        palette::jitter(def.produceColor, rng, 0.06f));
            }
        }
    }
}

void buildGrass(MeshBuilder& mb, const CropDef& def, float growth, Rng& rng) {
    if (growth <= 0.05f) return;

    const int count = def.plantsPerTile;
    for (int i = 0; i < count; ++i) {
        const Vec3 p = plantPosition(i, count, rng, false);
        const float h = def.matureHeight * growth * rng.range(0.7f, 1.3f);

        mb.pushMatrix();
        mb.translate(p);
        mb.rotateY(rng.range(0.0f, 360.0f));
        mb.rotateZ(rng.range(-14.0f, 14.0f));
        mb.addBox({0.0f, h * 0.5f, 0.0f}, {0.02f, h, 0.05f},
                  palette::jitter(def.plantColor, rng, 0.09f));
        mb.popMatrix();
    }
}

} // namespace

static bool gRow = true;
void build(MeshBuilder& mb, CropType type, int stage, int32_t seed) {
    const CropDef& def = cropdb::get(type);
    const float growth = kStageCount <= 1
                       ? 1.0f
                       : saturate(float(stage) / float(kStageCount - 1));

    // Four plantings to a square: a row of cabbages is not as wide as a car.
    if (def.form != CropForm::Orchard && gRow) {
        gRow = false;
        for (int i = 0; i < 4; ++i) { mb.pushMatrix(); mb.translate({i & 1 ? 0.25f : -0.25f, 0.0f, i & 2 ? 0.25f : -0.25f}); mb.scale(0.5f); build(mb, type, stage, seed + i * 7919); mb.popMatrix(); }
        gRow = true; return;
    }
    Rng rng(seed);
    switch (def.form) {
        case CropForm::Grain:   buildGrain(mb, def, growth, rng); break;
        case CropForm::Root:    buildRoot(mb, def, growth, rng); break;
        case CropForm::Leafy:   buildLeafy(mb, def, growth, rng); break;
        case CropForm::Vine:    buildVine(mb, def, growth, rng); break;
        case CropForm::Tall:    buildTall(mb, def, growth, rng); break;
        case CropForm::Orchard: buildOrchard(mb, def, growth, rng); break;
        case CropForm::Paddy:   buildPaddy(mb, def, growth, rng); break;
        case CropForm::Trellis: buildTrellis(mb, def, growth, rng); break;
        default:                buildGrass(mb, def, growth, rng); break;
    }
}

} // namespace cityscape::cropmesh
