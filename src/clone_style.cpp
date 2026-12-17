#include "clone_style.h"
#include "gameplay/adapter.h"
#include "hsm_owner.h"
#include "clone/hsm_clone_pack.h"
#include "clone/hsm_clone_rules.h"
#include "log.h"
#include "mod_link.h"
#include "paths.h"
#include "ue/hook.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <io.h>
#include <cerrno>
#include <mutex>
#include <thread>
#include <windows.h>

namespace hsm::game {
using namespace hsm::ue;

namespace {
constexpr double kFindFoeMs = 500;
constexpr double kFindLooseMs = 500, kReadTypesMs = 500, kSeenMs = 250;
constexpr uint32_t kFlushSamples = 900;   // about 15 s: what a crash can lose
constexpr wchar_t kDir[] = L"Clones\\";

double SteadyMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::wstring Wide(const std::string& ascii) { return std::wstring(ascii.begin(), ascii.end()); }   // FileStem: ASCII by construction
std::wstring BaseInClones(const std::string& stem) { return ModFilePath((kDir + Wide(stem)).c_str()); }
std::wstring InClones(const std::string& stem) { return BaseInClones(stem) + L".hsmclone"; }

std::vector<uint8_t> NameBlock(const std::string& name) {
    return clone::EncodeBlock(clone::Block::Name, reinterpret_cast<const uint8_t*>(name.data()), std::min(name.size(), clone::kMaxName * 4));
}

// Caller has checked the file header. A read failure or bad checksum leaves the file untouched.
bool PrepareAppend(FILE* f, const std::wstring& path, long long& raw) {
    using namespace clone::pack_detail;
    if (_fseeki64(f, 0, SEEK_END)) return false;
    const long long size = _ftelli64(f);
    long long pos = (long long)clone::FileHeader().size();
    if (size < pos || size > (long long)clone::kMaxFile || _fseeki64(f, pos, SEEK_SET)) return false;
    size_t total = size_t(pos);
    std::vector<uint8_t> block;
    while (size - pos >= 9) {
        block.resize(5);
        if (std::fread(block.data(), 1, 5, f) != 5) return false;
        const uint32_t len = U32(block.data() + 1);
        if (len > clone::kMaxBlock) return false;
        if (size - pos < len + 9) break;
        block.resize(len + 9);
        if (std::fread(block.data() + 5, 1, len + 4, f) != len + 4 || !AppendSize(block.data(), block.size(), total)) return false;
        pos += len + 9;
    }
    if (pos < size) {
        const std::wstring backup = path + L".partial-" + std::to_wstring(GetTickCount64());
        if (!CopyFileW(path.c_str(), backup.c_str(), TRUE) || _chsize_s(_fileno(f), pos)) return false;
        HSM_LOG("clone: saved a copy before removing an incomplete tail");
    }
    raw = (long long)total;
    return !_fseeki64(f, pos, SEEK_SET);
}
}  // namespace

std::wstring RecordingBase(const std::string& name) { return BaseInClones(clone::FileStem(name)); }

bool AppendNameBlock(const std::wstring& path, const std::string& name) {
    FILE* f = _wfopen(path.c_str(), L"r+b");
    if (!f) return false;
    const std::vector<uint8_t> header = clone::FileHeader();
    uint8_t got[64] = {};
    const size_t n = std::fread(got, 1, header.size(), f);
    long long raw = 0;
    const auto b = NameBlock(name);
    const bool ok = clone::IsFileHeader(got, n) && PrepareAppend(f, path, raw) &&
                    size_t(raw) <= clone::kMaxFile - b.size() && std::fwrite(b.data(), 1, b.size(), f) == b.size();
    return std::fclose(f) == 0 && ok;
}

// Clones/ names: ASCII by construction (FileStem); anything else is shown as '?'.
std::string Narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s += c < 128 ? char(c) : '?'; return s; }

bool ReadPackFile(const std::wstring& path, std::vector<uint8_t>& out) {
    std::vector<uint8_t> packed;
    if (!ReadCloneFile(path, packed, clone::kMaxFile)) return false;
    std::string why;
    const std::string file = Narrow(path.substr(path.find_last_of(L'\\') + 1));
    if (!clone::Unpack(packed.data(), packed.size(), out, &why)) { HSM_LOG("clone: Clones/%s was refused: %s", file.c_str(), why.c_str()); return false; }
    if (!clone::ExpandInPlace(out, &why)) { HSM_LOG("clone: Clones/%s was refused: %s", file.c_str(), why.c_str()); return false; }
    HSM_LOG("clone: no .hsmclone; Clones/%s unpacked (%.1f MB from %.1f MB)", file.c_str(), double(out.size()) / 1e6, double(packed.size()) / 1e6);
    return true;
}

bool ReadRecordingFile(const std::wstring& path, std::vector<uint8_t>& out) {
    if (!ReadCloneFile(path, out, clone::kMaxFile)) return false;
    std::string why;
    const size_t was = out.size();
    const bool packed = clone::HasPackedBlocks(out.data(), out.size());
    const std::string file = Narrow(path.substr(path.find_last_of(L'\\') + 1));
    if (!clone::ExpandInPlace(out, &why)) {
        HSM_LOG("clone: Clones/%s could not be unpacked: %s", file.c_str(), why.c_str());
        out.clear();
        return false;
    }
    if (packed) HSM_LOG("clone: Clones/%s: %.1f MB, %.1f MB unpacked", file.c_str(), double(was) / 1e6, double(out.size()) / 1e6);
    return true;
}

