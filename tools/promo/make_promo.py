"""
Outfit & Body Manager - promo images for the README and mod listings: the real menu's drawing (promo.cpp's frames) and
the real desktop app (app_shot.py), framed on drawn artwork (a sunset, a neon grid and palms: not a game screenshot).

    python3 tools/promo/make_promo.py FRAMES_DIR APP_SHOTS_DIR OUT_DIR

Writes OUT_DIR/<name>.png (1920x1080), OUT_DIR/listing/<name>.jpg (1280x720) and OUT_DIR/thumb/<name>.jpg (640x360).
"""
import json
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1920, 1080
INTER = "/usr/share/fonts/opentype/inter/"


def ifont(name, px):
    try:
        return ImageFont.truetype(INTER + name, int(round(px)))
    except OSError:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", int(round(px)))


MENU_FONTS = {0: "Inter-Regular.otf", 3: "Inter-SemiBold.otf", 4: "Inter-Light.otf"}


def rgba(c):
    return ((c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255)


# ---- the menu, drawn from its frame at 2x on a clear layer, then cut to what it covers ---------------------------------
def menu_layer(jsonl, scale=2):
    w, h = W * scale, H * scale
    base = Image.new("RGBA", (w, h), (0, 0, 0, 0))

    def put(box, paint):  # each shape drawn on a layer just its size, then blended in
        x0, y0 = int(math.floor(box[0])) - 2, int(math.floor(box[1])) - 2
        x1, y1 = int(math.ceil(box[2])) + 2, int(math.ceil(box[3])) + 2
        x0, y0, x1, y1 = max(0, x0), max(0, y0), min(w, x1), min(h, y1)
        if x1 <= x0 or y1 <= y0:
            return
        layer = Image.new("RGBA", (x1 - x0, y1 - y0), (0, 0, 0, 0))
        paint(ImageDraw.Draw(layer), x0, y0)
        base.alpha_composite(layer, (x0, y0))

    for line in Path(jsonl).read_text().splitlines():
        d = json.loads(line)
        k = d["k"]
        if k == "rect":
            r = [d["x"] * w, d["y"] * h, (d["x"] + d["w"]) * w - 1, (d["y"] + d["h"]) * h - 1]
            put(r, lambda g, ox, oy, r=r, c=rgba(d["c"]): g.rectangle([r[0] - ox, r[1] - oy, r[2] - ox, r[3] - oy], fill=c))
        elif k == "poly":
            pts = [(d["p"][i] * w, d["p"][i + 1] * h) for i in range(0, len(d["p"]), 2)]
            box = [min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)]
            put(box, lambda g, ox, oy, pts=pts, c=rgba(d["c"]): g.polygon([(x - ox, y - oy) for x, y in pts], fill=c))
        elif k == "line":
            p = d["p"]
            lw = max(1, int(d["w"] * h))
            box = [min(p[0], p[2]) * w - lw, min(p[1], p[3]) * h - lw, max(p[0], p[2]) * w + lw, max(p[1], p[3]) * h + lw]
            put(box, lambda g, ox, oy, p=p, lw=lw, c=rgba(d["c"]): g.line([(p[0] * w - ox, p[1] * h - oy), (p[2] * w - ox, p[3] * h - oy)], fill=c, width=lw))
        elif k == "text":
            f = ifont(MENU_FONTS.get(d["f"], MENU_FONTS[0]), d["s"] * h * 0.96)
            x, y = d["x"] * w, d["y"] * h + d["s"] * h * 0.04
            tw = f.getlength(d["t"])
            x -= tw / 2 if d["a"] == 1 else tw if d["a"] == 2 else 0
            l, t, r, b = f.getbbox(d["t"])
            box = [x + l, y + t, x + r, y + b]
            put(box, lambda g, ox, oy, x=x, y=y, f=f, t=d["t"], c=rgba(d["c"]): g.text((x - ox, y - oy), t, font=f, fill=c))
    return base


def groups(img):
    """The panel and any card beside it, each cut out separately (left to right)."""
    import numpy as np
    a = np.array(img.split()[3]) > 0
    cols = list(a.any(axis=0))
    spans, start = [], None
    for i, on in enumerate(cols + [False]):
        if on and start is None:
            start = i
        if not on and start is not None:
            spans.append((start, i))
            start = None
    out = []
    for x0, x1 in spans:
        piece = img.crop((x0, 0, x1, img.height))
        box = piece.getbbox()
        if box and box[2] - box[0] > 40:
            out.append(piece.crop(box))
    return out


# ---- the artwork ------------------------------------------------------------------------------------------------------
def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def gradient(stops):
    img = Image.new("RGB", (1, H))
    for y in range(H):
        t = y / (H - 1)
        for i in range(len(stops) - 1):
            (t0, c0), (t1, c1) = stops[i], stops[i + 1]
            if t0 <= t <= t1:
                img.putpixel((0, y), lerp(c0, c1, (t - t0) / max(1e-6, t1 - t0)))
                break
    return img.resize((W, H))


