// What else the recorder saw at each row of play, kept from Fetch 0.2.0 on in a block of its own (Block::Seen) after the play's
// other blocks: whether the game's camera lock was set and how strong, the game's weapon type of what each fighter held, and
// the fighters in the fight other than the player and the foe (how many, and where the two nearest were). A row's features
// cannot hold these: their layout is fixed, and every Fetch reads it.
//
// An older Fetch passes over the block (it skips a kind it does not know), and plays the recording as it always did. This
// Fetch reads a recording without the block as before: RowSeen::known is false there, and whatever would have used it does
// what it did before the block existed. The block says how long its rows are, so a later Fetch can add to the end of a row and
// an earlier one still reads the start: version 1 (Fetch 0.2.0) rows are kSeenRowBytesV1; version 2 (0.7.1) adds to
// each the fighter's Aim Vector, where the foe's upper arms and hands were in the player's camera frame, and the game's Steam
// build (RowSeen::v2), kSeenRowBytes in all. A Fetch before 0.7.1 reads the version 1 part of a version 2 row and plays
// as it did; nothing plays from the version 2 part yet (it is for later matching and the lab).
// Pure logic; unit-tested in test_hsm_clone_seen.cpp.
#pragma once
#include "sync/hsm_pose.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hsm::clone {

// Another fighter than the foe: metres ahead of the player's camera (x) and to its right (y), as Features has the foe's place
// but not squeezed.
struct OtherSeen { float x = 0, y = 0; bool there = false, down = false; };
constexpr int kSeenOthers = 2;
struct RowSeen {
    bool known = false;                    // the recording says; false: it is from before the block
    bool lockSet = false;                  // the game's Camera Lock On setting (the Toggle Camera Lock key flips it)
    float lockStrength = 0;                // the player's Lock On Strength, 0 to 2.55 (0: off)
    uint8_t myWeapon = 0, foeWeapon = 0;   // the game's weapon type of what each holds; 0: nothing, or not one the game types
    uint8_t fighters = 0;                  // living fighters other than the player and the foe
    OtherSeen other[kSeenOthers];          // the nearest of them, nearest first
    // Version 2 (0.7.1). v2 false: a row from before it, and these say nothing.
    bool v2 = false;
    bool aimKnown = false;                 // the fighter's Aim Vector (Willie_BP: where its weapon is aimed), X and Y
    float aimX = 0, aimY = 0;
    bool armsKnown = false;                // the foe's upperarm_l, hand_l, upperarm_r and hand_r: metres ahead of the player's camera
    std::array<std::array<float, 3>, 4> foeArms{};   // (x), to its right (y) and up (z), from the player's pelvis
    uint32_t build = 0;                    // the game's Steam build (0: not known)
    // The game's lock was able to turn the player's camera here: set, and with some strength.
    bool LockOn() const { return known && lockSet && lockStrength > 0; }
};
constexpr uint8_t kSeenVersion = 2;
constexpr size_t kSeenRowBytesV1 = 5 + size_t(kSeenOthers) * 5;           // what every Fetch from 0.2.0 reads
constexpr size_t kSeenRowBytes = kSeenRowBytesV1 + 4 + 4 * 3 * 2 + 1 + 4;  // version 2's: aim, arms, flags, build
constexpr size_t kSeenHead = 8;
constexpr float kSeenMaxM = 327.f;   // an int16 of centimetres

// Where a fighter at `at` is for a player whose pelvis is at `me` and whose camera has this yaw (world units are cm).
inline OtherSeen PlaceOther(const sync::V3& me, float yawDeg, const sync::V3& at, bool down) {
    const double r = double(yawDeg) * 3.14159265358979323846 / 180.0, c = std::cos(r), s = std::sin(r);
    const double dx = double(at.x) - double(me.x), dy = double(at.y) - double(me.y);
    OtherSeen o;
    o.x = std::clamp(float((dx * c + dy * s) / 100), -kSeenMaxM, kSeenMaxM);
    o.y = std::clamp(float((-dx * s + dy * c) / 100), -kSeenMaxM, kSeenMaxM);
    o.there = true; o.down = down;
    return o;
}

inline int16_t SeenI16(float v, float scale) { return int16_t(std::lround(std::clamp(std::isfinite(v) ? v : 0.f, -32767.f / scale, 32767.f / scale) * scale)); }

