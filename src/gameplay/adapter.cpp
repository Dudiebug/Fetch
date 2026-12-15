#include "gameplay/adapter.h"
#include <windows.h>
#include "clone/hsm_clone.h"
#include "clone/hsm_clone_rules.h"
#include "gameplay/combat_sync.h"
#include "gameplay/damage_pin.h"
#include "hsm_chat.h"
#include "hsm_owner.h"
#include "log.h"
#include "match/hsm_roles.h"
#include "match/hsm_match.h"
#include "match/hsm_modes.h"
#include "match/hsm_team_kit.h"
#include "session/hsm_ground_clear.h"
#include "session/hsm_gvas.h"
#include "clone/hsm_pilot_kit.h"
#include "clone/hsm_clone_drill.h"
#include "sync/hsm_gore.h"
#include "ue/hook.h"
#include "ue/script_hook.h"
#include "util/hsm_names.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <map>
#include <set>

namespace hsm::game {
using namespace hsm::ue;
namespace {

struct FObjArray { UObject** data = nullptr; int32_t num = 0, max = 0; };

// The fighters holding or carrying a modular weapon. Since build 26641406 the weapon keeps them in "Parent Actors", an
// array: a hand that takes the weapon or a sheath adds its fighter, a drop removes it (Willie_BP.cpp Set_Up_Left_Hand_Weapon,
// Sheathe_on_Spawn), so two fighters can hold one weapon. The builds before had one "Parent Actor", which each pick-up
// overwrote. Fetch runs on both, so it reads whichever the weapon has. known is false when the actor has neither field
// (not a modular weapon) or the array is not sane; an entry may be null.
struct WeaponParents { UObject* const* data = nullptr; int32_t num = 0; bool known = false; };
WeaponParents ParentsOf(UObject* weapon) {
    WeaponParents out;
    if (!weapon) return out;
    if (const FObjArray* a = Field<FObjArray>(weapon, "Parent Actors")) {
        if (a->num < 0 || a->num > 64 || (a->num > 0 && !a->data)) return out;
        out.data = a->data; out.num = a->num; out.known = true;
    } else if (UObject** one = Field<UObject*>(weapon, "Parent Actor")) {
        out.data = one; out.num = 1; out.known = true;
    }
    return out;
}
// The holder added last (the one the single "Parent Actor" named), or null.
UObject* LastParent(const WeaponParents& p) {
    for (int32_t i = p.num - 1; i >= 0; --i) if (p.data[i]) return p.data[i];
    return nullptr;
}
bool HasParent(const WeaponParents& p, UObject* who) {
    for (int32_t i = 0; who && i < p.num; ++i) if (p.data[i] == who) return true;
    return false;
}
constexpr const char* kWillieClass = "Willie_BP_C";
constexpr const char* kZombieClass = "Willie_BP_Zombie_C";   // the Zombies format's bots: a child of Willie_BP_C with the rotten look, no new fields
constexpr const char* kGameInstanceClass = "GI_Settings_C";
constexpr const char* kSaveGameClass = "SG_GameProgress_C";
constexpr const char* kPassportStruct = "Str_Passport_Character1";
constexpr const char* kEquipmentStruct = "Str_SubPassport_Equipment";            // the passport's Equipment member (docs/REVERSE_ENGINEERING.md section 8)
constexpr const char* kPassportFreeMode = "Free Mode Player Character 1";      // GI_Settings, Free Mode
constexpr const char* kPassportProgression = "Player Character";              // GI_Settings, Progression career fighter
constexpr const char* kPassportDefault = "Free Mode Player Character 2";      // GI_Settings, stock player-2 slot
constexpr const char* kSavePassport = "Free Mode Player Character 1";         // SG_GameProgress_C field carrying the blob

// Input event names as generated for Willie_BP from DefaultInput.ini mappings (order = protocol enums).
constexpr const char* kAxisNames[kAxisCount] = {
    "Move Forward / Backward", "Move Right / Left", "Turn Right / Left Mouse", "Look Up / Down Mouse",
    "Turn Right / Left Gamepad", "Look Up / Down Gamepad", "Right Arm Axis", "Left Arm Axis",
    "Right Guard Axis", "Left Guard Axis",
};
constexpr const char* kActionNames[kActionCount] = {
    "Grab Left", "Grab Right", "Guard Left", "Guard Right", "Thrust", "Thrust Gamepad", "Jump", "Crouch Key",
    "Crouch Hold", "Run", "Swap Hands", "Toggle Camera Lock", "Key Forward", "Key Back", "Key Left", "Key Right",
    "Talk", "RightMouseButton", "MiddleMouseButton", "Chain Attack",
};
// Simulated body bones (UE mannequin layout used by the Willie skeleton). Missing bones are skipped.
constexpr const char* kPartHealth[7] = { "Head Health", "Body Upper Health", "Body Lower Health", "Arm_R Health", "Arm_L Health", "Leg_R Health", "Leg_L Health" };
// VitalsMsg.state bit i is field i (protocol/hsm_owner.h kVitalsState*).
// Steam build 26568321's names, then build 24185754's for the four that were renamed (the misspelt ones are the game's own).
constexpr const char* kStateBoolFields[] = { "Downed", "Combat Stance", "R Hand Active", "L Hand Active", "Is Crouched??",
                                             "R_Thrusting", "Threatening Stance", "Give Up" };
constexpr const char* kStateBoolFieldsOld[] = { "Downed", "Any_Guarding", "R_Guarding", "L_Guarding", "Is Crouched",
                                                "R_Thrusting", "Threatening Stance", "Give Up" };
static_assert(std::size(kStateBoolFields) == 8 && std::size(kStateBoolFieldsOld) == 8, "one name per state bit");
bool GetStateBool(UObject* willie, size_t i, bool& out) {
    return GetBool(willie, kStateBoolFields[i], out) || GetBool(willie, kStateBoolFieldsOld[i], out);
}

// Velocity tracking gains: reach the target over ~tau seconds, with caps so a bad sample cannot fling bodies.

int TrailingNumber(const std::string& s) {
    size_t i = s.size(); while (i > 0 && std::isdigit(static_cast<unsigned char>(s[i - 1]))) --i;
    return i < s.size() ? std::atoi(s.c_str() + i) : -1;
}

}  // namespace

bool Adapter::Resolve(UObject* worldContext) {
    world_ = worldContext;
    if (!statics_) if (UObject* c = FindObject("GameplayStatics", "Class")) statics_ = DefaultObject(reinterpret_cast<UClass*>(c));
    return statics_ != nullptr && world_ != nullptr;
}

UObject* Adapter::PlayerWillie(int localIndex) {
    Call c(statics_, "GetPlayerCharacter");
    c.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", localIndex);
    if (!c.invoke()) return nullptr;
    UObject* ch = c.get<UObject*>("ReturnValue");
    if (!ch) return nullptr;
    if (!willieClass_) {
        UClass* cls = ClassOf(ch);
        if (SameNameAscii(ObjectName(reinterpret_cast<UObject*>(cls)), kWillieClass)) willieClass_ = cls;
    }
    return willieClass_ && IsA(ch, willieClass_) ? ch : nullptr;
}

namespace {
UObject* WidgetLibrary() {
    static UObject* wbl = nullptr;
    if (!wbl) if (UObject* cls = FindObject("WidgetBlueprintLibrary", "Class")) wbl = DefaultObject(reinterpret_cast<UClass*>(cls));
    return wbl;
}
}  // namespace

// Same calls the game makes when a menu closes (decomp UI/UI_DeathDoor.cpp:118-119): our session travel skips the
// stock menu flow that would otherwise leave the menu's UI input mode and cursor behind.
void Adapter::RestoreGameInput() {
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", 0);
    UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr;
    if (!ctrl) return;
    inputTouched_ = true;
    Call mode(WidgetLibrary(), "SetInputMode_GameOnly");
    mode.set<UObject*>("PlayerController", ctrl).set<bool>("bFlushInput", false).invoke();
    SetBool(ctrl, "bShowMouseCursor", false);
}

namespace {
bool InViewportNow(UObject* w) {
    Call v(w, "IsInViewport");
    return v.invoke() && v.get<bool>("ReturnValue");
}
}  // namespace

// The stock pause menu is UI_Pause_Eng (decomp Willie_BP.cpp:11091). Matched by the substring "UI_Pause" so a different
// Blueprint suffix still works; the class name found is logged once. A closed menu can linger until garbage collection,
// so only a widget IsInViewport counts. Esc or a paused game arms a 2 s window of searches, kept up while the menu is open.
bool Adapter::PauseMenuOpen() {
    const uint32_t now = GetTickCount();
    if (pauseCheckAt_ && now - pauseCheckAt_ < 100) return pauseOpen_;
    pauseCheckAt_ = now;
    if (pauseOpen_ || (GetAsyncKeyState(VK_ESCAPE) & 0x8000) || GamePaused()) pauseArmedUntil_ = now + 2000;
    if (pauseOpen_ && pauseWidget_ && ObjectAt(pauseWidgetIndex_) == pauseWidget_ && InViewportNow(pauseWidget_)) return true;   // still the one
    if (int32_t(pauseArmedUntil_ - now) <= 0 || (pauseScanAt_ && now - pauseScanAt_ < 250)) return pauseOpen_;
    pauseScanAt_ = now;
    bool found = false;
    pauseWidget_ = nullptr;
    UClass* uw = FindClass("UserWidget");
    for (int32_t i = 0, n = ObjectCount(); i < n && uw && !found; ++i) {
        UObject* o = ObjectAt(i);
        if (!o || IsDefaultObject(o) || !IsA(o, uw)) continue;
        const std::string cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(o)));
        if (cls.find("UI_Pause") == std::string::npos) continue;
        Call v(o, "IsInViewport");
        if (!v.invoke() || !v.get<bool>("ReturnValue")) continue;
        found = true;
        pauseWidget_ = o; pauseWidgetIndex_ = i;
        if (!pauseLogged_) { pauseLogged_ = true; HSM_LOG("adapter: pause menu widget class '%s'", cls.c_str()); }
    }
    pauseOpen_ = found;
    return pauseOpen_;
}



void Adapter::ShowPauseCursor() {
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", 0);
    UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr;
    if (!ctrl) return;
    Call mode(WidgetLibrary(), "SetInputMode_GameAndUIEx");
    mode.set<UObject*>("PlayerController", ctrl).set<UObject*>("InWidgetToFocus", nullptr).set<uint8_t>("InMouseLockMode", 0)
        .set<bool>("bHideCursorDuringCapture", false).set<bool>("bFlushInput", false).invoke();
    SetBool(ctrl, "bShowMouseCursor", true);
}

bool Adapter::MenuInputBack() {
    if (!inputTouched_) return false;
    inputTouched_ = false;
    inputCaptured_ = false;
    ShowPauseCursor();
    return true;
}

// The call the game makes when its death screen opens (decomp UI/UI_DeathDoor.cpp:226): UI-only, no widget focused, the
// mouse not locked (EMouseLockMode::DoNotLock), the keys held now flushed (a running fighter stops). The viewport then
// ignores keys, so G (inventory), R (slow motion) and Esc (pause) reach neither the fighter nor the pause menu; the
// chat reads the OS key state and is unaffected.
void Adapter::CaptureInput(bool on) {
    inputCaptured_ = on;
    if (!on) { if (PauseMenuOpen()) ShowPauseCursor(); else RestoreGameInput(); return; }   // closing the chat must not take the pause menu's cursor
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", 0);
    UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr;
    if (!ctrl) return;
    inputTouched_ = true;
    Call mode(WidgetLibrary(), "SetInputMode_UIOnlyEx");
    mode.set<UObject*>("PlayerController", ctrl).set<UObject*>("InWidgetToFocus", nullptr).set<uint8_t>("InMouseLockMode", 0)
        .set<bool>("bFlushInput", true).invoke();
}

void Adapter::MenuCursor(bool on) {
    CaptureInput(on);
    if (!on) return;
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", 0);
    if (UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr) SetBool(ctrl, "bShowMouseCursor", true);
}

// One LineTraceSingle on the visibility channel from `start` to `end`, looking through `ignore`: true on a hit, with
// its impact point and the hit actor's name when asked for.
bool Adapter::TraceLine(const FVector& start, const FVector& end, const std::vector<UObject*>& ignore, FVector* impact, std::string* hitName) {
    static UObject* ksl = nullptr;
    if (!ksl) if (UObject* cls = FindObject("KismetSystemLibrary", "Class")) ksl = DefaultObject(reinterpret_cast<UClass*>(cls));
    struct ActorArray { UObject** data; int32_t num, max; };   // TArray<AActor*> view over our vector; the engine only reads it
    std::vector<UObject*> ignored = ignore;
    ActorArray skip{ignored.data(), int32_t(ignored.size()), int32_t(ignored.size())};
    Call t(ksl, "LineTraceSingle");
    t.set<UObject*>("WorldContextObject", world_).set("Start", start).set("End", end)
     .set<uint8_t>("TraceChannel", 0).set<bool>("bTraceComplex", false).set("ActorsToIgnore", skip).set<uint8_t>("DrawDebugType", 0)
     .set<bool>("bIgnoreSelf", true).set<float>("DrawTime", 0.f);
    if (!t.invoke() || !t.get<bool>("ReturnValue")) return false;
    const uint8_t* hit = static_cast<const uint8_t*>(t.paramPtr("OutHit"));
    if (!hit) return false;
    if (impact) std::memcpy(impact, hit + 40, sizeof *impact);   // FHitResult::ImpactPoint
    if (hitName) {
        Call b(statics_, "BreakHitResult");
        b.setFrom("Hit", hit);
        UObject* actor = b.invoke() ? b.get<UObject*>("HitActor") : nullptr;
        *hitName = actor ? ObjectName(actor) : std::string("nothing");
    }
    return true;
}

bool Adapter::FloorZ(const FVector& at, const std::vector<UObject*>& ignore, double& z, std::string* hitName) {
    FVector ip;
    if (!TraceLine(FVector{at.x, at.y, at.z + 150}, FVector{at.x, at.y, at.z - 600}, ignore, &ip, hitName)) return false;
    if (!std::isfinite(ip.z)) return false;
    z = ip.z;
    return true;
}


bool Adapter::LineClear(const FVector& from, const FVector& to, const std::vector<UObject*>& ignore, std::string* hitName) {
    return !TraceLine(from, to, ignore, nullptr, hitName);
}

