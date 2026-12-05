// clone_intent (docs/CLONE.md, "Whole swings"): the replay clone attacks as the player did, in whole swings and on their clock.
// The search for the closest moment (Db::Nearest) is left as it is; above it, at each look of the hands, this says what rows of
// each RowKind (hsm_clone_moves.h) cost, times, and whether the move playing is held:
//   whole swings  the middle of a move costs kMidCost times as much, so a swing is entered at its start; one played from its start
//                 is held to its recorded end (at most kHoldMostMs), unless the clone is hurt, goes down or loses its weapon;
//                 and (intent_breaks, on unless 0) unless the foe it swings at goes down or gets clear out of reach
//                 (kMoveReachM + kHoldLeaveM): no blow finished at a foe that is no longer there
//   urge          in reach (the player's reach with the weapon type in hand, Attacks::ReachOf) and armed, a clock runs from the
//                 end of the last move; past the player's median wait with that type, what is not the
//                 start of a move costs more, up to 1 + urge at their 90th percentile, and past that kForce times as much. A kick
//                 (the game's Jump input in reach: Willie_BP :17333 Kick Event), a grab or a thrust playing is no wait (0.7.4): a
//                 kicker's, grappler's or thruster's own attacks are not pushed aside for a mouse swing
//   finish        the foe down within kWalkOffM: what is not the start of a move on a foe down costs more, by as much as the
//                 player was keen to finish (Attacks::finishShare): up to IntentTune::finish times for one who struck a downed
//                 foe as often as a standing one, nothing for one who never did. It never forces a strike: the closest moment
//                 still decides, and a player who did not finish leaves a clone that does not
//   rise (0.7.4, clone_rise) on the ground: the rows of the player getting up (RowKind::Rise) cost IntentTune::rise times,
//                 so it gets up as they did instead of thrashing about on the floor
//   close (0.7.4, clone_close) armed, standing, the foe out of the player's reach for longer than they stayed out at their 90th
//                 percentile (Attacks::approachP90, their own): rows of hanging back (RowKind::Hang) cost IntentTune::close
//                 times. A rusher's clone closes in soon, a patient one's waits as long as they did
// Far off, unarmed, on the ground, or with a weapon type of under kMinMoves moves: nothing of it. Every input played is still
// the player's own; what changes is where in the recording the clone comes in, and when.
// Pure logic. Unit-tested in test_hsm_clone_intent.cpp.
#pragma once
#include "hsm_clone_moves.h"
#include <array>
#include <cstdio>
#include <string>

