#!/bin/sh
# Builds Kerosene.asi (with the services patch) and OutfitManager.asi for Windows from Linux: clang-cl and lld-link
# (LLVM 19: Visual Studio 2022's C++ library wants clang 19 or newer) with Microsoft's C++ library and Windows SDK from
# xwin (downloading those means accepting Microsoft's license terms):
#   xwin --accept-license --arch x86_64 --manifest-version 17 --sdk-version 10.0.22621 splat --output ~/.xwin17
# The release itself is built on Windows by scripts/build_release.ps1; this is for working on the .asi files.
#   XWIN=<xwin splat>  LLVM=<folder with clang-cl, lld-link, llvm-rc, llvm-lib>  scripts/build_asi_linux.sh [out folder]
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-"$ROOT/build/asi"}
XWIN=${XWIN:-$HOME/.xwin17}
LLVM=${LLVM:-/usr/lib/llvm-19/bin}
W=$OUT/work
mkdir -p "$W"
[ -x "$W/bin/clang-cl" ] || { mkdir -p "$W/bin"; ln -sf "$LLVM/clang" "$W/bin/clang-cl"; for t in lld-link llvm-rc llvm-lib; do ln -sf "$LLVM/$t" "$W/bin/$t"; done; }
PATH="$W/bin:$PATH"
SDK_VER=$(ls "$XWIN/sdk/include" | grep '^10\.' | sort | tail -n 1)
SDKI="$XWIN/sdk/include/$SDK_VER"; SDKL="$XWIN/sdk/lib/$SDK_VER"; [ -d "$SDKL" ] || SDKL="$XWIN/sdk/lib"
CL="clang-cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /nologo /O2 /MT /Brepro /utf-8 -imsvc $XWIN/crt/include -imsvc $SDKI/ucrt -imsvc $SDKI/um -imsvc $SDKI/shared -Wno-microsoft-include -Wno-pragma-pack -Wno-nonportable-include-path -Wno-unknown-pragmas"
LINK="lld-link /nologo /dll /machine:x64 /Brepro /libpath:$XWIN/crt/lib/x86_64 /libpath:$SDKL/ucrt/x86_64 /libpath:$SDKL/um/x86_64"

# Kerosene at kerosene/PIN with the patch, built the way its build.bat does
COMMIT=$(sed -n 's/^COMMIT=//p' "$ROOT/kerosene/PIN")
K=$W/Kerosene
[ -d "$K/.git" ] || git clone --quiet https://github.com/ACDevkit/Kerosene.git "$K"
git -C "$K" checkout --quiet --force "$COMMIT" && git -C "$K" clean -fdq
git -C "$K" -c user.name=build -c user.email=build@localhost am --quiet "$ROOT/kerosene/0001-addon-services-for-outfits-and-body-shape.patch"
SH=$W/safetyhook-0.7.0
if [ ! -f "$SH/safetyhook.cpp" ]; then
  curl -sSL -o "$W/sh.zip" https://github.com/cursey/safetyhook/releases/download/v0.7.0/safetyhook-amalgamated-zydis.zip
  echo "505d4c07ec1c5b94a17f3906ca86afbe1264e738d8becaa244866694c6200c2c  $W/sh.zip" | sha256sum -c -
  unzip -q -o "$W/sh.zip" -d "$SH"
fi
make -C "$K" -j"$(nproc)" XWIN="$XWIN" CLANG_CL="$W/bin/clang-cl" LLD_LINK="$W/bin/lld-link" LLVM_RC="$W/bin/llvm-rc" LLVM_LIB="$W/bin/llvm-lib" \
  build-linux/Kerosene.res build-linux/ViceHook.lib $(cd "$K" && ls src/*.cpp | sed 's#src/\(.*\)\.cpp#build-linux/obj/\1.obj#') >/dev/null
[ -f "$SH/Zydis.obj" ] || $CL /TC /c -w /I"$SH" /Fo"$SH/Zydis.obj" "$SH/Zydis.c"
[ -f "$SH/safetyhook.obj" ] || $CL /std:c++latest /EHsc /D_CRT_SECURE_NO_WARNINGS -w /c /I"$SH" /Fo"$SH/safetyhook.obj" "$SH/safetyhook.cpp"
$CL /std:c++latest /EHsc /D_CRT_SECURE_NO_WARNINGS -w /c /I"$SH" /I"$K/sdk/vicehook/inc" /I"$K/src" /Fo"$W/vehicle_audio.obj" "$K/src/drivetrain/vehicle_audio.cpp"
$LINK /libpath:"$K/build-linux" ViceHook.lib user32.lib gdi32.lib /out:"$OUT/Kerosene.asi" "$K"/build-linux/obj/*.obj "$SH/safetyhook.obj" "$SH/Zydis.obj" "$W/vehicle_audio.obj" "$K/build-linux/Kerosene.res"

# OutfitManager.asi
llvm-rc /nologo /I "$SDKI/um" /I "$SDKI/shared" /I "$XWIN/crt/include" /I "$ROOT/addon" /FO "$W/OutfitManager.res" "$ROOT/addon/OutfitManager.rc"
$CL /std:c++17 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS -Wno-missing-field-initializers /I"$ROOT/addon" /c "$ROOT/addon/OutfitManager.cpp" /Fo"$W/OutfitManager.obj"
$LINK kernel32.lib /out:"$OUT/OutfitManager.asi" "$W/OutfitManager.obj" "$W/OutfitManager.res"
rm -f "$OUT"/*.lib "$OUT"/*.exp
grep -a -q "kerosene.bodyshape.set" "$OUT/Kerosene.asi" && echo "Built $OUT/Kerosene.asi (with the services) and $OUT/OutfitManager.asi"
