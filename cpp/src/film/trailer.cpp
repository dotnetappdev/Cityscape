#include "film/trailer.h"

#include "film/movie.h"
#include "render/stamps.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace cityscape::trailer {

namespace fs = std::filesystem;

namespace {

struct Shot { std::string name, hour, rest; float seconds = 0; };

// A title: how light each dot is and how solid, for a picture 1920 by 1080.
struct Words { int x = 0, y = 0, w = 0, h = 0; std::vector<uint8_t> light, solid; };

std::vector<uint8_t> whole(const fs::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()}; }

std::map<std::string, Words> readWords(const fs::path& p) {
    std::map<std::string, Words> all; const std::vector<uint8_t> d = whole(p); if (d.size() < 8 || std::memcmp(d.data(), "WORDS1", 6) != 0) return all;
    size_t at = 6; const auto u2 = [&] { if (at + 2 > d.size()) { at = d.size(); return 0; } const int v = d[at] | d[at + 1] << 8; at += 2; return v; };
    for (int n = u2(); n > 0 && at + 14 <= d.size(); --n) {
        const std::string name{char(d[at]), char(d[at + 1])}; at += 2; Words w; w.x = u2(); w.y = u2(); w.w = u2(); w.h = u2(); const size_t size = size_t(u2()) | size_t(u2()) << 16, end = std::min(d.size(), at + size), most = size_t(w.w) * size_t(w.h);
        for (; at + 3 <= end; at += 3) { w.light.insert(w.light.end(), d[at], d[at + 1]); w.solid.insert(w.solid.end(), d[at], d[at + 2]); }
        at = end; w.light.resize(most); w.solid.resize(most); all[name] = std::move(w);
    }
    return all;
}

// The music: a .wav in the usual four-bit form.
std::vector<float> readMusic(const fs::path& p) {
    static const int kSteps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static const int kNext[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    const std::vector<uint8_t> d = whole(p); std::vector<float> out; size_t block = 0;
    const auto u4 = [&](size_t a) { return size_t(d[a]) | size_t(d[a + 1]) << 8 | size_t(d[a + 2]) << 16 | size_t(d[a + 3]) << 24; };
    for (size_t at = 12; at + 8 <= d.size();) {
        const size_t size = u4(at + 4), from = at + 8, end = std::min(d.size(), from + size);
        if (!std::memcmp(&d[at], "fmt ", 4) && size >= 16) { if (d[from] != 0x11 || d[from + 2] != 2) return {}; block = size_t(d[from + 12]) | size_t(d[from + 13]) << 8; }
        if (!std::memcmp(&d[at], "data", 4) && block > 8) for (size_t b = from; b + 8 < end; b += block) {
            int value[2], index[2]; const size_t frames = 1 + (std::min(block, end - b) - 8) / 8 * 8, base = out.size(); out.resize(base + frames * 2);
            for (size_t c = 0; c < 2; ++c) { value[c] = int16_t(uint16_t(d[b + c * 4] | d[b + c * 4 + 1] << 8)); index[c] = std::min(88, int(d[b + c * 4 + 2])); out[base + c] = float(value[c]) / 32768.0f; }
            for (size_t g = 0; g < (frames - 1) / 8; ++g) for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 8; ++k) {
                const uint8_t byte = d[b + 8 + g * 8 + c * 4 + k / 2]; const int n = k & 1 ? byte >> 4 : byte & 15, step = kSteps[index[c]];
                int diff = step >> 3; if (n & 4) diff += step; if (n & 2) diff += step >> 1; if (n & 1) diff += step >> 2;
                value[c] = std::clamp(value[c] + (n & 8 ? -diff : diff), -32768, 32767); index[c] = std::clamp(index[c] + kNext[n & 7], 0, 88); out[base + (1 + g * 8 + k) * 2 + c] = float(value[c]) / 32768.0f;
            }
        }
        at = end + (size & 1);
    }
    return out;
}

int run(const std::string& command) {
#if defined(_WIN32)
    return std::system(("\"" + command + "\"").c_str());        // cmd takes off the outer pair
#else
    return std::system(command.c_str());
#endif
}

} // namespace

