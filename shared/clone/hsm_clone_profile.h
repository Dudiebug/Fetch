// What a recording says of how its player fights, beyond its moments one by one (docs/CLONE.md, "Style"): which body parts they
// hurt, and whether those were armoured; what they do with a foe on the ground; and what they do after what. The first two
// are said in the log as a clone loads, so a player can see whether the recording holds the habits they think it does. The
// third the clone can be held to (sequence=): a kind of move the player rarely made after the one just played costs a little
// more. Pure logic; hsm_clone_rework.h's Notes and Driver use it. Unit-tested in test_hsm_clone_profile.cpp.
#pragma once
#include "hsm_clone.h"
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

// What the player does in the tenth of a second after a row. A swing is the mouse moving as fast as the fastest quarter of
// their own mouse movement (Db::MidSwing): to the left, to the right, or more up and down than across (an overhead or a thrust).
enum class Move : uint8_t { SwingLeft, SwingRight, SwingAlong, Guard, Step, Still };
constexpr int kMoves = 6;
constexpr float kSeqMost = .25f;        // sequence 1: the least usual next move costs this much more
constexpr uint32_t kSeqMinCount = 30;   // a move followed by something else fewer times than this says too little: nothing is changed after it

inline const char* MoveName(Move m) {
    static const char* const n[kMoves] = {"a swing to the left", "a swing to the right", "an overhead or a thrust", "a guard", "a step", "nothing"};
    return size_t(m) < size_t(kMoves) ? n[size_t(m)] : "?";
}
inline const char* PartName(int part) {
    static const char* const n[kParts] = {"head", "chest", "belly", "right arm", "left arm", "right leg", "left leg"};
    return part >= 0 && part < kParts ? n[part] : "?";
}

inline Move MoveOf(const Db& db, uint32_t row) {
    const uint32_t from = db.start(row);
    if (from >= db.samples()) return Move::Still;
    const Sample& x = db.sample(from);
    if (db.MidSwing(from)) {
        float turn = 0, look = 0, held = 0;
        for (uint32_t i = from; i < db.samples() && held < kSwingMs; ++i) {
            const Sample& s = db.sample(i);
            turn += s.axes[kTurn]; look += s.axes[kLook]; held += s.dtMs;
            if (s.end) break;
        }
        return std::fabs(look) > std::fabs(turn) ? Move::SwingAlong : turn < 0 ? Move::SwingLeft : Move::SwingRight;
    }
    if (x.axes[kGuardR] > .5f || x.axes[kGuardL] > .5f) return Move::Guard;
    return (x.buttons >> kKeyBit & 15u) ? Move::Step : Move::Still;
}

