#include <algorithm>

#include "film/movie.h"

#include "render/stamps.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace cityscape {

namespace {

const uint8_t kZig[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
const uint8_t kLuma[64] = {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
const uint8_t kChroma[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};
// The Huffman tables given in the standard: how many codes of each length, then what they mean.
const uint8_t kDcBits[2][16] = {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}};
const uint8_t kDcVals[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const uint8_t kAcBits[2][16] = {{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d}, {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77}};
const uint8_t kAcVals[2][162] = {
    {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa},
    {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}};

struct Codes { uint16_t code[256] = {}; uint8_t size[256] = {}; };
Codes codesFor(const uint8_t* bits, const uint8_t* vals) { Codes c; uint32_t code = 0; int k = 0; for (int l = 0; l < 16; ++l) { for (int i = 0; i < bits[l]; ++i, ++k) { c.code[vals[k]] = uint16_t(code++); c.size[vals[k]] = uint8_t(l + 1); } code <<= 1; } return c; }

struct Bits {
    std::vector<uint8_t>& out; uint32_t held = 0; int n = 0;
    void put(uint32_t v, int size) { held = (held << size) | (v & ((1u << size) - 1u)); n += size; while (n >= 8) { const uint8_t b = uint8_t(held >> (n - 8)); out.push_back(b); if (b == 0xFF) out.push_back(0); n -= 8; } }
    void end() { if (n > 0) put(0x7F, 8 - n); }
};

// Eight numbers into eight waves (Arai, Agui and Nakajima's method).
inline void waves(float* d, int s) {
    const float t0 = d[0] + d[7 * s], t7 = d[0] - d[7 * s], t1 = d[s] + d[6 * s], t6 = d[s] - d[6 * s], t2 = d[2 * s] + d[5 * s], t5 = d[2 * s] - d[5 * s], t3 = d[3 * s] + d[4 * s], t4 = d[3 * s] - d[4 * s];
    const float a0 = t0 + t3, a3 = t0 - t3, a1 = t1 + t2, a2 = t1 - t2; d[0] = a0 + a1; d[4 * s] = a0 - a1;
    const float z1 = (a2 + a3) * 0.707106781f; d[2 * s] = a3 + z1; d[6 * s] = a3 - z1;
    const float b0 = t4 + t5, b1 = t5 + t6, b2 = t6 + t7, z5 = (b0 - b2) * 0.382683433f, z2 = 0.541196100f * b0 + z5, z4 = 1.306562965f * b2 + z5, z3 = b1 * 0.707106781f, z11 = t7 + z3, z13 = t7 - z3;
    d[5 * s] = z13 + z2; d[3 * s] = z13 - z2; d[s] = z11 + z4; d[7 * s] = z11 - z4;
}

struct Tables { uint8_t q[2][64]; float scale[2][64]; };
Tables tablesFor(int quality) {
    Tables t; quality = std::clamp(quality, 1, 100); const int s = quality < 50 ? 5000 / quality : 200 - quality * 2;
    static const float aan[8] = {1.0f, 1.387039845f, 1.306562965f, 1.175875602f, 1.0f, 0.785694958f, 0.541196100f, 0.275899379f};
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 64; ++i) { t.q[c][i] = uint8_t(std::clamp(((c ? kChroma : kLuma)[i] * s + 50) / 100, 1, 255)); t.scale[c][i] = 1.0f / (float(t.q[c][i]) * aan[i / 8] * aan[i % 8] * 8.0f); }
    return t;
}

void block(Bits& b, float* d, const float* scale, int& before, const Codes& dc, const Codes& ac) {
    for (int i = 0; i < 8; ++i) waves(d + i * 8, 1);
    for (int i = 0; i < 8; ++i) waves(d + i, 8);
    int q[64]; for (int i = 0; i < 64; ++i) { const float v = d[i] * scale[i]; q[i] = int(v + (v < 0 ? -0.5f : 0.5f)); }
    const auto length = [](int v) { int n = 0; for (v = std::abs(v); v; v >>= 1) ++n; return n; };
    const auto number = [&](int v, int n) { if (n) b.put(uint32_t(v < 0 ? v - 1 : v), n); };
    const int step = q[0] - before; before = q[0]; int n = length(step); b.put(dc.code[n], dc.size[n]); number(step, n);
    int last = 63; while (last > 0 && !q[kZig[last]]) --last;
    int zeros = 0;
    for (int i = 1; i <= last; ++i) {
        const int v = q[kZig[i]]; if (!v) { ++zeros; continue; }
        while (zeros > 15) { b.put(ac.code[0xF0], ac.size[0xF0]); zeros -= 16; }
        n = length(v); const int s = zeros << 4 | n; b.put(ac.code[s], ac.size[s]); number(v, n); zeros = 0;
    }
    if (last < 63) b.put(ac.code[0], ac.size[0]);
}

void u16(std::vector<uint8_t>& o, int v) { o.push_back(uint8_t(v >> 8)); o.push_back(uint8_t(v)); }

} // namespace

void encodeJpeg(const uint8_t* rgb, int w, int h, int quality, std::vector<uint8_t>& out) {
    static const Codes dc[2] = {codesFor(kDcBits[0], kDcVals), codesFor(kDcBits[1], kDcVals)}, ac[2] = {codesFor(kAcBits[0], kAcVals[0]), codesFor(kAcBits[1], kAcVals[1])};
    const Tables t = tablesFor(quality); const int across = (w + 15) / 16, down = (h + 15) / 16;
    out.clear(); u16(out, 0xFFD8);
    const uint8_t app[] = {0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0}; out.insert(out.end(), app, app + sizeof app);
    for (int c = 0; c < 2; ++c) { u16(out, 0xFFDB); u16(out, 67); out.push_back(uint8_t(c)); for (int i = 0; i < 64; ++i) out.push_back(t.q[c][kZig[i]]); }
    u16(out, 0xFFC0); u16(out, 17); out.push_back(8); u16(out, h); u16(out, w); const uint8_t parts[] = {3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1}; out.insert(out.end(), parts, parts + sizeof parts);
    for (int c = 0; c < 2; ++c) {
        u16(out, 0xFFC4); u16(out, 19 + 12); out.push_back(uint8_t(c)); out.insert(out.end(), kDcBits[c], kDcBits[c] + 16); out.insert(out.end(), kDcVals, kDcVals + 12);
        u16(out, 0xFFC4); u16(out, 19 + 162); out.push_back(uint8_t(0x10 | c)); out.insert(out.end(), kAcBits[c], kAcBits[c] + 16); out.insert(out.end(), kAcVals[c], kAcVals[c] + 162);
    }
    // Every row of blocks starts afresh, so each can be worked out on its own.
    u16(out, 0xFFDD); u16(out, 4); u16(out, across);
    u16(out, 0xFFDA); const uint8_t scan[] = {0, 12, 3, 1, 0x00, 2, 0x11, 3, 0x11, 0, 63, 0}; out.insert(out.end(), scan, scan + sizeof scan);
    std::vector<std::vector<uint8_t>> rows(size_t(down), std::vector<uint8_t>{});
    together(down, [&](int row) {
        std::vector<uint8_t>& o = rows[size_t(row)]; o.reserve(size_t(across) * 220); Bits b{o}; int before[3] = {};
        for (int col = 0; col < across; ++col) {
            float Y[4][64], U[64] = {}, V[64] = {};
            for (int y = 0; y < 16; ++y) {
                const int from = std::max(0, h - 1 - (row * 16 + y)); const uint8_t* line = rgb + size_t(from) * size_t(w) * 3;
                for (int x = 0; x < 16; ++x) {
                    const uint8_t* p = line + size_t(std::min(w - 1, col * 16 + x)) * 3; const float r = p[0], g = p[1], c = p[2];
                    Y[(y >> 3) * 2 + (x >> 3)][(y & 7) * 8 + (x & 7)] = 0.299f * r + 0.587f * g + 0.114f * c - 128.0f;
                    const int k = (y >> 1) * 8 + (x >> 1); U[k] += (-0.168736f * r - 0.331264f * g + 0.5f * c) * 0.25f; V[k] += (0.5f * r - 0.418688f * g - 0.081312f * c) * 0.25f;
                }
            }
            for (auto& y : Y) block(b, y, t.scale[0], before[0], dc[0], ac[0]);
            block(b, U, t.scale[1], before[1], dc[1], ac[1]); block(b, V, t.scale[1], before[2], dc[1], ac[1]);
        }
        b.end();
    });
    for (int row = 0; row < down; ++row) { out.insert(out.end(), rows[size_t(row)].begin(), rows[size_t(row)].end()); if (row + 1 < down) u16(out, 0xFFD0 | (row & 7)); }
    u16(out, 0xFFD9);
}

namespace {
constexpr uint32_t four(const char (&s)[5]) { return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 | uint32_t(uint8_t(s[3])) << 24; }
struct Little { std::vector<uint8_t> b; void u4(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (i * 8))); } void u2(uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); } };
std::FILE* openFile(const std::string& path, const char* how) {
#if defined(_WIN32)
    return _wfopen(std::filesystem::u8path(path).c_str(), std::wstring(how, how + std::strlen(how)).c_str());
#else
    return std::fopen(path.c_str(), how);
#endif
}
}