void StartPacking() {
    std::thread([] {
        const std::wstring dir = ModFilePath(kDir);
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + L"*.hsmclone").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) { HSM_LOG("fetch: pack=1: no recordings in Clones/ to pack"); return; }
        std::vector<std::wstring> names;
        do {
            const std::wstring f = d.cFileName;
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && f.size() > 9 && _wcsicmp(f.c_str() + f.size() - 9, L".hsmclone") == 0)
                names.push_back(f.substr(0, f.size() - 9));   // not .hsmclone.old
        } while (FindNextFileW(h, &d));
        FindClose(h);
        int packed = 0, current = 0;
        for (const std::wstring& n : names) {
            const std::wstring src = dir + n + L".hsmclone", dst = dir + n + L".hsmpack", part = dst + L".part";
            const std::string name = Narrow(n);
            WIN32_FILE_ATTRIBUTE_DATA a{}, b{};
            if (!GetFileAttributesExW(src.c_str(), GetFileExInfoStandard, &a)) continue;
            const bool havePack = GetFileAttributesExW(dst.c_str(), GetFileExInfoStandard, &b) != 0;
            if (havePack && CompareFileTime(&b.ftLastWriteTime, &a.ftLastWriteTime) >= 0) { ++current; continue; }
            std::vector<uint8_t> raw, back;
            if (!ReadCloneFile(src, raw, clone::kMaxFile)) { HSM_LOG("fetch: pack: Clones/%s.hsmclone could not be read; not packed", name.c_str()); continue; }
            if (clone::HasPackedBlocks(raw.data(), raw.size())) { ++current; continue; }   // compress=1 packs it already: a pack would be no smaller
            if (havePack) {   // only over a pack of this recording as it was: anything else may be the only copy
                std::vector<uint8_t> old;
                if (!ReadCloneFile(dst, old, clone::kMaxFile) || !clone::PackMayReplace(old.data(), old.size(), raw.data(), raw.size())) {
                    HSM_LOG("fetch: pack: Clones/%s.hsmpack holds more than %s.hsmclone, or other play; it is kept, and nothing is packed "
                            "(move one of them out, or unpack the pack with tools/hsmpack.py)", name.c_str(), name.c_str());
                    continue;
                }
            }
            const std::vector<uint8_t> p = clone::Pack(raw.data(), raw.size());
            const size_t rawSize = raw.size();
            raw = {};   // the pack's CRC is the file's: unpacking it whole is the check
            if (!clone::Unpack(p.data(), p.size(), back) || back.size() != rawSize) { HSM_LOG("fetch: pack: Clones/%s.hsmclone did not pack true; not written", name.c_str()); continue; }
            FILE* w = _wfopen(part.c_str(), L"wb");
            const bool wrote = w && std::fwrite(p.data(), 1, p.size(), w) == p.size();
            back = {};
            const bool closed = w && std::fclose(w) == 0;
            if (!wrote || !closed || !MoveFileExW(part.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                DeleteFileW(part.c_str());
                HSM_LOG("fetch: pack: Clones/%s.hsmpack could not be written", name.c_str());
                continue;
            }
            ++packed;
            HSM_LOG("fetch: pack: Clones/%s.hsmclone (%.1f MB) packed into %s.hsmpack (%.1f MB); the .hsmclone stays as it was", name.c_str(),
                    double(rawSize) / 1e6, name.c_str(), double(p.size()) / 1e6);
        }
        HSM_LOG("fetch: pack=1: %d recordings packed, %d already packed", packed, current);
    }).detach();
}

namespace {
constexpr long long kOldWorthPacking = 256 * 1024;        // play not yet packed: under this a recording is left as it is
constexpr long long kMaxPackInGame = 256LL * 1024 * 1024;   // bigger: tools/hsmpack.py blocks, not the game's memory

// How much of a recording is not packed (its whole blocks of other kinds), its header and block heads read only.
long long UnpackedPart(const std::wstring& path, long long* size) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return -1;
    uint8_t got[64] = {};
    const std::vector<uint8_t> header = clone::FileHeader();
    long long n = -1;
    if (clone::IsFileHeader(got, std::fread(got, 1, header.size(), f)) && !_fseeki64(f, 0, SEEK_END)) {
        const long long end = _ftelli64(f);
        *size = end;
        n = 0;
        for (long long p = (long long)(header.size()); end - p >= 9;) {
            uint8_t head[5];
            if (_fseeki64(f, p, SEEK_SET) || std::fread(head, 1, 5, f) != 5) break;
            uint32_t len;
            std::memcpy(&len, head + 1, 4);
            if (end - p - 9 < (long long)(len)) break;
            if (head[0] != uint8_t(clone::Block::Packed)) n += (long long)(len) + 9;
            p += (long long)(len) + 9;
        }
    }
    std::fclose(f);
    return n;
}

// Clones/unpacked/<name>.hsmclone, or "<name> (2).hsmclone" and on when that is taken.
std::wstring BackupPath(const std::wstring& stem) {
    const std::wstring dir = ModFilePath(L"Clones\\unpacked\\");
    CreateDirectoryW(dir.c_str(), nullptr);
    for (int i = 1; i < 1000; ++i) {
        const std::wstring p = dir + stem + (i == 1 ? std::wstring() : L" (" + std::to_wstring(i) + L")") + L".hsmclone";
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return p;
    }
    return {};
}
}  // namespace

