# Third-party software

Outfit & Body Manager ships and builds on the projects below. Every one of them allows redistribution, including in
modified form, as long as its copyright notice and licence travel with it. The licence texts are in the `licenses\`
folder of every release.

- **Kerosene** (https://github.com/ACDevkit/Kerosene), Copyright (c) 2026 ACDevkit and the Kerosene contributors,
  MIT License. Its official release is included unchanged in `kerosene\`, with its licence and third-party notices in
  `licenses\`. `Kerosene.asi` in the tool's folder is Kerosene built from its source (the commit in `kerosene/PIN` of
  this repository) with `kerosene/0001-addon-services-for-outfits-and-body-shape.patch` applied; that patch is
  MIT licensed like Kerosene. It is a modified build: report problems with it here, not to the Kerosene project.
- **kerosene_addon.h** (`addon/`), Kerosene's add-on API header, MIT License (as above).
- **ViceHook** (https://github.com/0x000NULL/vicehook), Copyright (c) 2026 Ethan Aldrich, MIT License. Built into
  Kerosene and shipped inside Kerosene's release: see `licenses\ViceHook-LICENSE.txt` and
  `licenses\ViceHook-NOTICE.md`, which go with the binaries as that notice asks.
- **GTA VI NativeDB** data compiled into Kerosene and ViceHook, Creative Commons Attribution 4.0 (CC BY 4.0,
  https://creativecommons.org/licenses/by/4.0/): attribution and source in `licenses\THIRD-PARTY.txt` and
  `licenses\ViceHook-NOTICE.md`.
- **SDL3** (https://libsdl.org), in Kerosene's larp package, zlib License: `licenses\SDL3-LICENSE.txt`.
- **SafetyHook** (https://github.com/cursey/safetyhook), Boost Software License 1.0, with **Zydis** and **Zycore**
  (MIT), compiled into Kerosene: licence texts in `licenses\THIRD-PARTY.txt`.
- **Python** and **Tcl/Tk** (in OutfitBodyManager.exe, made with PyInstaller): PSF License Agreement and the Tcl/Tk
  licence. PyInstaller's bootloader is GPL with an exception that allows shipping programs built with it under any
  licence.

## Not affiliated

Outfit & Body Manager is an independent, free, fan-made tool. It is not made, endorsed or supported by Rockstar Games,
Take-Two Interactive, Microsoft or the makers of any emulator. It contains no game code, game files or emulator, and
it works only in story mode. All trademarks belong to their owners.
