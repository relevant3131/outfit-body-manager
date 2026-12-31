"""
glass.py - the look of the desktop app, the in-game menu's: dark purple glass with rounded corners, drawn with Pillow.

  Glass(scale)   makes every picture the window needs, at the screen's scale, and keeps the ones it made:
                 pane (a piece of glass), background, banner, icon, switch parts. No window code in here.

All sizes given to it are the app's own units (pixels at 100 % scaling).
"""
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ASSETS = Path(__file__).resolve().parent / "assets"
ICON_NAMES = ("hanger", "person", "body", "code", "paste", "share", "chat", "update", "gear", "search", "pin", "pencil", "copy",
              "trash", "list", "back", "right", "folder", "warn", "check", "book", "info", "pose", "clap", "theme", "plus",
              "join", "file", "import", "globe", "puzzle", "get")  # in the order they're on icons.png: white on nothing, 160 px a piece, 8 across; add new ones at the end
ICON_CELL, ICON_ACROSS = 160, 8

# Kinds of glass: the fill from top to bottom (three colours), the edge from top to bottom, the edge's width, and the light
# around it. Colours are (red, green, blue, how solid 0-255).
KINDS = {
    "glass": (((126, 92, 205, 102), (52, 28, 104, 133), (28, 12, 64, 168)),
              ((229, 219, 252, 242), (170, 140, 226, 185), (148, 122, 196, 215)), 1.8, None),
    "quiet": (((150, 118, 226, 56), (96, 64, 168, 56), (70, 42, 136, 66)),
              ((220, 206, 252, 170), (165, 134, 226, 110), (160, 132, 214, 145)), 1.4, None),
    "on": (((128, 82, 240, 255), (113, 64, 218, 255), (97, 55, 187, 255)),
           ((255, 255, 255, 240), (222, 206, 252, 242), (219, 204, 251, 242)), 2.2, (127, 73, 242, 150)),
    "warn": (((255, 196, 110, 77), (120, 66, 40, 115), (76, 34, 44, 158)),
             ((255, 226, 176, 255), (255, 190, 110, 166), (255, 190, 110, 217)), 1.4, None),
    "red": (((255, 120, 160, 51), (130, 40, 90, 61), (90, 24, 70, 82)),
            ((255, 190, 212, 179), (255, 130, 170, 102), (255, 130, 170, 140)), 1.4, None),
    "red_on": (((236, 72, 128, 255), (196, 38, 96, 255), (168, 26, 82, 255)),
               ((255, 226, 236, 255), (255, 150, 190, 255), (255, 178, 206, 255)), 2.0, (236, 72, 128, 140)),
    "field": (((17, 6, 40, 255), (20, 8, 46, 255), (24, 10, 54, 255)),
              ((120, 88, 190, 153), (130, 96, 205, 128), (190, 158, 250, 179)), 1.4, None),
    "field_on": (((20, 8, 46, 255), (24, 10, 54, 255), (28, 12, 62, 255)),
                 ((180, 140, 255, 255), (180, 140, 255, 255), (222, 200, 255, 255)), 2.0, None),
    "lit": (((165, 128, 250, 255), (138, 90, 244, 255), (120, 72, 226, 255)),
            ((255, 255, 255, 255), (232, 216, 255, 255), (255, 255, 255, 255)), 2.2, (170, 120, 255, 170)),
    "sheet": (((74, 48, 138, 255), (40, 20, 86, 255), (28, 12, 64, 255)),
              ((226, 204, 255, 255), (160, 122, 232, 200), (140, 100, 220, 230)), 1.6, None),
}
FIELD_BG = "#14082e"  # what a text box on "field" glass has behind its words
PAD = 14              # room around a pane's picture for its light and shadow


def _ramp(stops, t):
    a, b, c = stops
    x, y, k = (a, b, t * 2) if t < 0.5 else (b, c, t * 2 - 1)
    return tuple(p + (q - p) * k for p, q in zip(x, y))


def _over(top, under):
    """One see-through colour on another, both (r, g, b, 0-255)."""
    ta, ua = top[3] / 255, under[3] / 255
    a = ta + ua * (1 - ta)
    if a <= 0:
        return (0, 0, 0, 0)
    return tuple((t * ta + u * ua * (1 - ta)) / a for t, u in zip(top[:3], under[:3])) + (a * 255,)


def _column(colours):
    im = Image.new("RGBA", (1, len(colours)))
    im.putdata([tuple(int(round(v)) for v in c) for c in colours])
    return im


def _round_mask(w, h, r):
    """A white rounded rectangle on black, smooth corners."""
    m = Image.new("L", (w, h), 255)
    r = int(min(r, w / 2, h / 2))
    if r < 1:
        return m
    q = Image.new("L", (r * 4, r * 4), 0)
    ImageDraw.Draw(q).ellipse((0, 0, r * 8 - 1, r * 8 - 1), fill=255)
    q = q.resize((r, r), Image.LANCZOS)
    for x, y, turn in ((0, 0, None), (w - r, 0, Image.FLIP_LEFT_RIGHT), (0, h - r, Image.FLIP_TOP_BOTTOM), (w - r, h - r, Image.ROTATE_180)):
        m.paste(q.transpose(turn) if turn is not None else q, (x, y))
    return m


