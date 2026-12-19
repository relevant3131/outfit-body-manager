# Third-party software

Outfit & Body Manager ships and builds on:

- **Kerosene** (https://github.com/ACDevkit/Kerosene), Copyright (c) 2026 ACDevkit and the Kerosene contributors,
  MIT License. Its official release is included unchanged in `kerosene\`, with its licence and third-party notices in
  `licenses\`. `Kerosene.asi` in the tool's folder is Kerosene built from its source (the commit in `kerosene/PIN` of
  this repository) with `kerosene/0001-addon-services-for-outfits-and-body-shape.patch` applied; that patch is
  MIT licensed like Kerosene.
- **kerosene_addon.h** (`addon/`), Kerosene's add-on API header, MIT License (as above).
- **ViceHook** (https://github.com/0x000NULL/vicehook), shipped inside Kerosene's release: see
  `licenses\ViceHook-LICENSE.txt` and `licenses\ViceHook-NOTICE.md`.
- **Python** and **Tcl/Tk** (in OutfitBodyManager.exe, made with PyInstaller): PSF License Agreement and the Tcl/Tk
  licence.
