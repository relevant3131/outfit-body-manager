"""Banner for the top of the README: the promo artwork with the app icon and the name.

Usage: python3 tools/promo/make_banner.py OUT.png
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_promo as mp  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent.parent


def main():
    out = Path(sys.argv[1])
    art = mp.artwork(sun_x=960, seed=11, palms=((1880, 700, -0.3), (40, 640, 0.3)), veil=False)
    # no left veil here: the words sit in the middle, so darken the middle band a little instead
    band = art.crop((0, 260, mp.W, 260 + 640))  # 1920 x 640, horizon at y 440
    W, H = band.size
    shade = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(shade).rectangle((300, 150, W - 300, 380), fill=(6, 4, 16, 95))
    band = Image.alpha_composite(band, shade.filter(ImageFilter.GaussianBlur(90)))

    icon = Image.open(ROOT / "assets" / "icon.png").convert("RGBA").resize((132, 132), Image.LANCZOS)
    title = mp.ifont("InterDisplay-ExtraBold.otf", 104)
    sub = mp.ifont("Inter-Medium.otf", 38)
    name = "Outfit & Body Manager"
    d = ImageDraw.Draw(band)
    tw = d.textlength(name, font=title)
    gap = 34
    x0 = int((W - (icon.width + gap + tw)) / 2)
    ty = 150
    # soft glow behind the words
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.text((x0 + icon.width + gap, ty), name, font=title, fill=(255, 80, 170, 200))
    band = Image.alpha_composite(band, glow.filter(ImageFilter.GaussianBlur(22)))
    band.alpha_composite(icon, (x0, ty + 4))
    d = ImageDraw.Draw(band)
    d.text((x0 + icon.width + gap, ty), name, font=title, fill=(255, 255, 255, 255))
    line = "Save, wear and share outfits and body types for Jason and Lucia"
    lw = d.textlength(line, font=sub)
    d.text(((W - lw) / 2, ty + 172), line, font=sub, fill=(235, 225, 255, 235))
    band.convert("RGB").save(out, optimize=True)


if __name__ == "__main__":
    main()
