// Packing recordings (docs/CLONE.md, "Packed recordings"), two ways. From Fetch 0.4.0 on a .hsmclone itself is packed as it is
// written, in Packed blocks (below, "Packed blocks"); a reader expands them first and loads what it gives. Before that:
// .hsmpack: a recording packed to about a third of its size, to keep or send. It is a file
// of its own beside the .hsmclone, which stays as it was: every Fetch reads the .hsmclone, as before; a Fetch from this one on
// also reads a .hsmpack where there is no .hsmclone (Unpack, in memory), and tools/hsmpack.py turns one back into a .hsmclone for
// an older Fetch. The pack is the .hsmclone's bytes exactly, so what it loads is what the .hsmclone loads.
//
// Layout, little-endian: "HSMPACK1" (8 bytes), u32 method (1: one raw RFC 1951 deflate stream), u32 the CRC-32 of the unpacked
// bytes, u64 how many there are, then the stream. Pack writes fixed-Huffman deflate (util::Deflate); Unpack reads any deflate
// (stored, fixed and dynamic blocks), so a pack made by Python's zlib loads too. Untrusted input: Unpack never writes past the
// size the header gives (at most kMaxFile), stops at the end of the input, and refuses a pack whose bytes do not come to that
// size and CRC; a refused pack loads nothing. Pure logic. Unit-tested in test_hsm_clone_pack.cpp.
#pragma once
#include "hsm_clone.h"
#include "util/hsm_gzip.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr char kPackMagic[8] = {'H', 'S', 'M', 'P', 'A', 'C', 'K', '1'};
constexpr uint32_t kPackDeflate = 1;
constexpr size_t kPackHeader = 24;

namespace pack_detail {

// Reads bits LSB first; past the end of the input it fails rather than reading on.
class BitIn {
public:
    BitIn(const uint8_t* d, size_t n) : d_(d), n_(n) {}
    bool Bits(int count, uint32_t& v) {
        while (have_ < count) {
            if (at_ >= n_) return false;
            acc_ |= uint64_t(d_[at_++]) << have_;
            have_ += 8;
        }
        v = uint32_t(acc_ & ((uint64_t(1) << count) - 1));
        acc_ >>= count; have_ -= count;
        return true;
    }
    void ToByte() { const int drop = have_ % 8; acc_ >>= drop; have_ -= drop; }
    // After ToByte: the next byte, taking the ones already read into the bit buffer first.
    bool Byte(uint8_t& b) { uint32_t v; if (!Bits(8, v)) return false; b = uint8_t(v); return true; }
private:
    const uint8_t* d_;
    size_t n_, at_ = 0;
    uint64_t acc_ = 0;
    int have_ = 0;
};

// A canonical Huffman code as RFC 1951 3.2.2 builds it: how many codes of each length, and the symbols in code order.
struct Huffman {
    uint16_t count[16]{};
    uint16_t symbol[320]{};
    // false: over-subscribed, or incomplete when more than one code is used (a code of one symbol may be incomplete).
    bool Build(const uint8_t* lengths, int n) {
        std::memset(count, 0, sizeof count);
        for (int s = 0; s < n; ++s) ++count[lengths[s]];
        if (count[0] == n) return true;   // no codes: decoding any symbol then fails
        int left = 1;
        for (int len = 1; len < 16; ++len) { left <<= 1; left -= count[len]; if (left < 0) return false; }
        uint16_t offs[16]{};
        for (int len = 1; len < 15; ++len) offs[len + 1] = uint16_t(offs[len] + count[len]);
        for (int s = 0; s < n; ++s) if (lengths[s]) symbol[offs[lengths[s]]++] = uint16_t(s);
        return left == 0 || n - count[0] == 1;
    }
    bool Decode(BitIn& in, int& sym) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            uint32_t bit;
            if (!in.Bits(1, bit)) return false;
            code |= int(bit);
            const int c = count[len];
            if (code - c < first) { sym = symbol[index + (code - first)]; return true; }
            index += c; first += c; first <<= 1; code <<= 1;
        }
        return false;
    }
};