std::vector<std::string> OldRecordings() {
    std::vector<std::string> out;
    const std::wstring dir = ModFilePath(kDir);
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"*.hsmclone").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring f = d.cFileName;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.size() < 10 || _wcsicmp(f.c_str() + f.size() - 9, L".hsmclone") != 0) continue;
        long long size = 0;
        if (UnpackedPart(dir + f, &size) >= kOldWorthPacking) out.push_back(Narrow(f.substr(0, f.size() - 9)));
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

PackOldResult PackOldRecordings(const std::vector<std::string>& names, std::atomic<uint32_t>* at) {
    PackOldResult r;
    const std::wstring dir = ModFilePath(kDir);
    for (size_t i = 0; i < names.size(); ++i) {
        if (at) at->store(uint32_t(i + 1) << 16 | uint32_t(names.size()), std::memory_order_relaxed);
        const std::string& name = names[i];
        const std::wstring stem = Wide(name), src = dir + stem + L".hsmclone", part = src + L".part";
        long long size = 0;
        const long long loose = UnpackedPart(src, &size);
        if (loose < kOldWorthPacking) continue;   // gone, or packed meanwhile
        auto skip = [&](const char* why) { ++r.skipped; HSM_LOG("fetch: pack old: Clones/%s.hsmclone is left as it is: %s", name.c_str(), why); };
        if (size > kMaxPackInGame) { skip("too big to pack in the game (tools/hsmpack.py blocks packs it)"); continue; }
        std::vector<uint8_t> raw;
        if (!ReadCloneFile(src, raw, size_t(kMaxPackInGame))) { skip("it could not be read"); continue; }
        size_t end = 0;
        std::vector<uint8_t> packed = clone::PackRecording(raw.data(), raw.size(), &end);
        // The check: the packed file reads back as exactly the recording did, block for block, to where a Fetch stops reading it.
        std::vector<uint8_t> mine, theirs;
        bool same = !packed.empty() && clone::ExpandRecording(packed.data(), packed.size(), mine);
        if (same && clone::HasPackedBlocks(raw.data(), end)) same = clone::ExpandRecording(raw.data(), end, theirs) && mine == theirs;
        else same = same && mine.size() == end && std::equal(mine.begin(), mine.end(), raw.begin());
        mine = {}; theirs = {};
        if (!same) { skip("it did not pack true"); continue; }
        if (end < raw.size()) HSM_LOG("fetch: pack old: Clones/%s.hsmclone: %zu bytes at its end did not read as a block and are left out (the original keeps them)", name.c_str(), raw.size() - end);
        raw = {};
        FILE* w = _wfopen(part.c_str(), L"wb");
        const bool wrote = w && std::fwrite(packed.data(), 1, packed.size(), w) == packed.size();
        const bool closed = w && std::fclose(w) == 0;
        if (!wrote || !closed) { DeleteFileW(part.c_str()); skip("the packed file could not be written"); continue; }
        const std::wstring backup = BackupPath(stem);
        if (backup.empty() || !MoveFileW(src.c_str(), backup.c_str())) {   // open in another program, say
            DeleteFileW(part.c_str());
            skip("it could not move to Clones/unpacked/ (is it open?)");
            continue;
        }
        if (!MoveFileW(part.c_str(), src.c_str())) {
            const bool back = MoveFileW(backup.c_str(), src.c_str()) != 0;
            DeleteFileW(part.c_str());
            if (!back) HSM_LOG("fetch: pack old: Clones/%s.hsmclone could not be put back: it is in Clones/unpacked/", name.c_str());
            skip("the packed file could not take its name");
            continue;
        }
        ++r.packed;
        r.before += double(size) / 1e6;
        r.after += double(packed.size()) / 1e6;
        HSM_LOG("fetch: pack old: Clones/%s.hsmclone %.1f MB -> %.1f MB; the original is Clones/unpacked/%s", name.c_str(), double(size) / 1e6,
                double(packed.size()) / 1e6, Narrow(backup.substr(backup.find_last_of(L'\\') + 1)).c_str());
    }
    HSM_LOG("fetch: pack old: %d packed (%.1f MB -> %.1f MB), %d left as they were", r.packed, r.before, r.after, r.skipped);
    return r;
}

std::wstring CloneFileBase(const std::string& value) {
    if (value != "1") return BaseInClones(clone::FileStem(value));
    const std::wstring dir = ModFilePath(kDir);
    for (const wchar_t* pattern : {L"*.hsmmodel", L"*.hsmclone", L"*.hsmpack"}) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + pattern).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        FindClose(h);
        const std::wstring file = d.cFileName;
        return dir + file.substr(0, file.find_last_of(L'.'));
    }
    return {};
}

long long FileBytes(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return static_cast<long long>((uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow);
}

bool ReadCloneFile(const std::wstring& path, std::vector<uint8_t>& out, size_t maxSize) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    bool ok = false;
    if (!_fseeki64(f, 0, SEEK_END)) {
        const long long size = _ftelli64(f);
        if (size > 0 && size_t(size) <= maxSize && !_fseeki64(f, 0, SEEK_SET)) {
            out.resize(size_t(size));
            ok = std::fread(out.data(), 1, out.size(), f) == out.size();
        }
    }
    std::fclose(f);
    return ok;
}

