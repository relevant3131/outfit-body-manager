"""
omcore.py - SolaceVI: everything but the window.

  * Library   the outfits and body types, one JSON file each, in the folder the in-game menu uses
              (<mods folder>\\SolaceVI\\library\\{outfits,bodies,both}). The game and this app read and write
              the same files, so both always show the same list. "both" holds an outfit and a body shape saved together.
  * Files     a look as a .json file to keep or send (Export File), and back in (Import File), checked like a code.
  * Codes     share codes: OUTFIT1-..., BODY1-... and BOTH1-... (version byte, zlib JSON, CRC32), checked strictly
              before anything is saved. FLOCK2- codes from the old app still import.
  * GameDir   finds the game's mods folder, checks the in-game menu and ViceHook are installed, and imports the
              outfits saved in the menu's Wardrobe > Outfits slots (outfits.ini).

No GUI code in here. Self-test: python omcore.py
"""
import base64
import json
import math
import os
import random
import re
import shutil
import struct
import time
import zlib
from dataclasses import dataclass, field
from pathlib import Path

import carry

DATA_DIR = "SolaceVI"          # <mods>\\SolaceVI: the in-game menu's own folder
APP_NAME = "SolaceVI"
DISCORD_INVITE = "https://discord.gg/kd5SGZCt8M"
VICEHOOK_URL = "https://github.com/0x000NULL/vicehook/releases/latest"  # the in-game menu needs ViceHook
REPO = "relevant3131/outfit-body-manager"  # where releases come from (update.cfg next to the app can name another)
RELEASES_API = "https://api.github.com/repos/{repo}/releases/latest"

OUTFITS, BODIES, BOTH = "outfits", "bodies", "both"
# 1.3.3 (Nate: "outfits/body/outfitsandbody/poses/scenes/themes all in the app"): the Director's poses and scenes and the
# menu's themes, files of the same library (library\poses, \scenes, \themes), each with a code of its own
POSES, SCENES, THEMES = "poses", "scenes", "themes"
EXTRAS = (POSES, SCENES, THEMES)
KINDS = (OUTFITS, BODIES, BOTH) + EXTRAS
TYPE_OF = {OUTFITS: "outfit", BODIES: "body", BOTH: "both", POSES: "pose", SCENES: "scene", THEMES: "theme"}
PREFIX = {OUTFITS: "OUTFIT", BODIES: "BODY", BOTH: "BOTH", POSES: "POSE", SCENES: "SCENE", THEMES: "THEME"}
MAX_DATA = 160 * 1024  # a pose, scene or theme as JSON (a scene: 12 people with their outfits)
WHO = ("jason", "lucia", "")
MAX_NAME = 48
MAX_OUTFIT = 64 * 1024
MAX_CODE = 96000  # 1.3.3: a scene of 12 people, each in a full outfit, makes a long code
MAX_DECODED = 256 * 1024

# One piece of the wardrobe's 1:1 outfit list (what Save Current As writes and the menu's My Outfits keep), e.g.
#   12510F45   live:5FBE6413   =ADB206B7:F87BA513[:key]   wear:<16 hex>:<n>   look:<n>
# Only the in-game menu reads these (it puts them on); nothing here writes them into an .ini file. So a piece is
# checked for what could do harm (line breaks, separators, other characters, length), not against today's formats, so
# outfits saved with pieces a newer menu adds still show up.
TOKEN_RE = re.compile(r"^[A-Za-z0-9:=._-]{1,80}$")
KEY_RE = re.compile(r"^[a-z0-9_]{1,40}$")
SHAPE_GROUPS = ("body", "face", "fit", "bounce")


class CodeError(ValueError):
    """A share code, a library file or an argument that isn't valid."""


# ---------------------------------------------------------------------------------------------------------------------
# validation
# ---------------------------------------------------------------------------------------------------------------------

def clean_name(name):
    if not isinstance(name, str):
        raise CodeError("the name isn't text")
    name = "".join(c for c in name if c.isprintable()).strip()[:MAX_NAME]
    if not name:
        raise CodeError("the name is empty")
    return name


def clean_outfit(outfit):
    if not isinstance(outfit, str) or not outfit or len(outfit) > MAX_OUTFIT:
        raise CodeError("not an outfit")
    tokens = [t for t in outfit.split(",") if t]
    if not tokens or len(tokens) > 2000:
        raise CodeError("not an outfit")
    for i, t in enumerate(tokens):
        if not TOKEN_RE.match(t):
            raise CodeError(f"piece {i + 1} isn't one the menu knows ({t[:24]!r})")
    return ",".join(tokens)


def clean_fit(fit):
    """2.0.1: an outfit's clothes fit (centimetres by row), or None: saved before it was kept, or not one (the outfit goes without it)."""
    try:
        return clean_shape({"fit": fit})["fit"]
    except CodeError:
        return None


SWAP_KEYS = ("face_of", "body_of")
MODEL_RE = re.compile(r"^[a-z0-9_]{0,64}$")
STYLE_RE = re.compile(r"^[0-9A-F]{8}:[0-9A-F]{8}:[0-9A-F]{16}:[0-9A-F]{8}:-?[0-9]$")  # item:category:key:gender (1.1.0)


def clean_shape(shape):
    if not isinstance(shape, dict):
        raise CodeError("the body shape isn't an object")
    out = {}
    for g in SHAPE_GROUPS:
        vals = shape.get(g, {})
        if not isinstance(vals, dict) or len(vals) > 256:
            raise CodeError(f"body shape: bad {g}")
        clean = {}
        for k, v in vals.items():
            if not isinstance(k, str) or not KEY_RE.match(k):
                raise CodeError(f"body shape: bad key {k!r}")
            if isinstance(v, bool) or not isinstance(v, (int, float)) or v != v or not -500 <= v <= 500:
                raise CodeError(f"body shape: {g}.{k} isn't a number the menu takes")
            clean[k] = round(float(v), 3)
        out[g] = clean
    size = shape.get("size", 100)
    if isinstance(size, bool) or not isinstance(size, (int, float)) or not 50 <= size <= 300:
        raise CodeError("body shape: bad size")
    out["size"] = float(size)
    stand = shape.get("stand", True)
    if not isinstance(stand, bool):
        raise CodeError("body shape: bad stand")
    out["stand"] = stand
    if shape.get("who") in ("jason", "lucia"):
        out["who"] = shape["who"]
    # Everything below is optional: a value that isn't right is left out and the rest is kept, so a code never stops
    # working because one extra part of it is off (codes are kept forever: see encode).
    for k in SWAP_KEYS:  # 1.1.0: whose face / body (a model name, or 0x and the model's key; "" for the character's own)
        v = shape.get(k)
        if isinstance(v, str) and MODEL_RE.match(v):
            out[k] = v
    style = shape.get("style")  # 1.1.0: everything that isn't clothes (hair, make-up, brows, nails, tattoos), by key
    if isinstance(style, list):
        out["style"] = [x for x in style if isinstance(x, str) and STYLE_RE.match(x)][:64]
    for k in PART_KEYS:  # 1.1.1: the swapped face / body itself (whose, the exact pieces, skin tone and body controls)
        part = clean_part(shape.get(k))
        if part:
            out[k] = part
    for k, v in shape.items():  # what a newer version adds is passed on as it is (only plain, bounded values)
        if k not in out and k not in SHAPE_GROUPS and k not in KNOWN_SHAPE_KEYS and isinstance(k, str) and KEY_RE.match(k):
            v = plain_value(v)
            if v is not None:
                out[k] = v
    return out


LEAD_SIZE = {"jason": 1.027, "lucia": 0.942}  # their own size in the game


def shown_size(shape: dict, who: str = "") -> float:
    """2.0.0 beta 32: Body Size as the in-game menu shows it: 100% is the normal size of whoever's body the look has. The save itself
    keeps a share of Jason's or Lucia's own size, which older versions read."""
    size, part = float(shape.get("size", 100)), shape.get("body_part")
    own = LEAD_SIZE.get(who or shape.get("who", ""))
    m = re.match(r"size=([0-9.]+)(;|$)", part.get("shape", "")) if isinstance(part, dict) else None
    if not own or not shape.get("body_of") or not m or not 0.8 < float(m[1]) < 1.3:
        return size
    # saved before heights were matched: the menu gives them the person's own size (faces.cpp: slidersGoOnAfter, sizeFromSwap)
    if not shape.get("own_body") or (not shape.get("size_worn") and min(abs(size - 97), abs(size - 100)) < 0.05):
        return 100.0
    usual = min(125 / own, max(85.0, round(float(m[1]) / own * 100, 1)))
    if abs(usual - 100) < 0.5 or (size == 100 and abs(usual - 100) < 1.5):
        usual = 100.0
    return size / usual * 100


PART_KEYS = ("face_part", "body_part")
KNOWN_SHAPE_KEYS = ("size", "stand", "who") + SWAP_KEYS + ("style",) + PART_KEYS
PART_MODEL_RE = re.compile(r"^(0x[0-9a-f]{1,16}|[a-z0-9_]{1,64})$")
PIECES_RE = re.compile(r"^[0-9A-Fa-f:;-]{0,16000}$")  # item:category:key:keyhi:gender:keyed;...
BODYSTR_RE = re.compile(r"^[0-9A-Za-z=.;:+_-]{0,8000}$")  # size=100;0A1B2C3D=12.5;...


def clean_part(part):
    """A face_part / body_part, or None if it isn't one."""
    if not isinstance(part, dict):
        return None
    model = part.get("model")
    if not isinstance(model, str) or not PART_MODEL_RE.match(model):
        return None
    out = {"model": model}
    for k in ("id", "name"):
        v = part.get(k, "")
        if isinstance(v, str):
            v = "".join(c for c in v if c.isprintable())[:64]
            if k == "id" and not MODEL_RE.match(v):
                v = ""
            out[k] = v
    for k, rx in (("pieces", PIECES_RE), ("skin", PIECES_RE), ("shape", BODYSTR_RE)):
        v = part.get(k)
        if isinstance(v, str) and rx.match(v):
            out[k] = v
    for k in ("bylook", "matched"):
        if part.get(k) is True:
            out[k] = True
    look = part.get("look")  # 1.3.1: which of the person's looks; without it the game takes their first
    if out.get("bylook") and isinstance(look, int) and not isinstance(look, bool) and 0 < look <= 255:
        out["look"] = look
    if not out.get("pieces") and not out.get("bylook") and not out.get("matched"):
        return None
    return out


def plain_value(v, depth=0):
    """A JSON value made only of short strings, finite numbers, booleans and small lists / objects, else None."""
    if depth > 4:
        return None
    if isinstance(v, bool) or v is None:
        return v
    if isinstance(v, (int, float)):
        return v if v == v and abs(v) < 1e12 else None
    if isinstance(v, str):
        return v if len(v) <= 16000 and v.isprintable() else None
    if isinstance(v, list) and len(v) <= 256:
        items = [plain_value(x, depth + 1) for x in v]
        return None if any(x is None and y is not None for x, y in zip(items, v)) else items
    if isinstance(v, dict) and len(v) <= 256:
        out = {}
        for k, x in v.items():
            if isinstance(k, str) and KEY_RE.match(k):
                x2 = plain_value(x, depth + 1)
                if x2 is not None or x is None:
                    out[k] = x2
        return out
    return None


def person_name(model):
    """ "cs_vicki" -> "Vicki", as the menu shows people."""
    parts = [p for p in model.lower().split("_")]
    i = 0
    if parts and parts[0] in ("cs", "csc", "ig"):
        i = 1
    else:
        while i < len(parts) and i < 4 and len(parts[i]) <= 2 and len(parts) - i > 1:
            i += 1
    end = len(parts)
    while end > i + 1 and parts[end - 1].isdigit():
        end -= 1
    words = [p[:1].upper() + p[1:] for p in parts[i:end] if p]
    return " ".join(words) or model


def clean_who(who):
    if who not in WHO:
        raise CodeError("who is jason or lucia")
    return who


# ---------------------------------------------------------------------------------------------------------------------
# items and the library
# ---------------------------------------------------------------------------------------------------------------------

@dataclass
class Item:
    kind: str                 # OUTFITS, BODIES or BOTH
    name: str
    who: str = ""             # "jason", "lucia", "" (a body type for anyone)
    outfit: str = ""          # OUTFITS, BOTH: the wardrobe's 1:1 list
    shape: dict = field(default_factory=dict)  # BODIES, BOTH: the Body Shape as JSON
    created: int = 0
    file: str = ""            # its file in the library (never changes once made)
    saved_by: str = "app"
    pinned: bool = False      # shown at the top of its list, in game and here
    folder: str = ""          # 1.3.3 (Hanna: "have folders we can put them in"): the folder it's in, "" none
    face_of: str = ""         # OUTFITS: whose face the character had when it was saved (a model name, "" their own)
    body_of: str = ""         # OUTFITS: whose body
    fit: dict = None          # OUTFITS: the clothes fit it was saved with; None: saved before 2.0.1, the menu leaves it as it is
    data: dict = field(default_factory=dict)  # POSES, SCENES, THEMES: what the game saved, as it saved it

    def payload(self):
        if self.kind in EXTRAS:
            return {"name": self.name, "data": self.data}
        d = {"name": self.name, "who": self.who}
        if self.kind != BODIES:
            d["outfit"] = self.outfit
        if self.kind != OUTFITS:
            d["shape"] = self.shape
        if self.kind == OUTFITS and self.face_of:
            d["face_of"] = self.face_of
        if self.kind == OUTFITS and self.body_of:
            d["body_of"] = self.body_of
        if self.kind == OUTFITS and self.fit is not None:
            d["fit"] = self.fit  # (older versions pass it over)
        return d

    def pieces(self):
        # 1.3.2: "only:clothes" marks an outfit saved as clothes only (the menu leaves hair and makeup as they are): not a piece
        return [t for t in self.outfit.split(",") if t and not t.startswith(("only:", "hairset:", "hairdrawn:", "hair:", "self:", "under:", "picked:"))] if self.kind in (OUTFITS, BOTH) else []

    def signature(self):
        """What makes two items the same, whatever they're called."""
        if self.kind in EXTRAS:
            return self.kind, json.dumps(self.data, sort_keys=True)
        shape = json.dumps({k: v for k, v in self.shape.items() if k != "who"}, sort_keys=True)
        if self.kind == OUTFITS:
            return OUTFITS, self.who, tuple(sorted(self.outfit.split(","))), tuple(sorted((k, v) for k, v in (self.fit or {}).items() if v))  # hair and makeup too, not only pieces()
        if self.kind == BOTH:
            return BOTH, self.who, tuple(sorted(self.outfit.split(","))), shape
        return BODIES, shape


