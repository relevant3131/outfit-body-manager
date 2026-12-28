#!/usr/bin/env python3
"""Makes menu/assets/studio_sections.bin: the sections of Solace Clothing Studio's store, and which piece of clothing is in which.

    python3 -I tools/research/studio_sections.py [--write] [--show]

From our own lists: wardrobe_catalog.inc (every piece, with the names the menu uses), studio_pieces.bin (the ones no shop has) and
studio_more.tsv (the ones the menu has no list for).
A piece is called the same in the studio and in the menu: this makes no names of pieces, only of sections. Nothing here changes what a
piece is: a save, a favorite and a search go by the piece's own number.

Every piece of clothing is in exactly one list of a lead's own part, and in exactly one of the other's part ("Women's Clothes" for Jason,
"Men's Clothes" for Lucia), where the pieces are the ones made for the other body. A list too long to look through becomes a sub menu by
color; those whose color isn't known come last.
"""
import os, re, struct, sys, zlib
from collections import Counter, OrderedDict, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
INC, LIST, OUT = (os.path.join(ROOT, p) for p in ("menu/engine/src/wardrobe_catalog.inc", "menu/assets/studio_pieces.bin", "menu/assets/studio_sections.bin"))
MOST = 240                                             # pieces in one list
NOPLACE = {0x4E50A4A8, 0x84E508BA, 0x916416E4, 0xE3C07CEB}  # the wardrobe has no slot for these

def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff

# ---- our lists -----------------------------------------------------------------------------------------------------------
src = open(INC, encoding="utf8").read()
def block(name):
    i = src.index(name)
    return src[src.index("{\n", i) + 2:src.index("\n};", i)]
num = lambda s: int(re.sub("[uUlL]+$", "", s.strip()), 0)
rows = lambda name: [[num(c) for c in r.split(",")] for r in re.findall(r"^    \{([^{}]*)\}", block(name), re.M)]
cats = [(m[0], int(m[1])) for m in re.findall(r'\{"([^"]+)", (\d)', block("kCats[]"))]
strs = [s.replace('\\"', '"') for s in re.findall(r'^    "((?:[^"\\]|\\.)*)",', block("kStr[]"), re.M)]
word = lambda i: strs[i] if i >= 0 else ""
shop = {r[0]: r for r in rows("kItems[]")}
extra = {}
for e in rows("kExtras[]"): extra.setdefault(e[0], e)
raw = zlib.decompress(open(LIST, "rb").read()[4:])
_, nP, nW, nPl, nT, nB = struct.unpack("<6I", raw[:24]); at = 24
def planes(n, size):
    global at
    out = bytearray(n * size)
    for k in range(size): out[k::size] = raw[at:at + n]; at += n
    return bytes(out)
people = list(struct.iter_unpack("<7I", planes(nP, 28)))

class Piece:
    def __init__(s, item, lead, kind, name, style, colour=0, twin=0, sold=False):
        s.item, s.lead, s.kind, s.name, s.style, s.colour, s.twin, s.sold = item, lead, kind, name, style, colour, twin, sold
        s.words = " " + re.sub(r"[^a-z0-9]+", " ", name.lower()) + " "
pieces = []
for r in shop.values():
    if cats[r[1]][1] != 0 or r[0] in NOPLACE: continue
    for lead in ((r[4],) if r[4] else (1, 2)): pieces.append(Piece(r[0], lead, cats[r[1]][0], word(r[2]), word(r[3]), sold=True))
more = {int(r[0], 16): r for r in (l.split("\t") for l in open(os.path.join(ROOT, "tools/research/studio_more.tsv"), encoding="utf8").read().splitlines() if l and l[0] != "#")}
for item, twin, lead, _, _, colour, _ in people:
    if item in more:  # no list of the menu has it: its own list and name
        pieces.append(Piece(item, lead, more[item][2], more[item][3], more[item][4], colour, twin))
        continue
    x, t = extra.get(item), shop.get(twin)
    kind = cats[x[2]][0] if x and x[2] >= 0 else cats[t[1]][0] if t else "Other"
    name, style = (word(x[3]), word(x[4])) if x else (word(t[2]), "") if t else ("Piece", "")
    pieces.append(Piece(item, lead, kind, name, style, colour, twin))

