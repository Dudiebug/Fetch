#include "hire.h"
#include "clone/hsm_hire.h"
#include "log.h"
#include "paths.h"
#include "pilot.h"
#include "ue/hook.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <vector>

namespace fetch {
using namespace hsm;
using namespace hsm::ue;
using game::Adapter;
namespace clone = hsm::clone;

namespace {
Hire* g_hire = nullptr;          // what the hooks reach (game thread)
UObject* g_ally = nullptr;       // the hired Fetch while its brain plays it
constexpr uint64_t kLookEveryMs = 1000;
constexpr uint64_t kFoeEveryMs = 500;

// An engine FString as it lies in memory (UE 5.4: TArray<TCHAR>).
struct FStr { wchar_t* data; int32_t num, max; };

// The passport struct's Name_ and ID_ members (user struct members carry _N_GUID suffixes).
struct PassportLayout { int32_t name = -1, id = -1; };
bool Layout(const FProperty* structProp, PassportLayout& out) {
    UObject* st = structProp ? PropertyStruct(structProp) : nullptr;
    if (!st) return false;
    const FProperty* n = FindPropertyPrefix(st, "Name_");
    const FProperty* i = FindPropertyPrefix(st, "ID_");
    if (!n || !i) return false;
    out.name = PropertyOffset(n);
    out.id = PropertyOffset(i);
    return out.name >= 0 && out.id >= 0;
}

std::wstring HiredPath() { return ModFilePath(L"hired.ini"); }

int32_t ReadHired() {
    FILE* f = _wfopen(HiredPath().c_str(), L"rb");
    if (!f) return -1;
    char line[128] = {};
    int32_t id = -1;
    while (fgets(line, sizeof line, f)) {
        int v = 0;
        if (std::sscanf(line, "id=%d", &v) == 1) id = v;
    }
    fclose(f);
    return id;
}

void WriteHired(int32_t id, const std::string& was) {
    FILE* f = _wfopen(HiredPath().c_str(), L"wb");
    if (!f) { HSM_LOG("hire: could not write Fetch/hired.ini"); return; }
    std::fprintf(f, "; The Fencer's mercenary renamed Fetch (written by Fetch; delete it to forget it)\nid=%d\nwas=%s\n", id, was.c_str());
    fclose(f);
}

bool IsTavernList(UObject* obj) { return obj && ObjectName(obj).find("UI_Tavern_Mercenaries") != std::string::npos; }
}  // namespace

Hire::~Hire() {
    if (loader_.joinable()) loader_.detach();
    if (g_hire == this) g_hire = nullptr;
}

void Hire::Hook(Adapter& a) {
    if (hooked_) return;
    hooked_ = true;
    a_ = &a;
    g_hire = this;
    // The hire list reads Mercenaries for Hire in its PreConstruct (UI_Tavern_Mercenaries.cpp:686): the rename goes in first.
    HookFunctionsMatching([](const std::string& n) { return n == "PreConstruct" || n == "Construct"; },
                          [](UObject* obj, UFunction*, void*) {
                              if (g_hire && IsTavernList(obj)) g_hire->Offer();
                              return false;
                          });
    // Driven as a player (KeepRemoteFighter), a knocked-out Fetch would end in the game's own lose screen
    // (Willie_BP Give_Up_UI_Timeline__FinishedFunc creates UI_Lose): never for the hired one.
    HookFunctionsMatching([](const std::string& n) { return n == "Give_Up_UI_Timeline__FinishedFunc"; },
                          [](UObject* obj, UFunction*, void*) {
                              if (!g_ally || obj != g_ally) return false;
                              HSM_LOG("hire: Fetch gave up; the game's lose screen is kept off (it is not you)");
                              return true;
                          });
    HSM_LOG("hire: watching the Fencer's hire list");
}

void Hire::Offer() {
    if (!a_) return;
    if (!idRead_) { idRead_ = true; id_ = ReadHired(); }
    UObject* gi = a_->GameInstance();
    if (!gi) return;
    std::vector<MapPair> offers, hired;
    FProperty *ok = nullptr, *ov = nullptr, *hk = nullptr, *hv = nullptr;
    const bool haveOffers = MapPairs(gi, "Mercenaries for Hire", offers, &ok, &ov);
    const bool haveHired = MapPairs(gi, "Hired Characters", hired, &hk, &hv);
    PassportLayout lo;
    if (!haveOffers || !haveHired || !Layout(ov, lo)) {
        if (!mapsSaid_) { mapsSaid_ = true; HSM_LOG("hire: the hire lists could not be read here; no Fetch is offered"); }
        offered_ = "the hire list could not be read";
        return;
    }
    auto nameOf = [&](const MapPair& p) { return ReadFString(p.value + lo.name); };
    bool fetchThere = false, fetchHired = false;
    for (const MapPair& p : offers) if (clone::IsFetchName(nameOf(p))) fetchThere = true;
    for (const MapPair& p : hired) if (clone::IsFetchName(nameOf(p))) fetchThere = fetchHired = true;
    if (fetchThere) { offered_ = fetchHired ? "hired" : "on offer at the Fencer"; return; }
    recording_ = RecordingThere(name_);   // the hire list may open before any fight has made it
    if (!clone::HireMayOffer(setting_, offline_, recording_, fetchThere)) {
        offered_ = !setting_ ? "off" : !offline_ ? "offline only" : "no recording to play it";
        return;
    }
    std::vector<clone::HireOffer> list;
    for (const MapPair& p : offers) {
        const FStr* s = reinterpret_cast<const FStr*>(p.value + lo.name);
        // The key is the passport's ID (Generate Mercenaries adds each by it): a pair that disagrees is not touched.
        const bool keyOk = *reinterpret_cast<const int32_t*>(p.key) == *reinterpret_cast<const int32_t*>(p.value + lo.id);
        list.push_back({nameOf(p), (s->data && keyOk) ? s->max : 0});
    }
    const int pick = clone::HirePick(list);
    if (pick < 0) { offered_ = list.empty() ? "no offers yet" : "no offer has room for the name"; return; }
    const MapPair& p = offers[size_t(pick)];
    FStr* s = reinterpret_cast<FStr*>(const_cast<uint8_t*>(p.value + lo.name));
    const wchar_t name[] = L"Fetch";
    for (int i = 0; i < clone::kHireNameChars; ++i) s->data[i] = name[i];
    s->num = clone::kHireNameChars;
    id_ = *reinterpret_cast<const int32_t*>(p.value + lo.id);
    WriteHired(id_, list[size_t(pick)].name);
    offered_ = "on offer at the Fencer";
    HSM_LOG("hire: offered \"Fetch\" (was %s, id %d)", list[size_t(pick)].name.c_str(), id_);
}

void Hire::StartLoad(const Config& cfg) {
    if (loading_) return;
    Config c = cfg;
    c.clone = name_;
    c.blindAb.clear();
    c.lookLog = false;
    c.brain = clone::BrainSetting::Auto;
    loading_ = true;
    loadDone_.store(false, std::memory_order_relaxed);
    loader_ = std::thread([this, c] {
        auto p = std::make_unique<ClonePlayer>(ClonePlayer::Role::Ally);
        p->Load(c);
        loaded_ = std::move(p);
        loadDone_.store(true, std::memory_order_release);
    });
    HSM_LOG("hire: reading %s to play Fetch", name_.c_str());
}

// The hired Fetch in this fight: a fighter not yours whose passport is named Fetch (and has its ID, when one is known).
void Hire::Find(Adapter& a) {
    UObject* mine = a.PlayerWillie(0);
    for (UObject* w : a.AllWillies()) {
        if (w == mine || a.IsDead(w)) continue;
        const FProperty* pp = FindProperty(ClassOf(w), "Character Passport");
        PassportLayout lo;
        if (!pp || !Layout(pp, lo)) continue;
        const uint8_t* passport = reinterpret_cast<const uint8_t*>(w) + PropertyOffset(pp);
        if (!clone::IsFetchName(ReadFString(passport + lo.name))) continue;
        const int32_t id = *reinterpret_cast<const int32_t*>(passport + lo.id);
        const int32_t* team = Field<int32_t>(w, "Team Int");
        const int32_t* myTeam = mine ? Field<int32_t>(mine, "Team Int") : nullptr;
        const bool otherId = id_ >= 0 && id != id_, otherSide = team && myTeam && *team != *myTeam;   // not yours
        if (otherId || otherSide) {
            if (w != skipped_) {
                skipped_ = w;
                HSM_LOG("hire: a fighter named Fetch (%s) is not the one hired: %s", ObjectName(w).c_str(),
                        otherId ? "another passport ID than Fetch/hired.ini's" : "on another team than yours");
            }
            continue;
        }
        ally_ = w;
        allyIndex_ = ObjectIndex(w);
        gameDrives_ = !a.ReplaceBrain(w);
        if (gameDrives_) { HSM_LOG("hire: Fetch is here (%s) but its brain could not be swapped; the game plays it", ObjectName(w).c_str()); return; }
        HSM_LOG("hire: Fetch is in the fight (%s, id %d); %s plays it", ObjectName(w).c_str(), id, name_.c_str());
        return;
    }
}

void Hire::Let(Adapter& a, const char* how) {
    if (player_ && ally_ && !gameDrives_) player_->Release(a, how);
    gameDrives_ = false;
    if (ally_) HSM_LOG("hire: Fetch let go (%s)", how);
    ally_ = nullptr; allyIndex_ = -1; g_ally = nullptr;
    foe_ = nullptr; foeIndex_ = -1;
}

void Hire::LevelChanged(Adapter& a) { Let(a, "the level changed"); }

// Its foe: the nearest standing fighter of another team.
UObject* Hire::PickFoe(Adapter& a) {
    const uint64_t now = GetTickCount64();
    if (foe_ && (!a.StillValid(foe_, foeIndex_) || a.IsDead(foe_))) foe_ = nullptr;
    if (foe_ && now < foeAt_) return foe_;
    foeAt_ = now + kFoeEveryMs;
    const int32_t* t = Field<int32_t>(ally_, "Team Int");
    const int team = t ? *t : 1;
    const FVector at = a.ActorLocation(ally_);
    std::vector<UObject*> who;
    std::vector<clone::HireFoe> facts;
    for (UObject* w : a.AllWillies()) {
        if (w == ally_) continue;
        const int32_t* wt = Field<int32_t>(w, "Team Int");
        const FVector p = a.ActorLocation(w);
        const double dx = p.x - at.x, dy = p.y - at.y, dz = p.z - at.z;
        who.push_back(w);
        facts.push_back({wt ? *wt : 0, !a.IsDead(w), float(std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0)});
    }
    const int i = clone::HireFoePick(team, facts);
    UObject* best = i >= 0 ? who[size_t(i)] : nullptr;
    if (best && best != foe_) HSM_LOG("hire: foe now %s", ObjectName(best).c_str());
    foe_ = best; foeIndex_ = best ? ObjectIndex(best) : -1;
    return foe_;
}

std::string Hire::Status() const {
    if (!setting_) return "off";
    if (!offline_) return "offline only";
    if (ally_ && loading_) return "reading " + name_ + "...";
    if (ally_ && gameDrives_) return "Fetch is at your side; the game plays it";
    if (ally_) return name_ + " plays Fetch at your side";
    if (!recording_) return "no recording to play it";
    return offered_.empty() ? "Hire muscle at the Fencer lists Fetch" : "Fetch: " + offered_;
}

void Hire::Tick(Adapter& a, const Config& cfg, const std::string& own, bool offline, bool fightLevel, float dt) {
    setting_ = cfg.hireFetch;
    offline_ = offline;
    const std::string want = cfg.hireClone.empty() ? own : cfg.hireClone;
    if (want != name_) { name_ = want; recording_ = RecordingThere(name_); if (player_ && !ally_) player_.reset(); }
    if (loading_ && loadDone_.load(std::memory_order_acquire)) {
        loader_.join();
        loading_ = false;
        player_ = std::move(loaded_);
        if (!player_->ready()) { HSM_LOG("hire: %s could not be read (Fetch.log says why); the game plays Fetch", name_.c_str()); }
    }
    if (!setting_ || !offline || !fightLevel) { if (ally_) Let(a, !setting_ ? "hire_fetch is off" : "the fight ended"); return; }
    if (ally_ && (!a.StillValid(ally_, allyIndex_))) { Let(a, "its body is gone"); return; }
    const uint64_t now = GetTickCount64();
    if (!ally_) {
        if (now < lookAt_) return;
        lookAt_ = now + kLookEveryMs;
        recording_ = RecordingThere(name_);
        if (!idRead_) { idRead_ = true; id_ = ReadHired(); }
        if (!recording_) return;
        Find(a);
        if (ally_ && !player_) StartLoad(cfg);
        return;
    }
    if (gameDrives_ || loading_ || !player_ || !player_->ready()) return;
    g_ally = ally_;
    UObject* foe = a.IsDead(ally_) ? nullptr : PickFoe(a);
    player_->TickBody(a, ally_, foe, dt, watch_);
}

}  // namespace fetch