HEX_RE = re.compile(r"^#?[0-9A-Fa-f]{6}$")


# 1.3.3 (Nate: "players can redo the entire look of the menu"): every part of a theme. The menu reads the same keys
# (menu/src/themes.cpp); a colour left out is worked out from the three main ones, a number left out is the standard look.
THEME_EXTRA_COLOURS = ("header", "subtext", "accent2", "select", "select_text", "outline_color")
THEME_NUMBERS = {  # key: (lowest, highest, standard)
    "opacity": (40, 100, 91), "round": (0, 150, 100), "outline": (0, 100, 50), "glow": (0, 100, 100),
    "select_style": (0, 3, 0), "header_style": (0, 2, 0), "icons": (0, 2, 0), "top_line": (0, 1, 1),
    "text_size": (90, 115, 100), "font": (0, 2, 0),
}
SELECT_STYLES = ("Soft", "Solid", "Outline", "Bar only")
HEADER_STYLES = ("Glow", "Flat", "Band")
ICON_STYLES = ("Tiles", "Plain", "None")
FONTS = ("Standard", "Light", "Bold")


def _ready(panel, text, accent, accent2, opacity, rnd, sel, head, icons, glow):
    return {"v": 1, "panel": panel, "text": text, "accent": accent, "accent2": accent2, "opacity": opacity, "round": rnd,
            "select_style": sel, "header_style": head, "icons": icons, "glow": glow}


# the themes that come with the menu (omui.cpp readyThemes), the same in the app's theme maker
READY_THEMES = [
    ("Vice Pink", _ready("#1E0F26", "#FFE0EE", "#FF3EA5", "#8B6CFF", 92, 120, 0, 0, 0, 100)),
    ("Sunset Strip", _ready("#2A0F1E", "#FFF1DC", "#FF7A59", "#FF3EA5", 90, 100, 1, 2, 0, 80)),
    ("Ocean Drive", _ready("#062026", "#DDFFF0", "#22C7D6", "#3D8BFF", 88, 100, 0, 0, 0, 100)),
    ("Midnight Gold", _ready("#0B0B10", "#FFF1DC", "#E8C04A", "#FFA928", 96, 60, 2, 1, 1, 40)),
    ("Clean Slate", _ready("#1A2230", "#EEF1F7", "#9BB3D9", "#6E87B5", 100, 40, 3, 1, 1, 0)),
    ("Toxic", _ready("#0C1A12", "#DDFFF0", "#9BE22D", "#2FD08C", 90, 100, 1, 0, 0, 100)),
    ("Blood Moon", _ready("#160608", "#FFE0E0", "#FF3B3B", "#8B1E3F", 94, 80, 0, 2, 0, 70)),
    ("Paper", _ready("#F2F0EA", "#1B1F27", "#3D63DD", "#7A4FD8", 98, 90, 1, 1, 1, 0)),
    ("Square Mono", _ready("#111111", "#F0F0F0", "#E6E9F0", "#9AA0AA", 100, 0, 2, 1, 2, 0)),
]
STANDARD_THEME = {"v": 1, "panel": "#0A0E16", "text": "#EEF1F7", "accent": "#3D8BFF"}


def _rgb(h):
    h = str(h or "").lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) if len(h) == 6 else None


def _hex(c):
    return "#%02X%02X%02X" % tuple(max(0, min(255, int(round(v)))) for v in c)


def mix(a, b, t):
    """a moved toward b by t (0..1), as the menu's mixRgb."""
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def _lum(c):
    def ch(v):
        f = v / 255
        return f / 12.92 if f <= 0.03928 else ((f + 0.055) / 1.055) ** 2.4
    return 0.2126 * ch(c[0]) + 0.7152 * ch(c[1]) + 0.0722 * ch(c[2])


def contrast(a, b):
    la, lb = _lum(a), _lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def theme_look(d):
    """The colours and styles the menu draws for theme d, worked out the way the menu's applyTheme does (unreadable words
    are fixed the same way). Every colour as '#RRGGBB'."""
    num = {k: int(d.get(k, dv)) if _num(d.get(k, dv), lo, hi) else dv for k, (lo, hi, dv) in THEME_NUMBERS.items()}
    panel = _rgb(d.get("panel")) or (10, 14, 22)
    text = _rgb(d.get("text")) or (238, 241, 247)
    accent = _rgb(d.get("accent")) or (61, 139, 255)
    white, dark = (255, 255, 255), (16, 20, 28)
    if contrast(text, panel) < 3:
        text = white if contrast(white, panel) >= contrast(dark, panel) else dark
    header = _rgb(d.get("header")) or mix(panel, white, 0.035)
    dim, muted = mix(text, panel, 0.33), mix(text, panel, 0.55)
    sub = _rgb(d.get("subtext"))
    if sub:
        dim = sub if contrast(sub, panel) >= 2.2 else mix(text, panel, 0.33)
        muted = mix(dim, panel, 0.3)
    accent2 = _rgb(d.get("accent2")) or mix(accent, (139, 108, 255), 0.55)
    select = _rgb(d.get("select")) or accent
    behind = select if num["select_style"] == 1 else panel
    st = _rgb(d.get("select_text")) or (white if num["select_style"] == 1 else text)
    if num["select_style"] != 1 and not _rgb(d.get("select_text")) and contrast(white, panel) >= 4.5:
        st = white
    if contrast(st, behind) < 3:
        st = white if contrast(white, behind) >= contrast(dark, behind) else dark
    edge = _rgb(d.get("outline_color"))
    edge_alpha = num["outline"] * (2.2 if edge else 0.44) / 255
    edge = mix(panel, edge or white, min(1.0, edge_alpha))
    out = {"panel": _hex(panel), "header": _hex(header), "text": _hex(text), "subtext": _hex(dim), "muted": _hex(muted),
           "accent": _hex(accent), "accent2": _hex(accent2), "select": _hex(select), "select_text": _hex(st), "edge": _hex(edge)}
    out.update(num)
    return out


def _num(v, lo, hi):
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and lo <= v <= hi


def clean_data(kind, d):
    """A pose, scene or theme as the game reads it, checked: a code can't carry anything else into the game. Keys a later
    version adds are kept when they're plain values, so codes made by newer versions still import."""
    if not isinstance(d, dict):
        raise CodeError(f"that {TYPE_OF[kind]} is damaged")
    if len(json.dumps(d)) > MAX_DATA:
        raise CodeError(f"that {TYPE_OF[kind]} is too big")
    if kind == THEMES:
        for k in ("accent", "panel", "text"):
            if not isinstance(d.get(k), str) or not HEX_RE.match(d[k]):
                raise CodeError("that theme's colours are damaged")
        for k in THEME_EXTRA_COLOURS:
            if k in d and (not isinstance(d[k], str) or not (d[k] == "" or HEX_RE.match(d[k]))):
                raise CodeError("that theme's colours are damaged")
        for k, (lo, hi, _dv) in THEME_NUMBERS.items():
            if k in d and not _num(d[k], lo, hi):
                raise CodeError("that theme's numbers are out of range")
    elif kind == POSES:
        if not isinstance(d.get("pose"), str) or not d["pose"] or len(d["pose"]) > 4000:
            raise CodeError("that pose is damaged")
    elif kind == SCENES:
        people = d.get("people")
        if not isinstance(people, list) or not 1 <= len(people) <= 12:
            raise CodeError("a scene has 1 to 12 people")
        for p in people:
            if not isinstance(p, dict) or not isinstance(p.get("model"), str) or not re.match(r"^[0-9A-Fa-f]{1,16}$", p["model"]):
                raise CodeError("a person in that scene is damaged")
            for k, lim in (("x", 200), ("y", 200), ("z", 50), ("h", 1000)):
                if not _num(p.get(k, 0), -lim, lim):
                    raise CodeError("a person in that scene is in a broken place")
            for k in ("name", "anim", "anim_name", "pose", "sizes"):
                if k in p and (not isinstance(p[k], str) or len(p[k]) > 8000):
                    raise CodeError("a person in that scene is damaged")
            if "outfit" in p:  # the same pieces an outfit code may carry
                if not isinstance(p["outfit"], str):
                    raise CodeError("a person in that scene is damaged")
                if p["outfit"]:
                    clean_outfit(p["outfit"])
        spot = d.get("spot")
        if spot is not None and (not isinstance(spot, dict) or not all(_num(spot.get(k, 0), -100000, 100000) for k in ("x", "y", "z", "h"))):
            raise CodeError("that scene's place is damaged")
        if "weather" in d and (not isinstance(d["weather"], str) or len(d["weather"]) > 40):
            raise CodeError("that scene's weather is damaged")
    return json.loads(json.dumps(d))


def validate(item: Item) -> Item:
    if item.kind not in KINDS:
        raise CodeError("unknown kind")
    item.name = clean_name(item.name)
    if item.kind in EXTRAS:
        item.who, item.outfit, item.shape, item.face_of, item.body_of = "", "", {}, "", ""
        item.data = clean_data(item.kind, item.data)
        if isinstance(item.created, bool) or not isinstance(item.created, int) or not 0 <= item.created <= 4_102_444_800:
            raise CodeError("bad date")
        return item
    item.who = clean_who(item.who)
    if item.kind != BODIES:
        item.outfit = clean_outfit(item.outfit)
        if not item.who:
            raise CodeError("an outfit is Jason's or Lucia's")
    else:
        item.outfit = ""
    item.shape = clean_shape(item.shape) if item.kind != OUTFITS else {}
    for attr in ("face_of", "body_of"):
        v = getattr(item, attr)
        setattr(item, attr, v if item.kind == OUTFITS and isinstance(v, str) and MODEL_RE.match(v) else "")
    item.fit = clean_fit(item.fit) if item.kind == OUTFITS and item.fit is not None else None
    if isinstance(item.created, bool) or not isinstance(item.created, int) or not 0 <= item.created <= 4_102_444_800:
        raise CodeError("bad date")
    return item


WINDOWS_KEEPS = {"con", "prn", "aux", "nul"} | {f"{p}{n}" for p in ("com", "lpt") for n in range(1, 10)}  # no file can be called these


def slug(name):
    s = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")[:40].strip("-")
    return s + "-1" if s in WINDOWS_KEEPS else s or "item"


def file_name(name):
    """A look's name as a file name Windows takes: "Night: Out?" -> "Night Out.json"."""
    s = re.sub(r'[<>:"/\\|?*\x00-\x1f]+', " ", name)
    s = re.sub(r" +", " ", s).strip(" .")
    return (s + " look" if s.split(".")[0].strip().lower() in WINDOWS_KEEPS else s or "look") + ".json"


def clean_folder(name) -> str:
    """A folder's name as the game and the app keep it: plain text, at most 32 characters, "" for none."""
    if not isinstance(name, str):
        return ""
    name = "".join(c for c in name if c >= " " and c != "\x7f").strip()
    return name[:32]


def write_atomic(path: Path, text: str):
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8", newline="\n")
    os.replace(tmp, path)