def palm(draw, x, base_y, height, lean, colour, seed):
    rnd = random.Random(seed)
    pts_l, pts_r = [], []
    top = None
    for i in range(41):
        t = i / 40
        cx = x + lean * height * (t ** 1.6)
        cy = base_y - height * t
        wdt = 16 * (1 - t) + 6
        pts_l.append((cx - wdt, cy))
        pts_r.append((cx + wdt, cy))
        top = (cx, cy)
    draw.polygon(pts_l + pts_r[::-1], fill=colour)
    for k in range(9):
        ang = -math.pi / 2 + (k - 4) * 0.42 + rnd.uniform(-0.08, 0.08)
        length = height * rnd.uniform(0.34, 0.46)
        droop = 0.55 if abs(k - 4) > 1 else 0.25
        pts_up, pts_dn = [], []
        for i in range(25):
            t = i / 24
            a = ang + droop * t * t * (1 if math.cos(ang) >= 0 else -1) * 1.6
            px = top[0] + math.cos(ang) * length * t
            py = top[1] + math.sin(ang) * length * t + droop * length * t * t * 0.9
            wdt = 14 * math.sin(math.pi * min(1, t * 1.05))
            nx, ny = -math.sin(a), math.cos(a)
            pts_up.append((px + nx * wdt, py + ny * wdt))
            pts_dn.append((px - nx * wdt * 0.35, py - ny * wdt * 0.35))
        draw.polygon(pts_up + pts_dn[::-1], fill=colour)


def artwork(sun_x=1380, seed=7, palms=((1840, 760, -0.35), (1700, 560, 0.18)), veil=True):
    horizon = 700
    img = gradient([(0.0, (9, 8, 28)), (0.30, (40, 14, 74)), (0.52, (150, 30, 120)), (0.62, (255, 82, 120)),
                    (0.648, (255, 150, 90)), (0.6481, (12, 8, 26)), (1.0, (6, 4, 16))]).convert("RGBA")
    # stars
    rnd = random.Random(seed)
    d = ImageDraw.Draw(img)
    for _ in range(140):
        x, y = rnd.randrange(W), rnd.randrange(int(horizon * 0.55))
        r = rnd.choice((1, 1, 1, 2))
        d.ellipse((x, y, x + r, y + r), fill=(255, 255, 255, rnd.randrange(60, 200)))
    # the sun: a glow, then a disc with bands cut out of its lower half
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((sun_x - 420, horizon - 560, sun_x + 420, horizon + 280), fill=(255, 90, 140, 120))
    img = Image.alpha_composite(img, glow.filter(ImageFilter.GaussianBlur(110)))
    r = 270
    sun = Image.new("RGBA", (2 * r, 2 * r), (0, 0, 0, 0))
    sg = gradient([(0, (255, 230, 120)), (0.45, (255, 170, 90)), (1, (255, 70, 140))]).resize((2 * r, 2 * r))
    mask = Image.new("L", (2 * r, 2 * r), 0)
    md = ImageDraw.Draw(mask)
    md.ellipse((0, 0, 2 * r - 1, 2 * r - 1), fill=255)
    y, gap = r + 10, 5
    while y < 2 * r:  # bands that get thicker toward the bottom
        md.rectangle((0, y, 2 * r, y + gap), fill=0)
        y += gap + 22
        gap += 4
    sun.paste(sg, (0, 0), mask)
    img.alpha_composite(sun, (sun_x - r, horizon - r - 40))
    # the ground: a neon grid running to the horizon
    ground = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(ground)
    gd.rectangle((0, horizon, W, H), fill=(10, 6, 24, 255))
    vx = sun_x
    for i in range(-30, 31):
        x = vx + i * 140
        gd.line((vx + i * 6, horizon, x, H), fill=(255, 60, 170, 150), width=2)
    for k in range(1, 16):
        t = (k / 15) ** 2.2
        yy = horizon + (H - horizon) * t
        gd.line((0, yy, W, yy), fill=(120, 80, 255, int(60 + 120 * t)), width=2)
    img = Image.alpha_composite(img, ground)
    hl = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(hl).rectangle((0, horizon - 2, W, horizon + 2), fill=(255, 120, 200, 200))
    img = Image.alpha_composite(img, hl.filter(ImageFilter.GaussianBlur(3)))
    # palms
    pl = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    pd = ImageDraw.Draw(pl)
    for i, (px, height, lean) in enumerate(palms):
        palm(pd, px, H + 40, height, lean, (8 + 2 * i, 4 + i, 18 + 4 * i, 255), seed + 1 + i)
    img = Image.alpha_composite(img, pl)
    if not veil:
        return img
    # a dark veil on the left, where the words go
    veil = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    vd = ImageDraw.Draw(veil)
    for x in range(0, 1000, 4):
        vd.rectangle((x, 0, x + 4, H), fill=(6, 4, 16, int(190 * (1 - x / 1000) ** 1.3)))
    return Image.alpha_composite(img, veil)


