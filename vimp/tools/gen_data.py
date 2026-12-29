#!/usr/bin/env python3
"""The lists the VI:MP menu shows, made from the story menu's own (names, categories, people, emotes, weather).

    python3 vimp/tools/gen_data.py <a checkout of the story menu> [<blank templates .tsv>]

Writes vimp/solacevi/web/data/{pieces,people,emotes,tables}.js. Grown men and women only: a person whose body isn't one of
m f M F b in ped_bodies.inc is left out, and so is every animal."""
import json
import pathlib
import re
import struct
import sys

SRC = pathlib.Path(sys.argv[1])
ENG = SRC / "menu/engine/src"
OUT = pathlib.Path(__file__).resolve().parents[1] / "solacevi/web/data"
STR = r'"((?:[^"\\]|\\.)*)"'
M64 = (1 << 64) - 1


def text(p):
    return p.read_text(encoding="utf-8")


def block(t, start, end="};"):
    i = t.index(start)
    return t[i:t.index(end, i)]


def unesc(s):
    return s.encode("latin-1", "backslashreplace").decode("unicode_escape").encode("latin-1", "ignore").decode("utf-8", "ignore") if "\\" in s else s


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def model_key(name):  # util::modelKey (MurmurHash3 x64 128, the first half)
    b = name.lower().encode()
    c1, c2 = 0x87C37B91114253D5, 0x4CF5AD432745937F
    rot = lambda x, r: ((x << r) | (x >> (64 - r))) & M64

    def fmix(k):
        k ^= k >> 33
        k = k * 0xFF51AFD7ED558CCD & M64
        k ^= k >> 33
        k = k * 0xC4CEB9FE1A85EC53 & M64
        return k ^ (k >> 33)

    h1 = h2 = 0
    n = len(b) // 16
    for i in range(n):
        k1, k2 = struct.unpack_from("<QQ", b, i * 16)
        h1 ^= rot(k1 * c1 & M64, 31) * c2 & M64
        h1 = ((rot(h1, 27) + h2) * 5 + 0x52DCE729) & M64
        h2 ^= rot(k2 * c2 & M64, 33) * c1 & M64
        h2 = ((rot(h2, 31) + h1) * 5 + 0x38495AB5) & M64
    tail = b[n * 16:].ljust(16, b"\0")
    k1, k2 = struct.unpack("<QQ", tail)
    if len(b) & 15 > 8:
        h2 ^= rot(k2 * c2 & M64, 33) * c1 & M64
    if len(b) & 15:
        h1 ^= rot(k1 * c1 & M64, 31) * c2 & M64
    h1 ^= len(b)
    h2 ^= len(b)
    h1 = (h1 + h2) & M64
    h2 = (h2 + h1) & M64
    h1, h2 = fmix(h1), fmix(h2)
    return (h1 + h2) & M64


def write(name, var, data):
    s = f"window.{var}=" + json.dumps(data, separators=(",", ":"), ensure_ascii=False) + ";\n"
    (OUT / name).write_text(s, encoding="utf-8")
    n = len(s.encode())
    print(f"{name}: {n / 1e6:.2f} MB")
    assert n < 4 * 1024 * 1024, "VI:MP sends a client file of 4 MiB at most"


# ---- pieces ---------------------------------------------------------------------------------------------------------
t = text(ENG / "wardrobe_catalog.inc")
cats = [(unesc(a), int(g), unesc(m), unesc(f)) for a, g, m, f in re.findall(r"\{%s, (\d), %s, %s\}" % (STR, STR, STR), block(t, "kCats[]"))]
i = t.index("kStr[] = {")
strs = [unesc(m.group(1)) for m in re.finditer(r"^\s+" + STR + r",", t[i:t.index("\n};", i)], re.M)]
items = [tuple(int(x, 0) for x in m) for m in re.findall(r"\{0x([0-9A-F]{8})u, (\d+), (\d+), (\d+), (\d), (\d+), (\d+)\}".replace("0x(", "(0x"), t[t.index("kItems[]"):])]
extras = [(int(a, 16), int(p, 16), int(c), int(n), int(v), int(g), int(k)) for a, p, c, n, v, g, k in
          re.findall(r"\{(0x[0-9A-F]{8})u, (0x[0-9A-F]{8})u, (-?\d+), (\d+), (\d+), (\d), (\d)\}", t[t.index("kExtras[]"):])]
assert len(items) == 6311 and len(extras) > 40000 and strs[1] == "Jason Story Piece 1", (len(items), len(extras), strs[:3])
print(len(cats), "categories,", len(strs), "names,", len(items), "catalog pieces,", len(extras), "extra pieces")

blank = set()
if len(sys.argv) > 2:  # pieces that are only a plain black template: named in a save, not in the lists
    for line in text(pathlib.Path(sys.argv[2])).splitlines()[1:]:
        f = line.split("\t")
        blank.add((1 if f[0] == "Jason" else 2, int(f[3], 16)))
BODY = {0x28B9713F, 0xF31883A7}  # the bare bodies
used, index = [], {}


def s(i):
    if i not in index:
        index[i] = len(used)
        used.append(strs[i])
    return index[i]


DEFAULT = 0x44E21C90
rows = {}  # category -> [item, style (0 the plain one), name, variant, for (0 both, 1 men, 2 women), where (0 shops, 1 the game's people, 2 not listed)]
skipped = 0
have = set()
for it, cat, n, v, g, flags, parts in items:
    if it in BODY:
        continue
    where = 2 if (g and (g, it) in blank) else 0
    rows.setdefault(cat, []).append([it, 0, s(n), s(v), g, where])
    have.add((it, 0, g))
