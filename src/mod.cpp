// Worker thread: reads Fetch.ini and the clone's files, then, if there is anything to do, hooks the GameMode's tick. With
// recording, clones and the menu all off, the mod hooks nothing at all. The menu (;) changes the settings in game and writes
// them back to Fetch.ini.
#include <windows.h>
#include "clone_player.h"
#include "clone_style.h"
#include "clone/hsm_clone_gauntlet.h"
#include "clone/hsm_clone_merge.h"
#include "clone/hsm_clone_reload.h"
#include "clone/hsm_clone_rules.h"
#include "clone/hsm_fetch_menu.h"
#include "clone/hsm_online_menu.h"
#include "clone/hsm_online_photo.h"
#include "clone/hsm_pilot.h"
#include "hire.h"
#include "log.h"
#include "mod_link.h"
#include "online.h"
#include "paths.h"
#include "pilot.h"
#include "steam_lobby.h"
#include "win_guard.h"
#include "ui/clone_overlay.h"
#include "ui/fetch_menu.h"
#include "ui/gauntlet_hud.h"
#include "ui/life_card.h"
#include "ue/engine.h"
#include "ue/hook.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace fetch {
using namespace hsm;
using namespace hsm::ue;

namespace {
constexpr char kDefaultIni[] =
    "; Fetch: style clones (docs/CLONE.md). Clones only ever fight offline.\r\n"
    "[fetch]\r\n"
    "; record=1 writes how you fight to Clones/<name>.hsmclone next to the game, about 20 MB an hour.\r\n"
    "record=0\r\n"
    "; compress=1 packs the recording as it is written, to about a third of its size (55 MB an hour as it was). A Fetch before\r\n"
    "; 0.4.0 cannot play a packed recording: send the one in Clones/unpacked/, or make one with tools/hsmpack.py unblock.\r\n"
    "; compress=0 writes it as before. The menu's Pack old recordings packs those made before 0.4.0 (the originals are kept).\r\n"
    "compress=1\r\n"
    "; pack=1: when the game starts, each recording in Clones/ not packed already (compress=0, or before 0.4.0) is also packed\r\n"
    "; into a .hsmpack beside it, about a third of the size, to keep or send. The .hsmclone stays as it was. A Fetch with no\r\n"
    "; .hsmclone of that name plays the .hsmpack; an older Fetch cannot (unpack it: tools/hsmpack.py unpack).\r\n"
    "pack=0\r\n"
    "; record_clones=1 records your fight against a clone too. By default (from 0.7.4) nothing is recorded while a clone is in the\r\n"
    "; fight, so fighting a weaker clone does not water down your recording.\r\n"
    "record_clones=0\r\n"
    "; record_online=0 records nothing in a Steam lobby (a multiplayer fight). By default your own play there is recorded too.\r\n"
    "record_online=1\r\n"
    "; name= names that file (the menu's Record to sets it, and Rename renames it). Empty: your Steam name.\r\n"
    "name=\r\n"
    "; clone=<name>: offline, the clone in Clones/<name>.hsmmodel or .hsmclone joins each fight level. 1: the first there. 0: none.\r\n"
    "clone=0\r\n"
    "; reload=1: when the clone goes down, its recording is read again if it has grown (your own, recorded as you fight it), and\r\n"
    "; the next clone plays what you just did too. 0: it plays the recording as it was when it came in.\r\n"
    "reload=1\r\n"
    "; duel=0 keeps Free Mode's own fighters in the fight. By default it is one against one.\r\n"
    "duel=1\r\n"
    "; clone_target= picks whom the clone fights when other fighters are in (duel=0): player (you, as before), nearest (the nearest\r\n"
    ";   fighter standing), threat (the most dangerous to it now: near, facing it, armed) or weakest (the least health left). It\r\n"
    ";   turns to another only once that one has been clearly better for a second. Fetch.log says each time it turns.\r\n"
    "clone_target=player\r\n"
    "; brain=auto plays the recording (replay), Fetch's standard; a trained model only when there is no recording of that name.\r\n"
    "; brain=model asks for the model. Trained models are being phased out: they still load and play, and nothing new is for them.\r\n"
    "brain=auto\r\n"
    "; menu_key=; opens the Fetch menu in game: a letter, a digit, F1 to F12 or ;. Not P, the game's pause key. 0: no menu.\r\n"
    "menu_key=;\r\n"
    "; strikes=0 stops Fetch reading how each blow met skin or armour (the game's damage function, watched; it changes nothing).\r\n"
    "strikes=1\r\n"
    "; parries=0 stops Fetch reading each parry (the game's StopThatBlade, watched; it changes nothing).\r\n"
    "parries=1\r\n"
    "; clone_weapon=kit: the clone holds what its recording held. random: a weapon type it has moves for, new each time it comes in.\r\n"
    "; match: your weapon's type, when it has moves for it. Or one type: sword1h sword2h mace1h mace2h axe1h axe2h polearm.\r\n"
    "clone_weapon=kit\r\n"
    "; clone_build=player: the clone has its player's body, the Weight (Free Mode's build) its recording was made with, up to 2.0:\r\n"
    ";   its mass, how hard its hands hold its weapon, and the damage it takes are its player's. cut: cut to 0 to 1, as before 0.3.0.\r\n"
    "clone_build=player\r\n"
    "; hold_win=0 lets the game call a Free Mode fight won at once in a clone duel. By default Fetch holds\r\n"
    "; that win back until you have beaten one of its foes: the game gives it as soon as nobody but you is standing, which is\r\n"
    "; before the first foe comes in. Then the level counts as won quietly, without the win screen's music and slow motion.\r\n"
    ";   hold_win=game: the game's own win screen then, as before 0.5.2.\r\n"
    "hold_win=1\r\n"
    "; smooth_mouse=0 plays the clone's mouse as before: in lumps, a recorded sample (about 16 ms) at a time. By default each frame\r\n"
    "; gets its share, so at a high frame rate the clone's camera and weapon move every frame.\r\n"
    "smooth_mouse=1\r\n"
    "; crouch_fix=0 plays a recording's crouch keys as they are. By default the clone plays none (in this game they toggle, and one\r\n"
    "; held rests or dives it), and taps crouch to stand when the game has it crouched while it is up, so it does not crouch and fall.\r\n"
    "crouch_fix=1\r\n"
    "; balance_guard=0 lets the clone step any way at any time. By default, while its body is yanked far off its feet or sinks low,\r\n"
    "; it does not step the opposite way or run for a quarter second, so its legs come back under it and it does not fall.\r\n"
    "balance_guard=1\r\n"
    "; show_mind=1 shows the clone thinking while it fights: what it plays and why, the moments it weighed, what they cost.\r\n"
    "show_mind=0\r\n"
    "; mind_style=new: the overlay top right, with the foe on a half disc in front of the clone (0.6.1). old: 0.5.x's, on the left.\r\n"
    "mind_style=new\r\n"
    "; mind_key== shows or hides it in game (the = key): a letter, a digit, F1 to F12, ; or =. 0: no key.\r\n"
    "mind_key==\r\n"
    "; pilot_key=F8: Fetch fights for you: offline, a recording plays your own fighter against the clone, and a camera watches\r\n"
    "; (its keys below). The key again gives your fighter back. 0: no key.\r\n"
    "pilot_key=F8\r\n"
    "; The camera's keys while it fights for you: pilot_view_key first person or the orbit, pilot_target_key on its foe or on you,\r\n"
    "; pilot_free_key free flight with W A S D, Space and Ctrl (the wheel zooms). A letter, a digit, F1 to F12, ; or =. 0: no key.\r\n"
    "; pilot_free_key empty: X, or if X is one of the game's keys the first of Z J L O I U that is not. The menu's KEYS tab sets\r\n"
    "; these and every other Fetch key, and says when one is already the game's.\r\n"
    "pilot_view_key=V\r\n"
    "pilot_target_key=C\r\n"
    "pilot_free_key=\r\n"
    "; pilot_clone= the recording that plays you, a name in Clones/. Empty: your own.\r\n"
    "pilot_clone=\r\n"
    "; pilot_view=orbit: the view as it starts. first: your fighter's own view.\r\n"
    "pilot_view=orbit\r\n"
    "; pilot_rounds=off: while Fetch fights for you, you end each round yourself (hold G: the win, or giving up). next: it holds G\r\n"
    "; for you 2 s after a win, or after 10 s down, and starts the next round, fighting on. menu: the same, but the next-fight menu\r\n"
    "; stays up for you to pick. At the end of a run (the reward or the tavern) the menu is always yours.\r\n"
    "pilot_rounds=off\r\n"
    "; pilot_kit=1: in Free Mode, while Fetch fights for you (and in each lab gauntlet round), your fighter wears the recording's\r\n"
    "; armour and weapons, and gets your own back when it stops; your saved character never changes. Gear from a mod you do not\r\n"
    "; have becomes a stock piece of its slot and tier. 0: it fights in your own kit.\r\n"
    "pilot_kit=1\r\n"
    "; hire_fetch=1: offline, the Fencer's mercenaries for hire (Hire muscle) list one for each recording in Clones/, under\r\n"
    "; its name; hired, it fights at your side played by that recording. 0: the game's offers as they are.\r\n"
    "hire_fetch=1\r\n"
    "; life_card=1: for a few seconds after a life of the clone (or of Fetch fighting for you, or the hired Fetch) ends, a card\r\n"
    "; with its figures. 0: no card.\r\n"
    "life_card=1\r\n"
    "; menu_pause=1: offline, the game pauses while the Fetch menu is open. 0: it plays on.\r\n"
    "menu_pause=1\r\n"
    "; online_db=1: the menu's ONLINE tab: other players' recordings to get, and yours to share (fetch.dudiebug.net). 0: no tab,\r\n"
    "; and Fetch never goes online for it.\r\n"
    "online_db=1\r\n"
    "; look_log=1 writes each look of the replay clone to Fetch.looks.csv next to Fetch.log: what it saw and what it picked.\r\n"
    "look_log=0\r\n"
    "; blind_ab=<a setting of the rework, such as split>: each life of the clone has that setting on or off, as often one as the\r\n"
    "; other, and only Fetch.log says which (when the clone goes down). Say which lives felt more like the player, then look.\r\n"
    "blind_ab=\r\n"
    "; The rework of the replay clone (docs/CLONE.md, The rework). rework=1 (the default) turns on the parts recommended\r\n"
    "; together: clone_lock clone_loose weapon_gate leave_out foe_cut hold_swing split. rework=0 turns them off.\r\n"
    "; A part set by its own key wins either way, so rework=1 with split=0 is all of them but split.\r\n"
    "rework=1\r\n"
    "; clone_lock=1: with a guard up the clone's camera follows you by the game's own lock-on rule, as the player's did.\r\n"
    "; clone_loose=1: with empty hands the clone takes into account where the nearest weapon lies.\r\n"
    "; weapon_gate=1: it does not play a moment recorded with another weapon type than the one in its hand.\r\n"
    "; leave_out=1: it does not play the player running off with no foe reached, or waiting at a distance.\r\n"
    "; foe_cut=1: a move ends where the recording's foe became another fighter.\r\n"
    "; hold_swing=1: a swing under way is harder to cut short.\r\n"
    "; split=1: its feet and its weapon each pick their own moment of the recording.\r\n"
    "; keep_weapon=1 (on unless set to 0, with or without rework): a grab key plays only as you pressed it whole, and with\r\n"
    "; a weapon in hand only where you had one in hand as you pressed it: the clone throws, drops and sheathes as you did,\r\n"
    "; never by a cut of the recording, and never turns your pick-up into a throw.\r\n"
    "; event_looks=1 (on unless set to 0, with or without rework): it looks again at once when something happens.\r\n"
    "; Not part of rework=1, to try one at a time:\r\n"
    "; vote=0.5 (among the closest moments it takes the one most of them agree with; 0 to 4),\r\n"
    "; sharpness=0.25 (kinds of move that paid off in that kind of moment are picked a little more; 0 to 1; with rework=1\r\n"
    "; it is 0.25 unless set, from 0.7.4: set 0 to turn it off),\r\n"
    "; clone_purpose=1 (it has a purpose: closing, fighting, fetching a weapon, getting up, holding off or finishing,\r\n"
    "; taken from the moment that fits best and then kept to for a while, and it plays moments of that purpose),\r\n"
    "; sequence=1 (a kind of move the player rarely made after the one just played is picked a little less; 0 to 1),\r\n"
    "; phases=1 (a moment from another phase of the fight, fresh, even, ahead, behind or the foe down, is picked a little\r\n"
    "; less, so it fights as you did when ahead and when behind; 0 to 1),\r\n"
    "; habits=1 (a move you make far more often in one kind of moment than elsewhere, your signature, is picked a little\r\n"
    "; more there; 0 to 1). Fetch.log lists the habits it found as the clone loads.\r\n"
    "; feet_net=1: a small net learns, as the clone loads, which way your feet go next from where your foe is and how it moves;\r\n"
    "; footwork it thinks you would not do then is picked a little less (0 to 1; with split=1 it is the feet that lean). It\r\n"
    "; trains in a second or two on a long recording; Fetch.log says how long and how often it guesses your way right.\r\n"
    "; Part of rework=1 from 0.7.4-beta9 (1 unless set; set 0 to turn it off; blind_ab=feet_net tries it).\r\n"
    "; arena_edge=1: the clone looks round itself twice a second for walls, fences and drops; footwork that steps towards one\r\n"
    "; within 1.5 m is picked less, so it does not back into a wall (0 to 1; not part of rework=1). Fetch.log says what is near.\r\n"
    "; clone_path=1: with you far off and out of its sight (round a wall or a fence), the clone asks the game's own navigation\r\n"
    "; (the one its fighters walk by) for the way to you, and sees you as if you stood along that way, so it comes round by\r\n"
    "; your own moves for closing in instead of walking into the wall. Not part of rework=1. Fetch.log says when it does.\r\n"
    "; tip_aim=0.6: during a swing, the replay clone's camera turns a few degrees (8 at most) so its weapon's tip comes at your\r\n"
    "; head as the player's came at their foe's, stood where you stand: as near as the player's own came, never nearer (0 to 1;\r\n"
    "; with rework=1 it is 0.6 unless set, from 0.7.4: set 0 to turn it off). With clone_lock on it adds to the lock's turn.\r\n"
    "; foe_windup=1: the replay clone reads your wind-up (a hand raised, drawn back or thrust out) and answers it as its player\r\n"
    "; answered one, from recordings made with Fetch 0.7.1 or later (0 to 1; off unless set; blind_ab=foe_windup tries it).\r\n"
    "; anticipation=0.5: the replay clone minds your last 0.4 s too (closing in, a swing just made, your tip's way) and answers\r\n"
    "; it as its player answered the same, from any recording (0 to 1; with rework=1 it is 0.5 unless set, from 0.7.4-beta9;\r\n"
    "; 1 in beta6 to beta8; set 0 to turn it off; blind_ab=anticipation tries 0.5 against off).\r\n"
    "; rhythm=0.35: it minds the last 5 s of the fight too (both fighters' stamina going down or coming back, how much each\r\n"
    "; attacked, whether you came nearer, the damage each way) and plays moments its player was in after 5 s like those\r\n"
    "; (0 to 1; with rework=1 it is 0.35 unless set, from 0.7.4-beta9; 1 in beta6 to beta8; set 0 to turn it off;\r\n"
    "; blind_ab=rhythm tries 0.35 against off).\r\n"
    "; clone_intercept=1 (with rework and clone_intent): it counts you in reach by where you will be a swing's start from now,\r\n"
    "; so it swings as you rush in, not after. 0: by where you are, as before.\r\n"
    "; stay=0.5: how long the replay clone keeps to the move it is playing before it takes a better fit: lower keeps it on\r\n"
    "; longer, so a swing is played out (0.25 to 1; not set: 0.5, from 0.7.4; 0.75 before). blind_ab=stay tries 0.5 against 0.75.\r\n"
    "; clone_intent=1: it attacks as you did, in whole swings and on your clock: a swing is begun at its start and played to\r\n"
    "; its end (1.2 s at most; cut short at once if it is hurt), and in reach, once it has waited as long as you usually\r\n"
    "; did, a swing start is picked more and more, until it swings. With you down and near, its finishing blows are picked\r\n"
    "; more, as far as you finished a downed foe in the recording (not at all if you never did); clone_finish=0 leaves that out.\r\n"
    "; Fetch.log says what it found in the recording as it loads.\r\n"
    "; On unless set to 0 (0.6.2), with or without rework. blind_ab=clone_intent tries it against the clone without it.\r\n"
    "; intent_breaks=1 (on unless set to 0): a swing held to its end is let go when you go down or step well out of its reach.\r\n"
    "; axis_carry=1 (on unless set to 0): the clone's mouse goes no further in a frame than the game lets a mouse go (it held\r\n"
    "; yours to that as you recorded); at a low frame rate, what a frame cannot take is played on the next ones, not lost.\r\n"
    "; aim_overflow=1 (on unless set to 0, with axis_carry): while the clone aims, what a frame cannot take goes straight into\r\n"
    "; the game's aim target as the game would have put it there, so a fast swing reaches as far as yours did.\r\n"
    "; keep_guard=1 (on unless set to 0): where the clone cuts from a moment with its guard up to one that raises it again at\r\n"
    "; once, the guard is held over the cut, so the game sees no double press (a thrust you never made) and no let-go.\r\n"
    "; splice_guards=1 (on unless set to 0, with keep_guard): at a cut, no second guard press within 0.5 s of the last (a\r\n"
    "; thrust), no two-handed weapon let go by one hand just after a cut, and Swap Hands only from where you pressed it.\r\n"
    "; mouse_scale=1 (on unless set to 0): a recording made at more than one mouse sensitivity is matched at one of them.\r\n"
    "; combat_looks=1 (on unless set to 0): when the clone is grabbed, a hand of its gets stuck or blades meet, it looks again\r\n"
    "; at once, and lets go of a swing it was holding to its end.\r\n"
    "; swing_feet=1 (on unless set to 0, with split): while a swing is held to its end, the feet hold their move too, and\r\n"
    "; with any weapon, or none, the steps come from the swing's own moment, so the step and the swing are the pair you made.\r\n"
    "; Part of rework=1 from 0.7.4 (set 0 to turn one off; blind_ab= takes each):\r\n"
    "; recall_lives=1: a move the clone was hurt playing is picked a little less in its next lives too (less each life).\r\n"
    "; hands_vel=0.5: with split=1 the weapon's half also minds how the clone itself is moving (0 to 1).\r\n"
    "; reach_weights=1: where you stand, your head and your weapon's tip count more in what it matches on, and its own guard\r\n"
    "; and sprint less, so a player who guards or sprints a lot is not held in it out of reach.\r\n"
    "; combat_aware=1: it also matches on how you hold your weapon and how long it is, which way you face, and both fighters'\r\n"
    "; health and your stamina (from 0.7.4-beta6).\r\n"
    "; stamina_mgmt=1: its own stamina counts in what it matches on, so out of breath it plays what its player did out of\r\n"
    "; breath, and it does not push itself to swing then (from 0.7.4-beta6).\r\n"
    "; Not part of rework=1, to try one at a time (blind_ab= takes each):\r\n"
    "; std_weights=1: what it matches on is weighed by how much each thing varies in your recording.\r\n"
    "; situ_weights=1: in reach, with you down, or when it is hurt, what matters there counts more.\r\n"
    "; clone_seat=1: the clone's own fight is recorded too, to Clones/seat/<name>.seat.hsmclone (for study; never mixed into yours).\r\n"
    "; lab_gauntlet=40: for testing settings, not play. Offline in a fight, with the menu shut, the arrow keys Up Up Down Down Left\r\n"
    "; Right Left Right (each within 2 s) start that many rounds of Fetch fighting for you, one after another, each round's figures\r\n"
    "; going to Fetch.gauntlet.csv, with blind_ab= if set and the fight recorded to Clones/seat/. The code again, or pilot_key, stops\r\n"
    "; it. tools/lab_compare.py reads both. 0: the code does nothing.\r\n"
    "; notme_key=<a key, such as F7>: press it when the replay clone does something you would not. The move it is playing stops\r\n"
    "; and is never played again. The list is kept in Clones/<name>.notme; delete that file to take it all back. 0: no key.\r\n"
    "notme_key=0\r\n";

std::string ReadIni(const std::wstring& ini, const wchar_t* key, const wchar_t* fallback) {
    wchar_t w[256];
    const DWORD n = GetPrivateProfileStringW(L"fetch", key, fallback, w, 256, ini.c_str());
    const int len = WideCharToMultiByte(CP_UTF8, 0, w, int(n), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(len > 0 ? len : 0), '\0');
    if (len > 0) WideCharToMultiByte(CP_UTF8, 0, w, int(n), s.data(), len, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), w.data(), n);
    return w;
}

