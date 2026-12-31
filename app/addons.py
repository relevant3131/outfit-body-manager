"""
addons.py - the add-ons of the in-game menu: which ones are in a mods folder, the list of the ones to get, and putting one
in, bringing it up to date and taking it out (Add-ons; 2.0.1).

The list is addons/list.json on the project's GitHub page (addons/README.md says how one gets on it). It names every file of
an add-on with its SHA-256, so what's put into the game is what was on the list, or nothing. What was put in is written down
in mods\\SolaceVI\\addon-files.json: taking an add-on out deletes those files and no others. One that was put in by hand is
known by its .asi: every add-on has the name of the menu's shared memory (menu/src/solacevi_addon.h) and its own id in it.

Run:  python addons.py check FILE      looks through a list (used on GitHub, and before one is put online)
      python addons.py entry ZIP ...   makes the list's entry for an add-on's zip (addons/README.md)
"""
import hashlib
import io
import json
import os
import re
import sys
import urllib.error
import urllib.request
import zipfile
from dataclasses import dataclass, field
from pathlib import Path

from omcore import DATA_DIR, _vtuple, file_sha256, write_atomic

LIST_URL = "https://raw.githubusercontent.com/{repo}/main/addons/list.json"
MARK = "SolaceVI.addons.".encode("utf-16-le")  # in every add-on's .asi: how it finds the menu
TRY = "addons-to-try"  # mods\SolaceVI\addons-to-try: a list.json and its zips. While it's there it's the list, to try one before it's online
MOST_LIST, MOST_ZIP, MOST_FILES, MOST_SIZE = 1 << 20, 64 << 20, 400, 200 << 20
OURS = {"solacevi", "outfitbodymanager", "outfitmanager"}  # the menu itself, under all its names
PROGRAMS = {".asi", ".dll", ".exe", ".com", ".scr", ".bat", ".cmd", ".ps1", ".psm1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".hta", ".msi", ".lnk", ".url", ".reg", ".cpl", ".jar", ".py"}
DEVICES = re.compile(r"(con|prn|aux|nul|com\d|lpt\d)(\.|$)", re.I)
ID = re.compile(r"[a-z0-9._-]{1,63}")
LINK = re.compile(r"https://github\.com/[\w.-]+/[\w.-]+(/[\w./%+-]*)?")
DOWNLOAD = re.compile(r"https://github\.com/[\w.-]+/[\w.-]+/releases/download/[\w.%+-]+/[\w.%+-]+\.zip")


class AddonError(Exception):
    """Why it couldn't be done, in words for the player."""


def good_path(rel):
    """A file of an add-on: the .asi itself, or something that isn't a program in a folder of its own. Never a way out of the
    mods folder, and never the menu's."""
    parts = rel.split("/") if isinstance(rel, str) else []
    if not 1 <= len(parts) <= 6:
        return False
    for p in parts:
        if not p or len(p) > 100 or p[-1] in ". " or p[0] == " " or re.search(r'[\x00-\x1f\x7f<>:"|?*\\]', p) or DEVICES.match(p):
            return False
    ext = os.path.splitext(parts[-1])[1].lower()
    if len(parts) == 1:
        return ext == ".asi" and os.path.splitext(parts[0])[0].lower() not in OURS
    return ext not in PROGRAMS and parts[0].lower() not in OURS


def good_files(paths):
    """One .asi, and at most one folder beside it."""
    paths = list(paths)
    return (0 < len(paths) <= MOST_FILES and all(good_path(p) for p in paths) and len({p.lower() for p in paths}) == len(paths)
            and sum("/" not in p for p in paths) == 1 and len({p.split("/")[0].lower() for p in paths if "/" in p}) <= 1)


@dataclass
class Offer:
    """An add-on on the list."""
    id: str
    name: str
    author: str
    version: str
    about: dict            # what it does, by language; "en" is always there
    needs: str             # the SolaceVI version it works with, or a later one
    page: str
    download: str
    size: int
    sha256: str
    files: dict            # every file of it, from the mods folder on: its SHA-256
    makes: list            # files it makes itself while you play (its settings, its log)

    @property
    def asi(self):
        return next(p for p in self.files if "/" not in p)


def read_offer(d):
    """An entry of the list -> Offer; ValueError says what's wrong with it."""
    def need(ok, what):
        if not ok:
            raise ValueError(what)

    def text(key, most):
        v = d.get(key)
        need(isinstance(v, str) and 0 < len(v.strip()) <= most and v.isprintable() and "|" not in v, key)
        return v.strip()
    need(isinstance(d, dict), "not an entry")
    about = d.get("about")
    need(isinstance(about, dict) and "en" in about and all(isinstance(v, str) and 0 < len(v) <= 160 and v.isprintable() for v in about.values()), "about")
    files, makes = d.get("files"), d.get("makes", [])
    need(isinstance(files, dict) and good_files(files) and all(isinstance(h, str) and re.fullmatch("[0-9a-f]{64}", h) for h in files.values()), "files")
    need(isinstance(makes, list) and all(good_path(p) and "/" in p for p in makes), "makes")
    folders = {p.split("/")[0].lower() for p in [*files, *makes] if "/" in p}
    need(len(folders) <= 1, "makes: another folder")
    o = Offer(text("id", 63), text("name", 40), text("author", 40), text("version", 24), about, text("needs", 24), d.get("page") or "", text("download", 300), d.get("size"), text("sha256", 64), files, makes)
    need(ID.fullmatch(o.id), "id")
    need(_vtuple(o.version) and _vtuple(o.needs), "version")
    need(isinstance(o.page, str) and (not o.page or LINK.fullmatch(o.page)), "page: not on GitHub")
    need(DOWNLOAD.fullmatch(o.download), "download: not a file of a GitHub release")
    need(isinstance(o.size, int) and 0 < o.size <= MOST_ZIP, "size")
    need(re.fullmatch("[0-9a-f]{64}", o.sha256), "sha256")
    return o


def read_list(text):
    """The list -> ([Offer] by name, [what's wrong with the others]). An entry that isn't right is left out: the rest still works."""
    d = json.loads(text)
    out, wrong, ids, asis = [], [], set(), set()
    for e in d["addons"]:
        try:
            o = read_offer(e)
            if o.id in ids or o.asi.lower() in asis:
                raise ValueError("on the list twice")
        except ValueError as err:
            wrong.append(f"{e.get('id') if isinstance(e, dict) else e}: {err}")
            continue
        ids.add(o.id), asis.add(o.asi.lower())
        out.append(o)
    return sorted(out, key=lambda o: o.name.lower()), wrong


def fetch(url, most):
    req = urllib.request.Request(url, headers={"User-Agent": "SolaceVI-app"})
    with urllib.request.urlopen(req, timeout=20) as r:
        if not r.geturl().startswith("https://"):
            raise OSError("sent on to a page that isn't secure")
        data = r.read(most + 1)
    if len(data) > most:
        raise OSError("bigger than it should be")
    return data


def try_folder(mods):
    f = Path(mods) / DATA_DIR / TRY
    return f if (f / "list.json").is_file() else None


def get_list(repo, mods):
    """-> [Offer]. OSError or ValueError when it can't be had."""
    here = try_folder(mods)
    if here:
        return read_list((here / "list.json").read_text("utf-8-sig"))[0]
    try:
        return read_list(fetch(LIST_URL.format(repo=repo), MOST_LIST).decode("utf-8"))[0]
    except urllib.error.HTTPError as e:
        if e.code == 404:
            return []  # nothing has been put online yet
        raise


def download(offer, mods):
    """The add-on's zip, still unchecked: unpack() does that."""
    here = try_folder(mods)
    try:
        return (here / offer.download.rsplit("/", 1)[1]).read_bytes() if here else fetch(offer.download, offer.size)
    except OSError:
        raise AddonError("The download didn't work. Are you online? Nothing was changed.") from None


def unpack(offer, data):
    """The zip's files, {path: bytes}: only when it's the very file on the list, with the files on the list in it."""
    bad = AddonError("The download isn't the file it should be, so I didn't use it. Nothing was changed.")
    if len(data) != offer.size or hashlib.sha256(data).hexdigest() != offer.sha256:
        raise bad
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            infos = [i for i in z.infolist() if not i.is_dir()]
            if sorted(i.filename for i in infos) != sorted(offer.files) or sum(i.file_size for i in infos) > MOST_SIZE:
                raise bad
            files = {i.filename: z.read(i) for i in infos}
    except (zipfile.BadZipFile, RuntimeError, NotImplementedError, EOFError):
        raise bad from None
    if any(hashlib.sha256(b).hexdigest() != offer.files[p] for p, b in files.items()):
        raise bad
    return files


@dataclass
class Installed:
    """An add-on in the mods folder."""
    id: str                # "" for one that nobody knows yet: put in by hand, not on the list, and not played with
    name: str
    author: str = ""
    version: str = ""
    on: object = None      # its switch; None until the menu has seen it
    ran: bool = False      # the menu heard from it: in the game that's running, or else in the last one
    asi: str = ""          # "": the menu saw it the last time, but its file isn't there
    update: object = None  # the Offer to bring it up to date with
    files: list = field(default_factory=list)  # what goes when it's taken out


_seen = {}  # path: ((size, time, which file on the disk), SHA-256, its text if it's an add-on): a file is only read again when it changed


def _look(path):
    st = path.stat()
    was = _seen.get(str(path))
    now = (st.st_size, st.st_mtime_ns, st.st_ino)
    if not was or was[0] != now:
        data = path.read_bytes()
        was = _seen[str(path)] = (now, hashlib.sha256(data).hexdigest(), data if MARK in data else b"")
    return was


class Addons:
    def __init__(self, mods):
        self.mods = Path(mods)
        self.ini = self.mods / DATA_DIR / "addons.ini"
        self.book = self.mods / DATA_DIR / "addon-files.json"

    # ---- what the menu saw the last time the game ran, and the switches ----
    def seen(self):
        """{id: (on, name, version, author, ran)}. ran: it's running; with the game closed, it was the last time."""
        out = {}
        try:
            lines = self.ini.read_text("utf-8").splitlines()
        except (OSError, ValueError):
            return out
        for line in lines:
            key, eq, rest = line.partition("=")
            parts = rest.split("|")
            if eq and len(parts) == 5 and not key.startswith("#"):
                out[key] = (parts[0] != "0", parts[1], parts[2], parts[3], parts[4] == "1")
        return out

    def switch(self, id_):
        """On or off -> which it is now, None when the menu doesn't know it."""
        on, lines = None, self.ini.read_text("utf-8").splitlines()
        for i, line in enumerate(lines):
            if line.startswith(id_ + "="):
                on = line[len(id_) + 1:len(id_) + 2] == "0"
                lines[i] = f"{id_}={int(on)}{line[len(id_) + 2:]}"
        if on is not None:
            self.ini.write_text("\n".join(lines) + "\n", "utf-8")
        return on

    def _forget(self, id_):
        if id_ in self.seen():
            lines = [l for l in self.ini.read_text("utf-8").splitlines() if not l.startswith(id_ + "=")]
            self.ini.write_text("\n".join(lines) + "\n", "utf-8")

    # ---- what this app put in ----
    def record(self):
        """{id: {"name", "author", "version", "files": {path: SHA-256}, "makes": [path]}}. Paths that couldn't be an add-on's are not taken."""
        try:
            d = json.loads(self.book.read_text("utf-8"))
            return {k: v for k, v in d.items() if isinstance(v["files"], dict) and good_files(v["files"]) and all(good_path(p) for p in v["makes"])
                    and all(isinstance(v[t], str) for t in ("name", "author", "version"))}
        except (OSError, ValueError, KeyError, TypeError, AttributeError):
            return {}

    def _write_record(self, rec):
        write_atomic(self.book, json.dumps(rec, indent=1))

    # ---- which ones are there ----
    def installed(self, offers=()):
        """Every add-on in the mods folder, by name."""
        ini, rec, listed = self.seen(), self.record(), {o.id: o for o in offers}
        there = {}
        try:
            for p in sorted(self.mods.iterdir()):
                if p.suffix.lower() == ".asi" and p.stem.lower() not in OURS and p.is_file():
                    there[p.name.lower()] = p
        except OSError:
            pass
        file_of, taken = {}, set()

        def take(id_, name):
            if id_ not in file_of and name in there and name not in taken:
                file_of[id_] = there[name]
                taken.add(name)
        for id_, r in rec.items():
            take(id_, next(p for p in r["files"] if "/" not in p).lower())
        for o in offers:
            take(o.id, o.asi.lower())
        texts = {}
        for name, p in there.items():
            try:
                texts[name] = _look(p)[2] if name not in taken else b""
            except OSError:
                texts[name] = b""  # Windows won't let it be read just now
        loose = [i for i in {**ini, **listed} if i not in file_of]
        says = {n: [i for i in loose if re.search(rb"(?<![a-z0-9._-])" + re.escape(i.encode()) + rb"\0", t)] for n, t in texts.items() if t}
        for n, ids in says.items():
            if len(ids) == 1 and sum(ids[0] in other for other in says.values()) == 1:
                take(ids[0], n)
        out = []
        for id_ in {**rec, **listed, **ini}:
            p, seen, r, o = file_of.get(id_), ini.get(id_), rec.get(id_), listed.get(id_)
            if not p and not (seen and seen[4]):
                continue
            name = seen[1] if seen else r["name"] if r and p else o.name
            a = Installed(id_, name, *((seen[3], seen[2]) if seen else ("", "")), seen[0] if seen else None, bool(seen and seen[4]), p.name if p else "")
            out.append(a)
            if not p:
                continue
            try:
                now = _look(p)[1]
            except OSError:
                now = ""
            for know in (r, o and vars(o)):  # the file itself says which version it is
                if know:
                    a.files = a.files or [*know["files"], *know["makes"]]
                    if now in know["files"].values():
                        a.version, a.author = know["version"], know["author"]
            if a.asi.lower() not in [f.lower() for f in a.files]:
                a.files.append(a.asi)
            if o and now and now != o.files[o.asi] and (_vtuple(a.version) or (0,)) <= _vtuple(o.version):
                a.update = o
        out += [Installed("", there[n].stem, asi=there[n].name, files=[there[n].name]) for n, t in texts.items() if t and n not in taken]
        return sorted(out, key=lambda a: a.name.lower())

    def running(self):
        """The game is running with the menu in it."""
        return self._open("SolaceVI.asi") and self._writable()

    def stamp(self):
        """Changes when anything installed() looks at does, or the game starts or stops."""
        def of(p):
            try:
                st = p.stat()
                return p.name, st.st_size, st.st_mtime_ns
            except OSError:
                return p.name, None
        try:
            there = sorted(of(p) for p in self.mods.iterdir() if p.suffix.lower() == ".asi")
        except OSError:
            there = []
        return self.running(), of(self.ini), of(self.book), there

    # ---- changing something ----
    def _open(self, name):
        """The game has this file loaded: Windows keeps it from being written."""
        p = self.mods / name
        if not p.is_file():
            return False
        try:
            with open(p, "r+b"):
                return False
        except OSError:
            return True

    def _writable(self):
        probe = self.mods / "solacevi-can-i-write.tmp"
        try:
            probe.write_bytes(b"")
            probe.unlink()
            return True
        except OSError:
            return False

    def _ready(self, *asis):
        """AddonError when nothing should be changed now: the game has these files open, or the folder can't be written."""
        if Path(str(self.mods) + ".vimp-saved").is_dir():
            raise AddonError("VI:MP has put your mods away while it runs. Close it first.")
        if not self._writable():
            raise AddonError("Windows doesn't let me write in your mods folder. Nothing was changed.")
        (self.mods / DATA_DIR).mkdir(exist_ok=True)
        if any(self._open(name) for name in asis):
            raise AddonError("Your game is running. Close it, then try again.")

    def put(self, offer, data):
        """The add-on into the mods folder, new or over the one that's there. All of it, or nothing."""
        files = unpack(offer, data)
        rec = self.record()
        old = rec.get(offer.id, {"files": {}, "makes": []})
        for id_, r in rec.items():
            if id_ != offer.id and {p.lower() for p in files} & {p.lower() for p in r["files"]}:
                raise AddonError(f"{r['name']} has a file of the same name. Take that one out first.")
        was = next((a for a in self.installed([offer]) if a.id == offer.id and a.asi), None)
        self._ready(*([was.asi, "SolaceVI.asi"] if was else []))
        # settings somebody changed stay as they are
        for p in [p for p in files if p.lower().endswith(".ini") and (self.mods / p).is_file()]:
            if file_sha256(self.mods / p) != old["files"].get(p):
                del files[p]
        gone = [p for p in dict.fromkeys([*old["files"], *([was.asi] if was else [])]) if p.lower() not in {f.lower() for f in offer.files}]
        try:
            before = {p: (self.mods / p).read_bytes() if (self.mods / p).is_file() else None for p in [*files, *gone]}
        except OSError:
            raise AddonError("Windows doesn't let me write in your mods folder. Nothing was changed.") from None
        done = []
        try:
            for p in sorted(files, key=lambda p: "/" not in p):  # the .asi last: it's never there without its files
                done.append(p)
                self._write(p, files[p])
            for p in gone:
                done.append(p)
                (self.mods / p).unlink(missing_ok=True)
            rec[offer.id] = {"name": offer.name, "author": offer.author, "version": offer.version, "files": offer.files, "makes": offer.makes}
            self._write_record(rec)
            if not was:
                self._forget(offer.id)  # a switch from an earlier time: it starts switched on
        except OSError as e:
            for p in done:
                try:
                    if before[p] is None:
                        (self.mods / p).unlink(missing_ok=True)
                    else:
                        self._write(p, before[p])
                except OSError:
                    pass
            self._tidy(done)
            why = "Windows Security stopped it." if getattr(e, "winerror", 0) in (225, 226) else "Windows didn't let me write a file."
            raise AddonError(f"{why} Nothing was changed.") from None
        self._tidy(gone)

    def _write(self, rel, data):
        to = self.mods / rel
        to.parent.mkdir(parents=True, exist_ok=True)
        part = to.with_name(to.name + ".new")
        try:
            part.write_bytes(data)
            os.replace(part, to)
        finally:
            part.unlink(missing_ok=True)
        if to.read_bytes() != data:
            raise OSError("not what was written")

    def _tidy(self, paths):
        """Folders of an add-on's that have nothing in them any more."""
        for d in sorted({d for p in paths for d in Path(p).parents if str(d) != "."}, key=lambda d: -len(d.parts)):
            try:
                (self.mods / d).rmdir()
            except OSError:
                pass  # something else is in it

    def take_out(self, a):
        """Deletes an add-on's own files. -> its folder's name when files of somebody else's are still in there, else ""."""
        rec = self.record()
        others = {p.lower() for id_, r in rec.items() if id_ != a.id for p in r["files"]}
        files = [p for p in a.files if good_path(p) and p.lower() not in others]
        self._ready(a.asi, "SolaceVI.asi")
        try:
            (self.mods / a.asi).unlink()  # first: without it the rest does nothing
        except OSError:
            raise AddonError("Windows didn't let me delete it. Nothing was changed.") from None
        for p in files:
            try:
                (self.mods / p).unlink(missing_ok=True)
            except OSError:
                pass
        self._tidy(files)
        try:
            if rec.pop(a.id, None):
                self._write_record(rec)
            self._forget(a.id)
        except OSError:
            pass  # nothing is wrong without it: an add-on without its .asi isn't shown
        return next((f for f in {p.split("/")[0] for p in files if "/" in p} if (self.mods / f).is_dir()), "")


def make_entry(path, id_, name, author, version, needs, page, download_, about, makes):
    """The list's entry for an add-on's zip, with what's in it. ValueError when the zip isn't as it should be."""
    data = Path(path).read_bytes()
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        infos = [i for i in z.infolist() if not i.is_dir()]
        files = {i.filename: hashlib.sha256(z.read(i)).hexdigest() for i in infos}
        asi = [z.read(i) for i in infos if i.filename.lower().endswith(".asi")]
    if len(asi) != 1 or MARK not in asi[0] or id_.encode() + b"\0" not in asi[0]:
        raise ValueError(f"the .asi isn't an add-on called {id_}")
    e = {"id": id_, "name": name, "author": author, "version": version, "about": {"en": about}, "needs": needs, "page": page, "download": download_,
         "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "files": files, "makes": makes}
    unpack(read_offer(e), data)
    return e


def main():
    import argparse
    ap = argparse.ArgumentParser(description="The list of add-ons (addons/README.md)")
    sub = ap.add_subparsers(dest="what", required=True)
    c = sub.add_parser("check")
    c.add_argument("file")
    c.add_argument("--online", action="store_true", help="also gets every download and looks into it")
    e = sub.add_parser("entry")
    e.add_argument("zip")
    for name in ("id", "name", "author", "version", "needs", "page", "download", "about"):
        e.add_argument("--" + name, required=True)
    e.add_argument("--makes", nargs="*", default=[], help="files it makes itself, like \"Its Folder/log.txt\"")
    a = ap.parse_args()
    if a.what == "entry":
        print(json.dumps(make_entry(a.zip, a.id, a.name, a.author, a.version, a.needs, a.page, a.download, a.about, a.makes), indent=2, ensure_ascii=False))
        return 0
    offers, wrong = read_list(Path(a.file).read_text("utf-8"))
    for o in offers if a.online else ():
        try:
            unpack(o, fetch(o.download, MOST_ZIP))
        except (OSError, AddonError) as err:
            wrong.append(f"{o.id}: {err}")
    for w in wrong:
        print("wrong:", w)
    print(f"{len(offers)} add-ons on the list, {len(wrong)} wrong")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
