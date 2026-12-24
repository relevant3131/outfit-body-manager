"""
render.py - a picture of the menu from the frames menu_test.cpp keeps (OBM_TEST_FRAMES): each drawing call ViceHook
would get, drawn at 1920x1080 over a plain gradient standing in for the game. A preview only: the fonts are
stand-ins (DejaVu Sans, not Segoe UI or Bahnschrift), so text widths differ a little from the game's.

    python3 tests/menu/render.py <frames folder> [out folder]
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 1920, 1080
FONTS = {0: "DejaVuSans.ttf", 3: "DejaVuSansCondensed-Bold.ttf", 4: "DejaVuSans-ExtraLight.ttf"}


def font(kind, px):
    for name in (FONTS.get(kind, FONTS[0]), FONTS[0]):
        for d in ("/usr/share/fonts/truetype/dejavu/", ""):
            try:
                return ImageFont.truetype(d + name, max(6, int(round(px))))
            except OSError:
                continue
    return ImageFont.load_default()


def rgba(c):
    return ((c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255)


def background():
    img = Image.new("RGBA", (W, H))
    px = img.load()
    for y in range(H):
        for x in range(0, W, 4):
            t, u = x / W, y / H
            c = (int(40 + 60 * t), int(90 + 70 * (1 - u)), int(120 + 80 * u), 255)
            for i in range(4):
                px[x + i, y] = c
    return img


def render(lines, out):
    base = background()
    for line in lines:
        d = json.loads(line)
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        g = ImageDraw.Draw(layer)
        k = d["k"]
        if k == "rect":
            x, y = d["x"] * W, d["y"] * H  # at least a pixel: a slider near its end draws thinner ones
            g.rectangle([x, y, max(x, x + d["w"] * W - 1), max(y, y + d["h"] * H - 1)], fill=rgba(d["c"]))
        elif k == "poly":
            p = d["p"]
            g.polygon([(p[i] * W, p[i + 1] * H) for i in range(0, len(p), 2)], fill=rgba(d["c"]))
        elif k == "line":
            p = d["p"]
            g.line([(p[0] * W, p[1] * H), (p[2] * W, p[3] * H)], fill=rgba(d["c"]), width=max(1, int(d["w"] * H)))
        elif k == "text":
            f = font(d["f"], d["s"] * H)
            x, y = d["x"] * W, d["y"] * H
            tw = g.textlength(d["t"], font=f)
            if d["a"] == 1:
                x -= tw / 2
            elif d["a"] == 2:
                x -= tw
            g.text((x, y), d["t"], font=f, fill=rgba(d["c"]))
        base = Image.alpha_composite(base, layer)
    base.convert("RGB").save(out)


def main():
    src = Path(sys.argv[1])
    dst = Path(sys.argv[2]) if len(sys.argv) > 2 else src
    dst.mkdir(parents=True, exist_ok=True)
    for f in sorted(src.glob("*.jsonl")):
        render(f.read_text().splitlines(), dst / (f.stem + ".png"))
        print(dst / (f.stem + ".png"))


if __name__ == "__main__":
    main()
