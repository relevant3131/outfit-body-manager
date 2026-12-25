#!/usr/bin/env python3
"""Adds every other piece the game's people wear to wardrobe_catalog.inc: the colors and versions of clothes, makeup, nails and
tattoos that no list of ours has yet.

    python3 -I kit_rows.py <ped_kits.tsv> <always in: ids.h> <DrawableList.ini> <peds.json> <ped_bodies.inc> <wardrobe_catalog.inc>
                           [--names <file>...] [--write]

ped_kits.tsv (shyncf-source/gta6-runtime-hashes, read from the game's own kit files): every piece any ped wears, the place it
goes in and the master piece it is a color or version of. ids.h (FrosttysBots/VicePeds, kitids.h): the pieces the game always
knows; any other is known only while somebody who wears it is loaded. --names: files that say which model a piece is
(VicePeds' kits.json, Kirito1337x/kirito-trainer's clothes-models.txt, lynxnathan/rage-tools-vi's ped-parts-*.json).
Research only: nothing of those files is in this repository, only the pieces' own numbers, which are the game's.

A row needs its body to be known. What a piece's master and its other versions are made for says it (checked on the pieces
known already: 99 in 100 right); one with nothing to go by is left out, and so is one whose family has a child's or another
body's model in it. Clothes get the name of their model, as the rows there are (Sneakers 17, style 9), beside them. Hair, beards,
brows, lashes and body hair aren't added: another version of a style is the same style, its color is a piece of its own.
A piece twice: none, none of kKitAlts' other items, and no master piece beside its own versions unless
five kinds of people wear it. Who wears a new one isn't in the data: wardrobe.cpp looks for them
among the people who wear its other versions (kKitPins) and its model (kKitMaybe, made here).
Run on a file that has these rows (marked), it takes them out first.
"""
import json, os, re, sys
from collections import Counter, defaultdict

args, names, WRITE = [], [], "--write" in sys.argv
into = args
for a in sys.argv[1:]:
    if a == "--names": into = names
    elif a != "--write": into.append(a)
KITS, ALWAYS, MODELS, PEDS, BODIES, INC = args
MARK, BASE, M64 = " // kits", 0x44E21C90, (1 << 64) - 1
NAMES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "piece_names.json")))  # model type -> our name
MOST_MAYBE = 8

def part(s, h=0):
    for c in s.encode():
        h = (h + c) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
    return h
def fin(h):
    h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff
