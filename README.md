# NPC Height and Weight Fix

![NPC Height and Weight Fix](docs/banner.png)

NPCs keep their size when you load a save again. A small SKSE plugin for Skyrim AE 1.6.x / 1.7.x, SE 1.5.97 and VR
1.4.15, one DLL for all of them. No esp.

**Download:** [Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/204636) ·
[GitHub releases](https://github.com/Dopem00/NPC-Height-and-Weight-Fix/releases)

**Also available in one file:** [Dopem's Fixes - All in One](https://github.com/Dopem00/Dopems-Fixes)
([Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/204402)) has this same fix from version 1.1.0 on,
together with FaceMorphLock Fix, Door Path Null Cell Fix and Papyrus Long String Fix, with one switch per fix. You need
only one of the two. If you have both, the All in One leaves this job to the single plugin.

## The problem

You start the game and Hulda is short, the way your SkyPatcher file says. You die, load again, and Hulda is tall. After
you restart the game, Hulda is short again.

[SkyPatcher](https://www.nexusmods.com/skyrimspecialedition/mods/106659) sets NPC heights and weights once, when the game
starts. When you load a second save without closing the game, Skyrim builds some NPCs again from their plugin files.
SkyPatcher 8.0.1 does not set their size a second time. This plugin puts it back after every load.

**SkyPatcher 8.1.0** (24 December 2026) is not tested with this plugin yet. All tests here were made with 8.0.1. Its list
of changes says that fewer NPCs are rebuilt after a load, and it does not name height or weight. So it is not known yet if
you still need this plugin with it. The check under "Do I have this?" shows it: do it once without this plugin.

Measured with `GetScale` on 1.7.104, without this plugin:

| NPC | First load | Second load |
|---|---|---|
| Hulda | 0.8975 | 1.05 |
| Saadia | 1.1105 | 1.02 |
| Celia | 1.2089 | 1.05 |
| Wulgg | 1.2542 | 1.11 |

The second number is what the plugin files give. It hits some NPCs per load, not all of them. In our tests it was 1 to
about 20 when a save was loaded again, and more than 1,100 after going back to the main menu first.

![The same NPC, the same save, loaded twice: 1.365 and 1.05 without the fix, 1.365 both times with it](docs/two_loads.png)

## Do I have this?

You can have it if a mod sets NPC height or weight when the game starts: a mod with SkyPatcher `height=` or `weight=`
lines, SynthEBD with heights (it writes them as SkyPatcher lines), your own lines, or any other mod that changes the
NPC records at game start.

To check one NPC, click on them in the console and type `getscale`. Play for a while in that place, load the same save
again without closing the game, and repeat. Another number means the load reset this NPC.

You do not need this plugin if your heights come from an esp, or if nothing you use changes NPC sizes at game start.

## Requirements

- [SKSE64](https://skse.silverlock.org/) (VR: SKSEVR, same page)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444): take the main file (All in One).
  The same file works for 1.5.97, 1.6 and 1.7. VR needs the [VR Address Library for SKSEVR](https://www.nexusmods.com/skyrimspecialedition/mods/58101)
  instead
- [SkyPatcher](https://www.nexusmods.com/skyrimspecialedition/mods/106659), if your sizes come from it. This plugin does
  not need it to run
- [Microsoft Visual C++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist), x64

## Install, load order, removal

Install with your mod manager, or copy `SKSE/Plugins/NPCHeightWeightFix.dll` into `Data/SKSE/Plugins/`. There is no esp,
and its place in the mod list does not matter. Do not rename the DLL (see "How it works"). You can add or remove it in the
middle of a playthrough. It writes nothing into your save.

## Game versions

| Game | State |
|---|---|
| 1.7.104 | Tested in the game with 3,692 plugins, see below |
| AE 1.6.317 to 1.6.1179, 1.7.99 | Not run in the game. All addresses are in the Address Library |
| SE 1.5.97 | Not run in the game. All addresses are in the Address Library |
| VR 1.4.15 | Not run in the game. All addresses are in the VR Address Library |

The test on 1.7.104, with this version (11,757 NPCs watched):

- A SkyPatcher line made Hulda taller and thinner for the test. Without the fix her `GetScale` went from 1.365 to 1.05 on
  the second load. With it she stayed at 1.365 in every later load of the session, also after going back to the main menu.
- The load put her weight back to 75. The fix set it to 10 again, the value from game start (read from the log).
- A height or weight that was changed during play stayed as it was. With `bHeight` and `bWeight` both off, nothing was put
  back.

If an address is missing on your setup, the plugin writes one `Not active` line and stays off. If the Address Library file is damaged, not missing, the game closes
with a message when it starts. Then install it again (on VR: the VR Address Library).

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/NPCHeightWeightFix.log` (VR: `Skyrim VR/SKSE`)

- `Watching ... NPCs: ... heights and ... weights were set at game start ...`: it is on.
- `Save loaded: put back ... heights and ... weights that the load had reset (...)`: they are back. The line names NPCs.
- `no NPC height or weight was reset, nothing to put back`: normal, mostly on the first load of a session.
- `No NPC height or weight was set at game start`: nothing you use changes NPC sizes at game start, or a
  DLL was renamed. The plugin does nothing in this session.
- `Not active: ...`: it is off, and the line says why.

## Settings

None needed. The download has no settings file, so an update never overwrites yours. To change something, make
`Data/SKSE/Plugins/NPCHeightWeightFix.ini` (with a mod manager: in its own small mod). It is read at every load.

```ini
[Fix]
bHeight=true
bWeight=true

[Log]
; true: list every NPC that was put back, with the value before and after
bDetails=false
```

## How it works

1. When the plugin files are loaded, before SkyPatcher runs, it notes the height and weight of every NPC. SKSE plugins
   get this message in the order of their file names, so `NPCHeightWeightFix.dll` comes before `SkyPatcher.dll`. If one
   is renamed and the order is wrong, the plugin says so in its log and changes nothing.
2. Before the first load or new game it compares them with what the NPCs have now. It keeps a note only for the NPCs
   that something resized. If there are none, it does nothing more in this session.
3. For the NPCs with a note, height and weight each on its own:
   - right before the game cleans up, for a load or for quitting to the main menu, it looks which values are at the plugin
     value already. A mod set those during play, so they stay
   - after the load, a value that is back at the plugin value was reset by the load. It is put back
   - any other value was set by a script or another mod, so it stays
4. NPCs from leveled lists have a temporary record. It is checked against the NPC it was made from.
5. An NPC who is already there gets the size applied with the call that Papyrus `SetScale` makes. So do NPCs whose body
   loads in the next 60 seconds. Only NPCs whose height was reset are touched.

No hooks, no code patches. The player is never touched.

### What it costs

The game start was measured in the game, in three starts of the All in One, which runs the same code. Most of it is the
check of the Address Library. The rest was measured outside the game with `tests/cost.cpp`, 22,000 NPC records, on a
desktop PC that was busy with other work:

| | Time | Memory |
|---|---|---|
| Game start | 12 to 19 ms | 0.5 MB, until the first load |
| First load or new game, once | about 8 ms | |
| Each load, 300 NPCs resized at game start | 0.04 ms | 22 KB |
| Each load, 3,000 NPCs resized at game start | 0.6 ms | 205 KB |
| Each load, no NPC resized at game start | nothing | nothing |

After each load it also goes once over the NPCs around you. That is not in these numbers. After a load that put a height back, it also
looks at NPCs that appear in the next 60 seconds. Otherwise it does nothing while you play.

### Why the values are lost

SkyPatcher 8.0.1 (3 November 2026) writes `TESNPC::height` and `TESNPC::weight` at `kDataLoaded`. At `kPostLoadGame` it
applies class, race, flags and more again, but not those two, except for visual styles.

When a game is already running, loading a save first reverts every changed form. A form that cannot be reverted in place is
built again from its plugin files, so an NPC gets the plugin's height and weight. On the first load there is no running
game to clean up. This was read in the 1.7.104 code only. The function that builds the form was identified by its type
name, not read line by line.

## What it does not do

- A weight that was put back shows on the body the next time that NPC loads. Leave the area and come back.
- Heights that SkyPatcher sets for a whole race are not kept.
- Sizes set by scripts and other mods while you play stay. One rare case: if a mod sets an NPC to exactly the plugin's
  height or weight while a save is being loaded, that can't be told from the reset, and it is changed back.
- The game can also build its records again without telling plugins, for example with a console command that resets the
  world. NPCs that go back to the plugin's size that way stay so until you restart the game.

## Compatibility

- **No known conflicts.** No esp, no changed records, nothing in your save, so it should work with any mod list. If you
  find a clash, tell me and I will look into it.
- **SynthEBD:** its height lines are kept.
- **RaceMenu, OBody and other body mods:** they change bones and body shape, not the values this plugin watches. RaceMenu
  and OBody were both running in the game where this version was tested. Racial Body Morphs is not tested.
- **Height mods with an esp:** nothing changes for them.

If a later SkyPatcher sets these values again after each load, you no longer need this plugin.

## Bug reports

Open an issue with your game version, the whole `NPCHeightWeightFix.log`, the NPC, and the `getscale` number after the
first and the second load.

## Build

Visual Studio 2022 or its Build Tools (C++ and CMake), PowerShell 7, vcpkg, and a checkout of
[alandtse/CommonLibVR](https://github.com/alandtse/CommonLibVR) (branch `ng`, 12.1 or newer):

```powershell
scripts\build.ps1 -CommonLib C:\path\to\CommonLibVR -Vcpkg C:\path\to\vcpkg
```

It runs the tests, builds the DLL and PDB, and puts the zip into `dist/`. `scripts\test.ps1` runs only the tests. They
need neither the game nor CommonLib. `IN_GAME_TEST.md` is the check in the game.

## Licence and credits

By Dopem. GPL-3.0-or-later, see `LICENSE` and `NOTICE`. You may use, change and share it if what you share stays under
the GPL with its source, and you keep the credit "NPC Height and Weight Fix by Dopem" with a link to
https://github.com/Dopem00/NPC-Height-and-Weight-Fix (an additional term under section 7(b)).

- SkyPatcher is by Zzyxzz. This is a separate plugin with none of its code.
- [CommonLibSSE NG](https://github.com/alandtse/CommonLibSSE-NG), spdlog, {fmt}, Xbyak, DirectXMath, DirectXTK and
  rapidcsv. Their licences are in `THIRD-PARTY-NOTICES.txt`.
- Address Library by meh321. [VR address data](https://github.com/alandtse/skyrim_vr_address_library) by alandtse.