// Packs and appends what the recorder keeps, on a thread of its own and in the order it was given, so the game thread never waits
// on the disk or on deflate (a few ms a flush on a fast PC, more on a slow one). A write that fails drops every one after it until
// the recorder opens the file again (Clear, once PrepareAppend has checked it): a block must never go on the end of one cut short.
class RecordWriter {
public:
    RecordWriter() : thread_([this] { Run(); }) {}
    ~RecordWriter() {
        { std::lock_guard<std::mutex> l(m_); stop_ = true; }
        cv_.notify_all();
        thread_.join();
    }
    void Post(const std::wstring& path, std::vector<uint8_t> bytes, bool pack) {
        { std::lock_guard<std::mutex> l(m_); q_.push_back({path, std::move(bytes), pack}); }
        cv_.notify_all();
    }
    // Until every write given is in its file.
    void Drain() {
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [this] { return q_.empty() && !busy_; });
    }
    // Whether a write failed: nothing is written after it until Clear.
    bool Failed() { std::lock_guard<std::mutex> l(m_); return failed_; }
    void Clear() { std::lock_guard<std::mutex> l(m_); failed_ = false; existing_ = written_ = 0; }
    long long Existing() { std::lock_guard<std::mutex> l(m_); return existing_; }
    // Queue verification ahead of every append to an existing recording.
    void Resume(const std::wstring& path) { Post(path, {}, false); }
private:
    struct Job { std::wstring path; std::vector<uint8_t> bytes; bool pack; };
    void Run() {
        for (;;) {
            Job j;
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [this] { return stop_ || !q_.empty(); });
                if (q_.empty()) return;
                j = std::move(q_.front());
                q_.pop_front();
                busy_ = true;
                if (failed_) { busy_ = false; done_.notify_all(); continue; }
            }
            const bool resume = j.bytes.empty();
            long long raw = 0;
            bool ok = false;
            if (resume) {
                FILE* f = _wfopen(j.path.c_str(), L"r+b");
                const auto header = clone::FileHeader();
                std::vector<uint8_t> got(header.size());
                ok = f && std::fread(got.data(), 1, got.size(), f) == got.size() && got == header && PrepareAppend(f, j.path, raw);
                if (f && std::fclose(f)) ok = false;
                if (!ok) HSM_LOG("clone: recording could not be verified, recording stopped");
            } else if (clone::pack_detail::FitsWrite(written_, j.bytes.size())) {
                raw = (long long)j.bytes.size();
                if (j.pack && clone::pack_detail::WholeRun(j.bytes.data(), j.bytes.size())) j.bytes = clone::PackRun(j.bytes.data(), j.bytes.size());
                FILE* f = _wfopen(j.path.c_str(), L"ab");
                ok = f && std::fwrite(j.bytes.data(), 1, j.bytes.size(), f) == j.bytes.size();
                if (f && std::fclose(f)) ok = false;
            } else HSM_LOG("clone: the file is full, recording stops");
            {
                std::lock_guard<std::mutex> l(m_);
                busy_ = false;
                if (!ok) failed_ = true;
                else if (resume) { existing_ = raw; written_ = size_t(raw); }
                else written_ += size_t(raw);
            }
            done_.notify_all();
        }
    }
    std::mutex m_;
    std::condition_variable cv_, done_;
    std::deque<Job> q_;
    long long existing_ = 0;
    size_t written_ = 0;   // reset only after Drain
    bool busy_ = false, failed_ = false, stop_ = false;
    std::thread thread_;   // last: it starts once the rest is made
};

StyleRecorder::StyleRecorder() : writer_(std::make_unique<RecordWriter>()) {}
StyleRecorder::~StyleRecorder() { WaitWritten(); }

long long StyleRecorder::bytes() const { return size_ + writer_->Existing(); }

void StyleRecorder::WaitWritten() {
    writer_->Drain();
    if (on_ && writer_->Failed()) { HSM_LOG("clone: writing to Clones/ failed; recording stops"); path_.clear(); on_ = false; }
}

void StyleRecorder::Save() {
    Flush();
    WaitWritten();
}

void StyleRecorder::CountNew() {
    const std::vector<clone::FightEvent>& p = collector_.pending();
    for (size_t i = counted_; i < p.size(); ++i) tally_.Count(p[i]);
    counted_ = p.size();
}

void StyleRecorder::SetOn(bool on) {
    if (on) {
        if (!on_) { on_ = true; opened_ = false; size_ = 0; path_.clear(); kitSeen_ = false; HSM_LOG("clone: recording on"); }
        return;
    }
    if (!on_) return;
    Flush();
    rig_.Unbind(); foeRig_.Unbind();
    me_ = nullptr; foe_ = nullptr; live_ = false; kitSeen_ = false;
    watch_.Forget();
    on_ = false;
    HSM_LOG("clone: recording off");
}

void StyleRecorder::Retarget() {
    Flush();
    WaitWritten();   // a rename may move the file next
    collector_.Break();
    opened_ = false; path_.clear(); size_ = 0; kitSeen_ = false;
    kit_.clear();   // the new file gets the kit too
}