def model_key(s):  # util.cpp, modelKey
    rot = lambda x, r: ((x << r) | (x >> (64 - r))) & M64
    def mix(k):
        k ^= k >> 33; k = k * 0xff51afd7ed558ccd & M64; k ^= k >> 33; k = k * 0xc4ceb9fe1a85ec53 & M64
        return k ^ (k >> 33)
    b = s.lower().encode(); n = len(b); h1 = h2 = 0; c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f
    for i in range(0, n // 16 * 16, 16):
        k1, k2 = int.from_bytes(b[i:i + 8], "little"), int.from_bytes(b[i + 8:i + 16], "little")
        h1 ^= rot(k1 * c1 & M64, 31) * c2 & M64; h1 = ((rot(h1, 27) + h2) * 5 + 0x52dce729) & M64
        h2 ^= rot(k2 * c2 & M64, 33) * c1 & M64; h2 = ((rot(h2, 31) + h1) * 5 + 0x38495ab5) & M64
    t = b[n // 16 * 16:]
    if len(t) > 8: h2 ^= rot(int.from_bytes(t[8:], "little") * c2 & M64, 33) * c1 & M64
    if t: h1 ^= rot(int.from_bytes(t[:8], "little") * c1 & M64, 31) * c2 & M64
    h1 ^= n; h2 ^= n; h1 = (h1 + h2) & M64; h2 = (h2 + h1) & M64
    return (mix(h1) + mix(h2)) & M64

# ---- the menu's lists ----------------------------------------------------------------------------------------------------
src = open(INC, encoding="utf8").read()
if " // scan\n" in src: raise SystemExit("this file has scan_rows.py's rows: run this on one without them, then that again")
src = re.sub(r"[^\n]*" + re.escape(MARK) + r"\n", "", src)  # an earlier run's
def table(name):
    i = src.index(name); j = src.index("{\n", i) + 2
    return j, src.index("\n};", j) + 1
def cells(name):
    a, b = table(name)
    return [[c.strip() for c in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", src[a:b])]
num = lambda s: int(s.rstrip("uUlL"), 16) if s.startswith("0x") else int(s)
strs = re.findall(r'^\s*"((?:[^"\\]|\\.)*)",?', src[slice(*table("kStr[]"))], re.M)
cats = [(c[0], int(c[1])) for c in re.findall(r'\{"([^"]+)", (\d)', src[slice(*table("kCats[]"))])]
cat_no = {n: i for i, (n, g) in enumerate(cats) if n != "Other" or g == 0}
shop = {num(r[0]): (int(r[1]), int(r[4])) for r in cells("kItems[]")}
extras = [[num(c) for c in r[:7]] for r in cells("kExtras[]")]
alts = {num(r[2]) for r in cells("kKitAlts[]")}
have = set(shop) | {e[0] for e in extras} | alts
row_of = {e[0]: e for e in extras}
plain = lambda s: re.sub(r" \d+$", "", s)

# ---- the game's pieces -----------------------------------------------------------------------------------------------------
place, master, worn_by = {}, {}, {}
lines = open(KITS, encoding="utf8").read().splitlines()
head = lines[0].split("\t")
for l in lines[1:]:
    r = dict(zip(head, l.split("\t")))
    i = int(r["hash"], 16)
    if not re.fullmatch("[0-9A-F]{8}", r["category_hash"]): continue  # in more than one place: not a piece of clothing
    place[i] = int(r["category_hash"], 16)
    worn_by[i] = int(r["ped_models"] or 0)
    if r["base_hash"]: master[i] = int(r["base_hash"], 16)
always = {int(x, 16) for x in re.findall(r"0x([0-9A-F]{8})u", open(ALWAYS, encoding="utf8").read())}
family = defaultdict(list)  # master -> its versions
for i, m in master.items(): family[m].append(i)
up = {}
def top(i):  # the whole tree a piece is in
    path = []
    while i in master and i not in up and i not in path: path.append(i); i = master[i]
    t = up.get(i, i)
    for p in path: up[p] = t
    return t

# ---- which model a piece is ------------------------------------------------------------------------------------------------
STEM = re.compile(r"^(?:garment_)?(?:s01_)?(?:cs_[a-z]+_|player_story000_\d\d_)?([a-z]+)_([fm][a-z]\d)_(\d{3})(?:_|$)")
model = {}  # piece -> (type, fit, number)
for f in names:
    t = open(f, encoding="utf8", errors="replace").read()
    if f.endswith(".txt"):
        pairs = [(h, l.split()[0]) for l in t.splitlines() if l.strip() and l[0] != "#" for h in l.split()[1:]]
    else:
        j = json.loads(t)
        if isinstance(j, list): pairs = [(e["id"][2:], v["refs"][0][1]) for e in j for v in e["variants"][:1] if v["refs"]]
        else: pairs = [(v["item"], p["drawable"]) for p in j.get("set", j).get("parts", []) for v in p["variants"]]
    for h, d in pairs:
        m = STEM.match(d.lower())
        if m and re.fullmatch("[0-9A-Fa-f]{8}", h): model.setdefault(int(h, 16), m.groups())
peds = json.load(open(PEDS))["kits"]
stems = set()
def stem(n):
    m = re.match(r"^((?:.*_)?[a-z]+_[fm][a-z]\d_\d{3})(?:_|$)", n)
    if m: stems.add(m[1])
for l in open(MODELS, encoding="utf8", errors="replace"): stem(l.strip().lower().split("/")[-1])
for k in peds:
    for x in k["slots"].values():
        for p in x["parts"]: stem(p)
by_type = defaultdict(Counter)  # model type -> the places its pieces go in: a name found by chance is seldom in the right one
for i, m in model.items():
    if i in place: by_type[m[0]][place[i]] += 1
wanted = (set(place) | always) - set(model)
for s in sorted(stems):  # low numbers only: a name in a thousand million fits by chance
    m = STEM.match(s)
    if not m: continue
    def found(f):
        if f in wanted and f not in model and (f not in place or by_type[m[1]][place[f]]): model[f] = m.groups()
    for pre in ("garment_", "garment_s01_"):
        h0 = part(pre + s)
        for a in range(10):
            h1 = part("_%03d" % a, h0)
            for b in range(60):
                h2 = part("_%03d" % b, h1); found(fin(h2))
                if not a: found(fin(part("_001", h2)))

# ---- which body it's made for ----------------------------------------------------------------------------------------------
fits = {}
for i in place:
    if i in shop and shop[i][1]: fits[i] = "mr1" if shop[i][1] == 1 else "fr1"
    elif i in row_of and row_of[i][5]: fits[i] = "mr1" if row_of[i][5] == 1 else "fr1"
    if i in model: fits[i] = model[i][1]
near, tree = defaultdict(Counter), defaultdict(Counter)
for i, f in fits.items():
    if i in master: near[master[i]][f] += 1
    if i in family: near[i][f] += 1
    tree[top(i)][f] += 1
OTHER = lambda f: f not in ("fr1", "mr1")
def body(i):  # 1 a man's, 2 a woman's, 0 not known, -1 somebody else's
    if i in fits: return -1 if OTHER(fits[i]) else 1 if fits[i] == "mr1" else 2
    c = near.get(master.get(i, i)) or tree.get(top(i))
    if not c: return 0
    if any(OTHER(f) for f in c) or any(OTHER(f) for f in tree[top(i)]) and len(c) > 1: return -1
    f, n = c.most_common(1)[0]
    return (1 if f == "mr1" else 2) if n >= 0.9 * sum(c.values()) else 0

# ---- which list, and its name ----------------------------------------------------------------------------------------------
list_of, sort_of = defaultdict(Counter), defaultdict(Counter)  # place -> our lists of clothes; -> (list, group, name) under Hair & Body
for i, p in place.items():
    e = row_of.get(i)
    if e and e[6] == 5: sort_of[p][e[2], e[4], plain(strs[e[3]])] += 1
    elif e and e[2] >= 0: list_of[p][e[2]] += 1
    elif i in shop: list_of[p][shop[i][0]] += 1
def joaat(s): return fin(part(s))
for slot, name in (("fingernails", "Fingernails"), ("toenails", "Toenails")): sort_of[joaat(slot)][cat_no["Nails"], name, name] = 1
sort_of[joaat("teethaccs")][cat_no["Grills"], "Grills", "Grills"] = 1
STYLES = {"Hairstyles", "Facial Hair", "Eyebrows", "Lashes", "Body Hair"}  # another version of one is the same style
by_name = defaultdict(set)  # our name -> model types
for t, n in NAMES.items(): by_name[n].add(t)
def named(m): return "%s %d" % (NAMES[m[0]], int(m[2]) + 1) if m[0] in NAMES else None
label_near, label_tree = defaultdict(Counter), defaultdict(Counter)
for i in place:
    g = body(i)
    if g < 1: continue
    e = row_of.get(i)
    l = named(model[i]) if i in model else strs[e[3]] if e and e[6] == 4 else None
    if not l: continue
    if i in master: label_near[master[i], g][l] += 1
    if i in family: label_near[i, g][l] += 1
    label_tree[top(i), g][l] += 1
rows, left, people_rows = [], Counter(), []
for i in sorted(place):
    if i in have: left["in the menu already"] += 1; continue
    p = place[i]
    if sort_of[p] and (not list_of[p] or sum(sort_of[p].values()) > sum(list_of[p].values())):
        (cat, group, noun), _ = sort_of[p].most_common(1)[0]
        g = body(i)
        if g < 0: left["another body's"] += 1; continue
        group = group if isinstance(group, str) else strs[group]
        if cats[cat][0] in STYLES and "Color" not in group: left["another version of a hairstyle, beard, brow, lash or body hair"] += 1; continue
        people_rows.append((cat, group, noun, i, g))
        continue
    if not list_of[p]: left["the body, an animal's or not known"] += 1; continue
    cat = list_of[p].most_common(1)[0][0]
    if cats[cat][1] == 2 or cats[cat][0] in STYLES: left["another version of a hairstyle, beard, brow, lash or body hair"] += 1; continue
    g = body(i)
    if g < 1: left["another body's" if g < 0 else "clothes, body not known"] += 1; continue
    rows.append((cat, i, g))
listed = have | {r[1] for r in rows}  # a master few people wear often looks like one of its versions (1 in 4 of those known; 1 in 8 with five people): not a row beside them
masters = {i for i in {r[1] for r in rows} | {r[3] for r in people_rows} if worn_by.get(i, 0) < 5 and any(v in listed or v in place and sort_of[place[v]] for v in family.get(i, ()))}
rows, people_rows = [r for r in rows if r[1] not in masters], [r for r in people_rows if r[3] not in masters]
left["a master piece few wear, its versions are in"] += len(masters)
for i in sorted(always - set(place) - have):  # nobody wears it, but the game always knows it
    m = model.get(i)
    if not m or OTHER(m[1]) or i in family: continue
    c = by_type[m[0]].most_common(1)
    if not c or not list_of[c[0][0]] or sort_of[c[0][0]]: continue
    cat = list_of[c[0][0]].most_common(1)[0][0]
    if cats[cat][1] == 2 or cats[cat][0] in STYLES: continue
    rows.append((cat, i, 1 if m[1] == "mr1" else 2)); left["(worn by nobody, added)"] += 1

styles, numbers = Counter(), Counter()
for e in extras:
    if e[6] == 5: continue
    styles[strs[e[3]], e[5]] += 1
unnamed, out = {}, []
why = Counter()
for cat, i, g in rows:
    m, l = model.get(i), None
    if m: l = named(m); why["its own model"] += bool(l)
    for c, w in ((label_near.get((master.get(i, i), g)), "its family's model"), (label_tree.get((top(i), g)), "its tree's model")):
        if l or not c: continue
        l = c.most_common(1)[0][0]; why[w] += 1
    if not l:
        k = (cat, master.get(i, i), g); why["after its list"] += 1
        if k not in unnamed:
            base = "%s From People" % cats[cat][0].replace("Other", "Pieces")
            numbers[base, g] += 1
            unnamed[k] = "%s %d" % (base, numbers[base, g])
        l = unnamed[k]
    styles[l, g] += 1
    out.append((cat, l, "style %d" % styles[l, g], i, g, 4))
count = Counter()
for e in extras:
    if e[6] == 5:
        n = re.fullmatch(r"(.*?)(?: (\d+))?", strs[e[3]])
        count[e[2], n[1]] = max(count[e[2], n[1]], int(n[2] or 1))
for cat, group, noun, i, g in sorted(people_rows):
    count[cat, noun] += 1
    out.append((cat, "%s %d" % (noun, count[cat, noun]), group, i, g, 5))

# ---- who may wear them -----------------------------------------------------------------------------------------------------
bodies = {m[2]: m[1] for m in re.finditer(r"\{0x[0-9A-F]{8}u, '(.)', \d+\},\s*// (\S+)", open(BODIES, encoding="utf8").read())}
wears = defaultdict(set)
for k in peds:
    if bodies.get(k["name"]) not in tuple("mfMF"): continue
    for x in k["slots"].values():
        for p in x["parts"]:
            m = STEM.match(p)
            if m: wears[m[1], m[2], int(m[3])].add(k["name"])
maybe = {}
for l, g in {(r[1], r[4]) for r in out if r[5] == 4 and r[3] not in always}:
    m = re.fullmatch(r"(.*) (\d+)", l)
    who = set()
    for t in by_name.get(m[1], ()):
        for f in (("mr1", "mb1") if g == 1 else ("fr1", "fb1")): who |= wears[t, f, int(m[2]) - 1]
    if who: maybe[l, g] = sorted(who, key=lambda w: (w.startswith(("cs_", "u_", "player_")), w))[:MOST_MAYBE]

for g, who in ((2, "Lucia"), (1, "Jason"), (0, "both")):
    c = Counter(cats[r[0]][0] for r in out if r[4] == g)
    if c: print("%s: %d new: %s" % (who, sum(c.values()), dict(c.most_common())))
print("always known to the game:", sum(r[3] in always for r in out), "| names from", dict(why), "| new names", len({r[1] for r in out} - set(strs)))
print("left out:", dict(left))
if not WRITE: sys.exit(0)

# ---- written ---------------------------------------------------------------------------------------------------------------
index = {s: i for i, s in reversed(list(enumerate(strs)))}
new = []
def text(s):
    if s not in index: index[s] = len(strs) + len(new); new.append(s)
    return index[s]
a, b = table("kExtras[]")
old = src[a:b].splitlines(keepends=True)
last_name, last_cat, last_group, end = {}, {}, {}, len(old)
for n, l in enumerate(old):
    c = re.search(r"\{([^}]*)\}", l)
    if not c:
        if "people_pieces.py" in l: end = min(end, n)
        continue
    c = [num(x.strip()) for x in c[1].split(",")]
    if c[6] == 5: last_group[c[2], c[4]] = n + 1
    else: last_name[c[2], c[3], c[5]] = last_cat[c[2], c[5]] = n + 1
at = defaultdict(list)
for cat, l, second, i, g, kind in out:
    n, v = text(l), text(second)
    line = "    {0x%08Xu, 0x%08Xu, %d, %d, %d, %d, %d},%s\n" % (i, BASE, cat, n, v, g, kind, MARK)
    at[last_group.get((cat, v), len(old)) if kind == 5 else last_name.get((cat, n, g), last_cat.get((cat, g), end))].append(line)
text_max = len(strs) + len(new)
if text_max > 65535: raise SystemExit("too many names for the table")
src = src[:a] + "".join("".join(at[n]) + (old[n] if n < len(old) else "") for n in range(len(old) + 1)) + src[b:]
a, b = table("kStr[]")
src = src[:b] + "".join('    "%s",%s\n' % (s, MARK) for s in new) + src[b:]
a, b = table("kKitMaybe[]")
src = src[:b] + "".join("    {%d, %d, 0x%016Xull},%s\n" % (n, g, model_key(w), MARK) for (n, g), v in sorted(((text(l), g), v) for (l, g), v in maybe.items()) for w in v) + src[b:]
open(INC, "w", encoding="utf8").write(src)
print("written: %d rows, %d new names, %d names with people who may wear them" % (len(out), len(new), len(maybe)))
