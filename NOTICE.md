# Credits and licences

SolaceVI is under the SolaceVI License, all rights reserved ([LICENSE](LICENSE)). It builds on the projects below, each
under its own licence; the licence texts are in the `licenses\` folder of every release.

- **Wardrobe, body and weather engine** (`menu/engine/`, built into `SolaceVI.asi`): based on Kerosene by ACDevkit and
  contributors (https://github.com/ACDevkit/Kerosene), MIT License: `menu/engine/LICENSE`, shipped as
  `licenses\Engine-LICENSE.txt`. The material it uses, with its credits (among them the Body Shape method by Modmee,
  KLVS and Z-ROX), is in `menu/engine/THIRD-PARTY.txt` (`licenses\Engine-THIRD-PARTY.txt`). The test's stand-in
  `windows.h` (`tests/menu/shim/`) is from the same project, MIT too.
- **ViceHook** (https://github.com/0x000NULL/vicehook), Copyright (c) 2026 Ethan Aldrich, MIT License. Since 1.3.3 the
  release carries its official Windows build, unchanged and checked against its published SHA-256 (the `vicehook\` folder,
  with its licence as `ViceHook-LICENSE.txt`), which install.bat and update.bat put in when a player has none or an older
  one. Its SDK (headers and export list,
  `menu/sdk/vicehook/`) is compiled against; its licence is `licenses\ViceHook-LICENSE.txt`.
- **GTA VI NativeDB** names in ViceHook's SDK (`natives.h`), Creative Commons Attribution 4.0 (CC BY 4.0,
  https://creativecommons.org/licenses/by/4.0/): `licenses\NativeDB-LICENSE.txt`.
- **Sora** (the lettering of the menu and the app, `menu/assets/`), Copyright 2019 The Sora Project Authors
  (https://github.com/sora-xor/sora-font), SIL Open Font License 1.1: `licenses\Sora-OFL.txt`.
- **Onest** (the lettering in Russian, `menu/assets/`), Copyright 2021 The Onest Project Authors (https://github.com/googlefonts/onest), SIL Open Font License 1.1:
  `licenses\Onest-OFL.txt`.
- **Pillow** (draws the app's window), Copyright 1997-2011 Secret Labs AB, 1995-2011 Fredrik Lundh and contributors, 2010 Jeffrey A. Clark and
  contributors (https://github.com/python-pillow/Pillow), MIT-CMU License: `licenses\Pillow-LICENSE.txt`.
- **Python** and **Tcl/Tk** (in SolaceVI.exe, made with PyInstaller): PSF License Agreement and the Tcl/Tk
  licence. PyInstaller's bootloader is GPL with an exception that allows shipping programs built with it under any
  licence.

## Not affiliated

SolaceVI is an independent, free, fan-made tool. It is not made, endorsed or supported by Rockstar Games,
Take-Two Interactive, Microsoft or the makers of any emulator. It contains no game code, game files or emulator, and
it works only in story mode. All trademarks belong to their owners.