// version: what to write; 1 writes the rows of Fetch 0.2.0 to 0.7.1-beta2 (the format check's older fixtures).
inline std::vector<uint8_t> SeenPayload(const RowSeen* rows, size_t n, uint8_t version = kSeenVersion) {
    const size_t each = version >= 2 ? kSeenRowBytes : kSeenRowBytesV1;
    std::vector<uint8_t> out(kSeenHead + n * each, 0);
    out[0] = version >= 2 ? kSeenVersion : 1; out[1] = uint8_t(each);
    const uint32_t count = uint32_t(n);
    std::memcpy(&out[4], &count, 4);
    for (size_t i = 0; i < n; ++i) {
        const RowSeen& s = rows[i];
        uint8_t* p = &out[kSeenHead + i * each];
        p[0] = uint8_t(s.lockSet ? 1 : 0);
        p[1] = uint8_t(std::lround(std::clamp(std::isfinite(s.lockStrength) ? s.lockStrength : 0.f, 0.f, 2.55f) * 100));
        p[2] = s.myWeapon; p[3] = s.foeWeapon; p[4] = s.fighters;
        for (int k = 0; k < kSeenOthers; ++k) {
            const OtherSeen& o = s.other[k];
            const int16_t x = int16_t(std::lround(std::clamp(std::isfinite(o.x) ? o.x : 0.f, -kSeenMaxM, kSeenMaxM) * 100));
            const int16_t y = int16_t(std::lround(std::clamp(std::isfinite(o.y) ? o.y : 0.f, -kSeenMaxM, kSeenMaxM) * 100));
            uint8_t* q = p + 5 + k * 5;
            std::memcpy(q, &x, 2); std::memcpy(q + 2, &y, 2);
            q[4] = uint8_t((o.there ? 1 : 0) | (o.down ? 2 : 0));
        }
        if (each < kSeenRowBytes) continue;
        uint8_t* v = p + kSeenRowBytesV1;
        const int16_t ax = SeenI16(s.aimX, 100), ay = SeenI16(s.aimY, 100);
        std::memcpy(v, &ax, 2); std::memcpy(v + 2, &ay, 2);
        for (int b = 0; b < 4; ++b)
            for (int c = 0; c < 3; ++c) { const int16_t x = SeenI16(s.foeArms[size_t(b)][size_t(c)], 100); std::memcpy(v + 4 + (b * 3 + c) * 2, &x, 2); }
        v[28] = uint8_t((s.aimKnown ? 1 : 0) | (s.armsKnown ? 2 : 0));
        std::memcpy(v + 29, &s.build, 4);
    }
    return out;
}

// Where a point at `at` is for a player whose pelvis is at `me` and whose camera has this yaw: metres ahead, right and up.
inline std::array<float, 3> PlaceInView(const sync::V3& me, float yawDeg, const sync::V3& at) {
    const OtherSeen o = PlaceOther(me, yawDeg, at, false);
    return {o.x, o.y, std::clamp(float((double(at.z) - double(me.z)) / 100), -kSeenMaxM, kSeenMaxM)};
}

// The block's rows, for a play of `rows` rows. false: not a Seen block this Fetch can read, or not that play's; nothing is taken
// from it then.
inline bool ReadSeenPayload(const uint8_t* d, size_t len, uint32_t rows, std::vector<RowSeen>& out) {
    out.clear();
    if (len < kSeenHead || d[0] < 1) return false;   // every version from 1 on: v1 rows are the start of a v2 row
    const size_t each = d[1];
    uint32_t count;
    std::memcpy(&count, d + 4, 4);
    if (each < kSeenRowBytesV1 || count != rows || len != kSeenHead + size_t(count) * each) return false;
    const bool v2 = d[0] >= 2 && each >= kSeenRowBytes;   // a later version's longer rows: their start is read
    out.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* p = d + kSeenHead + size_t(i) * each;
        RowSeen& s = out[i];
        s.known = true;
        s.lockSet = (p[0] & 1) != 0;
        s.lockStrength = float(p[1]) / 100;
        s.myWeapon = p[2]; s.foeWeapon = p[3]; s.fighters = p[4];
        for (int k = 0; k < kSeenOthers; ++k) {
            const uint8_t* q = p + 5 + k * 5;
            int16_t x, y;
            std::memcpy(&x, q, 2); std::memcpy(&y, q + 2, 2);
            s.other[k] = {float(x) / 100, float(y) / 100, (q[4] & 1) != 0, (q[4] & 2) != 0};
        }
        if (!v2) continue;
        const uint8_t* v = p + kSeenRowBytesV1;
        int16_t ax, ay;
        std::memcpy(&ax, v, 2); std::memcpy(&ay, v + 2, 2);
        s.v2 = true;
        s.aimKnown = (v[28] & 1) != 0; s.armsKnown = (v[28] & 2) != 0;
        s.aimX = s.aimKnown ? float(ax) / 100 : 0.f; s.aimY = s.aimKnown ? float(ay) / 100 : 0.f;
        for (int b = 0; b < 4; ++b)
            for (int c = 0; c < 3; ++c) {
                int16_t x;
                std::memcpy(&x, v + 4 + (b * 3 + c) * 2, 2);
                s.foeArms[size_t(b)][size_t(c)] = s.armsKnown ? float(x) / 100 : 0.f;
            }
        std::memcpy(&s.build, v + 29, 4);
    }
    return true;
}

}  // namespace hsm::clone
