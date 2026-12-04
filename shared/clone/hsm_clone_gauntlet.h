// The lab gauntlet (lab_gauntlet=, after 0.7.4-beta1): unattended rounds of Fetch fighting for you (the pilot, pilot_rounds=next),
// started and stopped by an arrow-key code so the menu stays as it is for players. Each round's figures go to Fetch.gauntlet.csv,
// one row a round, for holding two settings (blind_ab=) against each other in the game's own physics, which the offline lab
// cannot. docs/CLONE.md, "Lab gauntlet". tools/lab_compare.py reads the CSV and the clone_seat recordings.
// Pure logic: the code, the self-fall rule, the round's tally, the CSV row and when a round is over. Unit-tested in
// test_hsm_clone_gauntlet.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace hsm::clone {

// ---- the code: Up Up Down Down Left Right Left Right, each key within kCheatGapMs of the one before ----

enum class Arrow : uint8_t { Up, Down, Left, Right };
inline constexpr Arrow kCheat[8] = {Arrow::Up, Arrow::Up, Arrow::Down, Arrow::Down, Arrow::Left, Arrow::Right, Arrow::Left, Arrow::Right};
inline constexpr uint64_t kCheatGapMs = 2000;   // a slower key starts again: the menu's arrows are never taken for the code

class CheatCode {
public:
    // An arrow pressed at nowMs. True when it ends the code (which then starts again from nothing).
    bool Feed(Arrow a, uint64_t nowMs) {
        if (n_ && nowMs - last_ > kCheatGapMs) n_ = 0;
        last_ = nowMs;
        if (n_ == keys_.size()) { std::copy(keys_.begin() + 1, keys_.end(), keys_.begin()); --n_; }
        keys_[n_++] = a;
        if (n_ < keys_.size() || !std::equal(keys_.begin(), keys_.end(), kCheat)) return false;
        n_ = 0;
        return true;
    }
    void Reset() { n_ = 0; }
private:
    std::array<Arrow, 8> keys_{};
    size_t n_ = 0;
    uint64_t last_ = 0;
};

// ---- a fall the fighter brought on itself ----

inline constexpr float kSelfFallHp = 80.f;   // fallen with more health than this: no blow took it down (the handoff's "self-fall")
inline bool SelfFall(float health) { return std::isfinite(health) && health > kSelfFallHp; }

// ---- one round's figures ----

// A life of the pilot, as ClonePlayer's LifeResult says it. life: its number, which goes on across the rounds of a gauntlet
// (ClonePlayer::Continue), so a life is never counted twice; 0: none yet.
struct GauntletLife {
    uint32_t life = 0, moves = 0, selfFalls = 0, disarms = 0, jolts = 0;
    int side = -1;   // blind_ab: 0 off, 1 on, -1 none
    float seconds = 0, dealt = 0, taken = 0, axisDropped = 0;
    float lockedShare = 0, reachShare = 0, pickCost = 0;   // 0 to 1 of the life (pickCost: its looks' mean cost)
};

struct GauntletRound {
    uint32_t round = 0, lives = 0, selfFalls = 0, disarms = 0, jolts = 0;
    int side = -1;   // -1 none, 0 off, 1 on, 2 lives of both sides
    bool won = false;
    float seconds = 0, dealt = 0, taken = 0, axisDropped = 0, avgMoveMs = 0, camLockPct = 0, inReachPct = 0, pickCost = 0;
};

