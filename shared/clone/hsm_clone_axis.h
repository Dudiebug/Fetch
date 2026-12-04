// The game's limit on the mouse (axis_carry, docs/CLONE.md). Willie_BP's mouse handlers (build 26820056, decomp Willie_BP.cpp
// 17885 and 18029) take a frame's mouse axis times the fighter's Mouse Sesitivity times 0.75 and clamp it to -10..10 before the
// arms see it. When the player recorded, every frame of theirs went through that clamp, so a recorded sample past it moved
// their arm no further than the limit. The replay clone sums the samples a frame of its own covers, so at a frame rate lower
// than the recording's the sum can pass the limit where none of the samples did, and the game cuts what the sum adds.
// Two rules, both in the units Fetch hands the game (the axis times the sensitivity it plays at, before the game's 0.75):
// - MouseCap: one recorded sample is played no further than the limit, as the game played it (Brain::Step, before summing).
// - AxisCarry: a frame's sum past the limit is played up to it, and the rest on the next frames: at most kCarryLimits limits'
//   worth is carried, and what is still left after kCarryFrames frames is let go, so a turn is never played late by more than
//   that. A frame turning the other way lets go of what is carried, so an old turn never fights a swing back (from 0.7.4: two
//   frames and one limit before let go 28% of a polearm player's turn at 60 frames a second).
// - AimPush (aim_overflow, from 0.7.4): while the fighter aims (Combat Stance or a hand active), what passes the limit goes
//   straight into the game's aim target, Aim Vector_0, as the game would have put it there: Willie_BP adds Axis Value X/Y * 0.75
//   each frame (decomp :23962), Axis Value being the axis * Mouse Sesitivity * 0.75, and keeps the target within kAimRadius.
// Pure logic. Unit-tested in test_hsm_clone_axis.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hsm::clone {

constexpr float kGameMouseClamp = 10.f, kGameMouseScale = .75f;
constexpr float kMouseCap = kGameMouseClamp / kGameMouseScale;   // the limit, on the axis times its sensitivity
constexpr int kCarryFrames = 6;
constexpr float kCarryLimits = 2.5f;
constexpr double kAimRadius = 90.0;
constexpr float kAimPerAxis = kGameMouseScale * kGameMouseScale;   // Aim Vector_0 per unit of the axis times its sensitivity

// The most of one sample's axis the game plays at sensitivity `sens` (no limit at a sensitivity that is not known).
inline float MouseCapAt(float sens) { return std::isfinite(sens) && sens > 0 ? kMouseCap / sens : INFINITY; }

class AxisCarry {
public:
    // One frame's axis, `v`; returns what the game is handed. limit: kMouseCap in the units of v.
    float Play(float v, float limit = kMouseCap) {
        if (!std::isfinite(v)) return v;
        if (carry_ != 0.f && v != 0.f && (carry_ > 0.f) != (v > 0.f)) { dropped_ += std::fabs(carry_); carry_ = 0; age_ = 0; }   // turned back
        const float total = v + carry_;
        const float out = std::clamp(total, -limit, limit);
        const float over = total - out;
        if (over == 0.f) { carry_ = 0; age_ = 0; return out; }
        ++over_;
        if (++age_ > kCarryFrames) { dropped_ += std::fabs(over); carry_ = 0; age_ = 0; return out; }
        carry_ = std::clamp(over, -kCarryLimits * limit, kCarryLimits * limit);
        dropped_ += std::fabs(over - carry_);
        carried_ += std::fabs(carry_);
        return out;
    }
    void Reset() { carry_ = 0; age_ = 0; }
    void ResetCounts() { over_ = 0; carried_ = dropped_ = 0; }
    uint32_t over() const { return over_; }        // frames whose sum passed the limit
    double carried() const { return carried_; }    // what was put off to a later frame
    double dropped() const { return dropped_; }    // what was let go
private:
    float carry_ = 0;
    int age_ = 0;
    uint32_t over_ = 0;
    double carried_ = 0, dropped_ = 0;
};

// aim_overflow: a frame's axes past the game's limit (overX, overY: the axis times its sensitivity, past kMouseCap) put into the aim
// target (x, y: Aim Vector_0), kept within kAimRadius as the game keeps it. Returns how far the target moved. kAimPerAxis is a
// floor: Willie_BP calls Update Aim from the mouse and gamepad axis handlers as well as ReceiveTick, so in game the target moves
// two or three times that a frame. This under-pushes, never over-pushes.
inline double PushAim(double& x, double& y, float overX, float overY) {
    const double x0 = x, y0 = y;
    x += double(overX) * kAimPerAxis; y += double(overY) * kAimPerAxis;
    const double len = std::sqrt(x * x + y * y);
    if (len > kAimRadius) { x *= kAimRadius / len; y *= kAimRadius / len; }
    return std::sqrt((x - x0) * (x - x0) + (y - y0) * (y - y0));
}

}  // namespace hsm::clone
