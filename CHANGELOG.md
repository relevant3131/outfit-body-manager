# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

## 2.0.0 - unreleased

Outfit & Body Manager is now its own in-game menu. It needs ViceHook and nothing else: no Kerosene.

- **Opens with R3 + d-pad Left** on a controller (hold R3, press Left) **or F3** on the keyboard. Both can be changed
  in the menu (Settings > Controls); the pad combo has six choices. (Under Vodka, Kerosene keeps F3 for itself, which is
  probably why F3 did nothing in 1.0.)
- **A new menu** (`OutfitBodyManager.asi`, a ViceHook plugin): a dark glass panel with an accent colour, switches,
  sliders and value pickers, a description of the selected row, the controls at the bottom in your pad's labels, a name
  box, a yes / no card before anything is deleted, and its own notifications. Keyboard, mouse, Xbox and PlayStation
  pads. Settings: accent colour (7), left or right side, size (70 to 150%), blur behind the menu, warnings.
- **Kerosene's customization is built in** (its MIT code, credited): the whole Wardrobe (every clothing piece,
  hairstyle, tattoo and accessory, Wearing Now, Take Off Everything, Body Layers, Character Looks, saved outfit slots,
  Restore Story Outfit), Body Shape, and Restore Character. What's in it and what was changed: `menu/engine/README.md`.
- **My Outfits and My Body Types**: save (an automatic name or one you type), wear or apply, rename, replace with what
  you have on, delete. The same library as the desktop app, now in `mods\OutfitBodyManager\library`; 1.0's library is
  brought over by itself.
- **Installer**: finds the mods folder with ViceHook.dll in it. Without ViceHook it says it's needed, offers to open
  its download page, and stops. It no longer installs Kerosene; it moves Kerosene (asking first) and the 1.0 add-on
  (OutfitManager.asi) to an OutfitBodyManager-backup folder. Setup.exe has a page about ViceHook before installing,
  and a box at the end to open ViceHook's download page.
- **The app** looks for the mods folder with the menu or ViceHook in it, says when ViceHook is missing (with a Get
  ViceHook button) or Kerosene is still installed, and imports the Wardrobe's saved slots from the menu's own folder.
- **Tests**: the menu runs on Linux against a stand-in game in CI (33 checks: opening and closing by key and pad combo,
  every page drawn, rename and delete, settings saved), it's built with Visual Studio on every push, and the install
  scripts run on Windows. Not yet run in the real game.
- Removed: the Kerosene add-on (OutfitManager.asi), the patched Kerosene.asi and Kerosene's installers.

## 1.0.1 - 2026-12-19

- **Setup** asks whether you want a Desktop shortcut and offers to open the app when it finishes; its "Install into my
  game now" step runs the in-game install. It now installs to `%LOCALAPPDATA%\Programs\OutfitBodyManager`: the old
  folder name had an `&` in it, which stopped the in-game install from running.
- **Install button in the app**: "In-game add-on not installed" now has a **Run install.bat** button right next to it
  (and "Kerosene needs updating" a **Run update.bat** one).
- **Emulator folder**: the app asks for the folder your emulator runs from (the one with `mods` in it, for example
  `...\AmericasLauncher\sources\vodka\target\release`), and finds it on its own from the installs Kerosene and
  install.bat recorded. The mods folder or its Kerosene folder work too.
- **Install scripts** work from folders with `&` and brackets in their names (a message in `update.bat` didn't), and
  are now tested on Windows for every change.
- **Licences**: SDL3's licence ships in `licenses\` too, and NOTICE.md lists every third-party part with its licence.

## 1.0.0 - 2026-12-19

The first release of Outfit & Body Manager (formerly the FLOCK outfit sharing app).

- **In-game menu** (`OutfitManager.asi`, a Kerosene add-on): F3, or RB + d-pad Down, opens the quick menu. Save what
  you're wearing or your body shape under a name, wear or apply any of them whenever you want, rename, replace and
  delete. Controller (Xbox and PlayStation labels), keyboard and mouse. Also a page in Kerosene's menu (Addons).
- **Body types**: whole body shapes (Wardrobe > Body Shape) saved, applied and shared, like outfits.
- **One library** for the game and the app: a JSON file per item in the game's mods folder. Saved in game, it's in
  the app within a second; imported in the app, it's in the game's quick menu straight away.
- **Kerosene 0.14.0 with four services** (`kerosene.wardrobe.current` / `.wear`, `kerosene.bodyshape.get` / `.set`)
  that let add-ons read and put on outfits and body shapes. Tested in Kerosene's own simulator; to be offered upstream.
- **Desktop app**: Outfits and Body Types tabs, share codes (`OUTFIT1-`, `BODY1-`; old `FLOCK2-` codes still import),
  every piece and slider shown, Kerosene's own saved outfits brought in with one click, the old app's outfits moved in.
- **Install and update**: `Setup.exe`, `install.bat` (Kerosene's own installer finds the game; backups; old copies of
  Kerosene such as `flock.asi` moved out), `update.bat` (newest release from GitHub, SHA-256 checked, updates
  everything), `uninstall.bat`.
- Removed: the character pictures and F3 screen capture of the earlier app.
