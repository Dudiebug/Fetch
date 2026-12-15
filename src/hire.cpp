#include "hire.h"
#include "clone/hsm_hire.h"
#include "log.h"
#include "paths.h"
#include "pilot.h"
#include "ue/hook.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <vector>

namespace fetch {
using namespace hsm;
using namespace hsm::ue;
using game::Adapter;
namespace clone = hsm::clone;

namespace {
Hire* g_hire = nullptr;                 // what the hooks reach (game thread)
std::vector<UObject*> g_allies;         // the hired Fetches while their recordings play them
constexpr uint64_t kLookEveryMs = 1000;
constexpr uint64_t kFoeEveryMs = 500;

// The passport struct's Name_ and ID_ members (user struct members carry _N_GUID suffixes). The name is an FName
// (UI_Tavern_Mercenaries.cpp:325 shows it with Conv_NameToText): any other type is refused, never written to.
struct PassportLayout { int32_t name = -1, id = -1; };
bool Layout(const FProperty* structProp, PassportLayout& out) {
    UObject* st = structProp ? PropertyStruct(structProp) : nullptr;
    if (!st) return false;
    const FProperty* n = FindPropertyPrefix(st, "Name_");
    const FProperty* i = FindPropertyPrefix(st, "ID_");
    if (!n || !i || PropertyType(n) != "NameProperty") return false;
    out.name = PropertyOffset(n);
    out.id = PropertyOffset(i);
    return out.name >= 0 && out.id >= 0;
}

std::string NameAt(const uint8_t* passport, const PassportLayout& lo) { return NameToString(*reinterpret_cast<const FName*>(passport + lo.name)); }

bool IsTavernList(UObject* obj) { return obj && ObjectName(obj).find("UI_Tavern_Mercenaries") != std::string::npos; }

std::string Joined(const std::vector<std::string>& names) {
    std::string s;
    for (const std::string& n : names) s += (s.empty() ? "" : ", ") + n;
    return s;
}
}  // namespace

Hire::~Hire() {
    for (auto& b : brains_) if (b->loader.joinable()) b->loader.detach();
    if (g_hire == this) g_hire = nullptr;
}

// Every recording a mercenary can be named after: Clones/*.hsmclone, *.hsmpack and *.hsmmodel by name, once each, your own
// first, then by name.
std::vector<std::string> Hire::Recordings() const {
    std::vector<std::string> out;
    const std::wstring dir = ModFilePath(L"Clones\\");
    for (const wchar_t* pattern : {L"*.hsmclone", L"*.hsmpack", L"*.hsmmodel"}) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + pattern).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            const std::wstring file = d.cFileName;
            const size_t dot = file.find_last_of(L'.');
            if (dot == std::wstring::npos || file.size() - dot != std::wcslen(pattern) - 1) continue;   // not .hsmclone.old
            std::string stem;
            bool plain = true;
            for (wchar_t c : file.substr(0, dot)) { plain = plain && c >= 32 && c < 127; stem += char(c); }
            // A name with other letters than plain ones is left out: the game's name for it could not be matched to the file again.
            if (!plain || !clone::HireNameFits(stem)) continue;
            if (std::none_of(out.begin(), out.end(), [&](const std::string& o) { return clone::HireSameName(o, stem); })) out.push_back(stem);
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    std::sort(out.begin(), out.end(), [&](const std::string& x, const std::string& y) {
        const bool mx = clone::HireSameName(x, own_), my = clone::HireSameName(y, own_);
        return mx != my ? mx : x < y;
    });
    return out;
}

void Hire::Hook(Adapter& a) {
    if (hooked_) return;
    hooked_ = true;
    a_ = &a;
    g_hire = this;
    // The hire list reads Mercenaries for Hire in its PreConstruct (UI_Tavern_Mercenaries.cpp:686): the renames go in first.
    HookFunctionsMatching([](const std::string& n) { return n == "PreConstruct" || n == "Construct"; },
                          [](UObject* obj, UFunction*, void*) {
                              if (g_hire && IsTavernList(obj)) g_hire->Offer();
                              return false;
                          });
    // Driven as a player (KeepRemoteFighter), a knocked-out Fetch would end in the game's own lose screen
    // (Willie_BP Give_Up_UI_Timeline__FinishedFunc creates UI_Lose): never for a hired one. Steam build 24185754 (game
    // 0.6.1.5) has no give-up timer at all (no Give_Up_* function or Event Give Up UI Countdown in its reflection), so
    // there the rule matches nothing and a hired Fetch cannot reach a give-up lose screen (HUMAN_TESTING step 2 checks it).
    HookFunctionsMatching([](const std::string& n) { return n == "Give_Up_UI_Timeline__FinishedFunc"; },
                          [](UObject* obj, UFunction*, void*) {
                              if (std::find(g_allies.begin(), g_allies.end(), obj) == g_allies.end()) return false;
                              HSM_LOG("hire: a hired Fetch gave up; the game's lose screen is kept off (it is not you)");
                              return true;
                          });
    HSM_LOG("hire: watching the Fencer's hire list");
}

