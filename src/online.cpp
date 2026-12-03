#include "online.h"
#include "clone/hsm_clone.h"
#include "clone/hsm_clone_trim.h"
#include "log.h"
#include "net/http_client.h"
#include "util/hsm_sha256.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace fetch {
using hsm::net::Http;
using hsm::net::HttpRequest;
using hsm::net::HttpResponse;
using hsm::net::Wide;

namespace {
constexpr const wchar_t* kAgent = L"Fetch";
constexpr const char* kDefaultUrl = "https://fetch.dudiebug.net";
constexpr uint64_t kMaxRead = 1ull << 30;        // a recording read whole to share it (anything bigger is not one Fetch made)
constexpr int kTries = 3;                        // a piece, a download: tries after a dropped connection
constexpr ULONGLONG kSignInWaitMs = 5 * 60 * 1000;

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

bool ReadAll(const std::wstring& path, std::string& out, uint64_t max) {
    out.clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[1 << 16];
    size_t got;
    bool ok = true;
    while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) {
        if (out.size() + got > max) { ok = false; break; }
        out.append(buf, got);
    }
    std::fclose(f);
    return ok;
}

bool WriteAll(const std::wstring& path, const std::string& data) {
    const std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    if (std::fclose(f) != 0 || !ok) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

uint64_t FileSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return 0;
    return (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}
bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring System32(const wchar_t* dll) {
    wchar_t dir[MAX_PATH];
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return {};
    return std::wstring(dir, n) + L"\\" + dll;
}
FARPROC SystemProc(const wchar_t* dll, const char* name) {
    const std::wstring path = System32(dll);
    HMODULE m = path.empty() ? nullptr : LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    return m ? GetProcAddress(m, name) : nullptr;
}

// Random bytes from the system (advapi32's RtlGenRandom, loaded from System32: no new import).
bool Random(uint8_t* out, size_t n) {
    using Fn = BOOLEAN(WINAPI*)(PVOID, ULONG);
    static Fn fn = reinterpret_cast<Fn>(SystemProc(L"advapi32.dll", "SystemFunction036"));
    return fn && fn(out, ULONG(n));
}

// DPAPI (crypt32, loaded from System32): the token encrypted for this Windows user.
struct Blob { DWORD cbData; BYTE* pbData; };
bool Protect(const std::string& in, std::string& out, bool encrypt) {
    using Fn = BOOL(WINAPI*)(Blob*, LPCWSTR*, Blob*, PVOID, PVOID, DWORD, Blob*);
    using FnU = BOOL(WINAPI*)(Blob*, LPWSTR*, Blob*, PVOID, PVOID, DWORD, Blob*);
    static Fn protect = reinterpret_cast<Fn>(SystemProc(L"crypt32.dll", "CryptProtectData"));
    static FnU unprotect = reinterpret_cast<FnU>(SystemProc(L"crypt32.dll", "CryptUnprotectData"));
    Blob a{DWORD(in.size()), reinterpret_cast<BYTE*>(const_cast<char*>(in.data()))}, b{0, nullptr};
    constexpr DWORD kUiForbidden = 0x1;
    const BOOL ok = encrypt ? (protect && protect(&a, nullptr, nullptr, nullptr, nullptr, kUiForbidden, &b))
                            : (unprotect && unprotect(&a, nullptr, nullptr, nullptr, nullptr, kUiForbidden, &b));
    if (!ok) return false;
    out.assign(reinterpret_cast<char*>(b.pbData), b.cbData);
    SecureZeroMemory(b.pbData, b.cbData);
    LocalFree(b.pbData);
    return true;
}

std::wstring TokenPath() {
    wchar_t* appdata = _wgetenv(L"APPDATA");
    if (!appdata || !*appdata) return {};
    const std::wstring dir = std::wstring(appdata) + L"\\Fetch";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\online.token";
}

bool OpenInBrowser(const std::string& url) {
    using Fn = HINSTANCE(WINAPI*)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
    static Fn fn = reinterpret_cast<Fn>(SystemProc(L"shell32.dll", "ShellExecuteW"));
    return fn && reinterpret_cast<INT_PTR>(fn(nullptr, L"open", Wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

std::string Percent(uint64_t done, uint64_t all) { return std::to_string(all ? unsigned(done * 100 / all) : 0u) + "%"; }

OnlineResult Fail(const std::string& text) {
    OnlineResult r{OnlineResult::Kind::Failed};
    r.text = text;
    return r;
}
}  // namespace

Online::Online(const std::string& url, std::wstring clones) : clones_(std::move(clones)) {
    // https://host[:port], or http:// for a test server on the LAN.
    std::string u = url.empty() ? kDefaultUrl : url;
    while (!u.empty() && u.back() == '/') u.pop_back();
    if (u.rfind("http://", 0) == 0) { secure_ = false; port_ = 80; u = u.substr(7); }
    else if (u.rfind("https://", 0) == 0) u = u.substr(8);
    const size_t colon = u.find(':');
    if (colon != std::string::npos) {
        const int p = std::atoi(u.c_str() + colon + 1);
        if (p > 0 && p < 65536) port_ = uint16_t(p);
        u.resize(colon);
    }
    host_ = Wide(u);
    HSM_LOG("online: the database is %s://%s:%u", secure_ ? "https" : "http", u.c_str(), unsigned(port_));
    worker_ = std::thread([this] { Run(); });
}

Online::~Online() {
    {
        std::lock_guard<std::mutex> l(m_);
        stop_ = true;
        jobs_.clear();
    }
    cancel_ = true;
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void Online::Queue(const char* tag, Job j) {
    {
        std::lock_guard<std::mutex> l(m_);
        // A newer List, Me or the same photo replaces one still waiting.
        if (tag[0]) for (auto& q : jobs_) if (q.first == tag) { q.second = std::move(j); return; }
        jobs_.emplace_back(tag, std::move(j));
    }
    cv_.notify_one();
}

void Online::Run() {
    LoadShared();
    if (LoadToken()) {
        signedIn_ = true;
        Me();   // checks the token is still good, and fills the status strip
    }
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stop_ || !jobs_.empty(); });
            if (stop_) return;
            j = std::move(jobs_.front().second);
            jobs_.pop_front();
            busy_ = true;
        }
        cancel_ = false;
        j();
        SetProgress("");
        busy_ = false;
    }
}