def _glows(w, h, base, spots):
    """Soft coloured lights on a dark colour. base: (top, bottom); spots: (x, y, size, colour, strength), all 0-1."""
    sw, sh = 96, max(24, round(96 * h / max(w, 1)))
    out = []
    long_side = max(w, h)
    for j in range(sh):
        for i in range(sw):
            x, y = (i + 0.5) / sw, (j + 0.5) / sh
            c = [p + (q - p) * y for p, q in zip(*base)]
            for sx, sy, size, col, k in spots:
                d = (((x - sx) * w) ** 2 + ((y - sy) * h) ** 2) ** 0.5 / (size * long_side)
                if d < 1:
                    f = k * (1 - d) * (1 - d) * (1 + 2 * d)
                    c = [p + (q - p) * f for p, q in zip(c, col)]
            out.append(tuple(int(v) for v in c))
    im = Image.new("RGB", (sw, sh))
    im.putdata(out)
    im = im.resize((w, h), Image.BICUBIC)
    grain = Image.effect_noise((w, h), 3).convert("RGB")  # without it the dark tones show as stripes
    return ImageChops.add(im, grain, 1, -128)


class Glass:
    def __init__(self, scale=1.0):
        self.s = scale
        self.made = {}
        self.icons = Image.open(ASSETS / "icons.png").getchannel("A")
        self.logo = Image.open(ASSETS / "logo.png").convert("RGBA")

    def px(self, v):
        return max(1, int(round(v * self.s)))

    def _keep(self, key, make):
        if key not in self.made:
            if len(self.made) > 400:  # sizes from before the window was resized
                self.made.clear()
            self.made[key] = make()
        return self.made[key]

    # ---- a piece of glass ----
    def pane(self, w, h, kind="glass", r=16):
        """RGBA, with PAD units of room on every side for its light."""
        return self._keep(("pane", round(w), round(h), kind, r), lambda: self._pane(self.px(w), self.px(h), kind, self.px(r)))

    def _pane(self, w, h, kind, r):
        s = self.s
        fill, edge, width, light = KINDS[kind]
        shiny = not kind.startswith("field")
        lip, foot = min(h * 0.42, 26 * s), 12 * s
        rows = []
        for y in range(h):
            c = _ramp(fill, y / max(1, h - 1))
            if shiny:
                soft = 0.5 if kind == "quiet" else 1
                if y < lip:  # the bright lip on top
                    t = y / lip
                    a = 56 - 38 * t / 0.35 if t < 0.35 else 18 * (1 - (t - 0.35) / 0.65)
                    c = _over((255, 255, 255, a * soft), c)
                if y > h - foot:  # light gathering at the bottom
                    c = _over((200, 150, 255, 51 * soft * (y - h + foot) / foot), c)
            rows.append(c)
        body = _column(rows).resize((w, h))
        if shiny and not light and w > 90 * s:  # two slanted reflections
            band = Image.new("L", (w * 2, h * 2), 0)
            d = ImageDraw.Draw(band)
            a, soft = w * 0.24, 0.5 if kind == "quiet" else 1
            for off, wide, k in ((0, min(46 * s, w * 0.1), 0.06), (min(62 * s, w * 0.15), min(16 * s, w * 0.04), 0.055)):
                x = a + off
                d.polygon([((x + h * 0.45) * 2, 0), ((x + wide + h * 0.45) * 2, 0), ((x + wide - h * 0.12) * 2, h * 2), ((x - h * 0.12) * 2, h * 2)],
                          fill=int(255 * k * soft))
            shine = Image.new("RGBA", (w, h), (255, 255, 255, 0))
            shine.putalpha(band.reduce(2))
            body = Image.alpha_composite(body, shine)
        mask = _round_mask(w, h, r)
        rim = mask.copy()
        n = max(1, int(round(width * s)))
        if w > 2 * n + 2 and h > 2 * n + 2:
            rim.paste(0, (n, n, w - n, h - n), _round_mask(w - 2 * n, h - 2 * n, max(1, r - n)))
        line = _column([_ramp(edge, y / max(1, h - 1)) for y in range(h)]).resize((w, h))
        line.putalpha(ImageChops.multiply(line.getchannel("A"), rim))
        body.putalpha(ImageChops.multiply(body.getchannel("A"), mask))
        body = Image.alpha_composite(body, line)
        p = self.px(PAD)
        out = Image.new("RGBA", (w + 2 * p, h + 2 * p), (0, 0, 0, 0))
        if shiny:  # its light when it's the one you're on, else a soft shadow
            col = light or (4, 0, 16, 120)
            small = Image.new("L", (out.width // 4 + 1, out.height // 4 + 1), 0)
            dy = 0 if light else p // 5
            small.paste(col[3], ((p + 1) // 4, (p + dy) // 4, (p + w) // 4, (p + h + dy) // 4))
            blur = small.filter(ImageFilter.GaussianBlur(p / 10)).resize(out.size, Image.BICUBIC)
            inside = Image.new("L", out.size, 0)
            inside.paste(mask, (p, p))
            glow = Image.new("RGBA", out.size, col[:3] + (0,))
            glow.putalpha(ImageChops.subtract(blur, inside))  # never behind the glass itself: that would darken it
            out = glow
        out.alpha_composite(body, (p, p))
        return out

    # ---- the window ----
    def background(self, w, h):
        return self._keep(("bg", w, h), lambda: _glows(w, h, ((26, 6, 56), (12, 2, 32)), (
            (0.06, 0.10, 0.62, (126, 28, 174), 0.46), (0.95, 0.30, 0.56, (58, 42, 168), 0.42), (0.20, 0.96, 0.58, (116, 26, 160), 0.40),
            (0.86, 1.0, 0.5, (70, 42, 180), 0.34), (0.55, 0.5, 0.42, (100, 34, 172), 0.20))))

    def banner(self, w, h):
        """The band with the SolaceVI logo; its words are the window's own text."""
        def make():
            W, H = self.px(w), self.px(h)
            im = _glows(W, H, ((34, 6, 70), (24, 4, 54)), ((0.5, 0.62, 0.5, (150, 44, 206), 0.62), (0.0, 0.1, 0.35, (112, 24, 160), 0.5),
                                                            (1.0, 0.8, 0.4, (52, 42, 160), 0.6))).convert("RGBA")
            words = self.px(33)  # a line of words above and below the logo
            room = max(1, H - 2 * words)
            k = min(room * 1.2 / self.logo.height, W * 0.62 / self.logo.width)
            logo = self.logo.resize((max(1, round(self.logo.width * k)), max(1, round(self.logo.height * k))), Image.LANCZOS)
            im.alpha_composite(logo, ((W - logo.width) // 2, max(0, (H - logo.height) // 2)))
            lip = self.px(22)
            top = _column([(255, 255, 255, 46 * (1 - y / lip)) for y in range(lip)]).resize((W, lip))
            im.alpha_composite(top)
            r, n = self.px(18), self.px(1.8)
            mask = _round_mask(W, H, r)
            rim = mask.copy()
            rim.paste(0, (n, n, W - n, H - n), _round_mask(W - 2 * n, H - 2 * n, r - n))
            edge = _column([_ramp(KINDS["glass"][1], y / (H - 1)) for y in range(H)]).resize((W, H))
            edge.putalpha(ImageChops.multiply(edge.getchannel("A"), rim))
            im.putalpha(mask)
            return Image.alpha_composite(im, edge)
        return self._keep(("banner", round(w), round(h)), make)

    def icon(self, name, size, colour=(255, 255, 255)):
        def make():
            i = ICON_NAMES.index(name)
            x, y = (i % ICON_ACROSS) * ICON_CELL, (i // ICON_ACROSS) * ICON_CELL
            n = self.px(size)
            im = Image.new("RGBA", (n, n), tuple(colour) + (0,))
            im.putalpha(self.icons.crop((x, y, x + ICON_CELL, y + ICON_CELL)).resize((n, n), Image.LANCZOS))
            return im
        return self._keep(("icon", name, size, tuple(colour)), make)

    def switch(self, t):
        """The track of an on/off switch, t from 0 (off) to 1 (on)."""
        def make():
            w, h = self.px(54), self.px(30)
            off, on = (17, 8, 38, 190), (127, 73, 242, 255)
            rows = [tuple(p + (q - p) * t for p, q in zip(off, _over((255, 255, 255, 50 * (1 - y / h)), on))) for y in range(h)]
            im = _column(rows).resize((w, h))
            m = _round_mask(w, h, h / 2)
            n = self.px(1.4)
            rim = m.copy()
            rim.paste(0, (n, n, w - n, h - n), _round_mask(w - 2 * n, h - 2 * n, h / 2 - n))
            im.putalpha(ImageChops.multiply(im.getchannel("A"), m))
            line = Image.new("RGBA", (w, h), (226, 204, 255, 0))
            line.putalpha(rim.point(lambda v: int(v * (0.65 + 0.35 * t))))
            return Image.alpha_composite(im, line)
        return self._keep(("switch", round(t, 2)), make)

    def dot(self, size, colour):
        def make():
            n = self.px(size)
            im = Image.new("RGBA", (n, n), tuple(colour) + (0,))
            im.putalpha(_round_mask(n, n, n / 2))
            return im
        return self._keep(("dot", size, tuple(colour)), make)

    def veil(self, w, h):
        """Over the page while a question is open."""
        return self._keep(("veil", w, h), lambda: Image.new("RGBA", (w, h), (10, 2, 28, 178)))

    def steps(self, w, h, a, b, r, n=4):
        """n pictures that turn glass a into glass b."""
        def make():
            x, y = self.pane(w, h, a, r), self.pane(w, h, b, r)
            return [x] + [Image.blend(x, y, i / (n - 1)) for i in range(1, n - 1)] + [y]
        return self._keep(("steps", round(w), round(h), a, b, r), make)
