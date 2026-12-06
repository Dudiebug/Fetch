// The Fetch menu (; in game, 0.6.0): six tabs of settings, and what each key and each click does to them. A setting that is on
// or off is a toggle, a choice is a dropdown, an action is a button. The game side draws it (client/Fetch/src/ui/fetch_menu.cpp)
// and reads the keys and the mouse; everything they do is here, so the keys and the mouse do the same. docs/CLONE.md.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "hsm_clone_drill.h"

namespace hsm::clone {

enum class MenuKey : uint8_t { None, Up, Down, Left, Right, Enter, Close, NextTab, PrevTab };
enum class MenuTab : uint8_t { Fight, Vs, Hire, Record, Files, Show, Keys, Online };
constexpr int kMenuTabs = 8;   // ONLINE (online_db=1) has no rows: hsm_online_menu.h is its page
enum class MenuRow : uint8_t {
    Clone, Brain, CloneWeapon, Duel, Respawn,   // FIGHT
    Pilot, PilotClone, PilotView, PilotRounds, PilotKit,   // FETCH VS FETCH
    HireFetch,                                  // HIRE
    Record, RecordTo, Rename,                   // RECORD
    Merge, PackOld,                             // RECORDINGS
    ShowMind, LifeCard, MenuPause,              // SHOW
    KeyMenu, KeyMind, KeyNotMe, KeyPilot, KeyView, KeyTarget, KeyFree,   // KEYS
};
constexpr int kMenuRows = 26;
constexpr int kTabRowsMax = 7;    // the most rows a tab has
constexpr int kMenuLines = 10;    // the Merge page's lines at most (its list of recordings scrolls)
constexpr int kDropShown = 8;     // a dropdown's items shown at once (it scrolls round its cursor)
enum class LineKind : uint8_t { Choice, Toggle, Button };
constexpr const char* kBrainNames[3] = {"auto", "model", "replay"};   // BrainSetting order (hsm_model.h)
constexpr const char* kPilotViews[2] = {"orbit", "first"};            // pilot_view=
constexpr const char* kPilotRoundNames[3] = {"off", "next", "menu"};  // pilot_rounds= (hsm_pilot.h PilotRounds)

// Fetch's keys (0.7.1), as the KEYS tab lists them and Fetch.ini names them. Each is one key ParseMenuKey knows; 0 is none.
enum class KeySlot : uint8_t { Menu, Mind, NotMe, Pilot, View, Target, Free };
constexpr int kKeySlots = 7;
using KeySet = std::array<int, kKeySlots>;
inline const char* KeyIni(KeySlot k) {
    constexpr const char* kIni[kKeySlots] = {"menu_key", "mind_key", "notme_key", "pilot_key", "pilot_view_key", "pilot_target_key", "pilot_free_key"};
    return uint8_t(k) < kKeySlots ? kIni[uint8_t(k)] : "";
}
inline const char* KeyLabel(KeySlot k) {
    constexpr const char* kLabel[kKeySlots] = {"Menu", "Thinking overlay", "Not me", "Fight for me", "Camera view", "Camera on foe or you", "Free camera"};
    return uint8_t(k) < kKeySlots ? kLabel[uint8_t(k)] : "";
}
inline const char* KeyHelp(KeySlot k) {
    switch (k) {
        case KeySlot::Menu: return "Opens and shuts this menu (it always has a key)";
        case KeySlot::Mind: return "Shows or hides the clone thinking";
        case KeySlot::NotMe: return "The move the clone is playing is left out from then on";
        case KeySlot::Pilot: return "Fetch fights for you, and gives your fighter back";
        case KeySlot::View: return "While Fetch fights for you: first person or the orbit";
        case KeySlot::Target: return "While Fetch fights for you: the camera on its foe, or on you";
        case KeySlot::Free: return "While Fetch fights for you: the free camera (W A S D, Space, Ctrl)";
    }
    return "";
}
constexpr int kViewKeyDefault = 'V', kTargetKeyDefault = 'C', kFreeKeyDefault = 'X';
// The free camera's key when X is the game's own (its key mappings, read in game): the first of these free.
constexpr int kFreeKeyFallbacks[] = {'X', 'Z', 'J', 'L', 'O', 'I', 'U'};

// One of the game's own keys (InputSettings' action and axis mappings, as the player has them): what it does, and the key as
// Fetch names keys (GameKeyVk; 0 for one Fetch cannot use anyway, a mouse button, Space, the arrows).
struct GameKey { std::string action; int vk = 0; };
// A key's UE name (FKey::KeyName) as a key ParseMenuKey gives, or 0.
inline int GameKeyVk(const std::string& n) {
    if (n.size() == 1 && n[0] >= 'A' && n[0] <= 'Z') return n[0];
    constexpr const char* kDigits[10] = {"Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"};
    for (int i = 1; i < 10; ++i) if (n == kDigits[i]) return '0' + i;
    if (n == "Semicolon") return 0xBA;
    if (n == "Equals") return 0xBB;
    if (n.size() >= 2 && n.size() <= 3 && n[0] == 'F') {
        int f = 0;
        for (size_t i = 1; i < n.size(); ++i) { if (n[i] < '0' || n[i] > '9') return 0; f = f * 10 + (n[i] - '0'); }
        if (f >= 1 && f <= 12) return 0x70 + f - 1;
    }
    return 0;
}
inline const char* MenuKeyClash(int vk);
inline std::string MenuKeyName(int vk);
// Why `vk` cannot be slot's key (empty: it can). keys: every slot's key now; game: the game's own keys. Every slot is checked
// the same way: not a key Fetch knows, the game's pause key or one the menu and the free camera move with, another of Fetch's
// keys, or one of the game's. Only the menu cannot be left without a key.
inline std::string KeyClash(int vk, KeySlot slot, const KeySet& keys, const std::vector<GameKey>& game) {
    if (vk < 0) return "not a key Fetch knows";
    if (!vk) return slot == KeySlot::Menu ? "no key: the menu could not be opened again" : "";
    if (const char* why = MenuKeyClash(vk)) return why;
    for (int i = 0; i < kKeySlots; ++i)
        if (i != int(slot) && keys[size_t(i)] == vk) return std::string(KeyLabel(KeySlot(i))) + "'s key already";
    for (const GameKey& g : game) if (g.vk == vk) return "the game's " + g.action + " key";
    return "";
}

// What Fetch.ini holds, as the menu changes it. clone: a name in Clones/, "1" the first there, empty none. pilotClone:
// a name in Clones/, empty for the player's own recording.
struct MenuSettings {
    bool record = false;
    std::string clone;
    uint8_t brain = 0;   // kBrainNames
    bool duel = true;
    uint8_t cloneWeapon = kCloneKit;   // CloneWeaponToken
    bool pilot = false;                // Fetch fights for you now (the row turns it on and off, as pilot_key does)
    std::string pilotClone;            // pilot_clone=
    uint8_t pilotView = 0;             // pilot_view=: kPilotViews
    uint8_t pilotRounds = 0;           // pilot_rounds=: kPilotRoundNames
    bool pilotKit = true;              // pilot_kit=: your fighter wears the recording's kit while it fights for you (hsm_pilot_kit.h)
    KeySet keys{};                     // the KEYS tab: each KeySlot's key (0 none)
    int keySet = -1;                   // MenuChange::KeySet: the KeySlot just set
    bool hireFetch = true;             // hire_fetch=
    std::string hireStatus;            // shown under the HIRE rows: whether a Fetch is offered or hired now
    // The recording play goes into (Fetch.ini name=): empty for the player's Steam name, which is `mine` (empty: not known yet).
    std::string recordTo, mine;
    bool targetThere = false;          // the target's file is in Clones/ (Rename needs one)
    std::string renameTo;              // MenuChange::Rename: the new name typed
    // MenuChange::MergeMake: the recordings to merge, in the order picked, and the merged clone's name.
    std::vector<std::string> mergeFrom;
    std::string mergeName;
    bool merging = false;              // a merge runs now (shown; no second one meanwhile)
    // Pack old recordings: how many in Clones/ are not packed (made before 0.4.0), and whether they are being packed now.
    int oldRecordings = 0;
    bool packing = false;
    std::string packingAt;             // while packing: "2 of 5"
    bool showMind = false;             // show_mind=: the overlay that shows the clone thinking
    bool lifeCard = true;              // life_card=: the card after each clone life
    bool menuPause = true;             // menu_pause=: the game pauses while the menu is open (offline)
    bool online = false;               // in a Steam lobby: the clone's rows read "offline only" and do nothing (OfflineOnly)
};

// What the menu chooses from: the clones in Clones/ (.hsmmodel, .hsmclone, .hsmpack) and the recordings (.hsmclone).
struct MenuLists {
    std::vector<std::string> clones, recordings;
};

inline const char* TabName(MenuTab t) {
    switch (t) {
        case MenuTab::Fight: return "FIGHT";
        case MenuTab::Vs: return "FETCH VS FETCH";
        case MenuTab::Hire: return "HIRE";
        case MenuTab::Record: return "RECORD";
        case MenuTab::Files: return "RECORDINGS";
        case MenuTab::Show: return "SHOW";
        case MenuTab::Keys: return "KEYS";
        case MenuTab::Online: return "ONLINE";
    }
    return "";
}

inline std::vector<MenuRow> TabRows(MenuTab t) {
    using R = MenuRow;
    switch (t) {
        case MenuTab::Fight: return {R::Clone, R::Brain, R::CloneWeapon, R::Duel, R::Respawn};
        case MenuTab::Vs: return {R::Pilot, R::PilotClone, R::PilotView, R::PilotRounds, R::PilotKit};
        case MenuTab::Hire: return {R::HireFetch};
        case MenuTab::Record: return {R::Record, R::RecordTo, R::Rename};
        case MenuTab::Files: return {R::Merge, R::PackOld};
        case MenuTab::Show: return {R::ShowMind, R::LifeCard, R::MenuPause};
        case MenuTab::Keys: return {R::KeyMenu, R::KeyMind, R::KeyNotMe, R::KeyPilot, R::KeyView, R::KeyTarget, R::KeyFree};
        case MenuTab::Online: return {};
    }
    return {};
}

inline LineKind KindOf(MenuRow r) {
    switch (r) {
        case MenuRow::Clone: case MenuRow::Brain: case MenuRow::CloneWeapon: case MenuRow::PilotClone: case MenuRow::PilotView:
        case MenuRow::PilotRounds:
        case MenuRow::RecordTo: return LineKind::Choice;
        case MenuRow::Respawn: case MenuRow::Rename: case MenuRow::Merge: case MenuRow::PackOld: return LineKind::Button;
        case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
        case MenuRow::KeyTarget: case MenuRow::KeyFree: return LineKind::Button;
        default: return LineKind::Toggle;
    }
}

// A KEYS row's slot (KeyMenu is Menu, and so on in order).
inline KeySlot KeySlotOf(MenuRow r) {
    const int i = int(r) - int(MenuRow::KeyMenu);
    return KeySlot(i >= 0 && i < kKeySlots ? i : 0);
}

// The rows of what only happens offline: the clone, Fetch fighting for you, the hired Fetch, and what is shown in the fight. In
// a Steam lobby the menu still records, names and merges recordings, but these rows cannot be changed, and nothing on them
// spawns a clone or hands over a fighter.
inline bool OfflineOnly(MenuRow r) {
    switch (r) {
        case MenuRow::Record: case MenuRow::RecordTo: case MenuRow::Rename: case MenuRow::Merge: case MenuRow::PackOld:
        case MenuRow::MenuPause: return false;
        case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
        case MenuRow::KeyTarget: case MenuRow::KeyFree: return false;
        default: return true;
    }
}
constexpr const char* kOfflineOnly = "offline only";

enum class MenuChange : uint8_t {
    None, Record, Clone, Brain, CloneWeapon, Duel, Respawn, Closed, RecordTo, Rename, MergeMake, ShowMind, PackOld,
    Pilot, PilotClone, PilotView, HireFetch, LifeCard, MenuPause, PilotRounds, KeySet, PilotKit,
};

inline bool SameName(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        auto low = [](char c) { return char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); };
        if (low(a[i]) != low(b[i])) return false;
    }
    return true;
}