bool Adapter::BoneLocation(UObject* willie, const char* bone, FVector& out) {
    UObject* mesh = willie ? MeshOf(willie) : nullptr;
    if (!mesh || !bone) return false;
    Call c(mesh, "GetSocketLocation");
    c.setName("InSocketName", MakeName(bone));
    if (!c.invoke()) return false;
    out = c.get<FVector>("ReturnValue");
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

static UObject* NavigationSystem() {
    static UObject* nav = nullptr;
    if (!nav) if (UObject* cls = FindObject("NavigationSystemV1", "Class")) nav = DefaultObject(reinterpret_cast<UClass*>(cls));
    return nav;
}


bool Adapter::PathTo(const FVector& from, const FVector& to, std::vector<FVector>& out, bool* partial) {
    out.clear();
    if (partial) *partial = false;
    UObject* nav = NavigationSystem();
    if (!nav || !world_) return false;
    static bool said = false;
    Call c(nav, "FindPathToLocationSynchronously");
    if (!c.valid() || !c.paramPtr("PathStart") || !c.paramPtr("PathEnd") || !c.paramPtr("ReturnValue")) {
        if (!said) { said = true; HSM_LOG("nav: FindPathToLocationSynchronously is not as expected in this build; no paths"); }
        return false;
    }
    c.set<UObject*>("WorldContextObject", world_).set("PathStart", from).set("PathEnd", to);
    if (c.paramPtr("PathfindingContext")) c.set<UObject*>("PathfindingContext", nullptr);
    if (c.paramPtr("FilterClass")) c.set<UObject*>("FilterClass", nullptr);
    if (!c.invoke()) return false;
    UObject* path = c.get<UObject*>("ReturnValue");
    if (!path) return false;
    struct FVectorArray { FVector* data = nullptr; int32_t num = 0, max = 0; };
    const FVectorArray* pts = Field<FVectorArray>(path, "PathPoints");
    if (!pts) {
        if (!said) { said = true; HSM_LOG("nav: a path has no PathPoints in this build; no paths"); }
        return false;
    }
    if (!pts->data || pts->num < 2 || pts->num > 256 || pts->max < pts->num) return false;
    for (int32_t i = 0; i < pts->num; ++i) {
        const FVector& v = pts->data[i];
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) { out.clear(); return false; }
        out.push_back(v);
    }
    if (partial) {
        Call p(path, "IsPartial");
        *partial = p.valid() && p.invoke() && p.get<bool>("ReturnValue");
    }
    return true;
}