def shadowed(panel, blur=28, alpha=170, spread=(0, 18)):
    pad = blur * 3
    sh = Image.new("RGBA", (panel.width + 2 * pad, panel.height + 2 * pad), (0, 0, 0, 0))
    a = panel.split()[3].point(lambda v: alpha if v > 10 else 0)
    sh.paste((0, 0, 0, 255), (pad + spread[0], pad + spread[1]), a)
    sh = sh.filter(ImageFilter.GaussianBlur(blur))
    sh.alpha_composite(panel, (pad, pad))
    return sh, pad


def place(img, panel, x, y, scale):
    p = panel.resize((int(panel.width * scale), int(panel.height * scale)), Image.LANCZOS)
    s, pad = shadowed(p)
    img.alpha_composite(s, (int(x - pad), int(y - pad)))
    return x + p.width, y + p.height


def words(img, label, title, sub, chips, foot):
    d = ImageDraw.Draw(img)
    x, y = 110, 260
    d.text((x, y), label, font=ifont("Inter-Bold.otf", 22), fill=(255, 140, 190))
    y += 46
    for line in title.split("\n"):
        d.text((x, y), line, font=ifont("InterDisplay-ExtraBold.otf", 86), fill=(255, 255, 255))
        y += 96
    y += 16
    for line in sub.split("\n"):
        d.text((x, y), line, font=ifont("Inter-Regular.otf", 30), fill=(222, 214, 240))
        y += 44
    y += 26
    cx = x
    chips_layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    cd = ImageDraw.Draw(chips_layer)
    f = ifont("Inter-SemiBold.otf", 22)
    for c in chips:
        tw = cd.textlength(c, font=f)
        cd.rounded_rectangle((cx, y, cx + tw + 36, y + 46), radius=23, fill=(255, 255, 255, 34), outline=(255, 140, 190, 190), width=2)
        cx += tw + 52
    img.alpha_composite(chips_layer)
    cx = x
    for c in chips:
        tw = d.textlength(c, font=f)
        d.text((cx + 18, y + 10), c, font=f, fill=(255, 255, 255))
        cx += tw + 52
    d.text((x, H - 70), foot, font=ifont("Inter-Medium.otf", 19), fill=(190, 180, 215))


FOOT = "Free mod for GTA VI story mode  ·  runs on ViceHook  ·  menu shown over artwork"


