// Fetch fights for you (pilot_key=, 0.6.0): a recording plays your own fighter against the clone, and a camera watches. The
// rules: when it may start, whose input is dropped while it is on, when the brain plays, and the view keys. The game side is
// client/Fetch/src/pilot.cpp. docs/CLONE.md, "Fetch fights for you".
#pragma once
#include <cstdint>

namespace hsm::clone {

// Why it cannot start now (Ok: it can).
enum class PilotWhy : uint8_t { Ok, Online, NotFight, MenuOpen, YouDown, NoRecording };

struct PilotAsk {
    bool offline = false;     // not in a Steam lobby
    bool fightLevel = false;  // a level with fighters (not a menu level)
    bool menuOpen = false;    // the Fetch menu is open (its own row starts it once the menu has closed)
    bool youAlive = false;    // your fighter is there and standing
    bool recording = false;   // a recording to play your body is chosen and there (pilot_clone=, else your own)
};

inline PilotWhy PilotMayStart(const PilotAsk& a) {
    if (!a.offline) return PilotWhy::Online;
    if (!a.fightLevel) return PilotWhy::NotFight;
    if (a.menuOpen) return PilotWhy::MenuOpen;
    if (!a.youAlive) return PilotWhy::YouDown;
    if (!a.recording) return PilotWhy::NoRecording;
    return PilotWhy::Ok;
}

inline const char* PilotWhyText(PilotWhy w) {
    switch (w) {
        case PilotWhy::Ok: return "it can start";
        case PilotWhy::Online: return "offline only";
        case PilotWhy::NotFight: return "only in a fight level";
        case PilotWhy::MenuOpen: return "not with the menu open";
        case PilotWhy::YouDown: return "not while you are down";
        case PilotWhy::NoRecording: return "no recording to play you: record a fight first, or choose one in Plays you";
    }
    return "";
}

// Whether a call of one of your fighter's input functions is dropped: only while it is on, only on your own fighter, and never
// the brain's own presses (it plays through the same functions).
inline bool PilotSwallow(bool on, bool onYourFighter, bool brainPressing) { return on && onYourFighter && !brainPressing; }

// Whether the brain plays this tick: your body standing and its foe (the clone) in and standing. Else it lets go of every key
// and waits.
inline bool PilotPlays(bool on, bool youAlive, bool foeIn, bool foeAlive) { return on && youAlive && foeIn && foeAlive; }

// When it stops by itself: the level ends, a Steam lobby is joined.
inline bool PilotMustStop(bool on, bool offline, bool fightLevel) { return on && (!offline || !fightLevel); }

// The view while it is on. V: first person and the orbit, one for the other. F: free flight, and F again the view it came from.
// C: the orbit (and the free camera's start) on the clone, or on your fighter again.
enum class PilotView : uint8_t { Orbit, First, Free };

class PilotViews {
public:
    // At hand-over: pilot_view= (kPilotViews: 0 orbit, 1 first), on your fighter.
    void Start(uint8_t setting) { now_ = setting == 1 ? PilotView::First : PilotView::Orbit; before_ = now_; onClone_ = false; }
    PilotView now() const { return now_; }
    bool onClone() const { return onClone_; }
    // The camera of its own is on screen (not your fighter's own view).
    bool camera() const { return now_ != PilotView::First; }
    void V() {
        if (now_ == PilotView::Free) { now_ = before_ == PilotView::First ? PilotView::Orbit : PilotView::First; return; }
        now_ = now_ == PilotView::First ? PilotView::Orbit : PilotView::First;
    }
    // mayFly: the free camera has its bounds (both fighters seen). False: nothing changed.
    bool F(bool mayFly) {
        if (now_ == PilotView::Free) { now_ = before_; return true; }
        if (!mayFly) return false;
        before_ = now_;
        now_ = PilotView::Free;
        return true;
    }
    void C() { onClone_ = !onClone_; }
private:
    PilotView now_ = PilotView::Orbit, before_ = PilotView::Orbit;
    bool onClone_ = false;
};

// What your fighter's mouse sensitivity or lock-on strength is set to as it is given back (0.6.1). 0.6.0 put back what the body
// held at hand-over, but a body the game has just spawned holds 0 until Willie_BP's Apply Settings runs, and a mouse at 0 does
// not aim. The game's own setting (GI_Settings) comes first, then what the body held if it is above floor, then fallback.
enum class SettingFrom : uint8_t { Game, Kept, Default };
struct SettingBack { double value = 0; SettingFrom from = SettingFrom::Default; };
inline bool SettingUsable(double v, double floor) { return v == v && v > floor && v < 1e6; }
inline SettingBack SettingBackOf(bool gameThere, double game, bool keptThere, double kept, double floor, double fallback) {
    if (gameThere && SettingUsable(game, floor)) return {game, SettingFrom::Game};
    if (keptThere && SettingUsable(kept, floor)) return {kept, SettingFrom::Kept};
    return {fallback, SettingFrom::Default};
}
inline constexpr double kMouseFloor = 0.01;   // a sensitivity at or below it does not aim
// The mouse: GI_Settings' Mouse Sensitivity, else the body's, else 1. Lock-on: GI_Settings' Lock On Strength (0 is your
// choice: no lock-on turn), else the body's if above 0, else the game's 0.5 (UI_CameraSettings' reset).
inline SettingBack MouseBack(bool gameThere, double game, bool keptThere, double kept) {
    return SettingBackOf(gameThere, game, keptThere, kept, kMouseFloor, 1);
}
inline SettingBack LockBack(bool gameThere, double game, bool keptThere, double kept) {
    if (gameThere && game == game && game >= 0 && game < 1e6) return {game, SettingFrom::Game};
    return SettingBackOf(false, 0, keptThere, kept, 0, 0.5);
}
inline const char* SettingFromText(SettingFrom f) {
    switch (f) {
        case SettingFrom::Game: return "the game's setting";
        case SettingFrom::Kept: return "kept from your fighter";
        case SettingFrom::Default: return "the game's default, nothing to read";
    }
    return "";
}

inline const char* PilotViewName(PilotView v) {
    switch (v) {
        case PilotView::Orbit: return "orbit";
        case PilotView::First: return "first person";
        case PilotView::Free: return "free flight";
    }
    return "";
}

}  // namespace hsm::clone
