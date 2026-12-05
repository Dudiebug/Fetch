// Style clones: fight anyone's way of fighting. Fetch.ini record=1 writes Clones/<name>.hsmclone as a player plays: rows of what
// they saw and the input stream that followed, with their name and kit. Anyone given that file sets [mod] clone=<name>, and
// a fighter wearing that kit joins their offline fights. A few times a second its Brain finds the row closest to its own
// fight and plays on from there, so every swing and step is the player's own, chosen by the situation. It imitates habits; it
// cannot be them: the physics never repeats, and it does not plan. A file comes from someone else: Db::Load trusts none of it.
// Pure logic: client/Fetch writes the file and plays it. docs/CLONE.md.
#pragma once
#include "hsm_clone_axis.h"
#include "hsm_clone_events.h"
#include "hsm_clone_input.h"
#include "hsm_clone_seen.h"
#include "hsm_input.h"
#include "hsm_owner.h"
#include "hsm_protocol.h"
#include "hsm_weapon_types.h"
#include "sync/hsm_lockon.h"
#include "sync/hsm_pose.h"
#include "util/hsm_gzip.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr int kFeatures = 127;
constexpr uint32_t kVersion = 3;
// Where a row keeps what a fighter can tell past the body positions and the input. Features has the whole list.
constexpr int kMyReach = 42, kFoeReach = 44, kLoose = 50, kFoeHealth = 54, kFoeFacing = 76, kMyHealth = 79, kFoeArmor = 94, kMyArmor = 101, kArmorKnown = 108, kMyType = 109, kFoeType = 111, kFoeHit = 113, kMyHit = 120;
constexpr int kMyOffhand = 46;       // the left hand on the shaft of a two handed grip
constexpr int kParts = 7;            // VitalsMsg::partHealth: head, upper, lower, arm R, arm L, leg R, leg L
constexpr int kUpperArmL = 10, kUpperArmR = 14;
constexpr float kQueryMs = 200.f;    // how often the clone looks again; a swing longer than this goes on by the stay bonus
constexpr float kStay = 0.50f;       // the row ahead of the one playing is taken at this share of its cost: no needless cuts
                                     // (.75 before 0.7.4, which cut a polearm's 354 ms swings into 0.2-0.3 s pieces)
constexpr uint32_t kStayReach = 15;  // samples ahead a row still counts as the same clip
constexpr float kStayReachMs = 120.f;   // or this long ahead (from 0.7.1): a row is at least kRowMinMs after the last, which
                                        // is more than kStayReach samples above about 330 frames a second
constexpr float kPrevMs = 150.f;     // the recent mouse movement a row is matched on
constexpr float kMaxTurnFixDeg = 30.f;
constexpr int kPelvis = 0, kHead = 8, kHandL = 12, kHandR = 16, kFootL = 19, kFootR = 22;
constexpr int kKeyBit = 12;          // Action::KeyForward; Back, Left, Right follow
constexpr int kRunBit = int(Action::Run);
constexpr uint32_t kRowEvery = 3;    // one row every third sample (~18 a second); the stream keeps every sample
constexpr float kRowMinMs = 45.f;    // and no sooner than this after the last one: above 66 frames a second a sample is a frame, and
                                     // every third was 42 rows a second at 125, twice the file for the same play
constexpr float kMaxRange = 1500.f;  // uu: further than this nobody is fighting
constexpr float kMaxDtMs = 100.f, kFirstDtMs = 16.f, kMaxTurnDeg = 45.f;
constexpr uint32_t kMaxRows = 3000000, kMaxSamples = 9000000, kMaxBlock = 64u << 20, kMaxStepSamples = 32;
constexpr size_t kMaxFile = size_t(1) << 30, kMaxName = 32;
constexpr size_t kMaxWrite = kMaxFile / 4 * 3;   // where recording stops: a file past kMaxFile would load for nobody
constexpr uint32_t kScanRows = 500000;           // rows one Look searches, about 8 h of play and 4 ms: a longer file takes turns
// What the clone copies (Db::LeftOut). The file keeps everything; the clone plays the fighting, not what came after it.
constexpr float kWalkOffM = 2.5f;      // a beaten foe further than this: the player was walking off, not finishing it
constexpr float kIdleOutMs = 3000.f;   // no input at all for this long: a pause, a menu or a wait, not fighting
constexpr float kDownMismatch = 1e3f;  // a row where someone else is on the ground: taken only when no row agrees
constexpr int kFoeDowned = 66, kFoeFallen = 74, kFoeOut = 75, kMyFallen = 90, kMyDowned = 91;   // Features: the flags of who is down
// What the clone minds in a fight, besides what the row says. Pain: the health its parts lost in the last kPainMs, split by
// where the foe stood (within kSideDeg of straight ahead, or not), full at kPainFull (a solid hit; a light one is half).
constexpr float kPainMs = 1000.f, kPainFull = 0.1f, kSideDeg = 60.f, kPainWeight = 4.f;
// Recall: a move picked again within kRepeatMs costs kRepeatCost times as much; one it lost kHurtMin or more of a part's health
// playing costs kFailCost times for kFailMs. Rows within kSameRows of a move's are the same move.
constexpr float kRepeatMs = 3000.f, kRepeatCost = 2.f, kFailMs = 10000.f, kFailCost = 4.f, kHurtMin = 0.01f;
constexpr uint32_t kSameRows = 9, kRecallMoves = 64;
// Facing: a foe further than kFaceDeg off the camera is turned to first, at kFaceTurnDegS until within kFacedDeg, when it hurts
// from there or the move picked had it in front (kMisfitDeg off this one); one behind (kBehindDeg) within kFaceNearM, always.
// After kFaceGiveUpMs the clone fights as it stands, and does not turn so again for kFaceRestMs.
constexpr float kFaceDeg = 75.f, kBehindDeg = 110.f, kFaceNearM = 4.5f, kMisfitDeg = 60.f, kFacedDeg = 20.f, kFaceTurnDegS = 360.f, kFaceGiveUpMs = 1500.f, kFaceRestMs = 1000.f;
// The rework (docs/CLONE.md, "The rework"): each part has its own setting, and with all of them off the clone plays as it did.
// Going nowhere: moving with the foe past kFarM, and neither within kWalkOffM of it nor newly armed kReachMs later. Waiting:
// kWaitOutMs or more with no keys, a still mouse and both arms down while the foe stands out of reach.
constexpr float kFarM = 4.f, kReachMs = 4000.f, kWaitOutMs = 1000.f, kStillMouse = .02f;
constexpr float kGateCost = kDownMismatch / 2;   // the weapon gate: a row of another weapon type, taken only when none agrees
constexpr float kOffLabel = kDownMismatch / 4;   // a row whose label the clone does not allow now (its purpose), likewise
constexpr uint32_t kGateMinRows = 1000;          // about a minute of play: a weapon type with less is not gated
constexpr float kGrabMostMs = 2000.f;             // keep_weapon: a recorded grab press longer than this plays this long
// keep_weapon: a recorded grab press the brain came to the start of (Brain::TakeGrabRises).
struct GrabRise { float ms = 0; bool held = false; };   // ms 0: none; held: the player's hand held something as it began
constexpr float kSwingMs = 100.f;                // hold a swing: the clip playing is mid-swing when its next kSwingMs moves the mouse fast
// Events (hsm_clone_events.h) belong to the Play block just before them. An older Fetch skips a kind it does not know.
// More holds the event kinds added since (hsm_clone_events.h): it follows the Events block. Input (hsm_clone_input.h): the
// sensitivity and the keys of things other than the fighter, after More. Later (pre12 on): the event kinds added since pre11, and
// every kind added after (hsm_clone_events.h LaterKind), after Input. A new kind of event goes in Later, never in a new block.
// Seen (0.2.0 on, hsm_clone_seen.h): what else the recorder saw at each row of the play, after Later. Packed (0.4.0 on,
// hsm_clone_pack.h): a run of the blocks above, deflated; a reader expands it first (ExpandRecording), and Load reads only the
// expanded file. An older Fetch skips it, and so plays only what is not packed.
enum class Block : uint8_t { Play = 1, Name = 2, Kit = 3, Events = 4, More = 5, Input = 6, Later = 7, Seen = 8, Packed = 9 };
// Never played: the camera lock flips the player's own setting, the middle button is a debug trace, Talk opens nothing here.
constexpr uint32_t kPlayable = ((1u << kActionCount) - 1) & ~(1u << uint32_t(Action::ToggleCameraLock) | 1u << uint32_t(Action::Talk) | 1u << uint32_t(Action::MiddleMouse));
// How much each feature counts, tuned on held-out recordings (the cost squares the difference, so these are squared).
constexpr float kWeights[kFeatures] = {0.64f, 0.64f, 0.64f, 1, 1, 1, 2.56f, 2.56f, 2.56f, 2.56f, 2.56f, 2.56f, 2.56f, 1, 1, 0.0625f, 0.0625f,
    0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 1, 1, 1, 1, 1, 0.0625f, 1, 1, 1, 1, 1, 1, 4, 4, 4};   // the rest: 0, replay never looks
// The foe's armour columns, counted only when both rows know it (Db::Cost): a fighter fights a knight in plate otherwise than a
// peasant. Tuned on held-out recordings like the rest (docs/CLONE.md); 0 turns it off.
constexpr float kArmourWeight = .5f;

// One frame of the player's input: every axis (a gamepad's too), the held buttons, how far the camera turned.
struct Sample { float dtMs, dyaw, dpitch; float axes[kAxisCount]; uint32_t buttons, end; };
static_assert(sizeof(Sample) == 60);
constexpr size_t kTurn = size_t(Axis::TurnMouse), kLook = size_t(Axis::LookMouse), kGuardR = size_t(Axis::RightGuard), kGuardL = size_t(Axis::LeftGuard);

// How a weapon swings: no weapon, then the game's seven types (WeaponType, same numbers), then the two that stand for a weapon of no
// known type: forged before recordings kept what it was made of, or a shield or a stool. Those go by length, and anything at least
// kLongReach long swings as a polearm whatever it is. A clip is only played with the group it was made with.
constexpr int kWeaponGroups = 10;
constexpr uint8_t kUntypedShort = 8, kUntypedMiddling = 9;
constexpr float kShortReach = .65f, kLongReach = 1.3f;
inline uint8_t WeaponGroup(float type, float metres) {
    if (!(metres > 0)) return 0;
    if (type >= 1 && type < float(kWeaponTypes)) return uint8_t(type);
    return metres < kShortReach ? kUntypedShort : metres < kLongReach ? kUntypedMiddling : uint8_t(WeaponType::Polearms);
}
// Two weapons: the longer one says how the fighter fights.
inline uint8_t WeaponGroupOf(const float* row) {
    const int hand = row[kMyReach + 1] > row[kMyReach] ? 1 : 0;
    return WeaponGroup(row[kMyType + hand], row[kMyReach + hand]);
}

// Where a fighter was hit since the row before and how hard: what each body part lost, health 100 being 1. Parts only fall to a hit
// (178 of 178 damage events in the recordings showed, and 179 of 181 falls had one); they heal slowly, which is no hit.
class Hurt {
public:
    void Forget() { have_ = false; }
    void Row(const VitalsMsg& v, float* out) {
        for (int i = 0; i < kParts; ++i) {
            out[i] = have_ ? std::max(0.f, last_[size_t(i)] - v.partHealth[size_t(i)]) / 100.f : 0.f;
            last_[size_t(i)] = v.partHealth[size_t(i)];
        }
        have_ = true;
    }
private:
    std::array<float, kParts> last_{};
    bool have_ = false;
};

// armor: how well each body part is covered, kParts values (ArmorCover), or null where nobody read it.
// forged: the WeaponType of what each hand holds, from its parts (ForgedWeaponType), or null. The class says the rest.
struct Seen { const sync::PoseFrame* pose; const VitalsMsg* vitals; const float* armor; const uint8_t* forged = nullptr; };

namespace detail {
struct Tip { sync::V3 at, vel; float armed; };
inline Tip TipOf(const sync::PoseFrame& p) {
    for (const auto& w : p.weapons) if (w.present) return {w.tip, w.vel, 1.f};
    return {p.bones[kHandR].pos, p.bones[kHandR].vel, 0.f};
}
inline float Height(const sync::PoseFrame& p) {
    return float((p.bones[kPelvis].pos.z - std::min(p.bones[kFootL].pos.z, p.bones[kFootR].pos.z)) / 100.0);
}
inline float Wrap(float deg) { deg = std::fmod(deg + 180.f, 360.f); return (deg < 0 ? deg + 360.f : deg) - 180.f; }
inline float Reach(const sync::WeaponSample& w) {   // blade base to tip: the same for a class however it is held
    if (!w.present) return 0;
    return std::min(float(std::sqrt((w.tip.x - w.base.x) * (w.tip.x - w.base.x) + (w.tip.y - w.base.y) * (w.tip.y - w.base.y) + (w.tip.z - w.base.z) * (w.tip.z - w.base.z)) / 100), 3.f);
}
inline float Share(float v, float full) { return std::isfinite(v) ? std::clamp(v / full, 0.f, 2.f) : 0.f; }
// Which way the chest points, from the line of the shoulders: a unit vector in the world, flat.
inline void Forward(const sync::PoseFrame& p, double& x, double& y) {
    const sync::V3 l = p.bones[kUpperArmL].pos, r = p.bones[kUpperArmR].pos;
    x = r.y - l.y; y = l.x - r.x;
    const double d = std::hypot(x, y);
    if (d < 1e-6) { x = 1; y = 0; return; }
    x /= d; y /= d;
}
}  // namespace detail

