// A recording's style, in figures (docs/CLONE.md, "The player's style, in figures"): how the player's feet and weapon behave over
// the play the clone copies, and how much what they do depends on what the foe has just done and on their own stamina. Worked
// out from any recording as it loads; nothing is written to the file. Nothing here changes how a clone plays: Fetch.log says
// the figures as the clone loads, tools/hsmfigures.cpp prints them for any file, and tools/lab_compare.py holds a player's against
// those of the clone that plays them (the clone_seat recording), so a setting can be judged by whether the clone's figures come
// nearer its player's.
// A figure is a time-weighted share or a rate, never a count of samples, so a 30 Hz recording and a 144 Hz one agree; the mouse
// is read only through Db::MidSwing (the player's own fast mouse at their own sensitivity), never as raw counts.
// Pure logic. Unit-tested in test_hsm_clone_figures.cpp.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_anticip.h"
#include "hsm_clone_moves.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr uint32_t kFigKeyBits = 15u << kKeyBit;                                    // W, S, A, D
constexpr uint32_t kFigMoveBits = kFigKeyBits | (1u << uint32_t(Action::Jump));   // and Jump
constexpr float kFigLowStam = .5f;        // under this share of stamina (and known): low, as Db's own "catching breath"
constexpr float kFigBandLow = .4f, kFigBandHigh = .7f;   // the two bands the stamina shift holds against each other
constexpr float kFigShrinkCounter = 10.f; // counter lift: shrunk towards 1 by e / (e + this), e the attacks expected after a foe's swing with no lift
constexpr float kFigShrinkStam = 7500.f;  // milliseconds of in-reach play in the shorter band
constexpr uint32_t kFigAll = ~0u;

struct StyleFigures {
    // The play counted: rows the clone plays (Db::LeftOut) that are neither going nowhere nor waiting (Db::LeftOutMore).
    uint32_t rows = 0;
    float playMs = 0;
    // The feet. A change: the keys held (W, S, A, D, Jump) differ from the sample before, within one unbroken run of counted
    // play. A hold: one set of W, S, A, D held unchanged, begun and ended by a change (one cut off by a break is not counted).
    uint32_t moveChanges = 0, holds = 0;
    float moveChangeHz = 0;      // changes a second
    float moveShare = 0;         // share of the time with any of them held
    float holdP50Ms = 0;         // a hold's median length
    // The weapon: the player's attacks on a standing foe (Attacks), begun in the play counted.
    uint32_t attacks = 0;
    float attackP50Ms = 0;       // an attack's median length
    float attacksPerMin = 0;     // a minute in reach: armed, both standing, the foe within kMoveReachM
    float moveSwingShare = 0;    // share of the attacks' time with W, S, A, D or Jump held
    float reachShare = 0;        // share of the time both stand that is in reach
    float standMs = 0, reachMs = 0, swingMs = 0;
    // Stamina, over the time both stand and the row keeps the player's (an old recording keeps none: 0 everywhere).
    float stamMs = 0;
    float lowStamShare = 0;      // share of it under kFigLowStam
    // Counter lift: how much more often an attack begins when the foe has just swung (FoeHist's "swung") than at any moment in
    // reach, over rows whose foe history is known. 1: no more often. counterExpect: the attacks one would see after a swing with
    // no lift. counterLift is shrunk towards 1 by it; counterLiftRaw is not (1 when it cannot be worked out).
    uint32_t histRows = 0, swungRows = 0, histStarts = 0, swungStarts = 0;
    float counterExpect = 0, counterLiftRaw = 1, counterLift = 1;
    // Stamina shift: the player in reach under kFigBandLow of their stamina against over kFigBandHigh. Each ratio is
    // (high - low) / (high + low), -1 to 1: + is less of it when low. staminaShift: the mean of the two's sizes, shrunk towards 0.
    uint32_t lowRows = 0, highRows = 0;
    float lowAttacksPerMin = 0, highAttacksPerMin = 0, lowRunShare = 0, highRunShare = 0;
    float stamAttackShift = 0, stamRunShift = 0, staminaShift = 0;

