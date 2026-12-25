# Changelog

## 1.1.0

- Puts NPC outfits back too: the default and the sleep outfit that SkyPatcher or another mod set at game start. NPCs around
  you are dressed again right after the load.
- This also covers NPCs whom SPID dressed during the load, except leveled NPCs (not tested in the game yet).
- The NPC gets the whole outfit back, also when the wrong one has the same boots in it. Other things the NPC has stay, and
  a piece you stole is not made again (the README has two exceptions).
- A child never gets an outfit back that could leave them without clothes.
- Outfits that a script set (`SetOutfit`) are part of the save and stay.
- New setting `bOutfit`, on by default.
- Fixed: the plugin did not start when the path to your Documents folder has letters that Windows can't write in its
  own language, or when the log file could not be written.
- On AE 1.6.317 to 1.6.353 outfits stay off, because an address is not in the Address Library there. Heights and weights
  don't need it.

## 1.0.0

First version.

- Puts NPC heights and weights back when a load, or quitting to the main menu, reset them to the plugin value.
- Leaves values set by scripts and other mods during play alone, also when they are exactly the plugin value.
- Keeps notes only for the NPCs that something resized at game start. With none, it does nothing per load.
- One log line per load. Optional settings file.
