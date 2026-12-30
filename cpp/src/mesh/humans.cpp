#include "mesh/humans.h"
#include "platform/gl.h"
#include "render/color.h"

#include <map>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <unordered_map>

namespace cityscape::humans {
namespace {

struct Mat3 {
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};                   // columns
    Vec3 operator*(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; }
    Mat3 operator*(const Mat3& o) const { return {*this * o.x, *this * o.y, *this * o.z}; }
};
Mat3 about(const Vec3& axis, float a) {
    const Vec3 k = axis.normalised(); const float c = std::cos(a), s = std::sin(a), t = 1 - c;
    return {{t * k.x * k.x + c, t * k.x * k.y + s * k.z, t * k.x * k.z - s * k.y}, {t * k.x * k.y - s * k.z, t * k.y * k.y + c, t * k.y * k.z + s * k.x}, {t * k.x * k.z + s * k.y, t * k.y * k.z - s * k.x, t * k.z * k.z + c}};
}
Mat3 across(const Mat3& m) { return {{m.x.x, m.y.x, m.z.x}, {m.x.y, m.y.y, m.z.y}, {m.x.z, m.y.z, m.z.z}}; }
Mat3 frame(const Vec3& a, const Vec3& b) { const Vec3 x = a.normalised(), y = (b - x * dot(b, x)).normalised(); return {x, y, cross(x, y)}; }
// The shortest turn that takes one direction to another.
Mat3 swing(const Vec3& from, const Vec3& to) {
    const Vec3 a = from.normalised(), b = to.normalised(), k = cross(a, b); const float c = clampf(dot(a, b), -1, 1);
    return k.length() < 1e-5f ? (c > 0 ? Mat3{} : about({1, 0, 0}, kPi)) : about(k, std::acos(c));
}

// Each bone as one turn and slide together. Mixing these, rather than where each
// bone would put a point, swings skin round a joint like a ball in a socket: an
// elbow stays as thick bent as straight, where averaging points would flatten it.
struct Screw { float r[4], d[4]; };
Screw screw(const Mat3& m, const Vec3& t) {
    Screw s; float* q = s.r; const float tr = m.x.x + m.y.y + m.z.z;
    if (tr > 0) { const float k = std::sqrt(tr + 1) * 2; q[0] = k * 0.25f; q[1] = (m.y.z - m.z.y) / k; q[2] = (m.z.x - m.x.z) / k; q[3] = (m.x.y - m.y.x) / k; }
    else if (m.x.x > m.y.y && m.x.x > m.z.z) { const float k = std::sqrt(1 + m.x.x - m.y.y - m.z.z) * 2; q[0] = (m.y.z - m.z.y) / k; q[1] = k * 0.25f; q[2] = (m.y.x + m.x.y) / k; q[3] = (m.z.x + m.x.z) / k; }
    else if (m.y.y > m.z.z) { const float k = std::sqrt(1 + m.y.y - m.x.x - m.z.z) * 2; q[0] = (m.z.x - m.x.z) / k; q[1] = (m.y.x + m.x.y) / k; q[2] = k * 0.25f; q[3] = (m.z.y + m.y.z) / k; }
    else { const float k = std::sqrt(1 + m.z.z - m.x.x - m.y.y) * 2; q[0] = (m.x.y - m.y.x) / k; q[1] = (m.z.x + m.x.z) / k; q[2] = (m.z.y + m.y.z) / k; q[3] = k * 0.25f; }
    s.d[0] = -0.5f * (t.x * q[1] + t.y * q[2] + t.z * q[3]); s.d[1] = 0.5f * (t.x * q[0] + t.y * q[3] - t.z * q[2]); s.d[2] = 0.5f * (-t.x * q[3] + t.y * q[0] + t.z * q[1]); s.d[3] = 0.5f * (t.x * q[2] - t.y * q[1] + t.z * q[0]); return s;
}
Vec3 carried(const Screw& s, const Vec3& v) {
    const float l = 1.0f / std::sqrt(s.r[0] * s.r[0] + s.r[1] * s.r[1] + s.r[2] * s.r[2] + s.r[3] * s.r[3]), w = s.r[0] * l, dw = s.d[0] * l; const Vec3 q{s.r[1] * l, s.r[2] * l, s.r[3] * l}, d{s.d[1] * l, s.d[2] * l, s.d[3] * l};
    return v + cross(q, cross(q, v) + v * w) * 2.0f + (d * w - q * dw + cross(q, d)) * 2.0f;
}

enum Kind { Body, Eyes, Brows, Lashes, Suit, Shoes, Hair, Hat, SkirtShape };
struct Target { std::vector<uint16_t> at; std::vector<int16_t> by; float scale = 0; };
struct Bone { std::string name; int parent = -1; std::vector<uint16_t> joint; };
struct Part {
    std::string name; int kind = 0, layer = 0; bool twoSided = false; int n = 0;
    std::vector<uint16_t> ref, uv; std::vector<int16_t> wt, off; std::vector<uint8_t> bi, bq, slot; std::vector<uint16_t> lod[3], deletes; std::vector<int> weld;
};
struct Data {
    std::vector<Vec3> base; std::vector<Target> targets; std::unordered_map<std::string, int> targetOf, boneOf, partOf; std::vector<Bone> bones; std::vector<Part> parts;
    int layers = 0; std::vector<Color> mean; std::vector<std::vector<uint8_t>> pixels; float hipY = 0; int sharpLayers = 0; float head[4] = {}; std::vector<std::vector<uint8_t>> sharp;
    std::vector<uint8_t> inside;                               // points on the inside of the mouth
    std::vector<Vec3> moods[Features::Count];                  // how far each point goes for each expression
};
Data g; bool gReady = false; uint32_t gTexture = 0, gTints = 0, gSharp = 0; bool gTintsStale = true;
std::vector<uint32_t> gPalette(256, 0xFFFFFFFFu); int gUsed = 16;                    // 0 none; 1 to 15 are marks for `paint`

// A body worked out for one person: every point, and where the joints are.
struct Figure { std::vector<Vec3> p; std::vector<Vec3> joint; float height = 1, floor = 0, broad = 1; uint32_t used = 0; };
std::unordered_map<uint64_t, std::shared_ptr<Figure>> gFigures; uint32_t gClock = 0;

std::shared_ptr<Figure> figure(const Shape& s) {
    const uint64_t k = s.key(); ++gClock;
    if (const auto it = gFigures.find(k); it != gFigures.end()) { it->second->used = gClock; return it->second; }
    auto f = std::make_shared<Figure>(); f->p = g.base; f->used = gClock;
    const auto add = [&](const std::string& name, float w) {
        if (std::fabs(w) < 0.004f) return; const auto it = g.targetOf.find(name); if (it == g.targetOf.end()) return;
        const Target& t = g.targets[size_t(it->second)]; const float m = t.scale * w; for (size_t i = 0; i < t.at.size(); ++i) { Vec3& v = f->p[t.at[i]]; v.x += float(t.by[i * 3]) * m; v.y += float(t.by[i * 3 + 1]) * m; v.z += float(t.by[i * 3 + 2]) * m; }
    };
    const char* sex = s.woman ? "-female-" : "-male-"; const std::pair<const char*, float> ages[] = {{"baby", s.baby}, {"child", s.child}, {"young", s.young}, {"old", s.old}};
    const float white = std::max(0.0f, 1.0f - s.african - s.asian), thin = std::max(0.0f, 1.0f - s.weight * 2.0f), fat = std::max(0.0f, s.weight * 2.0f - 1.0f), mid = 1.0f - thin - fat;
    for (const auto& [age, w] : ages) {
        if (w <= 0) continue; const std::string tail = std::string(sex) + age;
        add("race-caucasian" + tail, w * white); add("race-african" + tail, w * s.african); add("race-asian" + tail, w * s.asian);
        add("weight-min" + tail, w * thin); add("weight-average" + tail, w * mid * (1.0f - s.muscle)); add("weight-max" + tail, w * fat); add("muscle" + tail, w * mid * s.muscle);
    }
    static const char* names[kFaces] = {"nose width", "nose length", "nose hump", "nose point", "nose size", "mouth width", "lips", "cheekbones", "cheeks", "jaw", "chin", "eye size", "eye tilt", "eye spacing", "face shape", "face shape 2", "head width", "forehead", "ears", "neck"};
    for (int i = 0; i < kFaces; ++i) add(std::string(names[i]) + (s.face[i] >= 0 ? " +" : " -"), std::fabs(s.face[i]));
    add("smile", s.smile); add("blink", s.blink); add("talk", s.talk); if (s.expecting) add("expecting", 1.0f);
    for (const Bone& b : g.bones) { Vec3 j{}; for (uint16_t v : b.joint) j += f->p[v]; f->joint.push_back(j / float(std::max<size_t>(1, b.joint.size()))); }
    float lo = 1e9f, hi = -1e9f; const Part& body = g.parts[0]; for (int i = 0; i < body.n; ++i) { const float y = f->p[body.ref[size_t(i) * 3]].y; lo = std::min(lo, y); hi = std::max(hi, y); }
    f->height = hi - lo; f->floor = lo;
    // How big they are across, against the body the clothes were cut for.
    const int l = g.boneOf["arm.L"], r = g.boneOf["arm.R"]; Vec3 a{}, b{}; for (uint16_t v : g.bones[size_t(l)].joint) a += g.base[v] / float(g.bones[size_t(l)].joint.size()); for (uint16_t v : g.bones[size_t(r)].joint) b += g.base[v] / float(g.bones[size_t(r)].joint.size());
    f->broad = clampf((f->joint[size_t(l)] - f->joint[size_t(r)]).length() / (a - b).length(), 0.3f, 1.3f);
    if (gFigures.size() > 160) { uint32_t oldest = ~0u; uint64_t which = 0; for (const auto& [q, v] : gFigures) if (v->used < oldest) { oldest = v->used; which = q; } gFigures.erase(which); }
    return gFigures[k] = f;
}

const Part* part(const char* name) { const auto it = g.partOf.find(name); return it == g.partOf.end() ? nullptr : &g.parts[size_t(it->second)]; }
const Part* topPart(Top t) { static const char* n[] = {"male_casualsuit04", "male_casualsuit06", "male_casualsuit02", "male_casualsuit01", "male_casualsuit03", "male_casualsuit05", "male_elegantsuit01", "female_elegantsuit01", "female_casualsuit01", "male_worksuit01"}; return t == Top::None ? nullptr : part(n[int(t)]); }
const Part* legsPart(Legs l) { static const char* n[] = {"male_casualsuit02", "male_casualsuit01", "male_elegantsuit01", "female_sportsuit01", "male_casualsuit02", "female_elegantsuit01", "skirt", "skirt", "male_worksuit01", "male_elegantsuit01"}; return l == Legs::None ? nullptr : part(n[int(l)]); }

} // namespace

uint64_t Shape::key() const {
    uint64_t h = 1469598103934665603ull; const auto mix = [&](float v) { h = (h ^ uint64_t(int64_t(std::lround(v * 50.0f)) + 4096)) * 1099511628211ull; };
    mix(woman); mix(expecting); mix(baby); mix(child); mix(young); mix(old); mix(weight); mix(muscle); mix(african); mix(asian); mix(smile); mix(blink); mix(talk); for (float v : face) mix(v); return h;
}

bool ready() { return gReady; }

// Cloth and hair for close up: how light, which way the creases face, and strands.
struct FineSet { int first = 0; std::vector<std::vector<uint8_t>> pixels; uint32_t id = 0; };
static FineSet gFine[3]; static bool gFineOn = false;
bool fine() { return gFineOn; }
static void loadFine(std::string path) {
    const size_t cut = path.rfind("people.bin"); if (cut == std::string::npos) return; path.replace(cut, 10, "fine.bin"); std::ifstream in(path, std::ios::binary); char magic[8] = {}; if (!in.read(magic, 8) || std::memcmp(magic, "FINE0001", 8)) return;
    for (FineSet& f : gFine) { uint32_t head[3] = {}; if (!in.read(reinterpret_cast<char*>(head), 12) || head[0] > 200 || head[1] > 60 || head[2] > (4u << 20)) return; f.first = int(head[0]); f.pixels.assign(head[1], std::vector<uint8_t>(head[2])); for (auto& p : f.pixels) if (!in.read(reinterpret_cast<char*>(p.data()), std::streamsize(p.size()))) return; }
    gFineOn = true;
}
const float* headBox() { return g.head; }

// --- whole photographed people ----------------------------------------------
struct Player {
    std::string name, job; int woman = 0, stage = 3, skin = 0; std::vector<Vec3> joint, p, n; Vec3 eye[2]; std::vector<uint16_t> uv, lod[3]; std::vector<uint8_t> kind, ball, bi, bq; std::vector<int> weld; std::vector<uint8_t> lower; float key[4] = {}; bool dyes = false;
    struct Mood { std::vector<uint16_t> at; std::vector<Vec3> by; } moods[Features::Count]; std::shared_ptr<Figure> figure;
};
static std::vector<Player> gCast; static std::vector<std::vector<uint8_t>> gCastPictures, gCastFolds; static int gCastFirst = 0, gCastFolded = 0;
int castCount() { return int(gCast.size()); }
bool castDyes(int who) { return who >= 0 && who < int(gCast.size()) && gCast[size_t(who)].dyes; }
const float* castKeys(int& many) { static float all[64 * 4] = {}; static size_t done = 0; if (done != gCast.size()) { done = gCast.size(); for (size_t i = 0; i < done && i < 64; ++i) std::memcpy(all + i * 4, gCast[i].key, 16); } many = int(std::min<size_t>(64, gCast.size())); return all; }