// The clone after `current` in [none, clones...], `step` +1 or -1, wrapping. A current one not in the list (a name since
// deleted, or "1") counts as before the first.
inline std::string NextClone(const std::string& current, const std::vector<std::string>& clones, int step) {
    const int n = int(clones.size()) + 1;   // 0: none
    int at = current.empty() ? 0 : -1;
    for (size_t i = 0; i < clones.size() && at < 0; ++i) if (SameName(clones[i], current)) at = int(i) + 1;
    if (at < 0) at = step > 0 ? 0 : 1;
    at = ((at + step) % n + n) % n;
    return at == 0 ? std::string{} : clones[size_t(at - 1)];
}

// Windows' device names: Clones/CON.hsmclone is the console, not a file, whatever the extension.
inline bool IsReservedName(const std::string& stem) {
    std::string u;
    for (char c : stem) u.push_back(char(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c));
    if (u == "CON" || u == "PRN" || u == "AUX" || u == "NUL") return true;
    return u.size() == 4 && (u.compare(0, 3, "COM") == 0 || u.compare(0, 3, "LPT") == 0) && u[3] >= '1' && u[3] <= '9';
}

enum class NameCheck : uint8_t { Ok, Empty, Reserved, Taken };
inline const char* NameCheckText(NameCheck c) {
    switch (c) {
        case NameCheck::Ok: return "";
        case NameCheck::Empty: return "Type a name first";
        case NameCheck::Reserved: return "Windows keeps that name for itself: choose another";
        case NameCheck::Taken: return "There is a recording of that name already";
    }
    return "";
}