// What a floor trace for a spawn must look through (test 5: it hit the fighter already standing at the spot): every
// fighter with its attached actors (armor pieces, held and sheathed weapons) and every weapon lying around.
std::vector<UObject*> Adapter::BodiesAndGear() {
    std::vector<UObject*> out = WeaponActors();
    for (UObject* w : AllWillies()) {
        out.push_back(w);
        Call att(w, "GetAttachedActors");
        att.set<bool>("bResetArray", true).set<bool>("bRecursivelyIncludeAttachedActors", true);
        FObjArray* arr = att.invoke() ? static_cast<FObjArray*>(att.paramPtr("OutActors")) : nullptr;
        if (arr && arr->num > 0 && arr->num <= 256)
            for (int32_t i = 0; i < arr->num; ++i) if (arr->data[i]) out.push_back(arr->data[i]);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

bool Adapter::ControlRotation(int localIndex, float& yaw, float& pitch) {
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", localIndex);
    UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr;
    if (!ctrl) return false;
    Call r(ctrl, "GetControlRotation");
    if (!r.invoke()) return false;
    FRotator rot = r.get<FRotator>("ReturnValue");
    yaw = float(std::remainder(rot.yaw, 360.0)); pitch = float(std::remainder(rot.pitch, 360.0));
    return std::isfinite(yaw) && std::isfinite(pitch);
}

bool Adapter::SetControlRotation(int localIndex, float yaw, float pitch) {
    Call pc(statics_, "GetPlayerController");
    pc.set<UObject*>("WorldContextObject", world_).set<int32_t>("PlayerIndex", localIndex);
    UObject* ctrl = pc.invoke() ? pc.get<UObject*>("ReturnValue") : nullptr;
    return ctrl && Call(ctrl, "SetControlRotation").set("NewRotation", FRotator{pitch, yaw, 0}).invoke();
}

UObject* Adapter::GameInstance() {
    // A full scan of the object array (hundreds of thousands) each call, and the host's DriveFighter asks for the mouse
    // look settings once per driven fighter per frame: the instance is kept and checked at its slot (drive_lean).
    if (lean_ && gi_ && ObjectAt(giIndex_) == gi_ && ClassOf(gi_) == giClass_ && !IsGarbage(gi_)) return gi_;
    std::vector<UObject*> gis = FindInstances(kGameInstanceClass);
    UObject* gi = gis.empty() ? nullptr : gis[0];
    gi_ = gi; giIndex_ = gi ? ObjectIndex(gi) : -1; giClass_ = gi ? ClassOf(gi) : nullptr;
    return gi;
}

// HSMMP_tmp_<pid>_<n>.sav: a slot of another running instance (a local host + client test) is still in use.
static bool OwnerAlive(const wchar_t* file) {
    unsigned long pid = 0;
    if (std::swscanf(file, L"HSMMP_tmp_%lu_", &pid) != 1 || !pid) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    DWORD code = 0;
    bool alive = GetExitCodeProcess(p, &code) && code == STILL_ACTIVE;
    CloseHandle(p);
    return alive;
}

// SaveGameToMemory/LoadGameFromMemory are C++-only in this engine build (not reflected, and inlined into the slot
// functions), so the blob goes through a temporary save slot: SaveGameToSlot writes exactly the bytes
// SaveGameToMemory would produce (GVAS header + object), which are read back from Saved/SaveGames and deleted.
std::wstring Adapter::SaveGamesDir() {
    if (!saveDir_.empty()) return saveDir_;
    UObject* ksl = nullptr;
    if (UObject* cls = FindObject("KismetSystemLibrary", "Class")) ksl = DefaultObject(reinterpret_cast<UClass*>(cls));
    Call dir(ksl, "GetProjectSavedDirectory");
    if (!dir.invoke()) return {};
    FStringArg rel = dir.get<FStringArg>("ReturnValue");
    Call abs(ksl, "ConvertToAbsolutePath");
    abs.set("Filename", rel);
    if (!abs.invoke()) return {};
    FStringArg full = abs.get<FStringArg>("ReturnValue");
    std::string path = ReadFString(&full);
    if (path.empty()) return {};
    { const std::u16string u = Utf16FromUtf8(path); saveDir_.assign(u.begin(), u.end()); }   // UTF-8 back to UTF-16 (a non-ASCII profile path)
    if (saveDir_.back() != L'/' && saveDir_.back() != L'\\') saveDir_ += L'/';
    saveDir_ += L"SaveGames/";
    // Sweep temporary slots a crashed session may have left in the player's save folder.
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((saveDir_ + L"HSMMP_tmp_*.sav").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        int removed = 0;
        do { if (!OwnerAlive(fd.cFileName) && DeleteFileW((saveDir_ + fd.cFileName).c_str())) ++removed; } while (FindNextFileW(h, &fd));
        FindClose(h);
        if (removed) HSM_LOG("adapter: removed %d leftover temporary save slot(s)", removed);
    }
    return saveDir_;
}

std::string Adapter::TempSlot() {
    char b[64];
    std::snprintf(b, sizeof b, "HSMMP_tmp_%lu_%u", GetCurrentProcessId(), ++slotCounter_);
    return b;
}

void Adapter::DeleteSlot(const std::string& slot) {
    FStringArgHolder name(slot);
    Call(statics_, "DeleteGameInSlot").set("SlotName", name.arg).set<int32_t>("UserIndex", 0).invoke();
}

bool Adapter::SaveToMemory(UObject* saveGame, std::vector<uint8_t>& out) {
    std::wstring dir = SaveGamesDir();
    if (dir.empty()) { HSM_LOG("adapter: Saved directory unknown"); return false; }
    // Two tries, each on a fresh slot: the save writer can fail once (0.7.1 logs: twice in one session, and the peers
    // then saw the default loadout); the step that failed is logged.
    for (int attempt = 1; attempt <= 2; ++attempt) {
        out.clear();
        std::string slot = TempSlot();
        FStringArgHolder name(slot);
        Call s(statics_, "SaveGameToSlot");
        s.set<UObject*>("SaveGameObject", saveGame).set("SlotName", name.arg).set<int32_t>("UserIndex", 0);
        const char* failed = !s.invoke() ? "call" : !s.get<bool>("ReturnValue") ? "the game's save" : nullptr;
        std::wstring file = dir + std::wstring(slot.begin(), slot.end()) + L".sav";
        if (!failed) {
            if (FILE* f = _wfopen(file.c_str(), L"rb")) {
                std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
                if (n > 0 && n <= 64L * 1024 * 1024) {
                    out.resize(size_t(n));
                    if (std::fread(out.data(), 1, out.size(), f) != out.size()) failed = "reading the file";
                } else failed = "the file's size";
                std::fclose(f);
            } else failed = "opening the file";
        }
        DeleteSlot(slot);
        if (!failed && !out.empty()) return true;
        HSM_LOG("adapter: SaveGameToSlot(%s) failed (%s)%s", slot.c_str(), failed ? failed : "empty", attempt == 1 ? "; trying again" : "");
    }
    out.clear();
    return false;
}

bool Adapter::ExportPassport(std::vector<uint8_t>& out) {
    UObject* gi = GameInstance();
    if (!gi) { HSM_LOG("adapter: export needs %s", kGameInstanceClass); return false; }
    bool freeMode = true;
    GetBool(gi, "Free Mode Activated", freeMode);
    const char* source = freeMode ? kPassportFreeMode : kPassportProgression;
    bool ok = SavePassportFrom(gi, FindProperty(ClassOf(gi), source), out);
    HSM_LOG("adapter: exported %s passport (%zu bytes)%s", freeMode ? "Free Mode" : "Progression", out.size(), ok ? "" : " FAILED");
    std::string why;
    if (ok && !hsm::CheckPassportSave(out.data(), out.size(), &why))        // peers would refuse it: a game update moved the save layout
        HSM_LOG("adapter: own passport export FAILS the loadout check (%s); other players will see the default loadout", why.c_str());
    return ok;
}


UObject* Adapter::NewSaveObject() {
    UClass* sgClass = FindClass(kSaveGameClass);
    if (!sgClass || !statics_) return nullptr;
    Call c(statics_, "CreateSaveGameObject");
    c.set<UClass*>("SaveGameClass", sgClass);
    return c.invoke() ? c.get<UObject*>("ReturnValue") : nullptr;
}

// ------------------------------------------------------------------ a Progression fight's end on the career (session/hsm_career.h)



int Adapter::PlayMode() { UObject* gi = GameInstance(); const uint8_t* m = gi ? Field<uint8_t>(gi, "Current Play Mode") : nullptr; return m ? *m : -1; }
int Adapter::CareerGameMode() { UObject* gi = GameInstance(); const uint8_t* m = gi ? Field<uint8_t>(gi, "Current Game Mode enum") : nullptr; return m ? *m : -1; }
int Adapter::CareerCombatMode() { UObject* gi = GameInstance(); const uint8_t* m = gi ? Field<uint8_t>(gi, "Current Combat Mode") : nullptr; return m ? *m : -1; }




// Copies one passport-typed property of `owner` into a fresh SG_GameProgress_C and serializes it.
bool Adapter::SavePassportFrom(UObject* owner, FProperty* src, std::vector<uint8_t>& out) {
    if (!src) return false;
    UObject* sg = NewSaveObject();
    FProperty* dst = sg ? FindProperty(ClassOf(sg), kSavePassport) : nullptr;
    if (!dst || PropertySize(src) != PropertySize(dst) || PropertyType(src) != PropertyType(dst)) {
        HSM_LOG("adapter: passport properties missing or mismatched (%s)", PropertyName(src).c_str()); return false;
    }
    CopyPropertyValue(dst, reinterpret_cast<uint8_t*>(sg) + PropertyOffset(dst), reinterpret_cast<uint8_t*>(owner) + PropertyOffset(src));
    WholeBody(reinterpret_cast<uint8_t*>(sg) + PropertyOffset(dst), false);   // the copy that is kept goes without the saved blood and dirt
    return SaveToMemory(sg, out);
}

UObject* Adapter::LoadPassportSave(const std::vector<uint8_t>& blob) {
    std::string why;
    if (!hsm::CheckPassportSave(blob.data(), blob.size(), &why)) {     // before the engine creates and fills anything from it
        HSM_LOG("adapter: refused loadout blob (%zu bytes): %s", blob.size(), why.c_str());
        return nullptr;
    }
    UClass* sgClass = FindClass(kSaveGameClass);
    std::wstring dir = SaveGamesDir();
    if (dir.empty()) return nullptr;
    std::string slot = TempSlot();
    std::wstring file = dir + std::wstring(slot.begin(), slot.end()) + L".sav";
    FILE* f = _wfopen(file.c_str(), L"wb");
    if (!f) { HSM_LOG("adapter: cannot write temporary save slot"); return nullptr; }
    bool wrote = std::fwrite(blob.data(), 1, blob.size(), f) == blob.size();
    std::fclose(f);
    UObject* sg = nullptr;
    if (wrote) {
        FStringArgHolder name(slot);
        Call c(statics_, "LoadGameFromSlot");
        c.set("SlotName", name.arg).set<int32_t>("UserIndex", 0);
        sg = c.invoke() ? c.get<UObject*>("ReturnValue") : nullptr;
    }
    DeleteSlot(slot);
    _wremove(file.c_str());                              // in case DeleteGameInSlot did not (bad data)
    if (!sg || !sgClass || !IsA(sg, sgClass)) { HSM_LOG("adapter: loadout blob is not a %s", kSaveGameClass); return nullptr; }
    return sg;
}

// Copies the passport into a deferred-spawned Willie: from the blob's SaveGame, or the stock player-2 slot.
bool Adapter::CopyPassport(UObject* willie, const SpawnOptions& o, double& height) {
    FProperty* dst = FindProperty(ClassOf(willie), "Character Passport");
    const uint8_t* from = static_cast<const uint8_t*>(o.passport);
    if (!from) {
        UObject* owner = nullptr; FProperty* src = nullptr;
        if (o.blob) {
            owner = LoadPassportSave(*o.blob);
            src = owner ? FindProperty(ClassOf(owner), kSavePassport) : nullptr;
            if (src && o.kitWho) StandInMissingGear(reinterpret_cast<uint8_t*>(owner) + PropertyOffset(src), *o.blob, o.kitType, o.kitWho, willie);
        }
        if (!src) { owner = GameInstance(); src = owner ? FindProperty(ClassOf(owner), kPassportDefault) : nullptr; }
        if (!src || (dst && PropertySize(src) != PropertySize(dst))) { HSM_LOG("adapter: cannot copy passport"); return false; }
        from = reinterpret_cast<uint8_t*>(owner) + PropertyOffset(src);
    }
    if (!dst) { HSM_LOG("adapter: Willie has no Character Passport"); return false; }
    CopyPropertyValue(dst, reinterpret_cast<uint8_t*>(willie) + PropertyOffset(dst), from);
    height = 0.5;
    if (UObject* st = FindObject(kPassportStruct, "UserDefinedStruct"))
        if (FProperty* h = FindPropertyPrefix(st, "Height_"); h && PropertySize(h) == sizeof(double)) std::memcpy(&height, from + PropertyOffset(h), sizeof height);
    if (!std::isfinite(height)) height = 0.5;
    if (o.height >= 0.0 && std::isfinite(o.height) && !o.bot)      // a role's Height, at the spawn only: the passport copy the game reads at BeginPlay
        if (UObject* st = FindObject(kPassportStruct, "UserDefinedStruct"))
            if (FProperty* h = FindPropertyPrefix(st, "Height_"); h && PropertySize(h) == sizeof(double)) {
                height = std::clamp(o.height, 0.0, hsm::kMaxSpawnHeight);   // past 1.0: the Juggernaut's INI scale; the game's own height map runs unclamped
                std::memcpy(reinterpret_cast<uint8_t*>(willie) + PropertyOffset(dst) + PropertyOffset(h), &height, sizeof height);
            }
    ApplyBuild(willie, dst, o.bot, o.weight, o.playerBuild && !o.bot);
    if (bare_) StripEquipment(willie, dst);
    if (!o.bot && !o.careerBody) WholeBody(reinterpret_cast<uint8_t*>(willie) + PropertyOffset(dst), true);
    return true;
}

// ---- pilot_kit and modded gear (clone/hsm_pilot_kit.h)

bool Adapter::PathLoads(const std::string& path) {
    if (auto it = pathLoads_.find(path); it != pathLoads_.end()) return it->second;
    const std::string asset = KitAssetName(path);
    bool ok = FindClass(asset) != nullptr || LoadClassBlocking(path) != nullptr;
    if (!ok && asset.size() > 2 && asset.compare(asset.size() - 2, 2, "_C") != 0) ok = FindObject(asset, "") != nullptr;   // an object, not a class
    if (pathLoads_.size() < 4096) pathLoads_.emplace(path, ok);
    return ok;
}

int Adapter::StandInMissingGear(uint8_t* passport, const std::vector<uint8_t>& blob, uint8_t kitType, const std::string& who, UObject* where) {
    std::vector<KitEntry> kit;
    std::string why;
    if (!ReadKitEntries(blob.data(), blob.size(), kit, &why)) {
        HSM_LOG("kit: %s's gear could not be listed (%s): it is worn as it is", who.c_str(), why.c_str());
        return 0;
    }
    // The check itself: a stock class that must load. When it does not, nothing is said to be missing (that would strip everything).
    static constexpr const char* kStock = "/Game/Assets/Weapons/Blueprints/ModularWeaponBP.ModularWeaponBP_C";
    if (!PathLoads(kStock)) { HSM_LOG("kit: gear cannot be checked here (%s does not load): %s's is worn as it is", kStock, who.c_str()); return 0; }
    const clone::WeaponType fallback = kitType >= 1 && kitType <= 7 ? clone::WeaponType(kitType) : clone::WeaponType::Swords1H;
    const std::vector<clone::KitStandIn> plan =
        clone::KitStandIns(kit, [this](const std::string& p) { return clone::KitCheckable(p) && !PathLoads(p); }, fallback);
    if (plan.empty()) return 0;
    UObject* st = FindObject(kPassportStruct, "UserDefinedStruct");
    UObject* sub = FindObject(kEquipmentStruct, "UserDefinedStruct");
    FProperty* eq = st ? FindPropertyPrefix(st, "Equipment_") : nullptr;
    if (!eq || !sub) { HSM_LOG("kit: %s's kit names %zu piece(s) this game does not have, and the passport cannot be edited here", who.c_str(), plan.size()); return 0; }
    uint8_t* eqAt = passport + PropertyOffset(eq);
    // A byte member of a value (its Tier, an armour piece's Slot), or -1.
    const auto byteAt = [](FProperty* vp, const uint8_t* value, const char* prefix) {
        UObject* vs = PropertyStruct(vp);
        FProperty* f = vs ? FindPropertyPrefix(vs, prefix) : nullptr;
        return f && PropertySize(f) == 1 ? int(value[PropertyOffset(f)]) : -1;
    };
    // An object or class member the game loaded as nothing (or one that cannot be told: then it is taken as nothing).
    const auto isNull = [](FProperty* vp, const uint8_t* value, const std::string& field) {
        if (field.empty()) return true;
        UObject* vs = PropertyStruct(vp);
        FProperty* f = vs ? FindProperty(vs, field) : nullptr;
        if (!f) return true;
        const std::string t = PropertyType(f);
        if ((t != "ObjectProperty" && t != "ClassProperty") || PropertySize(f) != sizeof(void*)) return true;
        void* ptr = nullptr;
        std::memcpy(&ptr, value + PropertyOffset(f), sizeof ptr);
        return ptr == nullptr;
    };
    int replaced = 0;
    for (const clone::KitStandIn& s : plan) {
        const char* map = s.place == KitPlace::Armour ? "ArmorinSlots_" : s.place == KitPlace::Hand ? "WeaponinHands_" : "WeaponsinSlots_";
        FProperty* m = FindPropertyPrefix(sub, map);
        std::vector<ue::MapPair> pairs;
        FProperty *kp = nullptr, *vp = nullptr;
        uint8_t* value = nullptr;
        int key = -1;
        std::string skip;
        // The engine fills a map in the file's order, so an entry is found by its place, once both list as many.
        if (!m || !MapPairsAt(m, eqAt, pairs, &kp, &vp) || !kp || !vp || PropertySize(kp) != 1) skip = "its map could not be read";
        else if (int(pairs.size()) != clone::KitCount(kit, s.place)) skip = "its map holds " + std::to_string(pairs.size()) + " entries, the file " + std::to_string(clone::KitCount(kit, s.place));
        else if (s.index < 0 || s.index >= int(pairs.size())) skip = "no such entry";
        else {
            value = const_cast<uint8_t*>(pairs[size_t(s.index)].value);
            key = int(*pairs[size_t(s.index)].key);
            if (!isNull(vp, value, s.field)) { HSM_LOG("kit: %s's %s %d: %s did load here after all: worn as it is", who.c_str(), KitPlaceName(s.place), s.index, s.missing.c_str()); continue; }
        }
        const int tier = value ? std::clamp(byteAt(vp, value, "Tier_"), 0, 7) : 0;
        bool ok = false;
        std::string made;
        if (value && s.place == KitPlace::Armour) {
            const int slot = key >= 0 ? key : byteAt(vp, value, "Slot_");   // where it is worn: the map's key
            Call g(GameInstance(), "Generate Armor");
            g.set<uint8_t>("Tier", uint8_t(tier)).set<uint8_t>("Slot", uint8_t(slot)).setReal("Module Spawn Chance", 0.5)
                .set<bool>("Mercenary Colors", false).set<bool>("Force Armor Metal Material", false);
            if (g.valid() && FindProperty(g.function(), "Black Colors")) g.set<bool>("Black Colors", false);   // build 26568321 on; 24185754 has none
            if (void* out = g.valid() && g.invoke() ? g.paramPtr("Armor Passport") : nullptr) {
                UObject* vs = PropertyStruct(vp);
                FProperty* core = vs ? FindPropertyPrefix(vs, "ArmorCore_") : nullptr;   // the piece itself: none, and nothing is worn
                const bool real = core && !isNull(vp, static_cast<const uint8_t*>(out), PropertyName(core));
                if (real) {
                    CopyPropertyValue(vp, value, out);
                    ok = true;
                    made = "a stock piece for slot " + std::to_string(slot);
                } else skip = "the game made no piece for slot " + std::to_string(slot);
                ClearPropertyValue(vp, out);   // the call's own copy (its maps) is freed here
            } else skip = "Generate Armor could not be called";
        } else if (value) {
            ok = WithWeaponPassport(where, uint8_t(s.type), tier, [&](const void* p) { CopyPropertyValue(vp, value, p); });
            made = std::string("a stock ") + clone::GroupName(uint8_t(s.type));
            if (!ok) skip = "no weapon could be made";
        }
        if (ok) ++replaced;
        HSM_LOG("kit: %s's %s %d: %s is not installed here (a mod?): %s", who.c_str(), KitPlaceName(s.place), s.index, s.missing.c_str(),
                ok ? (made + ", tier " + std::to_string(tier) + ", in its place").c_str() : ("no stand-in (" + skip + "), so it comes up empty").c_str());
    }
    return replaced;
}

Adapter::DressResult Adapter::DressFrom(UObject* willie, const std::vector<uint8_t>& blob, std::vector<uint8_t>* backup, bool standIns,
                                        uint8_t kitType, const std::string& who, std::vector<uint8_t>* dressed) {
    DressResult r;
    if (!willie || !Call(willie, "Set Up Armor").valid()) { r.why = "no fighter (or not one the game dresses)"; return r; }   // Call refuses a stale object
    FProperty* dst = FindProperty(ClassOf(willie), "Character Passport");
    UObject* st = FindObject(kPassportStruct, "UserDefinedStruct");
    if (!dst || !st) { r.why = "the fighter has no passport (a game update?)"; return r; }
    if (backup && !SavePassportFrom(willie, dst, *backup)) { r.why = "your own kit could not be kept to give back, so it stays on"; return r; }
    UObject* sg = LoadPassportSave(blob);
    FProperty* src = sg ? FindProperty(ClassOf(sg), kSavePassport) : nullptr;
    if (!src || PropertySize(src) != PropertySize(dst) || PropertyType(src) != PropertyType(dst)) { r.why = "the kit could not be read"; return r; }
    uint8_t* from = reinterpret_cast<uint8_t*>(sg) + PropertyOffset(src);
    uint8_t* mine = reinterpret_cast<uint8_t*>(willie) + PropertyOffset(dst);
    if (standIns) r.standIns = StandInMissingGear(from, blob, kitType, who, willie);
    if (dressed && !SavePassportFrom(sg, src, *dressed)) dressed->clear();
    // The body is the fighter's own: the game sets its height, build and fat only as it spawns (Willie_BP Setup Character), and
    // its wounds are this fight's.
    for (const char* own : {"Height_", "Weight_", "Fat_", "BodyPartConditions_", "CharacterCondition_"})
        if (FProperty* m = FindPropertyPrefix(st, own)) CopyPropertyValue(m, from + PropertyOffset(m), mine + PropertyOffset(m));
    // What it holds and carries goes first, on the old passport (each hand writes what it let go of there; Willie_BP Set Up Right
    // Hand Weapon), so the new one is read whole by Add Startup Weapons, which hands out nothing while the right hand holds.
    Call left(willie, "Set Up Left Hand Weapon");
    left.set<UObject*>("Weapon L", nullptr).set<bool>("Dropped with No Damage", true).set<bool>("Destroy Previous", true).invoke();
    Call right(willie, "Set Up Right Hand Weapon");
    right.set<UObject*>("Weapon R", nullptr).set<bool>("Dropped With no Damage", true).set<bool>("Destroy Previous", true).invoke();
    Call sheaths(willie, "Event Clear Sheathed Weapon Slots");
    sheaths.invoke();
    CopyPropertyValue(dst, mine, from);
    r.changed = true;
    WholeBody(mine, false);   // no saved blood and dirt from the kit's player
    Call armour(willie, "Set Up Armor");
    armour.set<bool>("Clear Previous", true).set<bool>("No Check Block Kostyl", false);
    if (armour.valid() && FindProperty(armour.function(), "Change All Slots")) armour.set<bool>("Change All Slots", false);   // build 26568321 on; 24185754 has none
    const bool worn = armour.valid() && armour.invoke();
    Call weapons(willie, "Add Startup Weapons");   // the passport's weapons in hand and sheathed, 0.4 s on
    const bool armed = weapons.valid() && weapons.invoke();
    if (FProperty* eq = FindPropertyPrefix(st, "Equipment_")) {
        UObject* sub = FindObject(kEquipmentStruct, "UserDefinedStruct");
        const uint8_t* eqAt = mine + PropertyOffset(eq);
        std::vector<ue::MapPair> pairs;
        auto count = [&](const char* map) { FProperty* m = sub ? FindPropertyPrefix(sub, map) : nullptr; return m && MapPairsAt(m, eqAt, pairs) ? int(pairs.size()) : 0; };
        r.armour = count("ArmorinSlots_"); r.hands = count("WeaponinHands_"); r.sheaths = count("WeaponsinSlots_");
    }
    r.ok = worn && armed;
    if (!r.ok) r.why = !worn ? "Set Up Armor could not be called" : "Add Startup Weapons could not be called";
    return r;
}

Adapter::Worn Adapter::WornNow(UObject* willie) {
    Worn w;
    if (!willie || !Call(willie, "Set Up Armor").valid()) return w;   // Call refuses a stale object
    std::vector<ue::MapPair> pairs;
    if (MapPairs(willie, "Currently Equipped Armor", pairs)) w.armour = int(pairs.size());
    UObject** r = Field<UObject*>(willie, "Weapon R");
    UObject** l = Field<UObject*>(willie, "Weapon L");
    w.right = r && *r && !IsBodyWeapon(*r);
    w.left = l && *l && !IsBodyWeapon(*l);
    return w;
}

// Steam build 26568321 keeps a fighter's body in its passport: BodyPartConditions and CharacterCondition, which the fighter
// puts on its limbs and health one second after BeginPlay (Willie_BP.cpp:21784). A passport kept in mid fight carries that
// fight's wounds, so a fighter spawned from one gets a whole body on its own copy here: every limb at 100, Health 100, no
// bleeding. Always: the saved blood and dirt (a vertex-paint map) goes, which is large and would be kept in every recording.
// Build 24185754's passport has neither member, and nothing is done there.
void Adapter::WholeBody(uint8_t* passport, bool heal) {
    UObject* st = FindObject(kPassportStruct, "UserDefinedStruct");
    FProperty* parts = st ? FindPropertyPrefix(st, "BodyPartConditions_") : nullptr;
    FProperty* cond = st ? FindPropertyPrefix(st, "CharacterCondition_") : nullptr;
    if (!parts && !cond) return;
    UObject* partsSt = FindObject("Str_Character_Body_Condition", "UserDefinedStruct");
    UObject* condSt = FindObject("Str_CharacterCondition", "UserDefinedStruct");
    const auto put = [&](FProperty* in, FProperty* p, double v) {
        if (p && PropertyType(p) == "DoubleProperty") std::memcpy(passport + PropertyOffset(in) + PropertyOffset(p), &v, sizeof v);
    };
    int limbs = 0;
    if (heal && parts && partsSt)
        for (FProperty* p : StructProperties(partsSt)) { put(parts, p, 100.0); ++limbs; }
    if (cond && condSt) {
        if (heal) { put(cond, FindPropertyPrefix(condSt, "Health_"), 100.0); put(cond, FindPropertyPrefix(condSt, "Bleeding_"), 0.0); }
        if (FProperty* paint = FindPropertyPrefix(condSt, "VertexPaint_"); paint && PropertyType(paint) == "MapProperty")
            ClearPropertyValue(paint, passport + PropertyOffset(cond) + PropertyOffset(paint));
    }
    static bool logged = false;
    if (logged || !heal) return;
    logged = true;
    if (!parts || !partsSt || !cond || !condSt) HSM_LOG("adapter: the passport's body condition could not be reset (a game update?); fighters start as their passport says");
    else HSM_LOG("adapter: fighters start whole (%d limb value(s) reset on the passport copy)", limbs);
}

// Brawl: empties the maps of the passport's Equipment (armour in slots, weapons in slots, weapons in hands) on the
// spawned fighter's own copy, so it comes up with no armour and fists in both hands. The copy was made from the blob or
// the stock slot above; neither (nor the game instance's passport, nor any save) is touched.
void Adapter::StripEquipment(UObject* willie, FProperty* passport) {
    UObject* st = FindObject(kPassportStruct, "UserDefinedStruct");
    FProperty* eq = st ? FindPropertyPrefix(st, "Equipment_") : nullptr;
    UObject* sub = FindObject(kEquipmentStruct, "UserDefinedStruct");
    int cleared = 0;
    if (eq && sub) {
        uint8_t* at = reinterpret_cast<uint8_t*>(willie) + PropertyOffset(passport) + PropertyOffset(eq);
        for (FProperty* p : StructProperties(sub))
            if (PropertyType(p) == "MapProperty") { ClearPropertyValue(p, at + PropertyOffset(p)); ++cleared; }
    }
    static bool warned = false;
    if (!cleared && !warned) { warned = true; HSM_LOG("adapter: brawl: the passport's Equipment has no maps to clear; fighters keep their gear"); }
    HSM_LOG("adapter: %s spawned bare (%d equipment map(s) cleared)", ObjectName(willie).c_str(), cleared);
}

// The tier's build on the spawned fighter's own copy of the passport (never the save or the generator's). The Weight
// is the Muscle Rate in the game's Willie_BP: the body's mass scale runs 1..1.25 over 0..1 and the grip's hold limit
// 1..1.5, so two players with different Weights are different bodies (a Free Mode 2.0 made one fighter 33% heavier with a 60%
// stronger grip: #294 #295 #301). A player gets exactly the forced Weight (SetBuild); a bot, or any fighter with
// force_strength=0, its own clamped to 0..1. Fetch's clone (playerBuild): its own, its player's, up to 2.0 (clone::CloneBuildWeight).
void Adapter::ApplyBuild(UObject* willie, FProperty* passport, bool bot, double roleWeight, bool playerBuild) {
    UObject* st = FindObject(kPassportStruct, "UserDefinedStruct");
    FProperty* w = st ? FindPropertyPrefix(st, "Weight_") : nullptr;
    if (!w || PropertySize(w) != sizeof(double)) {
        static bool logged = false;
        if (!logged) HSM_LOG("adapter: the passport has no double Weight; builds stay as they are");
        logged = true;
        return;
    }
    uint8_t* at = reinterpret_cast<uint8_t*>(willie) + PropertyOffset(passport) + PropertyOffset(w);
    double own = 0;
    std::memcpy(&own, at, sizeof own);
    const bool role = roleWeight >= 0.0 && std::isfinite(roleWeight) && !bot;   // a role's Weight is the mode's rule: it holds with force_strength off too
    const bool force = (buildOn_ || role) && !bot;
    const double want = playerBuild && !force ? clone::CloneBuildWeight(own, false) : BuildWeight(own, role ? roleWeight : buildWeight_, force);
    if (want != own) std::memcpy(at, &want, sizeof want);          // a NaN own compares unequal too
    const std::string name = ObjectName(willie);
    if (playerBuild && !force)
        HSM_LOG("adapter: %s build kept as its player's (Weight %.3f%s, mass x%.2f, grip x%.2f)", name.c_str(), want,
                want != own ? ", read out of range" : "", MassScaleFor(want), GripScaleFor(want));
    else if (force)
        HSM_LOG("adapter: %s build forced (Weight %.3f -> %.3f, tier %d, mass x%.2f, grip x%.2f)", name.c_str(), own, want, buildTier_,
                MassScaleFor(want), GripScaleFor(want));
    else if (want != own)
        HSM_LOG("adapter: %s build clamped (Weight %.3f -> %.3f, mass x%.2f, grip x%.2f)%s", name.c_str(), own, want, MassScaleFor(want), GripScaleFor(want),
                bot ? " (bot)" : "");
    else if (!bot)
        HSM_LOG("adapter: %s build kept (Weight %.3f, mass x%.2f, grip x%.2f)", name.c_str(), own, MassScaleFor(want), GripScaleFor(want));
}

// A weapon or foot's Kick Power: what the game multiplies a hit's push by (Willie_BP Deal Complex Damage). The piece a hand lets go of
// gets the game's value back, because anyone can pick it up next.









// #36 evidence: how the spawned fighter's head is set up (Face Type, the passport's Weight, the head material's
// 'Body Hidden' scalar: 1 hides the body texture on the head/neck), to read against a screenshot.
static void LogAppearance(UObject* w) {
    const int32_t* face = Field<int32_t>(w, "Face Type");
    double weight = -1;
    if (FProperty* passport = FindProperty(ClassOf(w), "Character Passport"))
        if (UObject* st = FindObject(kPassportStruct, "UserDefinedStruct"))
            if (FProperty* wp = FindPropertyPrefix(st, "Weight_"); wp && PropertySize(wp) == sizeof(double))
                std::memcpy(&weight, reinterpret_cast<uint8_t*>(w) + PropertyOffset(passport) + PropertyOffset(wp), sizeof weight);
    float hidden = -1;
    UObject* const* head = Field<UObject*>(w, "Head Material");
    if (head && *head) {
        Call get(*head, "K2_GetScalarParameterValue");
        get.setName("ParameterName", MakeName("Body Hidden"));
        if (get.valid() && get.invoke()) hidden = get.get<float>("ReturnValue");
    }
    HSM_LOG("adapter: %s appearance: Face Type %d, Weight %.3f, head 'Body Hidden' %.2f", ObjectName(w).c_str(), face ? int(*face) : -1, weight,
            double(hidden));
}

UObject* Adapter::SpawnFighter(const SpawnOptions& o) {
    const auto t0 = std::chrono::steady_clock::now();   // the line below says what the spawn took (round restarts: one a frame)
    UClass* willie = FindClass(o.fighterClass ? o.fighterClass : kWillieClass);   // Zombies' bots: the zombie class (match/hsm_fighter_class.h)
    if (!willie && o.fighterClass && std::string(o.fighterClass) == kZombieClass) {
        // Infection on an arena map: nothing there references the zombie Willie yet (pre24 tester feedback).
        willie = LoadClassBlocking("/Game/Character/Blueprints/Willie_BP_Zombie.Willie_BP_Zombie_C");
        HSM_LOG("adapter: zombie class %s", willie ? "loaded" : "could not be loaded; spawning the stock fighter");
        if (!willie) willie = FindClass(kWillieClass);
    }
    UClass* aiCtrl = o.brain && !o.stockBrain ? FindClass("AIController") : nullptr;
    if (!willie || (o.brain && !o.stockBrain && !aiCtrl)) { HSM_LOG("adapter: spawn classes missing"); return nullptr; }
    double rad = o.yawDeg * 0.017453292519943295;
    FTransform t; t.rotation = {0, 0, std::sin(rad / 2), std::cos(rad / 2)}; t.translation = o.at;
    Call begin(statics_, "BeginDeferredActorSpawnFromClass");
    begin.set<UObject*>("WorldContextObject", world_).set<UClass*>("ActorClass", willie).set("SpawnTransform", t)
         .set<uint8_t>("CollisionHandlingOverride", 2).set<UObject*>("Owner", nullptr).set<uint8_t>("TransformScaleMethod", 1);
    UObject* w = begin.invoke() ? begin.get<UObject*>("ReturnValue") : nullptr;
    if (!w) { HSM_LOG("adapter: BeginDeferredActorSpawnFromClass failed"); return nullptr; }
    double height = 0.5;
    CopyPassport(w, o, height);
    if (int32_t* team = Field<int32_t>(w, "Team Int")) *team = o.teamInt;
    if (!o.stockBrain) {
        if (UClass** cls = Field<UClass*>(w, "AIControllerClass")) *cls = aiCtrl;
        if (uint8_t* ap = Field<uint8_t>(w, "AutoPossessAI")) *ap = o.brain ? 3 : 0;   // EAutoPossessAI PlacedInWorldOrSpawned / Disabled
    }
    // Same height mapping as the stock spawner: lift 0..10 cm and scale 0.875..1. The game's own map is
    // MapRangeUnclamped, so a height past 1.0 (the Juggernaut's INI scale, match/hsm_roles.h) rides the same line: 3.8 -> 1.35.
    height = std::clamp(height, 0.0, hsm::kMaxSpawnHeight);
    t.translation.z += 10.0 * height;
    double sc = 0.875 + 0.125 * height; t.scale = {sc, sc, sc};
    if (height > 1.0 && !heightLogged_) {   // once: a fighter built past the stock cap, the tester's evidence
        heightLogged_ = true;
        HSM_LOG("adapter: spawned a fighter at height %.2f (scale %.3f)", height, sc);
    }
    // Steam build 24185754: the career's body as the start body, as the stock spawner sets it (BP_SpawnerPoint_Willies.cpp:144);
    // the fighter's BeginPlay copies it onto its limbs and health, after FinishSpawningActor below. Build 26568321 has no such
    // field: there the body is in the passport, and CopyPassport left it alone.
    if (o.careerBody) {
        UObject* gi = GameInstance();
        FProperty* src = gi ? FindProperty(ClassOf(gi), "Player Body Condition") : nullptr;
        FProperty* dst = src ? FindProperty(ClassOf(w), "Start Body Condition") : nullptr;
        if (src && dst && PropertySize(src) == PropertySize(dst) && PropertyType(src) == PropertyType(dst))
            CopyPropertyValue(dst, reinterpret_cast<uint8_t*>(w) + PropertyOffset(dst), reinterpret_cast<const uint8_t*>(gi) + PropertyOffset(src));
        else if (src) HSM_LOG("adapter: the career's body could not be carried into the fighter (fields missing or mismatched); it starts whole");
    }
    // A career Brawl or Blossfechten fight: the stock spawner's kit flags, on every fighter as the stock spawner does
    // (session/hsm_career.h CareerSpawnKitFor); the fighter's BeginPlay leaves the weapons off by them.
    const hsm::CareerSpawnKit kit = hsm::CareerSpawnKitFor(FreeModeActive(), CareerCombatMode());
    if ((kit.pants && !SetBool(w, "Spawn in Pants", true)) || (kit.blossfechten && !SetBool(w, "Blossfechten Gear", true)))
        HSM_LOG("adapter: the fight's %s kit could not be set on the fighter (field missing)", kit.pants ? "Brawl" : "Blossfechten");
    else if (kit.pants || kit.blossfechten)   // a few fighters a fight: each one is the tester's evidence
        HSM_LOG("adapter: a career %s: this fighter starts %s", kit.pants ? "Brawl" : "Blossfechten", kit.pants ? "in pants, no weapons" : "in training gear");
    Call finish(statics_, "FinishSpawningActor");
    finish.set<UObject*>("Actor", w).set("SpawnTransform", t).set<uint8_t>("TransformScaleMethod", 1);
    UObject* done = finish.invoke() ? finish.get<UObject*>("ReturnValue") : nullptr;
    if (!done) { HSM_LOG("adapter: FinishSpawningActor failed"); return nullptr; }
    if (o.brain && !o.stockBrain) {
        UObject* ctrl = ControllerOf(done);
        if (!ctrl) HSM_LOG("adapter: spawned fighter has no controller");
        else SetBool(ctrl, "bSetControlRotationFromPawnOrientation", false);   // aim comes from the remote player
    }
    HSM_LOG("adapter: spawned %s at (%.0f, %.0f, %.0f)%s in %.1f ms", o.stockBrain ? "bot" : o.brain ? "fighter" : "puppet", o.at.x, o.at.y, o.at.z,
            o.blob || o.passport ? "" : " with default loadout", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    LogAppearance(done);
    return done;
}

UObject* Adapter::ControllerOf(UObject* pawn) {
    Call c(pawn, "GetController");
    return c.invoke() ? c.get<UObject*>("ReturnValue") : nullptr;
}

void Adapter::KeepRemoteFighter(UObject* willie, float yawDeg, float pitchDeg) {
    SetBool(willie, "Player", true);   // Willie computes Player once from local player 0/1; mod fighters are players too
    // No lock-on here (sync audit item 18): it reads the host's Camera Lock On and writes its own SetControlRotation over
    // the client's sent one (Willie_BP.cpp:16529, 16549). The client's camera is its own.
    if (double* lock = Field<double>(willie, "Lock on Strength")) *lock = 0.0;
    game::RefreshDamageCache(willie);   // its cached damage rate was set before that (gameplay/damage_pin.h)
    UObject* ctrl = nullptr;
    if (lean_) if (UObject** c = Field<UObject*>(willie, "Controller")) ctrl = *c;   // the pawn's own field: no GetController call
    if (!ctrl) ctrl = ControllerOf(willie);
    if (!ctrl) return;
    if (lean_) {
        // The rotation stays once set (hsm_drivelean.h ControlRotationGate); the table forgets fighters long gone.
        if (rotationGate_.size() > 32) rotationGate_.clear();
        const double nowMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!rotationGate_[willie].Needed(ctrl, yawDeg, pitchDeg, nowMs)) return;
    }
    Call(ctrl, "SetControlRotation").set("NewRotation", FRotator{pitchDeg, yawDeg, 0}).invoke();
}

bool Adapter::EnsureBrain(UObject* willie) {
    if (!willie) return false;
    if (ControllerOf(willie)) return true;
    UClass* aiCtrl = FindClass("AIController");
    if (UClass** cls = Field<UClass*>(willie, "AIControllerClass"); cls && aiCtrl) *cls = aiCtrl;
    Call(willie, "SpawnDefaultController").invoke();
    UObject* ctrl = ControllerOf(willie);
    if (ctrl) SetBool(ctrl, "bSetControlRotationFromPawnOrientation", false);   // aim comes from the remote player
    HSM_LOG("adapter: %s %s a controller for the hand-off", ObjectName(willie).c_str(), ctrl ? "got" : "could not get");
    return ctrl != nullptr;
}

bool Adapter::ReplaceBrain(UObject* willie) {
    if (!willie) return false;
    if (UObject* ctrl = ControllerOf(willie)) {
        Call(ctrl, "UnPossess").invoke();
        DestroyActor(ctrl);
    }
    if (ControllerOf(willie)) { HSM_LOG("adapter: %s kept its own controller", ObjectName(willie).c_str()); return false; }
    return EnsureBrain(willie);
}

// The game's mouse look scale (GI_Settings: Willie_BP.cpp:11407, 11542 multiply the mouse axes by it, Y also by the
// invert). Host physics: a client's mouse axes go out multiplied by its own, and the host divides its own back out
// (sync audit item 16).
bool Adapter::MouseLook(float& sensitivity, bool& invert) {
    UObject* gi = GameInstance();
    double* sens = gi ? Field<double>(gi, "Mouse Sensitivity") : nullptr;
    if (!sens || !std::isfinite(*sens)) return false;
    sensitivity = float(*sens);
    invert = false;
    GetBool(gi, "Invert Mouse", invert);
    return true;
}

bool Adapter::LockOnStrength(double& strength) {
    UObject* gi = GameInstance();
    const double* lock = gi ? Field<double>(gi, "Lock On Strength") : nullptr;
    if (!lock || !std::isfinite(*lock)) return false;
    strength = *lock;
    return true;
}

bool Adapter::SetFighterMouseLook(UObject* willie, float sensitivity, bool invert) {
    double* sens = willie ? Field<double>(willie, "Mouse Sesitivity") : nullptr;
    if (!sens) return false;
    *sens = sensitivity;
    SetBool(willie, "Inverted?", invert);
    return true;
}



// Every fighter with Player set points player 0's audio listener at its own head once (a DoOnce, Willie_BP.cpp:19304-
// 19317), so under host physics each client's fighter took the host's ears (sync audit item 17). Points it back.
void Adapter::KeepAudioListener(UObject* mine) {
    UObject* ctrl = ControllerOf(mine);
    UObject** cam = Field<UObject*>(mine, "First Person Camera");
    if (ctrl && cam && *cam) Call(ctrl, "SetAudioListenerAttenuationOverride").set<UObject*>("AttachToComponent", *cam).invoke();   // location left zero, as the game's
}

void Adapter::DestroyActor(UObject* actor) {
    if (!actor) return;
    Call(actor, "K2_DestroyActor").invoke();
    static bool reported = false;   // the in-game proof that AllWillies can tell destroyed fighters by their flag
    if (!reported) { reported = true; HSM_LOG("adapter: a destroyed actor is %smarked as garbage", IsGarbage(actor) ? "" : "NOT "); }
}

// Each object is asked its own class's question: AActor::IsActorBeingDestroyed for an actor, UActorComponent::IsBeingDestroyed
// for a component, nothing for anything else. Neither thunk checks its class (shipping ProcessEvent does not either): the
// actor's reads byte 0x5D, which on a component is bit 40 of its ComponentTags array pointer, so a tagged mesh read as
// "being destroyed" on one machine and not on the other (docs/TWO_PLAYER_TEST_5.md section 1).
bool Adapter::BeingDestroyed(UObject* o) {
    static UClass* actorClass = nullptr;
    static UClass* componentClass = nullptr;
    static UFunction* actorFn = nullptr;
    static UFunction* componentFn = nullptr;
    // Prepared once (native classes, they outlive every level): this runs for each carried actor of each fighter every frame
    // (StillValid), and a Call looks its function and parameter up by name on every use.
    static PreparedCall actorCall, componentCall;
    if (!actorFn && (actorClass = FindClass("Actor"))) {
        actorFn = FindFunction(actorClass, "IsActorBeingDestroyed");
        if (actorFn) actorCall = PreparedCall(actorClass, "IsActorBeingDestroyed", {"ReturnValue"});
    }
    if (!componentFn && (componentClass = FindClass("ActorComponent"))) {
        componentFn = FindFunction(componentClass, "IsBeingDestroyed");
        if (componentFn) componentCall = PreparedCall(componentClass, "IsBeingDestroyed", {"ReturnValue"});
    }
    if (!o) return false;
    PreparedCall* pc = actorFn && actorCall.valid() && IsA(o, actorClass) ? &actorCall
                     : componentFn && componentCall.valid() && IsA(o, componentClass) ? &componentCall : nullptr;
    if (!pc) return false;
    return pc->invoke(o) && pc->take<bool>(0);
}

bool Adapter::StillValid(UObject* o, int32_t index) const {
    if (!o || index < 0 || ObjectAt(index) != o) return false;
    return !destroyAware_ || (!IsGarbage(o) && !BeingDestroyed(o));
}

// What a fighter carries: its held and sheathed weapons, quiver, feet and fists, and every actor attached to it (armour). The
// weapons are actors of their own and are not owned by the fighter; the list holds no duplicates and may hold other fighters.
std::vector<UObject*> Adapter::CarriedActors(UObject* willie) {
    std::vector<UObject*> carried;
    for (const char* f : {"Weapon R", "Weapon L", "Attached Bolt Quiver"})
        if (UObject** p = Field<UObject*>(willie, f); p && *p) carried.push_back(*p);
    // Also its feet, the fists of a cut-off upper body and its sheathed weapons: actors of their own, constrained to the
    // body, not attached (Willie_BP.cpp:18941, 18811, 7007). A slot variable can outlive its weapon's sheath, so a weapon
    // is taken only while this fighter is still one of its holders (ParentsOf).
    for (const char* f : {"Foot R Weapon", "Foot L Weapon", "Sapwned R Hand Weapon Upper Body", "Sapwned L Hand Weapon Upper Body",
                          "Weapon Slot R 1", "Weapon Slot R 2", "Weapon Slot Back", "Weapon Slot L 1", "Weapon Slot L 2"})
        if (UObject** p = Field<UObject*>(willie, f); p && *p)
            if (HasParent(ParentsOf(*p), willie)) carried.push_back(*p);
    Call att(willie, "GetAttachedActors");
    att.set<bool>("bResetArray", true).set<bool>("bRecursivelyIncludeAttachedActors", true);
    if (att.invoke())
        if (FObjArray* arr = static_cast<FObjArray*>(att.paramPtr("OutActors")); arr && arr->num > 0 && arr->num <= 256)
            for (int32_t i = 0; i < arr->num; ++i) carried.push_back(arr->data[i]);
    std::sort(carried.begin(), carried.end());
    carried.erase(std::unique(carried.begin(), carried.end()), carried.end());
    return carried;
}

void Adapter::StopHair(UObject* willie, bool destroy) {
    UObject** p = Field<UObject*>(willie, "Hair");
    UObject* hair = p ? *p : nullptr;
    if (!hair || IsGarbage(hair) || BeingDestroyed(hair)) return;   // none, or already going: the game's Destroy Hair skips it too
    // Its one parameter (a bool, bInEnableSimulation in UE 5.4) starts zeroed, which is false, so it is not set by name. Up to
    // 0.3.0 it was set as "bEnable", which the call does not have: the call still turned it off, and logged an error each time.
    Call off(hair, "SetEnableSimulation");
    const bool stopped = off.valid() && off.invoke();
    if (destroy) Call(hair, "K2_DestroyComponent").invoke();
    HSM_LOG("adapter: hair of %s simulation %s%s", ObjectName(willie).c_str(), stopped ? "off" : "NOT turned off", destroy ? ", destroyed" : "");
}

namespace {
constexpr double kParkMaxMs = 3000;   // a parked fighter is destroyed by then whatever the paint plugin says
double NowMsLocal() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}

// HasAnyTasksQueuedUp on the fighter's VertexPaintDetectionComponent (REVERSE_ENGINEERING.md: check it before changing
// a painted mesh). False when the component or the call is missing.
bool Adapter::PaintTasksQueued(UObject* willie) {
    if (!paintClassLooked_) {
        paintClassLooked_ = true;
        paintClass_ = FindClass("VertexPaintDetectionComponent");
        HSM_LOG("adapter: paint component class %s (fighters %s for paint tasks before they are destroyed)", paintClass_ ? "ok" : "MISSING",
                paintClass_ ? "wait" : "do not wait");
    }
    if (!paintClass_) return false;
    Call get(willie, "GetComponentByClass");
    get.set<UClass*>("ComponentClass", paintClass_);
    UObject* comp = get.valid() && get.invoke() ? get.get<UObject*>("ReturnValue") : nullptr;
    if (!comp) return false;
    Call busy(comp, "HasAnyTasksQueuedUp");
    return busy.valid() && busy.invoke() && busy.get<bool>("ReturnValue");
}

void Adapter::FinishDestroy(Parked& pk, const char* why, double t0Ms) {
    int destroyed = 0;
    for (auto& [a, i] : pk.carried) {
        if (!StillValid(a, i)) continue;
        DestroyActor(a);
        ++destroyed;
    }
    const std::string name = ObjectName(pk.willie);
    if (StillValid(pk.willie, pk.index)) DestroyActor(pk.willie);
    HSM_LOG("adapter: destroyed %s and %d carried actor(s) in %.1f ms (%s)", name.c_str(), destroyed, NowMsLocal() - t0Ms, why);
}

void Adapter::DestroyFighter(UObject* willie, int32_t index) {
    if (!StillValid(willie, index)) return;
    for (const Parked& pk : parked_) if (pk.willie == willie && pk.index == index) return;   // already on its way
    const double t0 = NowMsLocal();
    Parked pk;
    pk.willie = willie; pk.index = index; pk.sinceMs = t0;
    UClass* fighter = FindClass(kWillieClass);
    for (UObject* a : CarriedActors(willie)) {
        if (!a || a == willie || IsA(a, fighter)) continue;
        pk.carried.push_back({a, ObjectIndex(a)});
    }
    StopHair(willie, true);
    if (!PaintTasksQueued(willie)) { FinishDestroy(pk, "now", t0); return; }
    // The plugin's queued task would run on the freed mesh (#72): out of sight until it is done (TickDeferredDestroys).
    Call(willie, "SetActorHiddenInGame").set<bool>("bNewHidden", true).invoke();
    Call(willie, "SetActorEnableCollision").set<bool>("bNewActorEnableCollision", false).invoke();
    for (auto& [a, i] : pk.carried) {
        if (!StillValid(a, i)) continue;
        Call(a, "SetActorHiddenInGame").set<bool>("bNewHidden", true).invoke();
        Call(a, "SetActorEnableCollision").set<bool>("bNewActorEnableCollision", false).invoke();
    }
    HSM_LOG("adapter: %s has paint tasks queued; parked out of sight until they are done (%zu carried actor(s))",
            ObjectName(willie).c_str(), pk.carried.size());
    parked_.push_back(std::move(pk));
}

void Adapter::TickDeferredDestroys() {
    const double now = NowMsLocal();
    for (auto it = parked_.begin(); it != parked_.end();) {
        Parked& pk = *it;
        if (!StillValid(pk.willie, pk.index)) { it = parked_.erase(it); continue; }   // gone with the level
        const bool waited = now - pk.sinceMs >= kParkMaxMs;
        if (!waited && PaintTasksQueued(pk.willie)) { ++it; continue; }
        FinishDestroy(pk, waited ? "parked; paint tasks still queued after the wait" : "parked until its paint tasks were done", pk.sinceMs);
        it = parked_.erase(it);
    }
}

FVector Adapter::ActorLocation(UObject* actor) {
    Call c(actor, "K2_GetActorLocation");
    return c.invoke() ? c.get<FVector>("ReturnValue") : FVector{};
}

double Adapter::ActorYaw(UObject* actor) {
    Call c(actor, "K2_GetActorRotation");
    return c.invoke() ? c.get<FRotator>("ReturnValue").yaw : 0.0;
}




// An actor of the loaded level a fallback may read: not being destroyed, a finite place (a destroyed one reads (0,0,0)).





bool Adapter::BindInputs(UObject* willie) {
    if (!bindings_.empty()) return true;
    UClass* cls = ClassOf(willie);
    for (size_t i = 0; i < kAxisCount; ++i) {
        auto fns = FunctionsWithPrefix(cls, std::string("InpAxisEvt_") + kAxisNames[i] + "_K2Node");
        if (fns.empty()) { HSM_LOG("adapter: no axis event for %s", kAxisNames[i]); continue; }
        axisFn_[i] = fns[0];
        bindings_[fns[0]] = {true, i, false};
    }
    for (size_t i = 0; i < kActionCount; ++i) {
        auto fns = FunctionsWithPrefix(cls, std::string("InpActEvt_") + kActionNames[i] + "_K2Node");
        if (fns.empty()) continue;   // e.g. Guard Left/Right are mapped in config but unused by Willie
        // Each action node compiles to a pressed event and (optionally) a released event with a higher node index.
        std::sort(fns.begin(), fns.end(), [](UFunction* a, UFunction* b) {
            return TrailingNumber(ObjectName(reinterpret_cast<UObject*>(a))) < TrailingNumber(ObjectName(reinterpret_cast<UObject*>(b))); });
        pressFn_[i] = fns[0]; bindings_[fns[0]] = {false, i, true};
        if (fns.size() > 1) { releaseFn_[i] = fns[1]; bindings_[fns[1]] = {false, i, false}; }
    }
    HSM_LOG("adapter: bound %zu input events", bindings_.size());
    return !bindings_.empty();
}

float Adapter::ReadAxisParam(UFunction* fn, void* params) {
    FProperty* p = FindProperty(fn, "AxisValue");
    if (!p || !params) return 0.f;
    float v; std::memcpy(&v, static_cast<uint8_t*>(params) + PropertyOffset(p), sizeof v);
    return std::isfinite(v) ? v : 0.f;
}

void Adapter::ApplyAxis(UObject* willie, Axis a, float value) {
    if (UFunction* fn = axisFn_[size_t(a)]) Call(willie, fn).set<float>("AxisValue", value).invoke();
}

void Adapter::FireAction(UObject* willie, Action a, bool pressed) {
    UFunction* fn = pressed ? pressFn_[size_t(a)] : releaseFn_[size_t(a)];
    if (fn) Call(willie, fn).invoke();   // FKey parameter left zeroed; Willie's handlers do not read it
}

UObject* Adapter::MeshOf(UObject* willie) {
    UObject** mesh = Field<UObject*>(willie, "Mesh");
    return mesh ? *mesh : nullptr;
}



bool Adapter::ReadVitals(UObject* willie, uint8_t entity, VitalsMsg& out) {
    double* health = willie ? Field<double>(willie, "Health") : nullptr;
    if (!health) return false;
    out = VitalsMsg{}; out.entity = entity;
    auto d = [&](const char* name) { double* p = Field<double>(willie, name); return p && std::isfinite(*p) ? float(*p) : 0.f; };
    out.health = d("Health"); out.consciousness = d("Consciousness"); out.stamina = d("Stamina"); out.bleeding = d("Bleeding");
    for (size_t i = 0; i < 7; ++i) out.partHealth[i] = d(kPartHealth[i]);
    bool b = false;
    if (GetBool(willie, "DED", b) && b) out.flags |= 1;
    if (GetBool(willie, "Fallen", b) && b) out.flags |= 2;
    if (Field<double>(willie, "Consciousness") && out.consciousness <= 0.f) out.flags |= 4;
    out.severed = ReadSeveredMask(willie);
    // Bit per dislocatable joint, in sync/hsm_gore.h's order (Willie_BP.cpp:1250-1255): the stand-ins free that joint.
    constexpr const char* kDislocatedBoolFields[] = { "Arm R Dislocated", "Arm L Dislocated", "Leg R Dislocated",
                                                      "Leg L Dislocated", "Neck Dislocated", "Spine Dislocated" };
    static_assert(std::size(kDislocatedBoolFields) == sync::kGoreJoints, "one name per gore joint bit");
    for (uint32_t j = 0; j < sync::kGoreJoints; ++j)
        if (GetBool(willie, kDislocatedBoolFields[j], b) && b) out.dislocated |= 1u << j;
    // What other fighters' code reads on this fighter (sync audit items 1, 9, 23, 30; Willie_BP.cpp:400-1310).
    for (size_t i = 0; i < std::size(kStateBoolFields); ++i)
        if (GetStateBool(willie, i, b) && b) out.state |= uint8_t(1u << i);
    out.state = clone::GuardState(out.state);
    out.weaponSkill = d("Weapon Skill (Temp)"); out.tonus = d("All Body Tonus"); out.noise = d("Total Noise");
    out.light = d("In Light Meter"); out.exhaustion = d("Exhaustion");
    if (FVector* md = Field<FVector>(willie, "Movement Dislocation")) {
        const double m = std::sqrt(md->x * md->x + md->y * md->y + md->z * md->z);
        out.moveDislocation = std::isfinite(m) ? float(m) : 0.f;
    }
    return true;
}










}  // namespace hsm::game

namespace hsm::game {
namespace {
constexpr const char* kWeaponClass = "ModularWeaponBP_C";
constexpr const char* kBodyWeaponClasses[] = {"Weapon_Fists_C", "Weapon_Feet_C"};   // Willie_BP.cpp:18811, 18941
constexpr const char* kArmorClass = "BP_Armor_Master_C";
constexpr const char* kArmorStruct = "Str_Passport_Armor1";
// Owner sync only: these pause the game (UI_Lose, UI_GiveUp, UI_NextFIght all call SetGamePaused(true)), which stops
// that player's stream, and offer "return to tavern / another fight". Host sync keeps its old list.
std::vector<std::pair<UObject*, int32_t>> g_suppressed;

// A pause menu other than `self` is in the viewport (see PauseMenuOpen for the class match).
bool ClassNamed(UObject* o, const char* name) { return o && SameNameAscii(ObjectName(reinterpret_cast<UObject*>(ClassOf(o))), name); }
}  // namespace

bool Adapter::IsWillie(UObject* o) {
    if (!willieClass_) willieClass_ = FindClass(kWillieClass);
    return o && willieClass_ && IsA(o, willieClass_);
}

bool Adapter::FreeModeActive() { bool f = true; UObject* gi = GameInstance(); if (gi) GetBool(gi, "Free Mode Activated", f); return f; }



// ---------------------------------------------------------------- combat scenarios (match/hsm_scenarios.h)
namespace {
struct ScriptArray { const uint8_t* data; int32_t num, max; };
// A TArray property of one-byte elements (an enum or byte array) as "1,3"; "?" when it is not what it should be.
// An FText living at `t` as UTF-8; "?" when it cannot be read.
}  // namespace








// ---------------------------------------------------------------- Progression: the next fights the hub offers
namespace {
// The career's "Available Combat Events" (Str_Passport_CombatEvent1 elements): on the save object or the game instance.
// The mod's own temporary save objects hold an empty list, so the longest list found is the career's.
struct EventList { UObject* owner = nullptr; const uint8_t* data = nullptr; int32_t num = 0, stride = 0; };
// Why one holder's "Available Combat Events" reads as it does (#621): the first of FindEventList's checks it fails, or
// the count it holds. Same checks, same order, so the line names the exact reason the list came back empty.
// A GI integer as text, whatever width this build gives it (career money is Kismet Int64 here, Int in the decompiled
// index): 8 and 4 bytes are read, another size says so. "?" when the property is missing.
// The fight list's state, one line per holder (the save objects and the game instance) plus the career's money state and
// whether the level's own game manager is there to refill it (#621). The host's first read of a hub visit only.
// A text-like member of the event struct, as a name: the Scenario Name if it has one, else the first text, string or name member.
}  // namespace







bool Adapter::GamePaused() {
    Call c(statics_, "IsGamePaused");
    c.set<UObject*>("WorldContextObject", world_);
    return c.invoke() && c.get<bool>("ReturnValue");
}

void Adapter::SetGamePaused(bool paused) {
    Call(statics_, "SetGamePaused").set<UObject*>("WorldContextObject", world_).set<bool>("bPaused", paused).invoke();
}



// A Blueprint class that no loaded asset references yet (the zombie Willie on an arena map, for Infection): loaded by
// its object path through KismetSystemLibrary (MakeSoftClassPath -> Conv_SoftClassPathToSoftClassRef ->
// LoadClassAsset_Blocking). A hitch the first time; nullptr when the path does not resolve.
UClass* Adapter::LoadClassBlocking(const std::string& path) {
    UObject* ksl = nullptr;
    if (UObject* cls = FindObject("KismetSystemLibrary", "Class")) ksl = DefaultObject(reinterpret_cast<UClass*>(cls));
    if (!ksl) return nullptr;
    FStringArgHolder str(path);
    Call make(ksl, "MakeSoftClassPath");
    make.set("PathString", str.arg);
    if (!make.valid() || !make.invoke()) return nullptr;
    Call conv(ksl, "Conv_SoftClassPathToSoftClassRef");
    void* softPath = make.paramPtr("ReturnValue");
    if (!conv.valid() || !softPath) return nullptr;
    conv.setFrom("SoftClassPath", softPath);
    if (!conv.invoke()) return nullptr;
    Call load(ksl, "LoadClassAsset_Blocking");
    void* softRef = conv.paramPtr("ReturnValue");
    if (!load.valid() || !softRef) return nullptr;
    load.setFrom("AssetClass", softRef);
    return load.invoke() ? load.get<UClass*>("ReturnValue") : nullptr;
}


bool Adapter::OpenPhotoMode(UObject* willie) {
    UObject** pm = willie ? Field<UObject*>(willie, "BPC_PhotoMode") : nullptr;
    if (!pm || !*pm) { HSM_LOG("adapter: photo mode: the fighter has no BPC_PhotoMode"); return false; }
    Call c(*pm, "Photo Mode");
    if (!c.valid()) { HSM_LOG("adapter: photo mode: BPC_PhotoMode has no Photo Mode function"); return false; }
    // Key: the key that opened it (FKey: its FName first, then details the engine looks up itself); the game's icons follow it.
    if (void* k = c.paramPtr("Key")) *static_cast<FName*>(k) = MakeName("C");
    return c.invoke();
}

bool Adapter::PhotoModeOpen(UObject* willie, bool& open) {
    UObject** pm = willie ? Field<UObject*>(willie, "BPC_PhotoMode") : nullptr;
    return pm && *pm && GetBool(*pm, "bIsUsingPhotoMode", open);
}

std::string Adapter::PhotoFolder(UObject* willie) {
    UObject** pm = willie ? Field<UObject*>(willie, "BPC_PhotoMode") : nullptr;
    bool custom = false;
    if (!pm || !*pm || !GetBool(*pm, "bUseCustomScreenshotFolder", custom) || !custom) return {};
    const void* path = FieldPtr(*pm, "CustomScreenshotFolderPath");
    return path ? ReadFString(path) : std::string();
}

bool Adapter::IsDead(UObject* willie) { bool d = false; return GetBool(willie, "DED", d) && d; }

// Every weapon Blueprint derives from ModularWeaponBP_C (re/out/bp/_class_summary.tsv); the Willie's weapon fields are
// typed ModularWeaponBP_C, fists and feet included. Owner sync walks the class chain, comparing names by FName once the
// first match has shown it (FNames live as long as the process; class objects may be reloaded).
bool Adapter::IsWeapon(UObject* actor) {
    if (!subclassWeapons_) return ClassNamed(actor, kWeaponClass);
    for (UClass* c = actor ? ClassOf(actor) : nullptr; c; c = SuperOf(c)) {
        const FName n = ObjectFName(reinterpret_cast<UObject*>(c));
        if (weaponNameKnown_) {
            if (n.index == weaponName_.index && n.number == weaponName_.number) return true;
        } else if (SameNameAscii(NameToString(n), kWeaponClass)) {
            weaponName_ = n;
            weaponNameKnown_ = true;
            return true;
        }
    }
    return false;
}

bool Adapter::IsBodyWeapon(UObject* actor) {
    if (!actor) return false;
    const std::string cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(actor)));
    for (const char* body : kBodyWeaponClasses) if (cls == body) return true;
    return false;
}