// Finds what each of them is wearing: which pieces of the picture of the body are
// below the waist, the main colour of what is above it, and that of their hair.
static void wardrobe(Player& a, const std::vector<uint8_t>& body, const std::vector<uint8_t>& head, const std::vector<uint8_t>& hair) {
    const size_t N = a.p.size(); a.lower.assign(N, 0); if (!a.job.empty() && a.job != "football" && a.job != "sport") return;
    // The picture an eighth as big, which is plenty for this.
    const auto small = [](const std::vector<uint8_t>& dxt, float u, float v, bool& clear) {
        const int x = std::clamp(int(u * 128.0f), 0, 127), y = std::clamp(int(v * 128.0f), 0, 127); const uint8_t* b = dxt.data() + 524288 + 131072 + 32768 + size_t((y / 4) * 32 + x / 4) * 8; const int c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, k = (b[4 + (y & 3)] >> ((x & 3) * 2)) & 3; clear = c0 <= c1 && k == 3;
        const auto part = [&](int c) { return Vec3{float(c >> 11) / 31.0f, float((c >> 5) & 63) / 63.0f, float(c & 31) / 31.0f}; }; const Vec3 p = part(c0), q = part(c1); Vec3 o = k == 0 ? p : k == 1 ? q : c0 > c1 ? (k == 2 ? p * (2.0f / 3.0f) + q * (1.0f / 3.0f) : p * (1.0f / 3.0f) + q * (2.0f / 3.0f)) : (p + q) * 0.5f; return Vec3{std::pow(o.x, 2.2f), std::pow(o.y, 2.2f), std::pow(o.z, 2.2f)}; };
    std::vector<int> up(N); for (size_t i = 0; i < N; ++i) up[i] = int(i); const auto root = [&](int i) { while (up[size_t(i)] != i) i = up[size_t(i)] = up[size_t(up[size_t(i)])]; return i; }; for (size_t t = 0; t + 2 < a.lod[0].size(); t += 3) { const int r = root(a.lod[0][t]); up[size_t(root(a.lod[0][t + 1]))] = r; up[size_t(root(a.lod[0][t + 2]))] = r; }
    std::vector<int> say(N, 0); std::vector<uint8_t> leg(g.bones.size(), 0), trunk(g.bones.size(), 0); for (const char* s : {".L", ".R"}) { for (const char* b : {"thigh", "shin", "foot", "toes"}) leg[size_t(g.boneOf[std::string(b) + s])] = 1; for (const char* b : {"clavicle", "arm", "forearm", "hand", "fingers", "tips", "thumb"}) trunk[size_t(g.boneOf[std::string(b) + s])] = 1; } for (const char* b : {"waist", "chest", "neck"}) trunk[size_t(g.boneOf[b])] = 1;
    for (size_t i = 0; i < N; ++i) say[size_t(root(int(i)))] += leg[a.bi[i * 4]] ? 1 : trunk[a.bi[i * 4]] ? -1 : 0; for (size_t i = 0; i < N; ++i) a.lower[i] = say[size_t(root(int(i)))] > 0;
    // The colour with the most others like it.
    const auto main = [](const std::vector<Vec3>& all) { Vec3 best{}; int most = -1; const size_t step = std::max<size_t>(1, all.size() / 220); for (size_t i = 0; i < all.size(); i += step) { int n = 0; Vec3 sum{}; for (size_t k = 0; k < all.size(); k += step) if ((all[i] - all[k]).length() < 0.05f + 0.25f * all[i].length()) { ++n; sum += all[k]; } if (n > most) { most = n; best = sum / float(n); } } return best; };
    std::vector<Vec3> cloth, locks; bool clear = false; float crown = -1e9f; for (size_t i = 0; i < N; ++i) if (a.kind[i] == 0) crown = std::max(crown, a.p[i].y); bool cards = false; for (uint8_t k : a.kind) cards = cards || k == 2;
    for (size_t i = 0; i < N; ++i) { const float u = float(a.uv[i * 2]) / 65535.0f, v = float(a.uv[i * 2 + 1]) / 65535.0f; if (a.kind[i] == 1 && !a.lower[i]) { if (a.bi[i * 4] != uint8_t(g.boneOf["waist"]) && (a.bi[i * 4] != uint8_t(g.boneOf["chest"]) || a.p[i].y > a.joint[size_t(g.boneOf["neck"])].y - 1.1f)) continue; const Vec3 s = small(body, u, v, clear); if (!clear) cloth.push_back(s); } else if (cards ? a.kind[i] == 2 : a.kind[i] == 0 && a.p[i].y > crown - 0.45f) { const Vec3 s = small(cards ? hair : head, u, v, clear); if (!clear) locks.push_back(s); } }
    // An open collar shows skin, though it is in the picture of the clothes.
    std::vector<Vec3> face; for (size_t i = 0; i < N; ++i) if (a.kind[i] == 0 && a.p[i].y < (a.eye[0].y + a.eye[1].y) * 0.5f) { const Vec3 s = small(head, float(a.uv[i * 2]) / 65535.0f, float(a.uv[i * 2 + 1]) / 65535.0f, clear); face.push_back(s); }
    const Vec3 skin = main(face); const float neckY = a.joint[size_t(g.boneOf["neck"])].y; for (size_t i = 0; i < N; ++i) if (a.kind[i] == 1 && !a.lower[i] && a.p[i].z > a.joint[size_t(g.boneOf["neck"])].z && a.p[i].y > neckY - 1.3f && std::abs(a.p[i].x) < 0.75f) { const Vec3 s = small(body, float(a.uv[i * 2]) / 65535.0f, float(a.uv[i * 2 + 1]) / 65535.0f, clear); const float sum = s.x + s.y + s.z, all = skin.x + skin.y + skin.z; if (sum > all * 0.55f && sum < all * 1.7f && (s * (1.0f / sum) - skin * (1.0f / all)).length() < 0.10f) a.kind[i] = 3; }
    const Vec3 k = main(cloth), l = main(locks); const float dark = l.x * 0.30f + l.y * 0.59f + l.z * 0.11f; a.dyes = a.skin < 2 && a.stage < 4 && !locks.empty() && dark > 0.002f && dark < 0.06f;       // fair hair is too like skin to be told from it
    a.key[0] = k.x; a.key[1] = k.y; a.key[2] = k.z; a.key[3] = (a.job == "football" ? 2.0f : a.name.rfind("Business_Male", 0) == 0 ? 3.0f : a.name == "Male_Adult_05" ? 4.0f : 1.0f) + std::min(dark, 0.9f);
}
void castLayers(int& colours, int& folds) { colours = gCastFirst; folds = gCastFolds.empty() && !gCastFolded ? -1 : gCastFolded; }
int castFor(bool woman, int stage, int skin, const std::string& job, uint32_t seed) {
    static thread_local std::vector<int> pool; pool.clear(); for (size_t i = 0; i < gCast.size(); ++i) { const Player& p = gCast[i]; if ((p.woman != 0) == woman && p.stage == stage && p.skin == skin && p.job == job) pool.push_back(int(i)); }
    if (pool.empty()) return -1; seed = (seed ^ seed >> 15) * 2654435761u; return pool[(seed >> 8) % pool.size()];
}
// Some of the pictures of hair have solid black patches where nothing was painted.
// They are filled, block by block, with the nearest hair there is.
static void mendHair(std::vector<uint8_t>& px) {
    size_t from = 0; for (int side = 1024; side >= 32; from += size_t(side) * size_t(side) / 2, side /= 2) {
        const int n = side / 4; const size_t many = size_t(n) * size_t(n); if (from + many * 8 > px.size()) return; uint8_t* b = px.data() + from; std::vector<uint8_t> state(many, 0);      // 1 good, 2 all black, 3 part black
        const auto ends = [&](size_t i, int e) { return unsigned(b[i * 8 + size_t(e) * 2]) | unsigned(b[i * 8 + size_t(e) * 2 + 1]) << 8; }; const auto dark = [](unsigned c) { return (c >> 11) <= 0 && (c >> 5 & 63) <= 1 && (c & 31) <= 0; };
        for (size_t i = 0; i < many; ++i) { const unsigned c0 = ends(i, 0), c1 = ends(i, 1); int seen = 0, black = 0, clear = 0; for (int k = 0; k < 16; ++k) { const int q = b[i * 8 + 4 + size_t(k / 4)] >> (k % 4 * 2) & 3; if (c0 <= c1 && q == 3) { ++clear; continue; } ++seen; if (q == 0 ? dark(c0) : q == 1 ? dark(c1) : dark(c0) && dark(c1)) ++black; } state[i] = seen == 0 ? 0 : black == 16 ? 2 : black ? 3 : clear == 0 ? 1 : 0; }
        // A lone black block is a shadow or a lash; a run of them is a hole.
        std::vector<int> near(many, -1), line; const auto each = [&](int i, auto&& f) { const int x = i % n, y = i / n; if (x) f(i - 1); if (x + 1 < n) f(i + 1); if (y) f(i - n); if (y + 1 < n) f(i + n); };
        std::vector<uint8_t> hole(many, 0); for (size_t i = 0; i < many; ++i) if (state[i] == 2) { int by = 0; each(int(i), [&](int k) { by += state[size_t(k)] == 2; }); if (by >= 2 || side <= 256) hole[i] = 1; }
        for (int pass = 0; pass < 2; ++pass) { const auto was = hole; for (size_t i = 0; i < many; ++i) if (!hole[i] && (state[i] == 3 || state[i] == 2)) each(int(i), [&](int k) { if (was[size_t(k)]) hole[i] = 1; }); }
        for (size_t i = 0; i < many; ++i) if (state[i] == 1 && !hole[i]) { near[i] = int(i); line.push_back(int(i)); }
        for (size_t at = 0; at < line.size(); ++at) each(line[at], [&](int k) { if (near[size_t(k)] < 0) { near[size_t(k)] = near[size_t(line[at])]; line.push_back(k); } });
        const std::vector<uint8_t> was(b, b + many * 8); for (size_t i = 0; i < many; ++i) if (hole[i] && near[i] >= 0) {
            const uint8_t* s = &was[size_t(near[i]) * 8]; const bool cut = ends(i, 0) <= ends(i, 1) && state[i] == 3; std::memcpy(b + i * 8, s, 4); if (!cut) { std::memcpy(b + i * 8 + 4, s + 4, 4); continue; }
            unsigned a = ends(i, 0), c = ends(i, 1); if (a > c) for (int k = 0; k < 2; ++k) std::swap(b[i * 8 + size_t(k)], b[i * 8 + 2 + size_t(k)]);
        }
    }
}

// Nobody in the street stares with their mouth open: the lids come down a little and
// the lips meet. Then the outline is rounded off, by cutting the longer sides in two
// wherever the skin or the cloth turns, and setting the new corner out on the curve.
static void refine(Player& a, float tall) {
    const auto shift = [&](int mood, float by) { for (size_t k = 0; k < a.moods[mood].at.size(); ++k) a.p[a.moods[mood].at[k]] += a.moods[mood].by[k] * by; };
    shift(0, 0.17f); for (Vec3& v : a.moods[0].by) v = v * 0.83f; shift(1, -0.13f); shift(3, 0.14f);
    // Hair is lit as one round head of it, not as the few flat cards that it is made of.
    if (a.job.empty()) { const Vec3 mid{0, (a.eye[0].y + a.eye[1].y) * 0.5f + 0.1f, a.joint[size_t(g.boneOf["head"])].z}; for (size_t i = 0; i < a.p.size(); ++i) if (a.kind[i] == 2) { Vec3 out = a.p[i] - mid; if (out.y < 0) out.y *= 0.2f; out = out.normalised(); const Vec3 own = dot(a.n[i], a.n[i]) > 0.2f ? a.n[i] : out; a.n[i] = (out + own * (dot(own, out) < 0 ? -0.45f : 0.45f)).normalised(); } }
    for (int pass = 0; pass < 2; ++pass) {
        const size_t was = a.p.size(); if (was > 40000) return; const float least = tall * (pass ? 0.012f : 0.016f); std::unordered_map<uint64_t, uint16_t> made; std::vector<std::array<float, 3 * Features::Count>> feel(was); std::vector<uint8_t> hit(was, 0);
        for (int m = 0; m < Features::Count; ++m) for (size_t k = 0; k < a.moods[m].at.size(); ++k) { const uint16_t v = a.moods[m].at[k]; hit[v] = 1; const Vec3& d = a.moods[m].by[k]; feel[v][size_t(m) * 3] += d.x; feel[v][size_t(m) * 3 + 1] += d.y; feel[v][size_t(m) * 3 + 2] += d.z; }
        std::map<std::array<int, 6>, int> welds; const auto cut = [&](uint16_t x, uint16_t y) -> int {
            if (a.kind[x] == 2 || a.kind[y] == 2 || a.ball[x] || a.ball[y]) return -1; const Vec3 d = a.p[y] - a.p[x]; const float turn = dot(a.n[x], a.n[y]); if (d.length() < least || turn > 0.955f || turn < 0.0f) return -1;
            const uint64_t key = uint64_t(std::min(x, y)) << 16 | std::max(x, y); if (const auto it = made.find(key); it != made.end()) return it->second; const uint16_t v = uint16_t(a.p.size());
            // On the curve: the middle, laid on to the plane at each end, and most of the way between those.
            const Vec3 mid = (a.p[x] + a.p[y]) * 0.5f, on = (mid - a.n[x] * dot(mid - a.p[x], a.n[x]) + mid - a.n[y] * dot(mid - a.p[y], a.n[y])) * 0.5f; Vec3 at = mid + (on - mid) * 0.62f; const Vec3 off = at - mid; if (off.length() > d.length() * 0.16f) at = mid + off * (d.length() * 0.16f / off.length());
            a.p.push_back(at); a.n.push_back((a.n[x] + a.n[y]).normalised()); for (size_t q = 0; q < 2; ++q) a.uv.push_back(uint16_t((int(a.uv[size_t(x) * 2 + q]) + int(a.uv[size_t(y) * 2 + q])) / 2)); a.kind.push_back(std::max(a.kind[x], a.kind[y])); a.ball.push_back(0); if (!a.lower.empty()) a.lower.push_back(a.lower[x]);
            float share[256] = {}; for (uint16_t e : {x, y}) for (size_t q = 0; q < 4; ++q) share[a.bi[size_t(e) * 4 + q]] += float(a.bq[size_t(e) * 4 + q]) * 0.5f; int left = 255; uint8_t bone[4]; int amount[4]; float all = 0; for (int q = 0; q < 4; ++q) { int best = 0; for (int k = 1; k < 256; ++k) if (share[k] > share[best]) best = k; bone[q] = uint8_t(best); amount[q] = int(share[best] * 100); all += share[best]; share[best] = 0; }
            for (int q = 3; q >= 0; --q) { const int w = q ? int(float(amount[q]) * 2.55f / std::max(1.0f, all) + 0.5f) : left; amount[q] = std::clamp(w, 0, left); left -= amount[q]; } for (int q = 0; q < 4; ++q) { a.bi.push_back(bone[q]); a.bq.push_back(uint8_t(amount[q])); }
            if (hit[x] || hit[y]) for (int m = 0; m < Features::Count; ++m) { const size_t c = size_t(m) * 3; const Vec3 by = Vec3{feel[x][c] + feel[y][c], feel[x][c + 1] + feel[y][c + 1], feel[x][c + 2] + feel[y][c + 2]} * 0.5f; if (by.length() > 1e-6f) { a.moods[m].at.push_back(v); a.moods[m].by.push_back(by); } }
            const std::array<int, 6> where{int(std::lround(at.x * 400)), int(std::lround(at.y * 400)), int(std::lround(at.z * 400)), 0, 0, 0}; a.weld.push_back(welds.try_emplace(where, int(v)).first->second); made[key] = v; return v; };
        const std::vector<uint16_t> tri = std::move(a.lod[0]); a.lod[0].clear();
        for (size_t t = 0; t + 2 < tri.size(); t += 3) {
            const uint16_t c[3] = {tri[t], tri[t + 1], tri[t + 2]}; int m[3]; int many = 0; for (int k = 0; k < 3; ++k) many += (m[k] = cut(c[k], c[(k + 1) % 3])) >= 0; const auto put = [&](int x, int y, int z) { for (int q : {x, y, z}) a.lod[0].push_back(uint16_t(q)); };
            if (many == 0) put(c[0], c[1], c[2]); else if (many == 3) { put(c[0], m[0], m[2]); put(m[0], c[1], m[1]); put(m[2], m[1], c[2]); put(m[0], m[1], m[2]); }
            else for (int k = 0; k < 3; ++k) { const int x = c[k], y = c[(k + 1) % 3], z = c[(k + 2) % 3], xy = m[k], yz = m[(k + 1) % 3], zx = m[(k + 2) % 3]; if (many == 1 && xy >= 0) { put(x, xy, z); put(xy, y, z); } if (many == 2 && xy < 0) { put(x, y, yz); put(x, yz, zx); put(zx, yz, z); } }
        }
    }
}

