// The rework of the replay clone (docs/CLONE.md, "The rework"): what it plays is still the player's own recorded input, and
// what changes is how the moment to play from is chosen and where the camera points. Each part has its own [fetch] setting, and
// with all of them off a Driver plays exactly as a Brain does.
//   lock         with a guard up the camera follows the game's lock-on rule, as the player's did (hsm_clone.h LockAim)
//   loose        the clone is told where the nearest weapon lies, and with empty hands that counts in the match
//   weapon_gate  a moment recorded with another weapon type than the one in hand (bare hands are a type) is not played
//   leave_out    going nowhere and waiting at a distance are not played (Out::Nowhere, Out::Waiting)
//   foe_cut      a clip ends where the recorder's foe became another fighter
//   hold_swing   a swing under way is harder to cut
//   split        the feet and the weapon each pick their own moment, the feet seeing a little of what the weapon does
//   vote         among the closest moments, the one most of them agree with
//   event_looks  it looks again at once when something happens
//   sharpness    kinds of move that paid in that kind of moment cost a little less
//   purpose      it has a purpose, chosen as the player chose, and plays moments of that purpose (hsm_clone_purpose.h)
//   sequence     a kind of move the player rarely made after the one just played costs a little more (hsm_clone_profile.h)
//   phases       a moment of another phase of the fight (fresh, even, ahead, behind, foe down) costs a little more (hsm_clone_habits.h)
//   habits       a move the player makes far more often in that kind of moment than elsewhere costs a little less there, when
//                the clone is in that kind of moment now (likewise)
//   feet_net     a small net trained as the clone loads says which way the feet go next; other footwork costs a little more
//                (hsm_clone_feetnet.h); 1 with rework=1 unless set, from 0.7.4-beta9
//   arena_edge   footwork that steps towards a wall or a drop near the clone costs more (hsm_clone_edge.h; the client looks)
//   path         a foe far off and out of sight is seen as if it stood along the game's own path to it (hsm_clone_path.h)
//   tip_aim      during a swing the camera turns a few degrees so the tip comes at the foe's head as the player's came at
//                theirs (hsm_clone_tipaim.h); with the camera lock on, on top of the lock's turn
//   keep_weapon  a grab press that would drop or sheathe what a hand holds is not played (hsm_clone_grab.h); on by default
//   axis_carry   a recorded sample's mouse plays no further than the game played it, and a frame's mouse past the game's
//                limit is played on the next frames instead of lost (hsm_clone_axis.h); on by default
//   aim_overflow with axis_carry, while the clone aims, the mouse past the game's limit goes into its aim target (PushAim)
//   keep_guard   a guard the clone held, dropped at a cut to another moment and raised again at once, is held over the cut,
//                so the game sees no release and press the player never made (hsm_clone_guard.h); on by default
//   combat_looks, recall_lives, hands_vel, std_weights, situ_weights: hsm_clone_aware.h
//   clone_intent whole swings, entered at their start and held to their end, on the player's own clock (hsm_clone_intent.h,
//                hsm_clone_moves.h); with a foe down and near, its finishing blows are picked more, as far as the player was
//                keen to finish; clone_finish=0 leaves that out. Not part of rework=1: in the lab it did not beat the clone
//                without it (docs/CLONE.md, "Whole swings, measured")
// Pure logic: client/Fetch reads the settings and feeds the game in and out; training/lab measures the same code.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_aware.h"
#include "hsm_clone_edge.h"
#include "hsm_clone_feetnet.h"
#include "hsm_clone_grab.h"
#include "hsm_clone_guard.h"
#include "hsm_clone_habits.h"
#include "hsm_clone_intent.h"
#include "hsm_clone_windup.h"
#include "hsm_clone_anticip.h"
#include "hsm_clone_rhythm.h"
#include "hsm_clone_profile.h"
#include "hsm_clone_purpose.h"
#include "hsm_clone_tipaim.h"
#include <cstdlib>
#include <string>

