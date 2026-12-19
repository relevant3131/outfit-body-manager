"""
A smoke test of the desktop app's windows (needs a display: on Linux CI, xvfb-run). It opens the real main window on
a test library with an outfit, a body type and an outfit + body set, shows each, opens the Community window against
the local test server (server/test/serve.mjs), adds a published post to the library, and opens the publish dialog.
Run: xvfb-run python app/test_window.py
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


def main():
    tmp = tempfile.mkdtemp()
    os.environ["APPDATA"] = os.path.join(tmp, "roaming")
    os.environ["LOCALAPPDATA"] = os.path.join(tmp, "local")
    game = Path(tmp) / "game"
    (game / "mods").mkdir(parents=True)
    (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
    (game / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ")

    srv = subprocess.Popen(["node", "--no-warnings", str(ROOT / "server" / "test" / "serve.mjs")], stdout=subprocess.PIPE, text=True)
    try:
        base = "http://127.0.0.1:" + srv.stdout.readline().split()[1]
        cfg = Path(os.environ["APPDATA"]) / "OutfitBodyManager"
        cfg.mkdir(parents=True)
        (cfg / "config.json").write_text(json.dumps({"game_folder": str(game), "tutorial_seen": True, "community_url": base}))

        from community import Community
        from omcore import BODIES, BOTH, OUTFITS, Item, Library, encode
        from test_community import browser_for

        lib = Library(game / "mods" / "OutfitBodyManager" / "library")
        lib.add(Item(kind=OUTFITS, name="Beach Day", who="lucia", outfit="12510F45,live:5FBE6413"))
        lib.add(Item(kind=BODIES, name="Athletic", who="lucia", shape={"body": {"hip_width": -40}, "size": 105}))
        lib.add(Item(kind=BOTH, name="Beach Look", who="lucia", outfit="12510F45", shape={"body": {"belly": 20}, "size": 100}))
        sam = Community(base)
        sam.sign_in(open_url=browser_for(base, "20002"), timeout=10)
        sam.publish(encode(Item(kind=BOTH, name="Night Out", who="jason", outfit="8806044F", shape={"size": 110})), "for the club")

        import outfit_manager
        app = outfit_manager.App()
        pump(app, 0.5)
        for k, name in ((OUTFITS, "Beach Day"), (BODIES, "Athletic"), (BOTH, "Beach Look")):
            app.set_kind(k)
            first = app.tree.get_children()[0]
            app.tree.selection_set(first)
            pump(app, 0.2)
            assert app.cur and app.cur.name == name, (k, app.cur)
            app.draw_bars()
        print("  ok    the main window shows an outfit, a body type and an outfit + body set")

        app.open_community()
        win = app.community_win
        assert pump(app, 10, until=lambda: bool(win.posts)), "the community list didn't load"
        assert [p["name"] for p in win.posts.values()] == ["Night Out"]
        win.tree.selection_set(next(iter(win.posts)))
        pump(app, 0.2)
        win.add_to_library()
        assert pump(app, 10, until=lambda: any(i.name == "Night Out" for i in app.lib.items(BOTH))), "not added to the library"
        print("  ok    the Community window lists a post and adds it to the library")

        win.set_kind(OUTFITS)
        assert pump(app, 10, until=lambda: not win.busy and not win.posts), "the filter didn't apply"
        print("  ok    the Community window's filters work")

        app.set_kind(OUTFITS)
        app.tree.selection_set(app.tree.get_children()[0])
        pump(app, 0.2)
        app.publish()
        pump(app, 0.3)
        dialogs = [w for w in app.winfo_children() if isinstance(w, outfit_manager.PublishDialog)]
        assert dialogs, "no publish dialog"
        dialogs[0].destroy()
        print("  ok    Publish opens its dialog")
        win.destroy()
        app.destroy()
        print("window: all tests passed")
    finally:
        srv.terminate()
        srv.wait(5)


if __name__ == "__main__":
    main()