class Library:
    """The shared library: <root>\\outfits\\*.json, <root>\\bodies\\*.json and <root>\\both\\*.json (the menu's format)."""

    def __init__(self, root):
        self.root = Path(root)
        for k in KINDS:
            (self.root / k).mkdir(parents=True, exist_ok=True)

    def folder(self, kind):
        return self.root / kind

    def stamp(self):
        """Changes whenever a file is added, changed or removed (to notice the game's saves)."""
        parts = []
        for k in KINDS:
            try:
                for e in os.scandir(self.folder(k)):
                    if e.name.endswith(".json"):
                        st = e.stat()
                        parts.append((k, e.name, st.st_mtime_ns, st.st_size))
            except OSError:
                pass
        return tuple(sorted(parts))

    def read(self, kind, file) -> Item:
        try:
            d = json.loads((self.folder(kind) / file).read_text("utf-8"))
        except (OSError, ValueError) as e:
            raise CodeError(f"can't read {file}: {e}")
        if not isinstance(d, dict) or d.get("type") != TYPE_OF[kind]:
            raise CodeError(f"{file} isn't {TYPE_OF[kind]}")
        return self.from_json(kind, d, file)

    @staticmethod
    def from_json(kind, d, file="") -> Item:
        created = d.get("created", 0)
        if kind in EXTRAS:
            return validate(Item(kind=kind, name=d.get("name", ""), data=d.get("data", {}), created=created if isinstance(created, int) else 0,
                                 file=file, saved_by=str(d.get("saved_by", ""))[:16], pinned=d.get("pinned") is True))
        item = Item(kind=kind, name=d.get("name", ""), who=d.get("who", "") or "", outfit=d.get("outfit", "") or "",
                    shape=d.get("shape", {}) if kind != OUTFITS else {}, created=created if isinstance(created, int) else 0,
                    file=file, saved_by=str(d.get("saved_by", ""))[:16], pinned=d.get("pinned") is True,
                    folder=clean_folder(d.get("folder", "")),
                    face_of=d.get("face_of", "") if isinstance(d.get("face_of", ""), str) else "",
                    body_of=d.get("body_of", "") if isinstance(d.get("body_of", ""), str) else "", fit=d.get("fit"))
        return validate(item)

    def items(self, kind):
        out = []
        for p in sorted(self.folder(kind).glob("*.json")):
            try:
                out.append(self.read(kind, p.name))
            except CodeError:
                continue  # a file that isn't one of ours (or is half written) is left out
        out.sort(key=lambda i: (not i.pinned, i.name.lower(), i.file))
        return out

    def names(self, kind):
        return {i.name.lower() for i in self.items(kind)}

    def unique_name(self, kind, name, except_file=""):
        name = clean_name(name)
        taken = {i.name.lower() for i in self.items(kind) if i.file != except_file}
        base, n, out = name, 2, name
        while out.lower() in taken:
            suffix = f" ({n})"
            out = base[:MAX_NAME - len(suffix)] + suffix
            n += 1
        return out

    def find_same(self, item: Item):
        sig = item.signature()
        for other in self.items(item.kind):
            if other.signature() == sig:
                return other
        return None

    def write(self, item: Item) -> Item:
        item = validate(item)
        if not item.file:
            base, n = slug(item.name), 1
            while True:
                f = f"{base}.json" if n == 1 else f"{base}-{n}.json"
                if not (self.folder(item.kind) / f).exists():
                    break
                n += 1
            item.file = f
        if not item.created:
            item.created = int(time.time())
        write_atomic(self.folder(item.kind) / item.file, self.to_json(item))
        return item

    @staticmethod
    def to_json(item: Item) -> str:
        d = {"type": TYPE_OF[item.kind], "format": 1, "name": item.name}
        if item.kind in EXTRAS:
            d["data"] = item.data
        else:
            d["who"] = item.who
        if item.kind in (OUTFITS, BOTH):
            d["outfit"] = item.outfit
        if item.kind in (BODIES, BOTH):
            d["shape"] = item.shape
        d["created"] = item.created
        d["saved_by"] = item.saved_by or "app"
        if item.pinned:
            d["pinned"] = True
        if item.folder and item.kind not in EXTRAS:
            d["folder"] = clean_folder(item.folder)
        if item.face_of:
            d["face_of"] = item.face_of
        if item.body_of:
            d["body_of"] = item.body_of
        if item.kind == OUTFITS and item.fit is not None:
            d["fit"] = item.fit
        return json.dumps(d, indent=2) + "\n"

    def add(self, item: Item) -> Item:
        """A new item under a name no other item of its kind has."""
        item.file = ""
        item.name = self.unique_name(item.kind, item.name)
        return self.write(item)

    def rename(self, item: Item, name) -> Item:
        name = clean_name(name)
        if name.lower() in {i.name.lower() for i in self.items(item.kind) if i.file != item.file}:
            raise CodeError(f'there\'s already one called "{name}"')
        item.name = name
        return self.write(item)

    def duplicate(self, item: Item) -> Item:
        """A copy under the next free name: "Beach Day (2)"."""
        copy = Item(kind=item.kind, name=item.name, who=item.who, outfit=item.outfit, shape=json.loads(json.dumps(item.shape)),
                    face_of=item.face_of, body_of=item.body_of, fit=json.loads(json.dumps(item.fit)), data=json.loads(json.dumps(item.data)))
        base, n = item.name, 2
        taken = self.names(item.kind)
        while True:
            suffix = f" ({n})"
            copy.name = base[:MAX_NAME - len(suffix)] + suffix
            if copy.name.lower() not in taken:
                break
            n += 1
        return self.write(copy)

    def set_pinned(self, item: Item, on: bool) -> Item:
        item.pinned = bool(on)
        return self.write(item)

    def delete(self, item: Item):
        (self.folder(item.kind) / item.file).unlink(missing_ok=True)

    # A look as a file of its own: the same .json as in the library, so a file taken from there works too. What only says how
    # it's sorted in someone's own menu (pinned, their own folder) stays out, both ways: it comes in where everyone looks for it.
    def export_file(self, item: Item, path):
        """The look as it's saved now, in a file at path (one that's there is replaced: the save window asked)."""
        path = Path(path)
        if self.root.resolve() in path.resolve().parents:
            raise CodeError("that's the folder the game keeps your looks in. Pick another one, like your Desktop")
        write_atomic(path, self.to_json(sorted_by_menu(self.read(item.kind, item.file))))

    def export_files(self, items, folder):
        """A file each into folder; nothing in there is replaced. -> how many."""
        for item in items:
            path = free = Path(folder) / file_name(item.name)
            n = 2
            while free.exists():
                free = path.with_name(f"{path.stem} ({n}).json")
                n += 1
            self.export_file(item, free)
        return len(items)

    def import_file(self, path):
        """The look in a .json file, added under a free name. -> (the Item, True), or (the one you have, False) when it's the
        same look. CodeError says why a file isn't taken; nothing is written then."""
        item = read_file(path)
        same = self.find_same(item)
        return (same, False) if same else (self.add(item), True)


def sorted_by_menu(item: Item) -> Item:
    """Not pinned and in none of the player's own folders. Jason, Lucia or Peds picked by hand stays: "Peds/Beach" -> "Peds"."""
    top = item.folder.split("/")[0].strip()
    item.pinned, item.folder = False, top if top.lower() in ("jason", "lucia", "peds") else ""
    return item


MAX_FILE = 1024 * 1024  # the in-game menu reads no more of a file


def read_file(path) -> Item:
    """The look in an exported file, one from the library folder of any version, or one of the old app's. Checked like a code."""
    try:
        with open(path, "rb") as f:
            raw = f.read(MAX_FILE + 1)
    except OSError as e:
        raise CodeError(f"it can't be opened ({e.strerror or e})")
    if len(raw) > MAX_FILE:
        raise CodeError("it's too big to be a saved look")
    try:
        d = json.loads(raw.decode("utf-8-sig"))
        json.dumps(d, allow_nan=False)  # NaN and the like: Python reads them, the menu doesn't
    except (ValueError, RecursionError):
        raise CodeError("the file is damaged, or it isn't a saved look")
    if isinstance(d, dict) and "type" not in d and isinstance(d.get("tokens"), list):
        return old_app_item(d)
    kind = next((k for k in KINDS if isinstance(d, dict) and d.get("type") == TYPE_OF[k]), None)
    if not kind:
        raise CodeError("it isn't a saved look")
    if d.get("format", 1) != 1:
        raise CodeError("it's from a newer version. Update the app first")
    item = Library.from_json(kind, d)
    if len(json.dumps(item.payload())) > MAX_DECODED:
        raise CodeError("it's too big to be a saved look")
    if kind == BODIES and not item.who:
        item.who = item.shape.get("who", "")
    item.saved_by = "app"
    return sorted_by_menu(item)


def old_app_item(d) -> Item:
    """An outfit file of the old app (format v2/v3)."""
    created = d.get("created", 0)
    return validate(Item(kind=OUTFITS, name=d.get("name", "Outfit"), who=d.get("char", ""), outfit=",".join(str(t) for t in d.get("tokens", [])),
                         created=int(created) if isinstance(created, (int, float)) else 0))


# ---------------------------------------------------------------------------------------------------------------------
# share codes
# ---------------------------------------------------------------------------------------------------------------------

# Share codes are kept forever. The format is OUTFIT1- / BODY1- / BOTH1- and base64 of: a version byte (1), zlib of the
# item's JSON, and a CRC32. It never changes: what a new version adds goes into the JSON as new keys, which older
# versions pass on as they are (clean_shape) and the game reads when it knows them. So every code made by any version
# imports in every later one (tests: CODES_1_0_0 and CODES_1_1_0 below), and new codes still import in 1.1.0.
def encode(item: Item) -> str:
    item = validate(Item(**{**item.__dict__}))
    payload = item.payload()
    for n in range(400):
        # 1.3.3 (Nate's BOTH1 code broke in Discord, where _abc_ before a '-' or at the end turns to italics and the
        # copy loses both underscores, and __abc__ to underline): a code is made without "_-", "__" or a last "_".
        # "n" is a key every version passes over; it's only there when the first try had one of those.
        raw = json.dumps({**payload, "n": n} if n else payload, separators=(",", ":"), sort_keys=True).encode("utf-8")
        body = bytes([1]) + zlib.compress(raw, 9)
        blob = body + struct.pack(">I", zlib.crc32(body))
        text = base64.urlsafe_b64encode(blob).rstrip(b"=").decode("ascii")
        if "_-" not in text and "__" not in text and not text.endswith("_"):
            break
    return f"{PREFIX[item.kind]}1-" + text


def _crc_ok(text):
    try:
        blob = base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))
    except Exception:
        return False
    return len(blob) >= 6 and struct.pack(">I", zlib.crc32(blob[:-4])) == blob[-4:]


def _fails_at(text, states=None, same=0):
    """Where the code stops making sense, as a character of the text (its length when it all unpacks). states: the
    unpacker kept every 16 bytes along another text that matches this one for its first `same` characters."""
    try:
        blob = base64.urlsafe_b64decode(text[: len(text) - len(text) % 4])
    except Exception:
        return 0
    start, d = 1, None
    if states:
        k = max(1, (same * 3) // 4 - 1) // 16 * 16
        while k > 1 and k not in states:
            k -= 16
        if k in states:
            start, d = k, states[k][0].copy()
    if d is None:
        start, d = 1, zlib.decompressobj()
    for k in range(start, len(blob)):
        try:
            d.decompress(blob[k:k + 1])
        except zlib.error:
            return k * 4 // 3
        if d.eof:
            break
    return len(text)


def _states(text):
    blob = base64.urlsafe_b64decode(text[: len(text) - len(text) % 4])
    d, out, made = zlib.decompressobj(), {}, 0
    for k in range(1, len(blob)):
        if k % 16 == 0:
            out[k] = (d.copy(), made)
        try:
            made += len(d.decompress(blob[k:k + 1]))
        except zlib.error:
            break
    return out


_PLAIN = frozenset(range(32, 127))


def _clean(text, states, same):
    """How much of the item's text unpacks cleanly (plain characters, as our JSON is) before anything goes wrong."""
    try:
        blob = base64.urlsafe_b64decode(text[: len(text) - len(text) % 4])
    except Exception:
        return 0
    k = max(1, (same * 3) // 4 - 1) // 16 * 16
    while k > 1 and k not in states:
        k -= 16
    d, made = states[k] if k in states else (zlib.decompressobj(), 0)
    d = d.copy() if k in states else d
    start = k if k in states else 1
    for k in range(start, len(blob)):
        try:
            got = d.decompress(blob[k:k + 1])
        except zlib.error:
            return made
        for c in got:
            if c not in _PLAIN:
                return made
            made += 1
        if d.eof:
            return made + 10**6
    return made


def _italics(text):
    """Where Discord could have read _..._ as italics and dropped the two underscores: the closing one right before a
    '-' or at the end (it needs a word break after it), with no underscore inside."""
    out = []
    for j in range(1, len(text) + 1):
        if j < len(text) and text[j] != "-":
            continue
        i = j - 1
        while i >= 0 and text[i] != "_":
            out.append((i, text[:i] + "_" + text[i:j] + "_" + text[j:]))
            i -= 1
    return out


def _repair(text, depth=0, states=None):
    """A code pasted in Discord and copied back loses underscore pairs: _abc_ shows as italics, and the copy keeps abc.
    Puts the pairs back, checked by the code's own CRC, so a wrong guess is never taken. Up to three pairs; any one pair
    (or __abc__, underlined) near where the unpacking goes wrong, as a last try."""
    if depth >= 3 or len(text) > MAX_CODE:
        return None
    spots = _italics(text)
    for i, cand in spots:
        if _crc_ok(cand):
            return cand
    f = _fails_at(text)
    if depth == 0 and len(spots) <= 500:  # two pairs, every way, when there aren't many places
        for a in range(len(spots)):
            i1, c1 = spots[a]
            for i2, c2 in _italics(c1):
                if i2 > i1 + 1 and _crc_ok(c2):
                    return c2
    if depth < 2:  # more than one pair: go on from the guesses that unpack furthest
        states = _states(text)
        here = _clean(text, states, 0)
        best = sorted(((_clean(c, states, i), c) for i, c in spots), key=lambda x: -x[0])[:6]
        for at, cand in best:
            if at > here + 8:
                deeper = _repair(cand, depth + 1)
                if deeper:
                    return deeper
    if depth == 0:
        for i in range(min(len(text), f + 3), max(0, f - 240) - 1, -1):
            nxt = text.find("_", i)
            end = len(text) if nxt < 0 else min(nxt, i + 60)
            for mark in ("_", "__"):
                for j in range(i + 1, end + 1):
                    cand = text[:i] + mark + text[i:j] + mark + text[j:]
                    if _crc_ok(cand):
                        return cand
    return None

def _unpack(text, version, most=MAX_DECODED):
    try:
        blob = base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))
    except Exception:
        raise CodeError("the code isn't valid (it was cut or changed)")
    if len(blob) < 6:
        raise CodeError("the code is too short (was it cut off?)")
    body, crc = blob[:-4], blob[-4:]
    if struct.pack(">I", zlib.crc32(body)) != crc:
        fixed = _repair(text)  # 1.3.3: a chat app took some underscores out (Nate's BOTH1 code from Discord)
        if fixed is None:
            raise CodeError("the code was copied wrong (a part is missing or changed)")
        blob = base64.urlsafe_b64decode(fixed + "=" * (-len(fixed) % 4))
        body = blob[:-4]
    if body[0] != version:
        raise CodeError("the code's version doesn't match")
    d = zlib.decompressobj()
    try:
        raw = d.decompress(body[1:], most)
    except zlib.error:
        raise CodeError("the code is damaged")
    if d.unconsumed_tail:
        raise CodeError("the code is too big")
    try:
        return json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, ValueError):
        raise CodeError("the code is damaged")


