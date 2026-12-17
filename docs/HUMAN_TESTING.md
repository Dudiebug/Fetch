# Human testing

In-game checks for Fetch. Each one stays PENDING until someone has run it in the game and sent the log.

## Fetch: style clones (docs/CLONE.md)

PENDING — HUMAN TESTING. None of this has run in the game under the name Fetch, so step 1 comes first.
Copy `dsound.dll` next to the game exe. On Proton, add `dsound=n,b` to `WINEDLLOVERRIDES`, beside any override you already have. On a
first start it writes `Fetch.ini` beside the exe. Run steps 1 to 15 and 17 to 21 with Fetch alone, then step 16.

1. `record=0`, `clone=0`, `menu_key=0`. Start the game and play a fight with sound. Expected: sound works, and `Fetch.log` says
   `nothing to do, nothing hooked`.
2. Put a `.hsmmodel` in `Clones/` and set `clone=<name>`. Expected: `Fetch.log` has `clone: <name>: model, <hours> h of play`
   and, about 20 s after the game starts, `fetch: started`. Send the log either way.
3. Start a Free Mode fight. Expected: after about 3 s a fighter appears 5 m ahead, facing you, and Free Mode's own fighters go.
   Log: `clone: in the fight`.
4. Stand still near it. Expected: it moves, turns towards you, guards and swings. It does not stand frozen or spin.
5. Fight it. Expected: its swings look like the recorded player's, sharp and not smeared, and it does not twitch between moves.
6. Compare awareness with replay: fight it with `brain=model`, then `brain=replay` with the `.hsmclone` beside it. Expected: the
   model keeps facing you and closes in at least as well. Say which felt more like the player.
7. Disarm it, then walk behind it. Report what it does. It has never been judged on these, and both were problems with replay.
8. Kill it. Expected: `clone: down`, the body stays about 8 s, and another comes about 3 s later.
9. Die. Expected: it lets go of its buttons and nothing crashes.
10. Watch the frame rate with the clone in. Expected: no regular stutter.
11. Set `duel=0`. Expected: Free Mode's fighters stay.
12. Set `record=1` and `clone=0`, then fight. Expected: log `clone: recording how this player fights`, and
    `Clones/<your name>.hsmclone` grows during the fight. Quit, play again: the same file grows. `tools/hsmclone.py info` reads it,
    and its kit is not 0 bytes.
13. Run `clonetrain Clones/<your name>.hsmclone` on that file, with the game closed and again with it running. Expected: it ends in
    under 5 minutes with a file of about 6 MB, and the game does not stutter while it runs. Fight the result: it wears your kit.
14. Fight a clone, then enter a Steam lobby. Expected: the clone goes, and the log says `fetch: in a Steam lobby`. No clone spawns
    while in it, and recording pauses. Leave the lobby: the log says `fetch: left the Steam lobby`, and a clone comes back.
15. Put a damaged or random `.hsmmodel` in `Clones/` and name it. Expected: `clone: the model file was refused: <why>`, no crash,
    and the recording is used if there is one.
16. Install any other mod beside it, including HSMMod. Expected: the game starts every time over several launches, both work, and a
    clone fights offline. Enter a lobby with a clone in: step 14 holds. Send `Fetch.log` either way.
17. Fight a clone trained on several weapons, with each weapon length. Expected: with a sword it swings like a sword, not like a
    poleaxe. Say which weapons still look wrong.
18. Fight it for 5 minutes. Expected: it rarely drops its weapon by itself, about as often as the player did. Count the drops.
19. With a version 1 `Clones/<your name>.hsmclone` there, set `record=1` and fight. Expected: the log says the old file was moved,
    `<your name>.hsmclone.old` holds it, and a new file grows.
20. Record a fight with armour on, then one without, with several weapons dropped nearby. Expected: `tools/hsmclone.py info` reads
    both and no stutter while recording. Send both files: whether armour and dropped weapons were read is checked from them.
21. Put a version 1 `.hsmmodel` in `Clones/` and name it. Expected: `clone: the model file was refused: <why>`, no crash.
22. Set `record=1` and `clone=0`, and fight with a forged sword, a forged mace, a forged hafted weapon and a forged polearm, in short
    and long forms. Expected: for each one, `Fetch.log` has `adapter: forged weapon <head> + <grip> is type <n>`, with 1 to 7 in the
    game's order: Swords 1H, Swords 2H, Maces 1H, Maces 2H, Hafted 1H, Hafted 2H, Polearms. Send the log either way: this read has not
    run in the game, and a `0` means the parts were not understood.
23. Fight on after step 22, landing hits on the head, an arm and a leg, and taking some. Expected: `tools/hsmclone.py info` reads
    `Clones/<your name>.hsmclone`. Send the file: whether types and hits were read is checked from it.
24. Train on that file and fight the clone with a forged sword, then an axe, then a polearm. Expected: it swings each as you did, and
    a type you never played looks like the nearest one you did.
25. With HSMMod removed (no `dwmapi.dll` beside the game), start the game from Steam with `record=1` and `clone=0`, and fight for a
    minute. Expected: `Fetch.log` has `fetch: Steam is up (started by Fetch)`, `Clones/` appears with your Steam name's `.hsmclone`, and
    the game still shows you as playing in Steam. Then set `clone=<your name>` and train: the clone joins an offline fight.
26. With HSMMod installed as well, start the game. Expected: `fetch: Steam is up (already started)`, and multiplayer lobbies still work.
    Join one: the clone leaves and recording pauses. Leave it: both come back.
27. Quit Steam, then start `HalfSwordUE5-Win64-Shipping.exe` directly. Expected: `fetch: Steam did not start` once, no crash, no clone
    and no recording.

### The menu (;) and fight events — PENDING — HUMAN TESTING

Fetch alone first. Leave `menu_key` out of `Fetch.ini`, or set `menu_key=;`. (P, pre6's key, is the game's pause key: the menu
could not open with it.)

28. `record=0`, `clone=0`. Start a Free Mode fight and press `;`. Expected: a FETCH panel in the middle of the screen with six rows,
    the first marked `>`. Your fighter does not move while it is open, and the game does not pause. `Fetch.log`: `fetch: menu: added
    to UI_HUD`, `fetch: menu open`. Press `;` again: it closes and your fighter answers the keys at once (no stuck run or guard).
29. Open the menu. W/S and the arrows move the `>`, and wrap at the ends. The hint at the bottom says `; or Esc: close`. Esc
    closes it, and the game's pause menu does not open with it. Enter on Close closes it. Send a screenshot.
30. On "Record my fighting", press D. Expected: ON, the log says `clone: recording on` then, in a fight, `clone: recording how this
    player fights, and the fight's events`. `Fetch.ini` now says `record=1`. Fight a minute, open the menu: the first status line
    counts the time kept and the MB. Turn it OFF: the log says `clone: recording off`, and `Fetch.ini` says `record=0`.
31. Record a fight in which you hit the foe with a weapon, punch, kick, parry, thrust, grab them, get grabbed, fall, drop and pick
    up a weapon, kill them and die once. Expected: the menu's hits, clashes, parries, damage, kills and deaths go up as you do
    them. Then `tools/hsmclone.py info Clones/<your name>.hsmclone` prints an `events:` line with each of those kinds. Send the file
    and the log: whether each event was read right (hand, body part) is checked from them.
32. With two clones in `Clones/`, open the menu, go to "Clone to fight" and press D. Expected: the next name, `Clone: loading...` under the
    rows for a moment, then the clone in the fight goes and the new one comes about 3 s later. Log: `fetch: clone now <name>`.
    Press D quickly several times: only the last one comes, and nothing stutters. Step to `none`: the clone goes and none comes.
33. Change "Clone brain" with a `.hsmmodel` and `.hsmclone` of one name: the clone line says `model` or `replay` to match.
34. "One on one" OFF: Free Mode's fighters stop going. "Bring the clone back": the clone goes, and a new one comes about 3 s later.
35. Open the menu, then let the foe kill you. Expected: the menu closes by itself and the death screen works as usual. Open it again
    after respawning, close it, and leave the level through the pause menu: the main menu takes the mouse as usual. In a Steam
    lobby, `;` does nothing.
36. Set `menu_key=F2`: F2 opens it, `;` does nothing, and the hint says `F2 or Esc: close`. Set `menu_key=0`: no key opens it. Set
    `menu_key=nonsense`: the log says it is not a key, and `;` opens it. Set `menu_key=P` (as pre6 wrote it): the log says
    `menu_key=P is the game's pause key; the menu is on ;`, `Fetch.ini` now says `menu_key=;`, and `;` opens it.
37. Play a long fight with recording on and the menu shut. Expected: no stutter that is not there with `record=0`.
38. With HSMMod installed too, open the Fetch menu in an offline fight, and HSMMod's own chat or menus. Expected: both work, and
    keys go back to the fighter when each closes.

### Training on fight events — PENDING — HUMAN TESTING

39. Train on a recording made with pre6 or later (`clonetrain Clones/<name>.hsmclone`). Expected: a line
    `events: N moments have them, M of those led to a hit landed or more`, with N about all the moments recorded since pre6.
    On a recording from before pre6: `no fight events in this recording (made before pre6)`.
40. Fight the new model. Expected: `Fetch.log` loads it as usual, and the clone answers the fight: it backs off, presses in or
    grabs after a blow the way you did when recording. Compare with the same recording trained with `--outcome 0` and on a pre6
    model: say which lands more hits on you.
41. A model trained before this version (`all.hsmmodel` of pre7) still loads and fights as before.
42. Put `train.bat` next to `clonetrain.exe` and double-click it. Expected: it lists every `.hsmclone` in `Clones/` with its size
    and whether it has a model. Pick one, press Enter at each question: it trains for up to 4.5 min, says `Done:` and the
    model's path, keeps the old model as `.hsmmodel.bak`, and goes back to the list. `A` trains them all; `Q` quits.

### Recording after a level change (pre9) — PENDING — HUMAN TESTING

43. With `record=1`, start in the tavern (or any level), then go to another fight level, e.g. Map_Arena_Yard. Expected: no
    crash; `Fetch.log` shows `adapter: bound N input events` and then `clone: recording how this player fights, and the fight's
    events`. pre8 crashed between those two lines.

### Replay leaves out what was not fighting (pre10) — PENDING — HUMAN TESTING

Set `brain=replay` and `clone=<name>` with a `.hsmclone` in `Clones/`.

44. Start an offline fight. Expected: after `clone: <name>: replay, ...`, a line
    `clone: it copies N% of the recording; left out: W% walking off a beaten foe, I% 3 s or more with no input`.
45. Get knocked down, or fall, while the clone is still standing. Expected: it comes in and strikes at you on the ground, or waits
    close by, as the player did to a downed foe. It does not stand still far off or run to the fence.
46. Stand up and keep fighting. Expected: it no longer looks down and swings at the ground as if you were lying there.
47. When the clone itself falls, expected: it gets up the way the player did, not with standing input.

### Replay feels pain, avoids what failed and turns to face (pre10) — PENDING — HUMAN TESTING

Set `brain=replay` and `clone=<name>` with a `.hsmclone` in `Clones/`.

48. Walk behind the clone, within arm's reach, and hit it. Expected: within about 1 s it stops what it is doing and turns
    to face you. It does not keep playing a move with its back to you.
49. Keep hitting it while it does one thing (a swing, a step). Expected: it changes to a different move within a second or two,
    and does not loop the same move over and over while you hit it.
50. Fight normally for a minute. Expected: it plays no worse than before; no stuck turning on the spot, no spinning while you
    stand in front of it.
51. Beat the clone. Expected: `Fetch.log` has
    `clone: down; this fight it turned to face you first N times, and was hurt playing M moves it then left alone`, with N
    above 0 if you stood behind it, and M above 0 if you hit it.

### Armour, strikes, training sessions and the clone's weapon (pre11) — PENDING — HUMAN TESTING

Fetch alone first, `record=1`. Send `Fetch.log` and `Clones/<your name>.hsmclone` after each group of steps.

52. Start a Free Mode fight in some armour, against a foe in armour. Expected: within a few seconds `Fetch.log` has
    `clone: armour: me helm=... head=... (N pieces)` and the same for `foe`, with the parts you can see on each. Take off a piece or
    let one be knocked off: a new `clone: armour:` line. Say any part that reads wrong (for example mail read as plate, an open helmet
    read as visored). Each kind of piece is logged once as `adapter: armour <class> slot=... -> ...`.
53. Fight a foe in plate with a visored helmet, then one with bare arms. Hit bare skin, armour, and try for gaps (armpit, visor slit).
    Expected: one `clone: strikes: watching ...` line at the start, then `clone: strike: ... -> bare|gap|beat|held` per blow. The
    menu's `Strikes:` line goes up to match. Say whether each label matches what you saw: a blow that clearly bounced should read
    `held`, one into bare skin `bare`. `tools/hsmclone.py info` prints a `your strikes:` line.
54. With modded armour or weapons installed (any you use), repeat 52 and 53. Expected: no crash; the modded pieces get an
    `adapter: armour` line, and the parts they cover read sensibly. Send the lines for any that read wrong.
55. Fight a clone whose recorded kit uses a mod you then remove. Expected: no crash; the clone wears your kit instead.
56. Open the menu, choose "Training session" (full tour) and "Session length" 10 min, and press Enter on it. Expected: the menu
    closes, any clone leaves, a banner at the top centre says `Get ready, Stage 1 of 8: ... vs ..., 1:15 left (starts in 5)`. Within
    the countdown you are handed a weapon of that type (log: `drill: weapon given: type N tier 4 as <class> (reads as type N)`), and
    after it one foe comes 5 m ahead and fights you (log: `drill: foe spawned: tier T, budget B`). Kill it: another comes 3 s later.
    Free Mode's own fighters stay gone. Send a screenshot of the banner. Report any `drill: weapon not given: ...` line.
57. Let the tour run to the end. Expected: a new weapon and kind of foe each stage, a `drill: stage i/n over: ...` line per stage, then
    the banner shows the summary for about 20 s and the log has `drill: done (done), ...`. The foes of the plate stages should mostly
    wear more than those of the bare stages: say if not. `tools/hsmclone.py info` prints `training stages: 8`. If `record=0` was set
    before the session, recording is off again afterwards and the clone comes back.
58. Start a session, then press Enter on the row again: it stops at once with a summary. Start one and join a Steam lobby, or leave
    the fight through the pause menu: it ends (`drill: done (left the fight)`). Die during a stage: on respawn you get the stage's
    weapon again. Start one outside Free Mode (the tavern): the training line says `only in a Free Mode fight`.
59. Run a second session with "fill gaps". Expected: `drill: plan:` lists mostly the pairs the first session and your play had least of.
60. Set `clone_weapon=random` and fight a clone trained on several weapon types. Expected: `clone: has moves for ...` when it loads,
    and each time a clone comes in, `clone: weapon: <type> (random)` and it holds a weapon of that type. Then `clone_weapon=match`: it
    takes your weapon's type, or keeps its kit with a log line if it has no moves for it. Change it in the menu row "Clone's weapon":
    the next clone uses the new setting, and `Fetch.ini` holds it.
61. Train on a recording made with pre11 (after 52 to 57). Expected: a model of version 5 that loads and fights. Fight a clone of
    someone who fights plate and bare foes differently: say whether the clone does too. A model trained with pre8 or pre9 (version 4) and `all.hsmmodel` (version 3)
    still load and fight as before.

### Mouse sensitivity and every other key (pre12) — PENDING — HUMAN TESTING

62. Set the game's mouse sensitivity to something far from 1 (say 2.5), record a minute of fighting, then set it to 0.5. Expected:
    `clone: recording at mouse sensitivity 2.50` when you start and `... 0.50` after the change. `hsmclone.py info` on the file
    lists both.
