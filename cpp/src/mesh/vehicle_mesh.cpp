#include "mesh/lettering.h"
#include "world/region.h"
#include "math/scale.h"
#include "mesh/vehicle_mesh.h"
#include "mesh/bodywork.h"
#include "mesh/citizen_mesh.h"

#include <algorithm>
#include <cmath>
#include <vector>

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
// How finely curves are cut: 1 for traffic seen close to, 0 for parked cars.
int gDetail = 1;
// What moves it, and whether it is the fast one of its kind.
bool gElectric = false, gSport = false;

// Which corners belong to a wheel, so that it can turn.
std::vector<vehiclemesh::Wheel> gWheels;
void turns(const MeshBuilder& mb, size_t from, bool front) {
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi = lo * -1.0f; const auto& v = mb.vertices(); for (size_t i = from; i < v.size(); ++i) { const Vec3& p = v[i].position; lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    gWheels.push_back({uint32_t(from), uint32_t(v.size()), front, (lo + hi) * 0.5f, (hi.y - lo.y) * 0.5f});
}

// --- on the road today, in metres -------------------------------------------

using bodywork::Body; using bodywork::Line; using bodywork::Shape; using At = Body::At;
constexpr float kRawMetre = 1.0f / (8.6f * 0.68f * scale::kStreet);

// Bumper to bumper.
float metres(VehicleKind k) {
    switch (k) {
        case VehicleKind::Hatchback: return 4.15f;
        case VehicleKind::Estate: case VehicleKind::PoliceCar: return 4.75f;
        case VehicleKind::Suv: return 4.65f;
        case VehicleKind::Sports: return 4.45f;
        case VehicleKind::Pickup: return 5.35f;
        case VehicleKind::Van: return 5.5f;
        case VehicleKind::Ambulance: return 6.4f;
        case VehicleKind::Motorbike: return 2.15f;
        case VehicleKind::Bus: return 11.0f;
        case VehicleKind::SchoolBus: return 10.4f;
        case VehicleKind::FireEngine: return 8.2f;
        case VehicleKind::BoxTruck: return 7.8f;
        case VehicleKind::Truck: case VehicleKind::Tipper: case VehicleKind::Tanker: case VehicleKind::Refuse: return 8.8f;
        case VehicleKind::TractorUnit: return 6.0f;
        case VehicleKind::TrailerContainer: case VehicleKind::TrailerTanker: case VehicleKind::TrailerCurtain: case VehicleKind::TrailerTimber: return 11.6f;
        case VehicleKind::Tractor: return 4.7f;
        case VehicleKind::Harvester: return 8.4f;
        default: return 4.7f;
    }
}

const Color kPaints[] = {palette::hex("E9EBEC"), palette::hex("E4E6E8"), palette::hex("15171A"), palette::hex("1B1D21"), palette::hex("5B6168"), palette::hex("8D9298"), palette::hex("A9ADB1"), palette::hex("A9ADB1"),
                         palette::hex("1D3A66"), palette::hex("2A5C99"), palette::hex("8E1C20"), palette::hex("B3272A"), palette::hex("243D31"), palette::hex("5A4A3C"), palette::hex("C7BFAE"), palette::hex("2F6E78")};
const Color kBlack = palette::hex("0E0F11"), kTrim = palette::hex("1A1C1F"), kSteel = palette::hex("B9BDC2"), kRim = palette::hex("A6AAB0"), kPane = palette::hex("1B242C");
Color white(float a = 1) { return a < 1 ? palette::hex("F7F5EC").withAlpha(0.0f) : palette::hex("F2F3F2"); }

void box(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& c) { mb.addBox(at, size, c); }
void both(MeshBuilder& mb, const Vec3& at, const Vec3& size, const Color& c) { for (float e : {-1.0f, 1.0f}) mb.addBox({e * at.x, at.y, at.z}, size, c); }
void ball(MeshBuilder& mb, const Vec3& at, const Vec3& r, const Color& c) { mb.addFacetedSphere(at, r, gDetail ? 7 : 4, gDetail ? 12 : 7, c); }

int gSpokes = 5;                     // on an alloy wheel: five pairs, or this many plain
enum class Rim { Alloy, Steel, Lorry, Farm };
// One wheel, its outer face at x. A tyre with rounded shoulders, a dish, and spokes or holes.
void wheel(MeshBuilder& mb, float x, float z, float r, float wide, bool front, Rim rim, bool turnsRound = true, const Color& paint = kRim) {
    const bool left = x < 0.0f; const float e = left ? -1.0f : 1.0f; const int sides = gDetail ? (r > 0.6f ? 32 : 28) : 16; const Vec3 hub{x - e * wide * 0.5f, r, z}; const size_t from = mb.vertices().size(); const float h = wide * 0.5f, dish = r * (rim == Rim::Alloy ? 0.755f : rim == Rim::Farm ? 0.56f : 0.60f);
    mb.pushSurface(surfaces::Rubber);
    if (!gDetail) bodywork::spin(mb, hub, {{h * 0.90f, dish}, {h, r * 0.86f}, {h * 0.72f, r}, {-h * 0.72f, r}, {-h, r * 0.80f}}, sides, kTyre, left);
    else bodywork::spin(mb, hub, {{h * 0.90f, dish}, {h, r * 0.80f}, {h * 0.97f, r * 0.93f}, {h * 0.80f, r * 0.99f}, {h * 0.4f, r}, {-h * 0.4f, r}, {-h * 0.80f, r * 0.99f}, {-h, r * 0.90f}, {-h * 0.9f, dish}, {-h * 0.8f, 0.0f}}, sides, kTyre, left);
    mb.popSurface(); mb.pushSurface(rim == Rim::Farm ? surfaces::Paint : surfaces::Chrome);
    const Color metal = paint, deep = palette::hex("2B2D31");
    if (gDetail) bodywork::spin(mb, hub, {{h * 0.80f, dish * 0.86f}, {h * 0.94f, dish * 0.93f}, {h * 0.90f, dish * 1.01f}}, sides, metal, left); else bodywork::spin(mb, hub, {{h * 0.86f, dish * 0.86f}, {h * 0.92f, dish * 1.01f}}, sides, metal, left);
    if (rim == Rim::Alloy && gElectric) {
        // A smooth cover with slots round its edge, to slip through the air.
        bodywork::spin(mb, hub, {{h * 0.98f, 0.0f}, {h * 0.97f, dish * 0.40f}, {h * 0.90f, dish * 0.93f}}, sides, palette::shade(metal, 0.20f), left); mb.pushSurface(surfaces::Matt);
        for (int i = 0; i < (gDetail ? 10 : 5); ++i) { const float n = gDetail ? 10.0f : 5.0f, a = float(i) * kTwoPi / n, b = a + 0.20f * 10.0f / n * 0.8f; const auto at = [&](float t, float q) { return Vec3{hub.x + e * (h * lerpf(0.975f, 0.915f, q) + 0.004f), hub.y + std::sin(t) * dish * q, hub.z + std::cos(t) * dish * q}; }; const Vec3 p = at(a, 0.50f), s = at(b + 0.12f, 0.88f), t = at(a + 0.12f, 0.88f), u = at(b, 0.50f); if (left) mb.addQuad(p, u, s, t, deep); else mb.addQuad(t, s, u, p, deep); }
        mb.popSurface(); bodywork::spin(mb, hub, {{h * 1.01f, 0.0f}, {h * 1.00f, dish * 0.13f}}, 10, metal, left);
    } else if (rim == Rim::Alloy && !gDetail) {
        // From across the street: a dark dish and five spokes.
        mb.pushSurface(surfaces::Metal); bodywork::spin(mb, hub, {{h * 0.45f, 0.0f}, {h * 0.70f, dish * 0.92f}}, sides, deep, left); mb.popSurface();
        for (int i = 0; i < gSpokes; ++i) { const float a = float(i) * kTwoPi / float(gSpokes); const Vec3 in{hub.x + e * h * 0.86f, hub.y, hub.z}, out = in + Vec3{0, std::sin(a), std::cos(a)} * (dish * 0.92f), side = Vec3{0, std::cos(a), -std::sin(a)} * (r * 0.375f / float(gSpokes)); if (left) mb.addQuad(in + side, out + side, out - side, in - side, metal); else mb.addQuad(in - side, out - side, out + side, in + side, metal); }
    } else if (rim == Rim::Alloy) {
        mb.pushSurface(surfaces::Metal); bodywork::spin(mb, hub, {{h * 0.28f, 0.0f}, {h * 0.28f, dish * 0.60f}, {h * 0.20f, dish * 0.9f}, {h * 0.86f, dish * 0.90f}}, sides, deep, left);
        bodywork::spin(mb, hub, {{h * 0.42f, 0.0f}, {h * 0.42f, dish * 0.66f}, {h * 0.30f, dish * 0.68f}}, sides, palette::hex("6E7277"), left); mb.popSurface();
        const int n = gSpokes; for (int i = 0; i < n; ++i) for (float w : {-0.13f, 0.13f}) {
            if (n > 5 && w > 0) continue;
            const float a = float(i) * kTwoPi / float(n) + w, b = float(i) * kTwoPi / float(n) + (n > 5 ? 0.0f : w * 1.6f), half = r * (n > 5 ? 0.80f / float(n) : 0.074f); const Vec3 in{hub.x + e * h * 0.78f, hub.y + std::sin(a) * dish * 0.16f, hub.z + std::cos(a) * dish * 0.16f}, out{hub.x + e * h * 0.88f, hub.y + std::sin(b) * dish * 0.90f, hub.z + std::cos(b) * dish * 0.90f}, side = Vec3{0, std::cos(a), -std::sin(a)} * half;
            const Vec3 back{-e * h * 0.22f, 0, 0}; const auto face = [&](const Vec3& p, const Vec3& q, const Vec3& s, const Vec3& t) { if (left) mb.addQuad(t, s, q, p, metal); else mb.addQuad(p, q, s, t, metal); };
            face(in - side, out - side, out + side, in + side); face(in + side, out + side, out + side + back, in + side + back); face(out - side, in - side, in - side + back, out - side + back);
        }
        bodywork::spin(mb, hub, {{h * 0.90f, 0.0f}, {h * 0.88f, dish * 0.19f}, {h * 0.70f, dish * 0.27f}}, gDetail ? 12 : 7, metal, left);
    } else {
        // A pressed wheel: a cone, holes round it, and a hub sticking out.
        const float in = front && rim == Rim::Lorry ? h * 0.95f : rim == Rim::Lorry ? -h * 0.1f : h * 0.45f;
        bodywork::spin(mb, hub, {{in, 0.0f}, {in, dish * 0.48f}, {in - h * 0.12f, dish * 0.62f}, {h * 0.36f, dish * 0.88f}, {h * 0.82f, dish * 0.89f}}, sides, metal, left);
        if (gDetail) { mb.pushSurface(surfaces::Matt); for (int i = 0; i < 8; ++i) { const float a = float(i) * kTwoPi / 8.0f; mb.addBox({hub.x + e * (in - h * 0.02f), hub.y + std::sin(a) * dish * 0.66f, hub.z + std::cos(a) * dish * 0.66f}, {0.02f, dish * 0.15f, dish * 0.15f}, kBlack); } mb.popSurface(); }
        bodywork::spin(mb, hub, {{in + h * 0.34f, 0.0f}, {in + h * 0.34f, dish * 0.20f}, {in, dish * 0.24f}}, gDetail ? 14 : 8, rim == Rim::Farm ? metal : kSteel, left);
    }
    mb.popSurface(); if (turnsRound) turns(mb, from, front);
}
// The dark inside of a wheel opening.
void well(MeshBuilder& mb, const Body& b, const bodywork::Arch& w, float inner) {
    mb.pushSurface(surfaces::Matt); const int n = gDetail ? 14 : 8;
    for (float e : {-1.0f, 1.0f}) for (int i = 0; i < n; ++i) {
        const float a0 = kPi * float(i) / float(n), a1 = kPi * float(i + 1) / float(n), r = w.r * 1.0f; const Vec3 p{0, w.y + std::sin(a0) * r, w.z + std::cos(a0) * r}, q{0, w.y + std::sin(a1) * r, w.z + std::cos(a1) * r};
        const float o0 = std::fabs(b.on(clampf(p.z, w.z - w.r * 0.99f, w.z + w.r * 0.99f), 1.0f).x) - 0.012f, o1 = std::fabs(b.on(clampf(q.z, w.z - w.r * 0.99f, w.z + w.r * 0.99f), 1.0f).x) - 0.012f;
        const Vec3 A{e * o0, p.y, p.z}, B{e * o1, q.y, q.z}, C{e * inner, q.y, q.z}, D{e * inner, p.y, p.z}; mb.addQuad(A, B, C, D, kBlack); mb.addQuad(D, C, B, A, kBlack);
        mb.addTriangle({e * inner, w.y - 0.2f, w.z}, e > 0 ? D : C, e > 0 ? C : D, kBlack); mb.addTriangle({e * inner, w.y - 0.2f, w.z}, e > 0 ? C : D, e > 0 ? D : C, kBlack);
    }
    mb.popSurface();
}
void plate(MeshBuilder& mb, float y, float z, bool front) {
    if (!region::uk()) {                                         // small and squarer, the same at both ends
        const float s = front ? 0.008f : -0.008f; mb.addBox({0, y, z}, {0.32f, 0.155f, 0.014f}, palette::hex("ECEDE9")); if (!gDetail) return;
        mb.addBox({0, y + 0.060f, z + s}, {0.30f, 0.020f, 0.004f}, palette::hex("2B5FA8")); for (int i = 0; i < 6; ++i) mb.addBox({-0.115f + 0.046f * float(i), y - 0.010f, z + s}, {0.028f, 0.066f, 0.004f}, palette::hex("1F3C6E")); return;
    }
    if (gElectric) mb.addBox({-0.238f * (front ? 1.0f : -1.0f), y, z + (front ? 0.006f : -0.006f)}, {0.042f, 0.108f, 0.006f}, palette::hex("1E9A4C"));
    mb.addBox({0, y, z}, {0.52f, 0.115f, 0.014f}, front ? palette::hex("EDEEE8") : palette::hex("E2C23A")); if (gDetail) for (int i = 0; i < 7; ++i) if (i != 4) mb.addBox({-0.20f + 0.066f * float(i), y, z + (front ? 0.008f : -0.008f)}, {0.038f, 0.066f, 0.004f}, kBlack); }
void mirror(MeshBuilder& mb, const Body& b, float z, float y, const Color& c, float size = 1.0f) {
    for (float e : {-1.0f, 1.0f}) { const float x = std::fabs(b.on(z, b.up(z, y)).x); mb.addBox({e * (x + 0.05f), y - 0.01f, z}, {0.14f, 0.03f, 0.05f}, kBlack); ball(mb, {e * (x + 0.13f * size), y + 0.03f, z}, {0.095f * size, 0.070f * size, 0.055f * size}, c); mb.pushSurface(surfaces::Glass); mb.addBox({e * (x + 0.13f * size), y + 0.035f, z - 0.05f * size}, {0.13f * size, 0.09f * size, 0.01f}, kPane); mb.popSurface(); }
}

// Words along both sides at height `y`, centred on `z`, each letter `h` high, `out(z)` from the middle.
template <typename Out> void sideWords(MeshBuilder& mb, const std::string& text, float z, float y, float h, const Color& c, Out out) {
    for (float e : {-1.0f, 1.0f}) lettering::write(mb, text, h, lettering::block(text, h), c, [&](float x, float up, bool front) { const float at = z - e * x; return Vec3{e * (out(at) + (front ? 0.005f : -0.005f)), y + up, at}; }, gDetail);
}
// And across the front (`e` 1) or the back (-1).
void endWords(MeshBuilder& mb, const std::string& text, float y, float z, float h, const Color& c, float e) {
    lettering::write(mb, text, h, lettering::block(text, h), c, [&](float x, float up, bool front) { return Vec3{e * x, y + up, z + e * (front ? 0.005f : -0.005f)}; }, gDetail);
}
// The six-armed star with a white middle.
void lifeStar(MeshBuilder& mb, const Vec3& at, float r, bool side) {
    const Color blue = palette::hex("1F57B0"); for (int i = 0; i < 3; ++i) { mb.pushMatrix(); mb.translate(at); if (side) mb.rotateX(60.0f * float(i)); else mb.rotateZ(60.0f * float(i)); mb.addBox({}, side ? Vec3{0.012f, r * 2.0f, r * 0.58f} : Vec3{r * 0.58f, r * 2.0f, 0.012f}, blue); mb.popMatrix(); }
    mb.addBox(at, side ? Vec3{0.018f, r * 1.1f, r * 0.12f} : Vec3{r * 0.12f, r * 1.1f, 0.018f}, white());
}

// Who runs the vans and lorries. Nobody real.
struct Firm { const char* name; Color ink; };
const Firm& firm(Rng& rng) { static const Firm all[] = {{"NORTHWAY", palette::hex("1F4E8C")}, {"HARLOW FREIGHT", palette::hex("A8272B")}, {"GREENFIELD FOODS", palette::hex("2E7A3E")}, {"BLUE ANCHOR", palette::hex("16416E")}, {"PARCELJET", palette::hex("D2691E")}, {"OAKMOOR", palette::hex("4A3B2A")}, {"LUMLEY AND SONS", palette::hex("7A2C86")}, {"COLDCHAIN", palette::hex("1E7FA8")}}; return all[size_t(rng.range(0, 8))]; }

enum class Style { Saloon, Hatch, Estate, Suv, Sports };

// The makes sold here. All made up, each with a face of its own.
enum class Grille { Bars, Mesh, None, Upright, Slot }; enum class Lamps { Swept, Round, Stacked, Bar, Hook }; enum class Tail { Cluster, Across, Rounds, Upright, Hook };
struct Make { const char* name; Color accent; Grille grille; Lamps lamps; Tail tail; int spokes; float longer, taller, nose, sweep, rounder; const char* models[5]; };      // saloon, hatchback, estate, SUV, sports
const Make kMakes[] = {
    {"HALDEN",  palette::hex("1F3F73"), Grille::Mesh,    Lamps::Hook,    Tail::Hook,    10, 0.10f,  0.00f,  0.02f,  0.00f, 0.02f, {"H4", "H1", "H4 TOURER", "HX", "HR"}},
    {"CORVANE", palette::hex("B0202A"), Grille::Bars,    Lamps::Swept,   Tail::Cluster,  5, 0.00f, -0.01f,  0.00f,  0.08f, 0.04f, {"ARIA", "PICO", "ARIA SW", "TERRA", "VELOCE"}},
    {"MARLOW",  palette::hex("1D5A3C"), Grille::Upright, Lamps::Round,   Tail::Rounds,   7, -0.12f, 0.02f,  0.04f, -0.06f, 0.06f, {"REGENT", "IMP", "SHIRE", "MOOR", "ROADSTER"}},
    {"TESSARO", palette::hex("5B2D82"), Grille::Slot,    Lamps::Stacked, Tail::Across,   6, 0.04f,  0.01f, -0.01f,  0.04f, 0.03f, {"T60", "T20", "T60 CROSS", "T80", "T-S"}},
    {"NORDVIK", palette::hex("3E6E8E"), Grille::Bars,    Lamps::Hook,    Tail::Upright,  5, 0.12f,  0.01f,  0.03f, -0.05f, 0.00f, {"N70", "N30", "N70 LONG", "N90", "N50 C"}},
    {"SAKARO",  palette::hex("C8641E"), Grille::Slot,    Lamps::Swept,   Tail::Hook,     5, -0.05f, 0.00f, -0.02f,  0.06f, 0.05f, {"HIKARI", "MICO", "HIKARI W", "RIDGE", "KAZE"}},
    {"VANTOR",  palette::hex("23262B"), Grille::Upright, Lamps::Stacked, Tail::Upright,  6, 0.18f,  0.03f,  0.06f, -0.08f, 0.00f, {"CROWN", "DART", "PLAINS", "SUMMIT", "BLAZE"}},
    {"LUMEN",   palette::hex("2FA7A0"), Grille::None,    Lamps::Bar,     Tail::Across,  10, 0.05f,  0.00f, -0.04f,  0.16f, 0.08f, {"ION", "SPARK", "ION AIR", "VOLT X", "ARC"}}};
constexpr int kMakeCount = int(sizeof(kMakes) / sizeof(kMakes[0]));
int gMake = 0;


struct Trim { bool police = false, taxi = false; };

void motorcar(MeshBuilder& mb, Rng& rng, Style kind, const Color& paint, Trim extra = {}) {
    const Make& make = kMakes[size_t(gMake)]; gSpokes = make.spokes; const bool suv = kind == Style::Suv, low = kind == Style::Sports, hatch = kind == Style::Hatch, estate = kind == Style::Estate;
    const float L = (hatch ? 4.10f : estate ? 4.72f : suv ? 4.60f : low ? 4.42f : 4.66f) + make.longer * (hatch ? 0.6f : 1.0f), F = L * 0.5f, H = (hatch ? 1.47f : estate ? 1.46f : suv ? 1.69f : low ? 1.25f : 1.44f) + make.taller, W = hatch ? 0.89f : suv ? 0.945f : low ? 0.94f : 0.91f;
    const float r = (suv ? 0.375f : low ? 0.350f : 0.335f) + (gSport && !low ? 0.014f : 0.0f), S = (suv ? 0.27f : low ? 0.15f : 0.20f) - (gSport && !low ? 0.03f : 0.0f), front = F - (hatch ? 0.80f : low ? 0.92f : 0.88f), rear = -F + (hatch ? 0.72f : low ? 0.95f : estate || suv ? 0.95f : 1.02f);
    const float hood = (suv ? 1.03f : low ? 0.80f : hatch ? 0.95f : 0.92f) + make.nose * 0.6f, belt = suv ? 1.10f : low ? 0.86f : hatch ? 0.97f : 0.95f, tail = suv ? 1.10f : low ? 0.93f : hatch ? 1.0f : estate ? 0.98f : 1.05f;
    // Where the screens meet the roof and the bodywork.
    const float w0 = F - (hatch ? 1.00f : low ? 1.52f : suv ? 1.20f : 1.27f) + make.sweep * 0.9f, w1 = w0 - (suv ? 0.74f : low ? 0.86f : 0.88f) - make.sweep, b0 = hatch ? -F + 0.10f : estate ? -F + 0.12f : suv ? -F + 0.10f : low ? -F + 0.42f : -F + 0.70f, b1 = hatch ? b0 + 0.42f : estate ? b0 + 0.44f : suv ? b0 + 0.38f + make.sweep : low ? b0 + 1.25f : b0 + 1.00f + make.sweep, mid = (w1 + b1) * 0.5f;
    const bool notch = kind == Style::Saloon || low;
    Shape s; s.drop = (suv ? 0.12f : 0.115f) + make.rounder * 0.5f;
    if (notch) s.top = Line{{-F, tail - 0.17f}, {-F + 0.05f, tail - 0.05f}, {-F + 0.18f, tail - 0.005f}, {b0, tail + 0.005f}, {b0 + 0.16f, tail + 0.085f}, {b1, H - 0.05f}, {lerpf(b1, mid, 0.6f), H - 0.005f}, {mid, H}, {w1, H - 0.045f}, {w0 - 0.16f, hood + 0.115f}, {w0 + 0.03f, hood + 0.03f}, {F - 0.65f, hood - 0.055f}, {F - 0.28f, hood - 0.15f}, {F - 0.10f, hood - 0.24f}, {F - 0.03f, hood - 0.31f}, {F, hood - 0.38f}};
    else s.top = Line{{-F, tail - 0.18f}, {-F + 0.045f, tail - 0.02f}, {b0 + 0.02f, tail + 0.06f}, {b1, H - 0.055f}, {lerpf(b1, mid, 0.5f), H - 0.012f}, {mid, H}, {w1, H - 0.045f}, {w0 - 0.16f, hood + 0.125f}, {w0 + 0.03f, hood + 0.03f}, {F - 0.60f, hood - 0.055f}, {F - 0.28f, hood - 0.145f}, {F - 0.10f, hood - 0.235f}, {F - 0.03f, hood - 0.31f}, {F, hood - 0.38f}};
    s.belt = Line{{-F, tail - 0.27f}, {-F + 0.06f, tail - 0.13f}, {-F + 0.30f, tail - 0.055f}, {rear, belt + 0.02f}, {mid, belt}, {w0, belt - 0.045f}, {F - 0.62f, hood - 0.10f}, {F - 0.25f, hood - 0.185f}, {F - 0.08f, hood - 0.275f}, {F, hood - 0.40f}};
    const float q = make.rounder; s.half = Line{{-F, W * (0.58f - q)}, {-F + 0.035f, W * (0.73f - q * 0.6f)}, {-F + 0.12f, W * 0.855f}, {-F + 0.32f, W * 0.945f}, {rear, W * (low ? 1.025f : 1.005f)}, {mid, W * 0.975f}, {front, W * 1.005f}, {F - 0.50f, W * 0.945f}, {F - 0.24f, W * 0.845f}, {F - 0.10f, W * (0.725f - q * 0.4f)}, {F - 0.03f, W * (0.58f - q * 0.7f)}, {F, W * (0.42f - q)}};
    s.sill = Line{{-F, S + 0.19f}, {-F + 0.10f, S + 0.09f}, {-F + 0.45f, S}, {F - 0.45f, S}, {F - 0.10f, S + 0.01f}, {F, S + 0.06f}};
    s.rail = Line{{-F, 0.80f}, {b0, notch ? 0.84f : 0.82f}, {b1, 0.715f}, {mid, 0.70f}, {w1, 0.72f}, {w0, 0.86f}, {F - 0.5f, 0.80f}, {F, 0.70f}};
    s.arches = {{front, r + 0.01f, r + 0.055f}, {rear, r + 0.01f, r + 0.055f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mb.popSurface();
    for (const auto& w : s.arches) well(mb, b, w, W * 0.48f);
    mb.pushSurface(surfaces::Matt); mb.addFlatQuad({0, S + 0.05f, 0}, W * 1.3f, L * 0.86f, kBlack); mb.addQuad({-W * 0.8f, S + 0.045f, -F * 0.86f}, {W * 0.8f, S + 0.045f, -F * 0.86f}, {W * 0.8f, S + 0.045f, F * 0.86f}, {-W * 0.8f, S + 0.045f, F * 0.86f}, kBlack); mb.popSurface();
    // Glass: a dark surround, then the panes.
    const auto glassTop = [&](float z) { return s.top.at(z) - s.drop * 1.04f; }; const float low0 = 0.045f;
    const float frontLow = w0 - 0.30f, frontTop = w1 - 0.045f, rearLow = notch ? b0 + 0.36f : b0 + 0.26f, rearTop = notch ? b1 - 0.12f : b1 + 0.03f, pillar = lerpf(rearTop, frontTop, hatch ? 0.50f : estate || suv ? 0.56f : 0.47f);
    const auto sideGlass = [&](float zb0, float zt0, float zb1, float zt1, float grow, const Color& c, float out) { b.side({zb0 - grow, s.belt.at(zb0) + low0 - grow}, {zb1 + grow, s.belt.at(zb1) + low0 - grow}, {zt1 + grow, glassTop(zt1) + grow}, {zt0 - grow, glassTop(zt0) + grow}, c, out, 8); };
    mb.pushSurface(surfaces::Paint); sideGlass(rearLow, rearTop, frontLow, frontTop, 0.018f, kBlack, 0.009f); mb.popSurface();
    mb.pushSurface(surfaces::Glass);
    sideGlass(pillar + 0.035f, pillar + 0.045f, frontLow, frontTop, 0.0f, kPane, 0.018f);
    if (estate || suv) { const float q = lerpf(rearTop, pillar, 0.42f); sideGlass(q + 0.03f, q + 0.03f, pillar - 0.035f, pillar - 0.025f, 0.0f, kPane, 0.018f); sideGlass(rearLow, rearTop, q - 0.03f, q - 0.03f, 0.0f, kPane, 0.018f); }
    else if (!low) sideGlass(rearLow, rearTop, pillar - 0.035f, pillar - 0.025f, 0.0f, kPane, 0.018f);
    else sideGlass(rearLow, rearTop, pillar - 0.035f, pillar - 0.025f, 0.0f, kPane, 0.018f);
    b.over(w1 + 0.03f, w0 - 0.05f, 0.200f, 0.235f, kPane, 0.012f, 8);
    b.over(notch ? b0 + 0.13f : b0 + 0.05f, notch ? b1 - 0.06f : b1 - 0.02f, 0.215f, 0.185f, kPane, 0.012f, 8);
    if (suv || rng.chance(0.25f)) b.over(b1 + 0.30f, w1 - 0.14f, 0.15f, 0.15f, kPane, 0.010f, 4);           // a glass roof
    mb.popSurface();
    // Shut lines, handles, a bright line under the glass on some, and the black along the bottom.
    mb.pushSurface(surfaces::Paint); const Color gap = palette::shade(paint, 0.55f);
    if (gDetail) {
        const float d0 = frontLow + 0.24f, y0 = S + 0.10f, y1 = s.belt.at(mid) - 0.01f; b.seam(d0 - 0.02f, y0, d0, s.belt.at(d0) + 0.01f, gap); b.seam(pillar, y0, pillar, y1, gap); if (!low && !(hatch && rng.chance(0.4f))) b.seam(rear + r + 0.10f, S + 0.42f, rearLow + (notch ? 0.12f : estate || suv ? 0.95f : 0.30f), s.belt.at(rearLow + 0.2f) - 0.01f, gap);
        b.over(w0 + 0.05f, w0 + 0.062f, 0.40f, 0.40f, gap, 0.003f, 1); b.over(-F + 0.16f, -F + 0.17f, 0.36f, 0.36f, gap, 0.003f, 1);
        for (float z : {pillar + 0.17f, low ? 99.0f : rearLow + (estate || suv ? 0.95f : 0.34f)}) if (z < 9) { const float y = s.belt.at(z) - 0.105f, x = std::fabs(b.on(z, b.up(z, y)).x); both(mb, {x + 0.012f, y, z}, {0.028f, 0.030f, 0.19f}, rng.chance(0.3f) ? kSteel : palette::shade(paint, 0.08f)); }
        for (float e : {-0.24f, 0.18f}) { const Vec3 p = b.on(w0 - 0.02f, -0.02f - e * 0.2f, 0.02f); mb.pushMatrix(); mb.translate({e, p.y, w0 - 0.07f}); mb.rotateZ(e < 0 ? 4.0f : -2.0f); mb.addBox({-0.20f, 0.012f, 0}, {0.50f, 0.012f, 0.02f}, kBlack); mb.popMatrix(); }
    }
    b.side({rear + r + 0.10f, S - 0.01f}, {front - r - 0.10f, S - 0.01f}, {front - r - 0.09f, S + (suv ? 0.14f : 0.075f)}, {rear + r + 0.09f, S + (suv ? 0.14f : 0.075f)}, kTrim, 0.008f, 6);
    // The face: every piece laid round the curve of the nose.
    const float y0 = hood - 0.355f, nose = F, g1 = hood - 0.285f; const Color bright = make.grille == Grille::Mesh || low || gSport ? palette::hex("2A2D31") : kSteel;
    const auto piece = [&](float x0, float a0, float c0, float x1, float a1, float c1, const Color& c, float out, int n = 8) { b.face(true, x0 * W, a0, c0, x1 * W, a1, c1, c, out, n); };
    const Grille grille = gElectric ? Grille::None : gSport && make.grille != Grille::Upright ? Grille::Mesh : make.grille;
    switch (grille) {
        case Grille::Bars:    piece(0, g1 - 0.185f, g1, 0.50f, g1 - 0.150f, g1 - 0.018f, kBlack, 0.006f); for (int i = 0; i < 4; ++i) { const float y = g1 - 0.155f + 0.040f * float(i); piece(0, y, y + 0.011f, 0.485f, y - 0.002f, y + 0.007f, bright, 0.012f, 6); } piece(0, g1 - 0.004f, g1 + 0.014f, 0.52f, g1 - 0.024f, g1 - 0.008f, bright, 0.014f); break;
        case Grille::Mesh:    piece(0, S + 0.19f, g1 + 0.02f, 0.30f, S + 0.19f, g1 + 0.02f, kBlack, 0.007f, 4); piece(0.30f, S + 0.19f, g1 + 0.02f, 0.46f, S + 0.30f, g1 - 0.05f, kBlack, 0.007f, 3); if (gDetail) for (int i = 0; i < 9; ++i) { const float y = lerpf(S + 0.21f, g1, float(i) / 8.0f); piece(0, y, y + 0.006f, 0.34f, y, y + 0.006f, palette::hex("4A4E54"), 0.012f, 3); } piece(0, g1 + 0.012f, g1 + 0.028f, 0.31f, g1 + 0.012f, g1 + 0.028f, kSteel, 0.015f, 4); break;
        case Grille::Upright: piece(0, g1 - 0.20f, g1 + 0.015f, 0.44f, g1 - 0.20f, g1 + 0.010f, kBlack, 0.006f); for (int i = 0; i < 6; ++i) { const float x = 0.035f + 0.076f * float(i); piece(x, g1 - 0.19f, g1 + 0.005f, x + 0.026f, g1 - 0.19f, g1 + 0.004f, kSteel, 0.016f, 1); } piece(0, g1 + 0.006f, g1 + 0.026f, 0.46f, g1 + 0.002f, g1 + 0.020f, kSteel, 0.018f); piece(0, g1 - 0.214f, g1 - 0.198f, 0.46f, g1 - 0.212f, g1 - 0.198f, kSteel, 0.018f); break;
        case Grille::Slot:    piece(0, g1 - 0.055f, g1 - 0.002f, 0.60f, g1 - 0.050f, g1 - 0.006f, kBlack, 0.006f); piece(0, g1 - 0.034f, g1 - 0.024f, 0.58f, g1 - 0.032f, g1 - 0.024f, bright, 0.012f); break;
        default:              if (make.grille != Grille::None) piece(0, g1 - 0.150f, g1 - 0.030f, 0.50f, g1 - 0.125f, g1 - 0.030f, palette::hex("16181B"), 0.006f); piece(0, g1 - 0.022f, g1 - 0.010f, 0.60f, g1 - 0.016f, g1 - 0.004f, white(0), 0.010f); break;
    }
    piece(0, S + 0.075f, S + (grille == Grille::Mesh ? 0.17f : 0.185f), 0.62f, S + 0.085f, S + 0.165f, kBlack, 0.007f); piece(0.66f, S + 0.09f, S + 0.225f, 0.84f, S + 0.11f, S + 0.185f, kBlack, 0.007f, 4); piece(0, S + 0.030f, S + 0.060f, 0.86f, S + 0.045f, S + 0.072f, kTrim, 0.014f);
    if (gDetail) { piece(0.70f, S + 0.13f, S + 0.165f, 0.76f, S + 0.13f, S + 0.165f, white(0), 0.012f, 1); piece(0, hood - 0.200f, hood - 0.194f, 0.62f, hood - 0.225f, hood - 0.219f, gap, 0.003f); }
    plate(mb, S + 0.245f, nose + 0.018f, true);
    // And the back: valance, plate, exhausts, and the lid's edge.
    const auto rearPiece = [&](float x0, float a0, float c0, float x1, float a1, float c1, const Color& c, float out, int n = 8) { b.face(false, x0 * W, a0, c0, x1 * W, a1, c1, c, out, n); };
    rearPiece(0, S + 0.115f, S + 0.265f, 0.80f, S + 0.115f, S + 0.225f, kTrim, 0.010f); if (gDetail) { rearPiece(0, S + 0.394f, S + 0.404f, 0.97f, S + 0.396f, S + 0.406f, gap, 0.004f); rearPiece(0.52f, S + 0.40f, tail - 0.19f, 0.530f, S + 0.40f, tail - 0.19f, gap, 0.004f, 1); b.seam(F - 0.34f, S + 0.42f, F - 0.42f, y0 + 0.09f, gap); }
    plate(mb, notch ? tail - 0.385f : tail - 0.425f, -F - 0.012f, false);
    mb.pushSurface(surfaces::Chrome); if (!gElectric) for (float e : {-1.0f, 1.0f}) for (int twin = 0; twin < (gSport ? 2 : 1); ++twin) if (e > 0 || low || suv || gSport) { mb.pushMatrix(); mb.translate({e * (W * 0.54f - 0.095f * float(twin)), S + 0.12f, b.edge(W * 0.54f, S + 0.2f, false) + 0.02f}); mb.rotateX(90.0f); mb.addCylinder({}, 0.036f, 0.036f, 0.10f, 12, kSteel, true, true, kBlack); mb.popMatrix(); }
    // The badge: a shape for each make, at both ends, and its name on the lid.
    for (float e : {1.0f, -1.0f}) {
        const float y = e > 0 ? (grille == Grille::Mesh || grille == Grille::Upright ? hood - 0.232f : g1 - (grille == Grille::Slot ? -0.030f : grille == Grille::None ? -0.035f : 0.075f)) : tail - 0.205f, z = b.edge(0, y, e > 0); mb.pushMatrix(); mb.translate({0, y, z + e * 0.012f}); if (e < 0) mb.rotateY(180.0f);
        const auto disc = [&](float rr, float d, const Color& c, int sides) { mb.pushMatrix(); mb.rotateX(90.0f); mb.addCylinder({}, rr, rr, d, sides, c, true, true); mb.popMatrix(); };
        switch (gMake % 4) { case 0: disc(0.050f, 0.012f, kSteel, 20); disc(0.037f, 0.017f, make.accent, 20); break; case 1: mb.rotateZ(45.0f); mb.addBox({}, {0.072f, 0.072f, 0.016f}, kSteel); mb.addBox({0, 0, 0.004f}, {0.050f, 0.050f, 0.016f}, make.accent); break; case 2: disc(0.047f, 0.012f, make.accent, 6); disc(0.026f, 0.018f, kSteel, 6); break; default: for (float w : {-1.0f, 1.0f}) { mb.pushMatrix(); mb.translate({w * 0.036f, 0, 0}); mb.rotateZ(w * 14.0f); mb.addBox({}, {0.066f, 0.020f, 0.012f}, kSteel); mb.popMatrix(); } disc(0.024f, 0.016f, make.accent, 14); break; }
        mb.popMatrix();
    }
    if (gDetail && !extra.police) { const float y = notch ? tail - 0.285f : tail - 0.310f, z = b.edge(0.1f, y, false) - 0.008f; endWords(mb, make.name, y, z, 0.044f, kSteel, -1.0f);
        // The model on one side of the lid, and what is under it on the other.
        const auto words = [&](const std::string& t, float x, const Color& c) { const float at = b.edge(x, y + 0.05f, false) - 0.012f; lettering::write(mb, t, 0.034f, 0.30f, c, [&](float dx, float up, bool out) { return Vec3{x - dx, y + 0.05f + up, at + (out ? -0.004f : 0.004f)}; }, false); };
        words(make.models[int(kind)], 0.40f, kSteel); if (gElectric) words("ELECTRIC", -0.40f, palette::hex("2F8FD0")); else if (gSport) words("APEX", -0.40f, palette::hex("D0231F")); }
    if (gElectric) { const float z = rear + 0.05f, y = s.belt.at(z) - 0.10f; b.side({z - 0.075f, y - 0.065f}, {z + 0.075f, y - 0.065f}, {z + 0.075f, y + 0.065f}, {z - 0.075f, y + 0.065f}, gap, 0.0045f); b.side({z - 0.066f, y - 0.056f}, {z + 0.066f, y - 0.056f}, {z + 0.066f, y + 0.056f}, {z - 0.066f, y + 0.056f}, paint, 0.007f); b.side({z - 0.020f, y - 0.006f}, {z + 0.020f, y - 0.006f}, {z + 0.020f, y + 0.006f}, {z - 0.020f, y + 0.006f}, palette::hex("3CC8F0").withAlpha(0.0f), 0.010f); }
    if (gSport) {
        // Lower and wider at the bottom: a splitter, skirts, a wing or a lip, and red behind the wheels.
        piece(0, S + 0.012f, S + 0.030f, 0.88f, S + 0.030f, S + 0.048f, kBlack, 0.050f); b.side({rear + r + 0.12f, S - 0.02f}, {front - r - 0.12f, S - 0.02f}, {front - r - 0.12f, S + 0.03f}, {rear + r + 0.12f, S + 0.03f}, kBlack, 0.040f); rearPiece(0, S + 0.10f, S + 0.20f, 0.42f, S + 0.10f, S + 0.20f, kBlack, 0.030f); for (int i = 0; i < 4; ++i) mb.addBox({W * (-0.27f + 0.18f * float(i)), S + 0.13f, -F - 0.02f}, {0.012f, 0.12f, 0.07f}, kBlack);
        if (notch && !low) box(mb, {0, s.top.at(-F + 0.10f) + 0.012f, -F + 0.10f}, {W * 1.45f, 0.022f, 0.13f}, kBlack); for (float e : {-1.0f, 1.0f}) for (float z : {front, rear}) box(mb, {e * (W - 0.17f), r + r * 0.34f, z - r * 0.40f}, {0.07f, 0.20f, 0.12f}, palette::hex("C81E1E"));
    }
    mb.popSurface();
    // Headlamps, wrapped round the corners.
    const float hy = hood - 0.262f; const Color lens = palette::hex("2C3238"), amber = palette::hex("E08A1E");
    switch (make.lamps) {
        case Lamps::Swept:   mb.pushSurface(surfaces::Glass); piece(0.52f, hy - 0.085f, hy - 0.020f, 0.955f, hy - 0.020f, hy + 0.045f, lens, 0.007f, 12); mb.popSurface(); piece(0.58f, hy - 0.066f, hy - 0.030f, 0.70f, hy - 0.050f, hy - 0.012f, white(0), 0.013f, 3); piece(0.735f, hy - 0.044f, hy - 0.006f, 0.83f, hy - 0.030f, hy + 0.008f, white(0), 0.013f, 3); piece(0.53f, hy - 0.092f, hy - 0.080f, 0.90f, hy - 0.044f, hy - 0.034f, white(0), 0.013f); break;
        case Lamps::Round: {
            for (float e : {-1.0f, 1.0f}) { const float x = W * 0.70f, y = hy - 0.045f, z = b.edge(x, y, true); mb.pushSurface(surfaces::Chrome); ball(mb, {e * x, y, z - 0.030f}, {0.105f, 0.105f, 0.070f}, kSteel); mb.popSurface(); ball(mb, {e * x, y, z - 0.012f}, {0.086f, 0.086f, 0.066f}, white(0)); ball(mb, {e * W * 0.72f, hy - 0.205f, b.edge(W * 0.72f, hy - 0.205f, true) - 0.010f}, {0.042f, 0.042f, 0.026f}, amber); } break; }
        case Lamps::Stacked: mb.pushSurface(surfaces::Glass); piece(0.50f, hy - 0.130f, hy - 0.012f, 0.93f, hy - 0.100f, hy + 0.012f, lens, 0.007f, 12); mb.popSurface(); for (int k = 0; k < 2; ++k) for (int q = 0; q < 2; ++q) piece(0.55f + 0.15f * float(q), hy - 0.114f + 0.052f * float(k), hy - 0.076f + 0.052f * float(k), 0.655f + 0.15f * float(q), hy - 0.108f + 0.052f * float(k), hy - 0.070f + 0.052f * float(k), white(0), 0.013f, 2); piece(0.87f, hy - 0.088f, hy - 0.010f, 0.90f, hy - 0.086f, hy - 0.006f, amber, 0.013f, 1); break;
        case Lamps::Bar:     mb.pushSurface(surfaces::Glass); piece(0.56f, hy - 0.062f, hy - 0.022f, 0.95f, hy - 0.026f, hy + 0.012f, lens, 0.007f, 12); mb.popSurface(); piece(0.56f, hy - 0.040f, hy - 0.026f, 0.93f, hy - 0.008f, hy + 0.006f, white(0), 0.014f); piece(0.66f, hy - 0.150f, hy - 0.115f, 0.78f, hy - 0.140f, hy - 0.105f, white(0), 0.010f, 2); break;
        default:             mb.pushSurface(surfaces::Glass); piece(0.50f, hy - 0.110f, hy - 0.022f, 0.945f, hy - 0.064f, hy + 0.028f, lens, 0.007f, 12); mb.popSurface(); piece(0.52f, hy - 0.040f, hy - 0.026f, 0.90f, hy + 0.004f, hy + 0.016f, white(0), 0.013f); piece(0.52f, hy - 0.104f, hy - 0.026f, 0.545f, hy - 0.102f, hy - 0.022f, white(0), 0.013f, 1); piece(0.62f, hy - 0.092f, hy - 0.050f, 0.74f, hy - 0.080f, hy - 0.036f, white(0), 0.013f, 3); break;
    }
    // Tail lamps.
    const Color red = lamp(palette::hex("C01A17")), deepRed = palette::hex("6A0F11"); const float t1 = tail - 0.135f, t0 = tail - (notch ? 0.265f : 0.30f);
    switch (make.tail) {
        case Tail::Across:  rearPiece(0, t1 - 0.060f, t1 - 0.018f, 0.955f, t1 - 0.052f, t1 - 0.006f, deepRed, 0.007f, 14); rearPiece(0, t1 - 0.046f, t1 - 0.032f, 0.94f, t1 - 0.036f, t1 - 0.020f, red, 0.014f, 14); break;
        case Tail::Rounds:  for (float e : {-1.0f, 1.0f}) for (int k = 0; k < 2; ++k) { const float x = W * (0.80f - 0.17f * float(k)), y = (t0 + t1) * 0.5f - 0.01f, z = b.edge(x, y, false); mb.pushSurface(surfaces::Chrome); ball(mb, {e * x, y, z + 0.024f}, {0.066f, 0.066f, 0.048f}, kSteel); mb.popSurface(); ball(mb, {e * x, y, z + 0.010f}, {0.052f, 0.052f, 0.046f}, k ? deepRed : red); } break;
        case Tail::Upright: rearPiece(0.76f, t0 - 0.13f, t1, 0.95f, t0 - 0.10f, t1 + 0.010f, deepRed, 0.007f, 6); rearPiece(0.79f, t0 - 0.11f, t1 - 0.02f, 0.835f, t0 - 0.105f, t1 - 0.015f, red, 0.014f, 2); break;
        case Tail::Hook:    rearPiece(0.48f, t0 + 0.02f, t1, 0.965f, t0 + 0.05f, t1 + 0.010f, deepRed, 0.007f, 12); rearPiece(0.50f, t1 - 0.030f, t1 - 0.014f, 0.94f, t1 - 0.024f, t1 - 0.006f, red, 0.014f, 12); rearPiece(0.50f, t0 + 0.03f, t1 - 0.014f, 0.535f, t0 + 0.032f, t1 - 0.014f, red, 0.014f, 1); break;
        default:            rearPiece(0.52f, t0, t1, 0.965f, t0 + 0.055f, t1 + 0.010f, deepRed, 0.007f, 12); rearPiece(0.54f, t0 + 0.040f, t0 + 0.082f, 0.93f, t0 + 0.078f, t0 + 0.112f, red, 0.014f, 12); rearPiece(0.60f, t0 + 0.012f, t0 + 0.032f, 0.74f, t0 + 0.022f, t0 + 0.046f, palette::hex("D9D4CC"), 0.013f, 3); break;
    }
    b.over(notch ? b1 - 0.16f : b1 + 0.005f, notch ? b1 - 0.12f : b1 + 0.03f, 0.05f, 0.05f, red, 0.010f, 1);
    mb.popSurface(); mb.pushSurface(surfaces::Lacquer); mirror(mb, b, frontLow - 0.02f, s.belt.at(frontLow) + 0.055f, rng.chance(0.3f) ? kBlack : paint);
    if (low && (gSport || rng.chance(0.3f))) { const float y = s.top.at(-F + 0.22f); box(mb, {0, y + 0.13f, -F + 0.20f}, {W * 1.6f, 0.025f, 0.22f}, paint); both(mb, {W * 0.52f, y + 0.06f, -F + 0.22f}, {0.03f, 0.13f, 0.12f}, kBlack); }
    if (!notch) { const float y = s.top.at(b1); box(mb, {0, y - 0.004f, b1 - 0.02f}, {W * 0.96f, 0.022f, 0.16f}, paint); }
    mb.popSurface();
    if ((estate || suv) && !extra.police) { mb.pushSurface(surfaces::Chrome); for (float e : {-1.0f, 1.0f}) { const float x = e * W * 0.62f; box(mb, {x, H + 0.02f, mid}, {0.035f, 0.03f, (w1 - b1) * 0.86f}, kSteel); for (float z : {mid - (w1 - b1) * 0.41f, mid, mid + (w1 - b1) * 0.41f}) box(mb, {x, H - 0.012f, z}, {0.035f, 0.05f, 0.08f}, kSteel); } mb.popSurface(); }
    const Color rims = rng.chance(0.25f) ? palette::hex("33363B") : kRim; const float x = W * 0.985f - 0.02f;
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * x, front, r, 0.215f, true, Rim::Alloy, true, rims); wheel(mb, e * (x + (low ? 0.02f : 0.0f)), rear, r, low ? 0.27f : 0.215f, false, Rim::Alloy, true, rims); }
    if (extra.taxi) { mb.addBox({0, H + 0.075f, mid + 0.1f}, {0.62f, 0.13f, 0.20f}, kTrim); mb.addBox({0, H + 0.08f, mid + 0.1f}, {0.56f, 0.10f, 0.215f}, lamp(palette::hex("F6C445"))); }
    if (extra.police && !region::uk()) {
        // Black and white: white doors, the word on them, a red and blue bar, and a push bar on the nose.
        const float d0 = rearLow + 0.05f, d1 = frontLow + 0.20f, top = 0.84f, lowest = S + 0.13f; mb.pushSurface(surfaces::Paint);
        b.side({d0, lowest}, {d1, lowest}, {d1, top}, {d0, top}, white(), 0.005f, 8); b.over(b1 + 0.02f, w1 - 0.02f, 0.44f, 0.44f, white(), 0.005f, 6);
        const auto skin = [&](float z) { return std::fabs(b.on(z, b.up(z, 0.63f)).x) + 0.012f; }; sideWords(mb, "POLICE", (d0 + d1) * 0.5f, 0.655f, 0.21f, palette::hex("14171C"), skin);
        b.seam(pillar, lowest, pillar, top, palette::hex("8D9298")); for (float z : {pillar + 0.17f, rearLow + 0.34f}) both(mb, {skin(z) + 0.004f, 0.80f, z}, {0.024f, 0.030f, 0.17f}, kBlack);
        for (float e : {-0.36f, 0.36f}) mb.addBox({e, 0.52f, F + 0.09f}, {0.05f, 0.36f, 0.06f}, kBlack); for (float y : {0.42f, 0.62f}) mb.addBox({0, y, F + 0.09f}, {0.78f, 0.045f, 0.05f}, kBlack); endWords(mb, "POLICE", tail - 0.13f, -F - 0.016f, 0.09f, white(), -1.0f);
        mb.addBox({0, H + 0.035f, mid + 0.12f}, {1.16f, 0.045f, 0.24f}, kTrim); mb.addBox({-0.33f, H + 0.095f, mid + 0.12f}, {0.50f, 0.085f, 0.26f}, lamp(palette::hex("2F6BEB"))); mb.addBox({0.33f, H + 0.095f, mid + 0.12f}, {0.50f, 0.085f, 0.26f}, lamp(palette::hex("E0261E"))); mb.addBox({0, H + 0.09f, mid + 0.12f}, {0.14f, 0.075f, 0.24f}, palette::hex("E6E9EC")); mb.popSurface();
    } else if (extra.police) {
        // Squares of blue and yellow along the side, and lights across the roof.
        const Color blue = palette::hex("1546A8"), yellow = palette::hex("E8EE3A"); const float a = rear + r + 0.10f, z1 = front - r - 0.10f; const int n = 7;
        for (int i = 0; i < n; ++i) for (int k = 0; k < 2; ++k) { const float p = lerpf(a, z1, float(i) / n), q = lerpf(a, z1, float(i + 1) / n), y = 0.47f + 0.17f * float(k); b.side({p, y}, {q, y}, {q, y + 0.17f}, {p, y + 0.17f}, (i + k) % 2 ? blue : yellow, 0.006f, 2); }
        b.side({front + r + 0.09f, 0.52f}, {F - 0.12f, 0.50f}, {F - 0.60f, 0.60f}, {front + r - 0.12f, 0.66f}, blue, 0.005f, 3);
        mb.addBox({0, H + 0.035f, mid + 0.12f}, {1.20f, 0.05f, 0.24f}, kTrim); both(mb, {0.40f, H + 0.095f, mid + 0.12f}, {0.38f, 0.085f, 0.24f}, lamp(palette::hex("2F6BEB"))); mb.addBox({0, H + 0.09f, mid + 0.12f}, {0.36f, 0.075f, 0.22f}, palette::hex("E6E9EC"));
    }
}

void vanFront(MeshBuilder& mb, const Body& b, float F) {
    // Round the nose: bumper, grille, lamps running back over the wings, and a badge.
    const float nose = F; b.face(true, 0, 0.32f, 0.56f, 0.93f, 0.34f, 0.60f, kTrim, 0.022f, 10); b.face(true, 0, 0.40f, 0.485f, 0.52f, 0.41f, 0.475f, kBlack, 0.030f); b.face(true, 0.66f, 0.42f, 0.50f, 0.80f, 0.43f, 0.51f, white(0), 0.032f, 3);
    if (gElectric) b.face(true, 0, 0.62f, 0.76f, 0.50f, 0.64f, 0.75f, palette::hex("16181B"), 0.008f); else { b.face(true, 0, 0.60f, 0.80f, 0.55f, 0.63f, 0.79f, kBlack, 0.008f); for (int i = 0; i < 4; ++i) b.face(true, 0, 0.622f + 0.046f * float(i), 0.638f + 0.046f * float(i), 0.53f, 0.645f + 0.038f * float(i), 0.658f + 0.038f * float(i), kSteel, 0.015f, 6); } plate(mb, 0.50f, nose + 0.040f, true);
    mb.pushSurface(surfaces::Glass); b.face(true, 0.56f, 0.66f, 0.82f, 0.965f, 0.74f, 1.00f, palette::hex("2C3238"), 0.008f, 12); mb.popSurface(); b.face(true, 0.60f, 0.69f, 0.775f, 0.76f, 0.71f, 0.815f, white(0), 0.016f, 4); b.face(true, 0.80f, 0.74f, 0.83f, 0.88f, 0.77f, 0.88f, white(0), 0.016f, 3); b.face(true, 0.90f, 0.80f, 0.90f, 0.945f, 0.84f, 0.95f, palette::hex("E08A1E"), 0.016f, 2);
    mb.pushMatrix(); mb.translate({0, 0.86f, b.edge(0, 0.86f, true) + 0.012f}); mb.rotateX(90.0f); mb.addCylinder({}, 0.062f, 0.062f, 0.014f, 20, kSteel, true, true); mb.addCylinder({0, 0.004f, 0}, 0.046f, 0.046f, 0.016f, 20, kMakes[size_t(gMake)].accent, true, true); mb.popMatrix();
}

void van(MeshBuilder& mb, Rng& rng, const Color& paint) {
    const bool tall = rng.chance(0.6f); const float L = 5.5f, F = L * 0.5f, W = 1.0f, H = tall ? 2.48f : 2.10f, r = 0.345f, front = F - 0.98f, rear = -F + 1.12f;
    Shape s; s.box = true; s.drop = 0.10f;
    s.top = Line{{-F, H - 0.06f}, {-F + 0.06f, H - 0.015f}, {-0.6f, H}, {F - 2.15f, H - 0.03f}, {F - 1.85f, H - 0.16f}, {F - 0.98f, 1.38f}, {F - 0.86f, 1.30f}, {F - 0.38f, 1.16f}, {F - 0.14f, 1.02f}, {F - 0.04f, 0.88f}, {F, 0.76f}};
    s.belt = Line{{-F, 1.22f}, {F - 1.6f, 1.22f}, {F - 0.95f, 1.16f}, {F - 0.4f, 1.06f}, {F - 0.12f, 0.93f}, {F - 0.02f, 0.80f}, {F, 0.66f}};
    s.half = Line{{-F, W * 0.95f}, {-F + 0.06f, W * 0.99f}, {0.0f, W}, {F - 0.9f, W}, {F - 0.50f, W * 0.965f}, {F - 0.22f, W * 0.875f}, {F - 0.08f, W * 0.75f}, {F, W * 0.54f}};
    s.sill = Line{{-F, 0.42f}, {-F + 0.2f, 0.34f}, {F - 0.4f, 0.30f}, {F, 0.34f}}; s.rail = Line{{-F, 0.90f}, {F - 2.2f, 0.88f}, {F - 1.0f, 0.90f}, {F, 0.76f}};
    s.arches = {{front, r + 0.02f, r + 0.07f}, {rear, r + 0.02f, r + 0.07f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mirror(mb, b, F - 1.42f, 1.42f, kTrim, 1.5f); mb.popSurface(); for (const auto& w : s.arches) well(mb, b, w, 0.5f);
    mb.pushSurface(surfaces::Paint); mb.addFlatQuad({0, 0.40f, 0}, 1.6f, L * 0.9f, kBlack);
    b.over(F - 1.88f, F - 0.94f, 0.235f, 0.262f, kBlack, 0.004f, 8); mb.pushSurface(surfaces::Glass); b.over(F - 1.83f, F - 0.98f, 0.212f, 0.242f, kPane, 0.008f, 8);
    b.side({F - 2.30f, 1.28f}, {F - 1.30f, 1.26f}, {F - 1.70f, H < 2.2f ? 1.86f : 1.92f}, {F - 2.30f, H < 2.2f ? 1.86f : 1.92f}, kPane, 0.008f, 6); mb.popSurface();
    const Color gap = palette::shade(paint, 0.5f); for (float z : {F - 1.22f, F - 2.40f, F - 3.72f}) b.seam(z, 0.50f, z == F - 1.22f ? z + 0.04f : z, z == F - 1.22f ? 1.22f : H - 0.22f, gap, 0.014f); b.side({-F + 0.4f, 1.13f}, {F - 2.45f, 1.13f}, {F - 2.45f, 1.16f}, {-F + 0.4f, 1.16f}, gap, 0.006f, 3);
    b.side({rear + 0.45f, 0.44f}, {front - 0.45f, 0.44f}, {front - 0.45f, 0.58f}, {rear + 0.45f, 0.58f}, kTrim, 0.014f, 4); for (float z : {F - 2.30f, F - 2.62f}) both(mb, {W + 0.012f, 1.04f, z}, {0.03f, 0.04f, 0.17f}, kBlack);
    const float back = -F; box(mb, {0, 1.32f, back - 0.004f}, {0.014f, H - 1.0f, 0.012f}, gap); both(mb, {0.90f, 1.20f, back + 0.002f}, {0.11f, 0.52f, 0.03f}, palette::hex("7A1012")); both(mb, {0.90f, 1.30f, back - 0.008f}, {0.09f, 0.18f, 0.03f}, lamp(palette::hex("C01A17"))); both(mb, {0.90f, 1.04f, back - 0.008f}, {0.09f, 0.10f, 0.03f}, palette::hex("E08A1E"));
    if (rng.chance(0.4f)) { mb.pushSurface(surfaces::Glass); both(mb, {0.44f, H - 0.62f, back - 0.006f}, {0.66f, 0.52f, 0.016f}, kPane); mb.popSurface(); } box(mb, {0, 0.50f, back - 0.02f}, {W * 1.9f, 0.16f, 0.12f}, kTrim); plate(mb, 0.78f, back - 0.012f, false);
    vanFront(mb, b, F); if (gDetail) endWords(mb, kMakes[size_t(gMake)].name, 0.98f, -F - 0.010f, 0.070f, kSteel, -1.0f); if (gDetail && gElectric) sideWords(mb, "ELECTRIC", -0.2f, 0.78f, 0.12f, palette::hex("1E9A4C"), [&](float z) { return std::fabs(b.on(z, b.up(z, 0.78f)).x) + 0.006f; });
    if (rng.chance(0.45f)) { const Color sign = pick(rng, kPaints); const Firm& f = firm(rng); if (gDetail) sideWords(mb, f.name, -0.75f, 1.55f, 0.24f, f.ink, [&](float z) { return std::fabs(b.on(z, b.up(z, 1.55f)).x) + 0.006f; }); else b.side({-F + 0.8f, 1.48f}, {F - 3.0f, 1.48f}, {F - 3.0f, 1.62f}, {-F + 0.8f, 1.62f}, f.ink, 0.006f, 2); (void)sign; }
    if (rng.chance(0.25f)) for (float z : {-1.6f, -0.5f, 0.5f}) box(mb, {0, H + 0.06f, z}, {1.66f, 0.04f, 0.05f}, kSteel);
    mb.popSurface(); for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 0.965f, front, r, 0.23f, true, Rim::Steel, true, palette::hex("9A9EA4")); wheel(mb, e * 0.965f, rear, r, 0.23f, false, Rim::Steel, true, palette::hex("9A9EA4")); }
}

void pickup(MeshBuilder& mb, Rng& rng) {
    const Color paint = palette::jitter(pick(rng, kPaints), rng, 0.02f); const float L = 5.35f, F = L * 0.5f, W = 0.96f, H = 1.82f, r = 0.39f, front = F - 0.95f, rear = -F + 1.20f, cab = -F + 1.62f;
    Shape s; s.drop = 0.11f; s.top = Line{{cab, H - 0.12f}, {cab + 0.10f, H - 0.03f}, {0.2f, H}, {F - 2.12f, H - 0.05f}, {F - 1.50f, 1.32f}, {F - 1.34f, 1.24f}, {F - 0.5f, 1.17f}, {F - 0.14f, 1.10f}, {F - 0.03f, 1.00f}, {F, 0.90f}};
    s.belt = Line{{cab, 1.12f}, {F - 1.4f, 1.12f}, {F - 0.4f, 1.06f}, {F - 0.08f, 0.95f}, {F, 0.80f}}; s.half = Line{{cab, W * 0.98f}, {0, W}, {front, W * 1.02f}, {F - 0.42f, W * 0.97f}, {F - 0.16f, W * 0.89f}, {F - 0.05f, W * 0.80f}, {F, W * 0.66f}};
    s.sill = Line{{cab, 0.44f}, {F - 0.4f, 0.44f}, {F, 0.50f}}; s.rail = Line{{cab, 0.76f}, {F - 2.1f, 0.74f}, {F - 1.35f, 0.88f}, {F, 0.84f}}; s.arches = {{front, r + 0.05f, r + 0.10f}};
    Shape t; t.box = true; t.drop = 0.03f; t.top = Line{{-F, 1.13f}, {-F + 0.05f, 1.15f}, {cab - 0.03f, 1.15f}}; t.belt = Line{{-F, 1.0f}, {cab, 1.0f}}; t.half = Line{{-F, W * 0.96f}, {-F + 0.06f, W * 0.99f}, {rear, W * 1.02f}, {cab - 0.03f, W * 0.99f}}; t.sill = Line{{-F, 0.52f}, {cab, 0.46f}}; t.rail = Line{{-F, 0.95f}, {cab, 0.95f}}; t.arches = {{rear, r + 0.05f, r + 0.10f}};
    Body b(mb, s, gDetail), bed(mb, t, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); bed.skin(paint); mirror(mb, b, F - 1.72f, 1.24f, rng.chance(0.5f) ? paint : kBlack, 1.3f); mb.popSurface(); well(mb, b, s.arches[0], 0.5f); well(mb, bed, t.arches[0], 0.5f);
    mb.pushSurface(surfaces::Matt); mb.addFlatQuad({0, 1.160f, (-F + cab) * 0.5f}, W * 1.72f, cab + F - 0.16f, kBlack); mb.popSurface(); mb.pushSurface(surfaces::Paint);
    if (rng.chance(0.55f)) for (int i = 0; i < 4; ++i) mb.addGroundedBox({rng.range(-0.4f, 0.4f), 1.16f, -F + 0.35f + 0.36f * float(i)}, {rng.range(0.4f, 0.7f), rng.range(0.16f, 0.38f), 0.30f}, palette::jitter(palette::hex(i % 2 ? "9A7244" : "6B7076"), rng, 0.05f));
    mb.addFlatQuad({0, 0.52f, 0}, 1.5f, L * 0.86f, kBlack); mb.pushSurface(surfaces::Glass); b.over(F - 2.08f, F - 1.54f, 0.20f, 0.232f, kPane, 0.007f, 6);
    const float mid = -0.02f; b.side({mid + 0.04f, 1.17f}, {F - 1.86f, 1.17f}, {F - 2.16f, 1.68f}, {mid + 0.05f, 1.69f}, kPane, 0.007f, 6); b.side({cab + 0.16f, 1.17f}, {mid - 0.04f, 1.17f}, {mid - 0.03f, 1.69f}, {cab + 0.18f, 1.66f}, kPane, 0.007f, 6); mb.addBox({0, 1.42f, cab - 0.004f}, {1.18f, 0.40f, 0.014f}, kPane); mb.popSurface();
    const Color gap = palette::shade(paint, 0.5f); b.seam(F - 1.70f, 0.55f, F - 1.68f, 1.12f, gap); b.seam(mid, 0.55f, mid, 1.13f, gap); for (float z : {mid + 0.18f, cab + 0.34f}) both(mb, {W + 0.012f, 1.03f, z}, {0.03f, 0.04f, 0.18f}, kSteel); both(mb, {W * 0.95f, 0.42f, 0.18f}, {0.18f, 0.06f, 1.7f}, kTrim);
    const float nose = F; box(mb, {0, 0.88f, nose - 0.02f}, {1.16f, 0.30f, 0.09f}, kBlack); mb.pushSurface(surfaces::Chrome); for (int i = 0; i < (gElectric ? 0 : 3); ++i) box(mb, {0, 0.79f + 0.09f * float(i), nose + 0.03f}, {1.14f, 0.026f, 0.014f}, kSteel); if (gElectric) box(mb, {0, 1.0f, nose + 0.03f}, {1.14f, 0.020f, 0.014f}, white(0)); box(mb, {0, 0.58f, nose - 0.03f}, {1.60f, 0.17f, 0.18f}, kSteel); box(mb, {0, 0.62f, -F - 0.04f}, {1.82f, 0.15f, 0.16f}, kSteel); mb.popSurface(); plate(mb, 0.58f, nose + 0.08f, true); plate(mb, 0.82f, -F - 0.012f, false);
    mb.pushSurface(surfaces::Glass); b.face(true, 0.60f, 0.76f, 0.97f, 0.93f, 0.82f, 1.02f, palette::hex("363C42"), 0.010f, 10); mb.popSurface(); b.face(true, 0.63f, 0.79f, 0.86f, 0.80f, 0.80f, 0.875f, white(0), 0.018f, 5); b.face(true, 0.62f, 0.915f, 0.935f, 0.88f, 0.955f, 0.975f, white(0), 0.018f, 6);
    if (gDetail) endWords(mb, kMakes[size_t(gMake)].name, 1.02f, -F - 0.008f, 0.085f, kSteel, -1.0f);
    both(mb, {W * 0.88f, 0.98f, -F + 0.004f}, {0.15f, 0.26f, 0.04f}, palette::hex("7A1012")); both(mb, {W * 0.88f, 1.02f, -F - 0.010f}, {0.12f, 0.10f, 0.03f}, lamp(palette::hex("C01A17"))); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 0.945f, front, r, 0.26f, true, Rim::Alloy); wheel(mb, e * 0.945f, rear, r, 0.26f, false, Rim::Alloy); }
}

