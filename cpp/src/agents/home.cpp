// Home: a house on two storeys with stairs, or a flat up in a block. A bathroom
// that gets used, a bed to sleep in, a wardrobe, a kitchen, the television with
// a game to play on it, and somebody to ask round.
#include "agents/furniture.h"
#include "agents/indoors.h"
#include "world/region.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
using namespace indoor;
namespace {
constexpr float kRise = 2.9f, kFoot = 3.2f, kHead = 7.4f, kRail = -3.5f;      // the stairs: height, both ends, and the banister
const Color kGlowOff = palette::hex("0B0D10");
Color lit(const char* c) { return palette::hex(c).withAlpha(0.0f); }

// Pictures for the television, 1.24 by 0.70 metres, a few for each channel.
constexpr int kFrames = 8;
}
void televised(MeshBuilder& mb, int channel, int f) {
    const float t = float(f) / float(kFrames), a = t * kTwoPi; const auto box = [&](float x, float y, float w, float h, const char* c, float z = 0.004f) { const float l = std::max(-0.62f, x - w * 0.5f), r = std::min(0.62f, x + w * 0.5f), b = std::max(-0.35f, y - h * 0.5f), u = std::min(0.35f, y + h * 0.5f); if (r > l && u > b) mb.addBox({(l + r) * 0.5f, (b + u) * 0.5f, z}, {r - l, u - b, 0.002f}, lit(c)); };
    const auto disc = [&](float x, float y, float r, const char* c, float z) { for (int i = -4; i <= 4; ++i) { const float v = float(i) / 4.5f; box(x, y + v * r, 2 * r * std::sqrt(1 - v * v), r * 0.235f, c, z); } };
    switch (channel) {
        case 1: { box(0, 0, 1.24f, 0.70f, "3F9A45"); for (int i = 0; i < 6; ++i) box(-0.52f + 0.207f * float(i), 0, 0.10f, 0.70f, "48A84E", 0.006f); box(0, 0, 0.012f, 0.70f, "F2F5EE", 0.008f); box(0, 0.31f, 1.24f, 0.012f, "F2F5EE", 0.008f); box(0, -0.31f, 1.24f, 0.012f, "F2F5EE", 0.008f); for (float e : {-1.0f, 1.0f}) { box(e * 0.56f, 0, 0.012f, 0.32f, "F2F5EE", 0.008f); }
            for (int i = 0; i < 14; ++i) { const float x = -0.5f + 0.077f * float(i) + 0.05f * std::sin(a + float(i) * 1.7f), y = 0.22f * std::sin(float(i) * 2.3f) + 0.04f * std::cos(a + float(i)); box(x, y, 0.028f, 0.042f, i % 2 ? "2A62C8" : "D8322A", 0.010f); box(x, y + 0.032f, 0.018f, 0.020f, "E0B08A", 0.010f); box(x + 0.008f * std::sin(a * 2), y - 0.032f, 0.022f, 0.022f, "F2F2F2", 0.010f); }
            disc(0.42f * std::sin(a), 0.16f * std::sin(a * 2), 0.014f, "FFFFFF", 0.012f); box(-0.47f, 0.27f, 0.24f, 0.055f, "14203A", 0.012f); words(mb, "2 - 1", {-0.47f, 0.27f, 0.014f}, 0.034f, lit("FFFFFF")); break; }
        case 2: { box(0, 0, 1.24f, 0.70f, "173A78"); for (int i = 0; i < 5; ++i) box(-0.5f + 0.25f * float(i) + 0.05f * t, 0.08f, 0.03f, 0.5f, "2453A2", 0.006f); disc(-0.34f, 0.12f, 0.15f, "4C8FD8", 0.008f); box(-0.34f, 0.12f, 0.30f, 0.012f, "BFDCF6", 0.010f); box(-0.34f, 0.12f, 0.012f, 0.30f, "BFDCF6", 0.010f);
            box(0.16f, -0.08f, 0.26f, 0.20f, "2B2E3A", 0.010f); box(0.16f, -0.05f, 0.07f, 0.14f, "F4F4F4", 0.012f); box(0.16f, -0.07f, 0.022f, 0.12f, "B8322A", 0.014f); disc(0.16f, 0.10f, 0.075f, "E3B48C", 0.012f); box(0.16f, 0.165f, 0.15f, 0.045f, "3A2618", 0.014f); for (float e : {-0.028f, 0.028f}) box(0.16f + e, 0.115f, 0.014f, 0.012f, "1A1A1A", 0.014f); box(0.16f, 0.058f, 0.034f, f % 2 ? 0.016f : 0.005f, "8A3A34", 0.014f);
            box(0, -0.20f, 1.24f, 0.08f, "0E2450", 0.016f); box(0, -0.29f, 1.24f, 0.10f, "C0282A", 0.016f); words(mb, "CITY NEWS", {0, -0.29f, 0.018f}, 0.052f, lit("FFFFFF")); break; }
        case 3: { static const char* sky[] = {"3A2A5C", "7A3A66", "C25A54", "EE8E4A", "F8C468"}; for (int i = 0; i < 5; ++i) box(0, 0.30f - 0.10f * float(i), 1.24f, 0.102f, sky[i]); disc(0.18f, -0.06f, 0.11f, "FFE9A8", 0.006f); for (int i = 0; i < 9; ++i) box(-0.56f + 0.14f * float(i), -0.10f, 0.145f, 0.08f + 0.05f * float((i * 5) % 4), "4A2A4E", 0.008f); box(0, -0.25f, 1.24f, 0.20f, "2A2028", 0.010f); for (int i = 0; i < 6; ++i) box(-0.70f + 0.24f * (float(i) + t), -0.27f, 0.12f, 0.012f, "F0D48A", 0.012f);
            const float y = -0.185f + 0.004f * std::sin(a * 2); box(-0.12f, y, 0.36f, 0.06f, "A81E24", 0.014f); box(-0.13f, y + 0.05f, 0.19f, 0.05f, "2A3440", 0.014f); for (float e : {-0.24f, 0.0f}) disc(e, y - 0.035f, 0.032f, "111111", 0.016f); box(0, 0.32f, 1.24f, 0.07f, "000000", 0.018f); box(0, -0.32f, 1.24f, 0.07f, "000000", 0.018f); break; }
        case 4: { box(0, 0, 1.24f, 0.70f, "7ED3F4"); box(0, -0.26f, 1.24f, 0.20f, "6CC24A", 0.006f); disc(0.44f, 0.22f, 0.08f, "FFE14A", 0.006f); for (float x : {-0.42f, 0.10f}) { disc(x + 0.06f * t, 0.20f, 0.05f, "FFFFFF", 0.008f); disc(x + 0.06f + 0.06f * t, 0.22f, 0.06f, "FFFFFF", 0.008f); }
            const float h = std::fabs(std::sin(a)) * 0.16f, sx = -0.1f, sy = -0.10f + h, fat = 1.0f + 0.12f * std::cos(a * 2); disc(sx, sy, 0.12f * fat, "A44AD0", 0.012f); for (float e : {-0.045f, 0.045f}) { disc(sx + e, sy + 0.04f, 0.034f, "FFFFFF", 0.014f); disc(sx + e + 0.008f, sy + 0.04f, 0.015f, "15151A", 0.016f); } box(sx, sy - 0.045f, 0.08f, 0.022f, "F0708A", 0.014f); for (float e : {-0.05f, 0.05f}) box(sx + e, sy + 0.14f, 0.014f, 0.07f, "7A2FA4", 0.010f); disc(sx, -0.24f, 0.09f, "4F9A34", 0.008f);
            for (int i = 0; i < 3; ++i) box(0.25f + 0.13f * float(i), -0.13f, 0.03f, 0.09f, "D8483A", 0.010f), disc(0.25f + 0.13f * float(i), -0.07f, 0.035f, i % 2 ? "FFD24A" : "FF8AB4", 0.012f); break; }
        default: box(0, 0, 1.24f, 0.70f, "101A34"); for (int i = 0; i < 30; ++i) box(-0.60f + 0.0411f * float((i * 11) % 30), -0.33f + 0.0227f * float((i * 7) % 30), 0.005f, 0.005f, "6E86B8", 0.005f); break;
    }
}
namespace {
void telly(MeshBuilder& mb, const Vec3& at, float yaw) { Piece p(mb, at, yaw); mb.pushSurface(surfaces::Matt); mb.addChamferedBox({0, 0.10f, 0.20f}, {1.7f, 0.36f, 0.38f}, 0.02f, kWood); for (float x : {-0.56f, 0.0f, 0.56f}) mb.addBox({x, 0.28f, 0.394f}, {0.53f, 0.31f, 0.012f}, palette::shade(kWood, 0.10f)); legs(mb, 1.6f, 0.34f, 0.10f, 0.04f, kDark, 0.20f); mb.addChamferedBox({0.55f, 0.46f, 0.22f}, {0.30f, 0.07f, 0.22f}, 0.02f, kDark); mb.addBox({0.62f, 0.495f, 0.332f}, {0.02f, 0.01f, 0.004f}, lit("58D26A")); mb.addBox({0, 0.52f, 0.10f}, {0.30f, 0.12f, 0.05f}, kDark); mb.addGroundedBox({0, 0.46f, 0.14f}, {0.55f, 0.02f, 0.22f}, kDark); mb.addBox({0, 0.95f, 0.10f}, {1.30f, 0.76f, 0.045f}, kDark); mb.addBox({0, 0.95f, 0.124f}, {1.25f, 0.71f, 0.004f}, kGlowOff); mb.popSurface(); }
} // namespace

