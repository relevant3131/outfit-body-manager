"""Share codes of saves the menu test made (1.3.9): a hairstyle, colour, beard, makeup and a tattoo only the game's own people
wear. Each file is made into a code and read back by the app's own code; every piece has to come out as it went in.
    python3 tests/menu/codes.py <folder of saved .json files, named <kind>-<item>.json>"""
import json
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "app"))
from omcore import BOTH, OUTFITS, Item, decode, encode  # noqa: E402

files = sorted(pathlib.Path(sys.argv[1]).glob("*.json"))
bad = 0
for f in files:
    d, item = json.loads(f.read_text(encoding="utf-8")), f.stem.rsplit("-", 1)[1]
    kind = OUTFITS if d["type"] == "outfit" else BOTH
    back = decode(encode(Item(kind=kind, name=d["name"], who=d["who"], outfit=d["outfit"], shape=d.get("shape", {}), created=d["created"])))
    want = [t for t in d["outfit"].split(",") if t]
    style = d.get("shape", {}).get("style", [])
    ok = back.outfit.split(",") == want and back.shape.get("style", []) == style and back.shape.get("picked") == d.get("shape", {}).get("picked") and item in back.outfit + json.dumps(back.shape)
    print("  ok   " if ok else "  FAIL ", f.stem, "in a share code and back:", len(want), "pieces,", len(style), "of the person")
    bad += not ok
print(f"{len(files) - bad} codes passed, {bad} failed")
sys.exit(bad or len(files) < 23)
