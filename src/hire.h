// Hire your Fetches (hire_fetch=1, 0.6.3): the Fencer's mercenaries for hire list one for each recording in Clones/, renamed in
// place to the recording's name as the hire list opens; once one is hired and fights at your side, its recording plays it in
// place of the game's AI. shared/clone/hsm_hire.h has the rules; docs/CLONE.md, "Hire your Fetches". Game thread, but for each
// recording's read on a worker thread of its own.
#pragma once
#include "clone/hsm_hire.h"
#include "clone_player.h"
#include "fight_watch.h"
#include "gameplay/adapter.h"
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace fetch {

class Hire {
public:
    ~Hire();
    // Once: the hire list's own construction renames the offers (the hook runs inside the game's call), and the give-up screen
    // is kept off a hired Fetch (it is driven as a player, so the game would show it as yours).
    void Hook(hsm::game::Adapter& a);
    // Per tick. own: your recording's name (it is offered first).
    void Tick(hsm::game::Adapter& a, const Config& cfg, const std::string& own, bool offline, bool fightLevel, float dt);
    // The level changed: the hired fighters' brains let go (their bodies are gone with the level).
    void LevelChanged(hsm::game::Adapter& a);
    // The menu's line under the HIRE row.
    std::string Status() const;
    // The last life any hired Fetch ended (its seq goes up with each), once a recording has played one.
    const LifeResult* lastLife() const { return brains_.empty() ? nullptr : &life_; }
private:
    // A recording that plays a hired fighter: read once, kept for the next fight.
    struct Brain {
        std::string name;
        std::unique_ptr<ClonePlayer> player, loaded;
        std::thread loader;
        std::atomic<bool> done{false};
        bool loading = false, seqKnown = false;
        uint32_t seq = 0;            // its last life already passed on
        // Its fight, read for combat_looks. Kept with the brain, which lives as long as Fetch: a hooked watch is never unhooked.
        std::unique_ptr<hsm::game::FightWatch> watch;
    };
    // A hired fighter in this fight.
    struct Ally {
        hsm::ue::UObject* body = nullptr;
        int32_t index = -1;
        Brain* brain = nullptr;
        bool gameDrives = false;     // its brain could not be swapped: the game plays it, Fetch only watches
        hsm::ue::UObject* foe = nullptr;
        int32_t foeIndex = -1;
        uint64_t foeAt = 0, pickedAt = 0;
        hsm::clone::StickyFoe sticky;
    };
    void Offer();
    void Find(hsm::game::Adapter& a, const Config& cfg);
    void Let(hsm::game::Adapter& a, Ally& ally, const char* how);
    void LetAll(hsm::game::Adapter& a, const char* how);
    hsm::ue::UObject* PickFoe(hsm::game::Adapter& a, Ally& ally);
    Brain& BrainFor(const std::string& name);
    void StartLoad(Brain& b, const Config& cfg);
    std::vector<std::string> Recordings() const;

    hsm::game::Adapter* a_ = nullptr;
    bool hooked_ = false;
    // What the hook reads (set each tick).
    bool setting_ = true, offline_ = false;
    std::string own_;
    bool mapsSaid_ = false;      // the hire maps could not be read: said once
    std::string offered_;        // what the last look at the hire list came to, for the menu
    uint64_t lookAt_ = 0;
    hsm::ue::UObject* skipped_ = nullptr;   // the last fighter with a recording's name not taken (said once)
    std::vector<std::unique_ptr<Brain>> brains_;
    std::vector<Ally> allies_;
    LifeResult life_;
};

}  // namespace fetch
