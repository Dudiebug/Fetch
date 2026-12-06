// pilot_kit=: while Fetch fights for you (Fight for me, and each round of the lab gauntlet), your fighter wears the recording's
// kit: its armour and weapons (your height, build and wounds stay yours), put on the fighter you already have the way the game dresses a new one, and taken off
// the same way when Fetch gives it back. Only the fighter's own copy of its passport changes, never the game's saved
// character, and only in Free Mode's own fights (Progression writes its fighter back to the career after a fight, and the
// Abyss writes it into its run as a level ends: GI_Settings Override Player Character Equipment, BP_Procedural_Dungeon_Director).
// Pure rules, no engine:
// the adapter does the dressing (Adapter::DressFrom) and Pilot calls these.
//
// A kit can name gear this machine does not have (a mod the recording's player had installed): the game loads its path as
// nothing. Each piece with such a path gets a stock stand-in of its slot and tier instead (KitStandIns), so the fighter is
// never left bare or holding nothing in its place. A clone you fight spawns in its kit and gets the same stand-ins; the hired
// Fetch wears the game's own mercenary's gear, never a kit.
#pragma once
#include "clone/hsm_weapon_types.h"
#include "session/hsm_kit_refs.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace hsm::clone {

// ---- When to dress and undress

enum class KitDo : uint8_t { Nothing, Dress, Restore, Forget };

struct KitSeen {
    bool setting = true;          // pilot_kit=
    bool freeMode = false;        // a Free Mode fight (GI Current Play Mode 1): not Progression (0), not the Abyss (2)
    bool kitOk = false;           // the recording has a kit that passed CheckPassportSave
    bool pilotOn = false;         // Fetch plays your fighter now (its recording is read)
    const void* body = nullptr;   // your fighter now (null: none)
    bool bodyDead = false;
};

// One fighter at a time: dressed once, given back once. A new fighter (the next round, or the next level) comes in wearing
// your own kit from the game, so the old one's backup is forgotten and the new one is dressed. A fighter the dressing failed
// on is not tried again (the log said why).
class PilotKit {
public:
    KitDo Step(const KitSeen& s) const {
        if (dressed_) {
            if (s.body != dressed_) return KitDo::Forget;                                      // gone: nothing to give back to
            if (!s.pilotOn || !s.setting || !s.freeMode) return s.bodyDead ? KitDo::Forget : KitDo::Restore;
            return KitDo::Nothing;
        }
        if (!s.pilotOn || !s.setting || !s.freeMode || !s.kitOk || !s.body || s.bodyDead || s.body == tried_) return KitDo::Nothing;
        return KitDo::Dress;
    }
    // What the caller did with Step's answer.
    void Dressed(const void* body, bool ok) { tried_ = body; dressed_ = ok ? body : nullptr; }
    void Restored() { dressed_ = nullptr; tried_ = nullptr; }   // pilot_kit turned on again dresses it again
    void Forgot() { dressed_ = nullptr; }
    // A new Start: a fighter the last run could not dress may be tried again. The one still dressed stays known, so it is given
    // back (or forgotten, once it is gone) as before.
    void Retry() { tried_ = nullptr; }
    const void* dressed() const { return dressed_; }
private:
    const void* dressed_ = nullptr;
    const void* tried_ = nullptr;
};

// ---- Gear this machine does not have

// The game's weapon type of a kit's weapon: its class when the game has a fixed one, else its head and grip parts (a forged
// weapon). Unknown when neither says.
inline WeaponType KitWeaponType(const KitEntry& e) {
    const std::string cls = KitAssetName(e.weaponClass);
    for (const WeaponClassType& c : kWeaponClasses) if (cls == c.name) return c.type;
    if (e.head.empty() || e.grip.empty()) return WeaponType::Unknown;
    return ForgedWeaponType(KitAssetName(e.head).c_str(), KitAssetName(e.grip).c_str());
}

// A piece to replace. Its slot and tier are read off the loaded passport by the caller (an enumerator's name is not its value).
struct KitStandIn {
    KitPlace place = KitPlace::Armour;
    int index = -1;                // its place in its map (KitEntry::index)
    WeaponType type = WeaponType::Unknown;   // a weapon: the type to make (fallback when the piece does not say)
    std::string missing;           // the first path this machine does not have, for the log
    std::string field;             // the property that path is in ("" inside a nested map): the caller checks it loaded as nothing
};

// Every piece with a path `missing(path)` says is not here. A weapon of unknown type gets `fallback` (the recording's
// most-played type); armour has no type.
template <class Missing>
std::vector<KitStandIn> KitStandIns(const std::vector<KitEntry>& kit, Missing missing, WeaponType fallback) {
    std::vector<KitStandIn> out;
    for (const KitEntry& e : kit) {
        const auto gone = std::find_if(e.paths.begin(), e.paths.end(), [&](const std::string& p) { return missing(p); });
        if (gone == e.paths.end()) continue;
        KitStandIn s;
        s.place = e.place;
        s.index = e.index;
        if (e.place != KitPlace::Armour) {
            s.type = KitWeaponType(e);
            if (s.type == WeaponType::Unknown) s.type = fallback;
        }
        s.missing = *gone;
        const size_t at = size_t(gone - e.paths.begin());
        if (at < e.fields.size()) s.field = e.fields[at];
        out.push_back(s);
    }
    return out;
}

// How many entries a kit lists in one map: the caller checks the loaded map has as many before it goes by place.
inline int KitCount(const std::vector<KitEntry>& kit, KitPlace p) {
    return int(std::count_if(kit.begin(), kit.end(), [p](const KitEntry& e) { return e.place == p; }));
}

// Only a class path (".X_C") can be checked by loading it: anything else is taken as there.
inline bool KitCheckable(const std::string& path) {
    const std::string a = KitAssetName(path);
    return a.size() > 2 && a.compare(a.size() - 2, 2, "_C") == 0;
}

// The distinct paths of a kit, in first-seen order: each is checked once.
inline std::vector<std::string> KitPaths(const std::vector<KitEntry>& kit) {
    std::vector<std::string> out;
    for (const KitEntry& e : kit)
        for (const std::string& p : e.paths)
            if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    return out;
}

}  // namespace hsm::clone
