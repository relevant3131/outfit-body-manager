# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

## 1.0.0 - 2026-12-19

The first release: Outfit & Body Manager's own in-game menu, a ViceHook plugin, and the desktop app.

- **Opens with R3 + d-pad Left** on a controller (hold R3, press Left) **or F3** on the keyboard. Both can be changed
  in the menu (Settings > Controls); the pad combo has six choices.
- **The menu** (`OutfitBodyManager.asi`): a dark glass panel with an accent colour, switches, sliders and value
  pickers, a description of the selected row, the controls at the bottom in your pad's labels, a name box, a yes / no
  card before anything is deleted, and its own notifications. Keyboard, mouse, Xbox and PlayStation pads. Settings:
  accent colour (7), left or right side, size (70 to 150%), blur behind the menu, warnings.
- **Wardrobe, Body Shape and Restore Character built in**: every clothing piece, hairstyle, tattoo and accessory,
  Wearing Now, Take Off Everything, Body Layers, Character Looks, saved outfit slots, Restore Story Outfit.
- **My Outfits, My Body Types and My Outfit + Body**: save what you're wearing, your body shape, or both together (an
  automatic name or one you type), put it on, rename, replace with what you have on, delete. The same library as the
  desktop app, in `mods\OutfitBodyManager\library`.
- **Runs beside your other mods.** Nothing has to be switched off or moved: the menu's pad and keyboard filters wrap
  another mod's instead of taking them over, and Body Shape's hooks go in front of another mod's hook on the same game
  routine, so both work. The installer puts back mods an early test build moved to `OutfitBodyManager-backup`.
- **ViceHook installed for you.** No ViceHook? install.bat (and Setup's "Install into my game now") offers to download
  the newest official ViceHook, checks it against its published SHA-256 and installs it with ViceHook's own installer.
  The app's "Install ViceHook" button runs it.
- **The desktop app**: a new look with rounded, animated buttons; your library with Outfits, Bodies and Both tabs and
  a search box; every piece of an outfit and every slider of a body type; share codes (`OUTFIT1-`, `BODY1-`,
  `BOTH1-`) to paste in Discord; import a code and it's in the game's menu straight away; combine an outfit and a body
  type into one outfit + body; bring in the Wardrobe's saved outfit slots.
- **Update banner**: when a new version is out, a bar at the top of the app says so, with Update now (runs
  update.bat, which checks the download's SHA-256 and keeps your library), What's new and Later.
- **Discord**: new releases are posted in the Discord updates channel. The app shows what the Discord is for:
  outfits, body types and full looks other players made, ready to import.
- **Tests**: the menu runs on Linux against a stand-in game in CI, it's built with Visual Studio on every push, the
  install scripts run on Windows, and the app's windows are opened on a virtual screen. Not yet run in the real game.
- Credits and licences are in NOTICE.md and the release's `licenses` folder.