Indoors::Kind Indoors::insideOf(const BuildingDef& d) {
    using A = BuildingArchetype; if (d.id == "bank") return Kind::Bank; if (d.id == "cinema" || d.id == "multiplex") return Kind::Cinema; if (d.id == "bowling") return Kind::Bowling; if (d.id == "gym") return Kind::Gym; if (d.id == "arcade") return Kind::Arcade; if (d.id == "airport_terminal") return Kind::Airport; if (d.id == "train_station") return Kind::Station; if (d.archetype == A::Church) return d.age <= 2 && d.id != "monastery" ? Kind::Church : Kind::Count; if (d.archetype == A::Factory && d.jobs > 0 && d.category != BuildCategory::Power && d.category != BuildCategory::WaterWorks) return Kind::Factory; if (d.id == "airport_hotel" || d.id == "car_park" || d.age > 3) return Kind::Count;
    if (d.archetype == A::Cottage || d.archetype == A::House || d.archetype == A::Townhouse) return d.residents > 0 && d.id.rfind("grow_res", 0) == 0 ? Kind::Home : Kind::Count;
    if (d.archetype == A::ApartmentBlock || (d.archetype == A::Tower && d.residents > 0)) return Kind::Flats;
    if (d.archetype == A::OfficeBlock || (d.archetype == A::Tower && d.jobs > 0) || d.archetype == A::CivicHall || d.archetype == A::PoliceStation || d.archetype == A::FireStation) return d.jobs > 0 && d.id != "space_centre" && d.id != "army_base" && d.id != "air_base" && d.id != "naval_yard" ? Kind::Office : Kind::Count;
    if (d.archetype == A::SchoolBlock) return Kind::School;
    return Kind::Count;
}

float Indoors::under(const Vec3& p) const {
    if (kind_ != Kind::Home || flat_) return 0; if (p.x < kRail && p.z > kFoot && p.z < kHead) return kRise * (p.z - kFoot) / (kHead - kFoot); return floor_ ? kRise : 0.0f;
}

int Indoors::thing(uint64_t key, const std::function<void(MeshBuilder&)>& build) { key |= 1ull << 63; if (const auto it = bodies_.find(key); it != bodies_.end()) return it->second; return bodies_[key] = batch_.add([&](MeshBuilder& mb) { build(mb); }); }

// --- the rooms --------------------------------------------------------------------

