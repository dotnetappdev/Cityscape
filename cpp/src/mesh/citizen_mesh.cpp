#include "mesh/citizen_mesh.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cityscape::citizenmesh {
namespace {

template <size_t N>
const Color& pick(Rng& rng, const Color (&options)[N]) { return options[size_t(rng.range(0, int(N)))]; }

// One cross-section of a limb or body: an ellipse, rx across and rz deep.
struct Ring { Vec3 at; float rx, rz; Color colour; };

// A smooth skin over a run of rings. Two rings at the same place give a hard
// edge between colours, as at a cuff or a belt.
void skin(MeshBuilder& mb, const std::vector<Ring>& rings, int sides) {
    std::vector<Vec3> p, n;
    std::vector<Color> c;
    const int rows = int(rings.size());
    for (int i = 0; i < rows; ++i) {
        // Neighbours at a different place, for direction and slope.
        int lo = i, hi = i;
        while (lo > 0 && (rings[size_t(lo)].at - rings[size_t(i)].at).length() < 1e-4f) --lo;
        while (hi + 1 < rows && (rings[size_t(hi)].at - rings[size_t(i)].at).length() < 1e-4f) ++hi;
        const Vec3 run = rings[size_t(hi)].at - rings[size_t(lo)].at;
        const float len = std::max(1e-4f, run.length());
        const Vec3 d = run / len;
        Vec3 u = Vec3{1, 0, 0} - d * d.x;
        u = u.length() < 0.1f ? Vec3{0, 0, 1} : u.normalised();
        const Vec3 w = cross(u, d);
        const Ring& r = rings[size_t(i)];
        const float slope = clampf((rings[size_t(hi)].rx + rings[size_t(hi)].rz - rings[size_t(lo)].rx - rings[size_t(lo)].rz) * 0.5f / len, -3.0f, 3.0f);
        for (int k = 0; k <= sides; ++k) {
            const float a = float(k) / float(sides) * kTwoPi, ca = std::cos(a), sa = std::sin(a);
            p.push_back(r.at + u * (ca * r.rx) + w * (sa * r.rz));
            n.push_back(((u * (ca * r.rz) + w * (sa * r.rx)).normalised() - d * slope).normalised());
            c.push_back(r.colour);
        }
    }
    mb.addGrid(p, n, c, sides + 1);
}

void blob(MeshBuilder& mb, const Vec3& at, const Vec3& r, const Color& c, int sides) {
    std::vector<Ring> rings;
    const int rows = sides > 7 ? 6 : 4;
    for (int i = 0; i <= rows; ++i) {
        const float a = (float(i) / float(rows) - 0.5f) * kPi;
        rings.push_back({at + Vec3{0, std::sin(a) * r.y, 0}, std::max(0.0004f, std::cos(a) * r.x), std::max(0.0004f, std::cos(a) * r.z), c});
    }
    skin(mb, rings, sides);
}

// Head outline from chin (-1) to crown (1): width, depth, how far forward.
struct Outline { float y, w, d, z; };
constexpr Outline kHead[] = {{-1.0f, 0.16f, 0.16f, 0.34f}, {-0.93f, 0.42f, 0.4f, 0.26f}, {-0.72f, 0.66f, 0.68f, 0.14f},
                             {-0.4f, 0.82f, 0.88f, 0.05f}, {0.0f, 0.93f, 0.97f, 0.0f}, {0.35f, 0.98f, 1.0f, -0.03f},
                             {0.65f, 0.84f, 0.87f, -0.05f}, {0.88f, 0.52f, 0.56f, -0.06f}, {1.0f, 0.03f, 0.03f, -0.06f}};
Outline headAt(float y) {
    if (y <= -0.72f) return {y, 0.66f, 0.72f, 0.02f};      // hair hanging past the jaw
    for (size_t i = 1; i < std::size(kHead); ++i)
        if (y <= kHead[i].y) {
            const Outline &a = kHead[i - 1], &b = kHead[i];
            const float t = (y - a.y) / (b.y - a.y);
            return {y, lerpf(a.w, b.w, t), lerpf(a.d, b.d, t), lerpf(a.z, b.z, t)};
        }
    return kHead[std::size(kHead) - 1];
}

enum class Hair { Bald, Short, Side, Bob, Long, Bun, Tail, Curly };

struct Head { Vec3 at; float w, h, d; };

// Hair is a shell just outside the skull that tucks inside it over the face.
void hair(MeshBuilder& mb, const Head& hd, Hair style, const Color& c, int sides) {
    if (style == Hair::Bald) return;
    const float puff = style == Hair::Curly ? 1.3f : style == Hair::Bob ? 1.16f : style == Hair::Long ? 1.12f : 1.08f;
    const float from = style == Hair::Long ? -1.9f : style == Hair::Bob ? -0.95f : style == Hair::Curly ? -0.45f : -0.42f;
    const float line = style == Hair::Side ? 0.42f : style == Hair::Curly ? 0.4f : 0.5f;
    const int rows = sides > 9 ? 9 : 5, cols = sides > 9 ? 18 : 9;
    std::vector<Vec3> p, n;
    std::vector<Color> col;
    for (int i = 0; i <= rows; ++i) {
        const float y = lerpf(from, 1.0f, std::pow(float(i) / float(rows), 0.8f));
        const Outline o = headAt(y);
        for (int k = 0; k <= cols; ++k) {
            const float a = float(k) / float(cols) * kTwoPi, ca = std::cos(a), sa = std::sin(a);
            // The hairline runs up over the temples and down behind the ears.
            const float edge = sa > 0.15f ? line + (style == Hair::Side ? ca * 0.14f : 0.0f) : sa > -0.25f ? (from < -0.6f ? -9.0f : -0.12f) : -9.0f;
            const bool face = y < edge;
            const float s = face ? (y < -0.45f ? 0.35f : 0.8f) : puff * (i == rows ? 1.0f : 1.0f + 0.02f * std::sin(a * 7.0f + y * 9.0f));
            const float lift = i == rows ? 0.035f * puff + (style == Hair::Curly ? 0.16f : 0.0f) : 0.0f;
            p.push_back(hd.at + Vec3{ca * o.w * hd.w * s, (y + lift + (y > 0.6f ? 0.07f : 0.0f)) * hd.h, (sa * o.d * s + o.z) * hd.d});
            n.push_back(Vec3{ca * 0.9f, i == rows ? 4.0f : y * 0.8f, sa * 0.9f}.normalised());
            col.push_back(palette::shade(c, (k % 2 ? 0.02f : -0.025f)));
        }
    }
    mb.addGrid(p, n, col, cols + 1);
    if (style == Hair::Bun) blob(mb, hd.at + Vec3{0, hd.h * 0.62f, -hd.d * 1.05f}, {hd.w * 0.5f, hd.h * 0.4f, hd.d * 0.45f}, c, sides);
    if (style == Hair::Tail)
        skin(mb, {{hd.at + Vec3{0, hd.h * 0.35f, -hd.d * 0.9f}, hd.w * 0.2f, hd.d * 0.2f, c}, {hd.at + Vec3{0, hd.h * 0.1f, -hd.d * 1.35f}, hd.w * 0.32f, hd.d * 0.28f, c},
                  {hd.at + Vec3{0, -hd.h * 0.7f, -hd.d * 1.4f}, hd.w * 0.26f, hd.d * 0.24f, c}, {hd.at + Vec3{0, -hd.h * 1.5f, -hd.d * 1.25f}, hd.w * 0.04f, hd.d * 0.04f, c}}, 7);
}

void face(MeshBuilder& mb, const Head& hd, const Color& skinTone, const Color& hairTone, bool beard, Rng& rng) {
    const Color lip = lerp(skinTone, palette::hex("9A3B3B"), 0.45f), iris = rng.chance(0.3f) ? palette::hex("3E6A8A") : palette::hex("2A1B12");
    const Vec3& o = hd.at;
    const float front = hd.d * 0.94f;
    for (float e : {-1.0f, 1.0f}) {
        blob(mb, o + Vec3{e * hd.w * 0.36f, hd.h * 0.02f, front * 0.9f}, {hd.w * 0.17f, hd.h * 0.075f, hd.d * 0.09f}, palette::hex("F4F1EC"), 7);
        blob(mb, o + Vec3{e * hd.w * 0.35f, hd.h * 0.02f, front * 0.955f}, {hd.w * 0.085f, hd.h * 0.075f, hd.d * 0.06f}, iris, 6);
        blob(mb, o + Vec3{e * hd.w * 0.37f, hd.h * 0.17f, front * 0.91f}, {hd.w * 0.22f, hd.h * 0.028f, hd.d * 0.08f}, palette::shade(hairTone, -0.05f), 6);
        blob(mb, o + Vec3{e * hd.w * 0.96f, -hd.h * 0.06f, -hd.d * 0.05f}, {hd.w * 0.1f, hd.h * 0.2f, hd.d * 0.17f}, palette::shade(skinTone, -0.03f), 6);
    }
    skin(mb, {{o + Vec3{0, hd.h * 0.1f, front * 0.93f}, hd.w * 0.07f, hd.d * 0.08f, skinTone}, {o + Vec3{0, -hd.h * 0.2f, front * 1.04f}, hd.w * 0.15f, hd.d * 0.16f, skinTone},
              {o + Vec3{0, -hd.h * 0.28f, front * 0.97f}, hd.w * 0.1f, hd.d * 0.06f, skinTone}}, 7);
    blob(mb, o + Vec3{0, -hd.h * 0.48f, front * 0.9f}, {hd.w * 0.27f, hd.h * 0.045f, hd.d * 0.09f}, lip, 7);
    if (beard) {
        blob(mb, o + Vec3{0, -hd.h * 0.74f, hd.d * 0.34f}, {hd.w * 0.72f, hd.h * 0.36f, hd.d * 0.66f}, hairTone, 10);
        blob(mb, o + Vec3{0, -hd.h * 0.37f, front * 0.93f}, {hd.w * 0.34f, hd.h * 0.05f, hd.d * 0.09f}, hairTone, 7);
    }
}

} // namespace

