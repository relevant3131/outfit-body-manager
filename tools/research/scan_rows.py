#!/usr/bin/env python3
"""Makes menu rows out of a Clothing Scan (menu/engine/src/clothes_scan.cpp): the clothes the game's people wear that
wardrobe_catalog.inc doesn't list yet.

    python3 -I scan_rows.py <clothes_scan.txt> <wardrobe_catalog.inc> [model names.txt] [--write]

Without --write it only reports. model names.txt: the game's model names, one a line (DrawableList.ini of
DurtyFree/gta-vi-data-dumps; research only, nothing of it goes in this repository but the names' hashes matched here).

No piece twice: an item and variant that's in the lists is left out, one of its other items (kKitAlts) too, and of several
new ones that are the same but for their item, the first is the row and the rest become its other items.
Colours of one piece together: rows of one model get one name and number ("Sneakers Shoes 17") and count on in "style N",
after the styles the menu has of it. The model is read from the piece's own data (its name's hash), else from the item's
name (garment_<model>_NNN_NNN, garment_<model>_NNN_NNN_NNN); with neither it's named after its place ("Shoes From People 3").
The list it goes in is the one the menu's own pieces in the same place are in. Up to two people who wear it go into kKitPins.
Rows kit_rows.py added (marked // kits) come without anybody known to wear them: who does goes into kKitPins, and one that turns
out to look like another piece in the lists becomes that one's other item.
Rows of an earlier run (marked) are taken out first, so it can be run again on a longer scan.
"""
import json, os, re, sys
from collections import Counter, defaultdict

args = [a for a in sys.argv[1:] if a != "--write"]
WRITE = "--write" in sys.argv
SCAN, INC = args[:2]
NAMES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "piece_names.json")))  # model type -> our name
MARK, BASE, KIND, MOST_ALTS = " // scan", 0x44E21C90, 4, 3
M64 = (1 << 64) - 1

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
src = re.sub(r"[^\n]*" + re.escape(MARK) + r"\n", "", src)  # an earlier run's
def table(name):
    i = src.index(name); j = src.index("{\n", i) + 2
    return j, src.index("\n};", j) + 1
