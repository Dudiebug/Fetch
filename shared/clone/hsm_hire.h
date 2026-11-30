// Hire your Fetch (hire_fetch=, 0.6.0): one of the Fencer's mercenaries for hire is named Fetch, and once hired it fights at
// your side played by a recording. The rules: whether to offer one, which offer becomes Fetch, and whom it fights. The game
// side is client/Fetch/src/hire.cpp. docs/CLONE.md, "Hire your Fetch".
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr const char* kHireName = "Fetch";
constexpr int kHireNameChars = 6;   // "Fetch" and its terminating zero: the room an offer's name must have to be renamed in place

inline bool IsFetchName(const std::string& name) { return name == kHireName; }

// Whether one of the offers is to become Fetch now: the setting on, offline, a recording to play it, and no Fetch already
// offered or hired (only one at a time; another after it dies or its days run out).
inline bool HireMayOffer(bool setting, bool offline, bool recording, bool fetchThere) { return setting && offline && recording && !fetchThere; }

// An offer as the game holds it: its passport's name, and how many characters its name's memory has room for.
struct HireOffer { std::string name; int room = 0; };

// The offer to rename: the first whose name has room for "Fetch" (the game's memory is reused, never replaced). -1: none.
inline int HirePick(const std::vector<HireOffer>& offers) {
    for (size_t i = 0; i < offers.size(); ++i)
        if (offers[i].room >= kHireNameChars) return int(i);
    return -1;
}

// A fighter Fetch may fight: its team, whether it stands, how far it is.
struct HireFoe { int team = 0; bool standing = false; float metres = 0; };

// Fetch's foe: the nearest standing fighter of another team than its own. -1: none (it waits with its keys let go).
inline int HireFoePick(int team, const std::vector<HireFoe>& who) {
    int best = -1;
    for (size_t i = 0; i < who.size(); ++i) {
        const HireFoe& f = who[i];
        if (!f.standing || f.team == team || !(f.metres >= 0)) continue;
        if (best < 0 || f.metres < who[size_t(best)].metres) best = int(i);
    }
    return best;
}

}  // namespace hsm::clone
