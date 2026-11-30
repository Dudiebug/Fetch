// clone_target (docs/CLONE.md, "Whom it fights"): with other fighters in the fight (duel=0), which of them the clone fights. Its
// recording's foe is the nearest fighter (the recorder re-picks it twice a second); which of several its player went for is not
// learned from it here, so this is a rule to choose by, and the clone then plays its player's moves against that one.
//   player   you, always (as before)
//   nearest  the nearest fighter standing
//   threat   the one most dangerous to it now: near, facing it, armed
//   weakest  the one with the least health left, nearer ones first among like ones
// It sticks with a choice: another has to be clearly better for a second before it turns to that one, and a fighter on the
// ground is picked only when none is standing. Pure logic; client/Fetch gathers the fighters and binds the one picked.
// Unit-tested in test_hsm_clone_target.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

enum class TargetRule : uint8_t { Player, Nearest, Threat, Weakest };
constexpr float kTargetSwitchMs = 1000.f;   // another must be clearly better this long before the clone turns to it
constexpr float kTargetMargin = .15f;       // clearly: by this much of the score's scale (each rule's score runs about 0 to 1)
constexpr float kTargetEveryMs = 250.f;     // how often the client gathers the fighters

inline bool ParseTargetRule(const std::string& s, TargetRule& out) {
    if (s.empty() || s == "player" || s == "0") out = TargetRule::Player;
    else if (s == "nearest") out = TargetRule::Nearest;
    else if (s == "threat") out = TargetRule::Threat;
    else if (s == "weakest") out = TargetRule::Weakest;
    else return false;
    return true;
}
inline const char* TargetRuleName(TargetRule r) {
    switch (r) {
        case TargetRule::Nearest: return "nearest";
        case TargetRule::Threat: return "threat";
        case TargetRule::Weakest: return "weakest";
        default: return "player";
    }
}

// A fighter the clone could fight. id: the caller's, to know it again. facing: the cosine of the angle between where it faces
// and the way to the clone (1: straight at it). health: 0 to 1.
struct Candidate { uint32_t id = 0; float metres = 0, facing = 0, health = 1; bool armed = false, down = false, player = false; };

// How good a target each is by the rule: higher is better.
inline float TargetScore(TargetRule rule, const Candidate& c) {
    const float closeness = 1.f / (1.f + std::max(0.f, c.metres) / 3.f);   // 1 touching, .5 at 3 m
    switch (rule) {
        case TargetRule::Nearest: return closeness;
        case TargetRule::Threat: return closeness * (.4f + .6f * std::max(0.f, c.facing)) * (c.armed ? 1.f : .6f);
        case TargetRule::Weakest: return (1.f - std::clamp(c.health, 0.f, 1.f)) * .8f + closeness * .2f;
        default: return c.player ? 1.f : 0.f;
    }
}

class TargetPicker {
public:
    explicit TargetPicker(TargetRule rule = TargetRule::Player) : rule_(rule) {}
    TargetRule rule() const { return rule_; }
    void Reset() { have_ = false; better_ = 0; betterMs_ = 0; switches_ = 0; }
    // From the fighters now (not the clone), `ms` since the last call: the index of the one to fight, -1 with none. switched():
    // whether this call turned to another.
    int Pick(const std::vector<Candidate>& c, float ms) {
        switched_ = false;
        if (c.empty()) { have_ = false; return -1; }
        bool anyUp = false;
        for (const Candidate& x : c) anyUp = anyUp || !x.down;
        auto allowed = [&](const Candidate& x) { return !anyUp || !x.down; };
        const TargetRule by = rule_ == TargetRule::Player ? TargetRule::Nearest : rule_;   // player: you, else the nearest
        int best = -1, cur = -1;
        for (int i = 0; i < int(c.size()); ++i) {
            if (have_ && c[size_t(i)].id == id_) cur = i;
            if (!allowed(c[size_t(i)])) continue;
            if (best < 0 || TargetScore(by, c[size_t(i)]) > TargetScore(by, c[size_t(best)])) best = i;
        }
        if (best < 0) best = 0;
        if (rule_ == TargetRule::Player) {   // you, when you are there
            for (int i = 0; i < int(c.size()); ++i) if (c[size_t(i)].player) best = i;
        }
        // The one it has, unless it is gone, or down with another standing, or another has been clearly better a while.
        if (cur >= 0 && allowed(c[size_t(cur)]) && cur != best) {
            const float gain = TargetScore(by, c[size_t(best)]) - TargetScore(by, c[size_t(cur)]);
            if (gain > kTargetMargin && c[size_t(best)].id == better_) betterMs_ += ms;
            else { better_ = gain > kTargetMargin ? c[size_t(best)].id : 0; betterMs_ = 0; }
            if (betterMs_ < kTargetSwitchMs && rule_ != TargetRule::Player) return cur;
        }
        if (cur >= 0 && cur == best) { better_ = 0; betterMs_ = 0; return cur; }
        switched_ = true;
        have_ = true; id_ = c[size_t(best)].id; better_ = 0; betterMs_ = 0; ++switches_;
        return best;
    }
    bool switched() const { return switched_; }
    uint32_t switches() const { return switches_; }
private:
    TargetRule rule_;
    bool have_ = false, switched_ = false;
    uint32_t id_ = 0, better_ = 0, switches_ = 0;
    float betterMs_ = 0;
};

inline std::string TargetLine(TargetRule rule, const Candidate& c) {
    char b[200];
    std::snprintf(b, sizeof b, "target (%s): now %s, %.1f m off, %s, %.0f%% health%s", TargetRuleName(rule), c.player ? "you" : "another fighter", double(c.metres),
                  c.armed ? "armed" : "unarmed", double(std::clamp(c.health, 0.f, 1.f)) * 100, c.down ? ", on the ground (none is standing)" : "");
    return b;
}

}  // namespace hsm::clone
