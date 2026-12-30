#!/bin/sh
# Builds OutfitBodyManager.asi for Windows from Linux: clang-cl and lld-link (LLVM 17 or newer) with Microsoft's C++
# library and Windows SDK from xwin (downloading those means accepting Microsoft's license terms):
#   xwin --accept-license --arch x86_64 --manifest-version 16 splat --output ~/.xwin
# The release itself is built on Windows by scripts/build_release.ps1 (menu/build.bat); this is for working on the menu.
#   XWIN=<xwin splat>  LLVM=<folder with clang, lld-link, llvm-rc, llvm-lib>  scripts/build_asi_linux.sh [out folder]
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-"$ROOT/build/asi"}
XWIN=${XWIN:-$HOME/.xwin}
LLVM=${LLVM:-/usr/lib/llvm-19/bin}
W=$OUT/work
mkdir -p "$W/obj"
[ -x "$W/bin/clang-cl" ] || { mkdir -p "$W/bin"; ln -sf "$LLVM/clang" "$W/bin/clang-cl"; for t in lld-link llvm-rc llvm-lib; do ln -sf "$LLVM/$t" "$W/bin/$t"; done; }
PATH="$W/bin:$PATH"
SDK_VER=$(ls "$XWIN/sdk/include" | grep '^10\.' | sort | tail -n 1)
SDKI="$XWIN/sdk/include/$SDK_VER"; SDKL="$XWIN/sdk/lib/$SDK_VER"; [ -d "$SDKL" ] || SDKL="$XWIN/sdk/lib"
CL="clang-cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /nologo /std:c++17 /O2 /EHsc /MT /Brepro /utf-8 /D_CRT_SECURE_NO_WARNINGS -imsvc $XWIN/crt/include -imsvc $SDKI/ucrt -imsvc $SDKI/um -imsvc $SDKI/shared -Wno-microsoft-include -Wno-pragma-pack -Wno-nonportable-include-path -Wno-unknown-pragmas"
M=$ROOT/menu
llvm-lib /nologo /machine:x64 /def:"$M/sdk/vicehook/ViceHook.def" /out:"$W/ViceHook.lib"
N=600; echo "// The languages, one line a file. Written by the build." > "$M/src/languages.rc"  # as menu/build.bat does it
for f in "$ROOT"/languages/*.po; do echo "$N RCDATA \"../../languages/$(basename "$f")\"" >> "$M/src/languages.rc"; N=$((N + 1)); done
llvm-rc /nologo /I "$SDKI/um" /I "$SDKI/shared" /I "$XWIN/crt/include" /I "$M/src" /FO "$W/OutfitBodyManager.res" "$M/src/OutfitBodyManager.rc"
for f in "$M"/src/*.cpp "$M"/engine/src/*.cpp; do
  $CL -w /I"$M/sdk/vicehook/inc" /I"$M/engine/src" /I"$M/src" /c "$f" /Fo"$W/obj/$(basename "$(dirname "$(dirname "$f")")")_$(basename "$f" .cpp).obj"
done
lld-link /nologo /dll /machine:x64 /Brepro /libpath:"$XWIN/crt/lib/x86_64" /libpath:"$SDKL/ucrt/x86_64" /libpath:"$SDKL/um/x86_64" \
  /libpath:"$W" ViceHook.lib user32.lib gdi32.lib /out:"$OUT/OutfitBodyManager.asi" "$W"/obj/*.obj "$W/OutfitBodyManager.res"
rm -f "$OUT"/*.lib "$OUT"/*.exp
echo "Built $OUT/OutfitBodyManager.asi"
