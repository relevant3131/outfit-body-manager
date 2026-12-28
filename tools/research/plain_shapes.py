#!/usr/bin/env python3
"""Makes menu/engine/src/plain_shapes.inc: the pieces that are only the shape other pieces are made on, and gives a list the colored ones
where it has none.

    python3 -I tools/research/plain_shapes.py <ped_kits.tsv> [--write]

The game keeps a garment in steps: its shape, that with a fabric, that with colors. A step before the last is no garment by itself: put
on in its own plain version it's black, with no fabric to see (2.0.0 beta 18, seen in the studio). It's one of those when other pieces are
made on it, it's one of the first two steps, and the kits that have it are no more than the ones that have a piece made on it: so nobody
wears it by itself. A shape that comes with a version of its own (a pack that isn't the plain one) has its colors from that and stays.

ped_kits.tsv: shyncf-source/gta6-runtime-hashes, read from the game's own kit files. Research only: nothing of it is in this repository
but the pieces' own numbers, which are the game's.
The menu's rows for them stay in wardrobe_catalog.inc, so a save, a favorite or a piece on somebody keeps its name and goes on as ever;
wardrobe.cpp leaves them out of what it lists, studio_list.py out of the studio. Run before studio_list.py and studio_sections.py.
"""
import os, re, sys
from collections import defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
INC, OUT = os.path.join(ROOT, "menu/engine/src/wardrobe_catalog.inc"), os.path.join(ROOT, "menu/engine/src/plain_shapes.inc")
KITS = [a for a in sys.argv[1:] if not a.startswith("--")][0]
MARK, BASE = " // colored", 0x44E21C90

# ---- the game's pieces -----------------------------------------------------------------------------------------------------
place, base, worn, made = set(), {}, {}, defaultdict(list)
lines = open(KITS, encoding="utf8").read().splitlines()
head = lines[0].split("\t")
for l in lines[1:]:
    r = dict(zip(head, l.split("\t")))
    i = int(r["hash"], 16)
    place.add(i); worn[i] = int(r["ped_models"] or 0)
    if r["base_hash"]: base[i] = int(r["base_hash"], 16); made[base[i]].append(i)
def step(i, n=0): return n if i not in base or n > 8 else step(base[i], n + 1)
shapes = {i for i in made if i in place and step(i) <= 1 and worn[i] <= sum(worn[c] for c in made[i])}
def versions(i):  # everything made on it that isn't a shape itself
    out, todo = [], [i]
    while todo:
        for c in made.get(todo.pop(), []): todo.append(c); out.append(c)
    return [c for c in out if c not in shapes]

# ---- our lists -------------------------------------------------------------------------------------------------------------
src = open(INC, encoding="utf8").read()
src = re.sub(r"[^\n]*" + re.escape(MARK) + r"\n", "", src)  # an earlier run's
def span(name): i = src.index(name); j = src.index("{\n", i) + 2; return j, src.index("\n};", j) + 1
num = lambda s: int(re.sub("[uUlL]+$", "", s.strip()), 0)
def rows(name): a, b = span(name); return [[num(c) for c in r.split(",")] for r in re.findall(r"^    \{([^{}]*)\}", src[a:b], re.M)]
def strings(): a, b = span("kStr[]"); return re.findall(r'^    "((?:[^"\\]|\\.)*)",', src[a:b], re.M)
strs, shop, extras = strings(), {r[0] for r in rows("kItems[]")}, rows("kExtras[]")
plain = lambda e: e[6] == 4 and e[0] in shapes and e[1] in (0, BASE)
ours = sorted(shapes & ({e[0] for e in extras if e[6] == 4}))
assert not shapes & shop & set(ours), "a shop sells one"

# ---- a shape none of whose colored ones is listed: those, in its place -----------------------------------------------------
seen = {e[0] for e in extras if not plain(e)} | shop
names = defaultdict(set)
for e in extras: names[e[3], e[5]].add(strs[e[4]])
added, texts = {}, []
for e in filter(plain, extras):
    v = versions(e[0])
    if e[0] in seen or any(c in seen for c in v): continue
    was, n, new = re.sub(r",? ?style \d+$", "", strs[e[4]]), 0, []
    names[e[3], e[5]].discard(strs[e[4]])
    for c in sorted(v):
        style = strs[e[4]]
        while style in names[e[3], e[5]]: n += 1; style = (was + ", " if was else "") + "style %d" % n
        names[e[3], e[5]].add(style)
        if style not in strs: strs.append(style); texts.append(style)
        new.append("    {0x%08Xu, 0x%08Xu, %d, %d, %d, %d, 4},%s\n" % (c, BASE, e[2], e[3], strs.index(style), e[5], MARK))
    added[e[0]] = new; seen.update(v)
a, b = span("kExtras[]")
body = "".join(l + "".join(added.pop(int(m[1], 16), [])) if (m := re.match(r"    \{0x([0-9A-F]{8})u, 0x(?:44E21C90|0+)u?,", l)) else l for l in src[a:b].splitlines(True))
assert not added
src = src[:a] + body + src[b:]
a, b = span("kStr[]")
src = src[:b] + "".join('    "%s",%s\n' % (t, MARK) for t in texts) + src[b:]
hidden = [e for e in extras if plain(e)]
print("shapes in our lists", len(ours), "| rows of the menu left out", len(hidden), "of", len(extras), "| colored rows added", body.count(MARK), "| texts", texts)
if "--write" in sys.argv:
    with open(OUT, "w", encoding="utf8") as f:
        f.write("// Pieces that are only the shape other pieces are made on: black and without a fabric by themselves (tools/research/plain_shapes.py). Sorted.\n"
                "static const uint32_t kPlainShapes[] = {\n")
        for i in range(0, len(ours), 12): f.write("    " + " ".join("0x%08Xu," % x for x in ours[i:i + 12]) + "\n")
        f.write("};\n")
    open(INC, "w", encoding="utf8").write(src)
