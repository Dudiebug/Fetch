// Hire your Fetch (hire_fetch=1, 0.6.0): one of the Fencer's mercenaries for hire is renamed "Fetch", in place, as the hire list
// opens; once it is hired and fights at your side, a recording plays it in place of the game's AI. shared/clone/hsm_hire.h has
// the rules; docs/CLONE.md, "Hire your Fetch". Game thread, but for the recording read on a worker thread of its own.
#pragma once
#include "clone_player.h"
#include "fight_watch.h"
#include "gameplay/adapter.h"
#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace fetch {

class Hire {
public:
    ~Hire();
    // Once: the hire list's own construction renames an offer (the hook runs inside the game's call), and the give-up screen
    // is kept off the hired Fetch (it is driven as a player, so the game would show it as yours).
    void Hook(hsm::game::Adapter& a);
    // Per tick. own: your recording's name (hire_clone= empty plays it).
    void Tick(hsm::game::Adapter& a, const Config& cfg, const std::string& own, bool offline, bool fightLevel, float dt);
    // The level changed: the hired fighter's brain lets go (its body is gone with the level).
    void LevelChanged(hsm::game::Adapter& a);
    // The menu's line under the HIRE rows.
    std::string Status() const;
    const LifeResult* lastLife() const { return player_ ? &player_->lastLife() : nullptr; }
private:
    void Offer();
    void Find(hsm::game::Adapter& a);
    void Let(hsm::game::Adapter& a, const char* how);
    hsm::ue::UObject* PickFoe(hsm::game::Adapter& a);
    void StartLoad(const Config& cfg);

    hsm::game::Adapter* a_ = nullptr;
    bool hooked_ = false;
    // What the hook reads (set each tick).
    bool setting_ = true, offline_ = false, recording_ = false;
    int32_t id_ = -1;            // the passport ID of the Fetch offered (Fetch/hired.ini), -1: none known
    bool idRead_ = false;
    bool mapsSaid_ = false;      // the hire maps could not be read: said once
    std::string offered_;        // what the last look at the hire list came to, for the menu
    uint64_t lookAt_ = 0;
    hsm::ue::UObject* ally_ = nullptr;
    int32_t allyIndex_ = -1;
    hsm::ue::UObject* skipped_ = nullptr;   // the last fighter named Fetch not taken (said once)
    bool gameDrives_ = false;    // its brain could not be swapped: the game plays it, Fetch only watches
    std::string name_;           // the recording it plays
    std::unique_ptr<ClonePlayer> player_, loaded_;
    std::thread loader_;
    std::atomic<bool> loadDone_{false};
    bool loading_ = false;
    hsm::ue::UObject* foe_ = nullptr;
    int32_t foeIndex_ = -1;
    uint64_t foeAt_ = 0;
    hsm::game::FightWatch watch_{[](const hsm::clone::FightEvent&) {}, [] { return false; }};
};

}  // namespace fetch
