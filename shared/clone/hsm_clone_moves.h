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

// Rise (0.7.4): the clone on the ground, in the last kRiseMs before the player got up. Hang (0.7.4): armed, both standing, the foe
// out of the player's reach by kHangOverM or more, and not stepping towards it.
enum class RowKind : uint8_t { Other, Start, Mid, DownStart, DownMid, Rise, Hang };
constexpr int kRowKinds = 7;
constexpr float kRiseMs = 500.f;       // a row this long or less before the player got up is how they got up
constexpr float kHangOverM = .3f;      // past the reach by this much: out of reach
constexpr float kInterceptMs = 250.f;   // clone_intercept: where the foe will be this long from now, at the speed the two close
// How fast the two fighters come together, m/s (negative: apart), for a row of Features: the foe's movement (22, 23) less the
// fighter's (9, 10), both m/s / 4, along the line to the foe (17, 18).
inline float ClosingSpeed(const float* f) {
    const float d = std::hypot(f[17], f[18]);
    if (!(d > 1e-3f)) return 0;
    const float rx = 4.f * (f[22] - f[9]), ry = 4.f * (f[23] - f[10]);
    return -(f[17] * rx + f[18] * ry) / d;
}
// clone_intercept: the foe's distance kInterceptMs from now (a foe rushing in is in reach a swing's start sooner, one backing
// off later), never under 0 nor more than half a metre past where it is.
inline float PredMetres(const float* f) {
    const float d = FoeMetres(f);
    return std::clamp(d - ClosingSpeed(f) * kInterceptMs / 1000.f, 0.f, d + .5f);
}
constexpr float kClosingSpeed = .1f;   // Features 9..10 (own movement over 4) towards the foe above this: closing in (.4 m/s)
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
        Mark(db, t, fresh);
        LearnDowned(db);
    }
    bool on() const { return !kind.empty(); }
    RowKind KindOf(uint32_t row) const { return row < kind.size() ? RowKind(kind[row]) : RowKind::Other; }
    // The move a row is in, or null.
    const Attack* AttackOf(uint32_t row) const { return row < of.size() && of[row] != kNoMove ? &list[of[row]] : nullptr; }
    uint32_t AttacksOf(uint8_t group) const { return group < kWeaponGroups ? perGroup[group] : 0; }
    // Learned downed-foe targeting (measured from the player's own downed attacks, never hardcoded):
    // downBias: where along pelvis (0.0) -> head (1.0) the player's weapon tip strikes (-0.35 = legs/thighs, 0 = pelvis, 1 = head).
    // downStrikeM: 75th percentile distance to that learned target point where the player begins finishing blows (positioning first).
    // downPitchDeg: median camera pitch when beginning a downed strike (used to ease camera pitch down smoothly).
    static constexpr uint32_t kMinDownAim = 5;
    static float DownTargetDist(const float* f, float bias) {
        const float tx = f[17] + bias * (f[19] - f[17]), ty = f[18] + bias * (f[20] - f[18]);
        return std::hypot(tx, ty);
    }
    bool downAimOn = false;
    float downBias = 0.f;
    float downStrikeM = kWalkOffM;
    float downPitchDeg = 0.f;
    // What Fetch.log says as the clone loads.
    std::string Line() const {
        char b[760];
        std::snprintf(b, sizeof b, "%zu attacks (%u on a foe down, at %.0f%% of the rate on a standing foe in reach), %.0f ms long at the median; waits between two in reach %.0f ms at the median, "
                      "%.0f ms at the 90th percentile (%zu waits); first attack %.0f ms after coming into reach (%zu times); attacks begun within %.1f m (%.1f m by where the foe was going); "
                      "out of reach %.0f ms at the 90th percentile before closing in (%zu times; 0: too few, no closing urge); %u rows of getting up",
                      list.size(), downStarts, double(finishShare) * 100, double(lengthP50), double(idleP50), double(idleP90), idle.size(), double(firstP50), first.size(), double(reachM), double(predReachM),
                      double(approachP90), approach.size(), riseRows);
        std::string s = b;
        if (downAimOn) {
            std::snprintf(b, sizeof b, "; downed aim: bias %.2f (0 pelvis, 1 head), strike <= %.2f m, pitch %.0f deg", double(downBias), double(downStrikeM), double(downPitchDeg));
            s += b;
        }
        return s;
    }
    std::vector<uint8_t> kind;     // RowKind, a byte a row (Mind::sorts)
    std::vector<uint32_t> of;      // each row's move in list, or kNoMove
    std::vector<Attack> list;
    std::array<uint32_t, kWeaponGroups> perGroup{};   // moves on a standing foe, by weapon type
    uint32_t downStarts = 0;
    float finishShare = 0;         // the player's rate of attacks on a foe down and near over their rate on one standing in reach, 0 to 1
    std::vector<float> idle, first;   // the player's waits between two moves in reach, and from coming into reach to the first
    float idleP50 = 0, idleP90 = 0, firstP50 = 0, lengthP50 = 0;
    std::vector<float> approach;   // the player's times out of reach (kHangOverM past it), from going out to coming back in
    float approachP90 = 0;         // their 90th percentile; 0 with under kMinGroupWaits of them (no closing urge)
    uint32_t riseRows = 0;         // rows of RowKind::Rise
    float reachM = kMoveReachM;    // the 90th percentile of the foe's distance where the player began a move on a standing foe
    // The same by weapon type: a one handed sword is swung from nearer than a polearm. A type with under kMinMoves attacks (or
    // under kMinGroupWaits waits) takes the player's over all.
    std::array<float, kWeaponGroups> groupReachM{}, groupIdleP50{}, groupIdleP90{};
    float ReachOf(uint8_t g) const { return g < kWeaponGroups && groupReachM[g] > 0 ? groupReachM[g] : reachM; }
    // clone_intercept: the same, from the foe's distance kInterceptMs on (PredMetres) where the player began each move, so the
    // clone's reach is measured as the player's was.
    float predReachM = kMoveReachM;
    std::array<float, kWeaponGroups> groupPredReachM{};
    float PredReachOf(uint8_t g) const { return g < kWeaponGroups && groupPredReachM[g] > 0 ? groupPredReachM[g] : predReachM; }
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
    // Out of reach and not closing in (RowKind::Hang's moment), for a row of Features.
    bool Far(const float* f) const { return Armed(f) && !MeDown(f) && !FoeDown(f) && FoeMetres(f) > ReachOf(WeaponGroupOf(f)) + kHangOverM; }
    static bool Closing(const float* f) {
        const float d = std::hypot(f[17], f[18]);
        return d > 1e-3f && (f[9] * f[17] + f[10] * f[18]) / d > kClosingSpeed;
    }