void Indoors::house(uint32_t seed) {
    Rng rng(int32_t(seed & 0x7FFFFFFF)); blocks_.clear(); seats_.clear(); spots_.clear(); things_.clear(); beds_.clear(); W_ = 9; D_ = 10; H_ = 2.65f; doorX_ = -2.75f; const float hw = 4.5f;
    static const char* paints[] = {"E9E2D2", "DDE4DC", "E6DAD0", "DCE1E8"}; static const char* fabric[] = {"4E6E86", "7A4A3E", "5E7257", "8A7A62"}; const Color paint = palette::hex(paints[seed % 4u]), cloth = palette::hex(fabric[(seed >> 4) % 4u]), oak = palette::hex((seed >> 6) % 2u ? "A87646" : "8A6240");
    const Solid solid_ = [&](float x, float z, float w, float d, float tall) { block(x, z, w, d, tall); };
    // --- downstairs
    MeshBuilder mb, up, top; for (MeshBuilder* m : {&mb, &up, &top}) m->scale(M);
    boards(mb, -hw, 0, hw, 5.2f, oak, rng); boards(mb, -hw, 5.2f, -2.0f, D_, oak, rng); tiles(mb, -2.0f, 5.2f, hw, D_, 0.5f, palette::hex("D8D4CA"), palette::hex("C8C3B6"), rng); mb.pushSurface(surfaces::Plaster);
    Walls w{mb, H_, paint, kWhite, solid_}; w.glazed(-hw, -0.1f, doorX_ - 0.5f, -0.1f, 1.0f, 2.1f, {}); w.glazed(doorX_ + 0.5f, -0.1f, hw, -0.1f, 0.75f, 2.2f, {{-0.6f, 3.2f}}); w.stretch(doorX_ - 0.5f, -0.1f, doorX_ + 0.5f, -0.1f, 2.1f, H_); w.glazed(hw + 0.07f, -0.2f, hw + 0.07f, D_, 1.0f, 2.1f, {{6.4f, 8.4f}}); w.glazed(-hw, D_ + 0.07f, hw, D_ + 0.07f, 1.0f, 2.1f, {{-1.6f, -0.2f}}); { Walls tall = w; tall.H = kRise; tall.run(-hw - 0.07f, -0.2f, -hw - 0.07f, D_ + 0.2f, {}, false); }
    w.run(-2.0f, 0, -2.0f, D_, {{1.9f, 2.9f}, {7.7f, 8.7f}}); w.run(-2.0f, 5.2f, hw, 5.2f, {{0.4f, 2.0f}}); mb.popSurface(); door(mb, {doorX_, 0, -0.08f}, 0, 0.92f, palette::hex((seed >> 8) % 2u ? "2F5A6E" : "8C2F2A"));
    mb.addFlatQuad({doorX_, 0.008f, 0.55f}, 0.8f, 0.5f, palette::hex("5A4634"));
    // The living room.
    const float tz = 2.7f; telly_ = {hw - 0.135f, 0.95f, tz}; tellyFace_ = -90; telly(mb, {hw, 0, tz}, -90); block(hw - 0.2f, tz, 0.42f, 1.75f, 1.35f); rug(mb, {1.9f, 0, tz}, 2.5f, 2.6f, cloth); sofa(mb, {0.15f, 0, tz}, 90, 2.3f, cloth); block(0.6f, tz, 0.92f, 2.3f, 0.85f); for (float e : {-0.65f, 0.0f, 0.65f}) { seats_.push_back({{0.72f, 0.45f, tz + e}, 90, {1.32f, 0, tz + e}}); } sofa_ = 1; things_.push_back({{0.6f, 0, tz}, Off, 0, {}, 0, 0});
    table(mb, {2.15f, 0, tz}, 0.62f, 1.05f, 0.40f, kWood); block(2.15f, tz, 0.62f, 1.05f, 0.5f); mb.addGroundedBox({2.1f, 0.40f, tz + 0.2f}, {0.20f, 0.02f, 0.27f}, palette::hex("B23A2C")); mb.addCylinder({2.2f, 0.40f, tz - 0.25f}, 0.036f, 0.036f, 0.09f, 12, kWhite, false);
    bookcase(mb, {-1.94f, 0, 4.1f}, 90, 1.3f, 1.85f, rng); block(-1.78f, 4.1f, 0.32f, 1.3f, 1.9f); plant(mb, {4.05f, 0, 0.5f}, 1.35f, rng); block(4.05f, 0.5f, 0.42f, 0.42f, 1.3f); picture(mb, {3.2f, 1.55f, 5.13f}, 180, 1.0f, 0.7f, rng); armchair(mb, {3.0f, 0, 5.12f}, 200, palette::hex("B98E5E")); block(2.9f, 4.65f, 1.0f, 0.95f, 0.85f); for (float x : {-0.75f, 3.35f}) for (int k = 0; k < 5; ++k) mb.addGroundedBox({x + 0.07f * float(k) - 0.14f, 0.35f, 0.06f + (k % 2 ? 0.03f : 0.0f)}, {0.075f, 1.95f, 0.04f}, palette::shade(cloth, k % 2 ? 0.22f : 0.12f));
    things_.push_back({{hw - 0.4f, 0, tz}, Telly, 1.6f, {}, 0, 0}); things_.push_back({{-3.2f, 0, 0.2f}, Leave, 1.0f, {}, 0, 0});
    // The hall, with a telephone.
    mb.pushSurface(surfaces::Matt); mb.addChamferedBox({-2.2f, 0.74f, 3.55f}, {0.30f, 0.04f, 0.75f}, 0.02f, kWood); for (float e : {-0.32f, 0.32f}) mb.addGroundedBox({-2.2f, 0, 3.55f + e}, {0.26f, 0.74f, 0.04f}, kWood); mb.addChamferedBox({-2.2f, 0.78f, 3.45f}, {0.16f, 0.06f, 0.20f}, 0.02f, palette::hex("8C2F2A")); mb.addBox({-2.2f, 0.87f, 3.45f}, {0.05f, 0.035f, 0.24f}, palette::hex("7A2622")); for (float e : {-0.10f, 0.10f}) mb.addBox({-2.2f, 0.855f, 3.45f + e}, {0.055f, 0.05f, 0.05f}, palette::hex("7A2622")); mb.popSurface(); block(-2.2f, 3.55f, 0.3f, 0.75f, 0.9f); things_.push_back({{-2.2f, 0, 3.55f}, Phone, 1.0f, {}, 0, 0}); picture(mb, {-2.075f, 1.6f, 3.6f}, -90, 0.6f, 0.45f, rng);
    // The kitchen.
    kitchen(mb, {2.2f, 0, D_}, 180, 4.2f, palette::hex((seed >> 10) % 2u ? "5E7A72" : "D9D4C6")); block(2.2f, D_ - 0.33f, 4.2f, 0.70f, 1.0f); things_.push_back({{3.95f, 0, D_ - 0.6f}, Fridge, 1.15f, {3.95f, 0, D_ - 1.15f}, 0, 0}); things_.push_back({{2.55f, 0, D_ - 0.6f}, Cooker, 1.15f, {2.7f, 0, D_ - 0.98f}, 0, 0});
    table(mb, {0.6f, 0, 7.3f}, 1.35f, 0.85f, 0.74f, kWood); block(0.6f, 7.3f, 1.35f, 0.85f, 0.8f); for (float e : {-1.0f, 1.0f}) for (float x : {0.27f, 0.93f}) { chair(mb, {x, 0, 7.3f + e * 0.62f}, e > 0 ? 180.0f : 0.0f, kWood); block(x, 7.3f + e * 0.64f, 0.42f, 0.42f, 0.9f); seats_.push_back({{x, 0.445f, 7.3f + e * 0.62f}, e > 0 ? 180.0f : 0.0f, {x, 0, 7.3f + e * 1.12f}}); } mb.addCylinder({0.6f, 0.74f, 7.3f}, 0.15f, 0.19f, 0.06f, 18, palette::hex("E4DCCB"), true); for (int i = 0; i < 5; ++i) mb.addFacetedSphere({0.6f + 0.08f * std::cos(float(i) * 1.26f), 0.83f, 7.3f + 0.08f * std::sin(float(i) * 1.26f)}, {0.045f, 0.043f, 0.045f}, 7, 10, palette::hex(i % 2 ? "C23A24" : "E8A01E"));
    // The stairs: a solid flight with a string and a banister, up along the outside wall.
    const int steps = 16; const float go = (kHead - kFoot) / float(steps), rise = kRise / float(steps); mb.pushSurface(surfaces::Matt); for (int i = 0; i < steps; ++i) { const float z = kFoot + go * float(i), y = rise * float(i + 1); mb.addBox({-4.02f, y * 0.5f - 0.02f, z + go * 0.5f}, {0.96f, y - 0.04f, go}, kWhite); mb.addBox({-4.02f, y - 0.02f, z + go * 0.5f - 0.015f}, {0.98f, 0.04f, go + 0.03f}, oak); mb.addBox({-4.02f, y + 0.004f, z + go * 0.5f}, {0.62f, 0.008f, go}, cloth); mb.addGroundedBox({kRail - 0.04f, y, z + go * 0.5f}, {0.03f, 0.88f, 0.03f}, kWhite); } for (int i = 0; i < steps * 2; ++i) { const float u = (float(i) + 0.5f) / float(steps * 2); mb.addBox({kRail - 0.04f, kRise * u + 0.96f, kFoot + (kHead - kFoot) * u}, {0.06f, 0.11f, go * 0.5f + 0.01f}, oak); } mb.addGroundedBox({kRail - 0.04f, 0, kFoot - 0.03f}, {0.09f, 1.12f, 0.09f}, oak); mb.popSurface();
    block(kRail - 0.02f, (kFoot + kHead) * 0.5f, 0.08f, kHead - kFoot, 1.0f); block(-4.02f, kHead + 0.03f, 1.0f, 0.10f, H_);
    for (const auto& s : {Spot{{1.4f, 0, 0.75f}, 180, 0}, {{-2.75f, 0, 4.4f}, 0, 0}, {{1.2f, 0, 5.9f}, 0, 0}, {{2.6f, 0, 8.9f}, 0, 0}, {{-0.9f, 0, 8.9f}, 0, 0}, {{-1.0f, 0, 1.4f}, 60, 0}}) spots_.push_back(s);
    chart(); storey_[0] = {blocks_, open_}; blocks_.clear();

    // --- upstairs
    up.translate({0, kRise, 0}); const float slab = kRise - H_; const auto floorAt = [&](float x0, float z0, float x1, float z1) { up.addBox({(x0 + x1) * 0.5f, -slab * 0.5f - 0.006f, (z0 + z1) * 0.5f}, {x1 - x0, slab, z1 - z0}, kWhite.withAlpha(0.72f)); }; floorAt(-hw, 0, -3.52f, kFoot); floorAt(-hw, kHead, -3.52f, D_); floorAt(-3.52f, 0, hw, D_);
    boards(up, -hw, 0, -2.0f, kFoot, oak, rng); boards(up, -3.5f, kFoot, -2.0f, kHead, oak, rng); boards(up, -hw, kHead, -2.0f, D_, oak, rng); up.pushSurface(surfaces::Cloth); up.addFlatQuad({1.25f, 0.003f, 2.3f}, 6.5f, 4.6f, palette::hex("B9AE9C")); up.addFlatQuad({1.25f, 0.003f, 8.7f}, 6.5f, 2.6f, palette::hex("7F8FA0")); up.popSurface(); tiles(up, -2.0f, 4.6f, hw, 7.4f, 0.33f, palette::hex("E6EAE8"), palette::hex("7FA3AC"), rng, 0.004f);
    up.pushSurface(surfaces::Plaster); Walls u{up, H_, paint, kWhite, solid_}; u.glazed(-hw, -0.1f, hw, -0.1f, 0.85f, 2.1f, {{-3.4f, -2.4f}, {0.0f, 2.4f}}); u.glazed(hw + 0.07f, -0.2f, hw + 0.07f, D_, 1.45f, 2.1f, {{5.4f, 6.4f}}); u.glazed(-hw, D_ + 0.07f, hw, D_ + 0.07f, 0.9f, 2.1f, {{0.6f, 2.4f}}); u.run(-hw - 0.07f, -0.2f, -hw - 0.07f, D_ + 0.2f, {}, false); u.run(-2.0f, 0, -2.0f, D_, {{2.4f, 3.4f}, {5.5f, 6.4f}, {8.4f, 9.4f}}); u.run(-2.0f, 4.6f, hw, 4.6f); u.run(-2.0f, 7.4f, hw, 7.4f); up.popSurface();
    up.pushSurface(surfaces::Matt); for (float z = kFoot; z <= kHead; z += 0.14f) up.addGroundedBox({kRail + 0.02f, 0, z}, {0.03f, 0.90f, 0.03f}, kWhite); up.addBox({kRail + 0.02f, 0.93f, (kFoot + kHead) * 0.5f}, {0.07f, 0.06f, kHead - kFoot + 0.1f}, oak); for (float x = -hw + 0.08f; x < kRail; x += 0.14f) up.addGroundedBox({x, 0, kFoot - 0.02f}, {0.03f, 0.90f, 0.03f}, kWhite); up.addBox({-4.0f, 0.93f, kFoot - 0.02f}, {1.0f, 0.06f, 0.07f}, oak); up.popSurface();
    block(kRail + 0.02f, (kFoot + kHead) * 0.5f, 0.08f, kHead - kFoot, 1.0f); block(-4.0f, kFoot - 0.03f, 1.0f, 0.10f, 1.0f);
    // The bedroom.
    bedFor(up, {hw, 0, 2.3f}, -90, 1.6f, cloth); block(hw - 1.05f, 2.3f, 2.1f, 1.75f, 0.7f); for (float e : {-1.15f, 1.15f}) { bedside(up, {hw, 0, 2.3f + e}, -90); block(hw - 0.22f, 2.3f + e, 0.44f, 0.46f, 0.9f); } beds_ = {{hw - 1.10f, 0.0f, 1.9f}, {hw - 1.10f, 0.0f, 2.7f}}; cover_ = cloth; things_.push_back({{hw - 1.6f, 0, 2.3f}, BedDo, 1.7f, {hw - 2.45f, 0, 2.3f}, 0, 1}); wardrobe(up, {0.2f, 0, 4.54f}, 180, 2.0f); block(0.2f, 4.24f, 2.0f, 0.62f, 2.1f); things_.push_back({{0.2f, 0, 4.1f}, Wardrobe, 1.25f, {0.2f, 0, 3.45f}, 0, 1}); rug(up, {1.0f, 0.003f, 2.2f}, 1.5f, 2.2f, palette::hex("8A5A54")); picture(up, {hw - 0.01f, 1.65f, 2.3f}, -90, 1.1f, 0.6f, rng); up.pushSurface(surfaces::Matt); up.addChamferedBox({-1.6f, 0, 1.0f}, {0.46f, 0.82f, 1.1f}, 0.02f, kWood); for (int r = 0; r < 3; ++r) { up.addBox({-1.362f, 0.18f + 0.25f * float(r), 1.0f}, {0.012f, 0.22f, 1.0f}, palette::shade(kWood, 0.1f)); up.addBox({-1.35f, 0.18f + 0.25f * float(r), 1.0f}, {0.02f, 0.02f, 0.2f}, kSteel); } up.popSurface(); block(-1.68f, 1.0f, 0.5f, 1.1f, 0.9f);
    // The bathroom.
    toilet(up, {0.0f, 0, 4.67f}, 0); block(0.0f, 5.0f, 0.44f, 0.66f, 0.8f); things_.push_back({{0.0f, 0, 5.1f}, Toilet, 1.1f, {0.0f, 0.40f, 5.10f}, 0, 1}); basin(up, {1.6f, 0, 4.67f}, 0); block(1.6f, 4.9f, 0.86f, 0.50f, 1.0f); things_.push_back({{1.6f, 0, 4.9f}, Basin, 1.15f, {1.6f, 0, 5.40f}, 180, 1}); bath(up, {3.5f, 0, 7.33f}, 180); block(3.5f, 6.95f, 1.75f, 0.78f, 0.6f); things_.push_back({{3.6f, 0, 6.9f}, Shower, 1.35f, {4.05f, 0.16f, 6.95f}, 180, 1}); curtain_ = {3.5f, kRise, 6.59f}; up.pushSurface(surfaces::Cloth); up.addFlatQuad({2.6f, 0.016f, 6.1f}, 0.9f, 0.55f, palette::hex("5B8C98")); up.popSurface();
    // The spare room: a bed, a desk and shelves.
    bedFor(up, {-0.9f, 0, 7.46f}, 0, 0.9f, palette::hex("3C6E9E")); block(-0.9f, 8.5f, 1.0f, 2.05f, 0.7f); table(up, {2.9f, 0, 7.85f}, 1.4f, 0.7f, 0.74f, kWood); block(2.9f, 7.85f, 1.4f, 0.7f, 1.1f); up.addBox({2.9f, 1.02f, 7.72f}, {0.60f, 0.36f, 0.03f}, kDark); up.addBox({2.9f, 1.02f, 7.737f}, {0.56f, 0.32f, 0.004f}, lit("8FC4E8")); up.addBox({2.9f, 0.80f, 7.72f}, {0.05f, 0.12f, 0.04f}, kDark); up.addBox({2.9f, 0.75f, 8.0f}, {0.44f, 0.02f, 0.15f}, kDark); chair(up, {2.9f, 0, 8.45f}, 180, kWood); block(2.9f, 8.45f, 0.42f, 0.42f, 0.9f); bookcase(up, {hw, 0, 9.0f}, -90, 1.4f, 1.9f, rng); block(hw - 0.15f, 9.0f, 0.32f, 1.4f, 1.95f); picture(up, {0.8f, 1.5f, 7.47f}, 0, 0.7f, 0.5f, rng);
    // What shuts the storeys off: only the one overhead has a ceiling of its own.
    top.translate({0, kRise, 0}); top.pushSurface(surfaces::Matt); top.addQuad({-hw - 0.2f, H_, -0.2f}, {hw + 0.2f, H_, -0.2f}, {hw + 0.2f, H_, D_ + 0.2f}, {-hw - 0.2f, H_, D_ + 0.2f}, palette::hex("ECEAE4")); top.popSurface(); for (const Vec3& p : {Vec3{1.2f, H_, 2.3f}, {1.2f, H_, 6.0f}, {1.2f, H_, 8.7f}, {-3.0f, H_, 2.0f}}) ceilingLamp(top, p); for (const Vec3& p : {Vec3{1.6f, H_ - kRise, 2.7f}, {0.6f, H_ - kRise, 7.3f}, {-2.75f, H_ - kRise, 2.0f}}) ceilingLamp(top, p);
    floor_ = 1; const float dx = doorX_; doorX_ = -2.75f; chart(); storey_[1] = {blocks_, open_}; floor_ = 0; doorX_ = dx; blocks_ = storey_[0].blocks; open_ = storey_[0].open; mb.toMesh(room_); up.toMesh(upper_); top.toMesh(ceiling_);
}

