#include "mesh/vehicle_mesh.h"

#include <algorithm>

namespace cityscape::vehiclemesh {
namespace {

// Alpha below 1 marks an emissive surface, which the shader lifts after dark.
// Only genuine light sources use it: headlamps, tail lamps and beacons.
Color lamp(const Color& c) { return c.withAlpha(0.0f); }

const Color kGlass = palette::hex("2E3A44");
const Color kTyre  = palette::hex("1E1E22");
const Color kHub   = palette::hex("9A9AA2");

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) {
    return options[size_t(rng.range(0, int(N)))];
}

// Four wheels at the corners of a given wheelbase.
void wheels(MeshBuilder& mb, float halfWidth, float frontZ, float rearZ, float radius) {
    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -1.0f : 1.0f) * halfWidth;
        const float z = (i % 2 == 0 ? rearZ : frontZ);

        mb.pushMatrix();
        mb.translate({x, radius, z});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.035f, 0.0f}, radius, radius, 0.07f, 8, kTyre, true, true, kHub);
        mb.popMatrix();
    }
}

void beacon(MeshBuilder& mb, const Vec3& at, const Color& color) {
    mb.addBox(at, {0.26f, 0.055f, 0.1f}, lamp(color));
}

void car(MeshBuilder& mb, Rng& rng, const Color& body,
         bool withBeacon, const Color& beaconColor, bool taxiSign = false) {
    const float length = rng.range(0.82f, 0.95f);
    const float width  = rng.range(0.38f, 0.44f);

    mb.addGroundedBox({0.0f, 0.09f, 0.0f}, {width, 0.17f, length}, body);
    // Cabin, set back and narrower.
    mb.addGroundedBox({0.0f, 0.26f, -0.03f},
                      {width * 0.88f, 0.15f, length * 0.52f}, body, palette::shade(body, 0.08f));

    mb.pushMatrix();
    mb.translate({0.0f, 0.33f, length * 0.2f});
    mb.pushSurface(surfaces::Glass);
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.8f, 0.13f, kGlass);
    mb.popSurface();
    mb.popSurface();
    mb.popMatrix();
    mb.pushMatrix();
    mb.translate({0.0f, 0.33f, -length * 0.27f});
    mb.rotateY(180.0f);
    mb.pushSurface(surfaces::Glass);
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.8f, 0.13f, kGlass);
    mb.popSurface();
    mb.popSurface();
    mb.popMatrix();

    const Color head = lamp(palette::hex("F2EDD0"));
    const Color tail = lamp(palette::hex("C23B3B"));
    mb.addBox({ width * 0.3f, 0.14f,  length * 0.5f}, {0.1f, 0.05f, 0.02f}, head);
    mb.addBox({-width * 0.3f, 0.14f,  length * 0.5f}, {0.1f, 0.05f, 0.02f}, head);
    mb.addBox({ width * 0.3f, 0.14f, -length * 0.5f}, {0.1f, 0.05f, 0.02f}, tail);
    mb.addBox({-width * 0.3f, 0.14f, -length * 0.5f}, {0.1f, 0.05f, 0.02f}, tail);

    wheels(mb, width * 0.5f, length * 0.3f, -length * 0.3f, 0.085f);

    if (withBeacon) beacon(mb, {0.0f, 0.42f, -0.03f}, beaconColor);
    if (taxiSign)
        mb.addBox({0.0f, 0.42f, -0.03f}, {0.18f, 0.07f, 0.08f}, lamp(palette::hex("E8C23A")));
}