// A name typed in the menu: only what a file name keeps (FileStem), so what is typed is what the file is called, and no longer
// than one.
class TextEntry {
public:
    bool on() const { return on_; }
    const std::string& text() const { return text_; }
    void Begin(const std::string& prefill) {
        on_ = true; text_.clear();
        for (char c : prefill) Add(c);
    }
    bool Add(char c) {
        if (!on_ || text_.size() >= kMaxName) return false;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || (c == ' ' && !text_.empty());
        if (ok) text_.push_back(c);
        return ok;
    }
    void Back() { if (on_ && !text_.empty()) text_.pop_back(); }
    void Cancel() { on_ = false; text_.clear(); }
    // Whether the text can be a recording's name: taken, the names of the recordings there (a name that makes the same file, as
    // "A B" and "A_B" do, counts). The text, its spaces at the end gone, stays for the caller to take.
    NameCheck Check(const std::vector<std::string>& taken) {
        while (!text_.empty() && text_.back() == ' ') text_.pop_back();
        if (text_.empty()) return NameCheck::Empty;
        const std::string stem = FileStem(text_);
        if (IsReservedName(stem)) return NameCheck::Reserved;
        for (const std::string& t : taken) if (SameName(FileStem(t), stem)) return NameCheck::Taken;
        return NameCheck::Ok;
    }
    void End() { on_ = false; }
private:
    bool on_ = false;
    std::string text_;
};

// A key while a name is typed: a character, or what Backspace, Enter and Esc do.
struct TypeKey {
    enum Kind : uint8_t { None, Char, Back, Enter, Esc } kind = None;
    char c = 0;
};

// Where Record to goes from `current`, step +1 or -1, through [the player's own, recordings..., New...], wrapping. A recording
// of the player's own name (mine) is their own; one not in the list (typed, not yet fought into) counts as before the first.
// Returns 0 for the player's own, i + 1 for recordings[i], -1 for New.
inline int NextRecording(const std::string& current, bool onNew, const std::vector<std::string>& recordings, const std::string& mine, int step) {
    auto own = [&](const std::string& r) { return !mine.empty() && SameName(FileStem(r), FileStem(mine)); };
    std::vector<size_t> list;
    for (size_t i = 0; i < recordings.size(); ++i) if (!own(recordings[i])) list.push_back(i);
    const int n = int(list.size()) + 2;   // own, recordings, New
    int at = -1;
    if (onNew) at = n - 1;
    else if (current.empty() || own(current)) at = 0;
    else for (size_t i = 0; i < list.size() && at < 0; ++i) if (SameName(FileStem(recordings[list[i]]), FileStem(current))) at = int(i) + 1;
    if (at < 0) at = step > 0 ? 0 : 1;
    at = ((at + step) % n + n) % n;
    if (at == n - 1) return -1;
    return at == 0 ? 0 : int(list[size_t(at - 1)]) + 1;
}


// A dropdown's item: what it says, and a hint under it (empty for none).
struct DropItem {
    std::string label, hint;
};

// A line of the menu as drawn: a row of the tab, or a line of the Merge page.
struct MenuLine {
    MenuRow row = MenuRow::Clone;   // a tab's row
    LineKind kind = LineKind::Button;
    std::string label, help, value;
    bool chosen = false;    // the keys' cursor is on it
    bool on = false;        // a toggle on; a recording picked on the Merge page
    bool enabled = true;    // false: an offline-only row in a Steam lobby
    bool armed = false;     // a button waiting for its second press
    int item = -1;          // the Merge page: the line's item (ClickMergeItem)
};

// The open dropdown: a window of kDropShown items at most round its cursor.
struct MenuDrop {
    bool open = false;
    int rowIndex = 0;       // the row it hangs under, in the tab
    int first = 0;          // the first item shown, of all of them
    int count = 0;          // all of them
    int cursor = 0, current = -1;   // the keys' cursor, and the item the setting is on now (-1: none of them)
    std::vector<DropItem> items;    // the ones shown: items[i] is item first + i
};

struct MenuPage {
    MenuTab tab = MenuTab::Fight;
    bool merge = false;     // the Merge page, in place of the tab's rows
    bool onlineTab = true;  // ONLINE is shown (online_db=1)
    std::string title;      // the Merge page's
    std::vector<MenuLine> lines;
    MenuDrop drop;
    std::string note;
};

inline const char* MenuLabel(MenuRow r) {
    switch (r) {
        case MenuRow::Clone: return "Clone to fight";
        case MenuRow::Brain: return "Clone brain";
        case MenuRow::CloneWeapon: return "Clone's weapon";
        case MenuRow::Duel: return "One on one";
        case MenuRow::Respawn: return "Bring the clone back";
        case MenuRow::Pilot: return "Fight for me";
        case MenuRow::PilotClone: return "Plays you";
        case MenuRow::PilotView: return "View at hand-over";
        case MenuRow::PilotRounds: return "Rounds";
        case MenuRow::PilotKit: return "Wear its kit";
        case MenuRow::HireFetch: return "Offer your recordings at the Fencer";
        case MenuRow::Record: return "Record my fighting";
        case MenuRow::RecordTo: return "Record to";
        case MenuRow::Rename: return "Rename this recording";
        case MenuRow::Merge: return "Merge recordings";
        case MenuRow::PackOld: return "Pack old recordings";
        case MenuRow::ShowMind: return "Show the clone thinking";
        case MenuRow::LifeCard: return "Life results";
        case MenuRow::MenuPause: return "Pause the game while this is open";
        case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
        case MenuRow::KeyTarget: case MenuRow::KeyFree: return KeyLabel(KeySlotOf(r));
    }
    return "";
}

// The line under a row's label. pilotKey: the name of pilot_key=.
// pilotNoKey: why pilot_key= was refused (PilotKeyClash), when pilotKey is empty.
inline std::string MenuHelp(MenuRow r, const MenuSettings& s, const std::string& pilotKey = "F8", const std::string& pilotNoKey = "") {
    switch (r) {
        case MenuRow::Clone: return s.mine.empty() ? "A recording in Clones/" : "A recording in Clones/. Yours is \"" + s.mine + "\"";
        case MenuRow::Brain: return "auto plays the recording; model uses a trained model";
        case MenuRow::CloneWeapon: return "Random, the same as mine, one weapon type, or its own kit";
        case MenuRow::Duel: return "The clone is your only foe in a Free Mode fight";
        case MenuRow::Respawn: return "It comes back after it falls";
        case MenuRow::Pilot:
            if (pilotKey.empty() && !pilotNoKey.empty()) return "A Fetch brain fights in your body against the clone. No key in the fight: pilot_key is " + pilotNoKey + ".";
            return pilotKey.empty() ? "A Fetch brain fights in your body against the clone"
                                    : "A Fetch brain fights in your body against the clone. " + pilotKey + " does the same in the fight.";
        case MenuRow::PilotClone: return "The recording that fights in your body";
        case MenuRow::PilotView: return "Orbit watches from outside; first person stays in your head";
        case MenuRow::PilotRounds: return "After a win, or down too long, it holds G for you: the next round starts, or the menu comes up";
        case MenuRow::PilotKit: return "Free Mode: your fighter wears the recording's armour and weapons while it fights for you, and gets yours back after";
        case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
        case MenuRow::KeyTarget: case MenuRow::KeyFree: return KeyHelp(KeySlotOf(r));
        case MenuRow::HireFetch: return "Hire muscle lists a mercenary for each recording, under its name. Off: the game's own offers.";
        case MenuRow::Record: return "Every fight you play adds to the recording below";
        case MenuRow::RecordTo: return "The recording in Clones/ that grows";
        case MenuRow::Rename: return "Opens a text box in this row";
        case MenuRow::Merge: return "Joins the recordings you pick into one";
        case MenuRow::PackOld: return "Makes them smaller; each original is kept in Clones/unpacked/";
        case MenuRow::ShowMind: return "The = key shows and hides it in the fight";
        case MenuRow::LifeCard: return "A card for a few seconds after each clone life";
        case MenuRow::MenuPause: return "Offline only. Never in a Steam lobby, where it would freeze everyone.";
    }
    return "";
}

