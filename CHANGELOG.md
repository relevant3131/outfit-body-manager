# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

## 1.1.0 - 2026-12-19

- **Runs beside your other mods.** Nothing has to be switched off or moved: the installer no longer moves other mods
  out, and puts back any that the 1.0.0 installer moved to `OutfitBodyManager-backup`. The menu's pad and keyboard
  filters wrap another mod's instead of taking them over, and Body Shape's hooks go in front of another mod's hook on
  the same game routine, so both work.
- **ViceHook installed for you.** No ViceHook? install.bat (and Setup's "Install into my game now") offers to download
  the newest official ViceHook, checks it against its published SHA-256 and installs it with ViceHook's own installer,
  with no menu of its own. The app's "Install ViceHook" button runs it.
- **My Outfit + Body**: a third kind of save, an outfit and a body shape together, put on at once. In game it has its
  own page; the app has a third tab, can combine an outfit and a body type you have, and shares them as `BOTH1-` codes.
- **Community library** in the app: browse what other players published (search, outfits / body types / outfit +
  body, Jason or Lucia, newest or most added), add anything to your library in one click, and publish your own with a
  short description. Signing in is with Discord, for members of the Discord server. Report what doesn't belong: three
  reports take a post out of the list until an admin looks. Admins can restore, delete and ban. The server is in
  `server/` (a Cloudflare Worker); it needs setting up before the app can use it (`server/README.md`).
- Credits and licences are in NOTICE.md and the release's `licenses` folder.

## 1.0.0 - 2026-12-19

The first release: Outfit & Body Manager's own in-game menu, a ViceHook plugin.

- **Opens with R3 + d-pad Left** on a controller (hold R3, press Left) **or F3** on the keyboard. Both can be changed
  in the menu (Settings > Controls); the pad combo has six choices.
- **The menu** (`OutfitBodyManager.asi`): a dark glass panel with an accent colour, switches, sliders and value
  pickers, a description of the selected row, the controls at the bottom in your pad's labels, a name box, a yes / no
  card before anything is deleted, and its own notifications. Keyboard, mouse, Xbox and PlayStation pads. Settings:
  accent colour (7), left or right side, size (70 to 150%), blur behind the menu, warnings.
- **Wardrobe, Body Shape and Restore Character built in**: every clothing piece, hairstyle, tattoo and accessory,
  Wearing Now, Take Off Everything, Body Layers, Character Looks, saved outfit slots, Restore Story Outfit.
- **My Outfits and My Body Types**: save (an automatic name or one you type), wear or apply, rename, replace with what
  you have on, delete. The same library as the desktop app, in `mods\OutfitBodyManager\library`.
- **Installer**: finds the mods folder with ViceHook.dll in it; without ViceHook it says it's needed.
- **The app** looks for the mods folder with the menu or ViceHook in it and says when ViceHook is missing.
- **Tests**: the menu runs on Linux against a stand-in game in CI, it's built with Visual Studio on every push, and
  the install scripts run on Windows. Not yet run in the real game.
