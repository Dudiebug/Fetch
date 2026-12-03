// Hire your Fetches (hire_fetch=, 0.6.3): the Fencer's mercenaries for hire list one for each recording you have, under the
// recording's name, and once hired it fights at your side played by that recording. The rules: which offers are renamed to which
// recordings, which fighter a recording plays, and whom it fights. The game side is client/Fetch/src/hire.cpp. docs/CLONE.md,
// "Hire your Fetches".
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace hsm::clone {

// The game's names do not tell case apart (a mercenary's name is an FName), so neither does this.
inline bool HireSameName(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
        if (low(a[i]) != low(b[i])) return false;
    }
    return true;
}

// A recording's name that a mercenary can carry: not empty, not the engine's "None", and short enough for a name.
inline bool HireNameFits(const std::string& name) { return !name.empty() && name.size() < 64 && !HireSameName(name, "None"); }

// The recording that plays a fighter of this name: its place in the list, -1 for none.
inline int HireRecordingFor(const std::string& name, const std::vector<std::string>& recordings) {
    for (size_t i = 0; i < recordings.size(); ++i)
        if (HireNameFits(recordings[i]) && HireSameName(recordings[i], name)) return int(i);
    return -1;
}

// An offer as the game holds it: its passport's name, and whether the list holds it under its own passport ID.
struct HireOffer { std::string name; bool keyed = false; };

// One offer to rename, and the recording it is named after.
struct HireRename { int offer = -1; std::string name; };

// Which offers become which recordings as the hire list opens. A recording that an offer or a hired mercenary is already named
// after is left alone (one each). The others take the game's offers in order, the list's first recording first: only an offer
// held under its own ID, and never one already named after a recording. Recordings beyond the offers wait for a later list.
inline std::vector<HireRename> HireAssign(const std::vector<HireOffer>& offers, const std::vector<std::string>& hired,
                                          const std::vector<std::string>& recordings) {
    std::vector<HireRename> out;
    std::vector<bool> used(offers.size(), false);
    for (size_t i = 0; i < offers.size(); ++i) used[i] = !offers[i].keyed || HireRecordingFor(offers[i].name, recordings) >= 0;
    size_t next = 0;
    for (size_t r = 0; r < recordings.size(); ++r) {
        const std::string& name = recordings[r];
        if (!HireNameFits(name) || HireRecordingFor(name, recordings) != int(r)) continue;   // unfit, or the same name twice
        bool there = false;
        for (const HireOffer& o : offers) there = there || HireSameName(o.name, name);
        for (const std::string& h : hired) there = there || HireSameName(h, name);
        if (there) continue;
        while (next < offers.size() && used[next]) ++next;
        if (next >= offers.size()) break;
        used[next] = true;
        out.push_back({int(next), name});
    }
    return out;
}

// A fighter Fetch may fight: its team, whether it stands, how far it is.
struct HireFoe { int team = 0; bool standing = false; float metres = 0; uint32_t id = 0; };   // id: the fighter's, kept across picks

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

// A Fetch fighting for you or for a team sticks with its foe (0.7.1): another standing foe takes its place only after it
// has been clearly nearer (by kStickyShare of the distance and kStickyM at least) for kStickyMs, as clone_target does
// (hsm_clone_target.h). Before, the nearest was picked afresh every half second, and in a crowd Fetch turned between two foes
// mid-swing. A foe that falls, dies or leaves is let go at once.
constexpr float kStickyShare = .15f, kStickyM = .5f, kStickyMs = 1000.f;
class StickyFoe {
public:
    // who: the fighters now; team: its own (another team's are foes); current: the id of the foe now (0: none); ms: since the last
    // call. Gives the index in who of the foe to fight, -1 for none.
    int Pick(int team, const std::vector<HireFoe>& who, uint32_t current, float ms) {
        const int best = HireFoePick(team, who);
        int now = -1;
        for (size_t i = 0; i < who.size(); ++i)
            if (current && who[i].id == current && who[i].standing && who[i].team != team && who[i].metres >= 0) now = int(i);
        if (now < 0 || best < 0 || best == now) { challenger_ = 0; heldMs_ = 0; return now >= 0 ? now : best; }
        const float a = who[size_t(now)].metres, b = who[size_t(best)].metres;
        if (!(b <= a * (1 - kStickyShare) && a - b >= kStickyM)) { challenger_ = 0; heldMs_ = 0; return now; }
        if (challenger_ != who[size_t(best)].id) { challenger_ = who[size_t(best)].id; heldMs_ = 0; }
        heldMs_ += std::max(0.f, ms);
        if (heldMs_ < kStickyMs) return now;
        challenger_ = 0; heldMs_ = 0;
        return best;
    }
private:
    uint32_t challenger_ = 0;
    float heldMs_ = 0;
};

}  // namespace hsm::clone