std::string Narrow(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The menu's change, kept for the next start. The rest of the file (comments, other keys) stays as the player left it.
void WriteIni(const wchar_t* key, const std::string& value) {
    if (!WritePrivateProfileStringW(L"fetch", key, Wide(value).c_str(), ModFilePath(L"Fetch.ini").c_str()))
        HSM_LOG("fetch: could not write %ls to Fetch.ini", key);
}

// The clones the menu offers: Clones/*.hsmmodel, *.hsmclone and *.hsmpack, by name, once each, in name order.
std::vector<std::string> ListClones() {
    std::vector<std::string> out;
    const std::wstring dir = ModFilePath(L"Clones\\");
    for (const wchar_t* pattern : {L"*.hsmmodel", L"*.hsmclone", L"*.hsmpack"}) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + pattern).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            const std::wstring file = d.cFileName;
            const std::string stem = Narrow(file.substr(0, file.find_last_of(L'.')));
            if (stem.empty()) continue;
            if (std::none_of(out.begin(), out.end(), [&](const std::string& o) { return clone::SameName(o, stem); })) out.push_back(stem);
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// The recordings the menu can record to and rename: Clones/*.hsmclone, by name, in name order.
std::vector<std::string> ListRecordings() {
    std::vector<std::string> out;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(ModFilePath(L"Clones\\*.hsmclone").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring file = d.cFileName;
        if (file.size() < 10 || _wcsicmp(file.c_str() + file.size() - 9, L".hsmclone") != 0) continue;   // not .hsmclone.old
        const std::string stem = Narrow(file.substr(0, file.size() - 9));
        if (!stem.empty()) out.push_back(stem);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

// Where the game's photos land: its photo mode writes HalfswordUE5/Screenshots/ (BPC_PhotoMode's folder, "../../../HalfswordUE5/
// Screenshots/" from the exe), a bare HighResShot Saved/Screenshots/<platform>/ beside the game or under %LOCALAPPDATA%.
// extra: the game's own custom photo folder when it has one (Adapter::PhotoFolder; relative to the exe), looked at first.
std::vector<std::wstring> ShotDirs(const std::wstring& extra) {
    std::vector<std::wstring> bases = {ModFilePath(L"..\\..\\Screenshots\\"), ModFilePath(L"..\\..\\Saved\\Screenshots\\")};
    if (!extra.empty()) {
        std::wstring e = extra;
        for (wchar_t& c : e) if (c == L'/') c = L'\\';
        if (e.back() != L'\\') e += L'\\';
        bases.insert(bases.begin(), e.size() > 1 && (e[1] == L':' || e[0] == L'\\') ? e : ModFilePath(e.c_str()));
    }
    wchar_t local[MAX_PATH];
    if (DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH); n && n < MAX_PATH) bases.push_back(std::wstring(local) + L"\\HalfSwordUE5\\Saved\\Screenshots\\");
    std::vector<std::wstring> dirs;
    for (const std::wstring& b : bases) {
        dirs.push_back(b);
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((b + L"*").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != L'.' && _wcsicmp(d.cFileName, L"thumbnails") != 0)
                dirs.push_back(b + d.cFileName + L"\\");
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    return dirs;
}
// The newest .png written after `after` in those (photo mode's thumbnails left out), its size and when it was written; empty: none yet.
std::wstring NewestShot(ULONGLONG after, uint64_t& size, ULONGLONG& written, const std::wstring& extra) {
    std::wstring best;
    ULONGLONG bestAt = after;
    for (const std::wstring& dir : ShotDirs(extra)) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + L"*.png").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            const ULONGLONG at = ULONGLONG(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime;
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && at > bestAt && !wcsstr(d.cFileName, L"_thumbnail")) {
                bestAt = at; best = dir + d.cFileName; size = uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow;
            }
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    written = bestAt;
    return best;
}
ULONGLONG FileTimeNow() {
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    return ULONGLONG(f.dwHighDateTime) << 32 | f.dwLowDateTime;
}

bool FileThere(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// The keyboard as the menu reads it: the OS key state, so it works while the game's own input is held off. Only while the
// game's window has the keyboard: keys typed into another window are not for it.
class Keys {
public:
    Keys() {
        for (int vk = 'A'; vk <= 'Z'; ++vk) Watch(vk);
        for (int vk = '0'; vk <= '9'; ++vk) Watch(vk);
        for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk) Watch(vk);
        for (int vk : {VK_BACK, VK_OEM_MINUS, VK_SUBTRACT, VK_SHIFT, VK_TAB, VK_CONTROL}) Watch(vk);
    }
    // The KEYS tab waits for a key: the first pressed this tick that Fetch can name (hsm_fetch_menu.h MenuKeyName), Esc or
    // Backspace. 0: none.
    int Captured() const {
        for (int vk = 1; vk < 256; ++vk)
            if (Pressed(vk) && (vk == VK_ESCAPE || vk == VK_BACK || clone::MenuKeyName(vk) != "?")) return vk;
        return 0;
    }
    void Poll() {
        DWORD pid = 0;
        HWND fg = GetForegroundWindow();
        const bool ours = fg && GetWindowThreadProcessId(fg, &pid) && pid == GetCurrentProcessId();
        was_ = now_;
        for (int vk : watched_) {
            if (vk <= 0 || vk >= 256) continue;
            const SHORT s = GetAsyncKeyState(vk);
            now_[size_t(vk)] = ours && (s & 0x8000);
            tapped_[size_t(vk)] = ours && (s & 1) && !now_[size_t(vk)];   // down and up again since the last tick
        }
    }
    void Watch(int vk) { if (vk > 0 && vk < 256 && std::find(watched_.begin(), watched_.end(), vk) == watched_.end()) watched_.push_back(vk); }
    bool Pressed(int vk) const { return vk > 0 && vk < 256 && ((now_[size_t(vk)] && !was_[size_t(vk)]) || tapped_[size_t(vk)]); }
    bool Held(int vk) const { return vk > 0 && vk < 256 && now_[size_t(vk)]; }
    // While a name is typed: the keys that make one this tick. Backspace held goes on erasing.
    std::vector<clone::TypeKey> Typed() {
        std::vector<clone::TypeKey> out;
        using K = clone::TypeKey;
        const bool shift = now_[VK_SHIFT], upper = shift != ((GetKeyState(VK_CAPITAL) & 1) != 0);
        for (int vk = 'A'; vk <= 'Z'; ++vk) if (Pressed(vk)) out.push_back({K::Char, char(upper ? vk : vk - 'A' + 'a')});
        for (int vk = '0'; vk <= '9'; ++vk) if (Pressed(vk) && !shift) out.push_back({K::Char, char(vk)});
        for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk) if (Pressed(vk)) out.push_back({K::Char, char('0' + vk - VK_NUMPAD0)});
        if (Pressed(VK_SPACE)) out.push_back({K::Char, ' '});
        if (Pressed(VK_OEM_MINUS)) out.push_back({K::Char, shift ? '_' : '-'});
        if (Pressed(VK_SUBTRACT)) out.push_back({K::Char, '-'});
        const ULONGLONG t = GetTickCount64();
        if (Pressed(VK_BACK)) { out.push_back({K::Back}); backAt_ = t + 450; }
        else if (now_[VK_BACK] && t >= backAt_) { out.push_back({K::Back}); backAt_ = t + 50; }
        if (Pressed(VK_RETURN)) out.push_back({K::Enter});
        if (Pressed(VK_ESCAPE)) out.push_back({K::Esc});
        return out;
    }
    clone::MenuKey Nav() const {
        if (Pressed(VK_UP) || Pressed('W')) return clone::MenuKey::Up;
        if (Pressed(VK_DOWN) || Pressed('S')) return clone::MenuKey::Down;
        if (Pressed(VK_LEFT) || Pressed('A')) return clone::MenuKey::Left;
        if (Pressed(VK_RIGHT) || Pressed('D')) return clone::MenuKey::Right;
        if (Pressed(VK_RETURN) || Pressed(VK_SPACE)) return clone::MenuKey::Enter;
        if (Pressed(VK_ESCAPE)) return clone::MenuKey::Close;
        if (Pressed(VK_TAB)) return now_[VK_SHIFT] ? clone::MenuKey::PrevTab : clone::MenuKey::NextTab;
        return clone::MenuKey::None;
    }
private:
    std::vector<int> watched_ = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, 'W', 'S', 'A', 'D', VK_RETURN, VK_SPACE, VK_ESCAPE};
    std::array<bool, 256> now_{}, was_{}, tapped_{};
    ULONGLONG backAt_ = 0;
};