namespace hsm::clone {

struct Rework {
    bool lock = false, loose = false, weaponGate = false, leaveOut = false, foeCut = false, holdSwing = false;
    bool split = false, eventLooks = false, purpose = false;
    bool path = false;     // clone_path
    float vote = 0;        // 0 off; .5 is what the lab tried
    float sharpness = 0;   // 0 to 1
    float sequence = 0;    // 0 to 1
    float phases = 0;      // 0 to 1
    float habits = 0;      // 0 to 1
    float feetNet = 0;     // 0 to 1 (kFeetNetOn with rework unless set)
    float edge = 0;        // arena_edge: 0 to 1
    float tipAim = 0;      // tip_aim: 0 to 1
    float windup = 0;      // foe_windup: 0 to 1 (off unless set, 0.7.4)
    float anticipation = 0;   // anticipation: 0 to 1 (hsm_clone_anticip.h; kAnticipOn with rework unless set)
    float rhythm = 0;         // rhythm: 0 to 1 (hsm_clone_rhythm.h, 5 s macro-tempo brain + RhythmNet; kRhythmOn with rework unless set)
    float stay = 0;        // stay: what the row ahead of the move playing costs, kMinStay to 1; 0: kStay
    bool keepWeapon = false;   // keep_weapon (ReadRework has it on unless set to 0)
    bool axisCarry = false;    // axis_carry (likewise)
    bool aimOverflow = false;  // aim_overflow (likewise, from 0.7.4): with axis_carry, the mouse past the game's limit goes into its aim target (PushAim)
    bool keepGuard = false;    // keep_guard (likewise)
    bool spliceGuards = false; // splice_guards (likewise, with keep_guard): hsm_clone_guard.h rules 1-3
    bool combatLooks = false;  // combat_looks (likewise)
    bool swingFeet = false;    // swing_feet (likewise, from 0.7.4): a swing held whole holds the feet too, and plays its own clip's steps
    bool recallLives = false;  // recall_lives
    bool reachWeights = false; // reach_weights (with rework, from 0.7.4): the foe's place, head and tip count more, guards and Run less (ReachWeigh)
    bool gripWeights = false;  // grip_weights (with rework, from 0.7.4): the hands match the fighter's own grip (offhand, alt grip, mordhau)
    bool combatAware = false;  // combat_aware (with rework): match weapon placement (Aim Vector), full Seen v3 grips/stance/offhand tips, and foe reach/facing/health/stamina
    bool staminaMgmt = false;  // stamina_mgmt (with rework): weight own stamina for hands+feet and gate clone_intent urge/force when gassed
    float handsVel = 0;        // hands_vel: 0 to 1
    bool stdWeights = false;   // std_weights
    bool situWeights = false;  // situ_weights
    bool intent = false;       // clone_intent
    IntentTune intentTune;     // clone_intent's costs; clone_finish=0 sets its finish to 1 (off)
};
constexpr float kHoldSwingStay = .5f;    // hold_swing: the row ahead costs half as much again while mid-swing
constexpr float kMinStay = .25f;         // stay=: the lowest; lower holds a move on longer, 1 gives it no bonus
constexpr float kBlindStay = .5f;        // blind_ab=stay: the side that is on (the lab's .5: clips of about 600 ms)
constexpr float kStayBefore = .75f;      // blind_ab=stay: the side that is off, kStay before 0.7.4
constexpr float kEventPeekMs = 50.f;     // event_looks: how often it peeks
constexpr float kGripWeights[3] = {.5f, 1.f, 1.f};   // grip_weights: offhand, alt grip, mordhau (features 46..48)
// The defaults rework=1 gives these parts from 0.7.4 (0 before; set 0 to go back), and what blind_ab= turns on.
constexpr float kTipAimOn = .6f, kSharpnessOn = .25f, kHandsVelOn = .5f;
// anticipation and rhythm: 1 in 0.7.4-beta6 to beta8, less from beta9. Each adds its cost to every row's on top of the other
// parts', and with both at 1 the clone was more cautious than its player in the author's play.
constexpr float kAnticipOn = .5f, kRhythmOn = .35f;
constexpr float kFeetNetOn = 1.f;        // feet_net: part of rework=1 from 0.7.4-beta9 (off unless set before)
// reach_weights: the foe's pelvis (17, 18) counted at 1.5, its head (19..21) and weapon tip (24..26) at .75, both up from .25;
// the guards (39, 40) at 2 and Run (41) at 1.5, down from 4. So a fighter is matched first on where its foe is, and a player
// who guards or sprints a lot is not held in that by its own last input. The lab's match with the player's next input went
// down 0.006 to 0.029 for three players (docs/CLONE.md); on for the fight, which the lab cannot score.
inline void ReachWeigh(float* w) {
    w[17] = w[18] = 1.5f;
    for (int k : {19, 20, 21, 24, 25, 26}) w[k] = .75f;
    w[39] = w[40] = 2.f;
    w[41] = 1.5f;
}
// combat_aware: already-recorded features that previously had weight 0 — foe weapon reach (44..45), foe offhand (49),
// foe health (54), foe stamina (63), foe facing (76..78), and own health (79). Pairs with SeenMatchCost (Aim Vector + Seen v3).
inline void CombatAwareWeigh(float* w) {
    w[44] = std::max(w[44], .5f); w[45] = std::max(w[45], .5f);
    w[49] = std::max(w[49], .5f);
    w[54] = std::max(w[54], .3f);
    w[63] = std::max(w[63], .2f);
    w[76] = std::max(w[76], .5f); w[77] = std::max(w[77], .5f); w[78] = std::max(w[78], .8f);
    w[79] = std::max(w[79], .3f);
}
// stamina_mgmt: raise own stamina (feature 15) from 0.0625 to 0.8 so both hands and feet match low-stamina clips when gassed.
inline void StaminaWeigh(float* w) {
    w[15] = std::max(w[15], .8f);
}
constexpr float kCouple = .5f;           // split: what the feet see of the weapon, as a share of its usual weight (.25 before 0.7.4)
constexpr float kLooseWeight = .25f;     // loose: the weapon on the ground counts as the foe's place does
constexpr float kSharpMost = .25f;       // sharpness 1: a row's cost changes by at most this share
constexpr float kLockStrength = .5f;     // clone_lock: the game's own default Lock On Strength, when the player's is off
constexpr float kWorthMs = 1500.f;       // a moment's worth: what was dealt less what was taken in this long after it
constexpr float kWorthFull = .1f;        // a tenth of a body part's health each way is a full win or loss
constexpr float kWorthShrink = 30.f;     // a kind of moment seen fewer times than this counts for less

// The settings, from whatever holds them: get("lock") gives the text set for a key, or "" when it is not set. rework=1 (the
// default from 0.6.2; rework=0 turns it off) turns on the parts recommended together; a key that is set wins either way.
// event_looks and clone_intent are on unless set to 0 (0.6.2), with or without rework.
template <class Get>
Rework ReadRework(Get&& get) {
    const std::string rework = get("rework");
    const bool all = rework.empty() || rework == "1";
    auto on = [&](const char* key, bool recommended) {
        const std::string v = get(key);
        return v.empty() ? all && recommended : v != "0";
    };
    auto onUnlessOff = [&](const char* key) { return std::string(get(key)) != "0"; };
    auto num = [&](const char* key, float lo, float hi) {
        const std::string v = get(key);
        char* end = nullptr;
        const float x = v.empty() ? 0.f : std::strtof(v.c_str(), &end);
        return std::isfinite(x) && end != v.c_str() ? std::clamp(x, lo, hi) : 0.f;
    };
    auto numOr = [&](const char* key, float lo, float hi, float recommended) {   // not set: the recommended value under rework
        return std::string(get(key)).empty() ? (all ? recommended : 0.f) : num(key, lo, hi);
    };
    Rework r;
    r.lock = on("clone_lock", true); r.loose = on("clone_loose", true); r.weaponGate = on("weapon_gate", true);
    r.leaveOut = on("leave_out", true); r.foeCut = on("foe_cut", true); r.holdSwing = on("hold_swing", true); r.split = on("split", true);
    r.eventLooks = onUnlessOff("event_looks"); r.purpose = on("clone_purpose", false); r.path = on("clone_path", false);
    r.vote = num("vote", 0, 4); r.sharpness = numOr("sharpness", 0, 1, kSharpnessOn); r.sequence = num("sequence", 0, 1);
    r.phases = num("phases", 0, 1); r.habits = num("habits", 0, 1); r.feetNet = numOr("feet_net", 0, 1, kFeetNetOn);
    r.edge = num("arena_edge", 0, 1); r.tipAim = numOr("tip_aim", 0, 1, kTipAimOn); r.windup = num("foe_windup", 0, 1);
    r.anticipation = numOr("anticipation", 0, 1, kAnticipOn);
    r.rhythm = numOr("rhythm", 0, 1, kRhythmOn);
    const float stay = num("stay", 0, 1);
    r.stay = stay > 0 ? std::max(stay, kMinStay) : 0.f;
    r.keepWeapon = std::string(get("keep_weapon")) != "0";
    r.axisCarry = onUnlessOff("axis_carry"); r.aimOverflow = onUnlessOff("aim_overflow"); r.keepGuard = onUnlessOff("keep_guard"); r.spliceGuards = onUnlessOff("splice_guards"); r.combatLooks = onUnlessOff("combat_looks"); r.swingFeet = onUnlessOff("swing_feet");
    r.recallLives = on("recall_lives", true); r.gripWeights = on("grip_weights", true); r.reachWeights = on("reach_weights", true); r.combatAware = on("combat_aware", true); r.staminaMgmt = on("stamina_mgmt", true);
    r.handsVel = numOr("hands_vel", 0, 1, kHandsVelOn);
    r.stdWeights = on("std_weights", false); r.situWeights = on("situ_weights", false);
    r.intent = onUnlessOff("clone_intent");
    if (!on("clone_rise", true)) r.intentTune.rise = 1.f;
    if (!on("clone_close", true)) r.intentTune.close = 1.f;
    r.intentTune.intercept = on("clone_intercept", true);
    const std::string fin = get("clone_finish");
    if (fin == "0" || fin == "player") r.intentTune.finish = 1.f;
    r.intentTune.breaks = std::string(get("intent_breaks")) != "0";
    r.intentTune.staminaGate = r.staminaMgmt;
    return r;
}
// The stay a brain is given: stay= when set, else kStay, as before it could be set.
inline float StayOf(const Rework& r) { return r.stay > 0 ? r.stay : kStay; }
inline std::string Describe(const Rework& r) {
    std::string s;
    auto add = [&](bool on, const std::string& name) { if (on) s += (s.empty() ? "" : ", ") + name; };
    char b[48];
    add(r.lock, "lock"); add(r.loose, "loose"); add(r.weaponGate, "weapon_gate"); add(r.leaveOut, "leave_out"); add(r.foeCut, "foe_cut");
    add(r.holdSwing, "hold_swing"); add(r.split, "split"); add(r.eventLooks, "event_looks"); add(r.purpose, "purpose"); add(r.path, "path");
    if (r.vote > 0) { std::snprintf(b, sizeof b, "vote %.2f", double(r.vote)); add(true, b); }
    if (r.sharpness > 0) { std::snprintf(b, sizeof b, "sharpness %.2f", double(r.sharpness)); add(true, b); }
    if (r.sequence > 0) { std::snprintf(b, sizeof b, "sequence %.2f", double(r.sequence)); add(true, b); }
    if (r.phases > 0) { std::snprintf(b, sizeof b, "phases %.2f", double(r.phases)); add(true, b); }
    if (r.habits > 0) { std::snprintf(b, sizeof b, "habits %.2f", double(r.habits)); add(true, b); }
    if (r.feetNet > 0) { std::snprintf(b, sizeof b, "feet_net %.2f", double(r.feetNet)); add(true, b); }
    if (r.edge > 0) { std::snprintf(b, sizeof b, "arena_edge %.2f", double(r.edge)); add(true, b); }
    if (r.tipAim > 0) { std::snprintf(b, sizeof b, "tip_aim %.2f", double(r.tipAim)); add(true, b); }
    if (r.windup > 0) { std::snprintf(b, sizeof b, "foe_windup %.2f", double(r.windup)); add(true, b); }
    if (r.anticipation > 0) { std::snprintf(b, sizeof b, "anticipation %.2f", double(r.anticipation)); add(true, b); }
    if (r.rhythm > 0) { std::snprintf(b, sizeof b, "rhythm %.2f", double(r.rhythm)); add(true, b); }
    if (r.stay > 0) { std::snprintf(b, sizeof b, "stay %.2f", double(r.stay)); add(true, b); }
    add(r.keepWeapon, "keep_weapon"); add(r.intent, r.intentTune.finish > 1.f ? "clone_intent" : "clone_intent (no finishing)");
    add(r.intent && r.intentTune.breaks, "intent_breaks"); add(r.intent && r.intentTune.rise < 1.f, "clone_rise"); add(r.intent && r.intentTune.close > 1.f, "clone_close");
    add(r.intent && r.intentTune.intercept, "clone_intercept");
    add(r.axisCarry, "axis_carry"); add(r.axisCarry && r.aimOverflow, "aim_overflow"); add(r.keepGuard, "keep_guard"); add(r.keepGuard && r.spliceGuards, "splice_guards"); add(r.combatLooks, "combat_looks"); add(r.split && r.intent && r.swingFeet, "swing_feet");
    add(r.recallLives, "recall_lives"); add(r.gripWeights, "grip_weights"); add(r.reachWeights, "reach_weights"); add(r.combatAware, "combat_aware"); add(r.staminaMgmt, "stamina_mgmt");
    if (r.handsVel > 0) { std::snprintf(b, sizeof b, "hands_vel %.2f", double(r.handsVel)); add(true, b); }
    add(r.stdWeights, "std_weights"); add(r.situWeights, "situ_weights");
    return s.empty() ? "off" : s;
}

// One part on or off by its Fetch.ini key (blind_ab=): "rework" is the parts recommended together, vote on is .5, sharpness, tip_aim,
// hands_vel, anticipation, rhythm and feet_net on are their rework defaults (kSharpnessOn, kTipAimOn, kHandsVelOn, kAnticipOn,
// kRhythmOn, kFeetNetOn), sequence, phases, habits and arena_edge on are 1, stay on is kBlindStay and off kStayBefore. false: not
// a key of the rework.
inline bool SetPart(Rework& r, const std::string& key, bool on) {
    if (key == "rework") r.lock = r.loose = r.weaponGate = r.leaveOut = r.foeCut = r.holdSwing = r.split = on;
    else if (key == "clone_lock") r.lock = on;
    else if (key == "clone_loose") r.loose = on;
    else if (key == "weapon_gate") r.weaponGate = on;
    else if (key == "leave_out") r.leaveOut = on;
    else if (key == "foe_cut") r.foeCut = on;
    else if (key == "hold_swing") r.holdSwing = on;
    else if (key == "split") r.split = on;
    else if (key == "event_looks") r.eventLooks = on;
    else if (key == "clone_purpose") r.purpose = on;
    else if (key == "clone_path") r.path = on;
    else if (key == "vote") r.vote = on ? .5f : 0.f;
    else if (key == "sharpness") r.sharpness = on ? kSharpnessOn : 0.f;
    else if (key == "sequence") r.sequence = on ? 1.f : 0.f;
    else if (key == "phases") r.phases = on ? 1.f : 0.f;
    else if (key == "habits") r.habits = on ? 1.f : 0.f;
    else if (key == "feet_net") r.feetNet = on ? kFeetNetOn : 0.f;
    else if (key == "arena_edge") r.edge = on ? 1.f : 0.f;
    else if (key == "tip_aim") r.tipAim = on ? kTipAimOn : 0.f;
    else if (key == "foe_windup") r.windup = on ? 1.f : 0.f;
    else if (key == "anticipation") r.anticipation = on ? kAnticipOn : 0.f;
    else if (key == "rhythm") r.rhythm = on ? kRhythmOn : 0.f;
    else if (key == "stay") r.stay = on ? kBlindStay : kStayBefore;
    else if (key == "keep_weapon") r.keepWeapon = on;
    else if (key == "clone_intent") r.intent = on;
    else if (key == "intent_breaks") r.intentTune.breaks = on;
    else if (key == "clone_rise") r.intentTune.rise = on ? IntentTune{}.rise : 1.f;
    else if (key == "clone_close") r.intentTune.close = on ? IntentTune{}.close : 1.f;
    else if (key == "clone_intercept") r.intentTune.intercept = on;
    else if (key == "axis_carry") r.axisCarry = on;
    else if (key == "swing_feet") r.swingFeet = on;
    else if (key == "aim_overflow") r.aimOverflow = on;
    else if (key == "keep_guard") r.keepGuard = on;
    else if (key == "splice_guards") r.spliceGuards = on;
    else if (key == "combat_looks") r.combatLooks = on;
    else if (key == "recall_lives") r.recallLives = on;
    else if (key == "grip_weights") r.gripWeights = on;
    else if (key == "reach_weights") r.reachWeights = on;
    else if (key == "combat_aware") r.combatAware = on;
    else if (key == "stamina_mgmt") { r.staminaMgmt = on; r.intentTune.staminaGate = on; }
    else if (key == "hands_vel") r.handsVel = on ? kHandsVelOn : 0.f;
    else if (key == "std_weights") r.stdWeights = on;
    else if (key == "situ_weights") r.situWeights = on;
    else return false;
    return true;
}
// blind_ab=: whether the clone's nth life (0 the first) has the part on. Lives go in pairs, one of each on and one off, in an
// order the seed picks: the two are played equally often, and nobody can tell which is which by counting.
inline bool BlindSide(uint32_t seed, uint32_t life) {
    uint32_t h = (seed ^ 0x9E3779B9u) + (life / 2) * 0x85EBCA6Bu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return ((h & 1u) != 0) != ((life & 1u) != 0);
}

// The buttons the feet press: the rest are the hands'.
constexpr uint32_t kFootBits = (1u << kKeyBit) | (1u << (kKeyBit + 1)) | (1u << (kKeyBit + 2)) | (1u << (kKeyBit + 3)) | (1u << kRunBit) |
                               (1u << uint32_t(Action::Jump)) | (1u << uint32_t(Action::CrouchKey)) | (1u << uint32_t(Action::CrouchHold));

// What each feature counts for the feet and for the hands of a split, from what it counts for one brain. The feet: how the
// fighter moves and stands, where the foe is and how it moves, the keys and run; and, at `couple` of their weight, what the
// weapon is doing (its speed, the mouse of late, the guards), so a step and a swing stay the pair the player made. The hands:
// everything but the fighter's own movement and keys.
inline void SplitWeights(const float* base, float* feet, float* hands, float couple = kCouple) {
    for (int k = 0; k < kFeatures; ++k) { feet[k] = 0; hands[k] = base[k]; }
    for (int k : {9, 10, 11, 15, 17, 18, 19, 20, 21, 22, 23, 31, 35, 36, 37, 38, 41, 44, 45, 76, 77, 78}) feet[k] = base[k];
    for (int k : {3, 4, 5, 33, 34, 39, 40}) feet[k] = base[k] * couple;
    for (int k : {9, 10, 11, 22, 23, 31, 35, 36, 37, 38, 41}) hands[k] = 0;
}

// Each row's worth, -1 to 1: how well the kind of thing the player did there went in that kind of moment, over all the times
// they did it. One moment's own luck says little (a third of them deal more than they take at all), so the rows are put in
// kinds first: the weapon type, how far the foe is, whether its weapon is fast, and what the player does next (swings, guards,
// steps, or nothing). A kind's worth is the mean of what its rows dealt less what they took in the next kWorthMs (from the
// Damage events where the play has them, else from the health columns), against the mean of all rows, in units of the spread
// between kinds, and less for a kind seen few times.
inline std::vector<float> Worth(const Db& db) {
    const uint32_t n = db.rows();
    std::vector<float> raw(n, 0.f);
    std::vector<uint16_t> kind(n, 0);
    const auto& ev = db.events();
    size_t e0 = 0;
    for (uint32_t r = 0; r < n; ++r) {
        const float* f = db.row(r);
        const uint32_t from = db.start(r);
        float dealt = 0, taken = 0, ms = 0;
        uint32_t to = from;
        for (; to < db.samples() && ms < kWorthMs; ++to) { ms += db.sample(to).dtMs; if (db.sample(to).end) { ++to; break; } }
        if (db.EventsKnown(from)) {
            while (e0 < ev.size() && ev[e0].sample < from) ++e0;
            for (size_t e = e0; e < ev.size() && ev[e].sample < to; ++e)
                if (ev[e].kind == uint8_t(Ev::Damage)) (ev[e].who == kFoe ? dealt : taken) += std::min(ev[e].a, 100.f) / 100.f;
        } else {
            for (uint32_t q = r + 1; q < n && db.start(q) < to; ++q) {
                const float* g = db.row(q);
                dealt = std::max(dealt, f[kFoeHealth] - g[kFoeHealth]); taken = std::max(taken, f[kMyHealth] - g[kMyHealth]);
            }
        }
        raw[r] = std::clamp((dealt - taken) / kWorthFull, -1.f, 1.f);
        const float m = FoeMetres(f), tip = 4 * std::sqrt(f[27] * f[27] + f[28] * f[28] + f[29] * f[29]);
        const int range = m < 1.5f ? 0 : m < 2.5f ? 1 : m < 4 ? 2 : 3;
        const Sample& x = db.sample(from);
        const int does = db.MidSwing(from) ? 0 : x.axes[kGuardR] > .5f || x.axes[kGuardL] > .5f ? 1 : (x.buttons >> kKeyBit & 15u) ? 2 : 3;
        kind[r] = uint16_t(((db.Group(r) * 4 + range) * 2 + (tip > 3 ? 1 : 0)) * 4 + does);
    }
    std::vector<double> sum(kWeaponGroups * 32, 0.0), cnt(kWeaponGroups * 32, 0.0);
    double all = 0;
    for (uint32_t r = 0; r < n; ++r) { sum[kind[r]] += raw[r]; cnt[kind[r]] += 1; all += raw[r]; }
    const double mean = n ? all / n : 0;
    double spread = 0, kinds = 0;
    for (size_t k = 0; k < sum.size(); ++k) if (cnt[k] > 0) { const double d = sum[k] / cnt[k] - mean; spread += d * d * cnt[k]; kinds += cnt[k]; }
    const double sd = kinds > 0 ? std::sqrt(spread / kinds) : 0;
    std::vector<float> worth(n, 0.f);
    if (!(sd > 1e-6)) return worth;
    for (uint32_t r = 0; r < n; ++r) {
        const double c = cnt[kind[r]], d = sum[kind[r]] / c - mean;
        worth[r] = float(std::clamp(d / (2 * sd) * (c / (c + kWorthShrink)), -1.0, 1.0));
    }
    return worth;
}

// What a recording says past its rows, worked out once when it loads, for the settings given. A Driver reads it and never
// changes it, so two Drivers of the same settings share one.
struct Notes {
    std::vector<float> mult;   // sharpness: what each row's cost is multiplied by (empty: 1)
    float widen = 1;           // 1 over the least of them
    Purposes purposes;         // purpose: each row's (no rows: off)
    std::vector<uint8_t> move; // sequence: each row's Move, and what each costs after each (empty: off)
    std::vector<float> after;
    Phases phases;             // phases: each row's (no rows: off)
    Habits habits;             // habits: what was found (a sort of its own, kSortHabits)
    FeetNet feetNet;           // feet_net: the net, trained (not on: off)
    std::vector<uint8_t> footWay;   // arena_edge: each row's footwork (empty: off)
    Attacks moves;              // clone_intent: the player's attacks (empty: off)
    WindupRows windup;          // foe_windup: each row's foe wind-up (off: the recording keeps no foe arms)
    FoeHistRows hist;           // anticipation: each row's foe history
    RhythmModel rhythm;         // rhythm: 5-second macro-tempo rows + RhythmNet
    Notes() = default;
    // withMoves: cut the moves even with clone_intent off (blind_ab=clone_intent turns it on and off a life at a time).
    Notes(const Db& db, const Rework& rw, bool withMoves = false) {
        if (rw.intent || withMoves) moves = Attacks(db);
        windup = WindupRows(db);   // a byte a row; blind_ab=foe_windup needs it either side
        hist = FoeHistRows(db);    // likewise for blind_ab=anticipation
        rhythm = RhythmModel(db);  // likewise for blind_ab=rhythm
        if (rw.purpose) purposes = Purposes(db);
        if (rw.feetNet > 0) feetNet = FeetNet(db, rw.feetNet);
        if (rw.edge > 0) footWay = rw.feetNet > 0 ? feetNet.way : FootWays(db);
        if (rw.phases > 0) phases = Phases(db, rw.phases);
        if (rw.sequence > 0 || rw.habits > 0) {
            Profile p(db);
            if (rw.habits > 0) habits = Habits(db, p.move, rw.habits);
            if (rw.sequence > 0) { after = p.Table(rw.sequence); move = std::move(p.move); }
        }
        if (rw.sharpness > 0) {
            const float most = kSharpMost * std::min(rw.sharpness, 1.f);
            mult = Worth(db);
            for (float& m : mult) m = 1.f - most * m;
            widen = 1.f / (1.f - most);
        }
    }
};

// What a look of the Driver did, for the look log and the overlay.
struct DriverLook {
    uint32_t seq = 0, row = 0, feetRow = 0;
    float cost = 0;
    LookWhy why = LookWhy::None;
    bool byEvent = false, locked = false;
    Purpose purpose = Purpose::None;
    Phase phase = Phase::Even;   // with phases: the fight's at this look
    IntentState intent = IntentState::Off;   // clone_intent: what it was at this look
    RowKind kind = RowKind::Other;           // the kind of the row playing
    float idleMs = 0;                        // clone_intent's clock: since the last move ended, in reach
};

// look_log=1: Fetch.looks.csv has a line for each look of the clone in a fight, so what it did in play can be measured as the
// lab measures a recording. ms: since the clone came in. side: blind_ab's, -1 with none. A row the recording does not have
// (the clone is turning, or nothing plays) is -1.
inline const char* LookLogHeader() { return "ms,life,side,row,feet_row,cost,by_event,locked,facing,foe_m,foe_deg,my_health,foe_health,armed,foe_down,buttons,purpose,intent,row_kind,idle_ms\n"; }
inline std::string LookLogLine(uint32_t ms, uint32_t life, int side, const DriverLook& l, uint32_t rows, const float* seen, uint32_t buttons) {
    auto row = [&](uint32_t r) { return r < rows ? long(r) : -1L; };
    float mine = 0, foes = 0;
    for (int k = 1; k <= kParts; ++k) { mine += seen[kMyHealth + k]; foes += seen[kFoeHealth + k]; }
    char b[260];
    std::snprintf(b, sizeof b, "%u,%u,%d,%ld,%ld,%.3f,%d,%d,%d,%.2f,%.0f,%.2f,%.2f,%d,%d,%u,%s,%s,%d,%.0f\n", ms, life, side, row(l.row), row(l.feetRow), double(l.cost),
                  l.byEvent ? 1 : 0, l.locked ? 1 : 0, l.why == LookWhy::Facing ? 1 : 0, double(FoeMetres(seen)), double(FoeBearingDeg(seen)), double(mine / kParts), double(foes / kParts),
                  Armed(seen) ? 1 : 0, FoeDown(seen) ? 1 : 0, buttons, PurposeName(l.purpose), IntentName(l.intent), int(l.kind), double(l.idleMs));
    return b;
}

// How a life of the clone went, said in the log when it goes down: something to hold two settings against each other with, next
// to how it felt. Damage is read off the health the clone sees at each look: a body part's worth is 1.
struct LifeScore {
    float ms = 0, lockedMs = 0, dealt = 0, taken = 0, costSum = 0;
    float armedMs = 0, reachMs = 0;   // with a weapon in hand; with the foe standing within kMoveReachM
    uint32_t looks = 0;
    std::array<float, kPurposes> purposeMs{};
    // At each look. ms: since the look before.
    void Look(const float* seen, const DriverLook& l, float sinceMs) {
        float mine = 0, foes = 0;
        for (int k = 1; k <= kParts; ++k) { mine += seen[kMyHealth + k]; foes += seen[kFoeHealth + k]; }
        if (looks) { taken += std::max(0.f, mine_ - mine); dealt += std::max(0.f, foes_ - foes); }
        mine_ = mine; foes_ = foes;
        ms += sinceMs; ++looks; costSum += l.cost;
        if (l.locked) lockedMs += sinceMs;
        if (Armed(seen)) armedMs += sinceMs;
        if (!FoeDown(seen) && FoeMetres(seen) <= kMoveReachM) reachMs += sinceMs;
        purposeMs[size_t(l.purpose) < size_t(kPurposes) ? size_t(l.purpose) : 0] += sinceMs;
    }
    // moves: Brain::moves of the hands. purposes: whether the clone had one.
    std::string Line(uint32_t life, uint32_t moves, bool purposes) const {
        char b[256];
        const double s = ms / 1000.0;
        std::snprintf(b, sizeof b, "life %u: %.0f s, %u looks, %u moves begun (%.1f s each), did %.1f body parts' worth of damage and took %.1f, pick cost %.2f on average, "
                      "camera locked %.0f%% of the time", life, s, looks, moves, moves ? s / moves : 0.0, double(dealt), double(taken), looks ? double(costSum) / looks : 0.0,
                      ms > 0 ? 100.0 * lockedMs / ms : 0.0);
        std::string out = b;
        std::snprintf(b, sizeof b, ", armed %.0f%%, in reach %.0f%%", ms > 0 ? 100.0 * armedMs / ms : 0.0, ms > 0 ? 100.0 * reachMs / ms : 0.0);
        out += b;
        if (purposes && ms > 0) {
            out += "; purpose:";
            for (int p = 1; p < kPurposes; ++p) {
                if (purposeMs[size_t(p)] < ms * .005f) continue;
                std::snprintf(b, sizeof b, " %s %.0f%%", PurposeName(Purpose(p)), 100.0 * purposeMs[size_t(p)] / ms);
                out += b;
            }
            std::snprintf(b, sizeof b, " none %.0f%%", 100.0 * purposeMs[0] / ms);
            out += b;
        }
        return out;
    }
private:
    float mine_ = 0, foes_ = 0;
};

// The replay clone with the rework's settings: one Brain, or with split two over the same recording, the hands' owning the
// camera, the mouse, the guards and every button but the feet's.
class Driver {
public:
    // notes: Notes(db, rw), which outlives the Driver.
    Driver(const Db& db, const Notes& notes, const Rework& rw, bool smoothMouse, float lockStrength = 0)
        : db_(db), rw_(rw), hands_(db), feet_(db), intent_(db, rw.intent ? &notes.moves : nullptr, rw.intentTune) {
        if (notes.phases.on()) phases_ = &notes.phases;
        if (notes.feetNet.on()) feetNet_ = &notes.feetNet;
        if (notes.habits.on()) habits_ = &notes.habits;
        if (rw.windup > 0 && notes.windup.on()) windup_ = &notes.windup;
        if (rw.anticipation > 0 && notes.hist.on()) hist_ = &notes.hist;
        if (rw.rhythm > 0 && notes.rhythm.on()) rhythm_ = &notes.rhythm;
        if (rw.intent && notes.moves.downAimOn) {
            downAimOn_ = true; downBias_ = notes.moves.downBias;
            hands_.SetDownAim(notes.moves.downBias, notes.moves.downPitchDeg, true);
        }
        if (rw.edge > 0 && notes.footWay.size() == db.rows()) footWay_ = notes.footWay.data();
        // std_weights: over the weights as the rework gives them (grip and reach included), kept as copies.
        if (rw.stdWeights) { const auto w = StdWeights(db, Adjusted(kWeights).data()); SetBaseWeights(w.data(), false); }
        else SetBaseWeights(kWeights);
        Steer s;
        s.smoothMouse = smoothMouse;
        s.holdSwing = rw.holdSwing ? kHoldSwingStay : 1.f;
        s.stay = StayOf(rw);
        s.weaponGate = rw.weaponGate; s.leaveOut = rw.leaveOut; s.foeCut = rw.foeCut; s.vote = rw.vote;
        s.eventMs = rw.eventLooks ? kEventPeekMs : 0.f;
        s.lock = rw.lock && lockStrength > 0; s.lockStrength = lockStrength;
        s.keepCost = true;
        s.mouseCap = rw.axisCarry;
        hands_.SetSteer(s);
        s.lock = false; s.face = false;
        feet_.SetSteer(s);
        if (rw.recallLives) {   // recall_lives: the rows' multiplier with what earlier lives were hurt playing on top
            lifeRecall_.Bind(db.rows(), notes.mult);
            const float widen = notes.mult.empty() ? 1.f : notes.widen;
            hands_.SetMult(lifeRecall_.data(), widen); feet_.SetMult(lifeRecall_.data(), widen);
        } else if (!notes.mult.empty()) { hands_.SetMult(notes.mult.data(), notes.widen); feet_.SetMult(notes.mult.data(), notes.widen); }
        if (!notes.move.empty()) hands_.SetKinds(notes.move.data(), notes.after.data(), kMoves);   // what follows what is the weapon's
        if (rw.purpose && !notes.purposes.label.empty()) {
            hands_.SetLabels(notes.purposes.label.data()); feet_.SetLabels(notes.purposes.label.data());
            chooser_ = Chooser(&notes.purposes); purposes_ = &notes.purposes;
        }
    }
    Driver(const Driver&) = delete;
    Driver& operator=(const Driver&) = delete;
    // What each feature counts before the split and the loose weapon are worked in (kWeights unless the lab says otherwise).
    // The weights as the rework's parts change them. grip_weights: the fighter's own grip, so a swing made with the alt grip or
    // mordhau is matched to one made so (measured on three players' held-out play: within noise; docs/CLONE.md). Weapon side
    // only, as SplitWeights gives it. reach_weights: ReachWeigh.
    std::array<float, kFeatures> Adjusted(const float* given) const {
        std::array<float, kFeatures> b;
        std::copy(given, given + kFeatures, b.begin());
        if (rw_.gripWeights) for (int k = 0; k < 3; ++k) b[size_t(kMyOffhand + k)] = std::max(b[size_t(kMyOffhand + k)], kGripWeights[k]);
        if (rw_.reachWeights) ReachWeigh(b.data());
        if (rw_.combatAware) CombatAwareWeigh(b.data());
        if (rw_.staminaMgmt) StaminaWeigh(b.data());
        return b;
    }
    // adjust false: given already has the rework's parts in it (Adjusted).
    void SetBaseWeights(const float* given, bool adjust = true) {
        std::array<float, kFeatures> b;
        if (adjust) b = Adjusted(given); else std::copy(given, given + kFeatures, b.begin());
        const float* base = b.data();
        std::copy(base, base + kFeatures, one_.begin());
        SplitWeights(base, feetW_.data(), handsW_.data());
        // hands_vel: the hands see the fighter's own movement too, at half its weight times the setting.
        if (rw_.handsVel > 0) for (int k : {9, 10, 11, 22, 23, 31}) handsW_[size_t(k)] = base[k] * .5f * rw_.handsVel;
        // Empty hands and a weapon on the ground: where it lies, and that one lies there (a row with none has 0 for its place,
        // which without the flag would read as one at the fighter's feet). The hands too, since 0.7.1: under split they
        // own the camera and the grab keys, and before that they never saw the weapon the feet walked to.
        oneBare_ = one_; feetBare_ = feetW_; handsBare_ = handsW_;
        for (auto* w : {&oneBare_, &feetBare_, &handsBare_}) (*w)[kLoose] = (*w)[kLoose + 1] = (*w)[kLoose + 3] = kLooseWeight;
        Weigh(false);
    }
    const Rework& rework() const { return rw_; }
    // foe_windup: where the clone's foe's upper arms and hands are in its view (RowSeen::foeArms), before a look; known false: not read.
    void SetFoeArms(const Arms& arms, bool known) { foeWindup_ = known ? WindupOf(arms) : Windup::Unknown; }
    Windup foeWindup() const { return foeWindup_; }
    // combat_aware: the clone's live Seen v2/v3 state (weapon placement, grips, stance, offhand tips), before a look.
    void SetLiveSeen(const RowSeen& s) {
        liveSeen_ = s;
        hands_.SetSeen(rw_.combatAware && (s.v2 || s.v3) ? &liveSeen_ : nullptr);
    }
    // anticipation: the clone's foe as it sees it this frame (from the poses; called between looks too, so its history is full).
    void SeeFoe(const sync::PoseFrame& me, const sync::PoseFrame& foe) { if (hist_) histLive_.Push(FoePointOf(me, foe, clockMs_, yaw())); }
    void SeeFoe(const float* row) { if (hist_) histLive_.Push(FoePointOf(row, clockMs_, yaw())); }   // the same, from a row of Features
    bool anticipating() const { return hist_ != nullptr; }
    const FoeHistLive& foeHist() const { return histLive_; }
    // The player's mouse sensitivity: what a recording that keeps none plays at (axis_carry's limit).
    void SetPlaySens(float sens) { hands_.SetPlaySens(sens); feet_.SetPlaySens(sens); }
    // The game's Lock On Strength for the camera lock (the player's own setting; 0: no lock).
    void SetLockStrength(float strength) {
        Steer s = hands_.steer();
        s.lock = rw_.lock && strength > 0; s.lockStrength = strength;
        hands_.SetSteer(s);
    }
    // Changes how both brains play past the settings (the lab's sweeps): f(Steer&).
    template <class F> void EachSteer(F&& f) {
        for (Brain* b : {&hands_, &feet_}) { Steer s = b->steer(); f(s); b->SetSteer(s); }
    }
    // seed: for the choices of purpose that are the player's odds (a new one each life).
    void Reset(float yawDeg, float pitchDeg, uint32_t seed = 1) {
        hands_.Reset(yawDeg, pitchDeg); feet_.Reset(yawDeg, pitchDeg);
        out_ = Output{}; out_.yaw = yawDeg; out_.pitch = pitchDeg;
        look_ = DriverLook{};
        chooser_.Reset(seed); sinceChooseMs_ = 0;
        hands_.SetAllow(~0u); feet_.SetAllow(~0u); hands_.SetAim(kFoePlace);
        grab_.Reset(); intent_.Reset(); hands_.SetSort(kSortIntent, nullptr, nullptr); feet_.SetSort(kSortIntent, nullptr, nullptr);
        habitHealth_ = -1;
        guard_.Reset(); guard_.ResetCounts(); guardMoves_ = 0; sinceCutMs_ = kOffhandCutMs; swap_.Reset(); seenOffhand_ = false; seenAltGrip_ = false;
        jolts_ = 0; hurtSeen_ = 0; swingStepsMs_ = 0; windupSeen_.fill(0);
        liveSeen_ = RowSeen{}; hands_.SetSeen(nullptr);
        histLive_.Clear(); histRead_ = histSwung_ = histNot_ = 0;
        rhythmLive_.Clear(); rhythmRead_ = 0; rhythmPostures_.fill(0);
        hands_.SetRhythm(nullptr, nullptr, nullptr, 0); feet_.SetRhythm(nullptr, nullptr, nullptr, 0);
        hands_.SetSort(kSortRhythm, nullptr, nullptr); feet_.SetSort(kSortRhythm, nullptr, nullptr);
        if (lifeRecall_.bound() && lives_++ > 0) lifeRecall_.NewLife();
        armed_ = false; seenOnce_ = false; losses_ = 0; lost_.clear(); clockMs_ = 0; letGoSeen_ = 0; letGoAtMs_ = -1;
    }
    void SetTrace(bool on) { hands_.SetTrace(on); }
    bool NeedsLook() const { return hands_.NeedsLook() || (rw_.split && feet_.NeedsLook()); }
    void Look(const float* seen) {
        if (rw_.keepWeapon) grab_.See(seen);
        seenOffhand_ = seen[kMyOffhand] > .5f;
        seenAltGrip_ = seen[kMyOffhand + 1] > .5f;
        // The weapon has left its hand: said once (TakeLoss), with what was played just before, so a loss can be traced.
        const bool armed = Armed(seen);
        if (seenOnce_ && armed_ && !armed && !MeDown(seen)) {
            ++losses_;
            char b[360];
            int n = std::snprintf(b, sizeof b, "left its hand at %.1f s, playing row %ld, grab presses since it came in: %u played, %u kept back", double(clockMs_ / 1000),
                                  hands_.playing() ? long(RowOf(hands_.cursor())) : -1L, grab_.played(), grab_.hidden());
            // keep_weapon: whether the clone let go itself, as the player did, or the weapon was knocked out (no press of its own).
            if (rw_.keepWeapon && n > 0 && size_t(n) < sizeof b) {
                if (letGoAtMs_ >= 0 && clockMs_ - letGoAtMs_ < kLetGoMs)
                    std::snprintf(b + n, sizeof b - size_t(n), "; %.1f s after it played a grab press of the recording with it in hand (the player's throw, drop or sheathe; %u so far)",
                                  double((clockMs_ - letGoAtMs_) / 1000), grab_.letGo());
                else
                    std::snprintf(b + n, sizeof b - size_t(n), "; no grab press of its own with it in hand just before: knocked out of its hand");
            }
            lost_ = b;
        }
        armed_ = armed; seenOnce_ = true;
        // Empty hands and a weapon lying near: where it lies counts, for the feet of a split or for the one brain. situ_weights:
        // what counts in the situation it is in now.
        Weigh((rw_.loose || chooser_.on()) && !Armed(seen) && LooseThere(seen), rw_.situWeights ? SituOf(seen) : Situ::None,
              downAimOn_ && FoeDown(seen) && downBias_ > .35f);
        if (chooser_.on()) {   // what it is for now: moments of another purpose cost more, and going for a weapon it faces the weapon
            look_.purpose = chooser_.Choose(seen, sinceChooseMs_, [&] {
                const uint32_t fits = (rw_.split ? feet_ : hands_).Peek(seen);   // where to go is the feet's
                return fits < db_.rows() ? Purpose(purposes_->label[fits]) : Purpose::None;
            });
            sinceChooseMs_ = 0;
            hands_.SetAllow(chooser_.allow()); feet_.SetAllow(chooser_.allow());
            hands_.SetAim(chooser_.aim());
        }
        if (phases_) {   // the phase of the fight now: moments of another cost more
            const float* now = phases_->Now(seen);
            hands_.SetSort(kSortPhase, phases_->of.data(), now); feet_.SetSort(kSortPhase, phases_->of.data(), now);
            look_.phase = PhaseOf(seen);
        }
        if (windup_) {   // foe_windup: rows of another foe wind-up than the foe's now cost more, for both brains
            WindupRows::Table(foeWindup_, rw_.windup, windupCost_.data());
            hands_.SetSort(kSortWindup, windup_->of(), windupCost_.data()); feet_.SetSort(kSortWindup, windup_->of(), windupCost_.data());
            ++windupSeen_[size_t(foeWindup_)];
        }
        if (hist_) {   // anticipation: the foe's last moments as the clone saw them, matched with the rows'; not read: not minded
            histLive_.Push(FoePointOf(seen, clockMs_, yaw()));
            const bool read = histLive_.known();
            const float w = kAnticipWeight * rw_.anticipation;
            for (Brain* b : {&hands_, &feet_}) b->SetHist(read ? hist_->rows() : nullptr, hist_->knownRows(), histLive_.now(), w);
            if (!read) ++histNot_;
            else { ++histRead_; if (histLive_.now()[1] > .5f) ++histSwung_; }
        }
        if (rhythm_) {   // rhythm: 5-second macro-tempo matching + RhythmNet posture bias
            rhythmLive_.Push(RhythmPointOf(seen, clockMs_));
            const bool read = rhythmLive_.known();
            const float w = kRhythmWeight * rw_.rhythm;
            for (Brain* b : {&hands_, &feet_}) b->SetRhythm(read ? rhythm_->rowData() : nullptr, rhythm_->knownRows(), rhythmLive_.now(), w);
            if (read) {
                ++rhythmRead_;
                const RhythmPosture p = rhythm_->Table(rhythmLive_.now(), seen[15], FoeMetres(seen), rw_.rhythm, rhythmCost_.data());
                ++rhythmPostures_[size_t(p)];
                if (rhythm_->netOn) {
                    hands_.SetSort(kSortRhythm, rhythm_->postureOf(), rhythmCost_.data());
                    feet_.SetSort(kSortRhythm, rhythm_->postureOf(), rhythmCost_.data());
                }
            } else {
                hands_.SetSort(kSortRhythm, nullptr, nullptr);
                feet_.SetSort(kSortRhythm, nullptr, nullptr);
            }
        }
        if (habits_) {   // habits: the habits of the kind of moment the clone is in now cost less (hurt: as the row's hits would say)
            float health = 0;
            for (int k = 1; k <= kParts; ++k) health += seen[kMyHealth + k];
            const bool hurt = habitHealth_ >= 0 && habitHealth_ - health >= kHurtNow;
            habitHealth_ = health;
            habits_->Table(ContextOf(seen, hurt ? 1 : 0), habitCost_.data());
            hands_.SetSort(kSortHabits, habits_->of.data(), habitCost_.data()); feet_.SetSort(kSortHabits, habits_->of.data(), habitCost_.data());
        }
        if (feetNet_) {   // the way the net expects the feet to go: other footwork costs more, for the brain that moves them
            feetNet_->Table(seen, footCost_.data());
            (rw_.split ? feet_ : hands_).SetSort(kSortFeet, feetNet_->way.data(), footCost_.data());
        }
        if (footWay_ && clear_.known) {   // arena_edge: footwork towards a wall or a drop near it costs more, for the feet
            EdgeTable(clear_, rw_.edge, edgeCost_.data());
            (rw_.split ? feet_ : hands_).SetSort(kSortEdge, footWay_, edgeCost_.data());
        }
        const bool both = rw_.split && hands_.NeedsLook() && feet_.NeedsLook() && hands_.playing() && feet_.playing();
        if (hands_.NeedsLook()) {
            const uint32_t looks = hands_.looks(), moves = hands_.moves();
            if (intent_.on()) {   // whole swings and the urge: what each kind of row costs in this look, and whether the move is held
                Commit(intent_.Before(seen, hands_.playing(), hands_.cursor(), hands_.clipFrom()));
                hands_.SetSort(kSortIntent, intent_.moves()->kind.data(), intent_.table());
                if (rw_.split) {   // getting up and closing in are footwork: the feet are given those two
                    feetIntent_.fill(1.f);
                    for (RowKind k : {RowKind::Rise, RowKind::Hang}) feetIntent_[size_t(k)] = intent_.table()[size_t(k)];
                    feet_.SetSort(kSortIntent, intent_.moves()->kind.data(), feetIntent_.data());
                }
            }
            const uint32_t before = hands_.playing() ? RowOf(hands_.cursor()) : db_.rows();
            hands_.Look(seen);
            if (lifeRecall_.bound() && hands_.hurtMoves() != hurtSeen_) {   // recall_lives: hurt playing this move
                hurtSeen_ = hands_.hurtMoves();
                lifeRecall_.Hurt(before);
            }
            if (intent_.on()) { intent_.After(hands_.moves() != moves, hands_.playing(), hands_.cursor()); Commit(intent_.held()); }
            if (hands_.looks() != looks || hands_.facing()) {
                ++look_.seq;
                look_.row = hands_.playing() ? RowOf(hands_.cursor()) : db_.rows();
                look_.cost = hands_.lastCost(); look_.byEvent = hands_.lastLook().byEvent;
                look_.why = hands_.facing() ? LookWhy::Facing : LookWhy::BestMatch;
                look_.intent = intent_.on() ? intent_.state() : IntentState::Off;
                look_.kind = intent_.on() && look_.row < db_.rows() ? intent_.moves()->KindOf(look_.row) : RowKind::Other;
                look_.idleMs = intent_.idleMs();
            }
            // tip_aim: during a swing, the turn that puts the tip where the player's was against their foe's head. Under the
            // camera lock (0.7.1 on) it adds to the lock's turn: the lock faces the foe, the tip's turn aims the swing.
            if (rw_.tipAim > 0) tip_.Set(hands_.playing() ? TipTurnFor(seen, db_.row(RowOf(hands_.cursor())), rw_.tipAim) : TipTurn{});
        }
        if (!rw_.split) return;
        if (both) { feet_.Delay(hands_.steer().queryMs / 2); return; }   // the two look in turn from here on
        if (feet_.NeedsLook()) { feet_.Look(seen); look_.feetRow = feet_.playing() ? RowOf(feet_.cursor()) : db_.rows(); }
    }
    // A held swing (clone_intent) holds the hands' move; with swing_feet, the feet's too, let go at the same moments.
    void Commit(bool on) { hands_.SetCommit(on); if (rw_.split) feet_.SetCommit(on && rw_.swingFeet); }
    bool SwingSteps(float dtMs) { const bool on = rw_.swingFeet && intent_.on() && intent_.held() && hands_.playing(); if (on) swingStepsMs_ += dtMs; return on; }
    Output Step(float dtMs, const LockAim* aim = nullptr) {
        Output o = hands_.Step(dtMs, aim);
        if (rw_.split) {
            const Output f = feet_.Step(dtMs);
            // swing_feet: a swing held whole (any weapon, or none) plays the steps the player made with it, from the same clip.
            if (!hands_.facing() && !SwingSteps(dtMs)) {   // turning to the foe: everything is let go, the feet too
                o.buttons = (o.buttons & ~kFootBits) | (f.buttons & kFootBits);
                for (size_t a = 0; a < kAxisCount; ++a) if (IsMoveAxis(Axis(a))) o.axes[a] = f.axes[a];
            }
        }
        if (rw_.keepGuard) {   // guards across cuts, 0.5 s double-tap thrust guard, 2H offhand protection, and SwapHands guard
            const bool cut = hands_.moves() != guardMoves_;
            guardMoves_ = hands_.moves();
            o.axes[kGuardR] = guard_.Step(0, o.axes[kGuardR], dtMs, cut, rw_.spliceGuards);
            o.axes[kGuardL] = guard_.Step(1, o.axes[kGuardL], dtMs, cut, rw_.spliceGuards);
            sinceCutMs_ = cut ? 0.f : std::min(sinceCutMs_ + dtMs, kOffhandCutMs);
        }
        if (rw_.keepGuard && rw_.spliceGuards) {
            const uint32_t row = hands_.playing() ? RowOf(hands_.cursor()) : db_.rows();
            const bool recOffhand = row < db_.rows() && db_.row(row)[kMyOffhand] > .5f;
            const bool recAltGrip = row < db_.rows() && db_.row(row)[kMyOffhand + 1] > .5f;
            guard_.ProtectOffhand(o.axes[kGuardR], o.axes[kGuardL], seenOffhand_, recOffhand, sinceCutMs_);
            const bool altNow = seenAltGrip_ || o.axes[kGuardL] >= kGuardUp;
            o.buttons = swap_.Filter(o.buttons, 1u << uint32_t(Action::SwapHands), hands_.TakeSwapRise(), dtMs, altNow && !recAltGrip);
        }
        if (rw_.keepWeapon) {
            o.buttons = grab_.Filter(o.buttons, hands_.TakeGrabRises(), dtMs);
            if (grab_.letGo() != letGoSeen_) { letGoSeen_ = grab_.letGo(); letGoAtMs_ = clockMs_; }
        }
        if (intent_.on()) Commit(intent_.Step(dtMs, hands_.playing(), hands_.cursor()));
        clockMs_ += dtMs;
        look_.locked = hands_.locked();
        if (rw_.tipAim > 0) {
            if (!hands_.playing()) tip_.Set(TipTurn{});
            tip_.Step(dtMs);
            o.yaw = std::remainder(o.yaw + tip_.yaw(), 360.f); o.pitch += tip_.pitch();
        }
        sinceChooseMs_ += dtMs;
        out_ = o;
        return o;
    }
    // An event of the clone's own fight (FightWatch): combat_looks looks again at once on one that JoltsOn says, and lets go of a
    // whole swing it holds.
    void Event(const FightEvent& e) {
        if (!rw_.combatLooks || !JoltsOn(e)) return;
        intent_.Drop(); Commit(false); hands_.Jolt();
        ++jolts_;
    }
    // As Brain's.
    std::vector<uint16_t> TakeKeys() { return hands_.TakeKeys(); }
    void ReleaseKeys() { hands_.ReleaseKeys(); grab_.Release(); swap_.Release(); intent_.Drop(); Commit(false); guard_.Reset(); }
    // keep_weapon and clone_intent this life (since Reset): what they did.
    const GrabGuard& grab() const { return grab_; }
    const Intent& intent() const { return intent_; }
    // The last time the weapon left the clone's hand, said once ("" when it has not since the last call), and how many times.
    std::string TakeLoss() { std::string s; s.swap(lost_); return s; }
    uint32_t losses() const { return losses_; }
    uint32_t jolts() const { return jolts_; }   // combat_looks: looks again this life on a grab, a stuck hand or a clash
    // What the life line adds for keep_weapon and clone_intent: "" with both off.
    std::string LifeNote() const {
        std::string out;
        char b[400];
        if (intent_.on()) {
            const IntentCounts& c = intent_.counts();
            std::snprintf(b, sizeof b, "; attacks: %u begun at the start (%u held whole, %u cut short: %u hurt, %u foe down or gone; %u forced by the clock, %u finishing), %u entered half way; %.1f s of kicks, grabs or thrusts in reach (no wait); getting up favoured in %u looks, closing in urged in %u",
                          c.begun, c.whole, c.dropped, c.hurt, c.broken, c.forced, c.finishes, c.enteredMid, double(c.otherMs) / 1000.0, c.rises, c.closes);
            out += b;
            if (rw_.intentTune.intercept) {
                std::snprintf(b, sizeof b, "; clone_intercept: in reach early (a foe rushing in) in %u looks, not yet (one backing off) in %u", c.early, c.late);
                out += b;
            }
        }
        if (rw_.keepWeapon) {
            std::snprintf(b, sizeof b, "; grab presses: %u kept back, %u played (%u with a weapon in hand: the player's throws, drops, sheathes)",
                          grab_.hidden(), grab_.played(), grab_.letGo());
            out += b;
        }
        if (rw_.keepGuard) {
            std::snprintf(b, sizeof b, "; guards dropped at a cut: %u held over it, %u let go late, %u cut-thrusts blocked, %u offhand drops blocked; swap_hands: %u played, %u kept back, %u alt-grip blocked",
                          guard_.kept(), guard_.letGo(), guard_.thrustBlocked(), guard_.offhandKept(), swap_.played(), swap_.hidden(), swap_.altBlocked());
            out += b;
        }
        if (rw_.lock) {
            const auto& l = hands_.lockMs();
            float all = 0;
            for (float x : l) all += x;
            if (all > 0) {
                std::snprintf(b, sizeof b, "; camera lock: on %.0f%%, off turning to face %.0f%%, out of combat stance %.0f%%, off in the recording %.0f%%, no foe found %.0f%%",
                              100.0 * l[kLockedOn] / all, 100.0 * l[kLockFacing] / all, 100.0 * l[kLockNoStance] / all, 100.0 * l[kLockRecordedOff] / all,
                              100.0 * l[kLockNoTarget] / all);
                out += b;
            }
        }
        if (rw_.axisCarry) {
            std::snprintf(b, sizeof b, "; mouse samples past the game's limit: %u", hands_.capped());
            out += b;
        }
        if (rw_.combatLooks) {
            std::snprintf(b, sizeof b, "; looked again on a grab, a stuck hand or a clash: %u times", jolts_);
            out += b;
        }
        if (windup_) {
            std::snprintf(b, sizeof b, "; foe_windup: looks with the foe neutral %u, raised %u, drawn back %u, thrust out %u, not read %u",
                          windupSeen_[1], windupSeen_[2], windupSeen_[3], windupSeen_[4], windupSeen_[0]);
            out += b;
        }
        if (hist_) {
            std::snprintf(b, sizeof b, "; anticipation: looks with the foe's last %.1f s read %u (its weapon had just swung at %u), not read %u",
                          double(kHistMs) / 1000.0, histRead_, histSwung_, histNot_);
            out += b;
        }
        if (rhythm_) {
            std::snprintf(b, sizeof b, "; rhythm (5 s): %u looks (press %u, trade %u, reset %u, circle %u)",
                          rhythmRead_, rhythmPostures_[0], rhythmPostures_[1], rhythmPostures_[2], rhythmPostures_[3]);
            out += b;
        }
        if (rw_.split && rw_.swingFeet && intent_.on()) {
            std::snprintf(b, sizeof b, "; swing_feet: %.1f s of held swings played their own steps", double(swingStepsMs_) / 1000.0);
            out += b;
        }
        if (lifeRecall_.bound()) {
            std::snprintf(b, sizeof b, "; recall_lives: %zu moves it was hurt playing are minded (%u hurts so far)", lifeRecall_.moves(), lifeRecall_.hurts());
            out += b;
        }
        std::snprintf(b, sizeof b, "; weapon left its hand %u times", losses_);
        return out + b;
    }
    float PrevTurn() const { return hands_.PrevTurn(); }
    float PrevLook() const { return hands_.PrevLook(); }
    uint32_t buttons() const { return out_.buttons; }
    float guardR() const { return out_.axes[kGuardR]; }
    float guardL() const { return out_.axes[kGuardL]; }
    float yaw() const { return out_.yaw; }
    float pitch() const { return out_.pitch; }
    bool playing() const { return hands_.playing(); }
    uint32_t cursor() const { return hands_.cursor(); }
    float ClipMs() const { return hands_.ClipMs(); }
    uint32_t turns() const { return hands_.turns(); }
    uint32_t hurtMoves() const { return hands_.hurtMoves(); }
    const LookTrace& lastLook() const { return hands_.lastLook(); }
    const DriverLook& look() const { return look_; }
    const Chooser& chooser() const { return chooser_; }
    // Rows never picked (hsm_clone_veto.h Veto::data, which outlives this), and the moves playing stopped so that the next look
    // starts others.
    void SetVeto(const uint8_t* v) { hands_.SetVeto(v); feet_.SetVeto(v); }
    // arena_edge: how open it is round the clone, ways taken from where its camera faces (the client looks, hsm_clone_edge.h).
    void SetClearance(const Clearance& c) { clear_ = c; }
    const Clearance& clearance() const { return clear_; }
    TipAim& tipAim() { return tip_; }   // tip_aim: what it turned, for Fetch.log
    void Stop() { hands_.Stop(); feet_.Stop(); intent_.Drop(); }
    const Brain& hands() const { return hands_; }
    const Brain& feet() const { return feet_; }
    // The last row starting at or before a sample.
    uint32_t RowOf(uint32_t sample) const { return db_.RowAt(sample); }
private:
    static bool IsMoveAxis(Axis a) { return a == Axis::MoveForward || a == Axis::MoveRight; }
    void Weigh(bool bare, Situ situ = Situ::None, bool downHead = false) {
        const auto& hands = rw_.split ? (bare ? handsBare_ : handsW_) : (bare ? oneBare_ : one_);
        if (situ == Situ::None && !downHead) hands_.SetWeights(hands.data());
        else {   // situ_weights or learned head-biased downed target
            situW_ = hands;
            if (situ != Situ::None) AddSitu(situW_.data(), situ);
            if (downHead) { situW_[19] = std::max(situW_[19], 1.5f); situW_[20] = std::max(situW_[20], 1.5f); situW_[21] = std::max(situW_[21], 1.5f); }
            hands_.SetWeights(situW_.data());
        }
        if (rw_.split) feet_.SetWeights(bare ? feetBare_.data() : feetW_.data());
    }
    const Db& db_;
    Rework rw_;
    Brain hands_, feet_;
    std::array<float, kFeatures> one_{}, oneBare_{}, handsW_{}, handsBare_{}, feetW_{}, feetBare_{}, situW_{};
    LifeRecall lifeRecall_;
    uint32_t lives_ = 0, jolts_ = 0, hurtSeen_ = 0;
    Output out_;
    DriverLook look_;
    Chooser chooser_;
    const Purposes* purposes_ = nullptr;
    const Phases* phases_ = nullptr;
    const FeetNet* feetNet_ = nullptr;
    const Habits* habits_ = nullptr;
    std::array<float, kContexts * kMoves> habitCost_{};
    float habitHealth_ = -1;
    std::array<float, kFootWays> footCost_{};
    const uint8_t* footWay_ = nullptr;
    Clearance clear_;
    std::array<float, kFootWays> edgeCost_{};
    TipAim tip_;
    GuardBridge guard_;
    SwapGuard swap_;
    bool seenOffhand_ = false, seenAltGrip_ = false;
    uint32_t guardMoves_ = 0;   // hands_.moves() at the last Step (keep_guard: a new one is a cut)
    float sinceCutMs_ = kOffhandCutMs;   // since that cut, up to kOffhandCutMs (splice_guards' offhand rule)
    const WindupRows* windup_ = nullptr;          // foe_windup: the recording's rows (null: off)
    Windup foeWindup_ = Windup::Unknown;          // the clone's foe's, at the last SetFoeArms
    std::array<float, kWindups> windupCost_{};
    std::array<uint32_t, kWindups> windupSeen_{};  // looks, by the foe's wind-up, this life
    RowSeen liveSeen_{};                          // combat_aware: live Seen v2/v3 state for hands_
    const FoeHistRows* hist_ = nullptr;           // anticipation: the recording's rows (null: off)
    FoeHistLive histLive_;
    uint32_t histRead_ = 0, histSwung_ = 0, histNot_ = 0;   // looks this life: read, of them just swung, not read
    const RhythmModel* rhythm_ = nullptr;         // rhythm: 5-second macro-tempo model (null: off)
    RhythmLive rhythmLive_;
    std::array<float, kRhythmPostures> rhythmCost_{};
    std::array<uint32_t, kRhythmPostures> rhythmPostures_{};
    uint32_t rhythmRead_ = 0;
    bool downAimOn_ = false;
    float downBias_ = 0.f;
    std::array<float, kRowKinds> feetIntent_{};   // clone_rise and clone_close's costs, for the feet
    float swingStepsMs_ = 0;    // swing_feet: how long the steps came from the swing's own clip, this life
    float sinceChooseMs_ = 0;
    GrabGuard grab_;
    Intent intent_;
    bool armed_ = false, seenOnce_ = false;
    uint32_t losses_ = 0;
    std::string lost_;
    float clockMs_ = 0;
    static constexpr float kLetGoMs = 1500.f;   // a loss this soon after a grab press played with the weapon in hand is that press's
    uint32_t letGoSeen_ = 0;                    // grab_.letGo() at the last Step
    float letGoAtMs_ = -1;                      // clockMs_ when the last such press began, -1: none
};

}  // namespace hsm::clone