void Online::Done(OnlineResult r) {
    if (r.kind == OnlineResult::Kind::Failed) HSM_LOG("online: %s%s", quiet_ ? "keep it updated: " : "", r.text.c_str());
    if (quiet_ && (r.kind == OnlineResult::Kind::Failed || r.kind == OnlineResult::Kind::TrimAsk)) return;
    std::lock_guard<std::mutex> l(m_);
    results_.push_back(std::move(r));
}

bool Online::Poll(OnlineResult& out) {
    std::lock_guard<std::mutex> l(m_);
    if (results_.empty()) return false;
    out = std::move(results_.front());
    results_.pop_front();
    return true;
}

void Online::SetProgress(const std::string& s) { std::lock_guard<std::mutex> l(m_); progress_ = s; }
std::string Online::Progress() const { std::lock_guard<std::mutex> l(const_cast<std::mutex&>(m_)); return progress_; }
void Online::Cancel() { cancel_ = true; }

Online::Reply Online::Call(const std::wstring& method, const std::string& path, const std::string& body, bool auth,
                           const std::string& extraHeaders, unsigned timeoutMs, const std::function<bool(const char*, size_t)>& sink) {
    HttpRequest q;
    q.method = method;
    q.host = host_;
    q.port = port_;
    q.secure = secure_;
    q.path = Wide(path);
    q.agent = kAgent;
    q.body = body;
    q.timeoutMs = timeoutMs;
    q.maxBody = 2u << 20;   // JSON answers and a photo (1 MB at most)
    q.sink = sink;
    std::string h = extraHeaders;
    if (auth && !token_.empty()) h += "Authorization: Bearer " + token_ + "\r\n";
    if (!body.empty() && h.find("Content-Type") == std::string::npos) h += "Content-Type: application/json\r\n";
    if (!h.empty() && h.size() >= 2) h.resize(h.size() - 2);
    q.headers = Wide(h);
    HttpResponse r = Http(q);
    // Nothing went out (a connection that failed to open): once more after a second, as safe for a POST as for a GET.
    // Seen once in 22 calls against fetch.dudiebug.net (an Unlike).
    if (r.fail != HttpResponse::Fail::None && !r.sent && !cancel_.load()) {
        Sleep(1000);
        r = Http(q);
    }
    Reply out;
    out.reached = r.fail == HttpResponse::Fail::None;
    out.status = out.reached ? r.status : 0;
    out.sent = r.sent;
    out.complete = r.complete;
    out.body = r.body;
    if (out.status == 401 && auth && !token_.empty()) {   // the token was dropped on the server (or the account banned)
        DropToken();
        HSM_LOG("online: the server no longer takes this sign-in; signed out");
    }
    return out;
}