def cells(name):
    a, b = table(name)
    return [[c.strip() for c in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", src[a:b])]
num = lambda s: int(s.rstrip("uUlL"), 16) if s.startswith("0x") else int(s)
strs = re.findall(r'^\s*"((?:[^"\\]|\\.)*)",?', src[slice(*table("kStr[]"))], re.M)
cats = [c[0] for c in re.findall(r'\{"([^"]+)", (\d)', src[slice(*table("kCats[]"))])]
shop = {num(r[0]): int(r[1]) for r in cells("kItems[]")}
extras = [[num(c) for c in r[:7]] for r in cells("kExtras[]")]
alts = [[num(c) for c in r] for r in cells("kKitAlts[]")]
have = {(i, BASE) for i in shop} | {(e[0], e[1] or BASE) for e in extras} | {(a[2], a[1]) for a in alts}
row_cat = {**{e[0]: e[2] for e in extras if e[2] >= 0}, **shop}
styles, numbers = Counter(), Counter()  # (name, gender) -> styles there are; (name without its number, gender) -> highest number
for e in extras:
    if e[6] == 5: continue
    styles[strs[e[3]], e[5]] += 1
    m = re.fullmatch(r"(.*?)(?: (\d+))?", strs[e[3]])
    numbers[m[1], e[5]] = max(numbers[m[1], e[5]], int(m[2] or 1))

# ---- the scan ------------------------------------------------------------------------------------------------------------
pieces, wearers, run, people, looks = {}, defaultdict(list), 0, {}, 0
who_has = defaultdict(list)  # item -> people whose kit has it (K)
for l in open(SCAN, encoding="utf8", errors="replace"):
    v = l.rstrip("\n").split("\t")
    if v[0] == "N": run = int(v[1])
    elif v[0] == "P" and len(v) >= 5: people[v[1]] = (int(v[3]), int(v[4]), "X" in v[5:6])
    elif v[0] == "C" and len(v) >= 13:
        k = (int(v[1], 16), int(v[2], 16))
        pieces.setdefault(k, dict(place=int(v[3], 16), slot=v[4], garment=v[6] == "1", body=v[7], run=run,
                                  definition=v[11], record=v[12]))
        wearers[k].append(v[8])
    elif v[0] == "K":
        for i in v[2:]: who_has[int(i, 16)].append(v[1])
    elif v[0] == "W" and len(v) >= 5: wearers[int(v[1], 16), int(v[2], 16)].append(v[3])
print("scan: %d people begun, %d of %d looks read, %d left out, %d pieces" % (len(people), sum(p[1] for p in people.values()),
      sum(max(1, p[0]) for p in people.values()), sum(p[2] for p in people.values()), len(pieces)))

where = defaultdict(Counter)  # place -> the lists the menu's own pieces there are in
for (item, pack), p in pieces.items():
    if item in row_cat: where[p["place"]][row_cat[item]] += 1

# ---- which model a piece is ------------------------------------------------------------------------------------------------
MODEL = re.compile(r"^(.*?[a-z]+_[fm][a-z]\d_\d{3})(?:_|$)")
by_hash, stems = {}, set()
if len(args) > 2:
    for l in open(args[2], encoding="utf8", errors="replace"):
        n = l.strip().lower().split("/")[-1]; m = MODEL.match(n)
        if m: stems.add(m[1]); by_hash[model_key(n)] = m[1]
todo = {k for k, p in pieces.items() if p["garment"] and k[1] and k not in have}
by_item = {}
wanted = {k[0] for k in todo}
for s in stems if wanted else ():
    h0 = part("garment_" + s)
    for a in range(16):
        h1 = part("_%03d" % a, h0)
        for b in range(100):
            h2 = part("_%03d" % b, h1)
            if fin(h2) in wanted: by_item.setdefault(fin(h2), s)
            if a < 3:
                for c in range(1, 4):
                    f = fin(part("_%03d" % c, h2))
                    if f in wanted: by_item.setdefault(f, s)
def model_of(k):
    for text in (pieces[k]["definition"], pieces[k]["record"]):
        if text == "-": continue
        b = bytes.fromhex(text)
        for o in range(0, len(b) - 7, 4):
            m = by_hash.get(int.from_bytes(b[o:o + 8], "little"))
            if m: return m
    return by_item.get(k[0])
def same(k):  # the piece's data without its own item: two alike are one look (addresses in it only compare within a run)
    p = pieces[k]
    if p["definition"] == "-" or p["record"] == "-": return k
    d, r = bytearray.fromhex(p["definition"]), bytes.fromhex(p["record"])
    d[0x50:0x54] = bytes(4)
    return p["run"], p["place"], k[1], bytes(d), r.replace(k[0].to_bytes(4, "little"), bytes(4))

# ---- rows ----------------------------------------------------------------------------------------------------------------
rows, more, left, first = [], [], Counter(), {}
unsure = {int(m, 16) for m in re.findall(r"\{0x([0-9A-F]{8})u, 0x[0-9A-F]{8}u, [^}]*\}, // kits\n", src)}
doubles = {}
for k in sorted((k for k in pieces if k in have), key=lambda k: (k[0] in unsure, k)):  # the lists' own pieces first
    s = same(k)
    if s in first and k[0] in unsure and first[s] != k: doubles[k[0]] = first[s]
    first.setdefault(s, k)
listed_first = set(first.values())
for k in sorted(todo, key=lambda k: (-len(wearers[k]), k)):  # the one most people wear is the row
    s = same(k)
    if s in first:
        if sum(m[0] == first[s] for m in more) < MOST_ALTS: more.append((first[s], k[0]))
        left["the same as another new one"] += 1
        continue
    first[s] = k
for k, p in pieces.items():
    if k not in todo: left["not clothing" if not p["garment"] else "variant not known" if not k[1] else "in the menu already"] += 1
groups = defaultdict(list)
for k in first.values():
    if k in listed_first: continue
    p = pieces[k]; m = model_of(k)
    gender = 2 if p["body"] in "fF" else 1
    cat = where[p["place"]].most_common(1)[0][0] if where[p["place"]] else cats.index("Other")
    big = p["body"] in "MFb"
    label = None
    if m:
        t = re.search(r"([a-z]+)_[fm][a-z]\d_(\d{3})$", m)
        if t[1] in NAMES: label = "%s %d" % (NAMES[t[1]], int(t[2]) + 1)
        big = big and not re.search(r"_[fm]r\d_", m)
    groups[cat, label or m or "~%08X%08X" % k, gender].append((k, big))  # ~: no model known: a name of its own, never lumped together
for (cat, label, gender), ks in sorted(groups.items()):
    if label[0] == "~" or not re.search(r" \d+$", label):  # no name of ours for it: after its list
        base = "%s From People" % (cats[cat].replace("Other", "Pieces"))
        numbers[base, gender] += 1
        label = "%s %d" % (base, numbers[base, gender])
    for k, big in sorted(ks):
        styles[label, gender] += 1
        rows.append((cat, label, ("big body, " if big else "") + "style %d" % styles[label, gender], k, gender))
for g, who in ((2, "Lucia"), (1, "Jason")):
    c = Counter(cats[r[0]] for r in rows if r[4] == g)
    print("%s: %d new, %d pieces by shape: %s" % (who, sum(c.values()), len({r[1] for r in rows if r[4] == g}), dict(c.most_common())))
print("left out:", dict(left), "| model known for", sum(model_of(k) is not None for k in first.values() if k not in listed_first), "of", len(first) - len(listed_first))
pinned = {num(r[0]) for r in cells("kKitPins[]")}
print("pieces nobody was known to wear: %d, somebody found for %d; %d look like another one" % (len(unsure - pinned), len({i for i in unsure - pinned if who_has[i] or wearers[i, BASE]}), len(doubles)))
if not WRITE: sys.exit(0)

for i, k in doubles.items():
    src = re.sub(r"[^\n]*\{0x%08Xu, [^\n]*// kits\n" % i, "", src)
    if sum(m[0] == k for m in more) < MOST_ALTS: more.append((k, i))
index = {s: i for i, s in reversed(list(enumerate(strs)))}
new = []
def text(s):
    if s not in index: index[s] = len(strs) + len(new); new.append(s)
    return index[s]
def add(name, lines):
    global src
    _, b = table(name)
    src = src[:b] + "".join(lines) + src[b:]
def beside(lines):  # into kExtras: after the rows of the same piece, else after its list's; the game's people's rows stay last
    global src
    a, b = table("kExtras[]")
    old = src[a:b].splitlines(keepends=True)
    last_name, last_cat, end = {}, {}, len(old)
    for i, l in enumerate(old):
        c = re.search(r"\{([^}]*)\}", l)
        if not c:
            if "people_pieces.py" in l: end = min(end, i)
            continue
        c = [num(x.strip()) for x in c[1].split(",")]
        if c[6] == 5: continue
        last_name[c[2], c[3], c[5]] = last_cat[c[2], c[5]] = i + 1
    at = defaultdict(list)
    for (cat, name, gender), l in lines: at[last_name.get((cat, name, gender), last_cat.get((cat, gender), end))].append(l)
    src = src[:a] + "".join("".join(at[i]) + (old[i] if i < len(old) else "") for i in range(len(old) + 1)) + src[b:]
def merge(name, lines):  # a table sorted by its first cells
    global src
    a, b = table(name)
    key = lambda l: tuple(num(c.strip()) for c in re.search(r"\{([^}]*)\}", l)[1].split(",")[:2 if name == "kKitAlts[]" else 1])
    src = src[:a] + "".join(sorted([l + "\n" for l in src[a:b].splitlines()] + lines, key=key)) + src[b:]
out = [((cat, text(label), gender), "    {0x%08Xu, 0x%08Xu, %d, %d, %d, %d, %d},%s\n" % (k[0], k[1], cat, text(label), text(style), gender, KIND, MARK)) for cat, label, style, k, gender in rows]
if len(strs) + len(new) > 65535: raise SystemExit("too many names for the table")
add("kStr[]", ['    "%s",%s\n' % (s, MARK) for s in new])
beside(out)
merge("kKitAlts[]", ["    {0x%08Xu, 0x%08Xu, 0x%08Xu},%s\n" % (k[0], k[1], a, MARK) for k, a in more])
pins = {(k[0], w) for r in rows for k in (r[3],) for w in wearers[k][:2]} | {(a, w) for k, a in more for w in wearers[a, k[1]][:1]}
pins |= {(i, w) for i in unsure - pinned - set(doubles) for w in (who_has[i] + wearers[i, BASE])[:2]}
merge("kKitPins[]", ["    {0x%08Xu, 0x%016Xull},%s\n" % (i, model_key(w), MARK) for i, w in sorted(pins)])
open(INC, "w", encoding="utf8").write(src)
print("written: %d rows, %d other items, %d pins, %d names" % (len(rows), len(more), len(pins), len(new)))
