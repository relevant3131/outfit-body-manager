#!/usr/bin/env bash
# Outfit & Body Manager on Linux (1.3.5): for runners that run under Wine or Proton (PengVIn's run.sh, victory-bogdy,
# Vodka, larp and the rest). It finds the mods folders in your Wine and Proton prefixes and beside the runner programs
# in your home folder, and puts the in-game menu in the one you pick. A runner built as a Linux program (PengVIn's
# native pengvin) can't load this Windows menu: it says so.
#   ./install.sh                         pick from the list
#   ./install.sh --mods-folder <folder>  that folder, no questions
#   ./install.sh --vicehook              also the ViceHook that comes with this download, where there's none
#   ./install.sh --list                  only list what it finds
here="$(cd "$(dirname "$0")" && pwd)"
if ! command -v python3 >/dev/null 2>&1; then
  echo "This needs python3 (most Linux systems and SteamOS have it). Or copy OutfitBodyManager.asi into your runner's"
  echo "mods folder yourself: see LINUX.txt."
  exit 1
fi
exec python3 "$here/runners.py" "$@"
