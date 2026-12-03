// The Fetch menu's ONLINE tab (online_db=1): what its keys and clicks do and what it shows, with no engine and no network.
// The game side (client/Fetch: mod.cpp, ui/fetch_menu.cpp) asks the server what an OnlineAct says, gives the answers back
// (SetCards, SetMe, ...) and draws the OnlinePage.
//
// Pages:
//   Browse  a toolbar (Sort, Share, My shared, Sign in) over the players' recordings as photo tiles, five across, two rows
//           shown; Down past the last row loads the next page.
//   Card    one listing: Get it, Like, Report..., and on one's own Keep it updated and Remove.
//   Report  four reasons.
//   Share   recording, name, description, tags, Keep it updated, Take photo, Share.
//   Tags    the fixed tags, three at most.
//   Trim    "this recording is over 100 MB: share it without its oldest fights?"
//   Wait    sign-in in the browser, or anything else under way; Esc cancels.
// Photo mode (photo()): the menu hides, Enter takes the shot, Esc keeps the last one.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "hsm_fetch_menu.h"
#include "hsm_online.h"

namespace hsm::clone::online {

constexpr int kTilesAcross = 5, kTileRows = 2, kTilesShown = kTilesAcross * kTileRows;
constexpr int kTools = 4;                     // Sort, Share, My shared, Sign in
constexpr size_t kMaxDescription = 200;
constexpr size_t kMaxTagsDefault = 3;
constexpr int kListShown = 8;                 // the Tags and Mine pages' lines at once (they scroll)
inline const char* const kSorts[3] = {"new", "top", "downloads"};
inline const char* const kSortNames[3] = {"Newest", "Most liked", "Most gotten"};
inline const char* const kReasons[4] = {"Offensive name or text", "Offensive photo", "Cheating or broken recording", "Other"};

enum class OnlineView : uint8_t { Browse, Card, Report, Share, Tags, Trim, Wait, Mine };

// What the game side is asked to do; the details are read from the menu (card(), share(), reason()).
enum class OnlineAct : uint8_t {
    None, List, More, Open, Get, Like, Report, Share, TrimYes, SignIn, SignOut, Remove, AutoSet, Photo, TakePhoto, Cancel, Me,
};

struct Tile {
    std::string id, name, uploader, band, likes;
    int64_t updated = 0;
    bool photo = false, chosen = false, mine = false, liked = false, modded = false;
    int index = -1;   // in the cards
};

struct OnlinePage {
    OnlineView view = OnlineView::Browse;
    std::string title, info, description;     // Card: its title, detail and description; others: the page's title
    std::vector<std::string> tools;           // Browse: the toolbar's buttons
    int toolChosen = -1;
    std::vector<Tile> tiles;                  // Browse
    bool more = false, empty = false;         // Browse: a next page waits; nothing listed
    std::string photoId;                      // Card: the listing whose photo to show ("" none)
    int64_t photoUpdated = 0;
    std::vector<MenuLine> lines;              // Card, Report, Share, Tags, Trim, Wait, Mine
    std::string status;                       // the strip: signed in as, storage, what is under way
};

// The text being typed into one of the Share page's fields.
class FreeEntry {
public:
    bool on() const { return on_; }
    const std::string& text() const { return text_; }
    void Begin(const std::string& prefill, size_t limit) { on_ = true; limit_ = limit; text_ = prefill.substr(0, limit); }
    bool Add(char c) {
        if (!on_ || text_.size() >= limit_ || c < 0x20 || c > 0x7E) return false;
        if (c == ' ' && text_.empty()) return false;
        text_.push_back(c);
        return true;
    }
    void Back() { if (on_ && !text_.empty()) text_.pop_back(); }
    void End() { on_ = false; while (!text_.empty() && text_.back() == ' ') text_.pop_back(); }
    void Cancel() { on_ = false; }
private:
    bool on_ = false;
    size_t limit_ = 0;
    std::string text_;
};

struct ShareForm {
    std::string recording;                    // in Clones/, as MenuLists::recordings
    std::string name, description;
    std::vector<std::string> tags;
    bool autoUpdate = false;
    std::string replace;                      // a listing of theirs to update in its place
    bool photo = false;                       // a photo is taken (the game side keeps the PNG)
};

class OnlineMenu {
public:
    enum Line : int { LRecording, LName, LDescription, LTags, LAuto, LPhoto, LShare, LBack, kShareLines };