def build(frames, shots, out):
    out.mkdir(parents=True, exist_ok=True)
    cut = {f.stem: groups(menu_layer(f)) for f in sorted(Path(frames).glob("*.jsonl"))}
    S = 0.62  # 2x drawing to about 1.24x of its 1080p size
    S2 = 0.55  # two panels side by side
    made = []

    def save(name, img):
        img = img.convert("RGB")
        img.save(out / f"{name}.png", optimize=True)
        (out / "listing").mkdir(exist_ok=True)
        (out / "thumb").mkdir(exist_ok=True)
        img.resize((1280, 720), Image.LANCZOS).save(out / "listing" / f"{name}.jpg", quality=90)
        img.resize((640, 360), Image.LANCZOS).save(out / "thumb" / f"{name}.jpg", quality=88)
        made.append(name)

    ver = (Path(__file__).resolve().parent.parent.parent / "VERSION").read_text().strip()
    NEW = f"NEW IN {ver}"

    # 1. the hero: Home, and Pose Live's card
    img = artwork(1780, 3)
    words(img, f"OUTFIT & BODY MANAGER {ver}", "Be anyone.\nWear anything.\nDirect any scene.",
          "Face Swap, Body Swap, every slider, saved looks,\nthe Wardrobe and the Director, in one in-game menu.",
          ["F3", "R3 + d-pad Left", "Free"], FOOT)
    place(img, cut["home"][0], 1150, 150, S)
    place(img, cut["pose-live"][0], 110, 800, S * 0.8)
    save("1-hero", img)

    # 2. Face Swap: Face & Body, and Face Swap
    img = artwork(1800, 11)
    words(img, "FACE & BODY", "Face Swap", "Anyone's face on Lucia or Jason: pick from\neveryone in the game, or the person next to you.\nBody hair, makeup and clones too.",
          ["Nearest Person", "Skin tone", "Undo"], FOOT)
    place(img, cut["face-body"][0], 905, 120, S2)
    place(img, cut["face-swap"][0], 1405, 330, S2)
    save("2-face-swap", img)

    # 3. Body Swap and Body Shape
    img = artwork(1790, 21)
    words(img, "FACE & BODY", "Body Swap\n& Body Shape", "Take anyone's body, then shape every part:\nchest, hips, legs, arms, anatomy, fit and bounce.",
          ["Their shape", "Their skin", "Sliders"], FOOT)
    place(img, cut["body-shape-2"][0], 905, 110, S2)
    place(img, cut["body-swap"][0], 1405, 380, S2)
    save("3-body-swap", img)

    # 4. saving (1.3.6): My Characters, the whole look, then My Outfits, the clothes that change on it
    img = artwork(1800, 31)
    words(img, "YOUR LIBRARY", "Save every look", "Your whole character, or just the outfit or the\nbody, shared as codes that never expire. Save an\noutfit into the game's own wardrobe too.",
          ["My Characters", "My Outfits", "My Body Types"], FOOT)
    place(img, cut["my-characters"][0], 905, 140, S2)
    place(img, cut["my-body-types"][0], 1405, 380, S2)
    save("4-library", img)

    # 5. the Wardrobe and Ready-Made Outfits
    img = artwork(1800, 41)
    words(img, "WARDROBE", "Wear anything", "Every piece in the game, owned or not.\nCopy the person next to you, or wear\nanyone's look from Ready-Made Outfits.",
          ["Ready-Made Outfits", "Copy Someone", "Extra Pieces"], FOOT)
    place(img, cut["wardrobe"][0], 905, 120, S2)
    place(img, cut["ready-made"][0], 1405, 300, S2)
    save("5-wardrobe", img)

    # 7. the Director
    img = artwork(1790, 61)
    words(img, "DIRECTOR", "Set any scene", "Add anyone in the game, dress them, play the game's\nanimations, set the weather, and save the scene\nto load here or where it was made.",
          ["Scenes", "Animations", "Weather"], FOOT)
    place(img, cut["director"][0], 905, 120, S2)
    place(img, cut["director-scenes"][0], 1405, 360, S2)
    save("7-director", img)

    # 8. posing
    img = artwork(1800, 71)
    words(img, NEW, "Pose anyone", "Bend the head, back, arms, hands, legs and feet\non top of their animation, live with the pad\nor keyboard. Save poses, put them on anyone.",
          ["Pose Live", "Move Live", "My Poses"], FOOT)
    place(img, cut["director-pose"][0], 905, 110, S2)
    place(img, cut["director-place"][0], 1405, 260, S2)
    place(img, cut["pose-live"][0], 110, 760, S2)
    save("8-pose", img)

    # 9. detail: Face Shape and Body Part Sizes
    img = artwork(1790, 81)
    words(img, NEW, "Every detail", "Face Shape: nose, lips, brows, jaw, cheeks, eyes.\nBody Part Sizes: the length and thickness of\nevery limb, on you or anyone in your scene.",
          ["Face Shape", "Body Part Sizes", "On anyone"], FOOT)
    place(img, cut["face-shape"][0], 905, 120, S2)
    place(img, cut["body-part-sizes"][0], 1405, 360, S2)
    save("9-every-detail", img)

    # 10. hair and makeup
    img = artwork(1800, 91)
    words(img, "HAIR & MAKEUP", "Any colour", "Every hair colour on any hairstyle, beards and\nbrows too. Anyone's makeup or body hair,\nor take your makeup off.",
          ["Any Hair Colour", "Makeup", "Body Hair"], FOOT)
    place(img, cut["hair-colour"][0], 905, 140, S2)
    place(img, cut["makeup"][0], 1405, 380, S2)
    save("10-hair-makeup", img)

    # 11. themes
    img = artwork(1790, 101)
    words(img, NEW, "Make it yours", "Your own menu theme: background, text, accent,\nsee-through and corners. Share it as a code;\nthe app makes themes in any colour.",
          ["Theme", "My Themes", "THEME1-"], FOOT)
    place(img, cut["theme"][0], 905, 120, S2)
    place(img, cut["director-themed"][0], 1405, 330, S2)
    save("11-themes", img)

    # 6. the desktop app
    img = artwork(1790, 51)
    words(img, "DESKTOP APP", "Share with a code", "Outfits, body types, poses, scenes and themes:\nimport a code from a friend or the Discord, and\nit's in the game right away, even while you play.",
          ["OUTFIT1-", "SCENE1-", "THEME1-"], FOOT.replace("menu shown over artwork", "app shown over artwork"))
    app = Image.open(Path(shots) / "app-both.png").convert("RGBA")
    mask = Image.new("L", app.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, app.width - 1, app.height - 1), radius=18, fill=255)
    app.putalpha(mask)
    place(img, app, 1000, 170, 0.74)
    save("6-app", img)
    return made


if __name__ == "__main__":
    print(build(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])))