for it, pack, cat, n, v, g, kind in extras:
    pack = 0 if pack == DEFAULT else pack
    if kind == 3 or it in BODY or (it, pack, g) in have or (it, pack, 0) in have:
        skipped += 1
        continue
    have.add((it, pack, g))
    where = 2 if cat < 0 or (g and (g, it) in blank) else 1
    rows.setdefault(cat, []).append([it, pack, s(n), s(v), g, where])
print("left out:", skipped, "(phone cases, and pieces already in the catalog)")
parts_of = {it: parts for it, cat, n, v, g, fl, parts in items if parts != cat}
write("pieces.js", "PIECES", {"cats": cats, "names": used, "rows": {str(k): [x for r in v for x in r] for k, v in rows.items()}, "moves": {f"{k:08X}": v for k, v in parts_of.items()}})
print("listed:", sum(1 for v in rows.values() for r in v if r[5] < 2), "of", sum(len(v) for v in rows.values()))

# ---- people ---------------------------------------------------------------------------------------------------------
bodies = {int(h, 16): (b, int(sc)) for h, b, sc in re.findall(r"\{(0x[0-9A-F]+)u, '(.)', (\d+)\}", text(ENG / "ped_bodies.inc"))}
sys.path.insert(0, str(SRC / "app"))
import omcore  # noqa: E402

t = text(ENG / "models_default.inc")
people, seen, left = [], {}, 0
groups = []
for raw in re.findall(STR, block(t, "kDefaultPeds[]")):
    f = unesc(raw).split("|")
    cat, name = f[0], f[1]
    body = bodies.get(joaat(name))
    if cat.startswith("Animals") or not body or body[0] not in "mfMFb":
        left += 1
        continue
    extra = dict(x.split("=", 1) for x in f[3].split(";") if "=" in x) if len(f) > 3 else {}
    key = int(f[2], 16) if len(f) > 2 and f[2] else model_key(name)
    label = extra.get("title") or extra.get("name") or omcore.person_name(name)
    if cat not in groups:
        groups.append(cat)
    k = (label.lower())
    seen[k] = seen.get(k, 0) + 1
    if seen[k] > 1:
        label += f" {seen[k]}"
    people.append([f"{key:016X}", name, label, groups.index(cat), 1 if body[0] in "mMb" else 2, body[1]])
print(len(people), "people,", left, "left out (animals, and anyone who isn't a grown man or woman)")
assert people[0][0] == "6B13B6B43F959856", people[0]
write("people.js", "PEOPLE", {"groups": groups, "rows": people})

# ---- emotes ---------------------------------------------------------------------------------------------------------
t = text(SRC / "menu/src/scenarios_data.inc")
g = [unesc(x) for x in re.findall(STR, block(t, "kGroups[]"))]
anims = [(int(h, 16), int(k), unesc(n)) for h, k, n in re.findall(r"\{(0x[0-9A-F]+)u, (\d+), %s\}" % STR, t)]
keep = [n for n in g if n not in ("Vehicles", "Swim") and not re.search(r"child|kid|animal|dog|cat\b|bird", n, re.I)]
out = []
for h, k, n in anims:
    if g[k] not in keep or re.search(r"\b(child|kid|boy|girl|baby|infant)\b", n, re.I):
        continue
    m = re.match(r"^(.*?) \((Female|Male|Female, Male)\)(.*)$", n)
    who = {"Male": 1, "Female": 2}.get(m.group(2), 0) if m else 0
    label = (m.group(1) + m.group(3)) if m else n
    out.append([h, keep.index(g[k]), label, who])
print(len(out), "emotes of", len(anims), "in", keep)
write("emotes.js", "EMOTES", {"groups": keep, "rows": out})

# ---- tables: the game's own places on the body, the sliders, the weather --------------------------------------------
t = text(ENG / "metaped.cpp")
place = {}
for name, kind in (("kCovering", "cover"), ("kAccessories", "extra"), ("kBody", "body"), ("kHair", "hair")):
    b = block(t, f"const Named {name}[]")
    for h, n in re.findall(r"\{(0x[0-9A-F]+)u, \"(\w+)\"\}", b):
        place[f"{int(h, 16):08X}"] = [n, kind]
for const, n in re.findall(r"\{(k\w+), \"(\w+)\"\}", block(t, "const Named kBody[]")):
    place[f"{joaat(n):08X}"] = [n, "body"]
t = text(ENG / "bodyshape.cpp")
gnames = [unesc(x) for x in re.findall(STR, block(t, "kGroupName[G_COUNT]"))]
gkeys = re.findall(r"G_\w+", re.search(r"enum Group \{(.*?)\}", t).group(1))[:-1]
sliders = [[k, unesc(l), gkeys.index(g), int(kind), int(more, 16), int(less.rstrip("u"), 16)] for k, l, g, more, less, kind in  # more, less: the game's two controls
           re.findall(r"\{\"(\w+)\", %s, (G_\w+), (0x\w+?)u, (\w+), (\d)\}" % STR, block(t, "const Control kControls[]")) if g != "G_ANATOMY"]
assert len(sliders) == 36, len(sliders)
weather = [[a, unesc(b)] for a, b, k in re.findall(r"\{\"(\w+)\", %s, (\d)\}" % STR, text(ENG / "weather_types.inc")) if k == "0"]
icons = dict(re.findall(r'\{"(\w+)", "([^"]+)"\}', text(SRC / "menu/src/solace_icons.inc")))
write("tables.js", "TABLES", {"places": place, "groups": gnames[:6], "sliders": sliders, "weather": weather, "icons": icons})
