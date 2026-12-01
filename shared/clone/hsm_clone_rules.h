// When a clone may be in the game: which levels have fighters, the Steam lobby rule, and who the recorder's foe may be. docs/CLONE.md.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "hsm_owner.h"

namespace hsm::clone {

inline std::wstring FetchMutexName(uint32_t pid) { return L"Local\\Fetch-" + std::to_wstring(pid); }

// Clones are offline only, and being in a Steam lobby is what online means here. Steam has no call for "which lobby am I in", so
// entering one is seen as a callback, and leaving is seen by asking how many are in it: outside a lobby, Steam says 0.
inline uint64_t LobbyAfterEnter(uint64_t was, uint64_t lobby, bool ok) { return ok ? lobby : was; }
inline uint64_t LobbyAfterPoll(uint64_t lobby, int members) { return members == 0 ? 0 : lobby; }

// Lobbies can only be seen through Steam, and Half Sword never starts it. Another mod may, so it gets a moment; then Fetch does.
enum class SteamStep { Wait, Start, Use };
inline SteamStep NextSteamStep(bool up, int waitedMs, int waitMs) { return up ? SteamStep::Use : waitedMs >= waitMs ? SteamStep::Start : SteamStep::Wait; }
// Whether the game is offline. With Steam up: when no lobby is joined. Without it (it did not start once Fetch tried, noSteam): every
// lobby goes through Steam, so there is none, and Fetch works offline rather than not at all. Still waiting for Steam: not known yet.
inline bool SteamOffline(bool up, bool noSteam, bool inLobby) { return up ? !inLobby : noSteam; }

// Whose play the recorder keeps against: the nearest living fighter that may be the foe. Offline any of them may (the clone is team
// 2, the player 1). In a Steam lobby HSMMod gives a teammate's stand-in my Team Int and a foe another, so one of my team is not the
// foe. A Team Int that could not be read rules nothing out.
constexpr int kTeamUnknown = -2147483647 - 1;
inline bool MayBeFoe(bool online, int myTeam, int theirTeam) {
    return !online || myTeam == kTeamUnknown || theirTeam == kTeamUnknown || theirTeam != myTeam;
}

// A fighter's guard, as the recorder keeps it and a clone reads it (VitalsMsg.state). Steam build 24185754 set the guard flag
// whenever a hand was raised. Build 26568321 has Combat Stance in its place, which a raised hand alone does not always set (it
// also wants a grip, the other hand, or a fast swing). So a raised hand counts as guarding on both builds. On the older build
// this changes nothing.
inline uint8_t GuardState(uint8_t state) {
    return (state & (kVitalsStateGuardR | kVitalsStateGuardL)) ? uint8_t(state | kVitalsStateGuarding) : state;
}

// Menus have no fighters, and neither does the Tavern outside Free Mode.
inline bool IsMenuLevel(const std::string& level) { return level.find("/Maps/Menus/") != std::string::npos || level.find("Map_Menu_") != std::string::npos; }
inline bool IsFighterLevel(const std::string& level, bool freeMode) {
    if (level.empty() || IsMenuLevel(level)) return false;
    return freeMode || level.find("Hub") == std::string::npos;
}

// Steam build 26737211 on, the game ends a Free Mode fight by itself. Every 2 s, when no fighter off the player's team is standing
// (down, asleep, given up or dead all count as not standing), it calls Win Match: the win music, half speed for half a second,
// and Match Won, which stays set for the level. A clone duel takes Free Mode's own fighters out and brings in its own foe,
// again and again, with a few seconds between two. So that win would come before the first clone, and between two. While Fetch supplies the foe, the game's own win is held back until the player has beaten one of them in this level
// (foeBeaten): from then the win is theirs, and the game gives it at its next check. Held for good, the level never counted
// as won, so giving up, or walking out of the arena, after beating a clone was called a loss (0.2.0's first build). Not in a
// career fight, and not with duel=0: there the fight is the game's, and the clone is one more foe in it. hold_win=0 lets the
// game's win through everywhere.
inline bool HoldsStockWin(bool setting, bool offline, bool freeModeFight, bool cloneDuel, bool foeBeaten = false) {
    return setting && offline && freeModeFight && cloneDuel && !foeBeaten;
}

// What Fetch does with the game's Win Match (0.5.2). The game's win is a screen too: UI_WinScreen sets the time dilation to 0.5
// and plays the win music, which looked like being killed (the death screens set 0.25). So once the player has beaten Fetch's
// foe, the win is given quietly: the hook stops Win Match and sets what it sets (the GameMode's All Enemies Dead and Match Won,
// and the player's Match Won (Player); BP_HalfSwordGameMode.cpp:118, build 26737211) without the screen. The level counts as won
// as before: walking out offers the next fight, and giving up is no loss (Willie_BP.cpp:15809). hold_win=game: the game's own
// win from then, as 0.5.1 gave it. hold_win=0: never touched.
enum class HoldWin : uint8_t { Off, Game, Quiet };   // hold_win=0, game, 1
enum class StockWin : uint8_t { Pass, Hold, Quiet };
inline HoldWin ParseHoldWin(const std::string& v) {
    if (v == "0") return HoldWin::Off;
    if (v == "game") return HoldWin::Game;
    return HoldWin::Quiet;
}
inline StockWin StockWinNow(HoldWin setting, bool offline, bool freeModeFight, bool cloneDuel, bool foeBeaten) {
    if (setting == HoldWin::Off || !offline || !freeModeFight || !cloneDuel) return StockWin::Pass;
    if (!foeBeaten) return StockWin::Hold;
    return setting == HoldWin::Game ? StockWin::Pass : StockWin::Quiet;
}
// The clone duel, for the rule: a clone is chosen with duel=1, and its recording is in or still being read. It may be read for
// many seconds after the game starts, and 0.5.1 held only once it was in: the game called the level won before the clone came.
// A recording that could not be read brings no clone, so Free Mode's own fight and win stay.
inline bool CloneDuelFor(bool duel, bool cloneChosen, bool ready, bool loading) {
    return duel && cloneChosen && (ready || loading);
}

// The clone is marked Player (Adapter::KeepRemoteFighter), as HSMMod marks its fighters. Willie_BP's Event Lose Match is what
// a fighter runs when it is out of the fight: down too long, knocked out, a blade at its throat, or giving up (Willie_BP.cpp
// 4173, 10167, 12305-12312, 15717-15748, 16766; AI_BP 2138, 3562). For a Player fighter, with the match not won, it puts up
// the game's "You lost" and pauses the game (Willie_BP.cpp:9746-9757). So knocking the clone out, before the game's win came,
// was called a loss (0.2.x). Fetch stops that event on the clone alone: the game's own bots are not marked Player, and their
// Lose Match is what counts them out (Call Minus Enemy). self and clone are compared, never read.
inline bool StopsLoseMatch(const void* self, const void* clone) {
    return self && self == clone;
}

// The clone's body. The game makes a fighter's body from its passport's Weight (Willie_BP: Muscle Rate = Weight, mass scale
// MapRangeUnclamped(0..1 -> 1..1.25)), and the hand lets go of its weapon when the force on it passes a limit that grows with the
// Muscle Rate (re/audit/game_tick.md, the hand-grip break). Free Mode keeps a Weight of 2.0 when the player saves one, and the
// player then fights with that body. HSMMod cuts every fighter it spawns to 0..1 so that no one in a lobby is stronger, and Fetch
// did too: the clone of a 2.0 player had half its grip and a lighter body, and was disarmed within seconds in most lives (0.2.x).
// Offline that rule has no reason, so the clone keeps its player's Weight, up to kMaxCloneWeight. clone_build=cut: the old cut.
constexpr double kMaxCloneWeight = 2.0;
constexpr double kCloneWeightUnread = 0.5;   // the game's default passport Weight (GI_Settings), for a NaN
inline double CloneBuildWeight(double own, bool cut) {
    if (!std::isfinite(own)) return kCloneWeightUnread;
    return std::clamp(own, 0.0, cut ? 1.0 : kMaxCloneWeight);
}

}  // namespace hsm::clone