namespace hsm::clone {

constexpr int kSortIntent = 3;          // its Mind::sorts slot
constexpr float kHoldMostMs = 1200.f;   // a move is held no longer than this
constexpr float kHurtLost = .01f;       // health lost since the last look, over all body parts together, that drops a hold (as
                                        // Recall's kHurtMin and Brain::Happened; before 0.7.1 it was 7 times this)
constexpr float kHoldLeaveM = .5f;      // intent_breaks: a foe further than kMoveReachM and this is out of the swing's reach
constexpr float kFinishMost = 4.f;      // IntentTune::finish, the cost at a finishShare of 1
constexpr float kLowStamina = .30f;     // stamina_mgmt: below this share of stamina, pause attack forcing & closing urge so the clone can breathe
struct IntentTune {
    float mid = 3.f;      // what a row in the middle of a move costs, times
    float urge = 2.f;     // at the player's 90th percentile wait, what is not a move start costs 1 + this, times
    float force = 8.f;    // past it, what is not a move start costs this, times
    float finish = kFinishMost;   // the foe down and near: what is not a move start on a foe down costs up to this, times (1: off)
    bool breaks = true;           // intent_breaks: a standing foe going down or out of reach drops the hold
    float rise = .5f;             // clone_rise: on the ground, the player's rows of getting up cost this, times (1: off)
    float close = 1.5f;           // clone_close: out of reach past the player's own wait, hanging back costs this, times (1: off)
    bool intercept = false;       // clone_intercept: in reach and gone by the foe's distance kInterceptMs on (PredMetres)
    bool staminaGate = false;     // stamina_mgmt: pause urge/force and clone_close when stamina is below kLowStamina
};
enum class IntentState : uint8_t { Off, Calm, Urge, Forced, Finish, Held };
inline const char* IntentName(IntentState s) {
    switch (s) {
        case IntentState::Off: return "off";
        case IntentState::Calm: return "calm";
        case IntentState::Urge: return "urge";
        case IntentState::Forced: return "forced";
        case IntentState::Finish: return "finish";
        case IntentState::Held: return "held";
    }
    return "off";
}
// What it did in a life, for the life line.
struct IntentCounts { uint32_t begun = 0, whole = 0, dropped = 0, enteredMid = 0, forced = 0, finishes = 0, broken = 0, hurt = 0; float otherMs = 0; uint32_t rises = 0, closes = 0, early = 0, late = 0; };
// Inputs that attack without a mouse swing (Db::MidSwing sees none of them): a kick (Jump), a grab, a thrust.
constexpr uint32_t kOtherAttacks = (1u << uint32_t(Action::Jump)) | (1u << uint32_t(Action::GrabLeft)) | (1u << uint32_t(Action::GrabRight)) |
                                   (1u << uint32_t(Action::Thrust)) | (1u << uint32_t(Action::ThrustGamepad));

class Intent {
public:
    Intent() = default;
    // moves: Attacks(db), which outlives this.
    Intent(const Db& db, const Attacks* moves, const IntentTune& tune) : db_(&db), m_(moves && moves->kind.size() == db.rows() ? moves : nullptr), tune_(tune) { table_.fill(1.f); }
    bool on() const { return m_ && m_->on(); }
    void Reset() { lastFrom_ = kNoMove; held_ = false; heldMs_ = idleMs_ = outMs_ = 0; inReach_ = far_ = false; health_ = -1; state_ = IntentState::Off; counts_ = {}; table_.fill(1.f); }
    // Before the hands look. playing, cursor, clipFrom: the hands brain's (Brain::playing, cursor, clipFrom). Gives whether the move
    // playing is to be held (Brain::SetCommit); table() is then what each kind costs in that look.
    bool Before(const float* seen, bool playing, uint32_t cursor, uint32_t clipFrom) {
        table_.fill(1.f);
        float health = 0;
        for (int k = 1; k <= kParts; ++k) health += seen[kMyHealth + k];
        const bool hurt = health_ >= 0 && health_ - health >= kHurtLost;
        health_ = health;
        const uint8_t group = WeaponGroupOf(seen);
        if (on() && tune_.rise < 1.f && MeDown(seen) && m_->riseRows) { table_[size_t(RowKind::Rise)] = tune_.rise; ++counts_.rises; }
        const bool gassed = tune_.staminaGate && seen[15] > .001f && seen[15] < kLowStamina;
        far_ = on() && m_->approachP90 > 0 && m_->Far(seen);
        if (far_ && !gassed && tune_.close > 1.f && outMs_ > m_->approachP90) { table_[size_t(RowKind::Hang)] = tune_.close; ++counts_.closes; }
        const bool can = on() && Armed(seen) && !MeDown(seen) && m_->AttacksOf(group) >= kMinMoves;
        // clone_intercept: where the foe will be a swing's start from now, against the player's reach measured the same way.
        const float dist = tune_.intercept ? PredMetres(seen) : FoeMetres(seen);
        inReach_ = can && !FoeDown(seen) && dist <= (tune_.intercept ? m_->PredReachOf(group) : m_->ReachOf(group));
        if (tune_.intercept && can && !FoeDown(seen)) {
            const bool plain = FoeMetres(seen) <= m_->ReachOf(group);
            if (inReach_ && !plain) ++counts_.early;
            if (!inReach_ && plain) ++counts_.late;
        }
        // intent_breaks: the foe of a standing attack went down, got clear away, or flanked behind (> 100 deg); drop the hold and turn to it.
        const bool gone = tune_.breaks && held_ && !heldDowned_ && (FoeDown(seen) || dist > kMoveReachM + kHoldLeaveM || std::fabs(FoeBearingDeg(seen)) > 100.f);
        if (held_ && (!can || hurt || !playing || gone)) { held_ = false; ++counts_.dropped; if (gone) ++counts_.broken; else if (hurt && can && playing) ++counts_.hurt; }
        if (!can) { state_ = IntentState::Off; idleMs_ = 0; return false; }
        if (!held_ && playing) {   // the clip playing has run into the start of a move: that one is held from here
            const Attack* mv = m_->AttackOf(RowAt(cursor));
            if (mv && mv->from != lastFrom_ && mv->from >= clipFrom && cursor >= mv->from && cursor < mv->to) Hold(*mv);
        }
        if (held_) { state_ = IntentState::Held; return true; }
        const bool inDownRange = FoeMetres(seen) <= kWalkOffM && (!m_->downAimOn || Attacks::DownTargetDist(seen, m_->downBias) <= m_->downStrikeM);
        const float down = FoeDown(seen) && inDownRange ? 1.f + (tune_.finish - 1.f) * m_->finishShare : 1.f;
        if (down > 1.f) {
            for (int k = 0; k < kRowKinds; ++k) if (RowKind(k) != RowKind::DownStart) table_[size_t(k)] = down;
            state_ = IntentState::Finish;
            return false;
        }
        table_[size_t(RowKind::Mid)] = table_[size_t(RowKind::DownMid)] = tune_.mid;
        state_ = IntentState::Calm;
        const float p50 = m_->IdleP50Of(group), p90 = m_->IdleP90Of(group);
        if (inReach_ && !gassed && idleMs_ > p50 && p90 > p50) {
            const float ramp = std::min(1.f, (idleMs_ - p50) / (p90 - p50));
            const float more = idleMs_ >= p90 ? tune_.force : 1.f + tune_.urge * ramp;
            for (int k = 0; k < kRowKinds; ++k) if (!IsStart(RowKind(k))) table_[size_t(k)] *= more;
            state_ = idleMs_ >= p90 ? IntentState::Forced : IntentState::Urge;
        }
        return false;
    }
    // After the hands look: began (the look began a new move) at `cursor`. A move begun at its start is held to its end.
    void After(bool began, bool playing, uint32_t cursor) {
        if (!on() || held_ || !began || !playing) return;
        const uint32_t row = RowAt(cursor);
        const RowKind k = m_->KindOf(row);
        if (IsMid(k)) { ++counts_.enteredMid; return; }
        const Attack* mv = m_->AttackOf(row);
        if (!mv || !IsStart(k) || state_ == IntentState::Off) return;
        if (state_ == IntentState::Forced) ++counts_.forced;
        if (state_ == IntentState::Finish) ++counts_.finishes;
        Hold(*mv);
    }
    // Each frame, after the hands step. Gives whether the hold goes on.
    bool Step(float dtMs, bool playing, uint32_t cursor) {
        outMs_ = far_ ? outMs_ + dtMs : 0;
        if (held_) {
            heldMs_ += dtMs;
            if (!playing || cursor >= to_ || heldMs_ >= kHoldMostMs) { held_ = false; ++counts_.whole; idleMs_ = 0; }
            else idleMs_ = 0;
            return held_;
        }
        const Attack* mv = playing && m_ ? m_->AttackOf(RowAt(cursor)) : nullptr;
        const bool other = playing && db_ && !mv && cursor < db_->samples() && (db_->sample(cursor).buttons & kOtherAttacks);
        if (other && inReach_) counts_.otherMs += dtMs;
        if (mv || other) idleMs_ = 0;   // a move under way, held or not, or a kick, grab or thrust
        else if (inReach_) idleMs_ += dtMs;
        else idleMs_ = 0;
        return false;
    }
    // Lets go of the move held: the clone is stopped, down or gone.
    void Drop() { if (held_) { held_ = false; ++counts_.dropped; } }
    const float* table() const { return table_.data(); }
    bool held() const { return held_; }
    IntentState state() const { return state_; }
    float idleMs() const { return idleMs_; }
    float outMs() const { return outMs_; }
    const IntentCounts& counts() const { return counts_; }
    void ClearCounts() { counts_ = {}; }
    const Attacks* moves() const { return m_; }
    // The last row starting at or before a sample.
    uint32_t RowAt(uint32_t sample) const {
        if (!db_ || !db_->rows()) return kNoMove;
        uint32_t lo = 0, hi = db_->rows();
        while (lo + 1 < hi) { const uint32_t mid = (lo + hi) / 2; (db_->start(mid) <= sample ? lo : hi) = mid; }
        return lo;
    }
private:
    void Hold(const Attack& mv) { held_ = true; heldDowned_ = mv.downed; heldMs_ = 0; to_ = mv.to; lastFrom_ = mv.from; ++counts_.begun; idleMs_ = 0; }
    const Db* db_ = nullptr;
    const Attacks* m_ = nullptr;
    IntentTune tune_;
    std::array<float, kRowKinds> table_{};
    bool held_ = false, inReach_ = false, heldDowned_ = false, far_ = false;
    float heldMs_ = 0, idleMs_ = 0, outMs_ = 0, health_ = -1;   // outMs_: out of reach (Attacks::Far) this long
    uint32_t to_ = 0, lastFrom_ = kNoMove;   // lastFrom_: the move held last, never held twice in a row
    IntentState state_ = IntentState::Off;
    IntentCounts counts_;
};

}  // namespace hsm::clone
