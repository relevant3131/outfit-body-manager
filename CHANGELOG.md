# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

## 1.0.0 - 2026-12-19

The first release. Outfit & Body Manager is its own in-game menu (earlier test builds were a Kerosene add-on). It needs ViceHook and nothing else: no Kerosene.

- **Opens with R3 + d-pad Left** on a controller (hold R3, press Left) **or F3** on the keyboard. Both can be changed
  in the menu (Settings > Controls); the pad combo has six choices. (Under Vodka, Kerosene keeps F3 for itself, which is
  probably why F3 did nothing in the old add-on.)
- **A new menu** (`OutfitBodyManager.asi`, a ViceHook plugin): a dark glass panel with an accent colour, switches,
  sliders and value pickers, a description of the selected row, the controls at the bottom in your pad's labels, a name
  box, a yes / no card before anything is deleted, and its own notifications. Keyboard, mouse, Xbox and PlayStation
  pads. Settings: accent colour (7), left or right side, size (70 to 150%), blur behind the menu, warnings.
- **Kerosene's customization is built in** (its MIT code, credited): the whole Wardrobe (every clothing piece,
  hairstyle, tattoo and accessory, Wearing Now, Take Off Everything, Body Layers, Character Looks, saved outfit slots,
  Restore Story Outfit), Body Shape, and Restore Character. What's in it and what was changed: `menu/engine/README.md`.
- **My Outfits and My Body Types**: save (an automatic name or one you type), wear or apply, rename, replace with what
  you have on, delete. The same library as the desktop app, now in `mods\OutfitBodyManager\library`; the old Kerosene add-on's
  library is brought over by itself.
- **Installer**: finds the mods folder with ViceHook.dll in it. Without ViceHook it says it's needed, offers to open
  its download page, and stops. It no longer installs Kerosene; it moves Kerosene (asking first) and the old add-on
  (OutfitManager.asi) to an OutfitBodyManager-backup folder. Setup.exe has a page about ViceHook before installing,
  and a box at the end to open ViceHook's download page.
- **The app** looks for the mods folder with the menu or ViceHook in it, says when ViceHook is missing (with a Get
  ViceHook button) or Kerosene is still installed, and imports the Wardrobe's saved slots from the menu's own folder.
- **Tests**: the menu runs on Linux against a stand-in game in CI (33 checks: opening and closing by key and pad combo,
  every page drawn, rename and delete, settings saved), it's built with Visual Studio on every push, and the install
  scripts run on Windows. Not yet run in the real game.
