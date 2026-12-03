// tip_aim (docs/CLONE.md, "Aiming the tip"): a replay clone plays its player's mouse as recorded, so a swing goes where it went
// against the recording's foe, and against you, stood a little differently, it can pass over your head or wide of you. With
// tip_aim on, each look during a swing the clone compares where its weapon's tip is now with where the player's was against
// their foe's head in the moment it plays (TipTurnFor), and turns its camera a few degrees to close the gap, eased in and out
// (TipAim), so the same swing comes at your head as theirs came at their foe's. Replay stays first: the mouse is still the
// player's; only the camera is nudged, by at most kTipMostDeg. With the camera lock (clone_lock) holding the camera, the nudge
// adds to the lock's turn (0.7.1; before, tip_aim did nothing while locked): the lock faces the foe, as the game's did for
// the player, and the nudge aims the swing within that. Pure logic. Unit-tested in test_hsm_clone_tipaim.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace hsm::clone {

constexpr float kTipFromM = 2.5f;     // the foe nearer than this, now and in the moment played: a swing can reach
constexpr float kTipSwing = 1.f;      // the tip moving this fast (features' 400 uu/s) in the moment played: a swing
constexpr float kTipMostDeg = 8.f;    // tip_aim 1: the camera turned by at most this, each way
constexpr float kTipEaseMs = 120.f;   // how quickly the turn is taken up and let go
// Features: the fighter's weapon tip's place (x ahead, y right, z up) and movement; the foe's head's place.
constexpr int kMyTip = 0, kMyTipVel = 3, kFoeHead = 19, kMyArmed = 13;

struct TipTurn { bool on = false; float yaw = 0, pitch = 0; };
// The turn that would put the tip, now, where the recorded tip was against the recorded foe's head. seen: now; rec: the row
// played; strength: tip_aim. Off: not armed, not a swing, a foe out of reach now or then, or anything not finite.
inline TipTurn TipTurnFor(const float* seen, const float* rec, float strength) {
    TipTurn t;
    const float s = std::clamp(std::isfinite(strength) ? strength : 0.f, 0.f, 1.f);
    if (!(s > 0) || seen[kMyArmed] < .5f || rec[kMyArmed] < .5f) return t;
    if (!(FoeMetres(seen) < kTipFromM) || !(FoeMetres(rec) < kTipFromM)) return t;
    if (!(std::hypot(rec[kMyTipVel], rec[kMyTipVel + 1], rec[kMyTipVel + 2]) >= kTipSwing)) return t;
    float want[3], tip[3];
    for (int i = 0; i < 3; ++i) {
        want[i] = seen[kFoeHead + i] + (rec[kMyTip + i] - rec[kFoeHead + i]);   // the recorded tip, from the head now
        tip[i] = seen[kMyTip + i];
        if (!std::isfinite(want[i]) || !std::isfinite(tip[i])) return t;
    }
    const float wh = std::hypot(want[0], want[1]), th = std::hypot(tip[0], tip[1]);
    if (wh < .2f || th < .2f) return t;   // at the fighter's middle: no way to turn it
    const float yaw = (std::atan2(want[1], want[0]) - std::atan2(tip[1], tip[0])) * 57.29578f;
    const float pitch = (std::atan2(want[2], wh) - std::atan2(tip[2], th)) * 57.29578f;
    const float most = kTipMostDeg * s;
    t.on = true;
    t.yaw = std::clamp(std::remainder(yaw, 360.f) * s, -most, most);
    t.pitch = std::clamp(pitch * s, -most, most);
    return t;
}

// The camera's turn, eased towards the latest TipTurn (or back to none), and what it did.
class TipAim {
public:
    void Set(const TipTurn& t) {
        if (t.on && !want_.on) ++swings_;
        want_ = t;
        if (t.on) { sum_ += std::abs(t.yaw) + std::abs(t.pitch); ++aims_; }
    }
    void Step(float dtMs) {
        const float k = dtMs > 0 ? 1.f - std::exp(-dtMs / kTipEaseMs) : 0.f;
        yaw_ += ((want_.on ? want_.yaw : 0.f) - yaw_) * k;
        pitch_ += ((want_.on ? want_.pitch : 0.f) - pitch_) * k;
    }
    void Reset() { *this = TipAim(); }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    uint32_t swings() const { return swings_; }   // swings it turned for
    // For Fetch.log: what it did since the last Take.
    std::string Take() {
        char b[160];
        if (!aims_) std::snprintf(b, sizeof b, "tip aim: no swings in reach to aim");
        else std::snprintf(b, sizeof b, "tip aim: %u swings aimed, the camera turned %.1f degrees on average", swings_, double(sum_ / float(aims_)));
        swings_ = aims_ = 0; sum_ = 0;
        return b;
    }
private:
    TipTurn want_;
    float yaw_ = 0, pitch_ = 0, sum_ = 0;
    uint32_t swings_ = 0, aims_ = 0;
};

}  // namespace hsm::clone