bool Movie::open(const std::string& path, int width, int height, int rate, int quality) {
    close(); file_ = openFile(path, "wb"); if (!file_) return false;
    broken_ = false; width_ = width; height_ = height; rate_ = std::max(1, rate); quality_ = quality; pictures_ = samples_ = written_ = most_ = 0; index_.clear(); last_.clear(); header(); return !broken_;
}

// Written once to hold the place, and again at the end with the real numbers.
void Movie::header() {
    Little h; const uint32_t indexSize = uint32_t(index_.size()) * 16u;
    h.u4(four("RIFF")); h.u4(written_ ? written_ + indexSize + 8 - 8 : 0); h.u4(four("AVI "));
    h.u4(four("LIST")); h.u4(4 + 64 + 12 + 64 + 48 + 12 + 64 + 26); h.u4(four("hdrl"));
    h.u4(four("avih")); h.u4(56); h.u4(uint32_t(1000000 / rate_)); h.u4(0); h.u4(0); h.u4(0x10); h.u4(pictures_); h.u4(0); h.u4(2); h.u4(most_); h.u4(uint32_t(width_)); h.u4(uint32_t(height_)); for (int i = 0; i < 4; ++i) h.u4(0);
    h.u4(four("LIST")); h.u4(4 + 64 + 48); h.u4(four("strl"));
    h.u4(four("strh")); h.u4(56); h.u4(four("vids")); h.u4(four("MJPG")); h.u4(0); h.u4(0); h.u4(0); h.u4(1); h.u4(uint32_t(rate_)); h.u4(0); h.u4(pictures_); h.u4(most_); h.u4(0xFFFFFFFFu); h.u4(0); h.u2(0); h.u2(0); h.u2(uint32_t(width_)); h.u2(uint32_t(height_));
    h.u4(four("strf")); h.u4(40); h.u4(40); h.u4(uint32_t(width_)); h.u4(uint32_t(height_)); h.u2(1); h.u2(24); h.u4(four("MJPG")); h.u4(uint32_t(width_ * height_ * 3)); for (int i = 0; i < 4; ++i) h.u4(0);
    h.u4(four("LIST")); h.u4(4 + 64 + 26); h.u4(four("strl"));
    h.u4(four("strh")); h.u4(56); h.u4(four("auds")); h.u4(0); h.u4(0); h.u4(0); h.u4(0); h.u4(4); h.u4(44100 * 4); h.u4(0); h.u4(samples_); h.u4(44100 * 4); h.u4(0xFFFFFFFFu); h.u4(4); h.u4(0); h.u4(0);
    h.u4(four("strf")); h.u4(18); h.u2(1); h.u2(2); h.u4(44100); h.u4(44100 * 4); h.u2(4); h.u2(16); h.u2(0);
    h.u4(four("LIST")); h.u4(written_ ? written_ - movie_ : 0); h.u4(four("movi"));
    if (std::fseek(file_, 0, SEEK_SET) != 0 || std::fwrite(h.b.data(), 1, h.b.size(), file_) != h.b.size()) broken_ = true;
    if (!written_) { written_ = uint32_t(h.b.size()); movie_ = written_ - 4; }
}

