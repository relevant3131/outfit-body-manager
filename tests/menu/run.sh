#!/bin/sh
# Builds the in-game menu (menu/src and menu/engine) for Linux against a stand-in ViceHook and game, and runs
# tests/menu/menu_test.cpp. Needs g++ (C++17).   Usage: tests/menu/run.sh [work folder]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=${1:-"$ROOT/build/menu-test"}
mkdir -p "$WORK/obj"
INC="-I$ROOT/tests/menu/shim-extra -I$ROOT/tests/menu/shim -I$ROOT/menu/sdk/vicehook/inc -I$ROOT/menu/engine/src -I$ROOT/menu/src"
FLAGS="-std=c++17 -O1 -DOBM_TEST -DOBM_COMPILE_CHECK"
# the engine (the engine's code, as it is): its own warnings aren't ours to fix
ls "$ROOT"/menu/engine/src/*.cpp | xargs -P "$(nproc)" -I{} sh -c 'g++ '"$FLAGS"' -w '"$INC"' -c "{}" -o "$0/obj/$(basename "{}" .cpp).o"' "$WORK"
# ours: warnings on
for f in "$ROOT"/menu/src/*.cpp; do
  g++ $FLAGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-class-memaccess $INC -c "$f" -o "$WORK/obj/menu_$(basename "$f" .cpp).o"
done
g++ $FLAGS -Wall -Wno-class-memaccess $INC "$ROOT/tests/menu/menu_test.cpp" "$WORK"/obj/*.o -o "$WORK/menu_test" -lpthread
rm -rf "$WORK/run" && mkdir -p "$WORK/run/mods"
OBM_TEST_ROOT="$WORK/run/" "$WORK/menu_test"
