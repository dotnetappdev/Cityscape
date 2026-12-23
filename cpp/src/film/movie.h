// ---------------------------------------------------------------------------
//  Writes films: an .avi of JPEG pictures and plain sound, which any player
//  opens, with nothing to install. If ffmpeg happens to be on the computer it
//  is turned into a much smaller .mp4 as well.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace cityscape {

class Movie {
public:
    ~Movie() { close(); }
    // Sound is 44100 a second, in stereo. `quality` is 1 to 100.
    bool open(const std::string& path, int width, int height, int rate, int quality = 90);
    bool on() const { return file_ != nullptr; }
    // Red, green, blue; the bottom row first, as a graphics card hands it over.
    bool picture(const uint8_t* rgb);
    bool again();                               // the last picture once more
    void sound(const float* samples, int frames);
    bool close();                               // false if the disk filled up
    int  pictures() const { return int(pictures_); }
    double seconds() const { return double(pictures_) / std::max(1, rate_); }
    bool full() const { return written_ > 1900000000u; }     // as big as the format safely goes

private:
    struct Entry { uint32_t id, at, size; };
    void chunk(uint32_t id, const void* data, size_t size);
    void header();
    std::FILE* file_ = nullptr; bool broken_ = false;
    int width_ = 0, height_ = 0, rate_ = 30, quality_ = 90;
    uint32_t pictures_ = 0, samples_ = 0, written_ = 0, most_ = 0, movie_ = 0;
    std::vector<Entry> index_; std::vector<uint8_t> last_;
};

// One JPEG, worked out on every core.
void encodeJpeg(const uint8_t* rgbBottomUp, int width, int height, int quality, std::vector<uint8_t>& out);

// Where a .mp4 was made, or empty if there is no ffmpeg here.
std::string toMp4(const std::string& avi);

} // namespace cityscape
