// Style clones, the game's side (shared/clone/hsm_clone.h has the rules; docs/CLONE.md): record=1 writes how the
// local player fights to Clones/<name>.hsmclone, a few KB a second, in any fight level. It reads the game and changes nothing.
// Off, it costs one branch per tick and hooks nothing.
#pragma once
#include "clone/hsm_clone.h"
#include "fight_watch.h"
#include "gameplay/standin_rig.h"
#include "hsm_input.h"
#include "ue/engine.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace hsm::game {
// True while the clone presses a key of its own (ClonePlayer, ClonePress). The recorder never takes those for the player's:
// the clone's keys are game functions on its fighter and what it carries, the same ones the player's are.
inline bool& ClonePressing() { static bool on = false; return on; }
struct ClonePress {
    ClonePress() { ClonePressing() = true; }
    ~ClonePress() { ClonePressing() = false; }
    ClonePress(const ClonePress&) = delete;
    ClonePress& operator=(const ClonePress&) = delete;
};

class Adapter;
class RecordWriter;

// The clone a clone= value means: Clones/<value> without its extension, or for "1" the first one there (a model before a recording;
// empty: none).
std::wstring CloneFileBase(const std::string& value);
bool ReadCloneFile(const std::wstring& path, std::vector<uint8_t>& out, size_t maxSize);
long long FileBytes(const std::wstring& path);   // -1: no such file
// A Clones/<name>.hsmclone read whole, its Packed blocks (0.4.0 on, hsm_clone_pack.h) expanded: ready for Db::Load. false: none
// there, or it could not be read or unpacked (Fetch.log says why).
bool ReadRecordingFile(const std::wstring& path, std::vector<uint8_t>& out);
// The menu's Pack old recordings. OldRecordings: the Clones/*.hsmclone with 256 KB or more of play not packed (made before 0.4.0,
// or with compress=0), by name; block heads read only. PackOldRecordings packs each where it is, about a third of its size, once
// it reads back as exactly what it held; the file as it was moves to Clones/unpacked/ first (an older Fetch plays that one). Off the
// game thread, with nothing writing to them (the recorder saved and paused). at: (the one it is on << 16) | how many. Fetch.log
// says what it did with each.
struct PackOldResult { int packed = 0, skipped = 0; double before = 0, after = 0; };   // MB
std::vector<std::string> OldRecordings();
PackOldResult PackOldRecordings(const std::vector<std::string>& names, std::atomic<uint32_t>* at);
// pack (hsm_clone_pack.h): the recording a Clones/<name>.hsmpack holds, unpacked into out; false and the reason in Fetch.log when
// there is none, or it is refused.
bool ReadPackFile(const std::wstring& path, std::vector<uint8_t>& out);
// pack=1: each Clones/*.hsmclone packed into a .hsmpack beside it, where there is none or it is older. The .hsmclone stays as it
// was. Starts a thread of its own and returns; says what it did in Fetch.log.
void StartPacking();
// Clones/<FileStem(name)>, no extension: where the recording of that name (.hsmclone) and its model (.hsmmodel) are.
std::wstring RecordingBase(const std::string& name);
// A Name block on the end of a recording, its cut tail first dropped: the name it shows from now on (the last one counts), in
// every Fetch. False when it is not a recording of this version or cannot be written.
bool AppendNameBlock(const std::wstring& path, const std::string& name);
// Seen v2 + v3 (weapon aim vector, foe arm bones, full own/foe grips, stance flags, offhand tips), shared by recorder and clone player.
void FillSeenV2V3(ue::UObject* me, const sync::PoseFrame& mine, const sync::PoseFrame& theirs, float yaw, clone::RowSeen& seen);

class StyleRecorder {
public:
    StyleRecorder();
    ~StyleRecorder();
    StyleRecorder(const StyleRecorder&) = delete;
    StyleRecorder& operator=(const StyleRecorder&) = delete;
    // Per GameMode tick, game thread. clone: a style clone in this fight. It is recorded as any foe is, unless record_clones=0
    // (SetRecordClones). online: in a Steam lobby (one of my team is not the foe). paused: keep nothing (record_online=0 in a lobby,
    // or no name yet). name: the file's, on the first write.
    void Tick(Adapter& adapter, ue::UObject* me, ue::UObject* clone, bool fightLevel, bool online, bool paused, float dt, const std::string& name);
    // Fetch.ini record_clones=: whether play while a clone is in the fight is recorded. Game thread.
    void SetRecordClones(bool on) { recordClones_ = on; }
    void SetCrouchFix(bool on) { crouchFix_ = on; }   // crouch_fix=: a Crouch Hold the game is not crouching for is let go
    // The menu's record switch: off writes what is kept and stops; on starts again (the same file). Game thread.
    void SetOn(bool on);
    // The menu's Record to: what is kept goes into the file it was going to; the next play goes into the one of the name the next
    // Tick passes (a new file, or the end of the one there). Game thread.
    void Retarget();
    // Writes what is kept so far into the file (a merge is about to read it). Play goes on as it was. Game thread.
    void Save();
    // Fetch.ini compress=: each write packed (a Packed block) or as it is. Before the first Tick.
    void SetPack(bool on) { pack_ = on; }
    bool on() const { return on_; }
    bool live() const { return live_; }               // the last tick kept play
    double seconds() const { return seconds_; }       // play kept since Fetch started
    long long bytes() const { return size_; }         // the recording's size, unpacked
    const clone::Tally& tally() const { return tally_; }
private:
    void CountNew();