inline bool ToggleOn(MenuRow r, const MenuSettings& s) {
    switch (r) {
        case MenuRow::Duel: return s.duel;
        case MenuRow::Pilot: return s.pilot;
        case MenuRow::HireFetch: return s.hireFetch;
        case MenuRow::Record: return s.record;
        case MenuRow::ShowMind: return s.showMind;
        case MenuRow::LifeCard: return s.lifeCard;
        case MenuRow::PilotKit: return s.pilotKit;
        case MenuRow::MenuPause: return s.menuPause;
        default: return false;
    }
}

// The player's own recording, as a choice shows it.
inline std::string OwnRecording(const MenuSettings& s) { return s.mine.empty() ? "my Steam name" : "my Steam name (" + s.mine + ")"; }

// A row's value as text (the log says it, and a closed dropdown or a button shows it).
inline std::string MenuValue(MenuRow r, const MenuSettings& s) {
    if (s.online && OfflineOnly(r)) return kOfflineOnly;
    if (KindOf(r) == LineKind::Toggle) return ToggleOn(r, s) ? "On" : "Off";
    switch (r) {
        case MenuRow::Clone: return s.clone.empty() ? "none" : s.clone == "1" ? "the first in Clones" : s.clone;
        case MenuRow::Brain: return kBrainNames[s.brain % 3];
        case MenuRow::CloneWeapon: return CloneWeaponLabel(s.cloneWeapon);
        case MenuRow::Respawn: return "Bring back";
        case MenuRow::PilotClone: return s.pilotClone.empty() ? OwnRecording(s) : s.pilotClone;
        case MenuRow::PilotView: return s.pilotView == 1 ? "first person" : "orbit";
        case MenuRow::PilotRounds: return s.pilotRounds == 1 ? "next round" : s.pilotRounds == 2 ? "next-fight menu" : "off";
        case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
        case MenuRow::KeyTarget: case MenuRow::KeyFree: {
            const int vk = s.keys[size_t(KeySlotOf(r))];
            return vk ? MenuKeyName(vk) : "none";
        }
        case MenuRow::RecordTo: return s.recordTo.empty() ? OwnRecording(s) : s.recordTo;
        case MenuRow::Rename: return s.targetThere ? "Rename" : "nothing yet";
        case MenuRow::Merge: return s.merging ? "merging..." : "Merge...";
        case MenuRow::PackOld:
            if (s.packing) return "packing " + s.packingAt + "...";
            if (s.oldRecordings <= 0) return "all packed";
            return "Pack " + std::to_string(s.oldRecordings);
        default: return "";
    }
}

// A choice row's items, and the one the setting is on now (-1: none of them, as a clone since deleted). newItem: the last item
// is New... (Record to), which types a name rather than choosing one, and Left and Right pass over it.
struct ChoiceList {
    std::vector<DropItem> items;
    std::vector<std::string> names;   // the setting each item gives (Clone, PilotClone, RecordTo)
    int current = -1;
    bool newItem = false;
};

inline ChoiceList Choices(MenuRow r, const MenuSettings& s, const MenuLists& lists) {
    ChoiceList c;
    auto own = [&](const std::string& n) { return !s.mine.empty() && SameName(FileStem(n), FileStem(s.mine)); };
    auto recordingsOf = [&](const std::vector<std::string>& from, const std::string& now) {
        c.items.push_back({OwnRecording(s), "your own recording"});
        c.names.push_back({});
        c.current = now.empty() || own(now) ? 0 : -1;
        for (const std::string& n : from) {
            if (own(n)) continue;
            if (c.current < 0 && SameName(FileStem(n), FileStem(now))) c.current = int(c.items.size());
            c.items.push_back({n, {}});
            c.names.push_back(n);
        }
    };
    switch (r) {
        case MenuRow::Clone:
            c.items.push_back({"none", "no clone"});
            c.names.push_back({});
            c.current = s.clone.empty() ? 0 : s.clone == "1" && !lists.clones.empty() ? 1 : -1;
            for (const std::string& n : lists.clones) {
                if (c.current < 0 && SameName(n, s.clone)) c.current = int(c.items.size());
                c.items.push_back({n, own(n) ? "yours" : ""});
                c.names.push_back(n);
            }
            break;
        case MenuRow::Brain:
            c.items = {{"auto", "plays the recording"}, {"model", "a trained model, if there is one"}, {"replay", "the recording, never a model"}};
            c.current = s.brain % 3;
            break;
        case MenuRow::CloneWeapon:
            for (uint8_t i = 0; i < kCloneWeaponChoices; ++i) c.items.push_back({CloneWeaponLabel(i), {}});
            c.current = s.cloneWeapon < kCloneWeaponChoices ? s.cloneWeapon : -1;
            break;
        case MenuRow::PilotClone: recordingsOf(lists.clones, s.pilotClone); break;
        case MenuRow::PilotView:
            c.items = {{"orbit", "watch from outside"}, {"first person", "stay in your head"}};
            c.current = s.pilotView == 1 ? 1 : 0;
            break;
        case MenuRow::PilotRounds:
            c.items = {{"off", "you end each round (hold G)"}, {"next round", "the next round starts by itself"},
                       {"next-fight menu", "the menu comes up for you to pick"}};
            c.current = s.pilotRounds < 3 ? s.pilotRounds : 0;
            break;
        case MenuRow::RecordTo:
            recordingsOf(lists.recordings, s.recordTo);
            if (c.current < 0 && !s.recordTo.empty()) {   // typed, not fought into yet: it is still the one play goes into
                c.current = int(c.items.size());
                c.items.push_back({s.recordTo, "new: made by its first fight"});
                c.names.push_back(s.recordTo);
            }
            c.items.push_back({"New...", "type a name"});
            c.names.push_back({});
            c.newItem = true;
            break;
        default: break;
    }
    return c;
}