// What a fighter sees, in its own view: metres-ish, x ahead of its camera. tools/hsmclone.py features() is the same.
// loose: the weapon lying nearest to the fighter, or null. The order past feature 41: reach of both hands and the foe's; how the
// hands hold; the loose weapon; the foe's wounds, what it is doing and which way it faces; the fighter's own; the armor; the game's type of what each hand of both holds; the hits.
inline void Features(const Seen& me, const Seen& foe, const sync::V3* loose, float yawDeg, float pitchDeg, float prevTurn, float prevLook, uint32_t buttons, float guardR, float guardL, float* out) {
    const double r = double(yawDeg) * 3.14159265358979323846 / 180.0, c = std::cos(r), s = std::sin(r);
    const sync::V3 o = me.pose->bones[kPelvis].pos;
    int k = 0;
    auto at = [&](const sync::V3& p) {
        out[k++] = float(((p.x - o.x) * c + (p.y - o.y) * s) / 100); out[k++] = float((-(p.x - o.x) * s + (p.y - o.y) * c) / 100);
        out[k++] = float((p.z - o.z) / 100);
    };
    auto flat = [&](const sync::V3& v) { out[k++] = float((v.x * c + v.y * s) / 400); out[k++] = float((-v.x * s + v.y * c) / 400); };
    auto vel = [&](const sync::V3& v) { flat(v); out[k++] = float(v.z / 400); };
    const detail::Tip mine = detail::TipOf(*me.pose), theirs = detail::TipOf(*foe.pose);
    at(mine.at); vel(mine.vel);
    at(me.pose->bones[kHandL].pos);
    flat(me.pose->bones[kPelvis].vel);
    out[k++] = detail::Height(*me.pose);
    out[k++] = (pitchDeg > 180.f ? pitchDeg - 360.f : pitchDeg) / 60.f;
    out[k++] = mine.armed;
    out[k++] = me.pose->weapons[1].present ? 1.f : 0.f;
    const VitalsMsg& mv = *me.vitals; const VitalsMsg& fv = *foe.vitals;
    out[k++] = mv.stamina / 100.f;
    out[k++] = mv.consciousness / 100.f;
    const sync::V3 fp = foe.pose->bones[kPelvis].pos;
    const double fx = ((fp.x - o.x) * c + (fp.y - o.y) * s) / 100, fy = (-(fp.x - o.x) * s + (fp.y - o.y) * c) / 100;
    const double d = std::hypot(fx, fy) + 1e-3, reach = std::min(d, 3.0) + 0.25 * std::max(0.0, std::min(d - 3, 8.0));
    out[k++] = float(fx / d * reach); out[k++] = float(fy / d * reach);
    at(foe.pose->bones[kHead].pos);
    flat(foe.pose->bones[kPelvis].vel);
    at(theirs.at); vel(theirs.vel);
    out[k++] = theirs.armed;
    out[k++] = detail::Height(*foe.pose);
    out[k++] = fv.consciousness / 100.f;
    out[k++] = std::tanh(prevTurn / 60.f);
    out[k++] = std::tanh(prevLook / 30.f);
    for (int b = 0; b < 4; ++b) out[k++] = float(buttons >> (kKeyBit + b) & 1u);
    out[k++] = guardR; out[k++] = guardL; out[k++] = float(buttons >> kRunBit & 1u);
    for (const sync::PoseFrame* p : {me.pose, foe.pose}) for (const auto& w : p->weapons) out[k++] = detail::Reach(w);
    out[k++] = me.pose->grip.offhand; out[k++] = me.pose->grip.altGrip; out[k++] = me.pose->grip.mordhau; out[k++] = foe.pose->grip.offhand;
    if (loose) {
        const double lx = ((loose->x - o.x) * c + (loose->y - o.y) * s) / 100, ly = (-(loose->x - o.x) * s + (loose->y - o.y) * c) / 100;
        const double ld = std::hypot(lx, ly) + 1e-3, seen = std::min(ld, 3.0) + 0.25 * std::max(0.0, std::min(ld - 3, 8.0));
        out[k++] = float(lx / ld * seen); out[k++] = float(ly / ld * seen); out[k++] = std::clamp(float((loose->z - o.z) / 100), -5.f, 5.f); out[k++] = 1;
    } else for (int i = 0; i < 4; ++i) out[k++] = 0;
    auto wounds = [&](const VitalsMsg& v) {
        out[k++] = detail::Share(v.health, 100);
        for (int i = 0; i < kParts; ++i) out[k++] = detail::Share(v.partHealth[i], 100);
        out[k++] = detail::Share(v.bleeding, 100);
    };
    auto hurt = [&](const VitalsMsg& v) { out[k++] = float(std::popcount(v.severed)) / 4; out[k++] = float(std::popcount(v.dislocated)) / 4; };
    wounds(fv);
    out[k++] = detail::Share(fv.stamina, 100);
    hurt(fv);
    for (int b = 0; b < 8; ++b) out[k++] = float(fv.state >> b & 1u);
    out[k++] = float(fv.flags >> 1 & 1u); out[k++] = float(fv.flags >> 2 & 1u);   // fallen, knocked out
    double ax, ay;
    detail::Forward(*foe.pose, ax, ay);
    out[k++] = float(ax * c + ay * s); out[k++] = float(-ax * s + ay * c);
    const double tx = o.x - fp.x, ty = o.y - fp.y, td = std::hypot(tx, ty) + 1e-3;
    out[k++] = float((ax * tx + ay * ty) / td);   // 1: it faces the fighter, -1: its back is turned
    wounds(mv);
    hurt(mv);
    out[k++] = float(mv.flags >> 1 & 1u); out[k++] = float(mv.state & 1u);   // fallen, downed
    detail::Forward(*me.pose, ax, ay);
    out[k++] = float(ax * c + ay * s); out[k++] = float(-ax * s + ay * c);
    for (const Seen* w : {&foe, &me}) for (int i = 0; i < kParts; ++i) out[k++] = w->armor ? w->armor[i] : 0.f;
    out[k++] = foe.armor && me.armor ? 1.f : 0.f;
    auto type = [&](const Seen& w, int hand) {
        const sync::WeaponSample& held = w.pose->weapons[hand];
        const WeaponType t = held.present ? WeaponTypeOfClass(held.classHash) : WeaponType::Unknown;
        out[k++] = held.present ? float(t != WeaponType::Unknown ? uint8_t(t) : w.forged ? w.forged[hand] : 0) : 0.f;
    };
    type(me, 0); type(me, 1); type(foe, 0); type(foe, 1);
    while (k < kFeatures) out[k++] = 0;   // the hits: only Collector::Row knows the row before
}

// Who is on the ground in a row of Features: fallen, knocked out or downed.
inline bool FoeDown(const float* row) { return row[kFoeFallen] > .5f || row[kFoeOut] > .5f || row[kFoeDowned] > .5f; }
inline bool MeDown(const float* row) { return row[kMyFallen] > .5f || row[kMyDowned] > .5f; }
// The same off a fighter's vitals: fallen, knocked out or downed (Features' flags 74, 75, 66).
inline bool VitalsDown(const VitalsMsg& v) { return (v.flags >> 1 & 1u) || (v.flags >> 2 & 1u) || (v.state & 1u); }
// Whether a hand holds something, as a row of Features says: a weapon in it, or for the left hand the shaft of a two handed grip
// (keep_weapon, hsm_clone_grab.h). hand 0 the right, 1 the left.
inline bool HandHolds(const float* row, int hand) {
    return hand == 0 ? row[kMyReach] > 0 : row[kMyReach + 1] > 0 || row[kMyOffhand] > .5f;
}
// How far the foe is, in metres: Features squeezes it past 3 m (features 17 and 18).
inline float FoeMetres(const float* row) { const float r = std::hypot(row[17], row[18]); return r <= 3.f ? r : 3.f + (r - 3.f) / .25f; }
// Which way the foe is, in degrees off straight ahead: + to the right.
inline float FoeBearingDeg(const float* row) { return std::atan2(row[18], row[17]) * 57.29578f; }
// Why a row is not played. Played: it is.
// Nowhere and Waiting are left out only by a brain that is told to (Steer::leaveOut, leave_out=): kFarM, kWaitOutMs.
enum class Out : uint8_t { Played, WalkOff, Idle, Nowhere, Waiting };
constexpr size_t kOutKinds = 5;
// The recorder's foe is the nearest fighter, picked again twice a second: when another one takes its place, the foe a row sees
// is suddenly somewhere else (further than a fighter moves in the time, kFoeJumpMs and at least kFoeJumpM) or suddenly healthier
// (kFoeJumpHealth of a body part or more). What the player did next was for the new foe. From this version the recorder ends
// the stretch of play there; in older recordings it is read off these two signs (Db::FoeChangedAfter).
constexpr float kFoeJumpM = 1.f, kFoeJumpMs = 15.f, kFoeJumpHealth = .5f;

// What hurt the fighter lately (kPainMs), from the rows it saw: [0] with the foe in front, [1] behind or beside it. Db works it
// out for each recorded row and Brain for what the clone sees, the same way, so the two can be matched.
class Pain {
public:
    void Forget() { seen_.clear(); lost_ = 0; }
    // ms: a clock that only goes on.
    void Add(float ms, const float* row) {
        float health = 0;
        for (int i = 1; i <= kParts; ++i) health += row[kMyHealth + i];
        const bool behind = std::fabs(FoeBearingDeg(row)) > kSideDeg;
        lost_ = seen_.empty() ? 0.f : std::max(0.f, seen_.back().health - health);
        seen_.push_back({ms, health, behind});
        while (seen_.size() > 1 && seen_[1].ms <= ms - kPainMs) seen_.pop_front();   // the first one left is the window's start
    }
    // What the last Add lost: the move playing then was hurt.
    float lost() const { return lost_; }
    std::array<float, 2> Now() const {
        std::array<float, 2> p{};
        for (size_t i = 1; i < seen_.size(); ++i) p[seen_[i].behind] += std::max(0.f, seen_[i - 1].health - seen_[i].health);
        for (float& v : p) v = std::min(1.f, v / kPainFull);
        return p;
    }
private:
    struct Seen { float ms, health; bool behind; };
    std::deque<Seen> seen_;
    float lost_ = 0;
};

// The moves the clone tried this fight, as the rows they started at and ran to: one picked again soon, or one it was hurt
// playing, costs more, so it does something else unless nothing else comes near.
class Recall {
public:
    void Forget() { tried_.clear(); }
    // A move picked at this row; on: the one playing goes on to it (Brain's stay), not a new one.
    void Picked(uint32_t row, float ms, bool on) {
        if (on && !tried_.empty()) {
            Tried& t = tried_.back();
            t.last = std::max(t.last, row);
            if (!t.failed) t.until = ms + kRepeatMs;
            return;
        }
        std::erase_if(tried_, [&](const Tried& t) { return t.until <= ms; });
        if (tried_.size() >= kRecallMoves) tried_.erase(tried_.begin());
        tried_.push_back({row, row, ms + kRepeatMs, false});
    }
    // The move playing lost health.
    void Hurt(float ms) {
        if (tried_.empty()) return;
        tried_.back().failed = true;
        tried_.back().until = ms + kFailMs;
    }
    // What a row's cost is multiplied by. The move playing, going on forward, is no repeat (stay: the row ahead of it).
    float Cost(uint32_t row, float ms, bool stay) const {
        float c = 1.f;
        for (size_t i = 0; i < tried_.size(); ++i) {
            const Tried& t = tried_[i];
            if (t.until <= ms || row + kSameRows < t.first || row > t.last + kSameRows) continue;
            if (t.failed) c = std::max(c, kFailCost);
            else if (!stay && !(i + 1 == tried_.size() && row >= t.last)) c = std::max(c, kRepeatCost);
        }
        return c;
    }
    size_t moves() const { return tried_.size(); }
private:
    struct Tried { uint32_t first, last; float until; bool failed; };
    std::vector<Tried> tried_;
};
// What one Db::Nearest weighed, for the overlay that shows the clone thinking: the cheapest rows it found, cheapest first, and the
// row ahead of the one playing (its stay). Of a file over kScanRows rows, the cheapest are of the rows that Look scanned.
constexpr int kTraceTop = 8;
struct NearTrace {
    struct Top { uint32_t row = 0; float raw = 0, recall = 1, cost = 0; };   // cost: raw * recall, as Nearest weighs the row
    std::array<Top, kTraceTop> top{};
    int n = 0;
    uint32_t stay = 0;   // Db::rows(): none
    float stayRaw = 0, stayRecall = 1, stayCost = 0;   // stayCost: raw * kStay * recall
    void Clear(uint32_t none) { n = 0; stay = none; stayRaw = stayCost = 0; stayRecall = 1; }
    // A row dearer than this cannot get in.
    float limit() const { return n == kTraceTop ? top[kTraceTop - 1].cost : 3.4e38f; }
    void Keep(const Top& t) {
        if (!(t.cost < limit())) return;
        int i = n < kTraceTop ? n++ : kTraceTop - 1;
        for (; i > 0 && t.cost < top[size_t(i - 1)].cost; --i) top[size_t(i)] = top[size_t(i - 1)];
        top[size_t(i)] = t;
    }
};
// What the clone minds when it picks a row (Db::Nearest): none of it, by default. trace: what it weighed goes there.
// weights: what each feature counts (null: kWeights). stay: what the row ahead of the one playing costs, as a share. group: the
// weapon type the clone holds, for the weapon gate (-1: no gate). mult: what each row's cost is multiplied by (null: 1), none
// under 1 / widen. label and allow: a row whose label's bit is not in allow costs kOffLabel more. kind and kindMult: a row's
// kind, and what a row of each kind costs, times, in this search (1 or more). veto: a byte a row, 1 for a row that is not picked.
// sorts: more ways of putting rows in kinds, each with what a row of each kind costs, times, in this search (1 or more); a sort
// with no `of` is not used. Each part of the rework that needs one has its slot (kSortPhase and on).
struct RowSort { const uint8_t* of = nullptr; const float* mult = nullptr; };
constexpr int kFoeHist = 4;     // anticipation's values a row (hsm_clone_anticip.h FoeHist)
constexpr int kRhythmFeats = 6; // 5-second rhythm brain's values a row (hsm_clone_rhythm.h)
constexpr int kRowSorts = 7;
constexpr int kSortPhase = 0;   // fight phases (hsm_clone_habits.h); 1 is the feet net's (hsm_clone_feetnet.h kSortFeet), 2 arena_edge's,
                                // 3 clone_intent's, 4 habits' (hsm_clone_habits.h kSortHabits), 5 foe_windup's (hsm_clone_windup.h),
                                // 6 rhythm's (hsm_clone_rhythm.h kSortRhythm)
struct Mind {
    const std::array<float, 2>* pain = nullptr; const Recall* recall = nullptr; float ms = 0; NearTrace* trace = nullptr;
    const float* weights = nullptr; float stay = kStay; int group = -1;
    bool leaveOut = false;   // rows of going nowhere and of waiting are not picked either (Db::LeftOutMore)
    const float* mult = nullptr; float widen = 1;
    const uint8_t* label = nullptr; uint32_t allow = ~0u;
    const uint8_t* kind = nullptr; const float* kindMult = nullptr;
    const uint8_t* veto = nullptr;
    std::array<RowSort, kRowSorts> sorts{};
    // anticipation (hsm_clone_anticip.h): each row's kFoeHist values of the foe's last moments and whether it has them; the
    // clone's own now. A row that has them adds histW times their squared difference to its cost; one that has not, nothing.
    const float* hist = nullptr; const uint8_t* histKnown = nullptr; const float* histQ = nullptr; float histW = 0;
    // combat_aware (hsm_clone_seen.h): the clone's live Seen v2/v3 state (weapon placement, grips, stance, offhand tips).
    // Matched via SeenMatchCost against rows that recorded v2/v3; older rows contribute 0.
    const RowSeen* seenQ = nullptr;
    // rhythm (hsm_clone_rhythm.h): each row's 5-second macro-tempo summary and the clone's now; null: not minded.
    const float* rhythm = nullptr; const uint8_t* rhythmKnown = nullptr; const float* rhythmQ = nullptr; float rhythmW = 0;
};

// A file name from a player's name or a clone= value: letters, digits, - and _ only, so it cannot leave Clones/.
inline std::string FileStem(const std::string& name) {
    std::string o;
    for (char c : name) {
        if (o.size() >= kMaxName) break;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') o.push_back(c);
        else if (c == ' ') o.push_back('_');
    }
    return o.empty() ? "Player" : o;
}

inline void PutU32(std::vector<uint8_t>& o, uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i))); }
inline void PutBytes(std::vector<uint8_t>& o, const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); o.insert(o.end(), b, b + n); }
inline std::vector<uint8_t> FileHeader() {
    std::vector<uint8_t> o;
    PutBytes(o, "HSMCLONE", 8); PutU32(o, kVersion); PutU32(o, uint32_t(kFeatures));
    return o;
}
inline bool IsFileHeader(const uint8_t* d, size_t n) { const std::vector<uint8_t> h = FileHeader(); return n >= h.size() && std::memcmp(d, h.data(), h.size()) == 0; }
// A block: u8 kind, u32 length, payload, u32 crc32(payload). Blocks only ever go on the end, so a file grows session by
// session, and one cut short by a crash loses its last block alone.
inline std::vector<uint8_t> EncodeBlock(Block kind, const uint8_t* p, size_t n) {
    std::vector<uint8_t> o;
    o.reserve(n + 9);
    o.push_back(uint8_t(kind)); PutU32(o, uint32_t(n)); PutBytes(o, p, n); PutU32(o, util::Crc32(p, n));
    return o;
}

// A recording from before pre12 keeps no mouse sensitivity, but its samples show it. Off guard, Willie_BP turns the camera by
// exactly TurnMouse x sensitivity x kTurnPerCount degrees (x 0.75, x the 0.5 of its Look Sensiticity, x UE's yaw scale of 2.5),
// and while guarding by 1/kGuardTurn of that (x 0.005 x 10 x a Look Sensiticity eased to 0.25). Its turns come out at those two
// ratios, and at others while the guard eases in and out or the turn meets the pelvis limit. The guess is the ratio most turns
// share, each guarding turn counting at kGuardTurn times its own; pitch on those turns gives Invert Mouse by its sign. Too few
// turns agree (no mouse turning, or not recorded by Fetch): not known, and the mouse plays at the player's, as before.
class LookGuess {
public:
    static constexpr double kTurnPerCount = .9375, kGuardTurn = 80, kBin = .002;   // ratios within 0.2 % share a bin
    static constexpr uint32_t kMinVotes = 32;
    static constexpr double kMinShare = .03;   // of all turns
    void Add(const Sample& s) {
        if (s.end || !(std::fabs(s.axes[kTurn]) >= 1) || !(std::fabs(s.dyaw) > 1e-3f)) return;
        const double q = double(s.dyaw) / s.axes[kTurn] / kTurnPerCount;
        if (!(q > 1e-4 && q < 1e4)) return;
        const bool pitched = std::fabs(s.axes[kLook]) >= 1 && std::fabs(s.dpitch) > 1e-3f;
        votes_.push_back({int32_t(std::lround(std::log(q) / kBin)), float(q), pitched ? float(s.dpitch / s.axes[kLook] / kTurnPerCount) : 0.f});
    }
    LookScale Guess() const {
        std::map<int32_t, uint32_t> bins;
        for (const Vote& v : votes_) ++bins[v.bin];
        auto at = [&](int32_t b) { const auto i = bins.find(b); return i == bins.end() ? 0u : i->second; };
        auto around = [&](int32_t b) { return at(b - 1) + at(b) + at(b + 1); };
        const int32_t fold = int32_t(std::lround(std::log(kGuardTurn) / kBin));
        uint32_t best = 0;
        int32_t bin = 0;
        for (const auto& [b, n] : bins) {   // lowest first: a tie goes to the lower, so never to kGuardTurn x the answer
            if (around(b) < kMinVotes) continue;
            const uint32_t score = around(b) + around(b - fold);
            if (score > best) { best = score; bin = b; }
        }
        if (best < kMinVotes || best < kMinShare * double(votes_.size())) return {};
        std::vector<float> q;
        std::vector<std::pair<float, float>> pitch;   // its pitch ratio, and its scale
        for (const Vote& v : votes_) {
            const float f = std::abs(v.bin - bin) <= 1 ? 1.f : std::abs(v.bin - (bin - fold)) <= 1 ? float(kGuardTurn) : 0.f;
            if (f > 0) { q.push_back(v.q * f); pitch.push_back({v.pitch, f}); }
        }
        std::nth_element(q.begin(), q.begin() + std::ptrdiff_t(q.size() / 2), q.end());
        const float sens = q[q.size() / 2];
        uint32_t up = 0, down = 0;   // the game pitches against the mouse unless inverted
        for (const auto& [p, f] : pitch)
            if (std::fabs(std::fabs(p) * f / sens - 1) < .01f) ++(p > 0 ? up : down);
        LookScale l = MakeLook(sens, up > down);
        l.guessed = l.known();
        return l;
    }
    size_t turns() const { return votes_.size(); }
private:
    struct Vote { int32_t bin; float q, pitch; };
    std::vector<Vote> votes_;
};