struct Profile {
    std::vector<uint8_t> move;                      // a Move a row
    std::array<uint32_t, kMoves> count{};           // rows of each, of those the clone plays
    std::array<uint32_t, kMoves * kMoves> then{};   // then[a * kMoves + b]: times b came next after a, a and b different
    std::array<float, kParts> dealt{};              // of the damage the player did, the share to each of the foe's body parts
    float dealtTotal = 0;                           // that damage, 100 a whole body part
    float onArmour = -1;                            // of it where the foe's armour is known, the share on a part with armour on; -1: not known anywhere
    uint32_t downs = 0, struck = 0;                 // times a foe went down within kWalkOffM; of those, times the player hurt it before it was up
    Profile() = default;
    explicit Profile(const Db& db) {
        const uint32_t n = db.rows();
        move.assign(n, uint8_t(Move::Still));
        for (uint32_t r = 0; r < n; ++r) move[r] = uint8_t(MoveOf(db, r));
        // What follows what, inside a stretch of play, over the rows the clone plays.
        int was = -1;
        for (uint32_t r = 0; r < n; ++r) {
            if (db.LeftOut(r) != Out::Played) { was = -1; continue; }
            ++count[move[r]];
            if (was >= 0 && was != int(move[r])) ++then[size_t(was) * kMoves + move[r]];
            was = move[r];
            const uint32_t to = r + 1 < n ? db.start(r + 1) : db.samples();
            for (uint32_t s = db.start(r); s < to; ++s) if (db.sample(s).end) { was = -1; break; }
        }
        // Where the player's hits landed: the Damage events of the foe.
        auto rowOf = [&](uint32_t sample) {
            uint32_t lo = 0, hi = n;
            while (lo + 1 < hi) { const uint32_t m = (lo + hi) / 2; (db.start(m) <= sample ? lo : hi) = m; }
            return lo;
        };
        std::array<double, kParts> part{};
        double total = 0, known = 0, armoured = 0;
        std::vector<uint32_t> hits;   // the rows the foe was hurt in
        for (const FightEvent& e : db.events()) {
            if (e.kind != uint8_t(Ev::Damage) || e.who != kFoe || e.part >= kParts || !(e.a > 0) || n == 0) continue;
            const double a = std::min(e.a, 100.f);
            const uint32_t r = rowOf(e.sample);
            part[e.part] += a; total += a;
            hits.push_back(r);
            const float* f = db.row(r);
            if (f[kArmorKnown] > .5f) { known += a; if (f[kFoeArmor + e.part] > .5f) armoured += a; }
        }
        dealtTotal = float(total);
        for (int p = 0; p < kParts; ++p) dealt[size_t(p)] = total > 0 ? float(part[size_t(p)] / total) : 0.f;
        if (known > 0) onArmour = float(armoured / known);
        // A foe on the ground near: did the player hurt it before it was up (or the stretch ended)?
        size_t h = 0;
        for (uint32_t r = 0; r < n; ++r) {
            const float* f = db.row(r);
            const bool starts = FoeDown(f) && !MeDown(f) && FoeMetres(f) <= kWalkOffM && db.EventsKnown(db.start(r)) && (r == 0 || !FoeDown(db.row(r - 1)));
            if (!starts) continue;
            uint32_t q = r;
            for (; q < n && FoeDown(db.row(q)); ++q) {
                bool ended = false;
                const uint32_t to = q + 1 < n ? db.start(q + 1) : db.samples();
                for (uint32_t s = db.start(q); s < to; ++s) ended = ended || db.sample(s).end;
                if (ended) { ++q; break; }
            }
            while (h < hits.size() && hits[h] <= r) ++h;   // the blow that put it down is not one
            ++downs;
            if (h < hits.size() && hits[h] < q) ++struck;
            r = q > r ? q - 1 : r;
        }
    }
    // What a row of each move costs, times, when it would follow `after`: 1 for the same move and for the most usual next one,
    // up to 1 + strength * kSeqMost for one that never followed it.
    std::array<float, kMoves> After(Move after, float strength) const {
        std::array<float, kMoves> m;
        m.fill(1.f);
        const uint32_t* t = &then[size_t(after) * kMoves];
        uint32_t most = 0, all = 0;
        for (int b = 0; b < kMoves; ++b) { most = std::max(most, t[b]); all += t[b]; }
        if (all < kSeqMinCount || most == 0) return m;
        for (int b = 0; b < kMoves; ++b)
            if (b != int(after)) m[size_t(b)] = 1.f + std::clamp(strength, 0.f, 1.f) * kSeqMost * (1.f - float(t[b]) / float(most));
        return m;
    }
    // The whole table for Brain::SetKinds: kMoves * kMoves, the row of the move just played first.
    std::vector<float> Table(float strength) const {
        std::vector<float> out(size_t(kMoves) * kMoves);
        for (int a = 0; a < kMoves; ++a) { const auto m = After(Move(a), strength); std::copy(m.begin(), m.end(), out.begin() + std::ptrdiff_t(a * kMoves)); }
        return out;
    }
};

// The readout, a line each.
inline std::vector<std::string> ProfileLines(const Profile& p) {
    std::vector<std::string> out;
    char b[360];
    if (p.dealtTotal >= 100) {   // a body part's worth of damage at least: less says nothing
        std::string parts;
        std::array<int, kParts> order{};
        for (int i = 0; i < kParts; ++i) order[size_t(i)] = i;
        std::sort(order.begin(), order.end(), [&](int x, int y) { return p.dealt[size_t(x)] > p.dealt[size_t(y)]; });
        for (int i : order) {
            if (p.dealt[size_t(i)] < .005f) continue;
            std::snprintf(b, sizeof b, "%s%s %.0f%%", parts.empty() ? "" : ", ", PartName(i), double(p.dealt[size_t(i)]) * 100);
            parts += b;
        }
        out.push_back("where its hits landed: " + parts);
        if (p.onArmour >= 0) {
            std::snprintf(b, sizeof b, "of its damage where the foe's armour is known, %.0f%% was on a part with armour on", double(p.onArmour) * 100);
            out.push_back(b);
        } else out.push_back("the recording does not know the foe's armour where it did damage: whether it went for bare parts cannot be said yet");
    } else out.push_back("too little damage in the recording's events to say where its hits land");
    if (p.downs >= 5) {
        std::snprintf(b, sizeof b, "a foe went down near it %u times, and it struck the foe on the ground %u of them (%.0f%%)", p.downs, p.struck, 100.0 * p.struck / p.downs);
        out.push_back(b);
    }
    // What most often follows each kind of swing.
    for (Move a : {Move::SwingLeft, Move::SwingRight, Move::SwingAlong, Move::Guard}) {
        const uint32_t* t = &p.then[size_t(a) * kMoves];
        uint32_t all = 0;
        int best = -1;
        for (int k = 0; k < kMoves; ++k) { all += t[k]; if (t[k] && (best < 0 || t[k] > t[best])) best = k; }
        if (all < kSeqMinCount || best < 0) continue;
        std::snprintf(b, sizeof b, "after %s: most often %s (%.0f%%)", MoveName(a), MoveName(Move(best)), 100.0 * t[best] / all);
        out.push_back(b);
    }
    return out;
}

}  // namespace hsm::clone