# ---- the sections --------------------------------------------------------------------------------------------------------
# (section, its lists: (list, kinds, words one of which the name has; none: the rest of these kinds)). The first that fits has it.
K = lambda *k: set(k)
TEES, SHIRTS = "T-Shirts & Tops", "Shirts"
SECTIONS = [
    ("Tops", [
        ("Tank Tops", K(TEES), "tank cami vest sleeveless"),
        ("Crop Tops", K(TEES), "crop cropped halterneck corset bandeau tube shoulder strappy"),
        ("Polos", K(TEES), "polo"),
        ("Jerseys", K(TEES), "jersey"),
        ("Long Sleeve Tops", K(TEES), "long sleeve henley raglan base layer turtleneck"),
        ("T-Shirts", K(TEES), ""),
        ("Hoodies", K("Hoodies"), ""),
        ("Sweatshirts", K("Sweatshirts"), "")]),
    ("Shirts & Blouses", [
        ("Hawaiian & Cuban Shirts", K(SHIRTS), "hawaiian cuban resort camp"),
        ("Dress Shirts", K(SHIRTS), "dress"),
        ("Work Shirts", K(SHIRTS), "duty tactical work uniform police scrubs"),
        ("Blouses", K(SHIRTS), "blouse crop bra satin tie shrug"),
        ("Casual Shirts", K(SHIRTS), "")]),
    ("Jackets & Coats", [
        ("Suit Jackets", K("Jackets & Coats"), "blazer suit tuxedo breasted lapel tailcoat"),
        ("Cardigans & Knits", K("Jackets & Coats"), "cardigan shrug knit"),
        ("Denim & Leather", K("Jackets & Coats"), "denim trucker leather biker racer moto"),
        ("Sports Jackets", K("Jackets & Coats"), "track bomber windbreaker baseball harrington coaching varsity eris"),
        ("Coats", K("Jackets & Coats"), "coat fur trench parka robe gown"),
        ("More Jackets", K("Jackets & Coats"), ""),
        ("Vests", K("Vests & Gilets"), "")]),
    ("Pants", [
        ("Jeans", K("Pants"), "jeans denim"),
        ("Cargos & Workwear", K("Pants"), "cargo cargos work duty tactical utility scrubs"),
        ("Joggers & Track Pants", K("Pants"), "track joggers sweatpants popper"),
        ("Leggings", K("Pants", "Leggings"), "leggings tights base layer"),
        ("Chinos & Suit Pants", K("Pants"), "dress chinos suit pressed trousers creased"),
        ("More Pants", K("Pants", "Leggings"), "")]),
    ("Shorts", [
        ("Swim Shorts", K("Shorts"), "swim board trunks"),
        ("Gym Shorts", K("Shorts"), "sports track jersey basketball gym joggers"),
        ("Denim Shorts", K("Shorts"), "denim jean cutoffs cutoff hotpants"),
        ("Cargo & Chino Shorts", K("Shorts"), "cargo cargos chino chinos work pressed"),
        ("More Shorts", K("Shorts"), "")]),
    ("Dresses, Skirts & One-Pieces", [
        ("Dresses", K("Dresses & Jumpsuits"), "dress nightgown"),
        ("Skirts", K("Skirts"), ""),
        ("Rompers & Jumpsuits", K("Dresses & Jumpsuits"), ""),
        ("Bodysuits & Swimsuits", K("Bodysuits & Swimsuits"), ""),
        ("Coveralls & Overalls", K("Coveralls & Unitards"), ""),
        ("Uniforms & Costumes", K("Outfits & Uniforms"), "")]),
    ("Bikinis & Underwear", [
        ("Bikini Tops", K("Bras & Bikini Tops"), "bikini"),
        ("Bras & Lingerie", K("Bras & Bikini Tops"), ""),
        ("Bikini Bottoms", K("Bikini Bottoms & Leggings"), "bikini swimming swim"),
        ("Underwear", K("Bikini Bottoms & Leggings"), "")]),
    ("Shoes & Socks", [
        ("Boots", K("Shoes"), "boots boot ugglies"),
        ("Sandals & Slippers", K("Shoes"), "sandals flip slides slippers flippers clogs"),
        ("Heels", K("Shoes"), "heels heel stilettos courts pumps wedges platform"),
        ("Loafers & Dress Shoes", K("Shoes"), "loafers brogues oxford monk moccasin boat derby"),
        ("Canvas & Slip-Ons", K("Shoes"), "canvas slip"),
        ("Sneakers", K("Shoes"), ""),
        ("Socks", K("Socks"), "")]),
    ("Hats", [
        ("Beanies", K("Hats & Caps"), "beanie"),
        ("Cowboy Hats", K("Hats & Caps"), "cowboy"),
        ("Bucket & Sun Hats", K("Hats & Caps"), "bucket panama straw raffia boonie sun boater"),
        ("Visors", K("Hats & Caps"), "visor"),
        ("Caps", K("Hats & Caps"), "cap"),
        ("More Hats", K("Hats & Caps"), ""),
        ("Helmets", K("Helmets"), "")]),
    ("Glasses", [
        ("Aviators", K("Glasses"), "aviators aviator navigators"),
        ("Square Frames", K("Glasses"), "square rectangle slab browline"),
        ("Wrap & Sports Glasses", K("Glasses"), "wrap wraparound sports shield fishing shooting visor"),
        ("Cat Eyes", K("Glasses"), "cateye cat butterfly"),
        ("Round Frames", K("Glasses"), "round oval octagonal"),
        ("Goggles & Safety", K("Glasses"), "goggles safety tactical"),
        ("More Glasses", K("Glasses"), "")]),
    ("Masks & Headwear", [
        ("Bandanas & Scarves", K("Masks"), "bandana gaiter scarf headscarf wrap balaclava ski neck"),
        ("Headbands", K("Masks"), "headband"),
        ("Masks", K("Masks"), ""),
        ("Headphones", K("Headphones & Earbuds"), "")]),
    ("Jewelry", [
        ("Ties & Scarves", K("Necklaces & Chains"), "tie bow cravat neckwear sailor scarf bolo"),
        ("Necklaces", K("Necklaces & Chains"), ""),
        ("Watches", K("Watches"), ""),
        ("Bracelets", K("Bracelets"), ""),
        ("Rings", K("Rings"), "")]),
    ("Bags & Gear", [
        ("Bags", K("Bags"), ""),
        ("Fanny Packs", K("Other"), "fanny"),
        ("Belts & Holsters", K("Other"), "belt holster buckle suspenders"),
        ("Gloves", K("Gloves"), ""),
        ("Vests & Armor", K("Body Armor"), ""),
        ("Badges & Patches", K("Other"), "badge tag patch pin"),
        ("Aprons & Towels", K("Other"), "apron towel bib"),
        ("More Gear", K("Other"), "")]),
    ("Loose Pieces", [("Loose Pieces", K("Skin Details"), "")]),   # parts of people's outfits no list has a name for
]
COLOURS = ["Black & Gray", "White & Cream", "Blue", "Green", "Pink & Red", "Orange & Yellow", "Brown & Beige", "Purple"]
SAID = [(6, "brown tan khaki beige sand taupe camel earthy leopard snakeskin mocha coffee"), (4, "red pink burgundy maroon coral fuchsia rose salmon crimson"),
        (2, "blue navy indigo denim teal aqua aquamarine turquoise cyan midnight"), (3, "green olive lime mint forest camo khaki"),
        (5, "yellow orange gold mustard peach amber"), (7, "purple violet lilac lavender plum"), (1, "white cream ivory off"), (0, "black gray grey charcoal silver")]