    OnlineView view() const { return view_; }
    bool typing() const { return entry_.on(); }
    bool photo() const { return photoMode_; }
    bool signedIn() const { return signedIn_; }
    const std::string& note() const { return note_; }
    void Say(std::string s) { note_ = std::move(s); }

    // The answers.
    void SetInfo(const Info& i) { info_ = i; }
    void SetCards(const std::vector<Card>& cards, bool more, bool append) {
        if (!append) { cards_.clear(); cur_ = 0; top_ = 0; }
        for (const Card& c : cards) {
            bool dup = false;
            for (const Card& h : cards_) dup = dup || h.id == c.id;
            if (!dup) cards_.push_back(c);
        }
        more_ = more;
        loading_ = false;
        if (cur_ >= int(cards_.size())) cur_ = std::max(0, int(cards_.size()) - 1);
    }
    void SetMe(const Me& m, bool in) { me_ = m; signedIn_ = in; }
    void SetSignedIn(bool in) { signedIn_ = in; if (!in) me_ = Me{}; }
    // A card changed (liked, got, shared): the copy in the list and the open one take it.
    void Update(const Card& c) {
        for (Card& h : cards_) if (h.id == c.id) h = c;
        if (open_.id == c.id) open_ = c;
    }
    void Removed(const std::string& id) {
        cards_.erase(std::remove_if(cards_.begin(), cards_.end(), [&](const Card& c) { return c.id == id; }), cards_.end());
        if (cur_ >= int(cards_.size())) cur_ = std::max(0, int(cards_.size()) - 1);
        if (open_.id == id) Go(OnlineView::Browse);
    }
    void SetShared(const std::vector<Shared>& s) { shared_ = s; }
    void Working(bool on) { busy_ = on; }   // something is under way: Share waits
    void WaitDone() { if (view_ == OnlineView::Wait) Go(back_); }
    void AskTrim(std::string question) { trimText_ = std::move(question); Go(OnlineView::Trim); }
    // code: the letters the browser page must show before you confirm there (online::SignInCode).
    void WaitSignIn(const std::string& code) {
        busy_ = true;
        busyText_ = "Sign in with Steam in your browser. Confirm there only if it shows " + code;
        back_ = view_ == OnlineView::Wait ? back_ : view_;
        Go(OnlineView::Wait);
    }
    void PhotoTaken() { form_.photo = true; photoMode_ = false; }
    void PhotoLeft() { photoMode_ = false; }
    void SameAs(const std::string& sameAs) { form_.replace = sameAs; }   // "already yours": the next Share updates it
    void ShareDone() { form_ = ShareForm{}; Go(OnlineView::Browse); }

    // What the game side reads after an act.
    const Card& card() const { return open_; }
    const ShareForm& share() const { return form_; }
    const std::string& reason() const { return reason_; }
    const std::string& sort() const { return sort_; }
    uint32_t page() const { return uint32_t(cards_.size() / 20); }   // the server's pages are 20 cards
    bool autoOn() const { return autoOn_; }

    // The tab was opened: the first list, and who is signed in.
    OnlineAct Opened() {
        if (!listed_) { listed_ = true; loading_ = true; return OnlineAct::List; }
        return OnlineAct::None;
    }