void ambulance(MeshBuilder& mb, Rng& rng) {
    (void)rng; const bool uk = region::uk(); const Color paint = uk ? palette::hex("EDF07A") : palette::hex("F1F2F1"), white0 = white(); const float L = 6.4f, F = L * 0.5f, r = 0.36f, front = F - 1.0f, rear = -F + 1.45f, cab = F - 2.35f;
    Shape s; s.box = true; s.drop = 0.10f; s.top = Line{{cab, 2.30f}, {F - 2.0f, 2.30f}, {F - 1.82f, 2.16f}, {F - 0.98f, 1.38f}, {F - 0.86f, 1.30f}, {F - 0.38f, 1.16f}, {F - 0.14f, 1.02f}, {F - 0.04f, 0.88f}, {F, 0.76f}}; s.belt = Line{{cab, 1.22f}, {F - 0.95f, 1.16f}, {F - 0.4f, 1.06f}, {F - 0.12f, 0.93f}, {F - 0.02f, 0.80f}, {F, 0.66f}};
    s.half = Line{{cab, 1.0f}, {F - 0.9f, 1.0f}, {F - 0.50f, 0.965f}, {F - 0.22f, 0.875f}, {F - 0.08f, 0.75f}, {F, 0.54f}}; s.sill = Line{{cab, 0.36f}, {F, 0.36f}}; s.rail = Line{{cab, 0.88f}, {F - 1.0f, 0.90f}, {F, 0.76f}}; s.arches = {{front, r + 0.02f, r + 0.07f}};
    Shape t; t.box = true; t.drop = 0.06f; t.top = Line{{-F, 2.62f}, {-F + 0.05f, 2.66f}, {cab - 0.05f, 2.66f}, {cab + 0.02f, 2.60f}}; t.belt = Line{{-F, 1.3f}, {cab, 1.3f}}; t.half = Line{{-F, 1.09f}, {-F + 0.05f, 1.12f}, {cab, 1.12f}, {cab + 0.02f, 1.08f}}; t.sill = Line{{-F, 0.40f}, {cab, 0.40f}}; t.rail = Line{{-F, 0.95f}, {cab, 0.95f}}; t.arches = {{rear, r + 0.02f, r + 0.08f}};
    Body b(mb, s, gDetail), room(mb, t, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); room.skin(paint); mirror(mb, b, F - 1.42f, 1.42f, kTrim, 1.5f); mb.popSurface(); well(mb, b, s.arches[0], 0.5f); well(mb, room, t.arches[0], 0.55f);
    mb.pushSurface(surfaces::Glass); b.over(F - 1.80f, F - 0.98f, 0.212f, 0.242f, kPane, 0.008f, 8); b.side({F - 2.22f, 1.28f}, {F - 1.30f, 1.26f}, {F - 1.70f, 1.92f}, {F - 2.22f, 1.92f}, kPane, 0.008f, 6); room.side({-0.9f, 1.72f}, {-0.1f, 1.72f}, {-0.1f, 2.2f}, {-0.9f, 2.2f}, kPane, 0.008f, 3); both(mb, {0.48f, 1.95f, -F - 0.006f}, {0.6f, 0.55f, 0.016f}, kPane); mb.popSurface();
    mb.pushSurface(surfaces::Paint); if (uk) { const Color green = palette::hex("1C7A45"), yellow = palette::hex("E8EE3A"); const int n = 9;
    for (int i = 0; i < n; ++i) for (int k = 0; k < 2; ++k) { const float a = lerpf(-F + 0.06f, cab - 0.06f, float(i) / n), z = lerpf(-F + 0.06f, cab - 0.06f, float(i + 1) / n), y = 1.02f + 0.28f * float(k); room.side({a, y}, {z, y}, {z, y + 0.28f}, {a, y + 0.28f}, (i + k) % 2 ? green : yellow, 0.006f, 1); }
    for (int i = 0; i < 6; ++i) both(mb, {0.18f + 0.18f * float(i), 0.95f, -F - 0.008f}, {0.09f, 0.75f, 0.012f}, i % 2 ? palette::hex("C8261F") : yellow); room.side({-F + 0.4f, 1.76f}, {-F + 1.7f, 1.76f}, {-F + 1.7f, 2.10f}, {-F + 0.4f, 2.10f}, white0, 0.007f, 2); room.side({-F + 0.96f, 1.80f}, {-F + 1.10f, 1.80f}, {-F + 1.10f, 2.06f}, {-F + 0.96f, 2.06f}, palette::hex("2A5CC0"), 0.010f, 1); room.side({-F + 0.90f, 1.865f}, {-F + 1.16f, 1.865f}, {-F + 1.16f, 1.995f}, {-F + 0.90f, 1.995f}, palette::hex("2A5CC0"), 0.010f, 1); }
    else {
        // White, with a red band from nose to tail, the word, and the star.
        const Color red = palette::hex("C5281C"); const auto flat = [&](float) { return 1.132f; }; room.side({-F + 0.05f, 1.10f}, {cab - 0.02f, 1.10f}, {cab - 0.02f, 1.42f}, {-F + 0.05f, 1.42f}, red, 0.006f, 6); room.side({-F + 0.05f, 1.47f}, {cab - 0.02f, 1.47f}, {cab - 0.02f, 1.51f}, {-F + 0.05f, 1.51f}, palette::hex("1F57B0"), 0.006f, 6);
        b.side({cab, 1.02f}, {F - 0.55f, 0.94f}, {F - 0.60f, 1.06f}, {cab, 1.18f}, red, 0.006f, 5); sideWords(mb, "AMBULANCE", (-F + cab) * 0.5f, 2.42f, 0.26f, red, flat);
        for (float e : {-1.0f, 1.0f}) { lifeStar(mb, {e * 1.135f, 1.92f, -F + 0.85f}, 0.27f, true); lifeStar(mb, {e * 0.50f, 1.40f, -F - 0.012f}, 0.20f, false); } endWords(mb, "AMBULANCE", 2.40f, -F - 0.012f, 0.20f, red, -1.0f); endWords(mb, "AMBULANCE", 2.45f, cab + 0.03f, 0.17f, red, 1.0f); mb.addBox({0, 1.12f, -F - 0.007f}, {2.1f, 0.12f, 0.012f}, red);
    }
    for (float z : {cab - 0.25f, -F + 0.25f}) { mb.addBox({0, 2.70f, z}, {1.7f, 0.06f, 0.30f}, kTrim); both(mb, {0.60f, 2.77f, z}, {0.52f, 0.12f, 0.28f}, lamp(palette::hex(uk ? "2F6BEB" : "E0261E"))); if (!uk) mb.addBox({0, 2.77f, z}, {0.34f, 0.10f, 0.24f}, white()); } both(mb, {0.98f, 0.75f, -F - 0.004f}, {0.13f, 0.30f, 0.03f}, lamp(palette::hex("C01A17")));
    vanFront(mb, b, F); box(mb, {0, 0.44f, -F - 0.05f}, {2.1f, 0.16f, 0.20f}, kTrim); plate(mb, 0.62f, -F - 0.02f, false); mb.addFlatQuad({0, 0.46f, 0}, 1.8f, L * 0.9f, kBlack);
    mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 0.965f, front, r, 0.24f, true, Rim::Steel, true, palette::hex("9A9EA4")); wheel(mb, e * 1.08f, rear, r, 0.42f, false, Rim::Steel, true, palette::hex("9A9EA4")); }
}