def decode(code: str) -> Item:
    code = "".join(code.split())  # chat apps wrap and pad long codes
    if len(code) > MAX_CODE:
        raise CodeError("that's too long to be a code")
    if is_all_code(code):
        raise CodeError("that code has every look in it: import it in the app's Import a code box")
    m = re.match(r"^(OUTFIT|BODY|BOTH|POSE|SCENE|THEME|FLOCK)(\d{1,3})-([A-Za-z0-9_-]+)$", code)
    if not m:
        raise CodeError("that isn't one of our codes (they start with OUTFIT1-, BODY1-, BOTH1-, POSE1-, SCENE1- or THEME1-)")
    prefix, version, text = m.group(1), int(m.group(2)), m.group(3)
    if prefix == "FLOCK":
        if version != 2:
            raise CodeError("this old code is from a version that never worked: ask for a new one")
        d = _unpack(text, 2)
        if not isinstance(d, dict) or not isinstance(d.get("tokens"), list):
            raise CodeError("the code is damaged")
        item = Item(kind=OUTFITS, name=d.get("name", "Outfit"), who=d.get("char", ""),
                    outfit=",".join(str(t) for t in d["tokens"]))
        return validate(item)
    if version != 1:
        raise CodeError(f"this code is from a newer version (v{version}): update with update.bat")
    d = _unpack(text, 1)
    if not isinstance(d, dict):
        raise CodeError("the code is damaged")
    if prefix in ("POSE", "SCENE", "THEME"):
        kind = {"POSE": POSES, "SCENE": SCENES, "THEME": THEMES}[prefix]
        return validate(Item(kind=kind, name=d.get("name", ""), data=d.get("data", {})))
    kind = {"OUTFIT": OUTFITS, "BODY": BODIES, "BOTH": BOTH}[prefix]
    item = Item(kind=kind, name=d.get("name", ""), who=d.get("who", "") or "",
                outfit=d.get("outfit", "") if kind != BODIES else "",
                shape=d.get("shape", {}) if kind != OUTFITS else {},
                face_of=d.get("face_of", "") if isinstance(d.get("face_of", ""), str) else "",
                body_of=d.get("body_of", "") if isinstance(d.get("body_of", ""), str) else "", fit=d.get("fit"))
    if kind == BODIES and not item.who and isinstance(item.shape, dict) and item.shape.get("who") in ("jason", "lucia"):
        item.who = item.shape["who"]
    return validate(item)


# Every look in one code (for moving to or from the menu on a VI:MP server): ALL1- and the same packing, with a list of the
# looks as their own codes hold them, each with its type. The codes above stay exactly as they are.
MAX_ALL_CODE = 6_000_000
MAX_ALL_DECODED = 24 * 1024 * 1024
MAX_ALL_LOOKS = 2000


def is_all_code(code) -> bool:
    return bool(re.match(r"^\s*ALL\d{1,3}-", code or ""))


def encode_all(items) -> str:
    """One code with every outfit, body and character of items (poses, scenes and themes have codes of their own)."""
    looks = []
    for item in items:
        if item.kind in EXTRAS:
            continue
        item = validate(Item(**{**item.__dict__}))
        d = {"type": TYPE_OF[item.kind], **item.payload(), "created": item.created}
        if item.folder:
            d["folder"] = clean_folder(item.folder)
        if item.pinned:
            d["pinned"] = True
        looks.append(d)
    if not looks:
        raise CodeError("there's nothing saved yet")
    text = ""
    for n in range(400):  # as encode: without what a chat app takes for italics or underline
        d = {"looks": looks}
        if n:
            d["n"] = n
        raw = json.dumps(d, separators=(",", ":"), sort_keys=True).encode("utf-8")
        if len(raw) > MAX_ALL_DECODED:
            raise CodeError("that's too much for one code")
        body = bytes([1]) + zlib.compress(raw, 9)
        text = base64.urlsafe_b64encode(body + struct.pack(">I", zlib.crc32(body))).rstrip(b"=").decode("ascii")
        if ("_-" not in text and "__" not in text and not text.endswith("_")) or (len(raw) > 60000 and n > 2):
            break
    return "ALL1-" + text


def decode_all(code: str):
    """The looks of an ALL1- code, and how many of them couldn't be read."""
    code = "".join(code.split())
    m = re.match(r"^ALL(\d{1,3})-([A-Za-z0-9_-]+)$", code)
    if not m or len(code) > MAX_ALL_CODE:
        raise CodeError("that isn't a code with every look in it")
    if m.group(1) != "1":
        raise CodeError("this code is from a newer version: update first")
    d = _unpack(m.group(2), 1, MAX_ALL_DECODED)
    looks = d.get("looks") if isinstance(d, dict) else None
    if not isinstance(looks, list) or len(looks) > MAX_ALL_LOOKS:
        raise CodeError("the code is damaged")
    kinds, items, bad = {TYPE_OF[k]: k for k in (OUTFITS, BODIES, BOTH)}, [], 0
    for x in looks:
        try:
            kind = kinds[x["type"]]
            who = x.get("who") or (x.get("shape") or {}).get("who") or ""
            created = x.get("created", 0)
            item = Item(kind=kind, name=x.get("name", ""), who=who if who in ("jason", "lucia") else "", outfit=x.get("outfit", "") if kind != BODIES else "",
                        shape=x.get("shape", {}) if kind != OUTFITS else {}, created=created if isinstance(created, int) and not isinstance(created, bool) else 0,
                        pinned=x.get("pinned") is True, folder=clean_folder(x.get("folder", "")),
                        face_of=x.get("face_of", "") if isinstance(x.get("face_of", ""), str) else "",
                        body_of=x.get("body_of", "") if isinstance(x.get("body_of", ""), str) else "", fit=x.get("fit"))
            items.append(validate(item))
        except (CodeError, KeyError, TypeError, AttributeError):
            bad += 1
    if not items:
        raise CodeError("there are no looks in that code")
    return items, bad


# ---------------------------------------------------------------------------------------------------------------------
# updates
# ---------------------------------------------------------------------------------------------------------------------

def _vtuple(v):
    m = re.match(r"^v?(\d+)\.(\d+)\.(\d+)", str(v).strip())
    return tuple(int(x) for x in m.groups()) if m else None


def update_offer(release, current):
    """GitHub's latest release (its API's JSON) against the running version. -> {"version", "url", "notes"} when there's
    one to install, else None. Like update.bat: any other version is offered (releases were renumbered once), but only a
    full release that has the portable zip update.bat installs. 2.0.0: a beta ("2.0.0 beta 1") is offered the release it
    leads up to and anything after that, never an older one: it's ahead of those."""
    if not isinstance(release, dict) or release.get("draft") or release.get("prerelease"):
        return None
    tag = _vtuple(release.get("tag_name", ""))
    have = _vtuple(current)
    beta = "beta" in str(current)
    if not tag or not have or (tag < have if beta else tag == have):
        return None
    assets = [a.get("name", "") for a in release.get("assets") or [] if isinstance(a, dict)]
    if not any(re.match(r"^SolaceVI-.*-portable\.zip$", n) for n in assets):
        return None
    notes = [ln.strip(" -*#") for ln in str(release.get("body") or "").splitlines() if ln.strip(" -*#")]
    url = release.get("html_url", "")
    return {"version": ".".join(map(str, tag)), "url": url if str(url).startswith("https://github.com/") else "",
            "notes": notes[0][:140] if notes else ""}


# ---------------------------------------------------------------------------------------------------------------------
# the game
# ---------------------------------------------------------------------------------------------------------------------

def file_sha256(path: Path):
    import hashlib
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


class GameDir:
    """The game's mods folder (with SolaceVI.asi and ViceHook.dll in it) and the menu's own folder in it,
    mods\\SolaceVI (the library, outfits.ini, settings.ini)."""

    def __init__(self, folder):
        self.mods_dir = GameDir.resolve(folder)

    @staticmethod
    def is_mods(p):
        try:
            return p.is_dir() and ((p / "SolaceVI.asi").is_file() or (p / DATA_DIR).is_dir() or carry.old_menu(p) or (p / carry.OLD).is_dir()
                                   or ((p / "ViceHook.dll").is_file() and p.name.lower() == "mods"))
        except OSError:
            return False  # a folder Windows won't let us look into

    @staticmethod
    def resolve(folder):
        """Accepts the folder the emulator runs from (with the mods folder in it), the mods folder, or the menu's own
        folder in it (mods\\SolaceVI). -> the mods folder or None."""
        if not folder:
            return None
        p = Path(folder)
        for cand in (p, p / "mods", p.parent):
            if GameDir.is_mods(cand):
                return cand
        return None

    @staticmethod
    def recorded():
        """Mods folders install.bat wrote down (installs.txt: a mods folder a line; 1.0 wrote package|arg|mods).
        -> [Path of the folder the emulator runs from], existing ones only, no repeats."""
        base = os.environ.get("LOCALAPPDATA")
        out, seen = [], set()
        if not base:
            return out
        try:
            lines = (Path(base) / "SolaceVI" / "installs.txt").read_text("utf-8", errors="replace").splitlines()
        except OSError:
            return out
        for line in lines:
            mods = line.strip().split("|")[-1].strip()
            if not mods:
                continue
            m = GameDir.resolve(mods)
            if m and str(m).lower() not in seen:
                seen.add(str(m).lower())
                out.append(m.parent if m.name.lower() == "mods" else m)  # 1.4.4: VISE's plugins folder is named itself
        return out

    def found(self):
        return self.mods_dir is not None

    @property
    def mods(self):
        return self.mods_dir

    @property
    def data(self):
        return self.mods_dir / DATA_DIR if self.mods_dir else None

    def library_root(self):
        return self.data / "library"

    def status(self):
        """What's installed: {"menu": the in-game menu, "vicehook": ViceHook}."""
        s = {"menu": False, "vicehook": False}
        if not self.found():
            return s
        m = self.mods_dir
        s["menu"] = (m / "SolaceVI.asi").is_file() or carry.old_menu(m) is not None
        s["vicehook"] = (m / "ViceHook.dll").is_file() or (m.parent / "ViceHook.dll").is_file() or self.vise_hook()
        return s

    def vise_hook(self):
        """1.4.4: VISE's own ViceHook runs the menu in this mods folder though it's beside a runner somewhere else
        (Vodka's mods folder in AppData). install.bat wrote down where: vise.txt, mods folder|VISE's folder."""
        try:
            line = (Path(os.environ.get("LOCALAPPDATA") or "") / "SolaceVI" / "vise.txt").read_text("utf-8-sig").strip()
            mods, vise = line.split("|")
            if not vise or os.path.normcase(os.path.abspath(mods)) != os.path.normcase(os.path.abspath(self.mods_dir)):
                return False
            v = Path(vise)
            return (v / "vise_core.dll").is_file() and any(p.is_file() for p in (v / "ViceHook.dll", v / "plugins" / "ViceHook.dll"))
        except (OSError, ValueError):
            return False

    def menu_is_current(self, bundled: Path):
        """True when the in-game menu in this mods folder is the same file as `bundled` (the one that came with this app).
        None when there's nothing to compare (no menu in the game, or none next to the app). The menu under its old file name is never
        current."""
        if not self.found() or not bundled.is_file():
            return None
        if carry.old_menu(self.mods_dir):
            return False
        if not (self.mods_dir / "SolaceVI.asi").is_file():
            return None
        return file_sha256(self.mods_dir / "SolaceVI.asi") == file_sha256(bundled)

    def install_menu(self, bundled: Path):
        """Puts `bundled` into the game as SolaceVI.asi and checks it's there. A copy the game still has open
        can't be overwritten but can be renamed: it's moved aside (SolaceVI-old-*.bak, never loaded, cleared
        next time) and the new one goes in, for the next start of the game. -> "" when done, else why not."""
        if not self.found():
            return "the game folder isn't set"
        dest = self.mods_dir / "SolaceVI.asi"
        for old in self.mods_dir.glob("SolaceVI-old-*.bak"):
            try:
                old.unlink()
            except OSError:
                pass  # still open in a running game: cleared another time
        try:
            shutil.copyfile(bundled, dest)
        except OSError:
            try:
                dest.rename(self.mods_dir / f"SolaceVI-old-{int(time.time())}.bak")
                shutil.copyfile(bundled, dest)
            except OSError as e:
                return f"couldn't write into {self.mods_dir} ({e.strerror or e}). Close the game and try again"
        if file_sha256(dest) != file_sha256(bundled):
            return "the copy in the game doesn't match. Close the game and try again"
        if not carry.set_old_menu_aside(self.mods_dir):
            return f"the old menu ({carry.OLD}.asi) is still in {self.mods_dir}. Close the game and try again"
        return ""

    def bring_over(self):
        """The saves and settings from the menu's folder under its old name, and an old menu beside the new one set aside.
        -> (saves and settings brought, how many couldn't be)."""
        if not self.found():
            return 0, 0
        if (self.mods_dir / "SolaceVI.asi").is_file():
            carry.set_old_menu_aside(self.mods_dir)
        return carry.folder(self.mods_dir / carry.OLD, self.data)

    def saved_slots(self):
        """The outfits saved in the menu's Wardrobe > Outfits slots (outfits.ini): [(label, who, outfit)]."""
        ini = self.data / "outfits.ini" if self.found() else None
        out = []
        if not ini or not ini.is_file():
            return out
        for line in ini.read_text("utf-8", errors="replace").splitlines():
            m = re.match(r"^(jason|lucia)_(original|\d+)=(.+)$", line.strip())
            if not m:
                continue
            who, slot, value = m.groups()
            try:
                outfit = clean_outfit(value)
            except CodeError:
                continue
            label = f"{who.capitalize()} {'original outfit' if slot == 'original' else 'outfit ' + slot}"
            out.append((label, who, outfit))
        return out