void StyleRecorder::Hook(Adapter& adapter, UObject* me) {
    if (hooked_ || !adapter.BindInputs(me)) return;
    hooked_ = true;
    for (const auto& [fn, b] : adapter.Bindings()) {
        const InputBinding bind = b;
        HookFunction(fn, [this, bind](UObject* obj, UFunction* f, void* params) {
            if (!obj || obj != me_ || ClonePressing() || fetch::Link().SkipsInput()) return false;
            if (bind.isAxis) input_.OnAxis(Axis(bind.index), Adapter::ReadAxisParam(f, params));
            else input_.OnAction(Action(bind.index), bind.pressed);
            return false;
        });
    }
    // Every other key: one bound on anything but a fighter (a mod's gun, say) goes in the recording by its class and function, so
    // a clone carrying the same thing presses it too (hsm_clone_input.h). The fighter's own keys are the samples.
    HookFunctionsMatching([](const std::string& n) { return n.rfind("InpActEvt_", 0) == 0; }, [this](UObject* obj, UFunction* f, void*) {
        if (!obj || !on_ || !live_ || !me_ || ClonePressing() || fetch::Link().SkipsInput() || IsA(obj, ClassOf(me_))) return false;
        const std::string cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(obj))), fn = ObjectName(reinterpret_cast<UObject*>(f));
        const bool kept = collector_.NoteKey(cls, fn);
        const std::string key = cls + "." + fn;
        if (keysSeen_.size() < 32 && std::find(keysSeen_.begin(), keysSeen_.end(), key) == keysSeen_.end()) {
            keysSeen_.push_back(key);
            HSM_LOG("clone: %s the key %s of %s", kept ? "recording" : "cannot record", fn.c_str(), cls.c_str());
        }
        return false;
    });
    watch_.Hook();
    HSM_LOG("clone: recording how this player fights, the fight's events, and the keys of what the player carries");
}

// The nearest living fighter that may be the foe. In a Steam lobby, not one of my team (clone::MayBeFoe).
void StyleRecorder::FindFoe(Adapter& adapter, UObject* me, bool online) {
    const FVector at = adapter.ActorLocation(me);
    double best = double(clone::kMaxRange) * clone::kMaxRange;
    foe_ = nullptr; foeIndex_ = -1;
    auto team = [](UObject* w) { const int32_t* t = Field<int32_t>(w, "Team Int"); return t ? int(*t) : clone::kTeamUnknown; };
    const int mine = online ? team(me) : clone::kTeamUnknown;
    for (UObject* w : adapter.AllWillies()) {
        if (w == me || adapter.IsDead(w) || !clone::MayBeFoe(online, mine, online ? team(w) : clone::kTeamUnknown)) continue;
        const FVector p = adapter.ActorLocation(w);
        const double d = (p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z);
        if (d < best) { best = d; foe_ = w; foeIndex_ = ObjectIndex(w); }
    }
}

bool StyleRecorder::Open(const std::string& name) {
    if (opened_) return !path_.empty();
    opened_ = true;
    writer_->Drain();
    writer_->Clear();
    CreateDirectoryW(ModFilePath(kDir).c_str(), nullptr);
    const std::wstring path = InClones(clone::FileStem(name));
    const std::vector<uint8_t> header = clone::FileHeader();
    if (FILE* f = _wfopen(path.c_str(), L"r+b")) {   // play goes on the end of what is there
        uint8_t got[64] = {};
        const size_t n = std::fread(got, 1, header.size(), f);
        const bool ours = clone::IsFileHeader(got, n);
        const bool ok = !std::ferror(f);
        if (std::fclose(f) || !ok) {
            HSM_LOG("clone: recording could not be verified, recording stopped");
            return false;
        }
        if (ours) { path_ = path; writer_->Resume(path); return true; }
        // An older file: its rows are not this version's, and it holds someone's play, so it moves and a new one starts.
        const std::string stem = clone::FileStem(name);
        if (!MoveFileW(path.c_str(), (path + L".old").c_str())) { HSM_LOG("clone: Clones/%s.hsmclone is not a clone file of this version and could not move; nothing is written", stem.c_str()); return false; }
        HSM_LOG("clone: Clones/%s.hsmclone was of an older version: it now ends in .old, and recording starts a new file", stem.c_str());
    } else if (errno != ENOENT) return false;
    path_ = path;
    std::vector<uint8_t> first = header;
    const std::vector<uint8_t> n = NameBlock(name);
    first.insert(first.end(), n.begin(), n.end());
    Append(first);
    return !path_.empty();
}

void StyleRecorder::Append(std::vector<uint8_t> bytes, bool pack) {
    if (path_.empty() || bytes.empty()) return;
    size_ += (long long)(bytes.size());
    writer_->Post(path_, std::move(bytes), pack);
}

void StyleRecorder::Flush() {
    CountNew();
    if (opened_) Append(collector_.Take(), pack_);   // compress=1: one Packed block
    else collector_.Take();
    counted_ = 0;
}

// The fighters in the fight but these two, the two nearest kept (hsm_clone_seen.h). Returns how many there are.
static int SeeOthers(Adapter& adapter, UObject* me, UObject* foe, const sync::V3& at, float yaw, clone::RowSeen& seen) {
    struct Near { double d; clone::OtherSeen at; };
    Near near2[clone::kSeenOthers];
    int have = 0, all = 0;
    for (UObject* w : adapter.AllWillies()) {
        if (w == me || w == foe || adapter.IsDead(w)) continue;
        ++all;
        const FVector q = adapter.ActorLocation(w);
        bool down = false;
        GetBool(w, "Fallen", down);
        Near n{(q.x - at.x) * (q.x - at.x) + (q.y - at.y) * (q.y - at.y), clone::PlaceOther(at, yaw, {q.x, q.y, q.z}, down)};
        for (int k = 0; k < clone::kSeenOthers; ++k) {   // kept nearest first
            if (k >= have) { near2[k] = n; ++have; break; }
            if (n.d < near2[k].d) std::swap(n, near2[k]);
        }
    }
    seen.fighters = uint8_t(std::min(all, 255));
    for (int k = 0; k < have; ++k) seen.other[k] = near2[k].at;
    return all;
}