    // A key while typing.
    OnlineAct Type(TypeKey k) {
        if (!entry_.on()) return OnlineAct::None;
        note_.clear();
        switch (k.kind) {
            case TypeKey::Char: entry_.Add(k.c); break;
            case TypeKey::Back: entry_.Back(); break;
            case TypeKey::Esc: entry_.Cancel(); break;
            case TypeKey::Enter:
                entry_.End();
                if (field_ == LName) form_.name = entry_.text();
                else form_.description = entry_.text();
                break;
            default: break;
        }
        return OnlineAct::None;
    }

    // Photo mode: Enter takes it, Esc keeps the last one.
    OnlineAct PhotoKey(MenuKey k) {
        if (!photoMode_) return OnlineAct::None;
        if (k == MenuKey::Enter) return OnlineAct::TakePhoto;
        if (k == MenuKey::Close) { photoMode_ = false; return OnlineAct::None; }
        return OnlineAct::None;
    }

    // A key on the tab (not Tab or Shift+Tab, which the menu takes). Esc on Browse closes the menu (closes = true).
    OnlineAct Key(MenuKey k, const std::vector<std::string>& recordings, bool& closes) {
        closes = false;
        if (entry_.on() || photoMode_ || k == MenuKey::None) return OnlineAct::None;
        note_.clear();
        wasArmed_ = removeArmed_; removeArmed_ = false;
        recordings_ = &recordings;
        switch (view_) {
            case OnlineView::Browse: return BrowseKey(k, closes);
            default: break;
        }
        const int n = LineCount();
        if (k == MenuKey::Close) return Back();
        if (n == 0) return OnlineAct::None;
        if (k == MenuKey::Up) { line_ = (line_ + n - 1) % n; return OnlineAct::None; }
        if (k == MenuKey::Down) { line_ = (line_ + 1) % n; return OnlineAct::None; }
        return LineAct(k);
    }

    // Clicks: a toolbar button, a tile (of those shown), a line of the page.
    OnlineAct ClickTool(int i) {
        if (view_ != OnlineView::Browse || i < 0 || i >= kTools || entry_.on()) return OnlineAct::None;
        note_.clear();
        tool_ = i; onTools_ = true;
        return ToolAct(MenuKey::Enter);
    }
    OnlineAct ClickTile(int shown) {
        if (view_ != OnlineView::Browse || entry_.on()) return OnlineAct::None;
        const int i = top_ * kTilesAcross + shown;
        if (shown < 0 || shown >= kTilesShown || i >= int(cards_.size())) return OnlineAct::None;
        note_.clear();
        cur_ = i; onTools_ = false;
        return OpenCard();
    }
    OnlineAct ClickLine(int i, const std::vector<std::string>& recordings) {
        if (view_ == OnlineView::Browse || i < 0 || i >= LineCount() || photoMode_) return OnlineAct::None;
        note_.clear();
        recordings_ = &recordings;
        wasArmed_ = removeArmed_ && i + ListFirst() == line_; removeArmed_ = false;
        if (entry_.on()) { entry_.Cancel(); return OnlineAct::None; }
        line_ = i + ListFirst();
        return LineAct(MenuKey::Enter);
    }
    void ClickAway() { if (entry_.on()) entry_.Cancel(); }