void Indoors::layFlat(bool from) {
    Rng rng(int32_t(seed_ & 0x7FFFFFFF)); flat_ = true; blocks_.clear(); seats_.clear(); spots_.clear(); things_.clear(); beds_.clear(); W_ = 11; D_ = 10; H_ = 2.7f; doorX_ = 0.2f; const float hw = 5.5f; friend_ = -1; people_.clear();
    static const char* fabric[] = {"3F5F7A", "6E4A5E", "4F6E5A", "A8683A"}; const Color paint = palette::hex("ECE9E2"), cloth = palette::hex(fabric[(seed_ >> 4) % 4u]), oak = palette::hex("B78A5A"); const Solid solid_ = [&](float x, float z, float w, float d, float tall) { block(x, z, w, d, tall); };
    MeshBuilder mb, top; mb.scale(M); top.scale(M); boards(mb, -1.0f, 0, hw, D_, oak, rng); mb.pushSurface(surfaces::Cloth); mb.addFlatQuad({-3.25f, 0, 3.3f}, 4.5f, 6.6f, palette::hex("B5AEA2")); mb.popSurface(); tiles(mb, -hw, 6.6f, -1.0f, D_, 0.33f, palette::hex("E6EAE8"), palette::hex("B9C6C8"), rng);
    mb.pushSurface(surfaces::Plaster); Walls w{mb, H_, paint, kWhite, solid_}; w.glazed(-hw, -0.1f, hw, -0.1f, 0.35f, 2.35f, {{-4.6f, -2.0f}, {-0.2f, 4.7f}}, kDark); w.run(-hw - 0.07f, -0.2f, -hw - 0.07f, D_, {}, false); w.run(hw + 0.07f, -0.2f, hw + 0.07f, D_, {}, false); w.run(-hw, D_ + 0.07f, hw, D_ + 0.07f, {}, false); w.run(-1.0f, 0, -1.0f, D_, {{4.6f, 5.6f}, {7.6f, 8.5f}}); w.run(-hw, 6.6f, -1.0f, 6.6f); mb.popSurface(); door(mb, {doorX_, 0, D_ - 0.02f}, 180, 0.92f, palette::hex("6E4A30")); things_.push_back({{doorX_, 0, D_ - 0.1f}, Leave, 1.0f, {}, 0, 0});
    const float tz = 2.6f; telly_ = {hw - 0.135f, 0.95f, tz}; tellyFace_ = -90; telly(mb, {hw, 0, tz}, -90); block(hw - 0.2f, tz, 0.42f, 1.75f, 1.35f); rug(mb, {2.8f, 0, tz}, 2.5f, 2.6f, cloth); sofa(mb, {1.0f, 0, tz}, 90, 2.3f, cloth); block(1.45f, tz, 0.92f, 2.3f, 0.85f); for (float e : {-0.65f, 0.0f, 0.65f}) seats_.push_back({{1.57f, 0.45f, tz + e}, 90, {2.17f, 0, tz + e}}); sofa_ = 1; table(mb, {3.0f, 0, tz}, 0.62f, 1.05f, 0.40f, kDark); block(3.0f, tz, 0.62f, 1.05f, 0.5f); things_.push_back({{hw - 0.4f, 0, tz}, Telly, 1.6f, {}, 0, 0}); plant(mb, {5.0f, 0, 0.6f}, 1.5f, rng); block(5.0f, 0.6f, 0.42f, 0.42f, 1.3f); bookcase(mb, {-0.94f, 0, 2.9f}, 90, 1.5f, 1.9f, rng); block(-0.78f, 2.9f, 0.32f, 1.5f, 1.95f);
    mb.pushSurface(surfaces::Matt); mb.addChamferedBox({-0.78f, 0.74f, 6.55f}, {0.30f, 0.04f, 0.65f}, 0.02f, kWood); for (float e : {-0.28f, 0.28f}) mb.addGroundedBox({-0.78f, 0, 6.55f + e}, {0.26f, 0.74f, 0.04f}, kWood); mb.addChamferedBox({-0.78f, 0.78f, 6.5f}, {0.16f, 0.06f, 0.20f}, 0.02f, kDark); mb.addBox({-0.78f, 0.87f, 6.5f}, {0.05f, 0.035f, 0.24f}, kDark); mb.popSurface(); block(-0.78f, 6.55f, 0.32f, 0.65f, 0.9f); things_.push_back({{-0.78f, 0, 6.55f}, Phone, 1.0f, {}, 0, 0});
    kitchen(mb, {hw, 0, 7.9f}, -90, 4.0f, palette::hex("4A5A66")); block(hw - 0.33f, 7.9f, 0.70f, 4.0f, 1.0f); things_.push_back({{hw - 0.6f, 0, 6.25f}, Fridge, 1.15f, {}, 0, 0}); things_.push_back({{hw - 0.6f, 0, 7.55f}, Cooker, 1.15f, {hw - 0.98f, 0, 7.45f}, 90, 0}); table(mb, {2.4f, 0, 6.9f}, 1.35f, 0.85f, 0.74f, kWood); block(2.4f, 6.9f, 1.35f, 0.85f, 0.8f); for (float e : {-1.0f, 1.0f}) for (float x : {2.07f, 2.73f}) { chair(mb, {x, 0, 6.9f + e * 0.62f}, e > 0 ? 180.0f : 0.0f, kWood); block(x, 6.9f + e * 0.64f, 0.42f, 0.42f, 0.9f); seats_.push_back({{x, 0.445f, 6.9f + e * 0.62f}, e > 0 ? 180.0f : 0.0f, {x, 0, 6.9f + e * 1.12f}}); }
    bedFor(mb, {-hw, 0, 2.4f}, 90, 1.6f, cloth); block(-hw + 1.05f, 2.4f, 2.1f, 1.75f, 0.7f); for (float e : {-1.15f, 1.15f}) { bedside(mb, {-hw, 0, 2.4f + e}, 90); block(-hw + 0.22f, 2.4f + e, 0.44f, 0.46f, 0.9f); } beds_ = {{-hw + 1.10f, 0.0f, 2.0f}, {-hw + 1.10f, 0.0f, 2.8f}}; cover_ = cloth; things_.push_back({{-hw + 1.6f, 0, 2.4f}, BedDo, 1.7f, {-hw + 2.45f, 0, 2.4f}, 0, 0}); wardrobe(mb, {-4.2f, 0, 6.54f}, 180, 2.0f); block(-4.2f, 6.24f, 2.0f, 0.62f, 2.1f); things_.push_back({{-4.2f, 0, 6.1f}, Wardrobe, 1.25f, {-4.2f, 0, 5.45f}, 0, 0}); picture(mb, {-hw + 0.01f, 1.7f, 2.4f}, 90, 1.1f, 0.6f, rng);
    toilet(mb, {-hw, 0, 9.2f}, 90); block(-hw + 0.33f, 9.2f, 0.66f, 0.44f, 0.8f); things_.push_back({{-hw + 0.45f, 0, 9.2f}, Toilet, 1.1f, {-hw + 0.45f, 0.40f, 9.2f}, 90, 0}); basin(mb, {-2.6f, 0, D_}, 180); block(-2.6f, D_ - 0.24f, 0.86f, 0.50f, 1.0f); things_.push_back({{-2.6f, 0, D_ - 0.25f}, Basin, 1.15f, {-2.6f, 0, D_ - 0.74f}, 0, 0}); bath(mb, {-4.55f, 0, 6.67f}, 0); block(-4.55f, 7.05f, 1.75f, 0.78f, 0.6f); things_.push_back({{-4.6f, 0, 7.1f}, Shower, 1.35f, {-5.1f, 0.16f, 7.05f}, 0, 0}); curtain_ = {-4.55f, 0, 7.41f};
    for (const auto& s : {Spot{{3.6f, 0, 0.7f}, 180, 0}, {{0.4f, 0, 4.9f}, 90, 0}, {{0.6f, 0, 7.4f}, 0, 0}, {{4.2f, 0, 8.6f}, 90, 0}, {{4.0f, 0, 4.6f}, 200, 0}}) spots_.push_back(s);
    top.pushSurface(surfaces::Matt); top.addQuad({-hw - 0.2f, H_, -0.2f}, {hw + 0.2f, H_, -0.2f}, {hw + 0.2f, H_, D_ + 0.2f}, {-hw - 0.2f, H_, D_ + 0.2f}, palette::hex("ECEAE4")); top.popSurface(); for (const Vec3& p : {Vec3{2.6f, H_, 2.6f}, {2.4f, H_, 6.9f}, {-3.0f, H_, 3.0f}, {-3.2f, H_, 8.4f}}) ceilingLamp(top, p);
    room_ = Mesh{}; ceiling_ = Mesh{}; mb.toMesh(room_); top.toMesh(ceiling_); if (streetDrop_ != 3.1f * float(floor_)) { streetDrop_ = 3.1f * float(floor_); street_ = Mesh{}; street(seed_); } chart();
    if (from) { at_ = {doorX_, 0, D_ - 0.9f}; yaw_ = face_ = 180; pitch_ = -6; fade_ = 0.5f; mySeat_ = -1; } if (coming_ == -2) { Someone s = friends_[3]; s.at = {0.4f, 0, 4.9f}; s.doing = Doing::Look; s.left = 4; people_.push_back(s); friend_ = 0; }
}