static void loadCast(std::string path, const char* file) {
    const size_t cut = path.rfind("people.bin"); if (cut == std::string::npos) return; path.replace(cut, 10, file); std::ifstream in(path, std::ios::binary); char magic[8] = {}; if (!in.read(magic, 8) || std::memcmp(magic, "CAST0001", 8)) return;
    bool ok = true; const auto raw = [&](void* to, size_t n) { if (ok && !in.read(static_cast<char*>(to), std::streamsize(n))) ok = false; if (!ok) std::memset(to, 0, n); }; const auto u8 = [&] { uint8_t v; raw(&v, 1); return int(v); }; const auto u32 = [&] { uint32_t v; raw(&v, 4); return v; }; const auto f32 = [&] { float v; raw(&v, 4); return v; };
    const auto vec = [&] { Vec3 v; v.x = f32(); v.y = f32(); v.z = f32(); return v; }; const auto name = [&] { std::string s(size_t(u8()), 0); raw(s.data(), s.size()); return s; }; const auto list = [&](auto& v, size_t n) { v.resize(n); if (n) raw(v.data(), n * sizeof(v[0])); };
    const uint32_t many = u32(), bones = u32(), bytes = u32(), folds = u32(); if (!ok || many > 60 || bones > 64 || bytes != 699048u || folds != 1398096u) return; std::vector<int> mine; for (uint32_t i = 0; i < bones; ++i) { const auto it = g.boneOf.find(name()); if (it == g.boneOf.end()) return; mine.push_back(it->second); }
    std::vector<Player> all; for (uint32_t i = 0; i < many && ok; ++i) {
        Player p; p.name = name(); p.woman = u8(); p.stage = u8(); p.skin = u8(); p.job = name(); if (p.job == "any") p.job.clear(); p.joint.assign(g.bones.size(), Vec3{}); for (int b : mine) p.joint[size_t(b)] = vec(); p.eye[0] = vec(); p.eye[1] = vec(); const float lo = f32(); f32();
        const uint32_t n = u32(); uint32_t t[3]; for (uint32_t& k : t) k = u32(); if (n > 65535 || t[0] > 200000 || t[1] > t[0] || t[2] > t[0]) return; for (uint32_t k = 0; k < n; ++k) p.p.push_back(vec()); std::vector<int8_t> dir; list(dir, size_t(n) * 3); for (uint32_t k = 0; k < n; ++k) p.n.push_back(Vec3{float(dir[k * 3]), float(dir[k * 3 + 1]), float(dir[k * 3 + 2])}.normalised());
        list(p.uv, size_t(n) * 2); list(p.kind, n); list(p.ball, n); list(p.bi, size_t(n) * 4); list(p.bq, size_t(n) * 4); for (uint8_t& b : p.bi) { if (b >= mine.size()) return; b = uint8_t(mine[b]); } for (int l = 0; l < 3; ++l) { list(p.lod[l], t[l]); for (uint16_t v : p.lod[l]) if (v >= n) return; }
        for (Player::Mood& m : p.moods) { const uint32_t k = u32(); if (k > n) return; list(m.at, k); for (uint32_t q = 0; q < k; ++q) m.by.push_back(vec()); for (uint16_t v : m.at) if (v >= n) return; }
        std::unordered_map<uint64_t, int> seen; for (uint32_t k = 0; k < n; ++k) { const auto q = [](float v) { return uint64_t(int64_t(std::lround(v * 400.0f)) + 100000) & 0x1FFFFF; }; p.weld.push_back(seen.try_emplace(q(p.p[k].x) | q(p.p[k].y) << 21 | q(p.p[k].z) << 42, int(k)).first->second); }
        // Measured to the neck, so that neither a helmet nor a heel makes anybody small.
        auto f = std::make_shared<Figure>(); f->p = g.base; f->joint = p.joint; f->floor = lo; f->height = (p.joint[size_t(g.boneOf["head"])].y - lo) / (p.stage <= 1 ? 0.835f : 0.868f); const size_t l = size_t(g.boneOf["arm.L"]), r = size_t(g.boneOf["arm.R"]); Vec3 a{}, b{}; for (uint16_t v : g.bones[l].joint) a += g.base[v] / float(g.bones[l].joint.size()); for (uint16_t v : g.bones[r].joint) b += g.base[v] / float(g.bones[r].joint.size());
        f->broad = clampf((p.joint[l] - p.joint[r]).length() / (a - b).length(), 0.3f, 1.3f); p.figure = f; all.push_back(std::move(p));
    }
    std::vector<std::vector<uint8_t>> pictures, lie; for (uint32_t i = 0; i < many * 4 && ok; ++i) { std::vector<uint8_t> px; list(px, bytes); pictures.push_back(std::move(px)); } for (uint32_t i = 0; i < many && ok; ++i) { std::vector<uint8_t> px; list(px, folds); lie.push_back(std::move(px)); }
    if (!ok) { std::fprintf(stderr, "people: the file of photographed people is damaged, so it is left out\n"); return; } for (size_t i = 0; i < all.size(); ++i) { if (all[i].job.empty()) mendHair(pictures[i * 4 + 2]); wardrobe(all[i], pictures[i * 4 + 1], pictures[i * 4], pictures[i * 4 + 2]); refine(all[i], all[i].figure->height); } for (Player& p : all) if (gCast.size() < 64) gCast.push_back(std::move(p)); for (auto& p : pictures) gCastPictures.push_back(std::move(p)); for (auto& p : lie) gCastFolds.push_back(std::move(p));
}

bool load(const std::vector<std::string>& places) {
    std::ifstream in; std::string found; for (const std::string& p : places) { in.open(p, std::ios::binary); if (in) { found = p; break; } in.clear(); }
    if (!in) return false;
    std::vector<char> all((std::istreambuf_iterator<char>(in)), {}); size_t at = 0; bool ok = true;
    const auto raw = [&](void* to, size_t n) { if (at + n > all.size()) { ok = false; std::memset(to, 0, n); return; } std::memcpy(to, all.data() + at, n); at += n; };
    const auto u8 = [&] { uint8_t v; raw(&v, 1); return int(v); }; const auto u32 = [&] { uint32_t v; raw(&v, 4); return v; }; const auto f32 = [&] { float v; raw(&v, 4); return v; };
    const auto name = [&] { std::string s(size_t(u8()), 0); raw(s.data(), s.size()); return s; };
    const auto list = [&](auto& v, size_t n) { if (at + n * sizeof(v[0]) > all.size()) { ok = false; return; } v.resize(n); raw(v.data(), n * sizeof(v[0])); };
    char magic[8]; raw(magic, 8); if (std::memcmp(magic, "PEOPLE02", 8)) return false;
    const uint32_t verts = u32(), targets = u32(), bones = u32(), parts = u32(), layers = u32(); if (verts > 60000 || targets > 1000 || bones > 200 || parts > 200 || layers > 250) return false;
    for (uint32_t i = 0; i < verts; ++i) { Vec3 v; v.x = f32(); v.y = f32(); v.z = f32(); g.base.push_back(v); }
    for (uint32_t i = 0; i < targets && ok; ++i) { g.targetOf[name()] = int(i); Target t; const uint32_t n = u32(); t.scale = f32(); list(t.at, n); list(t.by, size_t(n) * 3); for (uint16_t v : t.at) ok &= v < verts; g.targets.push_back(std::move(t)); }
    for (uint32_t i = 0; i < bones && ok; ++i) { Bone b; b.name = name(); int8_t p; raw(&p, 1); b.parent = p; list(b.joint, size_t(u8())); for (uint16_t v : b.joint) ok &= v < verts; ok &= b.parent < int(i); g.boneOf[b.name] = int(i); g.bones.push_back(std::move(b)); }
    for (uint32_t i = 0; i < parts && ok; ++i) {
        Part p; p.name = name(); p.kind = u8(); p.layer = u8(); p.twoSided = u8() != 0; p.n = int(u32()); const uint32_t dels = u32(); uint32_t tris[3]; for (uint32_t& t : tris) t = u32(); const size_t n = size_t(p.n);
        list(p.ref, n * 3); list(p.wt, n * 3); list(p.off, n * 3); list(p.uv, n * 2); list(p.bi, n * 4); list(p.bq, n * 4); list(p.slot, n); for (int l = 0; l < 3; ++l) list(p.lod[l], tris[l]); list(p.deletes, dels);
        for (uint16_t v : p.ref) ok &= v < verts; for (uint8_t v : p.bi) ok &= v < bones; for (const auto& l : p.lod) for (uint16_t v : l) ok &= v < n; for (uint16_t v : p.deletes) ok &= v < verts;
        // Corners that are only apart because the texture is cut there still share a normal.
        std::unordered_map<uint64_t, int> seen; for (size_t k = 0; k < n && ok; ++k) { const uint64_t key = uint64_t(p.ref[k * 3]) | uint64_t(p.ref[k * 3 + 1]) << 16 | uint64_t(p.ref[k * 3 + 2]) << 32 | uint64_t(uint16_t(p.wt[k * 3] ^ (p.off[k * 3 + 1] * 7))) << 48; p.weld.push_back(seen.try_emplace(key, int(k)).first->second); }
        g.partOf[p.name] = int(i); g.parts.push_back(std::move(p));
    }
    g.layers = int(layers); for (uint32_t i = 0; i < layers; ++i) { name(); Color c; c.r = f32(); c.g = f32(); c.b = f32(); g.mean.push_back(c); }
    const uint32_t bytes = u32(); for (uint32_t i = 0; i < layers && ok; ++i) { std::vector<uint8_t> px; list(px, bytes); g.pixels.push_back(std::move(px)); }
    g.sharpLayers = int(u32()); const uint32_t big = u32(); for (float& v : g.head) v = f32(); ok &= g.sharpLayers < 200; for (int i = 0; i < g.sharpLayers && ok; ++i) { std::vector<uint8_t> px; list(px, big); g.sharp.push_back(std::move(px)); }
    for (const char* need : {"body", "Low-Poly", "eyebrow001", "eyebrow006", "eyebrow010", "eyelashes02", "skirt", "male_casualsuit01", "male_casualsuit02", "male_casualsuit03", "male_casualsuit04", "male_casualsuit05", "male_casualsuit06", "male_elegantsuit01", "male_worksuit01", "female_casualsuit01", "female_casualsuit02", "female_elegantsuit01", "female_sportsuit01"}) ok &= g.partOf.count(need) > 0;
    for (const char* need : {"hips", "waist", "chest", "neck", "head", "clavicle.L", "arm.L", "forearm.L", "hand.L", "fingers.L", "tips.L", "thumb.L", "thigh.L", "shin.L", "foot.L", "toes.L", "arm.R"}) ok &= g.boneOf.count(need) > 0;
    if (!ok) { g = {}; std::fprintf(stderr, "people: the file of bodies is damaged, so the simple ones will be used\n"); return false; }
    for (uint16_t v : g.bones[size_t(g.boneOf["thigh.L"])].joint) g.hipY += g.base[v].y / float(g.bones[size_t(g.boneOf["thigh.L"])].joint.size());
    // The coarsest cut in the file tears cloth and faces, so the middle one serves for the distance too.
    for (Part& p : g.parts) if (!p.lod[1].empty()) p.lod[2] = p.lod[1];
    {
        // The inside of the mouth is what faces backwards behind the lips.
        const Part& b = g.parts[0]; std::vector<Vec3> n(verts); const auto& t = b.lod[0]; for (size_t i = 0; i + 2 < t.size(); i += 3) { const uint16_t x = b.ref[size_t(t[i]) * 3], y = b.ref[size_t(t[i + 1]) * 3], z = b.ref[size_t(t[i + 2]) * 3]; const Vec3 m = cross(g.base[y] - g.base[x], g.base[z] - g.base[x]); n[x] += m; n[y] += m; n[z] += m; }
        g.inside.assign(verts, 0); for (uint32_t i = 0; i < verts; ++i) { const Vec3& v = g.base[i]; if (n[i].length() > 1e-9f && n[i].normalised().z < 0.22f && std::fabs(v.x) < 0.42f && v.y > 6.36f && v.y < 7.0f && v.z > 1.05f && v.z < 1.54f) g.inside[i] = 1; if (std::fabs(v.x) < 0.42f && v.y > 6.32f && v.y < 7.05f && v.z > 0.0f && v.z < 1.36f - 1.3f * v.x * v.x) g.inside[i] = 1; }
        // Only what is joined on to the back of the lips, so nothing on the neck.
        std::vector<uint8_t> joined(verts, 0); for (uint32_t i = 0; i < verts; ++i) if (g.inside[i] && std::fabs(g.base[i].x) < 0.03f && g.base[i].z > 1.46f) joined[i] = 1;
        for (bool more = true; more;) { more = false; for (size_t i = 0; i + 2 < t.size(); i += 3) { const uint16_t c[3] = {b.ref[size_t(t[i]) * 3], b.ref[size_t(t[i + 1]) * 3], b.ref[size_t(t[i + 2]) * 3]}; if (joined[c[0]] || joined[c[1]] || joined[c[2]]) for (uint16_t q : c) if (g.inside[q] && !joined[q]) { joined[q] = 1; more = true; } } }
        g.inside = joined;
    }
    static const char* moods[Features::Count] = {"blink", "talk", "purse", "grin", "cross", "brows"};
    for (int m = 0; m < Features::Count; ++m) if (const auto it = g.targetOf.find(moods[m]); it != g.targetOf.end()) { const Target& t = g.targets[size_t(it->second)]; g.moods[m].assign(verts, Vec3{}); for (size_t i = 0; i < t.at.size(); ++i) g.moods[m][t.at[i]] = Vec3{float(t.by[i * 3]), float(t.by[i * 3 + 1]), float(t.by[i * 3 + 2])} * t.scale; }
    loadFine(found); for (const char* file : {"cast.bin", "cast2.bin", "cast3.bin", "cast4.bin"}) loadCast(found, file); { std::string path = found; if (const size_t cut = path.rfind("people.bin"); cut != std::string::npos) { path.replace(cut, 10, "motion.bin"); if (!motion::load(path)) std::fprintf(stderr, "people: no people/motion.bin, so walks are the plain ones\n"); } } return gReady = true;
}

