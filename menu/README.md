# The in-game menu (OutfitBodyManager.asi)

A ViceHook plugin: it needs `ViceHook.dll` in the mods folder and nothing else.

| Folder | What's in it |
| --- | --- |
| `src/main.cpp` | The plugin: DllMain, the menu's pages (Home, My Characters, My Outfits, Wardrobe, Body Shape, Restore Character, Settings), the frame loop |
| `src/omui.cpp`, `omui.h` | The menu itself: its look, keyboard / mouse / pad input, the open key (F3) and pad combo (R3 + d-pad Left), the name box, the yes / no card, notifications. Implements the page API the engine builds its pages with |
| `src/library.cpp` | My Outfits and My Characters (body types included): the shared library with the desktop app (`mods\OutfitBodyManager\library`) |
| `src/groups.cpp` | The title bars: which rows of each page stand under which one. A bar is drawn over the group's first row and is never a row itself |
| `src/instance.cpp` | One running copy per game: a second one, loaded by a launcher or from another folder, waits and does nothing |
| `src/cutouts.cpp` | Answers for the features the engine asks about but the tool doesn't carry |
| `engine/` | The wardrobe, Body Shape and Restore Character engine (MIT): see [engine/README.md](engine/README.md) |
| `sdk/vicehook/` | ViceHook 0.20.0's SDK (headers and export list, MIT) |

Build on Windows: `build.bat` from a "x64 Native Tools Command Prompt for VS 2022" (the release script runs it).
Test on Linux: `tests/menu/run.sh` builds it against a stand-in ViceHook and game and runs the menu.