void motorbike(MeshBuilder& mb, Rng& rng) {
    const Color paint = pick(rng, kPaints), frame = palette::hex("24262A"); const float r = 0.315f, f = 0.72f, k = -0.70f;
    const auto tube = [&](const Vec3& a, const Vec3& b, float w, const Color& c) { const Vec3 d = b - a; const float l = d.length(); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / l, -1, 1)) * kRad2Deg); mb.addCylinder({}, w, w, l, 7, c, true); mb.popMatrix(); };
    wheel(mb, 0.06f, f, r, 0.12f, true, Rim::Alloy); wheel(mb, 0.09f, k, r, 0.18f, false, Rim::Alloy);
    mb.pushSurface(surfaces::Metal); for (float e : {-0.10f, 0.10f}) { tube({e, r, f}, {e, 0.92f, f - 0.24f}, 0.026f, kSteel); tube({e, r, k}, {e * 0.9f, 0.42f, -0.12f}, 0.030f, frame); } mb.addBox({0, 0.44f, 0.06f}, {0.34f, 0.32f, 0.42f}, palette::hex("3B3E43")); for (int i = 0; i < 5; ++i) mb.addBox({0, 0.52f + 0.035f * float(i), 0.18f}, {0.38f, 0.012f, 0.20f}, palette::hex("5A5D62")); tube({0.17f, 0.32f, 0.10f}, {0.19f, 0.48f, -0.78f}, 0.055f, kSteel); mb.popSurface();
    mb.pushSurface(surfaces::Lacquer); ball(mb, {0, 0.82f, 0.10f}, {0.155f, 0.14f, 0.32f}, paint); ball(mb, {0, 0.84f, 0.56f}, {0.17f, 0.17f, 0.19f}, paint); ball(mb, {0, 0.86f, -0.66f}, {0.11f, 0.07f, 0.26f}, paint); mb.addBox({0, r * 2.02f, f}, {0.13f, 0.02f, 0.34f}, paint); mb.popSurface();
    mb.pushSurface(surfaces::Matt); ball(mb, {0, 0.80f, -0.30f}, {0.15f, 0.07f, 0.34f}, kBlack); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.pushMatrix(); mb.translate({0, 1.05f, 0.55f}); mb.rotateX(-42.0f); mb.addBox({}, {0.26f, 0.24f, 0.012f}, kPane); mb.popMatrix(); mb.popSurface();
    tube({-0.33f, 0.98f, 0.40f}, {0.33f, 0.98f, 0.40f}, 0.016f, frame); for (float e : {-1.0f, 1.0f}) { tube({e * 0.31f, 0.98f, 0.40f}, {e * 0.36f, 1.12f, 0.44f}, 0.009f, frame); ball(mb, {e * 0.37f, 1.14f, 0.44f}, {0.06f, 0.035f, 0.018f}, frame); }
    ball(mb, {0, 0.84f, 0.73f}, {0.09f, 0.07f, 0.04f}, white(0)); mb.addBox({0, 0.86f, -0.92f}, {0.14f, 0.045f, 0.03f}, lamp(palette::hex("C01A17"))); mb.addBox({0, 0.66f, -0.96f}, {0.20f, 0.14f, 0.01f}, palette::hex("E2C23A"));
    // Whoever is riding it: leathers, gloves and boots, bent to the bars, in a helmet.
    const Color suit = pick(rng, kPaints); const Color leather = rng.chance(0.75f) ? palette::hex("1A1C20") : palette::shade(suit, 0.3f), denim = palette::hex("232A38");
    mb.pushSurface(surfaces::Cloth);
    const auto limb = [&](const Vec3& a, const Vec3& b, float ra, float rb, const Color& c) { const Vec3 d = b - a; const float l = d.length(); mb.pushMatrix(); mb.translate(a); mb.rotateY(std::atan2(d.x, d.z) * kRad2Deg); mb.rotateX(std::acos(clampf(d.y / l, -1, 1)) * kRad2Deg); mb.addCylinder({}, ra, rb, l, gDetail ? 12 : 7, c, false); mb.popMatrix(); ball(mb, b, {rb, rb, rb}, c); ball(mb, a, {ra, ra, ra}, c); };
    limb({0, 0.92f, -0.36f}, {0, 1.36f, -0.06f}, 0.155f, 0.175f, leather); ball(mb, {0, 0.93f, -0.38f}, {0.19f, 0.14f, 0.18f}, denim);
    for (float e : {-1.0f, 1.0f}) { limb({e * 0.19f, 1.35f, -0.06f}, {e * 0.31f, 1.12f, 0.14f}, 0.075f, 0.052f, leather); limb({e * 0.31f, 1.12f, 0.14f}, {e * 0.29f, 1.00f, 0.39f}, 0.052f, 0.040f, leather); limb({e * 0.11f, 0.92f, -0.32f}, {e * 0.22f, 0.74f, 0.10f}, 0.095f, 0.068f, denim); limb({e * 0.22f, 0.74f, 0.10f}, {e * 0.19f, 0.36f, -0.12f}, 0.066f, 0.048f, denim); ball(mb, {e * 0.19f, 0.31f, -0.05f}, {0.05f, 0.05f, 0.13f}, kBlack); ball(mb, {e * 0.29f, 0.995f, 0.40f}, {0.045f, 0.045f, 0.06f}, kBlack); }
    mb.popSurface(); mb.pushSurface(surfaces::Lacquer); ball(mb, {0, 1.60f, 0.02f}, {0.135f, 0.150f, 0.165f}, rng.chance(0.4f) ? kBlack : paint); mb.popSurface(); mb.pushSurface(surfaces::Glass); ball(mb, {0, 1.615f, 0.075f}, {0.115f, 0.058f, 0.125f}, kPane); mb.popSurface();
}

