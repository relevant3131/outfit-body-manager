<p align="center"><img src="assets/icon.png" width="96" alt=""></p>

<h1 align="center">Outfit &amp; Body Manager</h1>

<p align="center">Save, wear and share outfits and body types for Jason and Lucia, in game and on PC.</p>

<p align="center">
  <a href="https://github.com/relevant3131/outfit-body-manager/releases/latest"><b>Download</b></a> ·
  <a href="https://discord.gg/kd5SGZCt8M"><b>Discord: shared outfits, body types and creations</b></a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

---

## What it does

**In game**, press **F3** (or hold **RB** and press **d-pad Down** on a controller) for the quick menu:

- **Save what you're wearing** or **your body shape** under a name.
- **Wear** any saved outfit and **apply** any body type, whenever you want.
- **Rename**, **replace** with what you have on now, and **delete**, all in game.
- Works with an Xbox or PlayStation controller, the keyboard and the mouse. The prompts follow whichever you used last.
- It's also a page in Kerosene's own menu: **Addons > Outfit & Body Manager**.

**On PC**, the desktop app shows the same library, live:

- **Share** any outfit or body type as a code you paste into Discord.
- **Import** a code. It's in the game's quick menu straight away, even while you play.
- See every piece of an outfit and every slider of a body type.
- Bring in the outfits Kerosene saved in its own slots (Wardrobe > Outfits) with one click.

## Install

1. Download **`OutfitBodyManager-<version>-Setup.exe`** (or the portable zip) from [Releases](https://github.com/relevant3131/outfit-body-manager/releases/latest).
2. Close the game and run it. It finds your emulator's mods folder (VIctory, foxhound, Ocean Drive, darner, larp and its
   forks), installs or updates Kerosene, and adds the in-game menu. Anything it replaces is backed up.
3. Start the game and press **F3**.

Portable zip instead? Extract it anywhere and double-click **`install.bat`**. The `.asi` files sit in the folder too, if
you'd rather move them into your mods folder yourself.

**Updating:** run **`update.bat`** (Start menu: *Update Outfit & Body Manager*). It downloads the newest release, checks
its SHA-256, and updates the tool, Kerosene and the in-game menu in every install. Your outfits and body types are kept.

## How it fits together

| Part | File | What it is |
| --- | --- | --- |
| In-game menu | `OutfitManager.asi` | A [Kerosene](https://github.com/ACDevkit/Kerosene) add-on (C++, addon API 1.3): the F3 screen and the Kerosene menu page |
| Kerosene | `Kerosene.asi` | Kerosene 0.14.0 with four added services the menu uses to read and put on outfits and body shapes ([kerosene/](kerosene/README.md)) |
| Desktop app | `OutfitBodyManager.exe` | Share codes, import, browse ([app/](app)) |
| Installer | `install.bat`, `update.bat`, `uninstall.bat`, `Setup.exe` | Kerosene's own installer finds the game, then ours adds the rest ([installer/](installer)) |

The game and the app share one library: a JSON file per outfit or body type in
`mods\Kerosene\addons\flock.outfit-body-manager\library\`. Saving in game shows up in the app within a second, and the
other way round.

Share codes are `OUTFIT1-…` and `BODY1-…`: a version byte, compressed JSON and a CRC32 checksum. Every code is checked
strictly before anything is saved.

## Building

- **Release** (Windows, what the [release workflow](.github/workflows/release.yml) runs when `VERSION` changes on main):
  `scripts\build_release.ps1` from a Visual Studio 2022 x64 prompt, with Python 3.12, PyInstaller and Inno Setup 6.
- **Tests** (Linux, what the [test workflow](.github/workflows/ci.yml) runs on every push): `python app/omcore.py` and
  `scripts/test_kerosene_sim.sh`, which builds Kerosene with the patch in its own simulator and runs the add-on in it.

## Credits

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors (MIT), and
  [ViceHook](https://github.com/0x000NULL/vicehook) (see `licenses\` in the release).
- Outfit & Body Manager is MIT licensed: see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).

Story mode only. It never touches online play.