// Config's keys in the KEYS tab's order (hsm_fetch_menu.h KeySlot).
int& KeyRef(Config& c, clone::KeySlot s) {
    switch (s) {
        case clone::KeySlot::Menu: return c.menuKey;
        case clone::KeySlot::Mind: return c.mindKey;
        case clone::KeySlot::NotMe: return c.notMeKey;
        case clone::KeySlot::Pilot: return c.pilotKey;
        case clone::KeySlot::View: return c.viewKey;
        case clone::KeySlot::Target: return c.targetKey;
        case clone::KeySlot::Free: break;
    }
    return c.freeKey;
}
clone::KeySet KeysOf(Config c) {
    clone::KeySet k{};
    for (int i = 0; i < clone::kKeySlots; ++i) k[size_t(i)] = KeyRef(c, clone::KeySlot(i));
    return k;
}

Config LoadConfig() {
    const std::wstring ini = ModFilePath(L"Fetch.ini");
    if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        HANDLE h = CreateFileW(ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) { DWORD wrote = 0; WriteFile(h, kDefaultIni, DWORD(sizeof kDefaultIni - 1), &wrote, nullptr); CloseHandle(h); }
    }
    Config c;
    c.record = ReadIni(ini, L"record", L"0") != "0";
    c.pack = ReadIni(ini, L"pack", L"0") != "0";
    c.compress = ReadIni(ini, L"compress", L"1") != "0";
    c.reload = ReadIni(ini, L"reload", L"1") != "0";
    c.name = ReadIni(ini, L"name", L"");
    c.clone = ReadIni(ini, L"clone", L"0");
    if (c.clone == "0") c.clone.clear();
    c.duel = ReadIni(ini, L"duel", L"1") != "0";
    {
        const std::string t = ReadIni(ini, L"clone_target", L"player");
        if (!clone::ParseTargetRule(t, c.target)) HSM_LOG("fetch: clone_target=%s is not one Fetch knows (player, nearest, threat, weakest); it fights you", t.c_str());
    }
    c.brain = clone::ParseBrain(ReadIni(ini, L"brain", L"auto"));
    c.strikes = ReadIni(ini, L"strikes", L"1") != "0";
    c.parries = ReadIni(ini, L"parries", L"1") != "0";
    c.holdWin = clone::ParseHoldWin(ReadIni(ini, L"hold_win", L"1"));
    c.recordClones = ReadIni(ini, L"record_clones", L"0") == "1";
    c.recordOnline = ReadIni(ini, L"record_online", L"1") != "0";
    const std::string weapon = ReadIni(ini, L"clone_weapon", L"kit");
    c.cloneWeapon = clone::ParseCloneWeapon(weapon);
    {
        const std::string b = clone::Lower(ReadIni(ini, L"clone_build", L"player"));
        c.cutBuild = b == "cut";
        if (b != "cut" && b != "player") HSM_LOG("fetch: clone_build=%s is not one Fetch knows (player, cut); the clone has its player's build", b.c_str());
    }
    if (c.cloneWeapon == 0xFF) { HSM_LOG("fetch: clone_weapon=%s is not one Fetch knows; the clone keeps its kit", weapon.c_str()); c.cloneWeapon = clone::kCloneKit; }
    c.showMind = ReadIni(ini, L"show_mind", L"0") == "1";
    c.mindOld = clone::Lower(ReadIni(ini, L"mind_style", L"new")) == "old";
    c.smoothMouse = ReadIni(ini, L"smooth_mouse", L"1") != "0";
    c.crouchFix = ReadIni(ini, L"crouch_fix", L"1") != "0";
    c.balanceGuard = ReadIni(ini, L"balance_guard", L"1") != "0";
    c.mouseScale = ReadIni(ini, L"mouse_scale", L"1") != "0";
    c.seat = ReadIni(ini, L"clone_seat", L"0") == "1";
    c.labGauntlet = clone::GauntletRounds(std::atoi(ReadIni(ini, L"lab_gauntlet", L"40").c_str()));
    c.rework = clone::ReadRework([&](const char* key) { return ReadIni(ini, std::wstring(key, key + std::strlen(key)).c_str(), L""); });
    c.blindAb = clone::Lower(ReadIni(ini, L"blind_ab", L""));
    if (c.blindAb == "0") c.blindAb.clear();
    c.lookLog = ReadIni(ini, L"look_log", L"0") == "1";
    const std::string key = ReadIni(ini, L"menu_key", L";");
    c.menuKey = clone::ParseMenuKey(key);
    const std::string fallback = clone::MenuKeyName(clone::kMenuKeyDefault);
    if (c.menuKey < 0) { HSM_LOG("fetch: menu_key=%s is not a key Fetch knows; the menu is on %s", key.c_str(), fallback.c_str()); c.menuKey = clone::kMenuKeyDefault; }
    else if (const char* why = clone::MenuKeyClash(c.menuKey)) {
        // pre6 wrote menu_key=P: P opened the game's pause menu instead, and the Fetch menu does not open over it
        HSM_LOG("fetch: menu_key=%s is %s; the menu is on %s, and Fetch.ini says so now", key.c_str(), why, fallback.c_str());
        c.menuKey = clone::kMenuKeyDefault;
        WriteIni(L"menu_key", fallback);
    }
    const std::string mind = ReadIni(ini, L"mind_key", L"=");
    c.mindKey = clone::ParseMenuKey(mind);
    if (c.mindKey < 0 || clone::MenuKeyClash(c.mindKey)) {
        HSM_LOG("fetch: mind_key=%s is not a key Fetch can use; the clone-thinking overlay is on =", mind.c_str());
        c.mindKey = clone::kMindKeyDefault;
    }
    if (c.mindKey && c.mindKey == c.menuKey) { HSM_LOG("fetch: mind_key is the menu's key; the overlay has no key (the menu's row still turns it on)"); c.mindKey = 0; }
    const std::string notMe = ReadIni(ini, L"notme_key", L"0");
    c.notMeKey = clone::ParseMenuKey(notMe);
    if (c.notMeKey < 0 || clone::MenuKeyClash(c.notMeKey) || (c.notMeKey && (c.notMeKey == c.menuKey || c.notMeKey == c.mindKey))) {
        HSM_LOG("fetch: notme_key=%s is not a key Fetch can use here (not one it knows, the game's pause key, or the menu's or the overlay's); no such key", notMe.c_str());
        c.notMeKey = 0;
    }
    const std::string pilot = ReadIni(ini, L"pilot_key", L"F8");
    c.pilotKey = clone::ParseMenuKey(pilot);
    if (const char* why = clone::PilotKeyClash(c.pilotKey, c.menuKey, c.mindKey, c.notMeKey)) {
        HSM_LOG("fetch: pilot_key=%s is %s; Fight for me has no key (the menu's row still starts it). Another key in Fetch.ini fixes it", pilot.c_str(), why);
        c.pilotKey = 0;
        c.pilotNoKey = pilot + " (" + why + ")";
    }
    {   // the camera's keys (0.7.1-beta2): Fetch's other keys are checked here, the game's once they are known (Mod::GameKeysRead)
        clone::KeySet taken = KeysOf(c);
        for (const clone::KeySlot s : {clone::KeySlot::View, clone::KeySlot::Target, clone::KeySlot::Free}) taken[size_t(s)] = 0;   // read in turn
        for (const clone::KeySlot s : {clone::KeySlot::View, clone::KeySlot::Target, clone::KeySlot::Free}) {
            const std::string ini_key = clone::KeyIni(s);
            const std::string v = ReadIni(ini, std::wstring(ini_key.begin(), ini_key.end()).c_str(), L"");
            if (s == clone::KeySlot::Free) c.freeKeySet = !v.empty();
            const int vk = v.empty() ? KeyRef(c, s) : clone::ParseMenuKey(v);
            if (const std::string why = clone::KeyClash(vk, s, taken, {}); !why.empty()) {
                HSM_LOG("fetch: %s=%s is %s; %s has no key (the menu's KEYS tab sets one)", ini_key.c_str(),
                        v.empty() ? clone::MenuKeyName(vk).c_str() : v.c_str(), why.c_str(), clone::KeyLabel(s));
                KeyRef(c, s) = 0;
            } else KeyRef(c, s) = vk;
            taken[size_t(s)] = KeyRef(c, s);
        }
    }
    c.pilotClone = ReadIni(ini, L"pilot_clone", L"");
    if (c.pilotClone == "0") c.pilotClone.clear();
    c.pilotView = clone::Lower(ReadIni(ini, L"pilot_view", L"orbit")) == "first" ? 1 : 0;
    {
        const std::string r = clone::Lower(ReadIni(ini, L"pilot_rounds", L"off"));
        c.pilotRounds = 0;
        for (uint8_t i = 0; i < clone::kPilotRoundsCount; ++i) if (r == clone::kPilotRounds[i]) c.pilotRounds = i;
    }
    c.pilotKit = ReadIni(ini, L"pilot_kit", L"1") != "0";
    c.hireFetch = ReadIni(ini, L"hire_fetch", L"1") != "0";
    c.lifeCard = ReadIni(ini, L"life_card", L"1") != "0";
    c.menuPause = ReadIni(ini, L"menu_pause", L"1") != "0";
    c.onlineDb = ReadIni(ini, L"online_db", L"1") != "0";
    c.onlineDbUrl = ReadIni(ini, L"online_db_url", L"");
    return c;
}

// Asked only once Steam is up, which SteamLobby::Up() says. Only the two calls for this one name, so nothing of Steam's is held.
std::string SteamName() {
    HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
    if (!steam) return {};
    auto friends = reinterpret_cast<void* (*)()>(reinterpret_cast<void*>(GetProcAddress(steam, "SteamAPI_SteamFriends_v017")));
    auto persona = reinterpret_cast<const char* (*)(void*)>(reinterpret_cast<void*>(GetProcAddress(steam, "SteamAPI_ISteamFriends_GetPersonaName")));
    void* f = friends ? friends() : nullptr;
    const char* n = f && persona ? persona(f) : nullptr;
    return n ? n : "";
}

class Mod {
public:
    explicit Mod(const Config& c) : cfg_(c) {
        keys_.Watch(cfg_.menuKey); keys_.Watch(cfg_.mindKey); keys_.Watch(cfg_.notMeKey); keys_.Watch(cfg_.pilotKey);
        keys_.Watch(cfg_.viewKey); keys_.Watch(cfg_.targetKey); keys_.Watch(cfg_.freeKey);
        for (int vk = VK_F1; vk <= VK_F12; ++vk) keys_.Watch(vk);   // the KEYS tab may take any key Fetch can name
        keys_.Watch(clone::kMenuKeyDefault); keys_.Watch(clone::kMindKeyDefault);
        hire_.Hook(adapter_);
        style_.SetRecordClones(cfg_.recordClones);
        style_.SetCrouchFix(cfg_.crouchFix);
        style_.SetPack(cfg_.compress);
        HSM_LOG("fetch: compress=%d: %s", cfg_.compress ? 1 : 0, cfg_.compress ? "recordings are packed as they are written" : "recordings are written as before 0.4.0");
        if (!cfg_.recordClones) HSM_LOG("fetch: record_clones=0: nothing is recorded while a clone is in the fight");
        if (!cfg_.recordOnline) HSM_LOG("fetch: record_online=0: nothing is recorded in a Steam lobby");
        if (cfg_.onlineDb) {
            db_ = std::make_unique<Online>(cfg_.onlineDbUrl, ModFilePath(L"Clones\\"));
            db_->Info();
        } else {
            menu_.SetOnlineTab(false);
            HSM_LOG("fetch: online_db=0: no ONLINE tab");
        }
    }
    SteamLobby lobby;
    // Worker thread, before the first tick.
    void LoadClone() { player_->Load(cfg_); }
    bool CloneReady() const { return player_->ready(); }