    void Hook(Adapter& adapter, ue::UObject* me);
    void FindFoe(Adapter& adapter, ue::UObject* me, bool online);
    void Flush();
    bool Open(const std::string& name);
    void Append(std::vector<uint8_t> bytes, bool pack = false);   // to the writer thread
    void WaitWritten();              // until every write is in the file

    bool on_ = true;                 // until the file cannot take more
    long long size_ = 0;             // unpacked: where recording stops (kMaxWrite) is counted so
    bool pack_ = true;
    std::unique_ptr<RecordWriter> writer_;   // packs and writes off the game thread, in order
    bool hooked_ = false, opened_ = false, kitSeen_ = false;
    std::wstring path_;
    ue::UObject* me_ = nullptr;
    ue::UObject* foe_ = nullptr;
    int32_t foeIndex_ = -1;
    double nextFoeMs_ = 0, nextLooseMs_ = 0, nextTypesMs_ = 0, nextSeenMs_ = 0;
    hsm::clone::RowSeen seen_;   // what else is seen now (hsm_clone_seen.h), read every kSeenMs
    bool seenLogged_ = false;
    bool looseThere_ = false;
    sync::V3 loose_{};                                    // the rows' loose weapon and armor are a moment old: finding them is a walk
    uint8_t forged_[2] = {}, foeForged_[2] = {};
    FighterRig rig_, foeRig_;
    InputCapture input_;
    hsm::clone::CrouchCheck crouchCheck_;
    bool crouchFix_ = true;
    int crouchLetGo_ = 0;
    clone::Collector collector_;
    std::vector<uint8_t> kit_;
    bool live_ = false;
    double seconds_ = 0;
    std::vector<std::string> keysSeen_;   // the keys of things other than the fighter logged once each (a few)
    FightWatch watch_{[this](const clone::FightEvent& e) { collector_.Note(e); }, [this] { return live_; }};
    clone::Tally tally_;
    bool recordClones_ = false, cloneLogged_ = false, onlineLogged_ = false;
    size_t counted_ = 0;             // the collector's pending events tally_ has seen
};

// clone_seat=1: the clone's own fight, kept as the recorder keeps the player's (the clone as "me", the player as its foe), in
// Clones/seat/<name>.seat.hsmclone: what the clone played (its axes before the sensitivity, its buttons, its camera), both fighters'
// rows and the Seen rows, and (after 0.7.4-beta1) the events of its fight as the clone's own watch reads them (Note: the clone is
// "me"), in the blocks the player's recorder writes them in. No kit. Never mixed into a player's
// recording, and not in the menu's list; the lab reads it as any recording. Game thread; the writes go off it.
class SeatRecorder {
public:
    explicit SeatRecorder(const std::string& name);
    ~SeatRecorder();
    SeatRecorder(const SeatRecorder&) = delete;
    SeatRecorder& operator=(const SeatRecorder&) = delete;
    // A frame the clone played. look: the sensitivity its axes play at. cover: each side's armour (FightWatch), or null.
    void Tick(Adapter& a, ue::UObject* clone, ue::UObject* foe, const clone::Played& p, const clone::LookScale& look, const float* myCover, const float* foeCover);
    void Note(const clone::FightEvent& e) { if (on_) collector_.Note(e); }   // an event of its fight, before the next frame
    void Break();   // the clone is gone or down: the next frame starts a new stretch
    void Flush();   // what is kept goes into the file
private:
    bool Open();
    std::string name_;
    std::wstring path_;
    bool opened_ = false, on_ = true;
    long long size_ = 0;
    std::unique_ptr<RecordWriter> writer_;
    FighterRig rig_, foeRig_;
    clone::Collector collector_;
    clone::RowSeen seen_;
    double nextSeenMs_ = 0, nextLooseMs_ = 0, nextTypesMs_ = 0;
    bool looseThere_ = false;
    sync::V3 loose_{};
    uint8_t forged_[2] = {}, foeForged_[2] = {};
};

}  // namespace hsm::game