void van(MeshBuilder& mb, Rng& rng, const Color& body, bool ambulance = false) {
    const float length = rng.range(1.0f, 1.15f);
    constexpr float width = 0.44f;

    mb.addGroundedBox({0.0f, 0.0f, -length * 0.1f},  {width, 0.42f, length * 0.78f}, body);
    mb.addGroundedBox({0.0f, 0.0f,  length * 0.36f}, {width * 0.96f, 0.3f, length * 0.26f}, body);

    mb.pushMatrix();
    mb.translate({0.0f, 0.23f, length * 0.49f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.8f, 0.14f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.09f);

    if (ambulance) {
        beacon(mb, {0.0f, 0.44f, length * 0.3f}, palette::hex("3A6FD4"));
        mb.pushMatrix();
        mb.translate({width * 0.5f + 0.004f, 0.24f, 0.0f});
        mb.rotateY(90.0f);
        mb.addPanel(Vec3{}, 0.3f, 0.09f, palette::hex("D43A33"));
        mb.addPanel({0.0f, 0.0f, 0.002f}, 0.09f, 0.3f, palette::hex("D43A33"));
        mb.popMatrix();
    }
}

void pickup(MeshBuilder& mb, Rng& rng) {
    const Color body = pick(rng, palette::CarBodies);
    constexpr float length = 1.0f, width = 0.44f;

    mb.addGroundedBox({0.0f, 0.1f, 0.0f}, {width, 0.18f, length}, body);
    mb.addGroundedBox({0.0f, 0.28f, length * 0.16f},
                      {width * 0.9f, 0.19f, length * 0.4f}, body);
    // Open bed with side walls.
    mb.addBox({ width * 0.46f, 0.33f, -length * 0.22f}, {0.04f, 0.14f, length * 0.48f}, body);
    mb.addBox({-width * 0.46f, 0.33f, -length * 0.22f}, {0.04f, 0.14f, length * 0.48f}, body);
    mb.addBox({0.0f, 0.33f, -length * 0.47f}, {width, 0.14f, 0.04f}, body);

    mb.pushMatrix();
    mb.translate({0.0f, 0.36f, length * 0.36f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.78f, 0.13f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.1f);
}

void bus(MeshBuilder& mb, Rng& rng, const Color& body) {
    (void)rng;
    constexpr float length = 2.1f, width = 0.5f;

    mb.addGroundedBox({0.0f, 0.12f, 0.0f}, {width, 0.62f, length}, body);
    mb.addBox({0.0f, 0.76f, 0.0f}, {width * 1.01f, 0.06f, length * 1.01f},
              palette::shade(body, 0.2f));

    constexpr int windows = 7;
    for (int i = 0; i < windows; ++i) {
        const float z = -length * 0.4f + length * 0.8f * float(i) / float(windows - 1);
        mb.pushMatrix();
        mb.translate({width * 0.5f + 0.004f, 0.52f, z});
        mb.rotateY(90.0f);
        mb.pushSurface(surfaces::Glass);
        mb.addPanel(Vec3{}, length * 0.09f, 0.22f, kGlass);
        mb.popSurface();
        mb.popMatrix();
        mb.pushMatrix();
        mb.translate({-width * 0.5f - 0.004f, 0.52f, z});
        mb.rotateY(270.0f);
        mb.pushSurface(surfaces::Glass);
        mb.addPanel(Vec3{}, length * 0.09f, 0.22f, kGlass);
        mb.popSurface();
        mb.popMatrix();
    }

    mb.pushMatrix();
    mb.translate({0.0f, 0.52f, length * 0.5f + 0.004f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.86f, 0.26f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    wheels(mb, width * 0.5f, length * 0.34f, -length * 0.3f, 0.11f);
}

void truck(MeshBuilder& mb, Rng& rng, const Color* cabColor = nullptr, bool fireEngine = false) {
    const Color cab = cabColor ? *cabColor : pick(rng, palette::CarBodies);
    constexpr float width = 0.5f;

    // Cab over the front axle.
    mb.addGroundedBox({0.0f, 0.14f, 0.7f}, {width, 0.56f, 0.6f}, cab);
    mb.pushMatrix();
    mb.translate({0.0f, 0.54f, 1.0f});
    mb.pushSurface(surfaces::Glass);
    mb.addPanel(Vec3{}, width * 0.84f, 0.2f, kGlass);
    mb.popSurface();
    mb.popMatrix();

    if (fireEngine) {
        // Appliance body with lockers and a ladder on top.
        mb.addGroundedBox({0.0f, 0.14f, -0.35f}, {width, 0.44f, 1.5f}, cab);
        for (int i = 0; i < 3; ++i) {
            const float z = -0.9f + float(i) * 0.55f;
            mb.pushMatrix();
            mb.translate({width * 0.5f + 0.004f, 0.34f, z});
            mb.rotateY(90.0f);
            mb.addPanel(Vec3{}, 0.4f, 0.26f, palette::shade(cab, 0.28f));
            mb.popMatrix();
        }
        mb.addBox({ 0.0f,  0.62f, -0.35f}, {0.14f, 0.05f, 1.5f}, palette::MetalSteel);
        mb.addBox({ 0.12f, 0.62f, -0.35f}, {0.03f, 0.06f, 1.5f}, palette::MetalSteel);
        mb.addBox({-0.12f, 0.62f, -0.35f}, {0.03f, 0.06f, 1.5f}, palette::MetalSteel);
        beacon(mb, {0.0f, 0.74f, 0.7f}, palette::hex("E05A4A"));
    } else {
        // Flatbed with a container.
        mb.addBox({0.0f, 0.3f, -0.35f}, {width, 0.08f, 1.55f}, palette::hex("3A3A40"));
        const Color containers[] = {palette::hex("2F6FB5"), palette::hex("C23B3B"),
                                    palette::hex("6FA83F"), palette::hex("B5B8BE")};
        const Color container = pick(rng, containers);
        mb.addGroundedBox({0.0f, 0.34f, -0.35f}, {width * 0.98f, 0.62f, 1.5f}, container);
        for (int i = 0; i < 6; ++i) {
            const float z = -1.05f + float(i) * 0.28f;
            mb.addBox({width * 0.5f, 0.65f, z}, {0.012f, 0.6f, 0.03f},
                      palette::shade(container, 0.2f));
        }
    }

    wheels(mb, width * 0.5f,  0.78f, -0.42f, 0.12f);
    wheels(mb, width * 0.5f, -0.78f, -1.05f, 0.12f);
}

void tractor(MeshBuilder& mb, Rng& rng) {
    const Color body = rng.chance(0.5f) ? palette::hex("3A7A3A") : palette::hex("C23B3B");

    mb.addGroundedBox({0.0f, 0.22f, 0.1f},   {0.34f, 0.26f, 0.8f}, body);
    mb.addGroundedBox({0.0f, 0.48f, 0.32f},  {0.28f, 0.16f, 0.36f}, body);   // bonnet
    mb.addGroundedBox({0.0f, 0.48f, -0.18f}, {0.34f, 0.42f, 0.34f},
                      kGlass, palette::shade(body, 0.1f));                   // cab

    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -0.17f : 0.17f);
        const float z = (i % 2 == 0 ? -0.35f : -0.01f);
        mb.addBox({x, 0.69f, z}, {0.03f, 0.42f, 0.03f}, palette::MetalSteel);
    }
    mb.addBox({0.0f, 0.92f, -0.18f}, {0.38f, 0.05f, 0.38f}, body);
    mb.addCylinder({0.13f, 0.56f, 0.44f}, 0.025f, 0.025f, 0.42f, 6,
                   palette::hex("3A3A3A"), true);                            // exhaust

    // Big rear wheels and small fronts -- the whole silhouette of a tractor.
    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * 0.24f;
        mb.pushMatrix();
        mb.translate({x, 0.22f, -0.3f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.06f, 0.0f}, 0.22f, 0.22f, 0.12f, 9, kTyre,
                       true, true, palette::hex("C2B048"));
        mb.popMatrix();

        mb.pushMatrix();
        mb.translate({x * 0.78f, 0.12f, 0.45f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.04f, 0.0f}, 0.12f, 0.12f, 0.08f, 8, kTyre,
                       true, true, palette::hex("C2B048"));
        mb.popMatrix();
    }
}

void harvester(MeshBuilder& mb, Rng& rng) {
    (void)rng;
    const Color body = palette::hex("C2A02E");

    mb.addGroundedBox({0.0f, 0.3f, -0.1f},  {0.6f, 0.5f, 1.2f}, body);
    mb.addGroundedBox({0.0f, 0.8f, 0.25f},  {0.44f, 0.4f, 0.4f},
                      kGlass, palette::shade(body, 0.1f));

    // Cutting header out front, with reel and teeth.
    mb.addBox({0.0f, 0.22f, 0.86f}, {1.3f, 0.2f, 0.3f}, palette::shade(body, 0.12f));
    mb.pushMatrix();
    mb.translate({0.0f, 0.38f, 0.92f});
    mb.rotateZ(90.0f);
    mb.addCylinder({0.0f, -0.6f, 0.0f}, 0.11f, 0.11f, 1.2f, 7, palette::MetalSteel, false);
    mb.popMatrix();
    for (int i = 0; i < 13; ++i)
        mb.addBox({-0.6f + float(i) * 0.1f, 0.14f, 1.0f}, {0.02f, 0.03f, 0.1f},
                  palette::MetalSteel);

    // Unloading auger.
    mb.pushMatrix();
    mb.translate({-0.3f, 0.78f, -0.3f});
    mb.rotateY(-28.0f);
    mb.addCylinder(Vec3{}, 0.07f, 0.07f, 0.9f, 6, palette::MetalSteel, true);
    mb.popMatrix();

    for (int i = 0; i < 2; ++i) {
        const float x = (i == 0 ? -1.0f : 1.0f) * 0.32f;
        mb.pushMatrix();
        mb.translate({x, 0.24f, 0.3f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.08f, 0.0f}, 0.24f, 0.24f, 0.16f, 9, kTyre, true, true, kHub);
        mb.popMatrix();
        mb.pushMatrix();
        mb.translate({x * 0.72f, 0.13f, -0.62f});
        mb.rotateZ(90.0f);
        mb.addCylinder({0.0f, -0.05f, 0.0f}, 0.13f, 0.13f, 0.1f, 8, kTyre, true, true, kHub);
        mb.popMatrix();
    }
}

} // namespace