inline bool Codes(BitIn& in, std::vector<uint8_t>& out, size_t limit, const Huffman& lit, const Huffman& dist) {
    using namespace util::gzip_detail;
    for (;;) {
        int sym;
        if (!lit.Decode(in, sym)) return false;
        if (sym < 256) { if (out.size() >= limit) return false; out.push_back(uint8_t(sym)); continue; }
        if (sym == 256) return true;
        sym -= 257;
        if (sym >= 29) return false;
        uint32_t extra = 0;
        if (kLenExtra[sym] && !in.Bits(kLenExtra[sym], extra)) return false;
        const size_t len = kLenBase[sym] + extra;
        int ds;
        if (!dist.Decode(in, ds) || ds >= 30) return false;
        extra = 0;
        if (kDistExtra[ds] && !in.Bits(kDistExtra[ds], extra)) return false;
        const size_t back = kDistBase[ds] + extra;
        if (back > out.size() || len > limit - out.size()) return false;
        const size_t from = out.size() - back;
        for (size_t k = 0; k < len; ++k) out.push_back(out[from + k]);
    }
}

}  // namespace pack_detail

// Inflates a raw deflate stream into out, which may grow to limit bytes and no further. false: not deflate, cut short, or more
// than limit.
inline bool Inflate(const uint8_t* d, size_t n, size_t limit, std::vector<uint8_t>& out) {
    using namespace pack_detail;
    out.clear();
    BitIn in(d, n);
    for (bool last = false; !last;) {
        uint32_t v;
        if (!in.Bits(1, v)) return false;
        last = v != 0;
        if (!in.Bits(2, v)) return false;
        if (v == 0) {   // stored
            in.ToByte();
            uint8_t b[4];
            for (uint8_t& x : b) if (!in.Byte(x)) return false;
            const uint32_t len = uint32_t(b[0]) | uint32_t(b[1]) << 8, nlen = uint32_t(b[2]) | uint32_t(b[3]) << 8;
            if (len != (~nlen & 0xFFFFu) || len > limit - out.size()) return false;
            for (uint32_t k = 0; k < len; ++k) { uint8_t x; if (!in.Byte(x)) return false; out.push_back(x); }
        } else if (v == 1) {   // fixed Huffman
            static const std::pair<Huffman, Huffman> fixed = [] {
                uint8_t l[288];
                for (int s = 0; s < 288; ++s) l[s] = s < 144 ? 8 : s < 256 ? 9 : s < 280 ? 7 : 8;
                std::pair<Huffman, Huffman> h;
                h.first.Build(l, 288);
                for (int s = 0; s < 30; ++s) l[s] = 5;
                h.second.Build(l, 30);
                return h;
            }();
            if (!Codes(in, out, limit, fixed.first, fixed.second)) return false;
        } else if (v == 2) {   // dynamic Huffman
            uint32_t hlit, hdist, hclen;
            if (!in.Bits(5, hlit) || !in.Bits(5, hdist) || !in.Bits(4, hclen)) return false;
            hlit += 257; hdist += 1; hclen += 4;
            if (hlit > 286 || hdist > 30) return false;
            static constexpr uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            uint8_t cl[19]{};
            for (uint32_t k = 0; k < hclen; ++k) { uint32_t x; if (!in.Bits(3, x)) return false; cl[order[k]] = uint8_t(x); }
            Huffman lens;
            if (!lens.Build(cl, 19)) return false;
            uint8_t l[320]{};
            for (uint32_t k = 0; k < hlit + hdist;) {
                int sym;
                if (!lens.Decode(in, sym)) return false;
                if (sym < 16) { l[k++] = uint8_t(sym); continue; }
                uint32_t rep, x;
                uint8_t val = 0;
                if (sym == 16) { if (k == 0 || !in.Bits(2, x)) return false; val = l[k - 1]; rep = 3 + x; }
                else if (sym == 17) { if (!in.Bits(3, x)) return false; rep = 3 + x; }
                else { if (!in.Bits(7, x)) return false; rep = 11 + x; }
                if (k + rep > hlit + hdist) return false;
                while (rep--) l[k++] = val;
            }
            if (l[256] == 0) return false;   // no end of block
            Huffman lit, dist;
            if (!lit.Build(l, int(hlit)) || !dist.Build(l + hlit, int(hdist))) return false;
            if (!Codes(in, out, limit, lit, dist)) return false;
        } else return false;
    }
    return true;
}