void Movie::chunk(uint32_t id, const void* data, size_t size) {
    if (!file_ || broken_) return;
    const uint32_t head[2] = {id, uint32_t(size)}; const uint8_t pad = 0;
    if (std::fwrite(head, 1, 8, file_) != 8 || std::fwrite(data, 1, size, file_) != size || ((size & 1) && std::fwrite(&pad, 1, 1, file_) != 1)) { broken_ = true; return; }
    index_.push_back({id, written_ - movie_, uint32_t(size)}); written_ += uint32_t(8 + size + (size & 1)); most_ = std::max(most_, uint32_t(size));
}

bool Movie::picture(const uint8_t* rgb) { if (!file_) return false; encodeJpeg(rgb, width_, height_, quality_, last_); return again(); }
bool Movie::again() { if (!file_ || last_.empty()) return false; chunk(four("00dc"), last_.data(), last_.size()); ++pictures_; return !broken_; }

void Movie::sound(const float* s, int frames) {
    if (!file_ || frames <= 0) return;
    std::vector<int16_t> o(size_t(frames) * 2); for (size_t i = 0; i < o.size(); ++i) o[i] = int16_t(std::lround(std::clamp(s[i], -1.0f, 1.0f) * 32767.0f));
    chunk(four("01wb"), o.data(), o.size() * 2); samples_ += uint32_t(frames);
}

