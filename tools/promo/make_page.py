"""
SolaceVI - the pictures for the GitHub page (media/page) and the mod sites (media/sites, with words on them): the real menu's own drawing
(the p-, m-, 7-, 8-, f-, k- and t- frames of tests/menu) and pictures of the real Windows app and Setup, over drawn artwork. No game pictures.

    SVI_TEST_FRAMES=frames tests/menu/run.sh
    python3 tools/promo/make_page.py FRAMES APP_PICTURES OUT [name ...]
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image, ImageDraw, ImageFilter
from scene import scene
from draw import load, panel, bounds, font

F, APP, OUT = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
NAMES = {  # the test's saved names, made nicer to read
    "Settings  /  Swap  /  My Looks  /  My Looks": "My Looks", "Nobody close": "3 m away", "Alex Look 1": "Mia Look 1", "Pal Outfit": "Beach Day",
    "Ali Look 1": "Mia Look 1", "Ali, as": "Mia, as", "Cleo Look 18": "Tattoo Artist", "Cleo Look 17": "Surfer Girl", "Cleo Look 16": "Night Shift", "Cleo Look 15": "Gym Queen",
    "Cleo Look 14": "Festival", "Cleo Look 13": "DJ Night", "Cleo Look 12": "Downtown", "Cleo Look 11": "Boardwalk", "Cleo Look 10": "Bikini Day", "Cleo Look 1": "Beach Babe", "Lucia Look 1": "My Main Look", "Lucia Outfit 1": "Beach Day"}
#        name, words for the sites (small line, title, text), panels: (frame, across, down, size); across and down of the middle, in shares of the picture
P = [
    ("01-menu", ("NEW IN 2.0.0", "A whole\nnew menu", "Purple glass over your game,\nbig tiles, fewer pages, and\none short line that says what\neverything does."), ["m-home", "m-clothes", "p-settings-size"]),
    ("02-my-looks", ("NEW IN 2.0.0", "Every look,\none place", "Outfits and characters together,\nsorted into Jason, Lucia and\nPeds. Turn into someone else\nand your own look is kept."), ["m-characters", "p-lucia", "8j-peds-new"]),
    ("03-swap", ("NEW IN 2.0.0", "Be anyone", "Pick anyone in the game or the\nperson next to you. Tick what\nyou want and put it all on\nat once."), ["m-swap", "m-person", "m-onyou"]),
    ("04-friend", ("NEW, EARLY BETA", "Bring a friend", "They walk with you, ride with\nyou and help in a fight. Dress\nthem, pose them, or walk\nhand in hand."), ["f1-friend", "f9-give", "f6-animation"]),
    ("05-app", ("NEW IN 2.0.0", "Share with\na code", "The new Windows app shows\nevery look you save. Copy a\ncode for a friend, or add\ntheirs."), ["app:App 2 - My Looks", "app:App 1 - Home"]),
    ("06-emote-wheel", ("NEW IN 2.0.0", "Emote wheel", "Hold D-pad Left, point and let\ngo. Your favorite animations\non one wheel."), ["wheel:p-wheel", "p-wheel-page"]),
    ("07-clothes", ("CLOTHES", "Wear anything", "Every clothing list in one place.\nSearch by name or color, and\nsee a piece on you before\nyou pick it."), ["p-search", "p-hoodies", "n13-clothes-end"]),
    ("08-languages", ("NEW IN 2.0.0", "In your\nlanguage", "English, German, Finnish,\nSpanish, French and Russian,\nin the menu and in the app."), ["lang-de-home", "lang-ru-home", "lang-es-home"]),
    ("09-walks", ("NEW IN 2.0.0", "Walk like them", "21 people from the story, 12\nkinds of people, and everyone\nelse in the game."), ["7m-walks-new", "k5-locked-pad"]),
    ("10-lock", ("NEW IN 2.0.0", "Lock Controls", "Press R3 in the menu and the\ngame only gets walking and\nlooking. No more accidental\npunches."), ["k5-locked-pad"]),
    ("11-body-hair", ("YOUR LOOK", "Every detail", "Hair, makeup, tattoos, skin and\na slider for every part of the\nbody and face."), ["7j-ped-hair-new", "p-body", "n19-chest"]),
    ("12-director", ("DIRECTOR", "Set any scene", "Add anyone in the game, dress\nthem, pose them, play\nanimations and save the scene."), ["p-director", "p-pose", "p-weather"]),
    ("13-weather-undo", ("WEATHER AND UNDO", "Snow in\nVice City", "Any weather you like, for as\nlong as you like. And 30 steps\nback when something looks\nwrong."), ["p-weather", "p-undo"]),
    ("14-colors", ("SETTINGS", "Make it yours", "Pick a color, how see-through\nit is, its size and length.\nOr make your own theme."), ["t-01", "t-04", "t-06"]),
    ("15-setup", ("INSTALL", "Ready in\na minute", "Run Setup, pick your mods\nfolder, press Install. It brings\nViceHook if you don't have it."), ["app:Setup"]),
]

def app(img, name, x, y, h):
    pic = Image.open(APP / (name + '.jpg')).convert('RGBA')
    k = h / pic.height; pic = pic.resize((round(pic.width * k), round(h)), Image.LANCZOS)
    m = Image.new('L', (pic.width * 2, pic.height * 2), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, m.width - 1, m.height - 1), 36, fill=255); pic.putalpha(m.resize(pic.size, Image.LANCZOS))
    sh = Image.new('L', img.size, 0); ImageDraw.Draw(sh).rounded_rectangle((x, y + 18, x + pic.width, y + h + 18), 20, fill=200)
    d = Image.new('RGBA', img.size, (6, 0, 18, 255)); d.putalpha(sh.resize((img.width // 6, img.height // 6)).filter(ImageFilter.GaussianBlur(5)).resize(img.size, Image.BICUBIC)); img.alpha_composite(d)
    img.alpha_composite(pic, (round(x), round(y)))
    ImageDraw.Draw(img, 'RGBA').rounded_rectangle((x, y, x + pic.width - 1, y + h - 1), 18, outline=(190, 140, 255, 150), width=2)

def size(spec, h):
    if spec.startswith('app:'):
        p = Image.open(APP / (spec[4:] + '.jpg')); return p.width * h / p.height, h, h
    f = spec.split(':')[-1].split('@')[0]
    b = bounds(load(F / (f + '.jsonl'), (0, 1920) if spec.startswith('wheel') else (0, 612)))
    s = h / 1000
    return (b[2] - b[0]) * s, (b[3] - b[1]) * s, s

def draw(img, spec, x, y, k):
    if spec.startswith('app:'): return app(img, spec[4:], x, y, k)
    panel(img, calls(spec.split(':')[-1], spec.startswith('wheel')), x, y, k)

def calls(f, wide=False):
    """A frame's panel, with its names tidied and the way to it as it is from Home."""
    c = load(F / (f + '.jsonl'), (0, 1920) if wide else (0, 612), dict(NAMES, **({'Alex Look 1': 'Street Racer'} if f[0] == '8' else {})))
    way = {'f1-friend': ('Home', 'Director'), 'f9-give': ('Friend', 'Director  /  Friend'), 'f6-animation': ('Friend', 'Director  /  Friend')}.get(f)
    t = [d for d in c if d['k'] == 'text']
    if way and t[1]['t'] == way[0]: t[1]['t'] = way[1]
    for d in t:
        if d['t'] == 'Ali': d['t'] = 'Mia'
    return c

