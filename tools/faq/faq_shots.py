"""
Outfit & Body Manager - pictures for the Discord FAQ: the real desktop app on an example library, captured under a
virtual display (like tools/promo/app_shot.py), with numbered steps drawn on by faq_marks.py.
Run: xvfb-run -a -s "-screen 0 1600x1000x24" python3 tools/faq/faq_shots.py OUT_DIR
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "app"))


def pump(app, seconds):
    end = time.time() + seconds
    while time.time() < end:
        app.update()
        time.sleep(0.02)


def grab(out, name, geo="1200x860+0+0"):
    subprocess.run(["import", "-window", "root", "-crop", geo, "+repage", str(out / f"{name}.png")], check=True)


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    tmp = tempfile.mkdtemp()
    os.environ["APPDATA"] = os.path.join(tmp, "roaming")
    os.environ["LOCALAPPDATA"] = os.path.join(tmp, "local")
    game = Path(tmp) / "Grand Theft Auto VI"
    (game / "mods").mkdir(parents=True)
    (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
    cfg = Path(os.environ["APPDATA"]) / "OutfitBodyManager"
    cfg.mkdir(parents=True)
    (cfg / "config.json").write_text(json.dumps({"game_folder": str(game), "tutorial_seen": True}))

    from omcore import BODIES, BOTH, OUTFITS, Item, Library, encode
    import outfit_manager
    bundled = getattr(outfit_manager, "bundled_menu", None)
    asi = game / "mods" / "OutfitBodyManager.asi"
    asi.write_bytes(b"MZ")
    lib = Library(game / "mods" / "OutfitBodyManager" / "library")
    pieces = "12510F45,EB888E63,8806044F,5A0D1E77,live:5FBE6413,=8806044F:2:1"
    for name, who in (("Night Out", "lucia"), ("Beach Day", "lucia"), ("Club Look", "lucia"), ("Heist Black", "jason")):
        lib.add(Item(kind=OUTFITS, name=name, who=who, outfit=pieces))
    lib.add(Item(kind=BODIES, name="Athletic", who="lucia", shape={"body": {"hip_width": 30}, "size": 102}))
    friend = Item(kind=OUTFITS, name="Gym Fit", who="lucia", outfit="3C1D2B44,9A7E1F02,6D0B5C31,live:4E2A9C17,=6D0B5C31:2:1")
    code = encode(friend)

    app = outfit_manager.App(check_updates=False)
    app.geometry("1200x860+0+0")
    app.folder_field.set(r"C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto VI")
    try:  # a clean "Ready in game" pill (the example folder holds a stand-in for the menu file)
        app.menu_current = lambda *a, **k: True
    except Exception:
        pass
    pump(app, 1.0)
    app.set_kind(OUTFITS)
    pump(app, 0.4)
    it = next(i for i in app.items.values() if i.name == "Night Out")
    app.tree.selection_set(it.file)
    pump(app, 0.8)
    grab(out, "app-selected")
    d = outfit_manager.ShareDialog(app, it)
    d.geometry("+280+170")
    pump(app, 1.0)
    d.copy()
    pump(app, 0.6)
    grab(out, "app-share")
    d.destroy()
    pump(app, 4.5)  # the "copied" note fades
    app.code_field.set(code)
    pump(app, 0.6)
    grab(out, "app-import")
    app.import_code()
    pump(app, 1.2)
    grab(out, "app-imported")
    app.destroy()


if __name__ == "__main__":
    main()
