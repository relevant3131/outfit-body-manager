"""
Outfit & Body Manager - promo pictures of the desktop app (tools/promo/make_promo.sh): the real app window on an example
library, captured with ImageMagick's import under a virtual display.
Run: xvfb-run -a -s "-screen 0 1600x1000x24" python3 tools/promo/app_shot.py OUT_DIR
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


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    tmp = tempfile.mkdtemp()
    os.environ["APPDATA"] = os.path.join(tmp, "roaming")
    os.environ["LOCALAPPDATA"] = os.path.join(tmp, "local")
    game = Path(tmp) / "Grand Theft Auto VI"
    (game / "mods").mkdir(parents=True)
    (game / "mods" / "ViceHook.dll").write_bytes(b"MZ")
    (game / "mods" / "OutfitBodyManager.asi").write_bytes(b"MZ")
    cfg = Path(os.environ["APPDATA"]) / "OutfitBodyManager"
    cfg.mkdir(parents=True)
    (cfg / "config.json").write_text(json.dumps({"game_folder": str(game), "tutorial_seen": True}))

    from omcore import BODIES, BOTH, OUTFITS, Item, Library
    lib = Library(game / "mods" / "OutfitBodyManager" / "library")
    pieces = "12510F45,EB888E63,8806044F,5A0D1E77,live:5FBE6413,=8806044F:2:1"
    for name, who in (("Vice City Nights", "lucia"), ("Beach Day", "lucia"), ("Club Look", "lucia"), ("Gym Fit", "lucia"),
                      ("Heist Black", "jason"), ("Sunday Drive", "jason")):
        lib.add(Item(kind=OUTFITS, name=name, who=who, outfit=pieces))
    for name in ("Athletic", "Curvy", "Vicki Body 1"):
        lib.add(Item(kind=BODIES, name=name, who="lucia", shape={"body": {"hip_width": 30, "belly_fat": -15}, "size": 102,
                                                                   "face_of": "cs_vicki" if "Vicki" in name else ""}))
    lib.add(Item(kind=BOTH, name="Neon Look", who="lucia", outfit=pieces, shape={"body": {"hip_width": 20}, "size": 100,
                                                                                    "face_of": "cs_valentina", "body_of": "cs_valentina"}))
    from omcore import POSES, SCENES, THEMES
    lib.add(Item(kind=SCENES, name="Drinks at the Bar", data={"v": 1, "people": [{"model": "1", "name": "Valentina", "x": 1.2, "y": 0.6, "z": 0, "h": 3.1},
                 {"model": "2", "name": "Bartender", "x": -0.8, "y": 1.5, "z": 0, "h": 1.6}]}))
    lib.add(Item(kind=POSES, name="Leaning on the Bar", data={"v": 1, "pose": "Left Forearm:40.0,0.0,0.0;Hips:0.0,10.0,0.0"}))
    for n, acc in (("Vice Pink", "#FF3EA5"), ("Miami Mint", "#2FD08C")):
        lib.add(Item(kind=THEMES, name=n, data={"v": 1, "accent": acc, "panel": "#1E0F26", "text": "#FFE0EE", "opacity": 92, "round": 120}))
    pinned = next(i for i in lib.items(OUTFITS) if i.name == "Vice City Nights")
    lib.set_pinned(pinned, True)

    import outfit_manager
    app = outfit_manager.App(check_updates=False)
    app.geometry("1200x860+0+0")
    # Show a Windows-style path in the picture, not this machine's temp folder.
    app.folder_field.set(r"C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto VI")
    pump(app, 1.0)
    for k, name, shot in ((OUTFITS, "Vice City Nights", "app-outfits"), (BOTH, "Neon Look", "app-both")):
        app.set_kind(k)
        pump(app, 0.4)
        it = next(i for i in app.items.values() if i.name == name)
        app.tree.selection_set(it.file)
        pump(app, 0.8)
        subprocess.run(["import", "-window", "root", "-crop", "1200x860+0+0", "+repage", str(out / f"{shot}.png")], check=True)
    app.destroy()


if __name__ == "__main__":
    main()