std::vector<UObject*> Adapter::AllWillies() {
    std::vector<UObject*> out;
    // Destroyed fighters stay in the object array until garbage collection; once the destroy is over only their
    // garbage flag tells them apart (the purges destroyed them again every second, test 2).
    // FindInstances matches class names exactly, so the zombie class (a child of Willie_BP_C, no new fields) is
    // scanned on its own: without it the Zombies format's bots are invisible to every scan (#561).
    for (const char* cls : {kWillieClass, kZombieClass})
        for (UObject* w : FindInstances(cls)) if (!destroyAware_ || (!IsGarbage(w) && !BeingDestroyed(w))) out.push_back(w);
    return out;
}

// One pass over the object array; each class is tested once per pass (class objects may be reloaded between passes).
std::vector<UObject*> Adapter::WeaponActors() {
    std::vector<UObject*> out;
    std::unordered_map<UClass*, bool> weaponClass;
    for (int32_t i = 0, n = ObjectCount(); i < n; ++i) {
        UObject* o = ObjectAt(i);
        if (!o || IsDefaultObject(o) || IsGarbage(o)) continue;
        auto it = weaponClass.find(ClassOf(o));
        if (it == weaponClass.end()) it = weaponClass.emplace(ClassOf(o), IsWeapon(o)).first;
        if (it->second && (!destroyAware_ || !BeingDestroyed(o))) out.push_back(o);
    }
    return out;
}