inline bool IsPack(const uint8_t* d, size_t n) { return n >= kPackHeader && std::memcmp(d, kPackMagic, 8) == 0; }

// A .hsmclone's bytes, packed.
inline std::vector<uint8_t> Pack(const uint8_t* d, size_t n) {
    std::vector<uint8_t> o(kPackMagic, kPackMagic + 8);
    PutU32(o, kPackDeflate);
    PutU32(o, util::Crc32(d, n));
    PutU32(o, uint32_t(uint64_t(n))); PutU32(o, uint32_t(uint64_t(n) >> 32));
    const std::string z = util::Deflate(d, n);
    o.insert(o.end(), z.begin(), z.end());
    return o;
}

// The .hsmclone a pack holds, into out. why: what is wrong with it, for Fetch.log.
inline bool Unpack(const uint8_t* d, size_t n, std::vector<uint8_t>& out, std::string* why = nullptr, size_t maxSize = kMaxFile) {
    auto no = [&](const char* w) { if (why) *why = w; out.clear(); return false; };
    if (!IsPack(d, n)) return no("not a .hsmpack");
    auto u32 = [&](size_t at) { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(d[at + size_t(i)]) << (8 * i); return v; };
    if (u32(8) != kPackDeflate) return no("packed in a way this Fetch does not know");
    const uint32_t crc = u32(12);
    const uint64_t size = uint64_t(u32(16)) | uint64_t(u32(20)) << 32;
    if (size > maxSize) return no("too big");
    out.reserve(std::min<size_t>(size_t(size), (n - kPackHeader) * 1032 + 1));   // deflate expands 1032 times at most: a lie is not believed
    if (!Inflate(d + kPackHeader, n - kPackHeader, size_t(size), out)) return no("damaged");
    if (out.size() != size || util::Crc32(out.data(), out.size()) != crc) return no("damaged");
    return true;
}

// pack=1, before packing a recording over the .hsmpack already there: only when that pack holds this recording as it was, or
// a start of it (a recording only grows). A pack that holds more, or other play (its .hsmclone was removed and recording made a
// new one), or that this Fetch cannot read, may be the only copy there is: it is kept.
inline bool PackMayReplace(const uint8_t* old, size_t n, const uint8_t* raw, size_t rawSize) {
    std::vector<uint8_t> had;
    if (!Unpack(old, n, had, nullptr, rawSize)) return false;
    return had.size() <= rawSize && std::equal(had.begin(), had.end(), raw);
}

// ---- Packed blocks (Fetch 0.4.0 on) -----------------------------------------------------------------------------------------------
// A recording is packed as it is written: what a recorder writes at a time (about 15 s of play, StyleRecorder::Flush) goes in as one
// Block::Packed, and an older recording is packed the same way, in runs of up to 1 MB, when the player picks the menu's Pack old
// recordings (PackRecording). Its payload, little-endian: u32 method (1: one raw
// RFC 1951 deflate stream), u32 the CRC-32 of the run, u32 the run's length, then the stream. The run is whole blocks of the other
// kinds, never a Packed block. So a file still only grows on the end, a crash still loses its last block alone, a Name or a Kit can
// still go on the end as it is, and expanding every Packed block where it stands (ExpandRecording) gives exactly the file a Fetch
// before 0.4.0 would have written: what is loaded is the same. An older Fetch skips the kind, as it skips any it does not know, so
// it sees only what is not packed, and refuses a file with no play left that way: the one exception to "every version reads every
// file" (AGENTS.md), taken on the owner's word for 0.4.0. tools/hsmpack.py unblock writes the expanded file for an older Fetch.
#define HSM_CLONE_PACKED_BLOCKS 1
constexpr uint32_t kRunDeflate = 1;
constexpr size_t kRunHeader = 12;
constexpr size_t kPackRun = size_t(1) << 20;   // packing a file whole (converting, merging): the most one Packed block holds