    OnlinePage Page(const std::vector<std::string>& recordings, const std::string& progress) const {
        OnlinePage p;
        p.view = view_;
        p.status = Status(progress);
        switch (view_) {
            case OnlineView::Browse: BrowsePage(p); break;
            case OnlineView::Card: CardPage(p); break;
            case OnlineView::Report:
                p.title = "Report " + open_.name + ": why?";
                for (int i = 0; i < 4; ++i) p.lines.push_back(Make(kReasons[i], "", i == line_));
                p.lines.push_back(Make("Back", "", line_ == 4));
                break;
            case OnlineView::Share: SharePage(p, recordings); break;
            case OnlineView::Tags: TagsPage(p); break;
            case OnlineView::Trim:
                p.title = "Share a shorter copy?";
                p.info = trimText_;
                p.lines.push_back(Make("Share it without them", "", line_ == 0));
                p.lines.push_back(Make("Don't share", "", line_ == 1));
                break;
            case OnlineView::Wait:
                p.title = busyText_.empty() ? "Working..." : busyText_;
                p.info = progress;
                p.lines.push_back(Make("Cancel", "", true));
                break;
            case OnlineView::Mine: MinePage(p); break;
        }
        return p;
    }

private:
    MenuLine Make(const std::string& label, const std::string& value, bool chosen, LineKind kind = LineKind::Button, bool on = false,
                  bool enabled = true, const std::string& help = {}) const {
        MenuLine l;
        l.kind = kind; l.label = label; l.value = value; l.chosen = chosen; l.on = on; l.enabled = enabled; l.help = help;
        return l;
    }
    void Go(OnlineView v) {
        if (v != view_) line_ = 0;
        view_ = v;
        entry_.Cancel();
    }
    int ListFirst() const {
        if (view_ != OnlineView::Tags && view_ != OnlineView::Mine) return 0;
        const int n = LineCount(), shown = std::min(n, kListShown);
        return std::clamp(line_ - shown / 2, 0, n - shown);
    }
    int LineCount() const {
        switch (view_) {
            case OnlineView::Browse: return 0;
            case OnlineView::Card: return int(CardLines().size());
            case OnlineView::Report: return 5;
            case OnlineView::Share: return kShareLines;
            case OnlineView::Tags: return int(info_.tags.size()) + 1;
            case OnlineView::Trim: return 2;
            case OnlineView::Wait: return 1;
            case OnlineView::Mine: return int(shared_.size()) + 1;
        }
        return 0;
    }
    enum CardLine { CGet, CLike, CReport, CAuto, CRemove, CBack };
    std::vector<CardLine> CardLines() const {
        if (open_.mine) return {CGet, CAuto, CRemove, CBack};
        return {CGet, CLike, CReport, CBack};
    }
    const Shared* SharedOf(const std::string& id) const {
        for (const Shared& s : shared_) if (s.id == id) return &s;
        return nullptr;
    }

    OnlineAct Back() {
        switch (view_) {
            case OnlineView::Report: Go(OnlineView::Card); return OnlineAct::None;
            case OnlineView::Tags: Go(OnlineView::Share); line_ = LTags; return OnlineAct::None;
            case OnlineView::Trim: Go(OnlineView::Share); line_ = LShare; return OnlineAct::None;
            case OnlineView::Wait: return OnlineAct::Cancel;
            default: Go(OnlineView::Browse); return OnlineAct::None;
        }
    }