void Hire::Offer() {
    if (!a_) return;
    UObject* gi = a_->GameInstance();
    if (!gi) return;
    std::vector<MapPair> offers, hired;
    FProperty *ok = nullptr, *ov = nullptr, *hk = nullptr, *hv = nullptr;
    const bool haveOffers = MapPairs(gi, "Mercenaries for Hire", offers, &ok, &ov);
    const bool haveHired = MapPairs(gi, "Hired Characters", hired, &hk, &hv);
    PassportLayout lo;
    if (!haveOffers || !haveHired || !Layout(ov, lo)) {
        if (!mapsSaid_) {
            mapsSaid_ = true;
            UObject* st = ov ? PropertyStruct(ov) : nullptr;
            const FProperty* n = st ? FindPropertyPrefix(st, "Name_") : nullptr;
            HSM_LOG("hire: the hire lists could not be read here (for hire %s, hired %s, the passport's name %s); no Fetch is offered",
                    haveOffers ? "read" : "not found", haveHired ? "read" : "not found", n ? PropertyType(n).c_str() : "not found");
        }
        offered_ = "the hire list could not be read";
        return;
    }
    // What the look came to is said in Fetch.log each time it changes: the list itself shows nothing of why.
    auto say = [&](const std::string& what) {
        if (what != offered_) HSM_LOG("hire: the hire list opened (%d for hire, %d hired): %s", int(offers.size()), int(hired.size()), what.c_str());
        offered_ = what;
    };
    if (!setting_) { say("off"); return; }
    if (!offline_) { say("offline only"); return; }
    const std::vector<std::string> recordings = Recordings();
    if (recordings.empty()) { say("no recording in Clones/ yet (record a fight first)"); return; }
    std::vector<clone::HireOffer> list;
    std::vector<std::string> hiredNames;
    for (const MapPair& p : offers) {
        // The key is the passport's ID (Generate Mercenaries adds each by it): a pair that disagrees is not touched.
        const bool keyOk = *reinterpret_cast<const int32_t*>(p.key) == *reinterpret_cast<const int32_t*>(p.value + lo.id);
        list.push_back({NameAt(p.value, lo), keyOk});
    }
    for (const MapPair& p : hired) hiredNames.push_back(NameAt(p.value, lo));
    for (const clone::HireRename& r : clone::HireAssign(list, hiredNames, recordings)) {
        const MapPair& p = offers[size_t(r.offer)];
        const FName name = MakeName(r.name);
        if (!clone::HireSameName(NameToString(name), r.name)) { HSM_LOG("hire: the name \"%s\" could not be made; it is not offered", r.name.c_str()); continue; }
        *reinterpret_cast<FName*>(const_cast<uint8_t*>(p.value + lo.name)) = name;
        HSM_LOG("hire: offered \"%s\" (was %s, id %d)", r.name.c_str(), list[size_t(r.offer)].name.c_str(), *reinterpret_cast<const int32_t*>(p.value + lo.id));
        list[size_t(r.offer)].name = r.name;
    }
    std::vector<std::string> onOffer, there, waiting;
    for (const std::string& rec : recordings) {
        const bool o = std::any_of(list.begin(), list.end(), [&](const clone::HireOffer& x) { return clone::HireSameName(x.name, rec); });
        const bool h = std::any_of(hiredNames.begin(), hiredNames.end(), [&](const std::string& x) { return clone::HireSameName(x, rec); });
        (h ? there : o ? onOffer : waiting).push_back(rec);
    }
    std::string what;
    if (!onOffer.empty()) what += "for hire: " + Joined(onOffer);
    if (!there.empty()) what += (what.empty() ? "" : "; ") + ("hired: " + Joined(there));
    if (!waiting.empty()) what += (what.empty() ? "" : "; ") + ("no offer left for: " + Joined(waiting));
    say(what);
}