    void Tick(UObject* gameMode, float dt) {
        gameTickAt_ = GetTickCount64();
        LinkTick();
        const bool changed = gameMode != lastMode_;
        if (changed) { FlushReflectionCache(); cloneWatch_.ForgetLevel(); }   // the old level's classes are gone
        if (!adapter_.Resolve(gameMode)) return;
        if (changed) {
            lastMode_ = gameMode;
            level_ = ObjectName(OuterOf(OuterOf(gameMode)));   // GameMode -> PersistentLevel -> World
            fightLevel_ = clone::IsFighterLevel(level_, adapter_.FreeModeActive());
            game::FightWatch::LevelLoaded();   // the new level's fighter classes get the strike watch
            winGuard_.LevelLoaded();
            foeBeaten_ = false;
            HSM_LOG("fetch: level %s%s", level_.c_str(), fightLevel_ ? ", a fight level" : "");
            if (menu_.open()) CloseMenu();
            // pilot_rounds=: the round ended while it fought for you, so it fights the next one, if this level is a fight.
            pilotBack_ = pilot_.roundOver() && fightLevel_;
            pilotBackUntil_ = GetTickCount64() + kPilotBackMs;
            if (pilot_.roundOver() && !fightLevel_) HSM_LOG("pilot: rounds: no fight in this level: your fighter is yours");
            const bool gauntletRound = gauntlet_.on() && pilot_.roundOver();
            pilot_.Stop(adapter_, pilotBack_ ? "the next round's level" : "the level changed");
            if (gauntlet_.on()) {   // lab_gauntlet: the round's row, after Stop said the life a win leaves open
                if (gauntletRound) GauntletRow(clone::GauntletWhy::Round, !fightLevel_ ? "the next level is no fight" : nullptr);
                else StopGauntlet("the level changed before the round ended");
            }
            if (fightLevel_) GameKeysRead();
            hire_.LevelChanged(adapter_);
            if (clone::IsMenuLevel(level_)) adapter_.MenuInputBack();   // the menus' cursor, if the Fetch menu ever held the keys
        }
        adapter_.SetDestroyAware(true);
        adapter_.SetSubclassWeapons(true);
        lobby.Tick(GetTickCount64());
        const bool offline = lobby.Offline(), mayFight = fightLevel_ && offline;
        if (lobby.Up() && !offline != online_) { online_ = !offline; if (online_) Joined(); }
        SwapLoadedClone();
        const bool holdClone = ReloadTick();
        MergeDone();
        PackOldDone();
        DbTick();
        if (!named_ && (lobby.Up() || lobby.NoSteam())) {   // the game may start straight into a lobby
            named_ = true;
            mine_ = lobby.Up() ? SteamName() : std::string();
            if (mine_.empty()) mine_ = "player";
            name_ = cfg_.name.empty() ? mine_ : cfg_.name;
            if (!lobby.Up()) HSM_LOG("fetch: no Steam: your play is recorded as \"%s\" (name= in Fetch.ini sets it)", name_.c_str());
        }
        if (cfg_.record) {
            // Nothing until Steam says whose the play is (named_), and nothing in a lobby with record_online=0.
            // Nothing either while old recordings are packed: the one played into may be one of them.
            style_.Tick(adapter_, adapter_.PlayerWillie(0), player_->fighter(), fightLevel_, !offline,
                        !named_ || (!offline && !cfg_.recordOnline) || settings_.packing || pilot_.holds(), dt, name_);
        }
        // The clone stays out while its recording is read again (reload=): the next one comes from that.
        player_->Tick(adapter_, mayFight && !holdClone, dt, cloneWatch_);
        if (const uint32_t n = player_->beaten(); n != beatenSeen_) {
            if (n > beatenSeen_) {   // the player has beaten Fetch's foe: the win is theirs (fewer: another clone was chosen)
                if (!foeBeaten_ && winGuard_.holding())
                    HSM_LOG("fetch: Fetch's foe is beaten: the game's own win is let through from here in this level");
                foeBeaten_ = true;
            }
            beatenSeen_ = n;
        }
        WinInputs win;
        win.setting = cfg_.holdWin;
        win.offline = offline;
        win.freeModeFight = fightLevel_ && adapter_.FreeModeActive();
        win.cloneReady = player_->ready();
        win.cloneDuel = clone::CloneDuelFor(cfg_.duel, !cfg_.clone.empty(), win.cloneReady, loading_);
        win.beaten = foeBeaten_;
        winGuard_.Tick(win, offline ? player_->fighter() : nullptr, offline ? adapter_.PlayerWillie(0) : nullptr);
        if (!player_->watching()) cloneWatch_.Pause();
        MenuTick(offline);
        if (gauntlet_.on() && pilot_.on()) {
            UObject* me = adapter_.PlayerWillie(0);
            if (!pilot_.roundOver()) { if (me) gauntletMe_ = me; }
            else if (me && gauntletMe_ && me != gauntletMe_ && !adapter_.IsDead(me)) {
                // Free Mode Next Fight (Clean Up and Spawn Actors) spawned the next round's fighter in the same level.
                foeBeaten_ = false;
                GauntletRow(clone::GauntletWhy::Round, nullptr);
                if (gauntlet_.on()) { gauntletMe_ = me; StartPilot(offline, "the next round", true); }
            }
        }
        PilotTick(offline, dt);
        GauntletTick(offline, dt);
        hire_.Tick(adapter_, cfg_, name_, offline, fightLevel_, dt);
        settings_.hireStatus = hire_.Status();
        MindTick(offline);
        LifeCardTick();
        if (const interop::FetchState f = LinkState(); !(f == told_)) { told_ = f; Link().Write(f); }   // HSMMod leaves its keys at once
        adapter_.TickDeferredDestroys();
    }
    // While Fetch has the game paused (menu_pause=), the GameMode's tick stops: the menu runs from the widgets' own ticks
    // instead (they go on), at most once a frame, and only while the GameMode's has not run for a moment.
    void PausedTick() {
        if (!menuPaused_ && !photoOpen_) return;   // the game's photo mode pauses the game too
        const ULONGLONG now = GetTickCount64();
        if (now - gameTickAt_ < 100 || now - pausedTickAt_ < 15) return;
        pausedTickAt_ = now;
        LinkTick();
        lobby.Tick(now);
        DbTick();
        MenuTick(lobby.Offline());
        if (const interop::FetchState f = LinkState(); !(f == told_)) { told_ = f; Link().Write(f); }
    }
private:
    // What HSMMod is told. The menu counts as open for a moment after it shuts: the Enter that chose Close, or Esc, is still
    // down then, and HSMMod must not take that press for its chat key.
    static constexpr ULONGLONG kMenuTailMs = 300;
    interop::FetchState LinkState() const { return {menu_.open() || GetTickCount64() < menuTailUntil_, Typing()}; }
    bool OnWeb() const { return db_ && menu_.open() && menu_.tab() == clone::MenuTab::Online; }
    bool Typing() const { return menu_.typing() || menu_.capturing() || (OnWeb() && web_.typing()); }

    // The game's own keys (Adapter::GameKeys), read once they are there: the KEYS tab refuses them, and a Fetch key that is one
    // of them is said in the log. The free camera's default (X) moves to a key the game leaves free, if it is one of them.
    void GameKeysRead() {
        if (gameKeysRead_) return;
        std::string list;
        for (const auto& [action, key] : adapter_.GameKeys()) {
            const int vk = clone::GameKeyVk(key);
            if (!vk) continue;
            bool have = false;
            for (const clone::GameKey& g : gameKeys_) have = have || (g.vk == vk && g.action == action);
            if (have) continue;
            gameKeys_.push_back({action, vk});
            list += (list.empty() ? "" : ", ") + action + " " + clone::MenuKeyName(vk);
        }
        if (gameKeys_.empty()) return;   // not loaded yet: the next fight level or the menu tries again
        gameKeysRead_ = true;
        HSM_LOG("fetch: keys: the game's: %s", list.c_str());
        clone::KeySet keys = KeysOf(cfg_);
        for (int i = 0; i < clone::kKeySlots; ++i) {
            const auto s = clone::KeySlot(i);
            const std::string why = clone::KeyClash(keys[size_t(i)], s, keys, gameKeys_);
            if (why.rfind("the game's", 0) != 0) continue;
            if (s == clone::KeySlot::Free && !cfg_.freeKeySet) {
                for (int vk : clone::kFreeKeyFallbacks)
                    if (clone::KeyClash(vk, s, keys, gameKeys_).empty()) { keys[size_t(i)] = vk; break; }
                if (keys[size_t(i)] == cfg_.freeKey) keys[size_t(i)] = 0;
                HSM_LOG("fetch: keys: %s is %s; free flight is on %s", clone::MenuKeyName(cfg_.freeKey).c_str(), why.c_str(),
                        keys[size_t(i)] ? clone::MenuKeyName(keys[size_t(i)]).c_str() : "no key (the KEYS tab sets one)");
                cfg_.freeKey = keys[size_t(i)];
                keys_.Watch(cfg_.freeKey);
                continue;
            }
            HSM_LOG("fetch: keys: %s=%s is also %s: one press does both. The menu's KEYS tab changes it", clone::KeyIni(s),
                    clone::MenuKeyName(keys[size_t(i)]).c_str(), why.c_str());
        }
    }

    // The link page with HSMMod (mod_link.h): Fetch's half out and HSMMod's in, every tick, before anything else (a level that
    // will not resolve too, so the beat goes on). dt is real time: the game's own is slowed down with the fight.
    void LinkTick() {
        const ULONGLONG now = GetTickCount64();
        const uint32_t dtMs = linkAt_ ? uint32_t(std::min<ULONGLONG>(now - linkAt_, 60000)) : 0;
        linkAt_ = now;
        told_ = LinkState();
        Link().Tick(told_, dtMs);
        const bool live = Link().live();
        const interop::HsmState& h = Link().hsm();
        if (live && (!hsmLive_ || h.syncMode != hsmMode_)) {
            static constexpr const char* kModes[] = {"none yet", "owner", "host"};
            HSM_LOG("fetch: HSMMod is here (sync mode %s): in its lobbies the Fetch menu opens, and keys it plays again are not recorded twice",
                    kModes[size_t(h.syncMode) < 3 ? size_t(h.syncMode) : 0]);
        } else if (!live && hsmLive_) {
            HSM_LOG("fetch: HSMMod has gone quiet; in a Steam lobby the menu stays shut until it is back");
        }
        if (live && h.hostPlaysMine && !hostPlaysLogged_) {
            hostPlaysLogged_ = true;
            HSM_LOG("fetch: in this lobby the host's machine moves your fighter (HSMMod host sync); your keys are recorded as you press them");
        }
        hsmLive_ = live;
        hsmMode_ = h.syncMode;
    }

    // A Steam lobby joined: a menu or overlay key that is also one of HSMMod's says so.
    void Joined() {
        for (const auto& [name, vk] : {std::pair<const char*, int>{"menu_key", cfg_.menuKey}, {"mind_key", cfg_.mindKey}, {"notme_key", cfg_.notMeKey}, {"pilot_key", cfg_.pilotKey}})
            if (const char* why = clone::HsmModKeyClash(vk))
                HSM_LOG("fetch: %s=%s is also %s; in a lobby one press may do both. Another key in Fetch.ini avoids that", name,
                        clone::MenuKeyName(vk).c_str(), why);
    }

    // Offline as always. In a Steam lobby only with HSMMod on the link and not typing in its chat (interop::FetchMenuMayOpen):
    // HSMMod then leaves the menu's keys alone.
    void OpenMenu(bool offline) {
        UObject* me = adapter_.PlayerWillie(0);
        if (!interop::FetchMenuMayOpen(offline, Link().live(), Link().hsm())) {
            if (lobby.Up() && !Link().live() && !shutTold_) {
                shutTold_ = true;
                HSM_LOG("fetch: menu stays shut in this lobby: HSMMod 0.8.0-pre44 or newer is needed for it");
            }
            return;
        }
        if (clone::IsMenuLevel(level_) || !me || adapter_.IsDead(me) || adapter_.PauseMenuOpen()) return;
        if (!ui::MenuCanShow()) { HSM_LOG("fetch: menu: no HUD on screen yet"); return; }
        settings_.record = cfg_.record;
        settings_.clone = cfg_.clone;
        settings_.brain = uint8_t(cfg_.brain);
        settings_.duel = cfg_.duel;
        settings_.cloneWeapon = cfg_.cloneWeapon;
        settings_.showMind = cfg_.showMind;
        settings_.recordTo = cfg_.name;
        settings_.mine = mine_;
        settings_.online = !offline;
        settings_.pilot = pilot_.on();
        settings_.pilotClone = cfg_.pilotClone;
        settings_.pilotView = cfg_.pilotView;
        settings_.pilotRounds = cfg_.pilotRounds;
        settings_.pilotKit = cfg_.pilotKit;
        GameKeysRead();
        settings_.keys = KeysOf(cfg_);
        settings_.hireFetch = cfg_.hireFetch;
        settings_.hireStatus = hire_.Status();
        settings_.lifeCard = cfg_.lifeCard;
        settings_.menuPause = cfg_.menuPause;
        pilotWanted_ = false;
        lists_.clones = ListClones();
        lists_.recordings = ListRecordings();
        if (!settings_.packing) settings_.oldRecordings = int(game::OldRecordings().size());
        settings_.targetThere = FileThere(game::RecordingBase(name_) + L".hsmclone");
        menuNote_.clear();
        menu_.Open();
        adapter_.MenuCursor(true);   // the menu's keys do not reach the fighter, and the mouse clicks it
        if (offline && cfg_.menuPause && !adapter_.GamePaused()) {
            GameClock().Pause(GetTickCount64());
            adapter_.SetGamePaused(true);
            menuPaused_ = true;
        }
        HSM_LOG("fetch: menu open (%zu clones in Clones/)%s%s", lists_.clones.size(), offline ? "" : " in a Steam lobby: the clone rows are offline only",
                menuPaused_ ? "; the game is paused while it is open" : "");
    }

    // giveBack false: the game's own screen (the death screen) has taken the input mode, and keeps it.
    void CloseMenu(bool giveBack = true) {
        menu_.Close();
        menuTailUntil_ = GetTickCount64() + kMenuTailMs;
        if (giveBack) adapter_.MenuCursor(false);
        ui::MenuTick(false, {});
        const bool wasPaused = menuPaused_;
        if (menuPaused_) {
            menuPaused_ = false;
            adapter_.SetGamePaused(false);
            GameClock().Resume(GetTickCount64());
        }
        HSM_LOG("fetch: menu closed%s", wasPaused ? "; the game plays on" : "");
        if (pilotWanted_) { pilotWanted_ = false; StartPilot(lobby.Offline(), "the menu"); }
    }