    OnlineAct BrowseKey(MenuKey k, bool& closes) {
        const int n = int(cards_.size());
        if (k == MenuKey::Close) { closes = true; return OnlineAct::None; }
        if (onTools_) {
            switch (k) {
                case MenuKey::Left: tool_ = (tool_ + kTools - 1) % kTools; return OnlineAct::None;
                case MenuKey::Right: tool_ = (tool_ + 1) % kTools; return OnlineAct::None;
                case MenuKey::Down: if (n) { onTools_ = false; cur_ = std::min(cur_, n - 1); Scroll(); } return OnlineAct::None;
                case MenuKey::Enter: return ToolAct(k);
                default: return OnlineAct::None;
            }
        }
        if (n == 0) { onTools_ = true; return OnlineAct::None; }
        switch (k) {
            case MenuKey::Left: if (cur_ % kTilesAcross) --cur_; break;
            case MenuKey::Right: if (cur_ % kTilesAcross < kTilesAcross - 1 && cur_ + 1 < n) ++cur_; break;
            case MenuKey::Up:
                if (cur_ < kTilesAcross) { onTools_ = true; return OnlineAct::None; }
                cur_ -= kTilesAcross;
                break;
            case MenuKey::Down:
                if (cur_ + kTilesAcross < n) cur_ += kTilesAcross;
                else if (cur_ / kTilesAcross < (n - 1) / kTilesAcross) cur_ = n - 1;   // the last row is short
                else if (more_ && !loading_) { loading_ = true; return OnlineAct::More; }
                break;
            case MenuKey::Enter: return OpenCard();
            default: break;
        }
        Scroll();
        return OnlineAct::None;
    }
    void Scroll() {
        const int row = cur_ / kTilesAcross;
        if (row < top_) top_ = row;
        if (row >= top_ + kTileRows) top_ = row - kTileRows + 1;
    }
    OnlineAct OpenCard() {
        if (cur_ < 0 || cur_ >= int(cards_.size())) return OnlineAct::None;
        open_ = cards_[size_t(cur_)];
        Go(OnlineView::Card);
        return OnlineAct::Open;
    }
    OnlineAct ToolAct(MenuKey k) {
        switch (tool_) {
            case 0: {   // Sort: steps through the orders and lists again
                int at = 0;
                while (at < 3 && sort_ != kSorts[at]) ++at;
                at = (at + (k == MenuKey::Left ? 2 : 1)) % 3;
                sort_ = kSorts[at];
                loading_ = true;
                return OnlineAct::List;
            }
            case 1:
                if (!signedIn_) { note_ = "Sign in first: Share needs your Steam account"; return OnlineAct::None; }
                Go(OnlineView::Share);
                return OnlineAct::None;
            case 2:
                if (!signedIn_) { note_ = "Sign in first to see what you shared"; return OnlineAct::None; }
                Go(OnlineView::Mine);
                return OnlineAct::Me;
            case 3:
                if (signedIn_) return OnlineAct::SignOut;
                return OnlineAct::SignIn;
        }
        return OnlineAct::None;
    }

    OnlineAct LineAct(MenuKey k) {
        const bool enter = k == MenuKey::Enter, side = k == MenuKey::Left || k == MenuKey::Right;
        switch (view_) {
            case OnlineView::Card: {
                const std::vector<CardLine> lines = CardLines();
                if (line_ >= int(lines.size())) return OnlineAct::None;
                const CardLine c = lines[size_t(line_)];
                if (c == CAuto && (enter || side)) {
                    const Shared* s = SharedOf(open_.id);
                    if (!s) { note_ = "Keep it updated works on the PC it was shared from"; return OnlineAct::None; }
                    autoOn_ = !s->autoUpdate;
                    return OnlineAct::AutoSet;
                }
                if (!enter) return OnlineAct::None;
                switch (c) {
                    case CGet: return OnlineAct::Get;
                    case CLike:
                        if (!signedIn_) { note_ = "Sign in first to like it"; return OnlineAct::None; }
                        return OnlineAct::Like;
                    case CReport:
                        if (!signedIn_) { note_ = "Sign in first to report it"; return OnlineAct::None; }
                        Go(OnlineView::Report);
                        return OnlineAct::None;
                    case CRemove:
                        if (!wasArmed_) { removeArmed_ = true; note_ = "Press again to remove it from the database (your own file stays)"; return OnlineAct::None; }
                        return OnlineAct::Remove;
                    case CBack: Go(OnlineView::Browse); return OnlineAct::None;
                    default: return OnlineAct::None;
                }
            }
            case OnlineView::Report:
                if (!enter) return OnlineAct::None;
                if (line_ == 4) { Go(OnlineView::Card); return OnlineAct::None; }
                reason_ = kReasons[line_];
                Go(OnlineView::Card);
                return OnlineAct::Report;
            case OnlineView::Share: return ShareAct(k);
            case OnlineView::Tags: {
                if (!enter && !side) return OnlineAct::None;
                const int n = int(info_.tags.size());
                if (line_ == n) { if (enter) { Go(OnlineView::Share); line_ = LTags; } return OnlineAct::None; }
                const std::string& t = info_.tags[size_t(line_)];
                auto at = std::find(form_.tags.begin(), form_.tags.end(), t);
                if (at != form_.tags.end()) form_.tags.erase(at);
                else if (form_.tags.size() >= MaxTags()) note_ = "Three tags at most: take one off first";
                else form_.tags.push_back(t);
                return OnlineAct::None;
            }
            case OnlineView::Trim:
                if (!enter) return OnlineAct::None;
                if (line_ == 0) return OnlineAct::TrimYes;
                Go(OnlineView::Share);
                return OnlineAct::None;
            case OnlineView::Wait: return enter ? OnlineAct::Cancel : OnlineAct::None;
            case OnlineView::Mine: {
                if (!enter && !side) return OnlineAct::None;
                if (line_ == int(shared_.size())) { if (enter) Go(OnlineView::Browse); return OnlineAct::None; }
                const Shared& s = shared_[size_t(line_)];
                open_ = Card{};
                open_.id = s.id; open_.name = s.name; open_.mine = true; open_.description = s.description; open_.tags = s.tags;
                for (const Card& c : cards_) if (c.id == s.id) open_ = c;
                for (const Card& c : me_.recordings) if (c.id == s.id) open_ = c;
                open_.mine = true;
                Go(OnlineView::Card);
                return OnlineAct::Open;
            }
            default: return OnlineAct::None;
        }
    }
    size_t MaxTags() const { return info_.maxTags > 0 ? size_t(info_.maxTags) : kMaxTagsDefault; }

