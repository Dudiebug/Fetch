#include "pilot.h"
#include "clone/hsm_fetch_menu.h"
#include "clone_style.h"
#include "gameplay/camera.h"
#include "log.h"
#include "ue/hook.h"
#include <windows.h>
#include <cmath>
#include <vector>

namespace fetch {
using namespace hsm;
using namespace hsm::ue;
using game::Adapter;
namespace clone = hsm::clone;
namespace freecam = hsm::freecam;

namespace {
// What the swallow hooks read (they run on the game thread, inside ProcessEvent).
bool g_on = false;
UObject* g_body = nullptr;
constexpr uint64_t kViewEveryMs = 500;   // the view is set on the camera again this often (the game may take it back)
constexpr uint64_t kFoeEveryMs = 500;

// Your fighter's keys, all let go: what you held as it was handed over must not stay held under the brain.
void LetGoAll(Adapter& a, UObject* me) {
    const game::ClonePress press;
    for (size_t i = 0; i < kActionCount; ++i) {
        const Action act = Action(i);
        if (act != Action::ToggleCameraLock && act != Action::MiddleMouse) a.FireAction(me, act, false);
    }
}
}  // namespace

bool RecordingThere(const std::string& name) {
    if (name.empty()) return false;
    const std::wstring base = game::RecordingBase(name);
    for (const wchar_t* ext : {L".hsmclone", L".hsmpack", L".hsmmodel"}) {
        const DWORD at = GetFileAttributesW((base + ext).c_str());
        if (at != INVALID_FILE_ATTRIBUTES && !(at & FILE_ATTRIBUTE_DIRECTORY)) return true;
    }
    return false;
}

Pilot::Pilot() = default;
Pilot::~Pilot() { if (loader_.joinable()) loader_.detach(); }

std::string Pilot::Describe() const {
    if (!on_) return "off";
    if (loading_) return "reading " + name_ + "...";
    return name_ + " plays you, " + clone::PilotViewName(views_.now()) + (views_.onClone() ? " on the clone" : "");
}

void Pilot::Hook(Adapter& a, UObject* me) {
    if (hooked_ || !a.BindInputs(me)) return;
    hooked_ = true;
    // Each of your fighter's input functions: dropped while it is on, on your own fighter, unless the brain presses it. Esc and
    // the game's pause are not among them, so they always work. Talk stays yours: holding G declares the win or gives up.
    size_t kept = 0;
    for (const auto& kv : a.Bindings()) {
        const bool talk = !kv.second.isAxis && kv.second.index == size_t(Action::Talk);
        kept += talk;
        if (talk)
            HookFunction(kv.first, [](UObject* obj, UFunction*, void*) { return clone::PilotSwallow(g_on, obj && obj == g_body, game::ClonePressing(), true); });
        else
            HookFunction(kv.first, [](UObject* obj, UFunction*, void*) { return clone::PilotSwallow(g_on, obj && obj == g_body, game::ClonePressing()); });
    }
    HSM_LOG("pilot: your fighter's %zu input functions are held while Fetch fights for you; %zu (Talk, hold G) stay yours",
            a.Bindings().size() - kept, kept);
}

bool Pilot::Start(Adapter& a, const Config& cfg, const std::string& own, const clone::PilotAsk& ask, clone::PilotWhy& why, bool lab) {
    (void)a;
    why = clone::PilotMayStart(ask);
    if (why != clone::PilotWhy::Ok) return false;
    if (on_) return true;
    if (loading_) return false;
    name_ = cfg.pilotClone.empty() ? own : cfg.pilotClone;
    Config c = cfg;
    c.clone = name_;
    if (!lab) c.blindAb.clear();
    else c.seat = true;
    lab_ = lab;
    c.lookLog = false;
    c.brain = clone::BrainSetting::Auto;
    on_ = true; readySaid_ = false;
    loading_ = true;
    loadDone_.store(false, std::memory_order_relaxed);
    loader_ = std::thread([this, c] {
        auto p = std::make_unique<ClonePlayer>(ClonePlayer::Role::Pilot);
        p->Load(c);
        loaded_ = std::move(p);
        loadDone_.store(true, std::memory_order_release);
    });
    views_.Start(cfg.pilotView);
    SetRounds(cfg.pilotRounds);
    steps_.Reset();
    roundsDt_ = 0; menuSaid_ = false; wonSeen_ = runOver_ = false; roundMe_ = nullptr;
    camKeys_.clear();
    for (const auto& [vk, what] : {std::pair<int, const char*>{cfg.viewKey, "first person or orbit"}, {cfg.targetKey, "its foe or you"},
                                   {cfg.freeKey, "free flight"}})
        if (vk) camKeys_ += (camKeys_.empty() ? "" : ", ") + clone::MenuKeyName(vk) + " " + what;
    cam_.Reset();
    snap_ = true; viewAt_ = 0;
    kitOn_ = cfg.pilotKit; kitSaid_ = false;
    kit_.Retry();
    if (!lab) { kitReady_.clear(); kitReadyFor_.clear(); }   // a gauntlet's rounds keep the stand-ins; a new run makes its own
    HSM_LOG("pilot: on: reading %s to play your fighter (%s gives it back)", name_.c_str(),
            cfg.pilotKey ? clone::MenuKeyName(cfg.pilotKey).c_str() : "the menu's Fight for me");
    return true;
}

void Pilot::Stop(Adapter& a, const char* how, bool kitStays) {
    if (!on_) return;
    if (!kitStays) KitStep(a, a.PlayerWillie(0), false);
    if (player_) player_->Release(a, how);
    on_ = false; g_on = false;
    camShown_ = false;
    camera::EndFollowCamera(a);
    camera::ResetViewToPawn(a);
    if (UObject* mine = a.PlayerWillie(0)) { a.KeepAudioListener(mine); LetGoAll(a, mine); }
    foe_ = nullptr; foeIndex_ = -1;
    HSM_LOG("pilot: off (%s): your fighter is yours again", how);
}

// Its foe: the clone while it is in and standing, else the nearest other fighter standing.
UObject* Pilot::Foe(Adapter& a, UObject* me, UObject* clone) {
    if (clone && !a.IsDead(clone)) return clone;
    const uint64_t now = GetTickCount64();
    if (foe_ && (!a.StillValid(foe_, foeIndex_) || a.IsDead(foe_))) foe_ = nullptr;
    if (now < foeAt_ && foe_) return foe_;
    const float ms = pickedAt_ ? float(now - pickedAt_) : 0.f;
    foeAt_ = now + kFoeEveryMs; pickedAt_ = now;
    const FVector at = a.ActorLocation(me);
    // The nearest standing (a fallen one only when none stands), and the one it fights kept unless another is clearly nearer
    // for a second (clone::StickyFoe).
    std::vector<UObject*> who;
    std::vector<clone::HireFoe> facts;
    bool anyUp = false;
    for (UObject* w : a.AllWillies()) {
        if (w == me || a.IsDead(w)) continue;
        const FVector p = a.ActorLocation(w);
        const double d = std::sqrt((p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z));
        VitalsMsg v{};
        const bool up = !(a.ReadVitals(w, 0, v) && clone::VitalsDown(v));
        anyUp = anyUp || up;
        who.push_back(w); facts.push_back({0, up, float(d / 100.0), uint32_t(ObjectIndex(w))});
    }
    if (!anyUp) for (auto& f : facts) f.standing = true;
    const int i = sticky_.Pick(1, facts, foe_ ? uint32_t(foeIndex_) : 0u, ms);
    UObject* best = i >= 0 ? who[size_t(i)] : nullptr;
    if (best && best != foe_) HSM_LOG("pilot: its foe is %s", ObjectName(best).c_str());
    foe_ = best; foeIndex_ = best ? ObjectIndex(best) : -1;
    return foe_;
}

void Pilot::EndCamera(Adapter& a, UObject* me) {
    if (!camShown_) return;
    camShown_ = false;
    camera::ResetViewToPawn(a);
    if (me) a.KeepAudioListener(me);
}

void Pilot::Camera(Adapter& a, UObject* me, UObject* foe, const PilotKeys& k, float dt) {
    // Where the free camera may fly: round both fighters.
    std::vector<freecam::Vec3> pts;
    for (UObject* w : {me, foe}) if (w) { const FVector p = a.ActorLocation(w); pts.push_back({p.x, p.y, p.z}); }
    const freecam::Bounds bounds = freecam::MakeBounds(pts.data(), pts.size());
    if (k.v) {
        views_.V();
        HSM_LOG("pilot: view %s", clone::PilotViewName(views_.now()));
    }
    if (k.c) { views_.C(); snap_ = true; HSM_LOG("pilot: the camera is on %s", views_.onClone() ? "its foe" : "your fighter"); }
    if (k.f) {
        if (cam_.free()) { cam_.Toggle({}, bounds); views_.F(true); }
        else {
            freecam::Pose p;
            if (!camShown_ || !camera::CameraPose(p)) {
                FVector head{};
                if (!a.BoneLocation(me, "head", head)) head = a.ActorLocation(me);
                float yaw = 0, pitch = 0;
                a.ControlRotation(0, yaw, pitch);
                p.pos = {head.x, head.y, head.z}; p.yaw = yaw; p.pitch = pitch;
            }
            if (cam_.Toggle(p, bounds)) views_.F(true);
            else HSM_LOG("pilot: no free flight here (nowhere to fly in)");
        }
        HSM_LOG("pilot: view %s", clone::PilotViewName(views_.now()));
    }
    if (views_.now() != clone::PilotView::Free && cam_.free()) cam_.Toggle({}, bounds);   // V out of free flight
    if (!views_.camera()) { EndCamera(a, me); return; }
    camera::MouseDelta m;
    camera::ReadMouse(a, m);
    cam_.Mouse(m.dx, m.dy);
    cam_.Wheel(m.wheel);
    UObject* target = views_.onClone() && foe ? foe : me;
    cam_.OrientOnce(a.ActorYaw(target));
    UObject* c = nullptr;
    if (cam_.free()) {
        cam_.Fly(k.fly, k.fast, dt, bounds);
        c = camera::FreeCamera(a, cam_.pose());
    } else {
        c = camera::FollowCamera(a, target, target == me ? foe : me, snap_, dt, cam_.orbit());
    }
    if (!c) return;
    const uint64_t now = GetTickCount64();
    if (!camShown_ || snap_ || now >= viewAt_) { camera::SetViewTarget(a, c, camShown_ ? 0.f : 0.25f); viewAt_ = now + kViewEveryMs; }
    camShown_ = true;
    snap_ = false;
}

void Pilot::Tick(Adapter& a, UObject* gameMode, UObject* me, UObject* clone, bool offline, bool fightLevel, const PilotKeys& keys, float dt) {
    // pilot_kit: a second after a dress or give-back, what the fighter wears, for the tester (the game hands weapons out 0.4 s on).
    if (kitCheckIn_ >= 0.f && (kitCheckIn_ -= dt) < 0.f) {
        if (me && me == kitCheckBody_) {
            const Adapter::Worn w = a.WornNow(me);
            HSM_LOG("pilot: kit: check: %s: %d armour piece(s) worn (the passport lists %d), right hand %s, left hand %s",
                    kitCheckMine_ ? "your own kit" : kitWho_.c_str(), w.armour, kitCheckArmour_, w.right ? "holds" : "empty", w.left ? "holds" : "empty");
        }
        kitCheckBody_ = nullptr;
    }
    if (loading_ && loadDone_.load(std::memory_order_acquire)) {
        loader_.join();
        loading_ = false;
        if (lab_ && player_ && loaded_->ready()) loaded_->Continue(*player_);   // the gauntlet's lives go on across its rounds
        player_ = std::move(loaded_);
        player_->SetMind(mind_);
        if (on_ && !player_->ready()) {
            HSM_LOG("pilot: %s could not be read (Fetch.log says why); your fighter stays yours", name_.c_str());
            on_ = false;
        }
    }
    if (!on_) { g_on = false; return; }
    if (clone::PilotMustStop(on_, offline, fightLevel)) { Stop(a, offline ? "the level ended" : "a Steam lobby"); return; }
    if (loading_ || !player_ || !me) { g_on = false; return; }
    KitStep(a, me, true);
    Hook(a, me);
    if (!readySaid_) {
        readySaid_ = true;
        LetGoAll(a, me);
        HSM_LOG("pilot: %s plays your fighter now; %s%sthe wheel zooms", name_.c_str(), camKeys_.c_str(), camKeys_.empty() ? "" : ", ");
    }
    g_body = me;
    g_on = true;
    UObject* foe = Foe(a, me, clone);
    player_->TickBody(a, me, foe, dt, watch_);
    if (!player_->watching()) watch_.Pause();
    Camera(a, me, foe, keys, dt);
    if (!roundOver()) roundMe_ = me;
    else if (roundMe_ && me != roundMe_ && !a.IsDead(me)) {
        // Same-level next round (Free Mode Clean Up and Spawn Actors): reset round-end state for the new fighter.
        steps_.Reset();
        roundsDt_ = 0; menuSaid_ = false; wonSeen_ = runOver_ = false; roundMe_ = me;
    }
    Rounds(a, gameMode, me, dt);
}

void Pilot::KitStep(Adapter& a, UObject* me, bool on) {
    clone::KitSeen s;
    // Still in another recording's kit (a new run on the same fighter): that one comes off first, and this one goes on next tick.
    const bool otherKit = kit_.dressed() && player_ && player_->ready() && player_->playName() != kitWho_;
    s.setting = kitOn_ && !otherKit;
    s.pilotOn = on && on_ && !loading_ && player_ && player_->ready();
    s.kitOk = player_ && !player_->kit().empty();
    s.body = me;
    s.bodyDead = me && a.IsDead(me);
    // Free Mode's own fights only: Progression writes its fighter back to the career after a fight, the Abyss into its run.
    const int mode = me ? a.PlayMode() : -1;
    s.freeMode = me && a.FreeModeActive() && mode == 1;
    if (s.pilotOn && s.setting && s.kitOk && me && !s.freeMode && !kitSaid_) {
        kitSaid_ = true;
        HSM_LOG("pilot: kit: not here: %s keeps your own kit", mode == 2 ? "the Abyss" : mode == 0 ? "Progression" : "this mode");
    }
    switch (kit_.Step(s)) {
        case clone::KitDo::Nothing: break;
        case clone::KitDo::Dress: {
            kitWho_ = player_->playName();
            std::vector<uint8_t> backup;
            // The first fighter gets the stand-ins; each round's next one the very same, from the kit as it went on.
            const bool cached = kitReadyFor_ == kitWho_ && !kitReady_.empty();
            std::vector<uint8_t> ready;
            const Adapter::DressResult r = cached ? a.DressFrom(me, kitReady_, &backup, false, 0, kitWho_)
                                                  : a.DressFrom(me, player_->kit(), &backup, true, player_->kitGroup(), kitWho_, &ready);
            if (!cached && r.changed) { kitReady_ = std::move(ready); kitReadyFor_ = kitWho_; }
            kit_.Dressed(me, r.changed);
            if (r.changed) { kitBackup_ = std::move(backup); kitCheckIn_ = 1.f; kitCheckBody_ = me; kitCheckArmour_ = r.armour; kitCheckMine_ = false; }
            if (r.ok)
                HSM_LOG("pilot: kit: you wear %s's kit (%d armour piece(s), %d weapon(s) in hand, %d sheathed%s%s); your height, build and "
                        "wounds stay yours", kitWho_.c_str(), r.armour, r.hands, r.sheaths, r.standIns ? ", stand-ins: " : "",
                        r.standIns ? std::to_string(r.standIns).c_str() : "");
            else HSM_LOG("pilot: kit: %s's kit could not go on (%s)%s", kitWho_.c_str(), r.why.c_str(), r.changed ? "; yours comes back when it stops" : "");
            break;
        }
        case clone::KitDo::Restore: {
            const Adapter::DressResult r = a.DressFrom(me, kitBackup_, nullptr, false, 0, "your");
            kit_.Restored();
            kitBackup_.clear();
            if (r.changed) { kitCheckIn_ = 1.f; kitCheckBody_ = me; kitCheckArmour_ = r.armour; kitCheckMine_ = true; }
            if (r.ok) HSM_LOG("pilot: kit: your own kit is back (off %s's)", kitWho_.c_str());
            else HSM_LOG("pilot: kit: your own kit could not be put back (%s); it comes back with your next fighter", r.why.c_str());
            break;
        }
        case clone::KitDo::Forget:
            kit_.Forgot();
            kitBackup_.clear();
            break;
    }
}

void Pilot::TalkKey(Adapter& a, UObject* me, bool down) {
    const game::ClonePress press;   // the brain's own press, as its moves are
    a.FireAction(me, Action::Talk, down);
}

// pilot_rounds=: the round is ended the game's own way, by holding G (hsm_pilot.h PilotRoundSteps). Looked at four times a second;
// the game's screens only once the round may be ending (won, you down or dead, or G held), not through the fight.
void Pilot::Rounds(Adapter& a, UObject* gameMode, UObject* me, float dt) {
    roundsDt_ += dt;
    if (roundsDt_ < 0.25f) return;
    const float step = roundsDt_;
    roundsDt_ = 0;
    if (rounds_ == clone::PilotRounds::Off && !steps_.holding()) return;
    clone::RoundSeen seen;
    a.ReadRound(gameMode, me, false, seen);
    if (steps_.holding() || seen.won || seen.youDead || !seen.youStanding) a.ReadRound(gameMode, me, true, seen);
    wonSeen_ = wonSeen_ || seen.won;
    runOver_ = seen.nextMenu && !seen.nextIsNext;   // as of this read (the gauntlet waits for it to hold: GauntletWatch)
    switch (steps_.Step(rounds_, seen, step)) {
        case clone::RoundDo::Press:
            TalkKey(a, me, true);
            if (steps_.gaveUp()) HSM_LOG("pilot: rounds: gave up for you (down %.0f s): holding G", double(clone::kRoundDownWait));
            else HSM_LOG("pilot: rounds: declared the win for you: holding G");
            break;
        case clone::RoundDo::Release:
            TalkKey(a, me, false);
            HSM_LOG("pilot: rounds: let go of G (%s)", seen.winScreen ? "the win screen is up" : seen.loseScreen ? "the lose screen is up"
                    : seen.nextMenu ? "the next-fight menu is up" : "no screen came: this game mode may not end a round with G");
            break;
        case clone::RoundDo::ClickNext: {
            std::string how;
            menuSaid_ = true;
            if (a.ClickNextFight(how)) HSM_LOG("pilot: rounds: clicked %s: on to the next round", how.c_str());
            else HSM_LOG("pilot: rounds: could not go on (%s): the menu stays for you", how.c_str());
            break;
        }
        case clone::RoundDo::Wait:
            if (seen.nextMenu && !menuSaid_ && rounds_ != clone::PilotRounds::Off) {
                menuSaid_ = true;
                if (rounds_ == clone::PilotRounds::Menu) HSM_LOG("pilot: rounds: the next-fight menu is up for you");
                else if (!seen.nextIsNext) HSM_LOG("pilot: rounds: the run is over (the menu offers the reward or the tavern): that stays yours");
            }
            break;
    }
}

}  // namespace fetch
