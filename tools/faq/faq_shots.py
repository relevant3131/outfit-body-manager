"""
Outfit & Body Manager - pictures for the Discord FAQ: the real desktop app on an example library, captured under a
virtual display (like tools/promo/app_shot.py), and where its buttons are (marks.json), for the numbered steps faq_marks.py
draws on.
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
    marks = {}

    def shot(name, *keys):
        pump(app, 0.8)
        grab(out, name)
        for c in app.st.controls:
            if c.key in keys:
                x, y, w, h = c.box
                if c.area:
                    y += app.st.area.top - app.st.area.off / app.s
                marks[f"{name} {c.key if isinstance(c.key, str) else c.key[0]}"] = [round(v * app.s) for v in (x, y, x + w, y + h)]

    file = next(i.file for i in app.saves[OUTFITS] if i.name == "Night Out")
    app.home_to(("looks", OUTFITS))
    shot("app-selected", ("row", file), ("share", file))
    app.home_to(("looks", OUTFITS), ("look", (OUTFITS, file)))
    shot("app-share", "copy")
    app.home_to(("code", None))
    app.code.set(code)
    app.read_code(code)
    shot("app-import", "paste", "add")
    new = app.import_code(code)
    app.home_to(("looks", OUTFITS))
    shot("app-imported", ("row", new.file))
    (out / "marks.json").write_text(json.dumps(marks), "utf-8")
    app.destroy()


if __name__ == "__main__":
    main()