    OnlineAct ShareAct(MenuKey k) {
        const bool enter = k == MenuKey::Enter, side = k == MenuKey::Left || k == MenuKey::Right;
        const std::vector<std::string>& recs = recordings_ ? *recordings_ : none_;
        switch (line_) {
            case LRecording: {
                if (recs.empty()) { note_ = "No recordings in Clones/ yet: fight with record=1 first"; return OnlineAct::None; }
                if (!enter && !side) return OnlineAct::None;
                int at = -1;
                for (size_t i = 0; i < recs.size(); ++i) if (SameName(recs[i], form_.recording)) at = int(i);
                const int n = int(recs.size());
                at = at < 0 ? 0 : (at + (k == MenuKey::Left ? n - 1 : 1)) % n;
                const bool renamed = form_.name.empty() || SameName(form_.name, FileStem(form_.recording));
                form_.recording = recs[size_t(at)];
                if (renamed) form_.name = FileStem(form_.recording).substr(0, kMaxName);
                form_.replace.clear();
                return OnlineAct::None;
            }
            case LName:
                if (enter) { field_ = LName; entry_.Begin(form_.name, size_t(info_.maxName > 0 ? info_.maxName : int(kMaxName))); }
                return OnlineAct::None;
            case LDescription:
                if (enter) { field_ = LDescription; entry_.Begin(form_.description, size_t(info_.maxDescription > 0 ? info_.maxDescription : int(kMaxDescription))); }
                return OnlineAct::None;
            case LTags:
                if (enter) { if (info_.tags.empty()) note_ = "The tag list has not come from the server yet"; else Go(OnlineView::Tags); }
                return OnlineAct::None;
            case LAuto:
                if (enter || side) form_.autoUpdate = !form_.autoUpdate;
                return OnlineAct::None;
            case LPhoto:
                if (!enter) return OnlineAct::None;
                photoMode_ = true;
                return OnlineAct::Photo;
            case LShare:
                if (!enter) return OnlineAct::None;
                if (form_.recording.empty()) { note_ = "Choose a recording first"; return OnlineAct::None; }
                if (form_.name.empty()) { note_ = "Give it a name first"; return OnlineAct::None; }
                if (busy_) { note_ = "Wait for what is under way to finish"; return OnlineAct::None; }
                return OnlineAct::Share;
            case LBack:
                if (enter) Go(OnlineView::Browse);
                return OnlineAct::None;
        }
        return OnlineAct::None;
    }