// How much smaller traffic is drawn than it is modelled.
constexpr float kVehicleScale = 0.68f;

void build(MeshBuilder& mb, VehicleKind kind, int32_t seed) {
    Rng rng(seed);
    // Vehicles are modelled at something close to a tile long because that is
    // the easy scale to draw them at, but a car that nearly fills its lane
    // reads as squashed and leaves no road showing. Everything is built at
    // full size and then stood down to the scale traffic actually looks right
    // at against buildings and a kerb.
    mb.pushMatrix();
    mb.scale(kVehicleScale);
    // Car bodywork is clear-coated: smoother than a wall, and it catches a
    // highlight, which is most of what makes traffic read as traffic.
    mb.pushSurface(surfaces::Paint);
    switch (kind) {
        case VehicleKind::Van:       van(mb, rng, palette::jitter(palette::hex("E0E0E0"), rng, 0.1f)); break;
        case VehicleKind::Pickup:    pickup(mb, rng); break;
        case VehicleKind::Bus:       bus(mb, rng, palette::hex("E0A046")); break;
        case VehicleKind::Truck:     truck(mb, rng); break;
        case VehicleKind::Tractor:   tractor(mb, rng); break;
        case VehicleKind::Harvester: harvester(mb, rng); break;
        case VehicleKind::PoliceCar: car(mb, rng, palette::hex("223A6B"), true, palette::hex("3A6FD4")); break;
        case VehicleKind::FireEngine: {
            const Color red = palette::hex("C23B3B");
            truck(mb, rng, &red, true);
            break;
        }
        case VehicleKind::Ambulance: van(mb, rng, palette::hex("F0F4F6"), true); break;
        case VehicleKind::Taxi:      car(mb, rng, palette::hex("E8C23A"), false, Color{}, true); break;
        default:                     car(mb, rng, pick(rng, palette::CarBodies), false, Color{}); break;
    }
    mb.popSurface();
    mb.popMatrix();
}

float length(VehicleKind kind) {
    // Scaled with the mesh, because this is what spacing and queueing use.
    return rawLength(kind) * kVehicleScale;
}

float rawLength(VehicleKind kind) {
    switch (kind) {
        case VehicleKind::Bus:        return 2.1f;
        case VehicleKind::Truck:
        case VehicleKind::FireEngine: return 2.4f;
        case VehicleKind::Harvester:  return 1.9f;
        case VehicleKind::Van:
        case VehicleKind::Ambulance:  return 1.1f;
        case VehicleKind::Pickup:     return 1.0f;
        case VehicleKind::Tractor:    return 1.2f;
        default:                      return 0.9f;
    }
}

} // namespace cityscape::vehiclemesh