    // Fetch fights for you (pilot_key=, the menu's Fight for me). by: what asked, for the log.
    // lab: the lab gauntlet's (Pilot::Start), with its rounds going on to the next.
    void StartPilot(bool offline, const char* by, bool lab = false) {
        clone::PilotAsk ask;
        ask.offline = offline;
        ask.fightLevel = fightLevel_;
        ask.menuOpen = menu_.open();
        UObject* me = adapter_.PlayerWillie(0);
        ask.youAlive = me && !adapter_.IsDead(me);
        ask.recording = RecordingThere(cfg_.pilotClone.empty() ? name_ : cfg_.pilotClone);
        clone::PilotWhy why = clone::PilotWhy::Ok;
        Config c = cfg_;
        if (lab) c.pilotRounds = uint8_t(clone::PilotRounds::Next);
        if (!pilot_.Start(adapter_, c, name_, ask, why, lab)) {
            if (why != clone::PilotWhy::Ok) HSM_LOG("pilot: cannot start (%s): %s", by, clone::PilotWhyText(why));
        } else {
            pilot_.SetMind(cfg_.showMind);
        }
        settings_.pilot = pilot_.on();
    }

    void PilotTick(bool offline, float dt) {
        if (pilotBack_ && !pilot_.on()) {   // pilot_rounds=: the next round, once your fighter is in
            UObject* me = adapter_.PlayerWillie(0);
            if (!offline || !fightLevel_ || GetTickCount64() > pilotBackUntil_) {
                pilotBack_ = false;
                HSM_LOG("pilot: rounds: the next round did not come in time: your fighter is yours");
            } else if (me && !adapter_.IsDead(me) && !menu_.open()) {
                pilotBack_ = false;
                StartPilot(offline, "the next round", gauntlet_.on());
            }
        }
        PilotKeys k;
        if (pilot_.on() && !menu_.open()) {
            k.v = keys_.Pressed(cfg_.viewKey);
            k.c = keys_.Pressed(cfg_.targetKey);
            k.f = keys_.Pressed(cfg_.freeKey);
            auto axis = [&](int plus, int minus) { return double(keys_.Held(plus)) - double(keys_.Held(minus)); };
            k.fly.fwd = axis('W', 'S');
            k.fly.right = axis('D', 'A');
            k.fly.up = axis(VK_SPACE, VK_CONTROL);
            k.fast = keys_.Held(VK_SHIFT);
        }
        pilot_.Tick(adapter_, lastMode_, adapter_.PlayerWillie(0), player_->fighter(), offline, fightLevel_, k, dt);
        settings_.pilot = pilot_.on() || pilotWanted_;
    }

    // The life card: for a few seconds after a life of any of Fetch's brains ends (life_card=).
    struct LifeSeen { const void* who = nullptr; uint32_t seq = 0; };
    void LifeSeenCheck(LifeSeen& seen, const void* who, const LifeResult* r, const char* title) {
        if (!r) { seen = {}; return; }
        if (seen.who != who) { seen.who = who; seen.seq = r->seq; return; }   // another brain: its old lives are not news
        if (r->seq == seen.seq) return;
        seen.seq = r->seq;
        if (!cfg_.lifeCard || r->seconds <= 0.f) return;
        char b[160];
        card_.title = std::string(title) + ", LIFE " + std::to_string(r->life);
        card_.who = r->who;
        std::snprintf(b, sizeof b, "%.0f s   dealt %.0f   taken %.0f", double(r->seconds), double(r->dealt), double(r->taken));
        card_.figures = b;
        std::snprintf(b, sizeof b, "armed %.0f%%   in reach %.0f%%   moves %u", double(r->armed) * 100.0, double(r->reach) * 100.0, r->moves);
        card_.shares = b;
        card_.how = r->how;
        cardUntil_ = GetTickCount64() + kCardMs;
    }
    void LifeCardTick() {
        LifeSeenCheck(cloneSeen_, player_.get(), player_->ready() ? &player_->lastLife() : nullptr, "THE CLONE");
        LifeSeenCheck(pilotSeen_, &pilot_, pilot_.lastLife(), "FETCH FOR YOU");
        LifeSeenCheck(hireSeen_, &hire_, hire_.lastLife(), "HIRED FETCH");
        ui::LifeCardTick(cfg_.lifeCard && !menu_.open() && GetTickCount64() < cardUntil_, card_);
        ui::GauntletHudTick(gauntlet_.on() && !menu_.open(), gauntlet_.on() ? gauntlet_.Status(cfg_.pilotKey ? clone::MenuKeyName(cfg_.pilotKey) : std::string()) : std::string());
    }

    // ---- lab_gauntlet (hsm_clone_gauntlet.h) ----
    static clone::GauntletLife GauntletLifeOf(const LifeResult& r) {
        clone::GauntletLife l;
        l.life = r.life; l.moves = r.moves; l.selfFalls = r.selfFalls; l.disarms = r.disarms; l.jolts = r.jolts; l.side = r.side;
        l.seconds = r.seconds; l.dealt = r.dealt; l.taken = r.taken; l.axisDropped = r.axisDropped;
        l.lockedShare = r.locked; l.reachShare = r.reach; l.pickCost = r.pickCost;
        return l;
    }
    // The pilot's lives said since the last look: a loss's when it goes down, a win's only once Stop has let go of its body.
    void GauntletDrain() { if (const LifeResult* r = pilot_.lastLife()) gauntletTally_.Add(GauntletLifeOf(*r)); }

    // The code, offline in a fight with the menu shut: on, or off again.
    void GauntletCode(bool offline) {
        if (!cfg_.labGauntlet || menu_.open() || Typing()) { if (menu_.open()) cheat_.Reset(); return; }
        const ULONGLONG now = GetTickCount64();
        bool got = false;
        for (const auto& [vk, arrow] : {std::pair<int, clone::Arrow>{VK_UP, clone::Arrow::Up}, {VK_DOWN, clone::Arrow::Down},
                                        {VK_LEFT, clone::Arrow::Left}, {VK_RIGHT, clone::Arrow::Right}})
            if (keys_.Pressed(vk)) got = cheat_.Feed(arrow, now) || got;
        if (!got) return;
        if (gauntlet_.on()) { StopGauntlet("the code again"); return; }
        StartGauntlet(offline);
    }

