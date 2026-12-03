// The online recording database (fetch.dudiebug.net, online_db=1): browse other players' recordings, get one into Clones/,
// share one of your own, like and report. One worker thread does every request, so the game thread never waits on the network;
// what it finds comes back through Poll(), drained on the game tick. The pure part (JSON, cards, names) is
// shared/clone/hsm_online.h; the server is services/fetchdb.
//
// Signing in is Steam's own sign-in page in the default browser (OpenID): the token it gives is kept, encrypted for this Windows
// user (DPAPI), in %APPDATA%\Fetch\online.token, never in Fetch.ini and never logged. Browsing and getting need no sign-in.
#pragma once
#include "clone/hsm_online.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fetch {

namespace online = hsm::clone::online;

struct OnlineResult {
    enum class Kind : uint8_t { Info, List, Me, Got, Liked, Reported, Removed, Shared, TrimAsk, SignedIn, SignedOut, Photo, AutoSet, Failed };
    Kind kind;
    bool ok = false;
    std::string text;                     // for the player: what happened, or the server's refusal word for word
    std::vector<online::Card> cards;      // List, Me (the player's own)
    bool more = false;                    // List: there is a next page
    online::Info info;                    // Info
    online::Me me;                        // Me, SignedIn
    online::Card card;                    // Got, Liked, Shared, Removed
    std::string name;                     // Got: the name in Clones/ (no .hsmclone); TrimAsk, Shared: the recording shared
    uint32_t dropped = 0, plays = 0;      // TrimAsk: plays left out of the shared copy, of all
    uint64_t size = 0;                    // TrimAsk: the recording's size
    std::string sameAs;                   // Failed on a Share: a listing of theirs holds these plays already (Share again with replace)
    std::string id, png;                  // Photo: the listing and its photo (empty: none, or it could not be had)

    OnlineResult(Kind k = Kind::Failed, bool good = false, std::string t = {}) : kind(k), ok(good), text(std::move(t)) {}
};

struct ShareRequest {
    std::string recording;                // its name in Clones/, without .hsmclone
    std::string name, description;        // the listing's
    std::vector<std::string> tags;
    bool trimOk = false;                  // the player said yes to sharing it without its oldest plays
    std::string replace;                  // a listing of theirs to update (after "already yours")
    std::string photo;                    // the photo of their fighter (PNG), sent once the listing is made; empty: none
    bool autoUpdate = false;              // "Keep it updated": shared again over this listing as the recording grows
    bool automatic = false;               // this is such an update (no menu asked for it)
};

class Online {
public:
    // url: online_db_url= (empty: https://fetch.dudiebug.net). clones: the Clones folder, ending in a backslash.
    Online(const std::string& url, std::wstring clones);
    ~Online();

    // Game thread. Each queues a job for the worker; a newer List or Me replaces one still waiting.
    void Info();
    void List(const std::string& sort, const std::string& weapon, const std::string& tag, const std::string& query, uint32_t page);
    void Me();
    void Get(const online::Card& c);
    void Like(const std::string& id, bool on);
    void Report(const std::string& id, const std::string& reason);
    void Remove(const std::string& id);
    void Photo(const std::string& id, int64_t updated);   // a listing's photo: from the cache in Clones/online/photos, else the server
    void Share(const ShareRequest& r);
    // Opens the browser, then waits up to 5 minutes for the sign-in. Returns the code to show while it waits (empty: it could
    // not start, and the failure arrives as a result).
    std::string SignIn();
    // Keep it updated: each listing with the box ticked whose recording has grown is shared again (at most every 6 hours).
    // Mod calls it as the game starts and every so often; it does nothing signed out.
    void AutoUpdate();
    void SetAutoUpdate(const std::string& id, bool on);
    std::vector<online::Shared> SharedList() const;   // what this PC has shared (Clones/online/shared.txt)
    void SignOut();
    void Cancel();                        // the download, upload or sign-in under way stops at its next step

    bool Poll(OnlineResult& out);         // game thread: one result at a time
    bool SignedIn() const { return signedIn_.load(); }
    bool Busy() const { return busy_.load(); }
    std::string Progress() const;         // "Getting Dudie: 45%", or empty

private:
    using Job = std::function<void()>;
    void Queue(const char* tag, Job j);
    void Run();
    void Done(OnlineResult r);
    void SetProgress(const std::string& s);

    // Worker thread.
    struct Reply { unsigned status = 0; bool sent = false, complete = false; std::string body; bool reached = false; };
    Reply Call(const std::wstring& method, const std::string& path, const std::string& body = "", bool auth = false,
               const std::string& extraHeaders = "", unsigned timeoutMs = 20000,
               const std::function<bool(const char*, size_t)>& sink = nullptr);
    bool Json(const Reply& r, online::Json& j, OnlineResult& fail);
    void DoGet(online::Card c);
    void DoShare(ShareRequest s);
    void DoSignIn(const std::string& nonce);
    void DoPhoto(std::string id, int64_t updated);
    bool Need(OnlineResult& fail);
    bool EnsureInfo(OnlineResult& fail);
    void LoadShared();
    void SaveShared();                    // worker thread: the list to shared.txt and to sharedCopy_
    bool LoadToken();
    void SaveToken(const std::string& t);
    void DropToken();

    std::wstring host_;
    uint16_t port_ = 443;
    bool secure_ = true;
    std::wstring clones_;
    std::string token_;                   // worker thread only
    online::Info info_;                   // worker thread only: the last /v1/info
    bool haveInfo_ = false;
    bool quiet_ = false;                  // worker thread: an automatic update runs; its failures are only logged
    std::vector<online::Shared> shared_;  // worker thread only
    std::vector<online::Shared> sharedCopy_;   // under m_, for the menu

    std::thread worker_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::pair<std::string, Job>> jobs_;
    std::deque<OnlineResult> results_;
    std::string progress_;
    bool stop_ = false;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> signedIn_{false};
    std::atomic<bool> busy_{false};
};

}  // namespace fetch
