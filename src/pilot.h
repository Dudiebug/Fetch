// Fetch fights for you (pilot_key=, 0.6.0): a recording plays your own fighter against the clone while a camera of its own
// watches, until the key gives your fighter back. shared/clone/hsm_pilot.h has the rules; docs/CLONE.md, "Fetch fights for you".
// Game thread, but for the recording read on a worker thread of its own.
#pragma once
#include "clone/hsm_hire.h"
#include "clone/hsm_pilot.h"
#include "clone/hsm_pilot_kit.h"
#include "clone_player.h"
#include "fight_watch.h"
#include "gameplay/adapter.h"
#include "match/hsm_freecam.h"
#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace fetch {

// The keys the camera reads while it is on: pilot_view_key, pilot_target_key and pilot_free_key (V, C, X) pressed this tick;
// W/S, D/A and Space/Ctrl held, and Shift.
struct PilotKeys {
    bool v = false, c = false, f = false;
    hsm::freecam::FreeInput fly;
    bool fast = false;
};

class Pilot {
public:
    Pilot();
    ~Pilot();
    bool on() const { return on_; }
    // Your input on your fighter is dropped (its hooks swallow it): the recorder keeps nothing meanwhile.
    bool holds() const { return on_; }
    // Start: the recording is read (pilot_clone=, else `own`), and plays your fighter once it is in. False, with why, when it
    // cannot start now (hsm_pilot.h PilotMayStart).
    // lab: the lab gauntlet's (hsm_clone_gauntlet.h): blind_ab= is kept (else the pilot plays without it), clone_seat is on, and
    // its lives go on from the round before's (ClonePlayer::Continue), so blind_ab's sides take turns across the rounds.
    bool Start(hsm::game::Adapter& a, const Config& cfg, const std::string& own, const hsm::clone::PilotAsk& ask, hsm::clone::PilotWhy& why,
               bool lab = false);
    // Your fighter back, its view and settings as they were, and its own kit (pilot_kit). how: why, for the log. kitStays: the
    // round is over and a new fighter comes next (the lab gauntlet's), so the kit is not taken off this one; GiveKitBack does that
    // if no next round comes.
    void Stop(hsm::game::Adapter& a, const char* how, bool kitStays = false);
    void GiveKitBack(hsm::game::Adapter& a) {
        KitStep(a, a.PlayerWillie(0), false);
        kitReady_.clear(); kitReadyFor_.clear();   // the gauntlet is over: the next run makes its own stand-ins
    }
    // pilot_kit=, changed from the menu: a fighter it plays now is dressed or given its kit back on the next tick.
    void SetKit(bool on) { kitOn_ = on; }
    // Per tick. me: your fighter; clone: the clone's fighter (null: none in). keys: the camera's, read by the caller only while
    // no menu is open.
    // gameMode: the live level's (pilot_rounds= reads its Match Won).
    void Tick(hsm::game::Adapter& a, hsm::ue::UObject* gameMode, hsm::ue::UObject* me, hsm::ue::UObject* clone, bool offline, bool fightLevel,
              const PilotKeys& keys, float dt);
    // The brain in your body, for the clone-thinking overlay while the camera is on your fighter (null: none).
    const ClonePlayer* brain() const { return on_ && player_ && player_->ready() && !views_.onClone() ? player_.get() : nullptr; }
    void SetMind(bool on) { mind_ = on; if (player_) player_->SetMind(on); }
    const LifeResult* lastLife() const { return player_ ? &player_->lastLife() : nullptr; }
    std::string Describe() const;
    // pilot_rounds= (hsm_pilot.h PilotRounds), changed from the menu while it is on.
    void SetRounds(uint8_t mode) { rounds_ = hsm::clone::PilotRounds(mode < hsm::clone::kPilotRoundsCount ? mode : 0); }
    uint8_t rounds() const { return uint8_t(rounds_); }
    // This round: the game said it was won (Match Won) and it was not given up; the next-fight menu offers no next fight (the
    // reward or the tavern: the game has ended the run), as of the last look at the game's screens.
    bool roundWon() const { return wonSeen_ && !steps_.gaveUp(); }
    bool runOver() const { return runOver_; }
    // The round ended while it fought for you, with pilot_rounds= on: it fights the next level's round too.
    bool roundOver() const { return on_ && rounds_ != hsm::clone::PilotRounds::Off && steps_.over(); }
private:
    void Rounds(hsm::game::Adapter& a, hsm::ue::UObject* gameMode, hsm::ue::UObject* me, float dt);
    void TalkKey(hsm::game::Adapter& a, hsm::ue::UObject* me, bool down);
    void Hook(hsm::game::Adapter& a, hsm::ue::UObject* me);
    // pilot_kit (hsm_pilot_kit.h): dresses `me` in the recording's kit, gives it its own back, or forgets a fighter that is gone. on: Fetch plays it now.
    void KitStep(hsm::game::Adapter& a, hsm::ue::UObject* me, bool on);
    void Camera(hsm::game::Adapter& a, hsm::ue::UObject* me, hsm::ue::UObject* foe, const PilotKeys& keys, float dt);
    void EndCamera(hsm::game::Adapter& a, hsm::ue::UObject* me);
    hsm::ue::UObject* Foe(hsm::game::Adapter& a, hsm::ue::UObject* me, hsm::ue::UObject* clone);

