// keep_guard (docs/CLONE.md): guards held across a cut, plus splice protection against accidental thrusts, offhand drops, and
// weapon hand-swaps. Willie_BP's guard handlers (build 26820056, decomp Willie_BP.cpp 17716-17755 left, 17926-18012 right) act on
// each press and release: a press counts towards Times Pressed R/L, which resets on a 0.5 s RetriggerableDelay (LatentResume_L1bf5e
// / L1bf80), so two presses within 0.5 s fire Thrust R/L(); a release plays Weapon Skill Up, flips R Hand Toggle and shoots a ranged
// weapon. Holding Left Guard without Right Guard on a two-handed weapon (Willie_BP.cpp 25773-25787) switches to a one-handed grip
// and calls Break L Constraint(), detaching the offhand from the shaft. SwapHands (Willie_BP.cpp 17491-17523) fires Polearm Hands
// Switch() or a 0.5-1.0 s weapon-swap animation on release.
// Three rules keep clip cuts from firing inputs the player never made:
//   1. Bridge drops at a cut for kGuardBridgeMs, and block a new rising edge after a cut while within kGuardDoubleTapMs (520 ms) of
//      the hand's last press, so a clip boundary never manufactures a double-click thrust (real double-taps inside one clip stay).
//   2. Within kOffhandCutMs of a cut, while both the clone and the recorded moment hold a two-handed weapon with the offhand
//      attached, suppress Left Guard alone (L >= kGuardUp while R < kGuardUp) so a cut never detaches the offhand. Only near a
//      cut: a player's own Left Guard alone (a one-hand switch, or half-swording with the game's Classic Half Swording toggle,
//      which keeps both hands on) plays as recorded once the clip has gone on that long.
// Rules 1-3 are splice_guards= (on unless 0, with keep_guard); keep_guard alone is the bridge as before 0.7.4-beta3.
//   3. SwapHands plays only from its recorded press start (never a mid-press tail at a cut) with a kSwapCooldownMs cooldown.
// Pure logic. Unit-tested in test_hsm_clone_guard.cpp.
#pragma once
#include <cstdint>

namespace hsm::clone {

constexpr float kGuardBridgeMs = 150.f;
constexpr float kGuardDoubleTapMs = 520.f;   // Willie_BP Times Pressed R/L reset is 0.5 s (+20 ms frame margin)
constexpr float kGuardUp = .5f;              // the game's press threshold
constexpr float kSwapCooldownMs = 1000.f;    // minimum gap between replayed SwapHands presses
constexpr float kOffhandCutMs = 500.f;       // rule 2 holds this long after a cut (past kGuardBridgeMs, when a dropped R lets go)

class GuardBridge {
public:
    // One frame of one guard (0 right, 1 left): v as the brain plays it, cut: a new move began since the last frame.
    // taps: rule 1 (splice_guards); false gives the bridge alone.
    float Step(int hand, float v, float dtMs, bool cut, bool taps = true) {
        Hand& h = hands_[hand & 1];
        if (h.sincePressMs < kGuardDoubleTapMs) h.sincePressMs += dtMs;
        if (cut) h.cutSincePress = true;
        if (v >= kGuardUp) {
            if (h.leftMs > 0) ++kept_;   // the new moment raised it again in time: no release was seen
            if (!h.up && h.leftMs <= 0) {
                if (taps && h.cutSincePress && h.sincePressMs < kGuardDoubleTapMs) {
                    ++thrustBlocked_;   // a cut would look like a second press within 0.5 s: wait for Times Pressed to reset
                    return 0.f;
                }
                h.sincePressMs = 0;
                h.cutSincePress = false;
            }
            h.leftMs = 0; h.up = true; h.last = v;
            return v;
        }
        if (cut && h.up && h.leftMs <= 0) h.leftMs = kGuardBridgeMs;   // dropped at the cut: held a moment
        if (h.leftMs > 0) {
            h.leftMs -= dtMs;
            if (h.leftMs > 0) return h.last;
            h.leftMs = 0; ++letGo_;   // not raised again: the release plays, late by the bridge
        }
        h.up = false;
        return v;
    }
    // Two-handed offhand protection: if the clone has its offhand on the shaft (seenOffhand) and the recorded moment being played
    // also held it two-handed (recOffhand), Left Guard alone (L >= kGuardUp while R < kGuardUp) would call Break L Constraint().
    // sinceCutMs: since the clone last cut to another moment; past kOffhandCutMs the recording's own Left Guard plays.
    void ProtectOffhand(float& guardR, float& guardL, bool seenOffhand, bool recOffhand, float sinceCutMs) {
        if (sinceCutMs < kOffhandCutMs && seenOffhand && recOffhand && guardR < kGuardUp && guardL >= kGuardUp) {
            guardL = 0.f;
            hands_[1].up = false;
            hands_[1].leftMs = 0;
            ++offhandKept_;
        }
    }
    void Reset() { hands_[0] = hands_[1] = Hand{}; }
    void ResetCounts() { kept_ = letGo_ = thrustBlocked_ = offhandKept_ = 0; }
    uint32_t kept() const { return kept_; }                   // drops at a cut the game never saw
    uint32_t letGo() const { return letGo_; }                 // drops at a cut played late
    uint32_t thrustBlocked() const { return thrustBlocked_; } // cut re-presses held back past 0.5 s
    uint32_t offhandKept() const { return offhandKept_; }     // solo Left Guard suppressed to keep 2H offhand
private:
    struct Hand { bool up = false, cutSincePress = false; float last = 0, leftMs = 0, sincePressMs = kGuardDoubleTapMs; };
    Hand hands_[2];
    uint32_t kept_ = 0, letGo_ = 0, thrustBlocked_ = 0, offhandKept_ = 0;
};

// Guard on Action::SwapHands: only play whole presses from their recorded start (never a mid-press tail at a cut), with a cooldown,
// and never replay a normal-grip polearm hand-switch while the clone is in Alt Grip (Willie_BP.cpp:17502-17508: R Alt Grip sends
// SwapHands into the full Swapping weapons branch, leaving the right hand empty instead of calling Polearm Hands Switch()).
class SwapGuard {
public:
    void Reset() { leftMs_ = 0; cooldownMs_ = 0; played_ = hidden_ = altBlocked_ = 0; }
    void Release() { leftMs_ = 0; }
    uint32_t Filter(uint32_t buttons, uint32_t swapBit, float riseMs, float dtMs, bool altMismatch = false) {
        if (cooldownMs_ > 0) cooldownMs_ = cooldownMs_ > dtMs ? cooldownMs_ - dtMs : 0;
        bool on = false;
        if (leftMs_ > dtMs * .5f) {
            on = true;
            leftMs_ -= dtMs;
        } else {
            leftMs_ = 0;
            if (riseMs > 0) {
                if (altMismatch) ++altBlocked_;
                else if (cooldownMs_ > 0) ++hidden_;
                else { on = true; leftMs_ = riseMs - dtMs; cooldownMs_ = kSwapCooldownMs; ++played_; }
            } else if (buttons & swapBit) {
                ++hidden_;   // mid-press tail at a cut: never play
            }
        }
        return on ? (buttons | swapBit) : (buttons & ~swapBit);
    }
    uint32_t played() const { return played_; }
    uint32_t hidden() const { return hidden_; }
    uint32_t altBlocked() const { return altBlocked_; }
private:
    float leftMs_ = 0, cooldownMs_ = 0;
    uint32_t played_ = 0, hidden_ = 0, altBlocked_ = 0;
};

}  // namespace hsm::clone
