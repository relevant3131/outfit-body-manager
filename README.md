<p align="center"><img src="assets/icon.png" width="96" alt=""></p>

<h1 align="center">Outfit &amp; Body Manager</h1>

<p align="center">Save, wear and share outfits and body types for Jason and Lucia, in game and on PC.</p>

<p align="center">
  <a href="https://github.com/relevant3131/outfit-body-manager/releases/latest"><b>Download</b></a> ·
  <a href="https://discord.gg/kd5SGZCt8M"><b>Discord: shared outfits, body types and creations</b></a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

<p align="center"><img src="media/promo/1-hero.png" alt="The in-game menu: Home page with a Face Swap loading card"></p>

<p align="center">
  <img src="media/promo/2-face-swap.png" width="49%" alt="Face Swap and the Story Characters list">
  <img src="media/promo/3-body-swap.png" width="49%" alt="Body Shape and Body Swap pages">
  <img src="media/promo/4-library.png" width="49%" alt="My Outfits and My Body Types">
  <img src="media/promo/5-wardrobe.png" width="49%" alt="Wardrobe and Copy Someone's Outfit">
  <img src="media/promo/6-app.png" width="49%" alt="The Windows app with a saved Outfit + Body look">
</p>

<p align="center"><sub>The menu and app are shown over drawn artwork.</sub></p>

---

## What it does

**In game**, hold **R3** (press the right stick in) and press **d-pad Left**, or press **F3** on the keyboard:

- **My Outfits**, **My Body Types** and **My Outfit + Body**: save what you're wearing, your body shape, or both
  together under a name, put any of them on whenever you want, rename, duplicate, pin to the top, replace with what
  you have on now, and delete.
- **Face Swap** and **Body Swap** (Body Shape): another character's face, or body, on Jason or Lucia,
  picked from every person in the game (Valentina, Vicki, anyone), or Nearest Person: walk up to anyone in the world.
  Only what you pick changes; hair (and its colour) and clothes stay. A body that can't go on with a borrowed face is
  matched on your own body (shape, size, skin). Undo and Back to My Own. Body types and share codes keep the face and
  body you swapped.
- **Wardrobe**: every clothing piece, hairstyle, tattoo and accessory in the game, owned or not; Copy Someone's Outfit
  (wear what the person next to you is wearing), Wearing Now, Take Off Everything, Character Looks and Restore Story
  Outfit.
- **Default Lucia and Default Jason** in My Body Types put a character's own body back at any time.
- **Body Shape**: fat and muscle per body part, chest, hips, size, face, clothes fit and bounce.
- **Restore Character**: Jason or Lucia back to the restore point taken this session.
- **Settings**: the pad combo and keyboard key, the menu's accent colour, side, size and blur.
- Its own menu, on the left of the screen: works with an Xbox or PlayStation controller, the keyboard and the mouse.
  The d-pad moves through it and the left stick still walks. It needs ViceHook and runs beside your other mods:
  nothing has to be switched off or moved.

**On PC**, the desktop app shows the same library, live, and tells you at the top when there's a new version (one
click updates it):

- **Share** any outfit, body type or outfit + body as a code you paste into Discord.
- **Import** a code. It's in the game's menu straight away, even while you play.
- **Combine** an outfit and a body type you have into one outfit + body.
- See every piece of an outfit and every slider of a body type.
- Pin favourites to the top and duplicate anything, here or in game.

## Install

You need **[ViceHook](https://github.com/0x000NULL/vicehook)**, the script hook that loads the menu into the game.
Don't have it? The installer offers to download the official release, check it and install it for you.

1. Download **`OutfitBodyManager-<version>-Setup.exe`** (or the portable zip) from [Releases](https://github.com/relevant3131/outfit-body-manager/releases/latest).
2. Close the game and run it. It finds your mods folder (the one with `ViceHook.dll`), puts the menu there, and
   leaves your other mods where they are. No ViceHook yet? It offers to download the official release, check its
   SHA-256 and install it for you.
3. Start the game: R3 + d-pad Left, or F3.

Portable zip instead? Extract it anywhere and double-click **`install.bat`**. Or copy `OutfitBodyManager.asi` into the
mods folder that has `ViceHook.dll` in it.

**Updating:** run **`update.bat`** (Start menu: *Update Outfit & Body Manager*). It downloads the newest release, checks
its SHA-256, and updates the tool and the in-game menu in every install. Your outfits and body types are kept.

**Used an early test build?** Its installer moved other mods it found into an `OutfitBodyManager-backup` folder beside the
mods folder. Run install.bat again: it puts them back.

## How it fits together

| Part | File | What it is |
| --- | --- | --- |
| In-game menu | `OutfitBodyManager.asi` | A ViceHook plugin ([menu/](menu/README.md)): its own menu, with the wardrobe and body shape engine built in ([menu/engine/](menu/engine/README.md)) |
| Desktop app | `OutfitBodyManager.exe` | Your library, share codes, import, update banner ([app/](app)) |
| Installer | `install.bat`, `update.bat`, `uninstall.bat`, `Setup.exe` | Finds the mods folder with ViceHook in it (or installs ViceHook) and installs the menu ([installer/](installer)) |

The game and the app share one library: a JSON file per outfit, body type or outfit + body in
`mods\OutfitBodyManager\library\` (`outfits`, `bodies`, `both`). Saving in game shows up in the app within a second, and the other way round.

Share codes are `OUTFIT1-…`, `BODY1-…` and `BOTH1-…`: a version byte, compressed JSON and a CRC32 checksum. Every code is checked
strictly before anything is saved.

## Building

- **Release** (Windows, what the [release workflow](.github/workflows/release.yml) runs when `VERSION` changes on main):
  `scripts\build_release.ps1` from a Visual Studio 2022 x64 prompt, with Python 3.12, PyInstaller and Inno Setup 6.
  Just the menu: `menu\build.bat`.
- **Tests** (what the [test workflow](.github/workflows/ci.yml) runs on every push): `python app/omcore.py`,
  `tests/menu/run.sh` (the menu on Linux against a stand-in ViceHook and game; `tests/menu/render.py` makes pictures of
  it), the menu built with Visual Studio, and the install scripts on Windows.

## Credits

- Wardrobe, Body Shape and Restore Character engine by ACDevkit and contributors (MIT). Body Shape method by Modmee,
  KLVS and Z-ROX. [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich (MIT). Licences and full credits
  are in [NOTICE.md](NOTICE.md) and in `licenses\` in the release.
- Outfit & Body Manager is MIT licensed: see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).

Story mode only. It never touches online play.

portwatch-verify-owl9wond48cf