// --- doing things ------------------------------------------------------------------

bool Indoors::romance(const Life& me) const {
    if (friend_ < 0 || me.age < 18) return false; const Someone& s = people_[size_t(friend_)];
    return s.age >= 18 && s.look.stage == citizenmesh::Stage::Adult && s.look.woman != citizenmesh::self(me.seed, me.sex).woman && (me.partner == 0 || me.partner == s.seed);
}

void Indoors::act(int what, Life& me) {
    const auto choose = [&](const std::string& s, std::vector<std::pair<std::string, int>> of) { asking_ = s; ask_ = std::move(of); menu_ = true; pace_ = 0; };
    const auto take = [&](float t, const Vec3& at, float face, int pose) { begun_ = what; begunFor_ = t; actAt_ = at + Vec3{0, kind_ == Kind::Home && floor_ ? kRise : 0.0f, 0}; actFace_ = face; actPose_ = pose; pace_ = 0; };
    const auto find = [&](int w) { for (const Thing& t : things_) if (t.what == w) return t; return Thing{at_, w, 1, at_, face_, floor_}; }; menu_ = false; Someone* f = friend_ >= 0 ? &people_[size_t(friend_)] : nullptr; const std::string name = f ? f->name.substr(0, f->name.find(' ')) : "";
    const auto beside = [&] { if (!f) return; f->doing = Doing::Look; f->left = 6; f->pace = 0; f->face = std::atan2(at_.x - f->at.x, at_.z - f->at.z) * kRad2Deg; face_ = f->face + 180.0f; };
    const auto warm = [&](float by) { if (!f) return; if (me.partner != f->seed) { if (me.partner) return; me.partner = f->seed; me.close = 0; } me.close = std::min(100.0f, me.close + by); };
    switch (what) {
        case Toilet: choose("The toilet", {{"Have a wee", Wee}, {"Have a poo", Poo}, {"Not now", 0}}); break;
        case Wee: take(4, find(Toilet).stand, find(Toilet).face, citizenmesh::kSit); say("Ahh. That's better.", 3.5f); break;
        case Poo: take(8, find(Toilet).stand, find(Toilet).face, citizenmesh::kSit); say("This may take a minute.", 4); break;
        case Basin: choose("The basin", {{"Wash your hands", Hands}, {"Brush your teeth", Teeth}, {"Have a shave", Shave}, {"Not now", 0}}); break;
        case Hands: case Teeth: case Shave: take(what == Hands ? 2.5f : 5.0f, find(Basin).stand, find(Basin).face, citizenmesh::kWork); say(what == Hands ? "Soap and hot water." : what == Teeth ? "Two minutes, top and bottom." : "Mind the chin.", 4); if (what == Hands) cues_.push_back(Player::Cue::Splash); break;
        case Shower: take(7, find(Shower).stand, find(Shower).face, citizenmesh::kStand); cues_.push_back(Player::Cue::Splash); say("The curtain is drawn and the water is hot.", 5); break;
        case BedDo: choose(hour > 20.5f || hour < 5.5f ? "It's late. Time for bed?" : "Your bed", {{"Sleep until morning", Night}, {"Have a nap", Nap}, {"Not now", 0}}); if (romance(me) && me.close >= 75) ask_.insert(ask_.begin() + 1, {"Go to bed with " + name, Cuddle}); break;
        case Night: case Nap: { const Vec3 b = beds_.empty() ? at_ : beds_[0]; take(what == Night ? 6.5f : 4.5f, b + Vec3{0, 0.60f, 0}, beds_.empty() ? 0.0f : b.x > 0 ? -90.0f : 90.0f, -1); say(what == Night ? "Good night." : "Forty winks.", 4); break; }
        case Cuddle: take(4.5f, at_, face_, citizenmesh::kStand); black_ = 1; say("You close the bedroom door.", 4); break;
        case Wardrobe: choose("What will you wear?", {{"Everyday clothes", Wear1}, {"Something smart", Wear2}, {"Sports kit", Wear3}, {"A jacket and jeans", Wear4}, {"Pyjamas", Wear5}, {"My usual look", Wear0}, {"Stay as I am", 0}}); break;
        case Wear0: case Wear1: case Wear2: case Wear3: case Wear4: case Wear5: me.wear = what == Wear0 ? 0 : (what - Wear0) + 8 * int((me.wear / 8 + 3) % 8); me.outfit = 0; black_ = 0.9f; me.fun = std::min(100.0f, me.fun + 4); cues_.push_back(Player::Cue::Kick); { const Thing t = find(Wardrobe); at_.x = t.stand.x; at_.z = t.stand.z; face_ = 180; yaw_ = 0; } say(what == Wear2 ? "Very smart." : what == Wear5 ? "Ready for bed." : "That's better. Choose again for another colour.", 4); break;
        case Telly: choose("What's on?", {{"Play Brick Basher", Play}, {"Football", Football}, {"The news", News}, {"A film", Film}, {"Cartoons", Cartoon}, {"Turn it off", Off}}); break;
        case Football: case News: case Film: case Cartoon: case Play: channel_ = what == Play ? 5 : what - Football + 1; if (what == Play) { game_ = {}; game_.on = true; game_.brick.fill(1); say("A and D, or the mouse, to move. Space or E to serve. Esc to stop.", 6); game_.vy = 0; }
            if (mySeat_ != sofa_) { if (mySeat_ >= 0) seats_[size_t(mySeat_)].who = -1; mySeat_ = sofa_; seats_[size_t(sofa_)].who = 99; } at_ = seats_[size_t(sofa_)].at; face_ = seats_[size_t(sofa_)].face; yaw_ = face_; pitch_ = -4; if (f && f->storey == 0 && seats_[size_t(sofa_ + 1)].who < 0) { f->at = seats_[size_t(sofa_ + 1)].at; f->face = face_; f->doing = Doing::Sit; f->seat = sofa_ + 1; f->left = 1e6f; seats_[size_t(f->seat)].who = 1; if (me.partner == f->seed || !me.partner) warm(6); } break;
        case Off: channel_ = 0; break;
        case Fridge: choose("The fridge", {{"A quick snack", Snack}, {"Shut the door", 0}}); break;
        case Snack: me.energy = std::min(100.0f, me.energy + 15); cues_.push_back(Player::Cue::Kick); say("Cold pizza. Lovely."); break;
        case Cooker: choose("The cooker", {{"Cook a proper dinner   $3", Cook}, {"Not now", 0}}); break;
        case Cook: if (me.cash < 3) { say("There's nothing in the cupboards, and you're out of money."); break; } me.cash -= 3; take(6, find(Cooker).stand, find(Cooker).face, citizenmesh::kWork); say("Onions first. Then everything else.", 5); break;
        case Phone: { if (coming_ >= 0) { say("They're on their way."); break; } if (f) { say(f->name + " is already here."); break; } std::vector<std::pair<std::string, int>> v; for (int i = 0; i < std::min(3, int(friends_.size())); ++i) v.push_back({"Ask " + friends_[size_t(i)].name + " round" + (friends_[size_t(i)].seed == me.partner ? (me.close >= 50 ? ", your " + std::string(friends_[size_t(i)].look.woman ? "girlfriend" : "boyfriend") : "") : ""), Ask0 + i}); v.push_back({"Put the phone down", 0}); choose("Who will you ring?", v); break; }
        case Ask0: case Ask1: case Ask2: coming_ = what - Ask0; comesIn_ = 4; say(friends_[size_t(coming_)].name + ": \"I'd love to. See you in a minute!\"", 4); break;
        case Chat: if (f) { beside(); me.fun = std::min(100.0f, me.fun + 6); const bool fond = romance(me); if (fond && chatty_ <= 0) { warm(9); chatty_ = 6; } static const char* talk[] = {"It's so nice in here.", "Tell me about your day.", "You always make me laugh.", "I can't believe how much the city has grown.", "What shall we do tonight?", "I could stay here for ever."}; say(f->name + ": \"" + (f->said % 3 == 2 && !f->thought.empty() ? f->thought : talk[(f->seed + uint32_t(f->said)) % 6u]) + "\"", 5); ++f->said; } break;
        case Flirt: if (f) { beside(); warm(me.close > 25 ? 12.0f : 7.0f); say(me.close > 40 ? name + " blushes and holds your hand." : name + " smiles. \"You're sweet.\"", 4.5f); } break;
        case Hug: if (f) { beside(); if (romance(me)) warm(8); me.fun = std::min(100.0f, me.fun + 8); say("A big hug."); } break;
        case Kiss: if (f) { beside(); const float was = me.close; warm(12); say(was < 75 && me.close >= 75 ? "You kiss, and that's it: you and " + name + " are in love." : "You kiss.", 6); if (was < 75 && me.close >= 75) cues_.push_back(Player::Cue::Goal); } break;
        case Dance: if (f) { beside(); take(5, at_, face_, citizenmesh::kCheer); f->pose = citizenmesh::kCheer; f->left = 5; if (romance(me)) warm(10); say("You put a record on and dance round the room.", 5); } break;
        case Together: if (f) { me.together = 1; me.partner = f->seed; say(name + ": \"Yes! I'll get my things.\" You live together now.", 7); cues_.push_back(Player::Cue::Goal); } break;
        case Bye: if (f) { say(name + ": \"I had a lovely time. Bye!\"", 4); f->doing = Doing::Leave; if (f->seat >= 0) { seats_[size_t(f->seat)].who = -1; f->at = seats_[size_t(f->seat)].step; f->seat = -1; } if (floor_ == 0) send(*f, flat_ ? Vec3{doorX_, 0, D_ - 0.45f} : Vec3{doorX_, 0, 0.45f}); } break;
        case Claim: me.home = building_; me.flat = kind_ == Kind::Flats ? homeFlat_ : 0; own_ = true; say("This is your home now.", 5); cues_.push_back(Player::Cue::Goal); break;
        case Reception: { std::vector<std::pair<std::string, int>> v{{kind_ == Kind::School ? "Teach a shift here" : "Work a shift here", Work_}}; if (kind_ == Kind::School) { if (!joined_) v.insert(v.begin(), {std::string("Join a class") + (region::uk() ? ", free" : "   " + cash(20 + me.skill * 15)), Enrol}); v.push_back({"Just looking round, thank you", 0}); choose(people_[0].name + ": \"Good " + (hour < 12 ? "morning" : hour < 18 ? "afternoon" : "evening") + ". What can I do for you?\"", v); break; } const bool police = def_->archetype == BuildingArchetype::PoliceStation, fire = def_->archetype == BuildingArchetype::FireStation; if (police) v.push_back({"Take out a police car", Car_}); if (fire) v.push_back({"Take out a fire engine", Car_}); if (def_->id == "police_station") v.push_back({"Take the helicopter", Heli_}); if (def_->id == "university" && me.skill < 5) v.push_back({"Take a class   " + cash(20 + me.skill * 15), Class_}); v.push_back({"Nothing, thank you", 0}); choose((people_.empty() ? std::string("Reception") : people_[0].name) + ": \"Hello, how can I help?\"", v); break; }
        case Work_: exit_ = Exit::Work; break; case Car_: exit_ = Exit::Ambulance; break; case Heli_: exit_ = Exit::Helicopter; break;
        case Class_: if (me.cash < 20 + me.skill * 15) say("You can't afford that yet. A shift at work would help."); else { me.cash -= 20 + me.skill * 15; ++me.skill; black_ = 1; say("Class passed. You will earn more from now on.", 5); } break;
        case Coffee: me.energy = std::min(100.0f, me.energy + 12); cues_.push_back(Player::Cue::Kick); say("Hot, strong and free."); break;
        case StairsUp: case StairsDown: fade_ = 0.8f; layStorey(floor_ + (what == StairsUp ? 1 : -1)); at_ = {-2.6f, 0, 10.9f}; yaw_ = face_ = 180; cues_.push_back(Player::Cue::Door); break;
        case Lift: liftPage_ = 0; [[fallthrough]];
        case More: { std::vector<std::pair<std::string, int>> v; const int mineAt = own_ && kind_ == Kind::Flats ? me.flat / 10 : 0, per = floors_ <= 8 ? 8 : 6, pages = (floors_ + per - 1) / per; if (what == More) liftPage_ = (liftPage_ + 1) % pages; const auto name_ = [&](int i) { return i ? "Floor " + std::to_string(i) + (mineAt == i ? ", home" : "") : std::string("Ground floor"); }; if (mineAt && mineAt != floor_ && mineAt / per != liftPage_) v.push_back({name_(mineAt), Go0 + mineAt}); for (int i = liftPage_ * per; i < std::min(floors_, (liftPage_ + 1) * per); ++i) if (i != floor_) v.push_back({name_(i), Go0 + i}); if (pages > 1) v.push_back({"More floors", More}); choose("Which floor?", v); break; }
        case Enrol: { const int fee = region::uk() ? 0 : 20 + me.skill * 15; if (fee > me.cash) { say("You need " + cash(fee) + " for that."); break; } me.cash -= fee; if (fee) cues_.push_back(Player::Cue::Cash); joined_ = true; if (class_) period_ = std::max(period_, 70.0f); else period_ = std::min(period_, 6.0f); say("\"You're in. The classroom is through there, on the left. Take any empty desk.\"", 8); break; }
        case Dinner: if (me.cash < 4) { say("You haven't enough money."); break; } me.cash -= 4; me.energy = std::min(100.0f, me.energy + 45); me.fun = std::min(100.0f, me.fun + 4); cues_.push_back(Player::Cue::Cash); say("Pie, peas and sponge pudding. Take a seat anywhere.", 5); break;
        case Answer0: case Answer0 + 1: case Answer0 + 2: case Answer0 + 3: answer(what - Answer0, me); break;
        default: if (deal(what, me)) break; if (what >= Go0) { liftTo_ = what - Go0; liftWhole_ = std::min(7.0f, 2.6f + 0.55f * float(std::abs(liftTo_ - floor_))); liftFor_ = liftWhole_; liftHalf_ = false; } break;
    }
}