// The lives of a round summed: counts added up, shares weighted by each life's time.
class GauntletTally {
public:
    // False when the life was taken already (or is none): a loss's life is said when the pilot goes down, and asked for again
    // after Stop at the round's end, which is how a win's life (said only by Stop) is never missed.
    bool Add(const GauntletLife& l) {
        if (l.life == 0 || l.life <= lastLife_) return false;
        lastLife_ = l.life;
        r_.side = r_.lives == 0 ? l.side : r_.side == l.side ? r_.side : 2;
        ++r_.lives;
        r_.selfFalls += l.selfFalls; r_.disarms += l.disarms; r_.jolts += l.jolts;
        r_.seconds += l.seconds; r_.dealt += l.dealt; r_.taken += l.taken; r_.axisDropped += l.axisDropped;
        moves_ += l.moves;
        const float s = std::max(l.seconds, 0.f);
        locked_ += l.lockedShare * s; reach_ += l.reachShare * s; cost_ += l.pickCost * s;
        return true;
    }
    uint32_t lives() const { return r_.lives; }
    // Lives up to this one are not the gauntlet's: what Fight for me said before it started (its lives go on from there).
    void Skip(uint32_t life) { lastLife_ = std::max(lastLife_, life); }
    // The round's row; the tally then starts the next round (the lives already taken stay taken).
    GauntletRound Take(uint32_t round, bool won) {
        GauntletRound out = r_;
        out.round = round; out.won = won;
        const float s = r_.seconds;
        out.avgMoveMs = moves_ ? 1000.f * s / float(moves_) : 0.f;
        out.camLockPct = s > 0 ? 100.f * locked_ / s : 0.f;
        out.inReachPct = s > 0 ? 100.f * reach_ / s : 0.f;
        out.pickCost = s > 0 ? cost_ / s : 0.f;
        r_ = GauntletRound{}; moves_ = 0; locked_ = reach_ = cost_ = 0;
        return out;
    }
    void Reset() { *this = GauntletTally{}; }
private:
    GauntletRound r_;
    uint32_t lastLife_ = 0, moves_ = 0;
    float locked_ = 0, reach_ = 0, cost_ = 0;
};

inline const char* GauntletSide(int side) { return side == 0 ? "off" : side == 1 ? "on" : side == 2 ? "both" : ""; }

// Fetch.gauntlet.csv: run is the gauntlet's start time (several runs go into one file), then the handoff's columns in its order.
inline std::string GauntletCsvHeader() {
    return "run,round,side,won,duration_s,dmg_dealt,dmg_taken,self_falls,disarms,axis_dropped,avg_move_ms,cam_lock_pct,in_reach_pct,jolts,pick_cost\r\n";
}
inline std::string GauntletCsvRow(const std::string& run, const GauntletRound& r) {
    char b[320];
    std::snprintf(b, sizeof b, "%s,%u,%s,%d,%.1f,%.2f,%.2f,%u,%u,%.0f,%.0f,%.1f,%.1f,%u,%.3f\r\n", run.c_str(), r.round, GauntletSide(r.side),
                  r.won ? 1 : 0, double(r.seconds), double(r.dealt), double(r.taken), r.selfFalls, r.disarms, double(r.axisDropped),
                  double(r.avgMoveMs), double(r.camLockPct), double(r.inReachPct), r.jolts, double(r.pickCost));
    return b;
}

// ---- when a round is over ----

inline constexpr float kGauntletNoLevelS = 20.f;    // the round is over but no next level comes: it is stuck
inline constexpr float kGauntletRoundMaxS = 600.f;  // one round this long: something holds it
inline constexpr float kGauntletRunOverS = 2.f;     // the menu says the run is over this long (the game's round count may lag it)

enum class GauntletDo : uint8_t { Wait, Row, RowStop };
enum class GauntletWhy : uint8_t { None, Round, RunOver, NoLevel, TooLong };
inline const char* GauntletWhyText(GauntletWhy w) {
    switch (w) {
        case GauntletWhy::Round: return "the round ended";
        case GauntletWhy::RunOver: return "the game ended the run (the menu offers the reward or the tavern)";
        case GauntletWhy::NoLevel: return "the round ended but no next level came in 20 s";
        case GauntletWhy::TooLong: return "a round went on for 10 minutes";
        default: return "";
    }
}

