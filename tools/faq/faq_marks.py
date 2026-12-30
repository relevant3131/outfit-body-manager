"""
SolaceVI - the Discord FAQ's four pictures (media/faq): the real menu, app and Setup, with the button to press outlined.

    tests/menu/run.sh with SVI_TEST_FRAMES=FRAMES     (the menu's own drawing, with the p- frames of the page's pictures)
    xvfb-run -a -s "-screen 0 1600x1000x24" python3 tools/faq/faq_shots.py SHOTS     (the app)
    python3 tools/faq/faq_marks.py FRAMES SHOTS OUT

Needs tools/promo/draw.py, scene.py and app-pictures/Setup.jpg (they come with the 2.0.0 page's pictures).
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "promo"))
from PIL import Image, ImageDraw, ImageFilter
from draw import bounds, font, load, panel
from scene import scene

FRAMES, SHOTS, OUT = (Path(a) for a in sys.argv[1:4])
SETUP = ROOT / "tools" / "promo" / "app-pictures" / "Setup.jpg"
W, H = 1600, 900
MARK, INK, SUB = (255, 122, 217), (255, 255, 255), (226, 212, 248)
NAMES = {"Lucia Look 1": "My Main Look", "2026-12-30 23:03, 8 pieces": "", "2026-12-30 23:02, 8 pieces": "", "2026-12-30 23:03, 11 pieces": ""}


def card(title, seed):
    im = scene(W, H, seed=seed, sun=.5)
    im.alpha_composite(Image.new("RGBA", (W, H), (10, 3, 26, 120)))
    ImageDraw.Draw(im).text((60, 72), title, font=font(101, 58), fill=INK, anchor="lm")
    return im


def label(im, x, y, words, n=None):
    """A pill with words in it, its left middle at x, y; n: the step's number, in a circle at its start."""
    f, d = font(101, 32), ImageDraw.Draw(im)
    w = d.textlength(words, f) + 52 + (46 if n else 0)
    d.rounded_rectangle((x, y - 32, x + w, y + 32), 32, fill=MARK)
    if n:
        d.ellipse((x + 8, y - 24, x + 56, y + 24), fill=(40, 10, 70))
        d.text((x + 32, y), str(n), font=font(101, 30), fill=INK, anchor="mm")
    d.text((x + 26 + (46 if n else 0), y), words, font=f, fill=(40, 10, 70), anchor="lm")
    return w


def ring(im, box, pad=6):
    x0, y0, x1, y1 = box
    ImageDraw.Draw(im).rounded_rectangle((x0 - pad, y0 - pad, x1 + pad, y1 + pad), 16, outline=MARK, width=6)


def picture(im, pic, x, y, w):
    """A picture of a window at x, y, w wide, round corners and a shadow. -> its scale."""
    s = w / pic.width
    pic = pic.convert("RGBA").resize((w, round(pic.height * s)), Image.LANCZOS)
    m = Image.new("L", (pic.width * 2, pic.height * 2), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, m.width - 1, m.height - 1), 36, fill=255)
    pic.putalpha(m.resize(pic.size, Image.LANCZOS))
    sh = Image.new("L", im.size, 0)
    ImageDraw.Draw(sh).rounded_rectangle((x, y + 16, x + pic.width, y + pic.height + 16), 20, fill=200)
    dark = Image.new("RGBA", im.size, (6, 0, 18, 255))
    dark.putalpha(sh.filter(ImageFilter.GaussianBlur(24)))
    im.alpha_composite(dark)
    im.alpha_composite(pic, (x, y))
    ImageDraw.Draw(im, "RGBA").rounded_rectangle((x, y, x + pic.width - 1, y + pic.height - 1), 18, outline=(190, 140, 255, 150), width=2)
    return s


def menu(im, frame, x, y, tall, rows=()):
    """The menu's page, tall pixels high at most. -> the boxes of the rows named (as the page writes them), and its right edge."""
    calls = [d for d in load(FRAMES / f"{frame}.jsonl", swap=NAMES) if d["k"] != "text" or d["t"]]
    b = bounds(calls)
    s = tall / (b[3] - b[1])
    right, _ = panel(im, calls, x, y, s)
    out = []
    for name in rows:
        t = next(d for d in calls if d["k"] == "text" and d["t"] == name)
        cy = y + (t["y"] * 1080 - b[1] + 13) * s
        out.append((x + 9 * s, cy - 21 * s, right - 9 * s, cy + 21 * s))
    return out, right


