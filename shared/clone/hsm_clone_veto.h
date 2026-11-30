// "That is not me" (notme_key=; docs/CLONE.md): the player watching their clone presses a key when it does something they would
// not, and the move it was playing is left out from then on. The recording is never changed: the moves left out are kept in
// a small text file beside it (Clones/<name>.notme), which the player can delete to take it all back. Each entry carries a
// fingerprint of its first row, so a list made for another recording of the same name (a new one, a merged one) drops out
// instead of leaving the wrong moves out. Pure logic; the client reads the key and the file. Unit-tested in
// test_hsm_clone_veto.cpp.
#pragma once
#include "hsm_clone.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr float kVetoMs = 1000.f;        // a move: the row picked and those after it for this long, within its stretch of play
constexpr float kVetoMostShare = .5f;    // no more than this share of what the clone plays can be left out
constexpr size_t kVetoMaxText = 1 << 20; // a file longer than this is not read
constexpr const char* kVetoHeader = "fetch-notme 1";

class Veto {
public:
    struct Entry { uint32_t row = 0, rows = 0, print = 0; };
    explicit Veto(const Db& db) : db_(db), off_(db.rows(), 0) {}
    // Leaves out the move that starts at `row`. Returns how many rows that newly leaves out: 0 when it was out already, when the
    // row is not one the clone plays, or when it would leave out more than kVetoMostShare of the play (full() says which).
    uint32_t Add(uint32_t row) {
        full_ = false;
        if (row >= db_.rows()) return 0;
        const Entry e{row, Span(row), Print(row)};
        uint32_t fresh = 0;
        for (uint32_t r = row; r < row + e.rows; ++r) fresh += !off_[r] && db_.LeftOut(r) == Out::Played ? 1 : 0;
        if (!fresh) return 0;
        if (float(out_ + fresh) > kVetoMostShare * float(db_.LeftOutCount(Out::Played))) { full_ = true; return 0; }
        Mark(e);
        entries_.push_back(e);
        return fresh;
    }
    bool full() const { return full_; }
    const uint8_t* data() const { return off_.data(); }   // a byte a row, 1: left out (Brain::SetVeto)
    bool out(uint32_t row) const { return row < off_.size() && off_[row] != 0; }
    uint32_t rows() const { return out_; }                // rows the clone would play that are left out
    size_t moves() const { return entries_.size(); }
    // The file: the header, then a line "row rows fingerprint" a move.
    std::string Text() const {
        std::string s = std::string(kVetoHeader) + "\n";
        char b[64];
        for (const Entry& e : entries_) { std::snprintf(b, sizeof b, "%u %u %08x\n", e.row, e.rows, e.print); s += b; }
        return s;
    }
    // Takes the moves of a file made for this recording, and returns how many; dropped() says how many lines were for another
    // recording or made no sense. Anything but a list of this version is left alone.
    uint32_t Read(const std::string& text) {
        dropped_ = 0;
        if (text.size() > kVetoMaxText) return 0;
        size_t at = text.find('\n');
        std::string head = text.substr(0, at);
        if (!head.empty() && head.back() == '\r') head.pop_back();
        if (at == std::string::npos || head != kVetoHeader) return 0;
        uint32_t took = 0;
        for (++at; at < text.size();) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.empty() || line == "\r") continue;
            unsigned row = 0, rows = 0, print = 0;
            if (std::sscanf(line.c_str(), "%u %u %x", &row, &rows, &print) != 3 || row >= db_.rows() || rows == 0 || rows != Span(row) || print != Print(row)) { ++dropped_; continue; }
            const Entry e{row, rows, print};
            Mark(e);
            entries_.push_back(e);
            ++took;
        }
        return took;
    }
    uint32_t dropped() const { return dropped_; }
private:
    // The rows of the move that starts at `row`.
    uint32_t Span(uint32_t row) const {
        float ms = 0;
        uint32_t r = row;
        for (; r < db_.rows() && ms < kVetoMs; ++r) {
            const uint32_t to = r + 1 < db_.rows() ? db_.start(r + 1) : db_.samples();
            bool ended = false;
            for (uint32_t s = db_.start(r); s < to; ++s) { ms += db_.sample(s).dtMs; ended = ended || db_.sample(s).end; }
            if (ended) { ++r; break; }
        }
        return r - row;
    }
    // FNV-1a of what the row's match looks at.
    uint32_t Print(uint32_t row) const {
        uint32_t h = 2166136261u;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(db_.row(row));
        for (size_t i = 0; i < 42 * sizeof(float); ++i) { h ^= p[i]; h *= 16777619u; }
        return h;
    }
    void Mark(const Entry& e) {
        for (uint32_t r = e.row; r < e.row + e.rows && r < db_.rows(); ++r) {
            if (!off_[r] && db_.LeftOut(r) == Out::Played) ++out_;
            off_[r] = 1;
        }
    }
    const Db& db_;
    std::vector<uint8_t> off_;
    std::vector<Entry> entries_;
    uint32_t out_ = 0, dropped_ = 0;
    bool full_ = false;
};

}  // namespace hsm::clone
