"""
Outfit & Body Manager - images for the PortWatch Mods listing: a banner, an icon and 8 gallery images, drawn on a dark
navy and purple background to sit with the site's own panels. The menus are the real menu's drawing (promo.cpp's
frames) and the real desktop app (app_shot.py), the same inputs as make_promo.py. No game art.

    python3 tools/promo/make_portwatch.py FRAMES_DIR APP_SHOTS_DIR OUT_DIR

Writes OUT_DIR/banner.png (1920x1080), OUT_DIR/icon.png (256x256) and OUT_DIR/gallery-<n>-<name>.png (1920x1080).
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_promo import W, H, ifont, menu_layer, groups, shadowed  # noqa: E402

NAVY = (19, 19, 29)
DEEP = (12, 12, 20)
PANEL = (35, 33, 55)
EDGE = (62, 58, 96)
VIOLET = (139, 124, 246)
PINK = (236, 120, 190)
SOFT = (200, 198, 220)
DIM = (146, 145, 163)


def glow(img, x, y, r, colour, alpha):
    g = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(g).ellipse((x - r, y - r, x + r, y + r), fill=colour + (alpha,))
    img.alpha_composite(g.filter(ImageFilter.GaussianBlur(r * 0.55)))


def backdrop(seed, glows=((1400, 420, 520, VIOLET, 70), (1720, 900, 380, PINK, 34))):
    img = Image.new("RGBA", (W, H), NAVY + (255,))
    d = ImageDraw.Draw(img)
    for y in range(H):  # a little darker toward the bottom
        t = y / (H - 1)
        d.line((0, y, W, y), fill=tuple(int(NAVY[i] + (DEEP[i] - NAVY[i]) * t) for i in range(3)) + (255,))
    for gx, gy, r, c, a in glows:
        glow(img, gx, gy, r, c, a)
    dots = Image.new("RGBA", img.size, (0, 0, 0, 0))
    dd = ImageDraw.Draw(dots)
    rnd = random.Random(seed)
    for y in range(30, H, 40):
        for x in range(30, W, 40):
            a = 16 + rnd.randint(0, 10)
            dd.ellipse((x - 1.5, y - 1.5, x + 1.5, y + 1.5), fill=(170, 165, 230, a))
    img.alpha_composite(dots)
    return img


def pill(img, x, y, text, size=22, fill=PANEL, edge=EDGE, ink=SOFT, center=False):
    f = ifont("Inter-SemiBold.otf", size)
    d = ImageDraw.Draw(img)
    tw = d.textlength(text, font=f)
    w, h = tw + size * 1.4, size * 2.0
    if center:
        x -= w / 2
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle((x, y, x + w, y + h), radius=h / 2, fill=fill + (235,), outline=edge + (255,), width=2)
    img.alpha_composite(layer)
    d.text((x + size * 0.7, y + h / 2), text, font=f, fill=ink, anchor="lm")
    return x + w


def words(img, label, title, sub, chips, foot=True):
    d = ImageDraw.Draw(img)
    x, y = 120, 250
    pill(img, x, y, label, 20, fill=(48, 40, 92), edge=VIOLET, ink=(220, 214, 255))
    y += 76
    for line in title.split("\n"):
        d.text((x, y), line, font=ifont("InterDisplay-ExtraBold.otf", 88), fill=(255, 255, 255))
        y += 98
    y += 18
    for line in sub.split("\n"):
        d.text((x, y), line, font=ifont("Inter-Regular.otf", 30), fill=SOFT)
        y += 44
    y += 30
    cx = x
    for c in chips:
        cx = pill(img, cx, y, c, 22) + 14
    if foot:
        d.text((x, H - 76), "Outfit & Body Manager  ·  free mod for GTA VI story mode  ·  runs on ViceHook",
               font=ifont("Inter-Medium.otf", 20), fill=DIM)


def framed(panel, radius=0):
    """A thin violet edge around a menu panel, so it reads as a card on the site's navy."""
    if radius:
        m = Image.new("L", panel.size, 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, panel.width - 1, panel.height - 1), radius=radius, fill=255)
        panel = panel.copy()
        panel.putalpha(m)
    return panel


def place(img, panel, x, y, scale):
    p = panel.resize((int(panel.width * scale), int(panel.height * scale)), Image.LANCZOS)
    s, pad = shadowed(p, blur=30, alpha=200)
    img.alpha_composite(s, (int(x - pad), int(y - pad)))
    return p.width, p.height