// crouch_fix: a Crouch Hold the recorder saw pressed and never saw let go. The recorder keeps a key held from the game's press
// event to its release event; a release that never reached the player's fighter (a menu had the keys, the fighter changed)
// left Crouch Hold held for minutes while the player stood (2026-12-03: 30,000 rows of one player's file, at standing height),
// and the clone played it: crouched until the game dropped it (Willie_BP: Crouched Height at most 60, nearly still). A crouch
// the player really held stands them low (Height under kStandHeight); a stuck one does not. On the ground (Fallen or Downed)
// the height tells nothing, and Crouch Hold does nothing to a fallen fighter's height (Root Height takes 35 off for Is
// Crouched or Fallen alike), while a clone playing it upright crouches. So a run of Crouch Hold at least kStuckCrouchMs long
// whose rows off the ground stand at least kStuckStandShare of the time, or that is all on the ground, is not played as held.
// The file is not changed.
constexpr float kStuckCrouchMs = 2000.f, kStandHeight = .5f, kStuckStandShare = .8f;
constexpr int kHeightFeature = 11;   // Features: detail::Height, the pelvis over the lower foot in metres
struct CrouchFix { uint32_t runs = 0; float ms = 0; };
// samples: the play's, in order; rowAt: each row's first sample, in order; heights: each row's Height; ground: each row's player
// on the ground (Features kMyFallen or kMyDowned).
inline CrouchFix UnstickCrouch(Sample* samples, uint32_t count, const uint32_t* rowAt, const float* heights, const uint8_t* ground, uint32_t rows) {
    constexpr uint32_t bit = 1u << uint32_t(Action::CrouchHold);
    CrouchFix fix;
    uint32_t r = 0;
    for (uint32_t a = 0; a < count;) {
        if (!(samples[a].buttons & bit)) { ++a; continue; }
        uint32_t b = a;
        float ms = 0;
        while (b < count && (samples[b].buttons & bit)) ms += samples[b++].dtMs;
        while (r < rows && rowAt[r] < a) ++r;
        uint32_t in = 0, up = 0, standing = 0;
        for (uint32_t k = r; k < rows && rowAt[k] < b; ++k) {
            ++in;
            if (ground[k]) continue;
            ++up;
            if (heights[k] >= kStandHeight) ++standing;
        }
        if (ms >= kStuckCrouchMs && in > 0 && float(standing) >= kStuckStandShare * float(up)) {
            for (uint32_t i = a; i < b; ++i) samples[i].buttons &= ~bit;
            ++fix.runs; fix.ms += ms;
        }
        a = b;
    }
    return fix;
}

// The recorder's side of crouch_fix: Crouch Hold pressed crouches the fighter at once (Willie_BP InpActEvt_Crouch_Hold: Is
// Crouched, unless its Body Skill is under 0.25), so Crouch Hold held while the fighter has not been crouched for
// kCrouchUnseenMs is a release the recorder missed (or a press the game did nothing with): Step says to let it go.
constexpr float kCrouchUnseenMs = 500.f;
class CrouchCheck {
public:
    bool Step(bool held, bool crouched, float dtMs) {
        ms_ = held && !crouched ? ms_ + dtMs : 0.f;
        if (ms_ < kCrouchUnseenMs) return false;
        ms_ = 0;
        return true;
    }
private:
    float ms_ = 0;
};

// crouch_fix, builds 26641406 on (Willie_BP InpActEvt_Crouch Hold, the field Is Crouched??): Crouch Hold is no longer held.
// A press let go within 0.2 s toggles Is Crouched??; one held past 0.2 s (at once after a jump: Dolphin Dive Interval) rests
// the fighter on the floor (Rest, Is Crouched?? on) when it stands still, or dives it (Dolphin Dive) when it moves. A recording's
// crouch keys, cut where its clips change, play as such presses: a tap leaves the clone crouched and nothing taps it up again, and
// a hold rests or dives it. Crouched or resting and nearly still, it drops (Crouched Height at most 60..85), at full health.
// So in these builds StandUp plays no crouch key from the recording. When the game has the clone crouched or resting while it is
// up for kStandWaitMs, it taps Crouch Hold for one frame (the press clears Rest, the release toggles crouch off), at most
// kStandTries times, then waits kStandBackOffMs (a ceiling over it keeps it crouched). A frame is far under 0.2 s.
constexpr uint32_t kCrouchBits = (1u << uint32_t(Action::CrouchHold)) | (1u << uint32_t(Action::CrouchKey));
constexpr float kStandWaitMs = 600.f, kStandBackOffMs = 5000.f, kCrouchToggleWaitMs = 100.f;
constexpr uint32_t kStandTries = 3;
class StandUp {
public:
    // buttons: what the clone would play. crouched: Is Crouched?? or Rest. hold: the clone is down (fallen, knocked out, downed)
    // or a press now would rest or dive it (Dolphin Dive Interval).
    // recCrouched: the recorded row being played is genuinely crouched while upright (height < kStandHeight and not down), so on
    // 7.0+ builds we tap CrouchHold for one frame to toggle crouch on and leave it crouched while the clip stays crouched.
    // recDive: the recorded player pressed CrouchHold and immediately went down (an intentional 7.0 dive, not a pre-7.0 upright
    // crouch hold), so CrouchHold is allowed through.
    uint32_t Step(uint32_t buttons, bool crouched, bool hold, float dtMs, bool recCrouched = false, bool recDive = false) {
        tapped_ = stood_ = false;
        if (recDive && (buttons & (1u << uint32_t(Action::CrouchHold)))) {
            tapping_ = false; waitMs_ = 0; crouchWaitMs_ = 0; tries_ = 0; ++divesPlayed;
            return buttons & ~(1u << uint32_t(Action::CrouchKey));
        }
        buttons &= ~kCrouchBits;
        if (tapping_) { tapping_ = false; return buttons; }   // the release: one frame after the press
        if (recCrouched) {
            waitMs_ = 0; tries_ = 0;
            if (crouched || hold) { crouchWaitMs_ = 0; return buttons; }
            crouchWaitMs_ += dtMs;
            if (crouchWaitMs_ < kCrouchToggleWaitMs) return buttons;
            crouchWaitMs_ = 0; tapping_ = true; ++crouchTaps;
            return buttons | (1u << uint32_t(Action::CrouchHold));
        }
        crouchWaitMs_ = 0;
        if (!crouched) {
            if (tries_) { stood_ = true; ++stoodUp; }
            tries_ = 0; waitMs_ = 0;
            return buttons;
        }
        if (hold) { waitMs_ = 0; return buttons; }
        waitMs_ += dtMs;
        if (waitMs_ < (tries_ >= kStandTries ? kStandBackOffMs : kStandWaitMs)) return buttons;
        if (tries_ >= kStandTries) tries_ = 0;
        waitMs_ = 0; ++tries_; ++taps; tapping_ = tapped_ = true;
        return buttons | (1u << uint32_t(Action::CrouchHold));
    }
    bool tapped() const { return tapped_; }   // this Step pressed to stand
    bool stood() const { return stood_; }     // this Step saw it stand after its taps
    uint32_t tries() const { return tries_; }
    uint32_t taps = 0, stoodUp = 0, crouchTaps = 0, divesPlayed = 0;   // this life
private:
    float waitMs_ = 0, crouchWaitMs_ = 0;
    uint32_t tries_ = 0;
    bool tapping_ = false, tapped_ = false, stood_ = false;
};

