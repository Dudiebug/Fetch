// The game's own win, held back while Fetch supplies a fight's foe (clone::HoldsStockWin, shared/clone/hsm_clone_rules.h).
// Steam build 26737211 on: BP_GameManager's tick calls BP_HalfSwordGameMode's Win Match every 2 s once no opponent is standing,
// and Minus Enemy calls it too. One pre-hook on Win Match stops both. The builds before have no Win Match: nothing is hooked.
// It also stops Willie_BP's Event Lose Match on the clone (clone::StopsLoseMatch): the clone is marked Player, and the game took
// the clone being knocked out, or giving up, for the player's loss and said "You lost".
// Once the player has beaten Fetch's foe the win is given quietly (clone::StockWinNow): no win screen, music or slow motion.
#pragma once

#include "clone/hsm_clone_rules.h"

namespace fetch {

// What the rule was given this tick, for the log line the first time the game's win goes through in a level.
struct WinInputs {
    hsm::clone::HoldWin setting = hsm::clone::HoldWin::Quiet;
    bool offline = false, freeModeFight = false, cloneDuel = false, cloneReady = false, beaten = false;
};

class WinGuard {
public:
    void LevelLoaded();      // the new level's game mode class: the hook is looked for again
    // Per GameMode tick, game thread. clone: the clone's fighter in the fight now, or nullptr; me: the player's fighter.
    void Tick(const WinInputs& in, const void* clone, void* me);
    bool holding() const;    // the last tick's hold
};

}  // namespace fetch
