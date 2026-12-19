# Kerosene and this tool

The in-game menu (`OutfitManager.asi`) is an add-on for [Kerosene](https://github.com/ACDevkit/Kerosene), the
story-mode mod menu (MIT License, by ACDevkit and the Kerosene contributors). Kerosene draws the menus, reads the pad
and keyboard, and puts outfits and body shapes on Jason and Lucia.

Add-ons could already add pages, hotkeys and their own screens, but had no way to read or change what the character
wears or their body shape. [`0001-addon-services-for-outfits-and-body-shape.patch`](0001-addon-services-for-outfits-and-body-shape.patch)
adds four services to Kerosene for that (no change to the add-on ABI):

| Service | Does |
| --- | --- |
| `kerosene.wardrobe.current` | what Jason or Lucia wears now: the same 1:1 list Save Current As writes to `outfits.ini` |
| `kerosene.wardrobe.wear` | puts such a list on, exactly as Wear Outfit N does |
| `kerosene.bodyshape.get` | the character's whole Body Shape as JSON |
| `kerosene.bodyshape.set` | replaces it (a preset) |

The patch has tests in Kerosene's own simulator (14 checks in its main run, 4 in its services run) and is meant to be
offered to Kerosene upstream. Until a Kerosene release has it, this tool ships `Kerosene.asi` built from the commit in
[`PIN`](PIN) with the patch applied; everything else Kerosene installs comes from its official release, unchanged.
When an official Kerosene has these services, the tool ships that instead.

`../tests/kerosene-sim-harness.patch` only touches Kerosene's simulator (to load this add-on for its tests, and a
newer-compiler fix); it is not part of the patch above.
