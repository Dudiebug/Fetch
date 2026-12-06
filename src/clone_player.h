// The clone in the fight: its brain (a model, or replay of a recording), its body, and how the game gets its input.
// shared/clone has the rules; docs/CLONE.md.
#pragma once
#include "clone/hsm_clone.h"
#include "clone/hsm_clone_balance.h"
#include "clone/hsm_clone_drill.h"
#include "clone/hsm_clone_kitarm.h"
#include "clone/hsm_clone_path.h"
#include "clone/hsm_clone_rules.h"
#include "clone/hsm_clone_rework.h"
#include "clone/hsm_clone_target.h"
#include "clone/hsm_clone_veto.h"
#include "clone/hsm_model.h"
#include "clone/hsm_pause_clock.h"
#include "clone_style.h"
#include "fight_watch.h"
#include "gameplay/adapter.h"
#include "gameplay/standin_rig.h"
#include "hsm_drivelean.h"
#include "hsm_input.h"
#include "hsm_owner.h"
#include "ui/clone_overlay.h"
#include "ue/engine.h"
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace fetch {

struct Config {
    bool record = false;      // write how this player fights to Clones/<name>.hsmclone
    bool pack = false;        // pack=1: each Clones/*.hsmclone packed into a .hsmpack beside it at start (hsm_clone_pack.h)
    bool compress = true;     // compress=1: the recorder packs what it writes (Packed blocks, 0.4.0 on); 0: as before
    bool reload = true;       // reload=1: the replay clone's recording is read again between its lives when it has grown (hsm_clone_reload.h)
    std::string name;         // that file's name; empty: the Steam name
    std::string clone;        // the clone to fight; empty: none, "1": the first in Clones/
    bool duel = true;         // Free Mode's own fighters leave while the clone is in
    hsm::clone::TargetRule target = hsm::clone::TargetRule::Player;   // clone_target=: whom it fights with others in (duel=0)
    hsm::clone::BrainSetting brain = hsm::clone::BrainSetting::Auto;
    int menuKey = 0xBA;       // the menu's key (a virtual-key code, ';'); 0: no menu
    int mindKey = 0xBB;       // mind_key=: shows or hides the clone-thinking overlay ('='); 0: no key
    bool strikes = true;      // Deal Complex Damage is watched for Strike events (a script VM hook)
    bool parries = true;      // StopThatBlade is watched for Parried events (likewise)
    hsm::clone::HoldWin holdWin = hsm::clone::HoldWin::Quiet;   // hold_win=0, game or 1: the game's own win in a clone duel or a session (win_guard.h)
    bool recordClones = false; // record_clones=: play against a clone (or with one in the fight) is recorded too
    bool recordOnline = true; // record_online=: play in a Steam lobby (a multiplayer fight) is recorded too
    uint8_t cloneWeapon = hsm::clone::kCloneKit;   // clone_weapon=: what the clone holds as it comes in (hsm_clone_drill.h)
    bool cutBuild = false;    // clone_build=cut: the clone's Weight cut to 0..1 as before 0.3.0; else its player's (hsm_clone_rules.h CloneBuildWeight)
    bool showMind = false;    // show_mind=: the overlay that shows the clone thinking (its brain keeps a trace of each look)
    bool mindOld = false;     // mind_style=old: 0.5.x's overlay on the left (0.6.1's, top right, by default)
    bool balanceGuard = true; // balance_guard=: no reversed step or Run while its root is far off or low (hsm_clone_balance.h)
    bool crouchFix = true;    // crouch_fix=: a Crouch Hold the recorder never saw let go is not played (hsm_clone.h UnstickCrouch)
    bool smoothMouse = true;  // smooth_mouse=: a frame shorter than a recorded sample plays its share of its mouse (hsm_clone.h MouseRest)
    bool mouseScale = true;   // mouse_scale=: a recording of several mouse sensitivities is matched at its common one (Db::MouseRel)
    int labGauntlet = 40;     // lab_gauntlet=: the rounds the arrow-key code starts (hsm_clone_gauntlet.h); 0: the code does nothing
    bool seat = false;        // clone_seat=1: the clone's own fight goes to Clones/seat/<name>.seat.hsmclone (game::SeatRecorder)
    hsm::clone::Rework rework;   // the rework's settings, each its own key (hsm_clone_rework.h ReadRework); all off: the clone as it was
    std::string blindAb;      // blind_ab=<a rework key>: each life of the clone has that part on or off, and only the log says which
    bool lookLog = false;     // look_log=1: Fetch.looks.csv gets a line for each look of the replay clone
    int notMeKey = 0;         // notme_key=: the move the clone is playing is left out from then on (hsm_clone_veto.h); 0: no key
    bool menuPause = true;    // menu_pause=: offline, the game pauses while the menu is open
    bool lifeCard = true;     // life_card=: a card with each clone life's figures, for a few seconds after it ends
    int pilotKey = 0x77;      // pilot_key=: Fetch fights in your body against the clone (F8); 0: no key
    std::string pilotNoKey;   // why pilot_key= was refused, for the menu ("F8 (notme_key's key too)"); empty: it was not
    int viewKey = 'V';        // pilot_view_key=: first person or the orbit while it fights for you; 0: no key
    int targetKey = 'C';      // pilot_target_key=: the camera on its foe or on you; 0: no key
    int freeKey = 'X';        // pilot_free_key=: free flight (F until 0.7.1-beta1, the game's SloMo key); 0: no key
    bool freeKeySet = false;  // pilot_free_key= is in Fetch.ini: a clash with the game's keys is said, not moved
    std::string pilotClone;   // pilot_clone=: the recording that plays your body; empty: your own
    uint8_t pilotView = 0;    // pilot_view=: the view at hand-over (hsm_fetch_menu.h kPilotViews: orbit, first)
    uint8_t pilotRounds = 0;  // pilot_rounds=: what it does as a round ends (hsm_pilot.h PilotRounds: off, next, menu)
    bool pilotKit = true;     // pilot_kit=: your fighter wears the recording's kit while it fights for you, Free Mode (hsm_pilot_kit.h)
    bool hireFetch = true;    // hire_fetch=: one of the Fencer's mercenaries for hire is Fetch
    bool onlineDb = true;     // online_db=: the menu's ONLINE tab (fetch.dudiebug.net)
    std::string onlineDbUrl;  // online_db_url=: another server, for testing; empty: https://fetch.dudiebug.net
};

// A life of a brain, as the life card shows it once it ends (life_card=). seq: one more for each life said.
struct LifeResult {
    uint32_t seq = 0, life = 0, moves = 0;
    float seconds = 0, dealt = 0, taken = 0, armed = 0, reach = 0;   // armed, reach: shares of the life, 0 to 1
    std::string who, how;   // the recording's name; how the life ended
    // For the lab gauntlet (hsm_clone_gauntlet.h GauntletLife): blind_ab's side (-1 none); falls at more than kSelfFallHp; times its
    // weapon left its hand; looks again on a grab, a stuck hand or a clash; mouse past the game's limit let go; shares of the life
    // with the camera locked; its looks' mean pick cost.
    int side = -1;
    uint32_t selfFalls = 0, disarms = 0, jolts = 0;
    float axisDropped = 0, locked = 0, pickCost = 0;
};

// Fetch's game time (ms): wall time less the spans the menu paused the game (menu_pause=). Game thread.
hsm::clone::PauseClock& GameClock();
uint64_t GameMs();

class ClonePlayer {
public:
    // Clone: Fetch's own fighter, spawned and taken out by it (as ever). Pilot: your fighter, played by a recording against the
    // clone (pilot_key=). Ally: a hired Fetch the game spawned, played against its enemies (hire_fetch=). The last two never
    // spawn, destroy, arm or clear the level: the fighter and its foe are given each tick (TickBody).
    enum class Role : uint8_t { Clone, Pilot, Ally };
    ClonePlayer() = default;
    explicit ClonePlayer(Role r) : role_(r) {}
    ClonePlayer(const ClonePlayer&) = delete;
    ClonePlayer& operator=(const ClonePlayer&) = delete;
    ~ClonePlayer() { if (lookLog_) std::fclose(lookLog_); }
    // On the worker thread, before any tick: reading files never costs a frame. Refuses bad files whole and says why in the log.
    void Load(const Config& cfg);
    bool ready() const { return use_ != hsm::clone::BrainUse::None; }
    bool inFight() const { return fighter_ != nullptr; }
    uint32_t beaten() const { return beaten_; }   // times the clone went down with the player still alive
    hsm::ue::UObject* fighter() const { return fighter_; }
    Role role() const { return role_; }
    // The recording's kit (a passport save that passed CheckPassportSave; empty: none, or refused), the name it plays under, and
    // the weapon type its recording has the most play with (clone::KitFallbackGroup; 0 for a model): pilot_kit's (hsm_pilot_kit.h).
    const std::vector<uint8_t>& kit() const { return kit_; }
    const std::string& playName() const { return name_; }
    uint8_t kitGroup() const { return kitGroup_; }
    const char* Tag() const { return role_ == Role::Pilot ? "pilot" : role_ == Role::Ally ? "hire" : "clone"; }   // its log lines' start
    // Pilot and Ally, per tick, game thread: play body against foe (null: none now; it lets go and waits). A new body (a respawn)
    // is a new life. Release: let go of the body, put back what was changed on it (the pilot's mouse look and lock-on), and say
    // the life's line. how: why, for that line.
    void TickBody(hsm::game::Adapter& a, hsm::ue::UObject* body, hsm::ue::UObject* foe, float dt, hsm::game::FightWatch& watch);
    void Release(hsm::game::Adapter& a, const char* how);
    const LifeResult& lastLife() const { return lastLife_; }
    // Per GameMode tick, game thread. mayFight: an offline fight level. watch: the clone's own fight's events (the clone is its
    // kMe), read before the brain looks; its sink calls Event.
    void Tick(hsm::game::Adapter& a, bool mayFight, float dt, hsm::game::FightWatch& watch);
    // An event of the clone's fight, as it happens: a model of version 4 hears it (ModelBrain::Event). Game thread.
    void Event(const hsm::clone::FightEvent& e) {
        if (modelBrain_) modelBrain_->Event(e); else if (replay_) replay_->Event(e);
        if (seat_) seat_->Note(e);
    }
    bool watching() const { return watching_; }
    // Its fight is read when a model hears events or the replay's combat_looks is on (it jolts on a grab, a stuck hand, a clash).
    // clone_seat=1 keeps them in its file too.
    bool WantsEvents() const { return (modelBrain_ && model_.hearsEvents()) || (!modelBrain_ && replay_ && replay_->rework().combatLooks) || seat_; }   // the clone's fight is being read: a hit now is its
    // The menu (game thread). Despawn takes the clone out of the fight; the next tick brings a new one (when there is a brain).
    void Despawn(hsm::game::Adapter& a);
    void SetDuel(bool on) { duel_ = on; }
    void SetCloneWeapon(uint8_t v) { cloneWeapon_ = v; }
    // The overlay (game thread): SetMind has the brain keep what each look weighed; Mind says it, false with no clone fighting.
    void SetMind(bool on);
    bool Mind(ui::MindView& v) const;
    // notme_key: the move the replay clone is playing is not one the player would make. It stops, and is never played again.
    void NotMe();
    // "Ana, model, in the fight": what the menu shows.
    std::string Describe() const;
    // reload= (hsm_clone_reload.h). file: the .hsmclone it plays; fileBytes: its size on disk as it was read, -1 when it plays no
    // .hsmclone (a .hsmpack, a model, none). between: down, or out of the fight, when a recording read again may come in.
    // Continue: this one, read again, goes on from old: its lives, the times it was beaten, blind_ab's draw.
    const std::wstring& file() const { return file_; }
    long long fileBytes() const { return fileBytes_; }
    bool between() const { return !fighter_ || spawnAt_ != 0; }
    void Continue(const ClonePlayer& old);
private:
    template <class B> void Play(hsm::game::Adapter& a, B& brain, hsm::game::FightWatch& watch, hsm::ue::UObject* me, hsm::ue::UObject* w, uint32_t now, float dt);
    void Drive(hsm::game::Adapter& a, hsm::ue::UObject* w, float dt);
    void Spawn(hsm::game::Adapter& a, hsm::ue::UObject* me, uint32_t now);
    void Duel(hsm::game::Adapter& a, hsm::ue::UObject* me, uint32_t now);
    void LetGo(hsm::game::Adapter& a, hsm::ue::UObject* w);
    void PlayKeys(hsm::game::Adapter& a, hsm::ue::UObject* w, const std::vector<uint16_t>& keys);
    void Forget();
    // The life line (LifeScore and what keep_weapon and clone_intent did), once a life, when it ends: the clone goes down, or
    // leaves the fight (the level ends, the menu takes it out). The player going down is said apart and the life goes on.
    void SayLife(const char* how);
    void ResetBrain(float yaw);
    void BeginLife(hsm::ue::UObject* lockFrom, uint32_t now);
    void Looked(uint32_t now, const float* seen);
    hsm::ue::UObject* PickFoe(hsm::game::Adapter& a, hsm::ue::UObject* me, hsm::ue::UObject* w, uint32_t now);
    hsm::clone::Clearance LookRound(hsm::game::Adapter& a, const hsm::sync::V3& at, float yaw);
    void FollowPath(hsm::game::Adapter& a, hsm::ue::UObject* w, hsm::ue::UObject* foe, const hsm::sync::V3& at, float yaw, uint32_t now, float* seen);

    Role role_ = Role::Clone;
    LifeResult lastLife_;
    bool downSaid_ = false;            // TickBody: its body's fall was said
    // Pilot: what your fighter had before hand-over, put back by Release.
    mutable std::vector<double> playClock_;   // the overlay's clock into the recording (hsm_clone_mind.h PlayClockTable)
    bool kept_ = false, keptInvert_ = false;
    double keptSens_ = 1, keptLock_ = 0;
    bool keptSensThere_ = false, keptLockThere_ = false;
    bool duel_ = true;
    hsm::clone::TargetPicker picker_;   // clone_target
    hsm::ue::UObject* foe_ = nullptr;   // whom it fights now (PickFoe); the player with clone_target=player
    int32_t foeIndex_ = -1;
    uint32_t pickAt_ = 0, pickedAt_ = 0;
    bool targetLogged_ = false;
    uint8_t cloneWeapon_ = hsm::clone::kCloneKit;
    bool cutBuild_ = false;      // clone_build=cut
    uint32_t had_ = 0;           // the weapon groups it has moves enough for, a bit each
    // The clone's weapon is given once the game's setup of its kit is over (hsm_clone_kitarm.h): arming_ until then.
    bool arming_ = false;
    uint32_t armFrom_ = 0, armLookAt_ = 0;   // when it came in; the next look at its hands
    int64_t armourAt_ = -1;      // when its armour was first seen on it, since it came in (-1: not yet)
    uint8_t kitGroup_ = 0;       // clone_weapon=kit with a kit that arms nobody: the weapon type it is given (KitFallbackGroup)
    uint32_t beaten_ = 0;        // times the player beat it
    hsm::clone::BrainUse use_ = hsm::clone::BrainUse::None;
    hsm::clone::Db db_;
    hsm::clone::Model model_;
    hsm::clone::Notes notes_[2];                       // [1]: blind_ab's other side, the part on
    std::unique_ptr<hsm::clone::Driver> sides_[2];
    hsm::clone::Driver* replay_ = nullptr;             // the side this life plays
    std::string blindKey_;                             // blind_ab's part; empty: none
    uint32_t blindSeed_ = 0, life_ = 0, cameAt_ = 0;   // lives so far; when this one came in
    int side_ = -1;                                    // this life's side of blind_ab, -1 with none
    bool wantLoose_ = false;                           // a side has clone_loose: the nearest weapon on the ground is looked for
    bool looseThere_ = false;
    uint32_t looseAt_ = 0;
    hsm::sync::V3 loose_{};
    uint32_t edgeAt_ = 0, edgeSaidAt_ = 0;             // arena_edge: when it looks round next; when it last said what is near
    int edgeSaid_ = -2;                                // what it said: -1 open, else the nearest way * 2 (+ 1 a drop)
    std::vector<hsm::clone::PathPoint> path_;          // clone_path: the game's path to the foe, when it goes round something
    uint32_t pathAt_ = 0, pathTook_ = 0, pathSaidAt_ = 0;
    int pathSaid_ = -1;                                // what it said last: -1 nothing yet, 0 straight, 1 by the path
    FILE* lookLog_ = nullptr;                          // Fetch.looks.csv
    uint32_t loggedLook_ = 0, lookedAt_ = 0;
    hsm::clone::LifeScore score_;                      // how this life is going, said when it ends
    bool lifeOpen_ = false;                            // a life is under way and its line not yet said (SayLife)
    bool youDown_ = false;                             // the player went down in this life
    // fall_log: the game's own fall inputs the moment its Fallen goes on, and the second before (WatchFall)
    struct FallSnap { uint32_t ms; float crouched, sink, pitch, step, health, tonus; uint32_t buttons; int crouch, rest; };
    std::vector<FallSnap> fallHist_;
    uint32_t fallSnapAt_ = 0, fallsSaid_ = 0, selfFalls_ = 0;   // selfFalls_: this life's falls at more than kSelfFallHp
    bool wasFallen_ = false;
    // crouch_fix in builds whose Crouch Hold toggles (hsm_clone.h StandUp): no recorded crouch key, a tap to stand
    hsm::clone::StandUp standUp_;
    hsm::clone::BalanceGuard balance_;   // balance_guard
    uint32_t balMoves_ = 0, balFeetMoves_ = 0;
    float balSinceCutMs_ = 1e6f;
    bool balanceOn_ = true;
    bool crouchFix_ = true;
    void WatchFall(hsm::game::Adapter& a, hsm::ue::UObject* w, uint32_t now, float pitch, uint32_t buttons, bool locked);
    std::unique_ptr<hsm::clone::Veto> veto_;           // the moves left out with notme_key
    std::wstring vetoPath_;                            // Clones/<name>.notme
    bool lockLogged_ = false;
    std::unique_ptr<hsm::clone::ModelBrain> modelBrain_;
    std::vector<uint8_t> kit_;   // the player's, when it passes
    std::string name_;           // the clone's, from its file
    std::wstring file_;          // Clones/<name>.hsmclone
    // clone_seat=1: one file, or with blind_ab one for each side (hsm_clone_gauntlet.h SeatStem); seat_: this life's.
    std::unique_ptr<hsm::game::SeatRecorder> seats_[2];
    hsm::game::SeatRecorder* seat_ = nullptr;
    long long fileBytes_ = -1;   // its size as it was read (reload=)
    hsm::ue::UObject* fighter_ = nullptr;
    int32_t fighterIndex_ = -1;
    hsm::game::FighterRig rig_, foeRig_;
    hsm::InputApplier input_;
    hsm::clone::AxisCarry carry_[2];   // axis_carry: turn and look past the game's limit, played on the next frames (Drive)
    bool carryOn_ = false;
    bool aimOn_ = false;               // aim_overflow (Drive): past the limit into Aim Vector_0 while it aims
    uint32_t aimFrames_ = 0; double aimMoved_ = 0;   // aim_overflow this life: frames that pushed, how far the target moved
    hsm::LeanFeed lean_;
    uint32_t seq_ = 0, spawnAt_ = 0, duelAt_ = 0;
    bool watching_ = false;
    bool lookLogged_ = false;          // this fighter's sensitivity, said once
    bool mouseLogged_ = false;   // the fighter's own mouse sensitivity was said (Drive)
    bool mind_ = false;                // SetMind
    double lookMs_ = 0, lookMaxMs_ = 0;   // what the looks since lookLogAt_ took, to say in the log
    uint32_t looks_ = 0, lookLogAt_ = 0;
    std::vector<uint8_t> keyLogged_;   // each key of the recording's (Db::keys), said once
};

}  // namespace fetch