    void StartGauntlet(bool offline) {
        if (!offline || !fightLevel_) { HSM_LOG("lab_gauntlet: not here: it runs offline, in a fight"); return; }
        const std::string who = cfg_.pilotClone.empty() ? name_ : cfg_.pilotClone;
        if (!RecordingThere(who)) { HSM_LOG("lab_gauntlet: no recording of %s to fight with (pilot_clone= chooses one)", who.c_str()); return; }
        if (pilot_.on()) pilot_.Stop(adapter_, "the lab gauntlet takes over");
        SYSTEMTIME t{};
        GetLocalTime(&t);
        char run[32];
        std::snprintf(run, sizeof run, "%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        gauntletRun_ = run;
        const std::wstring path = ModFilePath(L"Fetch.gauntlet.csv");
        gauntletCsv_ = _wfopen(path.c_str(), L"ab");
        if (gauntletCsv_ && _ftelli64(gauntletCsv_) == 0) { const std::string h = clone::GauntletCsvHeader(); std::fwrite(h.data(), 1, h.size(), gauntletCsv_); }
        gauntlet_.Start(cfg_.labGauntlet);
        gauntletTally_.Reset();
        if (const LifeResult* r = pilot_.lastLife()) gauntletTally_.Skip(r->life);   // Fight for me's lives before: not the gauntlet's
        gauntletWatch_.Reset();
        gauntletMe_ = adapter_.PlayerWillie(0);
        pilotBack_ = false;
        StartPilot(offline, "the lab gauntlet", true);
        if (!pilot_.on()) { StopGauntlet("Fetch could not fight for you (the pilot line above says why)"); return; }
        HSM_LOG("lab_gauntlet: on (run %s): %u rounds of %s fighting for you, pilot_rounds=next, blind_ab=%s, clone_seat on (Clones/seat/); "
                "a row a round to Fetch.gauntlet.csv%s. %s or the code again stops it", run, gauntlet_.target(), who.c_str(),
                cfg_.blindAb.empty() ? "(none)" : cfg_.blindAb.c_str(), gauntletCsv_ ? "" : " (it could not be opened: the rows go to this log only)",
                cfg_.pilotKey ? clone::MenuKeyName(cfg_.pilotKey).c_str() : "the code");
    }

    // A round is over: the pilot let go (its open life said), the row written. last: why the gauntlet ends here too (null: it goes
    // on unless that was the last round).
    void GauntletRow(clone::GauntletWhy why, const char* last) {
        pilot_.Stop(adapter_, "the lab gauntlet's round ended", true);   // the next round's fighter wears the kit too
        GauntletDrain();
        const clone::GauntletRound r = gauntletTally_.Take(gauntlet_.current(), pilot_.roundWon());
        const std::string row = clone::GauntletCsvRow(gauntletRun_, r);
        if (gauntletCsv_) { std::fwrite(row.data(), 1, row.size(), gauntletCsv_); std::fflush(gauntletCsv_); }
        HSM_LOG("lab_gauntlet: round %u of %u (%s): %s, %u li%s, %.0f s, dealt %.1f took %.1f, self-falls %u, cam locked %.0f%%, moves %.0f ms",
                r.round, gauntlet_.target(), clone::GauntletWhyText(why), r.won ? "won" : "not won", r.lives, r.lives == 1 ? "fe" : "ves",
                double(r.seconds), double(r.dealt), double(r.taken), r.selfFalls, double(r.camLockPct), double(r.avgMoveMs));
        gauntletWatch_.Reset();
        if (gauntlet_.RoundDone()) { StopGauntlet("all its rounds are done"); return; }
        if (last) StopGauntlet(last);
    }

    // why: for the log. The round under way, if any, gets no row: it did not end.
    void StopGauntlet(const char* why) {
        if (!gauntlet_.on()) return;
        const uint32_t done = gauntlet_.done();
        gauntlet_.Stop();
        gauntletMe_ = nullptr;
        pilotBack_ = false;
        if (pilot_.on()) pilot_.Stop(adapter_, "the lab gauntlet stopped");
        pilot_.GiveKitBack(adapter_);   // the last round's fighter, still in the kit (its round's Stop left it on)
        if (gauntletCsv_) { std::fclose(gauntletCsv_); gauntletCsv_ = nullptr; }
        cheat_.Reset();
        settings_.pilot = pilot_.on();
        HSM_LOG("lab_gauntlet: off (%s): %u of %u rounds in Fetch.gauntlet.csv (run %s); your fighter is yours", why, done, gauntlet_.target(), gauntletRun_.c_str());
    }

    // Each tick while on: lives said, and the rounds' ends the level change does not bring (hsm_clone_gauntlet.h GauntletWatch).
    void GauntletTick(bool offline, float dt) {
        if (!gauntlet_.on()) return;
        if (!offline) { StopGauntlet("a Steam lobby"); return; }
        GauntletDrain();
        if (!pilot_.on() && !pilotBack_) { StopGauntlet("Fetch stopped fighting for you (the pilot lines above say why)"); return; }
        clone::GauntletSeen seen;
        seen.over = pilot_.on() && pilot_.roundOver();
        seen.runOver = pilot_.on() && pilot_.runOver();
        seen.paused = menu_.open() || menuPaused_ || adapter_.PauseMenuOpen() || !pilot_.on();   // between rounds: the next level's wait is pilotBack_'s
        const clone::GauntletStep st = gauntletWatch_.Step(seen, dt);
        if (st.what == clone::GauntletDo::Wait) return;
        GauntletRow(st.why, st.what == clone::GauntletDo::RowStop ? clone::GauntletWhyText(st.why) : nullptr);
    }

    // by: what turned it, to say in the log (null: the menu, which says so itself).
    void SetShowMind(bool on, const char* by) {
        cfg_.showMind = settings_.showMind = on;
        player_->SetMind(on);
        pilot_.SetMind(on);
        WriteIni(L"show_mind", on ? "1" : "0");
        mindAt_ = 0;
        if (by) HSM_LOG("fetch: the clone-thinking overlay is %s (%s, %s)", on ? "ON" : "OFF", by, clone::MenuKeyName(cfg_.mindKey).c_str());
    }

    // The overlay that shows the clone thinking: offline, while a clone fights, never over the menu. Five times a second.
    void MindTick(bool offline) {
        const ClonePlayer* brain = pilot_.brain() ? pilot_.brain() : player_.get();
        if (!cfg_.showMind || !offline || menu_.open() || !brain->inFight()) { ui::MindTick(false, mindView_); return; }
        const ULONGLONG now = GetTickCount64();
        if (now < mindAt_) return;
        mindAt_ = now + kMindEveryMs;
        const bool there = brain->Mind(mindView_);
        mindView_.oldStyle = cfg_.mindOld;
        mindView_.hideKey = cfg_.mindKey ? clone::MenuKeyName(cfg_.mindKey) : std::string();
        ui::MindTick(there, mindView_);
    }

    void MenuTick(bool offline) {
        if (!cfg_.menuKey && !cfg_.mindKey && !cfg_.notMeKey && !cfg_.pilotKey) return;
        keys_.Poll();
        if (photoOpen_) return;   // the game's photo mode has the keys (Take photo); the menu opens again when it closes
        if (menu_.capturing()) {   // the KEYS tab waits for a key: it has the keyboard
            if (const int vk = keys_.Captured()) Apply(menu_.Captured(vk, settings_, gameKeys_));
            return;
        }
        // Fetch fights for you, or gives your fighter back: not with the menu open (its row does it there).
        if (cfg_.pilotKey && !menu_.open() && !Typing() && keys_.Pressed(cfg_.pilotKey)) {
            pilotBack_ = false;
            if (gauntlet_.on()) StopGauntlet("pilot_key");
            else if (pilot_.on()) pilot_.Stop(adapter_, "its key");
            else StartPilot(offline, "its key");
        }
        GauntletCode(offline);   // lab_gauntlet's arrow-key code
        // "That is not me", offline, with no menu open.
        if (cfg_.notMeKey && offline && !menu_.open() && !Typing() && keys_.Pressed(cfg_.notMeKey)) player_->NotMe();
        // The overlay's key, offline, but not while a name is typed.
        if (cfg_.mindKey && offline && !Typing() && keys_.Pressed(cfg_.mindKey)) SetShowMind(!cfg_.showMind, "its key");
        if (!cfg_.menuKey) return;
        if (menu_.typing()) { for (const clone::TypeKey& k : keys_.Typed()) Apply(menu_.Type(k, settings_, lists_)); }   // the menu key is a letter too
        else if (OnWeb() && web_.typing()) { for (const clone::TypeKey& k : keys_.Typed()) WebAct(web_.Type(k)); }
        else if (keys_.Pressed(cfg_.menuKey)) { if (menu_.open()) CloseMenu(); else OpenMenu(offline); }
        else if (menu_.open()) {
            const clone::MenuKey k = keys_.Nav();
            if (OnWeb() && k != clone::MenuKey::NextTab && k != clone::MenuKey::PrevTab) {
                bool closes = false;
                WebAct(web_.Key(k, lists_.recordings, closes));
                if (closes) CloseMenu();
            } else {
                Apply(menu_.Key(k, settings_, lists_));
            }
        }
        if (OnWeb() != webOpen_) { webOpen_ = OnWeb(); if (webOpen_) WebOpened(); }
        if (!menu_.open()) return;
        settings_.online = !offline;   // a lobby joined or left with the menu open
        if (interop::FetchMenuMustClose(offline, Link().live(), Link().hsm())) {
            HSM_LOG("fetch: menu closes: %s", Link().live() ? "HSMMod's chat is open" : "no HSMMod in this Steam lobby");
            CloseMenu();
            return;
        }
        if (UObject* me = adapter_.PlayerWillie(0); !me || adapter_.IsDead(me)) { HSM_LOG("fetch: menu closes: your fighter is down"); CloseMenu(false); return; }
        if (!ui::MenuCanShow()) { HSM_LOG("fetch: menu closes: the HUD went"); CloseMenu(); return; }   // a level change, a death screen: the keys go back
        if (adapter_.PauseMenuOpen()) { HSM_LOG("fetch: menu closes: the game's pause menu is open"); CloseMenu(); return; }
        if (menuPaused_ && !offline) {   // a lobby joined with the menu open: other players must not freeze
            menuPaused_ = false;
            adapter_.SetGamePaused(false);
            GameClock().Resume(GetTickCount64());
            HSM_LOG("fetch: menu: a Steam lobby; the game plays on");
        }
        if (OnWeb()) WantPhotos();
        const ui::MenuClick click = ui::MenuTick(true, View());
        using K = ui::MenuClick::Kind;
        switch (click.kind) {
            case K::None: break;
            case K::Tab: Apply(menu_.ClickTab(clone::MenuTab(click.index))); break;
            case K::Row:
                if (OnWeb()) WebAct(web_.ClickLine(click.index, lists_.recordings));
                else Apply(menu_.ClickRow(click.index, settings_, lists_));
                break;
            case K::Tool: if (OnWeb()) WebAct(web_.ClickTool(click.index)); break;
            case K::Tile: if (OnWeb()) WebAct(web_.ClickTile(click.index)); break;
            case K::Item: Apply(menu_.ClickItem(click.index, settings_, lists_)); break;
            case K::MergeItem: Apply(menu_.ClickMergeItem(click.index, settings_, lists_)); break;
            case K::Close: Apply(menu_.ClickClose()); break;
            case K::Away: menu_.ClickAway(); web_.ClickAway(); break;
        }
    }

    // The online database (online_db=1): its answers, Keep it updated every hour, and the photo being taken.
    static constexpr ULONGLONG kAutoUpdateEveryMs = 3600 * 1000;
    void DbTick() {
        if (!db_) return;
        const ULONGLONG now = GetTickCount64();
        if (now >= autoAt_) { autoAt_ = now + kAutoUpdateEveryMs; db_->AutoUpdate(); }
        web_.Working(db_->Busy());
        OnlineResult r;
        while (db_->Poll(r)) DbResult(r);
        PhotoTick(now);
    }
    void WebOpened() {
        web_.SetShared(db_->SharedList());
        WebAct(web_.Opened());
        if (db_->SignedIn()) db_->Me();
    }
    void DbResult(OnlineResult& r) {
        using R = OnlineResult::Kind;
        switch (r.kind) {
            case R::Info: web_.SetInfo(r.info); break;
            case R::List: web_.SetCards(r.cards, r.more, listAppend_); break;
            case R::Me: web_.SetMe(r.me, true); web_.SetShared(db_->SharedList()); break;
            case R::SignedIn: web_.SetMe(r.me, r.ok); web_.WaitDone(); if (r.ok) db_->Me(); break;
            case R::SignedOut: web_.SetSignedIn(false); break;
            case R::Got: web_.Update(r.card); lists_.clones = ListClones(); lists_.recordings = ListRecordings(); break;
            case R::Liked: web_.Update(r.card); break;
            case R::Reported: break;
            case R::Removed: web_.Removed(r.card.id); web_.SetShared(db_->SharedList()); break;
            case R::Shared:
                web_.ShareDone();
                web_.SetShared(db_->SharedList());
                photoPng_.clear();
                listAppend_ = false;
                db_->List(web_.sort(), "", "", "", 0);
                break;
            case R::TrimAsk: web_.AskTrim(r.text); break;
            case R::Photo:
                if (!r.png.empty()) {
                    if (photos_.size() > 200) { photos_.clear(); askedPhotos_.clear(); }   // asked again as they are shown
                    photos_[r.id] = {askedPhotos_[r.id], r.png};
                }
                break;
            case R::AutoSet: web_.SetShared(db_->SharedList()); break;
            case R::Failed:
                web_.WaitDone();
                if (!r.sameAs.empty()) web_.SameAs(r.sameAs);
                break;
        }
        // What the player is told: the worker's words (a refusal word for word), not for the quiet ones.
        if (!r.text.empty() && r.kind != R::Photo && r.kind != R::TrimAsk && r.kind != R::Info && r.kind != R::List && r.kind != R::Me) web_.Say(r.text);
    }
    // The photos the tiles and the open card show: from the cache, else asked for once.
    void WantPhotos() {
        const clone::online::OnlinePage p = web_.Page(lists_.recordings, std::string());
        auto want = [&](const std::string& id, int64_t updated) {
            const auto had = photos_.find(id);
            if (had != photos_.end() && had->second.first == updated) return;
            const auto asked = askedPhotos_.find(id);
            if (asked != askedPhotos_.end() && asked->second == updated) return;
            askedPhotos_[id] = updated;
            db_->Photo(id, updated);
        };
        for (const clone::online::Tile& t : p.tiles) if (t.photo) want(t.id, t.updated);
        if (!p.photoId.empty()) want(p.photoId, p.photoUpdated);
    }
    void WebAct(clone::online::OnlineAct a) {
        using A = clone::online::OnlineAct;
        if (!db_ || a == A::None) return;
        const clone::online::Card& c = web_.card();
        switch (a) {
            case A::None: break;
            case A::List: listAppend_ = false; db_->List(web_.sort(), "", "", "", 0); break;
            case A::More: listAppend_ = true; db_->List(web_.sort(), "", "", "", web_.page()); break;
            case A::Open: break;
            case A::Get: web_.Say("Getting " + c.name + "..."); db_->Get(c); break;
            case A::Like: db_->Like(c.id, !c.liked); break;
            case A::Report: db_->Report(c.id, web_.reason()); break;
            case A::Share: case A::TrimYes: {
                const clone::online::ShareForm& f = web_.share();
                ShareRequest s;
                s.recording = f.recording; s.name = f.name; s.description = f.description; s.tags = f.tags;
                s.autoUpdate = f.autoUpdate; s.replace = f.replace; s.trimOk = a == A::TrimYes;
                if (f.photo) s.photo = photoPng_;
                web_.Say("Sharing " + f.name + "...");
                db_->Share(s);
                break;
            }
            case A::SignIn: web_.WaitSignIn(db_->SignIn()); break;
            case A::SignOut: db_->SignOut(); break;
            case A::Remove: db_->Remove(c.id); break;
            case A::AutoSet: db_->SetAutoUpdate(c.id, web_.autoOn()); break;
            case A::Photo: StartPhoto(); break;
            case A::Cancel: db_->Cancel(); web_.WaitDone(); break;
            case A::Me: web_.SetShared(db_->SharedList()); if (db_->SignedIn()) db_->Me(); break;
        }
    }
    // Take photo: the menu closes (and the game plays on: the game's photo mode does not open on a paused game, which is
    // why the old hidden-menu shot looked frozen) and the game's own photo mode opens, as its C key does. Each photo taken
    // there is the share's photo (the newest wins); the game keeps it in its gallery. When photo mode closes, the menu opens
    // again on the share form.
    static constexpr ULONGLONG kPhotoOpenWaitMs = 3000, kPhotoWriteWaitMs = 2000, kPhotoReopenMs = 3000, kPhotoPollMs = 250;
    void StartPhoto() {
        if (!lobby.Offline()) {   // in a Steam lobby HSMMod owns photo mode (its own rules, unpaused, matches only): C there
            web_.Say("Take photo works offline: take it before joining a lobby");
            HSM_LOG("online: photo: not in a Steam lobby (HSMMod owns the game's photo mode there)");
            return;
        }
        UObject* me = adapter_.PlayerWillie(0);
        const std::string folder = adapter_.PhotoFolder(me);
        photoDir_ = std::wstring(folder.begin(), folder.end());
        if (!folder.empty()) HSM_LOG("online: photo: the game's photo folder is its own: %s", folder.c_str());
        CloseMenu();
        if (!adapter_.OpenPhotoMode(me)) {
            HSM_LOG("online: photo: the game's photo mode would not open");
            OpenMenu(lobby.Offline());
            web_.Say("The game's photo mode would not open; the last photo stays");
            return;
        }
        const ULONGLONG now = GetTickCount64();
        photoOpen_ = true; photoSeen_ = false; photoGot_ = false; photoBad_ = false;
        photoAt_ = now; photoCheckAt_ = now + kPhotoPollMs; photoClosedAt_ = 0; photoReopenUntil_ = 0;
        shotAfter_ = FileTimeNow(); shotSize_ = 0;
        HSM_LOG("online: photo: the game's photo mode asked for; its shutter takes the share's photo");
    }
    void PhotoTick(ULONGLONG now) {
        if (photoReopenUntil_) {   // the menu again, once the HUD is back
            if (menu_.open() || now > photoReopenUntil_) {
                if (!menu_.open()) HSM_LOG("online: photo: the menu could not open again; %s with the menu key", photoGot_ ? "the photo is kept: share it" : "open it");
                photoReopenUntil_ = 0;
                return;
            }
            OpenMenu(lobby.Offline());
            if (menu_.open()) {
                web_.Say(photoGot_ ? "Photo taken"
                         : photoBad_ ? "The photo could not be read (not an 8-bit PNG?); take another"
                         : photoSeen_ ? "No photo was taken: Take photo, then the game's shutter" : "The game's photo mode did not open");
                photoReopenUntil_ = 0;
            }
            return;
        }
        if (!photoOpen_ || now < photoCheckAt_) return;
        photoCheckAt_ = now + kPhotoPollMs;
        uint64_t size = 0;
        ULONGLONG written = 0;
        const std::wstring f = NewestShot(shotAfter_, size, written, photoDir_);
        if (!f.empty() && size > 0 && size == shotSize_) TakeShot(f, size, written);   // written whole: its size held for a poll
        else shotSize_ = f.empty() ? 0 : size;
        bool open = false;
        if (adapter_.PhotoModeOpen(adapter_.PlayerWillie(0), open) && open) { photoSeen_ = true; photoClosedAt_ = 0; return; }
        if (!photoSeen_ && now - photoAt_ < kPhotoOpenWaitMs) return;   // the game opens it a moment after the call
        if (!photoClosedAt_) photoClosedAt_ = now;
        if (!f.empty() && now - photoClosedAt_ < kPhotoWriteWaitMs) return;   // a photo taken as it closed is still being written
        photoOpen_ = false;
        HSM_LOG("online: photo: photo mode %s; %s", photoSeen_ ? "closed" : "never opened", photoGot_ ? "a photo is kept for the share" : "no photo came");
        photoReopenUntil_ = now + kPhotoReopenMs;
    }
    void TakeShot(const std::wstring& f, uint64_t size, ULONGLONG written) {
        shotAfter_ = written;   // the next one must be newer
        shotSize_ = 0;
        std::string bytes;
        if (FILE* h = _wfopen(f.c_str(), L"rb")) {
            bytes.resize(size_t(size));
            bytes.resize(fread(bytes.data(), 1, bytes.size(), h));
            fclose(h);
        }
        std::string png = clone::online::ShotToPhoto(bytes);
        if (png.empty()) { photoBad_ = true; HSM_LOG("online: photo: %ls (%llu bytes) could not be read", f.c_str(), (unsigned long long)size); return; }
        photoPng_ = std::move(png);
        photoGot_ = true;
        web_.PhotoTaken();
        HSM_LOG("online: photo: taken from %ls (%zu bytes)", f.c_str(), photoPng_.size());
    }

    void Apply(clone::MenuChange c) {
        switch (c) {
            case clone::MenuChange::None: break;
            case clone::MenuChange::Record:
                cfg_.record = settings_.record;
                style_.SetOn(cfg_.record);
                WriteIni(L"record", cfg_.record ? "1" : "0");
                break;
            case clone::MenuChange::Clone:
                reloading_ = false;   // the menu's choice goes in at once, as ever
                cfg_.clone = settings_.clone;
                WriteIni(L"clone", cfg_.clone.empty() ? "0" : cfg_.clone);
                StartLoad();
                break;
            case clone::MenuChange::Brain:
                cfg_.brain = clone::BrainSetting(settings_.brain % 3);
                WriteIni(L"brain", clone::kBrainNames[settings_.brain % 3]);
                reloading_ = false;
                if (!cfg_.clone.empty()) StartLoad();
                break;
            case clone::MenuChange::Duel:
                cfg_.duel = settings_.duel;
                player_->SetDuel(cfg_.duel);
                WriteIni(L"duel", cfg_.duel ? "1" : "0");
                break;
            case clone::MenuChange::Respawn: player_->Despawn(adapter_); break;
            case clone::MenuChange::CloneWeapon:
                cfg_.cloneWeapon = settings_.cloneWeapon;
                player_->SetCloneWeapon(cfg_.cloneWeapon);
                WriteIni(L"clone_weapon", clone::CloneWeaponToken(cfg_.cloneWeapon));
                break;
            case clone::MenuChange::Closed: CloseMenu(); break;
            case clone::MenuChange::RecordTo: SetTarget(settings_.recordTo); break;
            case clone::MenuChange::Rename: RenameRecording(name_, settings_.renameTo); break;
            case clone::MenuChange::MergeMake: StartMerge(); break;
            case clone::MenuChange::ShowMind: SetShowMind(settings_.showMind, nullptr); break;
            case clone::MenuChange::PackOld: StartPackOld(); break;
            case clone::MenuChange::Pilot:
                if (!settings_.pilot) { pilotWanted_ = false; pilotBack_ = false; pilot_.Stop(adapter_, "the menu"); }
                else if (!pilot_.on()) { pilotWanted_ = true; menu_.Say("Fight for me starts when the menu closes"); }
                settings_.pilot = pilot_.on() || pilotWanted_;
                break;
            case clone::MenuChange::PilotClone:
                cfg_.pilotClone = settings_.pilotClone;
                WriteIni(L"pilot_clone", cfg_.pilotClone);
                break;
            case clone::MenuChange::PilotView:
                cfg_.pilotView = uint8_t(settings_.pilotView % 2);
                WriteIni(L"pilot_view", clone::kPilotViews[cfg_.pilotView]);
                break;
            case clone::MenuChange::KeySet: {
                if (settings_.keySet < 0 || settings_.keySet >= clone::kKeySlots) break;
                const auto s = clone::KeySlot(settings_.keySet);
                const int vk = settings_.keys[size_t(s)];
                KeyRef(cfg_, s) = vk;
                keys_.Watch(vk);
                if (s == clone::KeySlot::Free) cfg_.freeKeySet = true;
                if (s == clone::KeySlot::Pilot) cfg_.pilotNoKey.clear();
                const std::string ini_key = clone::KeyIni(s);
                WriteIni(std::wstring(ini_key.begin(), ini_key.end()).c_str(), vk ? clone::MenuKeyName(vk) : "0");
                HSM_LOG("fetch: keys: %s is on %s now", clone::KeyLabel(s), vk ? clone::MenuKeyName(vk).c_str() : "no key");
                break;
            }
            case clone::MenuChange::PilotRounds:
                cfg_.pilotRounds = uint8_t(settings_.pilotRounds % clone::kPilotRoundsCount);
                pilot_.SetRounds(cfg_.pilotRounds);
                WriteIni(L"pilot_rounds", clone::kPilotRounds[cfg_.pilotRounds]);
                break;
            case clone::MenuChange::PilotKit:
                cfg_.pilotKit = settings_.pilotKit;
                pilot_.SetKit(cfg_.pilotKit);
                WriteIni(L"pilot_kit", cfg_.pilotKit ? "1" : "0");
                break;
            case clone::MenuChange::HireFetch:
                cfg_.hireFetch = settings_.hireFetch;
                WriteIni(L"hire_fetch", cfg_.hireFetch ? "1" : "0");
                break;
            case clone::MenuChange::LifeCard:
                cfg_.lifeCard = settings_.lifeCard;
                WriteIni(L"life_card", cfg_.lifeCard ? "1" : "0");
                break;
            case clone::MenuChange::MenuPause:
                cfg_.menuPause = settings_.menuPause;
                WriteIni(L"menu_pause", cfg_.menuPause ? "1" : "0");
                break;
        }
        if (c != clone::MenuChange::None && c != clone::MenuChange::Closed) HSM_LOG("fetch: menu: %s is now %s", clone::MenuLabel(menu_.row()), clone::MenuValue(menu_.row(), settings_).c_str());
    }

    // Record to: the name play goes into from the next tick (empty: the player's own), kept in Fetch.ini name=.
    void SetTarget(const std::string& name) {
        cfg_.name = name;
        settings_.recordTo = name;
        WriteIni(L"name", name);
        name_ = name.empty() ? mine_ : name;
        style_.Retarget();
        settings_.targetThere = FileThere(game::RecordingBase(name_) + L".hsmclone");
        HSM_LOG("fetch: recording into Clones/%s.hsmclone%s", clone::FileStem(name_).c_str(), settings_.targetThere ? "" : " (a new file, made by the first fight)");
    }

    // Rename: the recording's file (and its model, if it has one), and the name inside it, which goes on its end. Not while play is
    // being kept into it. Record to and clone= follow it.
    void RenameRecording(const std::string& from, const std::string& to) {
        if (style_.live()) { menuNote_ = "Rename: not in the middle of a recorded fight"; return; }
        if (settings_.packing) { menuNote_ = "Rename: not while old recordings are packed"; return; }
        const std::wstring a = game::RecordingBase(from), b = game::RecordingBase(to);
        const bool sameFile = clone::SameName(clone::FileStem(from), clone::FileStem(to));   // only its case changes
        if (settings_.merging || loading_) { menuNote_ = "Wait for loading or merging to finish."; return; }
        std::vector<std::wstring> files;
        for (const wchar_t* ext : {L".hsmclone", L".hsmmodel", L".hsmmodel.bak", L".hsmpack", L".notme"}) {
            if (!sameFile && FileThere(b + ext)) { menuNote_ = "Rename: another file already uses that name."; return; }
            if (FileThere(a + ext)) files.emplace_back(ext);
        }
        if (files.empty() || files.front() != L".hsmclone") { menuNote_ = "Recording not found."; return; }
        style_.Retarget();
        size_t moved = 0;
        while (moved < files.size() && MoveFileW((a + files[moved]).c_str(), (b + files[moved]).c_str())) ++moved;
        if (moved != files.size() || !game::AppendNameBlock(b + L".hsmclone", to)) {
            bool restored = true;
            while (moved) {
                const auto& ext = files[--moved];
                if (!MoveFileW((b + ext).c_str(), (a + ext).c_str())) restored = false;
            }
            menuNote_ = restored ? "Rename failed. Kept the original filenames." : "Rename incomplete. Check both names in Clones.";
            HSM_LOG("fetch: %s", menuNote_.c_str());
            return;
        }
        HSM_LOG("fetch: renamed Clones/%s.hsmclone to %s.hsmclone", clone::FileStem(from).c_str(), clone::FileStem(to).c_str());
        SetTarget(to);
        if (!cfg_.clone.empty() && clone::SameName(clone::FileStem(cfg_.clone), clone::FileStem(from))) {
            cfg_.clone = settings_.clone = to;
            WriteIni(L"clone", to);
            reloading_ = false;
            StartLoad();
        }
        lists_.clones = ListClones();
        lists_.recordings = ListRecordings();
        menuNote_ = "Renamed " + from + " to " + to;
    }

    // Merge: the recordings picked, in that order, into a new clone of the name typed (hsm_clone_merge.h). Made on a thread of
    // its own, as the files can be big; it goes in as a part file and takes its name only when whole, so nothing is overwritten
    // and a half-made one is never a clone.
    void StartMerge() {
        if (settings_.merging) return;
        if (settings_.packing) { menuNote_ = "Merge: not while old recordings are packed"; return; }
        const std::vector<std::string> from = settings_.mergeFrom;
        const std::string name = settings_.mergeName;
        const std::wstring out = game::RecordingBase(name) + L".hsmclone";
        if (FileThere(out)) { menuNote_ = "Merge: there is a recording of that name already"; return; }
        for (const std::string& f : from)
            if (clone::SameName(f, clone::FileStem(name_))) { style_.Save(); break; }   // the play kept so far goes in too
        settings_.merging = true;
        mergeNote_.clear();
        mergeAt_.store(0, std::memory_order_relaxed);
        mergeDone_.store(false, std::memory_order_relaxed);
        mergeName_ = name;
        HSM_LOG("fetch: merging %zu recordings into Clones/%s.hsmclone", from.size(), clone::FileStem(name).c_str());
        const bool compress = cfg_.compress;
        merger_ = std::thread([this, from, name, out, compress] {
            clone::MergeResult r;
            std::vector<FILE*> files;
            std::vector<clone::MergeSource> in;
            for (const std::string& f : from) {
                FILE* h = _wfopen(ModFilePath((L"Clones\\" + Wide(f) + L".hsmclone").c_str()).c_str(), L"rb");
                if (!h) { r.why = f + " could not be read"; break; }
                files.push_back(h);
                const long long size = _fseeki64(h, 0, SEEK_END) == 0 ? _ftelli64(h) : -1;
                clone::MergeSource src;
                src.stem = f;
                src.size = uint64_t(size < 0 ? 0 : size);
                src.read = [h](uint64_t at, uint8_t* to, size_t n) {
                    return _fseeki64(h, (long long)at, SEEK_SET) == 0 && std::fread(to, 1, n, h) == n;
                };
                in.push_back(std::move(src));
            }
            if (in.size() == from.size()) {
                const std::wstring part = out + L".part";
                if (FILE* w = _wfopen(part.c_str(), L"wb")) {
                    // compress=1: packed as the recorder writes (Packed blocks); compress=0: as before.
                    const auto file = [w](const uint8_t* d, size_t n) { return std::fwrite(d, 1, n, w) == n; };
                    clone::PackStream packed(file);
                    const bool pack = compress;
                    r = clone::MergeFiles(in, name, [&](const uint8_t* d, size_t n) { return pack ? packed.Put(d, n) : file(d, n); },
                                          [this](bool writing, uint32_t i, uint32_t n) {
                                              mergeAt_.store(uint32_t(writing) << 31 | (i + 1) << 16 | n, std::memory_order_relaxed);
                                          });
                    if (r.ok && pack && !packed.Finish()) { r.ok = false; r.why = "the new file could not be written"; }
                    const bool closed = std::fclose(w) == 0;
                    if (r.ok && !closed) { r.ok = false; r.why = "the new file could not be written"; }
                    if (r.ok && !MoveFileW(part.c_str(), out.c_str())) { r.ok = false; r.why = "there is a recording of that name already"; }
                    if (!r.ok) DeleteFileW(part.c_str());
                } else {
                    r.why = "the new file could not be made";
                }
            }
            for (FILE* h : files) std::fclose(h);
            merged_ = std::move(r);
            mergeDone_.store(true, std::memory_order_release);
        });
    }

    void MergeDone() {
        if (!settings_.merging || !mergeDone_.load(std::memory_order_acquire)) return;
        merger_.join();
        settings_.merging = false;
        const clone::MergeResult& r = merged_;
        const std::string stem = clone::FileStem(mergeName_);
        if (r.ok) {
            std::string names;
            for (const std::string& n : r.names) names += (names.empty() ? "" : ", ") + n;
            HSM_LOG("fetch: made Clones/%s.hsmclone: %s of play, %llu rows, %.1f MB, from %s%s%s", stem.c_str(), clone::Clock(r.seconds).c_str(),
                    static_cast<unsigned long long>(r.rows), double(r.bytes) / (1024.0 * 1024.0), names.c_str(), r.why.empty() ? "" : ". ", r.why.c_str());
            mergeNote_ = "Made " + stem + ": " + clone::Clock(r.seconds) + " of play from " + std::to_string(r.used) +
                         (r.used < r.asked ? " of " + std::to_string(r.asked) : std::string()) + " recordings. Set it as the clone to fight";
        } else {
            HSM_LOG("fetch: merge into Clones/%s.hsmclone: not made: %s", stem.c_str(), r.why.c_str());
            mergeNote_ = "Merge: " + r.why;
        }
        lists_.clones = ListClones();
        lists_.recordings = ListRecordings();
    }

    // Pack old recordings (the menu): the recordings in Clones/ not packed, packed where they are on a thread of their own, the
    // originals moved to Clones/unpacked/ (game::PackOldRecordings). Not in the middle of a recorded fight; what is kept so far goes
    // in first, and the recorder keeps nothing until it is done.
    void StartPackOld() {
        if (settings_.packing || settings_.merging) return;
        if (style_.live()) { menuNote_ = "Pack: not in the middle of a recorded fight"; return; }
        style_.Save();
        const std::vector<std::string> names = game::OldRecordings();
        settings_.oldRecordings = int(names.size());
        if (names.empty()) { menuNote_ = "Pack: every recording in Clones is packed already"; return; }
        settings_.packing = true;
        settings_.packingAt = "1 of " + std::to_string(names.size());
        packDone_.store(false, std::memory_order_relaxed);
        packAt_.store(uint32_t(names.size()), std::memory_order_relaxed);
        HSM_LOG("fetch: packing %zu old recordings", names.size());
        packer_ = std::thread([this, names] {
            packed_ = game::PackOldRecordings(names, &packAt_);
            packDone_.store(true, std::memory_order_release);
        });
    }

    void PackOldDone() {
        if (!settings_.packing) return;
        if (!packDone_.load(std::memory_order_acquire)) {
            const uint32_t at = packAt_.load(std::memory_order_relaxed);
            settings_.packingAt = std::to_string(std::max(1u, at >> 16)) + " of " + std::to_string(at & 0xFFFF);
            return;
        }
        packer_.join();
        settings_.packing = false;
        const game::PackOldResult& r = packed_;
        char b[160];
        std::snprintf(b, sizeof b, "Packed %d recordings: %.0f MB now %.0f MB%s", r.packed, r.before, r.after,
                      r.skipped ? " (some were left as they were: Fetch.log says why)" : "; the originals are in Clones/unpacked");
        menuNote_ = b;
        settings_.oldRecordings = int(game::OldRecordings().size());
        lists_.clones = ListClones();
        lists_.recordings = ListRecordings();
    }

    // A clone or brain chosen in the menu is read on a thread of its own (a recording can be big) and goes in on a tick. A
    // choice made while one is read is read after it; only the last counts.
    void StartLoad() {
        if (loading_) { loadAgain_ = true; return; }
        loading_ = true;
        loadDone_.store(false, std::memory_order_relaxed);
        const Config c = cfg_;
        loader_ = std::thread([this, c] {
            auto p = std::make_unique<ClonePlayer>();
            if (!c.clone.empty()) p->Load(c);
            loaded_ = std::move(p);
            loadDone_.store(true, std::memory_order_release);
        });
    }

    void SwapLoadedClone() {
        if (!loading_ || !loadDone_.load(std::memory_order_acquire)) return;
        if (reloading_ && player_->inFight() && !loadAgain_) return;   // read again: in when this one's body has gone
        loader_.join();
        loading_ = false;
        if (loadAgain_) { loadAgain_ = false; loaded_.reset(); StartLoad(); return; }
        if (reloading_) {
            reloading_ = false;
            if (!loaded_->ready()) {   // refused (cut short, damaged): the one there plays on
                HSM_LOG("clone: reload: the recording could not be read again; the clone plays it as it was");
                loaded_.reset();
                return;
            }
            loaded_->Continue(*player_);
            HSM_LOG("clone: reload: read again (%.1f MB on disk, was %.1f MB); the next clone plays it", double(loaded_->fileBytes()) / 1e6,
                    double(player_->fileBytes()) / 1e6);
        }
        player_->Despawn(adapter_);
        player_ = std::move(loaded_);
        HSM_LOG("fetch: clone now %s", player_->Describe().c_str());
    }

    // reload=: once each time the clone goes down or leaves the fight, what the recorder holds is written, and the clone's
    // recording is read again when it has changed (hsm_clone_reload.h). True while that read keeps the next clone back.
    bool ReloadTick() {
        if (!cfg_.reload || !player_->ready() || player_->fileBytes() < 0) return false;
        if (reloadGate_.Edge(player_->between()) && !loading_ && !settings_.packing && !settings_.merging) {
            if (style_.on()) style_.Save();   // the fight that just ended goes in first
            const long long now = game::FileBytes(player_->file());
            if (clone::WorthReload(player_->fileBytes(), now)) {
                HSM_LOG("clone: reload: its recording is %.1f MB now, %.1f MB when it was read; reading it again while the next one waits",
                        double(now) / 1e6, double(player_->fileBytes()) / 1e6);
                reloading_ = true;
                StartLoad();
            }
        }
        return reloading_ && loading_ && !player_->inFight();
    }

    ui::MenuView View() const {
        ui::MenuView v;
        v.key = clone::MenuKeyName(cfg_.menuKey);
        v.typing = menu_.typing();
        v.paused = menuPaused_;
        v.page = menu_.Page(settings_, lists_, cfg_.pilotKey ? clone::MenuKeyName(cfg_.pilotKey) : std::string(), cfg_.pilotNoKey);
        if (OnWeb()) {
            v.web = true;
            v.online = web_.Page(lists_.recordings, db_->Progress());
            v.photos = &photos_;
            v.page.note = web_.note();
            v.typing = web_.typing();
            return v;
        }
        if (v.page.note.empty()) {
            std::string merging;
            if (settings_.merging) {
                char m[96];
                const uint32_t at = mergeAt_.load(std::memory_order_relaxed);
                std::snprintf(m, sizeof m, "Merging: %s %u of %u...", at >> 31 ? "writing" : "reading", at >> 16 & 0x7FFF, at & 0xFFFF);
                merging = m;
            }
            v.page.note = !menuNote_.empty() ? menuNote_ : !merging.empty() ? merging : mergeNote_;
        }
        char b[192];
        if (!cfg_.record) v.status[0] = "Recording: off";
        else if (pilot_.holds()) v.status[0] = "Recording: held while Fetch fights for you";
        else if (!style_.on()) v.status[0] = "Recording: stopped (Fetch.log says why)";
        else {
            std::snprintf(b, sizeof b, "Recording%s into %s: %s kept, %.1f MB", style_.live() ? " now" : " (waiting for a fight)",
                          clone::FileStem(name_).c_str(), clone::Clock(style_.seconds()).c_str(), double(style_.bytes()) / (1024.0 * 1024.0));
            v.status[0] = b;
        }
        v.status[1] = "Clone: " + (loading_ ? std::string("loading...") : player_->Describe());
        if (pilot_.on()) v.status[1] += "   Fight for me: " + pilot_.Describe();
        const LifeResult& l = player_->lastLife();
        if (l.seq == 0) v.status[2] = "Last life: none yet";
        else {
            std::snprintf(b, sizeof b, "Last life %u: %.0f s, dealt %.0f, taken %.0f, armed %.0f%%, %u moves", l.life, double(l.seconds), double(l.dealt),
                          double(l.taken), double(l.armed) * 100.0, l.moves);
            v.status[2] = b;
        }
        return v;
    }

    Config cfg_;
    game::Adapter adapter_;
    game::StyleRecorder style_;
    std::unique_ptr<ClonePlayer> player_ = std::make_unique<ClonePlayer>();
    std::unique_ptr<ClonePlayer> loaded_;          // the loader thread's, until SwapLoadedClone takes it
    // The clone's own fight, for its brain to hear. The Mod holds it, not the ClonePlayer: its hook outlives a swap.
    game::FightWatch cloneWatch_{[this](const clone::FightEvent& e) { player_->Event(e); }, [this] { return player_->watching(); }};
    std::thread loader_;
    std::atomic<bool> loadDone_{false};
    bool loading_ = false, loadAgain_ = false;
    bool reloading_ = false;              // the load running is reload='s: it goes in between lives, and goes on from the one there
    clone::ReloadGate reloadGate_;
    clone::Menu menu_;
    clone::MenuSettings settings_;
    static constexpr ULONGLONG kMindEveryMs = 200;
    ULONGLONG mindAt_ = 0;          // MindTick: when the overlay is drawn next
    ui::MindView mindView_;
    clone::MenuLists lists_;
    Keys keys_;
    Pilot pilot_;
    Hire hire_;
    bool pilotWanted_ = false;          // the menu's Fight for me: it starts as the menu closes
    std::vector<clone::GameKey> gameKeys_;   // the game's own keys (GameKeysRead), for the KEYS tab
    bool gameKeysRead_ = false;
    clone::CheatCode cheat_;            // lab_gauntlet: the arrow-key code
    clone::Gauntlet gauntlet_;
    clone::GauntletTally gauntletTally_;
    clone::GauntletWatch gauntletWatch_;
    std::string gauntletRun_;           // its start time, the CSV's run column
    FILE* gauntletCsv_ = nullptr;       // Fetch.gauntlet.csv while it runs
    bool pilotBack_ = false;            // pilot_rounds=: it starts again once the next round's fighter is in
    uint64_t pilotBackUntil_ = 0;
    static constexpr uint64_t kPilotBackMs = 120000;   // ...or not at all, if no fighter comes in this long after the level
    bool menuPaused_ = false;           // Fetch paused the game as the menu opened (menu_pause=)
    ULONGLONG gameTickAt_ = 0, pausedTickAt_ = 0;
    static constexpr ULONGLONG kCardMs = 8000;
    ui::LifeCardView card_;
    ULONGLONG cardUntil_ = 0;
    LifeSeen cloneSeen_, pilotSeen_, hireSeen_;
    UObject* lastMode_ = nullptr;
    std::string level_, name_, mine_;   // name_: the recording play goes into; mine_: the player's own (Steam) name
    bool named_ = false;
    bool online_ = false;               // in a Steam lobby, as the last tick saw it (Joined)
    // The online database (online_db=1; null without it), its tab, and the photos it shows: id -> (updated, PNG).
    std::unique_ptr<Online> db_;
    clone::online::OnlineMenu web_;
    bool webOpen_ = false, listAppend_ = false;
    ULONGLONG autoAt_ = 0;
    std::map<std::string, std::pair<int64_t, std::string>> photos_;
    std::map<std::string, int64_t> askedPhotos_;
    std::string photoPng_;              // the photo taken for the next Share
    // Take photo (the game's photo mode): open, seen open, a photo got; when asked, polled, closed, and the menu's reopening.
    bool photoOpen_ = false, photoSeen_ = false, photoGot_ = false, photoBad_ = false;
    std::wstring photoDir_;             // the game's custom photo folder, if it has one
    ULONGLONG photoAt_ = 0, photoCheckAt_ = 0, photoClosedAt_ = 0, photoReopenUntil_ = 0;
    ULONGLONG shotAfter_ = 0;
    uint64_t shotSize_ = 0;
    // The link with HSMMod: when it was last ticked, Fetch's half as last written, and what the log has said of HSMMod.
    ULONGLONG linkAt_ = 0, menuTailUntil_ = 0;
    interop::FetchState told_;
    bool hsmLive_ = false, hostPlaysLogged_ = false, shutTold_ = false;
    interop::SyncMode hsmMode_ = interop::SyncMode::None;
    std::string menuNote_;              // what the last Rename came to
    // The Merge page's merge, on a thread of its own (StartMerge), until MergeDone takes its result.
    std::thread merger_;
    std::thread packer_;                // Pack old recordings (StartPackOld), until PackOldDone takes its result
    std::atomic<bool> packDone_{false};
    std::atomic<uint32_t> packAt_{0};   // the one it is on << 16 | of how many
    game::PackOldResult packed_;
    std::atomic<bool> mergeDone_{false};
    std::atomic<uint32_t> mergeAt_{0};  // writing << 31 | the source it is on << 16 | of how many
    clone::MergeResult merged_;
    std::string mergeName_, mergeNote_; // mergeNote_: what the last merge came to
    bool fightLevel_ = false;
    UObject* gauntletMe_ = nullptr;
    WinGuard winGuard_;
    bool foeBeaten_ = false;      // this level: the player has beaten a clone (clone::HoldsStockWin)
    uint32_t beatenSeen_ = 0;
};

Mod* g_mod = nullptr;   // never deleted: the process exit outlives the game's objects
UClass* g_gameModeClass = nullptr;
constexpr const char* kGameModeClass = "BP_HalfSwordGameMode_C";
// Other mods may patch ProcessEvent as the game starts, and two patches at once can tear it. Nothing here is needed before the
// first fight, so this one goes after they are done.
constexpr DWORD kHookDelayMs = 20000;
}  // namespace

