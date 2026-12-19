# The engine: Kerosene's wardrobe, Body Shape and Restore Character code

Outfit & Body Manager doesn't need Kerosene installed. The code that reads and changes what Jason and Lucia wear and
their body shape is Kerosene's own, built into `OutfitBodyManager.asi` from the files in this folder. Kerosene is MIT
licensed (`LICENSE` here, by ACDevkit and the Kerosene contributors), which allows exactly this as long as the licence
and copyright travel with it; `THIRD-PARTY.txt` is Kerosene's list of the material its code contains. Both ship in the
release's `licenses` folder.

**From:** Kerosene 0.14.0-alpha, commit `3b33474023b797f431e094f29b78ae6e6cb7239c`
(github.com/ACDevkit/Kerosene), with the outfit and body services patch Outfit & Body Manager 1.0 shipped
(`wardrobe::serviceCurrent` / `serviceWear`, `bodyshape::serviceGet` / `serviceSet`, written for 1.0 and MIT like
Kerosene).

## What's here

| File | What it does for the tool |
| --- | --- |
| `wardrobe.cpp`, `wardrobe_catalog.inc` | Every clothing, hair and body item (6,311 pieces plus NPC pieces), Wearing Now, Take Off Everything, Body Layers, Character Looks, the saved outfit slots (`outfits.ini`), Restore Story Outfit; reading and wearing an outfit exactly (My Outfits uses it) |
| `bodyshape.cpp` | Body Shape: body, size, face, fit, bounce; held every frame (My Body Types uses it) |
| `metaped.cpp`, `looks.cpp`, `inventory.cpp` | The game's clothing loader, character looks and inventory, which the wardrobe goes through |
| `wearlook.cpp`, `failsafe.cpp`, `asplayer.cpp`, `game.cpp`, `models.cpp`, `models_default.inc`, `ped_bodies.inc` | Keeping a look on after the game redresses the character, Restore Character, the player's ped and model handling |
| `engine_vicehook.cpp`, `builds/` | Kerosene's layer over ViceHook's natives for this game build |
| `pads.cpp` | Reading Xbox, PlayStation and Switch pads, and keeping the menu's buttons and keys from the game while it's open |
| `util.cpp`, `json.cpp`, `i18n.cpp`, `jobs.cpp`, `wine.cpp`, `weatherfix.cpp`, `spawn.cpp` | Files, logging, JSON, English text, slow work on a second fiber, Wine / Proton, "is a mission running", spawning |
| `kerosene.h`, `core.h`, `engine.h`, `workshop.h`, `version.h`, `../include/kerosene_addon.h` | Their declarations (unchanged) |

The menu itself is not here: Kerosene's `ui.cpp` isn't used. `menu/src/omui.cpp` is this tool's own menu, written for
it, which implements the page API in `core.h` (`ui::Menu`'s rows, `ui::push`, `ui::textInput`, `ui::notice`...) so the
engine's pages appear in it. The parts of Kerosene the engine asks about but the tool doesn't carry (bodyguards, the
freecam, animals, weapons, Spawn by Hash, addons) are answered in `menu/src/cutouts.cpp` as if switched off.

## What was changed

All of it is in `CHANGES-FROM-KEROSENE.diff` (against Kerosene at that commit with 1.0's services patch). In short:

- `util.cpp`: the data folder is `mods\OutfitBodyManager\` (not `mods\Kerosene\`), and log lines start
  `[OutfitBodyManager]`.
- `wardrobe.cpp`: the Wardrobe's "Wear by Hash" link is left out (Spawn by Hash isn't in the tool).
- Messages and file headers that named Kerosene name Outfit & Body Manager, and "Player > Model Changer > Restore
  Character" is "Restore Character" (where it is in this menu). Nothing else in what they do.

To move to a newer Kerosene: copy the same files from it, apply `CHANGES-FROM-KEROSENE.diff`, and run
`tests/menu/run.sh` (it fails to link if the engine needs something new from the rest of Kerosene: add it to
`cutouts.cpp`).
