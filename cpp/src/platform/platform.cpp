#include "platform/platform.h"
#include "platform/gl.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>

namespace cityscape {
namespace {

uint32_t crc32Of(const uint8_t* data, size_t len, uint32_t crc = 0xFFFFFFFFu) {
    static uint32_t table[256];
    static bool built = false;
    if (!built) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        built = true;
    }
    for (size_t i = 0; i < len; ++i)
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

uint32_t adler32Of(const uint8_t* data, size_t len) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void push32be(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));  v.push_back(uint8_t(x));
}

void pushChunk(std::vector<uint8_t>& out, const char type[4],
               const uint8_t* data, size_t len) {
    push32be(out, uint32_t(len));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    if (len) out.insert(out.end(), data, data + len);
    const uint32_t crc = crc32Of(out.data() + start, out.size() - start) ^ 0xFFFFFFFFu;
    push32be(out, crc);
}

} // namespace

bool writePng(const std::string& path, const uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return false;

    // Raw PNG image data: one filter byte (0 = none) per scanline.
    const size_t stride = size_t(width) * 4;
    std::vector<uint8_t> raw;
    raw.reserve((stride + 1) * size_t(height));
    for (int y = 0; y < height; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgba + size_t(y) * stride, rgba + size_t(y) * stride + stride);
    }

    // zlib stream using stored (uncompressed) deflate blocks. Larger on disk
    // than a real compressor would manage, but every decoder reads it and it
    // keeps the engine free of a compression dependency.
    std::vector<uint8_t> z;
    z.reserve(raw.size() + raw.size() / 65535 * 5 + 16);
    z.push_back(0x78); z.push_back(0x01);           // CMF/FLG, no preset dict
    size_t offset = 0;
    while (offset < raw.size()) {
        const uint16_t blockLen =
            uint16_t(std::min<size_t>(65535, raw.size() - offset));
        const bool final = (offset + blockLen) >= raw.size();
        z.push_back(final ? 1 : 0);                 // BFINAL, BTYPE=00 stored
        z.push_back(uint8_t(blockLen & 0xFF));
        z.push_back(uint8_t(blockLen >> 8));
        z.push_back(uint8_t(~blockLen & 0xFF));
        z.push_back(uint8_t((~blockLen >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + offset, raw.begin() + offset + blockLen);
        offset += blockLen;
    }
    push32be(z, adler32Of(raw.data(), raw.size()));

    std::vector<uint8_t> png;
    const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), sig, sig + 8);

    uint8_t ihdr[13];
    ihdr[0] = uint8_t(width >> 24);  ihdr[1] = uint8_t(width >> 16);
    ihdr[2] = uint8_t(width >> 8);   ihdr[3] = uint8_t(width);
    ihdr[4] = uint8_t(height >> 24); ihdr[5] = uint8_t(height >> 16);
    ihdr[6] = uint8_t(height >> 8);  ihdr[7] = uint8_t(height);
    ihdr[8] = 8;    // bit depth
    ihdr[9] = 6;    // colour type: RGBA
    ihdr[10] = 0;   // deflate
    ihdr[11] = 0;   // adaptive filtering
    ihdr[12] = 0;   // no interlace
    pushChunk(png, "IHDR", ihdr, sizeof ihdr);
    pushChunk(png, "IDAT", z.data(), z.size());
    pushChunk(png, "IEND", nullptr, 0);

    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const size_t written = std::fwrite(png.data(), 1, png.size(), f);
    std::fclose(f);
    return written == png.size();
}

bool Platform::saveScreenshot(const std::string& path, int downsample) {
    int w = 0, h = 0;
    drawableSize(w, h);
    if (w <= 0 || h <= 0) return false;

    std::vector<uint8_t> pixels(size_t(w) * size_t(h) * 4);
    gl::PixelStorei(gl::PACK_ALIGNMENT, 1);
    gl::ReadPixels(0, 0, w, h, gl::RGBA, gl::UNSIGNED_BYTE, pixels.data());

    // GL hands back rows bottom-up; PNG wants them top-down.
    const size_t stride = size_t(w) * 4;
    std::vector<uint8_t> row(stride);
    for (int y = 0; y < h / 2; ++y) {
        uint8_t* top = pixels.data() + size_t(y) * stride;
        uint8_t* bot = pixels.data() + size_t(h - 1 - y) * stride;
        std::memcpy(row.data(), top, stride);
        std::memcpy(top, bot, stride);
        std::memcpy(bot, row.data(), stride);
    }
    if (downsample <= 1) return writePng(path, pixels.data(), w, h);

    // Box filter down by the supersampling factor. Rendering large and
    // shrinking is the cheapest anti-aliasing there is, and the stair-stepped
    // edges on every roofline are a large part of what makes a render look
    // amateur whatever the shading does.
    const int ow = w / downsample, oh = h / downsample;
    if (ow <= 0 || oh <= 0) return writePng(path, pixels.data(), w, h);

    std::vector<uint8_t> out(size_t(ow) * size_t(oh) * 4);
    const int n = downsample * downsample;
    for (int y = 0; y < oh; ++y) {
        for (int x = 0; x < ow; ++x) {
            int acc[4] = {0, 0, 0, 0};
            for (int sy = 0; sy < downsample; ++sy) {
                const uint8_t* src = pixels.data() +
                                     (size_t(y * downsample + sy) * size_t(w) +
                                      size_t(x * downsample)) * 4;
                for (int sx = 0; sx < downsample; ++sx)
                    for (int c = 0; c < 4; ++c) acc[c] += src[sx * 4 + c];
            }
            uint8_t* dst = out.data() + (size_t(y) * size_t(ow) + size_t(x)) * 4;
            for (int c = 0; c < 4; ++c) dst[c] = uint8_t(acc[c] / n);
        }
    }
    return writePng(path, out.data(), ow, oh);
}

} // namespace cityscape