def row(img, specs, left, right, tall, gap):
    """The panels side by side, as tall as they may be, in the middle of left..right."""
    h = tall
    while True:
        s = [size(p, h * (.62 if p.startswith('app') and len(specs) > 1 else .78 if p.startswith('app') else .92 if p.startswith('wheel') else 1)) for p in specs]
        w = sum(a for a, _, _ in s) + gap * (len(s) - 1)
        if w <= right - left: break
        h *= .97
    x = left + (right - left - w) / 2
    top = min((img.height - t) / 2 for _, t, _ in s)
    for p, (a, t, k) in zip(specs, s):
        draw(img, p, x, top if not p.startswith(('app', 'wheel')) and t < max(q[1] for q in s) * .999 and len(s) > 1 else (img.height - t) / 2, k)
        x += a + gap

def one(i):
    name, (small, title, text), specs = P[i]
    specs = [s for s in specs if '@' not in s]
    # the page: only the menu, big
    W, H = 2000, 1180
    img = scene(W, H, seed=11 + i, sun=(.5, .22, .78, .6, .35)[i % 5])
    if name == '05-app':  # two windows, one in front of the other
        app(img, 'App 2 - My Looks', 130, 70, 880); app(img, 'App 3 - One look opened', 960, 330, 760)
    else: row(img, specs, 90, W - 90, 1060, 60)
    (OUT / 'page').mkdir(parents=True, exist_ok=True); (OUT / 'sites').mkdir(parents=True, exist_ok=True)
    img.convert('RGB').save(OUT / 'page' / (name + '.jpg'), quality=90, subsampling=0, optimize=True)
    # the sites: words beside it
    W, H = 1920, 1080
    img = scene(W, H, seed=31 + i, sun=.62)
    v = Image.new('L', (W, 1)); v.putdata([int(225 * max(0, 1 - x / 1050) ** .8) for x in range(W)]); d = Image.new('RGBA', (W, H), (10, 3, 26, 255)); d.putalpha(v.resize((W, H))); img.alpha_composite(d)
    q = ImageDraw.Draw(img); y = 235
    f = font(101, 24); w = q.textlength(small, f)
    pill = Image.new('RGBA', img.size, (0, 0, 0, 0)); ImageDraw.Draw(pill).rounded_rectangle((96, y, 96 + w + 44, y + 50), 25, fill=(124, 58, 237, 150), outline=(214, 170, 255, 220), width=2); img.alpha_composite(pill)
    q = ImageDraw.Draw(img); q.text((118, y + 25), small, font=f, fill=(255, 255, 255), anchor='lm'); y += 84
    for line in title.split('\n'): q.text((94, y), line, font=font(101, 82), fill=(255, 255, 255)); y += 96
    y += 26
    for line in text.split('\n'): q.text((96, y), line, font=font(100, 32), fill=(226, 212, 248)); y += 48
    b = Image.open(Path(__file__).resolve().parent / 'wordmark.png').convert('RGBA') if (Path(__file__).resolve().parent / 'wordmark.png').exists() else None
    if b: b = b.resize((300, round(b.height * 300 / b.width)), Image.LANCZOS); img.alpha_composite(b, (84, 70))
    q = ImageDraw.Draw(img); q.text((96, H - 66), 'Free mod for GTA VI story mode', font=font(100, 22), fill=(190, 170, 220))
    if name == '09-walks': specs = specs[:1]
    if name == '10-lock':  # the bar itself, large
        c = calls('k5-locked-pad'); y0 = (bounds(c)[3] - 44) / 1080
        row(img, specs, 980, W - 60, 900, 44); bar = [d for d in c if (min(d['p'][1::2]) if 'p' in d else d['y']) >= y0 - .002]
        ImageDraw.Draw(img, 'RGBA').rounded_rectangle((640, 850, 1760, 942), 26, fill=(28, 10, 56, 235)); panel(img, bar, 640, 850, 2.0)
    elif name == '05-app': app(img, 'App 2 - My Looks', 800, 90, 700); app(img, 'App 3 - One look opened', 1130, 400, 590)
    else: row(img, specs[:2] if len(specs) > 1 else specs, 770, W - 60, 960, 44)
    img.convert('RGB').save(OUT / 'sites' / (name + '.jpg'), quality=90, subsampling=0, optimize=True)
    return name

if __name__ == '__main__':
    want = [i for i in range(len(P)) if len(sys.argv) < 5 or any(P[i][0].startswith(a) for a in sys.argv[4:])]
    with ProcessPoolExecutor(4) as ex:
        for n in ex.map(one, want): print(n)
