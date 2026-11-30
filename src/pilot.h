// Fetch fights for you (pilot_key=, 0.6.0): a recording plays your own fighter against the clone while a camera of its own
// watches, until the key gives your fighter back. shared/clone/hsm_pilot.h has the rules; docs/CLONE.md, "Fetch fights for you".
// Game thread, but for the recording read on a worker thread of its own.
#pragma once
#include "clone/hsm_pilot.h"
#include "clone_player.h"
#include "fight_watch.h"
#include "gameplay/adapter.h"
#include "match/hsm_freecam.h"
#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace fetch {

// The keys the camera reads while it is on: V, C and F pressed this tick; W/S, D/A and Space/Ctrl held, and Shift.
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
    bool Start(hsm::game::Adapter& a, const Config& cfg, const std::string& own, const hsm::clone::PilotAsk& ask, hsm::clone::PilotWhy& why);
    // Your fighter back, its view and settings as they were. how: why, for the log.
    void Stop(hsm::game::Adapter& a, const char* how);
    // Per tick. me: your fighter; clone: the clone's fighter (null: none in). keys: the camera's, read by the caller only while
    // no menu is open.
    void Tick(hsm::game::Adapter& a, hsm::ue::UObject* me, hsm::ue::UObject* clone, bool offline, bool fightLevel, const PilotKeys& keys, float dt);
    // The brain in your body, for the clone-thinking overlay while the camera is on your fighter (null: none).
    const ClonePlayer* brain() const { return on_ && player_ && player_->ready() && !views_.onClone() ? player_.get() : nullptr; }
    void SetMind(bool on) { mind_ = on; if (player_) player_->SetMind(on); }
    const LifeResult* lastLife() const { return player_ ? &player_->lastLife() : nullptr; }
    std::string Describe() const;
private:
    void Hook(hsm::game::Adapter& a, hsm::ue::UObject* me);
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
    hsm::game::FightWatch watch_{[](const hsm::clone::FightEvent&) {}, [] { return false; }};
    hsm::clone::PilotViews views_;
    hsm::freecam::SpectateCam cam_;
    bool camShown_ = false, snap_ = true;
    uint64_t viewAt_ = 0, foeAt_ = 0;
    hsm::ue::UObject* foe_ = nullptr;
    int32_t foeIndex_ = -1;
};

// The recording a name plays (Clones/<name>.hsmclone, .hsmpack or .hsmmodel) is there.
bool RecordingThere(const std::string& name);

}  // namespace fetch
