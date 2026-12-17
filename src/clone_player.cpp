#include "clone_player.h"
#include "clone/hsm_clone_cover.h"
#include "clone/hsm_clone_figures.h"
#include "clone/hsm_clone_gauntlet.h"
#include "clone/hsm_fetch_menu.h"
#include "clone/hsm_pilot.h"
#include "clone_style.h"
#include "log.h"
#include "paths.h"
#include "session/hsm_gvas.h"
#include "util/hsm_sanitize.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <type_traits>
#include <windows.h>

namespace fetch {
using namespace hsm;
using namespace hsm::ue;
using game::Adapter;

hsm::clone::PauseClock& GameClock() { static hsm::clone::PauseClock c; return c; }
uint64_t GameMs() { return GameClock().Game(GetTickCount64()); }

namespace {
uint32_t NowMs() { return uint32_t(GameMs()); }   // the clone's waits do not run while the menu has the game paused
}

void ClonePlayer::Load(const Config& cfg) {
    duel_ = cfg.duel;
    picker_ = clone::TargetPicker(cfg.target);
    targetLogged_ = false;
    cloneWeapon_ = cfg.cloneWeapon;
    cutBuild_ = cfg.cutBuild;
    crouchFix_ = cfg.crouchFix;   // a model's clone too
    balanceOn_ = cfg.balanceGuard;
    const std::wstring base = game::CloneFileBase(cfg.clone);
    if (base.empty()) { HSM_LOG("%s: nothing in Clones/ to fight", Tag()); return; }
    std::vector<uint8_t> bytes;
    bool haveModel = false, haveReplay = false;
    // Replay is the standard: the recording is read first, and a model only when brain=model asks for it or there is no
    // recording to play. Neither file is read when it will not be used (a recording is big).
    file_ = base + L".hsmclone";
    std::string seatStem;   // clone_seat=1: named after the recording it plays (the recorders are made once blind_ab is known)
    if (cfg.seat) {
        const size_t slash = base.find_last_of(L"\\/");
        for (wchar_t c : base.substr(slash == std::wstring::npos ? 0 : slash + 1)) seatStem += c < 128 ? char(c) : '_';
    }
    const auto readReplay = [&] {
        const long long size = game::FileBytes(file_);   // before the read: play written while it reads is read again next time
        if (game::ReadRecordingFile(file_, bytes)) fileBytes_ = size;
        else if (!game::ReadPackFile(base + L".hsmpack", bytes)) return;
        db_.SetScaleMouse(cfg.mouseScale);
        db_.SetCrouchFix(cfg.crouchFix);
        haveReplay = db_.Load(bytes.data(), bytes.size());
        if (haveReplay && db_.crouchFix().runs)
            HSM_LOG("%s: crouch_fix: %u Crouch Hold presses held %.0f s in all while the player stood are not played (held "
                    "upright, they crouch the clone; crouch_fix=0 plays them)", Tag(), db_.crouchFix().runs, db_.crouchFix().ms / 1000.0);
        if (!haveReplay) HSM_LOG("%s: the recording was refused: not a clone file of this version, or nothing played in it", Tag());
        else if (db_.MouseRelLow() != 1.f || db_.MouseRelHigh() != 1.f)
            HSM_LOG("%s: mouse_scale: its play was recorded at mouse sensitivities from %.2f to %.2f times the one most of it has; "
                    "its recent mouse is matched at that one (mouse_scale=0: as recorded)", Tag(), double(db_.MouseRelLow()), double(db_.MouseRelHigh()));
    };
    const bool askedModel = cfg.brain == clone::BrainSetting::Model;
    if (!askedModel) readReplay();
    if (askedModel || !haveReplay) {
        if (game::ReadCloneFile(base + L".hsmmodel", bytes, clone::kMaxModelFile)) {
            haveModel = model_.Load(bytes.data(), bytes.size());
            if (!haveModel) HSM_LOG("%s: the model file was refused: %s", Tag(), model_.error());
        }
        if (askedModel && !haveModel) readReplay();   // what there is
    }
    use_ = clone::ChooseBrain(cfg.brain, haveModel, haveReplay);
    if (use_ != clone::BrainUse::Replay) fileBytes_ = -1;
    if (use_ == clone::BrainUse::Model)
        HSM_LOG("%s: this is a trained model (.hsmmodel)%s. Trained models are being phased out: a recording played as it was made (replay) is "
                "Fetch's standard, and the rework's settings are for it alone. With the player's .hsmclone in Clones/, brain=auto plays that", Tag(),
                askedModel ? ", as brain=model asks" : ", for there is no recording of that name");
    if (use_ == clone::BrainUse::None) { HSM_LOG("%s: no usable .hsmmodel, .hsmclone or .hsmpack for %s; no clone", Tag(), cfg.clone.c_str()); return; }
    const bool isModel = use_ == clone::BrainUse::Model;
    if (isModel) { modelBrain_ = std::make_unique<clone::ModelBrain>(model_, GetTickCount()); modelBrain_->SetSmoothMouse(cfg.smoothMouse); }
    else {
        // blind_ab: two of them, the part off and on; each life plays one (Spawn).
        clone::Rework rw[2] = {cfg.rework, cfg.rework};
        blindKey_ = cfg.blindAb;
        if (!blindKey_.empty() && !(clone::SetPart(rw[0], blindKey_, false) && clone::SetPart(rw[1], blindKey_, true))) {
            HSM_LOG("%s: blind_ab=%s is not a setting of the rework; no blind test", Tag(), blindKey_.c_str());
            blindKey_.clear();
        }
        blindSeed_ = GetTickCount();
        for (int i = 0; i < (blindKey_.empty() ? 1 : 2); ++i) {
            notes_[i] = clone::Notes(db_, rw[i]);
            sides_[i] = std::make_unique<clone::Driver>(db_, notes_[i], rw[i], cfg.smoothMouse, clone::kLockStrength);
            wantLoose_ = wantLoose_ || rw[i].loose || rw[i].purpose;   // going for a weapon needs to know where one lies
        }
        replay_ = sides_[0].get();
        // The moves the player has said are not theirs (notme_key), from the file beside the recording.
        veto_ = std::make_unique<clone::Veto>(db_);
        vetoPath_ = base + L".notme";
        std::vector<uint8_t> list;
        if (game::ReadCloneFile(vetoPath_, list, clone::kVetoMaxText)) {
            const uint32_t took = veto_->Read(std::string(list.begin(), list.end()));
            HSM_LOG("%s: not me: %u moves are left out (%.1f%% of what it would play), from the .notme file beside the recording%s", Tag(), took,
                    100.0 * veto_->rows() / std::max(db_.LeftOutCount(clone::Out::Played), 1u), veto_->dropped() ? "; some lines were for another recording and are dropped" : "");
        }
        for (auto& d : sides_) if (d) d->SetVeto(veto_->data());
        HSM_LOG("%s: rework: %s", Tag(), clone::Describe(cfg.rework).c_str());
        if (!blindKey_.empty())
            HSM_LOG("%s: blind_ab=%s: each life of the clone has it on or off, as often one as the other; this log says which when it goes down", Tag(), blindKey_.c_str());
        for (int i = 0; i < 2; ++i) {
            const clone::Purposes& p = notes_[i].purposes;
            if (p.label.empty() || (i && !notes_[0].purposes.label.empty())) continue;
            const double all = std::max(db_.rows(), 1u) / 100.0;
            auto share = [&](clone::Purpose x) { return p.rows[size_t(x)] / all; };
            HSM_LOG("%s: purpose: the recording is %.0f%% closing, %.0f%% fighting, %.0f%% fetching a weapon, %.0f%% getting up, %.0f%% holding off, %.0f%% finishing a downed foe, "
                    "%.0f%% letting one be", Tag(), share(clone::Purpose::Closing), share(clone::Purpose::Fighting), share(clone::Purpose::Fetching), share(clone::Purpose::Recovering),
                    share(clone::Purpose::Holding), share(clone::Purpose::Finishing), share(clone::Purpose::Sparing));
            HSM_LOG("%s: purpose: with empty hands and a weapon lying near the player went for it %.0f%% of the time; far from the foe they were closing %.0f%% of the time; "
                    "with a foe on the ground near they were finishing it %.0f%% of the time", Tag(), double(p.fetchShare) * 100, double(p.closeShare) * 100, double(p.finishShare) * 100);
            for (int x = 1; x < clone::kPurposes; ++x)
                if (!p.Has(clone::Purpose(x))) HSM_LOG("%s: purpose: too little %s in the recording to go by; there the clone plays as without a purpose", Tag(), clone::PurposeName(clone::Purpose(x)));
        }
        // phases and habits: what the recording says of them, once (either side of blind_ab has them the same).
        for (int i = 0; i < 2; ++i) {
            if (notes_[i].phases.on()) { HSM_LOG("%s: %s", Tag(), clone::PhaseLine(notes_[i].phases).c_str()); break; }
        }
        for (int i = 0; i < 2; ++i) {
            if (!(rw[i].habits > 0)) continue;
            for (const std::string& line : clone::HabitLines(notes_[i].habits)) HSM_LOG("%s: %s", Tag(), line.c_str());
            break;
        }
        for (int i = 0; i < 2; ++i) {   // arena_edge: said once
            if (!(rw[i].edge > 0)) continue;
            HSM_LOG("%s: arena_edge %.2f: it looks round twice a second; footwork towards a wall or a drop within %.1f m costs up to %.0f%% more", Tag(), double(rw[i].edge),
                    double(clone::kEdgeNearM), double(rw[i].edge * clone::kEdgeMost * 100));
            break;
        }
        for (int i = 0; i < 2; ++i) {   // tip_aim: said once
            if (!(rw[i].tipAim > 0)) continue;
            HSM_LOG("%s: tip_aim %.2f: during a swing in reach its camera turns up to %.0f degrees so the tip comes at your head as the player's came at their foe's (on top of clone_lock's turn)", Tag(),
                    double(rw[i].tipAim), double(rw[i].tipAim * clone::kTipMostDeg));
            break;
        }
        for (int i = 0; i < 2; ++i) {   // foe_windup: said once
            if (!(rw[i].windup > 0)) continue;
            const clone::WindupRows& wr = notes_[i].windup;
            if (wr.on()) HSM_LOG("%s: foe_windup %.2f: %u of %u rows know the foe's arms; rows of another wind-up than your arms' now cost up to %.0f%% more", Tag(),
                                 double(rw[i].windup), wr.known(), db_.rows(), double(rw[i].windup * 100));
            else HSM_LOG("%s: foe_windup: the recording keeps no foe arms (it is from before Fetch 0.7.1): it plays as without foe_windup", Tag());
            break;
        }
        for (int i = 0; i < 2; ++i) {   // anticipation: said once
            if (!(rw[i].anticipation > 0)) continue;
            const clone::FoeHistRows& h = notes_[i].hist;
            HSM_LOG("%s: anticipation %.2f: %u of %u rows have the foe's last %.1f s (closing in, a swing just made, its tip's way); the clone matches its own foe's with them",
                    Tag(), double(rw[i].anticipation), h.known(), db_.rows(), double(clone::kHistMs) / 1000.0);
            break;
        }
        for (int i = 0; i < 2; ++i) {   // clone_intent: the player's attacks as the recording has them, said once
            const clone::Attacks& m = notes_[i].moves;
            if (!m.on()) continue;
            HSM_LOG("%s: moves: %s", Tag(), m.Line().c_str());
            const std::string byType = m.GroupLine();   // 0.7.1: each weapon type its own reach and clock
            if (!byType.empty()) HSM_LOG("%s: moves: reach by weapon type: %s (others use %.2f m)", Tag(), byType.c_str(), double(m.reachM));
            for (uint8_t g = 1; g < clone::kWeaponGroups; ++g)
                if (db_.GroupRows(g) > 0 && m.AttacksOf(g) < clone::kMinMoves)
                    HSM_LOG("%s: moves: %u attacks with %s, fewer than %u: with it in hand clone_intent leaves the clone as it was", Tag(), m.AttacksOf(g),
                            clone::GroupName(g), clone::kMinMoves);
            break;
        }
        if (cfg.rework.keepWeapon || blindKey_ == "keep_weapon")
            HSM_LOG("%s: keep_weapon: a grab key plays only as the player pressed it whole, and with a weapon in hand only where theirs held one: it throws, drops and sheathes as they did, never by a cut of the recording", Tag());
        for (int i = 0; i < 2; ++i) {   // feet_net: trained as it loaded, how long it took and how well it guesses
            if (!(rw[i].feetNet > 0)) continue;
            HSM_LOG("%s: %s", Tag(), notes_[i].feetNet.Line().c_str());
            break;
        }
        {   // the player's style in figures (hsm_clone_figures.h), said once: nothing plays by them
            const auto t0 = std::chrono::steady_clock::now();
            const clone::StyleFigures st = notes_[0].moves.on() ? clone::FiguresOf(db_, notes_[0].moves, notes_[0].hist) : clone::FiguresOf(db_);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            HSM_LOG("%s: %s (worked out in %.0f ms; the clone does not play by these)", Tag(), st.Line().c_str(), ms);
        }
        if (cfg.lookLog) {
            const std::wstring path = ModFilePath(L"Fetch.looks.csv");
            lookLog_ = _wfopen(path.c_str(), L"ab");
            if (lookLog_ && _ftelli64(lookLog_) == 0) std::fputs(clone::LookLogHeader(), lookLog_);
            HSM_LOG("%s: look_log=1: %s", Tag(), lookLog_ ? "each look of the clone goes to Fetch.looks.csv" : "Fetch.looks.csv could not be opened; no look log");
        }
    }
    if (cfg.seat) {
        // A pilot's file is its own (a clone of the same recording keeps another), and with blind_ab each side has one, so the
        // lab compares each side with the player (hsm_clone_gauntlet.h SeatStem). A side that never plays a life writes no file.
        const bool pilot = role_ == Role::Pilot;
        if (blindKey_.empty()) seats_[0] = std::make_unique<game::SeatRecorder>(clone::SeatStem(seatStem, pilot, "", -1));
        else for (int i = 0; i < 2; ++i) seats_[i] = std::make_unique<game::SeatRecorder>(clone::SeatStem(seatStem, pilot, blindKey_, i));
        seat_ = seats_[0].get();
    }
    HSM_LOG("%s: smooth_mouse=%d: %s", Tag(), cfg.smoothMouse ? 1 : 0, cfg.smoothMouse ? "each frame plays its share of the recorded mouse" : "the mouse plays a whole recorded sample at a time");
    SetMind(cfg.showMind);
    had_ = 0;
    if (isModel) { for (uint8_t g = 0; g < clone::kWeaponGroups; ++g) if (model_.plays(g) >> g & 1u) had_ |= 1u << g; }
    else {
        const auto secs = clone::GroupSeconds(db_);
        for (uint8_t g = 0; g < clone::kWeaponGroups; ++g) if (secs[g] >= clone::kCloneGroupSeconds) had_ |= 1u << g;
        kitGroup_ = clone::KitFallbackGroup(secs);
    }
    std::string groups;
    for (uint8_t g = clone::kFirstDrillGroup; g <= clone::kLastDrillGroup; ++g)
        if (had_ >> g & 1u) groups += std::string(groups.empty() ? "" : ", ") + clone::GroupName(g);
    HSM_LOG("%s: has moves for %s; clone_weapon=%s", Tag(), groups.empty() ? "no weapon type of the game's" : groups.c_str(), clone::CloneWeaponToken(cloneWeapon_));
    const std::vector<uint8_t>& kit = isModel ? model_.kit() : db_.kit();
    std::string why;
    if (!kit.empty() && CheckPassportSave(kit.data(), kit.size(), &why)) kit_ = kit;
    else if (!kit.empty()) HSM_LOG("%s: the kit in the file was refused (%s); it fights in yours", Tag(), why.c_str());
    const std::string name = util::StripControlChars(isModel ? model_.name() : db_.name());
    name_ = name.empty() ? cfg.clone : name;
    HSM_LOG("%s: %s: %s, %.1f h of play, %s", Tag(), name.empty() ? "no name" : name.c_str(), isModel ? "model" : "replay",
            (isModel ? model_.playedSeconds() : db_.PlayedSeconds()) / 3600, kit_.empty() ? "in your kit" : "in their kit");
    if (!isModel) {
        const double all = std::max(db_.rows(), 1u) / 100.0;
        HSM_LOG("%s: it copies %.0f%% of the recording; left out: %.0f%% walking off a beaten foe, %.0f%% 3 s or more with no input", Tag(),
                db_.LeftOutCount(clone::Out::Played) / all, db_.LeftOutCount(clone::Out::WalkOff) / all, db_.LeftOutCount(clone::Out::Idle) / all);
        HSM_LOG("%s: of what it copies, %.1f%% is going nowhere (moving for %d s or more at %d m or more with no foe reached) and %.1f%% is waiting at a distance; "
                "leave_out=1 leaves those out too (now: %s)", Tag(), db_.LeftOutCount(clone::Out::Nowhere) / all, int(clone::kReachMs / 1000), int(clone::kFarM),
                db_.LeftOutCount(clone::Out::Waiting) / all, cfg.rework.leaveOut ? "left out" : "played");
        HSM_LOG("%s: the recorder's foe became another fighter %u times inside a stretch of play; foe_cut=1 ends the clip there (now: %s)", Tag(),
                db_.FoeChanges(), cfg.rework.foeCut ? "it ends" : "it plays on");
        for (const std::string& line : clone::ReadoutLines(clone::ReadoutOf(db_))) HSM_LOG("%s: coverage: %s", Tag(), line.c_str());
        for (const std::string& line : clone::ProfileLines(clone::Profile(db_))) HSM_LOG("%s: style: %s", Tag(), line.c_str());
        if (db_.ArmourUnreadRows())
            HSM_LOG("%s: %.0f%% of the recording says both fighters were bare, which is the armour reader before this version: "
                    "armour not known there", Tag(), db_.ArmourUnreadRows() / all);
        const clone::LookScale look = db_.Look(db_.samples() - 1);
        if (look.guessed) HSM_LOG("%s: the recording keeps no mouse sensitivity (it is from before pre12), but its turns show %.2f%s: its mouse plays at that", Tag(), look.sens, look.invert ? ", inverted" : "");
        else if (look.known()) HSM_LOG("%s: its latest play was recorded at mouse sensitivity %.2f%s", Tag(), look.sens, look.invert ? ", inverted" : "");
        else HSM_LOG("%s: the recording keeps no mouse sensitivity (it is from before pre12), and its turns do not show it: its mouse plays at yours", Tag());
        HSM_LOG("%s: %zu presses of %zu keys of things the player carried (a mod's, say)", Tag(), db_.presses().size(), db_.keys().size());
        keyLogged_.assign(db_.keys().size(), 0);
    }
}

void ClonePlayer::SetMind(bool on) {
    mind_ = on;
    if (modelBrain_) modelBrain_->SetTrace(on);
    for (auto& d : sides_) if (d) d->SetTrace(on);
}

bool ClonePlayer::Mind(ui::MindView& v) const {
    if (!fighter_ || !mind_) return false;
    v = {};
    char b[48];
    if (modelBrain_) {
        const int c = modelBrain_->lastClip();
        v.model = true;
        v.seq = modelBrain_->seq();
        if (v.seq) v.playing = c >= 0 && uint32_t(c) < model_.clips() ? clone::ClipLabel(model_.clip(uint32_t(c))) : std::string("nothing it can play");
        v.detail = name_ + "'s trained model   " + clone::ClipText(modelBrain_->ClipMs());
        v.plays = "Plays " + util::StripControlChars(name_) + "'s trained model";
        if (v.seq) v.move = v.playing + ", " + clone::ClipText(modelBrain_->ClipMs()) + " into it";
        float most = 0;
        for (const clone::MoveOdds& o : clone::MergedOdds(model_, modelBrain_->odds(), c)) {
            std::snprintf(b, sizeof b, "%.0f%%", double(o.p) * 100);
            v.bars.push_back({o.label, b, o.p, -1, o.picked, std::string(), 0});
            most = std::max(most, o.p);
        }
        for (ui::MindBar& m : v.bars) m.fit = most > 0 ? std::max(clone::kFitMin, m.share / most) : clone::kFitMin;
        return true;
    }
    if (!replay_ || db_.sources().empty()) return false;
    const clone::LookTrace& t = replay_->lastLook();
    const uint32_t none = db_.rows();
    v.seq = t.seq;
    if (!t.seq) return true;
    std::string from;
    if (t.row < none) { v.playing = clone::MoveLabel(db_.row(t.row)); from = util::StripControlChars(db_.source(t.row)); }
    else v.playing = "turning";
    v.detail = (from.empty() ? "" : "from " + from + "   ") + clone::ClipText(replay_->ClipMs()) + "   " + clone::ReasonText(t.why);
    const clone::DriverLook& dl = replay_->look();
    if (t.byEvent) v.detail += "   (something happened)";
    if (dl.locked) v.detail += "   camera locked";
    if (replay_->chooser().on()) v.detail += std::string("   purpose: ") + clone::PurposeName(dl.purpose);
    if (replay_->rework().split && dl.feetRow < none) v.detail += "   feet: " + clone::MoveLabel(db_.row(dl.feetRow));
    v.foe = clone::MapOf(t.foeMetres, t.foeDeg);
    v.foeKnown = true;
    // The new panel (0.6.1): where in the recording it plays, and the why on one line.
    if (playClock_.empty() && db_.samples())
        playClock_ = clone::PlayClockTable(db_.samples(), [&](uint32_t i) { return double(db_.sample(i).dtMs); });
    auto at = [&](uint32_t row, double plusMs) {
        const double ms = clone::PlayClockMs(playClock_, db_.samples(), db_.start(row), [&](uint32_t i) { return double(db_.sample(i).dtMs); });
        return clone::Clock((ms + plusMs) / 1000);
    };
    if (t.row < none) {
        v.plays = "Plays " + (from.empty() ? std::string("its recording") : from) + ", " + at(t.row, replay_->ClipMs()) + " in";
        v.move = v.playing + ", " + clone::ClipText(replay_->ClipMs()) + " into it";
    } else v.plays = "Turning to face its foe";
    std::string why;
    auto add = [&](const std::string& part) { if (!part.empty()) why += (why.empty() ? "" : " \xC2\xB7 ") + part; };
    if (replay_->chooser().on()) add(std::string("Purpose: ") + clone::PurposeName(dl.purpose));
    if (std::isfinite(t.foeMetres)) { std::snprintf(b, sizeof b, "foe %.1f m, ", double(t.foeMetres)); add(b + std::string(clone::BearingText(t.foeDeg))); }
    add(clone::ReasonText(t.why));
    if (t.byEvent) add("something happened");
    if (dl.locked) add("camera locked");
    if (replay_->rework().split && dl.feetRow < none) add("feet: " + clone::MoveLabel(db_.row(dl.feetRow)));
    v.why = why;
    v.radar = clone::RadarOf(t.foeMetres, t.foeDeg);
    const std::vector<clone::CostBar> costs = clone::CostBars(t, none);
    float cheapest = 0;
    for (const clone::CostBar& c : costs) if (std::isfinite(c.cost) && (cheapest <= 0 || c.cost < cheapest)) cheapest = c.cost;
    for (const clone::CostBar& c : costs) {
        const int colour = clone::SourceColour(db_.SourceOf(c.row));
        v.dots.push_back({clone::MapOfRow(db_.row(c.row)), colour, c.picked});
        if (c.cost < 1000) std::snprintf(b, sizeof b, "%.2f", double(c.cost)); else std::snprintf(b, sizeof b, "999+");
        std::string value = b;
        if (const char* mark = clone::MarkText(c.mark); *mark) value += std::string("  ") + mark;
        v.bars.push_back({clone::MoveLabel(db_.row(c.row)), value, c.share, colour, c.picked, at(c.row, 0), clone::FitOf(c.cost, cheapest)});
    }
    if (db_.sources().size() > 1)
        for (size_t i = 0; i < db_.sources().size() && i < size_t(clone::kSourceColours); ++i) v.sources.push_back(util::StripControlChars(db_.sources()[i]));
    return true;
}

void ClonePlayer::ResetBrain(float yaw) {
    if (modelBrain_) modelBrain_->Reset(yaw, 0);
    for (auto& d : sides_) if (d) d->Reset(yaw, 0, GetTickCount());
}

void ClonePlayer::LetGo(Adapter& a, UObject* w) {
    const game::ClonePress press;
    for (Action act : input_.ReleaseAll().released) a.FireAction(w, act, false);
    if (replay_) { replay_->ReleaseKeys(); PlayKeys(a, w, replay_->TakeKeys()); }
}

// A key of something the player carried: pressed on the same kind of thing the clone carries, if it has one. Never on a fighter.
void ClonePlayer::PlayKeys(Adapter& a, UObject* w, const std::vector<uint16_t>& keys) {
    if (keys.empty()) return;
    const game::ClonePress press;
    const std::vector<UObject*> carried = a.CarriedActors(w);
    for (uint16_t k : keys) {
        const clone::Db::Key& key = db_.keys()[k];
        const bool first = k < keyLogged_.size() && !keyLogged_[k];
        if (first) keyLogged_[k] = 1;
        UObject* target = nullptr;
        for (UObject* c : carried) if (c && !a.IsWillie(c) && ObjectName(reinterpret_cast<UObject*>(ClassOf(c))) == key.cls) { target = c; break; }
        UFunction* fn = target ? FindFunction(ClassOf(target), key.fn) : nullptr;
        if (!fn) {
            if (first) HSM_LOG("%s: the key %s of %s is not played: the clone carries no %s", Tag(), key.fn.c_str(), key.cls.c_str(), target ? "such function" : "such thing");
            continue;
        }
        Call(target, fn).invoke();
        if (first) HSM_LOG("%s: plays the key %s of %s, as the recording did", Tag(), key.fn.c_str(), key.cls.c_str());
    }
}

void ClonePlayer::SayLife(const char* how) {
    if (!lifeOpen_) return;
    lifeOpen_ = false;
    LifeResult& r = lastLife_;
    ++r.seq; r.life = life_; r.moves = replay_ ? uint32_t(replay_->hands().moves()) : 0;
    r.seconds = float(score_.ms) / 1000.f; r.dealt = float(score_.dealt); r.taken = float(score_.taken);
    r.armed = score_.ms ? float(score_.armedMs) / float(score_.ms) : 0.f;
    r.reach = score_.ms ? float(score_.reachMs) / float(score_.ms) : 0.f;
    r.who = name_; r.how = how;
    r.side = side_; r.selfFalls = selfFalls_;
    r.locked = score_.ms > 0 ? score_.lockedMs / score_.ms : 0.f;
    r.pickCost = score_.looks ? score_.costSum / float(score_.looks) : 0.f;
    r.axisDropped = float(carry_[0].dropped() + carry_[1].dropped());
    r.disarms = replay_ ? replay_->losses() : 0;
    r.jolts = replay_ ? replay_->jolts() : 0;
    if (!replay_) return;
    HSM_LOG("%s: %s (%s)%s", Tag(), score_.Line(life_, replay_->hands().moves(), replay_->chooser().on()).c_str(), how, replay_->LifeNote().c_str());
    if (replay_->rework().axisCarry && carry_[0].over() + carry_[1].over() > 0)
        HSM_LOG("%s: axis_carry: %u frames' mouse past the game's limit: %.0f carried to the next frames, %.0f let go", Tag(),
                carry_[0].over() + carry_[1].over(), carry_[0].carried() + carry_[1].carried(), carry_[0].dropped() + carry_[1].dropped());
    if (aimFrames_) HSM_LOG("%s: aim_overflow: %u frames' mouse past the game's limit went into its aim target (moved it %.0f in all)", Tag(), aimFrames_, aimMoved_);
    aimFrames_ = 0; aimMoved_ = 0;
    if (balance_.spells())
        HSM_LOG("%s: balance_guard: its root was far off or low %u times; %u frames' reversed steps or Run were not played (guarding %.0f%% of the life)",
                Tag(), balance_.spells(), balance_.held(), 100.0 * balance_.guardedShare());
    balance_.ResetCounts();
    for (auto& c : carry_) { c.ResetCounts(); c.Reset(); }
    if (side_ >= 0) HSM_LOG("%s: blind_ab: life %u had %s %s", Tag(), life_, blindKey_.c_str(), side_ ? "ON" : "OFF");
    if (lookLog_) std::fflush(lookLog_);
}

void ClonePlayer::Forget() {
    if (fighter_) SayLife(youDown_ ? "you went down, then the fight ended" : "the fight ended with it standing");
    for (auto& s : seats_) if (s) { s->Break(); s->Flush(); }   // both sides' files, not only this life's
    fighter_ = nullptr; fighterIndex_ = -1;
    rig_.Unbind(); foeRig_.Unbind();
    input_.ReleaseAll();
    spawnAt_ = 0;
    foe_ = nullptr; foeIndex_ = -1; pickAt_ = 0; pickedAt_ = 0;
    picker_.Reset();
}

// arena_edge: how far it is open each of the eight ways from where the clone faces (hsm_clone_edge.h). A wall or fence is the
// first thing a trace at its pelvis's height meets; a drop is where the floor 0.75 m or 1.5 m out is gone or a metre lower.
// Fighters and what they carry are looked through.
clone::Clearance ClonePlayer::LookRound(Adapter& a, const sync::V3& at, float yaw) {
    clone::Clearance c;
    const std::vector<UObject*> ignore = a.BodiesAndGear();
    const FVector o{at.x, at.y, at.z};
    double floor = 0;
    const bool haveFloor = a.FloorZ(o, ignore, floor);
    const double reach = clone::kEdgeLookM * 100.0;
    for (int d = 0; d < clone::kEdgeDirs; ++d) {
        const double r = clone::EdgeYawDeg(yaw, d) * 3.14159265358979323846 / 180.0, dx = std::cos(r), dy = std::sin(r);
        FVector hit{};
        float m = clone::kEdgeLookM;
        if (a.TraceLine(o, FVector{o.x + dx * reach, o.y + dy * reach, o.z}, ignore, &hit, nullptr)) m = float(std::hypot(hit.x - o.x, hit.y - o.y) / 100.0);
        c.Set(d, m, false);
        if (!haveFloor) continue;
        for (double k : {.75, 1.5}) {
            if (k >= m) break;
            double z = 0;
            if (!a.FloorZ(FVector{o.x + dx * k * 100.0, o.y + dy * k * 100.0, o.z}, ignore, z) || z < floor - clone::kEdgeDropUu) { c.Set(d, float(k), true); break; }
        }
    }
    return c;
}

// clone_path: with the foe far off and out of sight (no clear line at the clone's pelvis or knee height), the game's own path
// to it, asked for twice a second; when it goes round something, the clone sees the foe as if it stood along it
// (hsm_clone_path.h SeeAlong), so it plays its player's moves for closing on a foe that way and turns down the path.
void ClonePlayer::FollowPath(Adapter& a, UObject* w, UObject* foe, const sync::V3& at, float yaw, uint32_t now, float* seen) {
    const float foeM = clone::FoeMetres(seen);
    if (now >= pathAt_) {
        pathAt_ = now + clone::kPathEveryMs;
        path_.clear();
        if (foeM > clone::kPathFromM) {
            const std::vector<UObject*> ignore = a.BodiesAndGear();
            const FVector to = a.ActorLocation(foe), pelvis{at.x, at.y, at.z}, knee{at.x, at.y, at.z - 50};
            if (!a.LineClear(pelvis, FVector{to.x, to.y, pelvis.z}, ignore) || !a.LineClear(knee, FVector{to.x, to.y, knee.z}, ignore)) {
                std::vector<FVector> pts;
                if (a.PathTo(a.ActorLocation(w), to, pts)) {
                    for (const FVector& p : pts) path_.push_back({p.x, p.y});
                    if (clone::PathDetours(path_)) pathTook_ = now;
                    else path_.clear();   // straight on: the recording's own way does
                }
            }
        }
    }
    clone::PathSteer s;
    float bearing = 0;
    if (!path_.empty() && now - pathTook_ <= clone::kPathKeepMs && foeM > clone::kPathFromM) {
        s = clone::SteerOnPath(path_, {at.x, at.y});
        if (s.ok) { bearing = clone::BearingTo({at.x, at.y}, s.aim, yaw); clone::SeeAlong(seen, bearing, s.leftM); }
    }
    const int on = s.ok ? 1 : 0;
    if (on != pathSaid_ && (pathSaid_ == -1 ? on == 1 : now - pathSaidAt_ >= 2000)) {   // when it changes, at most every 2 s
        pathSaid_ = on; pathSaidAt_ = now;
        HSM_LOG("%s: %s", Tag(), clone::PathLine(on == 1, s, foeM, bearing).c_str());
    }
}

// clone_target: whom the clone fights among the fighters in (hsm_clone_target.h). With player, or a duel (the others leave), you.
UObject* ClonePlayer::PickFoe(Adapter& a, UObject* me, UObject* w, uint32_t now) {
    if (picker_.rule() == clone::TargetRule::Player) return me;
    if (duel_ && a.FreeModeActive()) {
        if (!targetLogged_) { targetLogged_ = true; HSM_LOG("%s: clone_target=%s does nothing while duel=1 (the other fighters leave); it fights you", Tag(), clone::TargetRuleName(picker_.rule())); }
        return me;
    }
    if (foe_ && (!a.StillValid(foe_, foeIndex_) || a.IsDead(foe_))) { foe_ = nullptr; pickAt_ = 0; }   // gone or dead: look again now
    if (foe_ && now < pickAt_) return foe_;
    const float ms = pickedAt_ ? float(now - pickedAt_) : 0.f;
    pickAt_ = now + uint32_t(clone::kTargetEveryMs); pickedAt_ = now;
    const FVector at = a.ActorLocation(w);
    std::vector<UObject*> who;
    std::vector<clone::Candidate> c;
    for (UObject* o : a.AllWillies()) {
        if (o == w || a.IsDead(o)) continue;
        const FVector p = a.ActorLocation(o);
        const double dx = at.x - p.x, dy = at.y - p.y, d = std::sqrt(dx * dx + dy * dy);
        const double yaw = a.ActorYaw(o) * 3.14159265358979323846 / 180.0;
        clone::Candidate k;
        k.id = uint32_t(ObjectIndex(o));
        k.metres = float(d / 100.0);
        k.facing = d > 1 ? float((std::cos(yaw) * dx + std::sin(yaw) * dy) / d) : 1.f;
        k.armed = a.HeldWeaponType(o) != 0;
        VitalsMsg v{};
        if (a.ReadVitals(o, 0, v)) k.health = std::clamp(v.health / 100.f, 0.f, 1.f);
        k.down = a.ReadVitals(o, 0, v) && clone::VitalsDown(v);   // fallen, knocked out or downed
        k.player = o == me;
        who.push_back(o); c.push_back(k);
    }
    const int i = picker_.Pick(c, ms);
    if (i < 0) { foe_ = nullptr; return me; }
    if (picker_.switched()) HSM_LOG("%s: %s", Tag(), clone::TargetLine(picker_.rule(), c[size_t(i)]).c_str());
    foe_ = who[size_t(i)]; foeIndex_ = ObjectIndex(foe_);
    return foe_;
}

void ClonePlayer::Spawn(Adapter& a, UObject* me, uint32_t now) {
    if (!spawnAt_) { spawnAt_ = now + 3000; return; }
    if (now < spawnAt_) return;
    float yaw = 0, pitch = 0;
    a.ControlRotation(0, yaw, pitch);
    const double r = double(yaw) * 3.14159265358979323846 / 180.0;
    const FVector p = a.ActorLocation(me);
    std::vector<uint8_t> own;
    Adapter::SpawnOptions o;
    if (!kit_.empty()) { o.blob = &kit_; o.kitWho = name_.c_str(); o.kitType = kitGroup_; }   // a mod's gear this machine lacks: stand-ins
    else if (a.ExportPassport(own)) o.blob = &own;
    o.at = {p.x + 500 * std::cos(r), p.y + 500 * std::sin(r), p.z}; o.yawDeg = yaw + 180; o.teamInt = 2;   // SpawnBot's side
    o.playerBuild = !cutBuild_;   // its player's body: the Weight its passport holds, up to 2.0
    UObject* w = a.SpawnFighter(o);
    spawnAt_ = 0;
    if (!w) { spawnAt_ = now + 10000; HSM_LOG("%s: the fighter did not spawn; trying again", Tag()); return; }
    fighter_ = w; fighterIndex_ = ObjectIndex(w);
    // Once its own spawn has set up its kit: the game puts the kit's weapons in its hands 0.2 to 0.6 s after it comes in, and in
    // Free Mode on a slow machine as late as 2.4 s (hsm_clone_kitarm.h). Its hands are looked at until then.
    arming_ = cloneWeapon_ != clone::kCloneKit || kitGroup_ != 0;
    armFrom_ = armLookAt_ = now; armourAt_ = -1;
    BeginLife(me, now);
    ResetBrain(yaw + 180);
    lookLogged_ = false; mouseLogged_ = false;
    HSM_LOG("%s: in the fight, 5 m ahead of the player", Tag());
}

// A new life of its brain: blind_ab's side, the life's score and its clocks. lockFrom: whose Lock On Strength its camera lock
// turns at (the player's; nullptr: the game's default).
void ClonePlayer::BeginLife(UObject* lockFrom, uint32_t now) {
    if (!sides_[0]) return;
    side_ = blindKey_.empty() ? -1 : clone::BlindSide(blindSeed_, life_) ? 1 : 0;
    replay_ = sides_[side_ > 0 ? 1 : 0].get();
    if (seats_[1]) {   // blind_ab with clone_seat: this life goes to its side's file
        if (seat_) { seat_->Break(); seat_->Flush(); }
        seat_ = seats_[side_ > 0 ? 1 : 0].get();
    }
    ++life_; cameAt_ = lookedAt_ = now; loggedLook_ = 0; looseThere_ = false; looseAt_ = 0; edgeAt_ = 0; edgeSaid_ = -2;
    path_.clear(); pathAt_ = 0; pathSaid_ = -1;
    score_ = clone::LifeScore{};
    lifeOpen_ = true; youDown_ = false;
    fallHist_.clear(); fallSnapAt_ = fallsSaid_ = selfFalls_ = 0; wasFallen_ = false; standUp_ = {}; balance_.Reset();
    balMoves_ = balFeetMoves_ = 0; balSinceCutMs_ = 1e6f;
    // The camera lock turns at the player's own Lock On Strength: the clone's fighter has none (KeepRemoteFighter).
    const double* strength = lockFrom ? Field<double>(lockFrom, "Lock on Strength") : nullptr;
    const float lock = strength && *strength > 0 ? float(*strength) : clone::kLockStrength;
    for (auto& d : sides_) if (d) d->SetLockStrength(lock);
    if (replay_->rework().lock && !lockLogged_) {
        lockLogged_ = true;
        HSM_LOG("%s: clone_lock=1: with a guard up its camera follows you by the game's lock-on rule, at Lock On Strength %.2f (%s)", Tag(), double(lock),
                strength && *strength > 0 ? "yours" : "the game's default");
    }
}

// Free Mode's own fighters go while the clone is in, once a second: it is a duel. A career's are the career's.
void ClonePlayer::Duel(Adapter& a, UObject* me, uint32_t now) {
    if (!duel_ || now < duelAt_ || !a.FreeModeActive()) return;
    duelAt_ = now + 1000;
    for (UObject* w : a.AllWillies()) if (w != me && w != fighter_) a.DestroyFighter(w, ObjectIndex(w));
}

// The clone is driven as a remote fighter: inputs in, the body's own physics out.
void ClonePlayer::Drive(Adapter& a, UObject* w, float dt) {
    if (!a.BindInputs(w)) return;
    const game::ClonePress press;
    input_.Target(w);
    InputApplier::Step s = input_.Tick(dt * 1000.f);
    // axis_carry: the game plays a frame's mouse times its sensitivity times 0.75 no further than 10 (hsm_clone_axis.h); here,
    // before the sensitivity comes out, that is kMouseCap. What is past it is played on the next frames.
    // aim_overflow: while it aims (Combat Stance or a hand active, as Willie_BP moves Aim Vector_0, decomp :23959), what is past
    // the limit goes into the aim target at once (hsm_clone_axis.h PushAim), and nothing is carried.
    if (carryOn_) {
        float& turn = s.axes[size_t(Axis::TurnMouse)];
        float& look = s.axes[size_t(Axis::LookMouse)];
        FVector* aim0 = nullptr;
        if (aimOn_) {
            bool stance = false, right = false, left = false;
            // Build 26568321's names, else 24185754's for the same three states (adapter.cpp kStateBoolFieldsOld).
            if (!GetBool(w, "Combat Stance", stance)) GetBool(w, "Any_Guarding", stance);
            if (!GetBool(w, "R Hand Active", right)) GetBool(w, "R_Guarding", right);
            if (!GetBool(w, "L Hand Active", left)) GetBool(w, "L_Guarding", left);
            if (stance || right || left) aim0 = Field<FVector>(w, "Aim Vector_0");
        }
        if (aim0 && std::isfinite(turn) && std::isfinite(look)) {
            const float t = std::clamp(turn, -clone::kMouseCap, clone::kMouseCap), l = std::clamp(look, -clone::kMouseCap, clone::kMouseCap);
            if (t != turn || l != look) { aimMoved_ += clone::PushAim(aim0->x, aim0->y, turn - t, look - l); ++aimFrames_; }
            turn = t; look = l;
            carry_[0].Reset(); carry_[1].Reset();
        } else {
            turn = carry_[0].Play(turn);
            look = carry_[1].Play(look);
        }
    }
    // The camera lock flips this machine's own setting, the middle mouse button runs a debug damage trace
    // (build 24185754) or spawns a fighter where the camera looks (26615445 alone).
    auto played = [](Action act) { return act != Action::ToggleCameraLock && act != Action::MiddleMouse; };
    for (Action act : s.released) if (played(act)) a.FireAction(w, act, false);
    for (Action act : s.pressed) if (played(act)) a.FireAction(w, act, true);
    float sens = 1.f; bool invert = false;
    const bool divided = a.MouseLook(sens, invert) && std::fabs(sens) > 0.01f;
    if (divided) {
        s.axes[size_t(Axis::TurnMouse)] /= sens;
        s.axes[size_t(Axis::LookMouse)] /= invert ? -sens : sens;
    }
    // The game multiplies the axes back by the fighter's own sensitivity (build 26568321; 24185754 uses GI_Settings').
    const bool own = a.SetFighterMouseLook(w, divided ? sens : 1.f, divided && invert);
    if (!mouseLogged_) {
        mouseLogged_ = true;
        if (own) HSM_LOG("%s: its fighter's mouse sensitivity is set to %.2f%s, so its arms follow its mouse", Tag(), divided ? sens : 1.f, divided && invert ? ", inverted" : "");
    }
    lean_.Target(w);
    lean_.Trim(s.axes, s.skip);
    for (size_t i = 0; i < kAxisCount; ++i) if (!s.skip[i]) a.ApplyAxis(w, Axis(i), s.axes[i]);
    // Your own fighter (pilot) is aimed through its controller as your mouse would; another's as a remote fighter.
    if (role_ == Role::Pilot) a.SetControlRotation(0, input_.latest().controlYaw, input_.latest().controlPitch);
    else a.KeepRemoteFighter(w, input_.latest().controlYaw, input_.latest().controlPitch);
}

template <class B>
void ClonePlayer::Play(Adapter& a, B& brain, game::FightWatch& watch, UObject* me, UObject* w, uint32_t now, float dt) {
    watch.ReadArmour(a, w, me);   // its side first: the player is its foe
    if constexpr (std::is_same_v<B, clone::Driver>) {
        // anticipation: the foe's last moments frame by frame, not only at looks (a look reads them back over kHistMs).
        if (brain.anticipating() && !brain.NeedsLook() && rig_.Willie() == w && foeRig_.Willie() == me) {
            sync::PoseFrame mine, theirs;
            if (rig_.Read(now, 0, &mine, nullptr) && foeRig_.Read(now, 0, &theirs, nullptr)) brain.SeeFoe(mine, theirs);
        }
    }
    if (brain.NeedsLook()) {
        if (rig_.Willie() != w && !rig_.Bind(w)) return;
        if (foeRig_.Willie() != me && !foeRig_.Bind(me)) return;
        sync::PoseFrame mine, theirs;
        VitalsMsg mv{}, tv{};
        if (!rig_.Read(now, 0, &mine, nullptr) || !foeRig_.Read(now, 0, &theirs, nullptr)) return;
        if (!a.ReadVitals(w, 0, mv) || !a.ReadVitals(me, 0, tv)) return;
        uint8_t forged[2], foeForged[2];
        a.ReadForgedTypes(w, forged); a.ReadForgedTypes(me, foeForged);
        float seen[clone::kFeatures];
        const sync::V3* loose = nullptr;
        if constexpr (std::is_same_v<B, clone::Driver>) {
            if (wantLoose_) {   // clone_loose: where the nearest weapon lies, as the recorder saw it for the player
                if (now >= looseAt_) {   // more often with empty hands: it is walking to one and must see it under it
                    looseAt_ = now + (mine.weapons[0].present || mine.weapons[1].present ? 500 : 200);
                    const sync::V3 at = mine.bones[0].pos;
                    FVector v{};
                    looseThere_ = a.NearestLooseWeapon({at.x, at.y, at.z}, v);
                    loose_ = {float(v.x), float(v.y), float(v.z)};
                }
                if ((brain.rework().loose || brain.rework().purpose) && looseThere_) loose = &loose_;
            }
            if (brain.rework().edge > 0 && now >= edgeAt_) {   // arena_edge: how open it is round the clone, from where it faces
                edgeAt_ = now + clone::kEdgeEveryMs;
                brain.SetClearance(LookRound(a, mine.bones[0].pos, brain.yaw()));
                const clone::Clearance& c = brain.clearance();
                const int d = c.Nearest(), said = c.m[size_t(d)] < clone::kEdgeNearM ? d * 2 + (c.drop[size_t(d)] ? 1 : 0) : -1;
                if (said != edgeSaid_ && (edgeSaid_ == -2 || now - edgeSaidAt_ >= 2000)) {   // what changed, at most every 2 s
                    edgeSaid_ = said; edgeSaidAt_ = now;
                    HSM_LOG("%s: %s", Tag(), clone::EdgeLine(c, brain.rework().edge).c_str());
                }
            }
        }
        clone::Features({&mine, &mv, watch.cover(clone::kMe), forged}, {&theirs, &tv, watch.cover(clone::kFoe), foeForged}, loose, brain.yaw(), brain.pitch(),
                        brain.PrevTurn(), brain.PrevLook(), brain.buttons(), brain.guardR(), brain.guardL(), seen);
        const auto t0 = std::chrono::steady_clock::now();
        if constexpr (std::is_same_v<B, clone::Driver>) {
            if (brain.rework().combatAware || brain.rework().windup > 0) {
                clone::RowSeen liveSeen{};
                hsm::game::FillSeenV2V3(w, mine, theirs, brain.yaw(), liveSeen);
                if (brain.rework().windup > 0) brain.SetFoeArms(liveSeen.foeArms, liveSeen.armsKnown);
                if (brain.rework().combatAware) brain.SetLiveSeen(liveSeen);
            }
        }
        if constexpr (std::is_same_v<B, clone::Driver>) if (brain.rework().path) FollowPath(a, w, me, mine.bones[0].pos, brain.yaw(), now, seen);
        brain.Look(seen);
        if constexpr (std::is_same_v<B, clone::Driver>) {
            Looked(now, seen);
            const std::string lost = brain.TakeLoss();
            if (!lost.empty()) HSM_LOG("%s: weapon: %s", Tag(), lost.c_str());
        }
        // What a look costs, said each half minute: the overlay's trace makes it dearer (docs/HUMAN_TESTING.md).
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        lookMs_ += ms; lookMaxMs_ = std::max(lookMaxMs_, ms); ++looks_;
        if (!lookLogAt_) lookLogAt_ = now;
        else if (now - lookLogAt_ >= 30000) {
            HSM_LOG("%s: %u looks in %.0f s, %.2f ms each on average, %.2f ms at most (the clone-thinking overlay %s)", Tag(), looks_,
                    (now - lookLogAt_) / 1000.0, lookMs_ / looks_, lookMaxMs_, mind_ ? "on" : "off");
            if constexpr (std::is_same_v<B, clone::Driver>) if (brain.rework().tipAim > 0) HSM_LOG("%s: %s", Tag(), brain.tipAim().Take().c_str());
            lookMs_ = lookMaxMs_ = 0; looks_ = 0; lookLogAt_ = now;
        }
    }
    clone::Output o;
    if constexpr (std::is_same_v<B, clone::Driver>) {
        // clone_lock: the clone's spine and head and the player's spine, for the lock-on rule (hsm_lockon.h). A fallen fighter is
        // not locked on to, as in the game.
        clone::LockAim aim;
        bool have = false;
        if (brain.rework().lock) {
            FVector body{}, head{}, foe{};
            VitalsMsg fv{};
            have = a.BoneLocation(w, "spine_05", body) && a.BoneLocation(w, "head", head) && a.BoneLocation(me, "spine_05", foe);
            aim.body = {body.x, body.y, body.z}; aim.head = aim.eye = {head.x, head.y, head.z}; aim.foe = {foe.x, foe.y, foe.z};
            aim.foeUp = !(a.ReadVitals(me, 0, fv) && clone::VitalsDown(fv));   // fallen, knocked out or downed: the lock lets go
            if (!GetBool(w, "Combat Stance", aim.combatStance)) GetBool(w, "Any_Guarding", aim.combatStance);   // what the game locks on (Willie_BP :23908); not read: the guards stand in
        }
        float playSens = 1.f; bool playInvert = false;
        a.MouseLook(playSens, playInvert);
        brain.SetPlaySens(playSens);   // axis_carry: the limit of a recording that keeps no sensitivity
        carryOn_ = brain.rework().axisCarry; aimOn_ = brain.rework().aimOverflow;
        o = brain.Step(dt * 1000.f, have ? &aim : nullptr);
        PlayKeys(a, w, brain.TakeKeys());
    } else { carryOn_ = false; o = brain.Step(dt * 1000.f); }
    // The mouse axes are as the player's hand moved: the game scales them by its sensitivity. Played at the recorder's, the
    // clone's arm moves as theirs did whatever yours is set to (Drive takes yours back out); not known, at yours.
    float sens = 1.f; bool invert = false;
    a.MouseLook(sens, invert);
    if (!lookLogged_ && (o.look.known() || o.axes[clone::kTurn] != 0 || o.axes[clone::kLook] != 0)) {
        lookLogged_ = true;
        if (o.look.known()) HSM_LOG("%s: its mouse plays at the recorder's sensitivity %.2f%s (yours: %.2f)", Tag(), o.look.sens, o.look.guessed ? ", read off its turns" : "", sens);
        else HSM_LOG("%s: its mouse plays at your sensitivity %.2f: the %s keeps none", Tag(), sens, modelBrain_ ? "model" : "recording");
    }
    if (o.look.known()) { sens = o.look.sens; invert = o.look.invert; }
    InputFrame f;
    f.seq = ++seq_; f.clientTimeMs = now; f.buttons = o.buttons; f.controlYaw = o.yaw; f.controlPitch = o.pitch; f.axes = o.axes;
    bool crouched = false, rest = false, dive = false;
    if (crouchFix_ && GetBool(w, "Is Crouched??", crouched)) {   // a build whose Crouch Hold toggles (hsm_clone.h StandUp)
        GetBool(w, "Rest", rest); GetBool(w, "Dolphin Dive Interval", dive);
        VitalsMsg v{};
        const bool down = a.ReadVitals(w, 0, v) && clone::VitalsDown(v);
        bool recCrouched = false, recDive = false;
        if constexpr (!std::is_same_v<B, clone::ModelBrain>) {
            if (brain.playing()) {
                const uint32_t curRow = db_.RowAt(brain.cursor());
                recCrouched = db_.RowCrouched(curRow);
                recDive = db_.RowDive(curRow);
            }
        }
        f.buttons = standUp_.Step(o.buttons, crouched || rest, down || dive, dt * 1000.f, recCrouched, recDive);
        if (standUp_.tapped() && standUp_.taps <= 20)
            HSM_LOG("%s: crouch_fix: the game has it %s while it is up: crouch tapped to stand (try %u, %.1f s into life %u)", Tag(),
                    crouched && rest ? "crouched and resting" : rest ? "resting" : "crouched", standUp_.tries(), (now - cameAt_) / 1000.0, life_);
        if (standUp_.stood() && standUp_.stoodUp <= 20) HSM_LOG("%s: crouch_fix: it stands", Tag());
    }
    if (balanceOn_) {   // balance_guard: guard clip-cut whip reversals without stripping intentional mid-clip crazy movement
        bool afterCut = true;
        if constexpr (!std::is_same_v<B, clone::ModelBrain>) {
            const uint32_t hm = brain.hands().moves(), fm = brain.rework().split ? brain.feet().moves() : 0u;
            const bool cut = hm != balMoves_ || fm != balFeetMoves_;
            balMoves_ = hm; balFeetMoves_ = fm;
            balSinceCutMs_ = cut ? 0.f : std::min(balSinceCutMs_ + dt * 1000.f, 1e6f);
            afterCut = balSinceCutMs_ <= clone::kSteadyMs;
        }
        bool fallen = false, crouchedNow = false, restNow = false;
        GetBool(w, "Fallen", fallen);
        if (!GetBool(w, "Is Crouched??", crouchedNow)) GetBool(w, "Is Crouched", crouchedNow);   // 26641406 on, then 24185754
        if (GetBool(w, "Rest", restNow) && restNow) crouchedNow = true;
        const FVector* disl = Field<FVector>(w, "Movement Dislocation");
        const double* height = Field<double>(w, "Crouched Height");
        const FVector* scale = Field<FVector>(w, "Character Scale (Set in BP)");
        if (disl && height) {
            const double sx = scale && scale->x > 0 ? scale->x : 1.0;
            balance_.Step(float(std::sqrt(disl->x * disl->x + disl->y * disl->y + disl->z * disl->z)), float(*height / sx), crouchedNow, fallen,
                          dt * 1000.f, f.buttons, f.axes[size_t(Axis::MoveForward)], f.axes[size_t(Axis::MoveRight)], afterCut);
        }
    }
    f.axes[clone::kTurn] = std::clamp(o.axes[clone::kTurn] * sens, -kAxisLimit, kAxisLimit);
    f.axes[clone::kLook] = std::clamp(o.axes[clone::kLook] * (invert ? -sens : sens), -kAxisLimit, kAxisLimit);
    input_.Receive(f);
    Drive(a, w, dt);
    WatchFall(a, w, now, o.pitch, f.buttons, replay_ && replay_->look().locked);
    if (seat_) seat_->Tick(a, w, me, clone::Played{dt * 1000.f, o.axes, f.buttons, o.yaw, o.pitch}, clone::MakeLook(sens, invert),
                           watch.cover(clone::kMe), watch.cover(clone::kFoe));
}

// fall_log: the clone "crouches to the floor and falls for no reason" (2026-12-03). The game drops a fighter (Willie_BP
// ExecuteUbergraph, W:18755) when its Crouched Height over its scale is at most 60..85 (by Fallen Rate) while it is nearly
// still, or when it is slow and its tonus + consciousness is 75 or less, a knee gives (Kneel Falling) or it gives up. Crouched
// Height follows Root Height (W:18700): 85, less 35 crouched, up to 45 a hand reaching low with nothing to grab, the low-HP
// sink, the upper body's tilt and Bend Down On Attack (which looking down lets grow). So when Fallen goes on, this says each
// of those, and the second before every 100 ms, so the log shows which of them took it down.
void ClonePlayer::WatchFall(Adapter&, UObject* w, uint32_t now, float pitch, uint32_t buttons, bool locked) {
    if (!w) return;
    const auto d = [w](const char* n) { const double* p = Field<double>(w, n); return p ? float(*p) : std::nanf(""); };
    const auto b = [w](const char* n) { bool v = false; return GetBool(w, n, v) ? (v ? 1 : 0) : -1; };
    const auto step = [w]() { const FVector* v = Field<FVector>(w, "Movement Dislocation"); return v ? float(std::sqrt(v->x * v->x + v->y * v->y + v->z * v->z)) : std::nanf(""); };
    const auto crouch = [&b]() { const int v = b("Is Crouched??"); return v >= 0 ? v : b("Is Crouched"); };   // 26641406 on, then 24185754
    const float tonus = d("All Body Tonus") + d("Consciousness");
    if (now >= fallSnapAt_) {
        fallSnapAt_ = now + 100;
        fallHist_.push_back({now, d("Crouched Height"), d("Root Height Low HP"), pitch, step(), d("Health"), tonus, buttons, crouch(), b("Rest")});
        if (fallHist_.size() > 11) fallHist_.erase(fallHist_.begin());
    }
    bool fallen = false;
    if (!GetBool(w, "Fallen", fallen)) return;
    const bool rose = fallen && !wasFallen_;
    wasFallen_ = fallen;
    if (rose && clone::SelfFall(d("Health"))) ++selfFalls_;   // no blow took it down (the gauntlet's self_falls); before the log's cap
    if (!rose || fallsSaid_ >= 20) return;   // 20 a life at most: one on the ground getting up and falling again says enough
    ++fallsSaid_;
    const FVector* scale = Field<FVector>(w, "Character Scale (Set in BP)");
    const float sx = scale && scale->x > 0 ? float(scale->x) : 1.f;
    const float ch = d("Crouched Height");
    char guardNote[48];
    if (!balanceOn_) std::snprintf(guardNote, sizeof guardNote, "off");
    else if (balance_.sinceMs() > 1e8f) std::snprintf(guardNote, sizeof guardNote, "never held a step back");
    else std::snprintf(guardNote, sizeof guardNote, "held a step back %.1f s before", std::min(double(balance_.sinceMs()) / 1000.0, 999.0));
    HSM_LOG("%s: fell (the game's Fallen on) %.1f s into life %u: Crouched Height %.0f (/scale %.3f = %.0f; the game drops it at <= %.0f, Fallen Rate %.2f), "
            "Root Height %.0f, low-HP sink %.0f, Bend Down On Attack %.0f, upper tilt %.0f, Is Crouched %d, Rest %d, Dolphin Dive %d, armour lowering R %d L %d, Give Up %d, kneel falling R %d L %d, "
            "tonus+consciousness %.0f, health %.0f, constraint power %.2f, step %.0f, get up %.2f, grab R %.2f (found %d) L %.2f (found %d), guarding %d, "
            "camera pitch %.0f (locked %d), keys %x, Muscle Rate %.2f, balance_guard %s",
            Tag(), (now - cameAt_) / 1000.0, life_, ch, sx, ch / sx, 60 + 25 * std::clamp(d("Fallen Rate"), 0.f, 1.f), d("Fallen Rate"),
            d("Root Height"), d("Root Height Low HP"), d("Bend Down On Attack"), d("Upper Tilt Upright"), crouch(), b("Rest"), b("Dolphin Dive"),
            b("Putting Armor on R Hand Lower"), b("Putting Armor on L Hand Lower"), b("Give Up"),
            b("R Kneel Falling"), b("L Kneel Falling"), tonus, d("Health"), d("Root Linear Constraint Power"), step(), d("Get Up Rate"),
            d("Grab R Rate"), b("Grab R Found"), d("Grab L Rate"), b("Grab L Found"), b("Any_Guarding"), double(pitch), locked ? 1 : 0, buttons, d("Muscle Rate"),
            guardNote);
    std::string h;
    char one[120];
    for (const FallSnap& s : fallHist_) {
        std::snprintf(one, sizeof one, " | -%.1fs ch %.0f sink %.0f pitch %.0f step %.0f hp %.0f t+c %.0f keys %x crouch %d rest %d", (now - s.ms) / 1000.0, double(s.crouched),
                      double(s.sink), double(s.pitch), double(s.step), double(s.health), double(s.tonus), s.buttons, s.crouch, s.rest);
        h += one;
    }
    HSM_LOG("%s: fell: the second before%s", Tag(), h.c_str());
}

// The clone has looked: the life's score, and with look_log=1 a line.
void ClonePlayer::Looked(uint32_t now, const float* seen) {
    if (!replay_ || replay_->look().seq == loggedLook_) return;
    loggedLook_ = replay_->look().seq;
    score_.Look(seen, replay_->look(), float(now - lookedAt_));
    lookedAt_ = now;
    if (lookLog_) std::fputs(clone::LookLogLine(now - cameAt_, life_, side_, replay_->look(), db_.rows(), seen, replay_->buttons()).c_str(), lookLog_);
}

void ClonePlayer::NotMe() {
    if (!replay_ || !veto_ || !fighter_ || spawnAt_) return;   // a replay clone, alive and in the fight
    if (!replay_->playing()) { HSM_LOG("%s: not me: it is playing no move now (turning to face you, or nothing fits)", Tag()); return; }
    const clone::DriverLook& l = replay_->look();
    const std::string move = l.row < db_.rows() ? clone::MoveLabel(db_.row(l.row)) : std::string("?");
    uint32_t rows = l.row < db_.rows() ? veto_->Add(l.row) : 0;
    const bool full = veto_->full();
    if (replay_->rework().split && l.feetRow < db_.rows()) rows += veto_->Add(l.feetRow);   // its feet's move too
    replay_->Stop();
    if (!rows) {
        HSM_LOG("%s: not me: %s", Tag(), full || veto_->full() ? "half of what it plays is left out already, and no more can be; delete the .notme file beside the recording to start over"
                                                            : "that move was left out already");
        return;
    }
    bool wrote = false;
    const auto tmp = vetoPath_ + L".tmp-" + std::to_wstring(GetCurrentProcessId());
    if (FILE* f = _wfopen(tmp.c_str(), L"wb")) {
        const std::string text = veto_->Text();
        wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        wrote = std::fclose(f) == 0 && wrote &&
                MoveFileExW(tmp.c_str(), vetoPath_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!wrote) DeleteFileW(tmp.c_str());
    }
    HSM_LOG("%s: not me: the move it was playing (%s) is left out from now on; %zu moves are, %.1f%% of what it would play%s", Tag(), move.c_str(), veto_->moves(),
            100.0 * veto_->rows() / std::max(db_.LeftOutCount(clone::Out::Played), 1u), wrote ? "" : " (the .notme file could not be written: this lasts until the game closes)");
}

void ClonePlayer::Continue(const ClonePlayer& old) {
    life_ = old.life_;
    beaten_ = old.beaten_;
    blindSeed_ = old.blindSeed_;
    lockLogged_ = old.lockLogged_;
}

void ClonePlayer::Despawn(Adapter& a) {
    if (!fighter_) return;
    if (a.StillValid(fighter_, fighterIndex_)) { LetGo(a, fighter_); a.DestroyFighter(fighter_, fighterIndex_); }
    Forget();
    HSM_LOG("%s: out of the fight (menu)", Tag());
}

std::string ClonePlayer::Describe() const {
    if (!ready()) return "none";
    std::string s = name_ + (use_ == clone::BrainUse::Model ? ", model" : ", replay");
    if (fighter_) s += spawnAt_ ? ", down" : ", in the fight";
    else s += ", coming";
    return s;
}

void ClonePlayer::Tick(Adapter& a, bool mayFight, float dt, game::FightWatch& watch) {
    watching_ = false;
    if (!ready()) return;
    if (!mayFight) {   // left the level, or joined a Steam lobby
        if (fighter_) {
            if (a.StillValid(fighter_, fighterIndex_)) { LetGo(a, fighter_); a.DestroyFighter(fighter_, fighterIndex_); }
            Forget();
        }
        return;
    }
    UObject* me = a.PlayerWillie(0);
    if (!me) return;
    const uint32_t now = NowMs();
    if (fighter_ && !a.StillValid(fighter_, fighterIndex_)) Forget();
    if (!fighter_) { if (!a.IsDead(me)) Spawn(a, me, now); return; }
    UObject* w = fighter_;
    Duel(a, me, now);
    if (arming_ && int32_t(now - armLookAt_) >= 0 && !a.IsDead(w)) {
        armLookAt_ = now + 100;
        const uint32_t since = now - armFrom_;
        if (armourAt_ < 0) {
            std::vector<clone::ArmourPiece> pieces;
            if (a.ReadArmour(w, pieces) && !pieces.empty()) armourAt_ = since;
        }
        const clone::KitArmNow kit = clone::KitArm(since, Adapter::HandsEmpty(w), armourAt_);
        if (kit != clone::KitArmNow::Wait) arming_ = false;
        if (kit != clone::KitArmNow::Wait && since > clone::kArmLateMs) {   // the tester's evidence: a slow setup waited for
            if (armourAt_ >= 0)
                HSM_LOG("%s: weapon: waited %.1f s for its kit (its armour came on at %.1f s); its hands %s", Tag(), double(since) / 1000.0,
                        double(armourAt_) / 1000.0, kit == clone::KitArmNow::Armed ? "hold its kit's weapon" : "are empty");
            else
                HSM_LOG("%s: weapon: waited %.1f s for its kit (no armour came on); its hands %s", Tag(), double(since) / 1000.0,
                        kit == clone::KitArmNow::Armed ? "hold its kit's weapon" : "are empty");
        }
        if (kit == clone::KitArmNow::Wait) {
            // the game may still arm it
        } else if (cloneWeapon_ == clone::kCloneKit) {   // a kit that armed nobody: the weapon type its player fought with most
            if (kit == clone::KitArmNow::Empty && a.GiveWeapon(w, kitGroup_, 4))
                HSM_LOG("%s: weapon: its kit put nothing in its hands, so it is given a %s, the type its recording has the most play with "
                        "(clone_weapon= chooses another)", Tag(), clone::GroupName(kitGroup_));
        } else {
            const uint8_t g = clone::PickCloneGroup(cloneWeapon_, a.HeldWeaponType(me), had_, now);
            if (!g) HSM_LOG("%s: weapon: %s gives nothing it has moves for; it keeps its kit", Tag(), clone::CloneWeaponToken(cloneWeapon_));
            else if (a.GiveWeapon(w, g, 4)) HSM_LOG("%s: weapon: %s (%s)", Tag(), clone::GroupName(g), clone::CloneWeaponToken(cloneWeapon_));
        }
    }
    if (a.IsDead(w)) {   // the body stays a while, then the next one comes
        if (!spawnAt_) {
            LetGo(a, w); spawnAt_ = now + 8000;
            if (!a.IsDead(me)) ++beaten_;
            if (replay_) HSM_LOG("%s: down; this fight it turned to face you first %u times, and was hurt playing %u moves it then left alone", Tag(),
                                 replay_->turns(), replay_->hurtMoves());
            else HSM_LOG("%s: down", Tag());
            if (replay_ && replay_->chooser().on())
                HSM_LOG("%s: purpose: it gave up closing or fetching %u times this life (it got no nearer in %d s)", Tag(), replay_->chooser().gaveUp(), int(clone::kProgressMs / 1000));
            SayLife(youDown_ ? "it went down, after you did" : "it went down");
        }
        else if (now >= spawnAt_) { a.DestroyFighter(w, fighterIndex_); Forget(); }
        return;
    }
    UObject* foe = PickFoe(a, me, w, now);
    if (a.IsDead(foe)) {   // you down: said once, and the life goes on (its line comes when it ends)
        if (foe == me && lifeOpen_ && !youDown_) { youDown_ = true; HSM_LOG("%s: you went down; life %u of the clone goes on", Tag(), life_); }
        LetGo(a, w);
        return;
    }
    if (WantsEvents()) {   // its fight from its side: the one it fights is its foe
        watch.Hook();
        watch.Read(w, foe);
        watching_ = true;
    }
    if (modelBrain_) Play(a, *modelBrain_, watch, foe, w, now, dt);
    else Play(a, *replay_, watch, foe, w, now, dt);
}

void ClonePlayer::TickBody(Adapter& a, UObject* body, UObject* foe, float dt, game::FightWatch& watch) {
    watching_ = false;
    if (!ready()) return;
    const uint32_t now = NowMs();
    if (fighter_ && (fighter_ != body || !a.StillValid(fighter_, fighterIndex_))) Release(a, body ? "a new body" : "its body is gone");
    if (!body) return;
    if (!fighter_) {
        fighter_ = body; fighterIndex_ = ObjectIndex(body); downSaid_ = false; foe_ = nullptr;
        float yaw = float(a.ActorYaw(body)), pitch = 0;
        if (role_ == Role::Pilot) {
            // Your fighter's own mouse look and lock-on, put back by Release: Drive sets the first, and the game's lock-on would
            // turn the camera against the brain's (a remote fighter has it at 0, KeepRemoteFighter).
            kept_ = true;
            const double* sens = Field<double>(body, "Mouse Sesitivity");
            double* lock = Field<double>(body, "Lock on Strength");
            keptSensThere_ = sens != nullptr; keptSens_ = sens ? *sens : 1;
            keptInvert_ = false; GetBool(body, "Inverted?", keptInvert_);
            keptLockThere_ = lock != nullptr; keptLock_ = lock ? *lock : 0;
            BeginLife(body, now);
            if (lock) *lock = 0;
            a.ControlRotation(0, yaw, pitch);
        } else BeginLife(nullptr, now);
        ResetBrain(yaw);
        lookLogged_ = false; mouseLogged_ = false;
        HSM_LOG("%s: plays %s in %s, life %u", Tag(), name_.c_str(), role_ == Role::Pilot ? "your fighter" : "the hired fighter", life_);
    }
    if (a.IsDead(body)) {   // its body down: its life ends; the game decides what comes next
        if (!downSaid_) { downSaid_ = true; LetGo(a, body); HSM_LOG("%s: down", Tag()); SayLife(youDown_ ? "it went down, after its foe did" : "it went down"); }
        return;
    }
    if (foe != foe_) { foe_ = foe; foeIndex_ = foe ? ObjectIndex(foe) : -1; youDown_ = false; }
    if (!foe || a.IsDead(foe)) {   // no foe standing: it lets go and waits
        if (foe && lifeOpen_ && !youDown_) { youDown_ = true; HSM_LOG("%s: its foe went down; life %u goes on", Tag(), life_); }
        LetGo(a, body);
        return;
    }
    if (WantsEvents()) {   // as Tick: Fight for me and hired Fetches read their fight too (before 0.7.4 they never did)
        watch.Hook();
        watch.Read(body, foe);
        watching_ = true;
    }
    if (modelBrain_) Play(a, *modelBrain_, watch, foe, body, now, dt);
    else Play(a, *replay_, watch, foe, body, now, dt);
}

void ClonePlayer::Release(Adapter& a, const char* how) {
    if (!fighter_) return;
    const bool there = a.StillValid(fighter_, fighterIndex_);
    if (there) LetGo(a, fighter_);
    if (kept_ && there) {
        // The game's own settings first: a body the game has just spawned holds 0 until its Apply Settings runs (0.6.0 put
        // that 0 back, and the mouse no longer aimed). hsm_pilot.h MouseBack, LockBack.
        float gameSens = 0; bool gameInvert = false;
        const bool gameThere = a.MouseLook(gameSens, gameInvert);
        const clone::SettingBack sens = clone::MouseBack(gameThere, gameSens, keptSensThere_, keptSens_);
        const bool invert = sens.from == clone::SettingFrom::Game ? gameInvert : sens.from == clone::SettingFrom::Kept && keptInvert_;
        double gameLock = 0;
        const clone::SettingBack lock = clone::LockBack(a.LockOnStrength(gameLock), gameLock, keptLockThere_, keptLock_);
        const bool sensSet = a.SetFighterMouseLook(fighter_, float(sens.value), invert);
        double* lockField = Field<double>(fighter_, "Lock on Strength");
        if (lockField) *lockField = lock.value;
        HSM_LOG("%s: your fighter's mouse sensitivity %.2f%s (%s) and lock-on strength %.2f (%s) are back%s", Tag(), sens.value,
                invert ? " inverted" : "", clone::SettingFromText(sens.from), lock.value, clone::SettingFromText(lock.from),
                sensSet && lockField ? "" : sensSet ? "; this build has no lock-on field" : "; this build has no mouse field on a fighter");
    }
    kept_ = false;
    SayLife(how);
    Forget();
    downSaid_ = false; youDown_ = false;
    HSM_LOG("%s: let go of its body (%s)", Tag(), how);
}

}  // namespace fetch
