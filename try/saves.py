import json, os, sys, time
from pathlib import Path
sys.path.insert(0, "app")
from omcore import *
g = Path("C:/Games/Grand Theft Auto VI"); (g / "mods").mkdir(parents=True)
for f in ("ViceHook.dll", "SolaceVI.asi"): (g / "mods" / f).write_bytes(b"MZ")
c = Path(os.environ["APPDATA"]) / "SolaceVI"; c.mkdir(parents=True, exist_ok=True)
(c / "config.json").write_text(json.dumps({"game_folder": str(g), "tutorial_seen": True, "update_check": False}))
lib = Library(g / "mods" / "SolaceVI" / "library"); P = "12510F45,EB888E63,8806044F,5A0D1E77,live:5FBE6413,=8806044F:2:1"; now = int(time.time())
def add(ago, **k):
    i = Item(**k); i.created = now - ago * 86400; i.saved_by = "game"; return lib.add(i)
for n, name in enumerate(["Vice City Nights", "Beach Day", "Night Out", "Club Look", "Gym Fit", "Sunday Drive", "Rooftop Party", "Heist Black", "Pool Party"]):
    add(n, kind=OUTFITS, name=name, who="jason" if n % 3 == 2 else "lucia", outfit=P + f",{n:08X}")
for name, who in (("Neon Look", "lucia"), ("Lucia by the Pool", "lucia"), ("Heist Jason", "jason"), ("Valentina", "lucia")):
    add(3, kind=BOTH, name=name, who=who, outfit=P, shape={"body": {"hip_width": 20, "belly": -35}, "size": 100 + len(name)})