class Menu {
public:
    bool open() const { return open_; }
    void Open() { open_ = true; }
    void Close() { open_ = false; entry_.Cancel(); note_.clear(); merge_ = false; drop_ = false; armed_ = mergeArmed_ = false; capture_ = -1; }
    MenuTab tab() const { return tab_; }
    MenuRow row() const { const std::vector<MenuRow> r = Rows(); return r.empty() ? MenuRow::Clone : r[size_t(row_)]; }
    // ONLINE is shown only with online_db=1: without it, Tab passes over it and a click on it does nothing.
    bool onlineTab() const { return onlineTab_; }
    void SetOnlineTab(bool on) { onlineTab_ = on; if (!on && tab_ == MenuTab::Online) GoTab(MenuTab::Fight); }
    int rowIndex() const { return row_; }
    bool dropOpen() const { return drop_; }
    // The Merge page: the recordings in Clones/, then the merged clone's name, Make and Back. Enter or a click picks a recording
    // or takes it out again; the order they are picked in is the order they are merged in, and the first with a look gives the
    // clone its look. Esc goes back to the tab.
    bool onMerge() const { return merge_; }
    const std::vector<std::string>& picks() const { return picks_; }
    const std::string& mergeName() const { return mergeName_; }
    bool typing() const { return entry_.on(); }
    // The KEYS tab waits for a key for one of Fetch's keys (Enter on its row): the game side hands it the next key pressed.
    bool capturing() const { return capture_ >= 0; }
    // The key pressed while capturing: Esc (0x1B) leaves it as it was, Backspace (0x08) sets none; any other is checked with
    // KeyClash and, if it can be used, set (MenuChange::KeySet, s.keySet the slot). A clash says why in the note and keeps the old.
    MenuChange Captured(int vk, MenuSettings& s, const std::vector<GameKey>& game) {
        if (!open_ || capture_ < 0) return MenuChange::None;
        const KeySlot slot = KeySlot(capture_);
        capture_ = -1;
        note_.clear();
        if (vk == 0x1B) return MenuChange::None;
        if (vk == 0x08) vk = 0;
        if (vk == s.keys[size_t(slot)]) return MenuChange::None;
        if (const std::string why = KeyClash(vk, slot, s.keys, game); !why.empty()) {
            note_ = std::string(KeyLabel(slot)) + ": " + (vk > 0 ? MenuKeyName(vk) + " is " : std::string()) + why;
            return MenuChange::None;
        }
        s.keys[size_t(slot)] = vk;
        s.keySet = int(slot);
        return MenuChange::KeySet;
    }
    const std::string& typed() const { return entry_.text(); }
    // Why the last thing asked could not be done; cleared by the next key or click. Say: the game side's own (Fight for me could
    // not start, say).
    const std::string& note() const { return note_; }
    void Say(std::string note) { note_ = std::move(note); }
    // The name play goes into: the one chosen, else the player's own.
    static std::string Target(const MenuSettings& s) { return s.recordTo.empty() ? s.mine : s.recordTo; }
    // The row's value as shown: what is being typed, on the row it is typed for; a button's second press.
    std::string Value(MenuRow r, const MenuSettings& s) const {
        if (entry_.on() && !merge_ && r == row()) return entry_.text() + "_";
        if (capture_ >= 0 && r == row()) return "press a key";
        if (r == MenuRow::PackOld && armed_ && !s.packing) return "Press again to pack";
        return MenuValue(r, s);
    }

    // A key while a name is typed. Enter keeps the name: on Record to, it is the recording play goes into (MenuChange::RecordTo;
    // a recording there already is fine); on Rename, the target's new name (MenuChange::Rename, s.renameTo; not one there). Esc
    // leaves things as they were. On the Merge page, Enter keeps the merged clone's name (not one there).
    MenuChange Type(TypeKey k, MenuSettings& s, const MenuLists& lists) {
        if (!open_ || !entry_.on() || k.kind == TypeKey::None) return MenuChange::None;
        note_.clear();
        const std::vector<std::string>& recordings = lists.recordings;
        switch (k.kind) {
            case TypeKey::Char: entry_.Add(k.c); return MenuChange::None;
            case TypeKey::Back: entry_.Back(); return MenuChange::None;
            case TypeKey::Esc: entry_.Cancel(); return MenuChange::None;
            case TypeKey::Enter: {
                if (merge_) {
                    const NameCheck c = entry_.Check(recordings);
                    if (c != NameCheck::Ok) { note_ = NameCheckText(c); return MenuChange::None; }
                    mergeName_ = entry_.text();
                    entry_.End();
                    mcur_ = int(recordings.size()) + 1;   // on to Make
                    return MenuChange::None;
                }
                const bool rename = row() == MenuRow::Rename;
                std::vector<std::string> taken;   // a rename may change its own name's case
                if (rename) for (const std::string& r : recordings) if (!SameName(FileStem(r), FileStem(Target(s)))) taken.push_back(r);
                const NameCheck c = entry_.Check(taken);
                if (c != NameCheck::Ok) { note_ = NameCheckText(c); return MenuChange::None; }
                if (rename && entry_.text() == Target(s)) { entry_.Cancel(); return MenuChange::None; }   // no change
                const std::string name = entry_.text();
                entry_.End();
                if (rename) { s.renameTo = name; return MenuChange::Rename; }
                s.recordTo = name;
                return MenuChange::RecordTo;
            }
            default: return MenuChange::None;
        }
    }

    // A key while open (not while a name is typed). Tab and Shift+Tab change tab; up and down choose a row and wrap; a toggle flips
    // on left, right or Enter; a choice steps on left and right, and Enter opens its dropdown (up and down there, Enter takes one,
    // Esc shuts it); a button runs on Enter. Esc closes the menu.
    MenuChange Key(MenuKey k, MenuSettings& s, const MenuLists& lists) {
        if (capture_ >= 0 && k != MenuKey::None) { capture_ = -1; note_.clear(); return MenuChange::None; }   // as a click: leaves it
        if (!open_ || k == MenuKey::None || entry_.on()) return MenuChange::None;
        note_.clear();
        const bool wasArmed = armed_, wasMergeArmed = mergeArmed_;
        armed_ = mergeArmed_ = false;
        if (k == MenuKey::NextTab || k == MenuKey::PrevTab) {
            MenuTab t = MenuTab((int(tab_) + (k == MenuKey::NextTab ? 1 : kMenuTabs - 1)) % kMenuTabs);
            if (t == MenuTab::Online && !onlineTab_) t = MenuTab((int(t) + (k == MenuKey::NextTab ? 1 : kMenuTabs - 1)) % kMenuTabs);
            GoTab(t);
            return MenuChange::None;
        }
        if (merge_) return MergeKey(k, s, lists.recordings, wasMergeArmed);
        if (drop_) return DropKey(k, s, lists);
        const int n = int(Rows().size());
        if (n == 0) {   // ONLINE: its own page takes the keys (hsm_online_menu.h); only Esc is the menu's
            if (k == MenuKey::Close) { Close(); return MenuChange::Closed; }
            return MenuChange::None;
        }
        switch (k) {
            case MenuKey::Close: Close(); return MenuChange::Closed;
            case MenuKey::Up: row_ = (row_ + n - 1) % n; return MenuChange::None;
            case MenuKey::Down: row_ = (row_ + 1) % n; return MenuChange::None;
            default: return Act(k, s, lists, wasArmed);
        }
    }

