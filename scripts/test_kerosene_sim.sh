#!/bin/sh
# Runs the Kerosene patch's and the add-on's tests in Kerosene's own simulator (Linux, g++):
#   - Kerosene at kerosene/PIN with the services patch, built for the simulator;
#   - its services run (KEROSENE_SIM_SERVICES): 4 checks of the new services through the add-on API;
#   - the add-on loaded as built (KEROSENE_SIM_OUTFITMGR): the quick menu with keyboard and pad, body types end to end,
#     files from the app showing up, the outfit side's refusals.
# Usage: scripts/test_kerosene_sim.sh [work folder]     (needs git, g++, python3)
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${1:-"$ROOT/build/sim"}
COMMIT=$(sed -n 's/^COMMIT=//p' "$ROOT/kerosene/PIN")
mkdir -p "$WORK"
cd "$WORK"
[ -d Kerosene/.git ] || git clone --quiet https://github.com/ACDevkit/Kerosene.git Kerosene
[ -d vicehook/.git ] || git clone --quiet --depth 1 https://github.com/0x000NULL/vicehook.git vicehook
git -C Kerosene checkout --quiet --force "$COMMIT"
git -C Kerosene clean -fdq
git -C Kerosene -c user.name=ci -c user.email=ci@localhost am --quiet "$ROOT/kerosene/0001-addon-services-for-outfits-and-body-shape.patch"
git -C Kerosene apply "$ROOT/tests/kerosene-sim-harness.patch"
cp "$ROOT/tests/outfitmanager_sim_test.cpp" Kerosene/tests/sim/
# the name lists the simulator reads (Kerosene's own data, as tools/_gen_default_lists.py has them)
python3 - "$WORK/Kerosene" <<'PY'
import ast, re, sys
k = sys.argv[1]
src = open(k + "/tools/_gen_default_lists.py").read()
V = ast.literal_eval(re.search(r"V = (\{.*?\n\})", src, re.S).group(1))
open("/tmp/veh_names.txt", "w").write("\n".join(sorted({n for v in V.values() for n in v.split()})) + "\n")
peds = [l.split("|")[1] for l in open(k + "/data/peds.txt", encoding="utf-8") if "|" in l and not l.startswith("#")]
open(k + "/../kits.txt", "w").write("\n".join(peds) + "\n")
PY
cd Kerosene/tests/sim
python3 gen_native_db.py ../../../vicehook/data/natives-1794606036.json
mkdir -p "$WORK/obj"
ls ../../src/*.cpp | xargs -P "$(nproc)" -I{} sh -c 'g++ -std=c++17 -O1 -w -Ishim -I../../sdk/vicehook/inc -I../../src -I../../include -c {} -o "$0/obj/$(basename {} .cpp).o"' "$WORK"
g++ -std=c++17 -O1 -w -Ishim -I../../sdk/vicehook/inc -I../../src -I../../include sim.cpp training_test.cpp hashspawn_test.cpp \
  addons_test.cpp bodyshape_test.cpp dump_test.cpp workshop_test.cpp hud_test.cpp input_test.cpp events_test.cpp apitest_test.cpp \
  services_test.cpp theme_test.cpp outfitmanager_sim_test.cpp "$WORK"/obj/*.o -o sim -ldl
g++ -std=c++17 -O1 -Wall -Wextra -Wno-missing-field-initializers -shared -fPIC -I"$ROOT/addon" "$ROOT/addon/OutfitManager.cpp" -o "$WORK/libOutfitManager.so"
fail=0
for run in SERVICES OUTFITMGR; do
  dir="$WORK/run-$run"
  rm -rf "$dir" && mkdir -p "$dir/mods/Kerosene" && cp -r ../../data/. "$dir/mods/Kerosene/"
  echo "== KEROSENE_SIM_$run"
  if env OUTFITMANAGER_SO="$WORK/libOutfitManager.so" KEROSENE_SIM_KITS="$WORK/kits.txt" KEROSENE_SIM_ROOT="$dir/" "KEROSENE_SIM_$run=1" ./sim > "$dir.log" 2>&1; then
    tail -n 1 "$dir.log"
  else
    grep -E "FAIL" "$dir.log" || true; tail -n 1 "$dir.log"; fail=1
  fi
done
exit $fail