// A 2xx JSON answer read into j; anything else into fail (the server's words, or a plain one).
bool Online::Json(const Reply& r, online::Json& j, OnlineResult& fail) {
    if (r.status >= 200 && r.status < 300 && r.complete && online::ParseJson(r.body, j)) return true;
    fail = Fail(r.status >= 200 && r.status < 300 ? "The server's answer could not be read" : online::ErrorOf(int(r.status), r.body));
    return false;
}

bool Online::Need(OnlineResult& fail) {
    if (!token_.empty()) return true;
    fail = Fail("Sign in with Steam first");
    return false;
}

bool Online::EnsureInfo(OnlineResult& fail) {
    if (haveInfo_) return true;
    online::Json j;
    if (!Json(Call(L"GET", "/v1/info"), j, fail)) return false;
    if (!online::ParseInfo(j, info_)) { fail = Fail("The server's answer could not be read"); return false; }
    haveInfo_ = true;
    return true;
}

// ---- the calls (game thread: queue a job) ----

void Online::Info() {
    Queue("info", [this] {
        OnlineResult fail;
        if (!EnsureInfo(fail)) return Done(fail);
        OnlineResult r{OnlineResult::Kind::Info};
        r.ok = true;
        r.info = info_;
        Done(std::move(r));
    });
}

void Online::List(const std::string& sort, const std::string& weapon, const std::string& tag, const std::string& query, uint32_t page) {
    std::string path = "/v1/recordings?sort=" + online::UrlEncode(sort.empty() ? "new" : sort) + "&page=" + std::to_string(page);
    if (!weapon.empty()) path += "&weapon=" + online::UrlEncode(weapon);
    if (!tag.empty()) path += "&tag=" + online::UrlEncode(tag);
    if (!query.empty()) path += "&q=" + online::UrlEncode(query);
    Queue("list", [this, path] {
        OnlineResult r{OnlineResult::Kind::List}, fail;
        online::Json j;
        if (!Json(Call(L"GET", path, "", true), j, fail)) return Done(fail);
        if (!online::ParseCards(j, r.cards, &r.more)) return Done(Fail("The server's answer could not be read"));
        r.ok = true;
        Done(std::move(r));
    });
}

void Online::Me() {
    Queue("me", [this] {
        OnlineResult fail;
        if (!Need(fail)) return;
        online::Json j;
        const Reply rep = Call(L"GET", "/v1/me", "", true);
        if (rep.status == 401) { signedIn_ = false; Done(OnlineResult{OnlineResult::Kind::SignedOut, true, "Signed out: sign in again"}); return; }
        if (!Json(rep, j, fail)) return Done(fail);
        OnlineResult r{OnlineResult::Kind::Me};
        if (!online::ParseMe(j, r.me)) return Done(Fail("The server's answer could not be read"));
        r.cards = r.me.recordings;
        r.ok = true;
        signedIn_ = true;
        Done(std::move(r));
    });
}

void Online::Get(const online::Card& c) { Queue("", [this, c] { DoGet(c); }); }