    // The figures by name, for tools (tools/hsmfigures.cpp prints them; tools/lab_compare.py reads them by these names).
    static constexpr int kCount = 27;
    static const char* Name(int i) {
        static const char* const n[kCount] = {"rows", "play_ms", "move_changes", "move_change_hz", "move_share", "holds", "hold_p50_ms",
            "attacks", "attack_p50_ms", "attacks_per_min", "move_swing_share", "reach_share", "stand_ms", "reach_ms", "swing_ms",
            "stam_ms", "low_stam_share", "hist_starts", "swung_starts", "counter_expect", "counter_lift_raw", "counter_lift",
            "low_rows", "high_rows", "stam_attack_shift", "stam_run_shift", "stamina_shift"};
        return i >= 0 && i < kCount ? n[i] : "?";
    }
    std::array<double, kCount> Values() const {
        return {double(rows), double(playMs), double(moveChanges), double(moveChangeHz), double(moveShare), double(holds), double(holdP50Ms),
                double(attacks), double(attackP50Ms), double(attacksPerMin), double(moveSwingShare), double(reachShare), double(standMs),
                double(reachMs), double(swingMs), double(stamMs), double(lowStamShare), double(histStarts), double(swungStarts),
                double(counterExpect), double(counterLiftRaw), double(counterLift), double(lowRows), double(highRows),
                double(stamAttackShift), double(stamRunShift), double(staminaShift)};
    }
    // What Fetch.log says as the clone loads.
    std::string Line() const {
        char b[900];
        std::snprintf(b, sizeof b, "style: %.1f min of play counted; feet: keys change %.1f times a second, held %.0f%% of the time, one set of keys %.0f ms at the median "
                      "(%u holds); attacks: %u, %.0f ms at the median, %.1f a minute in reach, moving for %.0f%% of their time; in reach %.0f%% of the time both stand; "
                      "low stamina %.0f%%; after the foe's swing an attack begins %.2f times as often (%.2f before shrinking: %u of %u attacks, %.1f expected); "
                      "stamina shift %.2f (attacks %+.2f, sprint %+.2f; %u rows low, %u high)",
                      double(playMs) / 60000.0, double(moveChangeHz), double(moveShare) * 100, double(holdP50Ms), holds, attacks, double(attackP50Ms),
                      double(attacksPerMin), double(moveSwingShare) * 100, double(reachShare) * 100, double(lowStamShare) * 100, double(counterLift),
                      double(counterLiftRaw), swungStarts, histStarts, double(counterExpect), double(staminaShift), double(stamAttackShift), double(stamRunShift),
                      lowRows, highRows);
        return b;
    }
};

namespace detail {
inline float FigMedian(std::vector<float>& v) {
    if (v.empty()) return 0;
    const size_t at = (v.size() - 1) / 2;
    std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(at), v.end());
    return v[at];
}
inline float FigRatio(float low, float high) { const float sum = low + high; return sum > 0 ? (high - low) / sum : 0.f; }
}  // namespace detail

