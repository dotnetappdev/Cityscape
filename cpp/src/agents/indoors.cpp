#include "agents/indoors.h"
#include "agents/indoor_parts.h"

#include "buildings/building_database.h"
#include "math/scale.h"
#include "mesh/building_mesh.h"
#include "mesh/nature.h"
#include "mesh/strokes.h"
#include "world/region.h"

#include <algorithm>
#include <cmath>

namespace cityscape {
using namespace indoor;
namespace {
enum Shape { Carton, Tin, Bottle, Loaf, Fruit, Volume, Hanger, Folded, Shoes, Plate, Cup };
struct Good { const char* name; int price; Shape shape; float w, h; const char *a, *b; float energy, health; };
enum { Bread, Milk, FruitBag, Cereal, Soup, Juice, Biscuits, Crisps, Pasta, Sauce, Icecream, Sandwich,
       Tshirt, Jumper, Jacket, Jeans, Dress, Trainers,
       Novel, Atlas, Cookbook, Textbook, Comic, Game,
       Coffee, Tea, Cake, Breakfast, Goods };
const Good kGoods[Goods] = {
    {"bread", 2, Loaf, 0.17f, 0.13f, "B9793A", "D9A565", 25, 3}, {"milk", 2, Bottle, 0.11f, 0.26f, "F4F5F2", "2F6FB5", 12, 5}, {"a bag of apples", 3, Fruit, 0.105f, 0.10f, "B5281F", "7FA53A", 18, 10},
    {"cereal", 4, Carton, 0.20f, 0.29f, "E0A21B", "C23A24", 30, 4}, {"tomato soup", 2, Tin, 0.09f, 0.115f, "B3221C", "E9E4D8", 18, 5}, {"orange juice", 3, Bottle, 0.10f, 0.24f, "EE8A1C", "F6E9C8", 14, 7},
    {"biscuits", 2, Carton, 0.19f, 0.08f, "7A3B9A", "D8B04A", 16, 0}, {"crisps", 1, Carton, 0.17f, 0.22f, "2F8C4C", "D23B2A", 10, 0}, {"pasta", 2, Carton, 0.13f, 0.24f, "2A4F96", "E7C567", 26, 3},
    {"pasta sauce", 3, Tin, 0.095f, 0.15f, "A82A1A", "3F7A36", 12, 4}, {"ice cream", 4, Tin, 0.15f, 0.13f, "F2DFC2", "E58FA8", 20, 0}, {"a sandwich", 4, Carton, 0.17f, 0.12f, "E9DCC0", "5C9A45", 40, 5},
    {"a T-shirt", 12, Folded, 0.30f, 0.05f, "3C78A8", "E9E9E4", 0, 0}, {"a jumper", 22, Hanger, 0.09f, 0.72f, "8C3A32", "C9B48C", 0, 0}, {"a jacket", 38, Hanger, 0.12f, 0.80f, "23303C", "5B4A34", 0, 0},
    {"jeans", 25, Folded, 0.30f, 0.06f, "2B4468", "50709A", 0, 0}, {"a dress", 28, Hanger, 0.08f, 1.05f, "B43A58", "2E6E72", 0, 0}, {"trainers", 35, Shoes, 0.26f, 0.12f, "E8E8E6", "D2452C", 0, 0},
    {"a novel", 8, Volume, 0.035f, 0.21f, "7A2A2A", "23506E", 8, 0}, {"an atlas", 18, Volume, 0.05f, 0.31f, "1F5E4A", "C99A3A", 6, 0}, {"a cookery book", 14, Volume, 0.045f, 0.26f, "C9512C", "EADFC6", 8, 4},
    {"a textbook", 30, Volume, 0.055f, 0.27f, "2A3E7A", "D8D5CC", 0, 0}, {"a comic", 3, Volume, 0.018f, 0.25f, "E2B72A", "C22F3C", 10, 0}, {"a board game", 20, Carton, 0.28f, 0.07f, "C7302A", "2C62A8", 12, 0},
    {"a coffee", 3, Cup, 0.10f, 0.10f, "F2F0EA", "5A3820", 30, 0}, {"a pot of tea", 3, Cup, 0.10f, 0.10f, "F2F0EA", "9A5A22", 20, 3}, {"a slice of cake", 4, Plate, 0.17f, 0.09f, "6A3A20", "F0D9C0", 25, 1}, {"a cooked breakfast", 9, Plate, 0.22f, 0.05f, "C98A3A", "B5402A", 70, 6},
};
const char* const kTitles[2][4] = {{"Food Market", "Main Street Outfitters", "The Book Nook", "Corner Coffee"}, {"Corner Grocer", "High Street Clothing", "The Reading Room", "The Copper Kettle"}};

// One of a thing, standing on y = 0 with its front to +z.
void item(MeshBuilder& mb, const Good& g, const Vec3& at, const Color& a, const Color& b, Rng& rng) {
    const float w = g.w * 0.93f, h = g.h;
    switch (g.shape) {
        case Carton: mb.addGroundedBox(at, {w, h, 0.16f}, a, palette::shade(a, -0.05f)); mb.addBox(at + Vec3{0, h * 0.62f, 0.081f}, {w * 0.78f, h * 0.30f, 0.003f}, b); mb.addBox(at + Vec3{0, h * 0.25f, 0.081f}, {w * 0.5f, h * 0.14f, 0.003f}, kWhite); break;
        case Tin:    mb.addCylinder(at, w * 0.5f, w * 0.5f, h, 12, a, true); mb.addCylinder(at + Vec3{0, h * 0.30f, 0}, w * 0.512f, w * 0.512f, h * 0.36f, 12, b, false); mb.addCylinder(at + Vec3{0, h * 0.97f, 0}, w * 0.505f, w * 0.505f, h * 0.035f, 12, kSteel, true); break;
        case Bottle: mb.addCylinder(at, w * 0.46f, w * 0.46f, h * 0.66f, 10, a, false); mb.addCylinder(at + Vec3{0, h * 0.66f, 0}, w * 0.46f, w * 0.18f, h * 0.20f, 10, a, false); mb.addCylinder(at + Vec3{0, h * 0.86f, 0}, w * 0.21f, w * 0.21f, h * 0.12f, 8, b, true); mb.addCylinder(at + Vec3{0, h * 0.18f, 0}, w * 0.475f, w * 0.475f, h * 0.30f, 10, b, false); break;
        case Loaf:   mb.addFacetedSphere(at + Vec3{0, h * 0.42f, 0}, {w * 0.48f, h * 0.55f, 0.13f}, 7, 10, a, 0.03f, &rng); for (float z : {-0.05f, 0.0f, 0.05f}) mb.addBox(at + Vec3{0, h * 0.94f, z}, {w * 0.55f, 0.008f, 0.014f}, b); break;
        case Fruit:  for (float z : {-0.10f, 0.0f, 0.10f}) mb.addFacetedSphere(at + Vec3{rng.range(-0.01f, 0.01f), h * 0.5f, z}, {w * 0.48f, h * 0.48f, w * 0.48f}, 6, 9, rng.chance(0.75f) ? a : b); break;
        case Volume: mb.addGroundedBox(at, {w, h * rng.range(0.86f, 1.05f), 0.16f}, a, kWhite); mb.addBox(at + Vec3{0, h * 0.70f, 0.081f}, {w * 0.8f, h * 0.10f, 0.002f}, b); break;
        case Folded: for (int i = 0; i < 5; ++i) { const Color c = i % 2 ? palette::shade(a, 0.10f) : a; mb.addChamferedBox(at + Vec3{rng.range(-0.006f, 0.006f), h * float(i), 0}, {w * 0.88f, h * 0.92f, 0.26f}, 0.02f, c); } break;
        case Shoes:  for (float e : {-0.06f, 0.06f}) { mb.addFacetedSphere(at + Vec3{e, 0.045f, 0.03f}, {0.045f, 0.045f, 0.13f}, 7, 10, a); mb.addFacetedSphere(at + Vec3{e, 0.075f, -0.05f}, {0.040f, 0.055f, 0.05f}, 6, 9, a); mb.addGroundedBox(at + Vec3{e, 0, 0.01f}, {0.085f, 0.022f, 0.27f}, kWhite); mb.addBox(at + Vec3{e * 1.75f, 0.055f, 0.0f}, {0.004f, 0.022f, 0.10f}, b); } break;
        case Plate:  mb.addCylinder(at, 0.075f, 0.105f, 0.014f, 18, kWhite, true); if (g.energy < 40) { mb.addChamferedBox(at + Vec3{0, 0.014f, 0}, {0.075f, 0.030f, 0.11f}, 0.01f, a); mb.addChamferedBox(at + Vec3{0, 0.044f, 0}, {0.075f, 0.010f, 0.11f}, 0.01f, b); mb.addChamferedBox(at + Vec3{0, 0.054f, 0}, {0.075f, 0.030f, 0.11f}, 0.01f, a); mb.addFacetedSphere(at + Vec3{0, 0.092f, 0.02f}, {0.013f, 0.013f, 0.013f}, 5, 7, palette::hex("B8182A")); }
                     else { mb.addFacetedSphere(at + Vec3{-0.03f, 0.016f, 0.02f}, {0.035f, 0.008f, 0.035f}, 5, 10, kWhite); mb.addFacetedSphere(at + Vec3{-0.03f, 0.024f, 0.02f}, {0.014f, 0.008f, 0.014f}, 5, 8, palette::hex("F0A81E")); for (float z : {-0.03f, 0.0f}) mb.addFacetedSphere(at + Vec3{0.03f, 0.024f, z}, {0.034f, 0.012f, 0.011f}, 5, 8, b); mb.addFacetedSphere(at + Vec3{0, 0.02f, -0.055f}, {0.03f, 0.010f, 0.02f}, 5, 8, a); } break;
        case Cup:    mb.addCylinder(at, 0.062f, 0.066f, 0.008f, 14, kWhite, true); mb.addCylinder(at + Vec3{0, 0.008f, 0}, 0.026f, 0.038f, 0.065f, 14, a, false); mb.addCylinder(at + Vec3{0, 0.062f, 0}, 0.035f, 0.035f, 0.002f, 14, b, true); mb.addBox(at + Vec3{0.048f, 0.040f, 0}, {0.018f, 0.030f, 0.008f}, a); break;
        case Hanger: break;
    }
}
} // namespace

// --- fittings -------------------------------------------------------------------

// A run of shelves with its back at z = 0 and its front to +z, before `yaw`.
void Indoors::shelf(MeshBuilder& mb, const Vec3& at, float yaw, float length, float height, const std::vector<int>& goods, bool wood, bool cold, Rng& rng) {
    const float deep = 0.42f; const Color frame = wood ? palette::hex("7A5230") : cold ? palette::hex("D9DEE1") : kWhite, board = wood ? kWood : kWhite;
    mb.pushMatrix(); mb.translate(at); mb.rotateY(yaw); mb.pushSurface(wood ? surfaces::Matt : surfaces::Paint);
    mb.addGroundedBox({0, 0, 0.02f}, {length, height, 0.04f}, cold ? palette::hex("BFD3DE") : frame); mb.addGroundedBox({0, 0, deep * 0.5f}, {length - 0.07f, 0.12f, deep - 0.02f}, wood ? frame : kDark);
    for (float e : {-0.5f, 0.5f}) mb.addGroundedBox({e * (length - 0.03f), 0, deep * 0.5f}, {0.03f, height, deep}, frame);
    if (cold) { mb.addBox({0, height + 0.10f, deep * 0.5f}, {length, 0.20f, deep + 0.10f}, palette::hex("2D6E9E")); mb.addBox({0, height - 0.02f, deep - 0.06f}, {length - 0.1f, 0.025f, 0.04f}, kCool); }
    const int part = int(goods.size()); const float each = (length - 0.08f) / float(std::max(1, part));
    for (int g = 0; g < part; ++g) {
        const Good& what = kGoods[goods[size_t(g)]]; const float x0 = -length * 0.5f + 0.04f + each * float(g);
        float gap = std::max(0.24f, what.h + 0.10f); if (what.shape == Folded) gap = 0.42f; const int rows = std::max(1, int((height - 0.18f) / gap)); gap = (height - 0.18f) / float(rows);
        for (int r = 0; r < rows; ++r) {
            const float y = 0.13f + gap * float(r); mb.addBox({x0 + each * 0.5f, y - 0.012f, deep * 0.5f + 0.01f}, {each, 0.024f, deep - 0.02f}, board);
            mb.addBox({x0 + each * 0.5f, y - 0.012f, deep + 0.004f}, {each, 0.045f, 0.008f}, wood ? frame : palette::hex("D8DCDD")); for (float x = x0 + 0.18f; x < x0 + each - 0.1f; x += 0.42f) { mb.addBox({x, y - 0.012f, deep + 0.010f}, {0.075f, 0.036f, 0.004f}, palette::hex("F6E27A")); mb.addBox({x, y - 0.012f, deep + 0.013f}, {0.040f, 0.010f, 0.002f}, kDark); }
            const float step = what.w + (what.shape == Volume ? 0.002f : 0.012f); int run = 0; Color a = palette::hex(what.a), b = palette::hex(what.b);
            for (float x = x0 + 0.03f + step * 0.5f; x < x0 + each - 0.02f - step * 0.4f; x += step) {
                if (run-- <= 0) { run = what.shape == Volume ? 0 : rng.range(3, 8); const bool swap = rng.chance(0.4f); a = palette::hex(swap ? what.b : what.a); b = palette::hex(swap ? what.a : what.b); if (what.shape == Volume || what.shape == Folded) { static const char* mix[] = {"7A2A2A", "23506E", "3E6B3A", "C98F2C", "4A3A6A", "D8D2C2", "1D2A3A", "A84B2C", "5A7F8C"}; a = palette::hex(mix[rng.range(0, 9)]); } a = palette::shade(a, rng.range(-0.08f, 0.10f)); }
                if (rng.chance(what.shape == Volume ? 0.03f : 0.07f)) continue;                  // somebody had that one
                item(mb, what, {x, y, deep - 0.10f - rng.range(0.0f, 0.03f)}, a, b, rng);
            }
        }
    }
    mb.popSurface(); mb.popMatrix();
    // Where to stand for each.
    for (int g = 0; g < part; ++g) { const float x = -length * 0.5f + 0.04f + each * (float(g) + 0.5f); const Vec3 f = facing(yaw), r{f.z, 0, -f.x}; spots_.push_back({at + r * x + f * (deep + 0.42f), yaw + 180.0f, goods[size_t(g)]}); }
    const Vec3 f = facing(yaw), mid = at + f * (deep * 0.5f); const bool across = std::fabs(f.z) > 0.5f; block(mid.x, mid.z, across ? length : deep, across ? deep : length, height);
}

// Clothes on hangers, reached from both sides.
void Indoors::rail(MeshBuilder& mb, const Vec3& at, float yaw, float length, const std::vector<int>& goods, Rng& rng) {
    mb.pushMatrix(); mb.translate(at); mb.rotateY(yaw); mb.pushSurface(surfaces::Metal);
    for (float e : {-0.5f, 0.5f}) { mb.addCylinder({e * length, 0, 0}, 0.018f, 0.018f, 1.55f, 8, kSteel, true); mb.addGroundedBox({e * length, 0, 0}, {0.05f, 0.03f, 0.55f}, kSteel); } mb.addBox({0, 1.55f, 0}, {length, 0.03f, 0.03f}, kSteel); mb.popSurface();
    mb.pushSurface(surfaces::Cloth); const int part = int(goods.size()); const float each = length / float(part);
    static const char* dyes[] = {"23303C", "8C3A32", "C9B48C", "2E6E72", "B43A58", "54623C", "D9D6CC", "3C5C94", "6A4A78", "C47A2C"};
    for (int g = 0; g < part; ++g) { const Good& w = kGoods[goods[size_t(g)]]; Color c = palette::hex(w.a); int run = 0;
        for (float x = -length * 0.5f + each * float(g) + 0.10f; x < -length * 0.5f + each * float(g + 1) - 0.05f; x += w.w * rng.range(0.85f, 1.25f)) {
            if (run-- <= 0) { run = rng.range(2, 6); c = palette::shade(palette::hex(dyes[rng.range(0, 10)]), rng.range(-0.08f, 0.08f)); }
            const float top = 1.47f, h = w.h * rng.range(0.95f, 1.03f), t = w.w * 0.36f; mb.pushMatrix(); mb.translate({x, 0, 0}); mb.rotateY(rng.range(-7.0f, 7.0f));
            const auto ring = [&](float y, float half) { return std::pair<float, float>{y, half}; }; const bool gown = w.h > 1.0f;
            const std::pair<float, float> cut[] = {ring(top, 0.07f), ring(top - 0.07f, 0.23f), ring(top - 0.30f, 0.20f), ring(top - h * 0.6f, gown ? 0.19f : 0.21f), ring(top - h, gown ? 0.31f : 0.22f)};
            for (int i = 0; i < 4; ++i) { const auto [y0, a] = cut[i]; const auto [y1, b] = cut[i + 1]; for (float s : {-1.0f, 1.0f}) { const Vec3 p{s * t, y1, -b * s}, q{s * t, y1, b * s}, u{s * t, y0, a * s}, v{s * t, y0, -a * s}; if (s > 0) mb.addQuad(q, p, v, u, c); else mb.addQuad(q, p, v, u, c); }
                for (float s : {-1.0f, 1.0f}) { const Vec3 p{-t * s, y1, b * s}, q{t * s, y1, b * s}, u{t * s, y0, a * s}, v{-t * s, y0, a * s}; mb.addQuad(p, q, u, v, palette::shade(c, 0.10f)); } }
            if (!gown) for (float s : {-1.0f, 1.0f}) mb.addBox({0, top - 0.36f, s * 0.225f}, {t * 1.7f, 0.52f, 0.055f}, palette::shade(c, 0.05f));
            mb.popMatrix(); mb.addBox({x, 1.515f, 0}, {0.006f, 0.08f, 0.006f}, kSteel);
        } }
    mb.popSurface(); mb.popMatrix();
    const Vec3 f = facing(yaw), r{f.z, 0, -f.x}; for (int g = 0; g < part; ++g) for (float s : {-1.0f, 1.0f}) spots_.push_back({at + r * (-length * 0.5f + each * (float(g) + 0.5f)) + f * (s * 0.66f), yaw + (s > 0 ? 180.0f : 0.0f), goods[size_t(g)]});
    const bool across = std::fabs(f.z) > 0.5f; block(at.x, at.z, across ? length + 0.08f : 0.52f, across ? 0.52f : length + 0.08f, 1.5f);
}

// --- the room -------------------------------------------------------------------

void Indoors::lay(uint32_t seed, bool large) {
    Rng rng(int32_t(seed & 0x7FFFFFFF)); blocks_.clear(); spots_.clear(); seats_.clear(); MeshBuilder mb, top; mb.scale(M); top.scale(M);
    const bool cafe = kind_ == Kind::Cafe, wood = cafe || kind_ == Kind::Books; W_ = large ? 15.0f : cafe ? 9.0f : 9.6f; D_ = large ? 17.0f : cafe ? 11.5f : 13.0f; H_ = large ? 3.9f : 3.2f; doorX_ = large ? -4.6f : -2.7f;
    static const char* walls[4][2] = {{"E6E8E2", "3E8C52"}, {"E9E3DA", "2A3440"}, {"D9CDB4", "5C3A28"}, {"D8C3A0", "2F5A55"}}; const Color wall = palette::hex(walls[int(kind_)][0]), band = palette::hex(walls[int(kind_)][1]);
    // The floor.
    if (wood) { const float w = 0.16f; for (float x = -W_ * 0.5f; x < W_ * 0.5f - 0.01f; x += w) for (float z = -rng.range(0.0f, 1.6f); z < D_; ) { const float n = rng.range(1.3f, 2.4f), a = std::max(0.0f, z), b = std::min(D_, z + n); if (b > a) mb.addFlatQuad({x + w * 0.5f, 0, (a + b) * 0.5f}, w - 0.004f, b - a - 0.004f, palette::shade(palette::hex(cafe ? "A87646" : "8A5A34"), rng.range(-0.10f, 0.12f))); z += n; } mb.addFlatQuad({0, -0.004f, D_ * 0.5f}, W_, D_, palette::hex("3A2618")); }
    else { mb.pushSurface({120, 0, 60, 0}); const float s = 0.6f; for (int i = 0; float(i) * s < W_; ++i) for (int k = 0; float(k) * s < D_; ++k) mb.addFlatQuad({-W_ * 0.5f + s * (float(i) + 0.5f), 0, s * (float(k) + 0.5f)}, s - 0.008f, s - 0.008f, palette::shade(palette::hex(kind_ == Kind::Clothes ? "CFC8BC" : "D9DAD6"), ((i + k) % 2 ? 0.05f : 0.0f) + rng.range(-0.015f, 0.015f))); mb.popSurface(); mb.addFlatQuad({0, -0.004f, D_ * 0.5f}, W_ + 0.6f, D_ + 0.6f, palette::hex("8E8F8B")); }
    // Three plain walls, with a skirting board and a band of the shop's colour at the top.
    mb.pushSurface(surfaces::Plaster);
    const auto side = [&](const Vec3& c, const Vec3& s, const Vec3& in) { mb.addBox(c, s, wall); const Vec3 thin{std::fabs(in.x) > 0.5f ? 0.02f : s.x, 0, std::fabs(in.z) > 0.5f ? 0.02f : s.z}, face = c + in * 0.10f; mb.addBox({face.x, 0.06f, face.z}, {thin.x, 0.12f, thin.z}, palette::shade(wall, 0.35f)); mb.addBox({face.x, H_ - 0.24f, face.z}, {thin.x, 0.42f, thin.z}, band); };
    side({-W_ * 0.5f - 0.1f, H_ * 0.5f, D_ * 0.5f}, {0.2f, H_, D_ + 0.4f}, {1, 0, 0}); side({W_ * 0.5f + 0.1f, H_ * 0.5f, D_ * 0.5f}, {0.2f, H_, D_ + 0.4f}, {-1, 0, 0}); side({0, H_ * 0.5f, D_ + 0.1f}, {W_, H_, 0.2f}, {0, 0, -1});
    // The front: glass from knee height, and the door.
    const float sill = 0.45f, head = 2.55f, doorW = 1.1f; mb.addBox({0, (head + H_) * 0.5f, -0.1f}, {W_, H_ - head, 0.2f}, wall); mb.addBox({0, H_ - 0.24f, 0.005f}, {W_, 0.42f, 0.02f}, band);
    const auto front = [&](float x0, float x1) { if (x1 - x0 < 0.1f) return; mb.addBox({(x0 + x1) * 0.5f, sill * 0.5f, -0.1f}, {x1 - x0, sill, 0.2f}, wall); mb.addBox({(x0 + x1) * 0.5f, sill + 0.02f, -0.05f}, {x1 - x0, 0.04f, 0.36f}, kWhite); const int n = std::max(1, int((x1 - x0) / 1.9f + 0.5f)); for (int i = 0; i <= n; ++i) mb.addBox({lerpf(x0, x1, float(i) / float(n)), (sill + head) * 0.5f, -0.1f}, {0.07f, head - sill, 0.09f}, band); mb.addBox({(x0 + x1) * 0.5f, head - 0.03f, -0.1f}, {x1 - x0, 0.06f, 0.09f}, band); mb.addBox({(x0 + x1) * 0.5f, 2.05f, -0.1f}, {x1 - x0, 0.045f, 0.07f}, band); };
    front(-W_ * 0.5f, doorX_ - doorW * 0.5f); front(doorX_ + doorW * 0.5f, W_ * 0.5f);
    for (float e : {-0.5f, 0.5f}) { mb.addBox({doorX_ + e * doorW, head * 0.5f, -0.1f}, {0.09f, head, 0.16f}, band); mb.addBox({doorX_ + e * (doorW - 0.17f), 1.08f, -0.08f}, {0.08f, 2.1f, 0.045f}, band); } for (float y : {0.12f, 2.10f}) mb.addBox({doorX_, y, -0.08f}, {doorW - 0.1f, 0.13f, 0.045f}, band); mb.addBox({doorX_, 1.02f, -0.045f}, {doorW - 0.25f, 0.05f, 0.03f}, kSteel); mb.addFlatQuad({doorX_, 0.008f, 0.75f}, 1.3f, 0.9f, palette::hex("35322E"));
    mb.popSurface();

    // The till: a counter near the door, or right across the back of a cafe.
    const bool back = cafe; const float cx = back ? 0.6f : large ? 0.4f : 1.75f, cz = back ? D_ - 2.6f : 2.35f, cw = back ? W_ - 2.6f : 2.5f; const Color top_ = cafe ? palette::hex("C79A62") : kWhite;
    mb.pushSurface(surfaces::Matt); mb.addGroundedBox({cx, 0, cz}, {cw, 0.93f, 0.66f}, band); for (float x = cx - cw * 0.5f + 0.3f; x < cx + cw * 0.5f - 0.1f; x += 0.6f) mb.addBox({x, 0.48f, cz - 0.335f}, {0.5f, 0.70f, 0.012f}, palette::shade(band, -0.12f)); mb.addChamferedBox({cx, 0.93f, cz}, {cw + 0.08f, 0.045f, 0.76f}, 0.02f, top_); mb.popSurface(); block(cx, cz, cw + 0.08f, 0.76f, 1.0f);
    const float tx = back ? cx + cw * 0.5f - 0.75f : cx - 0.35f; mb.pushSurface(surfaces::Paint); mb.addChamferedBox({tx, 0.975f, cz + 0.08f}, {0.36f, 0.11f, 0.34f}, 0.02f, kDark); mb.pushMatrix(); mb.translate({tx, 1.24f, cz + 0.06f}); mb.rotateX(-14); mb.addBox({}, {0.34f, 0.24f, 0.03f}, kDark); mb.addBox({0, 0, 0.017f}, {0.31f, 0.20f, 0.004f}, palette::hex("BFE3F2").withAlpha(0.0f)); mb.addBox({0, 0.05f, 0.020f}, {0.24f, 0.03f, 0.003f}, palette::hex("2C5F88")); mb.popMatrix(); mb.addBox({tx, 1.12f, cz + 0.06f}, {0.05f, 0.14f, 0.04f}, kDark); mb.addBox({tx - 0.38f, 1.0f, cz - 0.18f}, {0.09f, 0.05f, 0.17f}, kDark); mb.addBox({tx - 0.38f, 1.028f, cz - 0.14f}, {0.07f, 0.004f, 0.06f}, kCool); mb.popSurface();
    till_ = {tx, 0, cz - 0.78f}; keeper_ = {tx, 0, cz + 0.72f}; keeperFace_ = 180;

    const std::vector<int> food{Bread, Cereal, Soup, Biscuits, Pasta, Sauce, Crisps, Juice}, read{Novel, Atlas, Cookbook, Textbook, Comic, Novel, Game};
    const auto pick = [&](const std::vector<int>& of, int n, int from) { std::vector<int> v; for (int i = 0; i < n; ++i) v.push_back(of[size_t(from + i) % of.size()]); return v; };
    const float hw = W_ * 0.5f;
    if (kind_ == Kind::Grocer || kind_ == Kind::Books) {
        const auto& of = kind_ == Kind::Grocer ? food : read; const bool w = kind_ == Kind::Books; const float tall = w ? 2.15f : 1.95f;
        const float z0 = 2.0f, z1 = D_ - 0.9f; shelf(mb, {-hw, 0, (z0 + z1) * 0.5f}, 90, z1 - z0, tall, pick(of, large ? 8 : 6, 0), w, false, rng); shelf(mb, {hw, 0, (4.4f + z1) * 0.5f}, -90, z1 - 4.4f, tall, pick(of, large ? 7 : 4, 3), w, false, rng);
        if (w) shelf(mb, {0, 0, D_}, 180, W_ - 1.4f, tall, pick(of, 5, 1), true, false, rng); else shelf(mb, {0, 0, D_}, 180, W_ - 1.4f, tall, {Milk, Juice, Sandwich, Icecream, Milk}, false, true, rng);
        shelf(mb, {cx, 0, cz + 1.62f}, 180, 2.4f, 1.35f, pick(of, 2, 5), w, false, rng); spots_.resize(spots_.size() - 2);       // behind the till: not for customers
        const int isles = large ? 4 : 2; for (int i = 0; i < isles; ++i) { const float x = (float(i) - float(isles - 1) * 0.5f) * (large ? 2.75f : 2.9f), a = 5.6f, b = D_ - 2.3f; for (float e : {-1.0f, 1.0f}) shelf(mb, {x + e * 0.001f, 0, (a + b) * 0.5f}, e * 90, b - a, w ? 1.45f : 1.60f, pick(of, large ? 4 : 3, i * 2 + (e > 0 ? 1 : 4)), w, false, rng); }
        if (w) { for (float x : {-1.35f}) { mb.pushSurface(surfaces::Matt); mb.addChamferedBox({x, 0.70f, 3.9f}, {1.2f, 0.05f, 0.9f}, 0.03f, kWood); for (float ex : {-0.5f, 0.5f}) for (float ez : {-0.36f, 0.36f}) mb.addGroundedBox({x + ex, 0, 3.9f + ez}, {0.06f, 0.70f, 0.06f}, kWood); for (int i = 0; i < 12; ++i) { mb.pushMatrix(); mb.translate({x - 0.45f + 0.18f * float(i % 6), 0.75f, 3.72f + 0.36f * float(i / 6)}); mb.rotateY(rng.range(-9.0f, 9.0f)); static const char* jackets[] = {"B23A2C", "24507A", "E0B23A", "3C7A54", "6A3C78", "E8E2D2"}; for (int k = 0; k < rng.range(2, 5); ++k) mb.addGroundedBox({0, 0.03f * float(k), 0}, {0.15f, 0.028f, 0.22f}, kWhite, palette::hex(jackets[(i + k) % 6])); mb.popMatrix(); } mb.popSurface(); block(x, 3.9f, 1.2f, 0.9f, 0.8f); } }
        else { // Fruit in crates by the window.
            for (int i = 0; i < 2; ++i) { const float x = large ? 3.6f + 1.5f * float(i) : -0.4f + 1.35f * float(i), z = large ? 1.0f : 0.72f; if (!large && i) break; (void)x; mb.pushSurface(surfaces::Matt); mb.addGroundedBox({x, 0, z}, {1.25f, 0.62f, 0.62f}, palette::hex("6E8F4A")); for (int c = 0; c < 2; ++c) { const float bx = x - 0.31f + 0.62f * float(c); mb.addGroundedBox({bx, 0.62f, z}, {0.58f, 0.06f, 0.58f}, kWood); static const char* fruit[] = {"B5281F", "E88A1E", "E8C62E", "6FA03A"}; const Color f = palette::hex(fruit[(i * 2 + c + int(seed % 4u)) % 4]); for (int a = 0; a < 5; ++a) for (int b = 0; b < 5; ++b) mb.addFacetedSphere({bx - 0.22f + 0.11f * float(a) + rng.range(-0.012f, 0.012f), 0.72f + rng.range(0.0f, 0.02f), z - 0.22f + 0.11f * float(b)}, {0.053f, 0.050f, 0.053f}, 7, 10, palette::shade(f, rng.range(-0.08f, 0.08f))); } mb.popSurface(); block(x, z, 1.25f, 0.62f, 0.8f); spots_.push_back({{x, 0, z + 0.80f}, 180, FruitBag}); } }
    } else if (kind_ == Kind::Clothes) {
        shelf(mb, {-hw, 0, D_ * 0.5f + 0.6f}, 90, D_ - 4.2f, 1.9f, {Tshirt, Jeans, Trainers, Tshirt, Jeans}, true, false, rng); shelf(mb, {hw, 0, D_ * 0.5f + 1.9f}, -90, D_ - 5.2f, 1.9f, {Trainers, Jeans, Tshirt}, true, false, rng);
        const int across = large ? 3 : 2; for (int i = 0; i < across; ++i) for (int k = 0; k < (large ? 3 : 2); ++k) { const float x = (float(i) - float(across - 1) * 0.5f) * 3.0f, z = 5.6f + 2.9f * float(k); static const int hung[][2] = {{Jumper, Jacket}, {Dress, Jumper}, {Jacket, Dress}}; rail(mb, {x, 0, z}, 90, 1.9f, {hung[(i + k) % 3][0], hung[(i + k) % 3][1]}, rng); }
        // Dummies in the window, and somewhere to try things on.
        for (int i = 0; i < 2; ++i) { const float x = (large ? 3.4f : -0.6f) + 0.95f * float(i); if (!large && x > cx - cw * 0.5f - 0.2f && i) break; mb.pushMatrix(); mb.translate({x, 0.10f, 0.62f}); mb.addGroundedBox({0, -0.10f, 0}, {0.75f, 0.10f, 0.62f}, kWhite); mb.scale(1.0f / M); citizenmesh::Look l; l.woman = i == 0; l.stage = citizenmesh::Stage::Adult; mb.rotateY(180); citizenmesh::build(mb, CitizenRole::Resident, int32_t(4100 + (seed % 97u) + uint32_t(i) * 31u), citizenmesh::kStand, 1, nullptr, &l); mb.popMatrix(); block(x, 0.62f, 0.75f, 0.62f, 1.9f); }
        mb.pushSurface(surfaces::Cloth); for (int i = 0; i < 3; ++i) { const float x = -hw + 1.6f + 1.25f * float(i); for (int f = 0; f < 9; ++f) mb.addGroundedBox({x - 0.44f + 0.11f * float(f), 0.10f, D_ - 1.15f + (f % 2 ? 0.03f : 0.0f)}, {0.115f, 2.05f, 0.05f}, palette::shade(palette::hex("7A2F3A"), f % 2 ? 0.12f : 0.0f)); mb.addBox({x + 0.60f, 1.1f, D_ - 0.58f}, {0.06f, 2.2f, 1.16f}, wall); } mb.addBox({-hw + 2.85f, 2.22f, D_ - 1.15f}, {3.9f, 0.06f, 0.06f}, kSteel); mb.popSurface(); block(-hw + 2.7f, D_ - 0.6f, 4.2f, 1.2f, 2.2f);
        mb.pushSurface(surfaces::Paint); mb.addBox({hw - 1.9f, 1.15f, D_ - 0.03f}, {1.1f, 2.1f, 0.05f}, kDark); mb.popSurface(); mb.pushSurface(surfaces::Glass); mb.addBox({hw - 1.9f, 1.15f, D_ - 0.062f}, {1.0f, 2.0f, 0.012f}, palette::hex("AFC3CC").withAlpha(0.1f)); mb.popSurface();
    } else {
        // Cakes under glass along the counter, the machine and the menu behind.
        mb.pushSurface(surfaces::Paint); const float gx = cx - 0.75f; for (int i = 0; i < 2; ++i) { const float y = 0.98f + 0.20f * float(i); mb.addBox({gx, y, cz}, {1.9f, 0.015f, 0.42f - 0.10f * float(i)}, kSteel); for (int k = 0; k < 8; ++k) item(mb, kGoods[k % 3 == 2 ? Breakfast : Cake], {gx - 0.80f + 0.228f * float(k), y + 0.008f, cz}, palette::hex(k % 2 ? "6A3A20" : "E7C48A"), palette::hex(k % 2 ? "F0D9C0" : "B5304A"), rng); } for (float e : {-0.96f, 0.96f}) mb.addBox({gx + e, 1.20f, cz}, {0.02f, 0.46f, 0.46f}, kSteel); mb.addBox({gx, 1.43f, cz}, {1.95f, 0.02f, 0.46f}, kSteel); mb.addBox({gx, 1.41f, cz - 0.18f}, {1.85f, 0.015f, 0.03f}, kGlow);
        const float bz = D_ - 0.42f; mb.addGroundedBox({cx, 0, bz}, {cw, 0.92f, 0.62f}, palette::shade(band, 0.1f)); mb.addChamferedBox({cx, 0.92f, bz}, {cw, 0.04f, 0.68f}, 0.02f, top_); block(cx, bz, cw, 0.68f, 1.0f); mb.pushSurface(surfaces::Metal); mb.addChamferedBox({cx - 0.4f, 0.96f, bz}, {0.95f, 0.46f, 0.46f}, 0.05f, palette::hex("C6CBCF")); mb.popSurface(); mb.addBox({cx - 0.4f, 1.24f, bz - 0.235f}, {0.80f, 0.08f, 0.02f}, kDark); for (float x : {-0.25f, 0.0f, 0.25f}) mb.addCylinder({cx - 0.4f + x, 1.07f, bz - 0.27f}, 0.035f, 0.035f, 0.07f, 10, kDark, true, true); for (int i = 0; i < 9; ++i) item(mb, kGoods[Coffee], {cx - 0.78f + 0.095f * float(i), 1.425f, bz}, kWhite, kWhite, rng); for (int i = 0; i < 7; ++i) mb.addCylinder({cx + 0.45f + 0.17f * float(i), 0.96f, bz + 0.05f}, 0.065f, 0.065f, 0.20f, 12, palette::shade(palette::hex(i % 2 ? "B9793A" : "4A2C1A"), rng.range(-0.1f, 0.1f)), true);
        for (int i = 0; i < 3; ++i) { const float x = cx - 1.7f + 1.7f * float(i); mb.addBox({x, 2.20f, D_ - 0.03f}, {1.45f, 0.95f, 0.04f}, palette::hex("23312C")); mb.addBox({x, 2.20f, D_ - 0.02f}, {1.55f, 1.05f, 0.03f}, kWood); static const char* menu[3][3] = {{"COFFEE", "TEA", "HOT MILK"}, {"CAKE", "SCONES", "TOAST"}, {"BREAKFAST", "SOUP", "PIE"}}; for (int k = 0; k < 3; ++k) { mb.pushMatrix(); mb.translate({x, 2.47f - 0.27f * float(k), D_ - 0.055f}); mb.rotateY(180); words(mb, menu[i][k], {}, 0.11f, palette::hex("F1EDE0")); mb.popMatrix(); } }
        for (int i = 0; i < 4; ++i) { static const int served[] = {Cake, Breakfast, Coffee, Tea}; spots_.push_back({{gx - 0.75f + 0.62f * float(i), 0, cz - 0.80f}, 0, served[i]}); } mb.popSurface();
        // Tables for two and four.
        const float tz[] = {1.75f, 4.05f, 6.35f}; for (int k = 0; k < 3; ++k) for (int i = 0; i < 3; ++i) { const float x = -hw + 1.35f + (W_ - 2.7f) * 0.5f * float(i), z = tz[k]; if (k == 0 && std::fabs(x - doorX_) < 1.3f) continue; if (k == 2 && i == 1) continue;
            mb.pushSurface(surfaces::Matt); mb.addCylinder({x, 0.71f, z}, 0.40f, 0.40f, 0.035f, 22, kWood, true, true); mb.addCylinder({x, 0, z}, 0.035f, 0.035f, 0.71f, 10, kDark, false); mb.addCylinder({x, 0, z}, 0.24f, 0.22f, 0.03f, 16, kDark, true); if (rng.chance(0.7f)) item(mb, kGoods[Coffee], {x - 0.12f, 0.745f, z + 0.1f}, kWhite, palette::hex("5A3820"), rng); if (rng.chance(0.5f)) item(mb, kGoods[Cake], {x + 0.14f, 0.745f, z - 0.06f}, palette::hex("6A3A20"), palette::hex("F0D9C0"), rng); mb.addCylinder({x, 0.745f, z}, 0.022f, 0.030f, 0.09f, 10, kWhite, false); mb.addFacetedSphere({x, 0.87f, z}, {0.045f, 0.05f, 0.045f}, 6, 8, palette::hex(i % 2 ? "D9789B" : "E8C54A"));
            block(x, z, 0.62f, 0.62f, 0.8f);
            for (float e : {-1.0f, 1.0f}) { const float sx = x + e * 0.66f; mb.addChamferedBox({sx, 0.42f, z}, {0.38f, 0.035f, 0.38f}, 0.03f, kWood); for (float a : {-0.16f, 0.16f}) for (float b : {-0.16f, 0.16f}) mb.addGroundedBox({sx + a, 0, z + b}, {0.028f, 0.42f, 0.028f}, kWood); for (float b : {-0.16f, 0.16f}) mb.addBox({sx + e * 0.17f, 0.66f, z + b}, {0.026f, 0.46f, 0.026f}, kWood); for (float y : {0.62f, 0.76f, 0.87f}) mb.addBox({sx + e * 0.17f, y, z}, {0.020f, 0.055f, 0.32f}, kWood); block(sx, z, 0.34f, 0.34f, 0.9f); seats_.push_back({{sx - e * 0.01f, 0.445f, z}, e > 0 ? -90.0f : 90.0f, {sx, 0, z + 0.55f}}); }
            mb.popSurface(); }
    }
    // Signs on the wall, and the lamps.
    { mb.pushMatrix(); mb.translate({cafe ? -hw + 0.02f : 0, H_ - 0.24f, cafe ? D_ * 0.45f : D_ - 0.025f}); mb.rotateY(cafe ? 90 : 180); static const char* say_[] = {"FRESH TODAY", "NEW SEASON", "READ MORE", "FRESH COFFEE"}; words(mb, say_[int(kind_)], {}, 0.17f, kWhite); mb.popMatrix(); }
    top.pushSurface(surfaces::Matt); const Vec3 a{-hw - 0.2f, H_, -0.2f}, b{hw + 0.2f, H_, -0.2f}, c{hw + 0.2f, H_, D_ + 0.2f}, d{-hw - 0.2f, H_, D_ + 0.2f}; top.addQuad(a, b, c, d, palette::hex("E4E3DE"));
    if (cafe) for (const float z : {2.4f, 5.2f, 8.4f}) for (const float x : {-2.6f, 0.2f, 3.0f}) { top.addBox({x, H_ - 0.35f, z}, {0.012f, 0.70f, 0.012f}, kDark); top.addCylinder({x, H_ - 0.92f, z}, 0.19f, 0.05f, 0.22f, 18, band, false); top.addFacetedSphere({x, H_ - 0.90f, z}, {0.07f, 0.07f, 0.07f}, 7, 10, kGlow); top.addCylinder({x, H_ - 0.925f, z}, 0.17f, 0.17f, 0.004f, 18, kGlow, true, true); }
    else for (float z = 1.6f; z < D_ - 0.6f; z += 2.4f) for (float x = -hw + 1.6f; x < hw - 0.6f; x += 2.15f) { top.addBox({x, H_ - 0.012f, z}, {1.25f, 0.024f, 0.36f}, kWhite); top.addBox({x, H_ - 0.026f, z}, {1.15f, 0.006f, 0.28f}, kGlow); }
    top.popSurface();
    mb.toMesh(room_); top.toMesh(ceiling_);

    chart();
}

void Indoors::chart() {
    const float hw = W_ * 0.5f;
    cols_ = int(W_ / kCell) + 1; rows_ = int(D_ / kCell) + 1; open_.assign(size_t(cols_) * size_t(rows_), 0);
    for (int k = 0; k < rows_; ++k) for (int i = 0; i < cols_; ++i) open_[size_t(k * cols_ + i)] = !solid(-hw + float(i) * kCell, float(k) * kCell, 0.23f);
    // Only what can be walked to from the door counts.
    std::vector<uint8_t> seen(open_.size(), 0); std::vector<int> list; const int from = int(startZ_ / kCell) * cols_ + int((doorX_ + hw) / kCell + 0.5f); if (open_[size_t(from)]) { list.push_back(from); seen[size_t(from)] = 1; }
    for (size_t n = 0; n < list.size(); ++n) { const int i = list[n] % cols_, k = list[n] / cols_; for (const auto& q : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const int x = i + q.first, z = k + q.second; if (x < 0 || z < 0 || x >= cols_ || z >= rows_) continue; const size_t at = size_t(z * cols_ + x); if (open_[at] && !seen[at]) { seen[at] = 1; list.push_back(int(at)); } } }
    open_ = seen;
}

bool Indoors::solid(float x, float z, float r) const {
    if (std::fabs(x) > W_ * 0.5f - r || z < r || z > D_ - r) return true;
    if (kind_ > Kind::Home && !flat_ && (liftOpen_ < 0.7f || liftFor_ >= 0) && std::fabs(x) < 1.1f + r && std::fabs(z - (D_ - 2.2f)) < 0.08f + r) return true;
    for (const Block& b : blocks_) { const float dx = std::max(0.0f, std::fabs(x - b.x) - b.hw), dz = std::max(0.0f, std::fabs(z - b.z) - b.hd); if (dx * dx + dz * dz < r * r) return true; }
    return false;
}

// The other side of the road, as it would be round here.
void Indoors::street(uint32_t seed) {
    Rng rng(int32_t((seed >> 3) & 0x7FFFFFFF)); MeshBuilder mb; mb.translate({0, -streetDrop_ * M, 0});
    mb.pushMatrix(); mb.scale(M); mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0, -0.03f, -1.6f}, 120, 2.9f, palette::Pavement); mb.addFlatQuad({0, -0.03f, -12.0f}, 120, 2.6f, palette::Pavement); mb.popSurface(); mb.pushSurface(surfaces::Asphalt); mb.addFlatQuad({0, -0.15f, -6.9f}, 120, 7.8f, palette::Asphalt); mb.popSurface(); mb.pushSurface(surfaces::Stone); for (float z : {-3.05f, -10.75f}) mb.addBox({0, -0.09f, z}, {120, 0.13f, 0.14f}, palette::KerbFace); mb.popSurface();
    mb.pushSurface(surfaces::RoadPaint); const Color line = region::uk() ? palette::RoadMarking : palette::RoadYellow; for (float x = -58; x < 58; x += 5.0f) mb.addFlatQuad({x, -0.143f, -6.9f}, 2.4f, 0.11f, line); mb.popSurface(); mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, -0.05f, -53}, 160, 80, palette::GrassLow); mb.popSurface(); mb.popMatrix();
    static const char* row[] = {"grow_res_terrace", "grow_com_shop", "grow_res_house", "grow_com_parade", "grow_res_terrace", "grow_res_house", "grow_com_shop"}; float x = -5.2f; const int first = int(seed % 7u);
    for (int i = 0; x < 5.4f && i < 9; ++i) { const BuildingDef* d = buildingdb::get(row[size_t(first + i) % 7]); if (!d) continue; mb.pushMatrix(); mb.translate({x + float(d->sizeX) * 0.5f, -0.004f, -13.4f * M - float(d->sizeZ) * 0.5f}); buildingmesh::build(mb, *d, rng.range(1, 9000)); mb.popMatrix(); x += float(d->sizeX); }
    for (float tx : {-3.1f, -0.95f, 1.35f, 3.4f}) { mb.pushMatrix(); mb.translate({tx, -0.003f, -11.6f * M}); nature::buildStreetTree(mb, rng.range(1, 1 << 20), false, {}); mb.popMatrix(); }
    if (kind_ == Kind::School) {
        // A playing field on one side and a playground on the other.
        mb.pushMatrix(); mb.scale(M); const float e = W_ * 0.5f + 0.2f; mb.pushSurface(surfaces::Ground); mb.addFlatQuad({e + 30, -0.08f, 20}, 60, 40, palette::GrassLow); mb.popSurface(); mb.pushSurface(surfaces::Asphalt); mb.addFlatQuad({-e - 12, -0.06f, 14}, 24, 28, palette::Asphalt); mb.popSurface(); mb.pushSurface(surfaces::Ground); mb.addFlatQuad({-e - 44, -0.08f, 20}, 40, 40, palette::GrassLow); mb.popSurface();
        for (float z : {3.0f, 25.0f}) { mb.addFlatQuad({e + 16, -0.07f, z}, 26, 0.12f, kWhite); } for (float x : {3.0f, 16.0f, 29.0f}) mb.addFlatQuad({e + x, -0.07f, 14}, 0.12f, 22, kWhite); for (float x : {3.0f, 29.0f}) { for (float z : {12.0f, 16.0f}) mb.addCylinder({e + x, 0, z}, 0.05f, 0.05f, 2.2f, 8, kWhite, true); mb.addBox({e + x, 2.2f, 14}, {0.10f, 0.10f, 4.1f}, kWhite); }
        static const char* chalk[] = {"E8C54A", "D2452C", "3C8CC8", "4CA05A"}; for (int i = 0; i < 8; ++i) mb.addFlatQuad({-e - 4.0f, -0.052f, 6.0f + 0.62f * float(i)}, i % 3 == 1 ? 1.2f : 0.58f, 0.56f, palette::hex(chalk[i % 4])); for (float x : {-9.0f, -7.0f}) for (float z : {9.0f, 11.0f}) mb.addCylinder({-e + x, 0, z}, 0.05f, 0.05f, 2.3f, 8, palette::hex("C23A2A"), true); for (int i = 0; i < 6; ++i) { mb.addBox({-e - 8, 2.3f, 9.0f + 0.4f * float(i)}, {2.0f, 0.05f, 0.05f}, palette::hex("E8C54A")); mb.addBox({-e - 7.0f, 0.4f + 0.36f * float(i), 10}, {0.05f, 0.05f, 2.0f}, palette::hex("3C8CC8")); }
        for (float x = -e - 24; x < e + 34; x += 2.5f) if (std::fabs(x) > e + 1) mb.addGroundedBox({x, -0.05f, 29}, {0.07f, 1.5f, 0.07f}, palette::hex("3F6A4E")); for (float y : {0.5f, 1.0f, 1.4f}) { mb.addBox({e + 17, y, 29}, {34, 0.04f, 0.04f}, palette::hex("3F6A4E")); mb.addBox({-e - 12, y, 29}, {24, 0.04f, 0.04f}, palette::hex("3F6A4E")); } mb.popMatrix();
        for (int i = 0; i < 7; ++i) { const float s = i % 2 ? 1.0f : -1.0f; mb.pushMatrix(); mb.translate({s * (e + (s > 0 ? 35.0f : 27.0f) + 1.5f * float(i % 3)) * M, -0.010f, (4.0f + 3.6f * float(i)) * M}); nature::buildStreetTree(mb, rng.range(1, 1 << 20), false, {}); mb.popMatrix(); }
        for (int i = 0; i < 6; ++i) if (const BuildingDef* d = buildingdb::get(i % 3 ? "grow_res_house" : "grow_res_terrace")) { const float s = i % 2 ? 1.0f : -1.0f; mb.pushMatrix(); mb.translate({s * ((e + 44) * M + float(d->sizeZ) * 0.5f), -0.008f, (4.0f + 11.0f * float(i / 2)) * M * 1.6f}); mb.rotateY(-90.0f * s); buildingmesh::build(mb, *d, rng.range(1, 9000)); mb.popMatrix(); }
    }
    if (streetDrop_ > 0) {
        // From up here there is a city to look at.
        mb.pushMatrix(); mb.scale(M); mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, -0.10f, -330}, 900, 480, palette::GrassLow); mb.popSurface(); mb.pushSurface(surfaces::Asphalt); for (float z : {-48.0f, -92.0f, -140.0f}) mb.addFlatQuad({0, -0.02f, z}, 500, 8, palette::Asphalt); for (float x : {-75.0f, -26.0f, 27.0f, 78.0f}) mb.addFlatQuad({x, -0.03f, -190}, 8, 330, palette::Asphalt); mb.popSurface(); mb.popMatrix();
        static const char* far[] = {"grow_off_low", "grow_res_block", "grow_off_tower", "grow_res_house", "grow_res_tower", "grow_com_store", "grow_res_terrace", "grow_res_highrise"}; const float across[] = {-100, -50, 0, 52, 102}, deep[] = {-70, -116, -166}; for (int k = 0; k < 3; ++k) for (int i = 0; i < 5; ++i) if (const BuildingDef* d = buildingdb::get(far[size_t(rng.range(0, 8))])) { mb.pushMatrix(); mb.translate({(across[i] + rng.range(-7.0f, 7.0f)) * M, -0.004f, deep[k] * M}); buildingmesh::build(mb, *d, rng.range(1, 9000)); mb.popMatrix(); }
    }
    if (kind_ == Kind::Home) {
        // The back garden, and the backs of the houses behind.
        const Color fence = palette::hex("8A6A48"); mb.pushMatrix(); mb.scale(M); mb.pushSurface(surfaces::Ground); mb.addFlatQuad({0, -0.12f, 40}, 90, 59.6f, palette::GrassLow); mb.popSurface(); mb.pushSurface(surfaces::Paving); mb.addFlatQuad({0.5f, -0.10f, 11.8f}, 7.5f, 3.0f, palette::Pavement); mb.popSurface(); mb.pushSurface(surfaces::Matt);
        for (float e : {-6.0f, 8.0f}) for (float z = 10.4f; z < 26.0f; z += 0.16f) mb.addGroundedBox({e, -0.1f, z}, {0.03f, 1.65f, 0.15f}, palette::shade(fence, rng.range(-0.08f, 0.08f))); for (float x = -6.0f; x < 8.0f; x += 0.16f) mb.addGroundedBox({x, -0.1f, 26.0f}, {0.15f, 1.65f, 0.03f}, palette::shade(fence, rng.range(-0.08f, 0.08f)));
        mb.addGroundedBox({6.2f, -0.1f, 23.8f}, {2.2f, 2.0f, 1.8f}, palette::hex("6E8468")); mb.pushMatrix(); mb.translate({6.2f, 2.05f, 23.8f}); mb.rotateX(8); mb.addBox({}, {2.5f, 0.08f, 2.2f}, palette::hex("4A4E52")); mb.popMatrix(); mb.addBox({6.0f, 0.8f, 22.88f}, {0.8f, 1.7f, 0.04f}, palette::hex("5A6E56")); mb.addGroundedBox({2.2f, -0.1f, 12.2f}, {1.3f, 0.72f, 0.8f}, kWood); mb.popSurface(); mb.popMatrix();
        for (const Vec3& p : {Vec3{-3.6f, 0, 21}, {3.4f, 0, 24.4f}, {-12, 0, 18}, {13, 0, 21}}) { mb.pushMatrix(); mb.translate({p.x * M, -0.012f, p.z * M}); nature::buildStreetTree(mb, rng.range(1, 1 << 20), false, {}); mb.popMatrix(); } for (int i = 0; i < 9; ++i) { mb.pushMatrix(); mb.translate({(i < 5 ? -5.3f : 7.3f) * M, -0.012f, (13.0f + 2.3f * float(i % 5)) * M}); if (i % 2) nature::buildFlowerPatch(mb, i + int(seed % 50u)); else nature::buildBush(mb, i + int(seed % 50u)); mb.popMatrix(); }
        for (int i = 0; i < 4; ++i) if (const BuildingDef* d = buildingdb::get(i % 2 ? "grow_res_house" : "grow_res_cottage")) { mb.pushMatrix(); mb.translate({-3.6f + 2.3f * float(i), -0.014f, 42.0f * M + float(d->sizeZ) * 0.5f}); mb.rotateY(180); buildingmesh::build(mb, *d, rng.range(1, 9000)); mb.popMatrix(); }
    }
    mb.toMesh(street_);
    traffic_ = ActorBatch{}; cars_.clear(); const VehicleKind kinds[] = {VehicleKind::Hatchback, VehicleKind::Car, VehicleKind::Van, VehicleKind::Suv, VehicleKind::Taxi, VehicleKind::Bus}; for (int i = 0; i < 6; ++i) cars_.push_back(traffic_.add([&](MeshBuilder& v) { vehiclemesh::build(v, kinds[i], 3000 + i * 131 + int(seed % 5u) * 17); }));
}

