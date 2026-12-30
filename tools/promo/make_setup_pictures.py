"""The setup wizard's own pictures, in the app's look: the glow behind every page, the lettering on the last one, and the icon at the top.
A few sizes of each for Windows' scalings: Setup takes the nearest.

Usage: python3 tools/promo/make_setup_pictures.py installer/look
"""
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "app"))
from glass import Glass  # noqa: E402  the app's own background and lettering

BACK = ((596, 432), (994, 720))
TALL = ((202, 386), (269, 515), (336, 643), (430, 824), (551, 1055))
SMALL = (58, 77, 97, 116, 124, 143, 159)


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    glass = Glass()
    icon = Image.open(ROOT / "assets/icon.png").convert("RGBA")
    for w, h in BACK:
        glass.background(w, h).save(out / f"back-{w}.png", optimize=True)
    for w, h in TALL:
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        logo = glass.logo.resize((round(w * 0.94), round(glass.logo.height * w * 0.94 / glass.logo.width)), Image.LANCZOS)
        im.alpha_composite(logo, ((w - logo.width) // 2, round(h * 0.42 - logo.height / 2)))
        im.save(out / f"tall-{w}.png", optimize=True)
    for n in SMALL:
        icon.resize((n, n), Image.LANCZOS).save(out / f"small-{n}.png", optimize=True)


if __name__ == "__main__":
    main()