Hire::Brain& Hire::BrainFor(const std::string& name) {
    for (auto& b : brains_) if (clone::HireSameName(b->name, name)) return *b;
    brains_.push_back(std::make_unique<Brain>());
    brains_.back()->name = name;
    Brain* b = brains_.back().get();   // stays where it is (brains_ holds each by pointer)
    b->watch = std::make_unique<game::FightWatch>([b](const clone::FightEvent& e) { if (b->player) b->player->Event(e); },
                                                  [b] { return b->player && b->player->watching(); });
    return *brains_.back();
}

void Hire::StartLoad(Brain& b, const Config& cfg) {
    if (b.loading) return;
    Config c = cfg;
    c.clone = b.name;
    c.blindAb.clear();
    c.lookLog = false;
    c.brain = clone::BrainSetting::Auto;
    b.loading = true;
    b.done.store(false, std::memory_order_relaxed);
    Brain* at = &b;   // brains_ holds each by pointer: it stays where it is
    b.loader = std::thread([at, c] {
        auto p = std::make_unique<ClonePlayer>(ClonePlayer::Role::Ally);
        p->Load(c);
        at->loaded = std::move(p);
        at->done.store(true, std::memory_order_release);
    });
    HSM_LOG("hire: reading %s to play the mercenary of that name", b.name.c_str());
}

// The hired Fetches in this fight: each fighter on your side, not you, whose passport carries a recording's name.
void Hire::Find(Adapter& a, const Config& cfg) {
    const std::vector<std::string> recordings = Recordings();
    if (recordings.empty()) return;
    UObject* mine = a.PlayerWillie(0);
    for (UObject* w : a.AllWillies()) {
        if (w == mine || a.IsDead(w)) continue;
        if (std::any_of(allies_.begin(), allies_.end(), [&](const Ally& y) { return y.body == w; })) continue;
        const FProperty* pp = FindProperty(ClassOf(w), "Character Passport");
        PassportLayout lo;
        if (!pp || !Layout(pp, lo)) continue;
        const uint8_t* passport = reinterpret_cast<const uint8_t*>(w) + PropertyOffset(pp);
        const int rec = clone::HireRecordingFor(NameAt(passport, lo), recordings);
        if (rec < 0) continue;
        const std::string& name = recordings[size_t(rec)];
        const int32_t* team = Field<int32_t>(w, "Team Int");
        const int32_t* myTeam = mine ? Field<int32_t>(mine, "Team Int") : nullptr;
        const bool otherSide = !team || !myTeam || *team != *myTeam;   // not yours: a foe that happens to carry the name
        Brain& brain = BrainFor(name);
        const bool busy = std::any_of(allies_.begin(), allies_.end(), [&](const Ally& y) { return y.brain == &brain; });
        if (otherSide || busy) {
            if (w != skipped_) {
                skipped_ = w;
                HSM_LOG("hire: a fighter named %s (%s) is left to the game: %s", name.c_str(), ObjectName(w).c_str(),
                        otherSide ? "it is not on your side" : "that recording already plays another");
            }
            continue;
        }
        Ally y;
        y.body = w;
        y.index = ObjectIndex(w);
        y.brain = &brain;
        y.gameDrives = !a.ReplaceBrain(w);
        const int32_t id = *reinterpret_cast<const int32_t*>(passport + lo.id);
        if (y.gameDrives) HSM_LOG("hire: %s is here (%s) but its brain could not be swapped; the game plays it", name.c_str(), ObjectName(w).c_str());
        else HSM_LOG("hire: %s is in the fight (%s, id %d); its recording plays it", name.c_str(), ObjectName(w).c_str(), id);
        if (!y.gameDrives && !brain.player) StartLoad(brain, cfg);
        allies_.push_back(std::move(y));
    }
}

void Hire::Let(Adapter& a, Ally& y, const char* how) {
    if (y.brain->player && !y.gameDrives) y.brain->player->Release(a, how);
    HSM_LOG("hire: %s let go (%s)", y.brain->name.c_str(), how);
    g_allies.erase(std::remove(g_allies.begin(), g_allies.end(), y.body), g_allies.end());
}

void Hire::LetAll(Adapter& a, const char* how) {
    for (Ally& y : allies_) Let(a, y, how);
    allies_.clear();
    g_allies.clear();
}

void Hire::LevelChanged(Adapter& a) { LetAll(a, "the level changed"); }