// What the game shows this tick. over: the pilot's round has ended (Pilot::roundOver); runOver: the next-fight menu offers no next
// fight (said for kGauntletRunOverS before it counts); nextLevel: a level came in after the round ended; paused: the game's pause
// menu or Fetch's menu is open.
struct GauntletSeen { bool over = false, runOver = false, nextLevel = false, paused = false; };
struct GauntletStep { GauntletDo what = GauntletDo::Wait; GauntletWhy why = GauntletWhy::None; };

class GauntletWatch {
public:
    void Reset() { roundS_ = overS_ = runS_ = 0; }
    // dt: game seconds since the last tick. Paused time counts for nothing, so a menu left open never ends a gauntlet.
    GauntletStep Step(const GauntletSeen& s, float dt) {
        if (s.nextLevel) { Reset(); return {GauntletDo::Row, GauntletWhy::Round}; }
        if (s.paused || !std::isfinite(dt) || dt < 0) return {};
        roundS_ += dt;
        overS_ = s.over ? overS_ + dt : 0.f;
        runS_ = s.runOver ? runS_ + dt : 0.f;
        if (runS_ >= kGauntletRunOverS) { Reset(); return {GauntletDo::RowStop, GauntletWhy::RunOver}; }
        if (overS_ > kGauntletNoLevelS) { Reset(); return {GauntletDo::RowStop, GauntletWhy::NoLevel}; }
        if (roundS_ > kGauntletRoundMaxS) { Reset(); return {GauntletDo::RowStop, GauntletWhy::TooLong}; }
        return {};
    }
private:
    float roundS_ = 0, overS_ = 0, runS_ = 0;
};

// ---- the run ----

inline constexpr int kGauntletDefault = 40, kGauntletMost = 1000;
// lab_gauntlet=: 0 turns the code off; else the rounds, at most kGauntletMost.
inline int GauntletRounds(int ini) { return ini <= 0 ? 0 : std::min(ini, kGauntletMost); }

class Gauntlet {
public:
    void Start(int target) { on_ = target > 0; target_ = uint32_t(std::max(target, 0)); done_ = 0; }
    void Stop() { on_ = false; }
    bool on() const { return on_; }
    uint32_t done() const { return done_; }
    uint32_t target() const { return target_; }
    uint32_t current() const { return std::min(done_ + 1, target_); }   // the round being fought
    // A round's row is written. True when that was the last.
    bool RoundDone() { ++done_; return done_ >= target_; }
    // The HUD's line. stopKey: the pilot key's name (empty: the code alone stops it).
    std::string Status(const std::string& stopKey) const {
        char b[96];
        std::snprintf(b, sizeof b, "LAB GAUNTLET: %u/%u - %s stops", current(), target_, stopKey.empty() ? "the code" : stopKey.c_str());
        return b;
    }
private:
    bool on_ = false;
    uint32_t target_ = 0, done_ = 0;
};

// ---- clone_seat file names ----

// Clones/seat/<stem>.seat.hsmclone: a pilot's gets "-pilot" (a clone of the same recording keeps its own), and with blind_ab each
// side its own file ("-<key>-off", "-<key>-on") so tools/lab_compare.py scores each side against the player. The suffix is
// kept whole within the name's 32 characters (hsm_clone.h kMaxName): the name gives way, never the side.
inline std::string SeatStem(const std::string& stem, bool pilot, const std::string& blindKey, int side) {
    std::string suffix = pilot ? "-pilot" : "";
    if (!blindKey.empty() && side >= 0) {
        std::string key;
        for (char c : blindKey) if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') key.push_back(c);
        if (key.size() > 16) key.resize(16);
        suffix += "-" + key + (side ? "-on" : "-off");
    }
    std::string base = stem.empty() ? "Player" : stem;
    const size_t room = suffix.size() < 32 ? 32 - suffix.size() : 0;
    if (base.size() > room) base.resize(room);
    return base + suffix;
}

}  // namespace hsm::clone
