"""The setup wizard's own pictures, from the banner and the icon: the tall one on its first and last page, the small one at the top of the
others. One of each for every Windows scaling, so none is enlarged; the letters are only ever made smaller, never stretched or cut.

Usage: python3 tools/promo/make_setup_pictures.py BANNER.png ICON.png installer/look
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

TALL = {100: (164, 314), 125: (205, 392), 150: (246, 471), 175: (287, 549), 200: (328, 628), 250: (410, 785)}
SMALL = {100: 58, 125: 73, 150: 87, 175: 102, 200: 116, 250: 145}


def tall(banner, w, h):
    k = 2  # drawn at twice the size, then made smaller
    W, H = w * k, h * k
    # the whole name with everything above and below it, across the panel; beyond that its top and bottom rows go on, out of focus
    name = banner.crop((170, 0, 1510, banner.height))
    name = name.resize((W, round(name.height * W / name.width)), Image.LANCZOS)
    y = round(H * 0.42 - name.height / 2)
    back = Image.new("RGB", (W, H))
    back.paste(name.crop((0, 0, W, 8)).resize((W, y + 20)), (0, 0))
    back.paste(name.crop((0, name.height - 8, W, name.height)).resize((W, H - y - name.height + 20)), (0, y + name.height - 20))
    back = back.filter(ImageFilter.GaussianBlur(W / 12))
    fade = Image.new("L", name.size, 0)
    m = name.height // 9
    ImageDraw.Draw(fade).rectangle((-W, m, 2 * W, name.height - m), fill=255)
    back.paste(name, (0, y), fade.filter(ImageFilter.GaussianBlur(m / 2.2)))
    return back.resize((w, h), Image.LANCZOS)


def small(icon, n):
    page = Image.new("RGBA", icon.size, (255, 255, 255, 255))  # the wizard's white strip shows around its round corners
    return Image.alpha_composite(page, icon).convert("RGB").resize((n, n), Image.LANCZOS)


def main():
    banner, icon, out = Image.open(sys.argv[1]).convert("RGB"), Image.open(sys.argv[2]).convert("RGBA"), Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    for z, (w, h) in TALL.items():
        tall(banner, w, h).save(out / f"tall-{z}.bmp")
    for z, n in SMALL.items():
        small(icon, n).save(out / f"small-{z}.bmp")


if __name__ == "__main__":
    main()