class Db {
public:
    // crouch_fix (UnstickCrouch): on unless turned off before Load.
    void SetCrouchFix(bool on) { crouchFixOn_ = on; }
    const CrouchFix& crouchFix() const { return crouchFix_; }
    // false: not a clone file of this version, or no play in it. A bad or cut block ends the reading; what came before stands.
    // Everything played is forced within what a player's input can be.
    bool Load(const uint8_t* data, size_t size) {
        rows_ = 0; armourUnread_ = 0; feats_.clear(); hot_.clear(); starts_.clear(); samples_.clear(); name_.clear(); kit_.clear(); events_.clear(); blockStart_.clear(); blockKnown_.clear(); out_.clear(); leftOut_.fill(0); pain_.clear();
        blockLook_.clear(); keys_.clear(); presses_.clear(); sources_.clear(); blockSource_.clear(); seen_.clear(); seenRows_ = 0;
        blockRel_.clear(); relLow_ = relHigh_ = 1; crouchFix_ = CrouchFix{};
        // Whose play each Play block is: the Name in effect when it loads. A merged file has each source's Name before its play
        // (hsm_clone_merge.h); a Name with no play after it (the merged name, a rename) starts no source.
        std::string nameNow;
        bool named = false;      // a Name since the last Play block
        uint32_t playBase = 0, playSamples = 0;
        bool playOpen = false;   // the last block was a Play block that loaded: an Events block may follow it
        bool inputOpen = false;  // no block but its Events and More since that Play block: its Input block may follow
        bool moreOpen = false;   // the last block was its Events block: a More block may follow
        bool laterOpen = false;  // no block but its Events, More and Input since that Play block: its Later block may follow
        bool seenOpen = false;   // no block but those since that Play block: its Seen block may follow
        size_t blockEvents = 0;  // where that play's events start in events_
        // A play no More block followed is from before pre11, whose armour columns came from a slot table that was wrong (it read
        // greaves as a helmet): its rows say the armour is not known.
        size_t playRow = 0;
        bool playMore = true;
        auto closePlay = [&] {
            if (!playMore)
                for (size_t r = playRow; r < starts_.size(); ++r) std::fill_n(&feats_[r * kFeatures + kFoeArmor], kArmorKnown + 1 - kFoeArmor, 0.f);
            playMore = true;
        };
        if (size > kMaxFile || !IsFileHeader(data, size)) return false;
        for (size_t p = FileHeader().size(); size - p >= 9;) {
            uint32_t len, crc;
            const uint8_t kind = data[p];
            std::memcpy(&len, data + p + 1, 4);
            if (len > kMaxBlock || size - p - 9 < len) break;
            const uint8_t* d = data + p + 5;
            std::memcpy(&crc, d + len, 4);
            if (crc != util::Crc32(d, len)) break;
            if (kind == uint8_t(Block::Play)) {
                closePlay();
                playBase = uint32_t(samples_.size());
                playRow = starts_.size(); playMore = false;
                if (!AddPlay(d, len)) break;
                playSamples = uint32_t(samples_.size()) - playBase; playOpen = true; inputOpen = true; laterOpen = true; seenOpen = true;
                blockStart_.push_back(playBase); blockKnown_.push_back(0); blockLook_.push_back({});
                if (sources_.empty() || named) sources_.push_back(nameNow);
                named = false;
                blockSource_.push_back(uint32_t(sources_.size() - 1));
            } else if (kind == uint8_t(Block::Events)) {
                std::vector<FightEvent> got;   // a bad Events block is left out alone: the play it goes with stands
                blockEvents = events_.size();
                if (playOpen && events_.size() < kMaxEvents && ReadEventsPayload(d, len, playSamples, got) && events_.size() + got.size() <= kMaxEvents) {
                    for (FightEvent& e : got) { e.sample += playBase; events_.push_back(e); }
                    blockKnown_.back() = 1;
                    moreOpen = true;
                }
                playOpen = false;
                p += size_t(len) + 9;
                continue;
            } else if (kind == uint8_t(Block::More)) {
                std::vector<FightEvent> got;   // like an Events block, and merged with it in time order
                if (moreOpen && ReadEventsPayload(d, len, playSamples, got, kInMore) && events_.size() + got.size() <= kMaxEvents) {
                    playMore = true;
                    const size_t mid = events_.size();
                    for (FightEvent& e : got) { e.sample += playBase; events_.push_back(e); }
                    std::inplace_merge(events_.begin() + std::ptrdiff_t(blockEvents), events_.begin() + std::ptrdiff_t(mid), events_.end(),
                                       [](const FightEvent& a, const FightEvent& b) { return a.sample < b.sample; });
                }
                moreOpen = false;
                p += size_t(len) + 9;
                continue;
            } else if (kind == uint8_t(Block::Input)) {
                InputLog got;   // a bad one is left out alone, like an Events block
                if (inputOpen && ReadInputPayload(d, len, playSamples, got)) AddInput(got, playBase);
                playOpen = moreOpen = inputOpen = false;
                p += size_t(len) + 9;
                continue;
            } else if (kind == uint8_t(Block::Later)) {
                std::vector<FightEvent> got;   // like a More block, for a play whose events are known
                if (laterOpen && !blockKnown_.empty() && blockKnown_.back() && ReadEventsPayload(d, len, playSamples, got, kInLater) &&
                    events_.size() + got.size() <= kMaxEvents) {
                    const size_t mid = events_.size();
                    for (FightEvent& e : got) { e.sample += playBase; events_.push_back(e); }
                    std::inplace_merge(events_.begin() + std::ptrdiff_t(blockEvents), events_.begin() + std::ptrdiff_t(mid), events_.end(),
                                       [](const FightEvent& a, const FightEvent& b) { return a.sample < b.sample; });
                }
                playOpen = moreOpen = inputOpen = laterOpen = false;
                p += size_t(len) + 9;
                continue;
            } else if (kind == uint8_t(Block::Seen)) {
                std::vector<RowSeen> got;   // a bad one, or one that is not this play's, is left out alone
                if (seenOpen && ReadSeenPayload(d, len, uint32_t(starts_.size() - playRow), got)) {
                    seen_.resize(starts_.size());
                    std::copy(got.begin(), got.end(), seen_.begin() + std::ptrdiff_t(playRow));
                    seenRows_ += uint32_t(got.size());
                }
                playOpen = moreOpen = inputOpen = laterOpen = seenOpen = false;
                p += size_t(len) + 9;
                continue;
            }
            if (kind != uint8_t(Block::Play)) playOpen = inputOpen = laterOpen = seenOpen = false;
            moreOpen = false;
            if (kind == uint8_t(Block::Name) && len <= kMaxName * 4) { name_.assign(reinterpret_cast<const char*>(d), len); nameNow = name_; named = true; }
            if (kind == uint8_t(Block::Kit)) kit_.assign(d, d + len);
            p += size_t(len) + 9;
        }
        closePlay();
        rows_ = uint32_t(starts_.size());
        seen_.resize(rows_);
        if (crouchFixOn_ && !samples_.empty()) {   // over the whole play: a hold that runs on from one block into the next is one run
            std::vector<float> height(rows_);
            std::vector<uint8_t> ground(rows_);
            for (uint32_t i = 0; i < rows_; ++i) {
                const float* f = &feats_[size_t(i) * kFeatures];
                height[i] = f[kHeightFeature]; ground[i] = f[kMyFallen] > .5f || f[kMyDowned] > .5f ? 1 : 0;
            }
            crouchFix_ = UnstickCrouch(samples_.data(), uint32_t(samples_.size()), starts_.data(), height.data(), ground.data(), rows_);
        }
        ForgetUnreadArmour();
        GuessLooks();
        ScaleMouse();
        MarkGroups();
        if (sources_.size() == 1) sources_[0] = name_;   // one player's: the name it has now (a rename goes on the end)
        PairKeys();
        MarkLeftOut();
        MarkCrouched();
        MarkFoeChanges();
        MarkPain();
        PackHot();   // last: after everything that changes the rows
        return rows_ > 0;
    }
    // fast_scan=0 (the lab, the tests): Nearest reads the rows whole, as before 0.7.1. The pick and every cost are the same.
    void SetFastScan(bool on) { fastScan_ = on; }
    // Why the clone does not play this row (Out::Played: it does), and how many rows each reason left out.
    Out LeftOut(uint32_t row) const { return Out(out_[row]); }
    uint32_t LeftOutCount(Out why) const { return leftOut_[size_t(why)]; }
    // What more a brain may leave out of the rows that play: Out::Nowhere, Out::Waiting, or Out::Played for neither. Their
    // counts are in LeftOutCount; LeftOutCount(Out::Played) still counts them, as they play unless a brain says otherwise.
    Out LeftOutMore(uint32_t row) const { return Out(more_[row]); }
    // What else the recorder saw at a row (hsm_clone_seen.h): known is false where the recording is from before 0.2.0.
    const RowSeen& Seen(uint32_t row) const { return seen_[row]; }
    uint32_t SeenRows() const { return seenRows_; }
    // Whether the recorder's foe became another fighter right after this sample, read off the rows (kFoeJumpM): a brain told to
    // (Steer::foeCut) ends the clip there, as it does where the recording says the stretch ended.
    bool FoeChangedAfter(uint32_t sample) const { return (change_[sample >> 3] >> (sample & 7u) & 1u) != 0; }
    uint32_t FoeChanges() const { return changes_; }
    // The weapon type a row was played with (WeaponGroupOf), and how many rows the clone plays of each.
    uint8_t Group(uint32_t row) const { return group_[row]; }
    uint32_t GroupRows(uint8_t g) const { return g < kWeaponGroups ? groupRows_[g] : 0; }
    // Mouse counts a millisecond that make a swing for this player: the top quarter of their own moving samples.
    float SwingMouse() const { return swingMouse_; }
    // The play at this sample's mouse sensitivity over the file's common one (the median of its samples'): a play recorded at
    // twice the sensitivity moved the arm as far with half the mouse. 1 where it is not known, and everywhere in a file of one
    // sensitivity. Load reads the rows' recent mouse (Features 33, 34) at the common one, and the brain the mouse it plays.
    float MouseRel(uint32_t sample) const {
        if (blockRel_.empty()) return 1.f;
        const size_t b = size_t(std::upper_bound(blockStart_.begin(), blockStart_.end(), sample) - blockStart_.begin());
        return b ? blockRel_[b - 1] : 1.f;
    }
    float MouseRelLow() const { return relLow_; }
    float MouseRelHigh() const { return relHigh_; }
    // mouse_scale=0: the rows keep the mouse as recorded, whatever the sensitivity (before 0.7.1). Set before Load.
    void SetScaleMouse(bool on) { scaleMouse_ = on; }
    // Whether the clip playing at this sample is mid-swing: its next kSwingMs moves the mouse that fast.
    bool MidSwing(uint32_t at) const {
        float m = 0, held = 0;
        for (uint32_t i = at; i < samples_.size() && held < kSwingMs; ++i) {
            const Sample& x = samples_[i];
            m += (std::fabs(x.axes[kTurn]) + std::fabs(x.axes[kLook])) * MouseRel(i); held += x.dtMs;
            if (x.end) break;
        }
        return held > 0 && swingMouse_ > 0 && m / held >= swingMouse_;
    }
    // Rows whose armour the file says was read but which ForgetUnreadArmour took for not read.
    uint32_t ArmourUnreadRows() const { return armourUnread_; }
    const std::string& name() const { return name_; }
    const std::vector<uint8_t>& kit() const { return kit_; }   // the player's passport save: not checked here (CheckPassportSave)
    // Whose play the file holds: one name for a recording of one player, each one merged for a merged file (hsm_clone_merge.h),
    // in file order. A recording renamed and then recorded into further has the play before the rename under its old name.
    const std::vector<std::string>& sources() const { return sources_; }
    // The source a row's play came from: an index into sources().
    uint32_t SourceOf(uint32_t row) const {
        const size_t b = size_t(std::upper_bound(blockStart_.begin(), blockStart_.end(), starts_[row]) - blockStart_.begin());
        return b ? blockSource_[b - 1] : 0;
    }
    const std::string& source(uint32_t row) const { return sources_[SourceOf(row)]; }
    // Whether a Play block's payload is one Load takes (the rows within it, in order, finite; the samples finite), with its row
    // and sample counts. Not whether it fits after what is loaded already.
    static bool ValidPlay(const uint8_t* d, uint32_t len, uint32_t* rowsOut = nullptr, uint32_t* samplesOut = nullptr) {
        constexpr size_t rowBytes = kFeatures * 4 + 4;
        if (len < 8) return false;
        uint32_t rows, samples;
        std::memcpy(&rows, d, 4); std::memcpy(&samples, d + 4, 4);
        if (!samples || rows > kMaxRows || samples > kMaxSamples || size_t(len) != 8 + rows * rowBytes + samples * sizeof(Sample)) return false;
        const uint8_t* p = d + 8;
        uint32_t last = 0;
        for (uint32_t i = 0; i < rows; ++i, p += rowBytes) {
            float f[kFeatures];
            std::memcpy(f, p, kFeatures * 4);
            uint32_t at;
            std::memcpy(&at, p + kFeatures * 4, 4);
            if (at >= samples || (i && at < last)) return false;
            last = at;
            for (int k = 0; k < kFeatures; ++k) if (!std::isfinite(f[k])) return false;
        }
        for (uint32_t i = 0; i < samples; ++i, p += sizeof(Sample)) {
            Sample s;
            std::memcpy(&s, p, sizeof s);
            if (!std::isfinite(s.dtMs) || !std::isfinite(s.dyaw) || !std::isfinite(s.dpitch)) return false;
            for (size_t a = 0; a < kAxisCount; ++a) if (!std::isfinite(s.axes[a])) return false;
        }
        if (rowsOut) *rowsOut = rows;
        if (samplesOut) *samplesOut = samples;
        return true;
    }
    double PlayedSeconds() const { double ms = 0; for (const Sample& s : samples_) ms += s.dtMs; return ms / 1000; }
    uint32_t rows() const { return rows_; }
    // The fight's events in time order, sample counted over the whole file (sample(): the one each came before).
    const std::vector<FightEvent>& events() const { return events_; }
    // Whether the play at this sample has its events: a Play block an Events block followed. Not in a file from before events,
    // nor, in one from pre6, in a stretch where none happened (pre6 wrote no block then).
    bool EventsKnown(uint32_t sample) const {
        const size_t b = size_t(std::upper_bound(blockStart_.begin(), blockStart_.end(), sample) - blockStart_.begin());
        return b && blockKnown_[b - 1];
    }
    const Sample& sample(uint32_t i) const { return samples_[i]; }
    uint32_t samples() const { return uint32_t(samples_.size()); }
    // The sensitivity the play at this sample was recorded at (not known: a file from before pre12, or a bad Input block).
    LookScale Look(uint32_t sample) const {
        const size_t b = size_t(std::upper_bound(blockStart_.begin(), blockStart_.end(), sample) - blockStart_.begin());
        return b ? blockLook_[b - 1] : LookScale{};
    }
    // The keys of things other than the fighter that the recording pressed (hsm_clone_input.h). release: the released end of
    // the key pressed by `partner`; a press with a partner is held until its release plays. partner -1: a key with one end only.
    struct Key { std::string cls, fn; int32_t partner = -1; bool release = false; };
    struct KeyAt { uint32_t sample; uint16_t key; };   // the sample it came before, counted over the whole file
    const std::vector<Key>& keys() const { return keys_; }
    const std::vector<KeyAt>& presses() const { return presses_; }
    // The first press at or after this sample.
    size_t PressFrom(uint32_t sample) const {
        return size_t(std::lower_bound(presses_.begin(), presses_.end(), sample, [](const KeyAt& k, uint32_t v) { return k.sample < v; }) - presses_.begin());
    }
    uint32_t start(uint32_t row) const { return starts_[row]; }
    // The last row starting at or before a sample (0 when none does).
    uint32_t RowAt(uint32_t sample) const {
        const auto b = starts_.begin(), e = starts_.begin() + rows_;
        const uint32_t i = uint32_t(std::upper_bound(b, e, sample) - b);
        return i > 0 ? i - 1 : 0;
    }
    const float* row(uint32_t i) const { return &feats_[size_t(i) * kFeatures]; }
    // True when row r is genuinely crouched while upright (not fallen/downed, pelvis below kStandHeight).
    // True when row r was genuinely crouched: exact Seen v3 stance flag when available, else height < kStandHeight with a
    // CrouchHold/CrouchKey press in the same unbroken crouch stretch (never a jump, lean, or flying dip where crouch was not pressed).
    bool RowCrouched(uint32_t r) const { return r < crouched_.size() && crouched_[r] != 0; }
    // True when row r begins an intentional 7.0 dive: upright now, and the player goes down within ~0.5 s in the same segment.
    bool RowDive(uint32_t r) const {
        if (r >= rows_ || MeDown(row(r))) return false;
        const uint32_t lim = std::min(rows_, r + 10u);
        for (uint32_t k = r + 1; k < lim; ++k) {
            const uint32_t s0 = starts_[k - 1], s1 = starts_[k];
            for (uint32_t s = s0; s < s1 && s < samples_.size(); ++s) if (samples_[s].end) return false;
            if (MeDown(row(k))) return true;
        }
        return false;
    }
    // What hurt the player at this row (Pain::Now), as the clone's own pain is matched with it.
    std::array<float, 2> pain(uint32_t i) const { return pain_[i]; }
    // A row where a different one of the two is on the ground costs kDownMismatch more: a standing foe is never struck as if
    // it lay there, nor does a clone on its feet play a player getting up. With pain, the row's is matched with it.
    float Cost(uint32_t i, const float* q, float limit = 3.4e38f, const std::array<float, 2>* pain = nullptr, const float* weights = nullptr) const {
        const float* f = row(i);
        const float* w = weights ? weights : kWeights;
        float c = FoeDown(f) != FoeDown(q) || MeDown(f) != MeDown(q) ? kDownMismatch : 0.f;
        if (pain) for (int k = 0; k < 2; ++k) { const float e = pain_[i][k] - (*pain)[k]; c += kPainWeight * e * e; }
        for (int k = 0; k < kFeatures && c < limit; ++k) { const float e = f[k] - q[k]; c += w[k] * e * e; }
        // What the foe wears, when both know it: a recording from before armour was read, or a moment it was not, says nothing.
        if (kArmourWeight > 0 && f[kArmorKnown] > .5f && q[kArmorKnown] > .5f)
            for (int k = kFoeArmor; k < kFoeArmor + kParts && c < limit; ++k) { const float e = f[k] - q[k]; c += kArmourWeight * e * e; }
        return c;
    }
    // A weight set's nonzero weights as Nearest's scan reads them off the packed rows (PackHot), in feature order. n < 0: one
    // falls outside them, and the rows are read whole.
    struct HotWeights { std::array<uint8_t, kFeatures> slot{}, k{}; std::array<float, kFeatures> w{}; int n = 0; };
    static HotWeights HotOf(const float* weights) {
        HotWeights h;
        for (int k = 0; k < kFeatures; ++k) {
            if (weights[k] == 0.f) continue;   // adds nothing: c + 0 is c
            const int slot = HotSlot(k);
            if (slot < 0) { h.n = -1; return h; }
            h.slot[size_t(h.n)] = uint8_t(slot); h.k[size_t(h.n)] = uint8_t(k); h.w[size_t(h.n)] = weights[k]; ++h.n;
        }
        return h;
    }
    // Cost off the packed rows: the same terms, added in the same order, cut at the same points (a term of weight 0 adds nothing,
    // so leaving it out changes no sum and no cut), so the same cost to the bit.
    float CostHot(uint32_t i, const float* q, float limit, const std::array<float, 2>* pain, const HotWeights& hw, bool qFoeDown, bool qMeDown, bool qArmour) const {
        const float* f = &hot_[size_t(i) * kHot];
        const uint32_t flags = uint32_t(f[kHotFlags]);
        float c = ((flags & 1u) != 0) != qFoeDown || ((flags & 2u) != 0) != qMeDown ? kDownMismatch : 0.f;
        if (pain) for (int k = 0; k < 2; ++k) { const float e = pain_[i][k] - (*pain)[k]; c += kPainWeight * e * e; }
        for (int n = 0; n < hw.n && c < limit; ++n) { const float e = f[hw.slot[size_t(n)]] - q[hw.k[size_t(n)]]; c += hw.w[size_t(n)] * e * e; }
        if (kArmourWeight > 0 && (flags & 4u) && qArmour)
            for (int k = 0; k < kParts && c < limit; ++k) { const float e = f[kHotArmour + k] - q[kFoeArmor + k]; c += kArmourWeight * e * e; }
        return c;
    }
    // The first row of the clip playing at sample `at`, within reach and before its stretch of play ends. rows(): none, or
    // that row is left out.
    uint32_t RowAhead(uint32_t at) const {
        const uint32_t i = uint32_t(std::lower_bound(starts_.begin(), starts_.end(), at) - starts_.begin());
        if (i >= rows_ || starts_[i] - at > kStayReach * 8 || !Plays(i)) return rows_;
        float ms = 0;
        for (uint32_t s = at; s < starts_[i]; ++s) { if (samples_[s].end) return rows_; ms += samples_[s].dtMs; }
        return starts_[i] - at <= kStayReach || ms <= kStayReachMs ? i : rows_;
    }
    // The closest row the clone plays; `stay` (a row, or rows()) gets the stay bonus and wins a tie. What it minds: its pain is
    // matched, and what it recalls multiplies a row's cost (never below it, so a row already too dear is not looked up).
    // With a trace, a row's cost is worked out on past the best so far, up to the trace's limit, so the cheapest kTraceTop are
    // known; the row picked is the same, as a cost cut short is never under the best so far and the rest only adds to it.
    uint32_t Nearest(const float* q, uint32_t stay, uint32_t from = 0, uint32_t count = kScanRows, const Mind& mind = {}) const {
        const bool less = mind.leaveOut && playedLess_ > 0;   // none left without them: they play
        if (stay < rows_ && (!Plays(stay) || (less && more_[stay]) || (mind.veto && mind.veto[stay]))) stay = rows_;
        uint32_t best = stay;
        // What a row costs past its distance: the gate and the label add, then its multiplier.
        auto added = [&](uint32_t i) {
            float a = 0;
            if (mind.group >= 0 && group_[i] != uint8_t(mind.group)) a += kGateCost;
            if (mind.label && !(mind.allow >> (mind.label[i] & 31u) & 1u)) a += kOffLabel;
            if (mind.histQ && mind.histKnown[i])
                for (int k = 0; k < kFoeHist; ++k) { const float e = mind.hist[size_t(i) * kFoeHist + size_t(k)] - mind.histQ[k]; a += mind.histW * e * e; }
            if (mind.seenQ && i < seen_.size()) a += SeenMatchCost(*mind.seenQ, seen_[i]);
            if (mind.rhythmQ && mind.rhythmKnown[i])
                for (int k = 0; k < kRhythmFeats; ++k) { const float e = mind.rhythm[size_t(i) * kRhythmFeats + size_t(k)] - mind.rhythmQ[k]; a += mind.rhythmW * e * e; }
            return a;
        };
        // The packed rows when the weights read nothing else (PackHot); else the rows whole. The same costs either way.
        const HotWeights hw = fastScan_ && !hot_.empty() ? HotOf(mind.weights ? mind.weights : kWeights) : HotWeights{{}, {}, {}, -1};
        const bool qFoeDown = FoeDown(q), qMeDown = MeDown(q), qArmour = q[kArmorKnown] > .5f;
        auto whole = [&](uint32_t i, float limit) {
            const float a = added(i);
            float m = (mind.mult ? mind.mult[i] : 1.f) * (mind.kindMult ? mind.kindMult[mind.kind[i]] : 1.f);
            for (const RowSort& s : mind.sorts) if (s.of) m *= s.mult[s.of[i]];
            const float lim = limit * mind.widen - a;
            return ((hw.n >= 0 ? CostHot(i, q, lim, mind.pain, hw, qFoeDown, qMeDown, qArmour) : Cost(i, q, lim, mind.pain, mind.weights)) + a) * m;
        };
        float cost = stay < rows_ ? whole(stay, 3.4e38f) * mind.stay * (mind.recall ? mind.recall->Cost(stay, mind.ms, true) : 1.f) : 3.4e38f;
        NearTrace* const t = mind.trace;
        if (t) {
            t->Clear(rows_);
            if (stay < rows_) {
                t->stay = stay;
                t->stayRaw = whole(stay, 3.4e38f);
                t->stayRecall = mind.recall ? mind.recall->Cost(stay, mind.ms, true) : 1.f;
                t->stayCost = cost;
            }
        }
        count = std::min(count, rows_);
        for (uint32_t n = 0, i = from % std::max(rows_, 1u); n < count; ++n, i = i + 1 == rows_ ? 0 : i + 1) {
            if (!Plays(i) || (less && more_[i]) || (mind.veto && mind.veto[i])) continue;
            const float limit = t ? std::max(cost, t->limit()) : cost;
            float c = whole(i, limit);
            if (t && c < limit) {
                const float r = mind.recall ? mind.recall->Cost(i, mind.ms, false) : 1.f;
                t->Keep({i, c, r, c * r});
            }
            if (c < cost && mind.recall) c *= mind.recall->Cost(i, mind.ms, false);
            if (c < cost) { cost = c; best = i; }
        }
        return best;
    }
private:
    static constexpr size_t kMaxKeys = 4096;
    // Every play that keeps no sensitivity gets the one all of that player's show together (the guess wants many turns, more
    // than a block has, and a block alone cannot tell guarding turns from the rest). One player's to a source: a merged file's
    // players are guessed each on their own.
    void GuessLooks() {
        for (uint32_t src = 0; src < uint32_t(sources_.size()); ++src) {
            LookGuess g;
            for (size_t b = 0; b < blockStart_.size(); ++b) {
                if (blockSource_[b] != src || blockLook_[b].known()) continue;
                const uint32_t to = b + 1 < blockStart_.size() ? blockStart_[b + 1] : uint32_t(samples_.size());
                for (uint32_t s = blockStart_[b]; s < to; ++s) g.Add(samples_[s]);
            }
            const LookScale l = g.Guess();
            if (l.known())
                for (size_t b = 0; b < blockLook_.size(); ++b)
                    if (blockSource_[b] == src && !blockLook_[b].known()) blockLook_[b] = l;
        }
    }
    void AddInput(const InputLog& got, uint32_t base) {
        blockLook_.back() = got.look;
        for (const KeyPress& k : got.presses) {
            if (presses_.size() >= size_t(kMaxKeyPresses) * 4) return;
            const std::string& cls = got.names[k.cls];
            const std::string& fn = got.names[k.fn];
            size_t id = 0;
            while (id < keys_.size() && !(keys_[id].cls == cls && keys_[id].fn == fn)) ++id;
            if (id == keys_.size()) { if (keys_.size() >= kMaxKeys) continue; keys_.push_back({cls, fn}); }
            presses_.push_back({k.sample + base, uint16_t(id)});
        }
    }
    // A key seen with exactly two ends (KeyOf): the one the file pressed first is the press, the other its release.
    void PairKeys() {
        for (size_t i = 0; i < keys_.size(); ++i) {
            if (keys_[i].partner >= 0) continue;
            int32_t other = -1, ends = 1;
            for (size_t j = i + 1; j < keys_.size(); ++j)
                if (keys_[j].cls == keys_[i].cls && KeyOf(keys_[j].fn) == KeyOf(keys_[i].fn)) { other = int32_t(j); ++ends; }
            if (ends != 2) continue;
            keys_[i].partner = other; keys_[size_t(other)].partner = int32_t(i); keys_[size_t(other)].release = true;
        }
    }
    bool Plays(uint32_t i) const { return out_[i] == uint8_t(Out::Played) || leftOut_[size_t(Out::Played)] == 0; }   // none left: all play
    static bool Quiet(const Sample& s) {
        if (s.buttons) return false;
        for (float a : s.axes) if (std::fabs(a) > 1e-3f) return false;
        return true;
    }
    // Two things a player does that are not fighting. A won fight's end: the foe on the ground from some row until the stretch
    // of play ends (the foe died, or play stopped); there, a row further than kWalkOffM from it is walking off. And a stillness:
    // kIdleOutMs or more of samples with no input at all; every row whose clip starts in it.
    void MarkLeftOut() {
        out_.assign(rows_, uint8_t(Out::Played));
        for (uint32_t first = 0, r = 0; r < rows_; ++r) {
            const uint32_t to = r + 1 < rows_ ? starts_[r + 1] : uint32_t(samples_.size());
            bool ends = r + 1 == rows_;
            for (uint32_t s = starts_[r]; s < to && !ends; ++s) ends = samples_[s].end != 0;
            if (!ends) continue;
            uint32_t down = r + 1;
            while (down > first && FoeDown(row(down - 1))) --down;
            for (uint32_t q = down; q <= r; ++q) if (FoeMetres(row(q)) > kWalkOffM) out_[q] = uint8_t(Out::WalkOff);
            first = r + 1;
        }
        for (uint32_t i = 0, r = 0; i < samples_.size();) {
            if (!Quiet(samples_[i])) { ++i; continue; }
            uint32_t j = i;
            float ms = 0;
            while (j < samples_.size() && Quiet(samples_[j])) { ms += samples_[j].dtMs; if (samples_[j++].end) break; }
            if (ms >= kIdleOutMs) {
                while (r < rows_ && starts_[r] < i) ++r;
                for (uint32_t q = r; q < rows_ && starts_[q] < j; ++q) if (out_[q] == uint8_t(Out::Played)) out_[q] = uint8_t(Out::Idle);
            }
            i = j;
        }
        // The time from one row to the next, and whether the stretch of play ends between them.
        auto between = [&](uint32_t a, bool& cut) {
            float ms = 0;
            for (uint32_t x = starts_[a]; x < starts_[a + 1]; ++x) { ms += samples_[x].dtMs; cut = cut || samples_[x].end != 0; }
            return ms;
        };
        auto keys = [&](const float* f) { return f[35] + f[36] + f[37] + f[38] > .5f; };
        more_.assign(rows_, uint8_t(Out::Played));
        {
            for (uint32_t r = 0; r < rows_; ++r) {
                const float* f = row(r);
                if (out_[r] != uint8_t(Out::Played) || FoeDown(f) || MeDown(f) || FoeMetres(f) <= kFarM || !keys(f)) continue;   // more_: of the rows that play
                const bool armed = f[13] > .5f || f[14] > .5f;
                bool got = false, cut = false;
                float ms = 0;
                for (uint32_t q = r; q + 1 < rows_ && !got && !cut && ms <= kReachMs; ++q) {
                    ms += between(q, cut);
                    const float* g = row(q + 1);
                    if (!cut) got = FoeMetres(g) < kWalkOffM || FoeDown(g) || (!armed && (g[13] > .5f || g[14] > .5f));
                }
                if (!got && !cut && ms > kReachMs) more_[r] = uint8_t(Out::Nowhere);   // a stretch that ends first says nothing
            }
        }
        {
            auto waits = [&](uint32_t r) {
                const float* f = row(r);
                const bool recovering = f[15] > .001f && f[15] < .50f;   // low stamina: catching breath is real play, not idle waiting
                return !recovering && !FoeDown(f) && !MeDown(f) && FoeMetres(f) > kWalkOffM && !keys(f) && f[39] < .5f && f[40] < .5f &&
                       std::fabs(f[33]) < kStillMouse && std::fabs(f[34]) < kStillMouse;
            };
            for (uint32_t r = 0; r < rows_;) {
                if (!waits(r)) { ++r; continue; }
                uint32_t q = r;
                float ms = 0;
                for (bool cut = false; q + 1 < rows_ && waits(q + 1); ++q) {
                    const float step = between(q, cut);
                    if (cut) break;
                    ms += step;
                }
                if (ms >= kWaitOutMs)
                    for (uint32_t k = r; k <= q; ++k) if (out_[k] == uint8_t(Out::Played)) more_[k] = uint8_t(Out::Waiting);
                r = q + 1;
            }
        }
        leftOut_.fill(0);
        for (uint8_t o : out_) ++leftOut_[o];
        for (uint8_t o : more_) if (o != uint8_t(Out::Played)) ++leftOut_[o];
        playedLess_ = leftOut_[size_t(Out::Played)] - leftOut_[size_t(Out::Nowhere)] - leftOut_[size_t(Out::Waiting)];
    }
    // Each row's weapon type, and the mouse speed that is a swing for this player.
    void MarkFoeChanges() {
        change_.assign(samples_.size() / 8 + 1, 0);
        changes_ = 0;
        for (uint32_t r = 1; r < rows_; ++r) {
            const uint32_t from = starts_[r - 1], to = starts_[r];
            if (to <= from || to > samples_.size()) continue;
            float ms = 0; bool ended = false;
            for (uint32_t s = from; s < to; ++s) { ms += samples_[s].dtMs; ended = ended || samples_[s].end; }
            if (ended) continue;
            const float* a = row(r - 1);
            const float* b = row(r);
            float ha = 0, hb = 0;
            for (int k = 1; k <= kParts; ++k) { ha += a[kFoeHealth + k]; hb += b[kFoeHealth + k]; }
            const float d = std::fabs(FoeMetres(b) - FoeMetres(a));
            if (!(d > kFoeJumpM && d > kFoeJumpMs * ms / 1000) && hb - ha < kFoeJumpHealth) continue;
            change_[(to - 1) >> 3] |= uint8_t(1u << ((to - 1) & 7u));
            ++changes_;
        }
    }
    void MarkGroups() {
        group_.resize(rows_);
        groupRows_.fill(0);
        for (uint32_t r = 0; r < rows_; ++r) { group_[r] = WeaponGroupOf(row(r)); ++groupRows_[group_[r]]; }
        std::vector<float> speed;
        for (uint32_t i = 0; i < samples_.size(); ++i) {
            const Sample& x = samples_[i];
            const float m = (std::fabs(x.axes[kTurn]) + std::fabs(x.axes[kLook])) * MouseRel(i);
            if (m > .01f) speed.push_back(m / std::max(1.f, x.dtMs));
        }
        swingMouse_ = 0;
        if (speed.empty()) return;
        const size_t at = size_t(.75 * double(speed.size() - 1));
        std::nth_element(speed.begin(), speed.begin() + std::ptrdiff_t(at), speed.end());
        swingMouse_ = speed[at];
    }
    // MouseRel for each Play block, and the rows' recent mouse read at the file's common sensitivity (Features squeezes it
    // with tanh, so it is unsqueezed, scaled and squeezed again). Nothing changes in a file of one sensitivity.
    void ScaleMouse() {
        blockRel_.clear(); relLow_ = relHigh_ = 1;
        if (!scaleMouse_) return;
        std::vector<std::pair<float, uint32_t>> w;
        uint64_t total = 0;
        auto blockEnd = [&](size_t b) { return b + 1 < blockStart_.size() ? blockStart_[b + 1] : uint32_t(samples_.size()); };
        for (size_t b = 0; b < blockLook_.size(); ++b)
            if (blockLook_[b].known()) { w.push_back({blockLook_[b].sens, blockEnd(b) - blockStart_[b]}); total += w.back().second; }
        if (w.empty() || !total) return;
        std::sort(w.begin(), w.end());
        float median = w.back().first;
        uint64_t sum = 0;
        for (const auto& x : w) if ((sum += x.second) * 2 >= total) { median = x.first; break; }
        std::vector<float> rel(blockLook_.size(), 1.f);
        bool any = false;
        for (size_t b = 0; b < blockLook_.size(); ++b) {
            if (!blockLook_[b].known()) continue;
            rel[b] = blockLook_[b].sens / median;
            any |= rel[b] != 1.f;
            relLow_ = std::min(relLow_, rel[b]); relHigh_ = std::max(relHigh_, rel[b]);
        }
        if (!any) return;
        blockRel_ = std::move(rel);
        auto rescale = [](float& x, float r) { if (std::fabs(x) < 1.f) x = std::tanh(std::atanh(x) * r); };
        for (uint32_t r = 0; r < rows_; ++r) {
            const float k = MouseRel(starts_[r]);
            if (k == 1.f) continue;
            float* f = &feats_[size_t(r) * kFeatures];
            rescale(f[33], k); rescale(f[34], k);
        }
    }
    // The packed rows (Nearest's scan): the features a weight set reads (0 to 41, the loose weapon's 4, grips, and combat_aware's
    // foe/health/facing features), the foe's armour, and whether the foe and the fighter are down and the armour known, kHot floats
    // a row together, so a scan reads roughly half of each row, in one run.
    static constexpr int kHotPlain = 42, kHotLoose = 42, kHotArmour = 46, kHotFlags = 53, kHotGrip = 54, kHotAware = 57, kHot = 66;
    static constexpr int HotSlot(int k) {
        if (k < kHotPlain) return k;
        if (k >= kLoose && k < kLoose + 4) return kHotLoose + (k - kLoose);
        if (k >= kMyOffhand && k < kMyOffhand + 3) return kHotGrip + (k - kMyOffhand);
        switch (k) {
            case 44: return kHotAware + 0; case 45: return kHotAware + 1;
            case 49: return kHotAware + 2; case 54: return kHotAware + 3;
            case 63: return kHotAware + 4; case 76: return kHotAware + 5;
            case 77: return kHotAware + 6; case 78: return kHotAware + 7;
            case 79: return kHotAware + 8;
            default: return -1;
        }
    }
    void PackHot() {
        hot_.assign(size_t(rows_) * kHot, 0.f);
        for (uint32_t r = 0; r < rows_; ++r) {
            const float* f = row(r);
            float* h = &hot_[size_t(r) * kHot];
            std::copy(f, f + kHotPlain, h);
            std::copy(f + kLoose, f + kLoose + 4, h + kHotLoose);
            std::copy(f + kFoeArmor, f + kFoeArmor + kParts, h + kHotArmour);
            std::copy(f + kMyOffhand, f + kMyOffhand + 3, h + kHotGrip);
            h[kHotAware + 0] = f[44]; h[kHotAware + 1] = f[45];
            h[kHotAware + 2] = f[49]; h[kHotAware + 3] = f[54];
            h[kHotAware + 4] = f[63]; h[kHotAware + 5] = f[76];
            h[kHotAware + 6] = f[77]; h[kHotAware + 7] = f[78];
            h[kHotAware + 8] = f[79];
            h[kHotFlags] = float((FoeDown(f) ? 1u : 0u) | (MeDown(f) ? 2u : 0u) | (f[kArmorKnown] > .5f ? 4u : 0u));
        }
    }
    // Each row's genuine crouch state (RowCrouched): exact Seen v3 flag when recorded, else low height preceded/accompanied by a
    // CrouchHold or CrouchKey press in the same stretch (cleared on standing back up or stretch end). Prevents jumps, leans, and
    // flying movement (where pelvis height dips below kStandHeight without any crouch input) from injecting fake crouch taps.
    void MarkCrouched() {
        crouched_.assign(rows_, 0);
        constexpr uint32_t cb = (1u << uint32_t(Action::CrouchHold)) | (1u << uint32_t(Action::CrouchKey));
        bool sawCrouch = false;
        for (uint32_t r = 0; r < rows_; ++r) {
            if (r < seen_.size() && seen_[r].v3) {
                crouched_[r] = (seen_[r].stanceFlags & kStanceCrouched) != 0 ? 1 : 0;
                sawCrouch = crouched_[r] != 0;
                continue;
            }
            const uint32_t s0 = starts_[r];
            const uint32_t s1 = r + 1 < rows_ ? starts_[r + 1] : uint32_t(samples_.size());
            bool pressed = false, ended = false;
            for (uint32_t s = s0; s < s1 && s < samples_.size(); ++s) {
                if (samples_[s].buttons & cb) pressed = true;
                if (samples_[s].end) ended = true;
            }
            if (pressed) sawCrouch = true;
            const float* f = row(r);
            const bool low = !MeDown(f) && f[kHeightFeature] > 0 && f[kHeightFeature] < kStandHeight;
            if (!low && !pressed) sawCrouch = false;
            if (low && sawCrouch) crouched_[r] = 1;
            if (ended || MeDown(f)) sawCrouch = false;
        }
    }
    // Each row's pain, over its stretch of play only: what came before a stretch is not known.
    void MarkPain() {
        pain_.assign(rows_, {});
        Pain p;
        float ms = 0;
        for (uint32_t r = 0, s = 0; r < rows_; ++r) {
            for (; s < starts_[r]; ++s) { ms += samples_[s].dtMs; if (samples_[s].end) p.Forget(); }
            p.Add(ms, row(r));
            pain_[r] = p.Now();
        }
    }
    bool AddPlay(const uint8_t* d, uint32_t len) {
        constexpr size_t rowBytes = kFeatures * 4 + 4;
        uint32_t rows, samples;
        if (!ValidPlay(d, len, &rows, &samples)) return false;
        if (starts_.size() + rows > kMaxRows || samples_.size() + samples > kMaxSamples) return false;
        const uint32_t base = uint32_t(samples_.size());
        const size_t oldRows = starts_.size();
        const uint8_t* p = d + 8;
        feats_.resize((oldRows + rows) * kFeatures); starts_.resize(oldRows + rows); samples_.resize(base + size_t(samples));
        for (uint32_t i = 0; i < rows; ++i, p += rowBytes) {
            std::memcpy(&feats_[(oldRows + i) * kFeatures], p, kFeatures * 4);
            uint32_t at;
            std::memcpy(&at, p + kFeatures * 4, 4);
            starts_[oldRows + i] = base + at;
        }
        std::memcpy(&samples_[base], p, samples * sizeof(Sample));
        for (uint32_t i = base; i < samples_.size(); ++i) {
            Sample& s = samples_[i];
            for (size_t a = 0; a < kAxisCount; ++a) {
                const float limit = IsDeltaAxis(Axis(a)) ? kAxisLimit : 1.f;
                s.axes[a] = std::clamp(s.axes[a], -limit, limit);
            }
            s.dtMs = std::clamp(s.dtMs, 1.f, kMaxDtMs);
            s.dyaw = std::clamp(s.dyaw, -kMaxTurnDeg, kMaxTurnDeg); s.dpitch = std::clamp(s.dpitch, -kMaxTurnDeg, kMaxTurnDeg);
            s.buttons &= kPlayable;
        }
        samples_.back().end = 1;   // play never runs on into the next block
        return true;
    }
    bool crouchFixOn_ = true;
    CrouchFix crouchFix_;
    uint32_t rows_ = 0;
    std::string name_;
    std::vector<uint8_t> kit_;
    std::vector<float> feats_;
    std::vector<float> hot_;   // PackHot
    bool fastScan_ = true;
    std::vector<uint32_t> starts_;
    std::vector<Sample> samples_;
    std::vector<FightEvent> events_;
    std::vector<uint32_t> blockStart_;   // each Play block's first sample
    std::vector<uint8_t> blockKnown_;    // and whether its events came with it
    std::vector<LookScale> blockLook_;   // and its sensitivity
    std::vector<uint32_t> blockSource_;  // and whose play it is (sources_)
    std::vector<std::string> sources_;
    std::vector<Key> keys_;
    std::vector<KeyAt> presses_;
    std::vector<uint8_t> out_;           // each row's Out
    std::vector<std::array<float, 2>> pain_;   // each row's Pain::Now
    std::array<uint32_t, kOutKinds> leftOut_{};  // rows by Out: [Played] is the rows that play
    std::vector<uint8_t> more_;          // each row's Out::Nowhere or Out::Waiting, of the rows that play
    std::vector<uint8_t> crouched_;      // each row's genuine crouch state (MarkCrouched / RowCrouched)
    std::vector<RowSeen> seen_;          // a row each
    uint32_t seenRows_ = 0;
    std::vector<uint8_t> change_;        // a bit a sample: the recorder's foe changed after it (MarkFoeChanges)
    uint32_t changes_ = 0;
    uint32_t playedLess_ = 0;            // rows that play and are neither
    std::vector<uint8_t> group_;         // each row's weapon type
    std::array<uint32_t, kWeaponGroups> groupRows_{};
    float swingMouse_ = 0;
    bool scaleMouse_ = true;
    std::vector<float> blockRel_;   // MouseRel of each Play block; empty: 1 for all
    float relLow_ = 1, relHigh_ = 1;
    uint32_t armourUnread_ = 0;