def family(p):  # the color said first in its style, else the one its picture has; -1: not known
    for w in re.findall("[a-z]+", p.style.lower()):
        for f, ws in SAID:
            if w in ws.split(): return f
    if not p.colour: return -1
    r, g, b = p.colour & 255, p.colour >> 8 & 255, p.colour >> 16 & 255
    hi, lo = max(r, g, b), min(r, g, b)
    if hi - lo < 26 or hi < 48: return 1 if lo > 150 else 0
    h = (((g - b) / (hi - lo)) % 6 if hi == r else (b - r) / (hi - lo) + 2 if hi == g else (r - g) / (hi - lo) + 4) * 60
    if lo > 200: return 1
    if h < 15 or h >= 320: return 4
    if h < 48: return 6 if hi < 190 or hi - lo < 90 else 5
    if h < 70: return 5 if hi > 170 else 3
    return 3 if h < 165 else 2 if h < 255 else 7
def listOf(p):
    for si, (_, lists) in enumerate(SECTIONS):
        for li, (_, kinds, words) in enumerate(lists):
            if p.kind in kinds and (not words or any(" %s " % w in p.words for w in words.split())): return si, li
    raise SystemExit("no list for %s (%s)" % (p.name, p.kind))
order = lambda p: ([(0, int(x), "") if x.isdigit() else (1, 0, x) for x in re.findall(r"\d+|\D+", (p.name + "|" + p.style).lower())], p.item)

