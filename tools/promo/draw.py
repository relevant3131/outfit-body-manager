"""Panels of the menu, drawn from the frames tests/menu keeps (SVI_TEST_FRAMES), onto any picture, at any size."""
import json, sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / 'menu' / 'assets'
OWN = {100: 'Sora-Medium.ttf', 101: 'Sora-Bold.ttf', 102: 'Onest-Medium.ttf', 103: 'Onest-Bold.ttf'}
_f = {}
def font(k, px):
    key = (k, max(6, round(px)))
    if key not in _f: _f[key] = ImageFont.truetype(str(ASSETS / OWN.get(k, 'Sora-Medium.ttf')), key[1])
    return _f[key]
def rgba(c): return ((c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255)

def bounds(calls):
    """What the panel covers (in 1920x1080), from its rounded panes."""
    xs = [(min(d['p'][::2]) * 1920, min(d['p'][1::2]) * 1080, max(d['p'][::2]) * 1920, max(d['p'][1::2]) * 1080) for d in calls if d['k'] == 'poly' and max(d['p'][::2]) - min(d['p'][::2]) > .05]
    xs += [(d['x'] * 1920, d['y'] * 1080, (d['x'] + d['w']) * 1920, (d['y'] + d['h']) * 1080) for d in calls if d['k'] == 'grad' and d['w'] > .02]
    return min(b[0] for b in xs), min(b[1] for b in xs), max(b[2] for b in xs), max(b[3] for b in xs)

def load(path, keep=(0, 612), swap=None):
    out = []
    for line in Path(path).read_text().splitlines():
        d = json.loads(line)
        x = d['p'][0] if 'p' in d else d['x']
        if not keep[0] <= x * 1920 < keep[1]: continue
        if d['k'] == 'text' and swap:
            for a, b in swap.items(): d['t'] = d['t'].replace(a, b)
        out.append(d)
    return out

def panel(img, calls, x, y, s=1.0, shadow=True):
    """The panel with its top left corner at x, y; s = its size against a 1080p screen. Gives back its right and bottom edge."""
    b = bounds(calls)
    W, H, ox, oy = 1920 * s, 1080 * s, x - b[0] * s, y - b[1] * s
    game = img.copy()
    if shadow:
        sh = Image.new('L', img.size, 0); q = ImageDraw.Draw(sh)
        for d in calls:
            if d['k'] == 'poly' and max(d['p'][::2]) - min(d['p'][::2]) > .05: q.polygon([(ox + a * W, oy + b_ * H + 10 * s) for a, b_ in zip(d['p'][::2], d['p'][1::2])], fill=150)
            if d['k'] == 'grad' and d.get('line', 0) == 0 and d['w'] > .02:
                q.rounded_rectangle((ox + d['x'] * W, oy + d['y'] * H + 14 * s, ox + (d['x'] + d['w']) * W, oy + (d['y'] + d['h']) * H + 14 * s), d.get('r', 0) * H, fill=190)
        k = 6
        sh = sh.resize((img.width // k, img.height // k)).filter(ImageFilter.GaussianBlur(26 * s / k)).resize(img.size, Image.BICUBIC)
        dark = Image.new('RGBA', img.size, (6, 0, 18, 255)); dark.putalpha(sh)
        img.alpha_composite(dark)
    soft = None
    for d in calls:
        k = d['k']
        if k in ('rect', 'img', 'grad', 'blur'):
            X, Y = ox + d['x'] * W, oy + d['y'] * H
            box = [X, Y, max(X, X + d['w'] * W - 1), max(Y, Y + d['h'] * H - 1)]
        elif k in ('poly', 'line'):
            xs, ys = [ox + v * W for v in d['p'][::2]], [oy + v * H for v in d['p'][1::2]]
            box = [min(xs), min(ys), max(xs), max(ys)]
        else:
            f = font(d['f'], d['s'] * H * 4)
            X, Y = ox + d['x'] * W, oy + d['y'] * H
            tw = f.getlength(d['t']) / 4
            X -= tw / 2 if d['a'] == 1 else tw if d['a'] == 2 else 0
            box = [X, Y, X + tw, Y + d['s'] * H * 1.3]
        x0, y0 = max(0, int(box[0]) - 6), max(0, int(box[1]) - 6)
        x1, y1 = min(img.width, int(box[2]) + 8), min(img.height, int(box[3]) + 8)
        if x1 <= x0 or y1 <= y0: continue
        up = 4 if k in ('text', 'line', 'poly') else 1
        L = Image.new('RGBA', ((x1 - x0) * up, (y1 - y0) * up), (0, 0, 0, 0)); g = ImageDraw.Draw(L)
        if k == 'rect': g.rectangle([round(box[0]) - x0, round(box[1]) - y0, round(box[2]) - x0, round(box[3]) - y0], fill=rgba(d['c']))
        elif k == 'img':
            pic = Image.open(ASSETS / 'banner.jpg').convert('RGBA')
            a, b_, w, h = d['s']
            part = pic.crop((int(a), int(b_), int(a + w), int(b_ + h))).resize((max(1, round(d['w'] * W)), max(1, round(d['h'] * H))), Image.LANCZOS)
            part.putalpha(int(255 * d['al'])); L.paste(part, (round(box[0]) - x0, round(box[1]) - y0))
        elif k == 'grad':
            a, c = rgba(d['c']), rgba(d['c2'])
            gx, gy, gw, gh = box[0] - x0, box[1] - y0, d['w'] * W, d['h'] * H
            n = L.width if d['across'] else L.height
            at = [min(1, max(0, (i + .5 - (gx if d['across'] else gy)) / max(1e-6, gw if d['across'] else gh))) for i in range(n)]
            st = Image.new('RGBA', (n, 1) if d['across'] else (1, n))
            st.putdata([tuple(int(p + (r - p) * t + .5) for p, r in zip(a, c)) for t in at])
            q, r, line = 3, d.get('r', 0) * H, d.get('line', 0) * H
            m = Image.new('L', (L.width * q, L.height * q), 0); g = ImageDraw.Draw(m)
            g.rounded_rectangle([gx * q, gy * q, max(gx * q, (gx + gw) * q - 1), max(gy * q, (gy + gh) * q - 1)], r * q, fill=255)
            if line > 0 and min(gw, gh) > 2 * line:
                g.rounded_rectangle([(gx + line) * q, (gy + line) * q, (gx + gw - line) * q - 1, (gy + gh - line) * q - 1], max(0, r - line) * q, fill=0)
            st = st.resize(L.size); st.putalpha(ImageChops.multiply(st.getchannel('A'), m.resize(L.size, Image.BOX))); L = st
        elif k == 'blur':
            bx = (round(box[0]), round(box[1]), round(box[2]) + 1, round(box[3]) + 1)
            soft = soft or game.filter(ImageFilter.GaussianBlur(d['st'] * H / 3))
            L.paste(soft.crop(bx), (bx[0] - x0, bx[1] - y0))
        elif k == 'poly': g.polygon([((a - x0) * up, (c - y0) * up) for a, c in zip(xs, ys)], fill=rgba(d['c']))
        elif k == 'line': g.line([((a - x0) * up, (c - y0) * up) for a, c in zip(xs, ys)], fill=rgba(d['c']), width=max(1, round(d['w'] * H * up)))
        else: g.text(((X - x0) * up, (Y - y0) * up), d['t'], font=f, fill=rgba(d['c']))
        if up > 1: L = L.resize((x1 - x0, y1 - y0), Image.LANCZOS)
        img.alpha_composite(L, (x0, y0))
    return x + (b[2] - b[0]) * s, y + (b[3] - b[1]) * s
