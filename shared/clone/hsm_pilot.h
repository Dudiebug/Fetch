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
// the brain's own presses (it plays through the same functions). passThrough: an action that stays yours (Talk: holding G
// declares the win or gives up, which ends the round; the brain never presses it, kPlayable).
inline bool PilotSwallow(bool on, bool onYourFighter, bool brainPressing, bool passThrough = false) {
    return on && onYourFighter && !brainPressing && !passThrough;
}

// Whether the brain plays this tick: your body standing and its foe (the clone) in and standing. Else it lets go of every key
// and waits.
inline bool PilotPlays(bool on, bool youAlive, bool foeIn, bool foeAlive) { return on && youAlive && foeIn && foeAlive; }

// Rounds while it fights for you (pilot_rounds=, 0.7.1): what ends a round, done the game's own way. Holding Talk (G) after a
// win (standing or down, so long as you are alive) declares it (UI_WIN, then the next-fight menu, UI_NextFIght); holding it otherwise gives up (UI_GiveUp fills in 2 s while
// held, then UI_Lose and the menu). Off: nothing. Menu: the round is ended, the menu stays for you. Next: the menu's Next Fight
// is clicked too, but only while it says Next Fight (at the end of a run it offers the reward or the tavern: that stays yours).
enum class PilotRounds : uint8_t { Off, Next, Menu };
inline constexpr const char* kPilotRounds[] = {"off", "next", "menu"};
inline constexpr const char* kPilotRoundsShown[] = {"off", "next round", "next-fight menu"};
inline constexpr uint8_t kPilotRoundsCount = 3;

// What the game shows this tick.
struct RoundSeen {
    bool won = false;            // GI_Settings' Match Won
    bool youStanding = false;    // your fighter up (not fallen, not KO)
    bool youDead = false;        // your fighter dead: the game ends the round itself
    bool winScreen = false;      // UI_WIN on screen
    bool giveUpScreen = false;   // UI_GiveUp on screen (G is being held: by you, or by this)
    bool loseScreen = false;     // UI_Lose on screen
    bool nextMenu = false;       // UI_NextFIght on screen
    bool nextIsNext = false;     // its button says Next Fight (not the reward or the tavern)
};
enum class RoundDo : uint8_t { Wait, Press, Release, ClickNext };

inline constexpr float kRoundWinWait = 2.f;    // after the win, so it is seen (and hold_win has settled) before it is declared
inline constexpr float kRoundDownWait = 10.f;  // down this long and alive: the brain cannot play on, so it gives up
inline constexpr float kRoundHoldMax = 6.f;    // Talk is let go after this even if no screen came (UI_GiveUp needs 2 s)

class PilotRoundSteps {
public:
    // A new level: a new round.
    void Reset() { *this = PilotRoundSteps{}; }
    bool holding() const { return holding_; }
    bool gaveUp() const { return gaveUp_; }
    // The round has ended under it (G held and let go, or the next-fight menu seen): the next level is the next round.
    bool over() const { return done_; }
    RoundDo Step(PilotRounds mode, const RoundSeen& s, float dt) {
        if (holding_) {
            holdFor_ += dt;
            if (s.winScreen || s.loseScreen || s.nextMenu || holdFor_ >= kRoundHoldMax) { holding_ = false; done_ = true; return RoundDo::Release; }
            return RoundDo::Wait;
        }
        if (mode == PilotRounds::Off) { sinceWon_ = downFor_ = 0; return RoundDo::Wait; }
        if (s.nextMenu) {
            done_ = true;
            if (mode == PilotRounds::Next && s.nextIsNext && !clicked_) { clicked_ = true; return RoundDo::ClickNext; }
            return RoundDo::Wait;
        }
        if (done_ || s.youDead || s.winScreen || s.giveUpScreen || s.loseScreen) { sinceWon_ = downFor_ = 0; return RoundDo::Wait; }
        if (s.won) {   // standing or down: the game's Talk only asks that you are alive
            downFor_ = 0;
            sinceWon_ += dt;
            if (sinceWon_ < kRoundWinWait) return RoundDo::Wait;
            return Hold(false);
        }
        sinceWon_ = 0;
        if (!s.won && !s.youStanding) {
            downFor_ += dt;
            if (downFor_ < kRoundDownWait) return RoundDo::Wait;
            return Hold(true);
        }
        downFor_ = 0;
        return RoundDo::Wait;
    }
private:
    RoundDo Hold(bool giveUp) { holding_ = true; gaveUp_ = giveUp; holdFor_ = 0; return RoundDo::Press; }
    bool holding_ = false, done_ = false, clicked_ = false, gaveUp_ = false;
    float sinceWon_ = 0, downFor_ = 0, holdFor_ = 0;
};

// The next-fight button's label, as UI_NextFIght's GetText_0 works it out from GI_Settings: Next Fight in free mode or game mode
// 4, else the reward or the tavern once the run's rounds are won or in game mode 3, else Next Fight.
inline bool NextFightSaysNext(bool freeMode, int gameMode, int roundsWon, int roundsToWin) {
    if (freeMode || gameMode == 4) return true;
    if (roundsWon >= roundsToWin || gameMode == 3) return false;
    return true;
}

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
