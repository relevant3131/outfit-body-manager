"""Add-ons (addons.py): the list, what's in a zip, putting one in, bringing it up to date and taking it out, with the game running and
with ones that were put in by hand. No network. Run: python app/test_addons.py"""
import hashlib
import io
import json
import os
import sys
import tempfile
import zipfile
from pathlib import Path

import addons
from addons import MARK, AddonError, Addons, good_path, make_entry, read_list, unpack

fails = 0
HTTP = "https://github.com/x/y/releases/download/v1/"


def check(what, ok):
    global fails
    print(("  ok    " if ok else "  FAIL  ") + what)
    fails += not ok


def asi(id_, version="1.0.0"):
    return b"MZ" + MARK + b"\0\0" + id_.encode() + b"\0" + version.encode() + b"\0"


def zipped(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files.items():
            z.writestr(n, d)
    return b.getvalue()


def made(tmp, id_, version, files, makes=(), name="Skirts"):
    """-> (an Offer, its zip), the way addons/README.md makes one."""
    p = tmp / f"{id_}-{version}.zip"
    p.write_bytes(zipped(files))
    e = make_entry(p, id_, name, "Somebody", version, "2.0.1", "https://github.com/x/y", HTTP + p.name, "Does a thing.", list(makes))
    offers, wrong = read_list(json.dumps({"addons": [e]}))
    assert not wrong, wrong
    return offers[0], p.read_bytes(), e


def everything(d):
    return {p.relative_to(d).as_posix(): p.read_bytes() for p in sorted(d.rglob("*")) if p.is_file()}


def why(do):
    try:
        do()
    except AddonError as e:
        return str(e)
    return ""


def main():
    tmp = Path(tempfile.mkdtemp())
    one = {"Skirts.asi": asi("skirts"), "Skirts/settings.ini": b"a = 1\n", "Skirts/shape.bin": b"old", "Skirts/old/only.txt": b"x"}
    two = {"Skirts.asi": asi("skirts", "1.1.0"), "Skirts/settings.ini": b"a = 1\nb = 2\n", "Skirts/shape.bin": b"new"}
    o1, z1, e1 = made(tmp, "skirts", "1.0.0", one, ["Skirts/log.txt"])
    o2, z2, e2 = made(tmp, "skirts", "1.1.0", two, ["Skirts/log.txt"])
    og, zg, eg = made(tmp, "gen", "2.0.0", {"Gen.asi": asi("gen"), "Gen/x.ini": b"k"}, name="Generator")

    print("Paths and the list")
    for p in ("Skirts.asi", "Skirts/a b/shape.bin", "\u00c4rmel/x.txt"):
        check(f"{p} can be an add-on's", good_path(p))
    for p in ("../x.asi", "Skirts/../../x.txt", "/x.asi", "C:/x.asi", "Skirts\\x.txt", "Skirts/x.dll", "Skirts/run.bat", "x.txt", "SolaceVI.asi", "solacevi/library/a.json",
              "OutfitBodyManager.asi", "ViceHook.dll", "Skirts/con.txt", "Skirts/x.", "Skirts//x", "", "Skirts/a:b", "a/b/c/d/e/f/g", None):
        check(f"{p!r} can't", not good_path(p))
    bad = {"another site": {"download": "https://example.com/a.zip"}, "not a release": {"download": "https://github.com/x/y/raw/main/a.zip"}, "a page elsewhere": {"page": "https://example.com"},
           "two folders": {"files": {**e1["files"], "Other/x.txt": "0" * 64}}, "two programs": {"files": {**e1["files"], "B.asi": "0" * 64}}, "the menu's folder": {"makes": ["SolaceVI/addons.ini"]},
           "somebody's file": {"makes": ["Other/x.txt"]}, "no version": {"version": "new"}, "an odd id": {"id": "Skirts!"}, "a | in the name": {"name": "a|b"}, "no English": {"about": {"de": "x"}}, "no size": {"size": "1"}}
    for what, change in bad.items():
        offers, wrong = read_list(json.dumps({"addons": [{**e1, **change}, eg]}))
        check(f"an entry with {what} is left out, the others stay", [o.id for o in offers] == ["gen"] and len(wrong) == 1)
    check("one id twice: the first counts", [o.version for o in read_list(json.dumps({"addons": [e1, e2]}))[0]] == ["1.0.0"])

    print("What was downloaded")
    check("the right file is taken", unpack(o1, z1) == one)
    check("another file isn't", "isn't the file" in why(lambda: unpack(o1, z2)))
    check("nor a damaged one", "isn't the file" in why(lambda: unpack(o1, z1[:-1] + b"x")))
    sly = zipped({**one, "../evil.asi": b"MZ"})
    os_ = addons.read_offer({**e1, "size": len(sly), "sha256": hashlib.sha256(sly).hexdigest()})
    check("nor one with something in it that isn't on the list", "isn't the file" in why(lambda: unpack(os_, sly)))

    print("In, up to date, and out")
    mods = tmp / "mods"
    (mods / "SolaceVI" / "library").mkdir(parents=True)
    for n, d in {"ViceHook.dll": b"v", "SolaceVI.asi": b"MZ" + MARK, "Other.asi": b"MZ other", "Other/settings.ini": b"o", "SolaceVI/library/a.json": b"{}"}.items():
        (mods / n).parent.mkdir(exist_ok=True)
        (mods / n).write_bytes(d)
    before = everything(mods)
    A = Addons(mods)
    check("other mods and the menu aren't add-ons", A.installed([o1]) == [])
    A.ini.write_text("# words\nskirts=0|Skirts|0.9|Somebody|0\n", "utf-8")
    A.put(o1, z1)
    now = {k: v for k, v in everything(mods).items() if not k.startswith("SolaceVI/addon")}
    check("all of it is there, and nothing else changed", now == {**before, **one})
    check("switched off long ago: it starts on", A.seen() == {})
    a = A.installed([o1])[0]
    check("it's shown before the game has run", (a.id, a.name, a.version, a.on, a.update) == ("skirts", "Skirts", "1.0.0", None, None))
    A.ini.write_text("# words\nskirts=1|Skirts|1.0.0|Somebody|1\n", "utf-8")
    check("a newer one on the list is an update", A.installed([o2])[0].update is o2 and A.installed([])[0].update is None)
    (mods / "Skirts/settings.ini").write_bytes(b"a = 7\n")  # the player's own
    (mods / "Skirts/log.txt").write_bytes(b"log")
    A.put(o2, z2)
    check("up to date: the player's settings stay, an old file goes", everything(mods / "Skirts") == {"settings.ini": b"a = 7\n", "shape.bin": b"new", "log.txt": b"log"} and not (mods / "Skirts/old").exists())
    a = A.installed([o2])[0]
    check("and it says so before the game has run", (a.version, a.update, a.on) == ("1.1.0", None, True))
    check("an older one on the list is no update", A.installed([o1])[0].update is None)
    check("its switch", A.switch("skirts") is False and A.switch("skirts") is True and A.switch("nobody") is None)
    (mods / "Skirts/mine.txt").write_bytes(b"mine")
    check("out: a file that isn't its own stays, and its folder's name comes back", A.take_out(a) == "Skirts" and everything(mods / "Skirts") == {"mine.txt": b"mine"})
    (mods / "Skirts/mine.txt").unlink(), (mods / "Skirts").rmdir()
    left = everything(mods)
    check("everything else is as it was", {k: v for k, v in left.items() if not k.startswith("SolaceVI/addon")} == before and A.installed([o2]) == [] and A.seen() == {} and A.record() == {})

    print("Put in by hand")
    for n, d in one.items():
        (mods / n).parent.mkdir(parents=True, exist_ok=True)
        (mods / n).write_bytes(d)
    a = A.installed([o1])[0]
    check("the list's own file: known, with nothing to update", (a.version, a.update) == ("1.0.0", None))
    check("an older one: an update", A.installed([o2])[0].update is o2)
    A.put(o2, z2)
    check("which goes over it", (mods / "Skirts.asi").read_bytes() == two["Skirts.asi"] and (mods / "Skirts/settings.ini").read_bytes() == b"a = 1\n")
    A.take_out(A.installed([o2])[0])
    check("and out again: only its files", not (mods / "Skirts.asi").exists() and everything(mods / "Skirts") == {"old/only.txt": b"x"})
    (mods / "Skirts/old/only.txt").unlink(), (mods / "Skirts/old").rmdir(), (mods / "Skirts").rmdir()
    (mods / "Renamed.asi").write_bytes(asi("skirts"))
    check("under another file name, never played: found by what's in it", [(a.id, a.asi) for a in A.installed([o1])] == [("skirts", "Renamed.asi")])
    check("not on the list, never played: shown by its file", [(a.id, a.name) for a in A.installed()] == [("", "Renamed")])
    A.put(o2, z2)
    check("its update doesn't leave two of them", [(a.id, a.asi) for a in A.installed([o2])] == [("skirts", "Skirts.asi")] and not (mods / "Renamed.asi").exists())
    A.take_out(A.installed([o2])[0])
    (mods / "Strange.asi").write_bytes(asi("strange"))
    A.ini.write_text("strange=1|Strange One|3|Someone|1\ngone=1|Gone|1|Someone|1\nlong-gone=1|Long Gone|1|Someone|0\n", "utf-8")
    got = {a.id: a for a in A.installed([o1])}
    check("one of somebody else's: known by the menu's name for it", got["strange"].asi == "Strange.asi" and got["strange"].files == ["Strange.asi"])
    check("one without its file is said to be, one from long ago isn't shown", got["gone"].asi == "" and "long-gone" not in got)
    A.take_out(got["strange"])
    check("and only its file goes", {k: v for k, v in everything(mods).items() if not k.startswith("SolaceVI/addon")} == before)

    print("When it can't be done")
    A.put(o1, z1)
    was = everything(mods)
    A.book.write_text(json.dumps({"skirts": {**A.record()["skirts"], "makes": ["../../x.txt"]}}), "utf-8")
    check("a record that somebody changed isn't believed", A.record() == {})
    A.book.write_bytes(was["SolaceVI/addon-files.json"])
    clash, zc, _ = made(tmp, "clash", "1.0.0", {"Skirts2.asi": asi("clash"), "Skirts/shape.bin": b"!"}, name="Clash")
    check("two add-ons never share a file", "Skirts has a file" in why(lambda: A.put(clash, zc)) and everything(mods) == was)
    write, n = Addons._write, [0]

    def breaks(self, rel, data):
        n[0] += 1
        if n[0] == 2:
            raise OSError("disk full")
        write(self, rel, data)
    Addons._write = breaks
    check("a write that fails half way: all of it is as it was", "Nothing was changed" in why(lambda: A.put(o2, z2)) and everything(mods) == was)
    n[0] = 0
    check("the same for a new one", "Nothing was changed" in why(lambda: A.put(og, zg)) and everything(mods) == was and not (mods / "Gen").exists())
    Addons._write = write
    away = Path(str(mods) + ".vimp-saved")
    away.mkdir()
    check("while VI:MP has the mods put away", "VI:MP" in why(lambda: A.put(og, zg)) and "VI:MP" in why(lambda: A.take_out(A.installed()[0])) and everything(mods) == was)
    away.rmdir()
    check("the game isn't running", not A.running())
    stamp = A.stamp()
    check("the same until something changes", A.stamp() == stamp)
    (mods / "By Hand.asi").write_bytes(asi("hand"))
    check("one put in by hand", A.stamp() != stamp)
    (mods / "By Hand.asi").unlink()
    if sys.platform == "win32":
        import ctypes
        import shutil
        dll = Path(os.environ["SystemRoot"]) / "System32" / "version.dll"
        for what in ("Skirts.asi", "SolaceVI.asi"):  # loaded for real, as the game has them
            kept = (mods / what).read_bytes()
            shutil.copyfile(dll, mods / what)
            load = ctypes.WinDLL(str(mods / what))
            there = everything(mods)
            check(f"{what} loaded: the game is " + ("running" if what == "SolaceVI.asi" else "not known to run by that"), A.running() == (what == "SolaceVI.asi"))
            check(f"the game has {what} open: update and uninstall wait", "running" in why(lambda: A.put(o2, z2)) and "running" in why(lambda: A.take_out(next(a for a in A.installed([o2]) if a.id == "skirts"))) and everything(mods) == there)
            if what == "SolaceVI.asi":
                A.put(og, zg)
                check("a new one can go in meanwhile", (mods / "Gen.asi").is_file())
            free = ctypes.WinDLL("kernel32").FreeLibrary
            free.argtypes = [ctypes.c_void_p]
            free(load._handle)
            (mods / what).write_bytes(kept)

    print("A list to try")
    t = mods / "SolaceVI" / addons.TRY
    t.mkdir()
    (t / "list.json").write_text(json.dumps({"addons": [e2]}), "utf-8")
    (t / "skirts-1.1.0.zip").write_bytes(z2)
    offer = addons.get_list("x/y", mods)[0]
    check("comes before the one online, with its zips", offer.version == "1.1.0" and addons.download(offer, mods) == z2)
    (t / "skirts-1.1.0.zip").write_bytes(z1)
    check("and is checked the same way", "isn't the file" in why(lambda: A.put(offer, addons.download(offer, mods))))

    print("all good" if not fails else f"{fails} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