void Indoors::done(int what, Life& me) {
    const std::string name = friend_ >= 0 ? people_[size_t(friend_)].name.substr(0, people_[size_t(friend_)].name.find(' ')) : "";
    switch (what) {
        case Wee: case Poo: me.relief = 100; cues_.push_back(Player::Cue::Splash); say("Flushed. Now wash your hands.", 4); { for (const Thing& t : things_) if (t.what == Toilet) { const Vec3 f = facing(t.face); at_ = t.stand + f * 0.62f; at_.y = 0; face_ = yaw_ = t.face; } } break;
        case Hands: me.clean = std::min(100.0f, me.clean + 12); say("Clean hands."); break;
        case Teeth: me.clean = std::min(100.0f, me.clean + 20); say("Minty."); break;
        case Shave: me.clean = std::min(100.0f, me.clean + 25); me.beard = 0; say("Smooth as anything."); break;
        case Shower: me.clean = 100; me.energy = std::min(100.0f, me.energy + 8); say("Fresh as a daisy."); for (const Thing& t : things_) if (t.what == Shower) { const Vec3 f = facing(t.face); at_ = t.stand + f * 0.78f; at_.y = 0; face_ = yaw_ = t.face; } break;
        case Night: slept_ = true; me.energy = 100; me.health = std::min(100.0f, me.health + 25); me.relief = std::min(me.relief, 35.0f); me.clean = std::min(me.clean, 60.0f); fade_ = 1.6f; say("Good morning.", 5); break;
        case Nap: me.energy = std::min(100.0f, me.energy + 45); fade_ = 1.0f; say("You feel better for that."); break;
        case Cuddle: if (me.close < 100) me.close = std::min(100.0f, me.close + 10); me.fun = 100; me.energy = std::max(5.0f, me.energy - 15); me.clean = std::max(0.0f, me.clean - 15); say("Some time later... " + name + " kisses you on the cheek.", 6); break;
        case Dance: me.fun = std::min(100.0f, me.fun + 25); break;
        case Cook: me.energy = std::min(100.0f, me.energy + 55); me.health = std::min(100.0f, me.health + 6); say(friend_ >= 0 ? "Dinner for two. " + name + " has seconds." : "Dinner is served, and it's delicious.", 5); if (friend_ >= 0 && romance(me) && me.partner == people_[size_t(friend_)].seed) me.close = std::min(100.0f, me.close + 10); break;
        default: break;
    }
}