// --- coming in ------------------------------------------------------------------

void Indoors::begin(const BuildingInstance& b, const Life& me, const AgentManager& agents, float hour, bool wet, int force) {
    if (b.def->archetype == BuildingArchetype::Hospital) { flat_ = false; floor_ = 0; streetDrop_ = 0; admit(b, me, agents, hour, wet); return; }
    if (fits(*b.def)) { arrive(b, me, agents, hour, wet); return; }
    flat_ = false; floor_ = 0; streetDrop_ = 0;
    building_ = b.id; const uint32_t seed = uint32_t(b.id) * 2654435761u + uint32_t(b.origin.x * 31 + b.origin.z); const bool large = b.def->archetype == BuildingArchetype::BigBox;
    kind_ = force >= 0 ? Kind(force % kShops) : large ? Kind((seed >> 9) % 2u) : Kind((seed >> 9) % uint32_t(kShops)); title_ = kTitles[region::uk() ? 1 : 0][int(kind_)];
    rng_ = Rng(int32_t(seed & 0x7FFFFFFF)); lay(seed, large); street(seed); batch_ = ActorBatch{}; bodies_.clear(); people_.clear(); waiting_.clear(); basket_.clear(); exit_ = Exit::None; on_ = true; served_ = gaveUp_ = 0; sold_ = 0; mySeat_ = -1;
    at_ = {doorX_, 0, 0.85f}; yaw_ = face_ = 8; pitch_ = -8; pace_ = 0; fade_ = 0.7f; clock_ = 0; note_.clear(); noteFor_ = 0;
    // Whoever the city has: real names and faces.
    std::vector<Someone> found = residents(agents, seed, large ? 16 : 11, hour, wet);
    Someone keeper = found.front(); keeper.doing = Doing::Keep; keeper.at = keeper_; keeper.face = keeperFace_; people_.push_back(keeper); found.erase(found.begin());
    const bool cafe = kind_ == Kind::Cafe; const int now = std::min(int(found.size()), hour < 7.0f || hour > 21.0f ? 2 : large ? 9 : 5);
    for (int i = 0; i < int(found.size()); ++i) { Someone s = found[size_t(i)]; if (i >= now) { waiting_.push_back(s); continue; }
        s.visits = rng_.range(1, 4);
        if (cafe && i < 4 && size_t(i * 2) < seats_.size()) { s.seat = i * 2 + rng_.range(0, 2); if (size_t(s.seat) >= seats_.size()) s.seat = i * 2; seats_[size_t(s.seat)].who = 1; s.at = seats_[size_t(s.seat)].at; s.face = seats_[size_t(s.seat)].face; s.doing = Doing::Sit; s.left = rng_.range(8.0f, 60.0f); }
        else { s.spot = freeSpot(-1); if (s.spot < 0) { waiting_.push_back(s); continue; } s.at = spots_[size_t(s.spot)].at; s.face = spots_[size_t(s.spot)].face; s.doing = Doing::Look; s.left = rng_.range(1.0f, 8.0f); }
        people_.push_back(s); }
    cues_.push_back(Player::Cue::Door); say(cafe ? "Order at the counter, then take a seat." : "Pick up what you like, then pay at the till.", 6); place(me);
}