// The side of something long and flat with a wheel opening in it, for buses.
void bus(MeshBuilder& mb, Rng& rng, const Color& paint, bool twoDecks) {
    const float L = 11.0f, F = L * 0.5f, W = 1.27f, H = twoDecks ? 4.25f : 3.02f, r = 0.48f, front = F - 2.65f, rear = -F + 2.95f; const float D = region::uk() ? 1.0f : -1.0f;      // the side the doors are on
    const Color dark = palette::shade(paint, 0.18f), light = palette::hex("E9EBEC");
    Shape s; s.box = true; s.drop = 0.14f; s.lean = twoDecks ? 0.045f : 0.05f; s.top = Line{{-F, H - 0.16f}, {-F + 0.10f, H - 0.03f}, {-F + 0.5f, H}, {F - 0.6f, H}, {F - 0.16f, H - 0.06f}, {F, H - 0.22f}}; s.belt = Line{{-F, 1.25f}, {F, 1.25f}};
    s.half = Line{{-F, W * 0.76f}, {-F + 0.05f, W * 0.88f}, {-F + 0.18f, W * 0.965f}, {-F + 0.45f, W}, {F - 0.75f, W}, {F - 0.38f, W * 0.965f}, {F - 0.15f, W * 0.875f}, {F - 0.05f, W * 0.77f}, {F, W * 0.62f}}; s.sill = Line{{-F, 0.40f}, {-F + 1.0f, 0.32f}, {F - 0.4f, 0.30f}, {F, 0.34f}}; s.rail = Line{{-F, 0.94f}, {F, 0.94f}}; s.arches = {{front, r + 0.01f, r + 0.10f}, {rear, r + 0.01f, r + 0.10f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mb.popSurface(); for (const auto& w : s.arches) well(mb, b, w, 0.62f); mb.pushSurface(surfaces::Paint); mb.addFlatQuad({0, 0.42f, 0}, 2.1f, L * 0.94f, kBlack);
    // A band of glass each side, with pillars; the doors at the kerb.
    const float g0 = 1.32f, g1 = twoDecks ? 2.18f : 2.50f; const auto windows = [&](float y0, float y1, float z0, float z1, int n) {
        b.side({z0 - 0.05f, y0 - 0.05f}, {z1 + 0.05f, y0 - 0.05f}, {z1 + 0.05f, y1 + 0.05f}, {z0 - 0.05f, y1 + 0.05f}, kBlack, 0.004f, 10); mb.pushSurface(surfaces::Glass);
        for (int i = 0; i < n; ++i) { const float a = lerpf(z0, z1, float(i) / float(n)) + 0.035f, z = lerpf(z0, z1, float(i + 1) / float(n)) - 0.035f; b.side({a, y0}, {z, y0}, {z, y1}, {a, y1}, kPane.withAlpha(0.7f), 0.012f, 2); } mb.popSurface(); };
    windows(g0, g1, -F + 0.55f, F - 1.62f, 6); if (twoDecks) windows(2.78f, 3.66f, -F + 0.45f, F - 0.55f, 7);
    b.side({-F + 0.3f, 0.36f}, {rear - r - 0.14f, 0.36f}, {rear - r - 0.14f, 0.62f}, {-F + 0.3f, 0.62f}, dark, 0.006f, 2); b.side({rear + r + 0.14f, 0.34f}, {front - r - 0.14f, 0.34f}, {front - r - 0.14f, 0.62f}, {rear + r + 0.14f, 0.62f}, dark, 0.006f, 4);
    if (gDetail) for (float z = rear + 0.9f; z < front - 0.7f; z += 0.95f) b.seam(z, 0.36f, z, 1.22f, palette::shade(paint, 0.35f), 0.012f);
    mb.pushSurface(surfaces::Glass); for (float e : {0.0f, 0.62f}) { const float z = F - 0.86f - e * 0.0f; (void)z; mb.addBox({D * (W + 0.004f), 1.40f, F - 0.62f - e}, {0.02f, 2.0f, 0.56f}, kPane); mb.addBox({-D * W * 0.995f, 1.85f, F - 0.95f}, {0.016f, 0.95f, 1.05f}, kPane); } mb.popSurface(); for (float e : {-0.30f, 0.32f, 0.94f}) mb.addBox({D * (W + 0.012f), 1.40f, F - 0.62f - e}, {0.02f, 2.06f, 0.05f}, kBlack);
    // The front: one deep screen wrapped round the corners, where it is going, lamps. The back: a window, lamps, a grille.
    const float nose = F, top = twoDecks ? 2.42f : 2.42f; const auto front_ = [&](float x0, float a0, float c0, float x1, float a1, float c1, const Color& c, float out, int n = 12) { b.face(true, x0, a0, c0, x1, a1, c1, c, out, n); }; const auto behind = [&](float x0, float a0, float c0, float x1, float a1, float c1, const Color& c, float out, int n = 10) { b.face(false, x0, a0, c0, x1, a1, c1, c, out, n); };
    front_(0, 1.10f, top + 0.36f, 1.215f, 1.20f, top + 0.30f, kBlack, 0.008f, 16); mb.pushSurface(surfaces::Glass); front_(0, 1.17f, top, 1.17f, 1.27f, top - 0.02f, kPane, 0.014f, 16); if (twoDecks) { front_(0, 2.90f, 3.80f, 1.215f, 2.92f, 3.76f, kBlack, 0.006f, 16); front_(0, 2.96f, 3.74f, 1.17f, 2.98f, 3.70f, kPane, 0.014f, 16); } mb.popSurface();
    { static const char* to[] = {"CENTRAL", "HARBOUR", "AIRPORT", "STATION", "HOSPITAL", "UNIVERSITY", "OLD TOWN", "DOCKS"}; const Color amber = lamp(palette::hex("FFB23A")); const float y = top + 0.17f, z = b.edge(0.5f, y, true) + 0.018f; const std::string no = std::to_string(rng.range(1, 90)); if (gDetail) { lettering::write(mb, no, 0.20f, 0.36f, amber, [&](float x, float up, bool out) { return Vec3{-0.62f + x, y + up, b.edge(0.62f, y, true) + (out ? 0.022f : 0.012f)}; }, false); lettering::write(mb, to[rng.range(0, 8)], 0.15f, 1.05f, amber, [&](float x, float up, bool out) { return Vec3{0.18f + x, y + up, b.edge(std::fabs(0.18f + x), y, true) + (out ? 0.022f : 0.012f)}; }, false); } else { (void)rng.range(0, 8); mb.addBox({0, y, z}, {1.2f, 0.11f, 0.01f}, amber); } }
    for (float e : {-0.45f, 0.45f}) { mb.pushMatrix(); mb.translate({e, 1.24f, b.edge(0.45f, 1.30f, true) + 0.035f}); mb.rotateX(-s.lean * kRad2Deg); mb.rotateZ(66.0f); mb.addBox({0.42f, 0, 0}, {0.84f, 0.02f, 0.012f}, kBlack); mb.popMatrix(); }
    front_(0, 0.35f, 0.62f, 1.22f, 0.36f, 0.62f, dark, 0.014f); mb.pushSurface(surfaces::Glass); front_(0.60f, 0.72f, 0.95f, 1.20f, 0.76f, 1.05f, palette::hex("2B3036"), 0.008f, 12); mb.popSurface(); front_(0.66f, 0.76f, 0.90f, 0.82f, 0.77f, 0.92f, white(0), 0.017f, 4); front_(0.86f, 0.78f, 0.93f, 1.00f, 0.80f, 0.96f, white(0), 0.017f, 4); front_(1.04f, 0.84f, 0.98f, 1.13f, 0.86f, 1.01f, palette::hex("E08A1E"), 0.017f, 3); front_(0, 0.74f, 0.755f, 0.58f, 0.74f, 0.755f, kSteel, 0.016f); plate(mb, 0.50f, nose + 0.034f, true); mb.pushMatrix(); mb.translate({0, 0.92f, b.edge(0, 0.92f, true) + 0.012f}); mb.addBox({}, {0.24f, 0.09f, 0.02f}, kSteel); mb.popMatrix();
    behind(0, 0.72f, 1.34f, 0.78f, 0.72f, 1.34f, kTrim, 0.008f); for (int i = 0; i < 7; ++i) behind(0, 0.77f + 0.08f * float(i), 0.79f + 0.08f * float(i), 0.75f, 0.77f + 0.08f * float(i), 0.79f + 0.08f * float(i), palette::hex("34373B"), 0.020f, 5); mb.pushSurface(surfaces::Glass); const float w0 = twoDecks ? 2.92f : 1.66f, w1 = twoDecks ? 3.66f : 2.46f; behind(0, w0, w1, 1.02f, w0 + 0.03f, w1 - 0.03f, kPane, 0.012f, 12); mb.popSurface();
    behind(0.98f, 0.80f, 1.52f, 1.17f, 0.82f, 1.50f, palette::hex("7A1012"), 0.010f, 5); behind(1.01f, 1.24f, 1.46f, 1.14f, 1.25f, 1.45f, lamp(palette::hex("C01A17")), 0.020f, 3); behind(1.01f, 1.02f, 1.18f, 1.14f, 1.03f, 1.17f, palette::hex("E08A1E"), 0.020f, 3); behind(1.01f, 0.84f, 0.97f, 1.14f, 0.85f, 0.96f, palette::hex("DAD7D0"), 0.020f, 3); behind(0, 0.40f, 0.62f, 1.18f, 0.42f, 0.62f, dark, 0.012f); plate(mb, 0.54f, -F - 0.03f, false);
    if (gElectric) sideWords(mb, "ZERO EMISSION", -0.6f, twoDecks ? 2.48f : H - 0.32f, 0.17f, palette::hex("1E9A4C"), [&](float) { return W + 0.010f; });
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * (W + 0.12f), H > 4 ? 2.34f : 2.62f, F - 0.10f}, {0.26f, 0.04f, 0.04f}, kBlack); mb.addBox({e * (W + 0.20f), H > 4 ? 2.10f : 2.36f, F - 0.04f}, {0.20f, 0.44f, 0.09f}, kBlack); }
    if (!twoDecks) {
        // On the roof: batteries or the cooling, under rounded covers.
        const auto pod = [&](float z, float l, float w, float tall) { Shape p; p.box = true; p.drop = 0.10f; p.top = Line{{z - l * 0.5f, H + 0.03f}, {z - l * 0.5f + 0.22f, H + tall}, {z + l * 0.5f - 0.32f, H + tall}, {z + l * 0.5f, H + 0.03f}}; p.belt = Line{{z - l * 0.5f, H}, {z + l * 0.5f, H}}; p.half = Line{{z - l * 0.5f, w * 0.86f}, {z, w}, {z + l * 0.5f, w * 0.80f}}; p.sill = Line{{z - l * 0.5f, H - 0.08f}, {z + l * 0.5f, H - 0.08f}}; p.rail = Line{{z - l * 0.5f, 0.88f}, {z + l * 0.5f, 0.88f}}; Body c(mb, p, 0); mb.pushSurface(surfaces::Lacquer); c.skin(light); mb.popSurface(); };
        pod(-1.6f, gElectric ? 4.4f : 2.6f, 0.95f, 0.26f); pod(2.5f, 1.5f, 0.74f, 0.20f);
    }
    if (!region::uk()) {                                         // a city bus: a band along the roof, a bicycle rack on the nose
        b.side({-F + 0.3f, H - 0.42f}, {F - 0.3f, H - 0.42f}, {F - 0.3f, H - 0.24f}, {-F + 0.3f, H - 0.24f}, palette::hex("2563A6"), 0.008f, 8); sideWords(mb, "METRO", 0.4f, H - 0.33f, 0.13f, white(), [&](float) { return W + 0.004f; });
        for (float y : {0.55f, 0.80f}) mb.addBox({0, y, nose + 0.28f}, {1.5f, 0.03f, 0.03f}, kSteel); for (float e : {-0.72f, 0.0f, 0.72f}) { mb.addBox({e, 0.55f, nose + 0.15f}, {0.03f, 0.03f, 0.28f}, kSteel); mb.addBox({e, 0.68f, nose + 0.28f}, {0.03f, 0.28f, 0.03f}, kSteel); }
    }
    if (rng.chance(0.8f)) b.side({rear + 0.75f, 0.78f}, {front - 0.85f, 0.78f}, {front - 0.85f, 1.20f}, {rear + 0.75f, 1.20f}, pick(rng, kPaints), 0.010f, 4);
    mb.popSurface(); for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 1.23f, front, r, 0.28f, true, Rim::Lorry, true, kSteel); wheel(mb, e * 1.23f, rear, r, 0.56f, false, Rim::Lorry, true, kSteel); }
}

