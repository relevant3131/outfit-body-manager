"""
omcore.py - Outfit & Body Manager: everything but the window.

  * Library   the outfits and body types, one JSON file each, in the folder the in-game menu uses
              (<mods folder>\\OutfitBodyManager\\library\\{outfits,bodies,both}). The game and this app read and write
              the same files, so both always show the same list. "both" holds an outfit and a body shape saved together.
  * Codes     share codes: OUTFIT1-..., BODY1-... and BOTH1-... (version byte, zlib JSON, CRC32), checked strictly
              before anything is saved. FLOCK2- codes from the old app still import.
  * GameDir   finds the game's mods folder, checks the in-game menu and ViceHook are installed, and imports the
              outfits saved in the menu's Wardrobe > Outfits slots (outfits.ini).

No GUI code in here. Self-test: python omcore.py
"""
import base64
import json
import os
import re
import shutil
import struct
import time
import zlib
from dataclasses import dataclass, field
from pathlib import Path

DATA_DIR = "OutfitBodyManager"          # <mods>\\OutfitBodyManager: the in-game menu's own folder
APP_NAME = "Outfit & Body Manager"
DISCORD_INVITE = "https://discord.gg/kd5SGZCt8M"
VICEHOOK_URL = "https://github.com/0x000NULL/vicehook/releases/latest"  # the in-game menu needs ViceHook
REPO = "relevant3131/outfit-body-manager"  # where releases come from (update.cfg next to the app can name another)
RELEASES_API = "https://api.github.com/repos/{repo}/releases/latest"

OUTFITS, BODIES, BOTH = "outfits", "bodies", "both"
KINDS = (OUTFITS, BODIES, BOTH)
TYPE_OF = {OUTFITS: "outfit", BODIES: "body", BOTH: "both"}
PREFIX = {OUTFITS: "OUTFIT", BODIES: "BODY", BOTH: "BOTH"}
WHO = ("jason", "lucia", "")
MAX_NAME = 48
MAX_OUTFIT = 64 * 1024
MAX_CODE = 16000
MAX_DECODED = 128 * 1024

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
    face_of: str = ""         # OUTFITS: whose face the character had when it was saved (a model name, "" their own)
    body_of: str = ""         # OUTFITS: whose body

    def payload(self):
        d = {"name": self.name, "who": self.who}
        if self.kind != BODIES:
            d["outfit"] = self.outfit
        if self.kind != OUTFITS:
            d["shape"] = self.shape
        if self.kind == OUTFITS and self.face_of:
            d["face_of"] = self.face_of
        if self.kind == OUTFITS and self.body_of:
            d["body_of"] = self.body_of
        return d

    def pieces(self):
        return [t for t in self.outfit.split(",") if t] if self.kind != BODIES else []

    def signature(self):
        """What makes two items the same, whatever they're called."""
        shape = json.dumps({k: v for k, v in self.shape.items() if k != "who"}, sort_keys=True)
        if self.kind == OUTFITS:
            return OUTFITS, self.who, tuple(sorted(self.pieces()))
        if self.kind == BOTH:
            return BOTH, self.who, tuple(sorted(self.pieces())), shape
        return BODIES, shape


def validate(item: Item) -> Item:
    if item.kind not in KINDS:
        raise CodeError("unknown kind")
    item.name = clean_name(item.name)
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
    if isinstance(item.created, bool) or not isinstance(item.created, int) or not 0 <= item.created <= 4_102_444_800:
        raise CodeError("bad date")
    return item


def slug(name):
    s = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")[:40].strip("-")
    return s or "item"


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
        created = d.get("created", 0)
        item = Item(kind=kind, name=d.get("name", ""), who=d.get("who", "") or "", outfit=d.get("outfit", "") or "",
                    shape=d.get("shape", {}) if kind != OUTFITS else {}, created=created if isinstance(created, int) else 0,
                    file=file, saved_by=str(d.get("saved_by", ""))[:16], pinned=d.get("pinned") is True,
                    face_of=d.get("face_of", "") if isinstance(d.get("face_of", ""), str) else "",
                    body_of=d.get("body_of", "") if isinstance(d.get("body_of", ""), str) else "")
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
        d = {"type": TYPE_OF[item.kind], "format": 1, "name": item.name, "who": item.who}
        if item.kind != BODIES:
            d["outfit"] = item.outfit
        if item.kind != OUTFITS:
            d["shape"] = item.shape
        d["created"] = item.created
        d["saved_by"] = item.saved_by or "app"
        if item.pinned:
            d["pinned"] = True
        if item.face_of:
            d["face_of"] = item.face_of
        if item.body_of:
            d["body_of"] = item.body_of
        write_atomic(self.folder(item.kind) / item.file, json.dumps(d, indent=2) + "\n")
        return item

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
                    face_of=item.face_of, body_of=item.body_of)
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