std::vector<Indoors::Someone> Indoors::residents(const AgentManager& agents, uint32_t seed, int many, float hour, bool wet) const {
    std::vector<Someone> found; const int all = agents.personCount(), start = all ? int(seed % uint32_t(all)) : 0;
    for (int i = 0; i < all && int(found.size()) < many; ++i) { const AgentManager::Person p = agents.person((start + i * 7) % all); if (p.name.empty() || p.age < 16) continue; bool twice = false; for (const Someone& s : found) twice = twice || s.name == p.name; if (twice) continue; Someone s; s.seed = p.seed; s.look = p.look; s.look.keyed = s.look.middle = false; s.look.arms = citizenmesh::Arms::Free; s.name = p.name; s.age = p.age; if (p.mind) s.thought = p.mind->thought(hour, wet); found.push_back(s); }
    // Quiet streets, or a town too new to have many people: make up the numbers.
    static const char* first[] = {"Alex", "Sara", "Tom", "Grace", "Omar", "Ruth", "Leo", "Nina"}; static const char* last[] = {"Hill", "Okafor", "Walsh", "Reid", "Costa", "Novak", "Shaw"};
    while (int(found.size()) < std::max(6, many * 2 / 3)) { const uint32_t n = uint32_t(found.size()); Someone s; s.seed = 700u + n * 97u + seed % 89u; s.look.woman = n % 2; s.look.frame = uint8_t(n % 3); { const float tone = region::tone(float((n * 61u + seed * 17u) % 100u) * 0.01f); s.look.skin = uint8_t(tone > 0.55f ? 2 : tone > 0.30f ? 1 : 0); } s.name = std::string(first[n % 8]) + " " + last[(n * 3 + seed) % 7u]; found.push_back(s); }
    return found;
}