static int gAge = 3;
void setAge(int age) { gAge = age; }

void build(MeshBuilder& mb, CitizenRole role, int32_t seed, int pose, int detail, const Kit* kit) {
    Rng rng(seed);
    const bool old = gAge < 2 && !kit && role < CitizenRole::Soldier; const CitizenRole trade = role;
    if (old && role != CitizenRole::Child) role = role == CitizenRole::Student ? CitizenRole::Child : CitizenRole::Resident;
    const bool child = role == CitizenRole::Child || (role == CitizenRole::Student && rng.chance(0.5f));
    const bool woman = rng.chance(0.5f);
    const bool uniform = role == CitizenRole::Officer || role == CitizenRole::Firefighter || role == CitizenRole::Medic || role == CitizenRole::Worker || role >= CitizenRole::Soldier;
    const float tall = (child ? kChildHeight * rng.range(0.9f, 1.12f) : kAdultHeight * (woman ? rng.range(0.92f, 0.99f) : rng.range(0.97f, 1.06f)));
    const float wide = rng.range(0.93f, 1.17f);
    const int sides = detail > 0 ? 12 : 6, limbSides = detail > 0 ? 9 : 5;

    // --- wardrobe ---
    const Color skinTone = pick(rng, palette::SkinTones);
    const bool dark = skinTone.r < 0.45f;
    const Color natural[] = {palette::hex("1E1712"), palette::hex("2F221A"), palette::hex("4A3424"), palette::hex("6E4A2C"), palette::hex("A67C45"), palette::hex("8E8C88"), palette::hex("7A3B24")};
    Color hairTone = dark ? natural[rng.range(0, 2)] : pick(rng, natural);
    const Color tops[] = {palette::hex("F0EDE6"), palette::hex("2C3E5C"), palette::hex("7D8FA3"), palette::hex("9C3B33"), palette::hex("3E5F4A"), palette::hex("C9A24B"),
                          palette::hex("5B4B6E"), palette::hex("B9B2A4"), palette::hex("2B2D33"), palette::hex("C77F8B"), palette::hex("4E86A8"), palette::hex("8A6A4C")};
    const Color denims[] = {palette::hex("33415C"), palette::hex("4A5F80"), palette::hex("26282E"), palette::hex("8B7B60"), palette::hex("4B4E55"), palette::hex("5B4636")};
    Color top = pick(rng, tops), legs = pick(rng, denims), shoe = rng.chance(0.4f) ? palette::hex("E6E3DC") : rng.chance(0.5f) ? palette::hex("2A2523") : palette::hex("5C3D28");
    enum { Trousers, Shorts, Skirt, Dress } lower = Trousers;
    enum { Tee, Shirt, Jacket, Coat } upper = rng.chance(0.35f) ? Tee : rng.chance(0.4f) ? Shirt : rng.chance(0.7f) ? Jacket : Coat;
    if (!uniform && role != CitizenRole::Farmer) {
        if (woman && rng.chance(0.4f)) lower = rng.chance(0.5f) ? Dress : Skirt;
        else if (rng.chance(child ? 0.45f : 0.12f)) lower = Shorts;
    }
    if (pose >= kRide && (lower == Dress || lower == Skirt)) { if (lower == Dress) legs = top; lower = Trousers; }
    if (lower == Dress) { legs = top; if (upper == Coat) upper = Tee; }
    Color inner = rng.chance(0.6f) ? palette::hex("ECE8E0") : pick(rng, tops);
    const Color band = palette::hex("E7ECEC");
    bool vest = false;
    switch (role) {
        case CitizenRole::Officer:     top = palette::hex("1C2536"); legs = palette::hex("1A1E28"); shoe = palette::hex("15161A"); upper = Shirt; vest = true; break;
        case CitizenRole::Firefighter: top = palette::hex("A8824C"); legs = palette::hex("A8824C"); shoe = palette::hex("1C1C1E"); upper = Shirt; vest = true; break;
        case CitizenRole::Medic:       top = palette::hex("2C6B4F"); legs = palette::hex("24563F"); shoe = palette::hex("1C1C1E"); upper = Shirt; vest = true; break;
        case CitizenRole::Worker:      top = rng.chance(0.5f) ? palette::hex("E2702A") : palette::hex("C9D62E"); legs = palette::hex("333C4C"); shoe = palette::hex("7A5230"); upper = Shirt; vest = true; break;
        case CitizenRole::Soldier:     top = palette::hex("5B6140"); legs = palette::hex("535839"); shoe = palette::hex("3A2E22"); upper = Shirt; break;
        case CitizenRole::Sailor:      top = palette::hex("F0F1F2"); legs = palette::hex("1B2540"); shoe = palette::hex("15161A"); upper = Shirt; break;
        case CitizenRole::Pilot:       top = palette::hex("4C5A48"); legs = palette::hex("4C5A48"); shoe = palette::hex("1C1C1E"); upper = Shirt; break;
        case CitizenRole::Farmer:      upper = Shirt; legs = palette::hex("4A5F80"); shoe = palette::hex("3E4A34"); break;
        case CitizenRole::Student:     if (child) { top = palette::hex("27406B"); upper = Shirt; legs = palette::hex("4B4E55"); if (lower == Dress) lower = Skirt; } break;
        default: break;
    }

    if (old && gAge == 0) {
        // Hides and furs, belted, to the knee.
        const Color hides[] = {palette::hex("8A6038"), palette::hex("6B4A2E"), palette::hex("A5835A"), palette::hex("594332"), palette::hex("7D6F5C")};
        top = legs = pick(rng, hides); lower = pose >= kRide ? Shorts : Dress; upper = Tee; shoe = palette::hex("4A3423"); hairTone = natural[rng.range(0, 5)];
    } else if (old) {
        const Color wool[] = {palette::hex("7B3B2E"), palette::hex("3F5A46"), palette::hex("37496B"), palette::hex("8C6F3D"), palette::hex("6E5876"), palette::hex("9A8F78"), palette::hex("5C4A3A")}, hose[] = {palette::hex("5B4B3B"), palette::hex("6D6656"), palette::hex("3E3A36")};
        top = pick(rng, wool); inner = palette::hex("E3D8C0"); if (woman && pose < kRide) { lower = Dress; legs = top; upper = Shirt; } else { lower = Trousers; legs = pick(rng, hose); upper = trade == CitizenRole::Farmer ? Shirt : Coat; } shoe = palette::hex("3E2A1C");
    } else if (gAge >= 4 && !kit && role == CitizenRole::Resident && rng.chance(0.6f)) {
        const Color suits[] = {palette::hex("E9EDEF"), palette::hex("2F8FA6"), palette::hex("C9582F"), palette::hex("3B4170"), palette::hex("9FAAB1")};
        top = legs = pick(rng, suits); lower = Trousers; upper = Tee; shoe = palette::hex("F2F4F5");
    }
    if (kit) { top = kit->top; legs = kit->legs; lower = kit->shorts ? Shorts : Trousers; upper = kit->shorts ? Tee : Shirt; shoe = palette::hex("1B1C20"); }
    mb.pushMatrix();
    mb.scale(tall);

    // --- the pose ---
    const float legScale = child ? 0.92f : 1.0f;
    const float thigh = 0.235f * legScale, shin = 0.225f * legScale, ankle = 0.04f;
    float swing[2] = {0.03f, -0.03f}, knee[2] = {0.03f, 0.05f}, arm[2] = {-0.02f, 0.05f}, elbow[2] = {0.2f, 0.26f};
    if (pose < kWalkPoses) {
        const float a = float(pose) / float(kWalkPoses) * kTwoPi;
        for (int s = 0; s < 2; ++s) {
            const float f = a + float(s) * kPi;
            swing[s] = 0.46f * std::sin(f) + 0.05f;
            // The knee folds while the leg comes forward and straightens to land.
            knee[s]  = 0.09f + 0.95f * std::pow(std::max(0.0f, std::cos(f + 0.35f)), 1.3f);
            arm[s]   = -0.42f * std::sin(f);
            elbow[s] = 0.32f + 0.22f * std::max(0.0f, -std::sin(f));
        }
    } else if (pose == kWork) {
        swing[0] = 0.2f; swing[1] = -0.22f; knee[0] = 0.18f; knee[1] = 0.08f;
        arm[0] = 0.75f; arm[1] = 0.55f; elbow[0] = 0.75f; elbow[1] = 0.95f;
    }
    else if (pose >= kSit) {
        for (int s = 0; s < 2; ++s) { swing[s] = 1.42f; knee[s] = 1.32f; arm[s] = pose == kSitCheer ? 2.75f - 0.2f * float(s) : 0.75f; elbow[s] = pose == kSitCheer ? 0.2f : 0.45f; }
    } else if (pose >= kRide) {
        // Feet on the pedals: work back from each to the hip and the knee.
        const float a = float(pose - kRide) / 8.0f * kTwoPi;
        for (int s = 0; s < 2; ++s) {
            const float f = a + float(s) * kPi, y = -0.355f + std::cos(f) * 0.075f, z = 0.13f + std::sin(f) * 0.075f;
            const float d = clampf(std::sqrt(y * y + z * z), 0.1f, (thigh + shin) * 0.998f);
            const float A = std::acos(clampf((thigh * thigh + d * d - shin * shin) / (2 * thigh * d), -1.0f, 1.0f)), B = std::acos(clampf((shin * shin + d * d - thigh * thigh) / (2 * shin * d), -1.0f, 1.0f));
            swing[s] = std::atan2(z, -y) + A; knee[s] = A + B; arm[s] = 1.12f; elbow[s] = 0.1f;
        }
    }
    else if (pose == kCheer) { arm[0] = 2.55f; arm[1] = 2.8f; elbow[0] = 0.35f; elbow[1] = 0.2f; swing[0] = 0.08f; swing[1] = -0.06f; }
    // Stand on whichever foot is lowest.
    Vec3 hip[2], kneeAt[2], ankleAt[2], toe[2];
    float lowest = 1e9f;
    for (int s = 0; s < 2; ++s) {
        const float x = s ? 0.042f * wide : -0.042f * wide, t = swing[s], c = swing[s] - knee[s], q = clampf(c * 0.75f, -0.8f, 0.3f);
        hip[s]     = {x, 0.0f, 0.0f};
        kneeAt[s]  = hip[s] + Vec3{0, -std::cos(t), std::sin(t)} * thigh;
        ankleAt[s] = kneeAt[s] + Vec3{0, -std::cos(c), std::sin(c)} * shin;
        toe[s]     = Vec3{0, std::sin(q), std::cos(q)};
        lowest = std::min({lowest, (ankleAt[s] + toe[s] * 0.085f).y - ankle * 0.9f, (ankleAt[s] - toe[s] * 0.025f).y - ankle});
    }
    const float base = pose >= kSit ? 0.06f : pose >= kRide ? 0.555f : -lowest;             // height of the hips
    const Vec3 up{0, base, 0};
    // Everything above the hips keeps its place relative to them.
    const auto Y = [&](float y) { return base + (y - 0.5f) * (child ? 0.96f : 1.0f); };

    // --- legs ---
    const bool bare = lower != Trousers;
    const float cut = lower == Shorts ? 0.72f : 0.0f;      // how far down the thigh the cloth goes
    for (int s = 0; s < 2; ++s) {
        const Vec3 h = hip[s] + up, k = kneeAt[s] + up, a = ankleAt[s] + up;
        const float loose = bare ? 1.0f : 1.12f;
        const Color shinC = bare ? skinTone : legs;
        std::vector<Ring> leg{{h + Vec3{0, 0.03f, 0}, 0.044f * wide, 0.052f, legs}, {lerp(h, k, 0.22f), 0.047f * wide, 0.054f, legs}};
        if (lower == Shorts) { leg.push_back({lerp(h, k, cut), 0.046f * wide, 0.05f, legs}); leg.push_back({lerp(h, k, cut), 0.034f * wide, 0.038f, skinTone}); }
        else leg.push_back({lerp(h, k, 0.65f), 0.037f * wide * loose, 0.042f * loose, shinC});
        leg.push_back({k + Vec3{0, 0, 0.003f}, 0.031f * loose, 0.034f * loose, shinC});
        leg.push_back({lerp(k, a, 0.32f) - Vec3{0, 0, 0.006f}, 0.031f * loose, 0.036f * loose, shinC});
        leg.push_back({lerp(k, a, 0.94f), 0.0195f * (bare ? 1.0f : 1.4f), 0.022f * (bare ? 1.0f : 1.4f), shinC});
        leg.push_back({a, 0.012f, 0.012f, shinC});
        skin(mb, leg, limbSides);
        // A shoe: heel, instep, ball and toe.
        const Vec3 f = toe[s], d{0, f.z, -f.y};                  // along the foot, and up from it
        const auto at = [&](float along, float high) { return a + f * along + d * (high - ankle); };
        skin(mb, {{at(-0.036f, 0.020f), 0.0005f, 0.0005f, shoe}, {at(-0.034f, 0.021f), 0.012f, 0.014f, shoe}, {at(-0.028f, 0.022f), 0.019f, 0.021f, shoe}, {at(0.004f, 0.027f), 0.0215f, 0.027f, shoe},
                  {at(0.04f, 0.018f), 0.0225f, 0.0175f, shoe}, {at(0.075f, 0.013f), 0.021f, 0.0125f, shoe}, {at(0.088f, 0.011f), 0.013f, 0.008f, shoe}, {at(0.093f, 0.011f), 0.0005f, 0.0005f, shoe}}, limbSides);
    }

    // --- body ---
    const float hipW = (woman ? 0.088f : 0.080f) * wide, waistW = (woman ? 0.064f : 0.076f) * wide, chestW = (woman ? 0.082f : 0.094f) * wide, shW = (woman ? 0.088f : 0.103f);
    const float belly = 0.052f * wide * wide, chestD = (woman ? 0.062f : 0.06f) * wide;
    const float hem = upper == Coat ? 0.36f : upper == Tee || upper == Shirt ? 0.545f : 0.535f;
    std::vector<Ring> body;
    if (lower == Skirt || lower == Dress) {
        const float drop = lower == Dress ? 0.3f : 0.33f;
        body = {{{0, Y(drop), 0}, 0.1f * wide, 0.142f, legs}, {{0, Y(0.42f), 0}, 0.095f * wide, 0.104f, legs}, {{0, Y(0.52f), 0}, hipW * 1.03f, 0.064f * wide, legs}, {{0, Y(0.6f), 0}, waistW * 1.02f, belly, legs}};
        skin(mb, body, sides);
        // The inside of the hem, so it is not see-through from below.
        skin(mb, {{{0, Y(drop) + 0.02f, 0}, 0.01f, 0.01f, palette::shade(legs, -0.1f)}, {{0, Y(drop) + 0.001f, 0}, 0.1f * wide, 0.142f, palette::shade(legs, -0.1f)}}, sides);
    } else
        skin(mb, {{{0, Y(0.468f), 0}, 0.012f, 0.02f, legs}, {{0, Y(0.484f), 0}, hipW * 0.86f, 0.05f, legs}, {{0, Y(0.52f), -0.003f}, hipW, 0.06f * wide, legs}, {{0, Y(0.6f), 0}, waistW, belly, legs}}, sides);
    const float ease = upper == Jacket || upper == Coat ? 1.09f : 1.035f;
    std::vector<Ring> torso;
    const auto add = [&](float y, float w, float d, float z, const Color& c) { torso.push_back({{0, Y(y), z}, w * ease, d * ease, c}); };
    if (upper == Coat) { add(hem, hipW * 1.12f, 0.084f, 0, top); add(0.46f, hipW * 1.05f, 0.072f, 0, top); }
    if (lower != Dress || upper == Jacket) add(std::max(hem, 0.52f), hipW * 1.0f, 0.061f * wide, -0.002f, top);
    add(0.6f, waistW, belly, 0.0f, top);
    if (vest) { add(0.632f, waistW * 1.02f, belly * 1.02f, 0, top); add(0.632f, waistW * 1.03f, belly * 1.03f, 0, band); add(0.65f, waistW * 1.05f, belly * 1.05f, 0, band); add(0.65f, waistW * 1.04f, belly * 1.04f, 0, top); }
    add(0.7f, chestW * 0.96f, chestD * 0.97f, 0.002f, top);
    if (vest) { add(0.722f, chestW, chestD, 0.002f, top); add(0.722f, chestW * 1.01f, chestD * 1.02f, 0.002f, band); add(0.74f, chestW * 1.01f, chestD * 1.02f, 0.002f, band); add(0.74f, chestW, chestD, 0.002f, top); }
    add(0.755f, chestW, chestD, 0.002f, top);
    add(0.79f, shW * 1.02f, 0.053f * wide, -0.002f, top);
    add(0.81f, shW * 0.98f, 0.046f, -0.004f, top);
    add(0.826f, shW * 0.76f, 0.041f, -0.006f, top);
    add(0.842f, 0.05f, 0.036f, -0.006f, top);
    add(0.852f, 0.032f, 0.032f, -0.004f, top);
    skin(mb, torso, sides);
    // An open front shows what is worn under a jacket.
    if ((upper == Jacket || upper == Coat) && detail > 0)
        skin(mb, {{{0, Y(0.555f), belly * 0.72f}, 0.018f, 0.018f, inner}, {{0, Y(0.62f), belly * 0.76f}, 0.021f, 0.02f, inner}, {{0, Y(0.75f), chestD * 0.75f}, 0.026f, 0.021f, inner}, {{0, Y(0.83f), 0.018f}, 0.03f, 0.022f, inner}}, 8);
    if (role == CitizenRole::Farmer) {
        // Dungarees: a bib and two straps.
        skin(mb, {{{0, Y(0.59f), 0.004f}, waistW * 1.06f, belly * 1.08f, legs}, {{0, Y(0.64f), 0.006f}, waistW * 0.86f, belly * 1.16f, legs}, {{0, Y(0.725f), 0.016f}, chestW * 0.7f, chestD * 1.0f, legs}, {{0, Y(0.735f), 0.03f}, 0.02f, 0.02f, legs}}, sides);
        for (float e : {-1.0f, 1.0f}) skin(mb, {{{e * 0.036f, Y(0.72f), chestD * 0.98f}, 0.008f, 0.005f, legs}, {{e * 0.042f, Y(0.79f), 0.05f}, 0.008f, 0.006f, legs}, {{e * 0.04f, Y(0.835f), 0.0f}, 0.008f, 0.008f, legs}, {{e * 0.03f, Y(0.74f), -chestD}, 0.008f, 0.005f, legs}}, 5);
    }

    // --- arms ---
    const Color sleeve = top;
    const bool shortSleeve = upper == Tee || role == CitizenRole::Medic;
    for (int s = 0; s < 2; ++s) {
        const float e = s ? 1.0f : -1.0f, f = arm[s], g = arm[s] + elbow[s], puff = upper == Jacket || upper == Coat ? 1.16f : 1.0f;
        const Vec3 sh{e * (shW - 0.008f), Y(0.785f), -0.002f};
        const Vec3 el = sh + Vec3{e * 0.13f, -std::cos(f), std::sin(f)}.normalised() * 0.148f;
        const Vec3 wr = el + Vec3{-e * 0.04f, -std::cos(g), std::sin(g)}.normalised() * 0.132f;
        const Vec3 along = (wr - el).normalised();
        std::vector<Ring> a{{sh + Vec3{-e * 0.03f, 0.027f, 0}, 0.004f, 0.012f, sleeve}, {sh + Vec3{-e * 0.012f, 0.02f, 0}, 0.019f * puff, 0.026f * puff, sleeve}, {sh, 0.0265f * puff, 0.031f * puff, sleeve}, {lerp(sh, el, 0.15f), 0.0285f * puff, 0.031f * puff, sleeve}};
        const Color lowerArm = shortSleeve ? skinTone : sleeve;
        if (shortSleeve) { a.push_back({lerp(sh, el, 0.55f), 0.0285f, 0.031f, sleeve}); a.push_back({lerp(sh, el, 0.55f), 0.0215f, 0.0235f, skinTone}); }
        a.push_back({el, 0.021f * puff, 0.0215f * puff, lowerArm});
        a.push_back({lerp(el, wr, 0.3f), 0.0205f * puff, 0.0215f * puff, lowerArm});
        if (!shortSleeve) { a.push_back({lerp(el, wr, 0.92f), 0.0165f * puff, 0.0175f * puff, lowerArm}); a.push_back({lerp(el, wr, 0.92f), 0.0125f, 0.014f, skinTone}); }
        a.push_back({wr, 0.0125f, 0.0145f, skinTone});
        // The hand, with the fingers curled and a thumb.
        a.push_back({wr + along * 0.022f, 0.0115f, 0.0205f, skinTone});
        a.push_back({wr + along * 0.045f + Vec3{0, 0, 0.004f}, 0.0105f, 0.0165f, skinTone});
        a.push_back({wr + along * 0.062f + Vec3{0, 0, 0.007f}, 0.004f, 0.006f, skinTone});
        skin(mb, a, limbSides);
        if (detail > 0) skin(mb, {{wr + along * 0.012f + Vec3{0, 0, 0.012f}, 0.006f, 0.006f, skinTone}, {wr + along * 0.034f + Vec3{-e * 0.004f, 0, 0.022f}, 0.0055f, 0.0055f, skinTone}, {wr + along * 0.044f + Vec3{-e * 0.004f, 0, 0.022f}, 0.002f, 0.002f, skinTone}}, 5);
    }

    // --- head ---
    const float hs = child ? 1.22f : 1.0f;
    const Head hd{{0, Y(0.852f) + 0.079f * hs, 0.004f}, 0.049f * hs, 0.071f * hs, 0.057f * hs};
    const Color neckShade = palette::shade(skinTone, -0.03f);
    skin(mb, {{{0, Y(0.835f), -0.006f}, 0.03f, 0.03f, neckShade}, {{0, Y(0.86f), -0.004f}, 0.0245f, 0.0265f, neckShade}, {hd.at + Vec3{0, -hd.h * 0.4f, -0.006f}, 0.025f, 0.028f, neckShade}}, limbSides);
    std::vector<Ring> skull;
    for (const Outline& o : kHead)
        if (detail > 0 || &o - kHead != 1) skull.push_back({hd.at + Vec3{0, o.y * hd.h, o.z * hd.d}, o.w * hd.w, o.d * hd.d, skinTone});
    skin(mb, skull, sides);
    const bool hatted = role == CitizenRole::Officer || role == CitizenRole::Firefighter || role == CitizenRole::Worker || role == CitizenRole::Farmer || role >= CitizenRole::Soldier;
    Hair style;
    if (woman) { const Hair s[] = {Hair::Long, Hair::Bob, Hair::Bun, Hair::Tail, Hair::Long}; style = s[rng.range(0, 5)]; if (dark && rng.chance(0.4f)) style = Hair::Curly; }
    else style = rng.chance(0.14f) && !child ? Hair::Bald : dark && rng.chance(0.3f) ? Hair::Curly : rng.chance(0.5f) ? Hair::Short : Hair::Side;
    if (hatted && (style == Hair::Curly || style == Hair::Bun)) style = woman ? Hair::Tail : Hair::Short;
    hair(mb, hd, style, hairTone, detail > 0 ? 12 : 6);
    const bool beard = !woman && !child && rng.chance(0.28f);
    if (detail > 0) face(mb, hd, skinTone, hairTone, beard, rng);

    // --- hats and things carried ---
    const auto crown = [&](float y, float w, float d) { return Ring{hd.at + Vec3{0, y * hd.h, -0.04f * hd.d}, w * hd.w, d * hd.d, {}}; };
    const auto hat = [&](std::vector<Ring> r, const Color& c) { for (Ring& k : r) k.colour = c; skin(mb, r, sides); };
    if (pose >= kRide && pose < kSit && seed % 3 != 0) hat({crown(0.3f, 1.16f, 1.2f), crown(0.62f, 1.2f, 1.3f), crown(1.0f, 0.98f, 1.1f), crown(1.24f, 0.5f, 0.6f), crown(1.28f, 0.02f, 0.02f)}, palette::hex(seed % 2 ? "E8E9E6" : "2A2D33"));
    if (kit && kit->hat == 1) hat({crown(-0.35f, 1.26f, 1.16f), crown(0.2f, 1.36f, 1.34f), crown(0.75f, 1.2f, 1.22f), crown(1.12f, 0.66f, 0.7f), crown(1.24f, 0.02f, 0.02f)}, kit->head);
    if (kit && kit->hat == 2) { hat({crown(0.38f, 1.14f, 1.16f), crown(0.8f, 1.08f, 1.1f), crown(1.12f, 0.6f, 0.62f), crown(1.18f, 0.02f, 0.02f)}, kit->head); mb.addBox(hd.at + Vec3{0, hd.h * 0.42f, hd.d * 1.35f}, {hd.w * 1.3f, hd.h * 0.08f, hd.d * 0.8f}, kit->head); }
    // Nothing modern in the hand or on the head before its time: a cloth hood at most.
    if (old) {
        if (gAge == 1 && rng.chance(0.35f)) hat({crown(-0.1f, 1.18f, 1.14f), crown(0.5f, 1.16f, 1.18f), crown(1.0f, 0.86f, 0.9f), crown(1.2f, 0.3f, 0.34f), crown(1.24f, 0.02f, 0.02f)}, top);
        mb.popMatrix(); return;
    }
    switch (role) {
        case CitizenRole::Farmer: {
            const Color straw = palette::hex("C9AE6C");
            hat({crown(0.52f, 1.9f, 1.85f), crown(0.46f, 2.05f, 2.0f), crown(0.55f, 1.12f, 1.12f)}, palette::shade(straw, -0.05f));
            hat({crown(0.5f, 1.14f, 1.14f), crown(0.62f, 1.14f, 1.14f)}, palette::hex("6B4630"));
            hat({crown(0.62f, 1.12f, 1.12f), crown(1.05f, 0.98f, 0.98f), crown(1.2f, 0.72f, 0.75f), crown(1.22f, 0.02f, 0.02f)}, straw);
            break;
        }
        case CitizenRole::Worker:
        case CitizenRole::Firefighter: {
            const Color shell = role == CitizenRole::Worker ? palette::hex("F0C22E") : palette::hex("E4C83E");
            hat({crown(0.36f, 1.42f, role == CitizenRole::Worker ? 1.5f : 1.65f), crown(0.42f, 1.2f, 1.2f), crown(0.75f, 1.14f, 1.14f), crown(1.05f, 0.88f, 0.9f), crown(1.22f, 0.5f, 0.52f), crown(1.27f, 0.02f, 0.02f)}, shell);
            break;
        }
        case CitizenRole::Soldier:      // a beret, pulled to one side
            hat({crown(0.42f, 1.12f, 1.14f), crown(0.6f, 1.14f, 1.16f)}, palette::hex("2A2D22"));
            skin(mb, {{hd.at + Vec3{0.0f, hd.h * 0.58f, 0}, hd.w * 1.14f, hd.d * 1.14f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.22f, hd.h * 0.86f, 0}, hd.w * 1.26f, hd.d * 1.22f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.3f, hd.h * 1.0f, 0}, hd.w * 0.9f, hd.d * 0.9f, palette::hex("7A2B2B")}, {hd.at + Vec3{hd.w * 0.3f, hd.h * 1.04f, 0}, 0.001f, 0.001f, palette::hex("7A2B2B")}}, sides);
            break;
        case CitizenRole::Sailor:       // a flat white cap with a dark band
            hat({crown(0.44f, 1.14f, 1.14f), crown(0.66f, 1.14f, 1.14f)}, palette::hex("1B2540"));
            hat({crown(0.66f, 1.14f, 1.14f), crown(0.8f, 1.4f, 1.38f), crown(0.96f, 1.36f, 1.34f), crown(1.0f, 0.02f, 0.02f)}, palette::hex("F4F5F6"));
            break;
        case CitizenRole::Pilot:        // helmet with its visor up
            hat({crown(-0.2f, 1.2f, 1.1f), crown(0.3f, 1.3f, 1.28f), crown(0.8f, 1.12f, 1.12f), crown(1.12f, 0.6f, 0.62f), crown(1.2f, 0.02f, 0.02f)}, palette::hex("D9DCDD"));
            skin(mb, {{hd.at + Vec3{0, hd.h * 0.42f, hd.d * 0.62f}, hd.w * 0.95f, hd.d * 0.7f, palette::hex("1C2328")}, {hd.at + Vec3{0, hd.h * 0.8f, hd.d * 0.5f}, hd.w * 0.9f, hd.d * 0.68f, palette::hex("1C2328")}}, sides);
            break;
        case CitizenRole::Officer: {
            const Color cloth = palette::hex("171D2B");
            hat({crown(0.44f, 1.15f, 1.15f), crown(0.6f, 1.16f, 1.16f), crown(0.62f, 1.1f, 1.1f)}, palette::hex("E8EAEC"));
            hat({crown(0.6f, 1.14f, 1.14f), crown(0.72f, 1.13f, 1.13f), crown(0.95f, 1.45f, 1.42f), crown(1.06f, 1.35f, 1.32f), crown(1.12f, 0.02f, 0.02f)}, cloth);
            skin(mb, {{hd.at + Vec3{0, hd.h * 0.46f, hd.d * 0.7f}, hd.w * 0.95f, 0.004f, palette::hex("0E1118")}, {hd.at + Vec3{0, hd.h * 0.32f, hd.d * 1.45f}, hd.w * 0.7f, 0.003f, palette::hex("0E1118")}}, 8);
            break;
        }
        case CitizenRole::Student: {
            const Color pack = pick(rng, palette::ClothingTops);
            skin(mb, {{{0, Y(0.6f), -0.085f}, 0.02f, 0.01f, pack}, {{0, Y(0.61f), -0.085f}, 0.058f, 0.034f, pack}, {{0, Y(0.72f), -0.088f}, 0.058f, 0.036f, pack}, {{0, Y(0.8f), -0.078f}, 0.044f, 0.026f, pack}, {{0, Y(0.815f), -0.074f}, 0.004f, 0.004f, pack}}, sides);
            for (float e : {-1.0f, 1.0f}) skin(mb, {{{e * 0.05f, Y(0.65f), chestD}, 0.009f, 0.005f, pack}, {{e * 0.055f, Y(0.78f), 0.054f}, 0.009f, 0.006f, pack}, {{e * 0.052f, Y(0.83f), -0.004f}, 0.009f, 0.008f, pack}, {{e * 0.045f, Y(0.79f), -0.06f}, 0.009f, 0.006f, pack}}, 5);
            break;
        }
        case CitizenRole::Resident:
            if (!woman && rng.chance(0.16f)) {
                const Color cap = pick(rng, tops);
                hat({crown(0.44f, 1.14f, 1.14f), crown(0.8f, 1.08f, 1.08f), crown(1.08f, 0.7f, 0.72f), crown(1.15f, 0.02f, 0.02f)}, cap);
                skin(mb, {{hd.at + Vec3{0, hd.h * 0.5f, hd.d * 0.7f}, hd.w * 0.9f, 0.004f, cap}, {hd.at + Vec3{0, hd.h * 0.42f, hd.d * 1.75f}, hd.w * 0.62f, 0.003f, cap}}, 8);
            }
            break;
        case CitizenRole::Shopper:
            // A shoulder bag on its strap.
            skin(mb, {{{0.118f, Y(0.47f), 0.0f}, 0.012f, 0.03f, shoe}, {{0.12f, Y(0.475f), 0.0f}, 0.019f, 0.046f, shoe}, {{0.12f, Y(0.55f), 0.0f}, 0.016f, 0.042f, shoe}, {{0.119f, Y(0.555f), 0.0f}, 0.003f, 0.01f, shoe}}, 8);
            break;
        default: break;
    }
    mb.popMatrix();
}

} // namespace cityscape::citizenmesh
