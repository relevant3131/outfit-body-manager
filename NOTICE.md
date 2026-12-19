# Credits and licences

Outfit & Body Manager is MIT licensed ([LICENSE](LICENSE)). It builds on the projects below, each under its own
licence; the licence texts are in the `licenses\` folder of every release.

- **Wardrobe and body engine** (`menu/engine/`, built into `OutfitBodyManager.asi`): based on Kerosene by ACDevkit and
  contributors (https://github.com/ACDevkit/Kerosene), MIT License: `menu/engine/LICENSE`, shipped as
  `licenses\Engine-LICENSE.txt`. The material it uses, with its credits (among them the Body Shape method by Modmee,
  KLVS and Z-ROX), is in `menu/engine/THIRD-PARTY.txt` (`licenses\Engine-THIRD-PARTY.txt`). The test's stand-in
  `windows.h` (`tests/menu/shim/`) is from the same project, MIT too.
- **ViceHook** (https://github.com/0x000NULL/vicehook), Copyright (c) 2026 Ethan Aldrich, MIT License. Not shipped:
  install.bat offers to download the official release for the player. Its SDK (headers and export list,
  `menu/sdk/vicehook/`) is compiled against; its licence is `licenses\ViceHook-LICENSE.txt`.
- **GTA VI NativeDB** names in ViceHook's SDK (`natives.h`), Creative Commons Attribution 4.0 (CC BY 4.0,
  https://creativecommons.org/licenses/by/4.0/): `licenses\NativeDB-LICENSE.txt`.
- **Python** and **Tcl/Tk** (in OutfitBodyManager.exe, made with PyInstaller): PSF License Agreement and the Tcl/Tk
  licence. PyInstaller's bootloader is GPL with an exception that allows shipping programs built with it under any
  licence.

## Not affiliated

Outfit & Body Manager is an independent, free, fan-made tool. It is not made, endorsed or supported by Rockstar Games,
Take-Two Interactive, Microsoft or the makers of any emulator. It contains no game code, game files or emulator, and
it works only in story mode. All trademarks belong to their owners.