int Indoors::freeSpot(int not_) {
    for (int tries = 0; tries < 30 && !spots_.empty(); ++tries) { const int i = rng_.range(0, int(spots_.size())); if (i == not_ || solid(spots_[size_t(i)].at.x, spots_[size_t(i)].at.z, 0.2f)) continue; const Vec3& p = spots_[size_t(i)].at; bool taken = flat(p, at_) < 0.6f; for (const Someone& s : people_) taken = taken || flat(s.at, p) < 0.55f || (s.spot >= 0 && flat(spots_[size_t(s.spot)].at, p) < 0.55f); if (!taken) return i; }
    return -1;
}

// --- people ---------------------------------------------------------------------

void Indoors::send(Someone& s, const Vec3& to) {
    s.to = to; s.aim = s.at; s.stuck = 0; s.far.assign(open_.size(), 0xFFFF); const float hw = W_ * 0.5f; int best = -1; float near = 1e9f;
    for (int k = 0; k < rows_; ++k) for (int i = 0; i < cols_; ++i) if (open_[size_t(k * cols_ + i)]) { const float d = std::hypot(-hw + float(i) * kCell - to.x, float(k) * kCell - to.z); if (d < near) { near = d; best = k * cols_ + i; } }
    if (best < 0) return; std::vector<int> list{best}; s.far[size_t(best)] = 0;
    for (size_t n = 0; n < list.size(); ++n) { const int i = list[n] % cols_, k = list[n] / cols_; const uint16_t next = uint16_t(s.far[size_t(list[n])] + 1); for (const auto& q : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const int x = i + q.first, z = k + q.second; if (x < 0 || z < 0 || x >= cols_ || z >= rows_) continue; const size_t at = size_t(z * cols_ + x); if (open_[at] && s.far[at] == 0xFFFF) { s.far[at] = next; list.push_back(int(at)); } } }
}

