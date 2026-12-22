# NPC Height and Weight Fix

![NPC Height and Weight Fix](docs/banner.png)

**What goes wrong:** some mods give NPCs another height or weight each time the game starts
([SkyPatcher](https://www.nexusmods.com/skyrimspecialedition/mods/106659) does, and SynthEBD through it). When you then
load a save a second time without closing the game, Skyrim puts some of those NPCs back to the size in their plugin.

**How to see it:** an NPC is one size after you start the game and load, and another size after the next load. After a
restart they are right again.

**What this fix does:** it remembers the sizes from game start and puts back the ones a load reset. It leaves all other
changes alone.

It is a small SKSE plugin for Skyrim Special Edition (Anniversary Edition 1.6.x / 1.7.x, and SE 1.5.97) and Skyrim VR
1.4.15, one DLL for all of them. It works with SkyPatcher, with SynthEBD, and with any other mod that changes the NPC
records at game start.

The same fix is also part of [Dopem's Fixes - All in One](https://github.com/Dopem00/Dopems-Fixes) from version 1.1.0
on. You need only one of the two. If you have both, the All in One leaves this job to the single plugin.

**Tested:** the plugin passes the tests in `tests/`, which need no game. The mod page lists what has been tested in the
game with this version. An earlier private version was run on AE 1.7.104 (see "Runtime coverage").

## The bug in plain words

SkyPatcher writes heights and weights once, when the game starts. The first save you load is fine. When you load another
save in the same session (after a death, a quickload, a load from the menu), Skyrim first cleans up the game that was
running. NPCs that were changed during play are built again from their plugin files. Their height and weight are then
the plugin's again, and SkyPatcher does not write them a second time.

So an innkeeper who was small when you started playing is tall after a quickload, and small again after you restart the
game.

## Do I have this?

- You use SkyPatcher lines with `height=` or `weight=`, your own or from SynthEBD or another mod, or another mod that
  changes NPC sizes at game start.
- An NPC has one size after you start the game and load, and another size after the next load.

To check one NPC: click on it in the console, type `getscale`, reload the same save, click on it again and type
`getscale` again. Two different numbers with no other mod changing sizes is this bug.

Usually it is only a few NPCs per load: the ones the game you just left had changed. In our tests it was 1 to 12
heights.

## The cause

SkyPatcher 8.0.1 (3 November 2026, the newest version when this was written):

- `npc.cpp` writes `TESNPC::height` and `TESNPC::weight` for `height=` and `weight=` lines at SKSE's `kDataLoaded`
  message.
- At `kPostLoadGame` it applies class, combat style, skin, race, flags, template flags, levels and visual styles again,
  but not those two values. One exception: with visual styles, height and weight copied from the style NPC are written
  again. This fix runs before that, so SkyPatcher has the last word there.

The game, read in the 1.7.104 code:

- Loading a save goes through the change list of the game that was running and reverts each changed form.
- If a form has a change that cannot be undone in place, the game puts it on a list (CommonLib's name for the type is
  `BGSConstructFormsInAllFilesMap`) and builds the form again from all its plugin files.
- For an NPC record that means every value the plugins hold is loaded again, height and weight included.
- Quitting to the main menu does the same clean-up.
- On the first load of a session there is normally nothing to clean up. That is why the first load is fine.
- A save holds no height and no weight of an NPC record: the code that saves and loads these records does not touch
  them.

The function that does the building was identified by that type name, not read line by line, and the other game versions
were not read. The result was measured in game on AE 1.7.104, first load against second load, with `GetScale`:

| NPC | First load | Second load |
|---|---|---|
| Hulda | 0.8975 | 1.05 |
| Saadia | 1.1105 | 1.02 |
| Celia | 1.2089 | 1.05 |
| Wulgg | 1.2542 | 1.11 |

The second number is what the plugin files give.

## The fix

1. At `kDataLoaded`, before SkyPatcher runs, it notes each NPC's height and weight from the plugin files.
2. Before the first load or new game it compares them with what the NPCs have now. All mods that patch at game start are
   done by then. It keeps a note only for the NPCs whose size was changed, and frees the rest. If there are none, it
   does nothing more in this session.
3. For the NPCs with a note, height and weight each on its own:
   - Right before the game cleans up, for a load or for quitting to the main menu, it looks which values are at the
     plugin value already. Another mod set those during play. They are left alone.
   - After the load, a value that is back at the plugin value was reset by the load. It is put back.
   - Any other value was set by a script or another mod. It is left alone.
4. NPCs from leveled lists get a temporary record. It is checked by the same rule, against the NPC it was made from.
5. An NPC who is already standing there gets its size applied again, with the call Papyrus `SetScale` makes and the
   scale that NPC already has. The same happens to NPCs whose body finishes loading in the next 60 seconds. Only NPCs
   whose height was reset are touched.

The player is never touched. There are no hooks and no code patches, and nothing is written into saves.

### What it costs

Measured with `tests/cost.cpp`: 22,000 NPC records, on a desktop PC that was busy with other work.

| | Time | Memory |
|---|---|---|
| Game start: checking the Address Library | about 15 ms | |
| Game start: noting the sizes | 2 ms | 0.5 MB, until the first load |
| First load or new game, once | about 8 ms | |
| Each load, 300 NPCs resized at game start | 0.04 ms | 22 KB |
| Each load, 3,000 NPCs resized at game start | 0.6 ms | 205 KB |
| Each load, no NPC resized at game start | nothing | nothing |

The first line is taken from the log of our other SKSE plugins, which read the same file the same way. The rest is the
time for the notes, without the game. After each load it also goes once over the NPCs around you. After a load that put
a height back, it also looks at NPCs that appear in the next 60 seconds. Otherwise it does nothing while you play.

### What it cannot do

- **Weight on a body that is already loaded.** The value is put back at once, but the body shows it the next time it
  loads (leave the area and come back). Rebuilding it on the spot needs a full reset of the NPC's 3D.
- **One rare case.** If another mod sets an NPC to exactly the plugin's height or weight while a save is being loaded,
  this fix can't tell that from the reset and changes it back. The same change made during play is left alone.
- The game can also build its records again without telling plugins, for example with a console command that resets the
  world. NPCs that go back to the plugin's size that way stay so until you restart the game.
- **Race heights.** SkyPatcher can also set the height or weight of a race. Those are not watched.

### The order of the two DLLs

Step 1 has to happen before SkyPatcher writes. SKSE tells plugins about `kDataLoaded` in the order they registered, and
they load by file name, so `NPCHeightWeightFix.dll` comes before `SkyPatcher.dll` (and so does `DopemFixes.dll`, the All
in One). Do not rename them. If the order is ever wrong, the fix sees no game-start changes, says so in its log, and
changes nothing. A mod that changes sizes at game start before this fix looks is not seen either, for the same reason.

### Runtime coverage

| Runtime | Status |
|---|---|
| AE 1.7.104 | The mod page lists what has been tested in game with this version. The private version it comes from kept NPC heights when saves were loaded again: six loads of two saves in one session, 36,187 NPCs noted at game start. Changed since then: the plugin-value checks (step 3), notes only for resized NPCs, the settings file, the log line, and that only the NPCs concerned get their size applied again |
| AE 1.6.317 to 1.6.1179, 1.7.99 | Not tested in game. All needed addresses are in the Address Library files for these versions |
| SE 1.5.97 | Not tested in game. All needed addresses are in its Address Library file |
| VR 1.4.15 | Not tested in game. All needed addresses are in the VR Address Library |

At start the plugin checks that your Address Library file is there and has every address it needs. If not, it writes one
`Not active` line and stays off. If that file is damaged, not missing, the game closes with a message when it starts. Then
install the Address Library again (on VR: the VR Address Library).

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/NPCHeightWeightFix.log` (VR: `Skyrim VR/SKSE`)

One line at the first load:

```
Watching 1210 NPCs: 1204 heights and 24 weights were set at game start by SkyPatcher or another mod.
```

One line per load:

```
Save loaded: put back 3 heights and 0 weights that the load had reset (Hulda 00013BA3, ...). Resized 2 NPCs already in the area. Left alone 24 values set by other mods or scripts.
```

(These two are examples of the format.)

- `no NPC height or weight was reset, nothing to put back`: normal, mostly on the first load of a session.
- `No NPC height or weight was set at game start`: nothing on your list changes NPC sizes, or one of the two DLLs was
  renamed. The fix does nothing in this session.
- `Not active: ...`: the Address Library is missing or too old for your game. The line says which file.

## Install

Requirements:

- [SKSE64](https://skse.silverlock.org/) (VR: SKSEVR, same page)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) (VR:
  [VR Address Library for SKSEVR](https://www.nexusmods.com/skyrimspecialedition/mods/58101))
- SkyPatcher is not required. But without it or another mod that changes NPC sizes at game start there is nothing to fix
- [Microsoft Visual C++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist) (x64, the
  latest 2015-2022 version; most setups have it already)

Install with your mod manager, or copy `SKSE/Plugins/NPCHeightWeightFix.dll` into `Data/SKSE/Plugins/`. There is no
`.esp`. You can add or remove it at any time.

### Settings

Everything is on without a settings file. The download has none, so an update never overwrites your edit. To change
something, make `Data/SKSE/Plugins/NPCHeightWeightFix.ini` yourself (with a mod manager: in its own small mod):

```ini
[Fix]
bHeight=true
bWeight=true

[Log]
bDetails=false
```

`bHeight=false` or `bWeight=false` turns that half off. `bDetails=true` lists every NPC that was put back, with the
value before and after. The file is read at every load. The same text is in the repo as `NPCHeightWeightFix.ini`.

### Compatibility

- **SynthEBD:** its height lines go through SkyPatcher and are put back. Checked in its output, and in game with the
  private version.
- **RaceMenu / NiOverride, OBody, other body morph mods:** by their design they scale bones and morph bodies, not the
  height and weight of the NPC record, so there is nothing to clash with. Not tested one by one with this DLL.
- **Racial Body Morphs:** not tested.
- **Mods that change NPC height or weight with scripts:** their values are left alone, also when they set the plugin's
  own value. See "What it cannot do" for the one rare case.
- **Height mods with an `.esp`:** the plugin's value is the plugin value. Nothing changes.

If SkyPatcher starts writing these values again after each load itself, this fix has nothing left to do and you can
remove it.

## Building from source

Needs: Visual Studio 2022 or its Build Tools (C++ and "C++ CMake tools for Windows"), PowerShell 7, vcpkg, and a
checkout of [alandtse/CommonLibVR](https://github.com/alandtse/CommonLibVR) (branch `ng`, 12.1 or newer).

```powershell
scripts\build.ps1 -CommonLib C:\path\to\CommonLibVR -Vcpkg C:\path\to\vcpkg
```

It runs the tests, builds the DLL and PDB, and puts the mod manager zip into `dist/`. `scripts\test.ps1` runs only the
tests, which need neither the game nor CommonLib: the rule (`sizes_test.cpp`), and errors thrown inside the plugin, which
must switch it off and not close the game (`throw_test.cpp`). `IN_GAME_TEST.md` is the short check in the game.

## Credits and licence

- Plugin: Dopem. GNU GPL v3 or later, see `LICENSE` and `NOTICE`. You may use, change and redistribute it, and build on
  it, as long as what you share stays under the GPL with its source available, and you keep the credit "NPC
  Height and Weight Fix by Dopem" with a link to https://github.com/Dopem00/NPC-Height-and-Weight-Fix (an
  additional term under GPL v3 section 7(b), written in `NOTICE`).
- SkyPatcher is by Zzyxzz. This is a separate plugin and contains none of its code.
- Built on [CommonLibSSE NG](https://github.com/alandtse/CommonLibSSE-NG) (GPL-3.0-or-later with the Modding and
  Linking Exceptions), [spdlog](https://github.com/gabime/spdlog) and [{fmt}](https://github.com/fmtlib/fmt) (MIT),
  [Xbyak](https://github.com/herumi/xbyak) (BSD-3), DirectXMath and DirectXTK (MIT) and rapidcsv (BSD-3); their
  licence texts are in `THIRD-PARTY-NOTICES.txt`.
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) by meh321, and the
  [VR Address Library](https://github.com/alandtse/skyrim_vr_address_library) data by alandtse.
