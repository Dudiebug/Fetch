// foe_windup (0.7.4, off unless set): read the foe's wind-up before its blade moves, as a fighter does. Recordings from Fetch
// 0.7.1 on keep, at each row, where the foe's upper arms and hands were in the player's view (Seen v2, hsm_clone_seen.h). Each
// such row gets the foe's wind-up as one of a few kinds (WindupOf): a hand raised over its shoulder, drawn back behind it, or
// thrust out towards the player, else neutral. At a look the clone reads its own foe's the same way, and rows of another kind
// cost 1 + foe_windup times as much, so it answers a raised arm with what the player did against one. A row or a foe whose arms
// are not known costs as before; a recording from before 0.7.1 has none, and nothing changes.
// The thresholds are chosen from the body's proportions, not measured on recordings: it is off by default until blind_ab says.
// Pure logic. Unit-tested in test_hsm_clone_windup.cpp.
#pragma once
#include "hsm_clone_seen.h"
#include <array>
#include <cstdint>
#include <vector>

namespace hsm::clone {

constexpr int kSortWindup = 5;          // its Mind::sorts slot
enum class Windup : uint8_t { Unknown, Neutral, Raised, Drawn, Out };
constexpr int kWindups = 5;
constexpr float kRaisedM = .15f;        // a hand this far over its upper arm: raised
constexpr float kDrawnM = .15f;         // this far further from the player than its upper arm: drawn back
constexpr float kOutM = .35f;           // this far nearer the player: thrust out

using Arms = std::array<std::array<float, 3>, 4>;   // upperarm_l, hand_l, upperarm_r, hand_r: ahead, right, up (RowSeen::foeArms)

// The foe's wind-up from where its arms are: the most telling of its two hands (raised, then drawn, then out).
inline Windup WindupOf(const Arms& a) {
    Windup best = Windup::Neutral;
    for (int h = 0; h < 2; ++h) {
        const auto& sh = a[size_t(h * 2)];
        const auto& hand = a[size_t(h * 2 + 1)];
        for (float v : {sh[0], sh[1], sh[2], hand[0], hand[1], hand[2]}) if (!std::isfinite(v)) return Windup::Unknown;
        const float ahead = hand[0] - sh[0], up = hand[2] - sh[2];
        const Windup w = up > kRaisedM ? Windup::Raised : ahead > kDrawnM ? Windup::Drawn : ahead < -kOutM ? Windup::Out : Windup::Neutral;
        if (w != Windup::Neutral && (best == Windup::Neutral || uint8_t(w) < uint8_t(best))) best = w;
    }
    return best;
}
inline Windup WindupOf(const RowSeen& s) { return s.known && s.v2 && s.armsKnown ? WindupOf(s.foeArms) : Windup::Unknown; }
inline const char* WindupName(Windup w) {
    static const char* const n[kWindups] = {"unknown", "neutral", "raised", "drawn back", "thrust out"};
    return n[size_t(w) < size_t(kWindups) ? size_t(w) : 0];
}

// Each row's kind, and what each kind costs at a look.
class WindupRows {
public:
    WindupRows() = default;
    template <class DbT> explicit WindupRows(const DbT& db) {
        of_.assign(db.rows(), uint8_t(Windup::Unknown));
        for (uint32_t r = 0; r < db.rows(); ++r) { of_[r] = uint8_t(WindupOf(db.Seen(r))); known_ += of_[r] != uint8_t(Windup::Unknown); }
        if (!known_) of_.clear();
    }
    bool on() const { return !of_.empty(); }
    uint32_t known() const { return known_; }
    const uint8_t* of() const { return of_.empty() ? nullptr : of_.data(); }
    // The foe's kind now; weight: foe_windup. Rows of another known kind cost 1 + weight; unknown rows, and an unknown foe, 1.
    static void Table(Windup foe, float weight, float* out) {
        for (int k = 0; k < kWindups; ++k) out[k] = 1.f;
        if (foe != Windup::Unknown && weight > 0)
            for (int k = 1; k < kWindups; ++k) if (k != int(foe)) out[k] = 1.f + weight;
    }
private:
    std::vector<uint8_t> of_;
    uint32_t known_ = 0;
};

}  // namespace hsm::clone