    std::string Status(const std::string& progress) const {
        std::string s = signedIn_ ? "Signed in as " + me_.persona : "Not signed in: browsing and getting need no sign-in";
        if (signedIn_ && me_.storedMax) {
            char b[96];
            std::snprintf(b, sizeof b, "   %.1f of %.0f GB used", double(me_.stored) / double(1ull << 30), double(me_.storedMax) / double(1ull << 30));
            s += b;
        }
        if (!progress.empty()) s += "   " + progress;
        return s;
    }

    void BrowsePage(OnlinePage& p) const {
        int at = 0;
        while (at < 3 && sort_ != kSorts[at]) ++at;
        p.title = "Recordings other players shared";
        p.tools = {std::string("Sort: ") + kSortNames[at % 3], "Share one of mine", "What I shared", signedIn_ ? "Sign out" : "Sign in with Steam"};
        p.toolChosen = onTools_ ? tool_ : -1;
        p.empty = cards_.empty() && !loading_;
        p.more = more_;
        for (int i = top_ * kTilesAcross; i < int(cards_.size()) && i < (top_ + kTileRows) * kTilesAcross; ++i) {
            const Card& c = cards_[size_t(i)];
            Tile t;
            t.id = c.id; t.name = c.name; t.uploader = c.uploader; t.updated = c.updated; t.photo = c.photo;
            t.chosen = !onTools_ && i == cur_; t.mine = c.mine; t.liked = c.liked; t.modded = !c.mods.empty(); t.index = i;
            t.band = Band(c);
            t.likes = std::to_string(c.likes) + (c.likes == 1 ? " like" : " likes");
            p.tiles.push_back(std::move(t));
        }
        if (loading_) p.info = "Loading...";
        else if (p.empty) p.info = "Nothing shared yet. Be the first: Share one of mine.";
        else if (more_ && top_ + kTileRows > (int(cards_.size()) - 1) / kTilesAcross) p.info = "Down for more";
    }

    static std::string Band(const Card& c) {
        char b[96];
        std::snprintf(b, sizeof b, "%.0f min  %u/%u  %.1f hits/min", c.minutes, c.kills, c.deaths, c.hitsPerMin);
        return (c.weapon.empty() ? std::string("Fists") : c.weapon) + "\n" + b;
    }

    void CardPage(OnlinePage& p) const {
        p.title = CardTitle(open_);
        p.info = CardDetail(open_);
        if (!open_.mods.empty()) {
            p.info += "\nModded: ";
            for (size_t i = 0; i < open_.mods.size(); ++i) p.info += (i ? ", " : "") + open_.mods[i];
        }
        p.description = open_.description;
        if (open_.photo) { p.photoId = open_.id; p.photoUpdated = open_.updated; }
        const std::vector<CardLine> lines = CardLines();
        for (int i = 0; i < int(lines.size()); ++i) {
            const bool ch = i == line_;
            switch (lines[size_t(i)]) {
                case CGet: p.lines.push_back(Make("Get it", "into Clones/ to fight", ch)); break;
                case CLike: p.lines.push_back(Make("Like", open_.liked ? "liked" : std::to_string(open_.likes), ch, LineKind::Toggle, open_.liked, signedIn_)); break;
                case CReport: p.lines.push_back(Make("Report...", "", ch, LineKind::Button, false, signedIn_)); break;
                case CAuto: {
                    const Shared* s = SharedOf(open_.id);
                    p.lines.push_back(Make("Keep it updated", "", ch, LineKind::Toggle, s && s->autoUpdate, s != nullptr,
                                           "Shares it again as your recording grows (every 6 hours at most)"));
                    break;
                }
                case CRemove: p.lines.push_back(Make("Remove it", removeArmed_ ? "Press again to remove" : "", ch)); p.lines.back().armed = removeArmed_; break;
                case CBack: p.lines.push_back(Make("Back", "", ch)); break;
            }
        }
    }