uint8_t tint(const Color& c) {
    // Near enough is good enough: a palette of a couple of hundred goes round a city.
    const auto q = [](float v) { return uint32_t(std::lround(clampf(v, 0, 1) * 31.0f)) * 255u / 31u; };
    const uint32_t want = q(c.r) | q(c.g) << 8 | q(c.b) << 16 | 0xFF000000u;
    for (int i = 16; i < gUsed; ++i) if (gPalette[size_t(i)] == want) return uint8_t(i);
    if (gUsed < 256) { gPalette[size_t(gUsed)] = want; gTintsStale = true; return uint8_t(gUsed++); }
    int best = 16, near = 1 << 30; for (int i = 16; i < 256; ++i) { int d = 0; for (int k = 0; k < 24; k += 8) { const int e = int(gPalette[size_t(i)] >> k & 255u) - int(want >> k & 255u); d += e * e; } if (d < near) { near = d; best = i; } } return uint8_t(best);
}

int skinLayer(bool woman, float tone, float age) {
    const int a = age > 62 ? 2 : age > 42 ? 1 : 0; const int base = woman ? 0 : 6;
    if (tone > 0.52f) return base + 3 + a; if (a == 0 && tone > 0.28f) return woman ? 12 : 13; return base + a;
}

void bind(int unit) {
    if (!gReady) return;
    if (!gTexture) {
        while (gl::GetError() != 0) {}
        const auto send = [&](uint32_t& id, uint32_t at, int full, int count, std::vector<std::vector<uint8_t>>& from) {
            gl::GenTextures(1, &id); gl::ActiveTexture(gl::TEXTURE0 + at); gl::BindTexture(gl::TEXTURE_2D_ARRAY, id); std::vector<uint8_t> level; size_t start = 0; int mip = 0;
            for (int s = full; s >= 4; s /= 2, ++mip) {
                const size_t one = size_t(s / 4) * size_t(s / 4) * 8; level.clear(); for (const auto& px : from) level.insert(level.end(), px.begin() + long(start), px.begin() + long(start + one)); start += one;
                gl::CompressedTexImage3D(gl::TEXTURE_2D_ARRAY, mip, gl::COMPRESSED_RGBA_S3TC_DXT1, s, s, count, 0, int(level.size()), level.data());
            }
            gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MAX_LEVEL, mip - 1); gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MIN_FILTER, int(gl::LINEAR_MIPMAP_LINEAR)); gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MAG_FILTER, int(gl::LINEAR)); from.clear();
        };
        // Their pictures go after ours, in the same two stacks.
        gCastFirst = int(g.sharp.size()); for (auto& px : gCastPictures) g.sharp.push_back(std::move(px)); gCastPictures.clear(); g.sharpLayers = int(g.sharp.size()); if (gFineOn && !gCastFolds.empty()) { gCastFolded = int(gFine[1].pixels.size()); for (auto& px : gCastFolds) gFine[1].pixels.push_back(std::move(px)); } gCastFolds.clear();
        for (int k = 0; k < 3 && gFineOn; ++k) {
            FineSet& f = gFine[k]; gl::GenTextures(1, &f.id); gl::ActiveTexture(gl::TEXTURE0 + 13u + uint32_t(k)); gl::BindTexture(gl::TEXTURE_2D_ARRAY, f.id); size_t start = 0; int mip = 0; std::vector<uint8_t> level;
            for (int s = 1024; s >= 4; s /= 2, ++mip) { const size_t one = size_t(s / 4) * size_t(s / 4) * (k ? 16u : 8u); level.clear(); for (const auto& px : f.pixels) level.insert(level.end(), px.begin() + long(start), px.begin() + long(start + one)); start += one; gl::CompressedTexImage3D(gl::TEXTURE_2D_ARRAY, mip, k ? gl::COMPRESSED_RG_RGTC2 : gl::COMPRESSED_RED_RGTC1, s, s, int(f.pixels.size()), 0, int(level.size()), level.data()); }
            gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MAX_LEVEL, mip - 1); gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MIN_FILTER, int(gl::LINEAR_MIPMAP_LINEAR)); gl::TexParameteri(gl::TEXTURE_2D_ARRAY, gl::TEXTURE_MAG_FILTER, int(gl::LINEAR)); f.pixels.clear();
        }
        send(gTexture, uint32_t(unit), 512, g.layers, g.pixels); send(gSharp, uint32_t(unit) + 2, 1024, g.sharpLayers, g.sharp);
        if (const auto e = gl::GetError()) std::fprintf(stderr, "people: this graphics card would not take the textures (%x)\n", e);
        gl::GenTextures(1, &gTints);
    }
    if (gFineOn) for (uint32_t k = 0; k < 3; ++k) { gl::ActiveTexture(gl::TEXTURE0 + 13u + k); gl::BindTexture(gl::TEXTURE_2D_ARRAY, gFine[k].id); }
    gl::ActiveTexture(gl::TEXTURE0 + uint32_t(unit)); gl::BindTexture(gl::TEXTURE_2D_ARRAY, gTexture); gl::ActiveTexture(gl::TEXTURE0 + uint32_t(unit) + 1); gl::BindTexture(gl::TEXTURE_2D, gTints); gl::ActiveTexture(gl::TEXTURE0 + uint32_t(unit) + 2); gl::BindTexture(gl::TEXTURE_2D_ARRAY, gSharp); gl::ActiveTexture(gl::TEXTURE0 + uint32_t(unit) + 1);
    if (gTintsStale) {
        // The colours in use, and under them the usual colour of each texture.
        std::vector<uint32_t> two = gPalette; for (int i = 0; i < 256; ++i) { const Color c = i < g.layers ? g.mean[size_t(i)] : Color{0.5f, 0.5f, 0.5f}; two.push_back(Color{std::sqrt(c.r), std::sqrt(c.g), std::sqrt(c.b), 1}.packed()); }
        gl::TexImage2D(gl::TEXTURE_2D, 0, int(gl::RGBA8), 256, 2, 0, gl::RGBA, gl::UNSIGNED_BYTE, two.data()); gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, int(gl::NEAREST)); gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, int(gl::NEAREST)); gTintsStale = false;
    }
    gl::ActiveTexture(gl::TEXTURE0);
}

Placed build(MeshBuilder& mb, const Shape& shape, const Outfit& wear, const Stance& pose, int detail) { return build(mb, shape, wear, pose, detail, {}); }

