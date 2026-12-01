// A small PNG writer for the online database's fighter photos: RGBA pixels (top row first) to an 8-bit RGB PNG, each
// row filtered with Sub (the difference from the pixel to its left, which turns smooth game shading into runs of
// small numbers), then zlib around hsm_gzip.h's fixed-Huffman deflate. Alpha is dropped: a photo is opaque. The
// engine's ImportBufferAsTexture2D reads it back, and the server checks it with Python's zlib. Pure: any thread.
#pragma once
#include "util/hsm_gzip.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace hsm::util {

inline constexpr uint32_t kPngMaxSide = 1024;

inline uint32_t Adler32(const uint8_t* d, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) { a = (a + d[i]) % 65521u; b = (b + a) % 65521u; }
    return (b << 16) | a;
}

// Empty when there are no pixels, a side exceeds kPngMaxSide, or `bytes` is not width * height * 4.
inline std::string RgbaToPng(const uint8_t* rgba, size_t bytes, uint32_t width, uint32_t height) {
    if (!rgba || !width || !height || width > kPngMaxSide || height > kPngMaxSide || bytes != size_t(width) * height * 4) return {};
    std::string raw;
    raw.reserve(size_t(height) * (size_t(width) * 3 + 1));
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(char(1));   // filter: Sub
        const uint8_t* row = rgba + size_t(y) * width * 4;
        for (uint32_t x = 0; x < width; ++x)
            for (int c = 0; c < 3; ++c) raw.push_back(char(uint8_t(row[x * 4 + c] - (x ? row[(x - 1) * 4 + c] : 0))));
    }
    const auto* r = reinterpret_cast<const uint8_t*>(raw.data());
    std::string z("\x78\x01", 2);
    z += Deflate(r, raw.size());
    const uint32_t adler = Adler32(r, raw.size());
    for (int k = 3; k >= 0; --k) z.push_back(char((adler >> (8 * k)) & 0xFF));

    std::string png("\x89PNG\r\n\x1a\n", 8);
    auto chunk = [&](const char* type, const std::string& data) {
        const uint32_t n = uint32_t(data.size());
        for (int k = 3; k >= 0; --k) png.push_back(char((n >> (8 * k)) & 0xFF));
        std::string body(type, 4);
        body += data;
        png += body;
        const uint32_t crc = Crc32(reinterpret_cast<const uint8_t*>(body.data()), body.size());
        for (int k = 3; k >= 0; --k) png.push_back(char((crc >> (8 * k)) & 0xFF));
    };
    std::string ihdr;
    for (uint32_t v : {width, height})
        for (int k = 3; k >= 0; --k) ihdr.push_back(char((v >> (8 * k)) & 0xFF));
    ihdr += std::string("\x08\x02\x00\x00\x00", 5);   // 8 bits, RGB, deflate, adaptive filtering, not interlaced
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", "");
    return png;
}

}  // namespace hsm::util
