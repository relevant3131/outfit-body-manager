#!/usr/bin/env python3
"""Adds the hair, beards, colours, makeup and tattoos that only the game's own people wear to wardrobe_catalog.inc.

    python3 -I people_pieces.py <wardrobe_catalog.inc> <ped_bodies.inc> <places.cpp> <peds.json> <shop hair names.json>

peds.json is the list of who wears what in ragetools/vi-data (research only: nothing of that file is in this repository,
only the pieces' own numbers, which are the game's). The names are the game's own, found by hashing:
  a hairstyle or beard     groom_<model name, without _full>_001_001   (checked on eleven hairstyles seen on people in game)
  a hair or beard colour   groomcolor_<hair|beard>_<colour>_NNN
Every row gets one or two people whose set of pieces (kit) holds it: the game only knows such a piece while a kit with it
is in (wardrobe.cpp, kit pins). Rows go at the end of kExtras with kind 5, their group in `variant`; the pins into kKitPins.
Run on a file that has kind 5 rows already, it takes those out first.
"""
import json, re, sys
from collections import Counter, defaultdict

INC, BODIES, PLACES, PEDS = sys.argv[1:5]
PACK, KIND = 0x44E21C90, 5
MARK = "    // the game's people (tools/research/people_pieces.py)\n"
M64 = (1 << 64) - 1

def part(s, h=0):
    for c in s.encode():
        h = (h + c) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
    return h
def fin(h):
    h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff
def joaat(s): return fin(part(s))
def model_key(s):  # the low half of MurmurHash3_x64_128 of the name: util.cpp, modelKey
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

# ---- what the game's people wear -------------------------------------------------------------------------------------
places = open(PLACES, encoding="utf8").read()
def words(name):
    b = re.search(r"const Word %s\[\] = \{(.*?)\n?\};" % name, places, re.S)[1]
    return re.findall(r'\{"([^"]*)", "([^"]*)"\}', b)
tattoo = {}  # place -> (side, where, part)
for wk, wl in words("kWhere"):
    for pk, pl in words("kPart"):
        for sk, sl in words("kSide"): tattoo.setdefault(joaat("tattoo" + wk + pk + sk), (sl, wl, pl, wk))
bodies = {m[2]: m[1] for m in re.finditer(r"\{0x[0-9A-F]{8}u, '(.)', \d+\},\s*// (\S+)", open(BODIES, encoding="utf8").read())}
wear = defaultdict(lambda: defaultdict(set))  # place hash -> piece -> who
for k in json.load(open(PEDS))["kits"]:
    if bodies.get(k["name"]) not in ("m", "f", "M", "F"): continue  # grown people only
    for slot, x in k["slots"].items():
        h = int(slot[5:], 16) if slot.startswith("hash_") else joaat(slot)
        for p in x["parts"]: wear[h][p].add(k["name"])
def hashed(p): return int(p[5:], 16) if p.startswith("hash_") else None

src = open(INC, encoding="utf8").read()
# take an earlier run's rows out
src = re.sub(re.escape(MARK) + r"(?:    \{[^\n]*\},\n)*", "", src)
src = re.sub(r"[^\n]* // people\n", "", src)
def table(name):
    i = src.index(name); j = src.index("{\n", i) + 2
    return j, src.index("\n};", j) + 1