bool Adapter::NearestLooseWeapon(const FVector& from, FVector& out) {
    double best = 1e300; bool found = false;
    for (UObject* w : WeaponActors()) {
        if (IsBodyWeapon(w) || IsModActor(w)) continue;
        const WeaponParents parents = ParentsOf(w);
        if (!parents.known || LastParent(parents)) continue;
        const FVector v = ActorLocation(w);
        const double d = (v.x - from.x) * (v.x - from.x) + (v.y - from.y) * (v.y - from.y) + (v.z - from.z) * (v.z - from.z);
        if (d < best) { best = d; out = v; found = true; }
    }
    return found;
}

bool Adapter::IsModActor(UObject* a) {
    if (!a || modActors_.empty()) return false;
    std::erase_if(modActors_, [&](const auto& m) { return !StillValid(m.first, m.second); });   // gone ones leave the list
    for (const auto& m : modActors_) if (m.first == a) return true;
    return false;
}




UObject* Adapter::SpawnActorAt(UClass* cls, const FVector& at, const FRotator& rot) {
    if (!cls || !statics_ || !world_) return nullptr;
    FTransform t; t.translation = at;
    Call begin(statics_, "BeginDeferredActorSpawnFromClass");
    begin.set<UObject*>("WorldContextObject", world_).set<UClass*>("ActorClass", cls).set("SpawnTransform", t)
         .set<uint8_t>("CollisionHandlingOverride", 1).set<UObject*>("Owner", nullptr).set<uint8_t>("TransformScaleMethod", 1);
    UObject* a = begin.invoke() ? begin.get<UObject*>("ReturnValue") : nullptr;
    if (!a) return nullptr;
    Call finish(statics_, "FinishSpawningActor");
    finish.set<UObject*>("Actor", a).set("SpawnTransform", t).set<uint8_t>("TransformScaleMethod", 1);
    a = finish.invoke() ? finish.get<UObject*>("ReturnValue") : nullptr;
    if (!a) return nullptr;
    Call move(a, "K2_SetActorLocationAndRotation");
    move.set<FVector>("NewLocation", at).set<FRotator>("NewRotation", rot).set<bool>("bSweep", false).set<bool>("bTeleport", true);
    move.invoke();
    return a;
}