int film(const std::string& game, const std::string& folder, const std::string& to, int W, int H, int rate, const std::string& quality, int only) {
    std::vector<Shot> shots; std::ifstream list(fs::u8path(folder) / "shots.txt"); std::string line;
    while (std::getline(list, line)) { std::istringstream in(line); Shot s; if (!(in >> s.name >> s.seconds >> s.hour) || s.name[0] == '#') continue; std::getline(in, s.rest); while (!s.rest.empty() && (s.rest.back() == '\r' || s.rest.back() == ' ')) s.rest.pop_back(); shots.push_back(s); }
    if (shots.empty()) { std::fprintf(stderr, "trailer  : no shot list in %s\n", folder.c_str()); return 1; }
    const std::map<std::string, Words> words = readWords(fs::u8path(folder) / "words.bin"); const std::vector<float> music = readMusic(fs::u8path(folder) / "music.wav");
    if (words.empty() || music.empty()) std::fprintf(stderr, "trailer  : the %s missing, carrying on without\n", words.empty() ? "titles are" : "music is");
    if (only > 0 && size_t(only) < shots.size()) shots.resize(size_t(only));

    std::error_code ec; const fs::path out = fs::u8path(to), parts = out.parent_path() / "trailer-parts"; fs::create_directories(parts, ec);
    float longest = 0; for (const Shot& s : shots) longest = std::max(longest, s.seconds);
    const double needs = double(longest) * rate * W * H * 3.0 + 2.0e9; const auto room = fs::space(parts, ec);
    if (!ec && double(room.available) < needs) { std::fprintf(stderr, "trailer  : needs about %.0f GB free to work in, and there is %.0f\n", std::ceil(needs / 1e9), double(room.available) / 1e9); return 1; }

    std::printf("\n  Filming the trailer: %d shots, %d by %d, %d pictures a second.\n  A window opens and closes for each one. You can leave it to get on with it.\n\n", int(shots.size()), W, H, rate);
    double total = 0, done = 0; for (const Shot& s : shots) total += s.seconds;
    Movie movie; if (!movie.open(out.u8string(), W, H, rate, rate > 40 ? 86 : 90)) { std::fprintf(stderr, "trailer  : cannot write %s\n", out.u8string().c_str()); return 1; }
    // How loud each kind of shot is against the music.
    static const std::map<std::string, float> kLoud = {{"a1", 1.4f}, {"d1", 1.0f}, {"d2", 1.0f}, {"d3", 1.2f}, {"e1", 1.3f}, {"e2", 1.4f}, {"g1", 1.4f}, {"c4", 1.2f}, {"c5", 1.0f}, {"h1", 0.5f}};
    const auto began = std::chrono::steady_clock::now(); size_t heard = 0; const size_t dots = size_t(W) * size_t(H) * 3; std::vector<uint8_t> frame(dots), first; bool failed = false;
    for (size_t n = 0; n < shots.size() && !failed; ++n) {
        const Shot& s = shots[n]; const fs::path part = parts / s.name; const std::string p = part.u8string(); const int count = int(std::lround(s.seconds * float(rate)));
        std::printf("  Shot %2d of %d ...", int(n) + 1, int(shots.size())); std::fflush(stdout);
        std::ostringstream c; c << "\"" << game << "\" --town --seed 7 --warmup 12 --weather clear --ss 1 --no-vsync --width " << W << " --height " << H << " --time " << s.hour << " --layers 63 --sharpness 100 --quality " << quality << " --film \"" << p << "\" --film-seconds " << s.seconds << " --film-rate " << rate << s.rest << " > \"" << p << ".log\" 2>&1";
        run(c.str());
        const fs::path pictures = fs::u8path(p + ".rgb"), noises = fs::u8path(p + ".f32"); const auto size = fs::file_size(pictures, ec);
        if (ec || size < uintmax_t(dots) * uintmax_t(std::max(1, count - 1))) { std::printf(" it did not work. See %s.log\n", p.c_str()); failed = true; break; }

        // Sound: the game's own, levelled, under the music.
        const std::vector<uint8_t> raw = whole(noises); std::vector<float> fx(raw.size() / 4); if (!fx.empty()) std::memcpy(fx.data(), raw.data(), fx.size() * 4);
        const size_t until = size_t((done + double(s.seconds)) * 44100.0), here = until - heard; fx.resize(here * 2);
        double power = 0; for (float v : fx) power += double(v) * double(v); const float loud = float(std::sqrt(power / double(std::max<size_t>(1, fx.size()))));
        const auto known = kLoud.find(s.name); const float gain = std::min(4.0f, 0.07f / std::max(loud, 1e-4f)) * (known == kLoud.end() ? 0.7f : known->second), edge = 0.06f * 44100.0f;
        std::vector<float> mix(here * 2);
        for (size_t i = 0; i < here; ++i) {
            float e = std::min(1.0f, std::min(float(i), float(here - 1 - i)) / edge); if (s.name == "h1") e *= 1.0f - float(i) / float(here);
            for (size_t k = 0; k < 2; ++k) { const size_t m = (heard + i) * 2 + k; mix[i * 2 + k] = std::tanh(((m < music.size() ? music[m] : 0.0f) * 0.72f + fx[i * 2 + k] * gain * e) * 1.05f) * 0.93f; }
        }

        const auto told = words.find(s.name); const Words* w = told == words.end() ? nullptr : &told->second; const bool opens = s.name == "a1", ends = s.name == "h1"; const float in = opens ? 1.6f : ends ? 0.9f : 0.25f, away = ends ? 1e9f : s.seconds - 0.35f;
        std::ifstream f(pictures, std::ios::binary); size_t given = 0;
        // The first two pictures are of a town still settling into its places.
        const int skip = opens ? 0 : 2; first.resize(dots); f.seekg(std::streamoff(dots) * skip); f.read(reinterpret_cast<char*>(first.data()), std::streamsize(dots)); f.seekg(0);
        for (int i = 0; i < count; ++i) {
            const float t = float(i) / float(rate); f.read(reinterpret_cast<char*>(frame.data()), std::streamsize(dots)); if (i < skip) std::copy(first.begin(), first.end(), frame.begin());
            float bright = opens ? std::min(1.0f, t / 1.17f) : 1.0f; if (ends) bright = clampf((s.seconds - t) / 1.08f, 0.0f, 1.0f);
            const float dim = ends ? clampf((t - 0.7f) / 0.8f, 0.0f, 1.0f) : 0.0f, shown = w ? clampf((t - in) / 0.4f, 0.0f, 1.0f) * clampf((away - t) / 0.3f + 1.0f, 0.0f, 1.0f) : 0.0f;
            if (dim > 0.0f || bright < 1.0f || shown > 0.0f) together(48, [&](int part2) {
                const int from = H * part2 / 48, to2 = H * (part2 + 1) / 48; uint8_t look[256];
                for (int v = 0; v < 256; ++v) { const float x = float(v) / 255.0f, y = (x - 0.5f) * (1.0f - 0.32f * dim) + 0.5f - 0.10f * dim; look[v] = uint8_t(std::lround(clampf(y, 0.0f, 1.0f) * 255.0f)); }
                const float size2 = 1920.0f / float(W), size3 = 1080.0f / float(H);
                for (int y = from; y < to2; ++y) {
                    uint8_t* row = frame.data() + size_t(H - 1 - y) * size_t(W) * 3; if (dim > 0.0f) for (int x = 0; x < W * 3; ++x) row[x] = look[row[x]];
                    if (shown > 0.0f) {
                        const float wy = (float(y) + 0.5f) * size3 - 0.5f - float(w->y); if (wy > -1.0f && wy < float(w->h)) {
                            const int y0 = int(std::floor(wy)); const float v = wy - float(y0);
                            for (int x = std::max(0, int(float(w->x) / size2) - 1); x < std::min(W, int(float(w->x + w->w) / size2) + 2); ++x) {
                                const float wx = (float(x) + 0.5f) * size2 - 0.5f - float(w->x); const int x0 = int(std::floor(wx)); const float u = wx - float(x0); float a = 0, l = 0;
                                for (int k = 0; k < 4; ++k) { const int px = x0 + (k & 1), py = y0 + (k >> 1); if (px < 0 || py < 0 || px >= w->w || py >= w->h) continue; const size_t q = size_t(py) * size_t(w->w) + size_t(px); const float share = (k & 1 ? u : 1 - u) * (k >> 1 ? v : 1 - v) * float(w->solid[q]) / 255.0f; a += share; l += share * float(w->light[q]); }
                                if (a <= 0.0f) continue; for (int c2 = 0; c2 < 3; ++c2) row[x * 3 + c2] = uint8_t(clampf(float(row[x * 3 + c2]) * (1.0f - a * shown) + l * shown + 0.5f, 0.0f, 255.0f));
                            }
                        }
                    }
                    if (bright < 1.0f) for (int x = 0; x < W * 3; ++x) row[x] = uint8_t(float(row[x]) * bright);
                }
            });
            if (!movie.picture(frame.data())) { std::printf(" the disk may be full.\n"); failed = true; break; }
            const size_t so = here * size_t(i + 1) / size_t(count); movie.sound(mix.data() + given * 2, int(so - given)); given = so;
        }
        f.close(); fs::remove(pictures, ec); fs::remove(noises, ec); if (failed) break; fs::remove(fs::u8path(p + ".log"), ec);
        heard = until; done += double(s.seconds); const double spent = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), left = spent * (total - done) / std::max(0.1, done);
        std::printf(" done"); if (n + 1 < shots.size()) std::printf(", about %d minute%s to go", std::max(1, int(left / 60.0 + 0.5)), int(left / 60.0 + 0.5) > 1 ? "s" : ""); std::printf("\n");
    }
    const bool saved = movie.close(); fs::remove(parts, ec); if (failed || !saved) return 1;
    std::printf("\n  Saved %s\n", out.u8string().c_str());
    const std::string mp4 = toMp4(out.u8string());
    if (!mp4.empty()) { std::printf("  And a smaller one for sharing: %s\n", mp4.c_str()); }
    else std::printf("  For a smaller .mp4 as well, install ffmpeg and film it again.\n");
    return 0;
}

} // namespace cityscape::trailer
