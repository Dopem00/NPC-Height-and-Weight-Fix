# In-game test

About five minutes, one game start. You need a save inside or next to the Bannered Mare in Whiterun, with Hulda alive.
Do not save during the test.

## Set up

1. A small test mod with one file, `SKSE/Plugins/SkyPatcher/npc/HeightTest/HeightTest.ini`:
   ```
   filterByNpcs=Skyrim.esm|13BA3:height=1.3:weight=10
   ```
   Hulda is now clearly too tall and thin. If another SkyPatcher line also sets her size, one of the two wins. That is
   fine, as long as the numbers are not the plugin's own.
2. `Data/SKSE/Plugins/NPCHeightWeightFix.ini` with both halves off and the detailed log on:
   ```ini
   [Fix]
   bHeight=false
   bWeight=false
   [Log]
   bDetails=true
   ```

The log is `NPCHeightWeightFix.log`. It has a `Watching ...` line after the first load.

"Mark her record" below means: type `setessential 13BA3 1` in the console. The next load then builds her record again.

## 1. See the bug (the fix is off)

1. Load the save. In the console: `prid 1A66E`, then `getscale`. Write the number down (A).
2. Mark her record. Load the same save. `prid 1A66E`, `getscale`: the number (B) is smaller, about A / 1.3.

If B is the same as A, the console command did not mark her record on your game version. Play for a few minutes in a town
and load again.

## 2. See the fix

1. Set `bHeight=true` and `bWeight=true` in the ini and save the file. The game can stay open.
2. Load the same save. `getscale` on Hulda gives A again. The log has these lines:
   ```
     Hulda 00013BA3: height 1.0500 -> 1.3000
     Hulda 00013BA3: weight 50.0 -> 10.0
   Save loaded: put back 1 height and 1 weight that the load had reset (Hulda 00013BA3). ...
   ```
   Your numbers can differ, and more names are fine. Write down the first number of both lines. They are the plugin's
   height and weight.
3. Mark her record and load again: the same lines, and A again.
4. Mark her record, quit to the main menu and load from there: the same lines, and A again.

## 3. See that a change made during play stays

1. `prid 1A66E`, then `setnpcweight` with the plugin's weight from part 2, for example `setnpcweight 50`. Mark her record.
2. Load the same save. Her height is put back, her weight is not: the log has her `height` line but no `weight` line,
   and ends with `Left alone 1 value` (or more).
3. Only if you have a tool that can call Papyrus, such as DevBench: call `ActorBase.SetHeight` on `13BA3` with the
   plugin's height, mark her record and load. `getscale` gives B and the log has no line for Hulda.

Both changes last until you close the game.

## 4. See that a scale stays

`prid 1A66E`, `setscale 0.8`, `getscale`. Mark her record. Save under a new name and load that save. `getscale` shows the
same number.

## What only looks like a failure

- `no NPC height or weight was reset, nothing to put back`: the load did not build any resized NPC again. Normal on the
  first load.
- Hulda's body is not thin again right after a load. Her weight value is back, the body follows the next time it loads.

## Undo

Remove the test mod and the ini and delete the save from part 4.

## With DevBench

`tests/devbench_scenario.json` holds the steps for DevBench's `scenario` tool (`action: "run"`), to run with the fix on.
Put the name of your save in the `load` steps and the plugin's height in the `SetHeight` step. The first two `GetScale`
results are equal. The third, after `SetHeight`, is smaller and must stay so.
