# In-game test

About ten minutes, one game start. You need a save inside or next to the Bannered Mare in Whiterun, with Hulda alive.
Do not save during the test.

## Set up

1. A small test mod with one file, `SKSE/Plugins/SkyPatcher/npc/HeightTest/HeightTest.ini`:
   ```
   filterByNpcs=Skyrim.esm|13BA3:height=1.3:weight=10:outfitDefault=Skyrim.esm|6DEB9
   ```
   Hulda is now clearly too tall and thin, and she wears a jarl's clothes (`JarlClothesOutfit01`). If another
   SkyPatcher line also sets her size, one of the two wins. That is fine, as long as the numbers are not the plugin's
   own.
2. `Data/SKSE/Plugins/NPCHeightWeightFix.ini` with everything off and the detailed log on:
   ```ini
   [Fix]
   bHeight=false
   bWeight=false
   bOutfit=false
   [Log]
   bDetails=true
   ```

The log is `NPCHeightWeightFix.log`. It has a `Watching ...` line after the first load.

"Mark her record" below means: type `setessential 13BA3 1` in the console. The next load then builds her record again.

## 1. See the bug (the fix is off)

1. Load the save. In the console: `prid 1A66E`, then `getscale`. Write the number down (A). She wears the jarl's clothes.
2. Mark her record. Load the same save. `prid 1A66E`, `getscale`: the number (B) is smaller, about A / 1.3. She wears her own
   clothes again.

If B is the same as A, the console command did not mark her record on your game version. Play for a few minutes in a town
and load again.

## 2. See the fix

1. Set `bHeight=true`, `bWeight=true` and `bOutfit=true` in the ini and save the file. The game can stay open.
2. Load the same save. `getscale` on Hulda gives A again, and she wears the jarl's clothes. The log has these lines:
   ```
     Hulda 00013BA3: height 1.0500 -> 1.3000
     Hulda 00013BA3: weight 75.0 -> 10.0
     Hulda 00013BA3: outfit ........ -> 0006DEB9
   Save loaded: put back 1 height, 1 weight and 1 outfit that the load had reset (Hulda 00013BA3). ... Dressed 1 NPC again.
   ```
   Your numbers can differ, and more names are fine. Write down the first number of both lines. They are the plugin's
   height and weight.
3. Mark her record and load again: the same lines, and A again.
4. Mark her record, quit to the main menu and load from there: the same lines, and A again.

## 3. See that a change made during play stays

1. `prid 1A66E`, then `setnpcweight` with the plugin's weight from part 2, for example `setnpcweight 75`. Mark her record.
2. Load the same save. Her height is put back, her weight is not: the log has her `height` line but no `weight` line,
   and ends with `Left alone 1 value` (or more).
3. Only if you have a tool that can call Papyrus, such as DevBench: call `ActorBase.SetHeight` on `13BA3` with the
   plugin's height, mark her record and load. `getscale` gives B and the log has no line for Hulda.

Both changes last until you close the game.

## 4. See that a scale stays

`prid 1A66E`, `setscale 0.8`, `getscale`. Mark her record. Save under a new name and load that save. `getscale` shows the
same number.

## 5. See the clothes in detail

1. After a load that dressed her again: `prid 1A66E`, `showinventory`. The pieces of her own outfit are not in the list, and
   each piece of the jarl's is there once. Load three more times, marking her record each time: the list stays the same.
2. Look at a follower in armour you gave them, a guard, and an NPC with an outfit from SPID, before and after such a load:
   the same clothes, and the same weapon in hand.
   An NPC who has an outfit from SPID and also one in a SkyPatcher ini wears the SkyPatcher one, before and after the load.
   Walk to another such NPC more than a minute after the load: also the SkyPatcher one.
3. Kill an NPC from the test ini (add one), save, mark the record and load: the body keeps what it had on.
4. Only if you have a tool that can call Papyrus: `Actor.SetOutfit` on `1A66E` with another outfit, for example
   `JarlClothesOutfit03` (`DAB7A`). Save under a new name, mark her record, load that save. She wears
   that outfit and the log has no `outfit` line for her. Load the first save: the jarl's clothes from the ini are back.
5. Set a sleep outfit for her in the ini (`outfitSleep=`), restart, mark, load, wait until she sleeps: she wears it.

6. A stolen piece: after a load that dressed her, take one piece of the jarl's clothes that is not in her own outfit from
   her (`openactorcontainer 1`), save, mark her record and load. The piece is still gone and is not in her inventory again.
7. A child: add a line for a child to the ini with an outfit that has clothes for the body, and for a second child one
   with boots or a hat only. Restart, mark both records, load. The first wears the new clothes, the second keeps the
   clothes of the plugin. Neither is without clothes at any time.

## What only looks like a failure

- `no NPC height, weight or outfit was reset, nothing to put back`: the load did not build any changed NPC again. Normal on the
  first load.
- Hulda's body is not thin again right after a load. Her weight value is back, the body follows the next time it loads.

## Undo

Remove the test mod and the ini and delete the saves from parts 4 and 5.

## With DevBench

`tests/devbench_scenario.json` holds the steps for DevBench's `scenario` tool (`action: "run"`), to run with the fix on.
Put the name of your save in the `load` steps and the plugin's height in the `SetHeight` step. The first two `GetScale`
results are equal. The third, after `SetHeight`, is smaller and must stay so.
