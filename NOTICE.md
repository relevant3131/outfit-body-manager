# Third-party software

Outfit & Body Manager ships and builds on the projects below. Every one of them allows redistribution, including in
modified form, as long as its copyright notice and licence travel with it. The licence texts are in the `licenses\`
folder of every release.

- **Kerosene** (https://github.com/ACDevkit/Kerosene), Copyright (c) 2026 ACDevkit and the Kerosene contributors,
  MIT License. The in-game menu's wardrobe, Body Shape and Restore Character engine is Kerosene's source code
  (`menu/engine/`, from the commit named in `menu/engine/README.md`), built into `OutfitBodyManager.asi`, with the
  changes listed in `menu/engine/CHANGES-FROM-KEROSENE.diff`. Its licence is `licenses\Kerosene-LICENSE.txt` and the
  third-party material its code contains is listed in `licenses\Kerosene-THIRD-PARTY.txt`. It is a modified copy:
  report problems with it here, not to the Kerosene project. The test's stand-in `windows.h` (`tests/menu/shim/`) is
  from Kerosene's simulator, MIT too. Kerosene itself is not installed or needed.
- **ViceHook** (https://github.com/0x000NULL/vicehook), Copyright (c) 2026 Ethan Aldrich, MIT License. Not shipped:
  players install it themselves. Its SDK (headers and export list, `menu/sdk/vicehook/`) is compiled against; its
  licence and notice are in `licenses\ViceHook-LICENSE.txt` and `licenses\ViceHook-NOTICE.md`.
- **GTA VI NativeDB** names in ViceHook's SDK (`natives.h`), Creative Commons Attribution 4.0 (CC BY 4.0,
  https://creativecommons.org/licenses/by/4.0/): `licenses\NativeDB-LICENSE.txt` and `licenses\ViceHook-NOTICE.md`.
- **Python** and **Tcl/Tk** (in OutfitBodyManager.exe, made with PyInstaller): PSF License Agreement and the Tcl/Tk
  licence. PyInstaller's bootloader is GPL with an exception that allows shipping programs built with it under any
  licence.

## Not affiliated

Outfit & Body Manager is an independent, free, fan-made tool. It is not made, endorsed or supported by Rockstar Games,
Take-Two Interactive, Microsoft or the makers of any emulator. It contains no game code, game files or emulator, and
it works only in story mode. All trademarks belong to their owners.