# ---------------------------------------------------------------------------------------------------------------------
# share codes
# ---------------------------------------------------------------------------------------------------------------------

# Share codes are kept forever. The format is OUTFIT1- / BODY1- / BOTH1- and base64 of: a version byte (1), zlib of the
# item's JSON, and a CRC32. It never changes: what a new version adds goes into the JSON as new keys, which older
# versions pass on as they are (clean_shape) and the game reads when it knows them. So every code made by any version
# imports in every later one (tests: CODES_1_0_0 and CODES_1_1_0 below), and new codes still import in 1.1.0.
def encode(item: Item) -> str:
    item = validate(Item(**{**item.__dict__}))
    raw = json.dumps(item.payload(), separators=(",", ":"), sort_keys=True).encode("utf-8")
    body = bytes([1]) + zlib.compress(raw, 9)
    blob = body + struct.pack(">I", zlib.crc32(body))
    return f"{PREFIX[item.kind]}1-" + base64.urlsafe_b64encode(blob).rstrip(b"=").decode("ascii")


def _unpack(text, version):
    try:
        blob = base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))
    except Exception:
        raise CodeError("the code isn't valid (it was cut or changed)")
    if len(blob) < 6:
        raise CodeError("the code is too short (was it cut off?)")
    body, crc = blob[:-4], blob[-4:]
    if struct.pack(">I", zlib.crc32(body)) != crc:
        raise CodeError("the code was copied wrong (a part is missing or changed)")
    if body[0] != version:
        raise CodeError("the code's version doesn't match")
    d = zlib.decompressobj()
    try:
        raw = d.decompress(body[1:], MAX_DECODED)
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
    m = re.match(r"^(OUTFIT|BODY|BOTH|FLOCK)(\d{1,3})-([A-Za-z0-9_-]+)$", code)
    if not m:
        raise CodeError("that isn't an outfit or body type code (they start with OUTFIT1-, BODY1- or BOTH1-)")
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
    kind = {"OUTFIT": OUTFITS, "BODY": BODIES, "BOTH": BOTH}[prefix]
    item = Item(kind=kind, name=d.get("name", ""), who=d.get("who", "") or "",
                outfit=d.get("outfit", "") if kind != BODIES else "",
                shape=d.get("shape", {}) if kind != OUTFITS else {},
                face_of=d.get("face_of", "") if isinstance(d.get("face_of", ""), str) else "",
                body_of=d.get("body_of", "") if isinstance(d.get("body_of", ""), str) else "")
    if kind == BODIES and not item.who and isinstance(item.shape, dict) and item.shape.get("who") in ("jason", "lucia"):
        item.who = item.shape["who"]
    return validate(item)


# ---------------------------------------------------------------------------------------------------------------------
# updates
# ---------------------------------------------------------------------------------------------------------------------

def _vtuple(v):
    m = re.match(r"^v?(\d+)\.(\d+)\.(\d+)", str(v).strip())
    return tuple(int(x) for x in m.groups()) if m else None


