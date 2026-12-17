# Style clones

Fetch, named after the double of a living person in Irish folklore, lets a player record how they fight, share one file, and let anyone
fight that style offline. The clone replays the recording: it finds the moment of the player's own play that fits and plays what followed. It has nothing to do with the Adaptive Rival mod and uses none of its code, data or design. It is a mod of
its own: it needs no other mod, and does not care what else is installed. With HSMMod, the multiplayer mod, it records your play in
its lobbies too, and with HSMMod 0.8.0-pre44 or newer the two share a small link so that the Fetch menu works there
([Playing with HSMMod](#playing-with-hsmmod)).

The in-game checks in `docs/HUMAN_TESTING.md` are still to be done for this version.

## Install

Copy `dsound.dll` next to the game exe (`HalfswordUE5/Binaries/Win64`). On Proton, add it to the launch options, beside any override
you already have:

```
WINEDLLOVERRIDES="dsound=n,b" %command%
```

The first start writes `Fetch.ini` next to the exe and logs to `Fetch.log`. This mod used to be called DarkSword: a `DarkSword.ini` is ignored, so copy any settings across. With `record=0`, `clone=0` and `menu_key=0` it hooks nothing.

| Key under `[fetch]` | Meaning |
|---|---|
| `record=1` | Writes how you fight to `Clones/<name>.hsmclone`, about 20 MB an hour (55 MB with `compress=0`). Later sessions add to the same file. |
| `compress=1` | On by default (0.4.0 on). The recording is packed as it is written, to about a third of its size. A Fetch before 0.4.0 cannot play such a recording: give it an unpacked copy ([Packed recordings](#packed-recordings)). `0`: written as before. |
| `pack=1` | When the game starts, each `Clones/*.hsmclone` not packed already is also packed into a `.hsmpack` beside it, about a third of the size, to keep or send. The `.hsmclone` stays as it was. [Packed recordings](#packed-recordings). |
| `record_clones=0` | From 0.7.4 the default: nothing is kept while a clone is in the fight, so fighting a weaker clone does not water down your recording. `1`: your fight against a clone (yours or anyone's) is recorded too, as against any foe (the default from pre13 to 0.7.3; an INI written then keeps `1`). |
| `record_online=1` | Your own play in a Steam lobby (a multiplayer fight) is recorded too (pre14 on). `0`: nothing is kept in a lobby, as before pre14. |
| `name=` | The file's name. Empty: your Steam name. The menu's "Record to" sets it, and "Rename this recording" changes it. |
| `clone=<name>` | Offline, the clone called `<name>` in `Clones/` joins each fight level, 5 m ahead of you. `1`: the first one there. `0`: none. |
| `reload=1` | On by default. When the clone goes down, Fetch writes what it has recorded, and if the clone's recording has grown since it was read (your own, recorded as you fight it), reads it again while the body lies there. The next clone plays what you just did too. `0`: it plays the recording as it was when it came in. [Read again between lives](#read-again-between-lives). |
| `duel=0` | Keeps Free Mode's own fighters in the fight. By default they are removed while a clone is in. |
| `clone_target=player` | With `duel=0`, whom the clone fights: `player`, `nearest`, `threat` or `weakest` (below, "Whom it fights"). |
| `brain=auto` | `auto` plays the recording (replay), Fetch's standard; a trained model (`.hsmmodel`) only when there is no recording of that name. `model` asks for the model. [Trained models](#trained-models-being-phased-out) are being phased out. |
| `menu_key=;` | The key that opens the Fetch menu in game: a letter, a digit 1 to 9, F1 to F12 or `;`. `0`: no menu. P (the game's pause key) and W, A, S, D (the menu's own keys) are refused, and `;` is used and written back. |
| `hold_win=1` | Holds back the game's own win in a clone duel, then gives it quietly once you have beaten the clone (Half Sword's builds, below). `game`: the game's own win screen then, as before 0.5.2. `0` lets it through. |
| `strikes=1` | Reads how each blow met skin or armour (below). `0` turns it off. It only watches the game's damage function and changes nothing. |
| `parries=1` | Reads each parry (below). `0` turns it off. It only watches the game's parry function and changes nothing. |
| `clone_weapon=kit` | What the clone holds when it comes in. `kit`: what its recording held. `random`: a weapon type it has moves for, new each time. `match`: your weapon's type, if it has moves for it. Or one type: `sword1h`, `sword2h`, `mace1h`, `mace2h`, `axe1h`, `axe2h`, `polearm`. |
| `clone_build=player` | The clone's body: `player` gives it its player's build, the Weight its recording was made with, up to 2.0 ([The clone's body](#the-clones-body)). `cut`: cut to 0 to 1, as up to 0.2.x. |
| `smooth_mouse=1` | Each frame plays its share of the clone's recorded mouse, so at a high frame rate its camera and weapon move every frame. `0` plays it as before: a whole recorded sample (about 16 ms) at a time, so some frames get none of it and the next gets it twice. Replay and model alike. |
| `crouch_fix=1` | Game builds 26641406 on (Crouch Hold toggles; held past 0.2 s it rests or dives the fighter): the clone plays no recorded crouch key, and taps crouch once to stand when the game has it crouched or resting while it is up (three tries, then 5 s apart). Build 24185754: a Crouch Hold held 2 s or more while the player stood (or lay on the ground) is not played, and the recorder lets go of a Crouch Hold the game has not crouched for in 0.5 s. The file is not changed. `0`: crouch keys played as recorded. |
| `balance_guard=1` | From 0.7.4, a mitigation: the falls it targets also came with the clone's tonus and consciousness already down, so it is not shown to be the whole cause, and its thresholds were chosen against logged falls, not read from the game. When the clone's body is first yanked far off its feet (Movement Dislocation over 30) or sinks low (Crouched Height under 65 of its scale), and for a quarter second from then (once each time, so a body that stays low is not held), it does not step the opposite way of its last step (forward against back, left against right) or run, so its legs come back under it. Clips changing several times a second could reverse its steps under a heavy two-hander's swing until its knees gave. Fallen or crouched, nothing changes. `Fetch.log` says per life how often (`balance_guard: ...`). `0`: off. |
| `show_mind=0` | `1` shows the clone thinking while it fights (below). The menu's "Show the clone thinking" and the `=` key set it. |
| `mind_key==` | The key that shows or hides it in game: `=` by default, or a letter, a digit, F1 to F12 or `;`. `0`: no key. |
| `mind_style=new` | The clone-thinking panel top right, with the foe on a half disc (0.6.1). `old`: 0.5.x's panel on the left, with the match map. |
| `pilot_key=F8` | Offline, in a fight: Fetch fights for you, and the same key gives your fighter back ([Fetch fights for you](#fetch-fights-for-you-f8), 0.6.0). A letter, a digit, F1 to F12 or `;`; not P, the menu's key, `mind_key` or `notme_key`. A key it cannot use is named in `Fetch.log` with the key it clashes with, and on the menu's Fight for me row. `0`: no key (the menu's Fight for me still works). |
| `pilot_view_key=V`, `pilot_target_key=C`, `pilot_free_key=` (X) | The camera's keys while Fetch fights for you (0.7.1-beta2): first person or the orbit, on its foe or on you, free flight. Free flight was on F before, which is the game's slow-motion key. The same kinds of keys as `pilot_key`; `0`: no key. If `pilot_free_key` is empty or not in `Fetch.ini` and X turns out to be one of the game's keys, free flight moves to the first of Z, J, L, O, I, U that is free, and `Fetch.log` says so. The menu's KEYS tab sets all of these. |
| `pilot_clone=` | The recording that fights in your body, a name in `Clones/`. Empty: your own. |
| `pilot_view=orbit` | The view as Fetch takes over: `orbit` watches from outside, `first` stays in your fighter's head. |
| `pilot_rounds=off` | While Fetch fights for you, what happens as a round ends ([Rounds](#rounds-while-fetch-fights-for-you), 0.7.1): `off`, you hold G yourself; `next`, Fetch ends the round and starts the next one; `menu`, Fetch ends the round and leaves the next-fight menu up for you. |
| `pilot_kit=1` | In Free Mode, while Fetch fights for you, your fighter wears the recording's armour and weapons, and gets yours back after ([Fetch fights for you](#fetch-fights-for-you-f8)). Gear from a mod you do not have: a stock stand-in, named in `Fetch.log`. `0`: your own gear. |
| `hire_fetch=1` | Offline, the Fencer's Hire muscle lists a mercenary for each recording in `Clones/`, under its name, and once hired it fights at your side with that recording ([Hire your Fetches](#hire-your-fetches), 0.6.3). `0`: the game's own offers, untouched. |
| `life_card=1` | For 8 s after a life of the clone (or of Fetch fighting for you, or of the hired Fetch) ends, a card with its figures ([The life card](#the-life-card)). `0`: none. |
| `menu_pause=1` | Offline, the game pauses while the Fetch menu is open (0.6.0). `0`: it plays on, as before. |

## The menu (;)

In a fight, press `;` (the key right of L on a US keyboard). A panel opens in the middle of the screen, with the mouse pointer on
it. While it is open, your keys and mouse go to it, not to your fighter. Offline, the game pauses until it closes (`menu_pause=1`,
the default, 0.6.0; below).

The rows are in these tabs:

| Tab | Rows |
|---|---|
| FIGHT | **Clone to fight**: the clones in `Clones/` (and none); the new one is read in the background, then replaces the one in the fight. **Clone brain**: `auto`, `model` or `replay`, as `brain=` (`auto` and `replay` play the recording, `model` a trained model, being phased out). **Clone's weapon**: as `clone_weapon=`, taken by the next clone that comes in. **One on one**: as `duel=`. **Bring the clone back**: the clone leaves the fight, and a new one comes about 3 s later. |
| FETCH VS FETCH | **Fight for me**: on hands your fighter to a recording, against the clone, as `pilot_key` does (below). **Plays you**: as `pilot_clone=`. **View at hand-over**: as `pilot_view=`. **Rounds**: as `pilot_rounds=`. |
| HIRE | **Offer your recordings at the Fencer**: as `hire_fetch=`. Under it, which recordings are for hire or hired now ([Hire your Fetches](#hire-your-fetches)). |
| RECORD | **Record my fighting**: on or off (off writes what was kept first). **Record to**: your own recording (your Steam name), each recording in `Clones/`, or New..., which types a name. The next fight goes into the one chosen. **Rename this recording**: types a new name for the one chosen in Record to. |
| RECORDINGS | **Merge recordings**: a page that merges recordings into one new clone (below). **Pack old recordings**: packs each recording in `Clones/` made before 0.4.0 (or with `compress=0`) to about a third of its size, the originals kept in `Clones/unpacked/` ([Packed recordings](#packed-recordings)). |
| SHOW | **Show the clone thinking**: as `show_mind=` (`=` does the same outside the menu). **Life results**: as `life_card=`. **Pause the game while this is open**: as `menu_pause=`. |
| KEYS | Every Fetch key (0.7.1-beta2): **Menu**, **Thinking overlay**, **Not me**, **Fight for me**, **Camera view**, **Camera on foe or you**, **Free camera**. Enter (or a click) on a row waits for a key: a letter, a digit, F1 to F12, `;` or `=`. Esc leaves it as it was; Backspace sets no key (not for the menu, so it can always be opened again). A key that is already another Fetch key, P, W A S D, or one of the game's own keys (read from the game, with your rebinds) is refused, and the reason is shown, for example `Free camera: F is the game's SloMo key`. Otherwise it applies at once and is written to `Fetch.ini`. |

A setting that is on or off is a switch, one with a list of choices has a dropdown, and one that does something once is a button.
Under the tab each row says what it does.

- **Mouse:** click a tab, a switch, a button, or a choice to open its dropdown, then the item. A long dropdown scrolls
  as you step through it. A click outside a dropdown shuts it. The X at the top right closes the menu.
- **Keys:** Tab and Shift+Tab change tab. W/S or the arrow keys choose a row, A/D or the arrows flip a switch or step a choice,
  Enter flips a switch, opens a choice's dropdown (W/S there, Enter takes one, Esc shuts it) or runs a button. `;` or Esc closes
  the menu.

Every change is written to `Fetch.ini` at once, so it holds next time. Under the tabs the menu shows how long recording has kept
play and the file's size, what the clone is doing, the last clone life's figures, and whether the game is paused.

The menu opens with your fighter alive and the game's HUD on screen: not in the main menu, not over the pause menu. In a Steam lobby
it opens only with HSMMod 0.8.0-pre44 or newer in the game, and not while HSMMod's chat is open. There the rows for the clone,
Fight for me, the hired Fetch and what is shown in the fight read "offline only" and do not change: clones stay offline. Recording,
naming, merging and packing work there too. The menu closes by itself when you die, when the HUD goes (a level change), when the
game's pause menu opens, when HSMMod's chat opens, or in a lobby without that HSMMod; `Fetch.log` says why (`fetch: menu closes:
...`).

**The pause** (0.6.0, `menu_pause=1`). Offline, opening the menu pauses the game, unless it was paused already; closing it lets the
game go on, but only if Fetch paused it. `fetch: menu open (...); the game is paused while it is open` says so. Time paused does not
count for Fetch either: the clone's wait to come back and its clocks go on from where they stopped, and
nothing is recorded while the game is paused. In a Steam lobby the game never pauses, as it
would freeze everyone (`fetch: menu: a Steam lobby; the game plays on`). If the menu closes by itself (above), the pause goes with
it, and the pointer goes too. `menu_pause=0`: the game plays on while the menu is open, as before 0.6.0.

### Naming your recordings

Each recording is a file of its own in `Clones/`, so you can keep several: one per weapon, say, or one for a friend who plays on
your machine. In the menu, "Record to" chooses which one your play goes into, and New... makes one. While you type a name the keys
are letters: W, A, S and D type, and nothing moves. Letters, digits, spaces, `-` and `_` go in, up to 32 of them. Backspace erases,
Enter keeps the name, and Esc leaves things as they were. A space is `_` in the file's name. The file is made by the first fight
recorded into it. The choice is `name=` in `Fetch.ini`.

"Rename this recording" renames the one chosen: its file, its model (`.hsmmodel`) if it has one, and the name inside it, which is
the name the clone shows. The new name goes on the end of the file, so every Fetch, old or new, reads the new name and the rest as
before. It does not rename onto another recording, or in the middle of a recorded fight. If "Clone to fight" was that recording, it
follows. Names Windows keeps for itself (`CON`, `NUL`, `COM1` and the like) are refused.

### Merging clones

Several recordings can be merged into one new clone: yours and a friend's, say, or one per weapon. The clone then picks its moves
from all of them. The recordings themselves are not changed.

- **In the menu:** "Merge recordings", Enter. The page lists the recordings in `Clones/`. Enter (or A/D) picks one, or unpicks it;
  the number beside it is its place in the merge. Then "Name of the new clone", Enter, type a name as above, Enter, and "Make it".
  The status line shows how far it has got ("Merging: reading 2 of 3..."), then "Made Sword_Duels: 1:12:05 of play from 3
  recordings". The new clone is in "Clone to fight" at once. Esc goes back to the first page. A recording being recorded into can
  be picked: what it has kept so far goes in.
- **On the desktop:** `train.bat`, then `M`, the numbers of the recordings (`1 3 4`) and a name. It offers to train the new clone
  straight after. Or drop two recordings or more on `merge.bat`, all at once, and type a name: the new clone goes beside the first.
  Both run `clonetrain --merge OUT.hsmclone NAME IN.hsmclone IN.hsmclone...`.

The order picked is the merge order. The clone looks like the first one picked that has a look saved (its last kit). Each player's
mouse sensitivity, and what they did, stay their own: `tools/hsmclone.py info` lists whose play is in it ("play of: Ana (3 plays,
0.80 h), Bo (1 play, 0.20 h)"). A merged clone can be merged again, and recorded into: the new play is the new clone's own.

A merged clone may be up to three quarters of the largest a recording can be, so it can still be recorded into. If the picked ones
are bigger than that together, the ones that fit (in the order picked) are merged and the status line says so. A recording that
ends in a broken block (the game closed mid-write) goes in up to that block, as Fetch would read it. A name that is taken is refused,
and nothing is overwritten: the file is written as `NAME.hsmclone.part` and takes its name only when it is whole.

A merged clone is an ordinary recording, of block kinds every Fetch knows: a Name block before each player's play, and the new name
and look at the end. A Fetch before pre12 reads it whole, with all its play, under the new name; it reads it as one player, so it
guesses one mouse sensitivity for the play that keeps none (pre12 keeps it in the file, so this is only for older recordings merged).

### Watching the clone think

Press `=` in a fight (or "Show the clone thinking" in the menu, or `show_mind=1`) to put a panel at the top right of the screen while a clone fights. It is
off by default, shows only offline, and hides while the menu is open. `=` again hides it, and the choice is kept in `Fetch.ini`. It is drawn five times a
second. With Fetch fighting for you, it shows the brain in your body.

The panel (0.6.1, `mind_style=new`), from the top:

- **THE CLONE THINKING**, and the key that hides it.
- **Plays Ana, 14:02 in:** whose recording the clone plays, and where in it it is now. Under it, the move (the keys it holds and the
  weapon type) and how far into it the clone is.
- **Why:** its purpose (with `clone_purpose` on), how far the foe is and which way (`foe 2.1 m, ahead and left`), and why it plays this
  move: *best match* (the moment that fit best), *kept playing* (the move it was on still fit best) or *turning to face* (the foe is off
  to the side or behind). *something happened* and *camera locked* are added when they hold.
- **The half disc:** what is in front of the clone, out to 6 m, with rings at 2 m and 4 m. The clone is the white square at the
  bottom; the red dot is its foe. A foe further than 6 m is drawn on the edge (`foe, further`); one behind it, on the base line
  (`foe, behind`).
- **The cheapest moments to play next:** at most eight, cheapest first. Each row is where the moment is in the recording, a bar, and
  its cost. The cheapest has the whole bar, and a longer bar fits better; the red one is playing. A mark after the cost says what
  changed it: `75% stay` (the move playing goes on cheaper), `x2 again` (picked a moment ago), `x4 hurt` (the clone was hurt playing
  it).
- **A trained model** (`.hsmmodel`) has no moments to weigh: the rows are the kinds of move it may play next and how likely each
  is, and there is no disc.

`mind_style=old` brings back 0.5.x's panel, on the left:

- **Now playing:** the move the clone is on (the keys it holds and the weapon type), whose recording it came from, how far into it
  the clone is, and why it plays it: *best match* (the moment that fit best), *kept playing* (the move it was on still fit best,
  so it went on) or *turning to face* (the foe is off to the side or behind, and the clone turns to it first).
- **Match map:** left to right is which way the foe is, from 180 degrees to the left to 180 to the right, with straight ahead in
  the middle; up is how far, to 6 m (further is drawn at the top). The white square is the fight now. The dots are where the foe was
  in the moments the clone weighed, at most eight, the one played ringed. A merged clone colours each player's moments its own
  colour, and names them above the map.
- **Cost bars:** what each of those moments cost, cheapest first, drawn against the dearest. Shorter fits better. A mark says what
  changed a cost: `75% stay` (the move playing goes on cheaper), `x2 again` (picked a moment ago), `x4 hurt` (the clone was hurt
  playing it).
- **A trained model** (`.hsmmodel`) has no moments to weigh: the panel shows the kinds of move it may play next and how likely each
  is, the one played marked, in place of the map and the bars.

The panel costs a little time each time the clone looks (it keeps the eight cheapest moments, not only the cheapest). Every half
minute the log says what a look takes: `clone: 300 looks in 30 s, 0.40 ms each on average, 1.10 ms at most (the clone-thinking
overlay on)`. With the panel off the clone picks exactly as before; with it on it picks the same moments too.

### The life card

With `life_card=1` (the default, 0.6.0), when a life of a Fetch brain ends (the clone's, Fetch fighting for you, or the hired
Fetch), a small card shows for 8 s at the bottom left: whose life and which (`THE CLONE, LIFE 3`), the recording it played, how long
it lasted, the damage it dealt and took, the share of it spent armed and within reach of its foe, the moves it played whole, and how
it ended. The same figures are in the life line of `Fetch.log`. `life_card=0`: no card.

## Fetch fights for you (F8)

Offline, in a fight level, press F8 (`pilot_key=`), or turn the menu's Fight for me on. A recording then fights in **your own
body**, against the clone, and a camera lets you watch the two Fetches fight. F8 again gives your fighter back. By default the
recording is your own; `pilot_clone=` (the menu's Plays you) picks any one in `Clones/`.

- **Your keys and mouse stop moving your fighter** while it is on: the brain's presses go through, yours are held back. Esc and the
  game's pause menu still work. Whatever you held at the hand-over is let go, and again at the hand-back.
- **Its foe** is the clone while it is in and standing, else the nearest fighter standing. With no clone chosen, it fights whoever
  is there.
- **The camera.** It starts as `pilot_view=` says: `orbit` (the default) circles your fighter from outside, `first` stays in its
  head. While it is on:
  - **V** (`pilot_view_key`) switches between first person and orbit;
  - **C** (`pilot_target_key`) turns the orbit on the foe, or back on your fighter;
  - **X** (`pilot_free_key`; F before 0.7.1-beta2) flies the camera freely (W A S D, Space up, Ctrl down, Shift faster), within
    about 10 m of the two fighters; X again goes back to the view before it. F is the game's slow motion again;
  - the mouse turns the orbit and the wheel zooms it.
  The game's sound follows the camera. At the hand-back the view is your fighter's own again, and your mouse is as it was.
- **Your mouse at the hand-back** (0.6.1). Your fighter's mouse sensitivity, invert, and lock-on strength are set from the game's own
  settings. If those cannot be read, they come from what your fighter held at the hand-over, and failing that from the game's
  defaults (sensitivity 1, lock-on 0.5). 0.6.0 put back what the body held at the hand-over. A body the game had just spawned held
  0 there, so after a respawn the mouse no longer aimed. `Fetch.log` says what was set and where it came from: `pilot: your fighter's
  mouse sensitivity 0.80 (the game's setting) and lock-on strength 0.50 (the game's setting) are back`.
- **Nothing is recorded** while Fetch fights for you: the recording only ever holds your own play. Recording goes on after the
  hand-back.
- It starts only offline, in a fight level, with the menu closed, and with you standing. When it cannot, `Fetch.log` says why:
  `pilot: cannot start (its key): offline only`, `only in a fight level`, `not while you are down`, or `no recording to play you: record
  a fight first, or choose one in Plays you`. Set from the menu, it starts as the menu closes.
- **Holding G is yours** (0.7.1): the game's Talk key still declares the win or gives up while Fetch fights for you.
- **It wears its own kit** (`pilot_kit=1`, after 0.7.4-beta7). In Free Mode your fighter puts on the recording's armour and weapons
  as Fetch takes over, the way the game dresses a new fighter, and gets your own back as you take it back. Each round of the lab
  gauntlet dresses the new fighter, and your kit comes back when the gauntlet stops. Your height, build and wounds stay yours (the
  game sets those only as a fighter spawns). Only the fighter's own copy changes: your saved character is never written. Progression
  and the Abyss keep your own kit, because they write the fighter back into your career or your run. A piece from a mod you do not
  have installed comes up as a stock piece of the same slot and tier (a weapon: a stock one of its type), and `Fetch.log` names
  the missing path. `pilot_kit=0`, or the menu's **Wear its kit**, keeps your gear on.

### Rounds while Fetch fights for you

`pilot_rounds=` (the menu's Rounds, on FETCH VS FETCH) ends each round the game's own way, by holding G for you:

- **After a win**, standing or down (so long as you are alive), it waits 2 s and then holds G. The win screen comes up, then the next-fight menu.
- **Down for 10 s** but alive, so the brain cannot fight on: it holds G, and the give-up screen fills. When you die, the game
  ends the round itself.
- **`menu`** stops there: the next-fight menu is yours to pick from.
- **`next`** also clicks Next Fight. At the end of a run the menu offers the reward or the tavern instead, and that stays yours.
- **Either way**, once the next round's level is in, Fetch fights for you again. A level that is not a fight (the tavern) gives
  your fighter back. F8 stops it as usual.

G is let go once a screen shows, or after 6 s if none does. `Fetch.log` says each step, for example
`pilot: rounds: declared the win for you: holding G` or `pilot: rounds: clicked UI_NextFIght's Next Fight: on to the next round`.
- It stops by itself when the level changes, the fight level ends, or you join a Steam lobby. If you die while it is on, the game's
  own death goes as ever; once you are back on your feet in a fight it plays on.
- `Fetch.log`: `pilot: on: reading ... to play your fighter`, `pilot: ... plays your fighter now; V first person or orbit, C its
  foe or you, X free flight, the wheel zooms` (with your keys), `pilot: its foe is ...`, `pilot: view ...`, and `pilot: off (...): your fighter is
  yours again`. Its lives get life lines as the clone's do, starting `pilot:` rather than `clone:`.
- `pilot_key=0`: no key; the menu's row still turns it on. A key it cannot use is named with the reason, for example `fetch:
  pilot_key=F8 is notme_key's key too; Fight for me has no key (the menu's row still starts it)`. The reason is also shown under
  the menu's Fight for me row. Change one of the two keys in `Fetch.ini`.

## Hire your Fetches

In Progression, the Fencer's **Hire muscle** lists mercenaries for hire. With `hire_fetch=1` (the default), offline, it lists one
for **each recording in `Clones/`**, under the recording's name: yours, and any a friend sent you. Hire and assign one as any
other: its price, days, body and gear are the game's own. In a fight it comes in on your side, and the recording it is named after
fights with it in place of the game's AI. Nothing in `Fetch.ini` has to be set (0.6.3; before that one mercenary was to be named
Fetch and played `hire_clone=`, which is no longer read, and it was never offered).

- **One for each recording**, as the hire list opens: your own first, then by name. Each takes one of the game's own offers, so
  with more recordings than offers the rest wait for a later list. A recording already for hire or hired is not offered twice.
  With no recording in `Clones/`, the offers are the game's.
- **The save stays an ordinary save.** Fetch only renames the game's own offers: no new mercenary is made. Without Fetch
  installed, it is just a mercenary of that name, and the game plays it.
- **Whom a recording plays**: a fighter on your side, not you, whose name is a recording's (`Clones/<name>.hsmclone`, `.hsmpack`
  or `.hsmmodel`; capitals do not matter). A mercenary the game happened to give that name is played too. A recording whose name
  has letters outside plain ones is not offered.
- **In the fight** its foe is the nearest standing fighter on another team, never you or your side. It changes when that one falls,
  and with no foe standing it waits. Its health, wounds, death and days are the game's. Several can be hired and fight at once,
  each with its own recording.
- **No lose screen for it.** The recording plays it as a player plays, so the game would show "You lost" with its slow motion when it
  gave up; Fetch keeps that screen off the hired ones alone (`hire: a hired Fetch gave up; the game's lose screen is kept off (it is
  not you)`).
- If its AI cannot be swapped, the game plays it as any mercenary, and `Fetch.log` says so.
- `Fetch.log`: `hire: watching the Fencer's hire list`, `hire: offered "<name>" (was ..., id ...)`, `hire: the hire list opened (N
  for hire, M hired): for hire: ...; hired: ...` (or why nothing is offered: `off`, `offline only`, `no recording in Clones/ yet`),
  `hire: reading <name> to play the mercenary of that name`, `hire: <name> is in the fight (..., id ...); its recording plays it`,
  `hire: <name>'s foe now ...`, `hire: <name> let go (...)`. A fighter with a recording's name on another side is left to the game:
  `hire: a fighter named <name> (...) is left to the game: it is not on your side`.
- In a Steam lobby nothing is offered, and one hired before is played by the game.
- `hire_fetch=0`: the game's offers, untouched. One already hired keeps its name (the name is the save's), and the game plays it. Turned off in the
  middle of a fight, the ones in that fight stand idle until the next fight: the game's AI for them is gone for that fight.

## Record, share, fight

**The main, most tested way to use Fetch is without training:** record, then fight the recording. The clone replays real moments of
the recorded player's input, the ones that best fit the fight it is in.

1. **Record.** Set `record=1` (or "Record my fighting" in the menu) and fight. Only play near a living foe is kept. Your play in a
   Steam lobby is kept too (pre14 on; `record_online=0` turns it off; [Playing with HSMMod](#playing-with-hsmmod)). Fighting a clone, your own included, is recorded like any fight with `record_clones=1` (the default
   from pre13 to 0.7.3; off by default from 0.7.4): it is your play, and the clone is the foe. The clone's own keys are never taken for yours.
2. **Share.** Send the `.hsmclone` from `Clones/`. It grows with play, about 20 MB an hour (0.4.0 on, `compress=1`). It holds the
   name, the last kit fought in, and the recording. The mod uploads nothing. Someone on a Fetch before 0.4.0 cannot play a packed
   recording: they turn it into one they can with `tools/hsmpack.py unblock` ([Packed recordings](#packed-recordings)).
3. **Fight.** Put the file in `Clones/`, set `clone=Ana` (or pick it in the menu's "Clone to fight"), and start an offline fight.
   The clone replays the recording. A `.hsmmodel` of the same name is left alone unless `brain=model` asks for it.

### Read again between lives

With `record_clones=1` (off by default from 0.7.4), fighting your own clone records your play into the recording it plays. With `reload=1`, the default, each time
the clone goes down (or leaves the fight: a level change), Fetch writes what the recorder holds and looks at
the recording's size. If it has changed by 32 KB or more since it was read (about 6 s of play, 2 s with `compress=0`; a new
level's kit alone is less), Fetch reads it again on a thread of its own while the body lies there (8 s). The next clone waits until
that is done, then comes in from the new read, so it plays your latest play as well. Its lives, the times you beat it, and
`blind_ab`'s draw go on from the one before. If the new read is refused (a damaged file, say), the clone plays on as it was.
A clone chosen in the menu meanwhile goes in at once, as ever. Only a replay clone of a `.hsmclone` is read again: not a
`.hsmpack` or a model. Each read logs what any load of a clone logs, so `Fetch.log` has those lines once a life.

```
clone: reload: its recording is 63.1 MB now, 62.5 MB when it was read; reading it again while the next one waits
clone: reload: read again (63.1 MB on disk, was 62.5 MB); the next clone plays it
```

### Trained models (being phased out)

Replay is Fetch's standard, and trained models are being phased out (0.2.2 on). In play the replay clone was the more like its
player, and everything new, the rework's settings above all, is for it alone. What this means:

- `brain=auto` plays the recording when there is one. Up to 0.2.1 it took the model.
- Every `.hsmmodel` still loads and plays, with `brain=model`, or when there is no recording of that name. `Fetch.log` says so:
  `clone: this is a trained model (.hsmmodel) ... Trained models are being phased out ...`.
- Nothing new is built for models, and the trainer below is kept as it is.

A model plays the same kind of real clips, but a small neural network picks them, and the file is about 6 MB however long you
played. It holds the model, the name, the last kit fought in, and a bank of short real clips of your input.

Run the trainer on the file. It needs no GPU, no network and no installs. It runs at low priority outside the game, uses
half your CPU threads (at most 8) and stops inside 4.5 minutes, however long the recording is.

```
clonetrain Clones/Ana.hsmclone
```

This writes `Clones/Ana.hsmmodel` beside it. `--threads N` and `--minutes M` change the limits, and `--outcome X` how much
hits landed and taken weigh a move (below).

Or double-click `train.bat`, kept next to `clonetrain.exe` and `dsound.dll`. It lists the recordings in `Clones/`, with
their size and whether each has a model yet, and asks which to train (or all of them), the time limit, the weight of results
and the CPU threads; Enter keeps the usual setting. An old model is kept as `NAME.hsmmodel.bak`, and stays as it was if
training fails.

Share the `.hsmmodel` as you would the `.hsmclone`, and fight it the same way.

With `clone_weapon=kit` the clone holds what its kit gives it. A kit can hold no weapon although its player fought with one:
in Free Mode the game can hand the player a weapon as the fight starts, and that is not in the kit. So a clone whose kit has put
nothing in its hands once the game has set its kit up is given a weapon of the type its recording has the most play with
(`clone: weapon: its kit put nothing in its hands, so it is given a two-handed mace, ...`), unless the recording has more play
with empty hands than with any weapon. The first 0.2.0 build left such a clone unarmed.

The game sets a new fighter's kit up on timers of its own: its armour first, then the weapons in its hands. That takes 0.2 to 0.6 s
as a rule, but in Free Mode it waits a second more, and on a slow machine as a round restarts it can take over 2 s. Up to 0.4.0 Fetch
looked at the hands once, at 1.5 s, and when the game was late it gave the clone a generated weapon (often a polearm, like the
bots'), and the clone fought with that instead of its own. Now Fetch waits until the kit's weapon is in its hands, or 1.5 s after
its armour came on with the hands still empty, or 6 s with neither. A wait past 1.5 s is logged:
`clone: weapon: waited 2.2 s for its kit (its armour came on at 2.0 s); its hands hold its kit's weapon`.

With `clone_weapon=` set to anything but `kit`, the clone is handed a weapon of that type once the game has set its kit up (half a
second after it comes in, as a rule), built by the game's own weapon generator. `random` and `match` only pick a type it has moves for: in a model, a type it was trained on; in a
recording, one with at least a minute of play. If none fits, it keeps its kit, and the log says so. `Fetch.log` lists the types each
clone has moves for when it loads.

### The clone's body

Free Mode's build slider is the passport's Weight, the game's Muscle Rate. It makes a different body: the game scales the
fighter's mass by 1 to 1.25 over Weight 0 to 1 and runs on past 1 unclamped, the hand's grip on its weapon breaks under a load
that grows with it, and the damage a fighter takes falls with it. Free Mode saves up to 2.0. Up to 0.2.x Fetch cut a clone's
Weight to 0 to 1, as HSMMod cuts its fighters', so a player who fights at 2.0 met a clone with two thirds of their mass over
1 and a grip that let go far sooner: in one half-hour session a clone of a 2.0 player lost its weapon in 40 of the 52 lives
it held one, 29 times within ten seconds, and did almost no damage.

From 0.3.0 the clone has its player's body (`clone_build=player`, the default): the Weight its kit, the passport its recording
was made with, holds, up to 2.0. `Fetch.log` says so as each clone comes in: `adapter: Willie_BP_C_... build kept as its
player's (Weight 2.000, mass x1.50, grip x2.00)`. A Weight outside 0 to 2 is held to it (`, read out of range`), and one that
cannot be read is the game's default, 0.5. `clone_build=cut` cuts it to 0 to 1 again: `build clamped (Weight 2.000 -> 1.000,
...)`. `force_strength` and a mode's role Weight, where
they are on, still come first.

### Training sessions (gone from 0.6.0)

Up to 0.5.2 the menu could run a training session: a run of stages, each one weapon type for you against one kind of foe, recorded
into your own file. 0.6.0 takes training sessions out: record your ordinary fights instead. `drill=`, `drill_minutes=` and
`drill_stages=` in an older `Fetch.ini` are passed over. A recording made in a session keeps its Stage events, and every Fetch still
reads and plays it.

### What a recording holds

Recordings now also hold what a person could see: both fighters' reach, wounds, stance and facing, the nearest dropped weapon, what
armour each wears, the game's weapon type in each hand of both fighters, and how much health each body part of both fighters lost
since the row before. Files are version 3. When `record=1` finds an older one it moves it to `<name>.hsmclone.old` and starts a new
file, and logs that it did. `clonetrain` and the mod refuse older files. Models are version 5, which hear the fight's events and
what both fighters wear (below). A model of version 4 or 3 still loads and plays as it did, without what it never heard. Older models
are refused and must be trained again. An older file can be remade from the `.hsmrec` recordings it came from, as below.

`tools/hsmclone.py build NAME OUT.hsmclone RECORDING_OR_DIR...` makes a `.hsmclone` from `.hsmrec` recordings, without a kit. `.hsmrec`
files do not hold armour, so those columns stay empty. They do not say what a forged weapon was made of either, so forged weapons in
them have no type.
`tools/hsmclone.py info FILE` prints what a recording holds, its fight events included.

### Fight events

A recording also holds what happened in the fight, each event stamped with the input sample it came before, so it lines up with
the input exactly. For both fighters:

- **Hit**: who struck the other, with which hand (what that hand holds, fists too) or the body (a kick), where it landed (head,
  upper body, lower body, an arm or a leg), and how hard. A weapon touching a body is a hit at most every 100 ms per hand.
- **Clash**: your weapon met theirs, which hand of each, and how hard.
- **Damage** and **Sever**: who lost health in which part and how much, and which part was cut off.
- **Thrust, Kick, StuckOn / StuckOff**: per hand, from the fighter's own flags. **ParryOn / ParryOff** come from a parrying flag
  the game never sets, so there are none; Parried below is the game's parry.
- **GrabOn / GrabOff**: per hand, and which part of the other fighter it holds. **GrabbedOn / GrabbedOff**: being held.
- **PickUp / Drop**: a weapon in a hand. **Fall / GetUp**, **Death**.
- **Strike** (pre11 on): how one of your blows met the foe: on bare skin, through a gap in the armour, beating the armour, or held by
  it (below), with the part, the surface struck, the damage and how much of it was a thrust.
- **Armour** (pre11 on): what a fighter wears changed (a new foe, a piece lost).
- **Stage** (pre11 to 0.5.2): a training session's stage began, with its weapon, tier and kind of foe, or the session ended. From the
  rework on it also says whether the stage was disarmed or had two foes (`drill_stages=1`), in bits an older Fetch passes over.
- **Parried** (pre12 on): who caught the other's blade on guard. The game does this when a blade meets the weapon of a fighter who
  is guarding, wins a roll on their weapon skill, and is not falling or out on their feet: the blade's cut and push are weakened,
  and enough catches in a row stop its cut. The event has the hand of the blade caught, how fast it came, and how full the parry
  was, from 0 to 1 (1 stopped the cut). Catches a few ms apart are one parry. Half Sword's update of build 26568321 took this
  catch out of the game, so on that build there are no Parried events: blades that meet are Clashes ([Half Sword's builds](#half-swords-builds)).

They go in an Events block straight after the Play block they belong to. The file stays version 3: an older Fetch skips the block,
and this one reads a file without it. A block that is not well formed, or follows no Play block, is skipped alone. Every Play block
now gets one, empty if nothing happened, so play with no events is known to have had none. The rules are
`shared/clone/hsm_clone_events.h`.

Strike, Armour and Stage go in a More block right after the Events block, so that an older Fetch, which refuses an Events block with
kinds it does not know, still reads the rest. Every Play block from pre11 on gets one.

Parried, and any kind of event added after it, goes in a Later block after the Input block (pre12 on). A Fetch before pre12 skips
the block, and reads the file as it did. A Fetch reading a Later block passes over the kinds in it that are newer than itself and
keeps the rest, so the next new kind goes in the same block without a new one. A recording from before pre12 has no parries in it:
its parry count is unknown, not 0.

### Mouse sensitivity and every other key (pre12 on)

The mouse is recorded as your hand moved it, before the game scales it by its "Mouse Sensitivity". From pre12 a recording keeps
that sensitivity (and "Invert Mouse") too, and a clone plays the mouse at the recorder's sensitivity, whatever the player fighting
it has set. So a clone of someone at 2.5 swings as they did on a machine set to 0.5. Changing the setting mid-fight starts a new
block, so each stretch of play keeps its own. The camera is not affected either way: it turns by the recorded angles. A model
keeps none yet, so it always plays at yours.

A recording from before pre12 keeps none, but its own turns show it, and Fetch reads it off them when it loads the file: nothing in
the file is changed, so older Fetch versions read it as before. Off guard the game turns the camera by exactly the mouse movement x
the sensitivity x 0.9375, and while guarding by an 80th of that, so most of a recording's turns share one of those two ratios. The
one most turns share is the sensitivity, and which way the camera pitched on them says whether the mouse was inverted. All the
plays in a file that keep none get the one they show together. On the recordings we tried it came out at the setting to two
decimals. A file with too few mouse turns to tell (one built from `.hsmrec` recordings with no turning, say) still plays at yours.
`Fetch.log` says which: `its turns show 2.00: its mouse plays at that`, or `its turns do not show it`. `hsmclone.py info` shows
the same. The rule is `LookGuess` in `shared/clone/hsm_clone.h`.

Every key press that goes to something other than a fighter is recorded too: a key bound on a mod's gun, say, which the game calls
as an `InpActEvt_` function on that actor. Fetch keeps its class and function name and the sample it came before. When a clone's
move plays that moment, the press goes to the same class of thing the clone carries (its held and sheathed weapons, attached
actors), so a clone holding the same modded gun fires it as the player did. A key's pressed and released ends are paired: a
release plays only after its press, and a key still down is let go when the move ends, the clone turns to face you, or it goes
down. A key on something the clone does not carry is left out (`Fetch.log` says so once). The fighter's own keys are in the input
stream as before; Talk, the camera lock and the middle mouse button are still never played.

Not covered: models (replay only), mouse axes bound on a mod's actor (`InpAxisEvt_`), keys a mod reads itself (UE4SS Lua
keybinds, raw key polling), and keys on something the fighter does not carry (a mod's menu, a manager actor).

These go in an Input block after the More block. An older Fetch skips it. The rules are `shared/clone/hsm_clone_input.h`.

### Armour

Up to pre16 Fetch read no armour at all: it looked for armour pieces attached to the fighter, and the game keeps none there. It
spawns each piece only to read its settings, copies its meshes onto the fighter and destroys it. From 0.2.0 on Fetch reads the
game's own list of what each fighter has on (its "Currently Equipped Armor", slot by slot), every couple of seconds, and takes each
piece's settings from its class. For each part (head,
face, neck, upper and lower body, each arm and leg) it keeps what a player can see on it: bare, cloth, mail or plate. And the
helmet: none, a soft hat, open-faced, half-open, or visored.

A piece is read from its own data first: its slot, whether the game calls it metal, whether it has a visor that opens, whether it
hides the jaw, and its hit sound (which tells mail from plate). The name of the class only comes after, so modded armour reads right
as long as it is built like the game's own. The first time Fetch meets each kind of piece it logs what it read from it and how it
counts it (`adapter: armour <class> slot=... metal=... visor=... -> ...`), so a modded piece that reads wrong can be found. `Fetch.log` has a line each
time what a fighter wears changes:

```
clone: armour: foe helm=visored head=plate face=plate neck=mail upper=plate lower=mail armR=plate ... (11 pieces)
```

Play recorded before pre11 has its armour columns cleared when read, so training and replay take them as not known rather than as
bare. Play recorded from pre11 to pre16 says the armour was read and both fighters were bare, every moment of it. A fighter the game
dresses is never bare (one with nothing on the legs gets underwear, which reads as cloth), so a replay clone takes a moment where
both were bare as not known either. `Fetch.log` says how much of a recording that was, as it loads: `clone: N% of the recording
says both fighters were bare, ...`. The file itself is not changed, and an older Fetch reads it as before. Replay's search for the nearest moment also weighs the foe's armour when both moments know it, so it plays clips recorded
against a foe dressed alike.

**Strikes.** Fetch also watches the game's damage function and reads what each of your blows did. A blow that reached skin is
**bare** if that part had nothing on (or only cloth), and a **gap** if it had mail or plate, so it went between the pieces or through
a visor slit. A blow on the armour **beat** it if it still did damage, and was **held** if not. The menu's strike line counts these,
and `tools/hsmclone.py info` prints them as `your strikes:`. `strikes=0` turns this off.

**What the clone does with it.** Models of version 5 hear what both fighters wear. The clone does not get a goal of its own such as
"aim for the gap": it copies what you did against foes dressed like this one. If you thrust at visor slits, it can learn to; if you
never do, it never will. A habit only comes through once the recording holds enough of it, so record fights against each kind of foe.

### The camera lock, the other fighters, and giving up (0.2.0 on)

A row of a recording has a fixed layout that every Fetch reads, so what is new goes beside it. From 0.2.0 each stretch of play
is followed by a **Seen block** (`shared/clone/hsm_clone_seen.h`) with, for every row:

- whether the game's **Camera Lock On** setting was on, and the player's **Lock On Strength**;
- the game's **weapon type** of what each fighter held;
- how many **other fighters** were alive in the fight besides the player and the foe, and where the two nearest stood and
  whether they were down.

It is read four times a second and costs about 1 MB an hour. `Fetch.log` says once, as recording starts: `clone: recording the
camera lock too (now set, Lock On Strength 0.50), and the 2 other fighters in the fight`.

**GiveUp** is a new event: who gave up the fight (the game's surrender), said once when they do. It goes in the Later block, as
every event kind after Parried does. With Death it says how a fight ended.

The recorder also **ends the stretch of play where its foe becomes another fighter** (the nearest one is picked again twice a
second), so a move is never played across the change.

**The size of a recording** no longer grows with the frame rate (0.2.1 on). A recording keeps every frame's input, and a row (what both
fighters looked like, by far the most of the file) every third frame. That is 20 rows a second at 60 frames a second, but was
42 at 125, twice the file for the same play: about 110 MB an hour, where 60 frames a second gives 55. Now a row comes no
sooner than 45 ms after the last, so it is about 20 a second at any frame rate, and nothing changes at 66 frames a second or
under. Every Fetch reads either kind (a row says which frame it starts at). Play recorded before, at a high frame rate, stays as
big as it is.

**What reads what.** A Fetch before 0.2.0 skips the Seen block and passes over GiveUp, and plays the recording exactly as it
did: The format check loads a 0.2.0 file in the reader of every release back to pre4 and gets the same rows and samples.
Fetch 0.2.0 reads a recording without the block as before; where a row does not know, whatever would have used it does what it did
before the block existed. One play with the block and one without in the same file (after a merge, say) each know which they
are. Nothing in a file's layout changed, and the file version did not.

**What the clone does with it.** With `clone_lock=1` the camera lock is played as the player had it where the move was
recorded: off there (the setting off, or its strength 0), the recorded camera turn is played, as it was all the player's; on,
the clone's camera locks at the player's own strength. The other fighters are recorded for what comes next (whom a player
goes for among several); nothing reads them yet, since a clone fights one foe.

### The aim, the foe's arms and the build (0.7.1 on)

From 0.7.1 the Seen block is **version 2**: each of its rows is 48 bytes, the 15 of version 1 first, as they were, then

- the fighter's own **Aim Vector** (X and Y, the game's guard aim, to 0.01);
- where the **foe's upper arms and hands** were (`upperarm_l`, `hand_l`, `upperarm_r`, `hand_r`), in metres ahead, right and up
  from the fighter's pelvis as its camera faced, to 1 cm; filled every row, since they move each frame;
- the game's **Steam build** (as `SteamBuild()` reports it), so play recorded on different builds can be told apart.

A flag byte says which of the aim and the arms are known; a row whose aim could not be read keeps 0 there.

**What reads what.** A Fetch from 0.2.0 to 0.7.1-beta2 accepts any Seen version from 1 on and reads the start of each row by the
row size the block gives, so it reads a version 2 block exactly as it read a version 1 one. Fetch 0.7.1 reads both: a
version 1 row has none of the new fields (`RowSeen::v2` false). The format check writes both (`new.hsmclone` at version 2,
`beta2.hsmclone` at version 1) and loads them in every release's reader. Nothing in a file's layout changed beyond the block's own
row size, and the file version did not.

**What the clone does with it.** Nothing yet: they are recorded for later matching (the guard's aim is where a parry is decided,
Willie_BP's Aim Vector check) and for telling builds apart.

### The clone's own fight (`clone_seat=1`, 0.7.1 on)

With `clone_seat=1` the clone's own fight is recorded as the recorder keeps a player's, with the clone as "me" and the player as
its foe: what the clone played (its axes before the sensitivity, its buttons, its camera), both fighters' rows and the Seen rows,
to `Clones/seat/<name>.seat.hsmclone`, `<name>` being the recording it plays. No kit. It is never mixed into the player's
recording and is not in the menu's list. The lab reads it as any recording, to compare what the clone did with what its player did
in the same spots. Off by default.

After 0.7.4-beta1 it also keeps the events of the clone's fight (kicks, grabs, thrusts, clashes, falls, deaths, hits, strikes,
parries and the damage read off both fighters' health), as its own watch reads them for `combat_looks`, in the same Events, More
and Later blocks the player's recorder writes: no new block kind, so every Fetch reads the file as before (an older one skips no
more than it skips in a player's recording). A seat file from before has only what the recorder reads off health (damage, cuts,
giving up); `tools/lab_compare.py` says so and shows the rest as n/a. Fight for me
(the pilot) keeps its own file, `<name>-pilot.seat.hsmclone`, so a clone of the same recording in the fight never writes into the
same one. With `blind_ab=` set, each side has its own file, `<name>[-pilot]-<key>-off` and `-on`, so each side is held against
the player apart; a side that never played a life writes nothing, and both files are written out whenever the fighter leaves.

### The lab gauntlet (`lab_gauntlet=`, after 0.7.4-beta1)

For testing settings in the game's own physics, which the offline lab has none of (no mouse limit, no falls, no camera lock, no
clashes or grabs): unattended rounds of Fight for me, one after another, each round's figures in a row of `Fetch.gauntlet.csv`
beside `Fetch.ini`. It is for testers, so it has no menu row: offline, in a fight, with the menu shut, the arrow keys **Up Up Down
Down Left Right Left Right**, each within 2 s of the one before (the menu's arrows, pressed slowly, never make it; the menu being
open resets it), start `lab_gauntlet=` rounds (40 by default; at most 1000; `0` turns the code off). A line at the top of the
screen says `LAB GAUNTLET: 12/40 - F8 stops`. `pilot_key` (F8) or the code again stops it and gives the fighter back. It needs a
recording to play (`pilot_clone=`, else yours) and one of Fetch's keys set (the keys are read with the menu's).

While it runs, Fight for me plays with `pilot_rounds=next` whatever the setting, keeps `blind_ab=` (Fight for me otherwise plays
without it) and records its fight as `clone_seat=1` does, and its lives go on from round to round, so `blind_ab`'s two sides take
turns across the rounds as a clone's lives do. Its foe is the clone while one is in (`clone=`), else the game's fighters: set
`clone=0` for rounds against the game's own. Each round ends the game's way (the win declared, or given up when down; the
next-fight menu clicked) and its row is written once Fight for me has let go of the body, so a won round's life is never missed and
a lost one's never counted twice. It stops by itself, with the rows so far kept, when the last round is done, when the game ends
the run (Progression's reward or tavern after a loss: run it in a mode where a loss leads to the next fight), when a round's end
brings no next level in 20 s, when one round lasts 10 minutes (those two count game time only: a menu left open pauses them), in
a Steam lobby, or when Fight for me stops for another reason. A round stopped by F8 or the code gets no row. `Fetch.log` says each
round's figures and why it stopped (`lab_gauntlet: ...`).

`Fetch.gauntlet.csv` (`shared/clone/hsm_clone_gauntlet.h`): `run` (the gauntlet's start time; runs append to one file),
`round`, `side` (`off`, `on`, empty without `blind_ab`), `won`, `duration_s`, `dmg_dealt`, `dmg_taken` (body parts' worth),
`self_falls` (falls with more than 80 health), `disarms` (times its weapon left its hand), `axis_dropped` (mouse past the game's
limit let go), `avg_move_ms`, `cam_lock_pct`, `in_reach_pct`, `jolts` (`combat_looks` looks again) and `pick_cost`.

`tools/lab_compare.py HUMAN.hsmclone SEAT.hsmclone [SEAT2.hsmclone]` puts the player's recording beside one seat file, or beside
both of `blind_ab`'s: strength (kills, damage dealt and taken an hour and their ratio, self-falls an hour) and style (kicks,
grabs of the foe, thrusts and clashes an hour; sprint, crouch keys and W/S/A/D as shares of the time; where its blows landed;
the mouse's 90th percentile over 125 ms windows, times the sensitivity it was played at, so a 133 Hz recording and a 60 Hz clone
compare like for like), each with its ratio to the player's, and a style distance (the mean |ln| of those ratios: 0 is the same).
After 0.7.4-beta8 it also shows the clone's own figures of each file ([The player's style, in
figures](#the-players-style-in-figures-after-074-beta8)), which are part of the style distance, and under the table that distance
over those figures alone, beside how far the player's own first half of play is from their second: what the distance comes to
with nothing changed: the floor under which a difference says nothing. It is taken from two long halves, so a short seat file
(30 rounds) is noisier than it says. They come from
`tools/hsmfigures.cpp`, the clone's own code, which `lab_compare.py` builds once with `g++` or `clang++` (or `$HSMFIGURES_CXX`);
`--figures-tool PATH` or `$HSMFIGURES` names one already built, `--no-figures` leaves them out, and with no compiler they are n/a.
`--csv Fetch.gauntlet.csv [--run RUN]` sums the newest run (or the one named) by side: rounds, won, damage ratio, and the rest
of the columns a round or weighted by time.

**What a recording covers.** As a clone loads, `Fetch.log` says what its recording has to go by:

```
clone: coverage: 47 min of play: no weapon 12 min, two-handed sword 11 min, polearm 23 min
clone: coverage: thin (under 2 min): two-handed mace. Record more with these for the clone to fight well with them
clone: coverage: the foe within 2.5 m 40%, to 4 m 9%, further 19%; on the ground 27%; the player on the ground 4%
clone: coverage: it knows the foe's armour in 0% of the play, the fight's events in 58%, the camera lock and the other fighters in 0%
clone: coverage: how fights ended, where the events say: foes killed 19, foes that gave up 0; the player killed 1, gave up 0
```

A clone can only do what its recording shows, so this is where to look when it fights badly with one weapon or at one range.

### The player's style, in figures (after 0.7.4-beta8)

As a replay clone loads, `Fetch.log` also says how its player fights, in figures worked out from the recording
(`shared/clone/hsm_clone_figures.h`; nothing is written to the file, and any recording has them):

```
clone: style: 40.0 min of play counted; feet: keys change 3.0 times a second, held 60% of the time, one set of keys 180 ms at the median (4000 holds); attacks: 800, 300 ms at the median, 50.0 a minute in reach, moving for 85% of their time; in reach 40% of the time both stand; low stamina 2%; after the foe's swing an attack begins 1.20 times as often (1.22 before shrinking: 110 of 800 attacks, 90.0 expected); stamina shift 0.10 (attacks +0.25, sprint +0.05; 600 rows low, 30000 high) (worked out in 20 ms; the clone does not play by these)
```

**The clone does not play by them.** They are there to measure with: `tools/lab_compare.py` holds a player's against those of
the clone that plays them, and `tools/hsmfigures.cpp --summary FILE...` says how each spreads over many players' recordings
(10th to 90th percentile) beside how far it moves between the two halves of one player's own play. A figure is worth setting
the clone by only where the spread between players is well over that.

**Player against clone, with care.** An attack is cut by each file's own fast mouse (the top quarter of that file's mouse
speed), so in a seat file it is the clone's fast mouse, not its player's: a clone that swings less still has a top quarter, and
slower moves count as its attacks. The attack figures (length, a minute in reach, moving in attacks, counter lift) of a
player and of a seat file are therefore not yet cut alike, and a gap in them can be hidden. The feet's figures, the time in
reach and low stamina do not go by the mouse and compare as they are.

- **The play counted** is what the clone copies and no more: not walking off, not a stillness, not going nowhere or waiting
  far off (`leave_out`). Every figure is a share of time or a rate, never a count of samples, so a 30 Hz recording and a 144 Hz
  one agree, and the mouse is read only as the player's own fast mouse at their own sensitivity (the attacks of
  `clone_intent`), never as raw counts.
- **The feet.** How often the keys held (W, S, A, D, Jump) change; the share of the time any is held; and how long one set of
  W, S, A, D is held unchanged, at the median (a hold cut off by the end of a fight is not counted).
- **Attacks** on a standing foe, as `clone_intent` cuts them (whether or not it is on): how many, how long at the median, how
  many a minute in reach (armed, both standing, the foe within 3 m), and the share of their time with a movement key held.
- **Low stamina:** the share of the time both stand with the player under half their stamina. A recording from before stamina
  was kept has none.
- **Counter lift:** how much more often an attack begins when the foe has just swung (`anticipation`'s "swung") than at any
  moment in reach. 1 is no more often. It is shrunk towards 1 by how many attacks one would expect after a swing with no lift
  (e / (e + 10)), so a few attacks do not make a counter-puncher.
- **Stamina shift:** in reach under 40% of their stamina against over 70%, how the player's attacks a minute and their share
  of sprinting differ, each as (high - low) / (high + low); the figure is the mean of the two's sizes, shrunk towards 0 by the
  time in the shorter band (seconds divided by seconds plus 7.5).

### What training does with them

**The clone reacts as you do.** The nets also hear 13 numbers about the fight just before each moment: how long since you landed a
hit, took one, clashed, and since the foe last parried, thrusted or kicked (up to 3 s, then "long ago"), and whether you are held,
holding them, down, they are down, your blade is stuck, or they are parrying. If you back off after a blow or press in when they
fall, the clone learns that. In the fight the clone hears its own fight the same way: you are its foe. The foe's parrying comes from
ParryOn, which never comes, so those two always read "long ago" and "no". The nets do not hear Parried yet: the models were trained
without it, and a model that did would not load in an older Fetch.

**A move that worked counts more.** Each moment's weight in training goes by what came in the next 1.5 s, the nearer the more:
a hit you landed, damage you did and a kill count it up, a hit taken, damage taken and your death count it down. A weight is
between 0.4 and 3 times the usual, and all of them average 1. So the clone still copies all of your moves, but leans to the ones that
landed. `--outcome 0` turns this off; the trainer's own option is `Options::outcome`.

A recording from before pre6 has no events. Its moments read "not known", weigh the same, and train as before; the trainer says
`no fight events in this recording`. Otherwise it says how many moments had events and how many of those led to a hit landed.

## How it works

Averaging a player's input smears their swings, so the model never writes input. Training groups short moments of play into 1024
kinds of move. Three small nets, averaged, look at what the clone sees and its recent input, and say which kind of move comes next
and what the next 300 ms should do. The clone then plays a real recorded clip of that move, so a swing keeps the player's own shape.
It chooses the clip that starts from what it already holds and carries on the mouse, and eases its aim towards the foe over 200 ms.

A move only makes sense with the weapon it was recorded with, so training sorts moves by the game's own weapon types: Swords, Maces
and Hafted, each 1H or 2H, and Polearms. Fists are a group too. Each group gets its own kinds of move, in proportion to how much was
played with it, and the clone only plays clips from the group it holds. If the player never used that type, it plays the nearest one
they did: its own family first, then what swings alike, and fists last.

The game only gives a type to the weapons it builds at random. Premade weapons list which hand they take, so `clone/hsm_weapon_types.h`
names a type for each by hand: 72 classes. A forged weapon's type comes from its parts, the head for the family and the grip for the
hands. A weapon with no type goes by length, into two groups of its own (under 0.65 m, and under 1.3 m); anything longer counts as a
polearm. That covers shields, stools and every forged weapon in an old recording. A type with under 1 move in 16 also plays the
nearest of those two groups, which may well be the same weapon, but it does not borrow from another known type.

A clip can begin or end partway through a grab press. While the hand holds something, those cut presses are hidden, because in the
game a short press with a weapon in hand drops it, and a long press cut short would do the same. A whole press inside a clip is kept:
that is something the player really did.

The model runs in plain C++ with no ML runtime. Decisions come about five times a second. The clone is driven as a remote player
is, so it has the same body and rules as a person.

Without a model, the clone replays: it finds the nearest moment in the recording and plays what followed. That needs the whole
`.hsmclone`, which grows with play.

Replay leaves out what was not fighting. The file keeps all of it; the clone just never picks it:

- **Walking off a beaten foe.** When the foe goes down and stays down until the fight ends, every moment there further than
  2.5 m from it. Finishing it, closer in, stays.
- **Standing still.** Every moment in 3 s or more with no input at all: a pause, a menu, a wait. Holding a guard is input.
- **Someone else on the ground.** A moment where a different one of the two was fallen, knocked out or downed is taken only
  when no moment agrees. A standing foe is not struck as if it lay there, and a clone on its feet does not play getting up.

`Fetch.log` says how much of the recording that leaves: `clone: it copies 79% of the recording; left out: 7% walking off a beaten foe, 14% 3 s or more with no input`. In the recordings
measured, a beaten foe lay on the ground for a fifth to a quarter of the play, and 1 to 7% of it was walking off.

Replay also minds what happens to it, this fight only:

- **Pain.** How much health it lost in the last second, and whether the foe was in front or behind (more than 60° off)
  when it did, is part of what it compares. Hurt from behind, it picks a moment where the player was hurt from behind too.
- **What did not work.** A move it was playing while it got hit costs four times as much for 10 s, so it tries something else.
  Any move costs twice as much again for 3 s after it is picked, unless it is the one still playing or nothing else is near.
  Going on with the clip it is in is not a repeat.
- **Turning to face.** With the foe more than 75° to one side and no recorded moment that has it there (more than 60° from where
  the moment had it), or after getting hit from behind, or with the foe behind (over 120°) within 3 m, the clone stops and turns
  toward it at up to 360° a second, guard held, before it picks again. It gives up after 1.5 s and does not try again for 1 s.
  A foe on top of it (under 0.5 m) does not count.

**Smooth mouse** (`smooth_mouse=1`, the default). A recording holds the player's input in samples of about 16 ms, and the clone
used to play a sample only once the game's frames had added up to its length. At 60 frames a second that is about one a frame,
but at 144 the clone's mouse came in lumps: no movement on one frame and a sample's worth on the next. Now each frame plays the
part of the sample its own time covers, so the clone's aim and swing move on every frame, and over a clip the movement adds up to
exactly what was recorded. Keys and guards still change on the sample they were recorded on. `Fetch.log` says
`clone: smooth_mouse=1: each frame plays its share of the recorded mouse` when a clone loads.

In a test loop on two recordings, where the foe stands still, that cut picking the same move again within 3 s from 54% to 14%
(Dudie) and from 30% to 6% (m00). The longest time without input fell from 16 s to 3 s. Turned away, the clone faced the foe in
2.4 s rather than 3.2 s (Dudie) and in 0.6 s rather than 1 s (m00). When it goes down, `Fetch.log` says how often it did both:
`clone: down; this fight it turned to face you first N times, and was hurt playing M moves it then left alone`.

The rules are in `shared/clone/`: `hsm_clone.h` (recordings, replay), `hsm_model.h` (the file, the model, its brain),
`hsm_train.h` (the trainer), `hsm_clone_rules.h` (levels, the lobby rule), `hsm_clone_events.h` (fight events),
`hsm_clone_armor.h` (armour and strikes), `hsm_clone_drill.h` (the clone's weapon), `hsm_fetch_menu.h` (the menu), `hsm_pause_clock.h` (the menu's pause),
`hsm_pilot.h` (Fetch fights for you), `hsm_hire.h` (the hired Fetch), and
`shared/interop/hsm_mod_link.h` (the link with HSMMod). The mod is `src/`, which holds its own copy of all the engine and fighter code it uses.

### Clones offline, recording anywhere

A clone fights only outside a Steam lobby, and so do Fetch fighting for you, the hired Fetch's recording and the clone-thinking
overlay. Fetch asks Steam itself:
entering a lobby arrives as a callback, and from then on it asks once a second whether the lobby is still there. Joining a lobby
removes the clone and gives your fighter back. Recording goes on (pre14 on), unless `record_online=0`. Half Sword never starts
Steam itself, so Fetch waits 15 s for a mod that does, then starts it and runs its callbacks. If Steam will not start, there are no
clones and no recording until it does (the recording is named after your Steam name), and Fetch tries again every 10 s. Fetch hooks ProcessEvent 20 s after the game starts, so that it does not patch at
the same moment as anything else.

### Playing with HSMMod

With HSMMod in the same game, Fetch records your own play in its lobbies as in any fight (pre14 on): your keys, your fighter and
the nearest foe, the fight's events and your kit. Each player's Fetch records only that player. A teammate (co-op, or one on your
team) is never taken for the foe. `Fetch.log` says `clone: recording in a Steam lobby too (record_online=0 stops it)` once.

With HSMMod 0.8.0-pre44 or newer, the two mods also share a small link:

- The Fetch menu opens in a lobby (above). While it is open, or while you type a name in it, HSMMod leaves its own keys alone. While
  HSMMod's chat is open, `;` is only a semicolon there.
- Keys that HSMMod holds back and plays again a moment later (its input delay) are recorded once, as you pressed them.

`Fetch.log` says `fetch: HSMMod is here (sync mode ...)` when it sees one. With an older HSMMod, recording works the same, but the
menu stays shut in a lobby, and the log says so once. When you join a lobby, the log also says if `menu_key` or `mind_key` is one of
HSMMod's keys (T, Y, U, H, K, V, G or B): one press there may do both.

In a lobby the recording holds less than offline:

- Your foe's left-hand thrusts, kicks, parries and grabs are not seen there.
- How a blow of yours met the foe (a Strike event) is this machine's estimate. The other player's machine decides what it did.
- Clones stay offline: no clone joins a lobby, Fetch does not fight for you there, and a hired Fetch is the game's.

### Half Sword's builds

Fetch runs on Half Sword's Steam builds 24185754, 26568321 and every update since, up to 26820056, and `Fetch.log`
names the one it found (`engine: steam-26568321 to 26820056 ...` for all the newer ones, which share one game exe). Another
build is left unmodified, and the log says so.

Both are current. Since December 14, 2026, Steam's default branch is build 24185754 (game 0.6.1.5) again, and 26568321 on
(game 0.7.0.x) is the open beta. One `dsound.dll` serves both: there is no separate release per game version. Where the two
builds name a value differently, Fetch reads the newer name and falls back to the older one, and each name Fetch uses that one
build lacks is listed, with its fallback, in `tools/game_names.json`. `tools/check.sh fast` runs `tools/check_game_names.py`,
which checks every name in the source against both builds' reflection (`tools/reflection_index_24185754.json` and
`tools/reflection_index_26820056.json`) and fails on a name that is missing from a build and not listed. On build 24185754:

- **Guarding** is read from `Any_Guarding`, `R_Guarding` and `L_Guarding`, the names that build has for the three states the newer
  builds call `Combat Stance`, `R Hand Active` and `L Hand Active`. The clone's stance, its guard and what a recording keeps
  follow them as on the newer builds.
- **Armour** comes on without the newer builds' `Black Colors` and `Change All Slots` settings, which that build's functions do
  not take.
- **No give-up timer:** the build has none, so a hired Fetch cannot reach a give-up lose screen there.
 On build 26568321 and every one after it:

- **Chain Attack** is a new key, and it is recorded and played like the others. A Fetch from before pre15 loads such a recording
  and plays every other key in it; it leaves Chain Attack out.
- **Guarding** is the game's new combat stance or either hand raised. What a recording keeps as guarding, and what a clone sees
  of your guard, follow it.
- **No Parried events**: the game no longer catches a blade on guard. Blades that meet are recorded as Clashes. `Fetch.log` says
  `clone: parries: this game build has no blade catch ...` once.
- **Clones start whole.** The game now keeps a fighter's wounds with its kit. A clone starts without the wounds its kit was
  saved with, and a recording's kit is kept without the game's saved blood and dirt.
- **The clone's arms** follow its mouse. The game now keeps a mouse sensitivity on each fighter and sets it only for
  you, so Fetch gives the clone yours. pre15 left it unset, and the clone's arms did not aim. `Fetch.log` says
  `clone: its fighter's mouse sensitivity is set to ...` when it fights.
- **The middle mouse button** spawned a fighter where you look on build 26615445 alone; the next update took that out again.
  A clone never presses it, on any build.
- **Strike events** (how a blow met skin or armour) are recorded again, from 0.2.0 on. pre15 and pre16 recorded none on
  these builds: the game stopped setting the value they told a landed blow by. A recording made with them there has its
  hits, clashes and damage, and no strikes. It loads, plays and trains as it always did.

On build 26641406 and every one after it, from 0.2.0 on:

- **Who holds a weapon.** The game now lists every fighter holding a weapon, where it named one. pre16 looked for the one
  name and found nobody, so it saw no weapon lying on the ground (a recording made with it there says there was never
  one), and a fighter it took out of the fight (Free Mode's own in a duel, a clone before it comes back)
  left its sheathed weapons behind in the level.
- **The game's own win** (build 26737211 on). In Free Mode the game now calls the fight won as soon as nobody but you is
  standing, and checks every two seconds: the win music, half speed for a moment, and a level that counts as won from then
  on. A clone duel brings its foe in itself, so that came before the first foe. Fetch holds
  it back there until you have beaten the clone, and `Fetch.log` says so once a level: `fetch: held back the
  game's own win ...`, then `fetch: Fetch's foe is beaten: the game's own win is let through from here in this level`.
  - **From 0.5.2 the win comes quietly.** At the game's next check, within two seconds, Fetch stops its Win Match and sets
    what Win Match sets: the GameMode's `Match Won` and `All Enemies Dead`, and your fighter's `Match Won (Player)`. It
    leaves out the win screen, whose music and half speed looked like being killed. `fetch: the clone is beaten: the level
    counts as won, quietly ...` says so.
  - The level counts as won as before: walking out of the arena offers the next fight, and the give-up key no longer gives up.
    The clone still comes back.
  - `hold_win=game` gives the game's own win screen at that point, as 0.5.1 did. `hold_win=0` lets the win through from the
    start. With `duel=0`, and in a career fight, the win is the game's as before.
  - **The hold starts with the level** (0.5.2) whenever a clone is chosen with `duel=1`, even while its recording is still
    being read. A large recording can take many seconds after the game starts. 0.5.1 held only once it was in, and the game
    called the level won before the clone came. A recording that cannot be read brings no clone, and the fight and its win are
    Free Mode's own.
  - **When Fetch lets a Win Match through,** `fetch: the game's own win goes through (hold_win=..., offline ..., Free Mode fight
    ..., clone duel ..., Fetch's foe beaten ...)` names, once a level, everything the rule was given.
  - (The first 0.2.0 build held the win for the whole level: after beating a clone, giving up or walking out was called a loss.)
- **"You lost" when the clone is out** (every build). The clone is marked Player, as HSMMod marks its fighters. When a
  fighter is out of the fight, down too long, knocked out, a blade at its throat or giving up, the game runs its Lose Match
  on it, and on a Player fighter, with the fight not yet won, that puts up "You lost" and pauses the game. So knocking the
  clone out before the game's win came was called a loss (0.2.x). From 0.3.0 Fetch stops Lose Match on the clone alone, and
  `Fetch.log` says so once a life: `fetch: the clone is out of the fight: the game's own "You lost" for it is stopped (N this
  level)`, N counting the clones. The game no longer marks the clone as given up there, so a knocked-out clone may get up
  and fight on; it still falls, dies and comes back, and the game's win comes as above. Your own loss is the game's as before. A build with no Lose Match: `fetch: this game build has no
  Event Lose Match ...`.
- **Dislocations** are gone from the game for ordinary fighters (build 26737211 on), so a recording's count of them stays 0.
- **Heavier weapons, harder blows** (build 26820056). For the same weapon weight setting the game made a held weapon twice
  as heavy and took out its damping, all damage went up by an eighth, and a wound bleeds twice as fast. Fetch changes none
  of that. A clone plays the
  mouse movement it recorded, so one recorded on an older build may swing wider or later here than its player did. A
  recording made on this build fits it.
- **Armour is read** (every build). pre11 to pre16 read none, so their recordings say both fighters were always bare; from
  0.2.0 on a recording holds what each fighter wore. A replay clone takes those older moments as not known, and plays clips
  recorded against a foe dressed like yours where it has them. An older Fetch reads a 0.2.0 recording as it reads any other.

Recordings and models are the same files on every build, and each loads in every Fetch.

### Shared files

A shared file is untrusted. A model must pass all of these or it is refused whole, the log says why, and nothing crashes: size, version,
a checksum on every block, every part present and in order, layer shapes, finite values, no trailing bytes. What it outputs is clamped,
Talk and the camera lock are masked, and the file name cannot leave `Clones/`. A recording's keys are names of letters, digits and `_`
only, and are only ever called on what the clone itself carries, never on a fighter. A kit must pass `CheckPassportSave` or the clone wears
yours. A `.hsmpack` is never unpacked past the size it says (at most a 1 GB recording), and must come to exactly that size and its
checksum or it is refused whole; the recording it holds is then checked as any `.hsmclone` is.

### Packed recordings

From 0.4.0 a recording is packed inside the `.hsmclone` itself (**`compress=1`**, on by default), and the menu packs older ones on
request. That is the one exception to "every Fetch reads every file": **a Fetch before 0.4.0 cannot play a packed recording.** The
author chose it for 0.4.0. Every Fetch from 0.4.0 on reads packed and unpacked recordings alike.

**How it is packed.** Each run of whole blocks, up to 1 MB, is deflated into one block of a new kind, Packed (9). Its payload,
little-endian: u32 method (1: raw deflate), u32 CRC-32 of the run, u32 its length, then the deflate stream
(`shared/clone/hsm_clone_pack.h`, "Packed blocks"). Each Packed block expanded where it stands gives back exactly the
file a Fetch before 0.4.0 wrote, and Fetch expands a recording that way before it reads it, so it loads as that file does. A run that
does not get smaller stays unpacked. A bad Packed block is where the file ends, as a bad block always was.

- **Recording** (`compress=1`). The recorder packs each piece of play as it writes it, on a thread of its own, so the game does not
  wait on it: about 20 MB an hour, not 55. If a write fails, recording stops (`clone: writing to Clones/ failed; recording stops`).
  Recording into an old, unpacked recording adds packed play to its end. A rename's Name block is not packed.
- **Merging** with `compress=1` writes the merged clone packed too.
- **Pack old recordings** (the menu). Nothing old is changed until you pick it. Enter packs each recording in `Clones/` with at least
  256 KB unpacked, on a thread of its own, while recording waits. Each one is packed, then expanded again and checked against the
  original byte for byte. Only then is it written (as a part file first), and the original moves to `Clones/unpacked/` (a number is
  added when one of that name is there already). If anything fails, the original stays where it was. It does not run in the middle of
  a recorded fight, or with a merge running. The menu shows how far it has got, then what it did.
- **An older Fetch** skips the Packed blocks, so it finds no play and refuses the file. Give it the original from `Clones/unpacked/`
  or `tools/hsmpack.py unblock Ana.hsmclone`, which writes `Ana-unpacked.hsmclone`: exactly the file an older Fetch wrote. `tools/hsmpack.py
  blocks` packs one as the menu does, and `tools/hsmclone.py` reads both. Neither ever writes over a file.
- `compress=0` writes as before 0.4.0, for players who share with older Fetch versions.

```
fetch: compress=1: recordings are packed as they are written
fetch: packing 3 old recordings
fetch: pack old: Clones/Ana.hsmclone 62.5 MB -> 19.9 MB; the original is Clones/unpacked/Ana.hsmclone
fetch: pack old: 3 packed (211.6 MB -> 69.2 MB), 0 left as they were
```

The format check also writes each of its recordings with Packed blocks, and packs the recordings it is given. Today's reader
must load each just as the unpacked one, `hsmpack.py unblock` must give back exactly the unpacked one, and every release before
0.4.0 must refuse it outright, never load part of it.

**`.hsmpack` and `pack=1`**, off by default, are the older way, kept as they were. Recordings are big, about 55 MB an hour, and mostly numbers that repeat. Packing one shrinks it to
about a third (one player's 62.5 MB recording packs to 19.9 MB, in under a second). With `pack=1`, when the game starts Fetch packs
each `Clones/*.hsmclone` into a `.hsmpack` of the same name beside it, on a thread of its own, where there is no pack yet or the
recording has grown since. It goes in as a part file and takes its name only when whole, and is unpacked once and checked before it
is kept. The `.hsmclone` is never changed, moved or removed: it is still the file every Fetch reads, as before.

A `.hsmpack` is the `.hsmclone`'s bytes exactly, deflated (the zlib method: anything that reads zlib reads it): `HSMPACK1`, the
method (1), the recording's CRC-32 and length, then the deflate stream (`shared/clone/hsm_clone_pack.h`). So what
it loads is what the `.hsmclone` loads, in every Fetch.

- **This Fetch on**, with a `.hsmclone` there, plays the `.hsmclone`, and never reads the pack. With only a `.hsmpack` of that name
  (one sent to you), it unpacks it in memory and plays that (`clone: no .hsmclone; Clones/Ana.hsmpack unpacked (62.5 MB from 19.9
  MB)`); the menu offers it as a clone. A pack is not recorded into: recording makes a `.hsmclone`, as always.
- **An older Fetch** does not know `.hsmpack`: it does not offer one, and plays only the `.hsmclone`. `tools/hsmpack.py unpack
  Ana.hsmpack` gives the `.hsmclone` back, exactly, for it (`pack` and `check` too; it never writes over a file).
- Renaming a recording in the menu takes its `.hsmpack` along; with `pack=1` it is packed again from the renamed file at the next
  start.
- A pack is a copy, not a stand-in to record into. If the `.hsmclone` is removed and recording makes a new one of the same name,
  the pack holds more play than it: `pack=1` then keeps the pack and packs nothing for that name (`fetch: pack: Clones/Ana.hsmpack
  holds more than Ana.hsmclone, or other play; it is kept, ...`). A pack is only ever packed over by the recording it holds, grown.

`Fetch.log` says what it packed, and why one was not:

```
fetch: pack: Clones/Ana.hsmclone (62.5 MB) packed into Ana.hsmpack (19.9 MB); the .hsmclone stays as it was
fetch: pack=1: 1 recordings packed, 2 already packed
```

The format check packs each of its recordings as Fetch does and unpacks the packs with Python's zlib: each must come back
to exactly its `.hsmclone`, the file every Fetch release reads. A recording that is already packed (`compress=1`) gains little from
a `.hsmpack`, so `pack=1` packs only the ones that are not.

## The rework

The replay clone is being reworked in parts. The rule is unchanged: what it plays is the player's own recorded input. What
changes is how the moment to play from is chosen, and where the camera points. The fidelity goal is **style-faithful competence**,
not 1:1 frame-for-frame input reproduction: the clone should fight *in the spirit* of the player's recorded habits (spacing,
aggression, weapon and stance choices, swing cadence, kick/grab/thrust rate, mouse intensity, and human-like margin of error) while
adapting to the live fight. Offline held-out `J/F1` is a regression guardrail against style drift, not a veto on changes that
improve live combat and match the player's behavioral distribution in game (`blind_ab` and life stats). Each part is a key in `Fetch.ini`. **From 0.6.2,
`rework=1`, `event_looks=1` and `clone_intent=1` are on by default**; the other parts are off unless you set them. `rework=0`,
`event_looks=0` and `clone_intent=0` give the clone as it played before the rework (a unit test holds it to that, frame for frame).
A `Fetch.ini` that already says `rework=0` (written by 0.2.0 to 0.6.1) keeps it off.
`Fetch.log` says what is on as the clone loads: `clone: rework: off`, or the parts by name. The rework is for `brain=replay`; a
trained model is not changed.

### Seeing what the clone does

- **`look_log=1`** writes a line to `Fetch.looks.csv` (next to `Fetch.log`) each time the clone looks: the time since it came
  in, its life number, the row of the recording it picked (and the row its feet picked, with `split`), what the pick cost,
  whether something that happened made it look, whether its camera was locked, how far the foe was and where, both fighters'
  health, whether it was armed, and the buttons it held. The file is added to and never cleared. It is how play in the game can
  be measured the way the lab measures a recording.
- **`blind_ab=<key>`** is a blind test of one part, `blind_ab=split` say. Each life of the clone has that part on or off, as
  often one as the other, in an order nobody can guess. Nothing on screen says which. When the clone goes down `Fetch.log` says
  `clone: blind_ab: life 3 had split ON`. Fight a few lives, write down which felt more like the player, then read the log.
  `blind_ab=rework` tests the recommended parts together against none of them.
- The clone-thinking panel (`=`) says more with the rework on: `camera locked` while the lock holds the camera, `(something
  happened)` for a look that an event set off, and `feet: ...` for the move the feet play with `split`.
- **A line for each life.** When a replay clone goes down `Fetch.log` says how that life went: `clone: life 3: 48 s, 212
  looks, 41 moves begun (1.2 s each), did 2.1 body parts' worth of damage and took 3.0, pick cost 1.84 on average, camera
  locked 35% of the time; purpose: closing 12% fighting 61% ...`. Damage is read off the health the clone sees. With
  `blind_ab` the next line says which side that life was, so two settings can be held against each other in figures as
  well as in how they felt.

### "That is not me"

**`notme_key=F8`** (any key the menu can use; off by default). Watching your clone, press it when the clone does something you
would not. The move it is playing stops at once, and that move (the second of the recording from where it was picked, and
the feet's move too with `split`) is never played again. `Fetch.log` says `clone: not me: the move it was playing (W guard
R, two-handed sword) is left out from now on; 4 moves are, 0.3% of what it would play`.

Your recording is not changed. The moves left out are listed in `Clones/<name>.notme`, a small text file beside it that is
read each time the clone loads. Delete the file to take it all back. Each line carries a fingerprint of its move, so a list
made for another recording of the same name leaves nothing out of the wrong one, and recording more into the same file
keeps the list. No more than half of what the clone would play can be left out. It is for replay clones; a trained model
has no moves to leave out.

### The fixes

`rework=1` (the default from 0.6.2) turns on the parts below together (and `split`, further down). A part set by its own key wins either way:
`rework=1` with `weapon_gate=0` is all of them but that one.

- **`clone_lock=1`: the camera lock.** Everyone plays with the game's camera lock: with a guard up and a fighter in front, the
  game turns the camera to them. So a recording's camera turns are partly the game's, made for where that foe was. The clone
  used to replay them as recorded, for a foe that is somewhere else. With this on, while the clone holds a guard up and you
  are in front of it (the game's own sweep: 2 to 5 m ahead, 2 m wide), its camera is turned to you by the game's own rule
  (`shared/sync/hsm_lockon.h`) and the recorded turn is not played; with no guard up, or with you on the ground, it plays the
  recorded turn as before. From 0.7.4 it locks whenever the game has the clone in Combat Stance, as the game itself does (an
  alt grip, a chain attack, a hand active, not only a guard up); before, it went by the guards alone and was locked a third to
  half of a fight. The life line says how much of the fight the camera was locked, and why not the rest (`camera lock: on N%,
  off turning to face N%, out of combat stance N%, off in the recording N%, no foe found N%`).
  The mouse still plays as recorded either way, so the weapon moves as the player's did. It turns at
  your own Lock On Strength setting, or the game's default of 0.5 if yours is off. A recording made from 0.2.0 on says
  whether the player had the lock on and how strong, and then that is what is played: where they had it off, the clone
  does not lock either.
- **`clone_loose=1`: weapons on the ground.** The recorder has always kept where the nearest loose weapon lay, and the clone
  was never told where one lies now. With this on it is (the nearest one, found twice a second), and with empty hands and a
  weapon near, where it lies counts in the match, at a quarter of what the foe's place counts. A clone picking a weapon up is
  still the player's own recorded grab landing near one: this makes it choose moments where the weapon lay where one lies now.
- **`weapon_gate=1`: the weapon type.** A moment recorded with another weapon type than the clone has in hand (bare hands are
  a type) costs so much more that it is played only when nothing else is near. A type the recording has under 1000 rows of is
  not gated, so the clone is never left with next to nothing to play.
- **`leave_out=1`: running to nowhere and waiting.** Two more kinds of moment are left out, of the ones that played until now:
  *going nowhere*, the player moving for 4 s or more with the foe 4 m or more away and neither the foe nor a weapon reached by
  the end (running across the map to a fighter who is no longer the foe, say); and *waiting*, a second or more at over 2.5 m
  with no key, no guard and almost no mouse. `Fetch.log` says how much of the recording each is as the clone loads.
- **`foe_cut=1`: a change of foe.** The recorder's foe is the nearest fighter, picked again twice a second. Where another
  fighter took its place the recorded input from there on was for that one. Such places are read off the recording (the foe
  suddenly further than a fighter can move, or suddenly healthier), the log says how many there are, and with this on a move
  ends there and the clone looks again. From this version the recorder ends the stretch of play there itself.
- **`hold_swing=1`: finish the swing.** While the move being played is mid-swing (its next tenth of a second moves the mouse as
  fast as the fastest quarter of the player's own mouse movement), going on with it costs half as much again as usual, so the
  clone cuts fewer swings short to start something else.

Checked in the lab on three players' tuning parts: [the rework, measured](#the-rework-measured).

### Choosing the moment

- **`split=1`: feet and weapon apart** (part of `rework=1`). The clone picked one recorded moment and played all of it: its
  steps, its guard and its swing. The recording has only so many moments, and one where the feet were right and the weapon was
  right at once is rarer than one of each. With this on there are two pickers over the same recording. The *feet* pick by how
  the fighter moves and stands, where the foe is and how it moves, and play the movement keys, run, jump and crouch. The
  *hands* pick by everything but the fighter's own movement and keys, and play the camera, the mouse, the guards and every
  other button. The feet still see a quarter of what the weapon is doing (its speed, the mouse of late, the guards), so a step
  and a swing stay the pair the player made of them. The two look in turn, a tenth of a second apart, not in the same frame.
- **`hold_swing`, `weapon_gate`, `leave_out`, `foe_cut`**: above.
- **`vote=0.5`** (not part of `rework=1`; 0 to 4). Among the moments that fit nearly as well as the best (within half as much
  again), the clone takes the one whose next 300 ms of input is closest to what they all do on average, weighed against how
  well it fits. It scores best in the lab with `split`, and it presses fewer keys and swings less than the player, so it is
  left for a player to judge.
- **`event_looks=1`** (not part of `rework=1`; on unless set to 0, from 0.6.2). The clone looks five times a second. With this on it also looks at once when
  something happens: the foe's weapon goes from slow to fast in reach, the range or the bearing jumps, someone goes down or
  gets up, or the clone is hurt. A look set off this way does not hold on to a swing under way.
- **`sharpness=0..1`** (not part of `rework=1`). The player's moments are put in kinds: the weapon type, how far the foe was,
  whether its weapon was fast, and what the player did next (swung, guarded, stepped, or nothing). A kind's worth is what its
  moments dealt less what they took in the next 1.5 s, against the player's average. At 1 a moment of the best kinds costs up
  to a quarter less and one of the worst a quarter more, so the clone leans to what worked for the player. It is still only
  their own moves. One moment's own luck is not used: it says too little.

### Purpose

**`clone_purpose=1`** (not part of `rework=1`). The clone picks the recorded moment that looks most like now, and nothing tells it
why the player was doing what they did there. A run across the arena to a weapon and a run to nowhere look alike for most of
their length; so do a step in and a step that was the start of standing off. So it could start for you and stop a third of a
second later, because another moment came to fit a little better.

With this on every row of the recording is given a purpose by hindsight, from what came of it in the next 4 s of the same
stretch of play (`shared/clone/hsm_clone_purpose.h`):

- **getting up**: the player was on the ground;
- **finishing**: the foe was on the ground, within 2.5 m, and the player hurt it again before it was up;
- **letting a downed foe be**: the foe was on the ground, within 2.5 m, and the player did not (where the recording has the
  fight's events; where it has none, a foe on the ground is all *finishing*, as nothing says otherwise);
- **fetching**: empty hands, a weapon lying near, and a weapon in hand within 4 s;
- **fighting**: a standing foe within 2.5 m;
- **closing**: further off, a movement key held, and the foe 0.5 m nearer or within 2.5 m inside 4 s;
- **holding off**: further off and not closing, standing or moving.

In a fight the clone's purpose is what it sees, where that settles it (it is on the ground, you are, you are in reach).
Otherwise (far from you, or empty-handed with a weapon near) it is the purpose of the recorded moment that fits best right
now. It then **stays with that purpose** for about as long as the player stayed with it at a time (half to one and a half times
their average), and moments of another purpose cost more, so they are played only when nothing of its purpose is near.
Whether to go for a weapon is decided once each time its hands are empty with one near, and while it goes for one its camera
is turned to the weapon, not to you. Whether to finish you on the ground or let you be is decided once each time you go
down, the same way, and kept until you are up: this is the nearest the clone comes to the player's aim in a fight.

Two checks keep it honest. A purpose the recording shows in under 200 rows (about ten seconds) is never chosen: there the clone
plays as without one, and the log says so. And closing or fetching that gets no nearer in 3 s is given up: for the next 8 s
no purpose is asked and the clone plays as it did before. `Fetch.log` counts those when the clone goes down.

As the clone loads the log says what the recording came to: `clone: purpose: the recording is 12% closing, 39% fighting, 6%
fetching a weapon, 4% getting up, 11% holding off, 21% finishing a downed foe, 8% letting one be`, and `with empty hands and a weapon lying near the
player went for it 52% of the time; far from the foe they were closing 52% of the time`. The panel (`=`) shows the purpose, and
`Fetch.looks.csv` has it at each look.

It is not a plan. The clone still plays only the player's recorded input; this picks which of it.

### Style

As a replay clone loads, `Fetch.log` says what its recording shows of how the player fights, from the fight's events:

```
clone: style: where its hits landed: head 28%, chest 21%, right arm 17%, left arm 15%, left leg 11%, right leg 5%, belly 3%
clone: style: of its damage where the foe's armour is known, 31% was on a part with armour on
clone: style: a foe went down near it 75 times, and it struck the foe on the ground 25 of them (33%)
clone: style: after a swing to the left: most often a guard (75%)
```

The second line reads `the recording does not know the foe's armour where it did damage` until there is play recorded from
0.2.0 on (the armour reader before that saw none). These lines change nothing in how the clone fights. They are there so a
player can see whether the recording holds the habits they think it does: a clone will not go for bare parts unless its
player did, with the armour known, often enough to show here.

**`sequence=0..1`** (not part of `rework=1`) holds the clone to the player's order of moves. Each row's move is what the player
did in the tenth of a second after it: a swing to the left, a swing to the right, an overhead or a thrust (the mouse moving
more up and down than across), a guard, a step, or nothing. The recording says how often each followed each. At 1 a moment
whose move never followed the one the clone is playing costs a quarter more, one that followed it as often as any costs
nothing more, and the rest fall between. After a move that was followed by something else under 30 times nothing is changed.
With `split` it is the weapon's picker that is held to it.

### Whom it fights

With `duel=0` Free Mode's own fighters stay in, and **`clone_target=`** says which of them the clone fights. It plays its player's
recorded moves against that one, as it does against you: where that fighter is, how it moves, its weapon and its armour and
health are what the clone sees as its foe.

- `player` (the default): you, always, as before.
- `nearest`: the nearest fighter standing.
- `threat`: the one most dangerous to it now: near, facing it, and armed (an unarmed one counts a little over half).
- `weakest`: the one with the least health left; of those alike, the nearer.

A fighter on the ground is picked only when none is standing. It sticks with whom it has: it turns to another only once that
one has been clearly better (by about a seventh of the rule's scale) for a second together, and at once when the one it has
dies or leaves. It looks again four times a second. `Fetch.log` says each time it turns: `clone: target (threat): now another
fighter, 2.5 m off, armed, 30% health`. With `duel=1` (the others leave) the setting does nothing, and the log says so once.
The recording's own foe was the nearest fighter, so which of several its player would go for is not learned: the rule is the
author's choice.

### Fight phases and signature habits

Two more settings, neither part of `rework=1`, both 0 to 1. Neither changes what is played: the clone still plays its player's
own recorded input, and these change only which recorded moment it picks.

**`phases=0..1`.** A fight goes through phases, read off both fighters' health each look: **fresh** (both above 95%),
**even**, **ahead** (15 points or more above the foe), **behind** (15 or more below), and **foe down**. Every moment of the
recording has the phase it was recorded in. At 1 a moment from another phase than the one now costs a quarter more, so the
clone plays as its player did when ahead and when behind: a player who turns careful when behind is careful in the clone too.
A phase with fewer than 300 moments in the recording is not held to (the clone would play those few over and over): in it the
clone plays as without the setting. As the clone loads `Fetch.log` says how much of the recording each phase is:
`clone: fight phases: fresh 31% even 40% ahead 12% behind 14% foe down 3% (too few, not held to)`.

**`habits=0..1`.** A player's signature is what they do far more often in one kind of moment than anywhere else. A kind of
moment is how far the foe is (close, in reach, near, far), what it is doing (its weapon coming fast and in reach, it is on
the ground, or neither) and whether the player was just hurt: 24 kinds. A move (as `sequence` names them: a swing left or
right, an overhead or thrust, a guard, a step, nothing) is a habit in a kind of moment when the player made it there 40 times
or more, a quarter of the time or more, and one and a half times as often as they make it overall or more. At 1 a moment of
a habit costs up to a fifth less (the full fifth at three times as often), so the clone keeps the habit. `Fetch.log` lists
the strongest five as the clone loads:

```
clone: signature habit: the foe close, its weapon coming fast, it makes a guard 61% of the time (2.4 times as often as elsewhere, 212 times)
```

or `signature habits: none stands out` when no move is far more usual in one kind of moment than elsewhere. With
`sharpness` too, the two multiply. Both can be tried blind (`blind_ab=phases`, `blind_ab=habits`).

### A net for the feet

**`feet_net=0..1`**, part of `rework=1` from 0.7.4-beta9 (1 unless set; off unless set before; `feet_net=0` turns it off). As the clone loads, a small net (23 inputs, 32 hidden, 9 outputs) learns from the
recording which way its player's feet go in the next 300 ms: standing, or one of eight ways (forward, back, left, right and the
four between), from W, S, A and D held. It sees what `split`'s feet see: the fighter's own movement, where the foe is and how it
and its weapon move, the keys held, and the mouse of late. It does not play anything. Replay stays first: each look, the
recorded moments whose footwork the net thinks less likely now cost more (up to 30% more at 1, for a way it gives no chance),
so among moments that fit about as well, the clone picks the one whose feet go the way its player's would. With `split=1` it
is the feet's choice that leans; without, the one choice for both.

It trains on the moments the clone plays, at most 120,000 of them spread evenly over the recording, the same way every time
(its own seed), in under half a second on a long recording; with fewer than 2,000 it is not trained and the feet pick as
without it. `Fetch.log` says, as the clone loads:

```
clone: feet net: trained in 285 ms on 66733 moments; it puts the player's way first 63% of the time (always "stand" would be 31%)
```

Nothing is written to the recording or beside it. `blind_ab=feet_net` tries it blind.

### The arena's edge

**`arena_edge=0..1`**, not part of `rework=1`. A recording keeps where the fighters were, not where the level's walls, fences
and drops were, so a replay clone plays its player's footwork as if the floor went on for ever: it can back into a wall the
player would have turned from, or step off a ledge. With `arena_edge` on, twice a second the clone looks round itself eight
ways (ahead, back, left, right and the four between, taken from where its camera faces, as W, S, A and D move it): a line at
its pelvis's height out to 3 m finds a wall or fence, and the floor 0.75 m and 1.5 m out finds a drop (gone, or a metre or more
below the floor under it). Fighters and what they carry are looked through. Replay stays first: a recorded moment whose
footwork steps towards something nearer than 1.5 m costs more, up to twice as much at 1 for a step straight into it (a
diagonal step counts half of the ways either side of it too), so among moments that fit about as well it picks one that goes
the open way. With nothing within 1.5 m it changes nothing. With `split=1` it is the feet's choice that leans; without, the
one choice for both.

`Fetch.log` says so once as the clone loads, and then what is near when that changes (at most every 2 s):

```
clone: arena_edge 1.00: it looks round twice a second; footwork towards a wall or a drop within 1.5 m costs up to 100% more
clone: edge: a wall 0.8 m back left; a step that way costs 1.47 times
clone: edge: open 3.0 m round it; the feet pick as without it
```

It cannot be measured in the lab, which has no level: a recording keeps no walls. Nothing is written to the recording or
beside it. `blind_ab=arena_edge` tries it blind.

### Finding its way

**`clone_path=1`**, not part of `rework=1`. A recording's fights were mostly in the open, so what its player did with a foe far
off was walk straight at them; with a wall or fence between, a replay clone walks into it. With `clone_path` on, when you are
more than 3 m off and out of its sight (no clear line from its pelvis, or its knees, to you), twice a second it asks the game's
own navigation for the way to you: the path on the navmesh the game's fighters walk by (FindPathToLocationSynchronously). When
that path goes round something (a tenth longer than the straight line, or more), the clone sees you as if you stood along it:
1.5 m on down the path, as far off as the path is long, with your head, your movement and your weapon turned the same way. It
then plays its player's own moves for closing on someone that way, and its camera turns down the path as theirs did running at
someone. Replay stays first: it plays nothing of its own, and in sight, near, or with a straight path, it changes nothing. A
path more than 1.5 s old is not used. Only the replay clone has it; a model sees you where you are.

`Fetch.log` says when it starts going by a path, and when it goes straight again (at most every 2 s):

```
clone: path: the foe is 5.0 m off and out of sight; it goes round by the game's navigation, 7.2 m, now 40 degrees left
clone: path: the foe is in sight (or near); it goes straight at it, as recorded
```

A level with no navigation, or a build whose call is not as expected, gives no paths (`nav: ...` once), and the clone goes as
without it. It cannot be measured in the lab, which has no level. `blind_ab=clone_path` tries it blind.

### Aiming the tip

**`tip_aim=1`** (0 to 1), not part of `rework=1`. A replay clone plays its player's mouse as recorded, so a swing goes where it
went against the recording's foe; against you, stood a little higher, lower or to one side, it can pass over your head or wide
of you. With `tip_aim` on, at each look during a swing (its tip moving fast, armed, you within 2.5 m now and the recorded foe
within 2.5 m then), the clone works out where the player's tip was against their foe's head in the moment it plays, puts that
against your head now, and turns its camera the few degrees between that and where its own tip points. The turn is eased in
and out over about a tenth of a second and is at most 8 degrees each way (times `tip_aim`). Replay stays first: the mouse is
still the player's, only the camera is nudged, and out of a swing it does nothing. The camera lock comes first: while
`clone_lock` holds the camera, `tip_aim` does nothing. A model clone does not have it.

`Fetch.log` says it is on when the clone loads, and each half minute what it did:

```
clone: tip_aim 1.00: during a swing in reach its camera turns up to 8 degrees so the tip comes at your head as the player's came at their foe's (not while clone_lock holds the camera)
clone: tip aim: 14 swings aimed, the camera turned 3.2 degrees on average
```

The tip is moved by the game's physics, not set, so whether the nudge brings the blow on target can only be told in game; the
lab cannot measure it. `blind_ab=tip_aim` tries it blind.

### How long it keeps to a move (stay)

**`stay=0.5`** (0.25 to 1), not part of `rework=1`. At each look (five a second) the replay clone may go on with the move it is
playing or take a closer fit. Going on is taken at `stay` of its cost: 0.5 when not set from 0.7.4 (0.75 before). Lower keeps a move on
longer, so a swing is played out instead of cut short; 1 gives the move playing no bonus. In 0.2.1's playtest the clone
began a new move every 0.3 to 0.4 s and did almost no damage in most lives. In the lab 0.5 made clips run about 600 ms at
the median and cost a little on the duel score, which cannot tell how hard a clone hits; so it is a setting to feel, not
the default until 0.7.4. In play the 0.75 default cut a polearm player's 354 ms swings into pieces of 0.2 to 0.3 s and lost every
fight, while a `blind_ab=stay` run at 0.5 held 35 of 38 attacks whole and won, so from 0.7.4 0.5 is the default. `Fetch.log`
shows a set value in the rework line (`clone: rework: ..., stay 0.50`), and each life's `moves begun (N s each)` says how long
the moves ran. `blind_ab=stay` plays half the lives at 0.5 and half at 0.75, as before.

### Whole swings and the player's clock (clone_intent, 0.5.0)

Until 0.5.0 the replay clone only answered. At each look it took the recorded moment closest to what it saw, and it had no
idea of an attack as a whole or of when one is due. Three causes were found in the code and the recordings, and 0.5.0 has a
part for each:

- **It dropped its own weapon** (`keep_weapon`). In the game a grab key let go within 0.25 s throws what that hand holds, and
  one held longer sheathes it. The clone changes clips several times a second, so a recorded grab press was often cut into a
  tap, and the weapon fell at full health with the foe metres away. The trained models always hid such presses; the replay
  clone did not.
- **It played pieces of swings** (`clone_intent`, whole swings). The closest moment is as often the middle of a swing as its
  start, and the next look leaves it anywhere. A swing entered half way has no wind-up, and one left half way hits weakly or
  not at all.
- **Nothing made it start** (`clone_intent`, the urge). The player waits a little under half a second at the median between
  attacks in reach. The clone had no clock for that at all.

**`keep_weapon=1`**, on unless set to `0`, with or without `rework`. A grab press plays only from its recorded start, and then
for exactly its recorded length, across clip changes; a clip entered with the key already down plays none of it. A hand that
holds a weapon (or the left hand on the shaft) plays a press only if the player's hand held something as that press began (the
recording's row at or before its first sample): the player's own throws, drops and sheathes are played as they made them, and
their pick-ups, which would throw what the clone holds, are not. An empty hand plays every whole press. `shared/clone/hsm_clone_grab.h`.

In the game a grab key let go within 0.25 s with a weapon in hand throws it (`Willie_BP` `InpActEvt_Grab_*`: `Set Up ... Hand
Weapon` with `Dropped With no Damage` false, so `Just Thrown` is set and the weapon can hurt as it flies); held longer, it
sheathes. A weapon knocked out of the hand is no input at all (`ReceiveTick`: the grip's constraint force beats its strength,
and the weapon is let go with `Dropped With no Damage` true), so `keep_weapon` never stopped that and never could. After it the
hand reads empty at the next look, and the clone's pick-ups play again. 0.5.0 kept back every press begun with a weapon in hand,
the player's own throws too; 0.5.1 plays those.

`Fetch.log` says `clone: keep_weapon: ...` as the clone loads, and each time a weapon still leaves its hand, `clone: weapon:
left its hand at N s, playing row R, grab presses since it came in: P played, K kept back`, then either `; T s after it played a
grab press of the recording with it in hand (the player's throw, drop or sheathe; L so far)` (a press of its own within 1.5 s)
or `; no grab press of its own with it in hand just before: knocked out of its hand`. Each life line adds `grab presses: K kept
back, P played (L with a weapon in hand: the player's throws, drops, sheathes)`.

**The attacks in a recording.** As a recording loads, `shared/clone/hsm_clone_moves.h` cuts it into attacks: runs of the
player's own fast mouse (`Db::MidSwing`: their 75th percentile of mouse speed, over the next 100 ms) with a weapon in hand,
both standing and the foe within 3 m, or the foe down within 2.5 m; runs whose starts are under 200 ms (`kMoveJoinMs`) apart
are one attack. Each row of the recording is then the start of an attack, the middle of one, the start or middle of one on a
foe down, or none. The same cut gives the player's timing: how long they waited between two attacks in reach (median and
90th percentile), how soon they attacked after coming into reach, and the range they began attacks at. `Fetch.log` says it
once: `clone: moves: N attacks (M on a foe down, at S% of the rate on a standing foe in reach), L ms long at the median; waits between two in reach W ms at the median, X ms
at the 90th percentile; ...`. A weapon type with fewer than 50 attacks gets no `clone_intent`, and the log says so. Nothing is
written to the recording: every recording of every version is cut the same way as it loads.

**`clone_intent=1`** (`shared/clone/hsm_clone_intent.h`). A small director above the search, at each look of the hands. It
never picks an input itself: it only says what rows of each kind cost, times (`Mind::sorts`, slot 3, every factor 1 or more,
so the search stays exact), and whether the attack playing is held. Every input played is still the player's own.

- *Whole swings.* The middle of an attack costs 3 times as much, so a swing is entered at its start. One begun at its start is
  held to its recorded end, 1.2 s at most, and let go at once if the clone is hurt, goes down or loses its weapon. Guards and
  steps are not held (this is not `stay`).
- *The urge.* In reach and armed, a clock runs from the end of the last attack. Past the player's median wait, what is not
  the start of an attack costs more and more, up to 3 times at their 90th percentile; past that, 8 times, so an attack starts.
  Which attack is still the recorded start that fits the moment best. From 0.7.4, a kick (the game's Jump input), a grab or a
  thrust playing in reach stops the clock as an attack does: only a mouse swing counts as an attack here, so before, a kicker's
  or grappler's own attacks ran the clock up and the clone was pushed off them into a swing. The attacks line says how long
  (`N s of kicks, grabs or thrusts in reach (no wait)`).
- *Finishing.* The foe down within 2.5 m: what is not the start of an attack on a foe down costs more, by as much as the
  player was keen to finish. Their keenness is their rate of attacks on a downed foe near them over their rate on a standing
  one in reach (`clone: moves: N attacks (M on a foe down, at S% of the rate on a standing foe in reach)`, at most 100%); the
  cost is 1 + 3 x that, so up to 4 times. A player who never struck a downed foe leaves a clone that does not either, and it
  never forces a strike: the closest moment of the recording still decides. (0.5.0 pushed 8 times for every recording with
  any such attack.) `clone_finish=0` (or `player`) leaves it out: `clone: rework:` then says `clone_intent (no finishing)`.
- *Getting up* (`clone_rise`, with the rework, from 0.7.4). On the ground, the rows of the player's last half second before they
  got up (their own `GetUp` events) cost half, for both halves of the split: the clone gets up as they did instead of thrashing
  about on the floor. `clone_rise=0`: off.
- *Closing in* (`clone_close`, with the rework, from 0.7.4). The recording says how long the player stayed out of reach (armed,
  both standing, the foe 0.3 m or more past their reach with that weapon) before closing in: `clone: moves: ... out of reach N ms
  at the 90th percentile`. Past that long out of reach, rows of hanging back there (out of reach and not stepping towards the
  foe) cost 1.5 times. It is the player's own patience: a rusher's clone closes in soon, a patient or baiting one's waits as long
  as they did. A recording with fewer than 20 such times gets none of it. `clone_close=0`: off. On the three split recordings
  the times out of reach are 3.4, 1.1 and 1.7 s at the median and 5.7, 3.7 and 4.7 s at the 90th percentile (153 to 226 of
  them), and three in four of the rows out of reach are hanging back. Getting up is rare in a recording (one to three times in
  each of them), so `clone_rise` leans on the few ways the player got up.
- Far off, unarmed, on the ground, or holding a weapon type with too few attacks: none of the rest; the clone is as before.

`Fetch.looks.csv` has three new columns at the end of each line: `intent`, what the director was doing (`off`, `calm`, `urge`,
`forced`, `finish`, `held`); `row_kind`, the kind of row played (0 none, 1 an attack's start, 2 its middle, 3 and 4 the same on
a foe down; from 0.7.4, 5 getting up and 6 hanging back out of reach); and `idle_ms`, the time since the last attack. Each life's line in `Fetch.log` (now written for every
life: when the clone goes down, when you do, and when the fight ends with it standing) ends with `attacks: N begun at the start
(H held whole, C cut short, F forced by the clock, K finishing), E entered half way; grab presses: K kept back, P played; weapon
left its hand N times`. `blind_ab=clone_intent` and `blind_ab=keep_weapon` work.

**On by default from 0.6.2** (on the author's play), and not part of `rework=1`; `clone_intent=0` turns it off. Up to 0.6.1 it was off:
the rule for its default was fixed before the lab ran (below), that it would be on only if some setting of it won more touches in
the lab duel than the clone without it, clear of noise. None did. `blind_ab=clone_intent` gives a fair look. It does what it is for: the clone begins
its swings at their start and plays them to the end four to five times as often, and almost never comes in half way. The lab
cannot tell whether such a swing lands harder (it has no hits, blocks or weight); the game can.

### The audit's parts (0.7.1)

0.7.1 takes in an outside review of the clone's code against the game's own rules. The fixes take effect at once (a wrong
threshold, the camera lock's turn at half the game's speed, a habit label swapped, a loose weapon only the feet saw, one reach for
every weapon type, the foe picked again every half second). What is new behaviour has a key of its own, each one `blind_ab=` can
take:

| Setting | What it does |
|---|---|
| `intent_breaks=1` | On unless 0. A whole swing `clone_intent` holds is let go when its foe goes down or steps out of reach. |
| `axis_carry=1` | On unless 0. The game plays no more than a set amount of mouse in one frame. At a low frame rate the clone's frame can hold more than that: what is past it plays on the next frames instead of being lost (from 0.7.4: up to six frames and two and a half frames' worth, and a turn back lets go of what is still to play; before, two frames and one frame's worth). |
| `aim_overflow=1` | On unless 0, with `axis_carry` (from 0.7.4). While the clone aims (Combat Stance or a hand active), what a frame's mouse has past the game's limit goes straight into the game's aim target (`Aim Vector_0`), at the least the game would have put there (it moves the target two or three times a frame; this counts once), instead of being carried. So a fast swing of a recording made at a higher frame rate reaches as far as the player's did. `Fetch.log` says per life how many frames did. |
| `keep_guard=1` | On unless 0. When the clone changes moves while guarding, a guard the new move raises again within 150 ms is held over the change, so the game does not see a release and a second press (a thrust) or flip the hand toggle. |
| `splice_guards=1` | On unless 0, with `keep_guard` (from 0.7.4-beta3). Three more guards at a cut: no second guard press within 0.5 s of the last (the game's double press, a thrust), no two-handed weapon let go by one hand in the first 0.5 s after a cut (Left Guard alone; after that the recording's own plays, so a one-hand switch or Classic Half Swording stays), and Swap Hands only from where the player pressed it, at most once a second. The life line counts each. |
| `mouse_scale=1` | On unless 0. A recording made at more than one mouse sensitivity is matched at the one most of it has. One sensitivity: the clone plays exactly as before. |
| `combat_looks=1` | On unless 0. Grabbed, a hand stuck, or blades meeting: the clone looks again at once and lets go of a held swing. Before 0.7.4 a replay clone, Fight for me and hired Fetches never read their fight, so it never happened (`looked again ...: 0 times` in every life); from 0.7.4 they all do. |
| `swing_feet=1` | On unless 0, with `split=1` and `clone_intent` (from 0.7.4). While the clone holds a swing whole, its feet hold their move too, and are let go at the same moments (hurt, a clash, the swing's end). Before, the feet looked again every 200 ms mid-swing. The steps then come from the swing's own clip, whatever the weapon (or none), so the step and the swing are the pair the player made. The life line says how long (`swing_feet: N s`). From 0.7.4 the feet also see the weapon at half its usual weight, up from a quarter, so outside held swings too a step fits the swing better; this is part of `split` and stays with `swing_feet=0`. |
| `recall_lives=1` | With `rework` from 0.7.4 (off unless 1 before). A move the clone was hurt playing costs up to a quarter more in its next lives, halved each life. `0`: off. |
| `hands_vel=` | 0.5 with `rework` from 0.7.4 (off unless set before; 0 to 1). With `split=1`, the weapon's half also minds how the clone itself is moving. `0`: off. |
| `std_weights=1` | Off unless 1. What it matches on is weighed by how much each thing varies in the recording: from 0.7.4 over the weights the rework gives (grip and reach included), shared only among the parts of one thing (a place's x, y and z, a movement, the two mouse turns); flags (the keys, the guards, the grip, armed) keep theirs, since a seldom-set flag would take its block's whole weight (a seldom-used guard took 3.5 of the pair's 4 on a real recording). |
| `reach_weights=1` | With `rework` (from 0.7.4). The foe's pelvis (features 17, 18) counts 1.5, its head (19..21) and weapon tip (24..26) .75, all up from .25; the guards (39, 40) count 2 and Run (41) 1.5, down from 4. So the clone is matched first on where its foe is, and a player who sprints or guards a lot is not held in it out of reach by their own last input. On the lab's held-out match it copies the player's next input a little less (see "Weights, measured"); it is on for the fight, which the lab cannot score, and `blind_ab=reach_weights` decides it. `0`: off. |
| `tip_aim=`, `sharpness=` | With `rework` from 0.7.4: `tip_aim` 0.6 (the tip comes at the foe's head only as near as the player's came at theirs, never nearer) and `sharpness` 0.25 (gentle: a kind of move's own worth changes its cost by at most a sixteenth). `0` turns either off; `blind_ab=` sets the ON side to these values. |
| `clone_intercept=1` | With `rework` and `clone_intent` (from 0.7.4). In reach, and gone (`intent_breaks`), go by where the foe will be 250 ms on at the speed the two close (`PredMetres`: the foe's movement less the clone's, along the line between them; never under 0, never more than half a metre past where it is), against the player's reach measured the same way at the moves they began. A rushing foe is in reach a swing's start before it arrives; one backing off is not yet. The life line counts `in reach early ... not yet ...`. `0`: off. |
| `anticipation=` | 0.5 with `rework` from 0.7.4-beta9 (1 in beta6 to beta8; off unless set before; 0 to 1, from 0.7.4; `shared/clone/hsm_clone_anticip.h`). Each row gets the foe's last 0.4 s as four values: how much nearer it came in 300 ms, whether its tip went faster than 3.5 m/s 120 to 400 ms ago and is now under 2 (it has just swung: an opening), and its tip's way in the last 150 ms with the camera's own turn taken out. Worked out at load from the rows of any recording (nothing is added to the file) and from the clone's own frames in play, at fixed times back, so a 30 Hz recording and a 60 Hz game agree (unit-tested). A row whose four differ costs anticipation x .5 x their squared difference more; a row or a clone without 0.4 s of unbroken play behind it, nothing. Seen v2 keeps no foe aim vector, so the wind-up's direction comes from `foe_windup`'s arms only. `0`: off. `blind_ab=anticipation` tries 0.5 against off (lab: within noise, below). |
| `rhythm=` | 0.35 with `rework` from 0.7.4-beta9 (1 in beta6 to beta8; 0 to 1; `shared/clone/hsm_clone_rhythm.h`). Each row gets the last 5 s of its fight as six values: how each fighter's stamina went, the share of that time each was swinging (the player sprinting counts too), how much nearer the foe came, and the damage dealt less the damage taken. Worked out at load from the rows of any recording (nothing is added to the file) and from the clone's own looks in play. A row whose six differ costs rhythm x .35 x their squared difference more; a row or a clone with under 2 s of unbroken play behind it, nothing. With 200 rows or more to learn from, a small net trained as the clone loads also says which of four postures (press, trade, reset, circle) the player took 1.5 s on from 5 s like these, and rows of another posture cost up to 30% more at 1. The life line counts the looks by posture. `0`: off. `blind_ab=rhythm` tries 0.35 against off. Not measured in the lab. |
| `combat_aware=1` | With `rework` (from 0.7.4-beta6). Things a recording already kept and the match did not count: the foe's weapon reach, its off hand, its health and stamina, which way it faces, and the clone's own health; and from recordings with the Seen block's version 2 or 3, where the weapon is held (the aim), the grips, the stance and the off hand's tip. Older rows add nothing. `0`: off. |
| `stamina_mgmt=1` | With `rework` (from 0.7.4-beta6). The clone's own stamina counts .8 in the match (.0625 before), for the feet and the weapon, so out of breath it plays what its player did out of breath; and under 30% of its stamina `clone_intent` does not urge or force a swing, nor urge closing in. `0`: off. |
| `grip_weights=1` | With `rework` (from 0.7.4). The weapon's half also matches the clone's own grip: the left hand on the shaft, the alt grip and the mordhau (features 46 to 48, weighed .5, 1 and 1). So a swing made in the alt grip is matched to one the player made in it. `0`: off. |
| `foe_windup=` | Off unless set (0 to 1, from 0.7.4). The clone reads its foe's wind-up as a fighter does: a hand raised over the shoulder, drawn back, or thrust out, else neutral (`shared/clone/hsm_clone_windup.h`). Recordings from Fetch 0.7.1 on keep where the player's foe's arms were at each moment (the Seen block's version 2); moments of another wind-up than the clone's foe's now cost up to 1 + this times as much, so a raised arm is answered as the player answered one. A recording from before 0.7.1 has none and plays as before (`Fetch.log` says so). Its thresholds come from the body's proportions, not from recordings: none on the lab's machine has the arms, so it is off until `blind_ab=foe_windup` says. The life line counts looks by the foe's wind-up (`foe_windup: looks with the foe neutral N, raised N, ...`). |
| `situ_weights=1` | Off unless 1. In reach, with you down, or when it is hurt, what matters there counts more. |
| `clone_seat=1` | Off unless 1. The clone's own fight is recorded to `Clones/seat/<name>.seat.hsmclone` ([The clone's own fight](#the-clones-own-fight-clone_seat1-071-on)). |
| `lab_gauntlet=40` | The rounds the lab gauntlet's arrow-key code starts (after 0.7.4-beta1; [The lab gauntlet](#the-lab-gauntlet-lab_gauntlet-after-074-beta1)). `0`: the code does nothing. |

`tip_aim` now also works while `clone_lock` holds the camera: its turn adds to the lock's. The search for the closest moment reads
a packed copy of the features it weighs, 1.3 to 1.5 times faster on the three test recordings, and picks the same moments to the bit.

### Weights, measured

The lab's one-step score (J), train to val on the three split recordings, tuned on the even val queries and scored
on the odd ones (never the test split). Mean of the three:

| Weights | J | guard F1 | mouse r |
|---|---|---|---|
| base (`kWeights`) | .416 | .705 | .341 |
| `std_weights` | **.439** | .713 | .319 |
| `situ_weights` (melee .5, foe down 1, hurt 1) | .414 | .717 | .321 |
| split hands, `hands_vel` 0 / 1 | .334 / .336 | .724 / .730 | .300 / .321 |

`std_weights` is the only one with a clear gain on held-out rows; `situ_weights` is no better than without. All three stay off by
default until the blind steps say otherwise: how the clone feels to fight decides, not the lab alone.

0.7.4, the same ruler (`measure`, train to val, each player on their own; J, key F1, guard F1, mouse r):

| Weights | polearm player | grappler | kicker |
|---|---|---|---|
| base | .364 / .640 / .862 / .421 | .438 / .552 / .466 / .308 | .451 / .620 / .837 / .351 |
| + own grip (46..48: .5, 1, 1) | .363 / .639 / .854 / .433 | .454 / .559 / .494 / .332 | .455 / .614 / .837 / .360 |
| foe nearer weighed up (17, 18: 1.5; 19..21, 24..26: .75), guards 2, run 1.5 | .338 / .609 / .704 / .379 | .433 / .522 / .467 / .310 | .422 / .584 / .821 / .345 |
| split (coupled) + vote | .392 / .721 / .934 / .424 | .489 / .628 / .500 / .309 | .468 / .676 / .864 / .365 |
| split (coupled) + vote + own grip | .392 / .721 / .933 / .428 | .491 / .628 / .497 / .316 | .469 / .676 / .860 / .374 |

The grip is about even for two of the three and better for the grappler. Under split, the default, it is within noise: mouse
+.004 to +.009, guard -.001 to -.004. It is on with the rework for the author to judge in play (`grip_weights=0` turns it off). Weighing the foe's distance up and the guards and run down, proposed
to keep sprinters and guarders from being stuck in their own motion, is worse for all three on every score. The author asked for
it anyway, for the fight rather than the copy: it is `reach_weights`, on with the rework, and `blind_ab=reach_weights` decides.

Wave 4, the same ruler (`measure`, three split recordings; paired against the base over 15 s blocks, 95% intervals; "pooled"
is the reliable summary, J on some variants carries an artefact). The lab's matcher is the 0.6 one, so "0.7.4 defaults" means:
coupled split, sharpness .25, stay .5, grip and reach weights; `tip_aim`, `recall_lives`, `hands_vel` and `clone_intent` are not
in the lab. Shape: the mean distance of the clone's hold, gap, swing and idle lengths from the player's (lower is closer).

| Variant | pooled, polearm player | grappler | kicker | shape (base .231 / .220 / .131) |
|---|---|---|---|---|
| anticipation .5 | +.001 [-.008, +.010] | +.003 [-.004, +.010] | -.007 [-.016, +.001] | .222 / .238 / .114 |
| anticipation 1 | +.001 | -.001 | -.008 | .229 / .260 / .135 |
| anticipation 2 | -.010 | -.007 | -.009 | .227 / .250 / .119 |
| 0.7.4 defaults | +.020 [-.006, +.044] | +.024 [-.002, +.051] | +.004 [-.014, +.020] | .217 / .192 / .103 |
| 0.7.4 defaults + anticipation 1 | +.012 | +.027 | +.003 | .206 / .203 / .114 |
| 0.7.4 defaults without reach_weights | +.040 [+.015, +.065] | +.051 [+.032, +.068] | +.020 [+.004, +.035] | .232 / .178 / .077 |

Anticipation moves the match by under .01 either way at .5 and 1, and does not cut clips shorter (a clip's median length and the
cuts a second stay within a few percent), so it stayed off for the blind steps. It came on with `rework=1` at 1 in 0.7.4-beta6,
together with `rhythm` at 1, without a lab or a blind result; from 0.7.4-beta9 the two are .5 and .35, for with both at 1 the
clone was more cautious than its player in the author's play. `blind_ab=` sets each ON side to its new value, against off. `reach_weights` costs .02 to .03 of the pooled
match against the same defaults without it, for all three, and brings the shape closer for one player of three.

## What has been measured

All of this is offline, on one player's recordings (3.41 h usable). None of it shows how a fight feels in game.

The rule for making the model the default was fixed before the test, in `docs/measurements/RULE.md`. Recordings were split by
recording. Everything was tuned on the validation set, and the test set was run once, through the shipped code and the real file. The
saved output is `docs/measurements/TEST_RESULT.txt`. **The model passed every rule, so `auto` preferred it**, up to 0.2.1. From
0.2.2 `auto` plays the recording: these figures say how well each predicts the next 300 ms of input, not which is more like the
player to fight, and in play that was replay ([Trained models](#trained-models-being-phased-out)).

Next 300 ms on the test set: 30 recordings, 0.72 h, 9789 moments.

| | Model | Replay | Repeat last 300 ms | Random |
|---|---|---|---|---|
| Change score J | .459 | .437 | 0 | .187 |
| Key F1 | .670 | .637 | .666 | .221 |
| Guard F1 | .925 | .918 | .929 | .266 |
| Mouse correlation | .432 | .374 | -.240 | .001 |

The J difference is +.021, with a 95% interval by recording of +.001 to +.035. That is a narrow pass on one training seed, and seed
noise on a single net was about that size. Swings stay sharp: mouse size is 91 and 104% of the player's by RMS, and 87 and 98% at the
99th percentile. On its own training rows the model scores J .507 and mouse .543, so it memorises moderately.

Closed loop on the same recordings, with the clone fed its own results. **The foe in this test does not react to the clone.**

| | Player | Replay | Model |
|---|---|---|---|
| Facing error, degrees | 20.5 | 19.0 | 13.4 |
| Closing speed, m/s | +.10 | +.06 | +.09 |
| Range, m | 2.5 | 3.4 | 3.4 |
| Weapon tip speed | 2.27 | 2.13 | 1.88 |
| Idle share | .23 | .28 | .32 |
| Presses per second | 1.17 | 1.09 | 1.07 |
| Mouse activity per second | 197 | 118 | 110 |
| Guard changes per second | .27 | .21 | .17 |
| Right / left guard on | .46 / .08 | .43 / .10 | .32 / .05 |

The model faces better than the player and closes about as fast. It stands further off, moves the mouse less, guards less and swings
slower than the player. Facing in this loop shifts with the clip bank, so read it as a rough figure.

Cost, built as the mod is, with no AVX:

| | Mean | p99 | Max |
|---|---|---|---|
| One decision | 82 µs | 170 µs | 227 µs |
| One frame | 6.7 µs | 11.4 µs | 113 µs |

Loading takes 25 ms on the mod's worker thread, never in a frame. The model takes about 17 MB of memory, by estimate.

Training on a 16-core Ryzen 9 5900XT:

| Play | Threads | CPU path | Time |
|---|---|---|---|
| 5.11 h (3.41 h real, part repeated) | 6 | AVX2 | 90 s |
| 5.11 h, same | 4 | AVX2 | 119 s |
| 3.41 h | 6 | no AVX2 | 210 s |
| 3.41 h | 8 | AVX2 | 52 s |

A slower CPU gets fewer passes rather than a late finish. The limit shrinks the schedule, and the trainer says so if it did.

### Weapon awareness, added after that test

The test set above was already used, so this version was not run on it again. These results are from the validation set and from 18
newer recordings (0.59 h) kept out of all training. **The foe in those 18 is the clone, not a normal opponent**, and they were scored
once, after the inputs were chosen. All are one player, offline, and mostly one seed.

| In the closed loop, validation | Player | Before | Now |
|---|---|---|---|
| Decisions playing a clip of the wrong weapon length | 0% | 59% | 0% |
| Short grab presses while armed, per minute | 0.28 | 1.56 | about 0.14 (three seeds) |

On the 18 newer recordings the model passed every point of `docs/measurements/RULE.md` against replay: J +.020, interval by
recording +.005 to +.036, key F1 .637 against .614, guard F1 .805 against .768. Median facing was 16.3 degrees, the player's 14.3,
replay's 11.8. This is not a repeat of the pre-registered test: the data and the foe differ.

Extra inputs for the nets were tried on validation, each a separate run. Only the foe's wounds went in, and only just: it was the one
set that kept the facing rule on both seeds scored. It is not a clear win. Seeds differ by about as much as the gain, and on the 18
newer recordings the same model without wounds predicted the player better (J +.049, key F1 .656, guard F1 .848) while missing the
facing rule by 0.7 degrees. All inputs together did worse on key presses (.659 to .666), the sign of learning fights rather than habits.
Armour was not tried, because no recording holds it yet. It is heard from model 5 on, without a measurement yet: no recording with
real armour columns exists until pre11 is played.

The recordings also show less to learn than hoped. With the foe down, or its back turned, the player's range and swing speed change
only a little, so a clone that copies them changes only a little too.

### The game's weapon types, added after that

Validation, three seeds each, closed loop for facing. Forged weapons in these recordings have no type, so this tests about half of
the armed play. Hours by group over all 179 recordings: no weapon 1.22, Maces 2H .51, Hafted 1H .52, Polearms .28, Hafted 2H .14,
Swords 1H .07, no type short .42, no type middling .83. Nothing was played as Swords 2H or Maces 1H.

| | Replay | By length | By type | By type, nets hear it |
|---|---|---|---|---|
| J | .459 | .476 | .472 | .472 |
| Key F1 | .647 | .681 | .677 | .669 |
| Guard F1 | .875 | .903 | .901 | .904 |
| Mouse correlation | .467 | .496 | .433 | .452 |
| Median facing | 14.7 | 17.7 | 17.0 | 15.7 |

Sorting by type did not make the clone predict the player better. It is the right thing for the clone to do with a weapon, not a
higher score, and mouse correlation fell. Letting the nets hear the fighter's own type won part of that back, and with it every seed
met all of `docs/measurements/RULE.md` except point 1, as by length also did: on validation alone the interval for J still crosses
0. Splits by type are small, and swing both ways between types: Hafted 2H rose from .12 to .50 mouse correlation, Polearms fell from
.34 to .15, on under 220 decisions each.

Also hearing the foe's weapon type gave J .476, key .676, guard .899, mouse .446, facing 16.4, within seed noise, and one seed in three
missed point 3. So it is recorded but the nets do not hear it. The hit columns are recorded and not used: nothing here reads them yet.
They are meant for learning what works, such as going for a weak spot.

Hits are read from the body, not from who struck: a part that lost health since the row before. On a sample of old recordings 178 of
178 damage events showed as a drop, and 179 of 181 drops had an event. A fall counts too. A new foe starts from nothing, so its old
wounds are not taken for a hit.

### Range, idling and mouse, measured on three players

An earlier closed loop (the table above) had replay standing 3.4 m off where the player stood at 2.5 m, idle .28 of the time
against .23, and moving the mouse 118 a second against 197. This was measured again on three players' own recordings (A, B and C,
about 63, 75 and 68 min each). Each was split in file order by whole stretches of play: the first 70% of the play time to pick
moves from, the next 15% to tune on, and the last 15% run once at the end. **The foe in this loop does not react to the clone.**

Most of the range gap is the loop, not the clone. Played back through the same loop, the player's own input stands 0.1 to 0.6 m
further off than the player really did (A 2.5 to 3.1 m on the held-out part, B 2.5 to 2.6, C 1.8 to 2.0), because the loop moves a
fighter by its average speed for its input rather than by the game's physics, and the foe does not answer. Against that, replay is
within 0.3 m for all three. The loop's facing is worse still: the player's own input faces 33 to 38 degrees off there, against 11 to
13 for real. Range and facing in this loop are rough guides; the game is the real test.

The mouse per second spent moving matched the player already. What made the clone idle more was mostly the lumpy mouse above: at
the loop's frame rate 14 to 31% of frames played no sample, and with no sample the mouse is still, which the loop counts as idle.
Turning to face the foe (by the camera, not the mouse) is another .02 of the time counted as idle.

Replay, held-out part, before and after smooth mouse:

| | A player | A before | A now | B player | B before | B now | C player | C before | C now |
|---|---|---|---|---|---|---|---|---|---|
| Idle share | .18 | .25 | .23 | .19 | .41 | .31 | .14 | .23 | .18 |
| Mouse activity per second | 255 | 142 | 152 | 110 | 116 | 132 | 196 | 178 | 192 |
| Range, m | 2.5 | 2.8 | 2.9 | 2.5 | 2.8 | 2.8 | 1.8 | 2.0 | 2.0 |
| Facing error, degrees | 13.3 | 10.4 | 10.9 | 11.9 | 16.3 | 16.5 | 10.7 | 11.2 | 11.8 |
| Presses per second | 1.14 | 1.29 | 1.34 | .79 | 1.18 | 1.23 | 1.63 | 1.74 | 1.74 |
| Right / left guard on | .50 / .12 | .53 / .05 | .50 / .04 | .65 / .07 | .30 / .05 | .33 / .06 | .67 / .08 | .68 / .05 | .66 / .05 |

Next 300 ms on the same part is unchanged (J .426, .460, .486; key and guard F1 the same), and mouse correlation rose by .002 to
.007. A trained model gets the same smoothing: over three training seeds its idle share fell by .04 to .14 on every one.

Two other changes were tried on the tuning part and left out. Making moments where the foe stood at a different range cost more
moved neither range nor idling. Making still moments cost more while the clone had been stiller than the player cut idling for one
player and took the other two below their player's own, with more mouse than theirs.

### The rework, measured

Three players' recordings (A, B, C, 48 to 55 minutes of play each to pick moves from), each setting on the tuning part (the 15%
after that; the last 15% is still unused). the lab's `measure` program runs the shipped code. J is how well the clone's next
300 ms of input matches what the player did next, pooled over keys, guards and mouse; the change is against the clone with
nothing set, and `*` marks a change whose bootstrap interval (whole stretches of play resampled) leaves out 0.

| Setting | A | B | C | What else moved |
|---|---|---|---|---|
| nothing set, J | .455 | .444 | .466 | |
| `hold_swing` | +.001 | -.001 | +.002 | swings cut short a minute: 16.1 to 4.9, 11.4 to 3.6, 9.9 to 4.8 |
| `weapon_gate` | -.004 | -.016 | -.004 | |
| `leave_out` | .000 | -.001 | .000 | |
| `foe_cut` | .000 | -.001 | .000 | A, B, C change foe once in 80, 53 and 32 s of play |
| `clone_loose` | -.007 | +.001 | -.001 | |
| `split` | +.027* | +.028 | +.046* | idle share .16 to .12, .24 to .17, .25 to .19 |
| `vote=0.5` | -.002 | +.012 | +.001 | |
| `split` and `vote=0.5` | +.036* | +.041* | +.051* | presses a second 1.84 to 1.63, 1.31 to 1.06 (A, B) |
| `event_looks` | .000 | .000 | .000 | J is taken at looks on the clock, so it cannot show this one |
| `sharpness=1` | -.006 | .000 | +.011 | worth of the kinds picked: -.05 to +.16, -.08 to +.12, +.14 to +.29 |
| `rework=1` | +.017 | +.012 | +.050* | swings cut short: 8.8, 7.0, 9.2 a minute; idle .13, .19, .18 |
| `rework=1` and `vote=0.5` | +.024* | +.030* | +.046* | |

`clone_purpose=1` changes J by -.010, -.003 and -.001 alone, and by -.002, +.002 and -.003 on top of `rework=1`: none of them
past its interval. That is what it should do here. On the player's own play the moment that fits best nearly always has the
purpose the player had, so there is little for it to hold the clone to. It is made for what the clone does once it is off the
player's path, and only play can show that. What the three recordings came to:

| Of what the clone plays | A | B | C |
|---|---|---|---|
| closing | 11% | 17% | 12% |
| fighting | 39% | 36% | 34% |
| fetching a weapon | 6% | 5% | 7% |
| getting up | 4% | 2% | 3% |
| holding off | 11% | 15% | 21% |
| finishing a downed foe | 21% | 14% | 10% |
| letting a downed foe be | 8% | 12% | 13% |
| went for a weapon, with empty hands and one near | 52% | 55% | 16% |
| closing, when far from a standing foe | 52% | 54% | 36% |
| finishing, with a foe on the ground near | 72% | 53% | 43% |
| a run of closing lasts | 1.2 s | 1.9 s | 0.8 s |

(A's recording has the fight's events for 58% of its play, B's for 83%, C's for 99%: where there are none a downed foe counts
as finishing, so A's 72% is too high by some.)

`sequence=1` changes J by -.001, .000 and .000, alone and on top of `rework=1`. Like purpose it is not expected to move J: on
the player's own play the best fit is nearly always a move they did make next.

What this does and does not show:

- **`split` is the one part that makes the clone's input more like the player's**, on all three. `hold_swing` does what it is
  for (three in four cut swings are no longer cut) at no cost.
- **J cannot see the foe.** A clone made blind to the foe scores J .464, .457, .479: no worse than the real one. So J alone
  is not evidence that a clone fights. The lab's other measure is how much what the clone does depends on what the foe is
  doing ("responds to the foe"): the player's own play scores about .11, the clone with nothing set .110, .083, .074, the blind
  clone .073, .029, .040, and `rework=1` .110, .113, .088. The rework keeps or raises it.
- **`weapon_gate`, `leave_out`, `foe_cut` and `clone_loose` are not there to raise J**, and they do not. They stop particular
  wrong moves (a sword's swing played bare-handed, a run to a fighter who is not there) that are rare in the tuning part and
  plain in the game. `weapon_gate` costs B .016. They are in `rework=1` to be judged in play (`docs/HUMAN_TESTING.md`), and
  each can be turned off alone.
- The loop the clone is run in here has a foe that does not answer, and a body moved by its average speed for its input and
  not by the game. What it says of range, facing and idling is a rough guide. The game is the test.

**Against a foe that answers.** the lab's `duel` program puts one clone against another in the same loop, so the foe reacts:
each player's clone with a setting on against each player's clone with nothing set, nine pairings, 30 bouts of a minute each.
A touch is a weapon tip moving fast within reach of the other body. It is a crude fight, and it can tell a clone that
watches its foe from one that does not, which J cannot: the blind clone loses 3.4 touches a bout.

| Setting | Net touches a bout, against nothing set | Idle share | Swings cut short a minute | Gap to its own player |
|---|---|---|---|---|
| nothing set | 0 (+-0.5) | .092 | 32 | .075 |
| blind to the foe | -3.4 (+-0.5) | .099 | 27 | .112 |
| `hold_swing` | 0.0 | .092 | 9 | .073 |
| `weapon_gate` | -0.4 | .079 | 32 | .068 |
| `leave_out` | 0.0 | .082 | 33 | .075 |
| `foe_cut` | +0.1 | .091 | 33 | .076 |
| `split` | -0.1 | .057 | 43 | .068 |
| `vote=0.5` | -1.3 | .100 | 31 | .080 |
| `sharpness=1` | +0.7 | .079 | 29 | .077 |
| `rework=1` | +1.1 (+-0.6) | .057 | 15 | .065 |
| `rework=1` and `sharpness=1` | +0.9 (+-0.6) | .056 | 15 | .068 |

The last column is how far the clone's choices, given what the foe is doing, are from its own player's (lower is nearer).
`rework=1` is the nearest to its player, idles least, cuts half as many swings short, and fights a little better than the
clone with nothing set. `split` alone cuts more swings short, which `hold_swing` then more than makes up. `vote` fights worse
(it swings less: 56 a minute against 64), which is why it is not in `rework=1`. The clones in this loop stand closer and swing
more than their players did (within 2 m for .73 of the time, 64 swings a minute), so none of this is a figure for the game.

**`phases` and `habits`**, on the same tuning parts, alone and with `rework=1`: neither moves J for any of the three players.
Alone, the change in pooled J is between -.003 and +.002 (A +.001 and -.001, B -.002 and -.003, C +.002 and +.001), every
interval across 0; with `rework=1` it is within .005 of `rework=1` alone (A +.016 and +.017 against +.017, B +.013 and +.015
against +.012, C +.050 and +.049 against +.050). Swings cut short a minute stay about where they were. That is what was
expected: both pick between moments that already fit about as well, so the next 300 ms hardly changes, and what they are for
(fighting as the player does when behind; keeping their signature) shows over a fight, not in 300 ms. They are left off, for
the author's play to decide (HUMAN_TESTING steps 171 to 175).

**`feet_net`**, on the same tuning parts, trained on each player's train part alone (285, 225 and 385 ms). It puts the player's
way first 63%, 69% and 71% of the time, where always the commonest way would be 31%, 26% and 44%. It does move J, for all three:

| Pooled J, change against the clone as it was | A | B | C |
|---|---|---|---|
| `feet_net=1` | +.015 [+.001, +.028] | +.026 [+.009, +.043] | +.016 [+.003, +.029] |
| `feet_net=.5` | +.005 [-.005, +.015] | +.021 [+.008, +.036] | +.012 [+.004, +.021] |
| `split=1` | +.027 [+.007, +.046] | +.028 [-.000, +.056] | +.046 [+.027, +.064] |
| `split=1 feet_net=1` | +.038 [+.020, +.057] | +.041 [+.016, +.066] | +.051 [+.030, +.071] |
| `rework=1` | +.017 [-.007, +.040] | +.012 [-.018, +.043] | +.050 [+.031, +.069] |
| `rework=1 feet_net=1` | +.034 [+.014, +.056] | +.039 [+.007, +.068] | +.061 [+.041, +.081] |

The gain is in the keys (+.026 to +.035 alone). Without `split` it leans the one choice for both hands and feet, and C's guards
pay for it (-.024 [-.040, -.010]); with `split` the guards are as with `split` alone. Swing size and the mouse are as before.
So it is best with `split=1` (or `rework=1`, which has it). It is left off by default, for the author's play to decide (HUMAN_TESTING
steps 176 to 179).

### Whole swings, measured

the lab's `duel` program: two clones fight each other in the lab (bodies moved by their inputs alone, no physics), for 20 bouts of 60 s, for
every pair of the three players' recordings (A, B, C; nine pairs, a player against itself too), on the tuning part. The
clone tried is A; B is the clone with nothing set. Both hold weapons. A touch is a weapon tip moving at 3 m/s or more within
0.3 m of the other's body: the lab has no hits, blocks or weight, so a touch is not a hit. The rule, fixed before the run:
take the setting with the most net touches a bout (A's less B's), among those whose answer to a swing (`react`) is not
lower than the clone without `clone_intent` by more than two standard errors, whose swings a minute in reach are within 25%
of the player's, and whose idle share is no higher; and leave `clone_intent` off unless that setting beats the clone without
it clear of noise (by two standard errors over the nine pairs).

| `rework=1` and | net touches a bout, change against the first row | swings a minute in reach (player's: 72.8) | swings begun at the start | begun half way | played to the end | whole swings a minute | forced a minute |
|---|---|---|---|---|---|---|---|
| `clone_intent=0` (the clone as in 0.4.0) | (+1.16 a bout) | 75.6 | 4% | 17% | 64% | 3.5 | 0 |
| `clone_intent=1` | -0.99 ± 0.61 | 81.4 | 16% | 1% | 95% | 16.1 | 0.4 |
| middle of a swing costs 1.5 times | -0.72 ± 0.49 | 81.7 | 16% | 2% | 95% | 15.9 | 0.4 |
| 6 times | -0.96 ± 0.56 | 81.5 | 16% | 1% | 95% | 16.2 | 0.4 |
| urge 1 | -0.69 ± 0.45 | 79.4 | 14% | 1% | 95% | 14.0 | 0.9 |
| urge 4 | -0.70 ± 0.25 | 83.4 | 18% | 1% | 95% | 18.0 | 0.1 |
| forced at 3 times | -1.06 ± 0.57 | 81.0 | 16% | 1% | 95% | 15.9 | 0.3 |
| 20 times | -1.07 ± 0.61 | 81.4 | 16% | 1% | 95% | 16.1 | 0.4 |
| no urge, whole swings only | -1.11 ± 0.53 | 74.3 | 6% | 1% | 94% | 6.4 | 0.3 |

"Begun at the start" and "half way" are shares of every clip begun (most clips are steps and guards, begun elsewhere). All but
the last answer a swing as well as the clone without it (whole swings with no urge answer a little less), swing within 25%
of the player's rate in reach, and idle no more (5% against 6%). None wins touches: every one is a little behind, and once (urge 4) clear of noise. On the held-back validation
part, `clone_intent=1` against the clone without it is +0.41 ± 0.32: no clear change either way there. So `clone_intent`
is off by default. What the lab does show is the change it was made for: swings entered half way go from 17% of the clips
to 1%, and whole swings from 3.5 a minute to 16.

What the lab cannot show: whether a swing begun with its wind-up hits harder than a piece of one (the lab's touch is the
same either way), and the urge, which ran little (under one forced start a minute): two lab clones are in reach and moving
almost all the time, so the wait the urge is for seldom comes. `blind_ab=clone_intent` in the game decides both
(HUMAN_TESTING steps 235 to 240). `keep_weapon` cannot be measured there at all: the lab has no grab.

With `keep_weapon=0` and `clone_intent=0`, the clone's output over 40,000 frames of two of the recordings is the same, bit
for bit, as 0.4.0's for the same settings (the lab's `same_off` program, built once against each version's `shared/`).

## Limits

It copies habits, not plans. It cannot do what the recordings never show, and it is a style, not an exact copy: the game is
physics-driven, so the same input does not give the same swing. It fights one foe, the local player, unless `clone_target` is set.

Fighting without a weapon is its weakest part: on validation it stays further off and swings slower than the player does. It does not
go and fetch a dropped weapon unless `clone_purpose` is set, partly because the recordings show the player rarely doing that either.

Fetch fighting for you, and the hired Fetch, play recordings that are mostly of one-on-one fights, so with several enemies about
they fight them one at a time.

The trainer is built for Windows. Its source also has a Linux path, which has not been built or run yet:

```
g++ -std=c++20 -O2 -static -pthread -Ishared -Ishared/protocol \
    tools/clonetrain.cpp -o clonetrain
```

## Fetch 8.0.0

Existing recording and model layouts stay unchanged. Older builds can read new recordings as before.
The recorder validates checksums and packed runs before appending. The lab uses elapsed play time for the midpoint and elapsed exposure for counter lift. Both stamina bands include only standing play in reach.
