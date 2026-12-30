"""
Outfit & Body Manager - the Discord FAQ's step pictures: crops of the real menu (media/promo) and the real app
(faq_shots.py), each on a plain card with a big step title and the button to press outlined.

    python3 tools/faq/faq_marks.py SHOTS_DIR OUT_DIR
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent.parent
W, H = 1280, 720
INTER = "/usr/share/fonts/opentype/inter/"
PINK, BLUE = (255, 79, 160), (91, 140, 255)


def font(name, px):
    try:
        return ImageFont.truetype(INTER + name, px)
    except OSError:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", px)


def card(step, title, sub):
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):  # a plain dark gradient (no artwork, no game picture)
        t = y / H
        d.line([(0, y), (W, y)], fill=(int(20 + 18 * t), int(14 + 6 * t), int(40 + 22 * t)))
    d.ellipse([34, 34, 114, 114], fill=PINK)
    f = font("Inter-Bold.otf", 50)
    d.text((74, 72), str(step), font=f, fill=(255, 255, 255), anchor="mm")
    d.text((140, 40), title, font=font("Inter-Bold.otf", 52), fill=(255, 255, 255))
    d.text((142, 104), sub, font=font("Inter-Regular.otf", 28), fill=(205, 200, 230))
    return im


def place(im, shot, box, at, width, marks=()):
    """shot cropped to box, scaled to width, pasted at `at` with a shadow; marks: boxes in shot pixels to outline."""
    part = shot.crop(box).convert("RGB")
    s = width / part.width
    part = part.resize((width, int(part.height * s)), Image.LANCZOS)
    shadow = Image.new("RGBA", (part.width + 60, part.height + 60), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle([30, 34, part.width + 30, part.height + 34], 18, fill=(0, 0, 0, 150))
    shadow = shadow.filter(ImageFilter.GaussianBlur(14))
    im.paste(shadow, (at[0] - 30, at[1] - 30), shadow)
    mask = Image.new("L", part.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, part.width - 1, part.height - 1], 14, fill=255)
    im.paste(part, at, mask)
    d = ImageDraw.Draw(im)
    for m in marks:
        (x0, y0, x1, y1), label = m[0], m[1]
        pos = m[2] if len(m) > 2 else "right"
        r = [at[0] + (x0 - box[0]) * s - 8, at[1] + (y0 - box[1]) * s - 8, at[0] + (x1 - box[0]) * s + 8, at[1] + (y1 - box[1]) * s + 8]
        d.rounded_rectangle(r, 12, outline=PINK, width=6)
        if label:
            f = font("Inter-Bold.otf", 30)
            tw = d.textlength(label, font=f)
            if pos == "below":
                lx, ly = (r[0] + r[2]) / 2 - (tw + 30) / 2, r[3] + 10
            elif pos == "above":
                lx, ly = (r[0] + r[2]) / 2 - (tw + 30) / 2, r[1] - 58
            elif pos == "left":
                lx, ly = r[0] - tw - 48, (r[1] + r[3]) / 2 - 24
            else:
                lx, ly = r[2] + 18, (r[1] + r[3]) / 2 - 24
            lx = max(10, min(lx, W - tw - 40))
            d.rounded_rectangle([lx, ly, lx + tw + 30, ly + 48], 24, fill=PINK)
            d.text((lx + 15, ly + 24), label, font=f, fill=(255, 255, 255), anchor="lm")
    return s


def foot(im, text="Outfit & Body Manager's own menu and app"):
    ImageDraw.Draw(im).text((W - 30, H - 22), text, font=font("Inter-Regular.otf", 20), fill=(150, 145, 180), anchor="rs")


def main():
    shots, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    lib = Image.open(ROOT / "media/promo/4-library.png")
    hero = Image.open(ROOT / "media/promo/1-hero.png")
    share = Image.open(shots / "app-share.png")
    sel = Image.open(shots / "app-selected.png")
    imp = Image.open(shots / "app-import.png")
    done = Image.open(shots / "app-imported.png")
    at = json.loads((shots / "marks.json").read_text("utf-8"))

    # 1: save it in the game's menu (Home and My Outfits from the promo pictures, 1920x1080)
    im = card(1, "Save your look in game", "R3 + d-pad Left (or F3)  >  My Characters  >  Save My Character")
    place(im, hero, (1152, 170, 1676, 600), (60, 200), 520, [((1162, 297, 1666, 337), "a", "below")])
    place(im, lib, (908, 140, 1372, 560), (700, 170), 520, [((915, 270, 1362, 306), "b", "below")])
    foot(im)
    im.save(out / "1-save.png")

    # 2: share it from the app
    im = card(2, "Share it from the app", "My Looks  >  Share copies its code. Paste it to a friend")
    place(im, sel, (0, 0, 1200, 860), (40, 180), 610, [(at["app-selected share"], "a", "below")])
    place(im, share, (0, 0, 1200, 860), (690, 230), 560, [(at["app-share copy"], "or here", "below")])
    foot(im)
    im.save(out / "2-share.png")

    # 3: import a code
    im = card(3, "Import a friend's code", "Add a Code  >  Paste, then Add It")
    place(im, imp, (0, 0, 1200, 640), (170, 160), 940, [(at["app-import paste"], "a", "below"), (at["app-import add"], "b", "below")])
    foot(im)
    im.save(out / "3-import.png")

    # 4: it's in the game
    im = card(4, "It's in your game straight away", "Even while you play: My Outfits > pick it > put it on")
    place(im, done, (0, 0, 1200, 720), (190, 160), 900, [(at["app-imported row"], "New", "below")])
    foot(im)
    im.save(out / "4-done.png")
    for p in sorted(out.glob("*.png")):
        Image.open(p).convert("RGB").save(p.with_suffix(".jpg"), quality=88)


if __name__ == "__main__":
    main()