# ---- the icon ---------------------------------------------------------------------------------------------------------
def arrow_arc(d, cx, cy, r, a0, a1, width, colour, head):
    """An arc from a0 to a1 degrees with an arrowhead at a1."""
    d.arc((cx - r, cy - r, cx + r, cy + r), a0, a1, fill=colour, width=width)
    t = math.radians(a1)
    px, py = cx + r * math.cos(t), cy + r * math.sin(t)
    tx, ty = -math.sin(t), math.cos(t)  # direction of travel
    nx, ny = math.cos(t), math.sin(t)
    d.polygon([(px + tx * head, py + ty * head),
               (px - tx * head * 0.35 + nx * head * 0.9, py - ty * head * 0.35 + ny * head * 0.9),
               (px - tx * head * 0.35 - nx * head * 0.9, py - ty * head * 0.35 - ny * head * 0.9)], fill=colour)


def badge(img, cx, cy, r, draw_symbol):
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.ellipse((cx - r - 14, cy - r - 14, cx + r + 14, cy + r + 14), fill=(24, 22, 40, 255))  # cut-out ring
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(52, 46, 96, 255), outline=VIOLET + (255,), width=10)
    draw_symbol(d, cx, cy, r)
    img.alpha_composite(layer)


def sym_clapper(d, cx, cy, r):
    w, h = r * 1.05, r * 0.62
    x0, y0 = cx - w / 2, cy - h / 2 + r * 0.14
    d.rounded_rectangle((x0, y0, x0 + w, y0 + h), radius=10, fill=(255, 255, 255))
    d.polygon([(x0 - 4, y0 - 10), (x0 + w + 4, y0 - 44), (x0 + w + 8, y0 - 10 - r * 0.02), (x0, y0 - 2)], fill=(255, 255, 255))
    for i in range(3):  # stripes on the clapper
        sx = x0 + 22 + i * w * 0.3
        d.polygon([(sx, y0 - 13), (sx + 26, y0 - 22), (sx + 40, y0 - 4), (sx + 14, y0 + 2)], fill=(52, 46, 96))


def sym_share(d, cx, cy, r):
    pts = [(cx + r * 0.36, cy - r * 0.42), (cx - r * 0.38, cy), (cx + r * 0.36, cy + r * 0.42)]
    d.line([pts[0], pts[1], pts[2]], fill=(255, 255, 255), width=16)
    for px, py in pts:
        d.ellipse((px - 24, py - 24, px + 24, py + 24), fill=(255, 255, 255))


def sym_save(d, cx, cy, r):
    w, h = r * 0.82, r * 1.02
    x0, y0 = cx - w / 2, cy - h / 2
    d.polygon([(x0, y0), (x0 + w, y0), (x0 + w, y0 + h), (cx, y0 + h * 0.72), (x0, y0 + h)], fill=(255, 255, 255))


