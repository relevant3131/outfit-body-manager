#!/usr/bin/env python3
"""Makes menu/assets/studio_pieces.bin: which clothes no shop has go on the shelves of Solace Clothing Studio, and as what.

    python3 -I tools/research/studio_list.py <list.bin> <ped_kits.tsv> <texts.tsv> [--write]

The studio reads the pieces' definitions out of the player's own game files (studio_kits.cpp); this only says which, in numbers.

list.bin: from pull request #446 of the engine this menu is built on (MIT licence, see menu/engine/LICENSE), by D-E-N-U: 17,222 pieces
of the game's people, each with the wardrobe piece it's most like (its "twin", whose place in the game's item tables it takes), the
game's own words for its name and colour, and its colour. Its hair and tattoos aren't clothes and stay out.
wardrobe_catalog.inc (ours): every other garment and accessory of Extra Pieces. Their twin: the one the pieces of list.bin that go in
the same place have most often, else the piece of the shops in the same list with the likest name. They keep our names, so a piece is
called the same in the studio and in the menu.
ped_kits.tsv, texts.tsv: shyncf-source/gta6-runtime-hashes; where each piece goes, which piece it is a version of, and the game's own
text keys (ours must not be one of those). Research only: nothing of those files is in this repository.
"""
import os, re, struct, sys, zlib
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
INC, OUT = os.path.join(ROOT, "menu/engine/src/wardrobe_catalog.inc"), os.path.join(ROOT, "menu/assets/studio_pieces.bin")
LIST, KITS, TEXTS = [a for a in sys.argv[1:] if not a.startswith("--")]

def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff

# ---- the engine's list ---------------------------------------------------------------------------------------------------
raw = zlib.decompress(open(LIST, "rb").read()[4:])
nP, nD, nK, nN, nT = struct.unpack("<5I", raw[:20])
at = 20
def planes(n, size):
    global at
    out = bytearray(n * size)
    for k in range(size): out[k::size] = raw[at:at + n]; at += n
    return bytes(out)
theirs = list(struct.iter_unpack("<7I", planes(nP, 28)))
planes(nK, 8), planes(nK, 2)
their_defs = struct.unpack("<%dI" % nD, planes(nD, 4))
planes(nD, 1)
index = list(struct.iter_unpack("<3I", planes(nN, 12)))
blob = raw[at:at + nT]
their_names = {k: blob[e:blob.index(b"\0", e)].decode() for k, e, _ in index}
STYLE = 0x10000
styles = {p[0] for p in theirs if p[2] & STYLE}
theirs = [p for p in theirs if not p[2] & STYLE]

# ---- ours ----------------------------------------------------------------------------------------------------------------
src = open(INC, encoding="utf8").read()
def block(name):
    i = src.index(name)
    return src[src.index("{\n", i) + 2:src.index("\n};", i)]
num = lambda s: int(re.sub("[uUlL]+$", "", s.strip()), 0)
rows = lambda name: [[num(c) for c in r.split(",")] for r in re.findall(r"^    \{([^{}]*)\}", block(name), re.M)]
cats = [(m[0], int(m[1])) for m in re.findall(r'\{"([^"]+)", (\d)', block("kCats[]"))]
strs = [s.replace('\\"', '"') for s in re.findall(r'^    "((?:[^"\\]|\\.)*)",', block("kStr[]"), re.M)]
shop, extras = rows("kItems[]"), rows("kExtras[]")
shop_ids = {r[0] for r in shop}
NOPLACE = {0x4E50A4A8, 0x84E508BA, 0x916416E4, 0xE3C07CEB}  # the wardrobe has no slot for these

place, base = {}, {}
for l in open(KITS, encoding="utf8").read().splitlines()[1:]:
    r = l.split("\t")
    if re.fullmatch("[0-9A-F]{8}", r[2]): place[int(r[0], 16)] = int(r[2], 16)
    if r[4]: base[int(r[0], 16)] = int(r[4], 16)

# ---- who stands in for a piece of a place --------------------------------------------------------------------------------
by_place, by_list = defaultdict(Counter), defaultdict(Counter)
extra_of = {}
for e in extras: extra_of.setdefault(e[0], e)
for p in theirs:
    lead = p[2] & 0xff
    if p[0] in place: by_place[place[p[0]], lead][p[1]] += 1
    if p[0] in extra_of: by_list[extra_of[p[0]][2], lead][p[1]] += 1
words = lambda s: set(re.findall("[a-z]+", s.lower())) - {"and", "the", "with", "style"}
def like(cat, lead, name):  # the shops' piece in the same list with the likest name
    best = None
    for r in shop:
        if r[1] != cat or r[4] not in (0, lead) or r[0] in NOPLACE: continue
        a, b = words(name), words(strs[r[2]])
        score = (not r[5] & 16, len(a & b) / (len(a | b) or 1), -len(b))
        if best is None or score > best[0]: best = (score, r[0])
    return best and best[1]
cache = {}
# A list the shops have nothing of for this lead: the nearest one they have. Belts, bags, badges and the like have no place of their own
# in the game's wardrobe: with the necklaces, whose place costs the least when something is swapped for one.
CAT = {c[0]: i for i, c in reversed(list(enumerate(cats)))}
INSTEAD = {"Vests & Gilets": "Jackets & Coats", "Bodysuits & Swimsuits": "Coveralls & Unitards", "Dresses & Jumpsuits": "Coveralls & Unitards", "Skirts": "Shorts"}
NEAR = dict(INSTEAD, **{"Helmets": "Hats & Caps", "Leggings": "Pants", "Bras & Bikini Tops": "T-Shirts & Tops", "Bikini Bottoms & Leggings": "Shorts", "Body Armor": "Jackets & Coats",
                        "Coveralls & Unitards": "Pants", "Outfits & Uniforms": "Coveralls & Unitards"})