def update_offer(release, current):
    """GitHub's latest release (its API's JSON) against the running version. -> {"version", "url", "notes"} when there's
    one to install, else None. Like update.bat: any other version is offered (releases were renumbered once), but only a
    full release that has the portable zip update.bat installs."""
    if not isinstance(release, dict) or release.get("draft") or release.get("prerelease"):
        return None
    tag = _vtuple(release.get("tag_name", ""))
    have = _vtuple(current)
    if not tag or not have or tag == have:
        return None
    assets = [a.get("name", "") for a in release.get("assets") or [] if isinstance(a, dict)]
    if not any(re.match(r"^OutfitBodyManager-.*-portable\.zip$", n) for n in assets):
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
    """The game's mods folder (with OutfitBodyManager.asi and ViceHook.dll in it) and the menu's own folder in it,
    mods\\OutfitBodyManager (the library, outfits.ini, settings.ini)."""

    def __init__(self, folder):
        self.mods_dir = GameDir.resolve(folder)

    @staticmethod
    def is_mods(p):
        try:
            return p.is_dir() and ((p / "OutfitBodyManager.asi").is_file() or (p / DATA_DIR).is_dir()
                                   or ((p / "ViceHook.dll").is_file() and p.name.lower() == "mods"))
        except OSError:
            return False  # a folder Windows won't let us look into

    @staticmethod
    def resolve(folder):
        """Accepts the folder the emulator runs from (with the mods folder in it), the mods folder, or the menu's own
        folder in it (mods\\OutfitBodyManager). -> the mods folder or None."""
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
            lines = (Path(base) / "OutfitBodyManager" / "installs.txt").read_text("utf-8", errors="replace").splitlines()
        except OSError:
            return out
        for line in lines:
            mods = line.strip().split("|")[-1].strip()
            if not mods:
                continue
            m = GameDir.resolve(mods)
            if m and str(m).lower() not in seen:
                seen.add(str(m).lower())
                out.append(m.parent)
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
        s["menu"] = (m / "OutfitBodyManager.asi").is_file()
        s["vicehook"] = (m / "ViceHook.dll").is_file() or (m.parent / "ViceHook.dll").is_file()
        return s

    def menu_is_current(self, bundled: Path):
        """True when the in-game menu in this mods folder is the same file as `bundled` (the one that came with this app).
        None when there's nothing to compare (no menu in the game, or none next to the app)."""
        if not self.found() or not bundled.is_file() or not (self.mods_dir / "OutfitBodyManager.asi").is_file():
            return None
        return file_sha256(self.mods_dir / "OutfitBodyManager.asi") == file_sha256(bundled)

    def install_menu(self, bundled: Path):
        """Puts `bundled` into the game as OutfitBodyManager.asi and checks it's there. A copy the game still has open
        can't be overwritten but can be renamed: it's moved aside (OutfitBodyManager-old-*.bak, never loaded, cleared
        next time) and the new one goes in, for the next start of the game. -> "" when done, else why not."""
        if not self.found():
            return "the game folder isn't set"
        dest = self.mods_dir / "OutfitBodyManager.asi"
        for old in self.mods_dir.glob("OutfitBodyManager-old-*.bak"):
            try:
                old.unlink()
            except OSError:
                pass  # still open in a running game: cleared another time
        try:
            shutil.copyfile(bundled, dest)
        except OSError:
            try:
                dest.rename(self.mods_dir / f"OutfitBodyManager-old-{int(time.time())}.bak")
                shutil.copyfile(bundled, dest)
            except OSError as e:
                return f"couldn't write into {self.mods_dir} ({e.strerror or e}). Close the game and try again"
        if file_sha256(dest) != file_sha256(bundled):
            return "the copy in the game doesn't match. Close the game and try again"
        return ""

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
            item = Item(kind=OUTFITS, name=d.get("name", "Outfit"), who=d.get("char", ""),
                        outfit=",".join(str(t) for t in d.get("tokens", [])), created=int(d.get("created", 0) or 0))
            item = validate(item)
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