    // Fetch up to this fix looked for armour among the actors attached to a fighter, where the game keeps none (it copies each
    // piece's meshes onto the fighter and destroys the piece), so every row it wrote says the armour was read and both fighters
    // were bare. A fighter the game dresses is never bare: one with nothing on the legs gets underwear (BP_Armor_Legs_Panties,
    // Willie_BP Set Up Armor), which reads as cloth. Both bare is that reader, then, and the row says the armour is not known.
    void ForgetUnreadArmour() {
        armourUnread_ = 0;
        for (uint32_t r = 0; r < rows_; ++r) {
            float* f = &feats_[size_t(r) * kFeatures];
            if (f[kArmorKnown] < .5f || std::any_of(f + kFoeArmor, f + kArmorKnown, [](float x) { return x != 0.f; })) continue;
            f[kArmorKnown] = 0.f;
            ++armourUnread_;
        }
    }
};

// Why the clone plays what it does (Brain::lastLook). BestMatch: the row that fit best. KeptPlaying: the move playing fit best,
// so it went on. Facing: the foe is off to the side or behind, and the clone turns to it before it plays anything.
enum class LookWhy : uint8_t { None, BestMatch, KeptPlaying, Facing };
// The last Look, with Brain::SetTrace on: what it saw, what it weighed and what it picked. seq goes up by one a Look.
struct LookTrace {
    NearTrace weighed;
    uint32_t row = 0, stay = 0, seq = 0;   // row: the row picked, or the one it would have played (Facing); Db::rows(): none
    LookWhy why = LookWhy::None;
    std::array<float, 2> pain{};
    float foeMetres = 0, foeDeg = 0;
    bool byEvent = false;                  // the look came early, on something that happened (event_looks)
};