    // The mouse: what a click does is what the keys do. A click shuts a dropdown, or a name being typed, unless it is on them.
    MenuChange ClickTab(MenuTab t) {
        if (!open_ || (t == MenuTab::Online && !onlineTab_) || int(t) >= kMenuTabs) return MenuChange::None;
        note_.clear(); armed_ = mergeArmed_ = false;
        GoTab(t);
        return MenuChange::None;
    }
    // A row of the tab (its index in the tab): it is chosen, and the click does what Enter does on it. While a dropdown is open
    // or a name is typed, a click on a row only shuts it (as Esc does).
    MenuChange ClickRow(int i, MenuSettings& s, const MenuLists& lists) {
        if (!open_ || merge_ || i < 0 || i >= int(Rows().size())) return MenuChange::None;
        note_.clear();
        const bool wasArmed = armed_ && i == row_;
        armed_ = mergeArmed_ = false;
        if (entry_.on() || drop_ || capture_ >= 0) { entry_.Cancel(); drop_ = false; capture_ = -1; return MenuChange::None; }
        row_ = i;
        return Act(MenuKey::Enter, s, lists, wasArmed);
    }
    // An item of the open dropdown (of all of them, not of those shown).
    MenuChange ClickItem(int item, MenuSettings& s, const MenuLists& lists) {
        if (!open_ || !drop_) return MenuChange::None;
        note_.clear(); armed_ = mergeArmed_ = false;
        return Pick(item, s, lists);
    }
    // A line of the Merge page (MenuLine::item).
    MenuChange ClickMergeItem(int item, MenuSettings& s, const MenuLists& lists) {
        if (!open_ || !merge_ || item < 0 || item > int(lists.recordings.size()) + 2) return MenuChange::None;
        note_.clear();
        const bool wasMergeArmed = mergeArmed_ && item == mcur_;
        armed_ = mergeArmed_ = false;
        entry_.Cancel();
        mcur_ = item;
        return MergeKey(MenuKey::Enter, s, lists.recordings, wasMergeArmed);
    }
    MenuChange ClickClose() {
        if (!open_) return MenuChange::None;
        Close();
        return MenuChange::Closed;
    }
    // A click on none of it: a dropdown shuts, a name typed is left, a second press waits no longer.
    void ClickAway() {
        if (!open_) return;
        note_.clear(); armed_ = mergeArmed_ = false;
        drop_ = false;
        entry_.Cancel();
        capture_ = -1;
    }