def story_to_vimp(mods_dirs, appdata=None) -> int:
    """The saved outfits, characters and bodies for the menu on a VI:MP server on this PC: its Story Mode folder shows them
    to the person who runs the server, to clone from. Only read here, copied into that menu's own folder. The start file
    "VI-MP with clothes on.cmd" writes the same files: <a number>-outfits.json, -both.json and -bodies.json, all the saves
    of a kind one after the other. -> how many saves are there now, 0 when that menu isn't on this PC."""
    base = appdata or os.environ.get("APPDATA")
    if not base:
        return 0
    menu = Path(base) / "ViMP" / "server" / "resources" / "solacevi"
    if not (menu / "fxmanifest.lua").is_file():
        return 0
    want, n, sets = {}, 0, 0
    for mods in mods_dirs:
        # while VI:MP runs (and after a crash of it) the other mods wait in mods.vimp-saved, beside mods
        for m in (Path(mods), Path(str(mods) + ".vimp-saved")):
            root = m / DATA_DIR / "library"
            if not root.is_dir():
                root = m / carry.OLD / "library"  # not brought over yet
            if sets >= 9 or not root.is_dir():
                continue
            sets += 1
            for k in (OUTFITS, BOTH, BODIES):
                texts = []
                for p in sorted((root / k).glob("*.json")):
                    try:
                        texts.append(p.read_text("utf-8-sig").strip())
                    except (OSError, ValueError):
                        continue  # being written: it's there next time
                texts = [t for t in texts if t]
                n += len(texts)
                if texts:
                    want[f"{sets}-{k}.json"] = "\n".join(texts) + "\n"
    if not n:
        return 0
    story = menu / "story"
    story.mkdir(exist_ok=True)
    for i in range(1, 10):
        for k in (OUTFITS, BOTH, BODIES):
            p, text = story / f"{i}-{k}.json", want.get(f"{i}-{k}.json")
            if text is None:
                p.unlink(missing_ok=True)
            elif not p.is_file() or p.read_text("utf-8") != text:
                write_atomic(p, text)
    return n


def migrate_old_library(old_folder, lib: Library):
    """Outfits from the old app (%APPDATA%\\FlockOutfitSharing\\outfits\\*.json, format v2/v3) into the library.
    Returns how many were added; each old file is renamed .migrated so it's done once."""
    old = Path(old_folder)
    added = 0
    if not old.is_dir():
        return 0
    for p in sorted(old.glob("*.json")):
        try:
            d = json.loads(p.read_text("utf-8"))
            item = old_app_item(d)
        except (OSError, ValueError, CodeError, TypeError):
            continue
        if not lib.find_same(item):
            lib.add(item)
            added += 1
        try:
            p.rename(p.with_name(p.name + ".migrated"))
        except OSError:
            pass
    return added


# ---------------------------------------------------------------------------------------------------------------------
# self-test
# ---------------------------------------------------------------------------------------------------------------------


