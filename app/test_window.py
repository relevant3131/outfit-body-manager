"""
A smoke test of the desktop app's windows (needs a display: on Linux CI, xvfb-run). It opens the real main window on a
test library with an outfit, a body type and a character (outfit + body) set, shows each, imports a code, shows the update banner
for a newer release (and not for the same one), and opens the share and quick start windows.
Run: xvfb-run python app/test_window.py            (add --shots DIR to save screenshots with ImageMagick's import)
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "app"))


def pump(app, seconds=0.5, until=None):
    end = time.time() + seconds
    while time.time() < end:
        app.update()
        if until and until():
            return True
        time.sleep(0.02)
    return bool(until and until())


def shot(app, folder, name):
    if not folder:
        return
    pump(app, 0.6)
    subprocess.run(["import", "-window", "root", str(Path(folder) / f"{name}.png")], check=False)


def release(version, zip_asset=True):
    assets = [{"name": f"OutfitBodyManager-{version}-portable.zip", "browser_download_url": "https://example.invalid/x.zip"},
              {"name": f"OutfitBodyManager-{version}-SHA256SUMS.txt"}] if zip_asset else []
    return {"tag_name": "v" + version, "html_url": "https://github.com/x/y/releases/tag/v" + version, "draft": False,
            "prerelease": False, "body": "Fixes", "assets": assets}


def main():
    shots = sys.argv[sys.argv.index("--shots") + 1] if "--shots" in sys.argv else None
    if shots:
        Path(shots).mkdir(parents=True, exist_ok=True)
    tmp = tempfile.mkdtemp()
    os.environ["APPDATA"] = os.path.join(tmp, "roaming")
    os.environ["LOCALAPPDATA"] = os.path.join(tmp, "local")
    game = Path(tmp) / "game"
    (game / "mods").mkdir(parents=True)
    (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
    (game / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ")
    cfg = Path(os.environ["APPDATA"]) / "OutfitBodyManager"
    cfg.mkdir(parents=True)
    (cfg / "config.json").write_text(json.dumps({"game_folder": str(game), "tutorial_seen": True}))

    from omcore import BODIES, BOTH, OUTFITS, Item, Library, encode
    lib = Library(game / "mods" / "OutfitBodyManager" / "library")
    lib.add(Item(kind=OUTFITS, name="Beach Day", who="lucia", outfit="12510F45,live:5FBE6413,=8806044F:2:1,wear:ABCD1234:3"))
    lib.add(Item(kind=OUTFITS, name="Night Out", who="jason", outfit="8806044F,12510F45"))
    lib.add(Item(kind=BODIES, name="Athletic", who="lucia",
                 shape={"body": {"hip_width": -40, "shoulders": 25, "belly": -15}, "face": {"jaw": 10}, "size": 105}))
    lib.add(Item(kind=BOTH, name="Beach Look", who="lucia", outfit="12510F45,live:5FBE6413",
                 shape={"body": {"belly": 20, "hip_width": 30}, "size": 100}))

    import outfit_manager
    app = outfit_manager.App(check_updates=False)
    app.geometry("1400x900+0+0")
    pump(app, 0.8)
    assert app.pill.cget("text").endswith("Ready in game"), app.pill.cget("text")
    assert app.seg.counts == {OUTFITS: 2, BODIES: 1, BOTH: 1}, app.seg.counts
    for k, name in ((OUTFITS, "Beach Day"), (BODIES, "Athletic"), (BOTH, "Beach Look")):
        app.set_kind(k)
        pump(app, 0.4)
        it = next(i for i in app.items.values() if i.name == name)
        app.tree.selection_set(it.file)
        pump(app, 0.3)
        assert app.cur and app.cur.name == name, (k, app.cur)
        assert app.pv_name.cget("text") == name
        shot(app, shots, f"main-{k}")

    # pin and duplicate
    app.set_kind(OUTFITS)
    pump(app, 0.3)
    night = next(i for i in app.items.values() if i.name == "Night Out")
    app.tree.selection_set(night.file)
    pump(app, 0.3)
    app.toggle_pin()
    pump(app, 0.3)
    assert [i.name for i in Library(lib.root).items(OUTFITS)][0] == "Night Out" and app.pin_btn.text == "Unpin"
    app.duplicate()
    pump(app, 0.3)
    assert app.cur.name == "Night Out (2)" and len(Library(lib.root).items(OUTFITS)) == 3
    shot(app, shots, "pinned")
    lib.delete(app.cur)
    app.tree.selection_set(night.file)
    pump(app, 0.3)
    app.toggle_pin()
    pump(app, 1.2)

    # search narrows the list
    app.set_kind(OUTFITS)
    app.search.entry.event_generate("<FocusIn>")
    app.search.set("night")
    app.refresh()
    assert [i.name for i in app.items.values()] == ["Night Out"], [i.name for i in app.items.values()]
    app.search.set("")
    app.refresh()

    # import a code: it lands in the library and is selected
    code = encode(Item(kind=BODIES, name="Tall", who="", shape={"size": 115}))
    item = app.import_code(code)
    pump(app, 0.3)
    assert item and app.kind == BODIES and app.cur and app.cur.name == "Tall", app.cur
    assert len(Library(lib.root).items(BODIES)) == 2
    app.import_code(code)  # the same again: nothing added twice
    pump(app, 0.3)
    assert len(Library(lib.root).items(BODIES)) == 2
    assert "already have" in app.toast.text, app.toast.text

    # 1.3.3: a pose, a scene and a theme code: each in its own tab, shown with its summary
    import omcore
    golden = {"POSE1-": omcore.POSES, "SCENE1-": omcore.SCENES, "THEME1-": omcore.THEMES}
    for code in ("POSE1-AXjaq1ZKSSxJVLKqVirIL05VslLySU0rUQjJyEzPsNK1MNAz0IFia7CEd15qqpWFKUJYSUepTMnKsFZHKS8xF6Q_OLOkJDMvXSGxRKEkI1XBKbFIqRYAvdwc8UeDXps",
                 "SCENE1-AXjaPY7NasMwEIRfReypAUVIll2nusVxS--BXkopSyywqSwZWemf8bt3ZUIPyy4z3zC7QIcJwSww2TA5C-Z1AfTDCAbUsWj0qWyBb8q7x5F8OA-J3TUY2TmF4Hbk9mC0UCWHMXTWESJVocvqvj48HJtT-_hEzC38gs76NHgkaQpzlp4tdkZJIfltyJotJtuBSfFqOXyDUaLg8ANGiorDb95yfSNuCik_32eiqjd0r6SuMkb4vqj1FqWI0uKwcviki8MXFfQ2Uv3FWYyw_n_YxsF_zAwTI4A12fsDGaBRVNFlDwo",
                 "THEME1-AXjaLcuxCoMwFEbhV5HfNUO0WCRbh5vZyf0S7xBqr1JSUYLv3giu5-NkTJwYLoNDEE1wqL1_0KuDwbJyiOmA6zuDlVXmixuyvn0W_i4_neCa1hok2e-XLFHBrcBpoPyR0scYpBqivnH-AUzwIDpDfXFV"):
        kind = golden[code[:code.index("-") + 1]]
        it = app.import_code(code)
        pump(app, 0.4)
        assert it and app.kind == kind and app.cur and app.cur.kind == kind, (kind, app.cur)
        assert len(Library(lib.root).items(kind)) == 1
        shot(app, shots, f"main-{kind}")
    app.set_kind(BOTH)
    pump(app, 0.3)

    # the update banner: not for the same version, yes for a newer one
    from omcore import NEWER, STABLE, read_channel
    data = game / "mods" / "OutfitBodyManager"
    outfit_manager.VERSION = "1.3.2"

    def asked(*fetched, version=None):
        """The banner after asking GitHub, as text ("" none), with the app as `version`."""
        app.hide_banner()
        outfit_manager.VERSION = version or outfit_manager.VERSION
        app.check_update(fetch=lambda: fetched)
        pump(app, 1.2, until=lambda: app.banner_card is not None)
        pump(app, 0.4)
        if app.banner_card is None:
            return ""
        return " ".join(w.cget("text") for w in app.banner_card.inner.winfo_children() if w.winfo_class() == "Label")
    both = (release("1.3.2"), [release("1.3.8.1"), release("1.3.8"), release("1.3.2")])
    assert asked(*both) == "" and app.choices[NEWER]["version"] == "1.3.8.1"
    assert asked(release("9.9.9", zip_asset=False), []) == ""  # a release without the app's files is no update
    app.check_update(fetch=lambda: (_ for _ in ()).throw(OSError("offline")))
    pump(app, 1.0)
    assert app.banner_card is None
    assert "9.9.9 is out" in asked(release("9.9.9"), []) and app.update_info["version"] == "9.9.9"
    shot(app, shots, "banner")

    # a version above the stable one: offered the way back, and Stay is remembered (the game's menu reads the same file)
    assert "1.3.2 is the stable" in asked(*both, version="1.3.8.1") and read_channel(data)["stable"] == "1.3.2"
    shot(app, shots, "banner-back")
    app.stay_here()
    assert asked(*both) == "" and read_channel(data)["channel"] == NEWER and outfit_manager.load_config()["channel"] == NEWER
    assert "1.3.8.1 is out" in asked(*both, version="1.3.8")  # chose the newer one: told about newer ones only
    app.hide_banner()
    ran = []
    outfit_manager.run_script = lambda path, *a: ran.append((path.name, *a))
    (Path(tmp) / "tool").mkdir()
    (Path(tmp) / "tool" / "update.bat").write_text("")
    outfit_manager.scripts_dir = lambda: Path(tmp) / "tool"
    outfit_manager.VERSION = "1.3.8.1"
    d = outfit_manager.Versions(app)
    pump(app, 0.5)
    shot(app, shots, "versions")
    assert list(d.buttons) == [STABLE]  # the one you have has no button
    before = {p.name: p.read_bytes() for p in lib.folder(OUTFITS).glob("*.json")}
    d.go(app.choices[STABLE])
    pump(app, 0.3)
    assert ran == [("update.bat", "/version", "1.3.2")] and read_channel(data)["channel"] == STABLE
    copies = list((cfg / "backups").iterdir())
    assert len(copies) == 1 and {p.name: p.read_bytes() for p in (copies[0] / "library" / "outfits").glob("*.json")} == before
    outfit_manager.VERSION = "1.3.2"
    d = outfit_manager.Versions(app)
    pump(app, 0.3)
    assert list(d.buttons) == [NEWER]
    d.go(app.choices[NEWER])
    assert ran[-1] == ("update.bat", "/version", "1.3.8.1") and read_channel(data)["channel"] == NEWER
    app.choices = {STABLE: None, NEWER: None}
    d = outfit_manager.Versions(app)  # offline: it says so
    pump(app, 0.3)
    assert not d.buttons
    d.destroy()

    # share window
    app.set_kind(OUTFITS)
    pump(app, 0.3)
    app.tree.selection_set(next(iter(app.items)))
    pump(app, 0.3)
    d = app.share()
    pump(app, 0.4)
    assert d.code.startswith("OUTFIT1-"), d.code[:12]
    shot(app, shots, "share")
    d.destroy()

    # the empty state
    app.set_kind(BOTH)
    for it in list(Library(lib.root).items(BOTH)):
        lib.delete(it)
    pump(app, 1.5)
    assert app.empty_lib.winfo_ismapped(), "no empty state"
    shot(app, shots, "empty")

    # 1.3.3: the theme maker: a ready-made start, every style, the live preview, saved; then changed again
    seen = {}

    def drive_maker():
        dlg = [w for w in app.winfo_children() if isinstance(w, outfit_manager.Dialog) and hasattr(w, "theme")][-1]
        t = dlg.theme
        t["ready"].set("Sunset Strip")
        t["use_ready"]()
        pump(app, 0.3)
        assert t["vals"]["accent"] == "#FF7A59"
        drawn = len(t["preview"].find_all())
        for key, n in (("select_style", 3), ("header_style", 2), ("icons", 1), ("font", 2), ("text_size", 115)):
            t["vals"][key] = n
            t["sync"]()
            pump(app, 0.05)
        t["vals"]["subtext"] = "#C9B8A0"
        t["sync"]()
        pump(app, 0.3)
        shot(app, shots, "theme_maker")
        seen["drawn"] = drawn
        t["ok"]()
    app.set_kind(omcore.THEMES)
    pump(app, 0.3)
    app.after(500, drive_maker)
    app.make_theme()
    pump(app, 0.5)
    made = [i for i in Library(lib.root).items(omcore.THEMES) if i.data.get("select_style") == 3]
    assert made and made[0].data["text_size"] == 115 and made[0].data["subtext"] == "#C9B8A0", "the theme maker didn't save"
    assert seen["drawn"] > 40, "the preview drew nothing"
    assert omcore.decode(omcore.encode(made[0])).data == made[0].data

    q = outfit_manager.QuickStart(app)
    pump(app, 0.5)
    shot(app, shots, "quickstart")
    q.destroy()
    app.destroy()
    print("window test passed")


if __name__ == "__main__":
    main()
