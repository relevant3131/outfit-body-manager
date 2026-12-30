#!/bin/sh
# Builds the in-game menu (menu/src and menu/engine) for Linux against a stand-in ViceHook and game, and runs
# tests/menu/menu_test.cpp, then loads the menu twice in one game (tests/menu/two_copies.cpp, 1.3.9). Needs g++ (C++17).   Usage: tests/menu/run.sh [work folder]
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=${1:-"$ROOT/build/menu-test"}
mkdir -p "$WORK/obj"
INC="-I$ROOT/tests/menu/shim-extra -I$ROOT/tests/menu/shim -I$ROOT/menu/sdk/vicehook/inc -I$ROOT/menu/engine/src -I$ROOT/menu/src"
FLAGS="-std=c++17 -O1 -fPIC -fno-gnu-unique -DSVI_TEST -DSVI_COMPILE_CHECK -DSVI_CLOTHES_SCAN=1"
# the engine (the engine's code, as it is): its own warnings aren't ours to fix
ls "$ROOT"/menu/engine/src/*.cpp | xargs -P "$(nproc)" -I{} sh -c 'g++ '"$FLAGS"' -w '"$INC"' -c "{}" -o "$0/obj/$(basename "{}" .cpp).o"' "$WORK"
# ours: warnings on
for f in "$ROOT"/menu/src/*.cpp; do
  g++ $FLAGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-class-memaccess $INC -c "$f" -o "$WORK/obj/menu_$(basename "$f" .cpp).o"
done
g++ $FLAGS -Wall -Wno-class-memaccess $INC "$ROOT/tests/menu/menu_test.cpp" "$WORK"/obj/*.o -o "$WORK/menu_test" -lpthread
SVI_LANGUAGES=$(ls "$ROOT"/languages/*.po)  # the ones built into the menu
export SVI_LANGUAGES
rm -rf "$WORK/run" && mkdir -p "$WORK/run/mods"
SVI_TEST_ROOT="$WORK/run/" "$WORK/menu_test"
# 2.0.0 beta 4: Lock Controls' few bytes of machine code, run with Windows' calling convention
g++ -std=c++17 -O2 -Wall "-I$ROOT/menu/engine/src" "$ROOT/tests/menu/lock_stub_test.cpp" -o "$WORK/lock_stub_test"
"$WORK/lock_stub_test"
python3 "$ROOT/tests/menu/codes.py" "$WORK/run/people-saves"
# the menu as a library, loaded from separate files, so each copy has its own memory (as two loaded plugins have)
g++ -shared -Wl,-Bsymbolic "$WORK"/obj/*.o -o "$WORK/copy1.so" -lpthread
for n in 2 3 4; do cp "$WORK/copy1.so" "$WORK/copy$n.so"; done
g++ $FLAGS -Wall $INC -rdynamic "$ROOT/tests/menu/two_copies.cpp" -o "$WORK/two_copies" -ldl
rm -rf "$WORK/run2"
SVI_TEST_ROOT="$WORK/run2/" "$WORK/two_copies" "$WORK/copy1.so" "$WORK/copy2.so" "$WORK/copy3.so" "$WORK/copy4.so"