namespace {
// An armour piece's class: BP_Armor_Master_C and its children carry both.
}

void Adapter::ReadForgedTypes(UObject* willie, uint8_t* types) {
    static std::set<std::string> told;   // each weapon once: the log is how a player can check this reads what they hold
    for (int h = 0; h < 2; ++h) {
        types[h] = 0;
        UObject** held = Field<UObject*>(willie, h == 0 ? "Weapon R" : "Weapon L");
        if (!held || !*held) continue;
        UClass** head = Field<UClass*>(*held, "Module Head");
        UClass** grip = Field<UClass*>(*held, "Grip Module");
        if (!head || !*head || !grip || !*grip) continue;
        const std::string headName = ObjectName(reinterpret_cast<UObject*>(*head)), gripName = ObjectName(reinterpret_cast<UObject*>(*grip));
        types[h] = uint8_t(clone::ForgedWeaponType(headName.c_str(), gripName.c_str()));
        if (told.size() < 64 && told.insert(headName + gripName).second) HSM_LOG("adapter: forged weapon %s + %s is type %d", headName.c_str(), gripName.c_str(), int(types[h]));
    }
}

// The pieces a fighter wears: each one's class, slot and own data (hsm_clone_armor.h reads a modded piece by its data where its
// name says nothing). The game keeps them in the Willie's "Currently Equipped Armor" (slot -> Str_Passport_Armor1, whose
// ArmorCore is the piece's class): Set Up Armor spawns each piece only to read its settings, copies its meshes onto the Willie
// and destroys it (Willie_BP.cpp, Set Up Armor), so no armour actor stays attached. A piece's settings are its class defaults:
// the game sets none of the ones read here at spawn (BP_Armor_Master and its children only read them).
// Each class is logged once with what it read as, so a player can check a piece the mod does not know.
bool Adapter::ReadArmour(UObject* willie, std::vector<clone::ArmourPiece>& out) {
    out.clear();
    UClass* master = FindClass(kArmorClass);   // checked each time: a Blueprint class can be reloaded elsewhere
    std::vector<ue::MapPair> pairs;
    FProperty *keyProp = nullptr, *valueProp = nullptr;
    if (!master || !MapPairs(willie, "Currently Equipped Armor", pairs, &keyProp, &valueProp) || !keyProp || !valueProp) return false;
    static bool toldLayout = false;
    FProperty* core = FindPropertyPrefix(PropertyStruct(valueProp), "ArmorCore_");
    if (PropertySize(keyProp) != 1 || !core || PropertyType(core) != "ClassProperty" || PropertySize(core) != 8) {
        if (!toldLayout) HSM_LOG("adapter: armour map has key size %d, value %s, core %s: not read", PropertySize(keyProp),
                                 PropertyType(valueProp).c_str(), core ? PropertyType(core).c_str() : "missing");
        toldLayout = true;
        return false;
    }
    static std::set<std::string> told;
    for (const ue::MapPair& pair : pairs) {
        UClass* cls;
        std::memcpy(&cls, pair.value + PropertyOffset(core), sizeof cls);
        UObject* a = cls && IsChildOf(cls, master) ? DefaultObject(cls) : nullptr;
        if (!a) continue;   // an empty slot (no class) or a class that is not armour
        clone::ArmourPiece p;
        p.cls = ObjectName(reinterpret_cast<UObject*>(cls));
        p.slot = *pair.key;
        GetBool(a, "Metal?", p.metal);
        GetBool(a, "Hide Jaw (BS)", p.hideJaw);
        if (FProperty* v = FindProperty(cls, "Visor Max Open"); v && PropertyType(v) == "StructProperty" && PropertySize(v) == 24) {
            double r[3];
            std::memcpy(r, reinterpret_cast<const uint8_t*>(a) + PropertyOffset(v), sizeof r);
            p.visor = std::any_of(std::begin(r), std::end(r), [](double x) { return std::isfinite(x) && std::fabs(x) > 1e-3; });
        }
        if (UObject** snd = Field<UObject*>(a, "Hit Sound"); snd && *snd) p.sound = ObjectName(*snd);
        if (told.size() < 256 && told.insert(p.cls).second) {
            const clone::Helm h = clone::HelmOf(p);
            HSM_LOG("adapter: armour %s slot=%d metal=%d visor=%d hideJaw=%d sound=%s -> %s%s%s", p.cls.c_str(), int(p.slot), int(p.metal),
                    int(p.visor), int(p.hideJaw), p.sound.empty() ? "-" : p.sound.c_str(), clone::MatName(clone::PieceMaterial(p)),
                    h != clone::Helm::None ? " helm=" : "", h != clone::Helm::None ? clone::HelmName(h) : "");
        }
        out.push_back(std::move(p));
    }
    return true;
}