void Online::Like(const std::string& id, bool on) {
    Queue("", [this, id, on] {
        OnlineResult fail;
        if (!Need(fail)) return Done(fail);
        online::Json j;
        if (!Json(Call(on ? L"POST" : L"DELETE", "/v1/recordings/" + id + "/like", "", true), j, fail)) return Done(fail);
        OnlineResult r{OnlineResult::Kind::Liked};
        if (!online::ParseCard(j, r.card)) return Done(Fail("The server's answer could not be read"));
        r.ok = true;
        Done(std::move(r));
    });
}

void Online::Report(const std::string& id, const std::string& reason) {
    Queue("", [this, id, reason] {
        OnlineResult fail;
        if (!Need(fail)) return Done(fail);
        online::Json j;
        if (!Json(Call(L"POST", "/v1/recordings/" + id + "/report", "{\"reason\": " + online::JsonQuote(reason) + "}", true), j, fail))
            return Done(fail);
        HSM_LOG("online: reported %s (%s)", id.c_str(), reason.c_str());
        Done(OnlineResult{OnlineResult::Kind::Reported, true, "Thanks: the report went in"});
    });
}

void Online::Remove(const std::string& id) {
    Queue("", [this, id] {
        OnlineResult fail;
        if (!Need(fail)) return Done(fail);
        online::Json j;
        if (!Json(Call(L"DELETE", "/v1/recordings/" + id, "", true), j, fail)) return Done(fail);
        HSM_LOG("online: removed %s", id.c_str());
        if (online::DropShared(shared_, id)) SaveShared();
        OnlineResult r{OnlineResult::Kind::Removed, true, "It is not shared any more"};
        r.card.id = id;
        Done(std::move(r));
    });
}

void Online::Share(const ShareRequest& s) { Queue("", [this, s] { DoShare(s); }); }
std::string Online::SignIn() {
    uint8_t raw[18];
    std::string nonce;
    if (Random(raw, sizeof raw)) {
        static const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        for (uint8_t b : raw) nonce.push_back(kAlphabet[b & 63]);
    }
    Queue("signin", [this, nonce] { DoSignIn(nonce); });
    return nonce.empty() ? std::string() : online::SignInCode(nonce);
}
void Online::Photo(const std::string& id, int64_t updated) {
    Queue(("photo:" + id).c_str(), [this, id, updated] { DoPhoto(id, updated); });
}

void Online::AutoUpdate() {
    Queue("auto", [this] {
        if (token_.empty()) return;
        const int64_t now = int64_t(time(nullptr));
        for (const online::Shared& e : std::vector<online::Shared>(shared_)) {
            const uint64_t size = FileSize(clones_ + Wide(e.recording) + L".hsmclone");
            if (!online::UpdateDue(e, size, now)) continue;
            HSM_LOG("online: keep it updated: %s has grown (%llu -> %llu bytes); sharing it again over %s", e.recording.c_str(),
                    (unsigned long long)e.size, (unsigned long long)size, e.id.c_str());
            // Tried now, whatever comes of it: a failing one waits the gap again instead of using up the day's uploads.
            for (online::Shared& o : shared_) if (o.id == e.id) o.at = now;
            SaveShared();
            // Still there? (an upload opened for a listing removed meanwhile would count against the day's uploads)
            const Reply there = Call(L"GET", "/v1/recordings/" + e.id, "", true);
            if (there.status == 404) {
                if (online::DropShared(shared_, e.id)) SaveShared();
                HSM_LOG("online: keep it updated: %s is gone from the server; no longer updated", e.id.c_str());
                continue;
            }
            ShareRequest s;
            s.recording = e.recording;
            s.name = e.name;
            s.description = e.description;
            s.tags = e.tags;
            s.trimOk = true;          // ticking the box said yes to leaving the oldest fights out
            s.replace = e.id;
            s.autoUpdate = true;
            s.automatic = true;
            quiet_ = true;
            DoShare(s);
            quiet_ = false;
            if (cancel_ || token_.empty()) return;
        }
    });
}