def cells(name):
    a, b = table(name)
    return [[c.strip() for c in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", src[a:b])]
strs = re.findall(r'^\s*"((?:[^"\\]|\\.)*)",?$', src[slice(*table("kStr[]"))], re.M)
cats = [c[0] for c in re.findall(r'\{"([^"]+)", (\d)', src[slice(*table("kCats[]"))])]
num = lambda s: int(s.rstrip("uUlL"), 16)
known = {num(r[0]) for r in cells("kItems[]")} | {num(r[0]) for r in cells("kExtras[]")}

rows = []  # (category, group, label without its number, item, gender 1 men 2 women 0 both, who)
left = Counter()
def sexes(who):
    s = {"f" if bodies[w] in "fF" else "m" for w in who}
    return 0 if len(s) == 2 else 2 if s == {"f"} else 1
def add(cat, group, label, item, gender, who):
    if item in known: left[cat, "in the menu already"] += 1; return
    known.add(item)
    rows.append((cats.index(cat), group, label, item, gender, who))

# ---- hair and beards ---------------------------------------------------------------------------------------------------
STYLE = {  # model type -> (name, group)
    "afro": ("Afro", "Afros & Puffs"), "afropuff": ("Afro Puffs", "Afros & Puffs"), "bob": ("Bob", "Bobs"), "lob": ("Lob", "Lobs & Long Hair"),
    "cornrows": ("Cornrows", "Braids & Cornrows"), "boxbraid": ("Box Braids", "Braids & Cornrows"), "dutchbraid": ("Dutch Braids", "Braids & Cornrows"),
    "frenchbraid": ("French Braids", "Braids & Cornrows"), "dreadlocks": ("Dreadlocks", "Dreadlocks"), "bun": ("Bun", "Buns & Top Knots"),
    "halfbun": ("Half Bun", "Buns & Top Knots"), "topknot": ("Top Knot", "Buns & Top Knots"), "knot": ("Knots", "Buns & Top Knots"),
    "ponytail": ("Ponytail", "Ponytails & Pigtails"), "pigtails": ("Pigtails", "Ponytails & Pigtails"), "flow": ("Flow", "Lobs & Long Hair"),
    "curtains": ("Curtains", "Lobs & Long Hair"), "eartuck": ("Ear Tuck", "Lobs & Long Hair"), "bouffant": ("Bouffant", "Styled & Slicked"),
    "fingerwave": ("Finger Waves", "Styled & Slicked"), "mullet": ("Mullet", "Mullets & Mohawks"), "mohawk": ("Mohawk", "Mullets & Mohawks"),
    "fohawk": ("Faux Hawk", "Mullets & Mohawks"), "buzzcut": ("Buzz Cut", "Buzz Cuts & Short"), "crew": ("Crew Cut", "Buzz Cuts & Short"),
    "caesar": ("Caesar Cut", "Buzz Cuts & Short"), "hightop": ("High Top", "Buzz Cuts & Short"), "flattop": ("Flat Top", "Buzz Cuts & Short"),
    "pixie": ("Pixie Cut", "Pixie Cuts"), "quiff": ("Quiff", "Styled & Slicked"), "pompadour": ("Pompadour", "Styled & Slicked"),
    "combover": ("Comb Over", "Styled & Slicked"), "spiky": ("Spikes", "Styled & Slicked"), "receding": ("Receding Hair", "Receding Hair"),
}
WHO = {"player_story000_00": "Lucia's Story", "player_story000_01": "Jason's Story", "sc_fast_demon": "Fast Demon's", "u_f_o_up_rhonda": "Rhonda's",
       "u_m_m_clint": "Clint's", "u_m_o_vern": "Vern's", "cs_nastydimez_roxyrashad": "Roxy Rashad's", "cs_loz_billysgang": "Loz's",
       "cs_dwnply": "Dwnply's", "cs_mam_matthews": "Ma'am Matthews'"}
def owner(pre):
    if pre in WHO: return WHO[pre]
    n = " ".join(w.capitalize() for w in re.sub(r"^(cs|u|csb)_", "", pre).split("_"))
    return n + ("'" if n.endswith("s") else "'s")
SHOP = json.load(open(sys.argv[5]))  # the shop hairstyles' names (groom_s01_...), a list
shop = {"_".join(re.sub(r"^groom(set)?_s01_", "", n).split("_")[:5]) for n in SHOP}
stems = Counter("_".join(p.split("_")[:5]) for p in wear[joaat("hair")])
for p, who in sorted(wear[joaat("hair")].items()):
    m = re.fullmatch(r"(?:(.+)_)?hair([a-z]+)_([fm])[robt]\d_(\d{3})_([a-z]+)_l(\d\d)_([a-z0-9]+)_([a-z]+)_([a-z])_full", p)
    if not m or m[2] not in STYLE: left["Hairstyles", "not a hairstyle"] += 1; continue
    pre, typ, sex, _, tex, length, fade, way, _ = m.groups()
    stem = "_".join(p.split("_")[:5])
    if not pre and stem in shop and stems[stem] == 1: left["Hairstyles", "the same model as a shop hairstyle"] += 1; continue
    name, group = STYLE[typ]
    label = " ".join(w for w in ("Faded" if fade != "non" else "",
                                 {"sl": "Side Part", "sr": "Side Part", "sm": "Center Part"}.get(way, "Swept Back" if way == "sb" and typ in
                                     ("flow", "bob", "lob", "pixie", "caesar", "crew", "mullet", "receding", "spiky", "fohawk") else ""),
                                 {"straight": "Straight", "wavy": "Wavy", "curly": "Curly", "twisted": "Twisted",
                                  "braided": "Braided" if typ not in ("cornrows", "boxbraid", "dutchbraid", "frenchbraid") else ""}[tex], name) if w)
    if pre: label, group = owner(pre) + " " + " ".join(w for w in (tex.capitalize(), name) if w), "Story Characters"
    add("Hairstyles", group, label, joaat("groom_" + p[:-5] + "_001_001"), 2 if sex == "f" else 1, who)
BEARD = {"bandholz": "Bandholz Beard", "box": "Boxed Beard", "braided": "Braided Beard", "chops": "Mutton Chops", "ducktail": "Ducktail Beard",
         "dutch": "Dutch Beard", "full": "Full Beard", "stubble": "Stubble", "goatee": "Goatee", "stache": "Beard & Mustache", "chevron": "Chevron Mustache",
         "vandyke": "Van Dyke", "anchor": "Anchor Beard", "circle": "Circle Beard", "strap": "Chin Strap", "balbo": "Balbo", "garibaldi": "Garibaldi Beard",
         "soulpatch": "Soul Patch", "verdi": "Verdi Beard", "short": "Short Beard", "long": "Long Beard", "hollywoodian": "Hollywoodian Beard",
         "extendedgoatee": "Extended Goatee", "horseshoe": "Horseshoe Mustache", "handlebar": "Handlebar Mustache", "pencil": "Pencil Mustache", "mutton": "Mutton Chops", "imperial": "Imperial Mustache", "strip": "Chin Strip"}
odd = set()
for place in ("beard", "mustache"):
    for p, who in sorted(wear[joaat(place)].items()):
        m = re.fullmatch(r"(?:(.+)_)?(?:beard|mustache)([a-z]+)_([fm])[robt]\d_(\d{3})_([a-z]+)_l(\d\d)_([a-z])_full", p)
        if not m: left["Facial Hair", "not a beard"] += 1; odd.add(p); continue
        if m[2] not in BEARD: odd.add(m[2])
        name = BEARD.get(m[2], m[2].capitalize() + (" Beard" if place == "beard" else " Mustache"))
        label = ("" if m[2] in ("stubble",) or m[5] == "straight" else m[5].capitalize() + " ") + name
        group = "Stubble" if m[2] == "stubble" else "Goatees & Mustaches" if any(w in name for w in ("Goatee", "Mustache", "Dyke", "Patch")) else "Beards"
        if m[1]: label, group = owner(m[1]) + " " + name, "Story Characters"
        add("Facial Hair", group, label, joaat("groom_" + p[:-5] + "_001_001"), 2 if m[3] == "f" else 1, who)
if odd: print("beards with no name of ours:", sorted(odd))

# ---- colours: named by hashing the words the game's own colour names are made of -----------------------------------------
A = "black blonde brown red gray white silver blue green pink purple lilac magenta orange yellow teal turquoise violet platinum".split()
B = ("jet ombre balayage bleach dark light ash copper highlights natural medium warm golden peach strawberry caramel chestnut auburn burgundy rose neon "
     "white blue red violet brown black pink").split()
def colour_names(tgt):
    out = {}
    for pre in ("groomcolor_", "groomcolor_s01_"):
        for a in A:
            for b in [""] + B:
                h0 = part(pre + tgt + "_" + a + ("_" + b if b else "") + "_")
                for n in range(20): out.setdefault(fin(part("%03d" % n, h0)), (b + " " + a if b and b not in ("ombre", "balayage", "bleach", "highlights") else a + " " + b).strip())
    return out
SHADE = {"black": "Blacks & Grays", "gray": "Blacks & Grays", "white": "Blacks & Grays", "silver": "Blacks & Grays", "brown": "Browns & Reds",
         "red": "Browns & Reds", "blonde": "Blondes", "platinum": "Blondes"}
def colours(cat, place, tgt, noun):
    names = colour_names(tgt)
    for p, who in sorted(wear[joaat(place)].items()):
        h = hashed(p)
        if h is None: continue
        n = names.get(h)
        if n:
            words_ = n.split(); hue = next((w for w in words_ if w in SHADE), words_[-1])
            label = " ".join({"bleach": "Bleached", "highlights": "Highlights"}.get(w, w.capitalize()) for w in words_)
            if "Bleached" in label: label = "Bleached " + label.replace(" Bleached", "")
            add(cat, SHADE.get(hue, "Bright Colors"), label, h, sexes(who), who)
        else: add(cat, "Unnamed Shades", noun, h, sexes(who), who)
colours("Hair Color", "haircolor", "hair", "Hair Color")
colours("Facial Hair & Brow Color", "beardcolor", "beard", "Beard Color")

# ---- makeup and tattoos: numbered, by where they go ----------------------------------------------------------------------
for place, noun, group in (("makeupfacefull", "Full Face Makeup", "Full Face"), ("makeuplipstick", "Lipstick", "Lipstick"), ("makeupeyeliner", "Eyeliner", "Eyeliner"),
                           ("makeupeyeshadow", "Eyeshadow", "Eyeshadow"), ("makeupblush", "Blush", "Blush & Glitter"), ("makeupbodyglitter", "Body Glitter", "Blush & Glitter")):
    for p, who in sorted(wear[joaat(place)].items()):
        if hashed(p) is not None: add("Makeup", group, noun, hashed(p), sexes(who), who)
def region(side, where, key):
    s = {"left": "Left ", "right": "Right "}.get(side, "")
    if key.startswith("hand") or key in ("fingers", "wrist"): return "Hands & Wrists"
    if key.startswith("arm") or key in ("forearm", "shoulder", "elbow"):
        if not s: return "Both Arms"
        if "sleeve" in key: return s + "Sleeve"
        return s + ("Forearm & Elbow" if "elbow" in key or "forearm" in key or partl.startswith("lower") else "Shoulder & Upper Arm")
    if key.startswith("leg") or key in ("thigh", "calf", "knee", "ankle"): return (s or "Both ") + ("Leg" if s else "Legs")
    if key in ("foot", "feet"): return "Feet"
    if key.startswith("back") or key == "spine": return "Back"
    if key in ("neck", "throat", "collar"): return "Neck & Collarbone"
    if key.startswith("face") or key in ("head", "scalp"): return "Face & Head"
    if key in ("chest", "breast", "sternum"): return "Chest"
    if key in ("stomach", "belly", "abdomen", "ribs", "side"): return "Stomach & Ribs"
    if key in ("hip", "butt", "groin", "pelvis", "waist"): return "Hips & Butt"
    return "Whole Torso"
for place in sorted(set(wear) & set(tattoo)):
    side, where, partl, key = tattoo[place]
    at = partl.replace("%s", where)
    at = at.replace(", all of it", "").replace(", center", " Center").replace(", front", " Front").replace(", back", " Back")
    label = " ".join(w[0].upper() + w[1:] for w in ({"both": "", "": ""}.get(side, side) + " " + at).split()) + " Tattoo"
    for p, who in sorted(wear[place].items()):
        if hashed(p) is not None: add("Tattoos", region(side, where, key), label, hashed(p), sexes(who), who)
        else: left["Tattoos", "not a tattoo item"] += 1

# ---- who wears it: few people for many pieces, so looking through a list brings few kits in -------------------------------
pins = defaultdict(list)
for sex, ok in ((1, "mM"), (2, "fF"), (0, "mMfF")):
    todo = {r[3]: {w for w in r[5] if bodies[w] in ok} or set(r[5]) for r in rows if r[4] == sex}
    cover = defaultdict(set)
    for it, who in todo.items():
        for w in who: cover[w].add(it)
    best = {w: len(s) for w, s in cover.items()}
    for it, who in todo.items():  # the ones who wear the most of these first, story models last; two each (one of each sex for both)
        v = sorted(who, key=lambda w: (bodies[w] in "MF", w.startswith(("cs_", "u_", "player_")), -best[w], w))
        if sex == 0:
            f, m = [w for w in v if bodies[w] in "fF"], [w for w in v if bodies[w] in "mM"]
            pins[it] = f[:2] + m[:2]
        else: pins[it] = v[:2]

# ---- written -----------------------------------------------------------------------------------------------------------
index = {s: i for i, s in reversed(list(enumerate(strs)))}
new = []
def text(s):
    if s not in index: index[s] = len(strs) + len(new); new.append(s)
    return index[s]
out, seen = [], Counter()
many = Counter((r[0], g, r[2]) for r in rows for g in ((1, 2) if r[4] == 0 else (r[4],)))
order = sorted(rows, key=lambda r: (r[0], r[1] == "Story Characters", r[1] == "Unnamed Shades", r[1], r[2], r[3]))
for cat, group, label, item, gender, who in order:
    gs = (1, 2) if gender == 0 else (gender,)
    n = max(seen[cat, g, label] for g in gs) + 1
    for g in gs: seen[cat, g, label] = n
    if max(many[cat, g, label] for g in gs) > 1: label = "%s %d" % (label, n)
    out.append("    {0x%08Xu, 0x%08Xu, %d, %d, %d, %d, %d},\n" % (item, PACK, cat, text(label), text(group), gender, KIND))
a, b = table("kStr[]")
src = src[:b] + "".join('    "%s", // people\n' % s for s in new) + src[b:]
if not src[:b].rstrip().endswith(","): raise SystemExit("kStr's last line has no comma")
a, b = table("kExtras[]")
src = src[:b] + MARK + "".join(out) + src[b:]
a, b = table("kKitPins[]")
lines = [l + "\n" for l in src[a:b].splitlines()]
first = lambda l: int(re.match(r"\s*\{0x([0-9A-Fa-f]+)", l)[1], 16)
have = [l for l in lines if re.match(r"\s*\{0x", l)]
if len(have) != len(lines): raise SystemExit("kKitPins has other lines in it")
for it, who in pins.items(): have += ["    {0x%08Xu, 0x%016Xull}, // people\n" % (it, model_key(w)) for w in who]
src = src[:a] + "".join(sorted(have, key=first)) + src[b:]
open(INC, "w", encoding="utf8").write(src)
print("rows:", dict(Counter(cats[r[0]] for r in rows)))
for c in ("Hairstyles", "Hair Color", "Facial Hair", "Facial Hair & Brow Color", "Makeup", "Tattoos"):
    for g, t in ((1, "men"), (2, "women")):
        v = Counter(r[1] for r in rows if r[0] == cats.index(c) and r[4] in (0, g))
        print(c, t, sum(v.values()), dict(v))
print("left out:", {" / ".join(k): v for k, v in left.items()}, "strings", len(strs) + len(new), "people for the pins", len({w for v in pins.values() for w in v}))