namespace pack_detail {
inline uint32_t U32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
// The block at p, read as Db::Load reads one: its whole size, or 0 when it is cut short, too long, or its CRC is wrong.
inline size_t WholeBlock(const uint8_t* d, size_t n, size_t p) {
    if (n < p || n - p < 9) return 0;
    const uint32_t len = U32(d + p + 1);
    if (len > kMaxBlock || n - p - 9 < len || U32(d + p + 5 + len) != util::Crc32(d + p + 5, len)) return 0;
    return size_t(len) + 9;
}
// A run is whole blocks to its last byte, none of them Packed.
inline bool WholeRun(const uint8_t* d, size_t n) {
    for (size_t p = 0; p < n;) {
        const size_t b = WholeBlock(d, n, p);
        if (!b || d[p] == uint8_t(Block::Packed)) return false;
        p += b;
    }
    return true;
}
// Validate one stored block before extending a recording. Count packed play at its expanded size.
inline bool AppendSize(const uint8_t* data, size_t n, size_t& total) {
    if (!n || WholeBlock(data, n, 0) != n || total > kMaxFile) return false;
    size_t add = n;
    if (*data == uint8_t(Block::Packed)) {
        const uint8_t* q = data + 5;
        if (n < 9 + kRunHeader || U32(q) != kRunDeflate) return false;
        add = U32(q + 8);
        std::vector<uint8_t> run;
        if (add > kMaxFile - total || !Inflate(q + kRunHeader, n - 9 - kRunHeader, add, run) ||
            run.size() != add || util::Crc32(run.data(), add) != U32(q + 4) || !WholeRun(run.data(), add)) return false;
    }
    if (add > kMaxFile - total) return false;
    total += add;
    return true;
}

inline bool FitsWrite(size_t used, size_t add) {
    return used <= kMaxWrite && add <= kMaxWrite - used;
}
}  // namespace pack_detail

// One Packed block for a run of whole blocks. The run as it is when packing would not make it smaller.
inline std::vector<uint8_t> PackRun(const uint8_t* run, size_t n) {
    if (!n) return {};
    const std::string z = util::Deflate(run, n);
    if (z.size() + kRunHeader + 9 >= n || z.size() + kRunHeader > kMaxBlock) return std::vector<uint8_t>(run, run + n);
    std::vector<uint8_t> p;
    p.reserve(z.size() + kRunHeader);
    PutU32(p, kRunDeflate); PutU32(p, util::Crc32(run, n)); PutU32(p, uint32_t(n));
    p.insert(p.end(), z.begin(), z.end());
    return EncodeBlock(Block::Packed, p.data(), p.size());
}

// Whether a recording has a Packed block (block headers only: cheap).
inline bool HasPackedBlocks(const uint8_t* d, size_t n) {
    if (!IsFileHeader(d, n)) return false;
    for (size_t p = FileHeader().size(); n - p >= 9;) {
        if (d[p] == uint8_t(Block::Packed)) return true;
        const uint32_t len = pack_detail::U32(d + p + 1);
        if (n - p - 9 < len) break;
        p += size_t(len) + 9;
    }
    return false;
}

// The recording with each Packed block replaced by the run it holds, into out. It is read as Db::Load reads: a bad or cut block,
// or a Packed block whose run is damaged, ends it, and what came before stands. Untrusted input: out never grows past maxSize.
// false: not a recording of this version, or too big to load.
inline bool ExpandRecording(const uint8_t* d, size_t n, std::vector<uint8_t>& out, std::string* why = nullptr, size_t maxSize = kMaxFile) {
    using namespace pack_detail;
    auto no = [&](const char* w) { if (why) *why = w; out.clear(); return false; };
    out.clear();
    if (!IsFileHeader(d, n)) return no("not a clone file of this version");
    const size_t h = FileHeader().size();
    out.assign(d, d + h);
    std::vector<uint8_t> run;
    for (size_t p = h;;) {
        const size_t b = WholeBlock(d, n, p);
        if (!b) break;
        if (d[p] != uint8_t(Block::Packed)) {
            if (b > maxSize - out.size()) return no("too big");
            out.insert(out.end(), d + p, d + p + b);
            p += b;
            continue;
        }
        const uint8_t* q = d + p + 5;
        const size_t len = b - 9;
        if (len < kRunHeader || U32(q) != kRunDeflate) break;   // packed in a way this Fetch does not know: read as a bad block
        const uint32_t crc = U32(q + 4), size = U32(q + 8);
        if (size > maxSize - out.size()) return no("too big");
        if (!Inflate(q + kRunHeader, len - kRunHeader, size, run) || run.size() != size || util::Crc32(run.data(), run.size()) != crc ||
            !WholeRun(run.data(), run.size()))
            break;
        out.insert(out.end(), run.begin(), run.end());
        p += b;
    }
    return true;
}