// Seen v2 + v3 (every row): weapon Aim Vector, foe arm bones, build, full own/foe grips, stance flags, and offhand/shield tips.
void FillSeenV2V3(UObject* me, const sync::PoseFrame& mine, const sync::PoseFrame& theirs, float yaw, clone::RowSeen& seen) {
    seen.v2 = true;
    seen.aimKnown = false;
    if (const FVector* aim = Field<FVector>(me, "Aim Vector")) {
        seen.aimKnown = std::isfinite(aim->x) && std::isfinite(aim->y);
        seen.aimX = float(aim->x); seen.aimY = float(aim->y);
    }
    seen.armsKnown = true;
    static constexpr int kArmBones[4] = {10, 12, 14, 16};   // upperarm_l, hand_l, upperarm_r, hand_r (kPoseBoneNames)
    for (int k = 0; k < 4; ++k) seen.foeArms[size_t(k)] = clone::PlaceInView(mine.bones[0].pos, yaw, theirs.bones[kArmBones[k]].pos);
    seen.build = SteamBuild();

    seen.v3 = true;
    auto packGrip = [](const sync::GripState& g) -> uint16_t {
        uint16_t f = 0;
        if (g.offhand)    f |= clone::kGripOffhand;
        if (g.altGrip)    f |= clone::kGripAlt;
        if (g.mordhau)    f |= clone::kGripMordhau;
        if (g.switched2H) f |= clone::kGripSwitched;
        if (g.reverseR)   f |= clone::kGripReverse;
        return f;
    };
    seen.myGripR = mine.grip.gripR;
    seen.myGripL = mine.grip.gripL;
    uint16_t mg = packGrip(mine.grip);
    bool b = false;
    if (GetBool(me, "R Hand Toggle", b) && b) mg |= clone::kGripRToggle;
    if (GetBool(me, "L Hand Toggle", b) && b) mg |= clone::kGripLToggle;
    if (GetBool(me, "Left Arm Dominates", b) && b) mg |= clone::kGripLeftDom;
    if (GetBool(me, "Master Stroke Grip", b) && b) mg |= clone::kGripMasterStroke;
    seen.myGripFlags = mg;

    seen.foeGripR = theirs.grip.gripR;
    seen.foeGripL = theirs.grip.gripL;
    seen.foeGripFlags = uint8_t(packGrip(theirs.grip) & 0x1Fu);

    uint8_t st = 0;
    bool crouched = false;
    if (!GetBool(me, "Is Crouched??", crouched)) GetBool(me, "Is Crouched", crouched);
    if (crouched) st |= clone::kStanceCrouched;
    if ((GetBool(me, "Combat Stance", b) || GetBool(me, "Any_Guarding", b)) && b) st |= clone::kStanceCombat;   // 26568321's name, else 24185754's
    if (GetBool(me, "Pain Shock", b) && b) st |= clone::kStancePainShock;
    if (GetBool(me, "Dolphin Dive Interval", b) && b) st |= clone::kStanceDive;
    if (GetBool(me, "Rest", b) && b) st |= clone::kStanceRest;
    seen.stanceFlags = st;

    seen.myTipLKnown = mine.weapons[1].present;
    seen.myTipL = seen.myTipLKnown ? clone::PlaceInView(mine.bones[0].pos, yaw, mine.weapons[1].tip) : std::array<float, 3>{};
    seen.foeTipLKnown = theirs.weapons[1].present;
    seen.foeTipL = seen.foeTipLKnown ? clone::PlaceInView(mine.bones[0].pos, yaw, theirs.weapons[1].tip) : std::array<float, 3>{};
}

