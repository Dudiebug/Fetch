// Trimming a recording to a size, for sharing it online (the menu's Share, fetch.dudiebug.net takes 100 MB at most). Pure: the
// host reads the file and writes the copy it uploads; the recording in Clones/ is never changed.
//
// The recording is read as Db::Load reads it (Packed blocks expanded, to its first bad block), then cut into pieces:
//   a play: a Play block and the blocks after it (Events, More, Later, Input, Seen...) up to the next Play, Name or Kit;
//   everything else (what comes before the first Play, each Name and Kit, and what follows a Name before its next Play) is kept.
// The oldest plays are left out first, until the copy fits. Each piece is packed on its own (Packed blocks, as compress=1
// writes), so what a piece costs does not depend on what else is kept. The copy ends at its last whole block: nothing trails it.
#pragma once
#include "clone/hsm_clone.h"
#include "clone/hsm_clone_pack.h"
#include <cstdint>
#include <string>
#include <vector>

namespace hsm::clone {

struct TrimResult {
    bool ok = false;
    std::string why;           // not ok: why nothing was made
    uint32_t plays = 0;        // plays in the recording
    uint32_t dropped = 0;      // the oldest ones left out
    uint64_t bytes = 0;        // the copy's size
};

namespace trim_detail {
struct Piece {
    bool play = false;
    std::vector<uint8_t> packed;   // its blocks, packed
};
}  // namespace trim_detail

// d, n: the recording as it is on disk. A recording within `limit` already is given back as it is (dropped 0). Refuses one that
// is not a recording, has no play, or whose newest play alone (with what is always kept) is over `limit`.
inline TrimResult TrimToSize(const uint8_t* d, size_t n, uint64_t limit, std::vector<uint8_t>& out) {
    TrimResult r;
    out.clear();
    std::vector<uint8_t> x;
    std::string why;
    if (!ExpandRecording(d, n, x, &why)) { r.why = "It cannot be read: " + why; return r; }
    const size_t h = FileHeader().size();

    std::vector<trim_detail::Piece> pieces;
    std::vector<uint8_t> run;   // the piece being gathered, unpacked
    bool inPlay = false;
    auto close = [&] {
        if (run.empty()) return;
        trim_detail::Piece p;
        p.play = inPlay;
        RunPacker packer([&p](const uint8_t* b, size_t k) { p.packed.insert(p.packed.end(), b, b + k); return true; });
        for (size_t q = 0; q < run.size();) {
            const size_t b = pack_detail::WholeBlock(run.data(), run.size(), q);
            packer.Add(run.data() + q, b);
            q += b;
        }
        packer.Flush();
        pieces.push_back(std::move(p));
        run.clear();
    };
    size_t p = h;
    for (size_t b; (b = pack_detail::WholeBlock(x.data(), x.size(), p)) != 0; p += b) {
        const uint8_t kind = x[p];
        if (kind == uint8_t(Block::Play)) { close(); inPlay = true; ++r.plays; }
        else if (kind == uint8_t(Block::Name) || kind == uint8_t(Block::Kit)) { if (inPlay) { close(); inPlay = false; } }
        run.insert(run.end(), x.begin() + std::ptrdiff_t(p), x.begin() + std::ptrdiff_t(p + b));
    }
    close();
    if (!r.plays) { r.why = "There is no fighting in it"; return r; }

    // Fits as it is: every block whole to its end, and every Packed block expanded (ExpandRecording stops at a damaged one).
    size_t end = h, whole = h;
    for (size_t b; (b = pack_detail::WholeBlock(d, n, end)) != 0; end += b)
        whole += d[end] == uint8_t(Block::Packed) && b >= 9 + kRunHeader ? pack_detail::U32(d + end + 5 + 8) : b;
    if (n <= limit && end == n && whole == x.size()) {
        out.assign(d, d + n);
        r.ok = true; r.bytes = n;
        return r;
    }
    uint64_t total = h;
    for (const auto& pc : pieces) total += pc.packed.size();
    size_t drop = 0;   // pieces looked at, oldest first
    uint32_t left = r.plays;
    while (total > limit && left > 1) {
        while (!pieces[drop].play) ++drop;
        total -= pieces[drop].packed.size();
        pieces[drop].packed.clear();
        ++drop; --left; ++r.dropped;
    }
    if (total > limit) {
        r.why = "Even its newest fight alone is over the limit";
        r.dropped = 0;
        return r;
    }
    out.assign(x.begin(), x.begin() + std::ptrdiff_t(h));
    for (const auto& pc : pieces) out.insert(out.end(), pc.packed.begin(), pc.packed.end());
    r.ok = true;
    r.bytes = out.size();
    return r;
}

}  // namespace hsm::clone