void schoolBus(MeshBuilder& mb, Rng& rng) {
    (void)rng; const Color paint = palette::hex("E9A21B"), black = kBlack; const float L = 10.4f, F = L * 0.5f, W = 1.22f, H = 3.05f, r = 0.48f, front = F - 1.0f, rear = -F + 2.9f, face = F - 1.75f;
    Shape s; s.box = true; s.drop = 0.22f; s.top = Line{{-F, H - 0.14f}, {-F + 0.12f, H - 0.03f}, {0, H}, {face - 0.15f, H - 0.02f}, {face, H - 0.16f}}; s.belt = Line{{-F, 1.4f}, {face, 1.4f}}; s.half = Line{{-F, W * 0.95f}, {-F + 0.10f, W}, {face - 0.15f, W}, {face, W * 0.94f}}; s.sill = Line{{-F, 0.55f}, {face, 0.55f}}; s.rail = Line{{-F, 0.90f}, {face, 0.90f}}; s.arches = {{rear, r + 0.06f, r + 0.12f}};
    Shape t; t.drop = 0.14f; t.top = Line{{face - 0.1f, 1.72f}, {face + 0.3f, 1.68f}, {F - 0.35f, 1.56f}, {F - 0.08f, 1.42f}, {F, 1.26f}}; t.belt = Line{{face - 0.1f, 1.38f}, {F - 0.3f, 1.30f}, {F, 1.10f}}; t.half = Line{{face - 0.1f, 1.08f}, {front, 1.10f}, {F - 0.3f, 1.02f}, {F - 0.05f, 0.90f}, {F, 0.80f}}; t.sill = Line{{face - 0.1f, 0.55f}, {F, 0.55f}}; t.rail = Line{{face - 0.1f, 0.80f}, {F, 0.78f}}; t.arches = {{front, r + 0.04f, r + 0.10f}};
    Body b(mb, s, gDetail), bonnet(mb, t, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); bonnet.skin(paint); mb.popSurface(); well(mb, b, s.arches[0], 0.6f); well(mb, bonnet, t.arches[0], 0.55f); mb.pushSurface(surfaces::Paint);
    for (float y : {0.72f, 1.14f, 1.46f}) b.side({-F + 0.1f, y}, {face - 0.1f, y}, {face - 0.1f, y + 0.055f}, {-F + 0.1f, y + 0.055f}, black, 0.012f, 8); b.side({-F + 0.5f, 1.58f}, {face - 1.15f, 1.58f}, {face - 1.15f, 2.40f}, {-F + 0.5f, 2.40f}, black, 0.005f, 8); mb.pushSurface(surfaces::Glass);
    const int n = 10; const float z0 = -F + 0.55f, z1 = face - 1.2f; for (int i = 0; i < n; ++i) { const float a = lerpf(z0, z1, float(i) / n) + 0.045f, z = lerpf(z0, z1, float(i + 1) / n) - 0.045f; b.side({a, 1.62f}, {z, 1.62f}, {z, 1.96f}, {a, 1.96f}, kPane.withAlpha(0.7f), 0.012f, 1); b.side({a, 2.00f}, {z, 2.00f}, {z, 2.36f}, {a, 2.36f}, kPane.withAlpha(0.7f), 0.012f, 1); }
    mb.addBox({-W - 0.002f, 1.66f, face - 0.62f}, {0.02f, 1.75f, 0.72f}, kPane); mb.addBox({W + 0.002f, 1.98f, face - 0.62f}, {0.02f, 0.82f, 0.80f}, kPane); mb.addBox({0, 2.18f, face + 0.012f}, {1.98f, 0.86f, 0.02f}, kPane); mb.addBox({0, 1.96f, -F - 0.006f}, {0.8f, 0.8f, 0.02f}, kPane); both(mb, {0.80f, 1.96f, -F - 0.004f}, {0.5f, 0.6f, 0.02f}, kPane); mb.popSurface();
    for (float z : {face + 0.02f, -F - 0.012f}) { mb.addBox({0, 2.77f, z}, {1.2f, 0.15f, 0.02f}, paint); for (int i = 0; i < 9; ++i) mb.addBox({-0.42f + 0.105f * float(i), 2.77f, z + (z > 0 ? 0.012f : -0.012f)}, {i == 6 ? 0.02f : 0.07f, 0.09f, 0.01f}, black); both(mb, {0.92f, 2.76f, z}, {0.17f, 0.17f, 0.04f}, lamp(palette::hex("D9302A"))); both(mb, {0.72f, 2.76f, z}, {0.14f, 0.14f, 0.04f}, lamp(palette::hex("F2A32C"))); }
    mb.addBox({W + 0.05f, 1.32f, face - 1.5f}, {0.03f, 0.44f, 0.44f}, palette::hex("C8241E")); mb.addBox({W + 0.07f, 1.32f, face - 1.5f}, {0.01f, 0.10f, 0.34f}, white());
    box(mb, {0, 1.02f, F + 0.0f}, {1.1f, 0.56f, 0.03f}, black); for (int i = 0; i < 6; ++i) box(mb, {0, 0.80f + 0.09f * float(i), F + 0.02f}, {1.04f, 0.03f, 0.02f}, kSteel); both(mb, {0.74f, 1.02f, F - 0.02f}, {0.24f, 0.24f, 0.07f}, kSteel); both(mb, {0.74f, 1.02f, F + 0.02f}, {0.18f, 0.18f, 0.02f}, white(0)); box(mb, {0, 0.60f, F + 0.06f}, {2.3f, 0.26f, 0.12f}, black); box(mb, {0, 0.60f, -F - 0.06f}, {2.4f, 0.26f, 0.12f}, black);
    both(mb, {1.02f, 1.20f, -F - 0.006f}, {0.18f, 0.18f, 0.03f}, lamp(palette::hex("C01A17"))); for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 1.36f, 2.05f, face + 0.25f}, {0.20f, 0.40f, 0.06f}, black); mb.addBox({e * 1.22f, 2.24f, face + 0.14f}, {0.30f, 0.03f, 0.03f}, black); } mb.addFlatQuad({0, 0.60f, 0}, 2.0f, L * 0.9f, black); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 1.10f, front, r, 0.28f, true, Rim::Lorry, true, palette::hex("2A2C30")); wheel(mb, e * 1.17f, rear, r, 0.54f, false, Rim::Lorry, true, palette::hex("2A2C30")); }
}

// --- lorries ------------------------------------------------------------------

constexpr float kLorryWheel = 0.50f;
const Color kCabs[] = {palette::hex("EEF0F1"), palette::hex("EEF0F1"), palette::hex("1F4E8C"), palette::hex("B02420"), palette::hex("D9781E"), palette::hex("2C5B3C"), palette::hex("8A9097"), palette::hex("E3B11F")};

