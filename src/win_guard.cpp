#include "win_guard.h"
#include "clone/hsm_clone_rules.h"
#include "log.h"
#include "ue/engine.h"
#include "ue/script_hook.h"

namespace fetch {
using namespace hsm::ue;

namespace {
constexpr const char* kOwner = "winguard";
struct State {
    bool hold = false;       // this tick's clone::StockWinNow is Hold
    hsm::clone::StockWin now = hsm::clone::StockWin::Pass;
    WinInputs in;
    void* me = nullptr;      // the player's fighter (Match Won (Player))
    bool passed = false;     // this level: a Win Match was let through (the line once)
    bool quietFailed = false;   // the fields were not there: the game's own win from then (the line once)
    bool tried = false;      // this level: the hook was asked for
    bool rule = false;       // HookScript holds the rule (it stays across levels)
    bool said = false;       // the missing-hook line, once
    unsigned blocked = 0;
    unsigned lost = 0;       // this level: clones whose Lose Match was stopped (it can come every tick: blocked, its DoOnce stays open)
    const void* clone = nullptr;
    const void* said_for = nullptr;   // the clone the line was last written for (once a life; the event can come often)
} g;
}  // namespace

void WinGuard::LevelLoaded() {
    g.tried = false;
    g.blocked = 0;
    g.lost = 0;
    g.said_for = nullptr;
    g.passed = false;
}

namespace {
const char* SettingName(hsm::clone::HoldWin s) {
    return s == hsm::clone::HoldWin::Off ? "0" : s == hsm::clone::HoldWin::Game ? "game" : "1";
}
// The game's Win Match without its screen: BP_HalfSwordGameMode.cpp:118 (build 26737211) sets these, then the win screen.
bool QuietWin(UObject* gameMode) {
    bool won = false;
    if (GetBool(gameMode, "Match Won", won) && won) return true;   // won already: Win Match itself does nothing then
    if (!SetBool(gameMode, "Match Won", true)) return false;
    SetBool(gameMode, "All Enemies Dead", true);
    const bool player = g.me && SetBool(static_cast<UObject*>(g.me), "Match Won (Player)", true);
    HSM_LOG("fetch: the clone is beaten: the level counts as won, quietly (no win screen, music or slow motion; hold_win=game gives "
            "the game's own%s)", player ? "" : "; the player's Match Won (Player) was not found");
    return true;
}
}  // namespace

bool WinGuard::holding() const { return g.hold; }

void WinGuard::Tick(const WinInputs& in, const void* clone, void* me) {
    g.clone = clone;
    g.me = me;
    g.in = in;
    g.now = hsm::clone::StockWinNow(in.setting, in.offline, in.freeModeFight, in.cloneDuel, in.beaten);
    const bool hold = g.now == hsm::clone::StockWin::Hold;
    if (hold != g.hold) {
        g.hold = hold;
        if (!hold && g.blocked) HSM_LOG("fetch: the game's own win is its own again (%u held back)", g.blocked);
    }
    if (!(g.now != hsm::clone::StockWin::Pass || clone) || g.tried) return;
    g.tried = true;
    if (!InstallScriptHook()) {
        if (!g.said) { g.said = true; HSM_LOG("fetch: the script VM hook is not available on this build; the game's own win is not held back"); }
        return;
    }
    int n = 0;
    if (!g.rule) {
        n = HookScript(kOwner, "BP_HalfSwordGameMode_C", "Win Match", [](ScriptCall& c) {
            using hsm::clone::StockWin;
            if (g.now == StockWin::Hold) {
                if (++g.blocked == 1) HSM_LOG("fetch: held back the game's own win: this fight's foe is Fetch's (hold_win=0 lets it through)");
                return true;
            }
            if (g.now == StockWin::Quiet && !g.quietFailed) {
                if (QuietWin(c.self())) return true;
                g.quietFailed = true;
                HSM_LOG("fetch: the GameMode has no Match Won on this build: the game's own win (screen and music) goes through");
            }
            if (!g.passed) {   // once a level: what the rule saw, so a win the player did not expect can be put down to its cause
                g.passed = true;
                const WinInputs& i = g.in;
                HSM_LOG("fetch: the game's own win goes through (hold_win=%s, offline %d, Free Mode fight %d, clone duel %d (its recording %s), "
                        "Fetch's foe beaten %d)", SettingName(i.setting), i.offline, i.freeModeFight, i.cloneDuel,
                        i.cloneReady ? "in" : "not in", i.beaten);
            }
            return false;
        });
        const int lose = HookScript(kOwner, "Willie_BP_C", "Event Lose Match", [](ScriptCall& c) {
            if (!hsm::clone::StopsLoseMatch(c.self(), g.clone)) return false;
            if (g.said_for != g.clone) {
                g.said_for = g.clone;
                ++g.lost;
                HSM_LOG("fetch: the clone is out of the fight: the game's own \"You lost\" for it is stopped (%u this level)", g.lost);
            }
            return true;
        });
        if (lose <= 0) HSM_LOG("fetch: this game build has no Event Lose Match; the game may say \"You lost\" when the clone is knocked out");
        g.rule = true;
    } else {
        n = ResolveScriptHooks();
    }
    if (n <= 0 && !g.said) { g.said = true; HSM_LOG("fetch: this game build has no Win Match (it is from before Steam build 26737211); nothing to hold back"); }
}

}  // namespace fetch