bool Indoors::goes(Someone& s, float dt) {
    const float hw = W_ * 0.5f; const float left = flat(s.at, s.to); if (left < 0.10f || s.far.empty()) { s.pace = 0; return true; }
    // Keep to the way chosen until it is reached. From there, or if something is now in the
    // way, look down the slope for the furthest square that can be walked to in a straight line.
    const auto clear = [&](const Vec3& p) { const int n = std::max(2, int(flat(s.at, p) / 0.10f)); for (int i = 1; i <= n; ++i) { const Vec3 q = lerp(s.at, p, float(i) / float(n)); if (solid(q.x, q.z, 0.185f)) return false; } return true; };
    if (left < 0.8f && clear(s.to)) s.aim = s.to;
    else if (flat(s.at, s.aim) < 0.07f || !clear(s.aim)) {
        int i = std::clamp(int((s.at.x + hw) / kCell + 0.5f), 0, cols_ - 1), k = std::clamp(int(s.at.z / kCell + 0.5f), 0, rows_ - 1), hi = i, hk = k; float bd = 1e9f;
        const auto centre = [&](int x, int z) { return Vec3{-hw + float(x) * kCell, 0, float(z) * kCell}; };
        for (int dz = -2; dz <= 2; ++dz) for (int dx = -2; dx <= 2; ++dx) { const int x = i + dx, z = k + dz; if (x < 0 || z < 0 || x >= cols_ || z >= rows_ || !open_[size_t(z * cols_ + x)]) continue; if (const float d = flat(centre(x, z), s.at); d < bd) { bd = d; hi = x; hk = z; } }
        s.aim = centre(hi, hk); i = hi; k = hk;
        for (int n = 0; n < 24; ++n) { int bi = i, bk = k; uint16_t low = s.far[size_t(k * cols_ + i)]; for (const auto& q : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const int x = i + q.first, z = k + q.second; if (x < 0 || z < 0 || x >= cols_ || z >= rows_) continue; if (const uint16_t f = s.far[size_t(z * cols_ + x)]; f < low) { low = f; bi = x; bk = z; } } if (bi == i && bk == k) break; i = bi; k = bk; if (clear(centre(i, k))) s.aim = centre(i, k); else if (n > 8) break; }
    }
    const Vec3 aim = s.aim;
    Vec3 way = aim - s.at; way.y = 0; const float n = std::max(0.001f, way.length()); way = way / n;
    // Give way to whoever is in front, and step round them.
    float slow = 1.0f; Vec3 aside{}; const auto near = [&](const Vec3& p, float r) { const Vec3 d{p.x - s.at.x, 0, p.z - s.at.z}; const float q = d.length(); if (q > 1.0f || q < 0.001f) return; const float ahead = dot(d / q, way); if (ahead > 0.35f && q < r + 0.45f) { slow = std::min(slow, saturate((q - r) / 0.35f)); const Vec3 side = rightOf(way); aside += side * (dot(d, side) > 0 ? -0.55f : 0.55f); } };
    for (const Someone& o : people_) if (&o != &s && o.doing != Doing::Sit && o.doing != Doing::Bed && o.doing != Doing::Away) near(o.at, 0.42f); near(at_, 0.45f);
    s.pace = glide(s.pace, 1.15f * slow, 6, dt); s.stuck = slow < 0.3f || s.idle > 0.4f ? s.stuck + dt : std::max(0.0f, s.stuck - dt * 0.7f); if (s.stuck > 1.2f) { aside = aside * 1.8f; } if (s.stuck > 3.0f) { slow = std::max(slow, 0.6f); aside = {}; s.pace = std::max(s.pace, 0.65f); }      // somebody has to squeeze past
    const Vec3 step = way * (s.pace * dt) + aside * (0.7f * dt); const Vec3 was = s.at; if (!solid(s.at.x + step.x, s.at.z + step.z, 0.18f) || solid(s.at.x, s.at.z, 0.18f)) s.at += step; else if (!solid(s.at.x + step.x, s.at.z, 0.18f)) s.at.x += step.x; else if (!solid(s.at.x, s.at.z + step.z, 0.18f)) s.at.z += step.z;
    const float moved = flat(was, s.at); s.idle = moved < 0.1f * dt ? s.idle + dt : 0.0f; s.stride += moved * M / (citizenmesh::kStride * motion::reach(citizenmesh::gaitOf(int32_t(s.seed & 0x7FFFFFFF), s.look))); if (moved > 0.0004f) s.face = turnTo(s.face, std::atan2(way.x, way.z) * kRad2Deg, dt * 8); if (s.stuck > 7.0f && s.idle < 2.0f) s.stuck = 1.3f; if (s.stuck > 7.0f) { s.stuck = 0; ++gaveUp_; return true; }
    return false;
}

