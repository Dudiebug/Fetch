// Two things a recording says of its player past each moment (docs/CLONE.md, "Fight phases" and "Signature habits"), each its
// own [fetch] setting, off by default, and neither changes what is played: the clone still plays the player's own input, and
// these only change which recorded moment it picks.
//   phases  a fight has phases (fresh, even, ahead, behind, the foe down): a moment recorded in another phase than the one now
//           costs a little more, so the clone plays as the player did when ahead, when behind, and so on
//   habits  the moves the player makes far more often in one kind of moment than anywhere else (their signature): a moment
//           of such a move in its kind of moment costs a little less, so the clone keeps the player's habits
// Pure logic; hsm_clone_rework.h's Notes and Driver use it. Unit-tested in test_hsm_clone_habits.cpp.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_profile.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

enum class Phase : uint8_t { Fresh, Even, Ahead, Behind, FoeDown };
constexpr int kPhases = 5;
constexpr float kPhaseMost = .25f;         // phases 1: a moment of another phase costs this much more
constexpr uint32_t kPhaseMinRows = 300;    // a phase with fewer moments the clone plays than this is not held to (it would play them over and over)
constexpr float kPhaseFresh = .95f;        // both above this share of their health: the fight is fresh
constexpr float kPhaseLead = .15f;         // this much more health than the other: ahead (or behind)

inline const char* PhaseName(Phase p) {
    static const char* const n[kPhases] = {"fresh", "even", "ahead", "behind", "foe down"};
    return size_t(p) < size_t(kPhases) ? n[size_t(p)] : "?";
}
// A fighter's health in a row: the mean of its body parts', 1 whole.
inline float MeanHealth(const float* row, int at) {
    float s = 0;
    for (int k = 1; k <= kParts; ++k) s += row[at + k];
    return s / kParts;
}
inline Phase PhaseOf(const float* row) {
    if (FoeDown(row)) return Phase::FoeDown;
    const float mine = MeanHealth(row, kMyHealth), foes = MeanHealth(row, kFoeHealth);
    if (mine > kPhaseFresh && foes > kPhaseFresh) return Phase::Fresh;
    if (mine - foes > kPhaseLead) return Phase::Ahead;
    if (foes - mine > kPhaseLead) return Phase::Behind;
    return Phase::Even;
}

// Each row's phase, and for each phase now what a row of each phase costs, times (Brain::SetSort, kSortPhase).
struct Phases {
    std::vector<uint8_t> of;
    std::array<uint32_t, kPhases> rows{};        // of those the clone plays
    std::array<float, kPhases * kPhases> table{};  // [now * kPhases + the row's]
    Phases() = default;
    Phases(const Db& db, float strength) {
        of.resize(db.rows());
        for (uint32_t r = 0; r < db.rows(); ++r) {
            of[r] = uint8_t(PhaseOf(db.row(r)));
            if (db.LeftOut(r) == Out::Played) ++rows[of[r]];
        }
        const float more = 1.f + kPhaseMost * std::clamp(strength, 0.f, 1.f);
        for (int now = 0; now < kPhases; ++now)
            for (int p = 0; p < kPhases; ++p)
                table[size_t(now * kPhases + p)] = p == now || rows[size_t(now)] < kPhaseMinRows ? 1.f : more;
    }
    bool on() const { return !of.empty(); }
    // What a row of each phase costs now.
    const float* Now(const float* seen) const { return &table[size_t(PhaseOf(seen)) * kPhases]; }
    bool Held(Phase p) const { return rows[size_t(p)] >= kPhaseMinRows; }
};

inline std::string PhaseLine(const Phases& ph) {
    uint32_t all = 0;
    for (uint32_t n : ph.rows) all += n;
    std::string s = "fight phases:";
    char b[64];
    for (int p = 0; p < kPhases; ++p) {
        std::snprintf(b, sizeof b, " %s %.0f%%%s", PhaseName(Phase(p)), all ? 100.0 * ph.rows[size_t(p)] / all : 0.0, ph.Held(Phase(p)) ? "" : " (too few, not held to)");
        s += b;
    }
    return s;
}

// A kind of moment, for habits: how far the foe is (4), what it is doing (its weapon fast and in reach, it is down, or
// neither: 3), and whether the player was just hurt (2).
constexpr int kContexts = 24;
constexpr float kHabitLift = 1.5f;       // a move this many times as usual in a kind of moment (or more) is a habit there
constexpr uint32_t kHabitMinCount = 40;  // seen this often there at least
constexpr float kHabitMinShare = .25f;   // and a quarter of what the player did there at least
constexpr float kHabitMost = .2f;        // habits 1: a habit's moment costs at most this share less
constexpr float kHurtNow = .02f;         // a row where the fighter lost this much of a body part's health (or more) since the last: just hurt