# ---- the tree ------------------------------------------------------------------------------------------------------------
nodes, stock = [], []                                  # nodes: (tree, parent, name, says); stock: (tree, node, item)
def node(tree, parent, name): nodes.append((tree, parent, name)); return len(nodes) - 1
def part(tree, parent, mine):
    by = defaultdict(list)
    for p in mine: by[listOf(p)].append(p)
    for si, (title, lists) in enumerate(SECTIONS):
        here = [li for li in range(len(lists)) if by[si, li]]
        if not here: continue
        alone = len(lists) == 1
        top = parent if alone else node(tree, parent, title)
        for li in here:
            v = sorted(by[si, li], key=order)
            n = node(tree, top, lists[li][0])
            if len(v) <= MOST:
                stock.extend((tree, n, p.item) for p in v)
                continue
            fam = defaultdict(list)
            for p in v: fam[family(p)].append(p)
            if len(fam[-1]) * 2 > len(v):              # most colors not known: parts in the order of the names
                many = (len(v) + MOST - 1) // MOST
                for k in range(many):
                    c = node(tree, n, "%s %d" % (lists[li][0], k + 1))
                    stock.extend((tree, c, p.item) for p in v[len(v) * k // many:len(v) * (k + 1) // many])
                continue
            for f in list(range(len(COLOURS))) + [-1]:
                w = fam[f]
                many = (len(w) + MOST - 1) // MOST
                for k in range(many):
                    title2 = (COLOURS[f] if f >= 0 else "More Colors") + (" %d" % (k + 1) if many > 1 else "")
                    c = node(tree, n, title2)
                    stock.extend((tree, c, p.item) for p in w[len(w) * k // many:len(w) * (k + 1) // many])
for tree in (1, 2):
    own, other = ([p for p in pieces if p.lead == l] for l in (tree, 3 - tree))
    part(tree, -1, own)
    has = {p.item for p in own}
    part(tree, node(tree, -1, "Women's Clothes" if tree == 1 else "Men's Clothes"), [p for p in other if p.item not in has])

# ---- who stands in for a piece of the other's ------------------------------------------------------------------------------
# Its place in the game's lists: a shop piece both can wear of the same kind, or one of this lead's, the likest name first. A kind this lead's
# shops have nothing of: the nearest one they have.
INSTEAD = {"Bras & Bikini Tops": TEES, "Vests & Gilets": "Jackets & Coats", "Bodysuits & Swimsuits": "Coveralls & Unitards", "Dresses & Jumpsuits": "Coveralls & Unitards",
           "Skirts": "Shorts", "Leggings": "Pants", "Other": "Necklaces & Chains", "Skin Details": "Necklaces & Chains", "Helmets": "Hats & Caps", "Bags": "Necklaces & Chains",
           "Body Armor": "Jackets & Coats", "Outfits & Uniforms": "Coveralls & Unitards", "Coveralls & Unitards": "Pants", "Bikini Bottoms & Leggings": "Shorts"}
at_shop = defaultdict(list)
for r in shop.values():
    if r[0] not in NOPLACE and cats[r[1]][1] == 0: at_shop[cats[r[1]][0]].append((r[0], r[4], set(re.findall("[a-z]+", word(r[2]).lower())), r[5]))
cache = {}
def stand(kind, lead, name):
    k = (kind, lead, re.sub(r" \d+$", "", name))
    if k in cache: return cache[k]
    want, best, look = set(re.findall("[a-z]+", k[2].lower())), None, kind
    for _ in range(4):
        for item, who, w, flags in at_shop[look]:
            if who not in (0, lead): continue
            score = (not flags & 16, len(want & w) / (len(want | w) or 1), who == 0, -len(w), -item)
            if best is None or score > best[0]: best = (score, item)
        if best or look not in INSTEAD: break
        look = INSTEAD[look]
    if not best: raise SystemExit("nobody stands in for %s (%s, lead %d)" % (name, kind, lead))
    cache[k] = best[1]
    return best[1]
lent = []                                              # (item, for which lead, who stands in)
for tree in (1, 2):
    has = {p.item for p in pieces if p.lead == tree}
    done = set()
    for p in pieces:
        if p.lead == tree or p.sold or p.item in has or p.item in done: continue
        done.add(p.item); lent.append((p.item, tree, stand(p.kind, tree, p.name)))

# ---- checked, and written --------------------------------------------------------------------------------------------------
for tree in (1, 2):
    got = Counter(i for t, _, i in stock if t == tree)
    want = {p.item for p in pieces}
    assert set(got) == want and max(got.values()) == 1, "a piece is missing or there twice"
    print("Jason" if tree == 1 else "Lucia", len({p.item for p in pieces if p.lead == tree}), "of their own,", len(got), "in all;",
          sum(t == tree for t, _, _ in nodes), "sections and lists, the longest", max(Counter(n for t, n, _ in stock if t == tree).values()))
if "--show" in sys.argv:
    n = Counter(x for _, x, _ in stock)
    for i in range(len(nodes) - 1, -1, -1):
        if nodes[i][1] >= 0: n[nodes[i][1]] += n[i]
    def show(i, d):
        print("  " * d + nodes[i][2], n[i])
        for j, x in enumerate(nodes):
            if x[1] == i: show(j, d + 1)
    for i, x in enumerate(nodes):
        if x[1] < 0 and x[0] == int(os.environ.get("TREE", "2")): show(i, 0)
texts, blob = {}, bytearray(b"\0")
for _, _, s in nodes:
    if s not in texts: texts[s] = len(blob); blob += s.encode() + b"\0"
def key(i):  # one of its own for every section, by its place: the game wants no key twice in a store
    path = []
    while i != 0xffffffff and i >= 0: path.append(nodes[i][2]); i = nodes[i][1]
    return joaat("SCS_LIST_" + "/".join(reversed(path)))
for tree in (1, 2):
    keys = Counter(key(i) for i, x in enumerate(nodes) if x[0] == tree)
    assert max(keys.values()) == 1 and 0 not in keys, "two sections with one key"
says = {}
for i, x in enumerate(nodes): assert says.setdefault(key(i), x[2]) == x[2], "one key with two names"
def pack(rows, fmt):
    b = b"".join(struct.pack(fmt, *r) for r in rows); size = struct.calcsize(fmt)
    return b"".join(b[k::size] for k in range(size))
out = struct.pack("<5I", 0x43455353, len(nodes), len(stock), len(lent), len(blob))
out += pack([(x[0], x[1] & 0xffffffff, key(i), texts[x[2]]) for i, x in enumerate(nodes)], "<4I") + pack([(n, i) for _, n, i in stock], "<2I") + pack(lent, "<3I") + bytes(blob)
z = zlib.compress(out, 9)
print("lent", len(lent), "| texts", len(texts), "| file", len(z) + 4, "bytes")
if "--write" in sys.argv: open(OUT, "wb").write(struct.pack("<I", len(out)) + z)
