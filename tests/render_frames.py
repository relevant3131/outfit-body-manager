"""Draws frames recorded by Kerosene's simulator (R rect, T text, P polygon, L line) to PNG pictures.
Usage: python render_frames.py <frame.txt> <out.png> [left top right bottom]   (pixels of a 1920x1080 frame)"""
import sys
from PIL import Image, ImageDraw, ImageFont

W, H = 1920, 1080
FONTS = ['/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 'C:/Windows/Fonts/segoeui.ttf']


def font(px):
    for f in FONTS:
        try:
            return ImageFont.truetype(f, px)
        except OSError:
            pass
    return ImageFont.load_default()


def rgba(c):
    return ((c >> 24) & 255, (c >> 16) & 255, (c >> 8) & 255, c & 255)


def render(src, dst, crop):
    img = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(img)
    for y in range(H):  # a stand-in for the game behind the menu
        t = y / H
        d.line([(0, y), (W, y)], fill=(int(70 * (1 - t) + 25 * t), int(110 * (1 - t) + 40 * t), int(150 * (1 - t) + 70 * t), 255))
    for line in open(src, encoding='utf-8', errors='replace'):
        p = line.rstrip('\n').split(' ')
        ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        o = ImageDraw.Draw(ov)
        if p[0] == 'R':
            x, y, w, h = [float(v) for v in p[1:5]]
            o.rectangle([x * W, y * H, (x + w) * W - 1, (y + h) * H - 1], fill=rgba(int(p[5], 16)))
        elif p[0] == 'P':
            n = int(p[2])
            xy = [float(v) for v in p[3:3 + 2 * n]]
            o.polygon([(xy[i] * W, xy[i + 1] * H) for i in range(0, 2 * n, 2)], fill=rgba(int(p[1], 16)))
        elif p[0] == 'L':
            x0, y0, x1, y1, w = [float(v) for v in p[1:6]]
            o.line([(x0 * W, y0 * H), (x1 * W, y1 * H)], fill=rgba(int(p[6], 16)), width=max(1, round(w * H)))
        elif p[0] == 'T':
            x, y, size = [float(v) for v in p[1:4]]
            c, a, s = int(p[4], 16), int(p[5]), ' '.join(p[6:])
            px = max(6, int(size * H))
            o.text((x * W, y * H + 1.079 * px), s, font=font(int(px * 0.93)), fill=rgba(c), anchor=['ls', 'ms', 'rs'][a])
        else:
            continue
        img = Image.alpha_composite(img, ov)
    img.crop(crop).convert('RGB').save(dst)


if __name__ == '__main__':
    crop = tuple(int(v) for v in sys.argv[3:7]) if len(sys.argv) >= 7 else (0, 0, W, H)
    render(sys.argv[1], sys.argv[2], crop)