// ---------------------------------------------------------------- crossbows (experimental; the owner's crossbow test)
// The game's crossbow is a Blueprint ranged weapon (BP_Weapon_Ranged_Weapon_CrossbowLight_C) that fires BP_Weapon_Ranged_Projectle_Bolt1_C
// ("Projectle" is the game's spelling) from a bolt quiver the fighter wears ("Attached Bolt Quiver"). Names are from
// tools/reflection_index.json; the class objects exist only while a loaded asset references them.
namespace {


// The class by its exact name, else the Blueprint class whose name matches ignoring case and underscores (the game's real
// spelling may differ from the index's normalized one). Null: not loaded.
}  // namespace



// ---------------------------------------------------------------- capture the flag (the owner's CTF test)
namespace {
// What a flag may be, in the order tried: long tools first (a long haft reads as a flag pole), then the lantern. The game has no
// banner weapon, and a polearm haft without its head is not creatable without module setup. Names go through FindClassLoose.

}  // namespace











namespace {
struct LinearColor { float r, g, b, a; };

// One passport colour field takes the kit colour with its own alpha kept: FabricColor3's smuggles the steel type
// (Willie_BP reads floor(A*20)-1 out of it), and no colour's alpha is ours to change. An alpha that is not a finite
// number carries nothing, so 1 goes in there.
void PutColorKeepAlpha(uint8_t* field, const LinearColor& want) {
    LinearColor old, put = want;
    std::memcpy(&old, field, sizeof old);
    put.a = std::isfinite(old.a) ? old.a : 1.f;
    std::memcpy(field, &put, sizeof put);
}

// An armour piece's colour lives in its passport (the three fabric colours, and the leather colour on cloth); the
// game's own Setup Armor Material then pushes them into the layer-associated 'Color Tint' parameters of a material,
// which a by-name SetVectorParameterValue never reaches. So the passport is always rewritten (after the game reset a
// piece to its own colours a re-push costs the same as the first) and the setup is always run, once per material of
// the mesh, a plain material made dynamic first (what the piece's own construction script does). True when the setup
// ran; `pushed` (pieces) and `madeDynamic` (materials) feed the tester's log line.
bool RetintPassport(UObject* armor, FProperty* const (&colors)[3], FProperty* leather, const LinearColor& want, int& pushed, int& madeDynamic) {
    uint8_t* passport = Field<uint8_t>(armor, "Armor Passport");
    UObject** meshPtr = Field<UObject*>(armor, "Armor Mesh Skeletal");
    if (!passport || !meshPtr || !*meshPtr) return false;
    for (FProperty* c : colors) if (c) PutColorKeepAlpha(passport + PropertyOffset(c), want);
    if (leather) PutColorKeepAlpha(passport + PropertyOffset(leather), want);
    Call n(*meshPtr, "GetNumMaterials"); n.invoke();
    int32_t count = n.get<int32_t>("ReturnValue");
    bool ran = false;
    for (int32_t m = 0; m < count && m < 32; ++m) {
        Call gm(*meshPtr, "GetMaterial"); gm.set<int32_t>("ElementIndex", m).invoke();
        UObject* mat = gm.get<UObject*>("ReturnValue");
        if (!ClassNamed(mat, "MaterialInstanceDynamic")) {
            Call make(*meshPtr, "CreateDynamicMaterialInstance");      // SourceMaterial null: the slot's current material
            make.set<int32_t>("ElementIndex", m);
            mat = make.invoke() ? make.get<UObject*>("ReturnValue") : nullptr;
            if (mat) ++madeDynamic;
        }
        if (!mat) continue;
        Call setup(armor, "Setup Armor Material");
        setup.set<UObject*>("AddedArmorMesh", *meshPtr).setFrom("Passport", passport).set<UObject*>("SetupArmorDynamicMaterial", mat);
        if (setup.invoke()) ran = true;
    }
    if (ran) ++pushed;
    return ran;
}
bool IsArmorPiece(UObject* o) { return o && (ClassNamed(o, kArmorClass) || FindProperty(ClassOf(o), "Armor Passport")); }
}  // namespace


// ---- Team kit (match/hsm_team_kit.h). The vector parameters of a material instance and of the instances it is made from,
// read from the reflected VectorParameterValues array (the overrides each level of the chain holds); the base material's
// own defaults are not listed there, so a parameter no instance overrides is not seen. Each distinct name is logged once
// per session with the slot kind it was seen on: the output of the owner's in-game spike.
namespace {
struct FArrayHeader { uint8_t* data = nullptr; int32_t num = 0, max = 0; };
struct VectorParamLayout {
    bool ok = false;
    int32_t nameOffset = 0, stride = 0;   // the parameter name's offset in an element (ParameterInfo.Name), the element size
};
const VectorParamLayout& ParamLayout() {
    static const VectorParamLayout l = [] {
        VectorParamLayout v;
        UObject* vpv = FindStruct("VectorParameterValue");
        UObject* info = FindStruct("MaterialParameterInfo");
        FProperty* pi = vpv ? StructMember(vpv, "ParameterInfo") : nullptr;
        FProperty* pv = vpv ? StructMember(vpv, "ParameterValue") : nullptr;
        FProperty* guid = vpv ? StructMember(vpv, "ExpressionGUID") : nullptr;
        FProperty* nm = info ? StructMember(info, "Name") : nullptr;
        if (!pi || !pv || !guid || !nm) return v;
        v.nameOffset = PropertyOffset(pi) + PropertyOffset(nm);
        int32_t end = 0;
        for (FProperty* p : {pi, pv, guid}) end = std::max(end, PropertyOffset(p) + PropertySize(p));
        v.stride = (end + 3) & ~3;
        v.ok = v.stride >= 32 && v.stride <= 128;
        return v;
    }();
    return l;
}

// Collects the distinct vector parameter names up the instance chain of `mat` (at most 6 levels).
void VectorParamNames(UObject* mat, std::vector<FName>& out) {
    const VectorParamLayout& L = ParamLayout();
    if (!L.ok) return;
    for (int depth = 0; mat && depth < 6; ++depth) {
        const FArrayHeader* h = Field<FArrayHeader>(mat, "VectorParameterValues");
        if (!h) break;   // a plain Material: its parameters are not reflected
        if (h->data && h->num > 0 && h->num <= 256)
            for (int32_t i = 0; i < h->num; ++i) {
                FName n{};
                std::memcpy(&n, h->data + size_t(i) * size_t(L.stride) + size_t(L.nameOffset), sizeof n);
                if (n.index <= 0 || NameToString(n).empty()) continue;
                bool known = false;
                for (const FName& o : out) if (o.index == n.index && o.number == n.number) { known = true; break; }
                if (!known && out.size() < 64) out.push_back(n);
            }
        UObject** parent = Field<UObject*>(mat, "Parent");
        mat = parent ? *parent : nullptr;
    }
}
}  // namespace

void Adapter::NoteKitParam(KitSlot slot, const std::string& name, bool tintable) {
    std::set<std::string>& seen = kitParamsSeen_[size_t(slot)];
    if (seen.size() >= 64 || !seen.insert(name).second) return;
    HSM_LOG("tint: %s material parameter \"%s\" (%s)", KitSlotName(slot), name.c_str(), tintable ? "colour, set" : "left alone");
}

// Sets the colour on every tintable vector parameter of every material of one mesh component. The dynamic material
// instance is made once: GetMaterial hands the component's own back on later calls. Returns how many were set.
int Adapter::TintMesh(UObject* mesh, KitSlot slot, TeamKit kit, int team) {
    if (!mesh) return 0;
    const Rgba plain = KitColor(kit, slot, team), trim = KitColor(kit, slot, team, true);
    if (plain.a == 0.f) return 0;
    Call n(mesh, "GetNumMaterials");
    if (!n.invoke()) return 0;
    const int32_t count = n.get<int32_t>("ReturnValue");
    int set = 0;
    for (int32_t m = 0; m < count && m < 16; ++m) {
        Call gm(mesh, "GetMaterial"); gm.set<int32_t>("ElementIndex", m);
        if (!gm.invoke()) continue;
        UObject* mat = gm.get<UObject*>("ReturnValue");
        if (!mat) continue;
        if (!ClassNamed(mat, "MaterialInstanceDynamic")) {
            Call make(mesh, "CreateDynamicMaterialInstance");      // SourceMaterial null: the slot's current material
            make.set<int32_t>("ElementIndex", m);
            mat = make.invoke() ? make.get<UObject*>("ReturnValue") : nullptr;
            if (!mat) continue;
        }
        std::vector<FName> names;
        VectorParamNames(mat, names);
        for (const FName& pn : names) {
            const std::string name = NameToString(pn);
            const bool ok = IsTintableParam(name);
            NoteKitParam(slot, name, ok);
            if (!ok) continue;
            const Rgba& c = IsTrimParam(name) && slot == KitSlot::Shield ? trim : plain;
            const LinearColor want{c.r, c.g, c.b, 1.f};
            Call put(mat, "SetVectorParameterValue");
            put.setName("ParameterName", pn).set("Value", want);
            if (put.invoke()) ++set;
        }
    }
    return set;
}


namespace {
// The Willie fields the zombie traits touch (match/hsm_modes.h), resolved once per class.
struct InfectedFields {
    FProperty* zombie = nullptr;
    std::vector<int32_t> painDoubles;
    std::vector<FProperty*> painBools;
    FProperty* consciousness = nullptr;
    std::string consciousnessName;
};
}  // namespace


