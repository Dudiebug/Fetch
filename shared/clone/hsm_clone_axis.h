// The game's limit on the mouse (axis_carry, docs/CLONE.md). Willie_BP's mouse handlers (build 26820056, decomp Willie_BP.cpp
// 17885 and 18029) take a frame's mouse axis times the fighter's Mouse Sesitivity times 0.75 and clamp it to -10..10 before the
// arms see it. When the player recorded, every frame of theirs went through that clamp, so a recorded sample past it moved
// their arm no further than the limit. The replay clone sums the samples a frame of its own covers, so at a frame rate lower
// than the recording's the sum can pass the limit where none of the samples did, and the game cuts what the sum adds.
// Two rules, both in the units Fetch hands the game (the axis times the sensitivity it plays at, before the game's 0.75):
// - MouseCap: one recorded sample is played no further than the limit, as the game played it (Brain::Step, before summing).
// - AxisCarry: a frame's sum past the limit is played up to it, and the rest on the next frames: at most one limit's worth is
//   carried, and what is still left after kCarryFrames frames is let go, so a turn is never played late by more than that.
// Pure logic. Unit-tested in test_hsm_clone_axis.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hsm::clone {

constexpr float kGameMouseClamp = 10.f, kGameMouseScale = .75f;
constexpr float kMouseCap = kGameMouseClamp / kGameMouseScale;   // the limit, on the axis times its sensitivity
constexpr int kCarryFrames = 2;

// The most of one sample's axis the game plays at sensitivity `sens` (no limit at a sensitivity that is not known).
inline float MouseCapAt(float sens) { return std::isfinite(sens) && sens > 0 ? kMouseCap / sens : INFINITY; }

class AxisCarry {
public:
    // One frame's axis, `v`; returns what the game is handed. limit: kMouseCap in the units of v.
    float Play(float v, float limit = kMouseCap) {
        if (!std::isfinite(v)) return v;
        const float total = v + carry_;
        const float out = std::clamp(total, -limit, limit);
        const float over = total - out;
        if (over == 0.f) { carry_ = 0; age_ = 0; return out; }
        ++over_;
        if (++age_ > kCarryFrames) { dropped_ += std::fabs(over); carry_ = 0; age_ = 0; return out; }
        carry_ = std::clamp(over, -limit, limit);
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

}  // namespace hsm::clone