// look: the sensitivity the mouse axes were recorded at (not known: play them at the sensitivity the game is set to).
struct Output { std::array<float, kAxisCount> axes{}; uint32_t buttons = 0; float yaw = 0, pitch = 0; LookScale look; };

// Smooth mouse (smooth_mouse): a clip plays a recorded sample whole once the game's frames have spent its time, so a frame shorter
// than the sample plays none of it, and its mouse is 0 there and doubled on the next. Spread instead, each frame gets the share of
// the mouse (and of the camera turn) of the time it covers. Of a sample dtMs long with givenMs of it played already: what is left
// when it plays whole, and what a frame owing budgetMs of the clip (short of the whole sample) plays of it ahead. They add to 1.
inline float MouseRest(float givenMs, float dtMs) { return dtMs > 0 ? std::clamp(1.f - givenMs / dtMs, 0.f, 1.f) : 1.f; }
inline float MouseAhead(float budgetMs, float givenMs, float dtMs) { return dtMs > 0 ? std::clamp((std::min(budgetMs, dtMs) - givenMs) / dtMs, 0.f, 1.f) : 0.f; }

// How the replay brain plays, past what it picks: each off here, and each its own [fetch] setting (docs/CLONE.md).
// smoothMouse: MouseRest and MouseAhead (smooth_mouse=, which Fetch has on by default). The rest is the rework's, and as it
// stands here the brain plays as it did before it.
struct Steer {
    bool smoothMouse = false;
    float stay = kStay, queryMs = kQueryMs;   // what the row ahead of the one playing costs; how often the brain looks
    float holdSwing = 1;       // hold_swing: stay is multiplied by this while the clip playing is mid-swing (under 1 holds it)
    bool weaponGate = false;   // weapon_gate: a row of another weapon type than the one in hand costs kGateCost more
    bool leaveOut = false;     // leave_out: going nowhere and waiting are not picked (Out::Nowhere, Out::Waiting)
    bool foeCut = false;       // foe_cut: a clip ends where the recorder's foe became another fighter (Db::FoeChangedAfter)
    float vote = 0, voteSpan = .5f;   // vote: among the rows within (1 + voteSpan) of the cheapest, the one most of them agree with
    float eventMs = 0;         // event_looks: between two looks the brain peeks this often and looks at once if something happened
    bool lock = false;         // lock: with a guard up the camera follows the game's lock-on rule (Step's LockAim)
    float lockStrength = 0;    //   the game's Lock on Strength: how fast it turns
    bool face = true;          // turns to a foe well off to the side or behind before it plays (a split's feet leave it to the hands)
    bool keepCost = false;     // lastCost() is worked out at each look (the look log, the lab)
    bool mouseCap = false;     // axis_carry: a recorded sample's mouse plays no further than the game played it (MouseCapAt)
};

// What the camera lock needs each frame, in the game's units: the clone's spine, head and eye, and the foe's spine. foeUp: the foe
// stands (the game's lock lets go of a fallen fighter).
// combatStance: the clone's own Willie_BP Combat Stance, which is what the game locks on (decomp :23908); guards up stand in when
// it is not read.
struct LockAim { lockon::V3 body, head, eye, foe; bool foeUp = false; bool combatStance = false; };
// clone_lock: why the camera was or was not locked, for the life line (Brain::lockMs).
enum LockState : uint8_t { kLockedOn, kLockFacing, kLockNoStance, kLockRecordedOff, kLockNoTarget, kLockWhys };