void Online::SetAutoUpdate(const std::string& id, bool on) {
    Queue("", [this, id, on] {
        for (online::Shared& e : shared_)
            if (e.id == id) {
                e.autoUpdate = on;
                SaveShared();
                HSM_LOG("online: keep it updated %s for %s", on ? "on" : "off", id.c_str());
                Done(OnlineResult{OnlineResult::Kind::AutoSet, true, on ? "It will be kept updated" : "It will stay as it is now"});
                return;
            }
        Done(Fail("That listing was not shared from this PC"));
    });
}

std::vector<online::Shared> Online::SharedList() const {
    std::lock_guard<std::mutex> l(const_cast<std::mutex&>(m_));
    return sharedCopy_;
}

void Online::LoadShared() {
    std::string text;
    if (ReadAll(clones_ + L"online\\shared.txt", text, 4u << 20)) shared_ = online::ParseSharedFile(text);
    std::lock_guard<std::mutex> l(m_);
    sharedCopy_ = shared_;
}

void Online::SaveShared() {
    CreateDirectoryW(clones_.c_str(), nullptr);
    CreateDirectoryW((clones_ + L"online").c_str(), nullptr);
    if (!WriteAll(clones_ + L"online\\shared.txt", online::FormatSharedFile(shared_))) HSM_LOG("online: Clones/online/shared.txt cannot be written");
    std::lock_guard<std::mutex> l(m_);
    sharedCopy_ = shared_;
}

void Online::SignOut() {
    Queue("", [this] {
        DropToken();
        HSM_LOG("online: signed out");
        Done(OnlineResult{OnlineResult::Kind::SignedOut, true, "Signed out"});
    });
}

// ---- the worker's jobs ----