if __name__ == "__main__":
    import tempfile

    with tempfile.TemporaryDirectory() as tmp:
        lib = Library(Path(tmp) / "library")
        o = lib.add(Item(kind=OUTFITS, name="Beach Day", who="lucia",
                         outfit="12510F45,live:5FBE6413,=ADB206B7:F87BA513,=1058A252:A228CC57:FF0F0401,wear:78B26FDE46360CD8:0,look:2"))
        assert o.file == "beach-day.json" and lib.items(OUTFITS)[0].name == "Beach Day"
        b = lib.add(Item(kind=BODIES, name="Athletic", who="lucia",
                         shape={"who": "lucia", "body": {"hip_width": -40, "chest_fat": 5}, "size": 105, "face": {},
                                "fit": {}, "bounce": {"breast": 0}, "stand": True}))
        assert lib.add(Item(kind=BODIES, name="athletic", shape={})).name == "athletic (2)"  # names are unique, any case
        # 1.3.4: Body Part Sizes in a body type travel in its code, and a code without them still imports
        sz = "SKEL_L_Thigh:1.100,1.200;SKEL_R_Thigh:1.100,1.200"
        withSizes = Item(kind=BODIES, name="Tall", who="lucia", shape={**b.shape, "sizes": sz})
        assert decode(encode(withSizes)).shape.get("sizes") == sz and "sizes" not in decode(encode(b)).shape
        # 1.3.9: an outfit's hair, tattoos and the like travel in its code and aren't counted as clothing
        coloured = Item(kind=OUTFITS, name="Copper", who="lucia", outfit="only:clothes,self:worn,12510F45,self:87327A77:9AB1C4DE:44E21C9087327A77:FF0F0401:1,hair:C0000001,hair:C0000001:864B03AE:44E21C90C0000001:FF0F0401:0,hair:EC21F1BD:83BC550A:44E21C90EC21F1BD:FF0F0401:0,hairset:EA420001:00000000,hairdrawn:EA420001,under:worn,under:E08A5D13:AC82AD6B:44E21C90E08A5D13:FF0F0401:0,under:all")
        layered = {"body": {}, "layers_off": ["10CC0001:DE72533B:44E21C9010CC0001:FF0F0401:0"], "layers_on": []}  # 1.3.9: a character's Body Layers
        assert clean_shape(layered)["layers_off"] == layered["layers_off"] and clean_shape(layered)["layers_on"] == []
        assert decode(encode(coloured)).outfit == coloured.outfit and coloured.pieces() == ["12510F45"]
        # 1.3.9: a swapped body's save holds the sliders as they are, and your own from before the swap apart from them
        edited = Item(kind=BODIES, name="Edited", who="lucia", shape={**b.shape, "own_body": "size=100;belly_fat=20"})
        assert decode(encode(edited)).shape.get("own_body") == "size=100;belly_fat=20"
        # 2.0.1 (Hanna: "it should save them even if someone doesnt have them"): a piece of another mod, in no list of ours, goes through whole
        theirs = Item(kind=OUTFITS, name="Theirs", who="lucia", outfit="only:clothes,self:worn,=E9100001:B82D0DBA:44E21C90E9100001:FF0F0411:1,hair:E9100004:864B03AE:0BADCAFEE9100004:FF0F0401:1,under:worn,under:all")
        assert decode(encode(theirs)).outfit == theirs.outfit
        # 2.0.1: an outfit's clothes fit stays in its file and its code, whatever the app does with it; without one it says nothing of it
        fitted = lib.add(Item(kind=OUTFITS, name="Fitted", who="lucia", outfit=o.outfit, fit={"hips": 2.5, "waist": -1}))
        assert not lib.find_same(Item(kind=OUTFITS, name="x", who="lucia", outfit=o.outfit, fit={"hips": 1})) and "fit" not in json.loads(lib.to_json(o)) and "fit" not in o.payload()
        for again in (lib.read(OUTFITS, fitted.file), decode(encode(fitted)), decode_all(encode_all([fitted]))[0][0], lib.duplicate(fitted), lib.rename(fitted, "Fitted Too"), lib.set_pinned(fitted, True)):
            assert again.fit == {"hips": 2.5, "waist": -1.0}, again
        lib.export_file(fitted, Path(tmp) / "fitted.json")
        assert read_file(Path(tmp) / "fitted.json").fit == fitted.fit and decode(encode(o)).fit is None
        for bad in ("x", {"hips": "2"}, {"hips": 1e9}, {"Hips!": 1}, [1]):
            assert validate(Item(kind=OUTFITS, name="x", who="lucia", outfit=o.outfit, fit=bad)).fit is None
        assert decode(encode(Item(kind=OUTFITS, name="x", who="lucia", outfit=o.outfit, fit={}))).fit == {}  # saved with none on: that puts it to none
        for x in lib.items(OUTFITS):
            if x.name.startswith("Fitted"):
                lib.delete(x)
        # an outfit and a body together: who is required, both parts kept, its own folder
        bo = lib.add(Item(kind=BOTH, name="Beach Look", who="lucia", outfit=o.outfit, shape=b.shape))
        assert (Path(tmp) / "library" / "both" / "beach-look.json").is_file() and lib.items(BOTH)[0].shape["size"] == 105.0
        try:
            validate(Item(kind=BOTH, name="x", who="", outfit=o.outfit, shape=b.shape))
            raise AssertionError("both without who")
        except CodeError:
            pass
        # bodies and characters are two lists: one name can be on both, and a body file that a 1.3.9 test build had taken off
        # its list ("in_character") is here like the rest
        lib.folder(BODIES).joinpath("beach-look.json").write_text(json.dumps({"type": "body", "format": 1, "name": "Beach Look", "who": "lucia",
                                                                              "shape": b.shape, "in_character": bo.file}), "utf-8")
        assert [i.name for i in lib.items(BODIES)] == ["Athletic", "athletic (2)", "Beach Look"] and [i.name for i in lib.items(BOTH)] == ["Beach Look"]
        assert lib.unique_name(BOTH, "Athletic") == "Athletic" and lib.unique_name(BODIES, "Beach Look") == "Beach Look (2)"
        (lib.folder(BODIES) / "beach-look.json").unlink()
        # a look as a file: out, and in on another PC, exactly as it was, but not how it was sorted here
        away = Path(tmp) / "away"
        away.mkdir()
        them = Library(Path(tmp) / "theirs")

        def text_of(item, root):
            return json.loads((root.folder(item.kind) / item.file).read_text("utf-8"))

        def refused(name, text, why):
            path = away / name
            path.write_bytes(text if isinstance(text, bytes) else text.encode("utf-8"))
            before = them.stamp()
            try:
                them.import_file(path)
                raise AssertionError(name + " was taken")
            except CodeError as e:
                assert why in str(e), (name, str(e))
            assert them.stamp() == before, name

        posed = lib.add(Item(kind=POSES, name="Wave", data={"v": 1, "pose": "SKEL_Head:1,2,3"}))
        for it in (o, b, bo, posed):
            lib.export_file(it, away / file_name(it.name))
            got, new = them.import_file(away / file_name(it.name))
            assert new and text_of(got, them) == {**text_of(it, lib), "saved_by": "app"}, it.name
            again, new = them.import_file(away / file_name(it.name))
            assert not new and again.file == got.file and len(them.items(it.kind)) == 1  # the same look isn't there twice
        hairdo = lib.add(Item(kind=OUTFITS, name="beach day", who="lucia", outfit=o.outfit + ",hair:C0000001"))
        lib.export_file(hairdo, away / "hair.json")
        got, new = them.import_file(away / "hair.json")  # another look under a taken name gets a number, and nothing is replaced
        assert new and got.name == "beach day (2)" and got.file == "beach-day-2.json" and [i.name for i in them.items(OUTFITS)] == ["Beach Day", "beach day (2)"]
        # a file from the library folder itself: pinned and the owner's own folders stay behind, Jason, Lucia or Peds picked by hand comes along
        for n, (folder, lands) in enumerate((("Hanna's", ""), ("Peds", "Peds"), ("peds/Beach", "peds"), ("Pedsy/x", ""))):
            it = lib.write(Item(kind=BOTH, name=f"Sorted {n}", who="lucia", outfit=f"1251{n:04}", shape={}, folder=folder, pinned=True))
            lib.export_file(it, away / "sorted.json")
            for path in (away / "sorted.json", lib.folder(BOTH) / it.file):
                got, _ = them.import_file(path)
                assert got.folder == lands and not got.pinned and "pinned" not in text_of(got, them), folder
            assert "Hanna" not in (away / "sorted.json").read_text("utf-8") and lib.read(BOTH, it.file).folder == folder
            lib.delete(it)
        # several at once: a file each, none replaced; never into the library itself
        assert lib.export_files([o, hairdo, o], away) == 3
        assert {"Beach Day.json", "Beach Day (2).json", "Beach Day (3).json"} <= {p.name for p in away.iterdir()}
        for inside in (lib.folder(OUTFITS), lib.root):
            try:
                lib.export_files([o], inside)
                raise AssertionError("exported into the library")
            except CodeError:
                pass
        assert [file_name(n) for n in ("Night: Out?", "../../x", "CON", "nul.txt", " a. ", "???", "Beach v1.5", "Été 🌴")] == [
            "Night Out.json", "x.json", "CON look.json", "nul.txt look.json", "a.json", "look.json", "Beach v1.5.json", "Été 🌴.json"]
        assert slug("Con") == "con-1" and slug("Connor") == "connor"
        # files of older versions: 1.0.0's body without its "who", a body a 1.3.9 test build marked, the old app's outfit, Notepad's mark in front
        old = {"type": "body", "format": 1, "name": "Gym", "who": "", "shape": {"who": "lucia", "body": {"hip_width": -40}, "size": 100}, "created": 5}
        for n, (d, mark) in enumerate(((old, b""), ({**old, "name": "Marked", "in_character": "x.json", "shape": {**old["shape"], "size": 101}}, b"\xef\xbb\xbf"),
                                       ({"name": "Neon Night", "char": "lucia", "tokens": ["12510F45", "look:3"], "body": {}, "created": 5}, b""))):
            (away / "old.json").write_bytes(mark + json.dumps(d).encode("utf-8"))
            got, new = them.import_file(away / "old.json")
            assert new and got.name == d["name"] and got.who == "lucia" and got.created == 5, d["name"]
        # a file that isn't right changes nothing and says why
        good = text_of(o, lib)
        for name, d, why in (("kind.json", {**good, "type": "car"}, "isn't a saved look"), ("list.json", [good], "isn't a saved look"), ("typed.json", {**good, "type": ["outfit"]}, "isn't a saved look"),
                             ("newer.json", {**good, "format": 2}, "newer version"), ("noname.json", {**good, "name": "  "}, "name is empty"), ("who.json", {**good, "who": "trevor"}, "jason or lucia"),
                             ("path.json", {**good, "outfit": "12510F45,..\\..\\x"}, "piece 2"), ("shape.json", {**text_of(b, lib), "shape": {"size": 9000}}, "bad size"),
                             ("noshape.json", {**text_of(b, lib), "shape": None}, "body shape"), ("nan.json", {**text_of(posed, lib), "extra": math.nan}, "damaged"),
                             ("big.json", {**text_of(b, lib), "shape": {f"k{n}": "x" * 15000 for n in range(20)}}, "too big"), ("token.json", {"tokens": [{}], "char": "lucia"}, "piece 1")):
            refused(name, json.dumps(d), why)
        for name, text, why in (("cut.json", json.dumps(good)[:-9], "damaged"), ("empty.json", "", "damaged"), ("photo.json", b"\x89PNG\r\n\xff\xfe", "damaged"), ("code.json", encode(o), "damaged"),
                                ("deep.json", "[" * 200000, "damaged"), ("huge.json", " " * (MAX_FILE + 1), "too big")):
            refused(name, text, why)
        (away / "evil.json").write_text(json.dumps({**good, "name": "..\\..\\Startup/x.bat", "outfit": "12510F46", "file": "../../x.json"}), "utf-8")
        assert (them.folder(OUTFITS) / them.import_file(away / "evil.json")[0].file).parent == them.folder(OUTFITS)
        lib.delete(hairdo), lib.delete(posed)
        # the look a swapped face was read in goes along (it was dropped, so the first of theirs came out)
        byLook = {"model": "cs_vicki", "id": "cs_vicki", "name": "Vicki", "pieces": "", "bylook": True, "look": 3}
        assert clean_part(byLook) == byLook and "look" not in clean_part({**byLook, "look": 999})
        # codes round-trip, and a copy of a code is the same item
        for it in (o, b, bo):
            code = encode(it)
            back = decode(code)
            assert back.kind == it.kind and back.name == it.name and back.signature() == it.signature(), code
            assert decode(" \n".join(code[i:i + 30] for i in range(0, len(code), 30))).name == it.name  # wrapped in chat
            assert lib.find_same(back).file == it.file
        d2 = lib.duplicate(lib.items(OUTFITS)[0])
        assert d2.name == "Beach Day (2)" and d2.file != o.file and len(lib.items(OUTFITS)) == 2
        lib.set_pinned(d2, True)
        assert [i.name for i in lib.items(OUTFITS)] == ["Beach Day (2)", "Beach Day"]  # pinned first
        assert '"pinned": true' in (lib.folder(OUTFITS) / d2.file).read_text("utf-8")
        lib.set_pinned(lib.items(OUTFITS)[0], False)
        assert [i.name for i in lib.items(OUTFITS)] == ["Beach Day", "Beach Day (2)"]
        lib.delete(lib.items(OUTFITS)[1])
        sw = Item(kind=BODIES, name="Vicki Face", who="lucia", shape={"size": 100, "face_of": "cs_vicki", "body_of": ""})
        assert decode(encode(sw)).shape["face_of"] == "cs_vicki" and decode(encode(sw)).shape["body_of"] == ""
        assert person_name("cs_vicki") == "Vicki" and person_name("a_f_y_aa_nightlife_sexy_mixed_mid_00") == "Nightlife Sexy Mixed Mid"
        assert "face_of" not in clean_shape({"face_of": "../x"})  # a bad optional part is left out, the rest kept
        # a body type keeps the hair, make-up and the rest ("style"); a bad one is refused
        st = clean_shape({"style": ["864B03AE:864B03AE:44E21C90864B03AE:FF0F0011:1"]})
        assert st["style"] == ["864B03AE:864B03AE:44E21C90864B03AE:FF0F0011:1"]
        assert decode(encode(Item(kind=BODIES, name="Styled", shape=st))).shape["style"] == st["style"]
        assert clean_shape({"style": ["../x", st["style"][0]]})["style"] == st["style"]
        # an outfit saved as someone else keeps whose face and body it was saved with, through a rename
        worn_as = lib.add(Item(kind=OUTFITS, name="As Vicki", who="lucia", outfit=o.outfit, face_of="cs_vicki", body_of="cs_vicki"))
        worn_as = lib.rename(lib.read(OUTFITS, worn_as.file), "As Vicki 2")
        assert lib.read(OUTFITS, worn_as.file).face_of == "cs_vicki" and lib.read(OUTFITS, worn_as.file).body_of == "cs_vicki"
        lib.delete(worn_as)
        assert encode(o).startswith("OUTFIT1-") and encode(b).startswith("BODY1-") and encode(bo).startswith("BOTH1-")
        # codes are kept forever: every code an earlier version made still imports, with everything it holds
        CODES_1_0_0 = {"outfit": "OUTFIT1-AXjaFc1BCsMgEEDRqxTXLsaJY2SgC43xHhIskdoKIWkopXev3b6_-B_xTI8sWPiclvUS0ltI0Y79VvaOCklB1CRreWWm6Gej1SCvLngE40eOdvSO_qSArENCdoh2mqi3CBE0KHnmtPFoPZoYZm0GA1OwDLK2dmfsv3NtfVaPpSTx_QEyGiar1aJCZQ", "body": "BODY1-AXjaXY5BDsIgEEXv8tdIMNoNO0_SjEADpgIp0zTa9O5CqxtXk3nv_8ysiPR00LixHx0HA4HiKVe04p7sq03jXeF-IIbupBLwIfdLsOyhT1clu03U6BzNUZoclZZUUlUx0IEftPw6568J3ASnXKAvOyrh7ZrfrxSmaKF5mp3A4lN9cpxNIGx_6wf6Wj27Jqqh2A", "both": "BOTH1-AXjaXVBNb4QgEP0rzZypGVDUkPQgupz6HzZU2cDWihGsac3-9-Jue-lpMu8j783sMOkPAwKk0b19evX-HQj4NV5cTChlnKIqOBndpxFcyVNZ0Jy8NJ1kWMpKqLqSDT8girxuGGeiYaxuW544hQoLpGQzehFVLVmpulNR5iW2XS2QjClNsJQXrJ5TiR3e_PB1zN6aEM8XnTrwDAlYN583N0QL4rnAjN9Ikq5T_zAtRodDiRkm4qIf8FVvfx76yxw37RD9HEDkdyi4b3Pw95QQ9TSAiMtqCGzWpweMa-803P6tP71iWglkjniI"}
        CODES_1_1_0 = {"outfit": "OUTFIT1-AXjaFc1BCsMgEEDRqxTXLsaJY2SgC43xHhIskdoKIWkopXev3b6_-B_xTI8sWPiclvUS0ltI0Y79VvaOCklB1CRreWWm6Gej1SCvLngE40eOdvSO_qSArENCdoh2mqi3CBE0KHnmtPFoPZoYZm0GA1OwDLK2dmfsv3NtfVaPpSTx_QEyGiar1aJCZQ", "body": "BODY1-AXjaXY5BDsIgEEXv8tdIMNoNO0_SjEADpgIp0zTa9O5CqxtXk3nv_8ysiPR00LixHx0HA4HiKVe04p7sq03jXeF-IIbupBLwIfdLsOyhT1clu03U6BzNUZoclZZUUlUx0IEftPw6568J3ASnXKAvOyrh7ZrfrxSmaKF5mp3A4lN9cpxNIGx_6wf6Wj27Jqqh2A", "both": "BOTH1-AXjaXVBNb4QgEP0rzZypGVDUkPQgupz6HzZU2cDWihGsac3-9-Jue-lpMu8j783sMOkPAwKk0b19evX-HQj4NV5cTChlnKIqOBndpxFcyVNZ0Jy8NJ1kWMpKqLqSDT8girxuGGeiYaxuW544hQoLpGQzehFVLVmpulNR5iW2XS2QjClNsJQXrJ5TiR3e_PB1zN6aEM8XnTrwDAlYN583N0QL4rnAjN9Ikq5T_zAtRodDiRkm4qIf8FVvfx76yxw37RD9HEDkdyi4b3Pw95QQ9TSAiMtqCGzWpweMa-803P6tP71iWglkjniI", "body_swapped": "BODY1-AXjaXY7RDoIwDEV_xfQZSadodG9i5BN8MYbUMbIpDsKGBI3_7oZRE5_a3nt72gcYukrgsNfioidpXQwTBhFYRY2XH3DySqhCSevykhzwRYwRKN3kvS6cAj5NMF48ozGa16WHCZvfqJLGaUMQjM6IN62VZAMCY_QbJb3lM_UfGPs5P1b4zXNK7ULa1Y0FPh9zVt9lWBp_so5MAdy1nQzDUHnrAKtlkuJ8s-PfJkl2M7Zd41fIMswQGeMMjhH0qvZ3q05oguff-ALNalwcJwW0Dg", "both_swapped": "BOTH1-AXjaXVBBboMwEPxKtGc3WhubUEs5AIFTz71UFXLBCDcUR7EJSqP8vYYoidSTvTO7M7N7gUH9aJDwrno9eDOo1Zu1-xUFAnb0rfGBo0xQLLkgvTlpKcqsiDmNyDbdZQzjbCPLZJOlYoYoiiRlgsmUsSTPReBKLJEjJZNWR7lJMhaXu4LHUYz5LpFI-uAnWfBznTqEKBf4ss15futOO1-1KmQQayTQmUM1mcZ3IF84rsWVLK2VbUPI2lWn-w4wE-NQ39SOWrlZAtcYJlp1g7_VdBejT-apZeq9CTrLBS7g7cGBjJY-Z371PLRkcl4NDUh_HPVcnPtAfUAS8wyjtJCPD-cFo_krPoDlLkippPBJYOps8O3H2ii4_iv_AJUIecO7IIOO"}
        for codes in (CODES_1_0_0, CODES_1_1_0):
            assert decode(codes["outfit"]).pieces()[0] == "12510F45" and decode(codes["outfit"]).who == "lucia"
            bd = decode(codes["body"])
            assert bd.kind == BODIES and bd.shape["body"]["hip_width"] == -40.5 and bd.shape["size"] == 105.0
            assert bd.shape["face"] == {"jaw_width": 10.0} and bd.shape["bounce"] == {"breast": 50.0}
            landed = lib.add(decode(codes["body"]))  # an old body code: its file is where every version looks
            assert (lib.folder(BODIES) / landed.file).is_file() and landed.file in [i.file for i in lib.items(BODIES)]
            lib.delete(landed)
            bt = decode(codes["both"])
            assert bt.kind == BOTH and bt.who == "lucia" and len(bt.pieces()) == 6 and bt.shape["fit"] == {"tops": 3.0}
        # real codes shared in the Discord, made by a 1.0.0 app (no face, body or hair in them): they import as they are,
        # and the game puts on the face and body their names say (faces::partsFromName)
        real_both, real_body = decode("BOTH1-AXjaXVLLbtwwDPyVwGehoEzqQQE-6HnquXc38SJGt3aR9bZog_x76TjuoSdxRsMBNdRrt4zfpy50X8brtGzzMj58XtdvD7pT3XrfLvMmd6lx0cWQalyTLY7Udf45hX_0O7LImOx5x9VVF5kPpGtGMgkOBBq5N57UgIQZC_nApffo2KmhhwQtZx9q9KxJJzVo7UqfNATw3EzcVcC1GuNTMDZxtcmLlzE2stGhxJbRF1Flw9LGPrhSm-Ma1cCFoCGDjATkrKWdaiAOGIDEse-lkZgAcrShZPFHlCGIbDI-muB9s1Frq4aIBawuFLAZaBrE64wkeEsJMFY1nJkFjykbAzLEGVWIUDEm12SIj7yCTlgNcZZnf4QWnHM12yqqM7lQiKOhft_S7Xn8IQt87b6uT7_lfFNS3ZfHg3uZxpusED6B0PftLG_Ttl1FYQ60XrajlubL-N66V_vy9-I2_xFKwyHexuWpC9vLfVLdr-dV_sf1_jiP3dt_8C_YNpr6nTma3Q"), decode("BODY1-AXjaXY4xCsMwDEWvEv5sijN08dhDdFcThxhcucQypQ25e5SILp30_tMXaAXTMyLgTjmyJKbuVsZP18OhzvTS1YqHGp2bU2o8mFsiVUHwF6-6yQ9rFMnauFoqkxjr8UTn6UFJDGr6quq9lYV4RJClRYf3XPSr3IZE2P7iDhWdOB9bpyqO")
        assert real_both.name == "Valentina Look 1" and len(real_both.pieces()) == 24 and "face_of" not in real_both.shape
        assert real_body.name == "Valentina Body 1" and real_body.kind == BODIES and real_body.who == "lucia"
        # 1.3.3: Nate's 1.3.x code as it came back from Discord, which took the underscores off _29e1g_ (italics):
        # put back, checked by the code's CRC. Codes made now have no "_-", "__" or last "_", so it can't happen to them.
        discord = decode("BOTH1-AXjanVbJbiM3EP0VQ2dhUNyrKOjA9TQ5BcglCIS2FlgY2TKsdmacQf49xZbVcsuHIDl1sd5jsVayf86eusftzM--Htfd4bT98Xb36_f9413oHw7bfr---2W_uft6PH67E7P57Pja7_Y9sw0FMNHQPNSAUSc5XxZLAFZF7yzGBBDmy2QoCiD0LpfqqLCKsoaqCLwooJ21er4EKsUYjN7YSMVGnC-VMTaQET6HmhRmN19qbaPBYDxitUEIO18K4bLkAzwgVRPINfMV2ILyoNmilKySEKGmhL4EJKFFZPNaJZU1esoSlWsbNWmAFKzPib1QilkOnIAaokerI6hQ5suoZEjkig9ETjpI86WRBVWyHFCUoTjLKkQVpJPaO1IUgiSO0WWrCaIvWtZgK58IIVVUNvqsKRgtW35PD90zF-Pn7P64eePv3_NBWh13nPNutVu9rbpudbiUanXiUq2691KtHvebFcDsfc9z99I3U_vNf9r72PXrhy3v6V9et7w8brYHNgA_7Oaeg1pvhDXCuF3H3H9vHSY977fr7Ylplsg6lOhldJUiV0TrIkUiGJFaoYIG4Tmd13TMTvu_tkv4Qk4sAFVBrRUvzQLIYaxES1gIGW3OpjYxO4g1SRaltK6WEge2UtoqlQTr-aOLKOGstwm59tj0zhoX7DvfuQgCBn4FxJTdoNdOWF0iLxYaK3vv2lZNyXBvDGIiGUGz9YWRJlhFponEjUm1mTPBADeLHEQHkkojsBsqWxmbmFFanZoFJ2VURG2b08Fwm5YmWvaaLTeRMPA81ME3V0wVCpoNtBCspHOMGFyGNDhKLgsh0plP7FJgZ5u-KJeTLGd9rSVZ3U4NwJ7g4FYQoeQim1vBat4nWwiBUBSehiZGlDm4c_4i55SBVhKOQJpk5CAWJ3gImmgN3wqmHZIwaKFsq2RxpKVs_i1KETZYSk2sSedY61lEg6n5XDEFQa1EfF7rKU5LS0_leSVj7SAmgQ5bgmsSgQMYeqd117f90_9oy2EmX5_W5zl92XYnHjP4Aqx-7S_iadv3B2aY8-q4688yb951w9Z36Tza69Pqz-6wfer3T22uBuAyv_dvB75-L_M4TPMN_TqjpNZyvVOoUBNuNu46o7994I8T2WIZ7vPmTRuymRdw9rjvnsY74NS_tVh-n2EpWhQNni84vrqLG1M1ItdU8UFKFitIJO-SgZC1GvkjMuFLQ0rkqn1MhpsUrqUYkQnfSR4ZVOBjNIGPv_ozIhN-1YYH2jhP1aVisI78EZnwgaLCKqrHxK2XzdX_EZnwM9qYnQxeS10RAoz8EZnwP72PI39EJvxPj-fIH5Eb29e1g-vyPTet0-u9d6XZAJ_9ObPPJHZML_9GCP_BG5iffmNf8Q7zsy7Z_bp_7aPxdkGu_tf8A13gsyjff2J-Ea7wWZ9uftH8S1Py_IB_4f89n3hyOP5eF1ve_abE6W_wAm5F5DIksZVw")
        assert discord.name == "Localsexy Swim Athletic Mid Look 1" and discord.who == "lucia" and len(discord.pieces()) == 19
        assert discord.shape["face_of"] == "cs_valentina"
        for k in range(40):
            c = encode(Item(kind=BOTH, name="Look " + "x" * k, who="lucia", outfit=discord.outfit, shape=discord.shape))
            t = c.split("-", 1)[1]
            assert "_-" not in t and "__" not in t and not t.endswith("_") and decode(c).outfit == discord.outfit
        # every look in one code: each comes out as it went in, and one bad one doesn't take the rest with it
        golden = [decode(c) for codes in (CODES_1_0_0, CODES_1_1_0) for c in codes.values()] + [real_both, real_body, discord]
        everything = encode_all(golden + [Item(kind=POSES, name="A pose", data={"pose": "x"})])
        back, lost = decode_all(everything)
        assert everything.startswith("ALL1-") and is_all_code(everything) and not is_all_code(CODES_1_0_0["outfit"]) and lost == 0
        assert [(i.name, i.kind, i.who, i.outfit, i.shape) for i in back] == [(i.name, i.kind, i.who, i.outfit, i.shape) for i in golden]
        for wrong in (everything[:-9], everything.replace("ALL1", "ALL2"), "ALL1-abc", CODES_1_0_0["outfit"]):
            try:
                decode_all(wrong)
                raise AssertionError(wrong[:12])
            except CodeError:
                pass
        try:
            decode(everything)
            raise AssertionError("an ALL code isn't one look")
        except CodeError:
            pass
        for name in ("body_swapped", "both_swapped"):
            sh = decode(CODES_1_1_0[name]).shape
            assert sh["face_of"] == "cs_vicki" and sh["body_of"] == "cs_valentina" and len(sh["style"]) == 1, name
        # 1.1.1: the swapped face and body travel whole, also for someone who isn't in the list (0x and the model's key)
        part = {"model": "0x00000000a1b2c3d4", "id": "", "name": "Bartender",
                "pieces": "864B03AE:864B03AE:44E21C90864B03AE:FF0F0011:1:1;2B7F9BC8:2B7F9BC8:1122334455667788:00000000:1:1",
                "shape": "size=102;0A1B2C3D=12.5", "matched": True}
        full = Item(kind=BOTH, name="Night Look", who="lucia", outfit=o.outfit,
                    shape={"who": "lucia", "body": {"hip_width": 3}, "size": 100, "face_of": "0x00000000a1b2c3d4",
                           "body_of": "cs_valentina", "face_part": part, "body_part": {**part, "model": "cs_valentina", "matched": False},
                           "style": ["864B03AE:864B03AE:44E21C90864B03AE:FF0F0011:1"], "newer_thing": {"a": [1, "b"]}})
        back = decode(encode(full))
        assert back.shape["face_part"] == part and back.shape["face_of"] == "0x00000000a1b2c3d4"
        assert back.shape["body_part"]["model"] == "cs_valentina" and "matched" not in back.shape["body_part"]
        assert back.shape["newer_thing"] == {"a": [1, "b"]}  # what a newer version adds isn't lost on the way
        # 2.0.0 beta 32: the size shown counts from whoever's body it is; the save keeps its number
        def shows(theirs, **k):
            return round(shown_size(clean_shape({"who": "lucia", "body_of": "cs_valentina", "body_part": {"model": "cs_valentina", "bylook": True, "shape": theirs},
                                                 "own_body": "size=100", "size_worn": True, **k})), 1)
        assert shows("size=0.971;0A1B2C3D=0.5", size=103.1) == 100 and shows("size=0.971", size=107.224) == 104 and shows("size=0.971", size=100) == 97
        assert shows("size=0.971", size=97, size_worn=False) == 100 and shows("size=0.971", size=100, own_body="") == 100
        assert shows("size=0.95", size=100) == 100 and shows("size=0", size=103) == 103 and shows("size=0.945", size=92, who="jason") == 100
        assert shown_size({"size": 105}, "lucia") == 105 and shown_size({}) == 100
        assert "face_part" not in clean_shape({"face_part": {"model": "../x", "pieces": "AA"}})
        assert "face_part" not in clean_shape({"face_part": {"model": "0x1", "pieces": "AA<script>"}})
        assert encode(full).startswith("BOTH1-") and base64.urlsafe_b64decode(encode(full)[6:] + "==")[0] == 1  # format byte stays 1
        # an outfit saved as someone else keeps that in its code (for the heads-up)
        assert decode(encode(Item(kind=OUTFITS, name="As Vicki", who="lucia", outfit=o.outfit, face_of="cs_vicki"))).face_of == "cs_vicki"
        # updates: another version with the portable zip is offered; the same one, drafts and zip-less ones aren't
        rel = {"tag_name": "v1.2.0", "html_url": "https://github.com/x/y/releases/tag/v1.2.0", "body": "## New\n- Faster menu",
               "assets": [{"name": "SolaceVI-1.2.0-portable.zip"}, {"name": "SolaceVI-1.2.0-Setup.exe"}]}
        assert update_offer(rel, "1.0.0") == {"version": "1.2.0", "url": rel["html_url"], "notes": "New"}
        assert update_offer(rel, "1.2.0") is None and update_offer({**rel, "draft": True}, "1.0.0") is None
        assert update_offer({**rel, "assets": []}, "1.0.0") is None and update_offer({**rel, "tag_name": "nope"}, "1.0.0") is None
        assert update_offer(rel, "1.3.0")["version"] == "1.2.0"  # renumbered releases still reach everyone
        next_ = {**rel, "tag_name": "v1.4.0", "assets": [{"name": "SolaceVI-1.4.0-portable.zip"}]}
        assert all(update_offer(next_, v)["version"] == "1.4.0" for v in ("1.3.2", "1.3.8", "1.3.9"))  # 1.3.9: test builds only
        assert update_offer(next_, "1.4.0") is None
        fix = {**rel, "tag_name": "v1.4.1", "assets": [{"name": "SolaceVI-1.4.1-portable.zip"}]}
        assert all(update_offer(fix, v)["version"] == "1.4.1" for v in ("1.3.2", "1.3.8", "1.4.0")) and update_offer(fix, "1.4.1") is None
        part2 = {**rel, "tag_name": "v1.4.2", "assets": [{"name": "SolaceVI-1.4.2-portable.zip"}]}
        assert all(update_offer(part2, v)["version"] == "1.4.2" for v in ("1.3.2", "1.4.0", "1.4.1")) and update_offer(part2, "1.4.2") is None
        crash = {**rel, "tag_name": "v1.4.3", "assets": [{"name": "SolaceVI-1.4.3-portable.zip"}]}
        assert all(update_offer(crash, v)["version"] == "1.4.3" for v in ("1.3.8", "1.4.0", "1.4.1", "1.4.2")) and update_offer(crash, "1.4.3") is None
        # 2.0.0: from a beta to the real one, and from 1.4.x too; a beta isn't sent back to what came before it
        two = {**rel, "tag_name": "v2.0.0", "assets": [{"name": "SolaceVI-2.0.0-portable.zip"}]}
        assert all(update_offer(two, v)["version"] == "2.0.0" for v in ("1.4.2", "1.4.3", "1.9.0", "2.0.0 beta 1", "2.0.0 beta 12", "2.0.0 beta 4.1", "2.0.0-beta.3"))
        assert update_offer(two, "2.0.0") is None and update_offer(crash, "2.0.0 beta 1") is None and update_offer(next_, "2.0.0-beta.1") is None
        after = {**rel, "tag_name": "v2.0.1", "assets": [{"name": "SolaceVI-2.0.1-portable.zip"}]}
        assert update_offer(after, "2.0.0 beta 1")["version"] == "2.0.1"
        vise = {**rel, "tag_name": "v1.4.4", "assets": [{"name": "SolaceVI-1.4.4-portable.zip"}]}
        assert all(update_offer(vise, v)["version"] == "1.4.4" for v in ("1.3.8", "1.4.2", "1.4.3")) and update_offer(vise, "1.4.4") is None
        # from 2.0.0 on only releases under the mod's own name count: the ones before have no menu this app can put in
        old_name = {**rel, "tag_name": "v1.4.3", "assets": [{"name": "OutfitBodyManager-1.4.3-portable.zip"}]}
        assert update_offer(old_name, "2.0.0") is None and update_offer(old_name, "2.0.0 beta 36") is None
        # the old app's FLOCK2 codes still import
        old = {"name": "Old Fit", "char": "jason", "tokens": ["8806044F", "=025F155A:7C50AD43"], "body": {}, "author": "", "created": 0}
        raw = json.dumps(old).encode()
        body = bytes([2]) + zlib.compress(raw)
        flock2 = "FLOCK2-" + base64.urlsafe_b64encode(body + struct.pack(">I", zlib.crc32(body))).rstrip(b"=").decode()
        assert decode(flock2).who == "jason" and decode(flock2).pieces() == ["8806044F", "=025F155A:7C50AD43"]
        # hostile and broken codes never get through
        good = encode(o)
        bad = [good[:-4] + "AAAA", good[: len(good) // 2], "hello", "OUTFIT9-abc", "BODY1-" + "A" * 20000, "FLOCK1-abc"]
        def enc(kind, payload):
            raw = json.dumps(payload).encode()
            bb = bytes([1]) + zlib.compress(raw)
            return f"{PREFIX[kind]}1-" + base64.urlsafe_b64encode(bb + struct.pack(">I", zlib.crc32(bb))).rstrip(b"=").decode()
        bad += [enc(OUTFITS, {"name": "x", "who": "lucia", "outfit": "12510F45\nlucia_9=AAAAAAAA"}),
                enc(OUTFITS, {"name": "x", "who": "lucia", "outfit": "12510F45,a piece; rm -rf"}),
                enc(OUTFITS, {"name": "x", "who": "lucia", "outfit": "12510F45," + "A" * 200}),
                enc(OUTFITS, {"name": "x", "who": "admin", "outfit": "12510F45"}),
                enc(OUTFITS, {"name": "", "who": "lucia", "outfit": "12510F45"}),
                enc(BODIES, {"name": "x", "who": "", "shape": {"body": {"a b": 1}}}),
                enc(BODIES, {"name": "x", "who": "", "shape": {"body": {"hip": 1e9}}}),
                enc(BODIES, {"name": "x", "who": "", "shape": {"size": "big"}}),
                enc(BODIES, {"name": "x", "who": "", "shape": []})]
        for c in bad:
            try:
                decode(c)
                raise SystemExit(f"accepted a bad code: {c[:40]}")
            except CodeError:
                pass
        # a file the game wrote is read; a broken file is left out
        (lib.folder(BODIES) / "game.json").write_text(json.dumps({"type": "body", "format": 1, "name": "Gym", "who": "lucia",
                                                                   "shape": {"body": {"chest_fat": 40}}, "created": 1, "saved_by": "game"}))
        (lib.folder(BODIES) / "broken.json").write_text("{nope")
        assert [i.name for i in lib.items(BODIES)] == ["Athletic", "athletic (2)", "Gym"]
        # rename keeps the file; a taken name is refused
        r = lib.rename(lib.items(OUTFITS)[0], "Night Out")
        assert r.file == "beach-day.json" and lib.items(OUTFITS)[0].name == "Night Out"
        try:
            lib.rename(lib.items(BODIES)[0], "gym")
            raise SystemExit("a taken name was allowed")
        except CodeError:
            pass
        lib.delete(r)
        assert lib.items(OUTFITS) == []
        # the game folder: the emulator's folder, mods\\ or mods\\SolaceVI\\ finds the mods folder
        game = Path(tmp) / "Game"
        (game / "mods" / "SolaceVI").mkdir(parents=True)
        (game / "mods" / "SolaceVI" / "outfits.ini").write_text(
            "# saved outfits\nlucia_original=12510F45,=D4FFD87F:768BC00A\nlucia_1=EB888E63\njason_story=7B8E374A\nbad_1=ZZ\n")
        for f in (game, game / "mods", game / "mods" / "SolaceVI"):
            assert GameDir(f).mods == game / "mods", f
        runner = Path(tmp) / "vodka" / "target" / "release"  # a fresh install: the menu and ViceHook, no folder of its own yet
        (runner / "mods").mkdir(parents=True)
        (runner / "mods" / "SolaceVI.asi").write_bytes(b"MZ")
        (runner / "mods" / "ViceHook.dll").write_bytes(b"MZ")
        assert GameDir(runner).mods == runner / "mods" and GameDir(runner / "mods").found()
        assert GameDir(runner).library_root() == runner / "mods" / "SolaceVI" / "library"
        os.environ["LOCALAPPDATA"] = str(Path(tmp) / "local")
        (Path(tmp) / "local" / "SolaceVI").mkdir(parents=True)
        (Path(tmp) / "local" / "SolaceVI" / "installs.txt").write_text(f"{runner / 'mods'}\nvodka|larp|{game / 'mods'}\nC:\\nowhere\n")
        assert GameDir.recorded() == [runner, game]
        assert GameDir(Path(tmp)).mods is None
        g = GameDir(game)
        assert [x[0] for x in g.saved_slots()] == ["Lucia original outfit", "Lucia outfit 1"]
        st = g.status()
        assert not st["menu"] and not st["vicehook"]
        # 1.4.4: VISE beside a runner somewhere else has the ViceHook for this folder, for as long as it's there
        vise, note = Path(tmp) / "vodka app", Path(tmp) / "local" / "SolaceVI" / "vise.txt"
        (vise / "plugins").mkdir(parents=True)
        note.write_text(f"{game / 'mods'}|{vise}")
        (vise / "vise_core.dll").write_bytes(b"MZ")
        assert not g.status()["vicehook"]
        (vise / "ViceHook.dll").write_bytes(b"MZ")
        assert g.status()["vicehook"] and not g.status()["menu"]
        note.write_text(f"{runner / 'mods'}|{vise}")
        assert not g.status()["vicehook"]
        (vise / "plugins" / "SolaceVI.asi").write_bytes(b"MZ")
        (Path(tmp) / "local" / "SolaceVI" / "installs.txt").write_text(f"{vise / 'plugins'}\n")
        assert GameDir.recorded() == [vise / "plugins"] and GameDir(GameDir.recorded()[0]).status() == {"menu": True, "vicehook": True}
        (game / "mods" / "SolaceVI.asi").write_bytes(b"MZ")
        (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
        st = g.status()
        assert st["menu"] and st["vicehook"]
        # the in-game menu is checked against the one that came with the app, and replaced, also over a leftover
        newer = Path(tmp) / "app-menu.asi"
        newer.write_bytes(b"MZ-1.1.1")
        assert g.menu_is_current(newer) is False
        (game / "mods" / "SolaceVI-old-1.bak").write_bytes(b"old")
        assert g.install_menu(newer) == "" and g.menu_is_current(newer) is True
        assert not (game / "mods" / "SolaceVI-old-1.bak").exists()
        assert g.menu_is_current(Path(tmp) / "nothing.asi") is None
        # 2.0.0: a menu under the old file name is never current, and an update sets it aside
        (game / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ-1.4.3")
        assert g.menu_is_current(newer) is False
        assert g.install_menu(newer) == "" and g.menu_is_current(newer) is True and not (game / "mods" / "OutfitBodyManager.asi").exists()
        only = Path(tmp) / "only-old"  # a mods folder that has just the old menu and its saves
        (only / "mods" / "OutfitBodyManager" / "library" / "outfits").mkdir(parents=True)
        (only / "mods" / "OutfitBodyManager" / "library" / "outfits" / "a.json").write_text("{}")
        (only / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ-1.4.3")
        k = GameDir(only)
        assert k.found() and k.status()["menu"] and k.menu_is_current(newer) is False
        assert k.bring_over() == (1, 0) and (k.library_root() / "outfits" / "a.json").is_file() and carry.old_menu(k.mods)
        assert k.install_menu(newer) == "" and k.menu_is_current(newer) is True and k.bring_over() == (0, 0)
        # the menu on a VI:MP server gets copies of the saves, and nothing in the library changes
        ad, vm = Path(tmp) / "appdata", Path(tmp) / "vimp-larp" / "mods"
        vlib = Library(vm / DATA_DIR / "library")
        vlib.add(Item(OUTFITS, "Beach \u2600", "lucia", "=1,12510F45"))
        vlib.add(Item(OUTFITS, "Gym", "jason", "12510F45"))
        vlib.add(Item(BODIES, "Tall", "", shape={"body": {}, "face": {}, "fit": {}, "bounce": {}, "size": 104.0}))
        was = vlib.stamp()
        assert story_to_vimp([vm], ad) == 0 and not ad.exists()  # that menu isn't there: nothing is made
        res = ad / "ViMP" / "server" / "resources" / "solacevi"
        res.mkdir(parents=True)
        (res / "fxmanifest.lua").write_text("x")
        assert story_to_vimp([vm], ad) == 3 and vlib.stamp() == was
        got = (res / "story" / "1-outfits.json").read_text("utf-8")
        assert got.count('"type": "outfit"') == 2 and "Beach" in got and (res / "story" / "1-bodies.json").is_file()
        vm.rename(str(vm) + ".vimp-saved")  # VI:MP is running
        (res / "story" / "3-both.json").write_text("old")
        assert story_to_vimp([vm], ad) == 3 and (res / "story" / "1-outfits.json").read_text("utf-8") == got
        assert not (res / "story" / "3-both.json").exists() and not vm.exists()
        assert story_to_vimp([Path(tmp) / "nowhere"], ad) == 0 and (res / "story" / "1-outfits.json").is_file()  # nothing found: what's there stays

        # the old app's library moves in once
        oldlib = Path(tmp) / "oldapp"
        oldlib.mkdir()
        (oldlib / "neon.json").write_text(json.dumps({"name": "Neon Night", "char": "lucia", "tokens": ["12510F45"], "body": {}, "created": 5}))
        lib2 = Library(Path(tmp) / "lib2")
        assert migrate_old_library(oldlib, lib2) == 1 and migrate_old_library(oldlib, lib2) == 0
        assert lib2.items(OUTFITS)[0].name == "Neon Night"

    # 1.3.3: poses, scenes and themes: their codes as 1.3.3 makes them import in every later version
    CODES_1_3_3 = {
        "pose": "POSE1-AXjaq1ZKSSxJVLKqVirIL05VslLySU0rUQjJyEzPsNK1MNAz0IFia7CEd15qqpWFKUJYSUepTMnKsFZHKS8xF6Q_OLOkJDMvXSGxRKEkI1XBKbFIqRYAvdwc8UeDXps",
        "scene": "SCENE1-AXjaPY7NasMwEIRfReypAUVIll2nusVxS--BXkopSyywqSwZWemf8bt3ZUIPyy4z3zC7QIcJwSww2TA5C-Z1AfTDCAbUsWj0qWyBb8q7x5F8OA-J3TUY2TmF4Hbk9mC0UCWHMXTWESJVocvqvj48HJtT-_hEzC38gs76NHgkaQpzlp4tdkZJIfltyJotJtuBSfFqOXyDUaLg8ANGiorDb95yfSNuCik_32eiqjd0r6SuMkb4vqj1FqWI0uKwcviki8MXFfQ2Uv3FWYyw_n_YxsF_zAwTI4A12fsDGaBRVNFlDwo",
        "theme": "THEME1-AXjaLcuxCoMwFEbhV5HfNUO0WCRbh5vZyf0S7xBqr1JSUYLv3giu5-NkTJwYLoNDEE1wqL1_0KuDwbJyiOmA6zuDlVXmixuyvn0W_i4_neCa1hok2e-XLFHBrcBpoPyR0scYpBqivnH-AUzwIDpDfXFV",
    }
    p, sc, th = decode(CODES_1_3_3["pose"]), decode(CODES_1_3_3["scene"]), decode(CODES_1_3_3["theme"])
    assert p.kind == POSES and p.name == "Sitting at the Bar" and p.data["pose"].startswith("Left Thigh:")
    assert sc.kind == SCENES and len(sc.data["people"]) == 1 and sc.data["weather"] == "clear"
    assert th.kind == THEMES and th.data["accent"] == "#FF3EA5" and th.data["round"] == 120
    with tempfile.TemporaryDirectory() as tmp:
        lib = Library(Path(tmp) / "library")
        for it in (p, sc, th):
            saved = lib.add(it)
            again = lib.items(it.kind)[0]
            assert again.data == it.data and again.name == it.name and decode(encode(again)).data == it.data
            assert (Path(tmp) / "library" / it.kind / saved.file).is_file()
        assert lib.find_same(decode(CODES_1_3_3["theme"])) is not None
    for bad in ({"accent": "nope", "panel": "#000000", "text": "#FFFFFF"}, {"accent": "#000000", "panel": "#000000", "text": "#FFFFFF", "opacity": 5}):
        try:
            validate(Item(kind=THEMES, name="x", data=bad))
            raise AssertionError("a broken theme was taken")
        except CodeError:
            pass
    # 1.3.3: a theme with every part of the look, and the ready-made ones, make codes that come back the same
    full = dict(READY_THEMES[1][1], subtext="#C9B8A0", select="#FF7A59", select_text="#101010", outline_color="#FFFFFF",
                header="#33121F", outline=70, top_line=0, text_size=110, font=2)
    assert decode(encode(Item(kind=THEMES, name="Full", data=full))).data == full
    for name, d in READY_THEMES:
        assert decode(encode(Item(kind=THEMES, name=name, data=d))).data == d
        look = theme_look(d)
        assert contrast(_rgb(look["text"]), _rgb(look["panel"])) >= 3 and contrast(_rgb(look["select_text"]),
            _rgb(look["select"] if look["select_style"] == 1 else look["panel"])) >= 3, name
    assert theme_look({"panel": "#000000", "text": "#050505", "accent": "#FFFFFF"})["text"] == "#FFFFFF"  # words stay readable
    assert theme_look(decode(CODES_1_3_3["theme"]).data)["select_style"] == 0  # a 1.3.3 code keeps the standard style
    for bad in ({"select_style": 9}, {"text_size": 50}, {"subtext": "red"}, {"glow": "lots"}):
        try:
            validate(Item(kind=THEMES, name="x", data=dict(STANDARD_THEME, **bad)))
            raise AssertionError(f"a broken theme was taken: {bad}")
        except CodeError:
            pass
    try:
        validate(Item(kind=SCENES, name="x", data={"people": [{"model": "ABC", "x": 1e9}]}))
        raise AssertionError("a scene person miles away was taken")
    except CodeError:
        pass
    # a full scene (12 people, each in a long outfit) still makes a code that imports
    rnd = random.Random(7)
    big = [{"model": "%016X" % rnd.getrandbits(64), "name": f"P{i}", "x": float(i), "y": 1.0, "z": 0.0, "h": 0.0,
            "outfit": ",".join("=%08X:%08X" % (rnd.getrandbits(32), rnd.getrandbits(32)) for _ in range(120))} for i in range(12)]
    assert len(decode(encode(Item(kind=SCENES, name="Full", data={"v": 1, "people": big}))).data["people"]) == 12
    try:
        validate(Item(kind=SCENES, name="x", data={"people": [{"model": "ABC", "outfit": "rm -rf"}]}))
        raise AssertionError("a scene outfit with pieces the menu doesn't know was taken")
    except CodeError:
        pass
    print("all tests passed")