bool Movie::close() {
    if (!file_) return true;
    std::vector<uint32_t> table; table.reserve(index_.size() * 4 + 2); table.push_back(four("idx1")); table.push_back(uint32_t(index_.size()) * 16u);
    for (const Entry& e : index_) { table.push_back(e.id); table.push_back(0x10); table.push_back(e.at); table.push_back(e.size); }
    if (std::fwrite(table.data(), 4, table.size(), file_) != table.size()) broken_ = true;
    header(); if (std::fclose(file_) != 0) broken_ = true; file_ = nullptr; return !broken_;
}

std::string toMp4(const std::string& avi) {
#if defined(_WIN32)
    const char* quiet = " > NUL 2>&1";
#else
    const char* quiet = " > /dev/null 2>&1";
#endif
    const auto run = [&](const std::string& c) {
#if defined(_WIN32)
        return std::system(("\"" + c + quiet + "\"").c_str());       // cmd takes off the outer pair
#else
        return std::system((c + quiet).c_str());
#endif
    };
    if (run("ffmpeg -version") != 0) return "";
    std::string to = avi; if (to.size() > 4 && to.compare(to.size() - 4, 4, ".avi") == 0) to.resize(to.size() - 4); to += ".mp4";
    const std::string c = "ffmpeg -nostdin -y -i \"" + avi + "\" -vf scale=out_color_matrix=bt709:out_range=tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 -c:v libx264 -crf 18 -preset medium -pix_fmt yuv420p -c:a aac -b:a 192k -movflags +faststart \"" + to + "\"";
    std::error_code ec; if (run(c) != 0 || !std::filesystem::exists(std::filesystem::u8path(to), ec)) return ""; return to;
}

} // namespace cityscape