# ---------------------------------------------------------------------------------------------------------------------
# 1.2.0: the Character Editor. The same sliders as the in-game menu's Body Shape (menu/engine/src/bodyshape.cpp: the
# tests check the two lists agree), and the live link that sends them to the game as they move.
# ---------------------------------------------------------------------------------------------------------------------
BODY_GROUPS = ("Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck")
BODY_CONTROLS = (  # key, label, group, lowest (the highest is 150): -50 for one that only goes up from the character's own
    ("chest_fat", "Chest Fat", 0, -100), ("chest_muscle", "Chest Muscle", 0, -50), ("breast_size", "Breast Size", 0, -100),
    ("breast_height", "Breast Height", 0, -100), ("breast_spacing", "Breast Spacing", 0, -100),
    ("breast_round", "Breast Roundness", 0, -100), ("cleavage", "Cleavage", 0, -100), ("chest_height", "Chest Height", 0, -100),
    ("belly_fat", "Belly Fat", 1, -100), ("belly_muscle", "Belly Muscle", 1, -50), ("belly_round", "Belly Roundness", 1, -50),
    ("love_handles", "Love Handles", 1, -100), ("love_handles_muscle", "Love Handles Muscle", 1, -50),
    ("hip_fat", "Hip Fat", 2, -100), ("hip_muscle", "Hip Muscle", 2, -50), ("hip_width", "Hip Width", 2, -50),
    ("hip_height", "Hip Height", 2, -100), ("butt_fat", "Butt Fat", 2, -100), ("butt_muscle", "Butt Muscle", 2, -50),
    ("butt_size", "Butt Size", 2, -50), ("thigh_fat", "Thigh Fat", 3, -100), ("thigh_muscle", "Thigh Muscle", 3, -50),
    ("calf_fat", "Calf Fat", 3, -100), ("calf_muscle", "Calf Muscle", 3, -50), ("shoulder_fat", "Shoulder Fat", 4, -100),
    ("shoulder_muscle", "Shoulder Muscle", 4, -50), ("upper_arm_fat", "Upper Arm Fat", 4, -100),
    ("upper_arm_muscle", "Upper Arm Muscle", 4, -50), ("biceps", "Biceps", 4, -50), ("triceps", "Triceps", 4, -50),
    ("forearm_fat", "Forearm Fat", 4, -100), ("forearm_muscle", "Forearm Muscle", 4, -50), ("back_fat", "Back Fat", 5, -100),
    ("back_muscle", "Back Muscle", 5, -50), ("neck_fat", "Neck Fat", 5, -100), ("neck_muscle", "Neck Muscle", 5, -50),
)
FACE_SECTIONS = ("Head", "Jaw & Chin", "Cheeks", "Eyes", "Ears", "Teeth & Neck")
FACE_CONTROLS = (  # key, label, section; each from -100 to 100
    ("head_w", "Head Width", 0), ("head_h", "Head Height", 0), ("head_d", "Head Depth", 0), ("occ", "Back of the Head", 0),
    ("jaw_s", "Jaw Size", 1), ("jaw_w", "Jaw Width", 1), ("jaw_f", "Jaw Forward", 1), ("jaw_u", "Jaw Height", 1),
    ("chin_s", "Chin Size", 1), ("chin_w", "Chin Width", 1), ("chin_f", "Chin Forward", 1), ("chin_u", "Chin Height", 1),
    ("cheek_s", "Cheek Fullness", 2), ("cheek_o", "Cheeks Out", 2), ("cheek_u", "Cheek Height", 2), ("eye_s", "Eye Size", 3),
    ("eye_o", "Eye Spacing", 3), ("eye_u", "Eye Height", 3), ("eye_f", "Eye Depth", 3), ("iris_s", "Iris Size", 3),
    ("pupil_s", "Pupil Size", 3), ("ear_s", "Ear Size", 4), ("ear_o", "Ears Out", 4), ("ear_u", "Ear Height", 4),
    ("ear_lobe", "Earlobe Size", 4), ("ear_top_u", "Ear Tips Height", 4), ("ear_top_o", "Ear Tips Out", 4),
    ("teeth_s", "Teeth Size", 5), ("throat", "Throat", 5), ("neck_w", "Neck Sides", 5),
)
FIT_CONTROLS = (  # key, label, lowest in cm (the highest is 10)
    ("chest", "Clothes at the Chest", -6), ("waist", "Clothes at the Waist", -6), ("hips", "Clothes at the Hips", -6),
    ("legs", "Clothes at the Legs", -6), ("shoulders", "Clothes at the Shoulders", -6), ("bust", "Bust of the Clothes", -6),
    ("shoulder_w", "Shoulder Width", 0), ("arm_len", "Arm Length", 0),
)
BOUNCE_CONTROLS = (("breast", "Breast Bounce", 200, 0), ("butt", "Butt Bounce", 200, 0), ("soft", "Bounce Softness", 100, 50),
                   ("settle", "Bounce Settling", 100, 50))  # key, label, highest, the game's own
SIZE_RANGE = (100, 125)  # Body Size: % of the character's own; the menu caps it at 125% of their own height


def blank_shape():
    """A shape with every slider at the character's own (what Reset gives)."""
    return {"body": {}, "face": {}, "fit": {}, "bounce": {k: d for k, _, _, d in BOUNCE_CONTROLS}, "size": 100, "stand": True}


