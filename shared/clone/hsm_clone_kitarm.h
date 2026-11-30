// When Fetch arms the clone as it comes in (clone_weapon=, hsm_clone_drill.h). The game sets up a new fighter's kit from its
// passport on timers of its own after BeginPlay: the armour first, then the weapons in its hands about 0.4 s (game time) later.
// That is 0.2 to 0.6 s after the spawn as a rule, but in Free Mode it waits a second more, and on a slow machine as a round
// restarts it took 1.2 to 2.4 s (a tester's log, 0.4.0). Fetch looked once, at 1.5 s: it found the hands still empty, gave the
// clone a polearm of the game's weapon generator (the type its recording plays most), and the clone fought with that, not its
// own weapon. So Fetch now waits until the game's setup is over (KitArm) and only then looks at the hands, or gives a weapon.
#pragma once
#include <cstdint>

namespace hsm::clone {

constexpr uint32_t kArmFirstMs = 500;        // the earliest look: the kit's weapons are never in its hands before this
constexpr uint32_t kArmAfterArmourMs = 1500; // armour on, hands still empty this long after: the kit has no weapon for them
constexpr uint32_t kArmMostMs = 6000;        // no armour and no weapon by then: a kit with neither (or the game's setup stuck)
constexpr uint32_t kArmLateMs = 1500;        // past this: a slow setup, logged

enum class KitArmNow : uint8_t {
    Wait,    // the game may still put its kit's weapons in its hands
    Armed,   // its hands hold something of its kit's
    Empty,   // the game's setup is over and its hands are empty
};

// sinceMs: since the clone came in. handsEmpty: nothing in either hand now. armourMs: when its armour was first seen on it,
// since it came in (-1: none yet).
inline KitArmNow KitArm(uint32_t sinceMs, bool handsEmpty, int64_t armourMs) {
    if (sinceMs < kArmFirstMs) return KitArmNow::Wait;
    if (!handsEmpty) return KitArmNow::Armed;
    if (armourMs >= 0 && int64_t(sinceMs) >= armourMs + int64_t(kArmAfterArmourMs)) return KitArmNow::Empty;
    if (sinceMs >= kArmMostMs) return KitArmNow::Empty;
    return KitArmNow::Wait;
}

}  // namespace hsm::clone