// A cab over its engine, the nose at `nose`. Returns nothing; the axle is 1.45 behind the nose.
void lorryCab(MeshBuilder& mb, const Color& paint, float nose, float height, float deep, bool sleeper, bool grey = true) {
    const float back = nose - deep, W = 1.24f, axle = nose - 1.45f; Shape s; s.box = true; s.drop = 0.13f; s.lean = 0.075f;
    s.top = Line{{back, height - 0.05f}, {back + 0.08f, height}, {nose - 0.7f, height}, {nose - 0.22f, height - 0.07f}, {nose, height - 0.26f}}; s.belt = Line{{back, 1.72f}, {nose, 1.72f}}; s.half = Line{{back, W * 0.95f}, {back + 0.10f, W}, {nose - 0.62f, W}, {nose - 0.34f, W * 0.965f}, {nose - 0.14f, W * 0.875f}, {nose - 0.04f, W * 0.76f}, {nose, W * 0.62f}};
    s.sill = Line{{back, 0.92f}, {axle - 0.7f, 0.92f}, {axle + 0.62f, 0.50f}, {nose, 0.46f}}; s.rail = Line{{back, 0.93f}, {nose, 0.92f}}; s.arches = {{axle, kLorryWheel + 0.03f, kLorryWheel + 0.13f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mb.popSurface(); well(mb, b, s.arches[0], 0.66f); mb.pushSurface(surfaces::Paint); const Color low = grey ? palette::hex("2A2D31") : palette::shade(paint, 0.25f);
    const float g0 = 1.78f, g1 = std::min(height - 0.36f, 2.62f), tilt = -s.lean * kRad2Deg;
    // The screen, wrapped round to the pillars, the visor over it, and the wipers.
    const auto piece = [&](float x0, float a0, float c0, float x1, float a1, float c1, const Color& c, float out, int n = 12) { b.face(true, x0, a0, c0, x1, a1, c1, c, out, n); };
    piece(0, g0 - 0.10f, g1 + 0.10f, 1.185f, g0 - 0.02f, g1 + 0.06f, kBlack, 0.007f, 16); mb.pushSurface(surfaces::Glass); piece(0, g0 - 0.03f, g1 + 0.02f, 1.14f, g0 + 0.05f, g1 - 0.01f, kPane, 0.015f, 16); mb.popSurface(); piece(0, g1 + 0.03f, g1 + 0.18f, 1.10f, g1 - 0.02f, g1 + 0.12f, palette::hex("1B2025"), 0.085f, 12); piece(0, g1 + 0.18f, g1 + 0.19f, 1.10f, g1 + 0.12f, g1 + 0.13f, palette::hex("30363C"), 0.050f, 12);
    for (float e : {-0.75f, 0.05f}) { mb.pushMatrix(); mb.translate({e, g0 + 0.02f, b.edge(0.4f, g0 + 0.04f, true) + 0.040f}); mb.rotateX(tilt); mb.rotateZ(12.0f); mb.addBox({0.34f, 0, 0}, {0.68f, 0.025f, 0.014f}, kBlack); mb.popMatrix(); }
    mb.pushSurface(surfaces::Glass); const float d0 = nose - 1.22f, d1 = nose - 0.20f; b.side({d0, 1.74f}, {d1 - 0.02f, 1.64f}, {d1 - 0.10f, g1}, {d0, g1}, kPane, 0.010f, 4); mb.popSurface(); if (gDetail) { const Color gap = palette::shade(paint, 0.5f); b.seam(d0 - 0.06f, 0.95f, d0 - 0.06f, height - 0.26f, gap, 0.014f); b.seam(d1 + 0.05f, 0.72f, d1 - 0.02f, g1 + 0.05f, gap, 0.014f); } both(mb, {W + 0.012f, 1.52f, d0 + 0.12f}, {0.03f, 0.05f, 0.20f}, kBlack);
    // Grille, bumper, steps and lamps.
    const Make& make = kMakes[size_t(gMake)]; const int look = gMake % 4;
    if (gElectric) { piece(0, 1.02f, 1.52f, 0.84f, 1.06f, 1.50f, palette::hex("17191C"), 0.008f); piece(0, 1.54f, 1.565f, 1.05f, 1.54f, 1.565f, white(0), 0.016f); }
    else { piece(0, 0.98f, 1.58f, 0.86f, look == 1 ? 1.12f : 1.0f, 1.56f, low, 0.008f); for (int i = 0; i < 6; ++i) { const float y = 1.03f + 0.092f * float(i), t = look == 2 ? 0.055f : 0.035f; if (look == 3) piece(0.05f + 0.13f * float(i), 1.02f, 1.54f, 0.10f + 0.13f * float(i), 1.03f, 1.53f, i % 2 ? kSteel : palette::hex("15171A"), 0.022f, 2); else piece(0, y, y + t, 0.80f, y + (look == 1 ? 0.04f : 0.0f), y + t, i == 5 || look == 2 ? kSteel : palette::hex("101113"), 0.022f, 8); } }
    b.side({nose - 0.76f, 0.47f}, {nose - 0.16f, 0.47f}, {nose - 0.16f, 0.86f}, {nose - 0.76f, 0.86f}, low, 0.014f, 5);
    if (gDetail && grey) endWords(mb, make.name, 1.635f, b.edge(0.2f, 1.635f, true) + 0.012f, 0.085f, kSteel, 1.0f);
    piece(0, 0.44f, 0.86f, 1.215f, 0.46f, 0.86f, low, 0.016f, 16); piece(0, 0.62f, 0.78f, 0.52f, 0.62f, 0.78f, kBlack, 0.026f); plate(mb, 0.54f, nose + 0.040f, true); mb.pushSurface(surfaces::Glass); piece(0.58f, 0.58f, 0.80f, 1.17f, 0.62f, 0.86f, palette::hex("2A3036"), 0.026f, 12); mb.popSurface(); piece(0.63f, 0.62f, 0.75f, 0.77f, 0.62f, 0.76f, white(0), 0.036f, 4); piece(0.81f, 0.63f, 0.77f, 0.95f, 0.64f, 0.79f, white(0), 0.036f, 4); piece(0.60f, 0.775f, 0.795f, 1.10f, 0.80f, 0.825f, white(0), 0.036f, 8); piece(1.03f, 0.66f, 0.77f, 1.12f, 0.68f, 0.79f, palette::hex("E08A1E"), 0.036f, 3);
    for (float y : {0.60f, 0.98f}) both(mb, {W - 0.02f, y, nose - 0.62f}, {0.10f, 0.05f, 0.52f}, kBlack);
    for (float e : {-1.0f, 1.0f}) { const float z = nose - 0.16f; mb.addBox({e * (W + 0.14f), g1 - 0.02f, z}, {0.30f, 0.04f, 0.05f}, kBlack); mb.addBox({e * (W + 0.14f), g0 + 0.02f, z}, {0.30f, 0.04f, 0.05f}, kBlack); mb.pushMatrix(); mb.translate({e * (W + 0.21f), g0 + 0.02f, z}); mb.addChamferedBox({}, {0.25f, g1 - g0 - 0.04f, 0.14f}, 0.045f, grey ? palette::hex("26292D") : paint); mb.pushSurface(surfaces::Glass); mb.addBox({0, (g1 - g0) * 0.5f, -0.071f}, {0.20f, g1 - g0 - 0.12f, 0.006f}, kPane); mb.popSurface(); mb.popMatrix(); }
    if (sleeper) { mb.pushSurface(surfaces::Lacquer); Shape t; t.box = true; t.drop = 0.10f; t.top = Line{{back + 0.05f, height + 0.62f}, {back + 0.5f, height + 0.60f}, {nose - 0.75f, height + 0.20f}, {nose - 0.45f, height - 0.02f}}; t.belt = Line{{back, height}, {nose, height - 0.1f}}; t.half = Line{{back, 1.20f}, {nose - 0.45f, 1.02f}}; t.sill = Line{{back, height - 0.12f}, {nose, height - 0.12f}}; t.rail = Line{{back, 0.90f}, {nose, 0.80f}}; Body top(mb, t, gDetail); top.skin(paint); mb.popSurface(); both(mb, {0.55f, height + 0.30f, nose - 0.86f}, {0.24f, 0.08f, 0.10f}, white(0)); }
    mb.popSurface(); for (float e : {-1.0f, 1.0f}) wheel(mb, e * 1.21f, axle, kLorryWheel, 0.31f, true, Rim::Lorry, true, kSteel);
}

// The frame between, with tanks and guards along it, and the back axles.
void lorryFrame(MeshBuilder& mb, float front, float back, std::initializer_list<float> axles, bool guards = true) {
    mb.pushSurface(surfaces::Paint); const Color iron = palette::hex("26282C"); both(mb, {0.40f, 0.86f, (front + back) * 0.5f}, {0.09f, 0.26f, front - back}, iron); for (float z = back + 0.4f; z < front; z += 1.1f) mb.addBox({0, 0.86f, z}, {0.8f, 0.14f, 0.10f}, iron);
    float first = -99; for (float a : axles) first = std::max(first, a); const float g0 = first + 0.75f, g1 = front - 0.55f;
    if (guards && g1 - g0 > 0.7f) { for (float y : {0.62f, 0.90f}) both(mb, {1.20f, y, (g0 + g1) * 0.5f}, {0.04f, 0.13f, g1 - g0}, palette::hex("B6BABF")); mb.pushSurface(surfaces::Chrome); mb.pushMatrix(); mb.translate({0.92f, 0.76f, g1 - 0.95f}); mb.rotateX(90.0f); mb.addCylinder({}, 0.29f, 0.29f, 0.9f, 16, kSteel, true, true); mb.popMatrix(); mb.popSurface(); mb.addBox({-0.94f, 0.76f, g1 - 0.45f}, {0.42f, 0.46f, 0.6f}, iron); }
    for (float a : axles) { mb.pushMatrix(); mb.translate({-1.1f, kLorryWheel, a}); mb.rotateZ(-90.0f); mb.addCylinder({}, 0.07f, 0.07f, 2.2f, 8, iron, false); mb.popMatrix(); both(mb, {0.98f, 1.06f, a}, {0.52f, 0.035f, 0.92f}, kBlack); } mb.popSurface();
    float last = 99; for (float a : axles) last = std::min(last, a); mb.pushSurface(surfaces::Matt); both(mb, {0.96f, 0.62f, last - 0.60f}, {0.50f, 0.62f, 0.02f}, kBlack); mb.popSurface();
    for (float a : axles) for (float e : {-1.0f, 1.0f}) wheel(mb, e * 1.22f, a, kLorryWheel, 0.60f, false, Rim::Lorry, true, kSteel);
}
void lorryTail(MeshBuilder& mb, float back) { mb.pushSurface(surfaces::Paint); mb.addBox({0, 0.66f, back + 0.04f}, {2.4f, 0.16f, 0.08f}, palette::hex("2A2C30")); for (int i = 0; i < 8; ++i) mb.addBox({-0.98f + 0.28f * float(i), 0.66f, back - 0.004f}, {0.14f, 0.14f, 0.01f}, i % 2 ? palette::hex("D8271F") : palette::hex("F0D23A")); both(mb, {0.98f, 0.86f, back - 0.002f}, {0.40f, 0.13f, 0.05f}, palette::hex("6A0F11")); both(mb, {1.06f, 0.86f, back - 0.03f}, {0.18f, 0.10f, 0.02f}, lamp(palette::hex("C01A17"))); both(mb, {0.86f, 0.86f, back - 0.03f}, {0.12f, 0.10f, 0.02f}, palette::hex("E08A1E")); plate(mb, 0.86f, back - 0.01f, false); mb.popSurface(); }

const Color kContainers[] = {palette::hex("2A5E97"), palette::hex("973029"), palette::hex("47703A"), palette::hex("A9ACB2"), palette::hex("BD7426"), palette::hex("2E4A62"), palette::hex("6E2A3C")};
const Color kCurtains[] = {palette::hex("DDE0E1"), palette::hex("24508C"), palette::hex("1C5E42"), palette::hex("B8362B"), palette::hex("DDAE2C"), palette::hex("30343A")};

// A steel box with pressed sides, doors with their bars, and corner castings.
void container(MeshBuilder& mb, Rng& rng, float back, float front, float floor) {
    const Color c = palette::jitter(pick(rng, kContainers), rng, 0.03f), rib = palette::shade(c, 0.16f), post = palette::shade(c, 0.10f); const float W = 1.22f, H = 2.60f, mid = (front + back) * 0.5f, l = front - back; mb.pushSurface(surfaces::Paint);
    mb.addGroundedBox({0, floor + 0.03f, mid}, {W * 2 - 0.05f, H - 0.06f, l - 0.05f}, c); const int n = gDetail ? int(l / 0.28f) : int(l / 0.8f);
    for (int i = 0; i < n; ++i) { const float z = back + 0.12f + (l - 0.24f) * (float(i) + 0.5f) / float(n), w = (l - 0.24f) / float(n) * 0.52f; both(mb, {W - 0.018f, floor + H * 0.5f, z}, {0.036f, H - 0.34f, w}, i % 1 ? c : rib); if (gDetail && i % 2 == 0) mb.addBox({0, floor + H - 0.02f, z}, {W * 1.9f, 0.03f, w}, rib); }
    for (float z : {back + 0.06f, front - 0.06f}) both(mb, {W - 0.05f, floor + H * 0.5f, z}, {0.12f, H, 0.12f}, post); for (float y : {floor + 0.07f, floor + H - 0.06f}) { both(mb, {W - 0.04f, y, mid}, {0.09f, 0.14f, l}, post); for (float z : {back + 0.05f, front - 0.05f}) mb.addBox({0, y, z}, {W * 2, 0.14f, 0.10f}, post); }
    for (float x : {-0.86f, -0.34f, 0.34f, 0.86f}) mb.addBox({x, floor + H * 0.5f, back - 0.01f}, {0.035f, H - 0.3f, 0.03f}, kSteel); mb.addBox({0, floor + H * 0.5f, back - 0.002f}, {0.02f, H - 0.24f, 0.02f}, kBlack); if (rng.chance(0.7f)) { const Firm& f = firm(rng); if (gDetail) sideWords(mb, f.name, mid, floor + H * 0.60f, std::min(0.62f, l * 0.8f / (float(std::string(f.name).size()) * 0.8f)), white(), [&](float) { return W + 0.020f; }); else both(mb, {W + 0.012f, floor + H * 0.60f, mid}, {0.01f, 0.28f, l * 0.6f}, white()); } mb.popSurface();
}
// Curtain sides on a frame, or a plain box with a fridge on the front.
void boxBody(MeshBuilder& mb, Rng& rng, float back, float front, float floor, float H, bool curtain, bool cold) {
    const Color c = curtain ? pick(rng, kCurtains) : rng.chance(0.6f) ? palette::hex("EDEFF0") : pick(rng, kCurtains), edge = palette::hex("C9CDD1"); const float W = 1.26f, mid = (front + back) * 0.5f, l = front - back; mb.pushSurface(surfaces::Paint);
    mb.addGroundedBox({0, floor, mid}, {W * 2 - 0.02f, H, l}, c, palette::hex("E4E7E9")); for (float y : {floor + 0.06f, floor + H - 0.05f}) both(mb, {W, y, mid}, {0.03f, 0.13f, l}, edge); for (float z : {back + 0.05f, front - 0.05f}) both(mb, {W, floor + H * 0.5f, z}, {0.03f, H, 0.10f}, edge);
    if (curtain && gDetail) for (float z = back + 0.35f; z < front - 0.2f; z += 0.42f) { both(mb, {W + 0.006f, floor + H * 0.5f, z}, {0.02f, H - 0.24f, 0.05f}, palette::shade(c, 0.12f)); both(mb, {W + 0.012f, floor + 0.12f, z}, {0.02f, 0.16f, 0.035f}, kBlack); }
    const Color sign = curtain ? white() : pick(rng, kPaints); if (rng.chance(0.85f)) { const Firm& f = firm(rng); const bool pale = c.r + c.g + c.b > 1.8f; const Color ink = pale ? f.ink : white(); (void)sign; const float tall = std::min(0.70f, l * 0.80f / (float(std::string(f.name).size()) * 0.8f)); if (gDetail) sideWords(mb, f.name, mid, floor + H * 0.60f, tall, ink, [&](float) { return W + 0.055f; }); else both(mb, {W + 0.014f, floor + H * 0.60f, mid}, {0.012f, tall * 0.5f, l * 0.6f}, ink); both(mb, {W + 0.034f, floor + H * 0.60f - tall * 0.95f, mid}, {0.012f, 0.05f, l * 0.72f}, ink); if (gDetail) endWords(mb, f.name, floor + H * 0.72f, back - 0.048f, 0.22f, f.ink, -1.0f); }
    mb.addBox({0, floor + H * 0.5f, back - 0.008f}, {W * 2 - 0.12f, H - 0.14f, 0.02f}, palette::hex("DADDE0")); mb.addBox({0, floor + H * 0.5f, back - 0.022f}, {0.02f, H - 0.16f, 0.01f}, kBlack); for (float x : {-0.75f, -0.25f, 0.25f, 0.75f}) mb.addBox({x, floor + H * 0.5f, back - 0.03f}, {0.03f, H - 0.24f, 0.025f}, kSteel);
    if (cold) { mb.addBox({0, floor + H - 0.62f, front + 0.20f}, {1.7f, 1.0f, 0.42f}, palette::hex("E6E8EA")); mb.addBox({0, floor + H - 0.62f, front + 0.42f}, {1.4f, 0.7f, 0.02f}, kTrim); } mb.popSurface();
}
void tankBody(MeshBuilder& mb, Rng& rng, float back, float front) {
    const bool steel = rng.chance(0.6f); const Color c = steel ? palette::hex("C6CACE") : pick(rng, kCabs), stripe = palette::hex("C4391F"); const float y = 1.96f, r = 1.08f; const float l = front - back; mb.pushSurface(steel ? surfaces::Chrome : surfaces::Lacquer); const int sides = gDetail ? 26 : 12;
    std::vector<Vec3> p, n; const float ring[8][2] = {{0.0f, 0.0f}, {0.0f, 0.55f}, {0.06f, 0.82f}, {0.22f, 0.985f}, {l - 0.22f, 0.985f}, {l - 0.06f, 0.82f}, {l, 0.55f}, {l, 0.0f}};
    for (int i = 0; i <= sides; ++i) { const float a = float(i) / float(sides) * kTwoPi; for (const auto& q : ring) { const float e = q[0] < l * 0.5f ? -1.0f : 1.0f, end = 1.0f - smoothstepf(0.80f, 0.985f, q[1]); p.push_back({std::cos(a) * r * 1.10f * q[1], y + std::sin(a) * r * 0.92f * q[1], back + q[0]}); n.push_back(Vec3{std::cos(a) * (1 - end), std::sin(a) * (1 - end), e * end}.normalised()); } }
    std::vector<Vec3> P(p.size()), N(n.size()); for (size_t i = 0; i < p.size(); ++i) { const size_t row = i / 8, k = i % 8; P[row * 8 + k] = p[i]; N[row * 8 + k] = n[i]; } mb.addGrid(P, N, std::vector<Color>(P.size(), c), 8); mb.popSurface(); mb.pushSurface(surfaces::Paint);
    for (int k = 0; k < 4; ++k) { const float z = lerpf(back + 0.6f, front - 0.6f, float(k) / 3.0f); mb.pushMatrix(); mb.translate({0, y, z}); for (int i = 0; i < sides; ++i) { const float a = float(i) / float(sides) * kTwoPi, b = float(i + 1) / float(sides) * kTwoPi; const Vec3 u{std::cos(a) * r * 1.095f, std::sin(a) * r * 0.918f, 0}, v{std::cos(b) * r * 1.095f, std::sin(b) * r * 0.918f, 0}; mb.addQuad(u + Vec3{0, 0, 0.03f}, u - Vec3{0, 0, 0.03f}, v - Vec3{0, 0, 0.03f}, v + Vec3{0, 0, 0.03f}, palette::hex("8C9095")); } mb.popMatrix(); mb.addCylinder({0, y + r * 0.88f, z + 0.3f}, 0.24f, 0.22f, 0.14f, 14, kSteel, true); }
    mb.addBox({0, y + r * 0.94f, (front + back) * 0.5f}, {0.5f, 0.03f, l * 0.9f}, palette::hex("55595E")); both(mb, {r * 1.09f, y - 0.05f, (front + back) * 0.5f}, {0.02f, 0.16f, l * 0.84f}, stripe); both(mb, {0.5f, 1.02f, (front + back) * 0.5f}, {0.14f, 0.24f, l * 0.92f}, palette::hex("2A2C30"));
    for (float e : {-0.28f, 0.28f}) mb.addBox({e, y, back - 0.10f}, {0.04f, 1.9f, 0.04f}, kSteel); for (int i = 0; i < 6; ++i) mb.addBox({0, y - 0.8f + 0.32f * float(i), back - 0.10f}, {0.56f, 0.03f, 0.03f}, kSteel); mb.addBox({0.75f, y - 0.2f, back - 0.02f}, {0.36f, 0.36f, 0.02f}, palette::hex("E8842A")); mb.popSurface();
}

void lorry(MeshBuilder& mb, Rng& rng, VehicleKind kind) {
    const float L = metres(kind), nose = L * 0.5f, tail = -L * 0.5f; const bool fire = kind == VehicleKind::FireEngine, refuse = kind == VehicleKind::Refuse; const Color paint = fire ? palette::hex("BE1C18") : refuse ? palette::hex("EDEFF0") : palette::jitter(pick(rng, kCabs), rng, 0.02f);
    if (fire) {
        // The crew sit behind the driver; lockers down the sides, ladders on top.
        lorryCab(mb, paint, nose, 2.86f, 2.05f, false, false); lorryFrame(mb, nose - 2.0f, tail, {tail + 1.85f}, false); mb.pushSurface(surfaces::Lacquer); const float c0 = nose - 2.04f, c1 = c0 - 1.15f; mb.addGroundedBox({0, 0.62f, (c0 + c1) * 0.5f}, {2.46f, 2.24f, c0 - c1}, paint); mb.addGroundedBox({0, 0.98f, (c1 + tail) * 0.5f - 0.02f}, {2.48f, 1.98f, c1 - tail - 0.06f}, paint); for (float z : {c1 - 0.45f, tail + 0.55f}) both(mb, {1.05f, 0.80f, z}, {0.38f, 0.42f, 0.86f}, paint); mb.popSurface(); mb.pushSurface(surfaces::Glass); both(mb, {1.236f, 2.18f, (c0 + c1) * 0.5f}, {0.02f, 0.72f, 0.86f}, kPane); mb.popSurface();
        mb.pushSurface(surfaces::Metal); const int n = 3; for (int i = 0; i < n; ++i) { const float z = lerpf(c1 - 0.10f, tail + 0.10f, (float(i) + 0.5f) / n), w = (c1 - tail - 0.3f) / n; both(mb, {1.246f, 2.05f, z}, {0.014f, 1.50f, w}, palette::hex("B9BEC3")); if (gDetail) for (int k = 0; k < 11; ++k) both(mb, {1.256f, 1.38f + 0.135f * float(k), z}, {0.008f, 0.02f, w}, palette::hex("8E9398")); } mb.addBox({0, 1.95f, tail - 0.012f}, {1.5f, 1.5f, 0.02f}, palette::hex("B9BEC3")); mb.popSurface();
        const bool uk = region::uk(); mb.pushSurface(surfaces::Paint); const Color yellow = uk ? palette::hex("E9EE35") : white(); both(mb, {1.250f, 1.14f, (nose - 1.6f + tail) * 0.5f - 0.3f}, {0.012f, 0.20f, nose - 2.2f - tail}, yellow); for (int i = 0; i < 6; ++i) both(mb, {0.80f + 0.075f * float(i), 1.8f, tail - 0.026f}, {0.075f, 1.7f, 0.01f}, i % 2 ? palette::hex("C8241E") : yellow);
        mb.addGroundedBox({0, 2.96f, (c1 + tail) * 0.5f}, {1.9f, 0.10f, c1 - tail - 0.4f}, palette::hex("7E8388")); for (int d = 0; d < 2; ++d) { const float x = d ? 0.45f : -0.45f; for (float e : {-0.20f, 0.20f}) mb.addBox({x + e, 3.18f, tail + 2.7f}, {0.05f, 0.09f, 5.0f}, kSteel); for (int i = 0; i < 14; ++i) mb.addBox({x, 3.18f, tail + 0.4f + 0.35f * float(i)}, {0.40f, 0.035f, 0.035f}, kSteel); }
        mb.addBox({0, 2.92f, nose - 0.75f}, {2.1f, 0.08f, 0.42f}, kTrim); both(mb, {0.72f, 3.02f, nose - 0.75f}, {0.62f, 0.15f, 0.40f}, lamp(palette::hex(uk ? "2F6BEB" : "E0261E"))); mb.addBox({0, 3.01f, nose - 0.75f}, {0.7f, 0.12f, 0.36f}, white()); both(mb, {1.05f, 3.04f, tail + 0.25f}, {0.26f, 0.15f, 0.26f}, lamp(palette::hex(uk ? "2F6BEB" : "E0261E"))); if (uk) endWords(mb, "FIRE", 1.63f, nose + 0.045f, 0.12f, white(), 1.0f);
        if (!uk) {
            // The pump amidships with its dials, a long chrome bumper with a siren on it, a white roof, a gold band and the words.
            mb.addGroundedBox({0, 2.865f, nose - 1.02f}, {2.28f, 0.03f, 1.75f}, white()); mb.pushSurface(surfaces::Chrome); mb.addBox({0, 0.60f, nose + 0.26f}, {2.44f, 0.30f, 0.42f}, kSteel); mb.addBox({0, 1.28f, nose + 0.030f}, {1.72f, 0.70f, 0.03f}, kSteel); both(mb, {1.262f, 1.62f, c1 - 0.16f}, {0.02f, 1.55f, 0.62f}, kSteel); mb.pushMatrix(); mb.translate({0.72f, 0.92f, nose + 0.20f}); mb.rotateX(90.0f); mb.addCylinder({}, 0.15f, 0.12f, 0.22f, 12, kSteel, true, true); mb.popMatrix(); mb.popSurface();
            for (int i = 0; i < 4; ++i) both(mb, {1.276f, 1.95f - 0.24f * float(i / 2), c1 - 0.28f + 0.24f * float(i % 2)}, {0.012f, 0.15f, 0.15f}, palette::hex("16181A")); for (float y : {1.02f, 1.27f}) both(mb, {1.255f, y, (nose - 1.6f + tail) * 0.5f - 0.3f}, {0.010f, 0.022f, nose - 2.2f - tail}, palette::hex("D9A92C"));
            sideWords(mb, "FIRE", nose - 0.98f, 1.32f, 0.26f, palette::hex("E7B93A"), [](float) { return 1.250f; }); endWords(mb, "FIRE", 2.62f, tail - 0.030f, 0.24f, palette::hex("C8241E"), -1.0f);
        }
        mb.popSurface(); lorryTail(mb, tail); return;
    }
    const bool small = kind == VehicleKind::BoxTruck; lorryCab(mb, paint, nose, small ? 2.72f : 2.95f, small ? 1.85f : 2.0f, false, !refuse || rng.chance(0.5f)); const float front = nose - (small ? 2.0f : 2.16f), floor = 1.10f;
    if (small) lorryFrame(mb, nose - 1.7f, tail, {tail + 1.9f}); else lorryFrame(mb, nose - 1.8f, tail, {tail + 1.15f, tail + 2.45f}); if (kind != VehicleKind::Refuse) lorryTail(mb, tail);
    switch (kind) {
        case VehicleKind::BoxTruck: boxBody(mb, rng, tail + 0.05f, front, floor, 2.45f, rng.chance(0.35f), rng.chance(0.35f)); break;
        case VehicleKind::Tanker:   tankBody(mb, rng, tail + 0.12f, front); break;
        case VehicleKind::Tipper: {
            // A steel body, wider at the top, with ribs and a load of earth or stone.
            const Color c = rng.chance(0.5f) ? paint : palette::hex("8B9095"), rib = palette::shade(c, 0.14f); const float b0 = tail + 0.02f, b1 = front, y0 = 1.12f, y1 = 2.52f; mb.pushSurface(surfaces::Paint); const auto P = [&](float e, float y, float z) { return Vec3{e * lerpf(1.08f, 1.25f, (y - y0) / (y1 - y0)), y, z}; };
            for (float e : {-1.0f, 1.0f}) { const Vec3 a = P(e, y0, b0 + 0.12f), b = P(e, y0, b1), t = P(e, y1, b1), d = P(e, y1, b0); if (e > 0) mb.addQuad(b, a, d, t, c); else mb.addQuad(a, b, t, d, c); const Vec3 in{-e * 0.07f, 0, 0}; if (e > 0) mb.addQuad(a + in, b + in, t + in, d + in, rib); else mb.addQuad(b + in, a + in, d + in, t + in, rib); mb.addBox({e * 1.235f, y1, (b0 + b1) * 0.5f}, {0.12f, 0.12f, b1 - b0}, rib); for (int i = 0; i < 7; ++i) { const float z = lerpf(b0 + 0.3f, b1 - 0.1f, float(i) / 6.0f); const Vec3 p = P(e, y0 + 0.02f, z), q = P(e, y1, z); mb.addQuad(p + Vec3{e * 0.05f, 0, e * 0.06f}, p + Vec3{e * 0.05f, 0, -e * 0.06f}, q + Vec3{e * 0.05f, 0, -e * 0.06f}, q + Vec3{e * 0.05f, 0, e * 0.06f}, rib); for (float s : {-1.0f, 1.0f}) { const Vec3 u{e * 0.05f, 0, s * 0.06f}, w{0, 0, s * 0.06f}; mb.addQuad(p + w, p + u, q + u, q + w, rib); mb.addQuad(q + w, q + u, p + u, p + w, rib); } } }
            mb.addBox({0, (y0 + y1) * 0.5f + 0.08f, b1 + 0.02f}, {2.44f, y1 - y0 + 0.24f, 0.07f}, c); mb.addBox({0, (y0 + y1) * 0.5f, b0 + 0.04f}, {2.30f, y1 - y0, 0.07f}, rib); mb.addBox({0, y0, (b0 + b1) * 0.5f}, {2.1f, 0.10f, b1 - b0}, rib); mb.addBox({0, y1 + 0.24f, b1 + 0.35f}, {2.3f, 0.05f, 0.75f}, c); mb.popSurface();
            const Color load = rng.chance(0.5f) ? palette::hex("6F5B41") : palette::hex("77736B"); mb.pushSurface(surfaces::Ground); std::vector<Vec3> g, m; const int R = 10, K = 6; for (int i = 0; i <= R; ++i) for (int k = 0; k <= K; ++k) { const float u = float(i) / R, v = float(k) / K * 2 - 1; g.push_back({v * 1.16f, 2.28f + 0.42f * std::sin(u * kPi) * (1 - v * v) + rng.range(-0.03f, 0.05f), lerpf(b0 + 0.1f, b1 - 0.05f, u)}); m.push_back(Vec3{v * 0.5f, 1, (u - 0.5f) * -0.6f}.normalised()); } mb.addGrid(g, m, std::vector<Color>(g.size(), load), K + 1); mb.popSurface(); break;
        }
        case VehicleKind::Refuse: {
            const Color c = rng.chance(0.5f) ? palette::hex("3E7C41") : palette::hex("D8DCDD"), rib = palette::shade(c, 0.12f); Shape s; s.box = true; s.drop = 0.18f; s.top = Line{{tail + 0.95f, 3.05f}, {front, 3.05f}}; s.belt = Line{{tail, 1.8f}, {front, 1.8f}}; s.half = Line{{tail, 1.24f}, {front, 1.24f}}; s.sill = Line{{tail, 1.05f}, {front, 1.05f}}; s.rail = Line{{tail, 0.90f}, {front, 0.90f}}; Body b(mb, s, gDetail); mb.pushSurface(surfaces::Paint); b.skin(c); for (int i = 0; i < 6; ++i) { const float z = lerpf(tail + 1.2f, front - 0.15f, float(i) / 5.0f); both(mb, {1.25f, 1.95f, z}, {0.05f, 1.55f, 0.09f}, rib); }
            // The hopper on the back, its mouth, the ram and the bin lift.
            const float h0 = tail + 0.95f; for (float e : {-1.0f, 1.0f}) { const float x = e * 1.20f; const Vec3 a{x, 0.95f, h0}, b1{x, 3.12f, h0}, d{x, 2.75f, tail + 0.12f}, f{x, 1.55f, tail - 0.02f}, g{x, 0.95f, tail + 0.18f}; const auto fan = [&](const Vec3& p, const Vec3& q, const Vec3& r) { mb.addTriangle(p, q, r, c); mb.addTriangle(p, r, q, c); }; fan(a, b1, d); fan(a, d, f); fan(a, f, g); } mb.addBox({0, 2.98f, h0 - 0.42f}, {2.36f, 0.10f, 0.95f}, c); mb.addBox({0, 2.50f, tail + 0.12f}, {2.36f, 0.72f, 0.08f}, c); mb.addBox({0, 1.65f, tail + 0.42f}, {2.30f, 1.0f, 0.5f}, kBlack); mb.addBox({0, 1.18f, tail + 0.10f}, {2.36f, 0.42f, 0.24f}, rib); mb.addBox({0, 1.42f, tail - 0.08f}, {1.9f, 0.10f, 0.12f}, kSteel); for (float x : {-0.6f, 0.6f}) { mb.addGroundedBox({x, 0.42f, tail - 0.22f}, {0.52f, 0.92f, 0.26f}, palette::hex(x < 0 ? "2E3338" : "2B6B3E")); }
            both(mb, {1.10f, 2.70f, tail + 0.06f}, {0.16f, 0.30f, 0.05f}, lamp(palette::hex("C01A17"))); mb.addBox({0, 3.10f, tail + 0.4f}, {0.5f, 0.14f, 0.16f}, lamp(palette::hex("F0932A"))); mb.addBox({0, 3.02f, nose - 0.8f}, {1.1f, 0.13f, 0.20f}, lamp(palette::hex("F0932A"))); mb.popSurface(); break;
        }
        default: container(mb, rng, tail + 0.04f, front, floor); break;
    }
}

void tractorUnit(MeshBuilder& mb, Rng& rng) {
    const float nose = 3.0f, tail = -3.0f; const Color paint = palette::jitter(pick(rng, kCabs), rng, 0.02f); const bool two = rng.chance(0.5f); lorryCab(mb, paint, nose, 3.05f, 2.30f, true); if (two) lorryFrame(mb, nose - 2.1f, tail, {tail + 0.75f, tail + 2.02f}, false); else lorryFrame(mb, nose - 2.1f, tail, {tail + 1.35f}, true);
    mb.pushSurface(surfaces::Paint); mb.addCylinder({0, 1.02f, tail + 1.35f}, 0.50f, 0.50f, 0.09f, 18, palette::hex("1F2124"), true); mb.addBox({0, 1.06f, tail + 0.92f}, {0.16f, 0.12f, 0.62f}, kBlack); mb.addBox({0, 1.02f, tail + 2.7f}, {1.5f, 0.05f, 0.9f}, palette::hex("8B8F94")); both(mb, {1.08f, 1.9f, nose - 2.36f}, {0.04f, 1.9f, 0.10f}, paint); mb.popSurface(); mb.pushSurface(surfaces::Chrome); mb.addCylinder({0.95f, 1.0f, nose - 2.52f}, 0.075f, 0.075f, 2.3f, 10, kSteel, true); mb.popSurface(); lorryTail(mb, tail);
}

void trailer(MeshBuilder& mb, Rng& rng, VehicleKind kind) {
    const float L = metres(kind), front = L * 0.5f, tail = -L * 0.5f, floor = 1.22f; lorryFrame(mb, front - 0.3f, tail, {tail + 1.35f, tail + 2.65f, tail + 3.95f}, false); mb.pushSurface(surfaces::Paint);
    both(mb, {0.62f, 0.62f, front - 2.9f}, {0.13f, 1.05f, 0.13f}, palette::hex("3A3D42")); both(mb, {0.62f, 0.12f, front - 2.9f}, {0.26f, 0.05f, 0.26f}, palette::hex("3A3D42")); for (float y : {0.62f, 0.92f}) both(mb, {1.20f, y, (tail + 4.7f + front - 3.3f) * 0.5f}, {0.04f, 0.12f, front - tail - 8.0f}, palette::hex("B6BABF")); mb.popSurface(); lorryTail(mb, tail);
    if (kind == VehicleKind::TrailerContainer) container(mb, rng, tail + 0.03f, front, floor); else if (kind == VehicleKind::TrailerCurtain) boxBody(mb, rng, tail + 0.03f, front, floor, 2.72f, rng.chance(0.7f), rng.chance(0.4f)); else if (kind == VehicleKind::TrailerTanker) tankBody(mb, rng, tail + 0.12f, front - 0.1f);
    else {
        // Logs between posts.
        mb.pushSurface(surfaces::Paint); mb.addBox({0, floor, 0}, {2.4f, 0.12f, L - 0.1f}, palette::hex("30333A")); mb.addBox({0, floor + 1.1f, front - 0.06f}, {2.4f, 2.2f, 0.10f}, palette::hex("30333A")); for (int i = 0; i < 5; ++i) both(mb, {1.18f, floor + 0.95f, lerpf(tail + 0.6f, front - 0.9f, float(i) / 4.0f)}, {0.09f, 1.9f, 0.11f}, palette::hex("3E4248")); mb.popSurface(); mb.pushSurface(surfaces::Matt);
        for (int stack = 0; stack < 2; ++stack) for (int row = 0; row < 5; ++row) for (int k = 0; k < 6 - row % 2; ++k) { const float r = rng.range(0.15f, 0.20f), x = (float(k) - (row % 2 ? 2.0f : 2.5f)) * 0.375f, z0 = stack ? 0.05f : tail + 0.15f, l = rng.range(5.0f, 5.45f); mb.pushMatrix(); mb.translate({x, floor + 0.24f + 0.33f * float(row), z0}); mb.rotateX(90.0f); mb.addCylinder({}, r, r * 0.92f, l, gDetail ? 10 : 6, palette::jitter(palette::hex("6E5238"), rng, 0.05f), true, true, palette::hex("CDA873")); mb.popMatrix(); } mb.popSurface();
    }
}

// --- on the farm ----------------------------------------------------------------

void farmTractor(MeshBuilder& mb, Rng& rng) {
    const Color paints[] = {palette::hex("2E7D32"), palette::hex("B3261E"), palette::hex("1F5FA8")}; const Color paint = pick(rng, paints), wheels0 = paint.g > paint.r && paint.g > paint.b ? palette::hex("E3C62F") : palette::hex("DADDD8"); const float F = 2.35f;
    Shape s; s.drop = 0.12f; s.top = Line{{-0.10f, 1.72f}, {0.5f, 1.68f}, {F - 0.45f, 1.52f}, {F - 0.10f, 1.40f}, {F, 1.25f}}; s.belt = Line{{-0.1f, 1.42f}, {F - 0.2f, 1.28f}, {F, 1.10f}}; s.half = Line{{-0.1f, 0.44f}, {F - 0.4f, 0.40f}, {F, 0.32f}}; s.sill = Line{{-0.1f, 0.90f}, {F, 0.90f}}; s.rail = Line{{-0.1f, 0.78f}, {F, 0.72f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mb.popSurface(); mb.pushSurface(surfaces::Paint); for (int i = 0; i < 6; ++i) b.side({0.55f + 0.2f * float(i), 1.02f}, {0.67f + 0.2f * float(i), 1.02f}, {0.67f + 0.2f * float(i), 1.28f}, {0.55f + 0.2f * float(i), 1.28f}, kBlack, 0.006f, 1);
    mb.addBox({0, 1.10f, F + 0.005f}, {0.52f, 0.36f, 0.02f}, kBlack); both(mb, {0.20f, 1.30f, F - 0.02f}, {0.13f, 0.10f, 0.05f}, white(0)); mb.addBox({0, 0.74f, 0.55f}, {0.46f, 0.36f, 3.1f}, palette::hex("2A2C30")); mb.addBox({0, 0.62f, F + 0.02f}, {0.62f, 0.52f, 0.24f}, palette::hex("2A2C30"));
    // The cab: posts, glass, roof with lamps. Wide mudguards over the back wheels.
    const float c0 = -1.55f, c1 = -0.08f; mb.pushSurface(surfaces::Glass); mb.addGroundedBox({0, 1.45f, (c0 + c1) * 0.5f}, {1.36f, 1.15f, c1 - c0 - 0.06f}, kPane); mb.popSurface(); for (float z : {c0 + 0.03f, c1 - 0.03f}) both(mb, {0.68f, 2.0f, z}, {0.08f, 1.25f, 0.08f}, kBlack); both(mb, {0.69f, 2.0f, (c0 + c1) * 0.5f - 0.2f}, {0.05f, 1.2f, 0.05f}, kBlack); mb.pushSurface(surfaces::Lacquer); mb.addChamferedBox({0, 2.60f, (c0 + c1) * 0.5f}, {1.62f, 0.22f, c1 - c0 + 0.34f}, 0.10f, paint); mb.addGroundedBox({0, 0.95f, (c0 + c1) * 0.5f}, {1.10f, 0.52f, c1 - c0}, paint);
    for (float e : {-1.0f, 1.0f}) for (int i = 0; i < 9; ++i) { const float a0 = lerpf(0.28f, 2.55f, float(i) / 9.0f), a1 = lerpf(0.28f, 2.55f, float(i + 1) / 9.0f), r = 1.00f, z = -1.05f, y = 0.88f; const Vec3 p{0, y + std::sin(a0) * r, z + std::cos(a0) * r}, q{0, y + std::sin(a1) * r, z + std::cos(a1) * r}; const Vec3 A{e * 0.55f, p.y, p.z}, B{e * 1.12f, p.y, p.z}, C{e * 1.12f, q.y, q.z}, D{e * 0.55f, q.y, q.z}; mb.addQuad(A, B, C, D, paint); mb.addQuad(D, C, B, A, kBlack); } mb.popSurface();
    both(mb, {0.62f, 2.72f, c1 + 0.20f}, {0.20f, 0.12f, 0.06f}, white(0)); mb.addCylinder({0.5f, 2.82f, c0 + 0.2f}, 0.06f, 0.05f, 0.16f, 8, lamp(palette::hex("F0932A")), true); both(mb, {0.95f, 1.35f, -2.02f}, {0.22f, 0.12f, 0.04f}, lamp(palette::hex("C01A17"))); mb.addBox({0, 0.75f, -2.2f}, {0.9f, 0.12f, 0.35f}, palette::hex("2A2C30")); mb.popSurface(); mb.pushSurface(surfaces::Metal); mb.addCylinder({0.52f, 1.35f, 0.25f}, 0.055f, 0.055f, 1.35f, 9, palette::hex("4A4D52"), true); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 1.12f, -1.05f, 0.88f, 0.56f, false, Rim::Farm, true, wheels0); wheel(mb, e * 0.98f, 1.45f, 0.62f, 0.42f, true, Rim::Farm, true, wheels0); }
    // Bars across the tyres.
    mb.pushSurface(surfaces::Rubber); if (gDetail) for (float e : {-1.0f, 1.0f}) for (int k = 0; k < 2; ++k) { const float r = k ? 0.62f : 0.88f, z = k ? 1.45f : -1.05f, x = e * (k ? 0.77f : 0.84f), w = k ? 0.36f : 0.50f; const int n = k ? 16 : 20; for (int i = 0; i < n; ++i) { mb.pushMatrix(); mb.translate({x, r, z}); mb.rotateX(float(i) * 360.0f / float(n)); mb.translate({0, r + 0.012f, 0}); mb.rotateY(i % 2 ? 28.0f : -28.0f); mb.addBox({(i % 2 ? 0.25f : -0.25f) * w, 0, 0}, {w * 0.55f, 0.055f, 0.07f}, kTyre); mb.popMatrix(); } } mb.popSurface();
}

void combine(MeshBuilder& mb, Rng& rng) {
    const Color paint = rng.chance(0.5f) ? palette::hex("2E7D32") : palette::hex("D6B22A"), dark = palette::hex("2A2C30"); Shape s; s.box = true; s.drop = 0.16f; s.top = Line{{-3.6f, 2.9f}, {-3.3f, 3.25f}, {-0.4f, 3.45f}, {0.9f, 3.35f}, {1.2f, 3.2f}}; s.belt = Line{{-3.6f, 2.0f}, {1.2f, 2.1f}}; s.half = Line{{-3.6f, 1.25f}, {-3.2f, 1.42f}, {1.2f, 1.45f}}; s.sill = Line{{-3.6f, 1.45f}, {-2.6f, 1.05f}, {1.2f, 0.95f}}; s.rail = Line{{-3.6f, 0.9f}, {1.2f, 0.9f}}; s.arches = {{0.55f, 0.95f, 1.12f}};
    Body b(mb, s, gDetail); mb.pushSurface(surfaces::Lacquer); b.skin(paint); mb.popSurface(); well(mb, b, s.arches[0], 0.75f); mb.pushSurface(surfaces::Paint); b.side({-3.2f, 1.7f}, {-1.3f, 1.7f}, {-1.3f, 2.5f}, {-3.2f, 2.5f}, dark, 0.01f, 3); mb.addGroundedBox({0, 3.40f, -0.6f}, {2.3f, 0.45f, 2.2f}, dark);
    mb.pushSurface(surfaces::Glass); mb.addGroundedBox({0, 1.95f, 1.75f}, {1.62f, 1.55f, 1.25f}, kPane); mb.popSurface(); for (float z : {1.15f, 2.36f}) both(mb, {0.80f, 2.72f, z}, {0.09f, 1.6f, 0.09f}, kBlack); mb.addChamferedBox({0, 3.48f, 1.80f}, {1.9f, 0.20f, 1.65f}, 0.1f, paint); both(mb, {0.6f, 3.62f, 2.45f}, {0.25f, 0.13f, 0.08f}, white(0)); mb.addCylinder({0.7f, 3.68f, 1.2f}, 0.07f, 0.06f, 0.18f, 8, lamp(palette::hex("F0932A")), true); for (int i = 0; i < 5; ++i) mb.addBox({-1.45f, 0.65f + 0.32f * float(i), 1.75f}, {0.35f, 0.04f, 0.42f}, kSteel);
    // The header: a feeder, a wide pan, the reel with its tines, and dividers at the ends.
    const float z = 3.55f, W = 2.45f; mb.pushMatrix(); mb.translate({0, 0.95f, 2.5f}); mb.rotateX(24.0f); mb.addBox({}, {1.2f, 0.6f, 1.7f}, paint); mb.popMatrix(); mb.addBox({0, 0.72f, z - 0.35f}, {W * 2, 0.75f, 0.10f}, paint); mb.addBox({0, 0.32f, z + 0.05f}, {W * 2, 0.08f, 0.9f}, dark); both(mb, {W, 0.66f, z + 0.12f}, {0.08f, 0.75f, 1.15f}, paint); both(mb, {W, 0.42f, z + 0.85f}, {0.05f, 0.14f, 0.45f}, paint); mb.pushSurface(surfaces::Metal); mb.pushMatrix(); mb.translate({-W + 0.05f, 0.58f, z - 0.08f}); mb.rotateZ(-90.0f); mb.addCylinder({}, 0.20f, 0.20f, W * 2 - 0.1f, 12, palette::hex("8B9095"), false); mb.popMatrix();
    for (int i = 0; i < 6; ++i) { const float a = float(i) / 6.0f * kTwoPi, y = 1.10f + std::sin(a) * 0.48f, d = z + 0.45f + std::cos(a) * 0.48f; mb.addBox({0, y, d}, {W * 2 - 0.15f, 0.05f, 0.05f}, palette::hex("D8B72C")); if (gDetail) for (int k = 0; k < 16; ++k) mb.addBox({-W + 0.2f + (W * 2 - 0.4f) * float(k) / 15.0f, y - 0.11f, d}, {0.018f, 0.20f, 0.018f}, kSteel); for (float e : {-1.0f, 0.0f, 1.0f}) { mb.pushMatrix(); mb.translate({e * (W - 0.12f), 1.10f, z + 0.45f}); mb.rotateX(-a * kRad2Deg); mb.addBox({0, 0, 0.24f}, {0.04f, 0.04f, 0.48f}, palette::hex("D8B72C")); mb.popMatrix(); } }
    mb.pushMatrix(); mb.translate({1.25f, 3.3f, 0.6f}); mb.rotateX(-82.0f); mb.addCylinder({}, 0.19f, 0.17f, 4.4f, 12, paint, true); mb.popMatrix(); mb.popSurface(); both(mb, {1.05f, 2.2f, -3.62f}, {0.25f, 0.18f, 0.05f}, lamp(palette::hex("C01A17"))); mb.popSurface();
    for (float e : {-1.0f, 1.0f}) { wheel(mb, e * 1.72f, 0.55f, 0.95f, 0.78f, false, Rim::Farm, true, palette::hex("E3C62F")); wheel(mb, e * 1.40f, -2.75f, 0.62f, 0.48f, false, Rim::Farm, true, palette::hex("E3C62F")); }
}

void modern(MeshBuilder& mb, Rng& rng, VehicleKind kind, int32_t seed) {
    const Color any = palette::jitter(pick(rng, kPaints), rng, 0.02f);
    switch (kind) {
        case VehicleKind::Van:        van(mb, rng, rng.chance(0.6f) ? palette::hex("EDEFF0") : any); break;
        case VehicleKind::Pickup:     pickup(mb, rng); break;
        case VehicleKind::Bus:        if (region::uk()) bus(mb, rng, seed % 2 ? palette::hex("B01F1B") : palette::hex("1F5F8C"), seed % 2 != 0); else bus(mb, rng, seed % 2 ? palette::hex("E7EAEC") : palette::hex("C9CED2"), false); break;
        case VehicleKind::SchoolBus:  if (region::uk()) bus(mb, rng, palette::hex("E9EBEC"), false); else schoolBus(mb, rng); break;
        case VehicleKind::Tractor:    farmTractor(mb, rng); break;
        case VehicleKind::Harvester:  combine(mb, rng); break;
        case VehicleKind::PoliceCar:  if (region::uk()) motorcar(mb, rng, Style::Estate, palette::hex("EEF0F1"), {true, false}); else motorcar(mb, rng, Style::Saloon, palette::hex("15171B"), {true, false}); break;
        case VehicleKind::Ambulance:  ambulance(mb, rng); break;
        case VehicleKind::Taxi:       motorcar(mb, rng, Style::Saloon, region::uk() ? palette::hex("141518") : palette::hex("EDB21A"), {false, true}); break;
        case VehicleKind::Hatchback:  motorcar(mb, rng, Style::Hatch, any); break;
        case VehicleKind::Estate:     motorcar(mb, rng, Style::Estate, any); break;
        case VehicleKind::Suv:        motorcar(mb, rng, Style::Suv, any); break;
        case VehicleKind::Sports:     motorcar(mb, rng, Style::Sports, rng.chance(0.4f) ? palette::hex("B3151A") : rng.chance(0.4f) ? palette::hex("D9A514") : any); break;
        case VehicleKind::Motorbike:  motorbike(mb, rng); break;
        case VehicleKind::TractorUnit: tractorUnit(mb, rng); break;
        case VehicleKind::TrailerContainer: case VehicleKind::TrailerTanker: case VehicleKind::TrailerCurtain: case VehicleKind::TrailerTimber: trailer(mb, rng, kind); break;
        case VehicleKind::Truck: case VehicleKind::FireEngine: case VehicleKind::BoxTruck: case VehicleKind::Tipper: case VehicleKind::Tanker: case VehicleKind::Refuse: lorry(mb, rng, kind); break;
        default:                      motorcar(mb, rng, Style::Saloon, any); break;
    }
}
} // namespace

// How much smaller traffic is drawn than it is modelled.
constexpr float kVehicleScale = 0.68f * scale::kStreet;

namespace {
void wheelAt(MeshBuilder& mb, float x, float z, float r, const Color& rim) {
    const size_t from = mb.vertices().size(); mb.pushMatrix(); mb.translate({x, r, z}); mb.rotateZ(90.0f);
    mb.addCylinder({0, -0.015f, 0}, r, r, 0.03f, 16, rim, true, true, palette::shade(rim, 0.12f)); mb.addCylinder({0, -0.03f, 0}, r * 0.24f, r * 0.24f, 0.06f, 8, palette::hex("3A2A1C"), true, true);
    mb.popMatrix(); turns(mb, from, false);
}
void horse(MeshBuilder& mb, const Vec3& at, const Color& coat) {
    mb.pushMatrix(); mb.translate(at); const Color dark = palette::hex("2A1D14");
    mb.addFacetedSphere({0, 0.37f, 0}, {0.095f, 0.115f, 0.24f}, 8, 12, coat); mb.addFacetedSphere({0, 0.38f, -0.17f}, {0.09f, 0.11f, 0.11f}, 7, 10, coat);
    mb.pushMatrix(); mb.translate({0, 0.43f, 0.18f}); mb.rotateX(36.0f); mb.addCylinder({}, 0.066f, 0.045f, 0.25f, 9, coat, true); mb.addBox({0, 0.13f, -0.05f}, {0.018f, 0.25f, 0.045f}, dark); mb.popMatrix();
    mb.pushMatrix(); mb.translate({0, 0.63f, 0.34f}); mb.rotateX(28.0f); mb.addFacetedSphere({0, 0, 0.05f}, {0.038f, 0.045f, 0.10f}, 6, 9, coat); for (float e : {-0.02f, 0.02f}) mb.addBox({e, 0.055f, -0.02f}, {0.014f, 0.04f, 0.012f}, coat); mb.popMatrix();
    int i = 0; for (float x : {-0.055f, 0.055f}) for (float z : {-0.17f, 0.15f}) { mb.pushMatrix(); mb.translate({x, 0.32f, z}); mb.rotateX(180.0f + (++i % 2 ? 14.0f : -14.0f)); mb.addCylinder({}, 0.034f, 0.018f, 0.31f, 7, coat, true); mb.popMatrix(); }
    mb.pushMatrix(); mb.translate({0, 0.42f, -0.26f}); mb.rotateX(200.0f); mb.addCylinder({}, 0.02f, 0.028f, 0.24f, 6, dark, true); mb.popMatrix(); mb.popMatrix();
}
void horseCart(MeshBuilder& mb, Rng& rng, int seed) {
    mb.pushSurface(surfaces::Matt); const Color oak = palette::hex("7A5634"), rim = palette::hex("5A3F27"); const Color coats[] = {palette::hex("5B3A24"), palette::hex("8A6A45"), palette::hex("2E2621"), palette::hex("B8AFA2")};
    horse(mb, {0, 0, 0.46f}, coats[rng.range(0, 4)]);
    for (float e : {-0.13f, 0.13f}) mb.addBox({e, 0.3f, 0.22f}, {0.02f, 0.02f, 0.78f}, rim);
    mb.addBox({0, 0.27f, -0.36f}, {0.36f, 0.03f, 0.66f}, oak); for (float e : {-0.18f, 0.18f}) mb.addBox({e, 0.36f, -0.36f}, {0.02f, 0.15f, 0.66f}, oak); for (float z : {-0.69f, -0.03f}) mb.addBox({0, 0.35f, z}, {0.36f, 0.13f, 0.02f}, oak);
    wheelAt(mb, -0.22f, -0.38f, 0.19f, rim); wheelAt(mb, 0.22f, -0.38f, 0.19f, rim);
    if (seed % 3 == 0) mb.addFacetedSphere({0, 0.42f, -0.38f}, {0.17f, 0.13f, 0.28f}, 6, 10, palette::hex("C9AC57"), 0.12f, &rng); else if (seed % 3 == 1) for (int i = 0; i < 4; ++i) mb.addCylinder({i % 2 ? 0.085f : -0.085f, 0.28f, -0.5f + 0.24f * float(i / 2)}, 0.075f, 0.075f, 0.19f, 10, palette::hex("8A6238"), true); else for (int i = 0; i < 5; ++i) mb.addFacetedSphere({rng.range(-0.1f, 0.1f), 0.33f + 0.03f * float(i), rng.range(-0.55f, -0.2f)}, {0.09f, 0.06f, 0.11f}, 5, 8, palette::hex("BFAE8A"));
    mb.addBox({0, 0.40f, 0.0f}, {0.3f, 0.02f, 0.1f}, oak); mb.addFacetedSphere({0, 0.52f, 0.0f}, {0.065f, 0.11f, 0.055f}, 6, 9, palette::hex("6F5A3B")); mb.addFacetedSphere({0, 0.68f, 0.01f}, Vec3{0.046f}, 7, 9, palette::hex("D9A77E")); mb.addCylinder({0, 0.705f, 0.01f}, 0.075f, 0.07f, 0.012f, 10, palette::hex("5B4630"), true); mb.addCylinder({0, 0.71f, 0.01f}, 0.045f, 0.035f, 0.04f, 9, palette::hex("5B4630"), true);
    mb.popSurface();
}
void vintageCar(MeshBuilder& mb, Rng& rng) {
    const Color paints[] = {palette::hex("1B1D20"), palette::hex("173A2C"), palette::hex("5A1B1B"), palette::hex("22314F"), palette::hex("1B1D20")}; const Color c = paints[rng.range(0, 5)], brass = palette::hex("C2A052"), black = palette::hex("17181A");
    mb.addBox({0, 0.155f, 0}, {0.24f, 0.04f, 0.86f}, black); mb.addBox({0, 0.25f, 0.27f}, {0.2f, 0.16f, 0.28f}, c, palette::shade(c, 0.06f)); mb.pushSurface(surfaces::Metal); mb.addBox({0, 0.25f, 0.42f}, {0.18f, 0.17f, 0.02f}, brass); mb.popSurface();
    mb.addChamferedBox({0, 0.17f, -0.14f}, {0.32f, 0.17f, 0.5f}, 0.03f, c); mb.pushSurface(surfaces::Glass); mb.addChamferedBox({0, 0.34f, -0.14f}, {0.29f, 0.17f, 0.46f}, 0.03f, palette::hex("3E4C55")); mb.popSurface(); for (float x : {-0.145f, 0.145f}) for (float z : {-0.36f, -0.14f, 0.08f}) mb.addGroundedBox({x, 0.33f, z}, {0.02f, 0.19f, 0.022f}, c); mb.addChamferedBox({0, 0.51f, -0.14f}, {0.34f, 0.03f, 0.53f}, 0.03f, black);
    for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.2f, 0.13f, -0.02f}, {0.07f, 0.015f, 0.36f}, black); for (float z : {0.3f, -0.32f}) { mb.addBox({e * 0.2f, 0.235f, z}, {0.085f, 0.018f, 0.24f}, c); wheelAt(mb, e * 0.2f, z, 0.108f, palette::hex("D6CDB4")); mb.pushMatrix(); mb.translate({e * 0.2f, 0.108f, z}); mb.rotateZ(90); mb.addCylinder({0, -0.02f, 0}, 0.118f, 0.118f, 0.04f, 16, black, false); mb.popMatrix(); } mb.addFacetedSphere({e * 0.13f, 0.32f, 0.43f}, {0.035f, 0.035f, 0.03f}, 6, 10, lamp(palette::hex("F2EDD0"))); mb.addBox({e * 0.13f, 0.22f, -0.4f}, {0.03f, 0.03f, 0.02f}, lamp(palette::hex("B32A2A"))); }
    mb.addBox({0, 0.13f, 0.47f}, {0.42f, 0.03f, 0.02f}, palette::hex("8A8E94"));
}
void hoverCar(MeshBuilder& mb, Rng& rng) {
    const Color paints[] = {palette::hex("EEF1F2"), palette::hex("2FA7B8"), palette::hex("D8572F"), palette::hex("3A3F8F"), palette::hex("B9C1C6")}; const Color c = paints[rng.range(0, 5)], glow = palette::hex("6FE3FF").withAlpha(0.0f);
    mb.addFacetedSphere({0, 0.21f, 0}, {0.21f, 0.085f, 0.48f}, 9, 20, c); mb.addFacetedSphere({0, 0.25f, 0.32f}, {0.15f, 0.045f, 0.2f}, 7, 14, palette::shade(c, 0.05f)); mb.pushSurface(surfaces::Glass); mb.addFacetedSphere({0, 0.27f, -0.03f}, {0.145f, 0.12f, 0.27f}, 9, 18, palette::hex("2C3E4C")); mb.popSurface();
    mb.addBox({0, 0.115f, 0}, {0.26f, 0.018f, 0.62f}, glow); for (float e : {-1.0f, 1.0f}) { mb.addBox({e * 0.19f, 0.22f, -0.32f}, {0.05f, 0.10f, 0.22f}, palette::shade(c, 0.1f)); mb.addBox({e * 0.19f, 0.22f, -0.435f}, {0.035f, 0.06f, 0.012f}, palette::hex("FF5A3C").withAlpha(0.0f)); mb.addBox({e * 0.1f, 0.225f, 0.44f}, {0.09f, 0.014f, 0.02f}, palette::hex("F2F8FF").withAlpha(0.0f)); }
}
} // namespace