void StyleRecorder::Tick(Adapter& adapter, UObject* me, UObject* clone, bool fightLevel, bool online, bool paused, float dt, const std::string& name) {
    if (on_ && writer_->Failed()) { HSM_LOG("clone: writing to Clones/ failed; recording stops"); path_.clear(); on_ = false; }
    if (!on_) return;
    live_ = false;
    if (!fightLevel || !me) {
        if (me_) { Flush(); rig_.Unbind(); foeRig_.Unbind(); }
        me_ = nullptr; foe_ = nullptr; kitSeen_ = false;
        if (!fightLevel) watch_.ForgetLevel();   // the old level's functions go with it
        else watch_.Forget();
        return;
    }
    Hook(adapter, me);
    me_ = me;
    bool toggles = false;   // 26641406 on: Crouch Hold toggles, and a held one rests or dives the fighter, never crouching it as held
    if (crouchFix_ && !GetBool(me, "Is Crouched??", toggles)) {   // crouch_fix, build 24185754: a Crouch Hold the game is not crouching for is let go (hsm_clone.h CrouchCheck)
        VitalsMsg v{};
        const bool held = (input_.buttons() & (1u << uint32_t(Action::CrouchHold))) != 0;
        if (held && adapter.ReadVitals(me, 0, v) && crouchCheck_.Step(true, (v.state & kVitalsStateCrouched) != 0, dt * 1000.f)) {
            input_.OnAction(Action::CrouchHold, false);
            if (crouchLetGo_++ < 5) HSM_LOG("clone: crouch_fix: Crouch Hold was held with your fighter standing for %.1f s: its release never came, so it is let go",
                                           double(clone::kCrouchUnseenMs) / 1000.0);
        } else if (!held) crouchCheck_.Step(false, false, 0);
    }
    const InputFrame f = input_.Take(0);
    const double now = SteadyMs();
    if (now >= nextFoeMs_) { nextFoeMs_ = now + kFindFoeMs; FindFoe(adapter, me, online); }
    const bool foeThere = foe_ && adapter.StillValid(foe_, foeIndex_);
    const bool skip = clone && !recordClones_;   // record_clones=0: nothing while a clone is in, as before pre13
    if (foeThere && !paused && !skip) watch_.Read(me, foe_);   // before the check below: a death is the last event of a fight
    else watch_.Pause();
    if (!foeThere || adapter.IsDead(foe_) || adapter.IsDead(me) || paused || skip) { collector_.Break(); CountNew(); return; }
    if (clone && foe_ == clone && !cloneLogged_) { cloneLogged_ = true; HSM_LOG("clone: recording your fight against the clone too (record_clones=1)"); }
    if (online && !onlineLogged_) { onlineLogged_ = true; HSM_LOG("clone: recording in a Steam lobby too (record_online=0 stops it)"); }
    if (!Open(name)) { on_ = false; return; }
    if (!kitSeen_) {   // once a level: the kit the clone will wear is the one last fought in
        kitSeen_ = true;
        std::vector<uint8_t> kit;
        if (adapter.ExportPassport(kit) && kit != kit_) { kit_ = std::move(kit); Append(clone::EncodeBlock(clone::Block::Kit, kit_.data(), kit_.size())); }
    }
    float sens = 0; bool invert = false;   // the mouse axes are kept before the game scales them: the scale goes with them
    if (adapter.MouseLook(sens, invert)) {
        const clone::LookScale look = clone::MakeLook(sens, invert);
        if (look.known() && !(look == collector_.look())) {
            if (collector_.samples()) Flush();
            collector_.SetLook(look);
            HSM_LOG("clone: recording at mouse sensitivity %.2f%s", look.sens, look.invert ? ", inverted" : "");
        }
    }
    clone::Played p{dt * 1000.f, f.axes, f.buttons, 0, 0};
    if (!adapter.ControlRotation(0, p.yaw, p.pitch)) { collector_.Break(); CountNew(); return; }
    live_ = true;
    seconds_ += double(dt);
    if (collector_.Add(p)) {
        if ((rig_.Willie() == me || rig_.Bind(me)) && (foeRig_.Willie() == foe_ || foeRig_.Bind(foe_))) {
            sync::PoseFrame mine, theirs;
            VitalsMsg mv{}, tv{};
            if (rig_.Read(uint32_t(now), 0, &mine, nullptr) && foeRig_.Read(uint32_t(now), 0, &theirs, nullptr) &&
                adapter.ReadVitals(me, 0, mv) && adapter.ReadVitals(foe_, 0, tv)) {
                if (now >= nextLooseMs_) {
                    nextLooseMs_ = now + kFindLooseMs;
                    const sync::V3 at = mine.bones[0].pos; FVector v{};
                    looseThere_ = adapter.NearestLooseWeapon({at.x, at.y, at.z}, v);
                    loose_ = {v.x, v.y, v.z};
                }
                watch_.ReadArmour(adapter, me, foe_);   // every couple of seconds; an Armour event when it changes
                if (now >= nextTypesMs_) { nextTypesMs_ = now + kReadTypesMs; adapter.ReadForgedTypes(me, forged_); adapter.ReadForgedTypes(foe_, foeForged_); }
                if (now >= nextSeenMs_) {   // what a row cannot hold: the camera lock, the weapons' types, who else is in the fight
                    nextSeenMs_ = now + kSeenMs;
                    seen_ = {};
                    seen_.known = true;
                    bool lock = false;
                    if (UObject* gi = adapter.GameInstance()) GetBool(gi, "Camera Lock On", lock);
                    const double* strength = Field<double>(me, "Lock on Strength");
                    seen_.lockSet = lock; seen_.lockStrength = strength ? float(*strength) : 0.f;
                    seen_.myWeapon = adapter.HeldWeaponType(me); seen_.foeWeapon = adapter.HeldWeaponType(foe_);
                    const int all = SeeOthers(adapter, me, foe_, mine.bones[0].pos, p.yaw, seen_);
                    if (!seenLogged_) {
                        seenLogged_ = true;
                        HSM_LOG("clone: recording the camera lock too (now %s, Lock On Strength %.2f), and the %d other fighters in the fight", lock ? "set" : "not set",
                                double(seen_.lockStrength), all);
                    }
                }
                if (mv.state & kVitalsStateGiveUp) { collector_.GaveUp(); collector_.Break(); }   // the fight is over for me: no style in this
                else {
                    collector_.Row({&mine, &mv, watch_.cover(clone::kMe), forged_}, {&theirs, &tv, watch_.cover(clone::kFoe), foeForged_}, looseThere_ ? &loose_ : nullptr, uint64_t(uint32_t(foeIndex_)));
                    FillSeenV2V3(me, mine, theirs, p.yaw, seen_);
                    collector_.Seen(seen_);
                }
            }
        }
    }
    CountNew();
    if (collector_.samples() >= kFlushSamples) Flush();
}

