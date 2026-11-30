// Fetch's game time: wall time with the spans the menu paused the game taken out (0.6.0, menu_pause=). The clone's waits (its
// respawn, how long it has been down) read it, so a pause does not use them up. docs/CLONE.md, "The menu pauses the game".
#pragma once
#include <cstdint>

namespace hsm::clone {

class PauseClock {
public:
    // wall: a clock that only goes forward (GetTickCount64). A second Pause or Resume in a row changes nothing.
    void Pause(uint64_t wall) { if (!paused_) { paused_ = true; since_ = wall; } }
    void Resume(uint64_t wall) {
        if (!paused_) return;
        paused_ = false;
        if (wall > since_) away_ += wall - since_;
    }
    bool paused() const { return paused_; }
    uint64_t pausedMs() const { return away_; }   // all the spans ended so far
    // Game time at `wall`: it stands still while paused.
    uint64_t Game(uint64_t wall) const {
        const uint64_t at = paused_ && wall > since_ ? since_ : wall;
        return at > away_ ? at - away_ : 0;
    }
private:
    bool paused_ = false;
    uint64_t since_ = 0, away_ = 0;
};

}  // namespace hsm::clone
