# In-game test

About five minutes, two game starts. You need a save inside or next to the Bannered Mare in Whiterun, with Hulda alive.

## Set up

Make a small test mod with one file, `SKSE/Plugins/SkyPatcher/npc/HeightTest/HeightTest.ini`:

```
filterByNpcs=Skyrim.esm|13BA3:height=1.3
```

Hulda is now clearly too tall. If another SkyPatcher line also sets her height, one of the two wins. That is fine, as
long as the number is not the plugin's own.

## 1. See the bug

Turn HeightWeightKeeper off (or set `bHeight=false` in its ini). Start the game.

1. Load the save. In the console:
   ```
   prid 1A66E
   getscale
   ```
   Write the number down (A).
2. Change her record, so that the next load builds it again:
   ```
   setessential 13BA3 1
   ```
   Do not save.
3. Load the same save again. `prid 1A66E`, `getscale`: the number (B) is smaller, about A / 1.3.

If B is the same as A, the console command did not mark her record on your game version. Play for a few minutes in a town
and load again, or use the log in part 2: it names the NPCs that were reset.

## 2. See the fix

Close the game. Turn HeightWeightKeeper on, with no ini. Start the game and do the same three steps.

- Step 1 gives A.
- Step 3 gives A again, and Hulda looks the same.
- `HeightWeightKeeper.log` has a `Watching ...` line, then
  usually `Save loaded: no NPC height or weight was reset ...` for the first load, then
  `Save loaded: put back 1 height ... (Hulda 00013BA3)` for the second. More names are fine.

## 3. See that other changes stay

In the same session:

1. ```
   prid 1A66E
   setscale 0.8
   getscale
   ```
2. Save under a new name and load that save. `getscale` still shows the number from step 1.

## Undo

Remove the test mod and delete the save from part 3. Nothing else was changed.

## With DevBench

`tests/devbench_scenario.json` holds parts 1 and 2 as steps for DevBench's `scenario` tool (`action: "run"`). Put the
name of your save in both `load` steps. The two `GetScale` results are A and B. With the plugin on they are equal, with
it off B is smaller.