// Knock the bricks out of the wall. Another wall follows, and it gets quicker.
void Indoors::tellyGame(const Player::Controls& c, Life& me, float dt) {
    auto& g = game_; view_.title = "Brick Basher"; view_.detail = "Level " + std::to_string(g.level) + ", " + std::to_string(g.lives) + (g.lives == 1 ? " life left" : " lives left"); view_.score = g.score; view_.prompt = ""; view_.hint = "A D or mouse to move   Space or E to serve   Esc to stop"; me.fun = std::min(100.0f, me.fun + 2.5f * dt);
    g.bat = clampf(g.bat + c.side * 1.15f * dt + c.turn * 0.012f, -0.52f, 0.52f);
    if (g.vy == 0) { g.ballX = g.bat; g.ballY = -0.265f; if (c.use || c.jump) { const float s = 0.62f + 0.07f * float(g.level); g.vx = s * 0.45f * (rng_.chance(0.5f) ? 1.0f : -1.0f); g.vy = s; } }
    for (int step = 0; step < 4 && g.vy != 0; ++step) {
        const float h = dt * 0.25f; g.ballX += g.vx * h; g.ballY += g.vy * h; if (std::fabs(g.ballX) > 0.60f) { g.vx = g.ballX > 0 ? -std::fabs(g.vx) : std::fabs(g.vx); } if (g.ballY > 0.33f) g.vy = -std::fabs(g.vy);
        if (g.vy < 0 && g.ballY < -0.275f && g.ballY > -0.31f && std::fabs(g.ballX - g.bat) < 0.115f) { const float s = std::hypot(g.vx, g.vy), a = (g.ballX - g.bat) / 0.115f * 1.0f; g.vx = s * std::sin(a); g.vy = s * std::cos(a); cues_.push_back(Player::Cue::Step); }
        for (int i = 0; i < 40; ++i) if (g.brick[size_t(i)]) { const float x = -0.54f + 0.12f * float(i % 10), y = 0.27f - 0.05f * float(i / 10); if (std::fabs(g.ballX - x) < 0.066f && std::fabs(g.ballY - y) < 0.032f) { g.brick[size_t(i)] = 0; g.score += 10 * g.level; if (std::fabs(g.ballX - x) > 0.055f) g.vx = -g.vx; else g.vy = -g.vy; cues_.push_back(Player::Cue::Kick); break; } }
        if (g.ballY < -0.36f) { g.vy = 0; cues_.push_back(Player::Cue::Miss); if (--g.lives <= 0) { say("Game over. You scored " + std::to_string(g.score) + ".", 6); g.on = false; channel_ = 0; } }
        if (std::none_of(g.brick.begin(), g.brick.end(), [](uint8_t b) { return b; })) { g.brick.fill(1); ++g.level; g.vy = 0; cues_.push_back(Player::Cue::Goal); say("Level " + std::to_string(g.level) + "!", 3); }
    }
    if (c.back) { g.on = false; channel_ = 0; if (g.score) say("You scored " + std::to_string(g.score) + ".", 4); }
}

