"""
SolaceVI - the cover for the mod sites: every big feature on one picture, beside the menu's real Home (tests/menu's m-home frame), over
drawn artwork. No game pictures.

    python3 tools/promo/make_cover.py FRAMES OUT.jpg [height]      1920 wide; 1080 for the mod sites, 960 for GitHub's social preview
"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image, ImageDraw, ImageFilter
from scene import scene
from draw import load, panel, bounds, font

F, OUT, H = Path(sys.argv[1]), Path(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 1080
W, L, GAP = 1920, 60, 16
ROOT = Path(__file__).resolve().parents[2]
ICONS = Image.open(ROOT / 'app/assets/icons.png').getchannel('A')
AT = dict(hanger=0, body=2, share=5, sliders=8, two=12, pose=22, clap=23, globe=29)
WHITE, SOFT, LINE = (255, 255, 255), (222, 206, 248), (214, 170, 255)

img = scene(W, H, seed=52, sun=.70)
v = Image.new('L', (W, 1)); v.putdata([int(200 * max(0, 1 - (x / 1500) ** 2.2)) for x in range(W)])
d = Image.new('RGBA', (W, H), (12, 3, 32, 255)); d.putalpha(v.resize((W, H))); img.alpha_composite(d)
back = img.filter(ImageFilter.GaussianBlur(14))

def glass(x, y, w, h, r=24, top=(150, 92, 255, 120), end=(70, 26, 140, 120), edge=2.5):
    """A pane like the menu's: what's behind it blurred, a tint from top to bottom, a bright edge."""
    q = 3
    m = Image.new('L', (w * q, h * q), 0); ImageDraw.Draw(m).rounded_rectangle((0, 0, w * q - 1, h * q - 1), r * q, fill=255); m = m.resize((w, h), Image.LANCZOS)
    p = back.crop((x, y, x + w, y + h)).convert('RGBA'); t = Image.new('RGBA', (1, h))
    t.putdata([tuple(int(a + (b - a) * i / h) for a, b in zip(top, end)) for i in range(h)]); p.alpha_composite(Image.new('RGBA', (w, h), (24, 8, 54, 130))); p.alpha_composite(t.resize((w, h)))
    s = Image.new('RGBA', (w, h), (0, 0, 0, 0)); g = ImageDraw.Draw(s)
    for a, b in ((.52, .16), (.74, .05)): g.polygon([(w * a, 0), (w * (a + b), 0), (w * (a + b) - h * .55, h), (w * a - h * .55, h)], fill=(255, 255, 255, 13))
    p.alpha_composite(s); sh = Image.new('L', (W, H), 0); ImageDraw.Draw(sh).rounded_rectangle((x, y + 8, x + w, y + h + 8), r, fill=120)
    dark = Image.new('RGBA', (W, H), (5, 0, 16, 255)); dark.putalpha(sh.filter(ImageFilter.GaussianBlur(12))); img.alpha_composite(dark); img.paste(p, (x, y), m)
    e = Image.new('L', (w * q, h * q), 0); g = ImageDraw.Draw(e); g.rounded_rectangle((0, 0, w * q - 1, h * q - 1), r * q, fill=255); k = edge * q; g.rounded_rectangle((k, k, w * q - 1 - k, h * q - 1 - k), r * q - k, fill=0)
    c = Image.new('RGBA', (1, h)); c.putdata([(255 - int(60 * i / h), 236 - int(90 * i / h), 255, 235 - int(70 * i / h)) for i in range(h)]); c = c.resize((w, h)); e = e.resize((w, h), Image.LANCZOS)
    c.putalpha(Image.composite(c.getchannel('A'), Image.new('L', (w, h), 0), e)); img.alpha_composite(c, (x, y))

def lines(size, strokes, wide, dots=()):
    """Round-ended strokes (0..1) as a mask."""
    n = size * 4; m = Image.new('L', (n, n), 0); g = ImageDraw.Draw(m); r = wide * n / 2
    for s in strokes:
        s = [(a * n, b * n) for a, b in s]; g.line(s, fill=255, width=round(r * 2), joint='curve')
        for a, b in s: g.ellipse((a - r, b - r, a + r, b + r), fill=255)
    for a, b, q in dots: g.ellipse(((a - q) * n, (b - q) * n, (a + q) * n, (b + q) * n), fill=255)
    return m.resize((size, size), Image.LANCZOS)

def icon(name, x, y, n, colour=WHITE, glow=True):
    if name in AT: i = AT[name]; m = ICONS.crop((i % 8 * 160, i // 8 * 160, i % 8 * 160 + 160, i // 8 * 160 + 160)).resize((n, n), Image.LANCZOS)
    elif name == 'swap': m = lines(n, [[(.12, .34), (.86, .34)], [(.68, .16), (.86, .34), (.68, .52)][:3], [(.88, .70), (.14, .70)], [(.32, .52), (.14, .70), (.32, .88)]], .075)
    elif name == 'walk': m = lines(n, [[(.52, .34), (.46, .60)], [(.46, .60), (.62, .76), (.62, .94)], [(.46, .60), (.36, .78), (.20, .92)], [(.52, .36), (.34, .44), (.28, .60)], [(.52, .36), (.66, .50), (.80, .50)]], .075, [(.56, .16, .10)])
    elif name == 'snow':
        import math
        s = []
        for k in range(6):
            a = math.pi / 3 * k + math.pi / 6; c, e = math.cos(a), math.sin(a); s.append([(.5, .5), (.5 + .42 * c, .5 + .42 * e)])
            for t in (-.75, .75): s.append([(.5 + .27 * c, .5 + .27 * e), (.5 + .27 * c + .13 * math.cos(a + t), .5 + .27 * e + .13 * math.sin(a + t))])
        m = lines(n, s, .06)
    if glow:
        b = Image.new('L', (n + 60, n + 60), 0); b.paste(m, (30, 30)); b = b.filter(ImageFilter.GaussianBlur(9)).point(lambda a: min(255, int(a * 1.1)))
        g = Image.new('RGBA', b.size, (190, 90, 255, 255)); g.putalpha(b); img.alpha_composite(g, (max(0, x - 30), max(0, y - 30)))
    c = Image.new('RGBA', (n, n), colour + (255,)); c.putalpha(m); img.alpha_composite(c, (x, y))

def say(x, y, t, k, px, colour=WHITE, anchor='lm'): ImageDraw.Draw(img).text((x, y), t, font=font(k, px), fill=colour, anchor=anchor)
def long(t, k, px): return font(k, px).getlength(t)

# the menu, on the right
c = load(F / 'm-home.jsonl'); b = bounds(c); s = min((H - 96) / (b[3] - b[1]), 575 / (b[2] - b[0]))
mw, mh = (b[2] - b[0]) * s, (b[3] - b[1]) * s; mx = W - L - mw
R = round(mx - 44)

# the name
low = H < 1000
logo = Image.open(Path(__file__).resolve().parent / 'wordmark.png').convert('RGBA'); logo = logo.crop(logo.getchannel('A').point(lambda a: 255 * (a > 90)).getbbox()); lw = 440 if low else 500; logo = logo.resize((lw, round(logo.height * lw / logo.width)), Image.LANCZOS)
top = 34 if low else 44; img.alpha_composite(logo, (L, top)); mid = top + logo.height // 2
tx = L + lw + 48; say(tx, mid - 26, 'Free mod menu', 101, 46); say(tx, mid + 28, 'for GTA VI story mode', 100, 32, SOFT)

# the friend, first and largest
y = top + logo.height + (14 if low else 22); fh = 170 if low else 200
glass(L, y, R - L, fh, 30, (214, 92, 255, 190), (104, 40, 214, 180), 3.5)
n = fh - 44; px = L + 34; py = y + 22
def pals():  # two people walking hand in hand, in the icons' own round line
    one = [[(.30, .33), (.29, .60)], [(.29, .60), (.40, .76), (.38, .95)], [(.29, .60), (.21, .78), (.10, .93)], [(.30, .36), (.18, .48), (.14, .62)], [(.30, .36), (.42, .50), (.52, .58)]]
    two = [[(.76, .35), (.75, .61)], [(.75, .61), (.86, .77), (.84, .95)], [(.75, .61), (.66, .78), (.56, .93)], [(.76, .38), (.63, .50), (.52, .58)], [(.76, .38), (.87, .50), (.93, .60)]]
    return lines(n, one + two, .058, [(.315, .17, .085), (.775, .19, .085)])
m = pals(); b2 = Image.new('L', (n + 80, n + 80), 0); b2.paste(m, (40, 40)); g = Image.new('RGBA', b2.size, (255, 170, 255, 255)); g.putalpha(b2.filter(ImageFilter.GaussianBlur(12))); img.alpha_composite(g, (px - 40, py - 40))
q = Image.new('RGBA', (n, n), WHITE + (255,)); q.putalpha(m); img.alpha_composite(q, (px, py))
fx = px + n + 34; t = 'Make any ped your friend'; size = 70
while long(t, 101, size) > R - 36 - fx: size -= 1
say(fx, y + fh * .36, t, 101, size); say(fx, y + fh * .70, 'They walk with you, ride with you and help in a fight', 100, 31, (246, 232, 255))
pw = round(long('EARLY BETA', 101, 19)) + 30; ov = Image.new('RGBA', (W, H), (0, 0, 0, 0)); ImageDraw.Draw(ov).rounded_rectangle((R - 24 - pw, y - 15, R - 24, y + 19), 17, fill=(38, 10, 78, 255), outline=(240, 200, 255, 255), width=2); img.alpha_composite(ov); say(R - 24 - pw / 2, y + 2, 'EARLY BETA', 101, 19, anchor='mm')

# the rest, biggest first
T = [('swap', 'Become anyone', 'Face, body, outfit or all'), ('hanger', 'Wear anything', 'Every piece, all free'), ('two', 'Two looks each', 'Jason, Lucia and their peds'),
     ('pose', 'Emote wheel', 'Dances on one button'), ('walk', 'Walking styles', 'Walk like anyone'), ('share', 'Share with a code', 'New Windows app'),
     ('clap', 'Pose and direct', 'Build your own scenes'), ('snow', 'Snow and storms', 'Any weather you like'), ('globe', '6 languages', 'EN DE ES FR FI RU')]
y += fh + (16 if low else 20); foot = 62 if low else 70; bottom = H - (30 if low else 40)
w = (R - L - 2 * GAP) // 3; h = (bottom - foot - GAP - y - 2 * GAP) // 3
n1 = 54; room = w - 22 - n1 - 20 - 20; sz, s2 = 36, 22  # one size for all of them
while max(long(a, 101, sz) for _, a, _ in T) > room: sz -= .5
while max(long(b, 100, s2) for _, _, b in T) > room: s2 -= .5
for i, (ic, a, b1) in enumerate(T):
    x0, y0 = L + (w + GAP) * (i % 3), y + (h + GAP) * (i // 3); glass(x0, y0, w, h)
    icon(ic, x0 + 22, y0 + (h - n1) // 2, n1)
    say(x0 + 22 + n1 + 20, y0 + h * .36, a, 101, sz)
    say(x0 + 22 + n1 + 20, y0 + h * .70, b1, 100, s2, SOFT)
y = bottom - foot; glass(L, y, R - L, foot, foot // 2, (120, 70, 220, 110), (60, 22, 120, 110), 2)
M = ['Body sliders', 'Hair, makeup, tattoos', 'Lock Controls', '30-step undo', 'Your colors']; sz = 27
while sum(long(a, 101, sz) for a in M) + 44 * (len(M) - 1) > R - L - 70: sz -= .5
at = L + (R - L - sum(long(a, 101, sz) for a in M) - 44 * (len(M) - 1)) / 2
for i, a in enumerate(M):
    say(at, y + foot / 2, a, 101, sz, (240, 228, 255)); at += long(a, 101, sz)
    if i < len(M) - 1: ImageDraw.Draw(img).ellipse((at + 18, y + foot / 2 - 4, at + 26, y + foot / 2 + 4), fill=(206, 120, 255)); at += 44
panel(img, c, mx, (H - mh) / 2, s)
img.convert('RGB').save(OUT, quality=92, subsampling=0, optimize=True); print(OUT, img.size)
