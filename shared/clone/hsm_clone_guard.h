// keep_guard (docs/CLONE.md): a guard held across a cut. Willie_BP's guard handlers (build 26820056, decomp Willie_BP.cpp
// 17926-18012 for the right) act on each press and release: a press counts towards Times Pressed, and two within 0.2 s fire
// Thrust R(); a release plays Weapon Skill Up, flips R Hand Toggle and shoots a ranged weapon. The replay clone cuts from one
// recorded moment to another, and when the new one begins with the guard down after one that held it up, and raises it
// again a moment later, the game sees a release and a press the player never made: a thrust, a toggle, a shot. Held for up to
// kGuardBridgeMs after a cut, a guard that the new moment raises again in that time is never seen to drop; one it does not
// raise is let go at the end, as the recording has it. A release within the clip (not at a cut) is always played.
// Pure logic. Unit-tested in test_hsm_clone_guard.cpp.
#pragma once
#include <cstdint>

namespace hsm::clone {

constexpr float kGuardBridgeMs = 150.f;
constexpr float kGuardUp = .5f;   // the game's press threshold

class GuardBridge {
public:
    // One frame of one guard (0 right, 1 left): v as the brain plays it, cut: a new move began since the last frame.
    float Step(int hand, float v, float dtMs, bool cut) {
        Hand& h = hands_[hand & 1];
        if (v >= kGuardUp) {
            if (h.leftMs > 0) ++kept_;   // the new moment raised it again in time: no release was seen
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
    void Reset() { hands_[0] = hands_[1] = Hand{}; }
    void ResetCounts() { kept_ = letGo_ = 0; }
    uint32_t kept() const { return kept_; }     // drops at a cut the game never saw
    uint32_t letGo() const { return letGo_; }   // drops at a cut played late
private:
    struct Hand { bool up = false; float last = 0, leftMs = 0; };
    Hand hands_[2];
    uint32_t kept_ = 0, letGo_ = 0;
};

}  // namespace hsm::clone
