"""The drawn night behind the menu on the page's pictures: SolaceVI's own purple (no game picture)."""
import math, random
from PIL import Image, ImageDraw, ImageFilter
import numpy as np

def lerp(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

def scene(W, H, seed=1, sun=0.72, glow=1.0):
    r = random.Random(seed)
    hz = int(H * 0.70)
    stops = [(0, (9, 4, 24)), (0.35, (30, 10, 66)), (0.55, (74, 22, 128)), (0.66, (150, 48, 176)), (0.70, (226, 110, 200))]
    ys = np.arange(H) / H
    col = np.zeros((H, 3))
    for i, y in enumerate(ys):
        y = min(y, 0.70)
        for (a, ca), (b, cb) in zip(stops, stops[1:]):
            if a <= y <= b: col[i] = lerp(ca, cb, (y - a) / (b - a)); break
    img = Image.fromarray(np.repeat(col[:, None, :], W, 1).astype('uint8')).convert('RGBA')
    d = ImageDraw.Draw(img, 'RGBA')
    for _ in range(int(W / 9)):
        x, y = r.random() * W, r.random() ** 1.5 * hz * 0.75
        s = r.choice((1, 1, 1.4, 2)) * H / 1080
        d.ellipse((x - s, y - s, x + s, y + s), fill=(235, 220, 255, r.randint(40, 170)))
    sx, sr = W * sun, H * 0.23
    g = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(g).ellipse((sx - sr * 2, hz - sr * 2.5, sx + sr * 2, hz + sr * 1.2), fill=(206, 84, 255, int(120 * glow)))
    img.alpha_composite(g.resize((W // 8, H // 8)).filter(ImageFilter.GaussianBlur(H / 60)).resize((W, H), Image.BICUBIC))
    S = Image.new('RGBA', (int(sr * 2) * 2,) * 2, (0, 0, 0, 0)); n = S.width
    ga = np.zeros((n, n, 4), 'uint8')
    for i in range(n): ga[i, :] = (*[int(v) for v in lerp((250, 214, 255), (190, 70, 255), i / n)], 255)
    m = Image.new('L', (n, n), 0); ImageDraw.Draw(m).ellipse((0, 0, n - 1, n - 1), fill=255)
    disc = Image.fromarray(ga); disc.putalpha(m)
    img.alpha_composite(disc.resize((n // 2, n // 2), Image.LANCZOS), (int(sx - sr), int(hz - sr * 1.55)))
    # skyline, two rows
    for row, (tone, hmin, hmax, win) in enumerate((((58, 22, 104), .10, .30, 40), ((24, 9, 50), .05, .23, 150))):
        L = Image.new('RGBA', (W, H), (0, 0, 0, 0)); q = ImageDraw.Draw(L)
        x = -20
        while x < W:
            w = r.uniform(.035, .075) * W; h = r.uniform(hmin, hmax) * H
            top = hz - h
            q.rectangle((x, top, x + w, hz + 2), fill=tone + (255,))
            if r.random() < .3: q.rectangle((x + w * .3, top - h * .08, x + w * .62, top), fill=tone + (255,))
            if r.random() < .25: q.line((x + w * .5, top - h * .2, x + w * .5, top), fill=tone + (255,), width=max(1, int(H / 540)))
            c = H * .0085; yy = top + c * 1.6
            while yy < hz - c * 2:
                xx = x + c * 1.4
                while xx < x + w - c * 2:
                    if r.random() < .42: q.rectangle((xx, yy, xx + c, yy + c * 1.25), fill=r.choice(((255, 196, 140), (190, 150, 255), (140, 190, 255), (255, 150, 220))) + (win if r.random() < .7 else win // 2,))
                    xx += c * 2.3
                yy += c * 2.7
            if row and r.random() < .5: q.line((x, top, x + w, top), fill=r.choice(((214, 90, 255), (120, 150, 255), (255, 110, 210))) + (230,), width=max(2, int(H / 400)))
            x += w + r.uniform(0, .012) * W
        img.alpha_composite(L)
    # water: the picture above, turned over, dimmed and stretched sideways a little
    up = img.crop((0, 2 * hz - H, W, hz)).transpose(Image.FLIP_TOP_BOTTOM).filter(ImageFilter.GaussianBlur(H / 200))
    a = np.asarray(up.convert('RGB')).astype(float)
    for i in range(a.shape[0]):
        a[i] = np.roll(a[i], int(math.sin(i * .11 * 1080 / H) * (1 + i * .012)), axis=0)
    k = np.linspace(.62, .22, a.shape[0])[:, None, None]
    a = a * k + np.array((10, 4, 26)) * (1 - k)
    img.paste(Image.fromarray(a.astype('uint8')), (0, hz))
    # palms
    P = Image.new('RGBA', (W, H), (0, 0, 0, 0)); q = ImageDraw.Draw(P)
    def palm(x, by, h, lean, s):
        rr = random.Random(s); L, R = [], []
        for i in range(40):
            t = i / 39; cx = x + lean * h * t ** 1.7; cy = by - h * t; w = h * (.017 * (1 - t) + .008)
            L.append((cx - w, cy)); R.append((cx + w, cy))
        q.polygon(L + R[::-1], fill=(10, 3, 24, 255))
        for k in range(12):
            an = -math.pi / 2 + (k - 5.5) * .34 + rr.uniform(-.08, .08); ln = h * rr.uniform(.33, .44); A, B = [], []
            for i in range(26):
                t = i / 25; dr = .75 * t * t * ln * (.35 + abs(math.cos(an)))
                px, py = cx + math.cos(an) * ln * t, cy + math.sin(an) * ln * t + dr
                w = h * .028 * math.sin(math.pi * min(1, t * .98 + .02)) + .5
                ta = math.atan2(math.sin(an) * ln + 1.5 * t * ln * (.35 + abs(math.cos(an))), math.cos(an) * ln); nx, ny = -math.sin(ta), math.cos(ta)
                if ny < 0: nx, ny = -nx, -ny
                A.append((px - nx * w * .4, py - ny * w * .4)); v = w * (1.25 if i % 2 else .55); B.append((px + nx * v, py + ny * v))
            q.polygon(A + B[::-1], fill=(10, 3, 24, 255))
    palm(W * .965, H * 1.04, H * .80, -.10, seed); palm(W * .90, H * 1.05, H * .56, .10, seed + 1)
    palm(W * .02, H * 1.04, H * .66, .10, seed + 2)
    img.alpha_composite(P)
    return img
if __name__ == '__main__':
    scene(1920, 1080).convert('RGB').save('/tmp/p/scene.jpg', quality=90)