// The figures of rows [fromRow, toRow) of a recording (all of it by default; a part of it, to hold one half of a player's play
// against the other). moves: the recording's Attacks, cut whether or not clone_intent is on. hist: its FoeHistRows.
inline StyleFigures FiguresOf(const Db& db, const Attacks& moves, const FoeHistRows& hist, uint32_t fromRow = 0, uint32_t toRow = kFigAll) {
    StyleFigures st;
    const uint32_t n = db.rows();
    toRow = std::min(toRow, n);
    if (fromRow >= toRow) return st;
    auto counted = [&](uint32_t r) { return db.LeftOut(r) == Out::Played && db.LeftOutMore(r) == Out::Played; };
    const bool known = hist.on();
    double histMs = 0, swungMs = 0;
    float moveMs = 0, lowMs = 0, bandLowMs = 0, bandHighMs = 0, lowRunMs = 0, highRunMs = 0;
    uint32_t lowStarts = 0, highStarts = 0;
    std::vector<float> holds;
    // The feet's state within one unbroken run of counted play: the keys of the sample before, and the hold under way.
    bool havePrev = false, holdOpen = false;
    uint32_t prevMove = 0, holdKeys = 0;
    float holdMs = 0;
    auto breakRun = [&] { havePrev = false; holdOpen = false; holdKeys = 0; holdMs = 0; };
    for (uint32_t r = fromRow; r < toRow; ++r) {
        if (!counted(r)) { breakRun(); continue; }
        const float* f = db.row(r);
        const uint32_t from = db.start(r), to = std::min<uint32_t>(r + 1 < n ? db.start(r + 1) : db.samples(), db.samples());
        float ms = 0, runMs = 0;
        for (uint32_t s = from; s < to; ++s) {
            const Sample& x = db.sample(s);
            ms += x.dtMs;
            if (x.buttons >> kRunBit & 1u) runMs += x.dtMs;
            const uint32_t move = x.buttons & kFigMoveBits, keys = x.buttons & kFigKeyBits;
            if (move) moveMs += x.dtMs;
            if (havePrev && move != prevMove) ++st.moveChanges;
            if (havePrev && keys != holdKeys) {   // the keys changed: the hold under way ends here, and the next begins
                if (holdOpen && holdKeys) holds.push_back(holdMs);
                holdOpen = true; holdKeys = keys; holdMs = 0;
            } else if (!havePrev) { holdOpen = false; holdKeys = keys; holdMs = 0; }   // the first of a run: when it began is not known
            holdMs += x.dtMs;
            prevMove = move; havePrev = true;
            if (x.end) breakRun();
        }
        ++st.rows; st.playMs += ms;
        if (MeDown(f) || FoeDown(f)) continue;
        st.standMs += ms;
        const bool reach = MoveRange(f);
        if (reach) st.reachMs += ms;
        const bool start = IsStart(moves.KindOf(r)) && moves.AttackOf(r) && !moves.AttackOf(r)->downed;
        const float stam = f[15];
        if (stam > .001f) {
            st.stamMs += ms;
            if (stam < kFigLowStam) lowMs += ms;
            if (reach && stam < kFigBandLow) {
                ++st.lowRows; bandLowMs += ms; lowRunMs += runMs;
                if (start) ++lowStarts;
            } else if (reach && stam > kFigBandHigh) {
                ++st.highRows; bandHighMs += ms; highRunMs += runMs;
                if (start) ++highStarts;
            }
        }
        if (known && reach && hist.knownRows()[r]) {
            const bool swung = hist.at(r)[1] > .5f;
            ++st.histRows;
            histMs += ms;
            if (swung) { ++st.swungRows; swungMs += ms; }
            if (start) { ++st.histStarts; if (swung) ++st.swungStarts; }
        }
    }
    // The attacks: begun in the rows asked for, on a standing foe.
    std::vector<float> lengths;
    float moveSwingMs = 0;
    for (const Attack& m : moves.list) {
        if (m.downed || m.first < fromRow || m.first >= toRow || m.first >= n || !counted(m.first)) continue;
        float ms = 0;
        for (uint32_t s = m.from; s < m.to && s < db.samples(); ++s) {
            const Sample& x = db.sample(s);
            ms += x.dtMs;
            if (x.buttons & kFigMoveBits) moveSwingMs += x.dtMs;
        }
        ++st.attacks; st.swingMs += ms;
        lengths.push_back(ms);
    }
    st.holds = uint32_t(holds.size());
    st.holdP50Ms = detail::FigMedian(holds);
    st.attackP50Ms = detail::FigMedian(lengths);
    if (st.playMs > 0) { st.moveChangeHz = float(st.moveChanges) / (st.playMs / 1000.f); st.moveShare = moveMs / st.playMs; }
    if (st.reachMs > 0) st.attacksPerMin = float(st.attacks) / (st.reachMs / 60000.f);
    if (st.swingMs > 0) st.moveSwingShare = moveSwingMs / st.swingMs;
    if (st.standMs > 0) st.reachShare = st.reachMs / st.standMs;
    if (st.stamMs > 0) st.lowStamShare = lowMs / st.stamMs;
    if (histMs > 0) st.counterExpect = float(st.histStarts * swungMs / histMs);
    if (st.counterExpect > 0) {
        st.counterLiftRaw = float(st.swungStarts) / st.counterExpect;
        st.counterLift = 1.f + (st.counterLiftRaw - 1.f) * st.counterExpect / (st.counterExpect + kFigShrinkCounter);
    }
    if (bandLowMs > 0) st.lowAttacksPerMin = float(lowStarts) / (bandLowMs / 60000.f);
    if (bandHighMs > 0) st.highAttacksPerMin = float(highStarts) / (bandHighMs / 60000.f);
    if (bandLowMs > 0) st.lowRunShare = lowRunMs / bandLowMs;
    if (bandHighMs > 0) st.highRunShare = highRunMs / bandHighMs;
    if (bandLowMs > 0 && bandHighMs > 0) st.stamAttackShift = detail::FigRatio(st.lowAttacksPerMin, st.highAttacksPerMin);
    if (bandLowMs > 0 && bandHighMs > 0) st.stamRunShift = detail::FigRatio(st.lowRunShare, st.highRunShare);
    const float thin = std::min(bandLowMs, bandHighMs);
    st.staminaShift = .5f * (std::fabs(st.stamAttackShift) + std::fabs(st.stamRunShift)) * thin / (thin + kFigShrinkStam);
    return st;
}
// The row that halves the play counted: FiguresOf(.., 0, it) and FiguresOf(.., it) are two halves of about the same length, to
// see how far a player's own figures move from one stretch of their play to another.
inline uint32_t FigHalfRow(const Db& db) {
    auto duration = [&](uint32_t r) {
        double ms = 0;
        if (db.LeftOut(r) != Out::Played || db.LeftOutMore(r) != Out::Played) return ms;
        const uint32_t end = r + 1 < db.rows() ? db.start(r + 1) : db.samples();
        for (uint32_t i = db.start(r); i < end && i < db.samples(); ++i) ms += db.sample(i).dtMs;
        return ms;
    };
    double half = 0;
    for (uint32_t r = 0; r < db.rows(); ++r) half += duration(r) * .5;
    if (half == 0) return 0;
    double seen = 0;
    for (uint32_t r = 0; r < db.rows(); ++r) {
        const double next = seen + duration(r);
        if (next >= half) return half - seen < next - half ? r : r + 1;
        seen = next;
    }
    return db.rows();
}
// The same for a recording alone: its attacks and its foe history are worked out here.
inline StyleFigures FiguresOf(const Db& db) { return FiguresOf(db, Attacks(db), FoeHistRows(db)); }

}  // namespace hsm::clone