// Its foe: the nearest standing fighter of another team.
UObject* Hire::PickFoe(Adapter& a, Ally& y) {
    const uint64_t now = GetTickCount64();
    if (y.foe && (!a.StillValid(y.foe, y.foeIndex) || a.IsDead(y.foe))) y.foe = nullptr;
    if (y.foe && now < y.foeAt) return y.foe;
    const float ms = y.pickedAt ? float(now - y.pickedAt) : 0.f;
    y.foeAt = now + kFoeEveryMs; y.pickedAt = now;
    const int32_t* t = Field<int32_t>(y.body, "Team Int");
    const int team = t ? *t : 1;
    const FVector at = a.ActorLocation(y.body);
    std::vector<UObject*> who;
    std::vector<clone::HireFoe> facts;
    for (UObject* w : a.AllWillies()) {
        if (w == y.body) continue;
        const int32_t* wt = Field<int32_t>(w, "Team Int");
        const FVector p = a.ActorLocation(w);
        const double dx = p.x - at.x, dy = p.y - at.y, dz = p.z - at.z;
        who.push_back(w);
        VitalsMsg v{};
        const bool standing = !a.IsDead(w) && !(a.ReadVitals(w, 0, v) && clone::VitalsDown(v));
        facts.push_back({wt ? *wt : 0, standing, float(std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0), uint32_t(ObjectIndex(w))});
    }
    if (clone::HireFoePick(team, facts) < 0)   // none standing: one on the ground or knocked out is its foe, as before
        for (size_t k = 0; k < facts.size(); ++k) facts[k].standing = !a.IsDead(who[k]);
    const int i = y.sticky.Pick(team, facts, y.foe ? uint32_t(y.foeIndex) : 0u, ms);
    UObject* best = i >= 0 ? who[size_t(i)] : nullptr;
    if (best && best != y.foe) HSM_LOG("hire: %s's foe now %s", y.brain->name.c_str(), ObjectName(best).c_str());
    y.foe = best; y.foeIndex = best ? ObjectIndex(best) : -1;
    return y.foe;
}

std::string Hire::Status() const {
    if (!setting_) return "off";
    if (!offline_) return "offline only";
    if (!allies_.empty()) {
        std::vector<std::string> names;
        for (const Ally& y : allies_) names.push_back(y.brain->name + (y.gameDrives ? " (the game plays it)" : y.brain->loading ? " (reading...)" : ""));
        return "At your side: " + Joined(names);
    }
    return offered_.empty() ? "Hire muscle at the Fencer lists your recordings" : offered_;
}

void Hire::Tick(Adapter& a, const Config& cfg, const std::string& own, bool offline, bool fightLevel, float dt) {
    setting_ = cfg.hireFetch;
    offline_ = offline;
    own_ = own;
    for (auto& b : brains_) {
        if (b->loading && b->done.load(std::memory_order_acquire)) {
            b->loader.join();
            b->loading = false;
            b->player = std::move(b->loaded);
            if (!b->player->ready()) HSM_LOG("hire: %s could not be read (Fetch.log says why); nothing plays its mercenary", b->name.c_str());
        }
        // A life it ended since the last look: passed on for the life card, under a count of this class's own.
        if (b->player && b->player->ready()) {
            const LifeResult& r = b->player->lastLife();
            if (!b->seqKnown) { b->seqKnown = true; b->seq = r.seq; }
            else if (r.seq != b->seq) { b->seq = r.seq; const uint32_t n = life_.seq + 1; life_ = r; life_.seq = n; }
        }
    }
    if (!setting_ || !offline || !fightLevel) { if (!allies_.empty()) LetAll(a, !setting_ ? "hire_fetch is off" : "the fight ended"); return; }
    for (size_t i = 0; i < allies_.size();) {
        if (a.StillValid(allies_[i].body, allies_[i].index)) { ++i; continue; }
        Let(a, allies_[i], "its body is gone");
        allies_.erase(allies_.begin() + ptrdiff_t(i));
    }
    const uint64_t now = GetTickCount64();
    if (now >= lookAt_) { lookAt_ = now + kLookEveryMs; Find(a, cfg); }
    for (Ally& y : allies_) {
        Brain& b = *y.brain;
        if (y.gameDrives || b.loading || !b.player || !b.player->ready()) continue;
        if (std::find(g_allies.begin(), g_allies.end(), y.body) == g_allies.end()) g_allies.push_back(y.body);
        UObject* foe = a.IsDead(y.body) ? nullptr : PickFoe(a, y);
        b.player->TickBody(a, y.body, foe, dt, *b.watch);
        if (!b.player->watching()) b.watch->Pause();   // a tick not read: the next has no edges
    }
}

}  // namespace fetch
