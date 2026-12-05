// balance_guard (0.7.4): the clone must not throw its own legs out from under it. Willie_BP drops a fighter whose Crouched Height
// over its scale sinks to 60..85 while it is slow (decomp :18755), and its knees give (Kneel Falling, :27091) sooner the further its
// root is dislocated. Clips cut every 200 ms can reverse its keys several times in a second (S+D, D, S+A, S under a heavy polearm's
// swing): the capsule is yanked back and forth and Movement Dislocation reaches 44-49. The falls logged that way came with tonus +
// consciousness already down (122-150 of 200), which loosens the knees' threshold, so the reversals are a likely part of the cause,
// not shown to be all of it: this is a mitigation. When its root goes far off (Movement Dislocation over kWhipCm) or low (Crouched
// Height over its scale under kLowRoot), for kSteadyMs a step the opposite way of the last one (forward against back, left against
// right, by the keys or the move axes) is not played, and neither is Run, so its legs can come back under it. Only on going off:
// a root that stays low (hurt, a low stance) is guarded once, never held from stepping back or running for good. Fallen or
// crouched: nothing is changed. The thresholds are chosen against the logged falls, not read from the game.
// Pure logic. Unit-tested in test_hsm_clone_balance.cpp.
#pragma once
#include "hsm_protocol.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hsm::clone {

constexpr float kWhipCm = 30.f, kLowRoot = 65.f, kSteadyMs = 250.f;

class BalanceGuard {
public:
    // dislocationCm: VSize(Movement Dislocation). rootHeight: Crouched Height over the scale. afterCut: true only right after a
    // clip cut, so intentional whips / Run+Jump launches inside an unbroken recorded clip are never stripped.
    void Step(float dislocationCm, float rootHeight, bool crouched, bool fallen, float dtMs, uint32_t& buttons, float& forward, float& right, bool afterCut = true) {
        allMs_ += dtMs; sinceMs_ = std::min(sinceMs_ + dtMs, 1e9f);
        if (fallen || crouched) { ms_ = 0; wasOff_ = false; Remember(buttons, forward, right); return; }
        const bool off = dislocationCm > kWhipCm || rootHeight < kLowRoot;
        if (off && !wasOff_ && afterCut) { ++spells_; ms_ = kSteadyMs; }   // going off right after a clip cut: kSteadyMs, once
        wasOff_ = off;
        if (ms_ > 0) {
            ms_ -= dtMs;
            guardedMs_ += dtMs;
            bool changed = false;
            changed |= Hold(buttons, forward, lastF_, uint32_t(Action::KeyForward), uint32_t(Action::KeyBack));
            changed |= Hold(buttons, right, lastR_, uint32_t(Action::KeyRight), uint32_t(Action::KeyLeft));
            const uint32_t run = 1u << uint32_t(Action::Run);
            const uint32_t jump = 1u << uint32_t(Action::Jump);
            if ((buttons & run) && !(buttons & jump)) { buttons &= ~run; changed = true; }   // never kill Run during a jump launch
            if (changed) { ++held_; sinceMs_ = 0; }
        }
        Remember(buttons, forward, right);
    }
    void Reset() { ms_ = 0; lastF_ = lastR_ = 0; wasOff_ = false; sinceMs_ = 1e9f; }
    bool active() const { return ms_ > 0; }       // guarding now
    float sinceMs() const { return sinceMs_; }    // since it last held a step or Run back (a fall's line); 1e9: never
    uint32_t spells() const { return spells_; }   // times its root went far off or low
    uint32_t held() const { return held_; }       // frames a reversed step or Run was not played
    float guardedShare() const { return allMs_ > 0 ? guardedMs_ / allMs_ : 0.f; }   // of the time since ResetCounts
    void ResetCounts() { spells_ = held_ = 0; guardedMs_ = allMs_ = 0; }
private:
    // -1, 0 or 1: which way the keys (or, with none, the axis) step along one line.
    static int Way(uint32_t buttons, float axis, uint32_t plus, uint32_t minus) {
        const int k = int((buttons >> plus) & 1) - int((buttons >> minus) & 1);
        if (k) return k;
        return axis > .1f ? 1 : axis < -.1f ? -1 : 0;
    }
    static bool Hold(uint32_t& buttons, float& axis, int last, uint32_t plus, uint32_t minus) {
        const int way = Way(buttons, axis, plus, minus);
        if (!last || !way || way == last) return false;
        buttons &= ~((1u << plus) | (1u << minus));
        axis = 0;
        return true;
    }
    void Remember(uint32_t buttons, float forward, float right) {
        const int f = Way(buttons, forward, uint32_t(Action::KeyForward), uint32_t(Action::KeyBack));
        const int r = Way(buttons, right, uint32_t(Action::KeyRight), uint32_t(Action::KeyLeft));
        if (f || ms_ <= 0) lastF_ = f;   // while guarded, a pause keeps the last way: S, nothing, W is still a reversal
        if (r || ms_ <= 0) lastR_ = r;
    }
    float ms_ = 0, guardedMs_ = 0, allMs_ = 0, sinceMs_ = 1e9f;
    bool wasOff_ = false;
    int lastF_ = 0, lastR_ = 0;
    uint32_t spells_ = 0, held_ = 0;
};

}  // namespace hsm::clone
