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
# 1.2.0: the clothing picture the test saved decodes as a PNG to the very pixels it was made from
python3 - "$WORK/run/picture.png" "$WORK/run/picture.rgb" <<'PY'
import sys, zlib, struct
d = open(sys.argv[1], 'rb').read(); want = open(sys.argv[2], 'rb').read()
assert d[:8] == b'\x89PNG\r\n\x1a\n'
i, idat, w = 8, b'', 0
while i < len(d):
    n, = struct.unpack('>I', d[i:i+4]); t = d[i+4:i+8]; body = d[i+8:i+8+n]
    assert zlib.crc32(t + body) & 0xffffffff == struct.unpack('>I', d[i+8+n:i+12+n])[0], 'crc'
    if t == b'IHDR': w, h = struct.unpack('>II', body[:8])
    if t == b'IDAT': idat += body
    i += 12 + n
raw = zlib.decompress(idat); st = w * 3; out = bytearray(); prev = bytearray(st)
for y in range(h):
    f = raw[y*(st+1)]; row = bytearray(raw[y*(st+1)+1:(y+1)*(st+1)])
    for x in range(st):
        a = row[x-3] if x >= 3 else 0; b = prev[x]; c = prev[x-3] if x >= 3 else 0
        if f == 1: row[x] = (row[x] + a) & 255
        elif f == 2: row[x] = (row[x] + b) & 255
        elif f == 3: row[x] = (row[x] + (a + b) // 2) & 255
        elif f == 4:
            p = a + b - c; pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
            row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
    out += row; prev = row
assert bytes(out) == want, 'pixels differ'
print('  ok    the clothing picture PNG decodes to its pixels (%dx%d, %d bytes)' % (w, h, len(d)))
PY