class Brain {
public:
    explicit Brain(const Db& db) : db_(db) {}
    void SetSteer(const Steer& s) { steer_ = s; }
    const Steer& steer() const { return steer_; }
    void Reset(float yawDeg, float pitchDeg) {
        out_ = Output{}; out_.yaw = yawDeg; out_.pitch = pitchDeg;
        playing_ = false; cursor_ = 0; budgetMs_ = 0; givenMs_ = 0; sinceQueryMs_ = 0; fixDeg_ = 0; fixPitchDeg_ = 0; recent_.clear();
        pain_.Forget(); recall_.Forget(); facing_ = false; faceSinceMs_ = 0; noFaceUntilMs_ = 0; lockMs_.fill(0);   // a new fight: nothing minded
        turns_ = hurtMoves_ = 0;
        held_.clear(); keys_.clear(); keyAt_ = 0;   // a new fighter: nothing of it is held
        moveFrom_ = 0;
        peekMs_ = 0; haveSeen_ = false; lock_ = lockon::Tracker{}; looks_ = eventLooks_ = moves_ = 0; lastCost_ = 0;
        rises_.fill(GrabRise{}); swapRiseMs_ = 0; commit_ = false; capped_ = 0; jolt_ = false;
    }
    // Something happened to the fighter that what it sees does not show at once (it is grabbed, a hand sticks, blades meet):
    // the next look comes at once and counts as by an event, so the swing playing is not held on to (combat_looks).
    void Jolt() { jolt_ = playing_; }
    // The mouse sensitivity the player plays at: what a recording that keeps none plays at (Steer::mouseCap).
    void SetPlaySens(float sens) { playSens_ = sens; }
    // Samples whose mouse was past the game's limit and played at it (Steer::mouseCap), since Reset.
    uint32_t capped() const { return capped_; }
    // clone_lock this fight (since Reset): how long the camera was locked, and how long it was not for each reason (LockState).
    const std::array<float, kLockWhys>& lockMs() const { return lockMs_; }
    // Past a row's distance (Mind): what each feature counts, each row's multiplier (none under 1 / widen), each row's label and
    // the labels allowed now. The arrays are the caller's and outlive the brain's use of them; null: none.
    void SetWeights(const float* w) { weights_ = w; }
    const float* weights() const { return weights_; }
    void SetMult(const float* m, float widen) { mult_ = m; widen_ = m ? std::max(1.f, widen) : 1.f; }
    void SetLabels(const uint8_t* l) { labels_ = l; }
    // Each row's kind (under `kinds` of them), and a table of kinds * kinds: what a row of kind b costs, times, when the move
    // playing is of kind a, at [a * kinds + b]. Never under 1.
    void SetKinds(const uint8_t* kind, const float* table, int kinds) { kinds_ = kind; kindTable_ = table; kindCount_ = kinds; }
    // Rows that are never picked, a byte a row (hsm_clone_veto.h); the caller may change it between looks.
    void SetVeto(const uint8_t* v) { veto_ = v; }
    // A sort of rows (Mind::sorts) in its slot: each row's kind, and what each kind costs, times, in the looks from now (never
    // under 1). The caller may change the table, or point it elsewhere, between looks. of null: the slot is not used.
    void SetSort(int slot, const uint8_t* of, const float* mult) { if (slot >= 0 && slot < kRowSorts) sorts_[size_t(slot)] = {of, of ? mult : nullptr}; }
    // anticipation (Mind::hist): the rows' foe history and the clone's now, for the looks from now; q null: not minded.
    void SetHist(const float* rows, const uint8_t* known, const float* q, float w) {
        hist_ = rows; histKnown_ = known; histQ_ = rows && known && w > 0 ? q : nullptr; histW_ = w;
    }
    // combat_aware (Mind::seenQ): the clone's live Seen v2/v3 state; null: not minded.
    void SetSeen(const RowSeen* q) { seenQ_ = q; }
    // rhythm (Mind::rhythm): the rows' 5-second macro-tempo summary and the clone's now; q null: not minded.
    void SetRhythm(const float* rows, const uint8_t* known, const float* q, float w) {
        rhythm_ = rows; rhythmKnown_ = known; rhythmQ_ = rows && known && w > 0 ? q : nullptr; rhythmW_ = w;
    }
    // Stops the move playing, so the next look starts another (its row may have just been left out).
    void Stop() { if (playing_) { playing_ = false; ReleaseKeys(); } commit_ = false; }
    // Holds the move playing (clone_intent, hsm_clone_intent.h): while set, a look goes on with it and weighs nothing else.
    void SetCommit(bool on) { commit_ = on; }
    bool committed() const { return commit_; }
    // Where the clip playing began: the sample of the row its move was picked at (a move that goes on counts on).
    uint32_t clipFrom() const { return moveFrom_; }
    // keep_weapon (hsm_clone_grab.h): for each hand (0 right, 1 left), how long the recorded grab press whose first sample the
    // brain played since the last call was held in the recording (ms, 0: none), and whether the player's hand held something
    // as it began (the row at or before its first sample). A press is begun where its key goes down in the recording, or where
    // its stretch of play begins; a clip that starts with the key down begins none.
    std::array<GrabRise, 2> TakeGrabRises() { const std::array<GrabRise, 2> r = rises_; rises_.fill(GrabRise{}); return r; }
    float TakeSwapRise() { const float ms = swapRiseMs_; swapRiseMs_ = 0; return ms; }
    uint32_t moves() const { return moves_; }   // this fight: moves begun (a look that goes on with the move playing begins none)
    void SetAllow(uint32_t a) { allow_ = a; }
    // The row a look would pick now with no label asked of it, changing nothing: what the recording itself says fits best.
    // rows(): none.
    uint32_t Peek(const float* seen) const {
        const std::array<float, 2> pain = pain_.Now();
        Mind mind{&pain, &recall_, clockMs_, nullptr};
        mind.weights = weights_; mind.mult = mult_; mind.widen = widen_; mind.leaveOut = steer_.leaveOut; mind.stay = steer_.stay; mind.veto = veto_;
        mind.sorts = sorts_;
        if (histQ_) { mind.hist = hist_; mind.histKnown = histKnown_; mind.histQ = histQ_; mind.histW = histW_; }
        mind.seenQ = seenQ_;
        if (rhythmQ_) { mind.rhythm = rhythm_; mind.rhythmKnown = rhythmKnown_; mind.rhythmQ = rhythmQ_; mind.rhythmW = rhythmW_; }
        if (steer_.weaponGate) { const uint8_t g = WeaponGroupOf(seen); if (db_.GroupRows(g) >= kGateMinRows) mind.group = g; }
        return db_.Nearest(seen, playing_ ? db_.RowAhead(cursor_) : db_.rows(), scan_, kScanRows, mind);
    }
    // What the camera is eased to and turned to face: the foe (kFoeX), or the weapon lying nearest (kLoose) when the clone is
    // going for it. The feature is the thing's place ahead of the camera, x then y.
    void SetAim(int featureX) { aimX_ = featureX; }
    // Learned downed-foe target (Attacks::LearnDowned): when FoeDown, face pelvis + bias*(head-pelvis) and ease pitch toward pitchDeg.
    void SetDownAim(float bias, float pitchDeg, bool on) { downBias_ = bias; downPitchDeg_ = pitchDeg; downAimOn_ = on; }
    int aim() const { return aimX_; }
    uint32_t looks() const { return looks_; }             // this fight: looks that picked
    uint32_t eventLooks() const { return eventLooks_; }   // and those of them that came early
    float lastCost() const { return lastCost_; }          // what the last pick cost (Steer::keepCost, or a trace)
    bool locked() const { return lock_.target() != 0; }
    // Keeps what each Look weighed (lastLook): only the overlay wants it, and it costs a little time a Look.
    void SetTrace(bool on) { trace_ = on; }
    bool tracing() const { return trace_; }
    const LookTrace& lastLook() const { return look_; }
    // How far into the move playing the clone is: from the row its move started at (a move that goes on counts on).
    float ClipMs() const {
        float ms = 0;
        for (uint32_t s = moveFrom_, n = 0; s < cursor_ && s < db_.samples() && n < kClipMsSamples; ++s, ++n) ms += db_.sample(s).dtMs;
        return ms;
    }
    // The keys (Db::keys) to play since the last call, in order: what the clip pressed, and the release of every key it held when
    // the clip stops (a new move, the clip's end, turning to the foe, ReleaseKeys).
    std::vector<uint16_t> TakeKeys() { std::vector<uint16_t> k; k.swap(keys_); return k; }
    // Lets go of every key held: the fighter is down or leaves.
    void ReleaseKeys() {
        for (uint16_t k : held_) keys_.push_back(uint16_t(db_.keys()[k].partner));
        held_.clear();
    }
    // Puts the next look of the clock this much later, once: a split's two brains then look in turn, not in one frame.
    void Delay(float ms) { sinceQueryMs_ -= ms; }
    bool NeedsLook() const {
        return !playing_ || jolt_ || sinceQueryMs_ >= steer_.queryMs || (steer_.eventMs > 0 && sinceQueryMs_ - peekMs_ >= steer_.eventMs);
    }
    // The mouse movement of the last kPrevMs, for Features.
    float PrevTurn() const { float v = 0; for (const Moved& m : recent_) v += m.turn; return v; }
    float PrevLook() const { float v = 0; for (const Moved& m : recent_) v += m.look; return v; }
    uint32_t buttons() const { return out_.buttons; }
    float guardR() const { return out_.axes[kGuardR]; }
    float guardL() const { return out_.axes[kGuardL]; }
    float axis(size_t a) const { return out_.axes[a]; }
    float yaw() const { return out_.yaw; }
    float pitch() const { return out_.pitch; }
    bool playing() const { return playing_; }
    bool facing() const { return facing_; }
    uint32_t cursor() const { return cursor_; }
    const Recall& recall() const { return recall_; }
    // This fight so far: how often it turned to face the foe first, and how many moves it was hurt playing (for the log).
    uint32_t turns() const { return turns_; }
    uint32_t hurtMoves() const { return hurtMoves_; }
    // Picks what to play from what the fighter sees now, minding what hurts and what it tried. The camera is eased towards
    // the row's bearing to the foe: the row's input then lands where it did for the player. A foe well off to the side or
    // behind, where the recording has nothing that fits or it hurts from, is turned to first (Step), the move picked after.
    void Look(const float* seen) {
        bool byEvent = false;
        if (jolt_) { jolt_ = false; byEvent = playing_; }
        else if (steer_.eventMs > 0 && playing_ && sinceQueryMs_ < steer_.queryMs) {   // a peek between two looks
            peekMs_ = sinceQueryMs_;
            if (!haveSeen_ || !Happened(seen)) return;
            byEvent = true;
        }
        peekMs_ = 0;
        std::copy(seen, seen + kFeatures, lastSeen_.begin());
        haveSeen_ = true;
        pain_.Add(clockMs_, seen);
        if (pain_.lost() >= kHurtMin && playing_) { recall_.Hurt(clockMs_); ++hurtMoves_; }
        const std::array<float, 2> pain = pain_.Now();
        const bool apart = std::hypot(seen[aimX_], seen[aimX_ + 1]) > 0.5;
        const float now = BearingDeg(seen);
        sinceQueryMs_ = 0;
        look_.byEvent = byEvent;
        if (!steer_.face) facing_ = false;
        if (facing_) {
            if (apart && std::fabs(now) > kFacedDeg && clockMs_ - faceSinceMs_ < kFaceGiveUpMs) {
                fixDeg_ = now;
                if (trace_) { look_.weighed.Clear(db_.rows()); Noted(LookWhy::Facing, db_.rows(), db_.rows(), pain, seen); }
                return;
            }
            const bool gaveUp = apart && std::fabs(now) > kFacedDeg;
            facing_ = false;
            if (gaveUp) noFaceUntilMs_ = clockMs_ + kFaceRestMs;
        }
        const uint32_t stay = playing_ ? db_.RowAhead(cursor_) : db_.rows();
        if (stay < db_.rows()) recall_.Picked(stay, clockMs_, true);   // how far the move playing got: going back is a repeat
        if (commit_ && playing_) {   // the move playing is held (SetCommit): it goes on, and nothing else is weighed
            ++looks_;
            if (stay < db_.rows()) row_ = stay;
            if (trace_ || steer_.keepCost) lastCost_ = stay < db_.rows() ? db_.Cost(stay, seen, 3.4e38f, &pain, weights_) : 0.f;
            if (trace_) { look_.weighed.Clear(db_.rows()); Noted(LookWhy::KeptPlaying, stay < db_.rows() ? stay : row_, stay, pain, seen); }
            fixDeg_ = apart && stay < db_.rows() ? std::clamp(detail::Wrap(now - BearingDeg(db_.row(stay))), -kMaxTurnFixDeg, kMaxTurnFixDeg) : 0.f;
            return;
        }
        NearTrace voted;
        Mind mind{&pain, &recall_, clockMs_, trace_ ? &look_.weighed : steer_.vote > 0 ? &voted : nullptr};
        mind.weights = weights_; mind.mult = mult_; mind.widen = widen_; mind.label = labels_; mind.allow = allow_;
        mind.leaveOut = steer_.leaveOut; mind.veto = veto_; mind.sorts = sorts_;
        if (histQ_) { mind.hist = hist_; mind.histKnown = histKnown_; mind.histQ = histQ_; mind.histW = histW_; }
        mind.seenQ = seenQ_;
        if (rhythmQ_) { mind.rhythm = rhythm_; mind.rhythmKnown = rhythmKnown_; mind.rhythmQ = rhythmQ_; mind.rhythmW = rhythmW_; }
        if (kinds_ && looks_ > 0 && row_ < db_.rows()) { mind.kind = kinds_; mind.kindMult = kindTable_ + size_t(kinds_[row_]) * size_t(kindCount_); }
        // Something happened: the swing playing is not held on to. Otherwise a swing under way is harder to cut.
        mind.stay = steer_.stay * (!byEvent && steer_.holdSwing != 1.f && playing_ && db_.MidSwing(cursor_) ? steer_.holdSwing : 1.f);
        if (steer_.weaponGate) { const uint8_t g = WeaponGroupOf(seen); if (db_.GroupRows(g) >= kGateMinRows) mind.group = g; }
        uint32_t row = db_.Nearest(seen, stay, scan_, kScanRows, mind);
        if (steer_.vote > 0) row = Voted(*mind.trace, row, stay);
        row_ = row;
        scan_ = uint32_t((uint64_t(scan_) + kScanRows) % std::max(db_.rows(), 1u));
        ++looks_;
        if (byEvent) ++eventLooks_;
        if (trace_ || steer_.keepCost) lastCost_ = row < db_.rows() ? db_.Cost(row, seen, 3.4e38f, &pain, weights_) : 0.f;
        const float then = BearingDeg(db_.row(row));
        const bool misfit = std::fabs(detail::Wrap(now - then)) > kMisfitDeg, hurtThere = pain[1] > 0.f;
        const bool behind = std::fabs(now) > kBehindDeg && FoeMetres(seen) <= kFaceNearM;
        const float faceDeg = downAimOn_ && FoeDown(seen) && FoeMetres(seen) < 1.2f ? 70.f : kFaceDeg;
        if (steer_.face && apart && std::fabs(now) > faceDeg && (misfit || hurtThere || behind) && clockMs_ >= noFaceUntilMs_) {
            facing_ = true; faceSinceMs_ = clockMs_; playing_ = false; fixDeg_ = now; ++turns_;
            ReleaseKeys();
            if (trace_) Noted(LookWhy::Facing, row, stay, pain, seen);
            return;
        }
        const bool on = playing_ && row == stay;
        if (trace_) Noted(on ? LookWhy::KeptPlaying : LookWhy::BestMatch, row, stay, pain, seen);
        recall_.Picked(row, clockMs_, on);
        fixDeg_ = apart ? std::clamp(detail::Wrap(now - then), -kMaxTurnFixDeg, kMaxTurnFixDeg) : 0.f;
        if (downAimOn_ && FoeDown(seen) && downPitchDeg_ < -5.f && FoeMetres(seen) <= kWalkOffM) {
            const float curPitch = seen[12] * 60.f;
            fixPitchDeg_ = std::clamp((downPitchDeg_ - curPitch) * .5f, -kMaxTurnFixDeg, kMaxTurnFixDeg);
        } else fixPitchDeg_ = 0.f;
        // Smooth mouse: a sample begun goes on only where it was, from the time of it already played (off, givenMs_ is 0).
        const bool goesOn = playing_ && db_.start(row) == cursor_;
        if (!goesOn) givenMs_ = 0;
        cursor_ = db_.start(row); playing_ = true; budgetMs_ = givenMs_;
        // The move playing goes on: the presses of the few samples stepped over still play, in the next Step.
        if (!on) { ReleaseKeys(); keyAt_ = db_.PressFrom(cursor_); moveFrom_ = cursor_; ++moves_; }
    }
    // One game frame: the samples its time covers, mouse summed, the rest as of the last one. aim (Steer::lock): with a guard up
    // and the foe where the game's lock-on would find it, the camera turns to the foe by the game's rule, and what the camera did
    // in the recording (which followed the foe of that fight) is not played, nor is it eased to the row's bearing.
    Output Step(float dtMs, const LockAim* aim = nullptr) {
        Output o = out_;
        o.axes[kTurn] = o.axes[kLook] = 0;
        sinceQueryMs_ += dtMs;
        clockMs_ += dtMs;
        // The lock as the player had it where this move was recorded, when the recording says (0.2.0 on): off there, the camera
        // turns were all the player's, and they are played. Not said: on, at the strength given.
        const RowSeen* said = playing_ && row_ < db_.rows() && db_.Seen(row_).known ? &db_.Seen(row_) : nullptr;
        const float strength = said ? (said->LockOn() ? said->lockStrength : 0.f) : steer_.lockStrength;
        const bool engaged = aim && (aim->combatStance || out_.axes[kGuardR] > .5f || out_.axes[kGuardL] > .5f);
        const bool lockOn = steer_.lock && aim && !facing_ && lockon::Active(true, engaged, false, strength);
        if (lock_.Due(lockOn, dtMs))
            lock_.Found(aim->foeUp ? lockon::Pick(aim->body, aim->eye, lockon::Forward({o.yaw, o.pitch}), {{1, aim->foe}}) : uint8_t(0));
        const bool locked = lockOn && lock_.target() != 0;
        if (steer_.lock && aim)
            lockMs_[locked ? kLockedOn : facing_ ? kLockFacing : !(strength > 0) ? kLockRecordedOff : !engaged ? kLockNoStance : kLockNoTarget] += dtMs;
        if (locked) { fixDeg_ = 0; fixPitchDeg_ = 0; }
        if (facing_) {   // turning to the foe: the guard as it was, everything else let go
            for (size_t a = 0; a < kAxisCount; ++a) if (a != kGuardR && a != kGuardL) o.axes[a] = 0;
            o.buttons = 0;
            const float turn = std::clamp(fixDeg_, -kFaceTurnDegS * dtMs / 1000, kFaceTurnDegS * dtMs / 1000);
            o.yaw += turn;
            fixDeg_ -= turn;
        }
        const float share = facing_ ? 0.f : std::min(1.f, dtMs / kQueryMs);   // eased over a look's time as it was, however often it looks now
        o.yaw += fixDeg_ * share;
        fixDeg_ -= fixDeg_ * share;
        o.pitch += fixPitchDeg_ * share;
        fixPitchDeg_ -= fixPitchDeg_ * share;
        budgetMs_ += dtMs;
        uint32_t last = db_.samples();
        Moved moved{dtMs, 0, 0};
        for (uint32_t n = 0; playing_ && n < kMaxStepSamples && budgetMs_ >= db_.sample(cursor_).dtMs; ++n) {
            const Sample& s = db_.sample(cursor_);
            budgetMs_ -= s.dtMs;
            const float rest = steer_.smoothMouse ? MouseRest(givenMs_, s.dtMs) : 1.f;
            givenMs_ = 0;
            for (const auto& p = db_.presses(); keyAt_ < p.size() && p[keyAt_].sample <= cursor_; ++keyAt_) Press(p[keyAt_].key);
            for (size_t a = 0; a < kAxisCount; ++a) if (!IsDeltaAxis(Axis(a))) o.axes[a] = s.axes[a];
            Mouse(o, s, cursor_, rest, true, moved);
            if (!locked) { o.yaw += s.dyaw * rest; o.pitch += s.dpitch * rest; }
            o.buttons = s.buttons;
            for (int h = 0; h < 2; ++h) {   // a grab press begins here in the recording (TakeGrabRises)
                const uint32_t bit = 1u << uint32_t(h == 0 ? Action::GrabRight : Action::GrabLeft);
                if ((s.buttons & bit) && (cursor_ == 0 || !(db_.sample(cursor_ - 1).buttons & bit) || db_.sample(cursor_ - 1).end))
                {
                    const float ms = PressMs(cursor_, bit);
                    if (ms > rises_[size_t(h)].ms) rises_[size_t(h)] = GrabRise{ms, HandHolds(db_.row(db_.RowAt(cursor_)), h)};
                }
            }
            {   // SwapHands press start in the recording (TakeSwapRise, hsm_clone_guard.h)
                constexpr uint32_t kSwapBit = 1u << uint32_t(Action::SwapHands);
                if ((s.buttons & kSwapBit) && (cursor_ == 0 || !(db_.sample(cursor_ - 1).buttons & kSwapBit) || db_.sample(cursor_ - 1).end))
                    swapRiseMs_ = std::max(swapRiseMs_, PressMs(cursor_, kSwapBit));
            }
            last = cursor_;
            if (s.end || (steer_.foeCut && db_.FoeChangedAfter(cursor_)) || ++cursor_ >= db_.samples()) { playing_ = false; ReleaseKeys(); }
        }
        if (steer_.smoothMouse && playing_) {   // the share of the next sample this frame's time covers
            const Sample& s = db_.sample(cursor_);
            const float ahead = MouseAhead(budgetMs_, givenMs_, s.dtMs);
            Mouse(o, s, cursor_, ahead, false, moved);
            if (!locked) { o.yaw += s.dyaw * ahead; o.pitch += s.dpitch * ahead; }
            givenMs_ = std::max(givenMs_, std::min(budgetMs_, s.dtMs));
        } else givenMs_ = 0;
        if (last < db_.samples()) o.look = db_.Look(last);
        budgetMs_ = std::min(budgetMs_, kMaxDtMs);
        if (locked) {
            const lockon::Rot r = lockon::Slew({o.yaw, o.pitch}, aim->head, aim->foe, dtMs / 1000.0, strength);
            o.yaw = float(r.yaw); o.pitch = float(r.pitch);
        }
        o.yaw = detail::Wrap(o.yaw);
        o.pitch = std::clamp(o.pitch, -80.f, 80.f);
        recent_.push_back(moved);
        float held = 0;
        for (const Moved& m : recent_) held += m.ms;
        while (held > kPrevMs && recent_.size() > 1) { held -= recent_.front().ms; recent_.pop_front(); }
        out_ = o;
        return o;
    }
private:
    // A share of one sample's mouse into the frame: no further than the game played it (Steer::mouseCap). PrevTurn and PrevLook
    // get it as recorded (the rows' Features 33 and 34 were), at the file's common sensitivity (Db::MouseRel).
    struct Moved { float ms, turn, look; };
    void Mouse(Output& o, const Sample& s, uint32_t at, float share, bool count, Moved& moved) {
        const LookScale l = steer_.mouseCap ? db_.Look(at) : LookScale{};
        // A sensitivity read off a pre12 recording's turns (LookGuess) can come out high and clip real flicks: the cap is the
        // saved one's, and else the player's own.
        const float cap = steer_.mouseCap ? MouseCapAt(l.known() && !l.guessed ? l.sens : playSens_) : INFINITY;
        const float rel = db_.MouseRel(at);
        for (size_t a : {kTurn, kLook}) {
            float v = s.axes[a];
            (a == kTurn ? moved.turn : moved.look) += v * share * rel;   // as recorded, as the rows' were
            if (std::fabs(v) > cap) { v = std::copysign(cap, v); if (count) ++capped_; }
            o.axes[a] += v * share;
        }
    }
public:
private:
public:
    static constexpr int kFoeX = 17;   // Features: the foe's pelvis, x then y
private:
    float PressMs(uint32_t at, uint32_t bit) const {   // how long the press beginning at `at` was held (hsm_clone_grab.h)
        float ms = 0;
        for (uint32_t i = at; i < db_.samples() && ms < kGrabMostMs; ++i) {
            const Sample& x = db_.sample(i);
            if (!(x.buttons & bit)) break;
            ms += x.dtMs;
            if (x.end) break;
        }
        return std::max(std::min(ms, kGrabMostMs), 1.f);
    }
    float BearingDeg(const float* row) const {
        if (downAimOn_ && aimX_ == kFoeX && FoeDown(row)) {
            const float tx = row[17] + downBias_ * (row[19] - row[17]), ty = row[18] + downBias_ * (row[20] - row[18]);
            return std::atan2(ty, tx) * 57.29578f;
        }
        return std::atan2(row[aimX_ + 1], row[aimX_]) * 57.29578f;
    }
    // Something happened since the last look: the foe's weapon went from slow to fast in reach, the range or the bearing jumped,
    // someone went down or got up, or the clone was hurt.
    bool Happened(const float* q) const {
        const float* l = lastSeen_.data();
        auto tip = [](const float* f) { return 4 * std::sqrt(f[27] * f[27] + f[28] * f[28] + f[29] * f[29]); };
        if (FoeMetres(q) < 3 && tip(q) > 3.5f && tip(l) < 1.5f) return true;
        if (std::fabs(FoeMetres(q) - FoeMetres(l)) > .5f) return true;
        if (FoeDown(q) != FoeDown(l) || MeDown(q) != MeDown(l)) return true;
        float a = 0, b = 0;
        for (int k = 0; k < kParts; ++k) { a += q[kMyHealth + 1 + k]; b += l[kMyHealth + 1 + k]; }
        if (b - a >= kHurtMin) return true;
        return std::fabs(detail::Wrap(FoeBearingDeg(q) - FoeBearingDeg(l))) > 30.f;
    }
    // What a row plays next: the share of 300 ms each of W, S, A, D and both guards is on, and its mouse (as Features squeezes it).
    std::array<float, 8> Next(uint32_t row) const {
        std::array<float, 8> a{};
        float held = 0, turn = 0, look = 0;
        for (uint32_t i = db_.start(row); held < 300 && i < db_.samples(); ++i) {
            const Sample& x = db_.sample(i);
            const float rel = db_.MouseRel(i);
            held += x.dtMs; turn += x.axes[kTurn] * rel; look += x.axes[kLook] * rel;
            for (int b = 0; b < 4; ++b) a[size_t(b)] += float(x.buttons >> (kKeyBit + b) & 1u) * x.dtMs;
            a[4] += float(x.axes[kGuardR] > .5f) * x.dtMs; a[5] += float(x.axes[kGuardL] > .5f) * x.dtMs;
            if (x.end) break;
        }
        for (size_t b = 0; b < 6; ++b) a[b] /= std::max(held, 1.f);
        a[6] = std::tanh(turn / 60.f); a[7] = std::tanh(look / 30.f);
        return a;
    }
    // Vote: of the cheapest rows (those within 1 + voteSpan of the cheapest, the row ahead among them), the one whose cost,
    // as a share of the cheapest, plus vote times how far what it plays next is from what they play on average, is least.
    uint32_t Voted(const NearTrace& t, uint32_t picked, uint32_t stay) const {
        struct Cand { uint32_t row; float cost; std::array<float, 8> next; };
        std::vector<Cand> c;
        float best = 3.4e38f;
        for (int i = 0; i < t.n; ++i) best = std::min(best, t.top[size_t(i)].cost);
        if (stay < db_.rows()) best = std::min(best, t.stayCost);
        if (!(best < 3.4e38f)) return picked;
        const float limit = best * (1 + steer_.voteSpan) + 1e-6f;
        for (int i = 0; i < t.n; ++i) if (t.top[size_t(i)].cost <= limit) c.push_back({t.top[size_t(i)].row, t.top[size_t(i)].cost, Next(t.top[size_t(i)].row)});
        if (stay < db_.rows() && t.stayCost <= limit) c.push_back({stay, t.stayCost, Next(stay)});
        if (c.size() < 2) return picked;
        std::array<float, 8> mean{};
        for (const Cand& x : c) for (size_t k = 0; k < 8; ++k) mean[k] += x.next[k] / float(c.size());
        uint32_t pick = picked;
        float least = 3.4e38f;
        for (const Cand& x : c) {
            float off = 0;
            for (size_t k = 0; k < 8; ++k) off += (x.next[k] - mean[k]) * (x.next[k] - mean[k]);
            const float score = x.cost / std::max(best, 1e-6f) + steer_.vote * off;
            if (score < least) { least = score; pick = x.row; }
        }
        return pick;
    }
    static constexpr uint32_t kClipMsSamples = 1u << 14;   // ClipMs adds up no more than this (about 4 minutes)
    void Noted(LookWhy why, uint32_t row, uint32_t stay, const std::array<float, 2>& pain, const float* seen) {
        look_.why = why; look_.row = row; look_.stay = stay; look_.pain = pain;
        look_.foeMetres = FoeMetres(seen); look_.foeDeg = FoeBearingDeg(seen);
        ++look_.seq;
    }
    // A key of the clip: a release only if its press is held, a press held already not again.
    void Press(uint16_t k) {
        const Db::Key& key = db_.keys()[k];
        if (key.release) {
            const auto h = std::find(held_.begin(), held_.end(), uint16_t(key.partner));
            if (h == held_.end()) return;
            held_.erase(h);
        } else if (key.partner >= 0) {
            if (std::find(held_.begin(), held_.end(), k) != held_.end()) return;
            held_.push_back(k);
        }
        keys_.push_back(k);
    }
    const Db& db_;
    float playSens_ = 0;
    uint32_t capped_ = 0;
    bool jolt_ = false;   // Jolt: the next look is now
    Output out_;
    bool playing_ = false, facing_ = false;
    uint32_t cursor_ = 0, scan_ = 0, moveFrom_ = 0;   // moveFrom_: the sample the move playing started at
    uint32_t row_ = 0;                                // the row the last look picked
    std::array<GrabRise, 2> rises_{};                 // TakeGrabRises
    float swapRiseMs_ = 0;                            // TakeSwapRise
    bool commit_ = false;                             // SetCommit
    float budgetMs_ = 0, sinceQueryMs_ = 0, fixDeg_ = 0, fixPitchDeg_ = 0;
    bool downAimOn_ = false;
    float downBias_ = 0.f, downPitchDeg_ = 0.f;
    float givenMs_ = 0;   // smooth mouse: of the sample at cursor_, the time already played
    float clockMs_ = 0, faceSinceMs_ = 0, noFaceUntilMs_ = 0;   // the fight's time, by Step
    bool trace_ = false;
    Steer steer_;
    LookTrace look_;
    uint32_t turns_ = 0, hurtMoves_ = 0;
    std::deque<Moved> recent_;
    Pain pain_;
    Recall recall_;
    const float* weights_ = nullptr;
    const float* mult_ = nullptr;
    float widen_ = 1;
    const uint8_t* labels_ = nullptr;
    const uint8_t* kinds_ = nullptr;
    const float* kindTable_ = nullptr;
    int kindCount_ = 0;
    uint32_t allow_ = ~0u;
    int aimX_ = kFoeX;
    std::array<float, kFeatures> lastSeen_{};   // what the last look saw (event looks)
    bool haveSeen_ = false;
    float peekMs_ = 0;                          // when it last peeked, in the time since the last look
    lockon::Tracker lock_;
    std::array<float, kLockWhys> lockMs_{};   // lockMs
    uint32_t looks_ = 0, eventLooks_ = 0, moves_ = 0;
    const uint8_t* veto_ = nullptr;
    std::array<RowSort, kRowSorts> sorts_{};
    const float* hist_ = nullptr; const uint8_t* histKnown_ = nullptr; const float* histQ_ = nullptr; float histW_ = 0;
    const RowSeen* seenQ_ = nullptr;
    const float* rhythm_ = nullptr; const uint8_t* rhythmKnown_ = nullptr; const float* rhythmQ_ = nullptr; float rhythmW_ = 0;
    float lastCost_ = 0;
    std::vector<uint16_t> held_, keys_;   // presses held; keys to play
    size_t keyAt_ = 0;                    // the clip's next press (Db::presses)
};