// hurt: whether the fighter was just hurt, when the caller knows it better than the row (a live look: Features leaves the hits at
// 0, only a recorded row has them); -1: read it off the row.
inline int ContextOf(const float* row, int hurtNow = -1) {
    const float m = FoeMetres(row), tip = 4 * std::sqrt(row[27] * row[27] + row[28] * row[28] + row[29] * row[29]);
    const int range = m < 1.5f ? 0 : m < 2.5f ? 1 : m < 4 ? 2 : 3;
    const int foe = FoeDown(row) ? 1 : tip > 3 && m < 2.5f ? 2 : 0;
    float hurt = 0;
    for (int k = 0; k < kParts; ++k) hurt += row[kMyHit + k];
    return (range * 3 + foe) * 2 + (hurtNow >= 0 ? (hurtNow ? 1 : 0) : hurt >= kHurtNow ? 1 : 0);
}
inline std::string ContextName(int c) {
    static const char* const range[4] = {"close", "in reach", "near", "far"};
    static const char* const foe[3] = {"", ", on the ground", ", its weapon coming fast"};   // ContextOf's foe: 1 down, 2 fast
    if (c < 0 || c >= kContexts) return "?";
    std::string s = std::string("the foe ") + range[c / 6] + foe[c / 2 % 3];
    if (c & 1) s += ", just hurt";
    return s;
}

struct HabitFound { uint8_t context = 0, move = 0; uint32_t count = 0; float share = 0, lift = 0; };

// A Mind sort (kSortHabits): each row's kind is its context and move, and in a look only the live context's habits cost less.
// Before 0.7.1 a habit row cost less whatever moment the clone was in. Sorts never go under 1 (Db::Nearest cuts a row's
// sum short on that), so the table is each cost over the least of the live context's: the habits 1, everything else more,
// which ranks the rows as the discount would.
constexpr int kSortHabits = 4;
static_assert(kContexts * kMoves <= 256, "a habit kind is a byte");
struct Habits {
    std::vector<HabitFound> list;   // strongest first
    std::vector<uint8_t> of;        // each row's context * kMoves + move (empty: none found, or strength 0)
    std::array<float, kContexts * kMoves> cut{};   // what a habit's row costs in its own context, times (1: no habit)
    bool on() const { return !of.empty(); }
    // The sort's table for a look in the context `live` (ContextOf), kContexts * kMoves values, each 1 or more.
    void Table(int live, float* out) const {
        float least = 1;
        if (live >= 0 && live < kContexts) for (int m = 0; m < kMoves; ++m) least = std::min(least, cut[size_t(live * kMoves + m)]);
        for (int i = 0; i < kContexts * kMoves; ++i) out[i] = (i / kMoves == live ? cut[size_t(i)] : 1.f) / least;
    }
    Habits() = default;
    // move: Profile::move, a Move a row.
    Habits(const Db& db, const std::vector<uint8_t>& move, float strength) {
        cut.fill(1.f);
        const uint32_t n = db.rows();
        if (move.size() != n) return;
        std::vector<uint8_t> ctx(n);
        std::array<uint32_t, kContexts * kMoves> both{};
        std::array<uint32_t, kContexts> inCtx{};
        std::array<uint32_t, kMoves> ofMove{};
        uint32_t all = 0;
        for (uint32_t r = 0; r < n; ++r) {
            ctx[r] = uint8_t(ContextOf(db.row(r)));
            if (db.LeftOut(r) != Out::Played) continue;
            ++both[size_t(ctx[r]) * kMoves + move[r]]; ++inCtx[ctx[r]]; ++ofMove[move[r]]; ++all;
        }
        if (!all) return;
        const float s = std::clamp(strength, 0.f, 1.f);
        for (int c = 0; c < kContexts; ++c)
            for (int m = 0; m < kMoves; ++m) {
                const uint32_t k = both[size_t(c * kMoves + m)];
                if (k < kHabitMinCount || !inCtx[size_t(c)] || !ofMove[size_t(m)]) continue;
                const float share = float(k) / float(inCtx[size_t(c)]), lift = share / (float(ofMove[size_t(m)]) / float(all));
                if (share < kHabitMinShare || lift < kHabitLift) continue;
                list.push_back({uint8_t(c), uint8_t(m), k, share, lift});
                cut[size_t(c * kMoves + m)] = 1.f - kHabitMost * s * std::min(1.f, (lift - 1.f) / 2.f);
            }
        std::sort(list.begin(), list.end(), [](const HabitFound& a, const HabitFound& b) { return a.lift != b.lift ? a.lift > b.lift : a.count > b.count; });
        if (list.empty() || s <= 0) { cut.fill(1.f); return; }
        of.resize(n);
        for (uint32_t r = 0; r < n; ++r) of[r] = uint8_t(size_t(ctx[r]) * kMoves + move[r]);
    }
};

// The readout: the strongest few, a line each.
inline std::vector<std::string> HabitLines(const Habits& h, size_t most = 5) {
    std::vector<std::string> out;
    if (h.list.empty()) { out.push_back("signature habits: none stands out (no move is far more usual in one kind of moment than elsewhere)"); return out; }
    char b[240];
    for (size_t i = 0; i < h.list.size() && i < most; ++i) {
        const HabitFound& x = h.list[i];
        std::snprintf(b, sizeof b, "signature habit: %s, it makes %s %.0f%% of the time (%.1f times as often as elsewhere, %u times)", ContextName(x.context).c_str(),
                      MoveName(Move(x.move)), double(x.share) * 100, double(x.lift), x.count);
        out.push_back(b);
    }
    return out;
}

}  // namespace hsm::clone