def shape_limits():
    """{(group, key): (lo, hi)} for every slider of a shape."""
    lim = {("body", k): (lo, 150) for k, _, _, lo in BODY_CONTROLS}
    lim.update({("face", k): (-100, 100) for k, _, _ in FACE_CONTROLS})
    lim.update({("fit", k): (lo, 10) for k, _, lo in FIT_CONTROLS})
    lim.update({("bounce", k): (0, hi) for k, _, hi, _ in BOUNCE_CONTROLS})
    return lim


def tidy_shape(shape):
    """A shape for the menu: every value a number inside its slider, zeros left out (as the menu writes them)."""
    lim = shape_limits()
    out = {"body": {}, "face": {}, "fit": {}, "bounce": {}}
    for g in ("body", "face", "fit", "bounce"):
        for k, v in (shape.get(g) or {}).items():
            if (g, k) not in lim or not isinstance(v, (int, float)) or v != v:
                continue
            lo, hi = lim[(g, k)]
            v = round(min(hi, max(lo, float(v))), 1)
            if v != 0 or g == "bounce":
                out[g][k] = int(v) if v == int(v) else v
    size = shape.get("size", 100)
    size = min(SIZE_RANGE[1], max(SIZE_RANGE[0], float(size) if isinstance(size, (int, float)) else 100.0))
    out["size"] = int(size) if size == int(size) else round(size, 1)
    out["stand"] = bool(shape.get("stand", True))
    return out