DWORD WINAPI Main(void*) {
    LogInit();
    HSM_LOG("Fetch loaded (8.0.0)");
    const Config cfg = LoadConfig();
    if (cfg.pack) game::StartPacking();
    game::FightWatch::SetStrikes(cfg.strikes);
    if (!cfg.strikes) HSM_LOG("fetch: strikes=0: no Strike events");
    game::FightWatch::SetParries(cfg.parries);
    if (!cfg.parries) HSM_LOG("fetch: parries=0: no Parried events");
    const bool menu = cfg.menuKey != 0 || cfg.pilotKey != 0 || cfg.hireFetch;
    if (!cfg.record && cfg.clone.empty() && !menu) { HSM_LOG("fetch: record=0, clone=0 and menu_key=0: nothing to do, nothing hooked"); return 0; }
    Mod* mod = new Mod(cfg);
    if (!cfg.clone.empty()) mod->LoadClone();
    if (!cfg.record && !mod->CloneReady() && !menu) { HSM_LOG("fetch: no clone to fight, record=0 and menu_key=0: nothing hooked"); return 0; }
    if (!Init()) { HSM_LOG("fetch: this game build is not supported; the game continues unmodified"); return 0; }
    Link().Map();   // before the first tick, and kept: HSMMod may look for it any time
    const bool steam = mod->lobby.Start();
    g_mod = mod;
    HookFunctionsMatching([](const std::string& n) { return n == "ReceiveTick"; }, [](UObject* obj, UFunction* fn, void* params) {
        if (!g_gameModeClass) {
            UClass* c = ClassOf(obj);
            if (!SameNameAscii(ObjectName(reinterpret_cast<UObject*>(c)), kGameModeClass)) return false;
            g_gameModeClass = c;
        }
        if (ClassOf(obj) != g_gameModeClass) return false;
        float dt = 0.f;
        if (FProperty* p = FindProperty(fn, "DeltaSeconds")) std::memcpy(&dt, static_cast<uint8_t*>(params) + PropertyOffset(p), sizeof dt);
        if (!(dt > 0.f && dt < 1.f)) dt = 1.f / 60.f;
        g_mod->Tick(obj, dt);
        return false;
    });
    // The menu while Fetch has the game paused (menu_pause=): widgets tick on through a pause, the GameMode does not.
    // Also with online_db=: the game's photo mode (Take photo) pauses the game while Fetch waits for its photo.
    if (cfg.menuPause || cfg.onlineDb) HookFunctionsMatching([](const std::string& n) { return n == "Tick"; }, [](UObject*, UFunction*, void*) {
        if (g_mod) g_mod->PausedTick();
        return false;
    });
    Sleep(kHookDelayMs);
    if (!InstallProcessEventHook()) { HSM_LOG("fetch: no hook; the game continues unmodified"); return 0; }
    HSM_LOG("fetch: started");
    if (!steam) mod->lobby.KeepTrying();
    return 0;
}

}  // namespace fetch

// engine.cpp logs a refused call with its stack; Fetch only says what was refused.
namespace hsm { void LogCallStack(const char* what) { HSM_LOG("%s", what); } }