// One game frame of the player's input, as the file keeps it.
struct Played { float dtMs; std::array<float, kAxisCount> axes; uint32_t buttons; float yaw, pitch; };

// Builds the play blocks while a player fights: tools/hsmclone.py does the same from a recording.
class Collector {
public:
    // A frame of fighting. true: a row is due; the caller reads both fighters and calls Row.
    bool Add(const Played& p) {
        const float dt = have_ ? std::min(p.dtMs, kMaxDtMs) : kFirstDtMs;
        Sample s{dt, have_ ? detail::Wrap(p.yaw - last_.yaw) : 0.f, have_ ? detail::Wrap(p.pitch - last_.pitch) : 0.f, {}, p.buttons & kPlayable, 0};
        std::copy(p.axes.begin(), p.axes.end(), s.axes);
        samples_.push_back(s);
        last_ = p; have_ = true;
        recent_.push_back({dt, p.axes[kTurn], p.axes[kLook]});
        float held = 0;
        for (const Moved& m : recent_) held += m.ms;
        while (held > kPrevMs && recent_.size() > 1) { held -= recent_.front().ms; recent_.pop_front(); }
        rowMs_ += dt;
        if (++step_ < kRowEvery || rowMs_ < kRowMinMs) return false;
        step_ = 0; rowMs_ = 0;
        return true;
    }
    // An event of the fight now, before the next sample: Take writes it after the play it belongs to.
    void Note(FightEvent e) {
        if (events_.size() >= kMaxEvents) return;
        e.sample = uint32_t(samples_.size());
        events_.push_back(e);
    }
    const std::vector<FightEvent>& pending() const { return events_; }
    // The sensitivity the game is set to. A change belongs to the next block: Take first, then this.
    void SetLook(LookScale l) { input_.look = l; }
    LookScale look() const { return input_.look; }
    // A key of something other than the fighter, pressed now, before the next sample (hsm_clone_input.h). false: not kept.
    bool NoteKey(const std::string& cls, const std::string& fn) { return input_.Press(uint32_t(samples_.size()), cls, fn); }
    // foeId: who the foe is, so that a new one's wounds are not taken for a hit. Damage and cuts since the row before are noted.
    void Row(const Seen& me, const Seen& foe, const sync::V3* loose, uint64_t foeId = 0) {
        float turn = 0, look = 0;
        for (const Moved& m : recent_) { turn += m.turn; look += m.look; }
        const size_t at = rows_.size();
        rows_.resize(at + kFeatures);
        Features(me, foe, loose, last_.yaw, last_.pitch, turn, look, last_.buttons, last_.axes[kGuardR], last_.axes[kGuardL], &rows_[at]);
        if (foeId != foeId_ || !foeSet_) {
            // Another foe than the row before saw: what is played from here on is for that one, so the stretch ends here.
            if (foeSet_ && have_ && !samples_.empty()) samples_.back().end = 1;
            if (foeId != foeId_) gave_[kFoe] = false;
            foeId_ = foeId; foeSet_ = true; foeHurt_.Forget(); health_[kFoe].known = false;
        }
        for (uint8_t who : {kMe, kFoe}) {   // a fighter gives up: said once
            const bool gives = ((who == kMe ? me.vitals : foe.vitals)->state & kVitalsStateGiveUp) != 0;
            if (gives && !gave_[who]) Note(MakeEvent(Ev::GiveUp, who));
            gave_[who] = gives;
        }
        foeHurt_.Row(*foe.vitals, &rows_[at + kFoeHit]); myHurt_.Row(*me.vitals, &rows_[at + kMyHit]);
        for (uint8_t who : {kMe, kFoe}) {
            const VitalsMsg& v = *(who == kMe ? me.vitals : foe.vitals);
            Health& h = health_[who];
            std::vector<FightEvent> got;
            if (h.known) HealthEvents(h.parts, v.partHealth, h.severed, v.severed, who, got);
            for (const FightEvent& e : got) Note(e);
            std::copy(v.partHealth.begin(), v.partHealth.begin() + kParts, h.parts.begin());
            h.severed = v.severed; h.known = true;
        }
        starts_.push_back(uint32_t(samples_.size()));   // its clip starts with the next sample
    }
    // What else was seen at the row just added (hsm_clone_seen.h): right after Row, for every row or for none.
    void Seen(const RowSeen& s) { if (seen_.size() + 1 == starts_.size()) seen_.push_back(s); }
    // The player gave up (the recorder stops there, so no row says it): said once.
    void GaveUp() { if (!gave_[kMe]) { gave_[kMe] = true; Note(MakeEvent(Ev::GiveUp, kMe)); } }
    // Not fighting: the stretch of play ends here.
    void Break() {
        if (have_ && !samples_.empty()) samples_.back().end = 1;
        have_ = false; recent_.clear(); foeHurt_.Forget(); myHurt_.Forget(); health_[kMe].known = health_[kFoe].known = false;
        foeSet_ = false;
    }
    uint32_t samples() const { return uint32_t(samples_.size()); }
    // The play so far as one block (empty: none), then its events in a block of their own; the collector starts over. A row with
    // no clip after it is left out, and so are events with no play to belong to.
    std::vector<uint8_t> Take() {
        Break();
        size_t rows = starts_.size();
        while (rows && starts_[rows - 1] >= samples_.size()) --rows;
        std::vector<uint8_t> p;
        if (rows) {
            p.reserve(8 + rows * (kFeatures * 4 + 4) + samples_.size() * sizeof(Sample));
            PutU32(p, uint32_t(rows)); PutU32(p, uint32_t(samples_.size()));
            for (size_t i = 0; i < rows; ++i) { PutBytes(p, &rows_[i * kFeatures], kFeatures * 4); PutU32(p, starts_[i]); }
            PutBytes(p, samples_.data(), samples_.size() * sizeof(Sample));
        }
        std::vector<uint8_t> out = rows ? EncodeBlock(Block::Play, p.data(), p.size()) : std::vector<uint8_t>{};
        if (rows) {   // even with none: then the play is known to have had none (Db::EventsKnown)
            std::vector<FightEvent> old, more, later;
            for (const FightEvent& e : events_) (LaterKind(e.kind) ? later : MoreKind(e.kind) ? more : old).push_back(e);
            for (const auto& [kind, list] : {std::pair{Block::Events, &old}, std::pair{Block::More, &more}}) {
                const std::vector<uint8_t> e = EventsPayload(*list);
                const std::vector<uint8_t> b = EncodeBlock(kind, e.data(), e.size());
                out.insert(out.end(), b.begin(), b.end());
            }
            // Always, so the play's sensitivity is known. A press after the last sample has no play to go with.
            std::erase_if(input_.presses, [&](const KeyPress& k) { return k.sample >= samples_.size(); });
            const std::vector<uint8_t> in = InputPayload(input_);
            const std::vector<uint8_t> b = EncodeBlock(Block::Input, in.data(), in.size());
            out.insert(out.end(), b.begin(), b.end());
            const std::vector<uint8_t> e = EventsPayload(later);   // last: a reader before pre12 passes over it
            const std::vector<uint8_t> l = EncodeBlock(Block::Later, e.data(), e.size());
            out.insert(out.end(), l.begin(), l.end());
            if (seen_.size() == starts_.size()) {   // every row has one. Last of all: a reader before 0.2.0 passes over it
                const std::vector<uint8_t> sp = SeenPayload(seen_.data(), rows);
                const std::vector<uint8_t> sb = EncodeBlock(Block::Seen, sp.data(), sp.size());
                out.insert(out.end(), sb.begin(), sb.end());
            }
        }
        rows_.clear(); starts_.clear(); samples_.clear(); events_.clear(); input_.Clear(); seen_.clear();
        return out;
    }
private:
    struct Moved { float ms, turn, look; };
    std::vector<float> rows_;
    std::vector<uint32_t> starts_;
    std::vector<Sample> samples_;
    std::deque<Moved> recent_;
    Hurt foeHurt_, myHurt_;
    struct Health { std::array<float, kParts> parts{}; uint32_t severed = 0; bool known = false; };
    std::array<Health, 2> health_{};   // kMe, kFoe: for the Damage and Sever events
    std::vector<FightEvent> events_;
    InputLog input_;
    uint64_t foeId_ = 0;
    bool foeSet_ = false;
    bool gave_[2] = {false, false};      // who has given up
    std::vector<RowSeen> seen_;          // a row each, or none
    Played last_{};
    bool have_ = false;
    uint32_t step_ = 0;   // samples since the last row,
    float rowMs_ = 0;     // and their time
};

}  // namespace hsm::clone
