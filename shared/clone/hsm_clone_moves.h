// The player's attacks, cut out of a recording as it loads (clone_intent, hsm_clone_intent.h; docs/CLONE.md "Whole swings").
// A move is a run of the player's own fast mouse (Db::MidSwing: the top quarter of their mouse speed) with a weapon in hand and
// the foe in reach (or down and near), runs under kMoveJoinMs apart joined. Each row gets a kind: no move, the start of a move, the
// middle of one, and the same two on a foe that is down. And from the same cut, how the player times their attacks: how long they
// wait between two in reach, and how long after coming into reach the first one comes. Nothing is written to the file: every
// recording, old or new, is cut the same way when it loads.
// Pure logic. Unit-tested in test_hsm_clone_moves.cpp.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_purpose.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

enum class RowKind : uint8_t { Other, Start, Mid, DownStart, DownMid };
constexpr int kRowKinds = 5;
constexpr float kMoveReachM = 3.f;      // a move is made with the foe this near (FoeMetres)
constexpr float kMoveJoinMs = 200.f;    // two runs of fast mouse whose rows start this close are one move
constexpr uint32_t kMinMoves = 50;      // a weapon type with fewer moves has no intent
constexpr uint32_t kNoMove = ~0u;
constexpr size_t kMinGroupWaits = 20;   // a weapon type with fewer waits between two attacks times by the player's waits over all
inline bool IsStart(RowKind k) { return k == RowKind::Start || k == RowKind::DownStart; }
inline bool IsMid(RowKind k) { return k == RowKind::Mid || k == RowKind::DownMid; }

// Whether a row's moment is one a move can be made in: armed, standing, the foe in reach or down and near.
inline bool MoveRange(const float* f) {
    if (!Armed(f) || MeDown(f)) return false;
    return FoeDown(f) ? FoeMetres(f) <= kWalkOffM : FoeMetres(f) <= kMoveReachM;
}

struct Attack {
    uint32_t first = 0, last = 0;     // its rows
    uint32_t from = 0, to = 0;        // its samples: from its first row's start to past its last fast one
    uint8_t group = 0; bool downed = false;
};