    void SharePage(OnlinePage& p, const std::vector<std::string>& recs) const {
        p.title = form_.replace.empty() ? "Share one of your recordings" : "Update your listing with this recording";
        auto typed = [&](int field, const std::string& v, const char* none) {
            if (entry_.on() && field_ == field) return entry_.text() + "_";
            return v.empty() ? std::string(none) : v;
        };
        std::string tags;
        for (const std::string& t : form_.tags) tags += (tags.empty() ? "" : ", ") + t;
        p.lines.push_back(Make("Recording", form_.recording.empty() ? (recs.empty() ? "none in Clones/" : "choose one") : FileStem(form_.recording),
                               line_ == LRecording, LineKind::Choice));
        p.lines.push_back(Make("Name", typed(LName, form_.name, "type one"), line_ == LName, LineKind::Choice, false, true, "32 characters at most"));
        p.lines.push_back(Make("Description", typed(LDescription, form_.description, "none"), line_ == LDescription, LineKind::Choice, false, true,
                               "200 characters at most"));
        p.lines.push_back(Make("Tags", tags.empty() ? "none" : tags, line_ == LTags, LineKind::Choice, false, true, "Three at most"));
        p.lines.push_back(Make("Keep it updated", "", line_ == LAuto, LineKind::Toggle, form_.autoUpdate, true,
                               "Shares it again as your recording grows (every 6 hours at most)"));
        p.lines.push_back(Make("Take photo", form_.photo ? "taken: again?" : "none", line_ == LPhoto, LineKind::Button, false, true,
                               "The menu hides; aim the camera at your fighter, Enter takes it, Esc keeps the last one"));
        p.lines.push_back(Make(form_.replace.empty() ? "Share it" : "Update it", busy_ ? "wait..." : "", line_ == LShare));
        p.lines.push_back(Make("Back", "", line_ == LBack));
    }

    void TagsPage(OnlinePage& p) const {
        p.title = "Tags (" + std::to_string(form_.tags.size()) + " of " + std::to_string(MaxTags()) + ")";
        const int n = LineCount(), first = ListFirst(), shown = std::min(n, kListShown);
        for (int i = first; i < first + shown; ++i) {
            if (i == int(info_.tags.size())) { p.lines.push_back(Make("Done", "", i == line_)); continue; }
            const std::string& t = info_.tags[size_t(i)];
            const bool on = std::find(form_.tags.begin(), form_.tags.end(), t) != form_.tags.end();
            p.lines.push_back(Make(t, "", i == line_, LineKind::Toggle, on));
        }
    }

    void MinePage(OnlinePage& p) const {
        p.title = "What you shared from this PC";
        if (shared_.empty()) p.info = "Nothing yet.";
        const int n = LineCount(), first = ListFirst(), shown = std::min(n, kListShown);
        for (int i = first; i < first + shown; ++i) {
            if (i == int(shared_.size())) { p.lines.push_back(Make("Back", "", i == line_)); continue; }
            const Shared& s = shared_[size_t(i)];
            p.lines.push_back(Make(s.name, s.autoUpdate ? "kept updated" : FileStem(s.recording), i == line_));
        }
    }

    OnlineView view_ = OnlineView::Browse, back_ = OnlineView::Browse;
    int cur_ = 0, top_ = 0, tool_ = 0, line_ = 0, field_ = LName;
    bool onTools_ = false, listed_ = false, loading_ = false, more_ = false, signedIn_ = false, busy_ = false;
    bool photoMode_ = false, removeArmed_ = false, wasArmed_ = false, autoOn_ = false;
    std::string sort_ = "new", note_, reason_, busyText_, trimText_;
    std::vector<Card> cards_;
    std::vector<Shared> shared_;
    Card open_;
    Info info_;
    Me me_;
    ShareForm form_;
    FreeEntry entry_;
    const std::vector<std::string>* recordings_ = nullptr;
    std::vector<std::string> none_;
};

}  // namespace hsm::clone::online