void Online::DoGet(online::Card c) {
    const std::wstring dir = clones_ + L"online\\", partialDir = dir + L"partial\\";
    CreateDirectoryW(clones_.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW(partialDir.c_str(), nullptr);
    const std::wstring part = partialDir + Wide(c.id);
    const std::string label = c.name.size() > 24 ? c.name.substr(0, 24) : c.name;
    HSM_LOG("online: getting %s \"%s\" (%llu bytes)", c.id.c_str(), c.name.c_str(), (unsigned long long)c.size);
    uint64_t have = FileSize(part);
    if (have > c.size) { DeleteFileW(part.c_str()); have = 0; }
    for (int tryNo = 0; have < c.size && tryNo < kTries; ++tryNo) {
        if (cancel_) break;
        FILE* f = _wfopen(part.c_str(), have ? L"ab" : L"wb");
        if (!f) return Done(Fail("Clones/online cannot be written to"));
        uint64_t got = have;
        auto sink = [&](const char* d, size_t n) {
            if (cancel_ || got + n > c.size) return false;
            if (std::fwrite(d, 1, n, f) != n) return false;
            got += n;
            SetProgress("Getting " + label + ": " + Percent(got, c.size));
            return true;
        };
        const std::string range = have ? "Range: bytes=" + std::to_string(have) + "-\r\n" : "";
        const Reply rep = Call(L"GET", "/v1/recordings/" + c.id + "/file", "", true, range, 60000, sink);
        std::fclose(f);
        if (rep.status == 200 && have) { DeleteFileW(part.c_str()); have = 0; continue; }   // the range was not kept: start again
        have = FileSize(part);
        if (rep.status == 404 || rep.status == 429) { DeleteFileW(part.c_str()); return Done(Fail(online::ErrorOf(int(rep.status), rep.body))); }
        if (rep.reached && rep.status != 200 && rep.status != 206 && rep.status != 416) return Done(Fail(online::ErrorOf(int(rep.status), rep.body)));
        if (rep.reached) tryNo = -1 + (have < c.size ? 1 : 0);   // a piece came: the tries start again
    }
    if (cancel_) return Done(Fail("The download stopped; Get it again to go on"));
    if (have != c.size) return Done(Fail("The download did not finish; Get it again to go on"));
    std::string data;
    if (!ReadAll(part, data, c.size)) return Done(Fail("The download cannot be read back"));
    const auto* d = reinterpret_cast<const uint8_t*>(data.data());
    if (hsm::Sha256Hex(hsm::Sha256Of(d, data.size())) != c.sha256 || !hsm::clone::IsFileHeader(d, data.size())) {
        DeleteFileW(part.c_str());
        return Done(Fail("The download was damaged on the way; Get it again"));
    }
    const std::string name = online::DownloadName(c, [&](const std::string& n) {
        const std::wstring stem = clones_ + Wide(n);
        return Exists(stem + L".hsmclone") || Exists(stem + L".hsmmodel") || Exists(stem + L".hsmpack");
    });
    const std::wstring to = clones_ + Wide(name) + L".hsmclone";
    if (!MoveFileExW(part.c_str(), to.c_str(), 0)) return Done(Fail("It could not be put in Clones"));
    HSM_LOG("online: got %s as Clones\\%s.hsmclone", c.id.c_str(), name.c_str());
    OnlineResult r{OnlineResult::Kind::Got, true, "\"" + name + "\" is in your clones now"};
    r.card = c;
    r.name = name;
    Done(std::move(r));
}

void Online::DoShare(ShareRequest s) {
    OnlineResult fail;
    if (!Need(fail) || !EnsureInfo(fail)) return Done(fail);
    std::string data;
    const std::wstring path = clones_ + Wide(s.recording) + L".hsmclone";
    if (!ReadAll(path, data, kMaxRead)) return Done(Fail("\"" + s.recording + "\" cannot be read"));
    const auto* d = reinterpret_cast<const uint8_t*>(data.data());
    if (!hsm::clone::IsFileHeader(d, data.size())) return Done(Fail("\"" + s.recording + "\" is not a Fetch recording"));
    const uint64_t localSize = data.size();
    if (data.size() > info_.maxUpload) {
        std::vector<uint8_t> cut;
        const hsm::clone::TrimResult t = hsm::clone::TrimToSize(d, data.size(), info_.maxUpload, cut);
        if (!t.ok) return Done(Fail("It cannot be shared: " + t.why));
        // Packing alone made it fit (an unpacked recording): every play goes, so there is nothing to ask.
        if (!s.trimOk && t.dropped > 0) {
            OnlineResult r{OnlineResult::Kind::TrimAsk, true, online::TrimQuestion(data.size(), t.dropped, t.plays, info_.maxUpload)};
            r.name = s.recording;
            r.dropped = t.dropped;
            r.plays = t.plays;
            r.size = data.size();
            return Done(std::move(r));
        }
        if (t.dropped > 0)
            HSM_LOG("online: sharing %s without its %u oldest of %u plays (%llu of %llu bytes)", s.recording.c_str(), t.dropped, t.plays,
                    (unsigned long long)cut.size(), (unsigned long long)data.size());
        else
            HSM_LOG("online: sharing %s packed to fit, all %u plays (%llu of %llu bytes)", s.recording.c_str(), t.plays,
                    (unsigned long long)cut.size(), (unsigned long long)data.size());
        data.assign(reinterpret_cast<const char*>(cut.data()), cut.size());
        d = reinterpret_cast<const uint8_t*>(data.data());
    }
    const uint64_t size = data.size();
    const std::string sha = hsm::Sha256Hex(hsm::Sha256Of(d, data.size()));
    std::string tags = "[";
    for (size_t i = 0; i < s.tags.size(); ++i) tags += (i ? ", " : "") + online::JsonQuote(s.tags[i]);
    tags += "]";
    const std::string open = "{\"name\": " + online::JsonQuote(s.name) + ", \"description\": " + online::JsonQuote(s.description) +
                             ", \"tags\": " + tags + ", \"size\": " + std::to_string(size) + ", \"sha256\": \"" + sha + "\"}";
    online::Json j;
    if (!Json(Call(L"POST", "/v1/uploads", open, true), j, fail)) return Done(fail);
    const std::string uid = j.text("id");
    uint64_t piece = online::Count(j.number("piece"));
    if (piece < 4096 || piece > info_.piece) piece = info_.piece;
    if (uid.empty() || uid.size() > 64) return Done(Fail("The server's answer could not be read"));
    const std::string label = s.name.size() > 24 ? s.name.substr(0, 24) : s.name;
    HSM_LOG("online: sharing %s as \"%s\" (%llu bytes, upload %s)", s.recording.c_str(), s.name.c_str(), (unsigned long long)size, uid.c_str());
    uint64_t at = 0;
    int tries = 0;
    while (at < size) {
        if (cancel_) return Done(Fail("The share stopped"));
        SetProgress("Sharing " + label + ": " + Percent(at, size));
        const uint64_t n = online::PieceLength(size, at, piece);
        const Reply rep = Call(L"PUT", "/v1/uploads/" + uid + "?offset=" + std::to_string(at), data.substr(size_t(at), size_t(n)), true,
                               "Content-Type: application/octet-stream\r\n", 120000);
        online::Json pj;
        if (rep.status == 200 && online::ParseJson(rep.body, pj)) { at = online::Count(pj.number("received")); tries = 0; continue; }
        if (rep.reached && rep.status != 409 && rep.status < 500) return Done(Fail(online::ErrorOf(int(rep.status), rep.body)));
        if (++tries > kTries) return Done(Fail("The share stopped: the connection kept dropping. Try again later."));
        // Where to go on: the server says what it has.
        online::Json sj;
        const Reply st = Call(L"GET", "/v1/uploads/" + uid, "", true);
        if (st.status == 200 && online::ParseJson(st.body, sj)) at = online::Count(sj.number("received"));
        else if (st.reached && st.status != 0 && st.status < 500) return Done(Fail(online::ErrorOf(int(st.status), st.body)));
        if (at > size) at = 0;
    }
    SetProgress("Sharing " + label + ": checking");
    const std::string fin = "/v1/uploads/" + uid + "/finish" + (s.replace.empty() ? "" : "?replace=" + online::UrlEncode(s.replace));
    const Reply done = Call(L"POST", fin, "", true, "", 120000);
    online::Json cj;
    if (done.status == 409 && online::ParseJson(done.body, cj) && !cj.text("same_as").empty()) {
        OnlineResult r = Fail(cj.text("error", "You shared this already"));
        r.sameAs = cj.text("same_as");
        r.name = s.recording;
        return Done(std::move(r));
    }
    if (!Json(done, cj, fail)) {
        if (s.automatic && (done.status == 404 || done.status == 403) && online::DropShared(shared_, s.replace)) {
            SaveShared();
            HSM_LOG("online: keep it updated: %s is gone from the server; no longer updated", s.replace.c_str());
        }
        return Done(fail);
    }
    OnlineResult r{OnlineResult::Kind::Shared, true, "\"" + s.name + "\" is shared"};
    if (!online::ParseCard(cj, r.card)) return Done(Fail("The server's answer could not be read"));
    r.name = s.recording;
    HSM_LOG("online: shared %s as %s", s.recording.c_str(), r.card.id.c_str());
    {
        online::Shared e;
        e.id = r.card.id;
        e.recording = s.recording;
        e.name = s.name;
        e.description = s.description;
        e.tags = s.tags;
        e.autoUpdate = s.autoUpdate;
        e.size = localSize;
        e.at = int64_t(time(nullptr));
        online::PutShared(shared_, e);
        SaveShared();
    }
    if (s.automatic) r.text = "\"" + s.name + "\" was updated online";
    if (!s.photo.empty()) {
        SetProgress("Sharing " + label + ": the photo");
        const Reply ph = Call(L"PUT", "/v1/recordings/" + r.card.id + "/photo", s.photo, true, "Content-Type: image/png\r\n");
        online::Json pj;
        if (ph.status == 200 && online::ParseJson(ph.body, pj) && online::ParseCard(pj, r.card)) {
            const std::wstring dir = clones_ + L"online\\photos\\";
            CreateDirectoryW((clones_ + L"online").c_str(), nullptr);
            CreateDirectoryW(dir.c_str(), nullptr);
            WriteAll(dir + Wide(r.card.id + "-" + std::to_string(r.card.updated)) + L".png", s.photo);
        } else {
            r.text += ", but its photo did not go up: " + online::ErrorOf(int(ph.status), ph.body);
            HSM_LOG("online: the photo for %s did not go up (%u)", r.card.id.c_str(), ph.status);
        }
    }
    Done(std::move(r));
}

void Online::DoPhoto(std::string id, int64_t updated) {
    OnlineResult r{OnlineResult::Kind::Photo};
    r.id = id;
    const std::wstring dir = clones_ + L"online\\photos\\";
    const std::wstring file = dir + Wide(id + "-" + std::to_string(updated)) + L".png";
    if (ReadAll(file, r.png, 4u << 20) && !r.png.empty()) { r.ok = true; return Done(std::move(r)); }
    const Reply rep = Call(L"GET", "/v1/recordings/" + id + "/photo");
    if (rep.status == 200 && rep.complete && rep.body.size() > 8 && rep.body.compare(0, 4, "\x89PNG") == 0) {
        r.png = rep.body;
        r.ok = true;
        CreateDirectoryW((clones_ + L"online").c_str(), nullptr);
        CreateDirectoryW(dir.c_str(), nullptr);
        WriteAll(file, r.png);
    } else {
        r.png.clear();
    }
    Done(std::move(r));
}

void Online::DoSignIn(const std::string& nonce) {
    if (nonce.empty()) return Done(Fail("Sign-in could not start (no random numbers)"));
    const std::string base = std::string(secure_ ? "https://" : "http://") + Narrow(host_) +
                             ((secure_ && port_ == 443) || (!secure_ && port_ == 80) ? "" : ":" + std::to_string(port_));
    if (!OpenInBrowser(base + "/v1/auth/openid/start?nonce=" + nonce)) return Done(Fail("Your browser could not be opened"));
    HSM_LOG("online: sign-in: Steam's page opened in the browser; waiting (code %s)", online::SignInCode(nonce).c_str());
    const ULONGLONG until = GetTickCount64() + kSignInWaitMs;
    while (GetTickCount64() < until) {
        for (int i = 0; i < 20 && !cancel_; ++i) Sleep(100);
        if (cancel_) return Done(Fail("Sign-in stopped"));
        {
            std::lock_guard<std::mutex> l(m_);
            if (stop_) return;
        }
        const Reply rep = Call(L"GET", "/v1/auth/poll?nonce=" + nonce);
        online::Json j;
        if (rep.status != 200 || !online::ParseJson(rep.body, j)) continue;
        const std::string token = j.text("token");
        if (token.empty()) continue;
        SaveToken(token);
        online::Json mj;
        OnlineResult r{OnlineResult::Kind::SignedIn, true, "Signed in"};
        if (Json(Call(L"GET", "/v1/me", "", true), mj, r) && online::ParseMe(mj, r.me)) r.cards = r.me.recordings;
        r.kind = OnlineResult::Kind::SignedIn;
        r.ok = true;
        r.text = r.me.persona.empty() ? "Signed in" : "Signed in as " + r.me.persona;
        signedIn_ = true;
        HSM_LOG("online: signed in");
        return Done(std::move(r));
    }
    Done(Fail("Sign-in timed out: nothing came back from Steam in 5 minutes"));
}

bool Online::LoadToken() {
    const std::wstring path = TokenPath();
    std::string sealed, plain;
    if (path.empty() || !ReadAll(path, sealed, 4096) || sealed.empty()) return false;
    if (!Protect(sealed, plain, false) || plain.empty() || plain.size() > 256) {
        HSM_LOG("online: the saved sign-in cannot be read on this Windows account; sign in again");
        return false;
    }
    token_ = plain;
    return true;
}

void Online::SaveToken(const std::string& t) {
    token_ = t;
    const std::wstring path = TokenPath();
    std::string sealed;
    if (path.empty() || !Protect(t, sealed, true) || !WriteAll(path, sealed))
        HSM_LOG("online: the sign-in could not be saved; it lasts until the game closes");
}

void Online::DropToken() {
    token_.clear();
    signedIn_ = false;
    const std::wstring path = TokenPath();
    if (!path.empty()) DeleteFileW(path.c_str());
}

}  // namespace fetch