def icon(out):
    S = 1024
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bg = Image.new("RGBA", (S, S), NAVY + (255,))
    glow(bg, S * 0.5, S * 0.40, 340, VIOLET, 130)
    glow(bg, S * 0.5, S * 0.95, 300, PINK, 40)
    img.alpha_composite(bg)
    d = ImageDraw.Draw(img)

    # one person: the face split in two colours (face swap) with swap arrows, an hourglass body below (body shape)
    cx, hy, hr = 512, 330, 118

    def half(y):  # half the body's width at height y: shoulders, a pinched waist, hips
        keys = [(560, 70), (585, 150), (620, 196), (690, 184), (775, 136), (855, 174), (915, 182)]
        for (y0, w0), (y1, w1) in zip(keys, keys[1:]):
            if y0 <= y <= y1:
                t = (y - y0) / (y1 - y0)
                t = t * t * (3 - 2 * t)
                return w0 + (w1 - w0) * t
        return keys[-1][1]
    ys = range(560, 916, 4)
    outline = [(cx - half(y), y) for y in ys] + [(cx + half(y), y) for y in reversed(ys)]
    torso = Image.new("L", (S, S), 0)
    ImageDraw.Draw(torso).polygon(outline, fill=255)
    ImageDraw.Draw(torso).rounded_rectangle((cx - 60, 535, cx + 60, 600), radius=30, fill=255)
    torso = torso.filter(ImageFilter.GaussianBlur(1.2))
    shade = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    for y in range(530, 1024):
        t = min(1, (y - 530) / 400)
        sd.line((0, y, S, y), fill=(int(236 - 56 * t), int(232 - 70 * t), 255, 255))
    img.paste(shade, (0, 0), torso)

    head = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(head)
    hd.pieslice((cx - hr, hy - hr, cx + hr, hy + hr), 90, 270, fill=VIOLET + (255,))
    hd.pieslice((cx - hr, hy - hr, cx + hr, hy + hr), 270, 450, fill=PINK + (255,))
    hd.rectangle((cx - 5, hy - hr - 2, cx + 5, hy + hr + 2), fill=(0, 0, 0, 0))
    img.alpha_composite(head)
    arrow_arc(d, cx, hy, 190, 200, 318, 26, (255, 255, 255), 44)
    arrow_arc(d, cx, hy, 190, 20, 138, 26, (255, 255, 255), 44)

    # three badges: saves (top right), the director (bottom left), sharing (bottom right)
    badge(img, 805, 205, 90, sym_save)
    badge(img, 220, 805, 96, sym_clapper)
    badge(img, 804, 805, 96, sym_share)

    # rounded like the site shows it
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, S - 1, S - 1), radius=180, fill=255)
    img.putalpha(Image.composite(img.split()[3], m, m))
    small = img.resize((256, 256), Image.LANCZOS)
    small.save(out / "icon.png", optimize=True)
    return small


