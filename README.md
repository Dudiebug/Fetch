# Fetch

Fetch is a mod for Half Sword that records how you fight and lets you, or anyone you send the file to, fight that style offline as
a clone. It is a mod of its own (`dsound.dll`) and needs no other mod.


**The main, most tested way to use it is without training:** record, then fight the recording. Training a model is optional (see
[below](#optional-train-a-model)).

## 1. Install

1. Download `dsound.dll` from the latest [release](https://github.com/Dudiebug/Fetch/releases).
2. Put it in the game's `HalfswordUE5/Binaries/Win64` folder, next to `HalfswordUE5-Win64-Shipping.exe`.
   - Steam: right-click Half Sword, **Manage → Browse local files**, then open `HalfswordUE5/Binaries/Win64`.
   - On Linux (Proton), also set the game's launch options to `WINEDLLOVERRIDES="dsound=n,b" %command%`.
3. Start the game from Steam, with Steam running.

The first start writes `Fetch.ini` and `Fetch.log` in that same folder, and a `Clones` folder appears there when you record. Fetch
does nothing until you turn something on.

## 2. Record yourself

1. Start an offline fight (Free Mode, or any fight level).
2. Press `;` (the key right of L on a US keyboard). The Fetch menu opens.
3. On the **RECORD** tab, turn **Record my fighting** on. Press `;` to close the menu.
4. Fight. Only play near a living foe is kept, so walking around menus or an empty arena adds nothing.

Your fighting goes into `Clones/<your Steam name>.hsmclone`, about 20 MB an hour, and every later session adds to the same file. The
more you fight, and the more weapons and foes you fight with, the better the clone.

**Coming from 0.1.0-pre16 or older?** We recommend re-creating your clones with this version: recordings now keep much more of the
fight. Keep a copy of your old `Clones` folder: a recording made by this version does not play in pre16.

Recording pauses while you fight a clone, and in a Steam lobby.

## 3. Fight a clone

1. Make sure the `.hsmclone` you want is in the `Clones` folder: your own, or one someone sent you.
2. In an offline fight, open the menu with `;`, and on the **FIGHT** tab set **Clone to fight** to that name.
3. Close the menu. About 3 s later the clone appears 5 m ahead of you, facing you, and Free Mode's own fighters leave. When you
   beat it, another comes.

The clone plays back real moments of the recorded player's input, picked to fit what is happening in your fight. It wears the kit the
player last recorded in.

## Let your Fetch fight for you

Offline, in a fight with a clone, press F8 (or **Fight for me** on the menu's **FETCH VS FETCH** tab). A recording takes over your
own fighter against the clone while you watch: V switches first person and orbit, C turns the orbit on the clone, F flies the
camera freely, and the mouse wheel zooms. F8 again gives your fighter back.

## Hire your Fetch

In Progression, the Fencer's **Hire muscle** lists one mercenary named Fetch. Hire it like any other: it fights on your side,
played by your recording.

## 4. Share

In the menu's **ONLINE** tab, browse recordings other players shared and **Get** one straight into your `Clones` folder, or
**Share one of mine** (sign in with Steam in your browser; 5 GB per player). Fetch uploads only what you choose to share, and
`online_db=0` in `Fetch.ini` keeps it offline.

You can also send the `.hsmclone` file from your `Clones` folder by hand. The other player puts it in their own `Clones` folder and
picks it as in step 3.

## The menu (`;`)

Click with the mouse, or use the keys: Tab and Shift+Tab change tab, W/S choose a row, A/D change it, Enter runs it, and `;` or
Esc closes the menu. Offline, the game pauses while it is open. Every change is saved to `Fetch.ini`.

| Tab | What is on it |
|---|---|
| FIGHT | The clone to fight, its brain and weapon, one on one, bring the clone back. |
| FETCH VS FETCH | Fight for me, which recording plays you, and the view. |
| HIRE | Offer Fetch at the Fencer, and which recording it fights with. |
| RECORD | Record my fighting, which recording grows, rename. |
| RECORDINGS | Merge recordings, pack old recordings. |
| SHOW | Show the clone thinking (`=`), life results, pause the game while the menu is open. |

All the settings are also in `Fetch.ini`, explained in [docs/CLONE.md](docs/CLONE.md).

## Optional: train a model

A recording grows with play. A trained model is a fixed 6 MB however long you played, which is handier to share, and it plays the
same real clips but picks them with a small neural network. This way has been tested less in game.

Put `clonetrain.exe` and `train.bat` from the release next to `dsound.dll`, double-click `train.bat`, pick your recording, and
press Enter at each question. In under 5 minutes it writes `Clones/<name>.hsmmodel`. It needs no GPU and no network. The clone plays
the recording when there is one; set **Clone brain** to `model` to use the model.

## If something is wrong

- **No clone appears:** check it is an offline fight (not a Steam lobby), and that **Clone to fight** shows a name.
- **HSMMod won't let you play:** that is Fetch's `dsound.dll`. Take it out of the game folder while you play HSMMod.
- **The menu does not open:** it needs an offline fight with your fighter alive and the game's HUD showing.
- Anything else: look in `Fetch.log`, and send it with your report.

To remove Fetch, delete `dsound.dll` (and `Fetch.ini`, `Fetch.log` and `Clones` if you want).

## More

- [docs/CLONE.md](docs/CLONE.md): how it works, every setting, and what has been measured.
- [docs/HUMAN_TESTING.md](docs/HUMAN_TESTING.md): the in-game checks.

## Build

Cross-compiled with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw):

```
LLVM_MINGW=/path/to/llvm-mingw ./build.sh
```

This writes `build/dsound.dll` and `build/clonetrain.exe`.

| Path | What |
|---|---|
| `src/` | The mod: hooks, the game adapter, recording, the clone, Fight for me, hiring, the menu. |
| `shared/` | Game-independent logic, header-only C++20. `shared/clone/` is Fetch's own; the rest is shared with HSMMod. |
| `tools/` | `clonetrain.cpp` (the trainer and merger), `train.bat`, `merge.bat`, `hsmclone.py` for reading recordings, and `hsmpack.py` for packed ones. |
| `docs/` | `CLONE.md` (how it works), `HUMAN_TESTING.md` (in-game checks), `measurements/`. |
| `third_party/minhook/` | MinHook, for the hooks. |

## Licence

MIT, see [LICENSE](LICENSE). Third-party code and credits: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