private:
    // Learn where on a downed foe this player actually strikes (pelvis=0 .. head=1, negative=legs), from what distance, and at what pitch.
    void LearnDowned(const Db& db) {
        if (downStarts < kMinDownAim) return;
        std::vector<float> biases, pitches;
        for (const Attack& m : list) {
            if (!m.downed) continue;
            pitches.push_back(db.row(m.first)[12] * 60.f);
            for (uint32_t r = m.first; r <= m.last && r < db.rows(); ++r) {
                const float* f = db.row(r);
                const float dx = f[19] - f[17], dy = f[20] - f[18];
                const float len2 = dx * dx + dy * dy;
                if (len2 < .0225f || len2 > 2.25f) continue;   // ambiguous (<15 cm) or invalid (>1.5 m) head-pelvis span
                const float u = ((f[0] - f[17]) * dx + (f[1] - f[18]) * dy) / len2;
                biases.push_back(std::clamp(u, -.35f, 1.f));
            }
        }
        if (biases.size() < kMinDownAim) return;
        downBias = std::clamp(Q(biases, .5), -.35f, 1.f);
        downPitchDeg = std::clamp(Q(pitches, .5), -65.f, 10.f);
        std::vector<float> dists;
        for (const Attack& m : list) {
            if (!m.downed) continue;
            dists.push_back(DownTargetDist(db.row(m.first), downBias));
        }
        downStrikeM = std::clamp(Q(dists, .75), .8f, kWalkOffM);
        downAimOn = true;
    }
    // Rise and Hang rows, and the player's times out of reach. Neither kind is put on a row of a move.
    void Mark(const Db& db, const std::vector<float>& t, const std::vector<uint8_t>& fresh) {
        const uint32_t n = db.rows();
        for (const FightEvent& e : db.events()) {
            if (e.kind != uint8_t(Ev::GetUp) || e.who != kMe) continue;
            uint32_t lo = 0, hi = n;   // the last row starting at or before the event
            while (lo + 1 < hi) { const uint32_t mid = (lo + hi) / 2; (db.start(mid) <= e.sample ? lo : hi) = mid; }
            for (uint32_t r = lo + 1; r-- > 0;) {
                if (t[r] < t[lo] - kRiseMs) break;
                if (MeDown(db.row(r)) && kind[r] == uint8_t(RowKind::Other)) { kind[r] = uint8_t(RowKind::Rise); ++riseRows; }
                if (fresh[r]) break;
            }
        }
        float outFrom = -1;
        for (uint32_t r = 0; r < n; ++r) {
            const float* f = db.row(r);
            if (fresh[r]) outFrom = -1;
            const bool out = Far(f), inReach = Armed(f) && !MeDown(f) && !FoeDown(f) && FoeMetres(f) <= ReachOf(WeaponGroupOf(f));
            if (out && kind[r] == uint8_t(RowKind::Other) && !Closing(f)) kind[r] = uint8_t(RowKind::Hang);
            if (out) { if (outFrom < 0) outFrom = t[r]; }
            else if (inReach) { if (outFrom >= 0) approach.push_back(t[r] - outFrom); outFrom = -1; }
            else if (!(Armed(f) && !MeDown(f) && !FoeDown(f))) outFrom = -1;   // down or unarmed: not a time out of reach
        }
        if (approach.size() >= kMinGroupWaits) approachP90 = Q(approach, .9);
    }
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
        std::vector<float> lengths, ranges, predRanges;
        std::array<std::vector<float>, kWeaponGroups> gIdle, gRanges, gPredRanges;
        for (uint32_t r = 0; r < db.rows(); ++r) {
            if (fresh[r]) runFrom = lastEnd = -1;
            const Attack* m = AttackOf(r);
            if (m && !m->downed) {
                if (r == m->first) {
                    const uint8_t g = m->group < kWeaponGroups ? m->group : 0;
                    ranges.push_back(FoeMetres(db.row(r))); gRanges[g].push_back(ranges.back());
                    predRanges.push_back(PredMetres(db.row(r))); gPredRanges[g].push_back(predRanges.back());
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
        if (!predRanges.empty()) predReachM = std::min(kMoveReachM, Q(predRanges, .9));
        for (int g = 0; g < kWeaponGroups; ++g) {
            if (perGroup[size_t(g)] < kMinMoves) continue;
            groupReachM[size_t(g)] = std::min(kMoveReachM, Q(gRanges[size_t(g)], .9));
            groupPredReachM[size_t(g)] = std::min(kMoveReachM, Q(gPredRanges[size_t(g)], .9));
            if (gIdle[size_t(g)].size() >= kMinGroupWaits) { groupIdleP50[size_t(g)] = Q(gIdle[size_t(g)], .5); groupIdleP90[size_t(g)] = Q(gIdle[size_t(g)], .9); }
        }
    }
};

}  // namespace hsm::clone
