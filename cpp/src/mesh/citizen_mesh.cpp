#include "mesh/citizen_mesh.h"

namespace cityscape::citizenmesh {
namespace {

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) {
    return options[size_t(rng.range(0, int(N)))];
}

Color topColorFor(CitizenRole role, Rng& rng) {
    switch (role) {
        case CitizenRole::Officer:     return palette::hex("27406B");
        case CitizenRole::Firefighter: return palette::hex("B53A2E");
        case CitizenRole::Medic:       return palette::hex("2E8C7A");
        case CitizenRole::Farmer:      return rng.chance(0.5f) ? palette::hex("6B7A3F")
                                                               : palette::hex("8C6239");
        case CitizenRole::Worker:      return rng.chance(0.5f) ? palette::hex("D4902E")
                                                               : palette::hex("4A5A6B");
        default:                       return pick(rng, palette::ClothingTops);
    }
}

// Hats and high-vis -- the only way to tell roles apart at this size.
void addRoleDetail(MeshBuilder& mb, CitizenRole role, Rng& rng,
                   const Vec3& head, float headR, float scale) {
    switch (role) {
        case CitizenRole::Farmer:
            // Wide straw hat.
            mb.addCylinder(head + Vec3{0.0f, headR * 0.7f, 0.0f}, headR * 1.9f, headR * 1.9f,
                           0.006f * scale, 8, palette::hex("C2A765"), true);
            mb.addCylinder(head + Vec3{0.0f, headR * 0.72f, 0.0f}, headR * 0.9f, headR * 0.75f,
                           headR * 0.8f, 8, palette::hex("B59A5A"), true);
            break;

        case CitizenRole::Worker:
            mb.addFacetedSphere(head + Vec3{0.0f, headR * 0.3f, 0.0f},
                                {headR * 1.15f, headR * 0.95f, headR * 1.15f}, 2, 7,
                                palette::hex("E8B23A"));
            mb.addCylinder(head + Vec3{0.0f, headR * 0.22f, 0.0f}, headR * 1.35f, headR * 1.35f,
                           0.005f * scale, 8, palette::hex("D4A02E"), true);
            mb.addBox(head + Vec3{0.0f, -headR * 2.2f, 0.0f},
                      {headR * 2.4f, headR * 0.5f, headR * 1.3f}, palette::hex("D8E84A"));
            break;

        case CitizenRole::Officer:
            mb.addCylinder(head + Vec3{0.0f, headR * 0.6f, 0.0f}, headR * 1.2f, headR * 1.05f,
                           headR * 0.5f, 8, palette::hex("1E3052"), true);
            mb.addCylinder(head + Vec3{0.0f, headR * 0.58f, 0.0f}, headR * 1.5f, headR * 1.5f,
                           0.005f * scale, 8, palette::hex("151F33"), true);
            break;

        case CitizenRole::Firefighter:
            mb.addFacetedSphere(head + Vec3{0.0f, headR * 0.34f, 0.0f},
                                {headR * 1.2f, headR * 1.0f, headR * 1.2f}, 2, 7,
                                palette::hex("E0C54A"));
            mb.addBox(head + Vec3{0.0f, headR * 0.1f, -headR * 1.2f},
                      {headR * 1.6f, 0.006f * scale, headR * 0.9f}, palette::hex("E0C54A"));
            break;

        case CitizenRole::Medic:
            mb.addBox(head + Vec3{0.0f, -headR * 2.1f, headR * 0.6f},
                      {headR * 0.9f, headR * 0.26f, 0.004f * scale}, palette::hex("F2F6F8"));
            break;

        case CitizenRole::Student:
            mb.addBox(head + Vec3{0.0f, -headR * 2.4f, -headR * 0.9f},
                      {headR * 1.5f, headR * 1.8f, headR * 0.6f},
                      palette::jitter(palette::hex("3A5A9E"), rng, 0.1f));
            break;

        case CitizenRole::Shopper:
            mb.addBox(head + Vec3{headR * 1.5f, -headR * 2.9f, 0.0f},
                      {headR * 0.7f, headR * 0.9f, headR * 0.45f},
                      palette::jitter(palette::hex("D8D2C2"), rng, 0.08f));
            break;

        default:
            break;
    }
}

} // namespace

void build(MeshBuilder& mb, CitizenRole role, int32_t seed) {
    Rng rng(seed);

    const bool child = role == CitizenRole::Child ||
                       (role == CitizenRole::Student && rng.chance(0.4f));
    const float height = child ? kChildHeight : kAdultHeight;
    const float scale  = height / kAdultHeight;

    const Color skin = pick(rng, palette::SkinTones);
    const Color hair = pick(rng, palette::HairTones);
    const Color top  = topColorFor(role, rng);
    const Color legsColor = pick(rng, palette::ClothingLegs);

    const float legH     = 0.13f  * scale;
    const float bodyH    = 0.13f  * scale;
    const float headR    = 0.042f * scale;
    const float shoulder = 0.055f * scale;

    mb.addBox({-0.022f * scale, legH * 0.5f, 0.0f},
              {0.034f * scale, legH, 0.034f * scale}, legsColor);
    mb.addBox({ 0.022f * scale, legH * 0.5f, 0.0f},
              {0.034f * scale, legH, 0.034f * scale}, legsColor);

    // Torso, slightly tapered by stacking two boxes.
    mb.addBox({0.0f, legH + bodyH * 0.45f, 0.0f},
              {shoulder * 1.5f, bodyH * 0.9f, 0.046f * scale}, top);
    mb.addBox({0.0f, legH + bodyH * 0.92f, 0.0f},
              {shoulder * 1.7f, bodyH * 0.22f, 0.05f * scale}, palette::shade(top, 0.06f));

    const float armY = legH + bodyH * 0.55f;
    mb.addBox({-shoulder, armY, 0.0f}, {0.026f * scale, bodyH * 0.8f, 0.026f * scale}, top);
    mb.addBox({ shoulder, armY, 0.0f}, {0.026f * scale, bodyH * 0.8f, 0.026f * scale}, top);
    mb.addBox({-shoulder, armY - bodyH * 0.45f, 0.0f}, Vec3{0.028f * scale}, skin);
    mb.addBox({ shoulder, armY - bodyH * 0.45f, 0.0f}, Vec3{0.028f * scale}, skin);

    const float headY = legH + bodyH + headR;
    mb.addFacetedSphere({0.0f, headY, 0.0f}, Vec3{headR}, 3, 6, skin);
    // Hair cap, swept slightly back.
    mb.addFacetedSphere({0.0f, headY + headR * 0.26f, -headR * 0.12f},
                        {headR * 1.04f, headR * 0.78f, headR * 1.04f}, 2, 6, hair);

    addRoleDetail(mb, role, rng, {0.0f, headY, 0.0f}, headR, scale);
}

} // namespace cityscape::citizenmesh