def build(frames, shots, out):
    out.mkdir(parents=True, exist_ok=True)
    cut = {f.stem: groups(menu_layer(f)) for f in sorted(Path(frames).glob("*.jsonl"))}
    for k, g in cut.items():  # the panel alone, without a notice card drawn beside it
        if g[0].width > 1000:
            p = g[0].crop((0, 0, 961, g[0].height))
            g[0] = p.crop(p.getbbox())
    ver = (Path(__file__).resolve().parent.parent.parent / "VERSION").read_text().strip()
    made = []

    def save(name, img):
        img.convert("RGB").save(out / f"{name}.png", optimize=True)
        made.append(name)

    S2 = 0.55

    # the banner: the name and what it does in the middle; menus at the sides, where list view may cut them
    img = backdrop(1, glows=((960, 520, 560, VIOLET, 80), (420, 820, 320, PINK, 30), (1500, 820, 320, PINK, 30)))
    for name, left in (("home", True), ("face-swap", False)):  # small, at the far sides, clear of the words
        p = cut[name][0]
        sc = 0.36
        pw, ph = p.width * sc, p.height * sc
        place(img, p, 50 if left else W - 50 - pw, (H - ph) / 2 + 20, sc)
    shade = Image.new("RGBA", img.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    for x in range(W):  # darken behind the middle so the words read over the menus
        t = abs(x - W / 2) / (W / 2)
        a = int(150 * max(0.0, 1 - t / 0.62) ** 0.8)
        sd.line((x, 0, x, H), fill=NAVY + (a,))
    img.alpha_composite(shade)
    d = ImageDraw.Draw(img)
    ic = icon(out).resize((150, 150), Image.LANCZOS)
    img.alpha_composite(ic, (W // 2 - 75, 250))
    d.text((W / 2, 470), "Outfit & Body Manager", font=ifont("InterDisplay-ExtraBold.otf", 92), fill=(255, 255, 255), anchor="mm")
    d.text((W / 2, 562), "Face Swap  ·  Body Shape  ·  Wardrobe  ·  Director  ·  Share Codes",
           font=ifont("Inter-SemiBold.otf", 30), fill=SOFT, anchor="mm")
    d.text((W / 2, 622), "One in-game menu for GTA VI story mode, plus a desktop app to share your looks.",
           font=ifont("Inter-Regular.otf", 25), fill=DIM, anchor="mm")
    f = ifont("Inter-SemiBold.otf", 22)
    chips = [f"Version {ver}", "Free", "F3 or R3 + d-pad Left"]
    widths = [d.textlength(c, font=f) + 22 * 1.4 for c in chips]
    cx = W / 2 - (sum(widths) + 14 * (len(chips) - 1)) / 2
    for c, w in zip(chips, widths):
        pill(img, cx, 680, c, 22)
        cx += w + 14
    save("banner", img)

    # 1. Face Swap and Face Shape
    img = backdrop(11)
    words(img, "FACE", "Face Swap", "Anyone's face on Lucia or Jason, from everyone\nin the game or the person next to you. Then shape\nthe nose, lips, brows, jaw, cheeks and eyes.",
          ["Face Swap", "Face Shape", "Skin tone"])
    place(img, cut["face-swap"][0], 890, 130, S2)
    place(img, cut["face-shape"][0], 1350, 360, S2)
    save("gallery-1-face-swap", img)

    # 2. Body Swap, Body Shape and Body Part Sizes
    img = backdrop(21)
    words(img, "BODY", "Body Swap\n& Body Shape", "Take anyone's body, then shape every part:\nchest, hips, legs, arms, fit and bounce,\nand the length and thickness of every limb.",
          ["Body Swap", "Body Shape", "Body Part Sizes"])
    place(img, cut["body-swap"][0], 890, 150, S2)
    place(img, cut["body-part-sizes"][0], 1350, 360, S2)
    save("gallery-2-body", img)

    # 3. the Wardrobe and Ready-Made Outfits
    img = backdrop(31)
    words(img, "WARDROBE", "Wear anything", "Every piece in the game, owned or not.\nCopy the person next to you, or wear\nanyone's look from Ready-Made Outfits.",
          ["Wardrobe", "Ready-Made Outfits", "Copy Someone"])
    place(img, cut["wardrobe"][0], 890, 120, S2)
    place(img, cut["ready-made"][0], 1350, 205, S2)
    save("gallery-3-wardrobe", img)

    # 4. hair and makeup
    img = backdrop(41)
    words(img, "HAIR & MAKEUP", "Any colour", "Every hair colour on any hairstyle, beards and\nbrows too. Anyone's hairstyle, makeup or body\nhair, or take your makeup off.",
          ["Hair Colour", "Makeup", "Body Hair"])
    place(img, cut["hair-colour"][0], 890, 140, S2)
    place(img, cut["makeup"][0], 1350, 380, S2)
    save("gallery-4-hair-makeup", img)

    # 5. saves and share codes
    img = backdrop(51)
    words(img, "SAVES & SHARING", "Save every look", "Your whole character, or just the outfit or the\nbody, kept in folders and shared as codes that\nnever expire. Into the game's own wardrobe too.",
          ["My Characters", "My Outfits", "Share Codes"])
    place(img, cut["my-characters"][0], 890, 140, S2)
    place(img, cut["my-body-types"][0], 1350, 380, S2)
    save("gallery-5-saves-sharing", img)

    # 6. the Director
    img = backdrop(61)
    words(img, "DIRECTOR MODE", "Set any scene", "Add anyone in the game, dress them, play the\ngame's animations, set the weather, and save\nthe scene to share or load again.",
          ["Scenes", "Animations", "Weather"])
    place(img, cut["director"][0], 890, 120, S2)
    place(img, cut["director-scenes"][0], 1350, 360, S2)
    save("gallery-6-director", img)

    # 7. posing
    img = backdrop(71)
    words(img, "DIRECTOR MODE", "Pose anyone", "Bend the head, back, arms, hands, legs and feet\non top of their animation, live with the pad\nor keyboard. Save poses, put them on anyone.",
          ["Pose Live", "Move Live", "My Poses"])
    place(img, cut["director-pose"][0], 890, 110, S2)
    place(img, cut["director-place"][0], 1350, 205, S2)
    save("gallery-7-pose", img)

    # 8. the desktop app and themes
    img = backdrop(81, glows=((1350, 520, 560, VIOLET, 70), (1700, 920, 380, PINK, 34)))
    words(img, "DESKTOP APP & THEMES", "Share with a code", "Outfits, body types, poses, scenes and themes:\nimport a code and it's in the game right away.\nMake your own menu theme in any colour.",
          ["OUTFIT1-", "SCENE1-", "THEME1-"])
    app = Image.open(Path(shots) / "app-both.png").convert("RGBA")
    m = Image.new("L", app.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, app.width - 1, app.height - 1), radius=18, fill=255)
    app.putalpha(m)
    aw, ah = place(img, app, 880, 170, 0.6)
    th = cut["theme"][0]
    place(img, th, 1880 - th.width * 0.4, 170 + ah - th.height * 0.4 * 0.55, 0.4)
    save("gallery-8-app-themes", img)
    return made


if __name__ == "__main__":
    print(build(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])))
