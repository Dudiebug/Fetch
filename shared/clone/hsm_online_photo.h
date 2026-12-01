// The online database's fighter photo, from the game's own screenshot (HighResShot writes a PNG under Saved/Screenshots):
// read the PNG (8-bit RGB or RGBA, not interlaced, every filter), cut the middle of it to 3:4 and shrink it to 300x400 by
// averaging, then write it again with util::RgbaToPng. Pure: any thread.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "hsm_clone_pack.h"
#include "util/hsm_png.h"

namespace hsm::clone::online {

constexpr uint32_t kPhotoW = 300, kPhotoH = 400;
constexpr uint32_t kShotMaxSide = 16384;
constexpr size_t kShotMaxPixels = size_t(8192) * 8192;

// RGBA, top row first. False: not a PNG this reads, damaged, or too big.
inline bool PngToRgba(const uint8_t* d, size_t n, uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (!d || n < 8 + 25 || !std::equal(sig, sig + 8, d)) return false;
    auto be = [](const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
    size_t at = 8;
    uint32_t depth = 0, color = 0, interlace = 0;
    bool head = false;
    std::vector<uint8_t> z;
    while (at + 12 <= n) {
        const uint32_t len = be(d + at);
        if (len > n - at - 12) return false;
        const uint8_t* type = d + at + 4;
        const uint8_t* body = d + at + 8;
        if (std::equal(type, type + 4, "IHDR")) {
            if (len < 13) return false;
            w = be(body); h = be(body + 4); depth = body[8]; color = body[9]; interlace = body[12];
            head = true;
        } else if (std::equal(type, type + 4, "IDAT")) {
            z.insert(z.end(), body, body + len);
        } else if (std::equal(type, type + 4, "IEND")) {
            break;
        }
        at += size_t(len) + 12;
    }
    if (!head || depth != 8 || (color != 2 && color != 6) || interlace != 0 || !w || !h || w > kShotMaxSide || h > kShotMaxSide ||
        size_t(w) * h > kShotMaxPixels || z.size() < 6)
        return false;
    const size_t px = color == 6 ? 4 : 3, stride = size_t(w) * px;
    std::vector<uint8_t> raw;
    if ((z[0] & 0x0F) != 8 || (uint32_t(z[0]) << 8 | z[1]) % 31 != 0 || (z[1] & 0x20)) return false;   // zlib, deflate, no dictionary
    if (!Inflate(z.data() + 2, z.size() - 2, (stride + 1) * h, raw) || raw.size() != (stride + 1) * h) return false;
    std::vector<uint8_t> prev(stride, 0), cur(stride);
    rgba.assign(size_t(w) * h * 4, 255);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* row = raw.data() + y * (stride + 1);
        const uint8_t f = row[0];
        if (f > 4) return false;
        for (size_t i = 0; i < stride; ++i) {
            const int a = i >= px ? cur[i - px] : 0, b = prev[i], c = i >= px ? prev[i - px] : 0;
            int v = row[1 + i];
            switch (f) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                    break;
                }
                default: break;
            }
            cur[i] = uint8_t(v);
        }
        uint8_t* out = rgba.data() + size_t(y) * w * 4;
        for (uint32_t x = 0; x < w; ++x)
            for (size_t k = 0; k < px; ++k) out[x * 4 + k] = cur[x * px + k];
        prev.swap(cur);
    }
    return true;
}

// The middle of the picture at 3:4, shrunk (each output pixel the average of the source pixels under it) or stretched to
// kPhotoW x kPhotoH.
inline std::vector<uint8_t> FitPhoto(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
    if (!w || !h || rgba.size() != size_t(w) * h * 4) return {};
    uint32_t cw = w, ch = h;
    if (uint64_t(w) * kPhotoH > uint64_t(h) * kPhotoW) cw = std::max<uint32_t>(1, uint32_t(uint64_t(h) * kPhotoW / kPhotoH));
    else ch = std::max<uint32_t>(1, uint32_t(uint64_t(w) * kPhotoH / kPhotoW));
    const uint32_t x0 = (w - cw) / 2, y0 = (h - ch) / 2;
    std::vector<uint8_t> out(size_t(kPhotoW) * kPhotoH * 4);
    for (uint32_t oy = 0; oy < kPhotoH; ++oy) {
        const uint32_t ya = y0 + uint32_t(uint64_t(oy) * ch / kPhotoH);
        const uint32_t yb = std::max(ya + 1, y0 + uint32_t(uint64_t(oy + 1) * ch / kPhotoH));
        for (uint32_t ox = 0; ox < kPhotoW; ++ox) {
            const uint32_t xa = x0 + uint32_t(uint64_t(ox) * cw / kPhotoW);
            const uint32_t xb = std::max(xa + 1, x0 + uint32_t(uint64_t(ox + 1) * cw / kPhotoW));
            uint64_t sum[4] = {};
            for (uint32_t y = ya; y < yb; ++y)
                for (uint32_t x = xa; x < xb; ++x)
                    for (int k = 0; k < 4; ++k) sum[k] += rgba[(size_t(y) * w + x) * 4 + size_t(k)];
            const uint64_t cnt = uint64_t(yb - ya) * (xb - xa);
            for (int k = 0; k < 4; ++k) out[(size_t(oy) * kPhotoW + ox) * 4 + size_t(k)] = uint8_t(sum[k] / cnt);
        }
    }
    return out;
}

// A screenshot file's bytes to the photo's PNG; empty when it cannot be read.
inline std::string ShotToPhoto(const std::string& file) {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!PngToRgba(reinterpret_cast<const uint8_t*>(file.data()), file.size(), w, h, rgba)) return {};
    const std::vector<uint8_t> fit = FitPhoto(rgba, w, h);
    return fit.empty() ? std::string() : util::RgbaToPng(fit.data(), fit.size(), kPhotoW, kPhotoH);
}

}  // namespace hsm::clone::online