void Indoors::placeThings() {
    const auto at = [](const Vec3& p, float yaw) { return Mat4::translation(p * M) * Mat4::rotationY(yaw * kDeg2Rad); }; const auto scaled = [](auto&& f) { return [f](MeshBuilder& mb) { mb.scale(M); f(mb); }; };
    if (kind_ == Kind::School) { drawBoard(); return; }
    if (kind_ > Kind::School && kind_ < Kind::Home) { drawVenue(); return; }
    if (kind_ == Kind::Home || flat_) {
        if (channel_) { const int f = channel_ == 5 ? 0 : int(clock_ * (channel_ == 2 ? 4.0f : 7.0f)) % kFrames, ch = channel_; const Mat4 t = at(telly_, tellyFace_); batch_.place(thing(uint64_t(1000 + ch * 16 + f), scaled([ch, f](MeshBuilder& mb) { televised(mb, ch, f); })), t);
            if (game_.on) { static const char* row[] = {"E2483A", "F09A2E", "F2D544", "4CB85C"}; for (int i = 0; i < 40; ++i) if (game_.brick[size_t(i)]) { const int r = i / 10; batch_.place(thing(uint64_t(1200 + r), scaled([r](MeshBuilder& mb) { mb.addBox({0, 0, 0.010f}, {0.112f, 0.042f, 0.004f}, lit(row[r])); })), t * Mat4::translation(Vec3{-0.54f + 0.12f * float(i % 10), 0.27f - 0.05f * float(r), 0} * M)); }
                batch_.place(thing(1210, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.010f}, {0.20f, 0.022f, 0.004f}, lit("F4F6FA")); })), t * Mat4::translation(Vec3{game_.bat, -0.292f, 0} * M)); batch_.place(thing(1211, scaled([](MeshBuilder& mb) { mb.addBox({0, 0, 0.012f}, {0.022f, 0.022f, 0.004f}, lit("FFFFFF")); mb.addBox({0, 0, 0.012f}, {0.030f, 0.012f, 0.004f}, lit("FFFFFF")); mb.addBox({0, 0, 0.012f}, {0.012f, 0.030f, 0.004f}, lit("FFFFFF")); })), t * Mat4::translation(Vec3{game_.ballX, game_.ballY, 0} * M)); } }
        if (begunFor_ > 0 && actPose_ < 0) { const Color c = cover_; batch_.place(thing(1302, scaled([c](MeshBuilder& mb) { mb.pushSurface(surfaces::Cloth); for (int i = 0; i < 9; ++i) { const float z = -0.32f + 0.15f * float(i), h = i < 3 ? 0.21f : i < 7 ? 0.19f : i == 7 ? 0.27f : 0.17f; mb.addFacetedSphere({0, -0.03f, z}, {0.39f, h, 0.22f}, 8, 16, palette::shade(c, i ? 0.0f : 0.25f)); } mb.popSurface(); })), at(actAt_, actFace_)); }
        const bool drawn = begunFor_ > 0 && begun_ == Shower; batch_.place(thing(drawn ? 1300 : 1301, scaled([drawn](MeshBuilder& mb) { mb.pushSurface(surfaces::Cloth); const int n = 22; for (int i = 0; i < n; ++i) { const float e = drawn ? 1.70f / float(n) : 0.34f / float(n); mb.addGroundedBox({(drawn ? -0.83f : 0.50f) + e * float(i), 0.34f, i % 2 ? 0.012f : -0.012f}, {drawn ? 0.105f : 0.03f, 1.77f, 0.026f}, palette::shade(palette::hex("DCE9EC"), i % 2 ? -0.06f : 0.02f)); } mb.popSurface(); })), at(curtain_, 0));
    } else {
        for (float e : {-1.0f, 1.0f}) batch_.place(thing(1400, scaled([](MeshBuilder& mb) { mb.pushSurface(surfaces::Metal); mb.addBox({0, 1.10f, 0}, {0.70f, 2.20f, 0.04f}, palette::hex("AEB5BA")); for (float x : {-0.18f, 0.0f, 0.18f}) mb.addBox({x, 1.10f, -0.022f}, {0.012f, 2.0f, 0.006f}, palette::hex("8E969C")); mb.popSurface(); })), at({e * (0.35f + 0.68f * liftOpen_), 0, D_ - 2.17f}, 0));
        const int n = liftFor_ >= 0 && liftHalf_ ? liftTo_ : floor_; batch_.place(thing(uint64_t(1500 + n), scaled([n](MeshBuilder& mb) { mb.addBox({0, 0, 0}, {0.44f, 0.22f, 0.03f}, kDark); words(mb, n ? std::to_string(n) : "G", {0, 0, 0.018f}, 0.13f, lit("FF9A3A")); })), at({0, 2.36f, liftFor_ >= 0 ? D_ - 2.07f : D_ - 2.27f}, liftFor_ >= 0 ? 0.0f : 180.0f));
    }
}

// Somebody pottering about, or a caller on the way in or out.
void Indoors::potter(Someone& s, float dt) {
    if (s.storey != floor_ && kind_ == Kind::Home) return;
    switch (s.doing) {
        case Doing::Sit: if (s.left > 1e5f) { if (channel_ == 0 && mySeat_ < 0 && s.seat >= 0 && (kind_ == Kind::Home || flat_)) { seats_[size_t(s.seat)].who = -1; s.at = seats_[size_t(s.seat)].step; s.seat = -1; s.doing = Doing::Look; s.left = 3; } } break;
        case Doing::Browse: if (goes(s, dt)) { s.doing = Doing::Look; s.left = rng_.range(6.0f, 18.0f); s.pose = rng_.chance(0.25f) ? citizenmesh::kPhone : citizenmesh::kStand; } break;
        case Doing::Look: s.pace = 0; s.left -= dt; if (s.left <= 0) { s.pose = citizenmesh::kStand; const int n = freeSpot(s.spot); if (n >= 0) { s.spot = n; s.doing = Doing::Browse; send(s, spots_[size_t(n)].at); } else s.left = 4; } break;
        case Doing::Leave: if (goes(s, dt) || flat(s.at, s.to) < 0.7f) { s.doing = Doing::Away; friend_ = -1; cues_.push_back(Player::Cue::Door); } break;
        case Doing::Keep: { const bool you = flat(at_, till_) < 1.8f; s.face = turnTo(s.face, you ? std::atan2(at_.x - s.at.x, at_.z - s.at.z) * kRad2Deg : keeperFace_ + 20.0f * std::sin(clock_ * 0.23f), dt * 4); break; }
        default: break;
    }
}
} // namespace cityscape