def save(im, name):
    OUT.mkdir(parents=True, exist_ok=True)
    im.convert("RGB").save(OUT / name, quality=90, optimize=True)


def install():
    im = card("Install it, then press F3", 21)
    x, y = 60, 150
    s = picture(im, Image.open(SETUP), x, y, 860)
    box = lambda *b: tuple((v * s + (x if i % 2 == 0 else y)) for i, v in enumerate(b))
    ring(im, box(92, 433, 1274, 484), 3), ring(im, box(976, 972, 1148, 1024), 4)
    label(im, x + 58, y + 356, "Pick your mods folder", 1)
    label(im, x + 326, y + 998 * s, "Press Next", 2)
    menu(im, "m-home", 1047, 217, 630)
    label(im, 1008, 166, "In the game, press F3", 3)
    save(im, "1-install.jpg")


def fix():
    im = card("Something looks wrong?", 22)
    rows, right = menu(im, "p-undo", 60, 140, 1390, ("Undo Last Change", "Fix Missing Body Parts", "Reset to Original Lucia"))
    for i, (box, words, more) in enumerate(zip(rows, ("Go back a step", "Arms or legs are gone", "Be yourself again"),
                                               ("Up to 30 times", "You keep everything you have on", "Your own face and body"))):
        ring(im, box, -2)
        d, cy = ImageDraw.Draw(im), (box[1] + box[3]) / 2
        d.ellipse((box[2] - 4, cy - 30, box[2] + 56, cy + 30), fill=MARK)
        d.text((box[2] + 26, cy), str(i + 1), font=font(101, 34), fill=(40, 10, 70), anchor="mm")
        y = 290 + i * 170
        label(im, right + 90, y, words, i + 1)
        ImageDraw.Draw(im).text((right + 98, y + 64), more, font=font(100, 32), fill=INK, anchor="lm")
    save(im, "2-fix.jpg")


def share():
    im = card("Share a look, or add someone's", 23)
    at = json.loads((SHOTS / "marks.json").read_text("utf-8"))
    row = 198  # the row marked is the fourth: the first one is shown
    at["app-selected share"] = [v - (row if i % 2 else 0) for i, v in enumerate(at["app-selected share"])]
    x, w = 520, 1020
    for y, shot, bottom, words, more, marks in (
            (150, "app-selected", 290, "Share yours", ("In the app, open My Looks", "and press Share."), ("app-selected share",)),
            (452, "app-import", 440, "Add theirs", ("Copy their code, open", "Add a Code, press Paste", "and then Add It."), ("app-import paste", "app-import add"))):
        s = picture(im, Image.open(SHOTS / f"{shot}.png").crop((0, 0, 1200, bottom)), x, y, w)
        label(im, 60, y + 60, words)
        for i, line in enumerate(more):
            ImageDraw.Draw(im).text((64, y + 126 + i * 44), line, font=font(100, 31), fill=INK, anchor="lm")
        for m in marks:
            ring(im, tuple(v * s + (x if i % 2 == 0 else y) for i, v in enumerate(at[m])))
    save(im, "3-share.jpg")


def swap():
    im = card("Turn into someone, and back", 24)
    for x, frame, words, rows, tall in ((60, "q-everything", "Swap: be them", ("Everything", "Put On Everything"), 940),
                                        (870, "p-lucia", "My Looks: be you again", ("My Lucia",), 830)):
        boxes, right = menu(im, frame, x, 222, tall, rows)
        label(im, x, 166, words)
        for i, (x0, y0, x1, y1) in enumerate(boxes):
            wide = rows[i] == "Everything"  # this one has a second line under its name
            ring(im, (x0, y0 - (6 if wide else 0), x1, y1 + (38 if wide else 0)), 3)
    save(im, "4-swap.jpg")


if __name__ == "__main__":
    install(), fix(), share(), swap()