// ---- clone_seat=1 ----

SeatRecorder::SeatRecorder(const std::string& name) : name_(name), writer_(std::make_unique<RecordWriter>()) {}
SeatRecorder::~SeatRecorder() { Flush(); writer_->Drain(); }

bool SeatRecorder::Open() {
    if (opened_) return !path_.empty();
    opened_ = true;
    CreateDirectoryW(ModFilePath(kDir).c_str(), nullptr);
    const std::wstring dir = ModFilePath((std::wstring(kDir) + L"seat").c_str());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::string stem = clone::FileStem(name_);
    const std::wstring path = dir + L"\\" + Wide(stem) + L".seat.hsmclone";
    const std::vector<uint8_t> header = clone::FileHeader();
    if (FILE* f = _wfopen(path.c_str(), L"r+b")) {   // a later fight goes on the end
        uint8_t got[64] = {};
        const size_t n = std::fread(got, 1, header.size(), f);
        const bool ours = clone::IsFileHeader(got, n);
        const bool ok = !std::ferror(f);
        if (std::fclose(f) || !ok) {
            HSM_LOG("clone: recording could not be verified, recording stopped");
            return false;
        }
        if (!ours) { HSM_LOG("clone_seat: Clones/seat/%s.seat.hsmclone is not a recording of this version; the clone's fight is not kept", stem.c_str()); return false; }
        path_ = path;
        writer_->Resume(path);
    } else {
        if (errno != ENOENT) return false;
        path_ = path;
        std::vector<uint8_t> first = header;
        const std::vector<uint8_t> b = NameBlock(name_ + " (clone seat)");
        first.insert(first.end(), b.begin(), b.end());
        writer_->Post(path_, std::move(first), false);
    }
    HSM_LOG("clone_seat: the clone's own fight goes to Clones/seat/%s.seat.hsmclone (its inputs, both fighters, what it sees, its fight's events)", stem.c_str());
    return true;
}

void SeatRecorder::Break() { collector_.Break(); }

void SeatRecorder::Flush() {
    std::vector<uint8_t> b = collector_.Take();
    if (!on_ || path_.empty() || b.empty()) return;
    writer_->Post(path_, std::move(b), true);
}

void SeatRecorder::Tick(Adapter& a, UObject* me, UObject* foe, const clone::Played& p, const clone::LookScale& look, const float* myCover, const float* foeCover) {
    if (!on_) return;
    if (writer_->Failed()) { HSM_LOG("clone_seat: writing to Clones/seat/ failed; the clone's fight is no longer kept"); on_ = false; return; }
    if (!me || !foe || a.IsDead(me) || a.IsDead(foe)) { collector_.Break(); return; }
    if (!Open()) { on_ = false; return; }
    if (look.known() && !(look == collector_.look())) {
        if (collector_.samples()) Flush();
        collector_.SetLook(look);
    }
    if (collector_.Add(p)) {
        if ((rig_.Willie() == me || rig_.Bind(me)) && (foeRig_.Willie() == foe || foeRig_.Bind(foe))) {
            const double now = SteadyMs();
            sync::PoseFrame mine, theirs;
            VitalsMsg mv{}, tv{};
            if (rig_.Read(uint32_t(now), 0, &mine, nullptr) && foeRig_.Read(uint32_t(now), 0, &theirs, nullptr) && a.ReadVitals(me, 0, mv) && a.ReadVitals(foe, 0, tv)) {
                if (now >= nextLooseMs_) {
                    nextLooseMs_ = now + kFindLooseMs;
                    const sync::V3 at = mine.bones[0].pos; FVector v{};
                    looseThere_ = a.NearestLooseWeapon({at.x, at.y, at.z}, v);
                    loose_ = {v.x, v.y, v.z};
                }
                if (now >= nextTypesMs_) { nextTypesMs_ = now + kReadTypesMs; a.ReadForgedTypes(me, forged_); a.ReadForgedTypes(foe, foeForged_); }
                if (now >= nextSeenMs_) {   // the clone's camera lock is its brain's, not the game's setting: its strength alone
                    nextSeenMs_ = now + kSeenMs;
                    seen_ = {};
                    seen_.known = true;
                    const double* strength = Field<double>(me, "Lock on Strength");
                    seen_.lockStrength = strength ? float(*strength) : 0.f;
                    seen_.myWeapon = a.HeldWeaponType(me); seen_.foeWeapon = a.HeldWeaponType(foe);
                    SeeOthers(a, me, foe, mine.bones[0].pos, p.yaw, seen_);
                }
                if (mv.state & kVitalsStateGiveUp) collector_.Break();
                else {
                    collector_.Row({&mine, &mv, myCover, forged_}, {&theirs, &tv, foeCover, foeForged_}, looseThere_ ? &loose_ : nullptr, uint64_t(uint32_t(ObjectIndex(foe))));
                    FillSeenV2V3(me, mine, theirs, p.yaw, seen_);
                    collector_.Seen(seen_);
                }
            }
        }
    }
    if (collector_.samples() >= kFlushSamples) Flush();
}

}  // namespace hsm::game