    // What to draw: the tab's rows, or the Merge page's lines (a window of the recordings round the cursor, then Name, Make and
    // Back), and the open dropdown.
    MenuPage Page(const MenuSettings& s, const MenuLists& lists, const std::string& pilotKey = "F8", const std::string& pilotNoKey = "") const;

private:
    std::vector<MenuRow> Rows() const { return TabRows(tab_); }
    void GoTab(MenuTab t) {
        if (t != tab_) row_ = 0;
        tab_ = t;
        drop_ = false; merge_ = false;
        entry_.Cancel();
        if (capture_ >= 0) note_.clear();
        capture_ = -1;
    }
    // Left, right or Enter on the row the cursor is on.
    MenuChange Act(MenuKey k, MenuSettings& s, const MenuLists& lists, bool wasArmed) {
        const MenuRow r = row();
        if (k != MenuKey::Left && k != MenuKey::Right && k != MenuKey::Enter) return MenuChange::None;
        if (s.online && OfflineOnly(r)) { note_ = std::string(MenuLabel(r)) + ": offline only"; return MenuChange::None; }
        switch (KindOf(r)) {
            case LineKind::Toggle: return Flip(r, s);
            case LineKind::Choice: {
                const ChoiceList c = Choices(r, s, lists);
                if (k == MenuKey::Enter) {
                    drop_ = true;
                    dcur_ = std::max(c.current, 0);
                    return MenuChange::None;
                }
                const int n = int(c.items.size()) - (c.newItem ? 1 : 0);   // left and right pass New... by
                if (n <= 0) return MenuChange::None;
                const int step = k == MenuKey::Left ? -1 : 1;
                // One not in the list (a clone since deleted) counts as between the first item and the second.
                const int at = c.current < 0 ? (step > 0 ? std::min(1, n - 1) : 0) : ((c.current + step) % n + n) % n;
                return Pick(at, s, lists, false);
            }
            case LineKind::Button: break;
        }
        if (k != MenuKey::Enter) return MenuChange::None;
        switch (r) {
            case MenuRow::Respawn: return MenuChange::Respawn;
            case MenuRow::KeyMenu: case MenuRow::KeyMind: case MenuRow::KeyNotMe: case MenuRow::KeyPilot: case MenuRow::KeyView:
            case MenuRow::KeyTarget: case MenuRow::KeyFree:
                capture_ = int(KeySlotOf(r));
                note_ = std::string(KeyLabel(KeySlotOf(r))) + ": press its new key. Esc: as it was. Backspace: no key";
                return MenuChange::None;
            case MenuRow::Rename:
                if (!s.targetThere) { note_ = "Nothing to rename yet: a recording is made by its first fight"; return MenuChange::None; }
                entry_.Begin(Target(s));
                return MenuChange::None;
            case MenuRow::Merge:
                if (s.merging) { note_ = "Merge: one is being made now"; return MenuChange::None; }
                if (lists.recordings.size() < 2) { note_ = "Merge: there are fewer than two recordings in Clones"; return MenuChange::None; }
                merge_ = true; mcur_ = 0;
                // What was picked before stays picked while it is there.
                picks_.erase(std::remove_if(picks_.begin(), picks_.end(), [&](const std::string& p) {
                                 return std::none_of(lists.recordings.begin(), lists.recordings.end(), [&](const std::string& x) { return SameName(x, p); });
                             }), picks_.end());
                return MenuChange::None;
            // The first press asks, the second packs them; anything else between asks again.
            case MenuRow::PackOld:
                if (s.packing) return MenuChange::None;
                if (s.oldRecordings <= 0) { note_ = "Pack: every recording in Clones is packed already"; return MenuChange::None; }
                if (s.merging) { note_ = "Pack: not while a merge runs"; return MenuChange::None; }
                if (!wasArmed) { armed_ = true; return MenuChange::None; }
                return MenuChange::PackOld;
            default: return MenuChange::None;
        }
    }
    MenuChange Flip(MenuRow r, MenuSettings& s) {
        switch (r) {
            case MenuRow::Duel: s.duel = !s.duel; return MenuChange::Duel;
            case MenuRow::Pilot: s.pilot = !s.pilot; return MenuChange::Pilot;
            case MenuRow::HireFetch: s.hireFetch = !s.hireFetch; return MenuChange::HireFetch;
            case MenuRow::Record: s.record = !s.record; return MenuChange::Record;
            case MenuRow::ShowMind: s.showMind = !s.showMind; return MenuChange::ShowMind;
            case MenuRow::LifeCard: s.lifeCard = !s.lifeCard; return MenuChange::LifeCard;
            case MenuRow::PilotKit: s.pilotKit = !s.pilotKit; return MenuChange::PilotKit;
            case MenuRow::MenuPause: s.menuPause = !s.menuPause; return MenuChange::MenuPause;
            default: return MenuChange::None;
        }
    }
    MenuChange DropKey(MenuKey k, MenuSettings& s, const MenuLists& lists) {
        const int n = int(Choices(row(), s, lists).items.size());
        if (n <= 0) { drop_ = false; return MenuChange::None; }
        dcur_ = std::clamp(dcur_, 0, n - 1);
        switch (k) {
            case MenuKey::Close: drop_ = false; return MenuChange::None;
            case MenuKey::Up: dcur_ = (dcur_ + n - 1) % n; return MenuChange::None;
            case MenuKey::Down: dcur_ = (dcur_ + 1) % n; return MenuChange::None;
            case MenuKey::Enter: return Pick(dcur_, s, lists);
            default: return MenuChange::None;
        }
    }
    // Item `at` of the row's choice. shut: the dropdown shuts (Left and Right never opened one).
    MenuChange Pick(int at, MenuSettings& s, const MenuLists& lists, bool shut = true) {
        const MenuRow r = row();
        const ChoiceList c = Choices(r, s, lists);
        if (shut) drop_ = false;
        if (at < 0 || at >= int(c.items.size())) return MenuChange::None;
        if (s.online && OfflineOnly(r)) { note_ = std::string(MenuLabel(r)) + ": offline only"; return MenuChange::None; }
        if (c.newItem && at == int(c.items.size()) - 1) { entry_.Begin(""); return MenuChange::None; }   // New...: type a name
        if (at == c.current) return MenuChange::None;
        const std::string name = at < int(c.names.size()) ? c.names[size_t(at)] : std::string{};
        switch (r) {
            case MenuRow::Clone: s.clone = name; return MenuChange::Clone;
            case MenuRow::Brain: s.brain = uint8_t(at); return MenuChange::Brain;
            case MenuRow::CloneWeapon: s.cloneWeapon = uint8_t(at); return MenuChange::CloneWeapon;
            case MenuRow::PilotClone: s.pilotClone = name; return MenuChange::PilotClone;
            case MenuRow::PilotView: s.pilotView = uint8_t(at); return MenuChange::PilotView;
            case MenuRow::PilotRounds: s.pilotRounds = uint8_t(at); return MenuChange::PilotRounds;
            case MenuRow::RecordTo: s.recordTo = name; return MenuChange::RecordTo;
            default: return MenuChange::None;
        }
    }
    MenuChange MergeKey(MenuKey k, MenuSettings& s, const std::vector<std::string>& recordings, bool wasMergeArmed) {
        const int n = int(recordings.size()), items = n + 3;   // recordings, Name, Make, Back
        if (k == MenuKey::Close) { merge_ = false; return MenuChange::None; }
        if (k == MenuKey::Up) { mcur_ = (mcur_ + items - 1) % items; return MenuChange::None; }
        if (k == MenuKey::Down) { mcur_ = (mcur_ + 1) % items; return MenuChange::None; }
        mcur_ = std::min(mcur_, items - 1);
        if (mcur_ < n) {   // Enter, left or right: picked, or not
            const std::string& r = recordings[size_t(mcur_)];
            const auto at = std::find_if(picks_.begin(), picks_.end(), [&](const std::string& p) { return SameName(p, r); });
            if (at != picks_.end()) picks_.erase(at);
            else picks_.push_back(r);
            return MenuChange::None;
        }
        if (k != MenuKey::Enter) return MenuChange::None;
        if (mcur_ == n) { entry_.Begin(mergeName_); return MenuChange::None; }
        if (mcur_ == n + 2) { merge_ = false; return MenuChange::None; }
        // Make: the first press asks, the second merges.
        if (s.merging) { note_ = "Merge: one is being made now"; return MenuChange::None; }
        if (picks_.size() < 2) { note_ = "Merge: pick two recordings or more"; return MenuChange::None; }
        if (mergeName_.empty()) { note_ = "Merge: type the new clone's name first"; mcur_ = n; return MenuChange::None; }
        TextEntry check;   // the name is checked again: a recording of that name may have come since
        check.Begin(mergeName_);
        if (const NameCheck c = check.Check(recordings); c != NameCheck::Ok) { note_ = NameCheckText(c); mcur_ = n; return MenuChange::None; }
        if (!wasMergeArmed) { mergeArmed_ = true; return MenuChange::None; }
        s.mergeFrom = picks_;
        s.mergeName = mergeName_;
        picks_.clear(); mergeName_.clear();
        merge_ = false;
        return MenuChange::MergeMake;
    }
    bool open_ = false;
    int capture_ = -1;                 // capturing(): the KeySlot waiting for its key
    MenuTab tab_ = MenuTab::Fight;
    int row_ = 0;           // in the tab
    bool drop_ = false;     // the row's dropdown is open
    int dcur_ = 0;          // its cursor
    bool armed_ = false;    // Pack old recordings waits for its second press
    TextEntry entry_;
    std::string note_;
    bool merge_ = false;    // on the Merge page
    int mcur_ = 0;          // its cursor: a recording, then Name, Make, Back
    bool mergeArmed_ = false;   // Make it waits for its second press
    std::vector<std::string> picks_;
    std::string mergeName_;
    bool onlineTab_ = true;
};