void Indoors::live(Someone& s, int index, float dt) {
    if (kind_ == Kind::School) { attend(s, dt); return; }
    if (kind_ > Kind::School && kind_ < Kind::Home) { mingle(s, index, dt); return; }
    if (kind_ > Kind::Hospital) { potter(s, dt); return; }
    if (kind_ == Kind::Hospital && care(s, index, dt)) return;
    const Vec3 door{doorX_, 0, 0.45f}; const bool cafe = kind_ == Kind::Cafe;
    const auto on = [&] { if (s.visits-- > 0 && !cafe && kind_ != Kind::Hospital) { const int n = freeSpot(s.spot); if (n >= 0) { s.spot = n; s.doing = Doing::Browse; send(s, spots_[size_t(n)].at); return; } } s.spot = -1; s.doing = Doing::Queue; s.place = -1; };
    // Places in the queue run back from the till, away from the counter's end.
    const auto placeAt = [&](int n) { return cafe ? Vec3{till_.x - 0.15f * float(n), 0, till_.z - 0.66f * float(n)} : Vec3{till_.x - 0.66f * float(n), 0, till_.z}; };
    switch (s.doing) {
        case Doing::Keep: {
            const Someone* served = nullptr; for (const Someone& o : people_) if (o.doing == Doing::Pay) served = &o; const bool you = flat(at_, till_) < 1.4f; const Vec3 to = served ? served->at : you ? at_ : s.at + facing(keeperFace_ + 25.0f * std::sin(clock_ * 0.23f)); s.face = turnTo(s.face, std::atan2(to.x - s.at.x, to.z - s.at.z) * kRad2Deg, dt * 4); s.pose = served ? citizenmesh::kWork : citizenmesh::kStand; break; }
        case Doing::Browse: if (goes(s, dt)) { s.doing = Doing::Look; s.left = rng_.range(3.0f, 9.0f); s.pose = rng_.chance(0.15f) ? citizenmesh::kPhone : citizenmesh::kStand; } break;
        case Doing::Look: s.pace = 0; if (s.spot >= 0) s.face = turnTo(s.face, spots_[size_t(s.spot)].face, dt * 5); s.left -= dt; if (s.left < 1.4f && s.pose != citizenmesh::kPhone) s.pose = citizenmesh::kWork; if (s.left <= 0) { s.pose = citizenmesh::kStand; on(); } break;
        case Doing::Queue: {
// Join at the tail, and move up as those in front are served.
            int waiting = 0, before = 0; for (const Someone& o : people_) if (&o != &s && o.place >= 0 && (o.doing == Doing::Queue || o.doing == Doing::Pay)) { ++waiting; before += s.place >= 0 && o.place < s.place; }
            if (s.place >= 0) { if (before < s.place) { s.place = before; send(s, placeAt(before)); } }
            else { if (flat(s.to, placeAt(waiting)) > 0.01f || s.far.empty()) send(s, placeAt(waiting)); if (flat(s.at, s.to) < 0.45f) s.place = waiting; else { if (goes(s, dt)) s.place = waiting; break; } }
            if (goes(s, dt)) { s.face = turnTo(s.face, s.place == 0 || cafe ? 0.0f : 90.0f, dt * 6); if (s.place == 0 && flat(s.at, till_) < 0.5f) { s.doing = Doing::Pay; s.left = rng_.range(3.0f, 6.0f); s.pose = citizenmesh::kTalk; } } break; }
        case Doing::Pay: s.pace = 0; s.face = turnTo(s.face, 0, dt * 6); s.left -= dt; if (s.left <= 0) { ++served_; s.place = -1; s.pose = citizenmesh::kStand; s.bag = !cafe && kind_ != Kind::Hospital; s.doing = Doing::Leave; if (cafe || kind_ == Kind::Hospital) for (int i = 0; i < int(seats_.size()); ++i) { const int k = (i * 5 + index * 3) % int(seats_.size()); if (seats_[size_t(k)].who < 0 && k != mySeat_) { s.seat = k; seats_[size_t(k)].who = index; s.doing = Doing::ToSeat; break; } } send(s, s.doing == Doing::ToSeat ? seats_[size_t(s.seat)].step : door); } break;
        case Doing::ToSeat: if (goes(s, dt)) { s.doing = Doing::Sit; s.at = seats_[size_t(s.seat)].at; s.face = seats_[size_t(s.seat)].face; s.left = kind_ == Kind::Hospital ? 1e6f : rng_.range(25.0f, 80.0f); if (kind_ == Kind::Hospital) s.ticket = ++tickets_; } break;
        case Doing::Sit: s.left -= dt; if (s.left <= 0) { Seat& q = seats_[size_t(s.seat)]; q.who = -1; s.at = q.step; s.seat = -1; s.doing = Doing::Leave; send(s, door); } break;
        case Doing::Leave: if (goes(s, dt) || flat(s.at, door) < 0.7f) { s.doing = Doing::Away; s.left = rng_.range(2.0f, 12.0f); } break;
        case Doing::Away: s.left -= dt; if (s.left <= 0 && flat(at_, door) > 0.8f) { Someone gone = s; gone.bag = false; gone.said = 0; gone.far.clear(); waiting_.push_back(gone); Someone next = waiting_.front(); waiting_.erase(waiting_.begin()); s = next; s.at = door; s.face = 0; s.visits = rng_.range(2, 5); s.spot = -1; s.seat = -1; s.place = -1; s.pose = citizenmesh::kStand; on(); cues_.push_back(Player::Cue::Door); } break;
        default: break;
    }
}