// For a host that has read a recording whole, before Db::Load: its Packed blocks expanded in place. One with none stays as it is.
inline bool ExpandInPlace(std::vector<uint8_t>& bytes, std::string* why = nullptr) {
    if (!HasPackedBlocks(bytes.data(), bytes.size())) return true;
    std::vector<uint8_t> out;
    if (!ExpandRecording(bytes.data(), bytes.size(), out, why)) return false;
    bytes.swap(out);
    return true;
}

// Whole blocks in, runs of up to kPackRun out, each as one Packed block. A Packed block, or one bigger than a run, goes as it is.
class RunPacker {
public:
    using Sink = std::function<bool(const uint8_t*, size_t)>;
    explicit RunPacker(Sink sink) : sink_(std::move(sink)) {}
    bool Add(const uint8_t* b, size_t n) {
        if (b[0] == uint8_t(Block::Packed) || n > kPackRun) return Flush() && sink_(b, n);
        if (run_.size() + n > kPackRun && !Flush()) return false;
        run_.insert(run_.end(), b, b + n);
        return true;
    }
    bool Flush() {
        if (run_.empty()) return true;
        const std::vector<uint8_t> p = PackRun(run_.data(), run_.size());
        run_.clear();
        return sink_(p.data(), p.size());
    }
private:
    Sink sink_;
    std::vector<uint8_t> run_;
};

// A whole recording packed (converting one made before 0.4.0): its header, then what Db::Load reads of it, to its first bad block,
// in runs. readEnd: where that is. Empty: not a recording of this version.
inline std::vector<uint8_t> PackRecording(const uint8_t* d, size_t n, size_t* readEnd = nullptr) {
    if (!IsFileHeader(d, n)) return {};
    const size_t h = FileHeader().size();
    std::vector<uint8_t> out(d, d + h);
    RunPacker runs([&out](const uint8_t* b, size_t k) { out.insert(out.end(), b, b + k); return true; });
    size_t p = h;
    for (size_t b; (b = pack_detail::WholeBlock(d, n, p)) != 0; p += b) runs.Add(d + p, b);
    runs.Flush();
    if (readEnd) *readEnd = p;
    return out;
}

// A recording packed as it streams through, in pieces of any size (a merge writes one so): the header as it is, then runs. What
// does not read as a block goes as it is. Finish at the end.
class PackStream {
public:
    explicit PackStream(RunPacker::Sink sink) : sink_(sink), runs_(std::move(sink)) {}
    bool Put(const uint8_t* d, size_t n) {
        if (raw_) return sink_(d, n);
        pend_.insert(pend_.end(), d, d + n);
        size_t p = 0;
        if (!head_) {
            const size_t h = FileHeader().size();
            if (pend_.size() < h) return true;
            if (!sink_(pend_.data(), h)) return false;
            head_ = true;
            p = h;
        }
        bool ok = true;
        while (ok && pend_.size() - p >= 9) {
            const uint32_t len = pack_detail::U32(pend_.data() + p + 1);
            if (len > kMaxBlock) { raw_ = true; break; }
            const size_t b = size_t(len) + 9;
            if (pend_.size() - p < b) break;
            ok = runs_.Add(pend_.data() + p, b);
            p += b;
        }
        pend_.erase(pend_.begin(), pend_.begin() + std::ptrdiff_t(p));
        if (ok && raw_) { ok = runs_.Flush() && (pend_.empty() || sink_(pend_.data(), pend_.size())); pend_.clear(); }
        return ok;
    }
    bool Finish() {
        const bool ok = runs_.Flush() && (pend_.empty() || sink_(pend_.data(), pend_.size()));
        pend_.clear();
        return ok;
    }
private:
    RunPacker::Sink sink_;
    RunPacker runs_;
    std::vector<uint8_t> pend_;
    bool head_ = false, raw_ = false;
};

}  // namespace hsm::clone