class Attacks {
public:
    Attacks() = default;
    explicit Attacks(const Db& db) {
        const uint32_t n = db.rows();
        kind.assign(n, uint8_t(RowKind::Other));
        of.assign(n, kNoMove);
        if (!n) return;
        // Each row's time, from the start of its stretch of play; and whether it begins a new stretch.
        std::vector<float> t(n, 0.f);
        std::vector<uint8_t> fresh(n, 0);
        fresh[0] = 1;
        for (uint32_t r = 1; r < n; ++r) {
            float ms = 0; bool cut = false;
            for (uint32_t s = db.start(r - 1); s < db.start(r) && s < db.samples(); ++s) { ms += db.sample(s).dtMs; cut = cut || db.sample(s).end != 0; }
            fresh[r] = cut ? 1 : 0;
            t[r] = cut ? 0.f : t[r - 1] + ms;
        }
        auto fast = [&](uint32_t r) { return db.LeftOut(r) == Out::Played && MoveRange(db.row(r)) && db.MidSwing(db.start(r)); };
        // The cut: runs of fast rows, joined across short gaps within one stretch.
        uint32_t lastFast = kNoMove;
        for (uint32_t r = 0; r < n; ++r) {
            if (fresh[r]) lastFast = kNoMove;
            if (!fast(r)) continue;
            const bool down = FoeDown(db.row(r));
            if (lastFast != kNoMove && t[r] - t[lastFast] <= kMoveJoinMs && list.back().downed == down) {
                Attack& m = list.back();
                for (uint32_t q = m.last + 1; q <= r; ++q) { of[q] = uint32_t(list.size() - 1); kind[q] = uint8_t(down ? RowKind::DownMid : RowKind::Mid); }
                m.last = r;
            } else {
                Attack m; m.first = m.last = r; m.from = db.start(r); m.group = db.Group(r); m.downed = down;
                list.push_back(m);
                of[r] = uint32_t(list.size() - 1); kind[r] = uint8_t(down ? RowKind::DownStart : RowKind::Start);
            }
            lastFast = r;
        }
        for (Attack& m : list) {   // a move ends kSwingMs past the start of its last fast row, or where its stretch does
            float held = 0; uint32_t s = db.start(m.last);
            for (; s < db.samples() && held < kSwingMs; ++s) { held += db.sample(s).dtMs; if (db.sample(s).end) { ++s; break; } }
            m.to = std::max(s, m.from + 1);
            if (!m.downed) ++perGroup[m.group < kWeaponGroups ? m.group : 0];
            else ++downStarts;
        }
        // How keen the player was to finish: their rate of attacks with the foe down and near, against their rate with it
        // standing in reach, each over the time spent so (rows played, armed and standing).
        float downMs = 0, reachMs = 0;
        for (uint32_t r = 0; r < n; ++r) {
            if (db.LeftOut(r) != Out::Played || !MoveRange(db.row(r))) continue;
            float ms = 0;
            for (uint32_t s = db.start(r), e = r + 1 < n ? db.start(r + 1) : db.samples(); s < e && s < db.samples(); ++s) ms += db.sample(s).dtMs;
            (FoeDown(db.row(r)) ? downMs : reachMs) += ms;
        }
        const size_t standing = list.size() - downStarts;
        if (downStarts > 0 && standing > 0 && downMs > 0 && reachMs > 0)
            finishShare = std::clamp((float(downStarts) / downMs) / (float(standing) / reachMs), 0.f, 1.f);
        Time(db, t, fresh);
    }
    bool on() const { return !kind.empty(); }
    RowKind KindOf(uint32_t row) const { return row < kind.size() ? RowKind(kind[row]) : RowKind::Other; }
    // The move a row is in, or null.
    const Attack* AttackOf(uint32_t row) const { return row < of.size() && of[row] != kNoMove ? &list[of[row]] : nullptr; }
    uint32_t AttacksOf(uint8_t group) const { return group < kWeaponGroups ? perGroup[group] : 0; }
    // What Fetch.log says as the clone loads.
    std::string Line() const {
        char b[480];
        std::snprintf(b, sizeof b, "%zu attacks (%u on a foe down, at %.0f%% of the rate on a standing foe in reach), %.0f ms long at the median; waits between two in reach %.0f ms at the median, "
                      "%.0f ms at the 90th percentile (%zu waits); first attack %.0f ms after coming into reach (%zu times); attacks begun within %.1f m",
                      list.size(), downStarts, double(finishShare) * 100, double(lengthP50), double(idleP50), double(idleP90), idle.size(), double(firstP50), first.size(), double(reachM));
        return b;
    }
    std::vector<uint8_t> kind;     // RowKind, a byte a row (Mind::sorts)
    std::vector<uint32_t> of;      // each row's move in list, or kNoMove
    std::vector<Attack> list;
    std::array<uint32_t, kWeaponGroups> perGroup{};   // moves on a standing foe, by weapon type
    uint32_t downStarts = 0;
    float finishShare = 0;         // the player's rate of attacks on a foe down and near over their rate on one standing in reach, 0 to 1
    std::vector<float> idle, first;   // the player's waits between two moves in reach, and from coming into reach to the first
    float idleP50 = 0, idleP90 = 0, firstP50 = 0, lengthP50 = 0;
    float reachM = kMoveReachM;    // the 90th percentile of the foe's distance where the player began a move on a standing foe
    // The same by weapon type: a one handed sword is swung from nearer than a polearm. A type with under kMinMoves attacks (or
    // under kMinGroupWaits waits) takes the player's over all.
    std::array<float, kWeaponGroups> groupReachM{}, groupIdleP50{}, groupIdleP90{};
    float ReachOf(uint8_t g) const { return g < kWeaponGroups && groupReachM[g] > 0 ? groupReachM[g] : reachM; }
    float IdleP50Of(uint8_t g) const { return g < kWeaponGroups && groupIdleP90[g] > 0 ? groupIdleP50[g] : idleP50; }
    float IdleP90Of(uint8_t g) const { return g < kWeaponGroups && groupIdleP90[g] > 0 ? groupIdleP90[g] : idleP90; }
    // Each weapon type with its own reach, for Fetch.log: "sword1h 1.5 m, mace2h 2.3 m", or "" with none.
    std::string GroupLine() const {
        static const char* const name[kWeaponGroups] = {"bare", "sword1h", "sword2h", "mace1h", "mace2h", "axe1h", "axe2h", "polearm", "short", "untyped"};
        std::string out;
        char b[64];
        for (int g = 1; g < kWeaponGroups; ++g) {
            if (!(groupReachM[size_t(g)] > 0)) continue;
            std::snprintf(b, sizeof b, "%s%s %.2f m", out.empty() ? "" : ", ", name[g], double(groupReachM[size_t(g)]));
            out += b;
        }
        return out;
    }
private:
    static float Q(std::vector<float> v, double q) {
        if (v.empty()) return 0;
        std::sort(v.begin(), v.end());
        return v[size_t(q * double(v.size() - 1))];
    }
    // The player's timing. In reach: armed, both standing, the foe within kMoveReachM; a move begun counts too. A wait is from the
    // end of one move to the start of the next with the clone in reach all the while; out of reach, the clock starts again.
    void Time(const Db& db, const std::vector<float>& t, const std::vector<uint8_t>& fresh) {
        float runFrom = -1, lastEnd = -1;
        uint8_t lastGroup = 0;
        std::vector<float> lengths, ranges;
        std::array<std::vector<float>, kWeaponGroups> gIdle, gRanges;
        for (uint32_t r = 0; r < db.rows(); ++r) {
            if (fresh[r]) runFrom = lastEnd = -1;
            const Attack* m = AttackOf(r);
            if (m && !m->downed) {
                if (r == m->first) {
                    const uint8_t g = m->group < kWeaponGroups ? m->group : 0;
                    ranges.push_back(FoeMetres(db.row(r))); gRanges[g].push_back(ranges.back());
                    if (runFrom >= 0) (lastEnd >= 0 ? idle : first).push_back(t[r] - (lastEnd >= 0 ? lastEnd : runFrom));
                    if (runFrom >= 0 && lastEnd >= 0 && lastGroup == g) gIdle[g].push_back(idle.back());   // a wait between two of one type
                    if (runFrom < 0) runFrom = t[r];
                    lastGroup = g;
                }
                if (r == m->last) {
                    float ms = 0;
                    for (uint32_t s = db.start(r); s < m->to && s < db.samples(); ++s) ms += db.sample(s).dtMs;
                    lastEnd = t[r] + ms;
                    lengths.push_back(lastEnd - t[m->first]);
                }
                continue;
            }
            const float* f = db.row(r);
            const bool in = Armed(f) && !MeDown(f) && !FoeDown(f) && FoeMetres(f) <= kMoveReachM;
            if (!in) runFrom = lastEnd = -1;
            else if (runFrom < 0) { runFrom = t[r]; lastEnd = -1; }
        }
        idleP50 = Q(idle, .5); idleP90 = Q(idle, .9); firstP50 = Q(first, .5); lengthP50 = Q(lengths, .5);
        if (!ranges.empty()) reachM = std::min(kMoveReachM, Q(ranges, .9));
        for (int g = 0; g < kWeaponGroups; ++g) {
            if (perGroup[size_t(g)] < kMinMoves) continue;
            groupReachM[size_t(g)] = std::min(kMoveReachM, Q(gRanges[size_t(g)], .9));
            if (gIdle[size_t(g)].size() >= kMinGroupWaits) { groupIdleP50[size_t(g)] = Q(gIdle[size_t(g)], .5); groupIdleP90[size_t(g)] = Q(gIdle[size_t(g)], .9); }
        }
    }
};

}  // namespace hsm::clone