class LiveLink:
    """The Character Editor's line to the in-game menu: mods\\OutfitBodyManager\\live. edit.json is what the app asks
    (written whole, then moved into place); result.json what the menu answered. The menu looks twice a second."""

    def __init__(self, data_dir):
        self.dir = Path(data_dir) / "live" if data_dir else None
        self.seq = int(time.time() * 1000)  # always above what this game has seen from an earlier run of the app

    def ok(self):
        return self.dir is not None

    def _write(self, d):
        if not self.dir:
            return 0
        self.seq += 1
        d = {**d, "seq": self.seq, "sent": int(time.time()), "format": 1}
        try:
            self.dir.mkdir(parents=True, exist_ok=True)
            write_atomic(self.dir / "edit.json", json.dumps(d, separators=(",", ":")))
        except OSError:
            return 0
        return self.seq

    def send(self, who, shape):
        """The shape on Jason or Lucia ("" whoever is played) now. -> its number (0: couldn't write)."""
        return self._write({"op": "set", "who": who if who in ("jason", "lucia") else "", "shape": tidy_shape(shape)})

    def ask(self, who=""):
        """Asks for the shape on now; the answer's "shape" has it."""
        return self._write({"op": "get", "who": who if who in ("jason", "lucia") else ""})

    def result(self):
        """The menu's last answer: {"seq", "ok", "who", "why", "shape"}, or None."""
        if not self.dir:
            return None
        try:
            r = json.loads((self.dir / "result.json").read_text("utf-8"))
        except (OSError, ValueError):
            return None
        return r if isinstance(r, dict) and isinstance(r.get("seq"), (int, float)) else None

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
        # an outfit and a body together: who is required, both parts kept, its own folder
        bo = lib.add(Item(kind=BOTH, name="Beach Look", who="lucia", outfit=o.outfit, shape=b.shape))
        assert (Path(tmp) / "library" / "both" / "beach-look.json").is_file() and lib.items(BOTH)[0].shape["size"] == 105.0
        try:
            validate(Item(kind=BOTH, name="x", who="", outfit=o.outfit, shape=b.shape))
            raise AssertionError("both without who")
        except CodeError:
            pass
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
            bt = decode(codes["both"])
            assert bt.kind == BOTH and bt.who == "lucia" and len(bt.pieces()) == 6 and bt.shape["fit"] == {"tops": 3.0}
        # real codes shared in the Discord, made by a 1.0.0 app (no face, body or hair in them): they import as they are,
        # and the game puts on the face and body their names say (faces::partsFromName)
        real_both, real_body = decode("BOTH1-AXjaXVLLbtwwDPyVwGehoEzqQQE-6HnquXc38SJGt3aR9bZog_x76TjuoSdxRsMBNdRrt4zfpy50X8brtGzzMj58XtdvD7pT3XrfLvMmd6lx0cWQalyTLY7Udf45hX_0O7LImOx5x9VVF5kPpGtGMgkOBBq5N57UgIQZC_nApffo2KmhhwQtZx9q9KxJJzVo7UqfNATw3EzcVcC1GuNTMDZxtcmLlzE2stGhxJbRF1Flw9LGPrhSm-Ma1cCFoCGDjATkrKWdaiAOGIDEse-lkZgAcrShZPFHlCGIbDI-muB9s1Frq4aIBawuFLAZaBrE64wkeEsJMFY1nJkFjykbAzLEGVWIUDEm12SIj7yCTlgNcZZnf4QWnHM12yqqM7lQiKOhft_S7Xn8IQt87b6uT7_lfFNS3ZfHg3uZxpusED6B0PftLG_Ttl1FYQ60XrajlubL-N66V_vy9-I2_xFKwyHexuWpC9vLfVLdr-dV_sf1_jiP3dt_8C_YNpr6nTma3Q"), decode("BODY1-AXjaXY4xCsMwDEWvEv5sijN08dhDdFcThxhcucQypQ25e5SILp30_tMXaAXTMyLgTjmyJKbuVsZP18OhzvTS1YqHGp2bU2o8mFsiVUHwF6-6yQ9rFMnauFoqkxjr8UTn6UFJDGr6quq9lYV4RJClRYf3XPSr3IZE2P7iDhWdOB9bpyqO")
        assert real_both.name == "Valentina Look 1" and len(real_both.pieces()) == 24 and "face_of" not in real_both.shape
        assert real_body.name == "Valentina Body 1" and real_body.kind == BODIES and real_body.who == "lucia"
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
        assert "face_part" not in clean_shape({"face_part": {"model": "../x", "pieces": "AA"}})
        assert "face_part" not in clean_shape({"face_part": {"model": "0x1", "pieces": "AA<script>"}})
        assert encode(full).startswith("BOTH1-") and base64.urlsafe_b64decode(encode(full)[6:] + "==")[0] == 1  # format byte stays 1
        # an outfit saved as someone else keeps that in its code (for the heads-up)
        assert decode(encode(Item(kind=OUTFITS, name="As Vicki", who="lucia", outfit=o.outfit, face_of="cs_vicki"))).face_of == "cs_vicki"
        # updates: another version with the portable zip is offered; the same one, drafts and zip-less ones aren't
        rel = {"tag_name": "v1.2.0", "html_url": "https://github.com/x/y/releases/tag/v1.2.0", "body": "## New\n- Faster menu",
               "assets": [{"name": "OutfitBodyManager-1.2.0-portable.zip"}, {"name": "OutfitBodyManager-1.2.0-Setup.exe"}]}
        assert update_offer(rel, "1.0.0") == {"version": "1.2.0", "url": rel["html_url"], "notes": "New"}
        assert update_offer(rel, "1.2.0") is None and update_offer({**rel, "draft": True}, "1.0.0") is None
        assert update_offer({**rel, "assets": []}, "1.0.0") is None and update_offer({**rel, "tag_name": "nope"}, "1.0.0") is None
        assert update_offer(rel, "1.3.0")["version"] == "1.2.0"  # renumbered releases still reach everyone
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
        # the game folder: the emulator's folder, mods\\ or mods\\OutfitBodyManager\\ finds the mods folder
        game = Path(tmp) / "Game"
        (game / "mods" / "OutfitBodyManager").mkdir(parents=True)
        (game / "mods" / "OutfitBodyManager" / "outfits.ini").write_text(
            "# saved outfits\nlucia_original=12510F45,=D4FFD87F:768BC00A\nlucia_1=EB888E63\njason_story=7B8E374A\nbad_1=ZZ\n")
        for f in (game, game / "mods", game / "mods" / "OutfitBodyManager"):
            assert GameDir(f).mods == game / "mods", f
        runner = Path(tmp) / "vodka" / "target" / "release"  # a fresh install: the menu and ViceHook, no folder of its own yet
        (runner / "mods").mkdir(parents=True)
        (runner / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ")
        (runner / "mods" / "ViceHook.dll").write_bytes(b"MZ")
        assert GameDir(runner).mods == runner / "mods" and GameDir(runner / "mods").found()
        assert GameDir(runner).library_root() == runner / "mods" / "OutfitBodyManager" / "library"
        os.environ["LOCALAPPDATA"] = str(Path(tmp) / "local")
        (Path(tmp) / "local" / "OutfitBodyManager").mkdir(parents=True)
        (Path(tmp) / "local" / "OutfitBodyManager" / "installs.txt").write_text(f"{runner / 'mods'}\nvodka|larp|{game / 'mods'}\nC:\\nowhere\n")
        assert GameDir.recorded() == [runner, game]
        assert GameDir(Path(tmp)).mods is None
        g = GameDir(game)
        assert [x[0] for x in g.saved_slots()] == ["Lucia original outfit", "Lucia outfit 1"]
        st = g.status()
        assert not st["menu"] and not st["vicehook"]
        (game / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ")
        (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
        st = g.status()
        assert st["menu"] and st["vicehook"]
        # the in-game menu is checked against the one that came with the app, and replaced, also over a leftover
        newer = Path(tmp) / "app-menu.asi"
        newer.write_bytes(b"MZ-1.1.1")
        assert g.menu_is_current(newer) is False
        (game / "mods" / "OutfitBodyManager-old-1.bak").write_bytes(b"old")
        assert g.install_menu(newer) == "" and g.menu_is_current(newer) is True
        assert not (game / "mods" / "OutfitBodyManager-old-1.bak").exists()
        assert g.menu_is_current(Path(tmp) / "nothing.asi") is None
        # the old app's library moves in once
        oldlib = Path(tmp) / "oldapp"
        oldlib.mkdir()
        (oldlib / "neon.json").write_text(json.dumps({"name": "Neon Night", "char": "lucia", "tokens": ["12510F45"], "body": {}, "created": 5}))
        lib2 = Library(Path(tmp) / "lib2")
        assert migrate_old_library(oldlib, lib2) == 1 and migrate_old_library(oldlib, lib2) == 0
        assert lib2.items(OUTFITS)[0].name == "Neon Night"

    # 1.2.0: the Character Editor's sliders are the menu's, and its live link writes what the menu reads
    cpp = Path(__file__).resolve().parent.parent / "menu" / "engine" / "src" / "bodyshape.cpp"
    if cpp.is_file():
        src = cpp.read_text("utf-8")
        body = re.findall(r'\{"(\w+)", "([^"]+)", G_\w+, 0x[0-9A-Fa-f]+u, (0x[0-9A-Fa-f]+u|0), \d\}', src)
        assert [(k, l, -100 if m != "0" else -50) for k, l, m in body] == [(k, l, lo) for k, l, _, lo in BODY_CONTROLS], "body sliders differ from the menu's"
        face = re.findall(r'\{"(\w+)", "([^"]+)", S_\w+, \{', src)
        assert face == [(k, l) for k, l, _ in FACE_CONTROLS], "face sliders differ from the menu's"
        fit = re.findall(r'\{"(\w+)", "([^"]+)", "[^"]*", (-?\d+)\.f\}', src)
        assert [(k, l, int(lo)) for k, l, lo in fit] == list(FIT_CONTROLS), "clothes fit sliders differ from the menu's"
    t = tidy_shape({"body": {"hip_width": 400, "chest_fat": 0, "nope": 5}, "face": {"jaw_w": -30.04}, "size": 300, "fit": {"arm_len": -3}})
    assert t["body"] == {"hip_width": 150} and t["face"] == {"jaw_w": -30} and t["size"] == 125 and t["fit"] == {}, t
    clean_shape(t)  # what the editor saves, the library takes
    with tempfile.TemporaryDirectory() as tmp:
        link = LiveLink(Path(tmp))
        n = link.send("lucia", {"body": {"butt_size": 20}, "size": 105})
        d = json.loads((Path(tmp) / "live" / "edit.json").read_text("utf-8"))
        assert d["seq"] == n and d["op"] == "set" and d["who"] == "lucia" and d["shape"]["body"] == {"butt_size": 20}
        assert link.ask("") == n + 1 and link.result() is None
        (Path(tmp) / "live" / "result.json").write_text('{"seq": %d, "ok": true, "who": "lucia"}' % (n + 1))
        assert link.result()["ok"] is True
    print("all tests passed")
