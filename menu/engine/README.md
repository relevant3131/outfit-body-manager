# The engine: wardrobe, Body Shape and Restore Character

The code that reads and changes what Jason and Lucia wear and their body shape, built into `OutfitBodyManager.asi`
from the files in this folder. It is MIT licensed: `LICENSE` here (its copyright line must stay with it), and
`THIRD-PARTY.txt` lists the material it uses. Both ship in the release's `licenses` folder.

## What's here

| File | What it does for the tool |
| --- | --- |
| `wardrobe.cpp`, `wardrobe_catalog.inc` | Every clothing, hair and body item, Wearing Now, Take Off Everything, Body Layers, Character Looks, the saved outfit slots (`outfits.ini`), Restore Story Outfit; reading and wearing an outfit exactly (My Outfits uses it) |
| `bodyshape.cpp`, `standing.h` | Body Shape: body, size, face, fit, bounce; held every frame (My Characters and Bodies use it) |
| `metaped.cpp`, `looks.cpp`, `inventory.cpp` | The game's clothing loader, character looks and inventory, which the wardrobe goes through |
| `outside.cpp` | Another mod that builds the lead again over a swap: the shared pieces it does that for, a near one instead, and waiting until it's done (`outside.ini`) |
| `wearlook.cpp`, `failsafe.cpp`, `asplayer.cpp`, `game.cpp`, `models.cpp`, `models_default.inc`, `ped_bodies.inc` | Keeping a look on after the game redresses the character, Restore Character, the player's ped and model handling |
| `clothes_scan.cpp` | Settings > Clothing Scan, in test builds only (`/DOBM_CLOTHES_SCAN`): which clothes the game's people wear, into `clothes_scan.txt`; who wears each piece the menu looks for by itself; `tools/research/scan_rows.py` makes the menu's rows and wearers out of it. The rows marked `// kits` in `wardrobe_catalog.inc` are from `tools/research/kit_rows.py` |
| `engine_vicehook.cpp`, `builds/` | The layer over ViceHook's natives for this game build |
| `pads.cpp` | Reading Xbox, PlayStation and Switch pads, and keeping the menu's buttons and keys from the game while it's open |
| `util.cpp`, `json.cpp`, `i18n.cpp`, `jobs.cpp`, `wine.cpp`, `weatherfix.cpp`, `spawn.cpp` | Files, logging, JSON, English text, slow work on a second fiber, Wine / Proton, "is a mission running", spawning |
| `obm_engine.h`, `core.h`, `engine.h`, `workshop.h`, `version.h`, `../include/obm_api.h` | Declarations |

The menu itself is not here: `menu/src/omui.cpp` implements the page API in `core.h` (`ui::Menu`'s rows, `ui::push`,
`ui::textInput`, `ui::notice`...) so the engine's pages appear in it. What the engine asks about but the tool doesn't
carry (bodyguards, the freecam, animals, weapons, Spawn by Hash, addons) is answered in `menu/src/cutouts.cpp` as if
switched off.

## Running beside other mods

Nothing has to be switched off or moved for this menu to work, and it switches nothing of theirs off:

- Its pad and keyboard filters, and the Xbox pad it can show the game for a PlayStation or Switch pad, are stubs of
  its own in the layer's import tables (their own magic numbers). Another mod's stubs already there are wrapped, not
  taken over, so each mod keeps its own menu's buttons from the game.
- Body Shape's face, fit and bounce hook the game's pose routines. When another mod already hooked one the same way,
  this one goes in front of it, so both run.
- Input blocking goes through ViceHook (`blockGameInput`, `blockGameKey`), which every plugin can use at once.
