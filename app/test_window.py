"""
A smoke test of the desktop app's windows (needs a display: on Linux CI, xvfb-run). It opens the real main window on a
test library with an outfit, a body type and an outfit + body set, shows each, imports a code, shows the update banner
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
    assets = [{"name": f"OutfitBodyManager-{version}-portable.zip", "browser_download_url": "https://example.invalid/x.zip"}] if zip_asset else []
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

    # the update banner: not for the same version, yes for a newer one
    app.check_update(fetch=lambda: release(outfit_manager.VERSION))
    pump(app, 1.0)
    assert app.banner_card is None
    app.check_update(fetch=lambda: release("9.9.9", zip_asset=False))  # a release without the app's files is no update
    pump(app, 1.0)
    assert app.banner_card is None
    app.check_update(fetch=lambda: (_ for _ in ()).throw(OSError("offline")))
    pump(app, 1.0)
    assert app.banner_card is None
    app.check_update(fetch=lambda: release("9.9.9"))
    assert pump(app, 3.0, until=lambda: app.banner_card is not None), "no update banner"
    pump(app, 0.5)
    assert app.update_info["version"] == "9.9.9"
    shot(app, shots, "banner")
    app.hide_banner()
    assert app.banner_card is None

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

    # 1.2.0: the Character Editor: a slider goes to the game, the game's answer shows, Load from game fills the sliders
    app.show_view("editor")
    pump(app, 0.6)
    live = game / "mods" / "OutfitBodyManager" / "live"
    s = app.editor.sliders[("body", "butt_size")]
    s.set(40, notify=True, final=True)
    assert pump(app, 2.0, until=lambda: (live / "edit.json").is_file()), "nothing sent to the game"
    sent = json.loads((live / "edit.json").read_text())
    assert sent["op"] == "set" and sent["who"] == "lucia" and sent["shape"]["body"] == {"butt_size": 40}, sent
    (live / "result.json").write_text(json.dumps({"seq": sent["seq"], "ok": True, "who": "lucia"}))
    assert pump(app, 2.0, until=lambda: "Live" in app.editor.status.cget("text")), app.editor.status.cget("text")
    shot(app, shots, "editor")
    app.editor.load_from_game()
    pump(app, 0.3)
    ask = json.loads((live / "edit.json").read_text())
    assert ask["op"] == "get", ask
    (live / "result.json").write_text(json.dumps({"seq": ask["seq"], "ok": True, "who": "jason",
                                                  "shape": {"body": {"biceps": 60}, "face": {"jaw_w": 20}, "size": 110}}))
    assert pump(app, 2.0, until=lambda: app.editor.who == "jason"), "Load from game didn't fill the editor"
    assert app.editor.sliders[("body", "biceps")].value == 60 and app.editor.shape["size"] == 110
    app.editor.set_tab("face")
    pump(app, 0.4)
    assert app.editor.sliders[("face", "jaw_w")].value == 20
    shot(app, shots, "editor-face")
    app.show_view("library")
    pump(app, 0.3)
    # Edit body: a body type from the library into the editor
    app.set_kind(BODIES)
    pump(app, 0.3)
    ath = next(i for i in app.items.values() if i.name == "Athletic")
    app.tree.selection_set(ath.file)
    pump(app, 0.3)
    assert app.edit_btn.winfo_ismapped(), "no Edit body for a body type"
    app.edit_body()
    pump(app, 0.4)
    assert app.view == "editor" and app.editor.sliders[("body", "hip_width")].value == -40, "Edit body didn't open it"
    app.show_view("library")
    app.set_kind(OUTFITS)
    pump(app, 0.4)
    app.tree.selection_set(next(iter(app.items)))
    pump(app, 0.3)
    assert not app.edit_btn.winfo_ismapped(), "Edit body on an outfit"

    q = outfit_manager.QuickStart(app)
    pump(app, 0.5)
    shot(app, shots, "quickstart")
    q.destroy()
    app.destroy()
    print("window test passed")


if __name__ == "__main__":
    main()
