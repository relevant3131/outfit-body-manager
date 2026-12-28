#!/usr/bin/env python3
"""Makes tools/research/studio_more.tsv: pieces of clothing of the game that are in no list of ours.

    python3 -I tools/research/studio_more.py <ped_kits.tsv> <list.bin> [--write]

list.bin: see studio_list.py; what's in there is in our lists already.
ped_kits.tsv: shyncf-source/gta6-runtime-hashes; the pieces the game's people have, and which piece each is a version of. One that's a version
of a piece in wardrobe_catalog.inc is called the same, with a number after it, goes in the same list and is for the same lead. The rest stay
out: nothing says what they are. studio_list.py and studio_sections.py read what this writes; run them after it.
"""
import os, re, struct, sys, zlib
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "studio_more.tsv")
src = open(os.path.join(HERE, "../../menu/engine/src/wardrobe_catalog.inc"), encoding="utf8").read()
def block(name):
    i = src.index(name)
    return src[src.index("{\n", i) + 2:src.index("\n};", i)]
num = lambda s: int(re.sub("[uUlL]+$", "", s.strip()), 0)
rows = lambda name: [[num(c) for c in r.split(",")] for r in re.findall(r"^    \{([^{}]*)\}", block(name), re.M)]
cats = [(m[0], int(m[1])) for m in re.findall(r'\{"([^"]+)", (\d)', block("kCats[]"))]
strs = [s.replace('\\"', '"') for s in re.findall(r'^    "((?:[^"\\]|\\.)*)",', block("kStr[]"), re.M)]
shop = {r[0]: r for r in rows("kItems[]")}
extra = {}
for e in rows("kExtras[]"): extra.setdefault(e[0], e)
raw = zlib.decompress(open(sys.argv[2], "rb").read()[4:])
n = struct.unpack("<I", raw[:4])[0]
theirs = {raw[20 + i] | raw[20 + n + i] << 8 | raw[20 + 2 * n + i] << 16 | raw[20 + 3 * n + i] << 24 for i in range(n)}
known = theirs | {int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{8})u", src)}  # under another number too
kits = [(l.split("\t") + [""] * 7)[:7] for l in open(sys.argv[1], encoding="utf8").read().splitlines()[1:]]
kits = [k for k in kits if re.fullmatch("[0-9A-F]{8}", k[0])]
base = {int(k[0], 16): int(k[4], 16) for k in kits if re.fullmatch("[0-9A-F]{8}", k[4])}
out = []
for k in kits:
    item = b = int(k[0], 16)
    if item in known: continue
    been = set()
    while b in base and b not in been and b not in shop: been.add(b); b = base[b]
    r, e = shop.get(b), extra.get(b)
    if r: cat, name, lead = r[1], strs[r[2]], r[4]
    elif e and e[2] >= 0: cat, name, lead = e[2], re.sub(r" \d+$", "", strs[e[3]]), e[5]
    else: continue
    if cats[cat][1] == 0: out += [(l, cats[cat][0], name, item) for l in ((lead,) if lead else (1, 2))]
out.sort()
n, many = Counter(), Counter(o[:3] for o in out)
lines = ["# Made by studio_more.py. piece, 1 Jason or 2 Lucia, the menu's list, its name, which one of it"]
for o in out:
    n[o[:3]] += 1
    lines.append("%08X\t%d\t%s\t%s\tStyle%s" % (o[3], o[0], o[1], o[2], " %d" % n[o[:3]] if many[o[:3]] > 1 else ""))
print(len(out), "pieces,", len({o[3] for o in out}), "different ones")
if "--write" in sys.argv: open(OUT, "w", encoding="utf8", newline="\n").write("\n".join(lines) + "\n")