inline MenuPage Menu::Page(const MenuSettings& s, const MenuLists& lists, const std::string& pilotKey, const std::string& pilotNoKey) const {
    MenuPage p;
    p.tab = tab_;
    p.onlineTab = onlineTab_;
    p.note = note_;
    if (!merge_) {
        const std::vector<MenuRow> rows = Rows();
        for (int i = 0; i < int(rows.size()); ++i) {
            const MenuRow r = rows[size_t(i)];
            MenuLine l;
            l.row = r; l.kind = KindOf(r);
            l.label = MenuLabel(r); l.help = MenuHelp(r, s, pilotKey, pilotNoKey); l.value = Value(r, s);
            l.chosen = i == row_;
            l.enabled = !(s.online && OfflineOnly(r));
            l.on = l.enabled && KindOf(r) == LineKind::Toggle && ToggleOn(r, s);
            l.armed = r == MenuRow::PackOld && armed_ && !s.packing;
            p.lines.push_back(std::move(l));
        }
        if (drop_) {
            const ChoiceList c = Choices(row(), s, lists);
            MenuDrop& d = p.drop;
            d.open = true;
            d.rowIndex = row_;
            d.count = int(c.items.size());
            d.cursor = std::clamp(dcur_, 0, std::max(d.count - 1, 0));
            d.current = c.current;
            const int shown = std::min(d.count, kDropShown);
            d.first = std::clamp(d.cursor - shown / 2, 0, d.count - shown);
            for (int i = d.first; i < d.first + shown; ++i) d.items.push_back(c.items[size_t(i)]);
        }
        return p;
    }
    p.merge = true;
    const std::vector<std::string>& recordings = lists.recordings;
    const int n = int(recordings.size()), shown = std::min(n, kMenuLines - 3);
    const int cur = std::min(mcur_, n + 2);
    p.title = "Merge: pick recordings in the order to merge them (" + std::to_string(picks_.size()) + " picked)";
    const int first = cur < n ? std::clamp(cur - shown / 2, 0, n - shown) : n - shown;   // the window keeps the cursor in it
    for (int i = first; i < first + shown; ++i) {
        const std::string& r = recordings[size_t(i)];
        size_t at = 0;
        while (at < picks_.size() && !SameName(picks_[at], r)) ++at;
        MenuLine l;
        l.on = at < picks_.size();
        l.label = (l.on ? "[" + std::to_string(at + 1) + "] " : "[  ] ") + r;
        if (i == first && first > 0) l.value = std::to_string(first) + " more above";
        if (i == first + shown - 1 && first + shown < n) l.value = std::to_string(n - first - shown) + " more below";
        l.chosen = i == cur; l.item = i;
        p.lines.push_back(std::move(l));
    }
    MenuLine name;
    name.label = "Name of the new clone";
    name.value = entry_.on() ? entry_.text() + "_" : mergeName_.empty() ? "type one" : mergeName_;
    name.chosen = cur == n; name.item = n;
    p.lines.push_back(std::move(name));
    MenuLine make;
    make.label = "Make it";
    make.value = s.merging ? "one is being made" : picks_.size() < 2 ? "pick two or more" : mergeName_.empty() ? "name it first"
               : mergeArmed_ ? "Press again to merge" : "merge " + std::to_string(picks_.size());
    make.chosen = cur == n + 1; make.item = n + 1; make.armed = mergeArmed_;
    p.lines.push_back(std::move(make));
    MenuLine back;
    back.label = "Back";
    back.chosen = cur == n + 2; back.item = n + 2;
    p.lines.push_back(std::move(back));
    return p;
}

// Fetch.ini menu_key= as a Windows virtual-key code: a letter, a digit 1-9, F1 to F12 or ';', any case, spaces round it
// ignored. 0: no menu ("0", "off" or empty). -1: not a key (the caller says so and keeps the default).
// ';' by default: P is the game's own pause key, so it paused the game and the menu would not open over the pause menu.
constexpr int kMenuKeyDefault = 0xBA;   // ';' (VK_OEM_1)
constexpr int kMindKeyDefault = 0xBB;   // '=' (VK_OEM_PLUS): shows or hides the clone-thinking overlay
inline int ParseMenuKey(const std::string& value) {
    std::string s;
    for (char c : value) if (c != ' ' && c != '\t' && c != '\r' && c != '\n') s.push_back(char(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c));
    if (s.empty() || s == "0" || s == "OFF") return 0;
    if (s.size() == 1 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= '1' && s[0] <= '9'))) return s[0];
    if (s == ";") return 0xBA;                                   // VK_OEM_1 (US layout)
    if (s == "=") return 0xBB;                                   // VK_OEM_PLUS, the = and + key
    if (s[0] == 'F' && (s.size() == 2 || s.size() == 3)) {
        int n = 0;
        for (size_t i = 1; i < s.size(); ++i) { if (s[i] < '0' || s[i] > '9') return -1; n = n * 10 + (s[i] - '0'); }
        if (n >= 1 && n <= 12) return 0x70 + n - 1;               // VK_F1..VK_F12
    }
    return -1;
}

// Why a key Fetch knows cannot open the menu, or null when it can: the game's pause key, or one the open menu moves with.
inline const char* MenuKeyClash(int vk) {
    if (vk == 'P') return "the game's pause key";
    if (vk == 'W' || vk == 'S' || vk == 'A' || vk == 'D') return "a key the menu moves with";
    return nullptr;
}

// Why pilot_key= cannot be used (0.6.1: the log and the menu name it), or null when it can. vk: ParseMenuKey's, -1 not a key;
// the others: the keys already taken, 0 for none. The older keys keep theirs.
inline const char* PilotKeyClash(int vk, int menuKey, int mindKey, int notMeKey) {
    if (vk < 0) return "not a key Fetch knows";
    if (!vk) return nullptr;
    if (const char* why = MenuKeyClash(vk)) return why;
    if (vk == menuKey) return "the menu's key too (menu_key=)";
    if (vk == mindKey) return "the overlay's key too (mind_key=)";
    if (vk == notMeKey) return "notme_key's key too";
    return nullptr;
}

// Why a key is one of HSMMod's own (its defaults: chat on Enter, T, Y or U, class bite H, build card K, voice V, and G, B, Tab and
// the arrows), or null. In its lobbies HSMMod leaves its keys alone while the Fetch menu has the keyboard, but a menu or overlay key
// of these would also do HSMMod's thing whenever the menu is shut. Said in the log when a lobby is joined.
inline const char* HsmModKeyClash(int vk) {
    if (vk == 0x0D || vk == 'T' || vk == 'Y' || vk == 'U') return "a key HSMMod's chat may open on";
    if (vk == 'B') return "HSMMod's class bite key";
    if (vk == 'K') return "HSMMod's build card key";
    if (vk == 'V') return "HSMMod's voice key";
    if (vk == 'G' || vk == 'H' || vk == 0x09 || (vk >= 0x25 && vk <= 0x28)) return "one of HSMMod's keys";
    return nullptr;
}

// A key ParseMenuKey gives, as the menu and the log name it.
inline std::string MenuKeyName(int vk) {
    if (vk == 0xBA) return ";";
    if (vk == 0xBB) return "=";
    if (vk >= 0x70 && vk <= 0x7B) return "F" + std::to_string(vk - 0x70 + 1);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '1' && vk <= '9')) return std::string(1, char(vk));
    return "?";
}

// "12:05", or "1:02:05" past an hour.
inline std::string Clock(double seconds) {
    const long long t = seconds > 0 ? (long long)(seconds) : 0;
    char b[32];
    if (t >= 3600) std::snprintf(b, sizeof b, "%lld:%02lld:%02lld", t / 3600, t / 60 % 60, t % 60);
    else std::snprintf(b, sizeof b, "%lld:%02lld", t / 60, t % 60);
    return b;
}

}  // namespace hsm::clone
