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
ASSETS = Path(__file__).resolve().parents[2] / "menu" / "assets"
OWN = {100: ASSETS / "FamiljenGrotesk-Medium.ttf", 101: ASSETS / "FamiljenGrotesk-Bold.ttf"}  # the new menu's own lettering
FONTS = {0: "DejaVuSans.ttf", 3: "DejaVuSansCondensed-Bold.ttf", 4: "DejaVuSans-ExtraLight.ttf"}


def font(kind, px):
    if kind in OWN:
        return ImageFont.truetype(str(OWN[kind]), max(6, int(round(px))))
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
    """Each call drawn on its own small piece of the picture and laid over it (a whole layer a call takes a minute)."""
    base = background()
    for line in lines:
        d = json.loads(line)
        k = d["k"]
        f = None
        if k in ("rect", "img"):
            x, y = d["x"] * W, d["y"] * H  # at least a pixel: a slider near its end draws thinner ones
            box = [x, y, max(x, x + d["w"] * W - 1), max(y, y + d["h"] * H - 1)]
        elif k in ("poly", "line"):
            xs, ys = [v * W for v in d["p"][::2]], [v * H for v in d["p"][1::2]]
            box = [min(xs), min(ys), max(xs), max(ys)]
        else:
            f = font(d["f"], d["s"] * H)
            x, y = d["x"] * W, d["y"] * H
            tw = f.getlength(d["t"])
            x -= tw / 2 if d["a"] == 1 else tw if d["a"] == 2 else 0
            box = [x, y, x + tw, y + d["s"] * H * 1.3]
        x0, y0 = max(0, int(box[0]) - 6), max(0, int(box[1]) - 6)
        x1, y1 = min(W, int(box[2]) + 8), min(H, int(box[3]) + 8)
        if x1 <= x0 or y1 <= y0:
            continue
        up = 4 if k in ("line", "poly") else 1  # smooth edges, as the game's
        layer = Image.new("RGBA", ((x1 - x0) * up, (y1 - y0) * up), (0, 0, 0, 0))
        g = ImageDraw.Draw(layer)
        if k == "rect":
            g.rectangle([round(box[0]) - x0, round(box[1]) - y0, round(box[2]) - x0, round(box[3]) - y0], fill=rgba(d["c"]))
        elif k == "img":
            pic = Image.open(ASSETS / "banner.jpg").convert("RGBA")
            sx, sy, sw, sh = d["s"]
            part = pic.crop((int(sx), int(sy), int(sx + sw), int(sy + sh))).resize((max(1, round(d["w"] * W)), max(1, round(d["h"] * H))), Image.LANCZOS)
            part.putalpha(int(255 * d["al"]))
            layer.paste(part, (round(d["x"] * W) - x0, round(d["y"] * H) - y0))
        elif k == "poly":
            g.polygon([((a - x0) * up, (b - y0) * up) for a, b in zip(xs, ys)], fill=rgba(d["c"]))
        elif k == "line":
            g.line([((a - x0) * up, (b - y0) * up) for a, b in zip(xs, ys)], fill=rgba(d["c"]), width=max(1, int(d["w"] * H * up)))
        else:
            g.text((x - x0, y - y0), d["t"], font=f, fill=rgba(d["c"]))
        if up > 1:
            layer = layer.resize((x1 - x0, y1 - y0), Image.LANCZOS)
        base.alpha_composite(layer, (x0, y0))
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