Placed build(MeshBuilder& mb, const Shape& shape, const Outfit& wear, const Stance& pose, int detail, const std::vector<Band>& bands) {
    Placed out; if (!gReady) return out;
    const Player* who = wear.cast >= 0 && wear.cast < int(gCast.size()) ? &gCast[size_t(wear.cast)] : nullptr; const std::shared_ptr<Figure> fig = who ? who->figure : figure(shape); const Figure& f = *fig; const size_t B = g.bones.size(); const auto id = [&](const char* n) { return size_t(g.boneOf[n]); }; const float unit = 1.0f / f.height;
    static const char* sideOf[] = {".R", ".L"}; std::vector<Mat3> R(B); std::vector<Vec3> P(B); const std::vector<Vec3>& J = f.joint;

    // --- which way every bone points ---
    const size_t hips = id("hips"), waist = id("waist"), chest = id("chest"), neck = id("neck"), head = id("head"); const Vec3 X{1, 0, 0}, YY{0, 1, 0};
    R[hips] = about(YY, -pose.turn * 0.35f); if (pose.sitting) R[hips] = about(X, -0.10f); if (pose.riding) R[hips] = about(X, 0.42f);
    if (pose.gait) R[hips] = R[hips] * about({0, 0, 1}, pose.list);
    const float bend = pose.stoop + (pose.riding ? 0.62f : pose.sitting ? 0.02f : 0.015f);
    R[waist] = about(YY, pose.turn * 0.3f) * about(X, bend * 0.55f); R[chest] = about(YY, pose.turn * 0.9f) * about(X, bend); R[neck] = about(YY, pose.turn * 0.35f + pose.headTurn * 0.5f) * about(X, bend * 0.65f); R[head] = about(YY, pose.headTurn) * about(X, bend * 0.22f + pose.look);
    Vec3 hipAt[2], kneeAt[2], ankleAt[2], ballOf[2]; size_t foot[2], toes[2];
    for (int s = 0; s < 2; ++s) {
        const std::string t = sideOf[s]; const float e = s ? 1.0f : -1.0f; const size_t th = id(("thigh" + t).c_str()), sh = id(("shin" + t).c_str()), ft = id(("foot" + t).c_str()), to = id(("toes" + t).c_str()); foot[s] = ft;
        float swingBy = pose.swing[s], kneeBy = pose.knee[s]; const float lt = (J[sh] - J[th]).length(), ls = (J[ft] - J[sh]).length();
        if (pose.riding) {
            const float a = pose.pedal + float(s) * kPi, y = (-0.350f + std::cos(a) * 0.072f) * f.height, z = (0.10f + std::sin(a) * 0.072f) * f.height, d = clampf(std::sqrt(y * y + z * z), 0.1f, (lt + ls) * 0.998f);
            const float A = std::acos(clampf((lt * lt + d * d - ls * ls) / (2 * lt * d), -1, 1)), K = std::acos(clampf((ls * ls + d * d - lt * lt) / (2 * ls * d), -1, 1)); swingBy = std::atan2(z, -y) + A; kneeBy = A + K;
        }
        const float c = swingBy - kneeBy, q = pose.gait ? pose.foot[s] : clampf(c * 0.72f, -0.75f, 0.28f), wide = pose.sitting ? 0.10f : pose.still ? pose.apart : 0.0f; const Vec3 rt = J[sh] - J[th], rs = J[ft] - J[sh];
        R[th] = swing(rt, Vec3{e * (0.03f + wide), -std::cos(swingBy), std::sin(swingBy)}); R[sh] = swing(rs, Vec3{e * (wide * 0.5f - 0.01f), -std::cos(c), std::sin(c)});
        R[ft] = about(YY, e * (pose.still ? 0.16f : 0.05f)) * about(X, -q); R[to] = R[ft] * about(X, -std::max(0.0f, pose.gait ? -q : -q - 0.12f) * (pose.gait ? pose.toe[s] : 0.75f)); ballOf[s] = J[to] - J[ft]; toes[s] = to;
        hipAt[s] = R[hips] * (J[th] - J[hips]); kneeAt[s] = hipAt[s] + R[th] * rt; ankleAt[s] = kneeAt[s] + R[sh] * rs;
    }
    // Stand on whichever foot is lowest.
    // A foot is on its heel, on the ball of it, or on the toes.
    float lowest = 1e9f; for (int s = 0; s < 2; ++s) {
        const float ankle = J[foot[s]].y - f.floor, size = f.height / 17.0f; const Vec3 heel = R[foot[s]] * Vec3{0, -ankle, -0.45f * size}, ball = R[foot[s]] * ballOf[s]; const float under = J[toes[s]].y - f.floor;
        lowest = std::min({lowest, ankleAt[s].y + heel.y, ankleAt[s].y + (R[foot[s]] * (ballOf[s] - Vec3{0, under, 0})).y, ankleAt[s].y + ball.y + (R[toes[s]] * Vec3{0, -under, 0.42f * size}).y});
    }
    const float hipY = pose.sitting || pose.riding ? pose.hips * f.height : -lowest + pose.hop * f.height; P[hips] = {pose.sway * f.height, hipY, 0}; out.hips = hipY * unit;
    for (int s = 0; s < 2; ++s) {
        const std::string t = sideOf[s]; const float e = s ? 1.0f : -1.0f;
        const size_t cl = id(("clavicle" + t).c_str()), ar = id(("arm" + t).c_str()), fo = id(("forearm" + t).c_str()), ha = id(("hand" + t).c_str()), fi = id(("fingers" + t).c_str()), ti = id(("tips" + t).c_str()), tb = id(("thumb" + t).c_str());
        const float a = pose.arm[s], b = pose.arm[s] + pose.elbow[s], up = smoothstepf(1.2f, 2.6f, a); const Mat3 body = about(YY, pose.turn * 0.6f) * about(X, pose.riding ? 0.0f : bend * 0.5f);
        R[cl] = R[chest] * about({0, 0, 1}, e * (up * 0.42f - 0.15f)); const Vec3 ru = J[fo] - J[ar], rf = J[ha] - J[fo];
        R[ar] = swing(ru, body * Vec3{e * (pose.splay[s] + 0.03f + (shape.weight - 0.5f) * 0.10f), -std::cos(a), std::sin(a)}); const Vec3 want = body * Vec3{-e * (pose.inward[s] - 0.02f), -std::cos(b), std::sin(b)};
        const Mat3 carried = R[ar]; R[fo] = swing(carried * rf, want) * carried; R[ha] = R[fo];
        // Fingers curl towards the palm, which faces the thigh.
        const Vec3 hd = (J[fi] - J[ha]).normalised(); Vec3 side = (J[tb] - J[ha]).normalised(); side = (side - hd * dot(side, hd)).normalised(); Vec3 palm = cross(hd, side); if (palm.y > 0) palm = palm * -1.0f; const Vec3 axis = cross(hd, palm);
        float close = up > 0.3f ? 0.20f : 0.44f;
        if (const Stance::Reach& r = pose.reach[s]; r.on) {
            // Shoulder, elbow and wrist make a triangle that ends where the hand has to be.
            Vec3 from; { std::vector<int> line; for (int q = int(ar); q >= 0; q = g.bones[size_t(q)].parent) line.push_back(q); Vec3 at = P[size_t(line.back())]; for (size_t q = line.size() - 1; q-- > 0;) at = at + R[size_t(line[q + 1])] * (J[size_t(line[q])] - J[size_t(line[q + 1])]); from = at; }
            const float lu = ru.length(), lf = rf.length(); Vec3 way = r.to * f.height - from; const float d = clampf(way.length(), std::fabs(lu - lf) * 1.05f, (lu + lf) * 0.995f); way = way.normalised();
            const float a1 = (lu * lu - lf * lf + d * d) / (2 * d), h1 = std::sqrt(std::max(0.0f, lu * lu - a1 * a1)); const Vec3 out1 = (r.elbow - way * dot(r.elbow, way)).normalised(), bent = way * a1 + out1 * h1;
            R[ar] = swing(ru, bent); R[fo] = swing(R[ar] * rf, way * d - bent) * R[ar]; R[ha] = frame(r.fingers, r.palm) * across(frame(hd, palm)); close = r.close;
            // The wrist takes only part of the twist; the forearm turns with it.
            const Vec3 bone = (R[fo] * rf).normalised(), handUp = R[ha] * palm, armUp = R[fo] * palm; const Vec3 p1 = (armUp - bone * dot(armUp, bone)).normalised(), p2 = (handUp - bone * dot(handUp, bone)).normalised(); const float twist = std::atan2(dot(cross(p1, p2), bone), clampf(dot(p1, p2), -1, 1)); R[fo] = about(bone, twist * 0.55f) * R[fo];
        }
        R[fi] = R[ha] * about(axis, close); R[ti] = R[fi] * about(axis, close * 1.2f + 0.13f); R[tb] = R[ha] * swing(J[tb] - J[ha], (J[tb] - J[ha]).normalised() + hd * 0.45f + palm * 0.10f);
    }
    static const char* recorded[motion::kBones] = {"hips", "waist", "chest", "neck", "head", "clavicle.R", "arm.R", "forearm.R", "hand.R", "thigh.R", "shin.R", "foot.R", "toes.R", "clavicle.L", "arm.L", "forearm.L", "hand.L", "thigh.L", "shin.L", "foot.L", "toes.L"};
    // Recordings are measured from arms straight out and legs straight down. Ours are a little thicker, so the arms hang a little wider.
    std::vector<motion::Quat> fit(B); for (int s = 0; s < 2; ++s) {
        const std::string t = sideOf[s]; const float e = s ? 1.0f : -1.0f; const size_t ar = id(("arm" + t).c_str()), fo = id(("forearm" + t).c_str()), ha = id(("hand" + t).c_str()), th = id(("thigh" + t).c_str()), sh = id(("shin" + t).c_str());
        fit[ar] = motion::between(J[fo] - J[ar], Vec3{e * 0.99f, -0.069f + shape.weight * 0.08f, 0}); fit[fo] = fit[ha] = motion::between(J[ha] - J[fo], Vec3{e * 0.99f, -0.139f, 0}); fit[th] = motion::between(J[sh] - J[th], Vec3{e * 0.012f, -1, 0}); fit[sh] = motion::between(J[foot[s]] - J[sh], Vec3{e * 0.012f, -1, 0});
    }
    if (pose.recorded) {
        const motion::Frame& m = *pose.recorded; const std::vector<Mat3> was = R; const auto flip = [](const Mat3& q) { return Mat3{{q.x.x, q.y.x, q.z.x}, {q.x.y, q.y.y, q.z.y}, {q.x.z, q.y.z, q.z.z}}; };
        for (int c = 0; c < motion::kBones; ++c) { if (pose.busy && c < motion::ThighR) continue; if (pose.busy && c >= motion::ClavicleL && c <= motion::HandL) continue; const size_t b = id(recorded[c]); const motion::Quat q = m.q[c] * fit[b]; R[b] = {motion::turn(q, {1, 0, 0}), motion::turn(q, {0, 1, 0}), motion::turn(q, {0, 0, 1})}; }
        for (const char* t : sideOf) { const size_t ha = id((std::string("hand") + t).c_str()); const Mat3 now = R[ha] * flip(was[ha]); for (const char* n : {"fingers", "tips", "thumb"}) { const size_t b = id((std::string(n) + t).c_str()); R[b] = now * was[b]; } }
        const float leg = (J[id("shin.L")] - J[id("thigh.L")]).length() + (J[foot[1]] - J[id("shin.L")]).length(); P[hips] = {m.hip.x * leg, 0, m.hip.z * leg};
        for (size_t b = 0; b < B; ++b) if (g.bones[b].parent >= 0) { const size_t q = size_t(g.bones[b].parent); P[b] = P[q] + R[q] * (J[b] - J[q]); }
        float low = 1e9f; for (int s = 0; s < 2; ++s) { const float ankle = J[foot[s]].y - f.floor, size = f.height / 17.0f, under = J[toes[s]].y - f.floor; low = std::min({low, P[foot[s]].y + (R[foot[s]] * Vec3{0, -ankle, -0.45f * size}).y, P[foot[s]].y + (R[foot[s]] * (ballOf[s] - Vec3{0, under, 0})).y, P[toes[s]].y + (R[toes[s]] * Vec3{0, -under, 0.42f * size}).y}); }
        P[hips].y = m.air * leg - low; out.hips = P[hips].y * unit;
    }
    for (size_t b = 0; b < B; ++b) if (g.bones[b].parent >= 0) { const size_t q = size_t(g.bones[b].parent); P[b] = P[q] + R[q] * (J[b] - J[q]); }

    const size_t armOf[2] = {id("arm.R"), id("arm.L")}, lowerOf[2] = {id("forearm.R"), id("forearm.L")}; if (detail > 1) {
        // What it takes to bend this body later as somebody was recorded moving.
        mb.features = {}; motion::Rig& rig = mb.features.rig; const float big = (mb.matrix().transformPoint({0, 1, 0}) - mb.matrix().transformPoint({})).length() * unit; const Vec3 base = mb.matrix().transformPoint({}); rig.bones.resize(B);
        for (size_t b = 0; b < B; ++b) { motion::Rig::Bone& k = rig.bones[b]; k.parent = g.bones[b].parent; k.joint = J[b] * big; k.at = P[b] * big + base; k.base = motion::of(R[b].x, R[b].y, R[b].z); k.fit = fit[b]; }
        for (int c = 0; c < motion::kBones; ++c) rig.bones[id(recorded[c])].clip = c;
        for (int s = 0; s < 2; ++s) {
            const size_t ha = id((std::string("hand") + sideOf[s]).c_str()), ft = foot[s], to = toes[s]; rig.foot[s] = int(ft); rig.toes[s] = int(to); rig.hand[s] = int(ha);
            const float size = f.height / 17.0f, ankle = J[ft].y - f.floor, under = J[to].y - f.floor; rig.under[s][0] = Vec3{0, -ankle, -0.45f * size} * big; rig.under[s][1] = (ballOf[s] - Vec3{0, under, 0}) * big; rig.under[s][2] = Vec3{0, -under, 0.42f * size} * big;
        }
        rig.thick[0] = 0.80f * f.broad * big; rig.thick[1] = 0.66f * f.broad * big; rig.thick[2] = 0.50f * f.broad * big; for (int s = 0; s < 2; ++s) { rig.legs[s][0] = int(id((std::string("thigh") + sideOf[s]).c_str())); rig.legs[s][1] = int(id((std::string("shin") + sideOf[s]).c_str())); rig.legs[s][2] = int(foot[s]); }
        rig.head = int(head); rig.leg = ((J[id("shin.L")] - J[id("thigh.L")]).length() + (J[foot[1]] - J[id("shin.L")]).length()) * big; rig.on = motion::ready();
    }
    const auto tie = [&](const Part& a, uint16_t i, const auto& boneOf) { motion::Rig::Tie t; for (size_t q = 0; q < 4; ++q) { t.bone[q] = uint8_t(boneOf(a.bi[size_t(i) * 4 + q])); t.share[q] = a.bq[size_t(i) * 4 + q]; } return t; };
    std::vector<Screw> S(B); for (size_t b = 0; b < B; ++b) S[b] = screw(R[b], P[b] - R[b] * J[b]);

    // --- what is hidden under what ---
    const Part *topP = topPart(wear.top), *legP = legsPart(wear.legs); const bool hangs = legP && legP->kind == SkirtShape; const float hipRest = J[id("thigh.L")].y;
    static thread_local std::vector<uint8_t> hidden; hidden.assign(f.p.size(), 0);
    // Each piece hides the body as far as it really reaches.
    const auto reach = [&](const Part& a, int slot, bool top) { float y = top ? -1e9f : 1e9f; for (uint16_t i : a.lod[0]) if (a.slot[i] == slot) { const float q = f.p[a.ref[size_t(i) * 3]].y; y = top ? std::max(y, q) : std::min(y, q); } return y; };
    const bool cutOff = wear.legs == Legs::Shorts || wear.legs == Legs::KitShorts, loose = wear.top == Top::FittedTee; const float kneeY = J[id("shin.L")].y, waistLine = hipRest + (J[chest].y - hipRest) * 0.42f;
    const float shortHem = lerpf(kneeY + 0.35f * f.broad, hipRest, wear.hem), teeHem = hipRest + (J[chest].y - hipRest) * 0.20f, skirtHem = lerpf(kneeY, J[id("foot.L")].y + 0.4f, wear.hem);
    if (topP) { const float to = (loose ? teeHem : reach(*topP, 1, false)) + 0.12f * f.broad; for (uint16_t v : topP->deletes) if (f.p[v].y > to) hidden[v] = 1; }
    if (legP && !hangs) { const float from = reach(*legP, 2, true) - 0.12f * f.broad; for (uint16_t v : legP->deletes) if (f.p[v].y < from && (!cutOff || f.p[v].y > shortHem + 0.25f * f.broad)) hidden[v] = 1; }
    if (hangs) for (size_t i = 0; i < size_t(g.parts[0].n); ++i) { const Part& b = g.parts[0]; const uint16_t v = b.ref[i * 3]; const size_t bone = b.bi[i * 4]; if (f.p[v].y < waistLine - 0.1f && f.p[v].y > skirtHem + lerpf(0.15f, 2.4f, clampf(wear.hem, 0, 1)) * f.broad && (bone == hips || bone == waist || bone == id("thigh.L") || bone == id("thigh.R") || bone == id("shin.L") || bone == id("shin.R"))) hidden[v] = 1; }
    static const char* shoeNames[] = {"shoes01", "shoes02", "shoes03", "shoes04", "shoes06"}; const Part* shoeP = wear.shoes >= 0 ? part(shoeNames[wear.shoes % 5]) : nullptr; if (shoeP) for (uint16_t v : shoeP->deletes) if (wear.sock || f.p[v].y < f.floor + (J[id("foot.L")].y - f.floor) * 1.05f || !(wear.legs == Legs::Shorts || wear.legs == Legs::KitShorts || (legP && legP->kind == SkirtShape) || wear.legs == Legs::ShortSkirt)) hidden[v] = 1;

    // What stands in the way of the light: head, trunk and limbs, as rounded bars.
    struct Bar { Vec3 a, b; float r; }; std::vector<Bar> bars; { const float k = f.broad; const auto bone = [&](const char* x) { return P[id(x)]; }; bars.push_back({bone("hips"), bone("chest"), 1.15f * k}); bars.push_back({bone("head") + R[id("head")] * Vec3{0, 0.75f, 0.1f}, bone("head") + R[id("head")] * Vec3{0, 1.25f, 0.1f}, 0.78f}); for (const char* e : {".L", ".R"}) { const std::string q = e; bars.push_back({bone(("arm" + q).c_str()), bone(("forearm" + q).c_str()), 0.44f * k}); bars.push_back({bone(("forearm" + q).c_str()), bone(("hand" + q).c_str()), 0.34f * k}); bars.push_back({bone(("thigh" + q).c_str()), bone(("shin" + q).c_str()), 0.72f * k}); bars.push_back({bone(("shin" + q).c_str()), bone(("foot" + q).c_str()), 0.46f * k}); } }
    const auto openness = [&](const Vec3& at, const Vec3& way) { float open = 1; for (const Bar& b : bars) { const Vec3 d = b.b - b.a; const float t = clampf(dot(at - b.a, d) / std::max(1e-4f, dot(d, d)), 0, 1); const Vec3 to = b.a + d * t - at; const float far = to.length(); if (far > b.r * 5) continue; const float face = std::max(0.0f, dot(way, to) / std::max(far, 1e-4f)), near = smoothstepf(b.r * 0.95f, b.r * 1.25f, far); open *= 1.0f - 0.85f * near * face * std::min(1.0f, b.r * b.r / (far * far)) ; } return clampf(open * (0.86f + 0.14f * clampf(way.y * 0.5f + 0.5f, 0, 1)), 0.12f, 1.0f); };
    if (who) {
        // --- somebody who came with their own clothes ---
        const Player& a = *who; const int cut = 2 - std::clamp(detail, 0, 2); const std::vector<uint16_t>& tri = a.lod[cut]; const size_t N = a.p.size(); std::vector<Screw> T(B); for (size_t b = 0; b < B; ++b) T[b] = screw(R[b], P[b] - R[b] * J[b]);
        std::vector<uint32_t> to(N, ~0u); std::vector<Vertex> made; std::vector<uint32_t> order; std::vector<uint16_t> from; Mat3 turnOf; const uint32_t first = uint32_t(mb.vertices().size());
        for (uint16_t i : tri) {
            if (to[i] == ~0u) {
                to[i] = uint32_t(made.size()); from.push_back(i); Screw sum{}; const Screw& lead = T[a.bi[size_t(i) * 4]]; for (size_t q = 0; q < 4; ++q) if (const uint8_t w = a.bq[size_t(i) * 4 + q]) { const Screw& s = T[a.bi[size_t(i) * 4 + q]]; float k = float(w); if (s.r[0] * lead.r[0] + s.r[1] * lead.r[1] + s.r[2] * lead.r[2] + s.r[3] * lead.r[3] < 0) k = -k; for (int c = 0; c < 4; ++c) { sum.r[c] += s.r[c] * k; sum.d[c] += s.d[c] * k; } }
                Vertex v; const Vec3 at = carried(sum, a.p[i]); Screw only = sum; for (float& d : only.d) d = 0; v.normal = carried(only, a.n[i]).normalised(); v.position = at * unit; v.color = uint32_t(a.uv[size_t(i) * 2]) | uint32_t(a.uv[size_t(i) * 2 + 1]) << 16; v.surface = {uint8_t(wear.cast | wear.castDress << 6), uint8_t(200 + (a.kind[i] == 2 ? 0 : a.kind[i] == 0 ? 10 : (a.kind[i] == 1 ? 20 : 30) + (a.lower[i] ? 20 : 0)) + (!a.dyes || (a.skin == 1 && wear.castHair == 3) ? 0 : wear.castHair)), uint8_t(openness(at, v.normal) * 255.0f), 30}; made.push_back(v);
            }
            order.push_back(to[i]);
        }
        // Hair on flat cards shows from both sides.
        const size_t half = made.size(), e = order.size(); std::unordered_map<uint32_t, uint32_t> other; for (size_t i = 0; i < e; i += 3) if (a.kind[from[order[i]]] == 2) { uint32_t q[3]; for (size_t k = 0; k < 3; ++k) { const auto [it, fresh] = other.try_emplace(order[i + k], uint32_t(made.size())); if (fresh) { Vertex v = made[order[i + k]]; made.push_back(v); from.push_back(from[order[i + k]]); } q[k] = it->second; } order.push_back(q[0]); order.push_back(q[2]); order.push_back(q[1]); }
        mb.addModel(made, order); const Vec3 brow = (a.eye[0] + a.eye[1]) * 0.5f; out.head = (P[head] + R[head] * (Vec3{0, brow.y + 0.12f, J[head].z + 0.1f} - J[head])) * unit; out.headW = 0.78f * unit; out.headH = 1.18f * unit; out.headD = 0.98f * unit;
        if (detail > 1) {
            Features& face = mb.features; const Mat4& m2 = mb.matrix(); std::vector<motion::Rig::Tie>& ties = face.rig.ties; ties.resize(first + made.size());
            for (size_t k = 0; k < made.size(); ++k) {
                const size_t i = from[k]; motion::Rig::Tie t; float w = 0; for (size_t q = 0; q < 4; ++q) { const uint8_t b = a.bi[i * 4 + q], s = a.bq[i * 4 + q]; t.bone[q] = b; t.share[q] = s; w += (b == head ? 1.0f : b == neck ? 0.42f : 0.0f) * float(s) / 255.0f; } ties[first + k] = t;
                if (w > 0.02f) face.head.push_back({first + uint32_t(k), w}); if (k < half && a.ball[i]) face.eye[a.ball[i] - 1].push_back(first + uint32_t(k));
            }
            const Vec3 o = m2.transformPoint({}); for (int s = 0; s < 2; ++s) face.centre[s] = m2.transformPoint((P[head] + R[head] * (a.eye[s] - J[head])) * unit); face.side = (m2.transformPoint(R[head].x) - o).normalised(); face.up = (m2.transformPoint(R[head].y) - o).normalised(); face.ahead = (m2.transformPoint(R[head].z) - o).normalised(); face.pivot = m2.transformPoint(P[neck] * unit); face.on = true;
            // How the face moves, and which way it then faces.
            for (int m = 0; m < Features::Count; ++m) {
                std::vector<Vec3> by(N, Vec3{}), was(N, Vec3{}), now(N, Vec3{}); std::vector<uint8_t> hit(N, 0); for (size_t k = 0; k < a.moods[m].at.size(); ++k) { by[a.moods[m].at[k]] = a.moods[m].by[k]; hit[size_t(a.weld[a.moods[m].at[k]])] = 1; }
                for (size_t t = 0; t + 2 < tri.size(); t += 3) { const uint16_t x = tri[t], y = tri[t + 1], z = tri[t + 2]; if (!hit[size_t(a.weld[x])] && !hit[size_t(a.weld[y])] && !hit[size_t(a.weld[z])]) continue; const Vec3 n0 = cross(a.p[y] - a.p[x], a.p[z] - a.p[x]), n1 = cross(a.p[y] + by[y] - a.p[x] - by[x], a.p[z] + by[z] - a.p[x] - by[x]); for (uint16_t c : {x, y, z}) { was[size_t(a.weld[c])] += n0; now[size_t(a.weld[c])] += n1; } }
                for (size_t k = 0; k < half; ++k) { const size_t i = from[k], w = size_t(a.weld[i]); if (!hit[w]) continue; const Vec3 dn = was[w].length() > 1e-9f && now[w].length() > 1e-9f ? now[w].normalised() - was[w].normalised() : Vec3{}; face.moves.push_back({first + uint32_t(k), uint32_t(m), m2.transformPoint(R[head] * by[i] * unit) - o, R[head] * dn}); }
            }
        }
        for (int s = 0; s < 2; ++s) out.hand[s] = P[id((std::string("hand") + sideOf[s]).c_str())] * unit; out.ok = true; (void)turnOf; return out;
    }
    static thread_local std::vector<Vec3> rest, p, n; static thread_local std::vector<Vertex> made; static thread_local std::vector<uint32_t> order, where;
    // Shorts stop above the knee, so nothing below it moves them.
    bool cropped = false; const size_t shinOf[2] = {id("shin.R"), id("shin.L")}, thighOf[2] = {id("thigh.R"), id("thigh.L")}; const auto boneOf = [&](size_t b) { return cropped ? b == shinOf[0] || b == foot[0] || b == toes[0] ? thighOf[0] : b == shinOf[1] || b == foot[1] || b == toes[1] ? thighOf[1] : b : b; };
    const auto place = [&](const Part& a, int material, int layer, uint8_t colour, const auto& keep, const auto& adjust) {
        const std::vector<uint16_t>& tri = a.lod[2 - std::clamp(detail, 0, 2)].empty() ? a.lod[0].empty() ? a.lod[0] : a.lod[2 - std::clamp(detail, 0, 2)] : a.lod[2 - std::clamp(detail, 0, 2)]; if (tri.empty()) return;
        const size_t N = size_t(a.n); rest.resize(N); p.assign(N, Vec3{}); n.assign(N, Vec3{}); where.assign(N, ~0u); const float grow = a.kind == Body ? 0.0f : 1e-4f * f.broad;
        for (uint16_t i : tri) {
            if (where[i] != ~0u) continue; where[i] = 0; Vec3 v{}; const size_t k = size_t(i) * 3; for (size_t q = 0; q < 3; ++q) if (a.wt[k + q]) v += f.p[a.ref[k + q]] * (float(a.wt[k + q]) / 8000.0f);
            v += Vec3{float(a.off[k]), float(a.off[k + 1]), float(a.off[k + 2])} * grow; adjust(i, v); rest[i] = v;
            const size_t lead = boneOf(a.bi[size_t(i) * 4]); if (a.bq[size_t(i) * 4] == 255) { p[i] = P[lead] + R[lead] * (v - J[lead]); continue; }
            Screw sum{}; for (size_t q = 0; q < 4; ++q) if (const uint8_t w = a.bq[size_t(i) * 4 + q]) { const Screw& b = S[boneOf(a.bi[size_t(i) * 4 + q])]; const Screw& l = S[lead]; const float k = (b.r[0] * l.r[0] + b.r[1] * l.r[1] + b.r[2] * l.r[2] + b.r[3] * l.r[3] < 0 ? -1.0f : 1.0f) * float(w) / 255.0f; for (int c = 0; c < 4; ++c) { sum.r[c] += b.r[c] * k; sum.d[c] += b.d[c] * k; } }
            p[i] = carried(sum, v);
            // At the shoulder that is a little too round: people slope there.
            float arm = 0; for (size_t q = 0; q < 4; ++q) { const size_t b = boneOf(a.bi[size_t(i) * 4 + q]); if (b == armOf[0] || b == armOf[1]) arm += float(a.bq[size_t(i) * 4 + q]) / 255.0f; }
            if (arm > 0.02f && arm < 0.98f) { Vec3 at{}; bool elbow = false; for (size_t q = 0; q < 4; ++q) if (const uint8_t w = a.bq[size_t(i) * 4 + q]) { const size_t b = boneOf(a.bi[size_t(i) * 4 + q]); at += (P[b] + R[b] * (v - J[b])) * (float(w) / 255.0f); elbow = elbow || b == lowerOf[0] || b == lowerOf[1]; } if (!elbow) p[i] = lerp(p[i], at, 0.75f); }
        }
        for (size_t t = 0; t + 2 < tri.size(); t += 3) { const Vec3 m = cross(p[tri[t + 1]] - p[tri[t]], p[tri[t + 2]] - p[tri[t]]); for (size_t q = 0; q < 3; ++q) n[size_t(a.weld[tri[t + q]])] += m; }
        // Skin that goes in under a sleeve or a hem draws in, so it can't come through the cloth.
        if (a.kind == Body) for (uint16_t i : tri) if (where[i] == 0 && (hidden[a.ref[size_t(i) * 3]] || (hangs && rest[i].y > skirtHem + 0.10f * f.broad && rest[i].y < waistLine - 0.1f && (a.bi[size_t(i) * 4] == thighOf[0] || a.bi[size_t(i) * 4] == thighOf[1] || a.bi[size_t(i) * 4] == shinOf[0] || a.bi[size_t(i) * 4] == shinOf[1])))) { where[i] = 1; const Vec3& m = n[size_t(a.weld[i])]; if (m.length() > 1e-9f) p[i] = p[i] - m.normalised() * ((hangs ? 0.30f : 0.13f) * f.broad); }
        if (material == 22 && wear.padding > 0) { std::vector<Vec3> out2 = p; for (uint16_t i : tri) { const Vec3& m = n[size_t(a.weld[i])]; if (m.length() > 1e-9f) out2[i] = p[i] + m.normalised() * (wear.padding * f.broad); } p = out2; }
        std::vector<std::pair<uint32_t, uint32_t>> insides; made.clear(); order.clear(); where.assign(N, ~0u);
        for (size_t t = 0; t + 2 < tri.size(); t += 3) {
            if (!keep(tri[t], tri[t + 1], tri[t + 2])) continue;
            for (size_t q = 0; q < 3; ++q) {
                const uint16_t i = tri[t + q]; if (where[i] == ~0u) {
                    where[i] = uint32_t(made.size()); Vertex v; v.position = p[i] * unit; const Vec3& m = n[size_t(a.weld[i])]; v.normal = m.length() > 1e-9f ? m.normalised() : Vec3{0, 1, 0};
                    v.color = uint32_t(a.uv[size_t(i) * 2]) | uint32_t(a.uv[size_t(i) * 2 + 1]) << 16; v.surface = {uint8_t(layer), colour, uint8_t(openness(p[i], v.normal) * 255.0f), uint8_t(material)}; if (a.kind == Body && g.inside[a.ref[size_t(i) * 3]]) v.surface.specular = 0; made.push_back(v);
                }
                order.push_back(where[i]);
            }
        }
        if (material == 22 && detail > 1) {
            // Sleeves and shorts are open at the end, so they have an inside.
            const size_t e = order.size(); std::unordered_map<uint32_t, uint32_t> other; std::vector<uint8_t> limb(made.size(), 0); for (uint16_t i : tri) if (where[i] != ~0u) { const size_t b = boneOf(a.bi[size_t(i) * 4]); limb[where[i]] = b == armOf[0] || b == armOf[1] || b == lowerOf[0] || b == lowerOf[1] || (cropped && (b == thighOf[0] || b == thighOf[1])); }
            for (size_t i = 0; i < e; i += 3) { if (!limb[order[i]] || !limb[order[i + 1]] || !limb[order[i + 2]]) continue; uint32_t q[3]; for (size_t k = 0; k < 3; ++k) { const auto [it, fresh] = other.try_emplace(order[i + k], uint32_t(made.size())); if (fresh) { insides.push_back({order[i + k], it->second}); Vertex v = made[order[i + k]]; v.normal = v.normal * -1.0f; v.surface.specular = 40; made.push_back(v); } q[k] = it->second; } order.push_back(q[0]); order.push_back(q[2]); order.push_back(q[1]); }
        }
        if (a.twoSided) { const uint32_t c = uint32_t(made.size()); const size_t e = order.size(); for (uint32_t i = 0; i < c; ++i) { Vertex v = made[i]; v.normal = v.normal * -1.0f; made.push_back(v); } for (size_t i = 0; i < e; i += 3) { order.push_back(order[i] + c); order.push_back(order[i + 2] + c); order.push_back(order[i + 1] + c); } }
        const uint32_t first = uint32_t(mb.vertices().size()); mb.addModel(made, order); if (detail < 2) return;
        { std::vector<motion::Rig::Tie>& ties = mb.features.rig.ties; ties.resize(first + made.size()); const uint32_t half = a.twoSided ? uint32_t(made.size() / 2) : 0; for (uint16_t i : tri) if (where[i] != ~0u) { ties[first + where[i]] = tie(a, i, boneOf); if (half) ties[first + where[i] + half] = ties[first + where[i]]; } for (const auto& [from, to2] : insides) ties[first + to2] = ties[first + from]; }
        // What part of this belongs to the head, and how the face pulls it about.
        const uint32_t back = a.twoSided ? uint32_t(made.size() / 2) : 0; const Mat4& to = mb.matrix(); Features& face = mb.features;
        for (uint16_t i : tri) if (where[i] != ~0u && !(where[i] & 0x80000000u)) { float w = 0; for (size_t q = 0; q < 4; ++q) { const size_t b = a.bi[size_t(i) * 4 + q]; w += (b == head ? 1.0f : b == neck ? 0.42f : 0.0f) * float(a.bq[size_t(i) * 4 + q]) / 255.0f; } if (w > 0.02f) { face.head.push_back({first + where[i], w}); if (back) face.head.push_back({first + where[i] + back, w}); } where[i] |= 0x80000000u; }
        for (uint32_t& w : where) if (w != ~0u) w &= 0x7FFFFFFFu;
        if (a.kind != Body && a.kind != Brows && a.kind != Lashes) return;
        static thread_local std::vector<Vec3> q2, n2; static thread_local std::vector<uint8_t> hit;
        for (int m = 0; m < Features::Count; ++m) {
            const std::vector<Vec3>& by = g.moods[m]; if (by.empty()) continue; q2.assign(N, Vec3{}); n2.assign(N, Vec3{}); hit.assign(N, 0); bool any2 = false;
            for (uint16_t i : tri) if (!hit[i]) { Vec3 d{}; const size_t k = size_t(i) * 3; for (size_t q = 0; q < 3; ++q) d += by[a.ref[k + q]] * (float(a.wt[k + q]) / 8000.0f); hit[i] = 1; if (dot(d, d) < 1e-7f) continue; hit[i] = 2; any2 = true; Vec3 r{}; for (size_t q = 0; q < 4; ++q) if (const uint8_t w = a.bq[size_t(i) * 4 + q]) r += R[a.bi[size_t(i) * 4 + q]] * d * (float(w) / 255.0f); q2[i] = r; }
            if (!any2) continue;
            for (size_t t = 0; t + 2 < tri.size(); t += 3) { if (hit[tri[t]] != 2 && hit[tri[t + 1]] != 2 && hit[tri[t + 2]] != 2) continue; const Vec3 A = p[tri[t]] , BB = p[tri[t + 1]], C = p[tri[t + 2]], was = cross(BB - A, C - A), now = cross(BB + q2[tri[t + 1]] - A - q2[tri[t]], C + q2[tri[t + 2]] - A - q2[tri[t]]); for (size_t q = 0; q < 3; ++q) n2[size_t(a.weld[tri[t + q]])] += now - was; }
            for (uint16_t i : tri) if (hit[i] && where[i] != ~0u) { const Vec3 was = n[size_t(a.weld[i])], now = was + n2[size_t(a.weld[i])]; const Vec3 dn = was.length() > 1e-9f && now.length() > 1e-9f ? now.normalised() - was.normalised() : Vec3{}; if (hit[i] == 2 || dot(dn, dn) > 1e-5f) face.moves.push_back({first + where[i], uint32_t(m), to.transformPoint(q2[i] * unit) - to.transformPoint({}), dn}); hit[i] = 0; }
        }
    };
    const auto any = [](uint16_t, uint16_t, uint16_t) { return true; }; const auto still = [](uint16_t, Vec3&) {};
    const Part& body = g.parts[0]; const auto seen = [&](const Part& a, uint16_t i) { return !hidden[a.ref[size_t(i) * 3]]; };
    {
        // Eyes: the sheet holds four colours, so shift to the one that is theirs.
        const auto sheet = [&](const Part& a, int cell, int material, uint8_t colour) {
            const size_t from = mb.vertices().size(); place(a, material, a.layer, colour, any, still); std::vector<Vertex>& v = mb.mutableVertices();
            for (size_t i = from; i < v.size(); ++i) { const uint32_t u = (v[i].color & 0xFFFFu) / 2u + (cell & 1 ? 32768u : 0u), w = (v[i].color >> 16) / 2u + (cell & 2 ? 32768u : 0u); v[i].color = u | w << 16; }
        };
        static const char* browNames[] = {"eyebrow001", "eyebrow006", "eyebrow010"}; {
            const uint32_t from = uint32_t(mb.vertices().size()); const Part& ball = *part("Low-Poly"); sheet(ball, wear.eyes & 3, 24, 0);
            if (detail > 1) {
                // Each ball turns about its middle, which is found from the curve of the front of it.
                Features& face = mb.features; const Mat4& to = mb.matrix(); Vec3 lo[2] = {Vec3{1e9f, 1e9f, 1e9f}, Vec3{1e9f, 1e9f, 1e9f}}, hi[2] = {Vec3{-1e9f, -1e9f, -1e9f}, Vec3{-1e9f, -1e9f, -1e9f}}; for (size_t i = 0; i < where.size(); ++i) if (where[i] != ~0u) { const int e = rest[i].x > 0; lo[e] = minv(lo[e], rest[i]); hi[e] = maxv(hi[e], rest[i]); face.eye[e].push_back(from + where[i]); }
                for (int e = 0; e < 2; ++e) { Vec3 c = (lo[e] + hi[e]) * 0.5f; double s1 = 0, sz = 0, sy = 0, szz = 0, szy = 0; for (size_t i = 0; i < where.size(); ++i) if (where[i] != ~0u && (rest[i].x > 0) == (e == 1)) { const double dx = rest[i].x - c.x, dy = rest[i].y - c.y, zz = rest[i].z - c.z, v = dx * dx + dy * dy + zz * zz; s1 += 1; sz += zz; sy += v; szz += zz * zz; szy += zz * v; } const double det = s1 * szz - sz * sz; if (det > 1e-12) c.z += float((s1 * szy - sz * sy) / det * 0.5); face.centre[e] = to.transformPoint((P[head] + R[head] * (c - J[head])) * unit); }
                const Vec3 o = to.transformPoint({}); face.side = (to.transformPoint(R[head].x) - o).normalised(); face.up = (to.transformPoint(R[head].y) - o).normalised(); face.ahead = (to.transformPoint(R[head].z) - o).normalised(); face.pivot = to.transformPoint(P[neck] * unit); face.on = true;
            }
        } sheet(*part(browNames[wear.brows % 3]), wear.brows % 3, 23, wear.brow); if (wear.lashes && detail > 1) sheet(*part("eyelashes02"), 3, 23, wear.brow);
    }
    place(body, 21, wear.skinLayer | (wear.beard & 3) << 6, wear.skin, [&](uint16_t x, uint16_t y, uint16_t z) { return seen(body, x) || seen(body, y) || seen(body, z); }, still);
    if (detail > 1 && f.p.size() > 700) {
        // The upper teeth: a pale arch just behind the lip.
        const Vec3 lip = (f.p[571] + f.p[554]) * 0.5f; const float across2 = clampf((f.p[7257] - f.p[508]).length() / 0.042f, 0.6f, 1.3f); std::vector<Vertex> v; std::vector<uint32_t> o; const uint32_t first = uint32_t(mb.vertices().size());
        for (int i = 0; i <= 10; ++i) { const float x = (float(i) / 5.0f - 1.0f) * 0.20f * across2; for (int e = 0; e < 2; ++e) { const Vec3 rest2{x, lip.y + (e ? -0.052f + 0.10f * x * x : 0.075f), lip.z - 0.045f - 1.9f * x * x}; Vertex q; q.position = (P[head] + R[head] * (rest2 - J[head])) * unit; q.normal = (R[head] * Vec3{x * 3.0f, 0, 1}).normalised(); q.color = palette::hex(i % 2 ? "CFC8B8" : "C6BEAC").packed(); q.surface = {70, 0, 90, 0}; v.push_back(q); } if (i < 10) { const uint32_t b = uint32_t(i) * 2; for (uint32_t z : {b, b + 1, b + 2, b + 1, b + 3, b + 2}) o.push_back(z); } }
        mb.addModel(v, o); for (uint32_t i = 0; i < v.size(); ++i) mb.features.head.push_back({first + i, 1.0f});
    }
    const auto inSlot = [](const Part& a, int s) { return [&a, s](uint16_t x, uint16_t y, uint16_t z) { return a.slot[x] == s || a.slot[y] == s || a.slot[z] == s; }; };
    const bool outside = topP && !(wear.top == Top::Shirt || wear.top == Top::Suit || wear.top == Top::Work || wear.top == Top::Jacket); const float bandAt = loose ? teeHem : hipRest + (J[chest].y - hipRest) * 0.12f;
    const auto tuck = [&](Vec3& v) { if (!outside) return; const float in = 1.0f - 0.085f * smoothstepf(bandAt - 0.25f * f.broad, bandAt + 0.35f * f.broad, v.y); v.x *= in; const float cz = J[waist].z; v.z = cz + (v.z - cz) * in; };
    if (legP && hangs) {
        // A skirt: cloth from the waist to wherever it stops.
        const float stop = skirtHem, waistAt = waistLine; const Part& a = *legP; float low = 1e9f; for (size_t i = 0; i < size_t(a.n); ++i) low = std::min(low, f.p[a.ref[i * 3]].y);
        const float squash = (waistAt - stop) / std::max(0.1f, waistAt - low);
        const Part& plain = *part("male_casualsuit04"); const size_t from = mb.vertices().size();
        place(a, 22, plain.layer, wear.legsTint, any, [&](uint16_t, Vec3& v) { if (v.y < waistAt) v.y = waistAt - (waistAt - v.y) * std::min(1.0f, squash); const float in = 1.0f - 0.07f * smoothstepf(teeHem - 0.2f, teeHem + 0.4f * f.broad, v.y); v.x *= in; const float cz = J[waist].z; v.z = cz + (v.z - cz) * in; });
        // Cut from the plain back of a shirt.
        // The pattern runs the same way round both sides, so it meets itself front and back.
        std::vector<Vertex>& v = mb.mutableVertices(); const float cz = J[hips].z; for (size_t i = 0; i < where.size(); ++i) if (where[i] != ~0u) { const float round = std::fabs(std::atan2(rest[i].x, rest[i].z - cz)) / kPi, down = clampf((waistAt - rest[i].y) / std::max(0.5f, waistAt - stop), 0, 1); v[from + where[i]].color = uint32_t(2200.0f + round * 7600.0f) | uint32_t(13400.0f + down * 10000.0f) << 16;
            // Each side of a skirt is carried by the leg under it, more the further down.
            if (detail > 1) { const float axis = std::fabs(J[thighOf[1]].x), y = rest[i].y, left = smoothstepf(-0.75f * axis, 0.75f * axis, rest[i].x), much = smoothstepf(waistAt, hipRest - 0.35f * (hipRest - kneeY), y) * 0.96f, low2 = smoothstepf(kneeY + 0.6f, J[foot[1]].y + 0.6f, y) * 0.80f; const float w[4] = {much * (1 - low2) * left, much * (1 - low2) * (1 - left), much * low2 * left + 1e-3f, much * low2 * (1 - left) + 1e-3f}; const size_t b[4] = {thighOf[1], thighOf[0], shinOf[1], shinOf[0]};
                float five[5] = {1 - much, w[0], w[1], w[2], w[3]}; size_t bone[5] = {hips, b[0], b[1], b[2], b[3]}; for (int q = 0; q < 5; ++q) for (int k = q + 1; k < 5; ++k) if (five[k] > five[q]) { std::swap(five[k], five[q]); std::swap(bone[k], bone[q]); } const float all = five[0] + five[1] + five[2] + five[3]; motion::Rig::Tie t; for (int q = 0; q < 4; ++q) { t.bone[q] = uint8_t(bone[q]); t.share[q] = uint8_t(five[q] / all * 249.0f); } const uint32_t half = a.twoSided ? uint32_t(made.size() / 2) : 0; mb.features.rig.ties[from + where[i]] = t; if (half) mb.features.rig.ties[from + where[i] + half] = t; if (y < hipRest) mb.features.rig.hangs.push_back({uint32_t(from) + where[i], uint32_t(from) + where[i] + half}); } }
    } else if (legP && cutOff) {
        // Shorts are trousers cut off above the knee, and a little wider.
        const Part& a = *legP; const auto in = inSlot(a, 2); const float axis = std::fabs(J[id("shin.L")].x), kz = J[id("shin.L")].z;
        cropped = true; place(a, 22, a.layer, wear.legsTint, [&](uint16_t x, uint16_t y, uint16_t z) { return in(x, y, z) && std::max({rest[x].y, rest[y].y, rest[z].y}) > shortHem + 0.002f; }, [&](uint16_t, Vec3& v) { v.y = std::max(v.y, shortHem); const float open = 1.0f + 0.10f * smoothstepf(hipRest - 0.4f, shortHem, v.y); const float cx = v.x < 0 ? -axis : axis; v.x = cx + (v.x - cx) * open; v.z = kz + (v.z - kz) * open; if (v.y < shortHem + 0.9f * f.broad) { const float r = std::hypot(v.x - cx, v.z - kz), most = 0.86f * f.broad; if (r > most) { const float k = lerpf(1.0f, most / r, 0.8f * smoothstepf(shortHem + 0.9f * f.broad, shortHem, v.y)); v.x = cx + (v.x - cx) * k; v.z = kz + (v.z - kz) * k; } } tuck(v); }); cropped = false;
    } else if (legP) place(*legP, 22, legP->layer, wear.legsTint, inSlot(*legP, 2), [&](uint16_t, Vec3& v) { tuck(v); });
    if (topP && loose) {
        // A T-shirt with a straight hem that hangs outside the waistband.
        const Part& a = *topP; place(a, 22, a.layer, wear.topTint, [&](uint16_t x, uint16_t y, uint16_t z) { return std::max({rest[x].y, rest[y].y, rest[z].y}) > teeHem + 0.002f; }, [&](uint16_t i, Vec3& v) { if (a.bi[size_t(i) * 4] == hips || a.bi[size_t(i) * 4] == waist || a.bi[size_t(i) * 4] == chest || a.bi[size_t(i) * 4] == id("thigh.L") || a.bi[size_t(i) * 4] == id("thigh.R")) { v.y = std::max(v.y, teeHem); const float out2 = 1.0f + 0.075f * smoothstepf(teeHem + 1.3f * f.broad, teeHem, v.y); v.x *= out2; const float cz = J[waist].z; v.z = cz + (v.z - cz) * out2; } });
    } else if (topP) {
        // Untucked tops come down over the waistband.
        const Part& a = *topP; const bool tucked = wear.top == Top::Shirt || wear.top == Top::Suit || wear.top == Top::Work || wear.top == Top::Jacket; const float ends = reach(a, 1, false), drop = tucked ? 0.0f : std::max(0.0f, ends - (hipRest + (J[chest].y - hipRest) * 0.06f));
        place(a, 22, a.layer, wear.topTint, inSlot(a, 1), [&](uint16_t i, Vec3& v) { const size_t bone = a.bi[size_t(i) * 4]; if (drop > 0.02f && (bone == hips || bone == waist || bone == chest || bone == id("thigh.L") || bone == id("thigh.R"))) { const float k = smoothstepf(ends + 2.6f * f.broad, ends, v.y); v.y -= drop * k; v.x *= 1.0f + 0.05f * k; const float cz = J[waist].z; v.z = cz + (v.z - cz) * (1.0f + 0.05f * k); } });
    }
    if (topP && !bands.empty()) {
        // Strips that lie on the cloth: the same surface, cut between two heights.
        const Part& a = *topP; const std::vector<uint16_t>& tri = a.lod[2 - std::clamp(detail, 0, 2)];
        for (const Band& band : bands) {
            const float lo = f.floor + band.from * f.height, hi = f.floor + band.to * f.height; std::vector<Vertex> v; std::vector<uint32_t> o; struct Corner { float y; Vec3 p, n; };
            for (size_t t = 0; t + 2 < tri.size(); t += 3) {
                if (a.slot[tri[t]] != 1 || std::fabs(rest[tri[t]].x) > std::fabs(J[id("arm.L")].x) * 1.02f) continue;
                std::vector<Corner> poly; for (size_t q = 0; q < 3; ++q) { const uint16_t i = tri[t + q]; poly.push_back({rest[i].y, p[i], n[size_t(a.weld[i])].normalised()}); }
                for (int cut = 0; cut < 2 && !poly.empty(); ++cut) {
                    std::vector<Corner> next; const auto inside = [&](const Corner& c) { return cut ? hi - c.y : c.y - lo; };
                    for (size_t q = 0; q < poly.size(); ++q) { const Corner &c = poly[q], &d = poly[(q + 1) % poly.size()]; const float u = inside(c), w = inside(d); if (u >= 0) next.push_back(c); if ((u >= 0) != (w >= 0)) { const float k = u / (u - w); next.push_back({lerpf(c.y, d.y, k), lerp(c.p, d.p, k), lerp(c.n, d.n, k)}); } }
                    poly = std::move(next);
                }
                if (poly.size() < 3) continue; const uint32_t at = uint32_t(v.size()); for (const Corner& c : poly) { Vertex w; w.position = (c.p + c.n * 0.05f) * unit; w.normal = c.n.normalised(); w.color = band.colour.packed(); w.surface = surfaces::Cloth; v.push_back(w); } for (uint32_t q = 2; q < poly.size(); ++q) for (uint32_t k : {0u, q - 1, q}) o.push_back(at + k);
            }
            mb.addModel(v, o);
        }
    }
    // (strips are tied to whichever bones the cloth under them is, at the end)
    if (shoeP) {
        // The sock is part of the shoe. Under trousers it would only get in the way.
        const float cuff = f.floor + (J[foot[1]].y - f.floor) * 1.12f; const bool bare = cutOff || hangs || wear.legs == Legs::ShortSkirt || wear.legs == Legs::None; const auto over = [&](uint16_t x, uint16_t y, uint16_t z) { return std::max({rest[x].y, rest[y].y, rest[z].y}) > cuff; };
        place(*shoeP, 22, shoeP->layer, wear.shoeTint, [&](uint16_t x, uint16_t y, uint16_t z) { return !over(x, y, z); }, still); if (bare && wear.sock) place(*shoeP, 22, shoeP->layer, wear.sock, over, still);
    }

    // Hair is not one smooth thing. Over it lie two thin layers with most of the
    // strands missing, and here and there a lock that has come away.
    const auto comeAway = [&](const Part& a, const Vec3& centre, float tall, float deep) {
        const std::vector<Vertex> sheet = made; const std::vector<uint32_t> at = where; const uint32_t fronts = uint32_t(sheet.size() / (a.twoSided ? 2 : 1)); const std::vector<uint16_t>& coarse = a.lod[1].empty() ? a.lod[0] : a.lod[1]; const Vec3 mid = centre * unit; std::vector<Vertex> v; std::vector<uint32_t> o; std::vector<uint32_t> to2;
        const auto keepHead = [&](size_t count) { const uint32_t first = uint32_t(mb.vertices().size()); mb.addModel(v, o); for (size_t i = 0; i < count; ++i) mb.features.head.push_back({first + uint32_t(i), i < to2.size() ? float(to2[i]) / 255.0f : 1.0f}); };
        std::vector<uint8_t> hold(fronts, 255); for (size_t i = 0; i < at.size(); ++i) if (at[i] != ~0u && at[i] < fronts) { float w = 0; for (size_t q = 0; q < 4; ++q) { const size_t b = a.bi[i * 4 + q]; w += (b == head ? 1.0f : b == neck ? 0.42f : 0.0f) * float(a.bq[i * 4 + q]); } hold[at[i]] = uint8_t(std::min(255.0f, w)); }
        for (int layer = 0; layer < 2; ++layer) {
            v.clear(); o.clear(); to2.clear(); std::vector<uint32_t> mine(fronts, ~0u); const float out2 = (layer ? 0.062f : 0.028f) * unit;
            for (size_t t = 0; t + 2 < coarse.size(); t += 3) {
                const uint32_t c[3] = {at[coarse[t]], at[coarse[t + 1]], at[coarse[t + 2]]}; if (c[0] >= fronts || c[1] >= fronts || c[2] >= fronts) continue;
                const Vec3 m = (sheet[c[0]].position + sheet[c[1]].position + sheet[c[2]].position) / 3.0f, face = cross(sheet[c[1]].position - sheet[c[0]].position, sheet[c[2]].position - sheet[c[0]].position); if (dot(face, m - mid) <= 0) continue;
                for (uint32_t k : c) { if (mine[k] == ~0u) { mine[k] = uint32_t(v.size()); Vertex q = sheet[k]; const Vec3 from = q.position - mid; if (dot(q.normal, from) < 0) q.normal = q.normal * -1.0f; q.position += q.normal * out2; q.surface.material = uint8_t(25 + layer); v.push_back(q); to2.push_back(hold[k]); } o.push_back(mine[k]); }
            }
            keepHead(v.size());
        }
        // Locks: ribbons that start on the hair, run the way it is combed, and lift off a little.
        v.clear(); o.clear(); to2.clear(); const std::vector<uint16_t>& fine2 = a.lod[0]; std::vector<float> sum; std::vector<uint32_t> which; float all = 0;
        for (size_t t = 0; t + 2 < fine2.size(); t += 3) { const uint32_t x = at[fine2[t]], y = at[fine2[t + 1]], z = at[fine2[t + 2]]; if (x >= fronts || y >= fronts || z >= fronts) continue; const Vec3 m = (sheet[x].position + sheet[y].position + sheet[z].position) / 3.0f, face = cross(sheet[y].position - sheet[x].position, sheet[z].position - sheet[x].position); if (dot(face.normalised(), (m - mid).normalised()) < 0.35f) continue; all += face.length(); sum.push_back(all); which.push_back(uint32_t(t)); }
        if (which.empty()) { return; }
        uint32_t dice = uint32_t(a.layer) * 7919u + uint32_t(shape.key()); const auto roll = [&] { dice = dice * 1664525u + 1013904223u; return float(dice >> 8 & 0xFFFFu) / 65535.0f; };
        const Vec3 headUp = R[head].y, front = R[head].z; const bool curly = a.name.find("afro") != std::string::npos, cropped2 = a.name.rfind("short", 0) == 0; const int many = std::clamp(int(all / (unit * unit) * (curly ? 16.0f : 11.0f)), 60, 260);
        for (int k = 0; k < many; ++k) {
            const size_t t = which[size_t(std::min(std::lower_bound(sum.begin(), sum.end(), roll() * all) - sum.begin(), std::ptrdiff_t(sum.size()) - 1))]; const uint32_t c[3] = {at[fine2[t]], at[fine2[t + 1]], at[fine2[t + 2]]}; float b1 = roll(), b2 = roll(); if (b1 + b2 > 1) { b1 = 1 - b1; b2 = 1 - b2; }
            const auto u = [&](uint32_t i) { return float(sheet[i].color & 0xFFFFu); }; const auto w = [&](uint32_t i) { return float(sheet[i].color >> 16); };
            const Vec3 e1 = sheet[c[1]].position - sheet[c[0]].position, e2 = sheet[c[2]].position - sheet[c[0]].position; const float u1 = u(c[1]) - u(c[0]), u2 = u(c[2]) - u(c[0]), w1 = w(c[1]) - w(c[0]), w2 = w(c[2]) - w(c[0]), det = u1 * w2 - u2 * w1; if (std::fabs(det) < 1) continue;
            Vec3 way = ((e2 * u1 - e1 * u2) / det).normalised(); Vec3 at2 = sheet[c[0]].position + e1 * b1 + e2 * b2; Vec3 nrm = (sheet[c[0]].normal * (1 - b1 - b2) + sheet[c[1]].normal * b1 + sheet[c[2]].normal * b2).normalised(); if (dot(nrm, at2 - mid) < 0) nrm = nrm * -1.0f; if (dot(way, headUp) > 0.25f) way = way * -1.0f;
            const Vec3 off = at2 - mid; if (dot(off, front) > deep * unit * (cropped2 ? 0.25f : 0.45f) && dot(off, headUp) < tall * unit * (cropped2 ? 0.62f : 0.30f)) continue;      // not over the face
            const float len = (curly ? 0.10f + 0.16f * roll() : cropped2 ? 0.14f + 0.20f * roll() : 0.22f + 0.55f * roll()) * unit, wide = (0.010f + 0.014f * roll()) * unit, lift = (0.02f + (cropped2 ? 0.05f : 0.11f) * roll() * roll()) * unit; Vertex like = sheet[c[0]]; like.surface.material = 29; const uint32_t hold2 = hold[c[0]];
            way = (way + Vec3{roll() - 0.5f, roll() - 0.5f, roll() - 0.5f} * (curly ? 1.6f : 0.30f) + nrm * (curly ? 0.7f : 0.0f)).normalised(); const int steps = curly ? 2 : 4; const uint32_t first = uint32_t(v.size());
            for (int s = 0; s <= steps; ++s) {
                const float q = float(s) / float(steps), thin = wide * (1.0f - 0.92f * q); const Vec3 across2 = cross(way, nrm).normalised(), here = at2 + nrm * (0.012f * unit + lift * std::sin(q * 2.2f));
                for (float e : {-1.0f, 1.0f}) { Vertex x = like; x.position = here + across2 * (thin * e); x.normal = (nrm + across2 * (0.45f * e)).normalised(); v.push_back(x); to2.push_back(hold2); }
                if (s < steps) { const uint32_t i = first + uint32_t(s) * 2; for (uint32_t z : {i, i + 1, i + 2, i + 1, i + 3, i + 2, i, i + 2, i + 1, i + 1, i + 2, i + 3}) o.push_back(z); }
                at2 = at2 + way * (len / float(steps)); way = (way - headUp * 0.10f - nrm * 0.06f).normalised();
            }
        }
        keepHead(v.size());
    };

    // --- the head, for hair and hats ---
    { float lo = 1e9f, hi = -1e9f, w = 0, zf = -1e9f, zb = 1e9f; const size_t hb = head;
      for (size_t i = 0; i < size_t(body.n); ++i) if (body.bi[i * 4] == hb && body.bq[i * 4] > 200) { const Vec3& v = f.p[body.ref[i * 3]]; lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
      for (size_t i = 0; i < size_t(body.n); ++i) if (body.bi[i * 4] == hb && body.bq[i * 4] > 200) { const Vec3& v = f.p[body.ref[i * 3]]; const float y = (v.y - lo) / (hi - lo); if (y > 0.66f && y < 0.80f) { w = std::max(w, std::fabs(v.x)); zf = std::max(zf, v.z); zb = std::min(zb, v.z); } }
      const Vec3 mid{0, (lo + hi) * 0.5f, (zf + zb) * 0.5f}; out.head = (P[head] + R[head] * (mid - J[head])) * unit; out.headW = w * unit * 1.02f; out.headH = (hi - lo) * 0.5f * unit; out.headD = (zf - zb) * 0.5f * unit * 1.02f;
      float eyeY = 0; { const Part& e = *part("Low-Poly"); for (size_t i = 0; i < size_t(e.n); ++i) eyeY += f.p[e.ref[i * 3]].y / float(e.n); }
      static const char* cuts[] = {"", "afro01", "bob01", "bob02", "Braid01", "long01", "ponytail01", "short01", "short02", "short03", "short04"};
      if (wear.cut != Cut::Bald) if (const Part* h = part(cuts[int(wear.cut)])) { const float brim = mid.y + wear.brim * (hi - lo) * 0.5f; place(*h, 23, h->layer, wear.hair, [&](uint16_t x, uint16_t y, uint16_t z) { if (std::min({rest[x].y, rest[y].y, rest[z].y}) >= brim - 1e-4f) return false;
          // Nothing hangs in front of the eyes.
          const Vec3 c = (rest[x] + rest[y] + rest[z]) / 3.0f; if (wear.brim < 1.0f && c.z > mid.z + (zf - zb) * 0.05f && c.y < mid.y - 0.02f * (hi - lo)) return false; return !(c.z > mid.z + (zf - zb) * 0.24f && c.y < mid.y + (hi - lo) * 0.13f && std::fabs(c.x) < w * 0.66f); }, [&](uint16_t, Vec3& v) {
          // Long hair lies on whatever is being worn, not through it.
          { const float fall = 1.0f - smoothstepf(lo - 0.55f * (hi - lo), lo + 0.05f * (hi - lo), v.y); v.z += (v.z < mid.z ? -0.26f : 0.16f) * fall; }
          // A fringe is cut off above the eyebrows.
          const float line = eyeY + (hi - lo) * 0.155f, k = smoothstepf(mid.z + (zf - zb) * 0.08f, mid.z + (zf - zb) * 0.30f, v.z) * (1.0f - smoothstepf(w * 0.62f, w * 0.92f, std::fabs(v.x))); if (v.y < line) v.y = lerpf(v.y, line - (line - v.y) * 0.12f, k); if (wear.brim < 1.0f) { const float in = 1.0f - 0.10f * smoothstepf(brim - 0.45f * f.broad, brim, v.y); v.x *= in; v.z = mid.z + (v.z - mid.z) * in; v.y = std::min(v.y, brim); } }); if (detail > 1) comeAway(*h, (P[head] + R[head] * (mid - J[head])), (hi - lo) * 0.5f, (zf - zb) * 0.5f); } }
    if (detail > 1) {
        // Hair and teeth go with the head; anything else with the nearest part of the body that is tied already.
        std::vector<motion::Rig::Tie>& ties = mb.features.rig.ties; ties.resize(mb.vertices().size()); for (const Features::Share& s : mb.features.head) if (s.at < ties.size() && ties[s.at].bone[0] == 255) { const uint8_t w = uint8_t(clampf(s.w, 0, 1) * 255.0f); ties[s.at] = w > 250 ? motion::Rig::Tie{{uint8_t(head), 0, 0, 0}, {255, 0, 0, 0}} : w >= 107 ? motion::Rig::Tie{{uint8_t(head), uint8_t(neck), 0, 0}, {w, uint8_t(255 - w), 0, 0}} : motion::Rig::Tie{{uint8_t(chest), uint8_t(neck), 0, 0}, {uint8_t(255 - w), w, 0, 0}}; }
        const auto& v = mb.vertices(); std::vector<size_t> known; for (size_t k = 0; k < ties.size(); k += 5) if (ties[k].bone[0] != 255) known.push_back(k); for (size_t k = 0; k < ties.size(); ++k) if (ties[k].bone[0] == 255) { size_t best = 0; float d = 1e9f; for (size_t q : known) { const float e = (v[q].position - v[k].position).lengthSquared(); if (e < d) { d = e; best = q; } } if (d < 1e9f) ties[k] = ties[best]; }
    }
    for (int s = 0; s < 2; ++s) out.hand[s] = P[id((std::string("hand") + sideOf[s]).c_str())] * unit;
    out.ok = true; return out;
}

} // namespace cityscape::humans
