// Whether this game is in a Steam lobby: clones are offline only (recording too, with record_online=0). shared/clone/hsm_clone_rules.h
// has the rule.
#pragma once
#include <atomic>
#include <cstdint>

namespace fetch {

class SteamLobby {
public:
    // Worker thread, before the game can reach a lobby. Half Sword never starts Steam itself: this waits for a mod that does, then
    // starts it. False: Steam did not start, so there is no lobby: Offline is true (NoSteam) until Steam comes up.
    bool Start();
    // Worker thread, after a false Start: tries every few seconds until Steam is there.
    void KeepTrying();
    // Game thread: asks Steam once a second whether the lobby is still there.
    void Tick(uint64_t nowMs);
    bool Offline() const;
    bool Up() const { return started_; }   // Steam is there (in a lobby or not)
    bool NoSteam() const { return noSteam_ && !started_; }   // Steam did not start: Fetch works offline only
private:
    bool Try(int waitedMs);
    bool Use(void* dll, bool startedHere);
    void* matchmaking_ = nullptr;
    int (*members_)(void*, uint64_t) = nullptr;
    void (*pump_)() = nullptr;   // set when Fetch started Steam: then nobody else may run its callbacks
    uint64_t nextPoll_ = 0;
    std::atomic<bool> started_{false};
    std::atomic<bool> noSteam_{false};
    bool told_ = false;
};

}  // namespace fetch