KitTally Adapter::TintKit(UObject* willie, int team, TeamKit kit) {
    KitTally t;
    if (!willie || kit == TeamKit::Off || KitColorsFor(team).base.a == 0.f) return t;
    std::vector<UObject*> actors;
    Call att(willie, "GetAttachedActors");
    att.set<bool>("bResetArray", true).set<bool>("bRecursivelyIncludeAttachedActors", true);
    if (att.invoke()) {
        const FObjArray* arr = static_cast<const FObjArray*>(att.paramPtr("OutActors"));
        if (arr && arr->data && arr->num > 0 && arr->num <= 256) actors.assign(arr->data, arr->data + arr->num);
    }
    for (const char* hand : {"Weapon R", "Weapon L"}) {     // held weapons are attached too, but reading the field costs nothing
        UObject** held = Field<UObject*>(willie, hand);
        if (held && *held && std::find(actors.begin(), actors.end(), *held) == actors.end()) actors.push_back(*held);
    }
    UObject* st = FindObject(kArmorStruct, "UserDefinedStruct");
    FProperty* colors[3] = {st ? FindPropertyPrefix(st, "FabricColor1_") : nullptr, st ? FindPropertyPrefix(st, "FabricColor2_") : nullptr,
                            st ? FindPropertyPrefix(st, "FabricColor3_") : nullptr};
    FProperty* leather = st ? FindPropertyPrefix(st, "LeatherColor_") : nullptr;
    if (!meshClass_) meshClass_ = FindClass("MeshComponent");
    int pushedPieces = 0, madeDynamic = 0;
    for (UObject* a : actors) {
        if (!a || IsGarbage(a)) continue;
        const std::string cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(a)));
        if (IsArmorPiece(a)) {
            const KitSlot slot = SlotForArmorClass(cls);
            const Rgba c = KitColor(kit, slot, team);
            if (c.a == 0.f) continue;
            // The passport path only: TintMesh's by-name writes never reach the layer-associated 'Color Tint' parameters
            // the game's own setup puts the passport into, and its blank dynamic instances would orphan the game's.
            if (st && RetintPassport(a, colors, slot == KitSlot::Cloth ? leather : nullptr, LinearColor{c.r, c.g, c.b, 1.f}, pushedPieces, madeDynamic))
                (slot == KitSlot::Plate ? t.plate : t.cloth) += 3;   // the passport's three fabric colours
        } else if (IsWeapon(a) && !IsBodyWeapon(a) && meshClass_) {
            if (IsProjectileClass(cls)) { ++t.skippedBlade; continue; }   // a crossbow's loaded bolt: never dressed
            bool flag = false;
            const bool shield = IsShieldClass(cls) || (GetBool(a, "Shield", flag) && flag);
            Call comps(a, "K2_GetComponentsByClass");
            comps.set<UClass*>("ComponentClass", meshClass_);
            if (!comps.invoke()) continue;
            void* value = comps.paramPtr("ReturnValue");
            const FObjArray* arr = static_cast<const FObjArray*>(value);
            std::vector<UObject*> parts;
            if (arr && arr->data && arr->num > 0 && arr->num <= 64) parts.assign(arr->data, arr->data + arr->num);
            if (FProperty* prop = FindProperty(comps.function(), "ReturnValue"); prop && value) ClearPropertyValue(prop, value);
            for (UObject* part : parts) {
                const KitSlot slot = SlotForWeaponPart(ObjectName(part), shield);
                if (!KitTints(kit, slot)) { if (slot == KitSlot::Blade) ++t.skippedBlade; continue; }
                (slot == KitSlot::Shield ? t.shield : t.grip) += TintMesh(part, slot, kit, team);
            }
        }
    }
    if (pushedPieces > 0 && kitPushSeen_.insert(team).second)   // once per team, like NoteKitParam's names: the tester's evidence
        HSM_LOG("adapter: kit %d: armour passport re-pushed on %d piece(s), %d material(s) made dynamic", team, pushedPieces, madeDynamic);
    return t;
}



UObject* Adapter::SpawnBot(int rank, const FVector& at, double yawDeg, int teamInt, double budget) {
    UClass* gen = FindClass("BP_Generator_Characters_Random_C");
    UClass* willie = FindClass(kWillieClass);
    if (!gen || !willie) { HSM_LOG("adapter: bot generator not loaded"); return nullptr; }
    FTransform t; t.translation = at;
    Call begin(statics_, "BeginDeferredActorSpawnFromClass");
    begin.set<UObject*>("WorldContextObject", world_).set<UClass*>("ActorClass", gen).set("SpawnTransform", t)
         .set<uint8_t>("CollisionHandlingOverride", 1).set<UObject*>("Owner", nullptr).set<uint8_t>("TransformScaleMethod", 1);
    UObject* g = begin.invoke() ? begin.get<UObject*>("ReturnValue") : nullptr;
    if (!g) return nullptr;
    budget = std::isfinite(budget) ? std::clamp(budget, 0.0, 1e5) : 0.0;
    if (double* b = Field<double>(g, "Equipment Budget")) *b = budget;
    Call fin(statics_, "FinishSpawningActor");
    fin.set<UObject*>("Actor", g).set("SpawnTransform", t).set<uint8_t>("TransformScaleMethod", 1);
    g = fin.invoke() ? fin.get<UObject*>("ReturnValue") : nullptr;
    if (!g) return nullptr;
    if (double* b = Field<double>(g, "Equipment Budget")) *b = budget;   // again: its BeginPlay may have set its own
    Call make(g, "Generate Character");
    make.set<UClass*>("Actor Class", willie).set<uint8_t>("Nationality", 0).set<uint8_t>("Tier", uint8_t(std::clamp(rank, 0, 7)))
        .set<bool>("Is Mercenary", false).set<bool>("Ignore Budget", false);
    // Faction is new in build 26568321: 1 is the plain arena fighter, whose gear follows Tier. Left at 0 the tier is pinned
    // to 0 in the Abyss's game mode.
    if (make.valid() && FindProperty(make.function(), "Faction")) make.set<uint8_t>("Faction", 1);
    UObject* bot = nullptr;
    if (make.invoke()) {
        SpawnOptions o; o.at = at; o.yawDeg = yawDeg; o.teamInt = teamInt; o.brain = true; o.stockBrain = true; o.bot = true;
        o.passport = make.paramPtr("Character Passport");
        bot = o.passport ? SpawnFighter(o) : nullptr;
    }
    DestroyActor(g);
    return bot;
}


namespace {
constexpr const char* kWeaponGeneratorClass = "BP_Generator_Weapons_Random_C";
constexpr const char* kWeaponGeneratorPath = "/Game/Blueprints/Generators/BP_Generator_Weapons_Random.BP_Generator_Weapons_Random_C";
// Enum_WeaponType: 0 one-handed, 1 two-handed. Swords 2H, maces 2H, hafted 2H and polearms are two-handed.
bool TwoHanded(uint8_t type) { return type == 2 || type == 4 || type == 6 || type == 7; }
}  // namespace

bool Adapter::WithWeaponPassport(UObject* where, uint8_t type, int tier, const std::function<void(const void* passport)>& use) {
    if (!where || type < 1 || type > 7) return false;
    UClass* gen = FindClass(kWeaponGeneratorClass);
    if (!gen) gen = LoadClassBlocking(kWeaponGeneratorPath);
    if (!gen) { HSM_LOG("adapter: no weapon made: %s is not loaded", kWeaponGeneratorClass); return false; }
    UObject* g = SpawnActorAt(gen, ActorLocation(where), FRotator{});
    if (!g) { HSM_LOG("adapter: no weapon made: the generator did not spawn"); return false; }
    Call make(g, "Generate Weapon");
    make.set<uint8_t>("Weapon Type Enum", TwoHanded(type) ? 1 : 0).set<uint8_t>("Tier", uint8_t(std::clamp(tier, 0, 7)))
        .set<bool>("Spawn Specific Weapon", false).set<UClass*>("Specific Class", nullptr).set<uint8_t>("Weapon Type Specific", type);
    const bool made = make.valid() && make.invoke();
    const void* passport = made ? make.paramPtr("Weapon Passport") : nullptr;
    if (passport) use(passport);
    else HSM_LOG("adapter: no weapon made: Generate Weapon %s", made ? "gave no passport" : "could not be called");
    DestroyActor(g);
    return passport != nullptr;
}

bool Adapter::GiveWeapon(UObject* willie, uint8_t type, int tier, std::string* cls) {
    if (cls) cls->clear();
    if (!willie || type < 1 || type > 7) return false;
    bool given = false;
    WithWeaponPassport(willie, type, tier, [&](const void* passport) {
        // The left hand lets go of a real weapon (a shield, a dagger): the drill is about the one weapon.
        UObject** left = Field<UObject*>(willie, "Weapon L");
        uint8_t* lgrip = Field<uint8_t>(willie, "L_GripType_Current");
        if (left && *left && !IsBodyWeapon(*left) && lgrip && *lgrip != 0) {
            Call l(willie, "Set Up Left Hand Weapon");
            l.set<bool>("Dropped with No Damage", true).set<bool>("Destroy Previous", true);
            l.invoke();
        }
        UObject** right = Field<UObject*>(willie, "Weapon R");
        UObject* before = right ? *right : nullptr;
        Call take(willie, "Set Up Right Hand Weapon");
        // With no Weapon R the game spawns the passport's class (or Weapon Class when the passport names none) in the hand.
        take.set<UClass*>("Weapon Class", FindClass("ModularWeaponBP_C")).set<UObject*>("Weapon R", nullptr)
            .set<bool>("Dropped With no Damage", true).set<bool>("Destroy Previous", true).setFrom("Str Weapon Passport", passport);
        given = take.invoke() && right && *right && *right != before;
        if (given && cls) *cls = ObjectName(reinterpret_cast<UObject*>(ClassOf(*right)));
        if (!given) HSM_LOG("drill: weapon not given: Set Up Right Hand Weapon left the hand %s", right && *right ? "as it was" : "empty");
    });
    if (given) {
        uint8_t t[2];
        ReadForgedTypes(willie, t);
        HSM_LOG("drill: weapon given: type %d tier %d as %s (reads as type %d)", int(type), tier,
                ObjectName(reinterpret_cast<UObject*>(ClassOf(*Field<UObject*>(willie, "Weapon R")))).c_str(), int(t[0]));
    }
    return given;
}

bool Adapter::HandsEmpty(UObject* willie) {
    for (const char* f : {"Weapon R", "Weapon L"})
        if (UObject** held = Field<UObject*>(willie, f); held && *held) return false;
    return true;
}

uint8_t Adapter::HeldWeaponType(UObject* willie) {
    if (!willie) return 0;
    uint8_t t[2];
    ReadForgedTypes(willie, t);
    if (t[0] && t[1]) return TwoHanded(t[0]) || !TwoHanded(t[1]) ? t[0] : t[1];
    return t[0] ? t[0] : t[1];
}

namespace {
bool AnyOnScreen(const char* cls) {
    for (UObject* w : FindInstances(cls)) if (InViewportNow(w)) return true;
    return false;
}
constexpr const char* kNextFightClick = "BndEvt__UI_NextFIght_Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature";
}  // namespace

// Match Won is the level's game mode's (BP_HalfSwordGameMode); the screens are the game's own widgets (Willie_BP's Talk:
// UI_WIN or UI_GiveUp; then UI_Lose and UI_NextFIght). The button's label is worked out as UI_NextFIght's GetText_0 does.
std::vector<std::pair<std::string, std::string>> Adapter::GameKeys() {
    std::vector<std::pair<std::string, std::string>> out;
    UObject* cls = FindObject("InputSettings", "Class");
    UObject* cdo = cls ? DefaultObject(reinterpret_cast<UClass*>(cls)) : nullptr;   // GetInputSettings() is the CDO
    FProperty* keyName = StructMember(FindStruct("Key"), "KeyName");
    if (!cdo || !keyName) return out;
    struct Mapping { const char* array; const char* st; const char* name; };
    for (const Mapping& m : {Mapping{"ActionMappings", "InputActionKeyMapping", "ActionName"}, Mapping{"AxisMappings", "InputAxisKeyMapping", "AxisName"}}) {
        UObject* st = FindStruct(m.st);
        FProperty* name = StructMember(st, m.name);
        FProperty* key = StructMember(st, "Key");
        struct Array { const uint8_t* data; int32_t num, max; };
        const auto* arr = static_cast<const Array*>(FieldPtr(cdo, m.array));
        if (!name || !key || !arr) continue;
        const int32_t stride = (ParamsSize(reinterpret_cast<const UFunction*>(st)) + 7) & ~7;   // the struct's size, 8-aligned
        const int32_t keyAt = PropertyOffset(key) + PropertyOffset(keyName);
        if (stride <= 0 || stride > 256 || keyAt + int32_t(sizeof(FName)) > stride || arr->num < 0 || arr->num > 2048 || (arr->num && !arr->data)) continue;
        for (int32_t i = 0; i < arr->num; ++i) {
            const uint8_t* e = arr->data + size_t(i) * size_t(stride);
            FName a{}, k{};
            std::memcpy(&a, e + PropertyOffset(name), sizeof a);
            std::memcpy(&k, e + keyAt, sizeof k);
            out.emplace_back(NameToString(a), NameToString(k));
        }
    }
    return out;
}

void Adapter::ReadRound(UObject* gameMode, UObject* me, bool screens, hsm::clone::RoundSeen& out) {
    out = {};
    bool w = false;
    out.won = gameMode && GetBool(gameMode, "Match Won", w) && w;   // the live level's only: an old level's may linger
    if (me) {
        bool b = false;
        out.youDead = GetBool(me, "DED", b) && b;
        const bool fallen = GetBool(me, "Fallen", b) && b;
        const double* c = Field<double>(me, "Consciousness");
        out.youStanding = !out.youDead && !fallen && !(c && *c <= 0.0);
    }
    if (!screens) return;
    out.winScreen = AnyOnScreen("UI_WIN_C");
    out.giveUpScreen = AnyOnScreen("UI_GiveUp_C");
    out.loseScreen = AnyOnScreen("UI_Lose_C");
    out.nextMenu = AnyOnScreen("UI_NextFIght_C");
    if (out.nextMenu) {
        UObject* gi = GameInstance();
        const int32_t* won = gi ? Field<int32_t>(gi, "Rounds Won") : nullptr;
        const int32_t* need = gi ? Field<int32_t>(gi, "Rounds to WIn") : nullptr;
        out.nextIsNext = won && need && hsm::clone::NextFightSaysNext(FreeModeActive(), CareerGameMode(), *won, *need);
    }
}

bool Adapter::ClickNextFight(std::string& how) {
    for (UObject* w : FindInstances("UI_NextFIght_C")) {
        if (!InViewportNow(w)) continue;
        UFunction* fn = FindFunction(ClassOf(w), kNextFightClick);
        if (!fn) { how = "UI_NextFIght has no Next Fight click event on this build"; return false; }
        if (!Call(w, fn).invoke()) { how = "the Next Fight click event did not run"; return false; }
        how = "UI_NextFIght's Next Fight";
        return true;
    }
    how = "no next-fight menu on screen";
    return false;
}

}  // namespace hsm::game