int Indoors::tangled() const {
    int n = 0; for (size_t i = 1; i < people_.size(); ++i) { const Someone& s = people_[i]; if (s.doing == Doing::Sit || s.doing == Doing::Away || s.doing == Doing::Bed || s.doing == Doing::Doctor || s.doing == Doing::Seen) continue; n += solid(s.at.x, s.at.z, 0.10f); for (size_t k = 1; k < i; ++k) if (people_[k].doing != Doing::Sit && people_[k].doing != Doing::Away && people_[k].doing != Doing::Bed && people_[k].doing != Doing::Doctor && people_[k].doing != Doing::Seen) n += flat(s.at, people_[k].at) < 0.28f; }
    return n;
}

// --- each frame -----------------------------------------------------------------

std::string Indoors::list() const {
    if (basket_.empty()) return kind_ == Kind::Cafe ? "Nothing ordered yet" : "Your basket is empty"; int sum = 0; std::string s; int shown = 0; for (int g : basket_) { sum += kGoods[g].price; if (shown++ < 3) s += (s.empty() ? "" : ", ") + std::string(kGoods[g].name); } if (shown > 3) s += " and " + std::to_string(shown - 3) + " more"; return "In your basket: " + s + ".  " + cash(sum);
}

void Indoors::update(const Player::Controls& c, Life& me, float dt) {
    dt = std::min(dt, 0.1f); me.pass(dt); clock_ += dt; fade_ = std::max(0.0f, fade_ - dt); noteFor_ -= dt; view_ = Player::View{}; view_.title = title_; view_.detail = kind_ > Kind::Hospital ? std::string() : kind_ == Kind::Hospital ? standing(me) : list(); view_.hint = "Shift walk faster   V view   B put it all back   Esc leave"; if (c.view) first_ = !first_;
    const bool busy = begunFor_ > 0 || game_.on || bowling_; if (!menu_ && !busy) { yaw_ -= c.turn; pitch_ = clampf(pitch_ + c.look, -60, 45); } const Vec3 f = facing(yaw_); Vec3 go = f * c.ahead + rightOf(f) * c.side; if (menu_ || busy) go = {}; const float n = go.length(); if (n > 1) go = go / n; const float hurry = c.run ? 2.5f : 1.45f;
    if (mySeat_ >= 0) {
        Seat& q = seats_[size_t(mySeat_)]; at_ = q.at; me.energy = std::min(100.0f, me.energy + 2.0f * dt); view_.prompt = "E  stand up"; if ((c.use || n > 0.3f) && doctorWith_ != kYou && !menu_ && !busy && !aboard_) { at_ = q.step; q.who = -1; mySeat_ = -1; }
    } else if (!busy) {
        pace_ = glide(pace_, n > 0.05f ? hurry * std::min(1.0f, n) : 0.0f, 9, dt); if (n > 0.05f) face_ = turnTo(face_, std::atan2(go.x, go.z) * kRad2Deg, dt * 11);
        const Vec3 step = (n > 0.05f ? go : facing(face_)) * (pace_ * dt), was = at_; const auto may = [&](const Vec3& p) { if (solid(p.x, p.z, 0.20f)) return false; for (const Someone& s : people_) if (s.doing != Doing::Away && s.doing != Doing::Sit && s.doing != Doing::Bed && (kind_ != Kind::Home || s.storey == floor_) && flat(p, s.at) < 0.36f && flat(p, s.at) < flat(at_, s.at)) return false; return true; };
        if (may(at_ + step)) at_ += step; else if (may(at_ + Vec3{step.x, 0, 0})) at_.x += step.x; else if (may(at_ + Vec3{0, 0, step.z})) at_.z += step.z; else pace_ *= 0.4f;
        const float before = stride_; stride_ += flat(was, at_) * M / citizenmesh::kStride; if (int(before * 2) != int(stride_ * 2)) cues_.push_back(Player::Cue::Step);
    }
    if (kind_ > Kind::Hospital && mySeat_ < 0) at_.y = under(at_);
    for (size_t i = 0; i < people_.size(); ++i) live(people_[i], int(i), dt);
    if (kind_ == Kind::Bowling) runLanes(dt); { const float want = kind_ == Kind::Bowling ? 0.72f : kind_ == Kind::Cinema && at_.z > 8.9f ? (mySeat_ >= 0 ? 0.12f : 0.30f) : 1.0f; dim_ = glide(dim_, want, 0.6f, dt); }
    if (kind_ > Kind::Hospital) { dwell(c, me, dt); view_.fade = clampf(std::max(fade_, black_), 0, 1); if (noteFor_ > 0) view_.note = note_; place(me); return; }

    if (kind_ == Kind::Hospital) { visit(c, me, dt); if (c.back && exit_ == Exit::None) { if (menu_) menu_ = false; else exit_ = Exit::Door; } view_.fade = clampf(fade_, 0, 1); if (noteFor_ > 0) view_.note = note_; place(me); return; }
    if (c.build && !basket_.empty()) { basket_.clear(); say("All back where it belongs."); }
    if (mySeat_ < 0) {
        // The nearest thing worth doing, leaning towards what you are looking at.
        const auto weigh = [&](const Vec3& p, float reach) { const Vec3 d{p.x - at_.x, 0, p.z - at_.z}; const float q = d.length(); return q > reach ? 9.0f : q + 0.35f * (1.0f - (q > 0.05f ? dot(d / q, f) : 1.0f)); };
        float best = 5.0f; int what = 0, which = -1; const auto offer = [&](float w, int k, int i) { if (w < best) { best = w; what = k; which = i; } };
        offer(weigh({doorX_, 0, 0.1f}, 1.0f), 1, 0); offer(weigh(till_ + Vec3{0, 0, 0.35f}, 1.15f) - 0.25f, 2, 0);
        for (int i = 0; i < int(spots_.size()); ++i) { const Spot& s = spots_[size_t(i)]; const float turned = std::fabs(std::remainder(s.face - yaw_, 360.0f)); offer(weigh(s.at + facing(s.face) * 0.35f, 1.05f) + (turned > 80 ? 1.2f : 0.0f), 3, i); }
        for (int i = 1; i < int(people_.size()); ++i) if (people_[size_t(i)].doing != Doing::Away) offer(weigh(people_[size_t(i)].at, 0.95f) + 0.22f, 4, i);
        for (int i = 0; i < int(seats_.size()); ++i) if (seats_[size_t(i)].who < 0) offer(weigh(seats_[size_t(i)].at, 0.85f) + 0.1f, 5, i);
        int sum = 0; for (int g : basket_) sum += kGoods[g].price;
        if (what == 1) { view_.prompt = "E  leave"; if (c.use) { if (!basket_.empty()) { say(people_[0].name + ": \"You haven't paid for that!\" Pay at the till, or press B to put it back.", 6); cues_.push_back(Player::Cue::Miss); } else { exit_ = Exit::Door; cues_.push_back(Player::Cue::Door); } } }
        else if (what == 2) {
            if (basket_.empty()) { view_.prompt = "E  ask for a shift behind the counter"; if (c.use) exit_ = Exit::Work; }
            else { view_.prompt = "E  pay " + cash(sum); if (c.use) {
                if (sum > me.cash) { say("You only have " + cash(me.cash) + ". Press B to put it back, or earn some at work.", 6); cues_.push_back(Player::Cue::Miss); }
                else { me.cash -= sum; bool clothes = false, study = false; for (int g : basket_) { me.energy = std::min(100.0f, me.energy + kGoods[g].energy); me.health = std::min(100.0f, me.health + kGoods[g].health); clothes = clothes || (g >= Tshirt && g <= Trainers); study = study || g == Textbook; } sold_ += int(basket_.size()); basket_.clear(); cues_.push_back(Player::Cue::Cash);
                    if (clothes) { me.wear = 1 + rng_.range(0, 4) + 8 * rng_.range(0, 8); me.outfit = 0; } if (study && me.skill < 5) ++me.skill;
                    say(people_[0].name + (clothes ? ": \"Suits you! Wear it out if you like.\"" : study ? ": \"Good luck with the studying.\" You will earn more at work." : kind_ == Kind::Cafe ? ": \"There you go. Sit anywhere you like.\"" : ": \"Thank you, see you again!\""), 5); } } } }
        else if (what == 3) { const int g = spots_[size_t(which)].good; view_.prompt = std::string("E  ") + (kind_ == Kind::Cafe ? "order " : "take ") + kGoods[g].name + "   " + cash(kGoods[g].price); if (c.use) { if (basket_.size() >= 12) say("Your basket is full."); else { basket_.push_back(g); cues_.push_back(Player::Cue::Kick); } } }
        else if (what == 4) { Someone& s = people_[size_t(which)]; view_.prompt = "E  talk to " + s.name; if (c.use) { static const char* lines[4][5] = {{"The bread here is lovely.", "I only came in for milk.", "Prices are going up again.", "Have you tried the soup?", "I can never remember my list."}, {"Does this colour suit me?", "I need something warm.", "They have nothing in my size.", "I like your outfit.", "Just looking."}, {"I could stay in here all day.", "I'm after something for the children.", "This one kept me up all night.", "So many books.", "I love the smell of new books."}, {"Best coffee in town.", "The cake is very good.", "I'm meeting a friend.", "Just ten minutes' peace.", "Is that seat free?"}}; const bool deep = s.said++ % 2 == 1 && !s.thought.empty(); say(s.name + ": \"" + (deep ? s.thought : lines[int(kind_)][(s.seed + uint32_t(s.said)) % 5u]) + "\"", 5); s.face = std::atan2(at_.x - s.at.x, at_.z - s.at.z) * kRad2Deg; if (s.doing == Doing::Look) { s.left += 3.0f; s.pose = citizenmesh::kTalk; } } }
        else if (what == 5) { view_.prompt = "E  sit down"; if (c.use) { mySeat_ = which; seats_[size_t(which)].who = 99; face_ = seats_[size_t(which)].face; pace_ = 0; } }
    }
    if (c.back && exit_ == Exit::None) exit_ = Exit::Door;
    view_.fade = clampf(fade_, 0, 1); if (noteFor_ > 0) view_.note = note_; place(me);
}