ELSEWHERE = [(("wig", "headlamp", "cap", "hair"), "Hats & Caps"), (("anklet",), "Bracelets")]
OTHER = next(i for i, c in enumerate(cats) if c == ("Other", 0))

pieces, texts, why = [], {}, Counter()
known = {int(l.split("\t", 1)[0], 16) for l in open(TEXTS, encoding="utf8") if re.match("[0-9A-F]{8}\t", l)}
def text(s):
    if not s: return 0
    k, n = joaat("SCS_" + s), 0
    while k in known or texts.get(k, s) != s: n += 1; k = joaat("SCS%d_%s" % (n, s))
    texts[k] = s
    return k
for p in theirs:
    pieces.append((p[0], p[1], p[2] & 0xff, p[3], p[4], p[5], p[6]))
    for k in (p[3], p[4]):
        if k in their_names: texts[k] = their_names[k]
have = {p[0] for p in theirs} | styles | shop_ids
# 2.0.0 beta 19: what is only the shape other pieces are made on is black by itself (plain_shapes.py): no piece here, though its definition goes along
shapes = {int(x, 16) for x in re.findall("0x([0-9A-F]{8})u", open(os.path.join(ROOT, "menu/engine/src/plain_shapes.inc"), encoding="utf8").read())}
assert not shapes & ({p[0] for p in theirs} | shop_ids)
for e in extras:
    item, pack, cat, name, variant, gender, kind = e
    if item in shapes or item in have or kind in (3, 5) or (cat >= 0 and cats[cat][1] != 0): continue
    have.add(item)
    for lead in ((gender,) if gender else (1, 2)):
        twin = 0
        if cat >= 0 and cat != OTHER and (cat, lead) in by_list and place.get(item) is None: twin = by_list[cat, lead].most_common(1)[0][0]; why["by our list"] += 1
        elif item in place and (place[item], lead) in by_place: twin = by_place[place[item], lead].most_common(1)[0][0]; why["by its place"] += 1
        elif cat >= 0 and cat != OTHER:
            k = (cat, lead, re.sub(r" \d+$", "", strs[name]))
            if k not in cache: cache[k] = like(*k)
            twin = cache[k] or 0; why["by its name" if twin else "nobody"] += 1
        elif cat == OTHER: why["an odd one"] += 1
        else: why["seen in the game"] += 1  # by where the game says it goes, when it's read
        if not twin and cat >= 0:
            to = INSTEAD.get(cats[cat][0]) or next((c for w, c in ELSEWHERE if set(w) & words(strs[name])), "Necklaces & Chains")
            twin = like(CAT[to], lead, re.sub(r" \d+$", "", strs[name])) or like(CAT["Necklaces & Chains"], lead, "")
        style = strs[variant]
        pieces.append((item, twin, lead, text(strs[name]), text(style[:1].upper() + style[1:]), 0, 0))
# 2.0.0 beta 15: pieces of the game that were in no list of ours (studio_more.tsv says where that's known from). They have their own list and name.
more = [l.split("\t") for l in open(os.path.join(ROOT, "tools/research/studio_more.tsv"), encoding="utf8").read().splitlines() if l and l[0] != "#"]
for item, lead, kind, name, style in more:
    item, lead = int(item, 16), int(lead)
    assert item not in have and item not in shapes, "%08X is in a list already, or only a shape" % item
    have.add(item)
    look, twin = "Necklaces & Chains" if kind == "Other" else kind, None  # (as above: these have no place of their own)
    for _ in range(4):
        twin = like(CAT[look], lead, name)
        if twin: break
        look = NEAR.get(look, "Necklaces & Chains")
    pieces.append((item, twin, lead, text(name), text(style), 0, 0)); why["one more"] += 1
both = Counter(p[0] for p in pieces)
wanted = {p[0] for p in pieces} | (set(their_defs) - styles)
for i in list(wanted):
    while i in base and base[i] not in wanted and base[i] not in shop_ids: i = base[i]; wanted.add(i)
places = sorted((h, lead, c.most_common(1)[0][0]) for (h, lead), c in by_place.items())

def pack(rows, fmt):
    b = b"".join(struct.pack(fmt, *r) for r in rows); n = len(rows); size = struct.calcsize(fmt)
    return b"".join(b[k::size] for k in range(size))
pieces.sort(key=lambda p: (p[2], ))  # as they come: their order within a lead is the order on a shelf
blob, idx = bytearray(b"\0"), []
for k in sorted(texts): idx.append((k, len(blob))); blob += texts[k].encode() + b"\0"
out = struct.pack("<6I", 0x31534353, len(pieces), len(wanted), len(places), len(idx), len(blob))
out += pack(pieces, "<7I") + pack([(i,) for i in sorted(wanted)], "<I") + pack(places, "<3I") + pack(idx, "<2I") + bytes(blob)
for lead, who in ((1, "Jason"), (2, "Lucia")):
    print(who, "pieces", sum(p[2] == lead for p in pieces), "with the shops'", sum(p[2] == lead for p in pieces) + sum(cats[r[1]][1] == 0 and r[4] in (0, lead) and r[0] not in NOPLACE for r in shop))
print("twins of ours:", dict(why), "| definitions", len(wanted), "| texts", len(idx), len(blob), "bytes | places", len(places), "| both leads", sum(v > 1 for v in both.values()))
z = zlib.compress(out, 9)
print("file:", len(z) + 4, "bytes")
if "--write" in sys.argv: open(OUT, "wb").write(struct.pack("<I", len(out)) + z)