    bool on_ = false, hooked_ = false, mind_ = false, readySaid_ = false;
    std::string name_;
    std::unique_ptr<ClonePlayer> player_;
    std::unique_ptr<ClonePlayer> loaded_;
    std::thread loader_;
    std::atomic<bool> loadDone_{false};
    bool loading_ = false;
    // Your fighter's fight, read for combat_looks (ClonePlayer::WantsEvents). Lives as long as Fetch: a hooked watch is never unhooked.
    hsm::game::FightWatch watch_{[this](const hsm::clone::FightEvent& e) { if (player_) player_->Event(e); },
                                 [this] { return player_ && player_->watching(); }};
    hsm::clone::PilotViews views_;
    hsm::freecam::SpectateCam cam_;
    bool camShown_ = false, snap_ = true;
    uint64_t viewAt_ = 0, foeAt_ = 0, pickedAt_ = 0;
    hsm::clone::StickyFoe sticky_;
    hsm::ue::UObject* foe_ = nullptr;
    int32_t foeIndex_ = -1;
    hsm::clone::PilotRounds rounds_ = hsm::clone::PilotRounds::Off;
    hsm::clone::PilotRoundSteps steps_;
    std::string camKeys_;   // the camera's keys, for the log ("V first person or orbit, C its foe or you, X free flight")
    float roundsDt_ = 0;
    bool menuSaid_ = false;
    bool wonSeen_ = false, runOver_ = false;
    bool lab_ = false;   // Start's lab
    hsm::ue::UObject* roundMe_ = nullptr;
    hsm::clone::PilotKit kit_;
    std::vector<uint8_t> kitBackup_;   // the dressed fighter's own passport, serialized (Adapter::DressFrom)
    std::string kitWho_;               // whose kit it wears, for the log
    bool kitOn_ = true, kitSaid_ = false;
    std::vector<uint8_t> kitReady_;    // the kit as last put on, stand-ins and all: the next round's fighter gets the same
    std::string kitReadyFor_;          // whose kit kitReady_ is
    float kitCheckIn_ = -1.f;          // seconds to the worn-gear log line after a dress or give-back (-1: none due)
    hsm::ue::UObject* kitCheckBody_ = nullptr;
    int kitCheckArmour_ = 0;           // armour pieces the passport lists
    bool kitCheckMine_ = false;        // the check is of your own kit given back
};

// The recording a name plays (Clones/<name>.hsmclone, .hsmpack or .hsmmodel) is there.
bool RecordingThere(const std::string& name);

}  // namespace fetch
