// Fetch's reload= (on by default): the replay clone's recording is read again between its lives, so a clone of a recording
// that grows while it is fought (your own, record_clones=1) plays what was recorded since. The rule, kept pure for its test:
// once each time the clone goes down or leaves the fight (ReloadGate), Fetch writes what the recorder holds, looks at the
// recording's size, and reads it again when it has changed by kReloadMinBytes or more (WorthReload). The read is on a thread of
// its own while the clone's body lies there; the next clone is held back until it is done, and then comes in from the new read.
#pragma once
#include <cstdint>

namespace hsm::clone {

// On disk: about 6 s of play packed (compress=1, ~20 MB an hour), 2 s unpacked (~55 MB an hour). A Kit or Name block, a few KB,
// is less: a new level's kit alone reads nothing again.
constexpr long long kReloadMinBytes = 32 * 1024;

// Whether a recording that was loadedBytes on disk when it was read, and is nowBytes now, is worth reading again. Either way: the
// menu's Pack old recordings writes the same play smaller, and reading it again then costs one read and changes nothing. -1:
// no such file (renamed, moved, or there was none: a .hsmpack or a model), never read again.
inline bool WorthReload(long long loadedBytes, long long nowBytes) {
    if (loadedBytes < 0 || nowBytes < 0) return false;
    const long long d = nowBytes - loadedBytes;
    return d >= kReloadMinBytes || -d >= kReloadMinBytes;
}

// True once each time between becomes true (the clone down, or out of the fight), not again until it has been false.
class ReloadGate {
public:
    bool Edge(bool between) {
        const bool edge = between && !was_;
        was_ = between;
        return edge;
    }
private:
    bool was_ = false;
};

}  // namespace hsm::clone