int Indoors::body(const Someone& s, int pose) {
    const uint64_t key = uint64_t(s.seed) << 16 ^ uint64_t(pose) << 1; if (const auto it = bodies_.find(key); it != bodies_.end()) return it->second;
    return bodies_[key] = batch_.add([&](MeshBuilder& mb) { citizenmesh::Kit coat; coat.top = palette::hex("F1F3F4"); coat.legs = palette::hex("2A3442"); if (s.uniform) { coat.top = palette::hex(high_ ? "24324E" : "9E2A32"); coat.legs = palette::hex("4A4E55"); } citizenmesh::build(mb, s.role, int32_t(s.seed & 0x7FFFFFFF), pose, 2, s.coat || s.uniform ? &coat : nullptr, &s.look); });
}
int Indoors::mine(const Life& me, int pose) {
    const uint64_t key = uint64_t(me.seed) << 16 ^ uint64_t(pose) << 1 ^ uint64_t(me.outfit) << 10 ^ uint64_t(me.wear) << 50 ^ uint64_t(me.unshaven()) << 56 ^ uint64_t(me.sex) << 60 ^ 1u; if (const auto it = bodies_.find(key); it != bodies_.end()) return it->second;
    return bodies_[key] = batch_.add([&](MeshBuilder& mb) { const citizenmesh::Look l = citizenmesh::self(me.seed, me.sex); citizenmesh::wearing(me.wear); citizenmesh::unshaven(me.unshaven()); citizenmesh::build(mb, CitizenRole(std::clamp(me.outfit, 0, int(CitizenRole::Count) - 1)), int32_t(me.seed & 0x7FFFFFFF), pose, 2, nullptr, &l); citizenmesh::wearing(0); citizenmesh::unshaven(-1); });
}

void Indoors::place(const Life& me) {
    batch_.begin(); const float beat = clampf(clock_ - shownAt_, 0.0f, 0.1f); shownAt_ = clock_; const auto at = [](const Vec3& p, float yaw) { return Mat4::translation(p * M) * Mat4::rotationY(yaw * kDeg2Rad); };
    const auto put = [&](auto&& model, const Vec3& p, float yaw, bool walks, float stride, int pose, Mood mood, uint32_t seed, const citizenmesh::Look& look, float& stir, float& chat) {
        // Standing, talking and walking run into one another, as recorded; anything else keeps its pose and breathes.
        const float k = std::min(1.0f, beat * 7.0f), k2 = std::min(1.0f, beat * 4.0f); stir += ((walks ? 1.0f : 0.0f) - stir) * k; chat += ((pose == citizenmesh::kTalk ? 1.0f : 0.0f) - chat) * k2;
        if (motion::ready()) {
            const bool sits = !walks && pose >= citizenmesh::kSit && pose < citizenmesh::kTalk, own = !walks && !sits && (pose == citizenmesh::kPhone || pose == citizenmesh::kWork || pose == citizenmesh::kCheer); const bool other = !walks && !sits && !own && pose != citizenmesh::kTalk && pose != citizenmesh::kStand;
            if (sits) mood.act = citizenmesh::breathing(seed, clock_); else if (!other) { mood.act = citizenmesh::acting(seed, citizenmesh::gaitOf(int32_t(seed & 0x7FFFFFFF), look), stride, stir, 0, chat, clock_); if (own) mood.act.arms = 0; }
            if (!other) { const int m = model(sits || own ? pose : int(citizenmesh::kStand)); batch_.place(m, m, 0, at(p, yaw), mood); return; }
        }
        if (walks) { const citizenmesh::Step q = citizenmesh::step(stride, false); batch_.place(model(q.a), model(q.b), q.mix, at(p, yaw), mood); } else { const int m = model(pose); batch_.place(m, m, 0, at(p, yaw), mood); } };
    // Whoever is near looks up at you, more so if you are being served or spoken to.
    const Vec3 eyes = (at_ + Vec3{0, mySeat_ >= 0 ? 1.15f : 1.60f, 0}) * M; const Mood still = citizenmesh::mood(uint32_t(me.seed) + 5u, clock_, false, 0.2f, 0, eyes);
    const auto feels = [&](const Someone& s) { const float far = flat(s.at, at_); const bool talks = s.pose == citizenmesh::kTalk || (s.doing == Doing::Keep && far < 1.9f && noteFor_ > 0) || (noteFor_ > 0 && far < 1.5f && note_.rfind(s.name, 0) == 0 && !s.name.empty()); return citizenmesh::mood(s.seed, clock_, talks, (s.doing == Doing::Keep ? 0.35f : -0.15f) + 0.6f * float(s.seed % 101u) / 101.0f - (kind_ == Kind::Hospital ? 0.45f : 0.0f), kind_ == Kind::Cinema && s.seat >= 0 ? 0.05f : far < 2.4f ? (s.doing == Doing::Keep || talks ? 1.0f : 0.7f) : far < 5.0f ? 0.3f : 0.0f, eyes); };
    for (const Someone& s : people_) { if (s.doing == Doing::Away) continue; if (s.doing == Doing::Bed) { batch_.place(body(s, citizenmesh::kStand), Mat4::translation(s.at * M) * Mat4::rotationY(s.face * kDeg2Rad) * Mat4::rotationX(-90.0f * kDeg2Rad)); continue; } const bool sits = s.doing == Doing::Sit || s.doing == Doing::Seen || s.doing == Doing::Doctor; put([&](int q) { return body(s, q); }, s.at + Vec3{0, kind_ == Kind::Home && s.storey ? 2.9f : 0.0f, 0}, s.face, !sits && s.doing != Doing::Desk && s.pace > 0.12f, s.stride, s.doing == Doing::Desk ? (s.pose >= citizenmesh::kSit && s.pose < citizenmesh::kTalk ? s.pose : citizenmesh::kDesk) : sits ? citizenmesh::kSit : s.pose ? s.pose : citizenmesh::kStand, feels(s), s.seed, s.look, s.stir, s.chat); }
    if (begunFor_ > 0 && actPose_ < 0) batch_.place(mine(me, citizenmesh::kStand), Mat4::translation((actAt_ + facing(actFace_) * 0.80f) * M) * Mat4::rotationY(actFace_ * kDeg2Rad) * Mat4::rotationX(-90.0f * kDeg2Rad));
    else if (begunFor_ > 0) { const int m = mine(me, actPose_); batch_.place(m, m, 0, at(actAt_, actFace_), still); }
    else if (!first_ && !game_.on) { float none = 0; put([&](int q) { return mine(me, q); }, at_, face_, mySeat_ < 0 && pace_ > 0.12f, stride_, bowling_ && alleys_[2].phase == 0 ? citizenmesh::kWork : mySeat_ >= 0 ? (kind_ == Kind::School && mySeat_ < desks_ ? (asked_ >= 0 && menu_ ? citizenmesh::kHandUp : citizenmesh::kDesk) : citizenmesh::kSit) : citizenmesh::kStand, still, me.seed, citizenmesh::self(me.seed, me.sex), myStir_, none); }
    if (kind_ > Kind::Hospital) placeThings();
    batch_.upload();
    // Now and then something goes by outside.
    traffic_.begin(); for (int i = 0; i < int(cars_.size()); ++i) { const bool right = i % 2; const float span = 96.0f, u = std::fmod(clock_ * (7.5f + float(i % 3)) + float(i) * 37.0f, span * 1.6f); if (u > span) continue; const float x = (right ? -1.0f : 1.0f) * (span * 0.5f - u); const bool nearLane = right != region::uk(); traffic_.place(cars_[size_t(i)], at({x, -0.14f, nearLane ? -5.2f : -8.6f}, right ? 90.0f : -90.0f)); } traffic_.upload();
}

void Indoors::look(Camera& camera) const {
    const float a = yaw_ * kDeg2Rad, p = pitch_ * kDeg2Rad; const Vec3 ahead{std::sin(a) * std::cos(p), std::sin(p), std::cos(a) * std::cos(p)}, level = facing(yaw_), head = at_ + Vec3{0, mySeat_ >= 0 ? 0.85f : 1.62f, 0}; Vec3 eye = head + level * 0.10f;
    if (!first_) { // Over the shoulder, closer in when a wall or a shelf is behind.
        float back = 0.35f; const Vec3 side = rightOf(level); for (float s = 0.35f; s <= 1.9f; s += 0.05f) { const Vec3 q = head - ahead * s + side * (0.32f * std::min(1.0f, s)) + Vec3{0, 0.12f, 0}; const float base = kind_ == Kind::Home ? at_.y - (mySeat_ >= 0 ? 0.445f : 0.0f) : 0.0f; bool hit = std::fabs(q.x) > W_ * 0.5f - 0.14f || q.z < 0.14f || q.z > D_ - 0.14f || q.y - base > H_ - 0.14f || q.y - base < 0.15f; if (kind_ > Kind::Home && !flat_ && std::fabs(q.x) < 1.2f && (q.z > D_ - 2.35f) != (at_.z > D_ - 2.2f)) hit = true; for (const Block& b : blocks_) hit = hit || (q.y - base < b.tall + 0.12f && std::fabs(q.x - b.x) < b.hw + 0.12f && std::fabs(q.z - b.z) < b.hd + 0.12f); if (hit) break; back = s; }
        eye = head - ahead * back + side * (0.32f * std::min(1.0f, back)) + Vec3{0, 0.12f, 0}; }
    if (bowling_) { camera.setFocus(bowlTo_ * M); camera.setDistance(16.0f); camera.ride(bowlEye_ * M, (bowlTo_ - bowlEye_).normalised(), {0, 1, 0}); return; }
    if (game_.on || (channel_ && mySeat_ >= 0 && mySeat_ == sofa_ && !menu_)) { const Vec3 f = facing(tellyFace_); eye = telly_ + f * (kind_ == Kind::Arcade ? 0.56f : game_.on ? 1.25f : 2.5f) + Vec3{0, kind_ == Kind::Arcade ? 0.01f : game_.on ? 0.02f : 0.25f, 0}; const Vec3 to = (telly_ - eye).normalised(); camera.setFocus(telly_ * M); camera.setDistance(16.0f); camera.ride(eye * M, to, {0, 1, 0}); return; }
    camera.setFocus(at_ * M); camera.setDistance(16.0f); camera.ride(eye * M, ahead, {0, 1, 0});
}

} // namespace cityscape