// Windows are told where in the cabin they are, so that the shader can look inside:
// along or across in the first byte, up in the second, which window and what sort of vehicle in the third.
static void cabin(MeshBuilder& mb, size_t first, VehicleKind kind, int32_t seed) {
    using K = VehicleKind; if (kind == K::Tractor || kind == K::Harvester || kind == K::Motorbike) return;
    const bool bus = kind == K::Bus || kind == K::SchoolBus, cab = kind == K::Van || kind == K::BoxTruck || kind == K::Truck || kind == K::Tipper || kind == K::Tanker || kind == K::Refuse || kind == K::TractorUnit || kind == K::FireEngine || kind == K::Ambulance;
    const uint32_t pane = kPane.packed() & 0xFFFFFFu; const Mat4 back = mb.matrix().inverted(); std::vector<Vertex>& all = mb.changing();
    const auto flank = [](const Vec3& n) { return std::fabs(n.x) > 0.28f && std::fabs(n.x) > std::fabs(n.z) * 1.4f; };
    struct Seen { size_t i; Vec3 p, n; }; std::vector<Seen> glass; float y0 = 1e9f, y1 = -1e9f, z0 = 1e9f, z1 = -1e9f, wide = 0.1f;
    for (size_t i = first; i < all.size(); ++i) if (all[i].surface.material == surfaces::GlassTex && (all[i].color & 0xFFFFFFu) == pane) {
        const Vec3 p = back.transformPoint(all[i].position), o = back.transformPoint(all[i].position + all[i].normal * 0.01f), n = (o - p).normalised(); glass.push_back({i, p, n});
        if (flank(n)) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); wide = std::max(wide, std::fabs(p.x)); }
    }
    if (glass.empty() || y1 <= y0 || z1 <= z0) return; const bool two = bus && y1 > 3.0f, tinted = !cab && !bus && uint32_t(seed) * 2654435761u >> 30 == 0; const auto byte = [](float v) { return uint8_t(clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    for (const Seen& g : glass) {
        const int which = flank(g.n) ? (g.n.x > 0 ? 1 : 0) : g.n.y > 0.965f ? 4 : false ? (g.n.x > 0 ? 1 : 0) : g.n.z > 0 ? 2 : 3; Surface& s = all[g.i].surface; const float t = clampf((g.p.z - z0) / (z1 - z0), 0.0f, 1.0f);
        const float along = which >= 2 ? g.p.x / (wide * 1.2f) : bus ? g.p.z / 6.0f : (cab ? lerpf(-0.36f, 0.62f, t) : lerpf(-1.18f, 0.62f, t)) / 1.4f; const float up = two ? (g.p.y > 2.6f ? (g.p.y - 2.78f) / 0.88f : (g.p.y - 1.32f) / 0.86f) : (g.p.y - y0) / (y1 - y0);
        s.roughness = byte(along * 0.5f + 0.5f); s.metalness = byte(up); s.specular = uint8_t(which * 32 + (bus ? 16 : 0) + (gCrewed ? 8 : 0) + (tinted ? 4 : 0) + (region::uk() ? 2 : 0) + (cab ? 1 : 0)); s.material = surfaces::CabinTex;
    }
}

void build(MeshBuilder& mb, VehicleKind kind, int32_t seed, int detail) {
    gDetail = detail; gWheels.clear(); gSpokes = 5; gMake = makeOf(kind, seed); gElectric = electric(kind, seed); gSport = sporty(kind, seed); struct Plain { MeshBuilder& m; int was; ~Plain() { m.setRooms(was); } } plain{mb, mb.rooms()}; mb.setRooms(0);      // no offices behind a windscreen
    Rng rng(seed);
    // Vehicles are modelled at something close to a tile long because that is
    // the easy scale to draw them at, but a car that nearly fills its lane
    // reads as squashed and leaves no road showing. Everything is built at
    // full size and then stood down to the scale traffic actually looks right
    // at against buildings and a kerb.
    mb.pushMatrix();
    mb.scale(0.68f * scale::inPlot());
    // Car bodywork is clear-coated: smoother than a wall, and it catches a
    // highlight, which is most of what makes traffic read as traffic.
    mb.pushSurface(surfaces::Paint);
    if (kind == VehicleKind::HorseCart) horseCart(mb, rng, seed);
    else if (kind == VehicleKind::VintageCar) vintageCar(mb, rng);
    else if (kind == VehicleKind::HoverCar) hoverCar(mb, rng);
    else { mb.pushMatrix(); mb.scale(kRawMetre); const size_t first = mb.vertices().size(); modern(mb, rng, kind, seed); cabin(mb, first, kind, seed); mb.popMatrix(); }
    mb.popSurface();
    mb.popMatrix();
}

int makes() { return kMakeCount; }
int32_t seedOf(VehicleKind kind, int variant) { return 3000 + int(kind) * 131 + variant * 17; }
// Two runs of the eight makes to a kind: the first burn something, the second plug in. One make has only ever done the second.
bool electric(VehicleKind kind, int32_t seed) {
    switch (kind) { case VehicleKind::Car: case VehicleKind::Hatchback: case VehicleKind::Estate: case VehicleKind::Suv: case VehicleKind::Sports: case VehicleKind::Pickup: case VehicleKind::Taxi: case VehicleKind::Van: case VehicleKind::Bus: case VehicleKind::BoxTruck: case VehicleKind::Refuse: break; default: return false; }
    return (kind != VehicleKind::Bus && kMakes[size_t(makeOf(kind, seed))].grille == Grille::None) || (((seed - 3000 - int(kind) * 131) / 17 + 80000) / kMakeCount) % 2 == 1;
}
bool sporty(VehicleKind kind, int32_t seed) { switch (kind) { case VehicleKind::Sports: return true; case VehicleKind::Car: case VehicleKind::Hatchback: case VehicleKind::Suv: case VehicleKind::Estate: { const int m = makeOf(kind, seed); return (m + int(kind)) % 3 == 0; } default: return false; } }
const char* modelOf(VehicleKind kind, int make) { const int k = kind == VehicleKind::Hatchback ? 1 : kind == VehicleKind::Estate ? 2 : kind == VehicleKind::Suv ? 3 : kind == VehicleKind::Sports ? 4 : 0; return kMakes[size_t(make % kMakeCount)].models[k]; }
int makeOf(VehicleKind kind, int32_t seed) { return int(uint32_t(seed / 17 + int(kind) * 3) % uint32_t(kMakeCount)); }
const char* makeName(int make) { return kMakes[size_t(make % kMakeCount)].name; }
Color makeColour(int make) { return kMakes[size_t(make % kMakeCount)].accent; }
int32_t seedFor(VehicleKind kind, int make, int which) { for (int k = 0; k < kMakeCount; ++k) { const int32_t s = seedOf(kind, k + kMakeCount * which); if (makeOf(kind, s) == make) return s; } return seedOf(kind, 0); }

const std::vector<Wheel>& turning() { return gWheels; }

float length(VehicleKind kind) {
    // Scaled with the mesh, because this is what spacing and queueing use.
    return rawLength(kind) * kVehicleScale;
}

float rawLength(VehicleKind kind) {
    switch (kind) {
        case VehicleKind::HorseCart:  return 1.5f;
        case VehicleKind::VintageCar: case VehicleKind::HoverCar: return 0.94f;
        default:                      return metres(kind) * kRawMetre;
    }
}

} // namespace cityscape::vehiclemesh
