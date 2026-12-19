# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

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