63. Fight a clone of that recording, with your sensitivity at 0.5. Expected: `clone: its mouse plays at the recorder's sensitivity
    2.50 (yours: 0.50)`, and its swings are as wide and fast as at 2.5, not a fifth of that. Then fight a recording made with pre11
    at a sensitivity you know: `keeps no mouse sensitivity (it is from before pre12), but its turns show X.XX`, where X.XX is the
    setting it was made at, and its swings are as wide as the recorder's. The same file still loads in pre11, as before.
64. With a mod that adds a weapon or item worked by a key of its own (a gun's fire key, say), record yourself using it. Expected:
    `clone: recording the key InpActEvt_... of <class>` once per key. Your fighter's own keys (W, Shift, grabs) give no such lines; a key
    of the game's own controller or menus may, and is never played.
65. Fight a clone of that recording holding the same item (`clone_weapon=kit`). Expected: `clone: plays the key ... as the recording
    did`, and the item does what it did for you at those moments. With the item not in its hands: `the clone carries no such
    thing`, and nothing else changes. A key held down (aim, say) is let go when the clone goes down.
66. Fight a clone of a pre11 recording and one of a model. Expected: no key lines, and both play as before.

### Parries (pre12) — PENDING — HUMAN TESTING

67. With `record=1`, fight a Free Mode foe and hold your guard up as they swing. Expected: `clone: parries: watching StopThatBlade
    (1 function)` once, and `clone: parry: me caught the foe's blade (R hand) speed=... full=... catches=...` lines as their blows
    meet your weapon (the first 12 of each level). The menu's tally shows `Parries: N made, M taken`, and `M taken` goes up when
    they block your blows. Say whether the count matches what you saw.
68. Run `tools/hsmclone.py info` on that recording. Expected: `parries: N made, M taken (K full)`, and `Parried` in the events
    list. Then load the same file in pre11 (or fight a clone of it there): it loads and plays as before.
69. Set `parries=0`. Expected: `fetch: parries=0: no Parried events`, no parry lines, and the tally's parries stay at 0.

### Naming recordings and recording into one (pre12) — PENDING — HUMAN TESTING

70. With `record=1`, open the menu, go to "Record to", press D until it shows New..., press Enter and type `Duel 1` (W, A, S and D
    included: type `Swords`, then erase it with Backspace). Expected: the letters show on the row as you type, your fighter does not
    move, and Enter logs `fetch: recording into Clones/Duel_1.hsmclone (a new file, made by the first fight)`. Fight: the file
    appears, the status line reads `Recording now into Duel_1`, and `Fetch.ini` has `name=Duel 1`.
71. In the same session, choose your own name again in "Record to" and fight. Expected: `fetch: recording into Clones/<you>.hsmclone`,
    and the next play goes into that file (its size grows, `Duel_1.hsmclone` does not). Restart the game: "Record to" still shows it.
72. Choose `Duel 1`, then "Rename this recording", erase and type `Sword Duel`, Enter. Expected: `fetch: renamed Clones/Duel_1.hsmclone
    to Sword_Duel.hsmclone`, the status line says `Renamed ...`, the file (and a `.hsmmodel` of it, if you trained one) has the new
    name, and `tools/hsmclone.py info Clones/Sword_Duel.hsmclone` shows the name `Sword Duel`. Pick it in "Clone to fight": the clone
    loads under the new name. Load it in pre11 too: it loads, with the new name.
73. Type a name and press Esc. Expected: nothing changes. Then try `con` (refused: "Windows keeps that name"), a name of a recording
    there (in Rename: refused, "There is a recording of that name already"), and Rename in the middle of a fight (refused). Type
    a long name fast: every letter lands, and it stops at 32.

### Merging clones (pre12) — PENDING — HUMAN TESTING

74. With two recordings or more in `Clones/` (record into two names, steps 70–71, or copy a friend's in), open the menu, go to
    "Merge recordings", Enter. Expected: the page lists every recording, all 16 lines fit on screen at 720p and 1080p, and W/S
    scroll it ("N more below"). Pick two (each shows `[1]`, `[2]`), Enter on "Make it" before naming: refused ("name it first").
    Name it `Both`, then "Make it". Expected: `fetch: merging 2 recordings into Clones/Both.hsmclone`, the status line shows
    "Merging: ...", then "Made Both: m:ss of play from 2 recordings. Train it with train.bat", and the log has `fetch: made
    Clones/Both.hsmclone: ...`, the play adding up to both. The fight does not stutter while it merges. "Clone to fight" lists
    `Both`: pick it and fight. Expected: the clone wears the first one's kit and fights. `tools/hsmclone.py info
    Clones/Both.hsmclone` shows `Both` and a "play of:" line with both names. Pick the recording you are recording into as one of
    them: it merges with what was kept so far. Try `Both` again: refused, nothing is overwritten. Load `Both.hsmclone` in pre11:
    it loads, as `Both`.
75. Run `train.bat`, press `M`, type the numbers of two recordings and the name `Both 2`. Expected: `merging 1 of 2` ... and a
    line with the hours of play and the names, then "Train it now?": Y trains it. In game, pick `Both_2` with `brain=model`:
    the model fights.
76. Drag two `.hsmclone` files onto `merge.bat` at once and type `Both 3`. Expected: `Both_3.hsmclone` beside the first file, and
    "Made ...". One file only: it asks for two. A name that is taken: asked again.

### Watching the clone think (pre12) — PENDING — HUMAN TESTING

77. Fight a `.hsmclone` clone (`brain=replay`), open the menu, turn "Show the clone thinking" ON and close the menu. Expected: `fetch:
    menu: Show the clone thinking is now ON`, `show_mind=1` in `Fetch.ini`, `fetch: mind: the overlay is on UI_HUD`, and a panel on
    the left with "THE CLONE THINKING", the move, "from <name>", a time that counts up, and a reason that changes between *best
    match* and *kept playing*. The map and the bars change about five times a second. Open the menu: the panel hides; close it: it
    comes back. Die or change level: it comes back with the next clone, and nothing crashes. Press `=` in the fight: `fetch: the
    clone-thinking overlay is OFF (its key, =)` and the panel goes; `=` again brings it back. `=` does nothing to the game itself
    (no other action fires), and typing a name in the menu with `=` pressed does not turn it.
78. Circle the clone. Expected: the white square moves left and right across the map, and the dots follow it; one is ringed. Step
    back: the square rises. Fight a merged clone (step 74): two colours of dots, and the two names above the map in those colours.
    Get behind the clone: *turning to face*, and no ring while it turns.
79. Hit the clone while it plays a move, and let it repeat a move. Expected: a bar marked `x4 hurt`, and now and then one marked `x2
    again`; the bar of the move playing is often marked `75% stay`.
80. Fight a model clone (`brain=model`). Expected: no map, up to five bars of moves with percentages that add up to 100% or a little
    under, the one played marked `>`. Then compare the log's `clone: N looks in 30 s, X ms each on average, Y ms at most` with
    the overlay on and off, on your largest recording: the average with it on is under 1 ms more, and the frame rate does not
    change with it off. Send both lines.

### Recording against a clone (pre13) — PENDING — HUMAN TESTING

81. With `record=1` and a clone of your own recording (`clone=<you>`, recording into the same name), fight the clone for a minute.
    Expected: `clone: recording your fight against the clone too (record_clones=0 stops it)` once. While you fight it, the menu
    reads "Recording now into ...", its play kept and the file's size go up, and the tally counts your hits on the clone.
    Stand still and let it swing at you: only your own keys are kept (`hsmclone.py info`: no keys of the clone's, and no `clone:
    recording the key ...` line for what the clone carries). Kill it: nothing is kept while it lies down, and the next one is recorded again. Do the same with a clone of
    someone else's recording, and with `duel=0` (Free Mode's fighters in too): play near whichever foe is nearest is kept.
82. Set `record_clones=0` and restart. Expected: `fetch: record_clones=0: nothing is recorded while a clone is in the fight`, and the
    file does not grow while the clone is in, as in pre12. Load a recording made in step 81 in pre12: it loads as before.

### Recording in a multiplayer lobby, and the menu there with HSMMod (pre14) — PENDING — HUMAN TESTING

Two players, each with HSMMod and this Fetch, `record=1`. Steps 83 to 89 work with any HSMMod 0.8.0; steps 90 to 94 need
HSMMod 0.8.0-pre44 or newer on both. "HSMMod's log" is HSMMod's own log next to `Fetch.log`.

83. In a Steam lobby with `sync_mode=owner`, fight one on one for two minutes, both landing hits. Expected in `Fetch.log`: `clone:
    recording in a Steam lobby too (record_online=0 stops it)` once, then `clone: strike: me ...` lines for your blows that land.
    Afterwards `python tools/hsmclone.py info Clones/<name>.hsmclone` shows more hours of play than before, `events:` with hits
    both ways, and `your strikes:`. Load the file offline as a clone: it wears the kit you fought in, and fights.
84. As step 83, and count on each machine HSMMod's `claims: replayed #...` lines (the other player's blows on you) against
    `Fetch.log`'s `clone: strike: foe ...` lines over the same minute. Expected: no more strike lines than replayed claims: a blow
    HSMMod stops gives none. Then compare with `strikes=0` and `parries=0` in `Fetch.ini` (`fetch: strikes=0: no Strike events`,
    `fetch: parries=0: no Parried events`): HSMMod's `claims: sent #...` and `claims: replayed #...` lines come as often, and the
    blows do the same damage, with Fetch's watch on and off.
85. In a co-op fight (Abyss co-op, or two players on one team against bots), stay near your teammate only for half a minute, then
    fight a bot. Expected: no `clone: strike: me ...` line for a blow on your teammate; `hsmclone.py info` shows the play near the
    bot kept and the half minute by your teammate not (the hours of play go up only by the fight with the bot).
86. Die, spectate, and play the next round. Expected: nothing crashes, nothing is kept while you are down or spectating
    (`hsmclone.py info`: the hours of play go up by about the time you fought), and recording goes on in the next round with no
    `clone: writing to Clones/ failed` line.
87. Open HSMMod's chat in a fight and type a message with W, A, S, D and Space in it. Expected: your fighter does not move while you
    type, and no new `clone: recording the key ...` line comes with it. The recording made around it fights offline as before.
88. Set `record_online=0` and restart. Expected: `fetch: record_online=0: nothing is recorded in a Steam lobby`, no `clone: recording
    in a Steam lobby too` line, and the file does not grow in a lobby. Offline the same play is recorded as in pre13.
89. Offline (no lobby), with HSMMod installed: recording, clones, training and the menu work as in pre13, and there is no `clone:
    recording in a Steam lobby too` line. In a lobby with an HSMMod older than 0.8.0-pre44: recording works as in step 83, `;` does
    nothing, and `fetch: menu stays shut in this lobby: HSMMod 0.8.0-pre44 or newer is needed for it` comes once.
90. With HSMMod 0.8.0-pre44 or newer, start the game. Expected: `fetch: HSMMod is here (sync mode ...): in its lobbies the Fetch
    menu opens, and keys it plays again are not recorded twice`, once, and again when the lobby's sync mode is set. In a lobby's
    fight press `;`. Expected: `fetch: menu open (N clones in Clones/) in a Steam lobby: the clone rows are offline only`. Clone to
    fight, Clone brain, One on one, Bring the clone back, Clone's weapon, Training session, Session length and Show the clone
    thinking read "offline only"; left, right or Enter on one only says "...: offline only" on the status line, and no clone comes
    in. Record my fighting, Record to, Rename, Merge recordings and Close work, and the status lines show the recording and the
    tally (hits landed and taken) growing as you fight. While the menu is open, B, K, V and T do nothing of HSMMod's.
91. With the menu open, choose Close and press Enter. Expected: `fetch: menu closed`, and HSMMod's chat does not open. Type a new
    name in "Record to" with T, Y and U in it: HSMMod's chat does not open either.
92. Open HSMMod's chat and type `;` in it. Expected: a semicolon in the chat, and no `fetch: menu open` line. Close the chat and
    press `;`: the menu opens.
93. Host with `sync_mode=host` and the input delay on (`host: input delay on: N ms` in the host's HSMMod log). Expected on the
    host: `fetch: HSMMod is here (sync mode host): ...`. Swing ten times, one press each: the host's recording, fought offline as a
    clone, swings once per press, not twice. On the client: `fetch: in this lobby the host's machine moves your fighter (HSMMod host
    sync); your keys are recorded as you press them`, once.
94. Set `menu_key=k` and `mind_key=v` and join a lobby. Expected: `fetch: menu_key=K is also HSMMod's build card key; in a lobby one
    press may do both. Another key in Fetch.ini avoids that`, and the same for `mind_key=V` (HSMMod's voice key). With the default
    keys (`;` and `=`) there is no such line. Set them back afterwards.

### Half Sword build 26568321 (pre15) — PENDING — HUMAN TESTING

On the updated game (Steam build 26568321), `record=1`, a clone of your own. Steps 95 to 101 are on that build; step 102 is on the
older one (24185754), if you still have it.

95. Start the game. Expected in `Fetch.log`: `engine: steam-26568321/26615445 (UE 5.4.4 CL-2980), ...`, no `unsupported build key` line,
    and `adapter: bound N input events` when a fight starts.
96. Open the Fetch menu. Expected: it shows as before, with the game's font, and no `fetch: menu: no font could be copied` line.
97. Fight for two minutes and press Chain Attack now and then. Expected: the recording grows (the menu's status line), and the
    tally counts your hits as before.
98. Fight your clone of that recording. Expected: it moves, guards and swings, and now and then chains attacks as you did.
99. Let blades meet a few times. Expected: the tally counts Clashes, no Parried, and `Fetch.log` has `clone: parries: this game
    build has no blade catch, so no Parried events (blades that meet record as Clash)` once.
100. Get wounded in a fight while recording (so the kit is saved with wounds), then fight the clone of that recording. Expected:
     the clone starts without wounds, and `adapter: fighters start whole (N limb value(s) reset on the passport copy)` in the log.
101. Play a training session through its higher tiers. Expected: the foes are armed for their tier, not all bare tier-0 fighters.
102. On build 24185754 (if you still have it): steps 95 to 100 work as in pre14 (`engine: steam-24185754 ...`; Parried events still
     come); a pre14 Fetch loads a recording made on 26568321 and plays it without Chain Attack.
103. On build 26568321, fight the clone. Expected: its arms swing and aim as the recorded player's did, and its head turns with its
     view, not just its body moving. `Fetch.log`: `clone: its fighter's mouse sensitivity is set to <your setting>, so its arms
     follow its mouse`. Change the game's mouse sensitivity and fight again: the clone's arm moves the same as before.

### Half Sword build 26615445 (pre16) — PENDING — HUMAN TESTING

On the latest game (Steam build 26615445), `record=1`, a clone of your own.

104. Start the game. Expected in `Fetch.log`: `engine: steam-26568321/26615445 (UE 5.4.4 CL-2980), ...`, no `unsupported build
     key` line, and `adapter: bound N input events` when a fight starts.
105. Steps 96 to 101 and 103 on this build. Expected: each as written there.
106. Fight your clone and watch it for a minute. Expected: no fighter appears that you did not spawn (the clone never presses the
     middle mouse button, which spawns one on this build).
107. Fight the clone of a recording made on build 26568321, and in a pre15 Fetch fight the clone of one made on this build.
     Expected: both load and play.

### Half Sword build 26820056 (0.2.0) — PENDING — HUMAN TESTING

On the latest game (Steam build 26820056), `record=1`, a clone of your own, Free Mode. Step 106 no longer applies: the game
took the middle mouse spawn out again.

108. Start the game. Expected in `Fetch.log`: `engine: steam-26568321 to 26820056 (UE 5.4.4 CL-2980), ...`, no `unsupported build
     key` line, and `adapter: bound N input events` when a fight starts.
109. Strikes. Hit a bare foe ten times with a weapon, then a foe in plate. Expected: `clone: strike: ... -> bare` lines (and
     `gap`, `beat` or `held` on the plate) in `Fetch.log`, up to 12 a level, the menu's strike line counting them, and no
     `clone: strikes: Deal Complex Damage has no Material Density Out to mark` line. pre16 logged none on this build. Blows
     must hurt as they do without Fetch: with `strikes=0` the same ten hits should do the same.
110. A weapon on the ground. Drop your weapon, or disarm the foe, and fight on near it for half a minute. Expected: the
     recording holds a loose weapon for that play (pre16's never did on this build). `Fetch.log` has no line for it yet, so
     send the recording.
111. The game's own win, clone duel (`duel=1`). Start a Free Mode fight with a clone set. Expected: no win music and no slow
     motion before the clone comes in or when it first falls; `fetch: held back the game's own win: this fight's foe is Fetch's`
     once in `Fetch.log`. Kill the clone twice and let it come back each time: the fight goes on with no win music, and G
     still gives up. (Superseded by step 214: the win now comes once the clone is first beaten.)
112. The same in a training session: no win music in the countdown or between two foes, and the session's summary at the end.
113. `hold_win=0`, clone duel. Expected: the game's win comes (music, a moment of half speed), and no `held back` line.
114. `duel=0` with a clone, and a career fight with a clone. Expected: no `held back` line; the game wins and loses as it does
     without Fetch.
115. Sheathed weapons go with their fighter. Start a clone duel with Free Mode foes that carry a sheathed sidearm, and use a
     clone whose kit has one. Kill the clone twice and let it come back. Expected: no sheathed weapon is left hanging in the
     air or lying where a fighter was taken out (Free Mode's own at the start, the clone before each return). pre16 left
     them on this build.
116. Old against new. Fight a clone recorded on build 26615445 or before, then one recorded on this build, with the same
     weapon. Say how the older one swings: the game made held weapons heavier here, and Fetch does not correct for it.

### Smooth clone mouse (`smooth_mouse`) — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay` unless a step says otherwise. Uncap the frame rate (or set 144 or more)
where a step asks for a high one.

117. Start a clone fight. Expected in `Fetch.log`, as the clone loads: `clone: smooth_mouse=1: each frame plays its share of the
     recorded mouse`. With `smooth_mouse=0` in `Fetch.ini`: `clone: smooth_mouse=0: the mouse plays a whole recorded sample at
     a time`.
118. High frame rate. Watch the clone's head and weapon for a minute, with `smooth_mouse=1` and then `smooth_mouse=0`. Expected:
     with 1 they move on every frame, with no stutter or shiver; with 0 they may jerk in small steps. At 60 frames a second the
     two should look about the same.
119. Swings. The same clone, `smooth_mouse=1` against `0`. Expected: its swings are as big and as fast with either, and it hits
     about as often. Say if one is wilder, weaker or later.
120. Standing about. Fight it for two minutes and knock it down a few times, with each setting. Expected: with 1 it stands doing
     nothing (no keys, no mouse) a little less, most of all near a foe on the ground. Say how often it just stands there,
     against how you fight.
121. Range. Fight it in the open for two minutes and watch how far off it stands while it fights, against how close you fight.
     The lab loop put it 0 to 0.3 m from its player once its own error was taken out, so say whether in game it hangs back out
     of reach, or crowds you, more than you do.
122. A trained model (`brain=model`, a `.hsmmodel`). Expected: the same `smooth_mouse` line, and steps 118 and 119 hold for it
     too.

### Armour read from the game's list (0.2.0) — PENDING — HUMAN TESTING

Fetch, offline, Free Mode, `record=1`. Send `Fetch.log` and `Clones/<your name>.hsmclone` after the steps. Up to pre16 every
`clone: armour:` line said `(0 pieces)`; these check the new reader.

123. Start a Free Mode fight in some armour, against a foe in armour. Expected: within a few seconds `Fetch.log` has
     `clone: armour: me ... (N pieces)` and `clone: armour: foe ... (N pieces)` with N above 0, and an `adapter: armour <class>
     slot=... -> ...` line for each kind of piece the first time it is seen. No `engine: map ... not read` or `adapter: armour map
     ... not read` line. Say any part that reads wrong (mail read as plate, an open helmet read as visored).
124. Fight naked (take everything off). Expected: `clone: armour: me ...` still lists one piece, the underwear
     (`BP_Armor_Legs_Panties_C`), read as cloth on the legs.
125. Take off a piece, or let one be knocked off, mid-fight. Expected: a new `clone: armour:` line within two seconds, one piece
     fewer. Put one on (pick one up): one more.
126. Fight a clone recorded before this version. Expected, as it loads: `clone: 100% of the recording says both fighters were
     bare, which is the armour reader before this version: armour not known there`. It plays as it did. Then record a few
     minutes, and fight the clone again: the line's figure drops below 100%.

### The clone rework, part 1: seeing what it does (`look_log`, `blind_ab`) — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`. `docs/CLONE.md`, "The rework". Send `Fetch.log` and `Fetch.looks.csv`.

127. Nothing set. Start a clone fight with no rework key in `Fetch.ini`. Expected in `Fetch.log`, as the clone loads:
     `clone: rework: off`, and a line `clone: of what it copies, N% is going nowhere ... and N% is waiting at a distance;
     leave_out=1 leaves those out too (now: played)`. The clone fights as it did before this version: say if anything is
     different.
128. `look_log=1`. Fight the clone for two minutes. Expected: `clone: look_log=1: each look of the clone goes to Fetch.looks.csv`,
     and the file next to `Fetch.log` has a header line and about five lines a second of fighting. The game runs as smoothly
     as without it.
129. `blind_ab=split`. Expected as the clone loads: `clone: blind_ab=split: each life of the clone has it on or off ...`. Fight
     six lives of the clone, and after each one write down "more like me" or "less like me" before looking at anything. Then
     read `Fetch.log`: each `clone: down` is followed by `clone: blind_ab: life N had split ON` or `OFF`, three of each in six
     lives. Send your notes with the log.
130. `blind_ab=nonsense`. Expected: `clone: blind_ab=nonsense is not a setting of the rework; no blind test`, and the clone
     plays as in step 127.
131. The panel (`=`) with `split=1`. Expected: the "now playing" line ends in `feet: ...` with a move of its own, which changes
     about as often as the main one.

### The clone rework, part 2: the fixes — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`, the clone-thinking panel on (`=`). One key at a time, the others
unset, unless a step says otherwise. `docs/CLONE.md`, "The fixes". Each step is also worth a `blind_ab=<key>` run (step 129).

132. `clone_lock=1`. Expected as the clone comes in: `clone: clone_lock=1: with a guard up its camera follows you by the game's
     lock-on rule, at Lock On Strength N (yours)` (or `the game's default: yours is off`). Walk round the clone while it holds
     a guard up, 2 to 5 m off. Expected: it keeps facing you, as a player with the camera lock does, and the panel says
     `camera locked`. With its guard down it turns as before. Say if it spins, shakes, looks at the ground or the sky, or
     swings wide of you more than without the key.
133. `clone_lock=1`, you on the ground. Fall over (or get knocked down) in front of it. Expected: `camera locked` goes while you
     are down, as the game's own lock lets go of a fallen fighter.
134. `clone_loose=1`. Disarm the clone, or spawn it with a weapon and knock it out of its hands, with the weapon lying a few
     metres from it. Expected: it goes for the weapon and picks it up more often than without the key. Count tries and
     pick-ups over ten disarms each way. Without a weapon near, it fights bare-handed as before.
135. `weapon_gate=1`. Fight a clone whose recording has at least two weapon types (a sword and a polearm, say), with
     `clone_weapon=` set to one of them, then the other. Expected: its moves are that weapon's (the panel's move names end in
     that weapon type), and bare-handed it plays bare-handed moves. Say if it stands still or looks lost: that is the gate
     with too little to play.
136. `leave_out=1`. Expected as the clone loads: the `going nowhere ... waiting` line ends `(now: left out)`. Fight for five
     minutes. Expected: it runs off across the map for no reason less often, and stands doing nothing at a distance less
     often, than without the key. Count both, each way.
137. `foe_cut=1`. Expected as the clone loads: `clone: the recorder's foe became another fighter N times inside a stretch of
     play; foe_cut=1 ends the clip there (now: it ends)`. Fight for five minutes. Expected: it turns away from you
     mid-fight to face nothing less often. This one matters most for a recording made with `duel=0` or in a career.
138. `hold_swing=1`. Expected: its swings go through more often: fewer that start and stop half way. It still breaks off a
     swing when you hit it or step right out of reach.
139. `rework=1`. Expected as the clone loads: `clone: rework: lock, loose, weapon_gate, leave_out, foe_cut, hold_swing, split`.
     Fight for ten minutes. Say whether it fights more like the player it was recorded from, and anything it does that it
     did not do before. Then `blind_ab=rework` for six lives (step 129).
140. Recording. Record a few minutes of a Free Mode fight against two or more of the game's own fighters (`duel=0`, no clone),
     and kill one while another is near. Expected: the recording loads in this version and in pre16, and the clone made
     from it fights as one made before.

### The clone rework, part 3: choosing the moment — PENDING — HUMAN TESTING

As part 2. `docs/CLONE.md`, "Choosing the moment". The lab says `split` makes the clone's input more like the player's, and can
say nothing of how it looks: these steps are what decides whether each stays.

141. `split=1`. Fight for five minutes. Expected: it moves about while it swings and guards more as the player does (it stands
     still to swing less, and idles less). Watch for the two halves disagreeing: walking away while swinging at you, or
     stepping in with its guard down every time. Say which you saw, and how often. Then `blind_ab=split`, six lives.
142. `split=1` and the panel (`=`). Expected: the `feet:` move changes about as often as the main one, and not in the same
     instant.
143. `vote=0.5`, alone and then with `split=1`. Expected: steadier, with fewer odd one-off moves. Say if it has gone flat:
     fewer swings, fewer key presses, or the same move again and again.
144. `event_looks=1`. Expected: it answers a swing of yours, or being hit, a little sooner (a guard up, a step back). Every half
     minute `Fetch.log` still says what a look takes: say if the average is over 1 ms or the game stutters.
145. `sharpness=1`. Expected: it leans to the moves that worked for its player: more of their hits land, and it gets hit a
     little less. It must still fight like them: say if it only ever does one thing. `blind_ab=sharpness`, six lives.

### The clone rework, part 4: purpose (`clone_purpose`) — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`, `clone_purpose=1`, the panel on (`=`). `docs/CLONE.md`, "Purpose".
Try it alone first, then with `rework=1`. Send `Fetch.log` and, with `look_log=1`, `Fetch.looks.csv`.

146. As the clone loads. Expected in `Fetch.log`: `clone: rework: purpose`, then `clone: purpose: the recording is N% closing,
     N% fighting, N% fetching a weapon, N% getting up, N% holding off, N% finishing a downed foe, N% letting one be` and `clone: purpose: with empty
     hands and a weapon lying near the player went for it N% of the time; far from the foe they were closing N% of the time`.
     Say whether those figures sound like the player. A line `too little ... in the recording to go by` names a purpose the
     clone will not choose.
147. The panel. Expected: the "now playing" line ends in `purpose: closing`, `fighting`, `fetching`, `getting up`,
     `holding off`, `finishing`, `letting a downed foe be` or `none`, and it matches what the clone is plainly doing. Next to you it says `fighting`;
     with you on the ground near it, `finishing` or `letting a downed foe be`; with it on the ground, `getting up`.
148. Far off. Back away to 6 m or more and stand. Expected: it either comes for you (`closing`) and keeps coming until it is
     in reach, or holds off (`holding off`) for a second or two and then chooses again. It should not start for you and stop
     after a step, over and over. Count how often it does over two minutes, with the key and without.
149. Running off. Fight for five minutes. Expected: it does not run across the arena to nothing. If it does, the panel says
     what purpose it had: write that down.
150. A weapon on the ground. Knock its weapon out of its hands (or `clone_weapon=` a type and disarm it) with the weapon a few
     metres off. Expected: about as often as step 146's figure says, the panel says `fetching`, the clone turns to the
     weapon and goes to it; otherwise it fights on bare-handed. When it goes, count how often it comes back armed. A try
     that fails ends in `purpose: none` for 8 s, and when it goes down the log says `clone: purpose: it gave up closing or
     fetching N times this life`.
151. Getting nowhere. Keep 6 m or more from it by backing off as fast as it comes, for a minute. Expected: `closing`, then
     `none` after about 3 s of getting no nearer, then it chooses again 8 s later; the give-up count in the log goes up.
152. `blind_ab=clone_purpose`, six lives, as step 129.

### The clone rework, part 5: what the recorder keeps now — PENDING — HUMAN TESTING

Fetch, offline, Free Mode, `record=1`. `docs/CLONE.md`, "The camera lock, the other fighters, and giving up". Send `Fetch.log`
and the recording.

153. Start recording a fight. Expected, once: `clone: recording the camera lock too (now set, Lock On Strength N), and the N
     other fighters in the fight`, with the lock as your game has it (`not set` if you toggled it off) and your own strength.
     The game runs as smoothly as before.
154. `duel=0`, several of the game's own fighters. Record two minutes. Expected: the same line says how many others there
     were. Then fight the clone of that recording (`clone=<name>`): as it loads, `clone: coverage: ... the camera lock and the
     other fighters in N%` with N above 0, and `where it knows: the camera lock was on in N%, and other fighters were in the
     fight in N%`. Say whether those two figures sound right for how you played.
155. The lock off. Toggle the camera lock off in game, record three minutes of fighting with your guard up, then fight that
     clone with `clone_lock=1`. Expected: `the camera lock was on in 0%` (or close), and the panel never says `camera
     locked` while it plays those moves. Record three more minutes with the lock on: now it does lock while playing the new
     ones.
156. Giving up. Make a foe give up (beat it until it surrenders), and give up yourself once, while recording. Then load the
     clone. Expected: `clone: coverage: how fights ended, where the events say: ... foes that gave up 1; the player ... gave
     up 1` (plus what was there before).
157. An older Fetch. Put a recording made by this version in a pre16 install's `Clones/` and fight its clone there. Expected:
     it loads and fights as any recording does, with the same `N h of play` in the log as this version says.
158. The readout. Load a clone of a recording you know well. Expected: the `clone: coverage:` lines name the weapon types you
     recorded with about the minutes you would guess, and call thin the ones you barely used.

### The clone rework, part 6: style, a downed foe, the order of moves — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`. `docs/CLONE.md`, "Style" and "Purpose".

159. The style lines. Load a clone of a recording you know well. Expected in `Fetch.log`: `clone: style: where its hits
     landed: head N%, chest N%, ...`, a line on armour, `clone: style: a foe went down near it N times, and it struck the foe
     on the ground N of them (N%)`, and up to four `after a swing ...: most often ...` lines. Say whether they describe the
     player: where they aim, whether they finish a fighter on the ground, what they do after a swing.
160. Armour. Record ten minutes against armoured foes on this version, hitting where the armour is not, then load the clone.
     Expected: the armour line now reads `of its damage where the foe's armour is known, N% was on a part with armour on`,
     with a low N. Do the same hitting plate on purpose: a high N.
161. A downed foe, `clone_purpose=1`. Expected as the clone loads: the purpose line ends `N% finishing a downed foe, N% letting
     one be`, and the next line ends `with a foe on the ground near they were finishing it N% of the time`. Let the clone
     knock you down ten times (or fall over in front of it). Expected: the panel says `finishing` or `letting a downed foe
     be`, the same one until you are up, and about as often each as the log's figure says. When it says `finishing` it comes
     at you on the ground; when it says the other it does not strike you.
162. `sequence=1`. Expected as the clone loads: `clone: rework: sequence 1.00`. Fight for five minutes. Expected: its swings
     come in the player's own order (if they swing left then right, so does it, more often than without the key). Say if it
     has become predictable, or stops mid-combination. `blind_ab=sequence`, six lives.

### The clone rework, part 7: "that is not me", and a line for each life — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`, `notme_key=F8`. `docs/CLONE.md`, "That is not me".

163. A line for each life. Fight the clone until it goes down. Expected in `Fetch.log`, after `clone: down ...`: `clone: life
     N: N s, N looks, N moves begun (N s each), did N body parts' worth of damage and took N, pick cost N on average, camera
     locked N% of the time` (and `; purpose: ...` with `clone_purpose=1`). The seconds match how long it lived, and the
     damage is about what you saw: it hurt you a lot or a little, and you it.
164. The key. While the clone does something you would not (a swing at nothing, a walk away), press F8. Expected: it stops
     that at once and does something else, and `Fetch.log` says `clone: not me: the move it was playing (...) is left out from
     now on; 1 moves are, N% of what it would play`. A file `Clones/<name>.notme` appears next to the recording.
165. It lasts. Press F8 on five moves, close the game, start it and fight the clone again. Expected as it loads: `clone: not
     me: 5 moves are left out (N% of what it would play), from the .notme file beside the recording`. Over five minutes you
     do not see those moves again.
166. Taking it back. Delete `Clones/<name>.notme` and load the clone. Expected: no `clone: not me:` line as it loads, and the
     moves come back.
167. The recording is untouched. Before step 164 note the size of `Clones/<name>.hsmclone` (with `record=0`); after step 165
     it is the same, and a pre16 Fetch still loads it.
168. Nothing to stop. Press F8 with no clone in the fight, with the menu open, and while the clone lies dead. Expected: nothing
     happens, or a `clone: not me: it is playing no move now` line; no crash.
169. A bad key. `notme_key=P` (the game's pause key), then `notme_key=;` (the menu's). Expected: `fetch: notme_key=... is not
     a key Fetch can use here ...; no such key`, and the menu and the pause menu work as before.
170. A trained model (`brain=model`). Press F8. Expected: nothing happens and nothing is written.

### The clone rework, part 8: fight phases and signature habits — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`. `docs/CLONE.md`, "Fight phases and signature habits".

171. `phases=1`. Expected as the clone loads: `clone: rework: phases 1.00` and `clone: fight phases: fresh N% even N% ahead N%
     behind N% foe down N%`, a phase with too little marked `(too few, not held to)`. The shares look like your fights (a
     player who wins most fights has more ahead than behind).
172. Fight it for five minutes, getting ahead of it (hurt it more than it hurts you) and then behind. Expected: once behind it
     fights as you do when behind (more careful, or more desperate: whichever you are), and once ahead as you do then. Say
     whether you could tell. `blind_ab=phases`, six lives: say which lives felt more like you.
173. `habits=1`. Expected as the clone loads: up to five `clone: signature habit: ...` lines, or `clone: signature habits: none
     stands out`. Say whether the habits listed are yours (`the foe close, just hurt, it makes a guard 70% of the time` and
     so on).
174. Fight it for five minutes and set up the moments those lines name. Expected: it does what the line says, more often than
     with `habits=0`. Say if it has become predictable. `blind_ab=habits`, six lives.
175. `phases=1 habits=1 sharpness=1 rework=1`. Expected: the clone loads (both lines above), plays, and the `clone: life N:`
     lines read as before; nothing stalls. Off again (`phases=0 habits=0`): no phase or habit lines, and the clone as before.

### The clone rework, part 9: a net for the feet — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode, `brain=replay`. `docs/CLONE.md`, "A net for the feet".

176. `feet_net=1`. Expected as the clone loads: `clone: rework: feet_net 1.00` and `clone: feet net: trained in N ms on N
     moments; it puts the player's way first N% of the time (always "..." would be N%)`. Say how long the load took against
     `feet_net=0` (the line's ms is the training alone): a long recording should add a second or two, and the game must not
     freeze while it trains (loading is on its own thread).
177. Fight it for five minutes. Expected: its footwork is more like yours: it closes, backs off and circles when you would, and
     less often walks the wrong way for the moment. Say whether you could tell. `blind_ab=feet_net`, six lives: say which
     lives felt more like you.
178. `feet_net=1 split=1`. Expected: as 177, and its feet and hands still go together as before (no sliding while it swings).
179. A short recording (under two minutes of fighting) with `feet_net=1`. Expected: `clone: feet net: not trained (N moments
     the clone plays; it wants 2000); the feet pick as without it`, and the clone plays as with `feet_net=0`.

### Training sessions, part 2: disarmed and two-foes stages — PENDING — HUMAN TESTING

Offline Free Mode, no clone needed. `docs/CLONE.md`, "Training sessions".

180. `drill_stages=1 drill_minutes=5`, start a training session. Expected in `Fetch.log`: `drill: planning a 5 min tour from
     ...'s recording, with disarmed and two-foes stages (drill_stages=1)`, and the plan line with `/disarmed` on the second stage
     and `/two foes` on the fourth.
181. The second stage. Expected: the banner says `(your weapon drops as each foe comes)`; as the foe comes, your weapon falls at
     your feet and `drill: disarmed: 1 weapon dropped at your feet; pick one up`. You can pick it up and fight. After you beat that
     foe, the next one comes and the weapon drops again. Say whether dropping it ever left you unable to pick it back up.
182. The fourth stage. Expected: the banner says `, two at once`; two foes come, the second about 1.5 s after the first, to your
     right, `drill: foe spawned: ... (the second, to your right)`. Each is replaced 3 s after it dies, and no third foe comes.
     Free Mode's own fighters still leave. Say whether the two attack you together.
183. After the session, `tools/hsmclone.py info` on your recording: the stages are counted as before. Load the recording in
     Fetch 0.1.0-pre16 (or any older Fetch): it loads, and nothing is refused.
184. `drill_stages=0` (the default): a session as before, every stage plain, one foe at a time, your weapon kept in hand.

### Whom the clone fights (clone_target) — PENDING — HUMAN TESTING

A clone of your own, offline, Free Mode with its own fighters in. `docs/CLONE.md`, "Whom it fights".

185. `duel=1 clone_target=nearest`. Expected once the clone is in: `clone: clone_target=nearest does nothing while duel=1 (the
     other fighters leave); it fights you`, and it fights you as before.
186. `duel=0 clone_target=nearest`, with two or three of Free Mode's fighters in. Expected: the clone goes for the nearest of
     them (or you, when you are nearest), with a `clone: target (nearest): now ...` line each time it turns. Walk away from it so
     another fighter is nearer: it turns to that one within about a second, not back and forth.
187. `clone_target=threat`. Expected: it goes for the one coming at it armed, rather than one turned away or unarmed. Say
     whether it turns on whoever attacks it.
188. `clone_target=weakest`. Expected: it goes for a hurt fighter over a fresh one. When the one it fights goes down and others
     stand, it turns at once (`... now ...` line), and never to a fighter on the ground while one stands.
189. `clone_target=player duel=0` (the default rule). Expected: it fights you as before, even with others nearer, and stands
     off while you are dead, as before. No `target` lines.
190. `clone_target=strongest` (not a rule). Expected: `fetch: clone_target=strongest is not one Fetch knows (player, nearest,
     threat, weakest); it fights you`.

### The clone rework, part 10: the arena's edge (arena_edge) — PENDING — HUMAN TESTING

A replay clone of your own, offline, in an arena with a fence or wall you can lead it to. `docs/CLONE.md`, "The arena's edge".

191. `arena_edge=1`. Expected as the clone loads: `clone: arena_edge 1.00: it looks round twice a second; ...`, and once it
     is in, `clone: edge: open 3.0 m round it; ...` in the middle of the arena.
192. Lead the clone to a wall or fence so it stands with it behind it, then press it. Expected: `clone: edge: a wall 0.x m
     back` (or `back left`, `back right`), and it steps aside or forward rather than backing into the wall as often as with
     `arena_edge=0`. Say which you saw, and whether it ever stuck facing the wall.
193. Somewhere with a drop (a ledge, a pit, the edge of a raised floor), if a level has one. Expected: `clone: edge: a drop ...`
     when it is near the edge, and it steps off less than with `arena_edge=0`.
194. Fight a minute in the open with `arena_edge=1` and with `arena_edge=0`. Expected: no difference you can tell, and no
     `edge: a wall` lines with nothing near (another fighter, a weapon on the floor or a body counts as nothing). Say if a
     line names a wall that is not there.
195. `blind_ab=arena_edge`, five lives or more near a wall. Expected: the life lines say `blind: on` or `off`; say which lives
     felt like they kept off the wall before reading them.

### The clone rework, part 11: finding its way (clone_path) — PENDING — HUMAN TESTING

A replay clone of your own, offline, in a level with a wall, fence or building you can put between you and it. `docs/CLONE.md`,
"Finding its way".

196. `clone_path=1`. Stand behind a wall from the clone, more than 3 m off, so it cannot see you. Expected: `clone: path: the
     foe is ... m off and out of sight; it goes round by the game's navigation, ...`, and it comes round the wall to you instead
     of walking into it. Say whether its walk round looked like your own.
197. Once it is round and sees you. Expected within about 2 s: `clone: path: the foe is in sight (or near); it goes straight
     at it, as recorded`, and it fights as before.
198. The same with `clone_path=0`. Expected: no `path` lines; it walks at the wall as before. Say how much better 196 was.
199. In the open, a minute's fighting with `clone_path=1`. Expected: no `path` lines (or only when a body or a fence is between
     you), and no difference you can tell.
200. If `Fetch.log` says `nav: FindPathToLocationSynchronously is not as expected in this build; no paths` or `nav: a path has
     no PathPoints in this build; no paths`, send the log: the clone goes as without it.

### The clone rework, part 12: aiming the tip (tip_aim) — PENDING — HUMAN TESTING

A replay clone of your own, armed, offline. `docs/CLONE.md`, "Aiming the tip".

201. `tip_aim=1`, `clone_lock=0`. Load the clone. Expected: `clone: tip_aim 1.00: during a swing in reach its camera turns up to
     8 degrees ...` once.
202. Fight it for two minutes, crouching and stepping aside now and then. Expected every 30 s: `clone: tip aim: N swings aimed,
     the camera turned X degrees on average`, with N above 0 and X under 8. Say whether its blows found you more often than with
     `tip_aim=0`, and whether its camera ever looked like it jerked.
203. Stand off more than 2.5 m, or fight an unarmed clone. Expected: `tip aim: no swings in reach to aim`.
204. `tip_aim=1` with `clone_lock=1`. Expected: while the lock holds its camera, its swings look exactly as with `tip_aim=0`.
205. `blind_ab=tip_aim`: two rounds, one with it on. Say which round's clone hit you more, and which felt more like the player,
     before reading which was which.

### Packed recordings (pack) — PENDING — HUMAN TESTING

Your own recordings in `Clones/`. Keep a copy of `Clones/` first. `docs/CLONE.md`, "Packed recordings".

206. `pack=1`. Start the game. Expected within a few seconds: `fetch: pack: Clones/<name>.hsmclone (... MB) packed into
     <name>.hsmpack (... MB) ...` for each recording, about a third of the size, then `fetch: pack=1: N recordings packed, 0
     already packed`. Each `.hsmclone` is the same size, with the same date, as before.
207. Start the game again with no fight between. Expected: `fetch: pack=1: 0 recordings packed, N already packed`.
208. Record a fight into a recording, quit, start again. Expected: that one recording packed again, the others already packed.
209. `record=0`. Move a `.hsmclone` out of `Clones/` and leave its `.hsmpack`. Pick that clone in the menu and fight it. Expected: `clone: no
     .hsmclone; Clones/<name>.hsmpack unpacked (... MB from ... MB)`, and it fights as the `.hsmclone` did. Move the `.hsmclone`
     back after.
210. Copy a `.hsmpack` to `Damaged.hsmpack`, cut its end off (or change a few bytes in the middle) and pick `Damaged`. Expected:
     `clone: Clones/Damaged.hsmpack was refused: damaged`, no clone, and no crash. Delete it after.
211. With `pack=0` (the default): no `pack` lines, and nothing new in `Clones/`.
212. `pack=1`, `record=1`, a name of your own (`name=PackTest`). Fight a little, quit, start (it packs `PackTest`), quit. Move
     `PackTest.hsmclone` out, fight a little more (a new, smaller one is made), quit and start. Expected: `fetch: pack:
     Clones/PackTest.hsmpack holds more than PackTest.hsmclone, or other play; it is kept, ...`, and the `.hsmpack` is the size it
     was. Delete the `PackTest` files after.

### A fighter the game has not dressed yet (0.2.0) — PENDING — HUMAN TESTING

The first 0.2.0 build crashed here: the next foe of a Free Mode fight comes in with no armour listed for a moment.

213. `record=1`, no clone, Free Mode. Kill the foe and let the next one come in, three times. Expected: no crash, and for each
     new foe a `rig: bound ...` line followed within two seconds by `clone: armour: foe ... (N pieces)`. Then the same with a
     clone set (`clone=1`, `duel=1`): kill the clone twice and let it come back.

### After the first playtest of 0.2.0 — PENDING — HUMAN TESTING

Three things the first 0.2.0 playtest found. A clone of your own, offline, Free Mode, `clone=<name>`, `duel=1`.

214. (From 0.5.2: steps 244 to 246 replace this one.) The win. Kill the clone. Expected: before the clone first falls, no win music (`fetch: held back the game's own win ...`);
     within two seconds of its fall, `fetch: Fetch's foe is beaten: the game's own win is let through from here in this level`,
     the game's win music and a moment of half speed, once. The clone still comes back and fights. Walk out of the arena, or
     hold the give-up key: the game does not say you lost. The same in a training session, at the first foe beaten.
215. A kit with no weapon. With `clone_weapon=kit` and a recording made in Free Mode where the game hands you your weapon.
     Expected about 1.5 s after the clone comes in: `clone: weapon: its kit put nothing in its hands, so it is given a <type>,
     the type its recording has the most play with ...`, and the clone holds a weapon of that type and swings it. A clone
     whose kit does arm it: no such line, and the kit's weapon as before.
216. A smaller recording at a high frame rate. At 120 frames a second or more, record ten minutes. Expected: the file grows by
     about 9 MB (it was about 18), and `tools/hsmclone.py info` gives about 20 rows a second of play (rows / (hours x 3600)).
     At 60 frames a second: as before, about 9 MB. The clone of such a recording loads in this Fetch and in pre16.

### Replay is the standard (0.2.2) — PENDING — HUMAN TESTING

`Clones/` with a recording and a model of the same name (`Ana.hsmclone` and `Ana.hsmmodel`), `clone=Ana`.

217. `brain=auto`. Expected: `clone: Ana: replay, ...`, the rework's lines as it loads, and no `trained model` line. Up to 0.2.1
     this played the model.
218. `brain=model`. Expected: `clone: this is a trained model (.hsmmodel), as brain=model asks. Trained models are being phased
     out: ...`, then `clone: Ana: model, ...`, and it fights as a model did before.
219. Move `Ana.hsmclone` out, `brain=auto`. Expected: `clone: this is a trained model (.hsmmodel), for there is no recording of
     that name. ...`, and the model plays. Move the recording back after.

### The clone's body and "You lost" (0.3.0) — PENDING — HUMAN TESTING

A clone of your own, recorded at Free Mode's build 2.0 (or any Weight over 1), offline, Free Mode, `clone=<name>`, `duel=1`.

220. `clone_build` not set. As each clone comes in: `adapter: Willie_BP_C_... build kept as its player's (Weight 2.000, mass x1.50,
     grip x2.00)` (your own Weight there), and no `build clamped` line for it. Fight ten minutes. Expected: the clone keeps its
     weapon through binds and hits that took it from 0.2.1's clone, and its `clone: life N:` lines show damage done above 0.0
     in most lives. Send `Fetch.log` and `Fetch.looks.csv`.
221. `clone_build=cut`. Expected: `adapter: Willie_BP_C_... build clamped (Weight 2.000 -> 1.000, mass x1.25, grip x1.50)`, as in
     0.2.1. `clone_build=nonsense`: `fetch: clone_build=nonsense is not one Fetch knows (player, cut); ...`, and the line of 220.
222. The first clone of a level, before the game's win has come. Knock it out, or let it lie down a while, or hold your blade to
     its throat. Expected: no "You lost", the game not paused, and `fetch: the clone is out of the fight: the game's own "You
     lost" for it is stopped (N this level)` once for that clone, N counting the clones. Say what the knocked-out clone does
     then: the game no longer marks it as given up, so it may get up and fight on. Kill it: within two seconds `fetch: Fetch's
     foe is beaten: ...` and the game's win, once. The next clone comes and fights.
223. Let the clone beat you. Expected: the game's own "You lost" (or its death screen), as before, and no `the clone is out`
     line for you.
224. A training session (`drill_minutes=5`). Knock a foe out and kill it. Expected: it counts as beaten, the next foe comes, and
     no `the clone is out` line: a session's foes are the game's own.

### Two log lines (after 0.3.0) — PENDING — HUMAN TESTING

225. Fight three clones. Expected in `Fetch.log`: `adapter: hair of Willie_BP_C_... simulation off, destroyed` as each one goes,
     and no `call: SetEnableSimulation has no param bEnable` (0.2.1's playtest log has it 60 times). `rig: Willie has no field
     'Bend Over Extreme' (said once)` comes at most once a game start, not once a clone (285 times in 0.2.1's playtest log).

### How long the clone keeps to a move (stay, 0.3.1) — PENDING — HUMAN TESTING

226. `stay=0.5` with `rework=1`. Expected as the clone loads: `clone: rework: lock, loose, weapon_gate, leave_out, foe_cut,
     hold_swing, split, stay 0.50`. Fight five lives. Expected: its `clone: life N:` lines say `moves begun (0.5 s each)` or
     longer (0.2.1: 0.3 to 0.4 s), and its swings are played out more often. Say whether it hits harder, and whether it still
     moves like you. `stay=nonsense` or no `stay` line: no `stay` in the rework line, and the clone plays as in 0.3.0.
227. `blind_ab=stay`, no `stay` line. Fight ten lives without reading the log, and write down which felt harder and more like
     you. Then read `clone: blind_ab: life N had stay ON` / `OFF` (ON is 0.5, OFF 0.75) and each life's damage done and move
     length. Send `Fetch.log` and `Fetch.looks.csv`.

### Recordings packed as they are written, and Pack old recordings (compress, 0.4.0) — PENDING — HUMAN TESTING

228. Keep a copy of `Clones/` first. Start the game with a fresh `Fetch.ini` (or `compress=1`) and `record=1`. Expected:
     `fetch: compress=1: recordings are packed as they are written`. Fight for ten minutes, with no hitches you did not have in
     0.3.1. Expected: the recording grows by about 3 to 4 MB, not about 9, and no `clone: writing to Clones/ failed`. Fight a clone
     of that recording: it plays as in 0.3.1.
229. Open the menu (`;`). Expected: a "Pack old recordings" row reading `Enter: pack N to a third (originals to Clones/unpacked)`,
     N being the recordings made before 0.4.0. Nothing in `Clones/` has changed yet. Press Enter while recording keeps play (a foe near): `Pack: not in the middle of a
     recorded fight`. Then with no foe near, or recording off. Expected: the row
     reads `packing X...`, then a note says what was packed; in `Fetch.log`, one `fetch: pack old: Clones/<name>.hsmclone A MB -> B MB;
     the original is Clones/unpacked/<name>.hsmclone` per recording (about a third) and a `fetch: pack old: N packed` total.
     `Clones/unpacked/` holds the originals, and the row then reads `all packed`. Fight each packed clone: each plays as before.
230. Rename one packed recording in the menu and merge two packed ones. Expected: both work, and the merged clone plays. Then
     run `python tools/hsmpack.py unblock Clones/<name>.hsmclone` on one: it writes `<name>-unpacked.hsmclone`, the same size as
     the original in `Clones/unpacked/`. Send `Fetch.log`.

### Read again between lives (reload) — PENDING — HUMAN TESTING

231. `record=1`, `record_clones=1`, and `clone=` your own recording (`reload=1`, the default). Fight it, and kill it. Expected in
     `Fetch.log` while its body lies there: `clone: reload: its recording is A MB now, B MB when it was read; reading it again
     while the next one waits`, then `clone: reload: read again (...); the next clone plays it` and `fetch: clone now ...`. The next
     clone comes in at most a few seconds later than in 0.3.1, and its `clone: life N:` line counts on from the one before (not 1
     again). Say whether there is a hitch as the clone goes down, and how long the next one takes to come on this machine.
232. Fight a clone of another player's recording (one you do not record into), and kill it twice. Expected: no `clone: reload:`
     lines, and the next clone comes as in 0.3.1. Then `reload=0` with your own: no `clone: reload:` lines. Send `Fetch.log`.

### The clone keeps its own weapon in Free Mode — PENDING — HUMAN TESTING

233. Free Mode against bots (some with polearms), `clone_weapon=kit` (the default), the clone of a recording whose kit holds a
     weapon (your own). Let several rounds restart. Expected: each clone comes in holding its kit's weapon (yours, not a bot's
     or a generated one), and `Fetch.log` has no `its kit put nothing in its hands` line. Where the game was slow to arm it, a
     line `clone: weapon: waited N s for its kit (...); its hands hold its kit's weapon`. Say whether the clone is ever unarmed
     for more than a moment as it comes in.
234. `clone_weapon=random` in the same fight. Expected: each clone holds the weapon Fetch gave it (`clone: weapon: <type> (random)`),
     and the game does not swap it for its kit's a moment later. Send `Fetch.log`.

### The clone keeps its weapon, and whole swings on the player's clock (keep_weapon, clone_intent, 0.5.0) — PENDING — HUMAN TESTING

Offline, Free Mode, a clone of your own recording, `duel=1`, `brain=replay`, `rework=1`, `look_log=1`.

235. `clone_intent=1`. As the clone comes in, `Fetch.log` has `clone: rework: ...` with `keep_weapon, clone_intent` in it, then
     `clone: moves: N attacks (M on a foe down), L ms long at the median; waits between two in reach W ms at the median, X ms at
     the 90th percentile (K waits); first attack F ms after coming into reach (J times); attacks begun within R m`, with N in the
     hundreds, W and X under 1500, and `clone: keep_weapon: a grab key plays only as the player pressed it whole, from an empty
     hand; it never drops or sheathes its own weapon`. A weapon type held in the recording for under 50 attacks has its own line:
     `clone: moves: N attacks with <type>, fewer than 50: with it in hand clone_intent leaves the clone as it was`.
236. Fight 15 minutes as you like (`keep_weapon` is on unless set to 0). Count the times the clone's weapon leaves its hands
     without you knocking it out of them. Expected: few or none. Each `clone: life N: ...` line says `armed` 90% or more (34 to
     85% in 0.4.0's playtest) and, in most lives, `weapon left its hand 0 times`. Each time it does leave, a line `clone: weapon:
     left its hand at N s, playing row R, grab presses since it came in: P played, K kept back`: send those. (From 0.5.1 the
     clone throws as the player did, so this step is replaced by 241.)
237. `blind_ab=clone_intent`, eight lives. As it loads: `clone: blind_ab=clone_intent: ...`. Before reading the log, write down
     for each life whether it attacked more on its own, whether its swings landed harder, and whether it felt more like you.
     Then read each `clone: blind_ab: life N had clone_intent ON` (or `OFF`). Expected: the ON lives rated better. The ON lives'
     lines end `; attacks: N begun at the start (H held whole, C cut short, F forced by the clock, K finishing), E entered half
     way`, with N well above E; OFF lives have no `attacks:`. Damage done over damage taken (`did X body parts' worth of damage
     and took Y`) at 0.4 or more in the ON lives (0.1 to 0.2 in 0.4.0's playtest). Send `Fetch.log` and `Fetch.looks.csv`
     (its last three columns, `intent,row_kind,idle_ms`, say what the director did at each look).
238. `clone_intent=1`. Let the clone knock you down a few times, and stay down. Expected: once it is within about 2.5 m of you it
     strikes rather than standing by, and its life line counts `K finishing` above 0. (It walks to you no more than before.)
     Then `clone_finish=player`: `clone: rework:` says `clone_intent (no finishing)`, it finishes as often as the recording
     happens to, and `K finishing` is 0. (From 0.5.1 the push is as strong as the player's own habit: see 243.)
239. Go down to the clone once and let the round end; another time leave the level with the clone standing. Expected: `clone:
     you went down; life N of the clone goes on`, then a single `clone: life N: ...` line for that life, ending `(it went down,
     after you did)` or `(you went down, then the fight ended)`; leaving with it standing, one line ending `(the fight ended with
     it standing)`. Never two lines for one life, and none missing.
240. `keep_weapon=0 clone_intent=0` with `rework=1`. Expected: no `clone: keep_weapon:` or `clone: moves:` lines, neither name in
     `clone: rework:`, life lines with no `attacks:` or `grab presses:` (they end `weapon left its hand N times`), and the clone
     fights as 0.4.0's did. Send `Fetch.log`.

### The clone throws and drops as you did, and only then (keep_weapon, 0.5.1) — PENDING — HUMAN TESTING

0.5.0's `keep_weapon` kept back every grab press begun with a weapon in hand, so the clone never threw its weapon even where its
player did. From 0.5.1 it plays those whole; it still never plays a cut-off piece of a press, nor a pick-up of the player's with
a weapon in its own hand. Offline, Free Mode, `duel=1`, `brain=replay`, `rework=1`, a clone of a recording in which the player
throws their weapon now and then (your own, if you throw).

241. Fight 15 minutes as you like. As it loads, `clone: keep_weapon: a grab key plays only as the player pressed it whole, and
     with a weapon in hand only where theirs held one: ...`. Expected: the clone throws (or drops, or sheathes) its weapon now
     and then, about as often as the recording's player did and at the same kind of moment, and not at full health with you
     far off and nothing going on. Each time its weapon leaves its hand, `clone: weapon: left its hand at N s, ...` ends either
     `; T s after it played a grab press of the recording with it in hand (the player's throw, drop or sheathe; L so far)` or
     `; no grab press of its own with it in hand just before: knocked out of its hand`. Note for a few of them what you saw (a
     throw, a drop, you knocked it out) and check it matches the line. Each `clone: life N:` line has `grab presses: K kept back,
     P played (L with a weapon in hand: ...)`, with L above 0 in some lives if the player threw. Send `Fetch.log`.
242. Knock the clone's weapon out of its hands a few times. Expected: each such loss says `knocked out of its hand`, and the
     clone picks one up as often as 0.5.0's did when it is near one (its pick-ups play once its hand reads empty; it still does
     not go and fetch one). Send `Fetch.log`.

### Finishing as keen as the player was (clone_intent, 0.5.1) — PENDING — HUMAN TESTING

243. `clone_intent=1`. As it loads, `clone: moves: N attacks (M on a foe down, at S% of the rate on a standing foe in reach)`.
     Let the clone knock you down a few times and stay down. Expected: the higher S, the more often it strikes you on the
     ground once it is within about 2.5 m, and its life lines count `K finishing` above 0; with M at 0 (S 0%) it never goes
     for you on the ground, as its player never did. It never looks forced: no strike where the recording has nothing that
     fits. Try a second recording (another player's, or one where you finished more or less) if you have one, and compare.
     Send `Fetch.log`.

### The win in a clone duel: quiet, and never before the clone (hold_win, 0.5.2) — PENDING — HUMAN TESTING

These replace step 214. A clone of your own, offline, Free Mode, `clone=<name>`, `duel=1`, `hold_win=1` (the default).

244. Kill the clone. Expected:
     - Before it first falls, `fetch: held back the game's own win ...`.
     - Within two seconds of its fall, `fetch: Fetch's foe is beaten: ...`, then `fetch: the clone is beaten: the level counts
       as won, quietly (no win screen, music or slow motion ...)`.
     - No win music and no slow motion at any time.
     - The clone still comes back and fights.
     - Walk out of the arena: the next fight is offered. Hold the give-up key: the game does not say you lost.
     - The same in a training session, at the first foe beaten.
     Send `Fetch.log`.
245. The start. Use your largest recording (it takes longest to read). Start the game and go straight into a Free Mode fight,
     then start a few more fights and levels. Expected: the game never says you won before the clone is in, and no
     `fetch: the game's own win goes through (...)` line comes before the clone's first fall. If the game ever does call it won
     early, send `Fetch.log`: that line names the cause.
246. `hold_win=game`. Kill the clone. Expected: the game's own win screen, music and a moment of half speed, as in 0.5.1, and
     `fetch: the game's own win goes through (hold_win=game, ...)` once. The level counts as won.

### Fetch fights for you (pilot_key, 0.6.0) — PENDING — HUMAN TESTING

Offline, Free Mode, a clone of your own recording, `duel=1`, everything else as it comes in a new `Fetch.ini`.

247. Press F8 in the fight. Expected: `pilot: on: reading <name> to play your fighter`, then `pilot: <name> plays your fighter now;
     ...`. Your keys and mouse no longer move your fighter; it fights the clone; the view orbits your fighter from outside.
248. While it is on: V (first person, then orbit again), C (the orbit on the clone, then on you), F (free flight: W A S D, Space,
     Ctrl, Shift; it stops about 10 m past the fighters; F again goes back), the mouse turns the orbit, the wheel zooms. Each gives a
     `pilot: view ...` or `pilot: the camera is on ...` line. The sound follows the camera.
249. F8 again. Expected: `pilot: off (...): your fighter is yours again`; the view is your own first person, your mouse turns
     exactly as fast as before, and your keys answer at once with nothing held.
250. Esc and the game's pause menu while it is on: both open as ever. Close them: Fetch still fights.
251. Record with `record=1`, piloted for a minute, then fight yourself for a minute. Expected: `tools/hsmclone.py info` on your
     recording shows only your own minute added.
252. Let your fighter die while piloted. Expected: the game's own death and respawn; once you stand in a fight again it plays on.
     Then a level change while piloted: `pilot: off (the level changed)`.
253. The menu's FETCH VS FETCH tab: Fight for me on, then close the menu: it starts. Plays you set to another recording in `Clones/`:
     that one plays you next time. `pilot_view=first`: it starts in your fighter's head. In a Steam lobby: the row reads "offline
     only" and F8 gives `pilot: cannot start (its key): offline only`.
254. Each life of the clone and of your piloted fighter gives a life line in `Fetch.log` (`clone:` and `pilot:`), and the life card
     at the bottom left for 8 s. `life_card=0`: no card.

### Hire your Fetch (hire_fetch, 0.6.0) — PENDING — HUMAN TESTING

Progression, offline, with a recording of your own in `Clones/`.

255. Go to the Fencer, Hire muscle. Expected: one of the mercenaries is named Fetch, and `hire: offered "Fetch" (was ..., id ...)`.
     Close and open the list again, and go to the next day: still only one Fetch, never two.
256. Hire Fetch. Expected: the game's price is paid. Quit the game and start it again: Fetch is still hired, no second one is
     offered, and the Fencer's list has no Fetch while yours is hired.
257. Assign it and start a fight. Expected: it comes in on your side, `hire: Fetch is in the fight (..., id ...); <name> plays it`,
     and it fights like your recording against the enemies, never you. `hire: foe now ...` as its foe changes.
258. Let it be knocked out or give up. Expected: no "You lost" screen and no slow motion, and `hire: Fetch gave up; the game's lose
     screen is kept off (it is not you)`. Your own loss still works as ever.
259. Let it die. Expected: the game removes it as any mercenary; a later visit to the Fencer offers a new Fetch.
260. `hire_fetch=0`: the Fencer's offers are the game's own, with no Fetch in them. The menu's HIRE tab shows each change.

### The menu remade, and the pause (menu_pause, 0.6.0) — PENDING — HUMAN TESTING

Offline, Free Mode, a clone in the fight.

261. Press `;`. Expected: the menu with its six tabs and a pointer; the game stops (the clone and you stand still) and
     `fetch: menu open (...); the game is paused while it is open`. Close it: the game goes on, and the clone carries on from where it
     was (no jump), with `fetch: menu closed; the game plays on`.
262. Clicks: each tab, a switch, a dropdown and an item in it, a button, the X. Keys: Tab and Shift+Tab, W/S, A/D, Enter, Esc. Every
     change shows at once and is in `Fetch.ini`.
263. With the menu open: kill yourself (or let the clone), leave the level, and open the game's pause menu, each in turn. Expected:
     the menu closes with `fetch: menu closes: ...`, and the game is not left paused and the pointer not left on screen.
264. In a Steam lobby (with HSMMod 0.8.0-pre44 or newer): the menu opens and the game does not pause. `menu_pause=0` offline: the
     game plays on while the menu is open.
265. Training sessions are gone: the menu has no Training session row, and an old `Fetch.ini` with `drill=` lines loads as ever.

### Your mouse after Fight for me, the pilot key, and the new clone-thinking panel (0.6.1) — PENDING — HUMAN TESTING

Offline, Free Mode, a clone of your own recording, `duel=1`.

266. Turn Fight for me on and off three times (F8, or the menu's row), with a death of your fighter while piloted in between.
     Expected: after each hand-back your mouse aims as fast as your game setting, never not at all, and `Fetch.log` says
     `pilot: your fighter's mouse sensitivity <yours> (the game's setting) and lock-on strength <yours> (the game's setting) are back`.
     The camera lock turns as it did before.
267. Put `notme_key=F8` (or `mind_key=F8`) in `Fetch.ini` with `pilot_key=F8`. Expected: `fetch: pilot_key=F8 is notme_key's key too;
     Fight for me has no key (the menu's row still starts it)`, and the menu's Fight for me row says the same under it. With
     different keys, F8 hands over again.
268. Press `=` in a fight. Expected: the panel at the top right, as the 0.6.0 UI mock's Thinking screen. It has a red THE CLONE
     THINKING title and `= hides`, then `Plays <name>, <time> in` with the move under it, then the purpose, the foe's distance and
     side, and why. Below come the half disc with the 2 m and 4 m rings, the white square, and the red foe dot moving as the foe
     moves, then up to eight moment rows (time, bar, cost) with the playing one red, and the footer. `fetch: mind: the overlay is on
     UI_HUD (top right, mind_style=new)`. While Fetch fights for you, it shows the brain in your body.
269. `mind_style=old`: the 0.5.x panel on the left, with the match map, as before.

### The rework, event looks and whole swings on by default (0.6.2) — PENDING — HUMAN TESTING

270. Delete `Fetch.ini` and start the game. Expected: the new `Fetch.ini` says `rework=1`, and as a clone loads `Fetch.log` says
     `clone: rework: lock, loose, weapon_gate, leave_out, foe_cut, hold_swing, split, event_looks, keep_weapon, clone_intent`.
     With `rework=0`, `event_looks=0` and `clone_intent=0` it says `clone: rework: keep_weapon`, and the clone fights as in 0.6.1's
     defaults.

### Hire your Fetches (0.6.3) — PENDING — HUMAN TESTING

271. Offline, Progression, a default `Fetch.ini` (no `hire_clone=`, any `name=`), one or more recordings in `Clones/`. Open the
     Fencer's Hire muscle. Expected: one mercenary in the list for each recording, under the recording's file name, your own
     first, and `Fetch.log` says `hire: offered "<name>" (was <name>, id <N>)` for each, then `hire: the hire list opened (N for
     hire, M hired): for hire: <names>`. Opened again, nothing more is renamed.
272. Hire one and start a fight with it assigned. Expected: it comes in on your side and fights with its recording, never you;
     the log says `hire: reading <name> to play the mercenary of that name`, `hire: <name> is in the fight (..., id <N>); its
     recording plays it` and `hire: <name>'s foe now ...`. When it gives up there is no lose screen. With two hired, each fights
     with its own recording.
273. With `Clones/` empty: the game's own offers, and the log says `hire: the hire list opened (...): no recording in Clones/
     yet (record a fight first)`. With `hire_fetch=0`: the game's own offers, and the log says `off`.
274. Start `HalfswordUE5.exe` directly with Steam closed (0.6.4). Expected: after about 15 s `Fetch.log` says `fetch: Steam did not
     start (...); Fetch works offline only` and, in the first level, `fetch: no Steam: your play is recorded as "<name>"`. In a Free
     Mode fight `;` opens the menu (`fetch: menu open`), F8 starts Fetch fighting for you, and a clone chosen in Clone to fight comes
     in. With Record my fighting on, the fight goes into `Clones/<name>.hsmclone`. Up to 0.6.3 every key did nothing here.

### The ONLINE tab: get and share recordings (0.7.1-beta1) — PENDING — HUMAN TESTING

The database is `https://fetch.dudiebug.net` (no `online_db_url` line needed). `Fetch.log` says `online: the database is
https://fetch.dudiebug.net:443` as the game starts.

275. Open the menu and press Tab to ONLINE. Expected: a toolbar (Sort, Share one of mine, What I shared, Sign in with Steam), the
     tiles of what is shared (or "Nothing shared yet") and the strip `Not signed in: browsing and getting need no sign-in`. Arrows
     move between the toolbar and the tiles; Esc closes the menu. With `online_db=0` there is no ONLINE tab and the log says
     `fetch: online_db=0: no ONLINE tab`.
276. Sign in with Steam. Expected: Steam's sign-in page opens in the browser (`online: sign-in: Steam's page opened in the browser;
     waiting`) and the menu says to come back. After signing in, the strip says `Signed in as <your Steam name>   0.0 of 5 GB
     used` and the log says `online: signed in`. Restart the game: still signed in.
277. Share one of mine: pick a recording, type a name (up to 32) and a description (up to 200), choose up to 3 tags, then Take
     photo. Expected: the menu goes away; Enter takes the photo (`online: photo: taken (... bytes)`), Esc keeps the last one. Then
     Share it. Expected: `online: sharing <file> as "<name>" (...)` then `online: shared <file> as <id>`, and the tile shows your
     photo, the weapon, minutes, K/D and hits a minute.
278. A recording over 100 MB (or `Clones/Dudiebug.hsmclone` if it is): Share it. Expected: "Share a shorter copy?" naming how many
     old plays are left out; yes gives `online: sharing <file> without its N oldest of M plays (...)`. The file in `Clones/` is not
     changed. An unpacked recording that packs to under 100 MB is shared whole without the question (`online: sharing <file>
     packed to fit, all M plays (...)`).
279. Share the same recording again under another name. Expected: "you already shared this as ...; update that one?" and Update
     it replaces the listing (no second tile).
280. Open someone else's tile (or have a second Steam account share one) and Get it. Expected: `online: got <id> as
     Clones\<name>.hsmclone`, the note `"<name>" is in your clones now`, and it is in Clone to fight. Fight it.
281. Like it (the count goes up; again takes it back) and Report... with a reason. Expected: "Thanks: the report went in".
282. Keep it updated on one of yours (its card or the Share form). Record more fighting into that recording, then restart the
     game. Expected within a minute of the first level: `online: keep it updated: <file> has grown (... -> ... bytes); sharing it
     again over <id>`.
283. What I shared: your listings and storage used. Remove one (press it twice). Expected: `online: removed <id>`; its tile goes.
284. A recording made with armour or weapons from a mod. Expected: its card says `Modded:` and the mod's name (as the folder the
     mod puts its items in, e.g. CustomArmour); a recording in the game's own kit says nothing.
285. Unplug the network and Get or Share. Expected: a plain note that the server cannot be reached; the game goes on.

### Hold G while Fetch fights for you (0.7.1-beta2) — PENDING — HUMAN TESTING

Offline, in a fight level, with Fight for me on (F8).

286. Let Fetch win a round, then hold G. Expected: the game's win screen, then the next-fight menu, as without Fetch. Before
     this, G did nothing while Fetch fought. `Fetch.log` at the start says `pilot: your fighter's N input functions are held
     while Fetch fights for you; 2 (Talk, hold G) stay yours`.
287. In a round nobody has won, hold G. Expected: the give-up screen fills while G is held (let go early and it goes away); held
     to the end, the round is lost and the next-fight menu comes up. Fetch's fighting is otherwise unchanged: your other keys
     still do nothing to your fighter.

### Rounds while Fetch fights for you (0.7.1-beta2) — PENDING — HUMAN TESTING

Offline, in a Progression fight (not free mode), with Fight for me on (F8). Set the menu's Rounds (FETCH VS FETCH) for each step.

288. Rounds `off` (the default). Expected: nothing changes; a won round waits for you to hold G.
289. Rounds `next round`, and let Fetch win a round. Expected: about 2 s after the win, the win screen, then the next-fight menu,
     then the next round starts by itself and Fetch fights on in it. `Fetch.log`: `pilot: rounds: declared the win for you`,
     `pilot: rounds: clicked UI_NextFIght's Next Fight`, then `pilot: on: reading ...` with `(the next round)`.
290. Rounds `next-fight menu`, and let Fetch win a round. Expected: the win screen, then the next-fight menu stays up for you.
     Pick Next Fight: Fetch fights for you in the next round too. Pick the tavern instead: your fighter is yours.
291. Rounds `next round`, and get Fetch knocked down (not killed) for 10 s. Expected: the give-up screen fills, then the lose
     screen and the menu. `Fetch.log`: `pilot: rounds: gave up for you (down 10 s)`.
292. Rounds `next round`, on the last round of a run. Expected: the menu offers the reward or the tavern and stays up;
     `pilot: rounds: the run is over`.
293. Rounds `next round` in free mode. Expected: say what happens. The game may not end a round with G there; `Fetch.log` then says
     `no screen came` and nothing else happens.

### Fetch's keys and the KEYS tab (0.7.1-beta2) — PENDING — HUMAN TESTING

Offline, in a fight level. Keep an older `Fetch.ini` (without `pilot_free_key`) for step 294.

294. Start the game with the older `Fetch.ini`. Expected: `Fetch.log` has `fetch: keys: the game's: ...` once a fight level is in,
     listing SloMo F and Talk G among others. Post the line.
295. F8, then X. Expected: free flight, X again goes back. F slows the game down as it does without Fetch, and does not touch the
     camera. V and C work as before.
296. Open the menu (`;`), go to KEYS, Enter on Free camera, press F. Expected: `Free camera: F is the game's SloMo key`, and Free
     camera stays X. Again, press Z. Expected: Free camera shows Z; `Fetch.log`: `fetch: keys: Free camera is on Z now`;
     `Fetch.ini` has `pilot_free_key=Z`. F8: Z flies the camera.
297. KEYS, Enter on Camera view, press C. Expected: `Camera view: C is Camera on foe or you's key already`, unchanged. Esc while it
     waits: unchanged. Backspace: none, and V does nothing while Fetch fights for you.
298. KEYS, Enter on Menu, Backspace. Expected: refused (the menu needs a key). Set Menu to `=` while the overlay is on `=`:
     refused. Set the overlay to none first, then Menu to `=`: the menu now opens on `=`.
299. Restart the game. Expected: every key set in 296-298 is kept.

### Online sign-in asks to confirm a code (0.7.1) — PENDING — HUMAN TESTING

Signed out (ONLINE tab, Sign out).

300. ONLINE, Sign in with Steam. Expected: the menu says `Sign in with Steam in your browser. Confirm there only if it shows
     ABCD` (four letters); `Fetch.log`: `online: sign-in: ... waiting (code ABCD)`. Sign in on Steam's page. Expected: a page
     `Sign in to Fetch as <your Steam name>?` with the same four letters and a Confirm button. Fetch is still waiting.
301. Press Confirm. Expected: `You are signed in`; in game, `Signed in as <name>` within a few seconds.
302. Sign out, Sign in again, and close the browser page without confirming. Expected: Fetch keeps waiting; Esc stops it.

### The clone's fixes (0.7.1) — PENDING — HUMAN TESTING

Offline, a clone of a recording with a few minutes of armed fighting (`clone=<name>`), defaults otherwise. Post `Fetch.log`.

303. Spawn the clone. Expected: `Fetch.log` has `moves: reach by weapon type: ...` with a distance for each weapon type the
     recording has 50 attacks or more with, e.g. `sword1h 1.48 m, mace2h 2.45 m`. With a one-handed sword the clone should no
     longer start swings from a step further off than the player ever did.
304. Hit the clone lightly while it swings (a jab, a shallow cut). Expected: it lets go of the swing and reacts more often than in
     0.7.1-beta2. When it goes down, the life line says `cut short: N hurt, N foe down or gone`; N hurt above 0.
305. Let the clone start a swing, then fall over or back off two steps quickly. Expected: it stops the swing instead of finishing
     it at empty air; the life line's `foe down or gone` counts it. `intent_breaks=0` in `Fetch.ini`: it finishes the swing as
     before.
306. Hold a guard so the clone's camera lock is on (`clone_lock=1`, the default), and circle round it. Expected: its camera keeps
     up with you about twice as fast as in 0.7.1-beta2 (the game's own rule); its swings come at you rather than past you.
307. Knock the clone's weapon out of its hand next to another weapon on the ground. Expected: it looks down at the weapon and
     picks it up more cleanly than before (its camera and grab follow where the weapon lies, not only its feet).
308. A Fetch hired at your side (or Fight for me) in a fight with two or more foes. Expected: it sticks with one foe and turns to
     another only when that one is clearly nearer for a second, or its foe goes down; `hire: <name>'s foe now ...` /
     `pilot: its foe is ...` lines no longer flip back and forth every half second. A foe knocked out or downed is not its pick
     while another stands.
309. `habits=1` in `Fetch.ini`. Expected: `signature habit: the foe close, on the ground, ...` lines read right (a foe on the
     ground is no longer called "its weapon coming fast"). In a fight, a habit shows mainly in its own kind of moment.
310. `feet_net=1`. Expected: `feet net: trained ...` as before (its "right" share is lower now: it no longer just repeats the keys
     held). Say whether the clone's footwork changes direction more like the player.


### The clone's mouse, guard and aim (0.7.1) — PENDING — HUMAN TESTING

Offline, a clone of a recording with plenty of guarding and fast swings (`clone=<name>`), defaults otherwise. Post `Fetch.log`.

311. Cap the game at 30 FPS (or play where it runs low) and fight the clone for two lives. Expected: its fast swings travel as far
     as at 60 FPS, not shorter. When each life ends, `Fetch.log` may have `axis_carry: N frames' mouse past the game's limit: ...
     carried to the next frames, ... let go`; the life line has `mouse samples past the game's limit: N`. `axis_carry=0`: the
     swings at 30 FPS come out shorter, and neither line appears.
312. Fight the clone while it guards and changes moves often. Expected: no sudden thrusts or guard flips that the player did not
     make; the life line has `guards dropped at a cut: N held over it, N let go late`. `blind_ab=keep_guard` for four lives:
     say which lives felt cleaner, then check against `blind_ab: life N had keep_guard ON/OFF`.
313. `tip_aim=1`, and hold a guard so the clone's camera lock is on. Expected: `Fetch.log` says `tip_aim 1.00: ... (on top of
     clone_lock's turn)`, and the half-minute `tip aim: N swings aimed` count goes up while it is locked on you too.
314. A recording made at two different mouse sensitivities (change the game's mouse sensitivity between two recording sessions).
     Expected: when the clone loads, `mouse_scale: its play was recorded at mouse sensitivities from X to Y times the one most of
     it has`. With one sensitivity the line does not appear, and the clone plays exactly as before.

### The clone's faster search (0.7.1) — PENDING — HUMAN TESTING

315. Fight a clone of a long recording (an hour or more) for a minute. Expected: the half-minute line `N looks in 30 s, X ms each
     on average` shows X about a third lower than 0.7.1-beta2 on the same recording (the overlay off both times). The clone
     plays the same: the packed search picks the same moments to the bit (tested).

### The clone's awareness and the opt-in parts, blind (0.7.1) — PENDING — HUMAN TESTING

Offline, a clone of a recording with a few minutes of armed fighting (`clone=<name>`). Post `Fetch.log`. For each `blind_ab=`
step, fight four lives without looking at the log, note which lives felt more like the player, then compare with the
`blind_ab: life N had <key> ON/OFF` lines.

316. Grab the clone (or catch its blade with yours) while it swings. Expected: it reacts at once instead of finishing the swing;
     the life line has `looked again on a grab, a stuck hand or a clash: N times` with N above 0. `combat_looks=0`: the line is
     gone and it finishes the swing.
317. `recall_lives=1`. Hurt the clone several times with the same counter. Expected: the life line has `recall_lives: N moves it
     was hurt playing are minded`; in its next life it walks into that counter less often. `blind_ab=recall_lives`.
318. `blind_ab=std_weights` (the lab's best of these: a closer match on what the player did next). Say which lives felt more
     like the player.
319. `split=1` (default) and `blind_ab=hands_vel`. Say whether its weapon moves better with its own steps on the ON lives.
320. `blind_ab=situ_weights`. Say whether it fights better in reach, over you when you are down, or when hurt, on the ON lives.
321. `blind_ab=arena_edge` in an arena with walls or drops. Expected: on the ON lives it backs into walls and off edges less;
     `Fetch.log` has `arena_edge` lines saying what is near.
322. `blind_ab=clone_path` on a level with walls between you (stand round a corner). Expected: on the ON lives it comes round
     the wall instead of walking into it.
323. `blind_ab=clone_purpose`, `blind_ab=feet_net` and `blind_ab=tip_aim`, four lives each. Say for each whether the ON lives
     felt more like the player.

### Seen v2 and the clone's own fight (0.7.1) — PENDING — HUMAN TESTING

324. Record a few minutes of armed fighting (`record=1`, the default). Expected: the recording loads in Fetch 0.7.1-beta2 too
     (copy it to a beta2 install's `Clones/`), plays there as before, and in 0.7.1 as before. Post both `Fetch.log`s.
325. `clone_seat=1` and fight the clone two lives. Expected: `Fetch.log` says `clone_seat: the clone's own fight goes to
     Clones/seat/<name>.seat.hsmclone`, the file is there and grows, the menu's recording list does not show it, and your own
     recording (`Clones/<you>.hsmclone`) holds only your play. Post the `.seat.hsmclone` and `Fetch.log`.
326. With `clone_seat=1`, end the fight (leave the level) and fight the clone again. Expected: the same `.seat.hsmclone` grows (play
     goes on its end), and no `clone_seat: ... failed` line.

### Take photo opens the game's photo mode, and a photo is needed to share (after 0.7.2) — PENDING — HUMAN TESTING

Up to 0.7.2, Take photo hid the menu and left the game paused, waiting for Enter, with nothing on screen saying so: it looked frozen,
and the game's own photo mode (C) does not open on a paused game. Now Take photo opens the game's photo mode itself.

327. Offline, ONLINE > Share one of mine: choose a recording, Keep it updated, then Take photo. Expected: the Fetch menu closes and
     the game's photo mode opens with its own UI, as C opens it (`online: photo: the game's photo mode asked for`). The game is
     not frozen: the camera moves as in photo mode.
328. Take a picture with the game's shutter, then close photo mode (C or Esc). Expected: `online: photo: taken from
     ...\HalfswordUE5\Screenshots\<date>_<w>x<h>.png (... bytes)`, `online: photo: photo mode closed; a photo is kept for the share`,
     and the Fetch menu opens again on the share form with "Photo taken" and Take photo showing `taken: again?`. The picture also
     stays in the game's gallery. Take two pictures before closing: the last one is used.
329. Take photo, then close photo mode without a picture. Expected: the menu comes back saying "No photo was taken"; Take photo
     still says `needed`.
330. Without a photo, press Share it. Expected: nothing is sent; the form says "Take a photo first". With one, Share it works as
     in step 277 and the tile shows the photo.
331. In a Steam lobby, Take photo. Expected: the menu stays and says "Take photo works offline" (`online: photo: not in a Steam
     lobby`); photo mode is not opened (HSMMod owns it there).

### The clone no longer crouches to the floor and falls (crouch_fix, after 0.7.2) — PENDING — HUMAN TESTING

Cause: in game builds 26641406 on, Crouch Hold toggles. A press let go within 0.2 s toggles crouch, and one held longer
rests the fighter on the floor (standing still) or dives it (moving). The clone played the recording's crouch keys cut where its
clips change, so it was left crouched or resting with nothing to stand it up, and the game dropped it at full health. In these
builds the clone now plays no recorded crouch key, and taps crouch once to stand when the game has it crouched or resting while it
is up. In build 24185754 (where Crouch Hold is held) long holds while the player stood are still left out when the recording loads.

333. Fight a clone (any recording, old or new). Expected: the clone does not sink to the floor and fall at full health. If the game
     ever has it crouched, `Fetch.log` says `clone: crouch_fix: the game has it crouched while it is up: crouch tapped to stand`
     and then `clone: crouch_fix: it stands`. Any `clone: fell` line shows `Is Crouched 0` and `Rest 0`, with health below 100 or
     a hit before it.
334. Record a few fights and crouch now and then. Expected: you crouch and stand as before; recording is unchanged.
335. `crouch_fix=0` in `Fetch.ini`. Expected: no `crouch_fix` lines; the recording's crouch keys play as recorded (the clone may
     crouch and fall as before).


### The clone fights at its player's strength (combat strength wave 1, after 0.7.3) — PENDING — HUMAN TESTING

Five changes, each with its own `Fetch.ini` key: `aim_overflow` (a fast swing's mouse past the game's per-frame limit reaches
the aim target), `stay` 0.5 and `swing_feet` (swings are played out and the feet hold during them), `balance_guard` (no reversed
steps while its legs are out from under it), the camera lock following Combat Stance, and `combat_looks` for every clone. Use a
recording made at a high frame rate with a two-handed weapon if you have one, and the game at 60 frames a second. Send
`Fetch.log` after each step.

336. Fight a clone 10 rounds, defaults otherwise. Expected: each life line has `moves begun (N s each)` with N about 0.5 to 0.8
     (0.2 to 0.3 before), `swing_feet: N s of held swings played their own steps` with N above 0,
     and `camera lock: on N%` above 90 for a recording made with the camera lock on. If it is lower, the same line says why.
337. Same fights. Expected: `looked again on a grab, a stuck hand or a clash: N times` with N above 0 in lives with clashes (0 in
     every life before). Note whether the clone still plays its swings out with these looks (moves begun stays above 0.4 s).
338. Same fights. Expected: lines `aim_overflow: N frames' mouse past the game's limit went into its aim target`, and the
     `axis_carry: ... let go` line, if any, shows far less let go than before (368 in 45 s before). The clone's fast swings
     reach as far as the player's.
339. Same fights. Expected: no `clone: fell` line with health above 80 and no hit before it. `balance_guard: its root was far off
     or low N times` lines show it acting, guarding under 20% of the life. A `clone: fell` line says whether it had just acted
     (`balance_guard held a step back N s before`); note falls where it had. The 20% is a guess from unit tests, not a hard
     limit: report the share either way.
340. Fight for me (pilot) 10 rounds against the game's fighters. Expected: as 336 to 339 for its life lines, including `looked
     again ... N times` above 0 (always 0 before). Hire a Fetch (hire list) and fight beside it: no crash, its life lines say the same.
341. `aim_overflow=0`, `swing_feet=0`, `balance_guard=0` in turn, a few rounds each. Expected: that change's line is gone and the
     clone plays as before it; nothing else changes. (`swing_feet=0` keeps the feet's half-weight look from `split`.)
342. With a recording of a player who kicks or grabs a lot (or yours, if you do), fight it 5 rounds. Expected: the life lines'
     `attacks:` part ends `N s of kicks, grabs or thrusts in reach (no wait)` with N above 0, `forced by the clock` stays low,
     and the clone still kicks and grabs as the player did instead of swinging every time.

### The clone gets up and closes in as its player did (combat strength wave 2, after 0.7.3) — PENDING — HUMAN TESTING

Defaults (`grip_weights`, `clone_rise`, `clone_close` on with the rework; `record_clones=0`). Send `Fetch.log` after each step.

343. Fight a clone 10 rounds. Expected: the load lines say `out of reach N ms at the 90th percentile before closing in` and
     `N rows of getting up`; the life lines end `getting up favoured in N looks, closing in urged in M`. When it is knocked down it
     gets up about as fast as the player does, not thrashing on the floor; when you back off it closes in after about the
     player's own wait (sooner for a rusher's recording, later for a patient one's).
344. With a fresh `Fetch.ini` (or `record_clones=0` set: an INI written before keeps its `record_clones=1`), fight your own clone a
     round. Expected: `fetch: record_clones=0: nothing is recorded while a clone is in the fight`, and the recording's size does not
     change. With `record_clones=1` it is recorded again, as before.
345. A recording where the player fights in the alt grip or mordhau (or yours, if you do): the clone uses that grip at the same
     kinds of moments, and its swings in it look like the player's. `grip_weights=0` gives it as before.
346. `clone_rise=0`, then `clone_close=0`, a few rounds each. Expected: that part's count stays 0 and the clone plays as before it.
347. To decide whether these become defaults (the lab cannot: each moves the held-out match by .005 or less, docs/CLONE.md):
     `blind_ab=phases`, `blind_ab=habits` and `blind_ab=sequence`, four lives each. Say for each whether the ON lives felt more
     like the player, fought better, or neither. (`sharpness`, `recall_lives`, `hands_vel` and `tip_aim` became defaults in
     wave 4: step 354.)

### The clone reads your wind-up, and smoother arms at cuts (combat strength wave 3, after 0.7.3) — PENDING — HUMAN TESTING

Needs a recording made with Fetch 0.7.1 or later (its foe arms are kept from then). Send `Fetch.log` after each step.

348. `foe_windup=1`, fight the clone 5 rounds. Expected: the load line `foe_windup 1.00: N of M rows know the foe's arms` with N
     most of M; the life lines `foe_windup: looks with the foe neutral N, raised N, drawn back N, thrust out N, not read 0`, with
     raised and drawn back above 0 when you wind up big swings. Note whether it raises its guard, steps off or counters when you
     wind up, as the player did, more than without. An older recording logs that it has no foe arms and plays as before.
349. `blind_ab=foe_windup`, eight lives. Say whether the ON lives answered your wind-ups better, felt more like the player, or neither.
350. `blind_ab=std_weights`, eight lives (the lab's best one-step gain, off by default since 0.7.1). Say whether the ON lives' arms
     jump less at cuts between clips and feel more like the player, or neither.

### Anticipation, reach weights and the new defaults (combat strength wave 4, after 0.7.3) — PENDING — HUMAN TESTING

New defaults with the rework: `reach_weights` (where you stand, your head and your tip count more in what the clone matches on,
its own guard and sprint less), `tip_aim=0.6`, `sharpness=0.25`, `hands_vel=0.5`, `recall_lives=1` and `clone_intercept` (it
counts you in reach by where you will be a swing's start from now). Off unless set: `anticipation` (it matches your last 0.4 s:
closing in, a swing just made, your tip's way). A recording from before pre12 now caps its mouse at your sensitivity, not the one
read off its turns. Send `Fetch.log` after each step.

351. The handoff's acceptance run: 10 rounds of Fight for me (pilot) against the game's fighters, then 10 rounds against a clone,
     defaults otherwise. Expected, over the 20 life lines: no `axis_carry: ... let go` above a few (368 in 45 s before);
     `moves begun (N s each)` with N 0.5 to 0.8 (0.2 to 0.3 before); `camera lock: on N%` above 90 for a recording made with the
     lock on; `looked again on a grab, a stuck hand or a clash: N times` above 0 in lives with clashes (0 in all 12 before); and
     no `clone: fell` line with health above 80 and no hit before it. Report each of the five as met or not, with its numbers.
352. The load line `rework: ...` lists `sharpness 0.25, tip_aim 0.60`, `clone_intercept`, `recall_lives`, `reach_weights` and
     `hands_vel 0.50`. Each set to 0 in `Fetch.ini` (or `rework=0`) drops it from the line.
353. `blind_ab=reach_weights`, eight lives. On the lab's held-out match the ON side copies the player's next input a little less
     (docs/CLONE.md); this decides it for the fight. Say whether the ON lives closed in and stayed in reach more, fought better,
     felt less like the player, or neither. A sprint-heavy or guard-heavy recording shows it most.
354. `blind_ab=sharpness`, `blind_ab=tip_aim`, `blind_ab=hands_vel`, `blind_ab=recall_lives`, four lives each (the ON side is the
     new default: 0.25, 0.6, 0.5, on). Say for each whether the ON lives felt more like the player, fought better, or neither.
     `tip_aim` must never aim nearer your head than the player aimed at theirs: note any swing that looks aimbot-like.
355. `anticipation=1`, 5 rounds. Expected: the load line `anticipation 1.00: N of M rows have the foe's last 0.4 s` with N most of
     M (any recording); life lines `anticipation: looks with the foe's last 0.4 s read N (its weapon had just swung at M), not
     read K`, K small. Note whether it steps in after your whiffs and guards against your wind-ups more than without.
356. `blind_ab=anticipation`, eight lives. Say whether the ON lives read your swings better, felt more like the player, or
     neither, and whether its clips look choppier (the life lines' `moves begun` against the OFF lives').
357. Same fights as 351. Expected: the life lines' `clone_intercept: in reach early (a foe rushing in) in N looks, not yet (one
     backing off) in M`; when you rush it, it starts its swing as you arrive rather than after. `clone_intercept=0`: the part is
     gone and it plays as before.
358. A recording from before pre12 whose load line says `... read off its turns` (a guessed sensitivity): fight it 3 rounds.
     Expected: its fast flicks play whole; the life lines' `mouse samples past the game's limit: N` is lower than on 0.7.3.

### The lab gauntlet and lab_compare (after 0.7.4-beta1) — PENDING — HUMAN TESTING

For testers: unattended rounds of Fight for me with their figures in `Fetch.gauntlet.csv`, started by an arrow-key code, and
`tools/lab_compare.py` to hold the Fetch's own fight (`Clones/seat/`) against its player's recording (docs/CLONE.md, "The lab
gauntlet"). Use a mode where a loss leads to the next fight; `clone=0` for rounds against the game's own fighters. Send
`Fetch.log`, `Fetch.gauntlet.csv` and the files in `Clones/seat/` after each step.

359. Offline in a fight, menu shut: Up Up Down Down Left Right Left Right. Expected: Fight for me starts, the line
     `LAB GAUNTLET: 1/40 - F8 stops` shows at the top, and the log says `lab_gauntlet: on (run ...)`.
360. The same keys with a pause of 3 s or more between two of them: nothing starts. With the menu open the arrows move in the
     menu and the gauntlet never starts.
361. `lab_gauntlet=3`: let it run. Expected: three rounds, the line counting 1/3, 2/3, 3/3, a `lab_gauntlet: round N of 3` line
     after each, then `lab_gauntlet: off (all its rounds are done)` and your fighter back. `Fetch.gauntlet.csv` has a header and
     three rows of one run, `won` 1 for the rounds it won.
362. Start it again and press F8 mid-round. Expected: it stops at once (`off (pilot_key)`), that round has no row, your fighter
     is yours. Start it again and enter the code again: the same, `off (the code again)`.
363. Open the game's pause menu, or Fetch's, for 30 s in a round that has ended: the gauntlet goes on when it closes (no
     `no next level came in 20 s`).
364. Progression: lose a round. Expected: `off (the game ended the run ...)` with the rows so far kept.
365. `blind_ab=anticipation` (or any rework key), `lab_gauntlet=8`. Expected: the CSV's `side` column is `off` and `on` about
     four times each; `Clones/seat/` gets `<name>-pilot-anticipation-off.seat.hsmclone` and `-on`; a side that never played writes
     no file. Stop one run with F8 in round 1 (one side only played): only that side's file, and `tools/hsmclone.py info` reads it
     whole. Stop another with F8 after both sides played: both files are whole (nothing lost from the side not playing then).
366. `python tools/lab_compare.py Clones/<name>.hsmclone Clones/seat/<name>-pilot-<key>-off.seat.hsmclone Clones/seat/<name>-pilot-<key>-on.seat.hsmclone`
     prints a table with kicks, grabs, clashes and self-falls filled in for the seat files (not n/a), and a style distance for each
     side. `python tools/lab_compare.py --csv Fetch.gauntlet.csv` prints the newest run by side.
367. The acceptance figures of step 351 read off a 10-round gauntlet's CSV: `axis_dropped` 0 or near it, `avg_move_ms` 500 to 800,
     `cam_lock_pct` above 90 for a recording made with the lock on, `jolts` above 0 in rounds with clashes, `self_falls` 0.
     Report each as met or not, with its numbers.
368. With `clone_seat=1` and a clone in while Fight for me also plays the same recording: the clone's file and the pilot's
     (`<name>-pilot.seat.hsmclone`) are both written, `tools/hsmclone.py info` reads each with its events, and neither has the
     other's play in it.

### Input-splice guards: accidental thrusts, two-handed let-go and hand swaps (`splice_guards=`, 0.7.4-beta3) — PENDING — HUMAN TESTING

Fight your own clone 5 rounds with a poleaxe (or any two-handed weapon) for each step, and send `Fetch.log` after each.

369. A recording that rarely thrusts. Expected: no sudden double-press thrusts where the clone changes moves; the life line's
     `cut-thrusts blocked` is above 0 when a cut fell inside the game's 0.5 s double-press window. A recording with real double
     presses within one move still thrusts.
370. Expected: the clone keeps both hands on the shaft instead of letting go with its off hand just after a cut; the life line's
     `offhand drops blocked` counts it. A player who switches to one hand on purpose (or half-swords with Classic Half Swording)
     still does so in the clone, at most 0.5 s after a cut later than they did.
371. Expected: no random hand swaps mid-fight; the life line's `swap_hands: N played, M kept back` shows presses kept back.
372. `splice_guards=0`: the load line's `rework:` list has no `splice_guards`, those three counts stay 0, and the clone plays as
     on 0.7.4-beta2.

### 7.0 intentional crouches and dives (`crouch_fix`, 0.7.4-beta3) — PENDING — HUMAN TESTING

On build 26641406 or later (Half Sword 7.0); send `Fetch.log` after each step.

373. A clone whose recording (made before 7.0) has long Crouch Hold presses while standing. Expected: it never collapses into
     Rest or dives by accident, as on 0.7.4-beta2 (`crouch_fix: N Crouch Hold presses ... are not played` at load).
374. A recording that crouches to duck swings. Expected: the clone crouches when the recorded moment is crouched (one tap), stays
     crouched while it is, and stands when the recording stands; never stuck crouched across a cut.
375. A recording with a dive (Crouch Hold, then down at once). Expected: the clone dives there instead of the press being dropped.

### Next Fight button in Free Mode (`bugfix/next-fight-button`) — PENDING — HUMAN TESTING

376. In Free Mode, start Fight for me with `pilot_rounds=next` or the Lab Gauntlet (`↑ ↑ ↓ ↓ ← → ← →`) and let a round end. Expected: `UI_NextFIght`'s Next Fight button (`Button_0`) starts the next Free Mode fight instead of returning to the Tavern (`Fetch.log`: `pilot: rounds: clicked UI_NextFIght's Next Fight: on to the next round`).

### Same-level Free Mode next round (`bugfix/gauntlet-same-level-round`) — PENDING — HUMAN TESTING

377. In Free Mode (same arena, random map off), start the Lab Gauntlet (`↑ ↑ ↓ ↓ ← → ← →`) and let at least 3 rounds finish. Expected: after `Next Fight` respawns the fighters in the same level (`Clean Up and Spawn Actors()`), each round writes its own 1-life row to `Fetch.gauntlet.csv` (with `off`/`on`, not `both`), the 20 s watchdog does not stop the gauntlet after round 1, and `pilot_rounds=next` outside the gauntlet also continues into rounds 2+.

### Full combat awareness (`combat_aware`, `Seen` v3) — PENDING — HUMAN TESTING

378. Fight against your own clone using an existing `.hsmclone` (no re-recording needed). Expected: the load line's `rework:` list includes `combat_aware`; weapon placement (`Aim Vector` from `Seen` v2) and foe facing/reach/offhand/health/stamina are matched immediately; `blind_ab=combat_aware` can compare on vs off across lives.
379. Record a few rounds switching hands (`2H Switched Hands`), reverse grip (`R Hand Reverse Grip`), alt-grip/half-swording, and/or shield/dual-wield, then fight the updated clone. Expected: the clone matches your hand/grip/stance/offhand-tip state instead of picking clips from the opposite hand or grip.
380. `combat_aware=0`: the load line's `rework:` list omits `combat_aware`, and the clone matches as before.

### Crazy / flying movement preserved (`bugfix/preserve-crazy-movement`, 0.7.4-beta6) — PENDING — HUMAN TESTING

381. Fight a clone recorded with high-momentum `Run + Jump` and directional whips (e.g. `PinklepuffJumper`). Expected: `balance_guard` only guards artificial reversals right after clip cuts (never mid-clip launches or `Run + Jump`), so the clone flies and jump-kicks as recorded.
382. On Half Sword 7.0, `RowCrouched` requires `Seen` v3 `kStanceCrouched` or an actual recorded crouch press in the stretch, so jumps/leans where pelvis height dips below 0.65 no longer inject fake crouch taps.

### Learned downed-foe aiming & positioning (`feat/learned-downed-aim`) — PENDING — HUMAN TESTING

383. Knock down an opponent or let your clone knock you down. Expected: the load line logs `downed aim: bias X (0 pelvis, 1 head), strike <= Y m, pitch Z deg` learned from the recording; the clone walks into your recorded strike distance first instead of swinging from 1.6–2.5 m, faces your learned downed target instead of stalling in `facing=1` toward the pelvis, and eases camera pitch down toward your recorded finishing pitch.
384. Circle, sprint, or jump behind the clone mid-swing or right after it turns. Expected: `intent_breaks` drops held swings if the opponent flanks past `100°`, and `facing_` ignores the 1 s `kFaceRestMs` cooldown when the opponent is behind (`> 95°` within `6 m`), so the clone re-acquires immediately instead of staring at empty air.

### Wear the recording's kit (`feat/pilot-kit`, `pilot_kit=1`) — PENDING — HUMAN TESTING

385. Free Mode, a fight, `pilot_clone=` a recording made in other gear (e.g. `PinklepuffJumper`): press Fight for me (F8). Expected: your fighter changes into the recording's armour and weapons at once (both hands and the sheaths swap), your height and build stay. `Fetch.log`: `pilot: kit: you wear <name>'s kit (N armour piece(s), ...)` and, a second later, `pilot: kit: check: <name>: N armour piece(s) worn (the passport lists N), right hand holds, ...`. Press F8 again: your own armour and weapons are back, with `pilot: kit: your own kit is back` and a `check: your own kit` line.
386. Lab gauntlet with 3 or more rounds: every round's new fighter comes in dressed in the clone's kit (one `you wear` line per round). Stop the gauntlet (or let it finish): your own kit is back on the fighter you have.
387. After 385 and 386, go back to the tavern, quit the game and start it again: your Free Mode character's armour and weapons are your own (GameProgress.sav was never written with the kit).
388. A Progression fight and an Abyss run, each with Fight for me: no swap at all. `Fetch.log`: `pilot: kit: not here: Progression keeps your own kit` (`the Abyss` in the Abyss), once per run. After the Progression fight your career fighter's gear is your own.
389. `pilot_kit=0` in `Fetch.ini` (or the menu's Vs tab, **Wear its kit** off): Fight for me leaves your gear as it is, with no `kit:` lines.
390. Turn **Wear its kit** off in the menu while Fetch fights in the kit: your own kit is back at once (`your own kit is back`). Turn it on again: the kit goes on again.
391. A recording with no kit (made before kits were recorded) or a refused one: no swap, and Fetch fights in your gear.
392. A recording made with a gear mod installed, played where that mod is not installed: each piece from the mod is a stock piece of the same slot and tier (a weapon: a stock one of its type), never bare or empty-handed, and no crash. `Fetch.log` names each one: `kit: <name>'s armour N: /Game/Mods/... is not installed here (a mod?): a stock piece for slot S, tier T, in its place`. In a gauntlet the same stand-ins come back every round. Fight that clone itself (not Fight for me): it spawns with the same kind of stand-ins and log lines.

### feet_net on, anticipation 0.5, rhythm 0.35 (`feat/defaults-feet-net-rhythm`, after 0.7.4-beta8) — PENDING — HUMAN TESTING

Fight your own clone with no `feet_net=`, `anticipation=` or `rhythm=` line in `Fetch.ini`, and send `Fetch.log` after each step.

393. Load a long recording. Expected: the load line's `rework:` list has `feet_net 1.00`, `anticipation 0.50` and `rhythm 0.35`;
     `feet net: trained in N ms on M moments` follows (or `not trained` under 2,000 moments). Note N: the net now trains for
     every clone that loads, again when `reload=1` reads a grown recording, and for each hired Fetch. No hitch in the game while
     it trains, and the clone comes in as soon as before.
394. Five rounds against it. Expected: it closes in and swings about as often as its player did, not hanging back as on
     0.7.4-beta8; the life line still has its `anticipation:` and `rhythm (5 s):` counts.
395. `feet_net=0`, `anticipation=1` and `rhythm=1` in `Fetch.ini`: the `rework:` list says `anticipation 1.00, rhythm 1.00` and has
     no `feet_net`, and the clone plays as on 0.7.4-beta8.
396. Lab gauntlet, 30 to 40 rounds each of `blind_ab=feet_net` (on against off), `blind_ab=rhythm` (0.35 against off) and
     `blind_ab=anticipation` (0.5 against off); `tools/lab_compare.py --csv Fetch.gauntlet.csv` for each. Neither ON side should
     fall more by itself or win less than its OFF side. `blind_ab=` cannot set 0.35 against 1: for that, run the gauntlet once
     with `rhythm=1 anticipation=1` set and once without, and hold the two CSVs against each other.

### The player's style in figures: a log line (`feat/style-figures`, after 0.7.4-beta8) — PENDING — HUMAN TESTING

397. Load any replay clone (yours, a hired Fetch, Fight for me) and send `Fetch.log`. Expected: one `style:` line per load, after
     the `moves:` and `feet net:` lines, ending `(worked out in N ms; the clone does not play by these)`. N stays small next to
     the rest of the load on a long recording (tens of ms). The clone fights exactly as without the line: nothing reads it.
398. After a lab gauntlet with `clone_seat=1`: `python tools/lab_compare.py Clones/<name>.hsmclone Clones/seat/<name>-pilot.seat.hsmclone`
     (or the two `-off`/`-on` seat files of a `blind_ab` run). Expected: the table has `key changes/s`, `key hold p50 ms`,
     `attack p50 ms`, `attacks/min in reach`, `moving in attacks %`, `in reach %`, `low stamina %` and `counter lift`, and under
     it `over the clone's own figures` for each seat file beside `human: its own first half against its second`. Send the output
     (it holds no play, only figures).

### Half Sword 0.6.1.5 (build 24185754) (`feat/backport-0.6.1.5`, after 0.7.4-beta8) — PENDING — HUMAN TESTING

On Steam's default branch (game 0.6.1.5, build 24185754), the new `dsound.dll`, `record=1`. Send `Fetch.log` after each step,
and name the game version you played. Steps 405 and 406 are on the 0.7 open beta.

399. Start the game. Expected in `Fetch.log`: `engine: steam-24185754 (UE 5.4.4 CL-2705), ...`, no `unsupported build key` line, and
     `adapter: bound N input events` when a fight starts. The Fetch menu (`;`) opens as on 0.7.
400. Free Mode: fight for two minutes, guarding with each hand and with both now and then. Expected: the recording grows, the
     tally counts hits, and blades caught on guard come as Parried events (this build still catches a blade).
401. Fight your clone of that recording. Expected: it moves, guards with the hand its player guarded with, and swings; its arms
     aim with its mouse. The `=` panel shows its stance changing when it guards.
402. Hire a Fetch from the Fencer (`hire_fetch=1`) and fight beside it until it is beaten or the fight ends. Expected: it comes in
     dressed in its recording's armour, fights, and you never get a give-up lose screen (this build has no give-up timer).
403. Fight for me (F8) in Free Mode with `pilot_kit=1`. Expected: your fighter wears the recording's kit, fights, and gets your kit
     back after, as on 0.7 (`kit:` lines in the log).
404. Beat the clone in a duel with `hold_win=1`. Expected: the level counts as won quietly (`fetch: the clone is beaten: the level
     counts as won, quietly ...`), as on 0.7.
405. Switch Steam to the 0.7 open beta, start the game. Expected: `engine: steam-26568321 to 26820056 ...`, and steps 400 to 404
     behave as they did with 0.7.4-beta8 there (Clashes, no Parried, on that build).
406. Load a recording made on 0.6.1.5 in step 400 on the 0.7 beta, and one made on 0.7 on 0.6.1.5. Expected: each loads and its
     clone fights; neither refuses the file.

# Fetch 8.0.0 checks

Use disposable recordings on Half Sword 0.6.1.5 and the 0.7 beta.

407. Start the game and check Fetch.log for Fetch loaded (8.0.0). Record a fight, close the game and add another fight after restarting. Verify that both fights load.
408. Repeat with clone_seat=1 and compression enabled. Check that the seat recording grows and replays. Try a copy with an incomplete last block. Expect a .partial- copy before recovery. A bad checksum must stop recording and leave the file untouched.
409. Mark a move as unwanted and rename the recording. Restart and confirm the exclusion still applies. Repeat with a conflicting .notme file. The conflicting files must stay unchanged. With the destination locked against replacement, confirm that the previous list survives a failed save.
410. Compare a variable-rate recording using hsmfigures --halves. The two play durations should agree within one row. Check that the clone still fights with rhythm=0 and with rhythm enabled.
