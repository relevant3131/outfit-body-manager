"""
solacevi_app.py - SolaceVI (the desktop app), its window: the in-game menu's Home as a program.

The same library as the in-game menu (R3 + d-pad Left, or F3): save an outfit, a body or both in game and it's here; add
a code here and it's in the menu straight away. Every page is a function (p_home, p_looks, ...) that draws itself on the
stage (stage.py) in the menu's glass (glass.py); go() opens one, back() goes back. What the library, the codes and the
game folder do is in omcore.py.

Run:  python solacevi_app.py        (needs Pillow)
"""
import json
import os
import sys
import threading
import time
import tkinter as tk
import urllib.request
import webbrowser
from pathlib import Path
from tkinter import colorchooser, filedialog

import carry
import lang
import stage as ui
from addons import AddonError, Addons, download, get_list, try_folder
from glass import ASSETS
from omcore import (BODIES, BOTH, DISCORD_INVITE, EXTRAS, FONTS, HEADER_STYLES, ICON_STYLES, OUTFITS, POSES, READY_THEMES,
                    RELEASES_API, REPO, SCENES, SELECT_STYLES, STANDARD_THEME, THEME_NUMBERS, THEMES, CodeError, GameDir, Item,
                    Library, decode, decode_all, encode, encode_all, file_name, is_all_code, migrate_old_library, person_name, shown_size,
                    story_to_vimp, theme_look, update_offer, _vtuple)
from stage import BOLD, GOOD, INK, MEDIUM, SEMI, SUB, WARN, Field, Said, Stage

try:
    from version import VERSION
except ImportError:
    VERSION = "2.0.0"

NAME = "SolaceVI"
CREDIT, SINCE = "Designed by HannaMalviaFX", "EST 2026"
MADE_BY = (("Designed By", "HannaMalviaFX"), ("Founded By", "relevant3131"))
PICK_TITLE = "The folder your emulator runs from (the one with the mods folder in it)"

KIND_TITLE = {OUTFITS: "Outfits", BODIES: "Bodies", BOTH: "Characters", POSES: "Poses", SCENES: "Scenes", THEMES: "Menu Themes"}
KIND_ONE = {OUTFITS: "Outfit", BODIES: "Body", BOTH: "Character", POSES: "Pose", SCENES: "Scene", THEMES: "Menu theme"}
THING = {OUTFITS: "an outfit", BODIES: "a body", BOTH: "a character", POSES: "a pose", SCENES: "a scene", THEMES: "a menu theme"}
ICON = {OUTFITS: "hanger", BODIES: "body", BOTH: "person", POSES: "pose", SCENES: "clap", THEMES: "theme"}
IN_GAME = {OUTFITS: "My Looks", BODIES: "My Looks, Characters, Bodies", BOTH: "My Looks, Characters", POSES: "Director, Pose, My Poses",
           SCENES: "Director, My Scenes", THEMES: "Settings, Themes"}

# ---------------------------------------------------------------------------------------------------------------------
# settings
# ---------------------------------------------------------------------------------------------------------------------

def app_dir():
    base = os.environ.get("APPDATA") or str(Path.home() / ".local" / "share")
    return Path(base) / "SolaceVI"


def old_app_dir():
    base = os.environ.get("APPDATA") or str(Path.home() / ".local" / "share")
    return Path(base) / "FlockOutfitSharing"


def load_config():
    for p in (app_dir() / "config.json", old_app_dir() / "config.json"):
        try:
            return json.loads(p.read_text("utf-8"))
        except (OSError, ValueError):
            continue
    return {}


def save_config(cfg):
    try:
        app_dir().mkdir(parents=True, exist_ok=True)
        (app_dir() / "config.json").write_text(json.dumps(cfg, indent=2), encoding="utf-8")
    except OSError:
        pass


def update_config(**kw):
    save_config({**load_config(), **kw})


def steam_libraries():
    """Steam's library folders on this PC (Windows), or []."""
    libs = []
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as k:
            steam = Path(winreg.QueryValueEx(k, "SteamPath")[0])
        libs.append(steam)
        vdf = steam / "steamapps" / "libraryfolders.vdf"
        if vdf.is_file():
            import re
            for m in re.finditer(r'"path"\s+"([^"]+)"', vdf.read_text("utf-8", errors="replace")):
                libs.append(Path(m.group(1).replace("\\\\", "\\")))
    except (OSError, ImportError):
        pass
    return libs


def find_game_folders():
    """Folders with the in-game menu or ViceHook in a mods folder: Steam's libraries, the usual install places, and next
    to this program."""
    seen, found = set(), []
    roots = [p / "steamapps" / "common" for p in steam_libraries()]
    for drive in ("C:", "D:", "E:"):
        roots += [Path(drive + "\\Program Files\\Rockstar Games"), Path(drive + "\\Program Files\\Epic Games"),
                  Path(drive + "\\Games"), Path(drive + "\\SteamLibrary\\steamapps\\common")]
    here = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
    cands = [here, here.parent]
    for r in roots:
        try:
            cands += [c for c in r.iterdir() if c.is_dir()]
        except OSError:
            continue
    for c in cands:
        m = GameDir.resolve(c)
        if m and str(m).lower() not in seen:
            seen.add(str(m).lower())
            found.append(m.parent)
    # 1.3.5: the runners' own mods folders and those beside their programs (runners.json, the list install.bat reads
    # too), where the menu or ViceHook already is
    try:
        import runners
        for m, _name in runners.candidates(runners.load(scripts_dir() / "runners.json")):
            if GameDir.is_mods(m) and str(m).lower() not in seen:
                seen.add(str(m).lower())
                found.append(m.parent)
    except Exception:  # the search is a help, never a reason for the app not to start
        pass
    return found


def scripts_dir():
    """The folder the scripts ship in: next to the exe, or the repo's installer folder when run from source."""
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent.parent / "installer"


def release_repo():
    """update.cfg's REPO=, else this project's."""
    try:
        for line in (scripts_dir() / "update.cfg").read_text("utf-8").splitlines():
            k, _, v = line.partition("=")
            if k.strip().upper() == "REPO" and v.strip():
                return v.strip()
    except OSError:
        pass
    return REPO


def open_path(p):
    p = Path(p)
    if hasattr(os, "startfile"):
        os.startfile(str(p))
    else:
        webbrowser.open(p.as_uri())


def run_script(path):
    """A .bat in its own console window (Windows), so its questions can be answered there."""
    if os.name == "nt":
        import subprocess
        subprocess.Popen(["cmd.exe", "/c", str(path)], cwd=str(path.parent), creationflags=subprocess.CREATE_NEW_CONSOLE)
    else:
        open_path(path)


def saved_when(item):
    """"Saved today", "Saved Dec 28": when, in as few words as it takes."""
    if not item.created:
        return ""
    t, now = time.localtime(item.created), time.localtime()
    days = (time.mktime(now[:3] + (12, 0, 0, 0, 0, -1)) - time.mktime(t[:3] + (12, 0, 0, 0, 0, -1))) / 86400
    day = "today" if round(days) == 0 else "yesterday" if round(days) == 1 else time.strftime("%b ", t) + str(t.tm_mday) + ("" if t.tm_year == now.tm_year else f", {t.tm_year}")
    return "Saved " + day


def many(n, one, more=None):
    return f"{n} {one if n == 1 else more or one + 's'}"


def pretty(key):
    return key.replace("_", " ").capitalize()


def slider_count(item):
    return sum(len(item.shape.get(g, {})) for g in ("body", "face", "fit"))


def piece_words(tok):
    """A piece of an outfit: what kind it is, and the number the game knows it by."""
    if tok.startswith("live:"):
        return "Piece you had on", tok[5:]
    if tok.startswith("="):
        return "Piece you had on", " / ".join(tok[1:].split(":"))
    if tok.startswith("wear:"):
        return "Someone's look", tok[5:].replace(":", " / ")
    if tok.startswith("look:"):
        return "Character look", tok[5:]
    return "Wardrobe piece", tok


def in_short(item):
    """One line on what a save is, for the page that adds a code."""
    d = item.data
    if item.kind == POSES:
        return f"A pose, {many(len([p for p in str(d.get('pose', '')).split(';') if p]), 'body part')}"
    if item.kind == SCENES:
        return f"A scene with {many(len(d.get('people', [])), 'person', 'people')}"
    if item.kind == THEMES:
        return "Colors for the in-game menu"
    who = item.who.capitalize() if item.who else "anyone"
    size = many(slider_count(item), "slider") if item.kind == BODIES else many(len(item.pieces()), "piece")
    return f"{THING[item.kind].capitalize()} for {who}, {size}"


def mix(a, b, t):
    ra = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    rb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(x + (y - x) * t):02x}" for x, y in zip(ra, rb))


def round_rect(c, x1, y1, x2, y2, r, **kw):
    r = max(0, min(r, (x2 - x1) / 2, (y2 - y1) / 2))
    pts = [x1 + r, y1, x2 - r, y1, x2, y1, x2, y1 + r, x2, y2 - r, x2, y2, x2 - r, y2, x1 + r, y2, x1, y2, x1, y2 - r,
           x1, y1 + r, x1, y1]
    return c.create_polygon(pts, smooth=True, splinesteps=24, **kw)


def draw_theme(c, d, x0, y0, width, s):
    """1.3.3: the in-game menu in theme d, drawn the way the menu draws it: header, rows with their icons, the selected
    row, a slider and a switch, and the description. The theme maker redraws it on every change. s: the size of its words."""
    L = theme_look(d)
    k = L["text_size"] / 100
    weight = {0: "normal", 1: "normal", 2: "bold"}[L["font"]]
    medium = ui.OTHER[MEDIUM] if c.other else MEDIUM
    body = (medium, -max(9, round(13 * k * s)), weight)
    small = (medium, -max(8, round(10.5 * k * s)))
    backdrop_top = backdrop_bot = "#2b3038"
    w = width
    rows = [("Wardrobe", "hanger", None), ("Face & Body", "face", None), ("Director", "camera", None),
            ("Weather", "sun", None), ("Move Speed", "slider", 0.62), ("Show Hints", "toggle", True),
            ("Settings", "gear", None)]
    h = 92 + len(rows) * 34 + 70
    # what's behind the menu (the game), so see-through shows: one plain tone
    c.create_rectangle(x0 - 10, y0 - 8, x0 + w + 10, y0 + h + 12, fill=backdrop_top, outline="")
    behind = mix(backdrop_top, backdrop_bot, 0.5)
    see = 1 - L["opacity"] / 100
    panel = mix(L["panel"], behind, see)
    r = max(0, int(14 * L["round"] / 100))
    round_rect(c, x0, y0, x0 + w, y0 + h, r, fill=panel, outline=L["edge"] if L["outline"] else "", width=1)
    # header
    hh = 70
    head = mix(L["header"], behind, see * 0.9)
    if L["header_style"] == 2:  # band: accent to second accent across the header
        for i in range(0, w - 2, 3):
            t = i / max(1, w)
            col = mix(mix(L["accent"], L["accent2"], t), head, 0.55)
            c.create_rectangle(x0 + 1 + i, y0 + 1 + (r if i < r or i > w - r else 0) * 0, x0 + 4 + i, y0 + hh, fill=col, outline="")
    else:
        round_rect(c, x0 + 1, y0 + 1, x0 + w - 1, y0 + hh + r, r, fill=head, outline="")
        c.create_rectangle(x0 + 1, y0 + hh, x0 + w - 1, y0 + hh + r + 1, fill=panel, outline="")
        if L["header_style"] == 0 and L["glow"]:  # glow: the header a little lighter toward the accent (the game draws a soft light)
            c.create_rectangle(x0 + w * 0.55, y0 + 1, x0 + w - 1, y0 + hh, fill=mix(head, L["accent"], 0.06 * L["glow"] / 100), outline="")
    if L["top_line"]:
        for i in range(0, w - 2 * r - 2, 3):
            c.create_rectangle(x0 + r + 1 + i, y0 + 1, x0 + r + 4 + i, y0 + 3,
                               fill=mix(L["accent"], L["accent2"], i / max(1, w - 2 * r)), outline="")
    c.create_text(x0 + 18, y0 + 30, anchor="w", text=NAME, fill=L["text"], font=(BOLD, -round(17 * k * s), "bold"))
    c.create_text(x0 + 18, y0 + 52, anchor="w", text=c.say_it("Home"), fill=L["subtext"], font=small)
    # rows
    sel = 2
    for i, (label, icon, val) in enumerate(rows):
        y = y0 + hh + 20 + i * 34
        if i == sel:
            st = L["select_style"]
            if st == 0:
                round_rect(c, x0 + 8, y - 14, x0 + w - 8, y + 14, max(2, r // 2), fill=mix(panel, L["select"], 0.28), outline="")
                c.create_rectangle(x0 + 8, y - 9, x0 + 11, y + 9, fill=L["select"], outline="")
            elif st == 1:
                round_rect(c, x0 + 8, y - 14, x0 + w - 8, y + 14, max(2, r // 2), fill=L["select"], outline="")
            elif st == 2:
                round_rect(c, x0 + 8, y - 14, x0 + w - 8, y + 14, max(2, r // 2), fill=panel, outline=L["select"], width=2)
            else:
                c.create_rectangle(x0 + 8, y - 11, x0 + 12, y + 11, fill=L["select"], outline="")
        fg = L["select_text"] if i == sel else L["text"]
        tx = x0 + 22
        if L["icons"] != 2:
            col = L["select_text"] if i == sel and L["select_style"] == 1 else L["accent"]
            if L["icons"] == 0:
                tile = mix(panel, L["accent"], 0.18) if not (i == sel and L["select_style"] == 1) else mix(L["select"], "#ffffff", 0.18)
                round_rect(c, tx, y - 10, tx + 20, y + 10, max(2, int(6 * L["round"] / 100)), fill=tile, outline="")
            c.create_oval(tx + 6, y - 4, tx + 14, y + 4, outline=col, width=2)
            tx += 30
        c.create_text(tx, y, anchor="w", text=c.say_it(label), fill=fg, font=body)
        right = x0 + w - 20
        if icon == "slider":
            a, b2 = right - 90, right - 34
            c.create_rectangle(a, y - 2, b2, y + 2, fill=mix(panel, L["text"], 0.18), outline="")
            m = a + (b2 - a) * val
            for j in range(int(a), int(m), 2):
                c.create_rectangle(j, y - 2, j + 2, y + 2, fill=mix(L["accent"], L["accent2"], (j - a) / max(1, b2 - a)), outline="")
            c.create_oval(m - 5, y - 5, m + 5, y + 5, fill=L["text"], outline="")
            c.create_text(right, y, anchor="e", text=f"{int(val * 100)}%", fill=L["subtext"], font=small)
        elif icon == "toggle":
            round_rect(c, right - 30, y - 8, right, y + 8, 8, fill=L["accent"] if val else mix(panel, L["text"], 0.2), outline="")
            c.create_oval(right - 14 if val else right - 28, y - 6, right - 2 if val else right - 16, y + 6, fill="#ffffff", outline="")
        else:
            c.create_text(right, y, anchor="e", text="›", fill=fg if i == sel else L["muted"], font=(MEDIUM, -round(16 * k * s)))
    # the description of the selected row
    dy = y0 + h - 56
    c.create_line(x0 + 14, dy, x0 + w - 14, dy, fill=mix(panel, L["text"], 0.12))
    c.create_text(x0 + 18, dy + 22, anchor="w", width=w - 36, fill=L["subtext"], font=small,
                  text=c.say_it("Add people, dress them, place them and pose them."))
    return h


CODE_START = ("OUTFIT", "BODY", "BOTH", "POSE", "SCENE", "THEME", "ALL", "FLOCK")
GAP = 12     # between two pieces of glass
EDGE = 18    # above the first and below the last


class App(tk.Tk):
    def __init__(self, check_updates=True, scale=None):
        ui.load_fonts()
        if sys.platform == "win32":  # sharp at 125 % and 150 % scaling: the app draws at the screen's own size
            import ctypes
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        super().__init__()
        self.withdraw()
        self.title(NAME)
        self.configure(bg="#12032a")
        dpi = scale or max(1.0, self.winfo_fpixels("1i") / 96 if sys.platform == "win32" else 1.0)
        room_w, room_h = self.winfo_screenwidth() - 24, self.winfo_screenheight() - 90 * dpi  # the taskbar and the title bar
        self.s = min(dpi, room_w / 860, room_h / 560)  # a small screen: everything a little smaller, never cut off
        w, h = min(1000 * self.s, room_w), min(780 * self.s, room_h)
        self.geometry(f"{int(w)}x{int(h)}+{int((self.winfo_screenwidth() - w) / 2)}+{int(max(0, (room_h - h) / 2))}")
        self.minsize(int(860 * self.s), int(560 * self.s))
        self.st = Stage(self, self.s)
        self.st.pack(fill="both", expand=True)
        self.st.on_back = self.back
        carry.own_folders()  # its settings, from under the mod's old name
        self.cfg = load_config()
        self.game = GameDir(self.cfg.get("game_folder"))
        if not self.game.found():
            auto = GameDir.recorded() or find_game_folders()  # where install.bat put the menu, else a search
            if auto:
                self.game = GameDir(auto[0])
                self.remember(game_folder=str(auto[0]))
        self.lib, self.saves, self.stamp = None, {}, None
        self.trail = [["home", None, "looks", 0]]  # the pages you came through: [page, what it's about, what you were on, how far down]
        self.trouble = None      # what stops the menu from working (find_trouble)
        self.update_info = None  # a newer version
        self.update_state = "off" if self.cfg.get("update_check") is False else "looking"
        self.later = False       # "Later" was pressed on the update
        self.offer = None        # a code found on the clipboard
        self.clip = None
        self.theme = None        # the theme being made
        self.find = Field(self.st, "Find a look")
        self.find.changed = self.search
        self.code = Field(self.st, "Paste a code here")
        self.code.changed = self.read_code
        self.code.enter = self.add_code
        self.name = Field(self.st, "")
        self.theme_name = Field(self.st, "My Theme")
        self.read = None         # what the code in the box holds: (item or list of items, problem)
        self.bind("<Configure>", self.resized)
        self.bind("<FocusIn>", lambda e: self.after(80, self.look_at_clipboard) if e.widget is self else None)
        self.bind("<Control-f>", lambda e: self.go_find())
        self.bind("<Control-v>", self.paste_anywhere)
        self.names = set()       # of the saves: never translated
        self.addon_names = set()  # neither are these
        self.offers, self.market, self.market_time = [], "", 0  # the add-ons to get; "", "looking", "ok" or "failed"; when they were asked for
        self.addon_stamp = None  # what the page of them was drawn from
        self.getting = []        # add-ons on their way into the game: the first one is being downloaded
        self.langs = None        # the languages there are, and the one picked (here or in the menu)
        self.open_library(first=True)
        if not self.cfg.get("tutorial_seen"):
            self.remember(tutorial_seen=True)
            self.trail.append(["how", None, None, 0])
        self.resize_job = None
        self.update_idletasks()
        self.st.show(self.draw_page, hot=self.trail[-1][2], size=(int(w), int(h)))
        self.paint_frame()  # before it shows: Windows 10 only repaints a bar that's already there when you click it
        self.deiconify()
        self.after(1000, self.poll)
        if check_updates:
            self.after(1500, self.check_update)
            if self.cfg.get("update_check") is not False:
                self.after(1500, lambda: self.look_for_addons(True))

    def paint_frame(self):
        """The window's own title bar in the app's purple (Windows 11; older ones keep theirs, dark where they can)."""
        self.iconphoto(True, *(tk.PhotoImage(file=str(ASSETS / f"window-{n}.png")) for n in (32, 16, 64, 256)))
        if sys.platform == "win32":
            import ctypes
            self.update_idletasks()
            hwnd = ctypes.windll.user32.GetParent(self.winfo_id())
            for what, v in ((20, 1), (35, 0x2A0612), (36, 0xF6C3D3), (34, 0x9A4C6E)):  # dark, the bar, its words, the edge (BBGGRR)
                ctypes.windll.dwmapi.DwmSetWindowAttribute(hwnd, what, ctypes.byref(ctypes.c_int(v)), 4)

    def remember(self, **kw):
        update_config(**kw)
        self.cfg.update(kw)

    # ---- pages ----
    @property
    def page(self):
        return self.trail[-1][0]

    @property
    def about(self):
        return self.trail[-1][1]

    def draw_page(self, st):
        self.w = min(st.w - 56, 1100)
        self.x = (st.w - self.w) / 2
        getattr(self, "p_" + self.page)(st, self.about)

    def leave(self):
        here = self.trail[-1]
        here[2] = self.st.hot.key if self.st.hot else here[2]
        here[3] = self.st.area.goal / self.s if self.st.area else 0

    def go(self, page, about=None, hot=None):
        self.leave()
        self.trail.append([page, about, hot, 0])
        self.st.show(self.draw_page, 1, hot)

    def back(self, *_):
        if len(self.trail) > 1:
            self.trail.pop()
            _, _, hot, off = self.trail[-1]
            self.st.show(self.draw_page, -1, hot, off)

    def home_to(self, *trail):
        """Straight to a page, with the pages on the way to it behind it, so Back makes sense."""
        self.trail = [["home", None, "looks", 0]] + [[p, a, None, 0] for p, a in trail]
        self.st.show(self.draw_page, 1, self.trail[-1][2])

    def again(self):
        """The same page, with what's new on it."""
        if self.st.layer == 0:
            self.st.show(self.draw_page)

    def resized(self, e):
        if e.widget is self and (e.width, e.height) != self.st.size and e.width > 50:
            if self.resize_job:
                self.after_cancel(self.resize_job)
            self.resize_job = self.after(60, self.fit)

    def fit(self):
        self.resize_job = None
        size = (self.winfo_width(), self.winfo_height())
        if size != self.st.size:
            self.st.show(self.draw_page, size=size)

    def say(self, text, kind="info"):
        self.st.say(text, kind)

    # ---- parts that every page has ----
    def head(self, st, title, back_to, right=0):
        """The bar on top: Back, and where you are. right: room kept free at its right end."""
        st.pane(self.x, EDGE, self.w, 62)
        w = st.wide(back_to, 15, SEMI) + 58
        st.button("back", self.x + 10, EDGE + 9, w, 44, back_to, self.back, "back", help_="Go back. Esc does the same.")
        st.text(self.x + w + 28, EDGE + 31, title, 24, INK, BOLD, most=self.w - w - 50 - right)

    def bar(self, st, words):
        """The line at the bottom: what the thing you're on does. A code you copied is offered here too."""
        y = st.h - EDGE - 52
        if not self.offer:
            return st.help_bar(self.x, y, self.w, 52, words)
        st.pane(self.x, y, self.w, 52, "sheet")
        st.icon("check", self.x + 28, y + 26, 22, GOOD)
        b = self.x + self.w - 6
        st.button("offer-no", b - 118, y + 6, 118, 40, "No Thanks", self.no_offer)
        st.button("offer-yes", b - 250, y + 6, 124, 40, "Add It", self.take_offer, "plus", "go")
        st.text(self.x + 48, y + 26, f"You copied a code: {self.offer['words']}", 15, INK, SEMI, most=self.w - 310)

    def room(self, st, top):
        """How much height a page has from top down to the bottom line."""
        return st.h - EDGE - 52 - GAP - top

    def titled(self, st, x, y, w, h, title, words, icon=None, most=None):
        st.pane(x, y, w, h)
        left = x + 24
        if icon:
            st.icon(icon, x + 42, y + h / 2, 34)
            left = x + 78
        st.text(left, y + h / 2 - 13, title, 17, INK, SEMI, most=most)
        st.text(left, y + h / 2 + 13, words, 14.5, SUB, most=most)

    # ---- Home ----
    def p_home(self, st, _):
        x, w = self.x, self.w
        free = st.h - 2 * EDGE - 52 - 56 - 4 * GAP
        k = min(1.0, free / (226 + 132 + 190))
        bh, lh = round(226 * k), round(max(98, 132 * k))
        th = free - bh - lh if k < 1 else min(230, free - bh - lh)
        bh = free - lh - th
        y = EDGE
        st.image(st.g.banner(w, bh), x, y)
        for words, at in ((SINCE, y + 16), (CREDIT, y + bh - 16)):
            st.text(x + w / 2, at, words, 10.5, "#a08cc4", anchor="center")
        y += bh + GAP
        self.strip(st, x, y, w)
        y += 56 + GAP
        c = st.control("looks", x, y, w, lh, lambda: self.go("looks", OUTFITS), "See everything you saved. Share a look or change its name.", r=18)
        st.icon("hanger", x + 44, y + lh * 0.33, 38)
        st.icon("person", x + 94, y + lh * 0.32, 33)
        st.text(x + 25, y + lh * 0.74, "My Looks", 25, INK, BOLD)
        for i, kind in enumerate((OUTFITS, BOTH)):
            at = y + lh * (0.31 + 0.40 * i)
            st.text(x + w - 146, at, str(len(self.saves[kind])), 30, INK, BOLD, anchor="e")
            c.subs.append(st.text(x + w - 134, at + 2, KIND_TITLE[kind].lower(), 16, SUB))
        y += lh + GAP
        tw = (w - 4 * GAP) / 5
        news = {"fixes": self.trouble or self.update_info, "addons": self.addon_updates()}
        for i, (key, name, icon, do, help_) in enumerate((
                ("code", "Add a Code", "code", lambda: self.go("code"), "Paste a friend's code. It's in your game right away."),
                ("addons", "Add-ons", "puzzle", lambda: self.go("addons", "mine"), "More for your menu: get new ones, and see which ones are running."),
                ("fixes", "Updates & Fixes", "update", lambda: self.go("fixes"), "Get the newest version, and see that everything works."),
                ("discord", "Our Discord", "chat", self.open_discord, "Looks from other players, help, and news first."),
                ("settings", "Settings", "gear", lambda: self.go("settings"), "Your game folder, how it works, and credits."))):
            tx = x + i * (tw + GAP)
            st.control(key, tx, y, tw, th, do, help_, r=18)
            low = th < 150  # a small window: all of it smaller, so two lines stay clear of the icon
            st.icon(icon, tx + 40, y + (28 if low else 42), 27 if low else 36)
            size, ls = st.block(name, 17 if low else 20, BOLD, tw - 40, 2)
            for n, line in enumerate(ls):
                st.text(tx + 22, y + th - (22 if low else 30) - (len(ls) - 1 - n) * (21 if low else 26), line, size, INK, BOLD)
            if news.get(key):
                st.image(st.g.dot(14, ui.rgb(WARN)), tx + tw - 30, y + 24)
        self.bar(st, "Pick what you want to do.")

    def strip(self, st, x, y, w):
        """One line under the banner: the first thing that needs you, else that all is well."""
        t = self.trouble
        if t:
            st.pane(x, y, w, 56, "warn")
            st.icon("warn", x + 32, y + 28, 26, WARN)
            st.text(x + 56, y + 28, t["short"], 16, INK, SEMI, most=w - 240)
            st.button("strip", x + w - 158, y + 7, 150, 42, t["button"], t["fix"], None, "go", 15, t["help"])
        elif self.update_info and not self.later:
            st.pane(x, y, w, 56)
            st.icon("update", x + 32, y + 28, 26)
            st.text(x + 56, y + 28, f"Version {self.update_info['version']} is out. Your looks stay.", 16, INK, SEMI, most=w - 340)
            st.button("strip", x + w - 158, y + 7, 150, 42, "Update", self.run_update, None, "go", 15, "Gets the new version and puts it in your game.")
            st.button("later", x + w - 262, y + 7, 96, 42, "Later", self.not_now)
        else:
            st.pane(x, y, w, 56)
            st.image(st.g.dot(11, ui.rgb(GOOD)), x + 28, y + 28, "center")
            st.text(x + 46, y + 28, "Everything works. Your looks are in your game.", 16, INK, SEMI, most=w - 210)
            st.text(x + w - 22, y + 28, f"Version {VERSION}", 14, SUB, anchor="e")

    # ---- My Looks and the other lists ----
    def p_looks(self, st, kind):
        """kind: outfits or characters (the tabs), or "more"."""
        x, w = self.x, self.w
        fw = min(300, w * 0.32)
        self.head(st, "My Looks", "Home", fw if kind != "more" else 0)
        y = EDGE + 62 + GAP
        tw = (w - 2 * GAP) / 2.42
        for i, (k, name, icon) in enumerate(((OUTFITS, "Outfits", "hanger"), (BOTH, "Characters", "person"), ("more", "More", None))):
            bw = tw if i < 2 else w - 2 * GAP - 2 * tw
            bx = x + i * (tw + GAP)
            st.control("tab-" + k, bx, y, bw, 54, lambda k=k: self.tab(k), {OUTFITS: "The clothes you saved.", BOTH: "Whole looks: face, body, hair and clothes.",
                       "more": "Bodies, poses, scenes and menu themes."}[k], ("on", "lit") if k == kind else ("glass", "on"))
            if icon:
                st.icon(icon, bx + 32, y + 27, 26)
                st.text(bx + 54, y + 27, name, 18, INK, SEMI)
                st.text(bx + bw - 22, y + 27, str(len(self.saves[k])), 18, INK, BOLD, anchor="e")
            else:
                st.text(bx + bw / 2, y + 27, name, 18, INK, SEMI, anchor="center")
        y += 54 + GAP
        if kind == "more":
            return self.more_saves(st, y)
        st.field("find", x + w - fw - 9, EDGE + 9, fw, 44, self.find, "Type part of a name. Ctrl+F gets you here.", 22, 44)
        st.icon("search", x + w - fw + 14, EDGE + 31, 20, SUB)
        self.rows(st, kind, y)

    def tab(self, kind, tabs=(OUTFITS, BOTH, "more")):
        if kind != self.about:
            way = 1 if tabs.index(kind) > tabs.index(self.about) else -1
            self.trail[-1][1:] = [kind, "tab-" + kind, 0]
            self.st.show(self.draw_page, way, "tab-" + kind)

    def p_list(self, st, kind):
        """Bodies, poses, scenes or themes: the same rows, one page each."""
        self.head(st, KIND_TITLE[kind], "My Looks", 210 if kind == THEMES else 0)
        if kind == THEMES:
            st.button("make", self.x + self.w - 196, EDGE + 9, 187, 44, "Make a Theme", self.make_theme, "plus", "go", 15, "Pick your own colors for the menu in the game.")
        self.rows(st, kind, EDGE + 62 + GAP)

    def found(self, kind):
        q = self.find.value().lower() if kind in (OUTFITS, BOTH) else ""
        return [i for i in self.saves[kind] if q in i.name.lower()]

    def rows(self, st, kind, top):
        items = self.found(kind)
        self.bar(st, "Click a look to open it. Share copies its code for a friend." if kind in (OUTFITS, BOTH) else "Click one to open it. Share copies its code.")
        if not items:
            return self.nothing(st, kind, top)
        st.open_area(top, top + self.room(st, top) + GAP - 4, (len(items), 66, self.row_of(kind, items)))

    def row_of(self, kind, items):
        st, x, w = self.st, self.x, self.w

        def draw(i, y):
            it = items[i]
            c = st.control(("row", it.file), x, y + 2, w, 56, lambda: self.go("look", (kind, it.file)), f"Open {it.name}.",
                           more={"Delete": lambda: self.ask_delete(it), "F2": lambda: self.ask_name(it)})
            m = y + 30
            st.icon("pin" if it.pinned else ICON[kind], x + 34, m, 26)
            extra = kind in EXTRAS
            who = in_short(it) if extra else it.who.capitalize() if it.who else "Anyone"
            st.text(x + 64, m, Said(it.name), 17, INK, SEMI, most=w * 0.42 - 72)
            c.subs = [st.text(x + w * 0.43, m, who, 15, SUB, most=w * (0.24 if extra else 0.15)), st.text(x + w * (0.68 if extra else 0.60), m, saved_when(it), 14, SUB,
                                                                                                       most=w * (0.32 if extra else 0.40) - 148)]
            st.button(("share", it.file), x + w - 128, y + 9, 120, 42, "Share", lambda: self.share(it), "share", "inrow", 15,
                      f"Copies the code of {it.name}. Paste it to a friend.", also=c)
        return draw

    def nothing(self, st, kind, top):
        x, w = self.x, self.w
        h = min(236, self.room(st, top))
        st.pane(x, top, w, h)
        if not self.lib:
            say, more, does = "I can't see your saves yet", "Pick your game folder first. It's the one with the mods folder in it.", [("Pick Folder", self.pick_folder, "folder")]
        elif self.find.value() and kind in (OUTFITS, BOTH):
            say, more, does = f"Nothing called \u201c{self.find.value()}\u201d", "Try a shorter word.", [("Show All", self.clear_find, None)]
        elif kind == THEMES:
            say, more, does = "No menu themes yet", "Make one here, or add a friend's code.", [("Make a Theme", self.make_theme, "plus"), ("Add a Code", lambda: self.go("code"), "code")]
        elif kind in (POSES, SCENES):
            say, more, does = f"No {KIND_TITLE[kind].lower()} yet", "Save one in the game's menu, under Director, or add a friend's code.", [("Add a Code", lambda: self.go("code"), "code")]
        else:
            say = f"No {KIND_TITLE[kind].lower()} yet"
            more = "In the game, open the menu (R3 + d-pad Left, or F3) and save one in My Looks. Or add a friend's code."
            does = [("Add a Code", lambda: self.go("code"), "code"), ("Our Discord", self.open_discord, "chat")]
        st.text(x + w / 2, top + h * 0.24, say, 22, INK, BOLD, anchor="center", most=w - 60)
        for i, line in enumerate(st.lines(more, 15.5, MEDIUM, w - 120, 2)):
            st.text(x + w / 2, top + h * 0.42 + i * 24, line, 15.5, SUB, anchor="center")
        bw = 210
        bx = x + (w - len(does) * bw - (len(does) - 1) * GAP) / 2
        for i, (label, do, icon) in enumerate(does):
            st.button(f"do{i}", bx + i * (bw + GAP), top + h * 0.70, bw, 48, label, do, icon, "quiet" if i else "go", 16)

    def search(self, _):
        kind = self.about
        items = self.found(kind)
        if items and self.st.area:
            self.st.new_rows(len(items), self.row_of(kind, items))
        else:
            self.again()

    def clear_find(self):
        self.find.set("")
        self.again()

    def go_find(self):
        if self.page == "home" and self.st.layer == 0:
            self.go("looks", OUTFITS)
        if self.page == "looks" and self.about != "more":
            self.find.entry.focus_set()
            self.find.entry.select_range(0, "end")

    def more_saves(self, st, y):
        x, w = self.x, self.w
        self.bar(st, "The other things you can save in the game.")
        tall = min(170, (self.room(st, y) - 3 * (62 + GAP)) - 4)
        tw = (w - 3 * GAP) / 4
        for i, (k, help_) in enumerate(((BODIES, "Just a face and body, without clothes."), (POSES, "Poses you made with the Director."),
                                        (SCENES, "People you placed with the Director."), (THEMES, "Colors for the menu in the game. Make your own here."))):
            tx = x + i * (tw + GAP)
            st.control("more-" + k, tx, y, tw, tall, lambda k=k: self.go("list", k), help_, r=18)
            st.icon(ICON[k], tx + 38, y + 38, 32)
            st.text(tx + tw - 22, y + 38, str(len(self.saves[k])), 22, INK, BOLD, anchor="e")
            st.text(tx + 22, y + tall - 28, KIND_TITLE[k], 17, INK, SEMI, most=tw - 34)
        y += tall + GAP
        for key, icon, name, words, do in (
                ("join", "join", "Put an Outfit on a Character", "Makes a new character from one you saved and an outfit.", self.combine),
                ("all", "copy", "Copy All My Looks", "One code with every look, for your other PC or a VI:MP server.", self.copy_all),
                ("files", "file", "Export All as Files", "A file for every outfit, character and body, in a folder you pick.", self.export_all)):
            c = st.control(key, x, y, w, 62, do, words)
            st.icon(icon, x + 36, y + 31, 28)
            st.text(x + 66, y + 31, name, 17, INK, SEMI)
            at = x + 66 + st.wide(name, 17, SEMI) + 24
            c.subs = [st.text(at, y + 31, words, 14, SUB, most=x + w - 50 - at)]
            st.icon("right", x + w - 28, y + 31, 16)
            y += 62 + GAP

    # ---- one look ----
    def item(self, about):
        kind, file = about
        return next((i for i in self.saves[kind] if i.file == file), None)

    def p_look(self, st, about):
        it = self.item(about)
        if not it:  # deleted in the game while it was open here
            self.after_idle(lambda: self.page == "look" and not self.item(self.about) and self.back())
            return self.bar(st, "")
        x, w, kind = self.x, self.w, it.kind
        self.head(st, Said(it.name), "Back" if len(self.trail) < 3 or self.trail[-2][0] not in ("looks", "list") else "My Looks" if self.trail[-2][0] == "looks" else KIND_TITLE[kind])
        self.bar(st, "Share it, change its name, or see what's in it.")
        top = EDGE + 62 + GAP
        tiles = [("pin", "Unpin" if it.pinned else "Pin to the Top", "pin", lambda: self.pin(it), "Pinned looks come first, here and in the game."),
                 ("name", "Change the Name", "pencil", lambda: self.ask_name(it), "The game shows the new name too.")]
        if kind == THEMES:
            tiles.append(("edit", "Change the Colors", "theme", lambda: self.make_theme(it), "Opens it in the theme maker."))
        tiles += [("twice", "Duplicate", "copy", lambda: self.duplicate(it), "Makes a second one, so you can change one and keep the other.")]
        tiles += [("file", "Export File", "file", lambda: self.export([it]), "Saves it as a file, to keep or to send."), ("parts", "What's in It", "list", lambda: self.go("parts", about), "Every piece and slider this look has."),
                  ("delete", "Delete", "trash", lambda: self.ask_delete(it), "Takes it out of the app and the game. It asks first.")]
        info, share, wear = 88, 196, 56
        room = self.room(st, top)
        tall = max(112, min(230, room - info - share - wear - 3 * GAP - 6))
        need = info + share + wear + tall + 3 * GAP
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        st.pane(x, y, w, info)
        st.icon(ICON[kind], x + 50, y + info / 2, 46)
        cells = self.facts(it)
        cw = (w - 110) / len(cells)
        for i, (a, b) in enumerate(cells):
            st.text(x + 100 + i * cw, y + info / 2 - 13, a, 17, INK, SEMI, most=cw - 16)
            st.text(x + 100 + i * cw, y + info / 2 + 14, b, 14.5, SUB, most=cw - 16)
        y += info + GAP
        st.pane(x, y, w, share, r=18)
        st.text(x + 24, y + 30, "Share it", 19, INK, BOLD)
        st.text(x + 24, y + 58, f"Send this code to a friend. They add it, and they have the same {'one' if kind in EXTRAS else 'look'}.", 15, SUB, most=w - 48)
        try:
            code = Said(encode(it))
        except CodeError as e:
            code = f"This one can't be shared: {e}"
        st.pane(x + 20, y + 80, w - 40, 44, "field", 14)
        st.text(x + 38, y + 102, code, 14, SUB, most=w - 80)
        bw = (w - 40 - GAP) / 2
        st.button("copy", x + 20, y + 136, bw, 46, "Copy the Code", lambda: self.share(it), "copy", "go", 17, "Copies the code. Then paste it anywhere.")
        st.button("post", x + 20 + bw + GAP, y + 136, bw, 46, "Post It on Our Discord", lambda: self.share(it, True), "chat", "quiet", 16,
                  "Copies the code and opens our Discord. You paste it there.")
        y += share + GAP
        tw = (w - (len(tiles) - 1) * GAP) / len(tiles)
        for i, (key, name, icon, do, help_) in enumerate(tiles):
            tx, red = x + i * (tw + GAP), key == "delete"
            ink = "#ffd0de" if red else INK
            st.control(key, tx, y, tw, tall, do, help_, ("red", "red_on") if red else ("glass", "on"), 18)
            st.icon(icon, tx + 34, y + 34, 29, ink)
            size, ls = st.block(name, 15, SEMI, tw - 26, 2)
            for n, line in enumerate(ls):
                st.text(tx + 18, y + tall - 24 - (len(ls) - 1 - n) * 21, line, size, ink, SEMI)
        y += tall + GAP
        st.pane(x, y, w, wear)
        lead = "To wear it:" if kind in (OUTFITS, BODIES, BOTH) else "To use it:"
        st.text(x + 24, y + wear / 2, lead, 16, INK, SEMI)
        who = f" It's {it.who.capitalize()}'s, so play as {it.who.capitalize()}." if it.who and kind in (OUTFITS, BOTH) else ""
        at = x + 36 + st.wide(lead, 16, SEMI)
        st.text(at, y + wear / 2, f"open the menu in the game, then {IN_GAME[kind].replace(', ', ', then ')}.{who}", 15, SUB, most=x + w - 20 - at)
        st.close_area(need + 12)

    def facts(self, it):
        """Three short facts on a save: [(big, small)]."""
        when = saved_when(it)
        last = (when or "Saved", "in the game" if it.saved_by == "game" else "in this app")
        if it.kind in EXTRAS:
            words = in_short(it)
            d = it.data
            more = f"weather: {d['weather']}" if it.kind == SCENES and d.get("weather") else "knows where it was made" if it.kind == SCENES and d.get("spot") else "from the Director" if it.kind != THEMES else "for the menu in the game"
            return [(words, more), last]
        who = f"for {it.who.capitalize()}" if it.who else "for anyone"
        out = [(KIND_ONE[it.kind], who)]
        faces = [f"{label} of {person_name(it.shape[k])}" for k, label in (("face_of", "face"), ("body_of", "body")) if it.shape.get(k)]
        size = f"size {shown_size(it.shape, it.who):.0f}%" if it.kind != OUTFITS else ""
        if it.kind == OUTFITS:
            out.append((many(len(it.pieces()), "piece"), "in this outfit"))
        else:
            out.append((many(slider_count(it), "slider") if it.kind == BODIES else many(len(it.pieces()), "piece"), self.first_big(", ".join(faces) or size)))
        return out + [last]

    @staticmethod
    def first_big(text):
        return text[:1].upper() + text[1:]

    def p_parts(self, st, about):
        """What's in it."""
        it = self.item(about)
        if not it:
            self.after_idle(self.back)
            return self.bar(st, "")
        x, w = self.x, self.w
        self.head(st, "What's in It", Said(it.name) if len(it.name) < 22 else "Back")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        if it.kind == THEMES:
            self.bar(st, "How the menu looks in the game with this theme.")
            st.pane(x, top, w, room, r=18)
            k = min(1.15, (room - 44) / 408)
            return self.preview(st, it.data, x + (w - 332 * k) / 2, top + (room - 400 * k) / 2, k)
        if it.kind == SCENES:
            self.bar(st, "Where everyone stands, seen from above. You're in the middle.")
            st.pane(x, top, w, room, r=18)
            return self.scene_map(st, it.data, x + w / 2, top + room / 2, room / 2 - 30, w / 2 - 80)
        self.bar(st, "The menu in the game knows each piece by its number.")
        rows = []
        if it.kind == POSES:
            rows = [(part.split(":")[0], None, part.split(":", 1)[-1].replace(",", " / ")) for part in str(it.data.get("pose", "")).split(";") if part]
        else:
            for key, label in (("face_of", "Face"), ("body_of", "Body")):
                if it.shape.get(key):
                    rows.append((label, None, person_name(it.shape[key])))
            if it.kind != OUTFITS:
                rows.append(("Size", None, f"{shown_size(it.shape, it.who):.0f}%"))
            for g, span in (("body", 100.0), ("face", 100.0), ("fit", 10.0)):
                rows += [(self.slider_name(k, g), v / span, f"{v:+g}") for k, v in sorted(((it.fit or {}) if (g, it.kind) == ("fit", OUTFITS) else it.shape.get(g, {})).items())]
            rows += [(a, None, b) for a, b in map(piece_words, it.pieces())]

        def draw(i, y):
            label, bar, value = rows[i]
            st.pane(x, y + 2, w, 40, "quiet", 13)
            st.text(x + 22, y + 22, label, 15, INK, SEMI, most=w * 0.36)
            st.text(x + w - 24, y + 22, value, 14.5, SUB, anchor="e", most=w * (0.12 if bar is not None else 0.5))
            if bar is not None:
                a, b = x + w * 0.42, x + w * 0.86
                mid, end = (a + b) / 2, (a + b) / 2 + (b - a) / 2 * max(-1, min(1, bar))
                self.line(st, a, b, y + 22, "#3a2468")
                self.line(st, min(mid, end), max(mid, end), y + 22, "#a77bff" if bar >= 0 else WARN)
        st.open_area(top, top + room + GAP - 4, (len(rows), 48, draw))

    def slider_name(self, key, group):
        """As the menu calls it where there's another language for it, else by its key."""
        there, words = self.st.say_it(key.replace("_", " ").title()), pretty(key)
        known = there.lower() != words.lower()
        return Said((there if known else words) + ("" if group == "body" else f" ({self.st.say_it(group)})"))

    def line(self, st, a, b, y, colour, thick=6):
        """A round-ended bar from a to b."""
        s = self.s
        if b - a > 0.5:
            Y = round(st._y(y) * s)
            st._made(st.create_line(round(a * s) + st.slide, Y, round(b * s) + st.slide, Y, fill=colour, width=round(thick * s), capstyle="round", tags=st.tags_now))

    def preview(self, st, data, x, y, k):
        """The in-game menu in a theme, on this page. Drawn at its own size, then moved and sized to its place."""
        before = set(st.find_withtag("all"))
        draw_theme(st, data, 0, 0, 332, k * self.s)
        for i in st.find_withtag("all"):
            if i not in before:
                st.scale(i, 0, 0, k * self.s, k * self.s)
                st.move(i, x * self.s + st.slide, y * self.s)
                if st.type(i) == "text" and float(st.itemcget(i, "width") or 0):
                    st.itemconfigure(i, width=float(st.itemcget(i, "width")) * k * self.s)
                for t in st.tags_now:
                    st.addtag_withtag(t, i)

    def scene_map(self, st, d, cx, cy, up, side):
        people = d.get("people", [])
        span = max([2.0] + [max(abs(p.get("x", 0)), abs(p.get("y", 0))) for p in people]) * 1.15
        k = min(up, side) / span
        st.image(st.g.dot(18, (138, 92, 255)), cx, cy, "center")
        st.text(cx, cy + 22, "You", 14, INK, SEMI, anchor="center")
        for p in people:
            px, py = cx + p.get("x", 0) * k, cy - p.get("y", 0) * k
            st.image(st.g.dot(14, (227, 198, 255)), px, py, "center")
            st.text(px, py - 20, Said(p.get("name", "")), 14, SUB, anchor="center", most=170)

    # ---- what you can do with a look ----
    def share(self, it, post=False):
        try:
            code = encode(it)
        except CodeError as e:
            return self.say(f"Can't make a code: {e}.", "err")
        self.copy(code)
        if post:
            self.open_discord()
            return self.say(f"The code of \u201c{it.name}\u201d is copied. Paste it on our Discord.", "ok")
        self.say(f"Copied the code of \u201c{it.name}\u201d. Paste it to a friend.", "ok")

    def copy(self, text):
        self.clipboard_clear()
        self.clipboard_append(text)
        self.clip = text  # our own: not offered back

    def pin(self, it):
        try:
            it = self.lib.set_pinned(it, not it.pinned)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't change it: {e}.", "err")
        self.load()
        self.again()
        self.say(f"\u201c{it.name}\u201d " + ("comes first now, here and in the game." if it.pinned else "is back in its place."), "ok")

    def duplicate(self, it):
        try:
            new = self.lib.duplicate(it)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't copy it: {e}.", "err")
        self.load()
        self.trail[-1][1] = (new.kind, new.file)
        self.st.show(self.draw_page, 1, "name")
        self.say(f"This is the second one: \u201c{new.name}\u201d. It's in the game too.", "ok")

    def sheet(self, title, words, yes, do, icon=None, red=False, field=None, no="Cancel"):
        """A question on top of the page."""
        st = self.st
        w = min(560, st.w - 60)
        n = len(st.lines(words, 15.5, MEDIUM, w - 60)) if words else 0
        h = 66 + n * 23 + (64 if field else 0) + 78

        def go():
            st.close()
            do()

        def draw(x, y):
            st.text(x + 30, y + 40, title, 21, INK, BOLD, most=w - 60)
            at = y + 74
            if words:
                st.words(x + 30, at, words, 15.5, SUB, MEDIUM, w - 60)
                at += n * 23
            if field:
                field.enter = go
                st.field("sheet-name", x + 28, at - 4, w - 56, 50, field)
            half = (w - 56 - GAP) / 2 if no else w - 56
            by = y + h - 66
            st.button("sheet-yes", x + w - 28 - half, by, half, 48, yes, go, icon, "red" if red else "go", 16, colour="#ffd0de" if red else INK)
            if no:
                st.button("sheet-no", x + 28, by, half, 48, no, st.close, None, "quiet", 16)
        st.ask(w, h, draw)

    def ask_name(self, it):
        self.name.set(it.name)
        self.sheet("Change the name", "", "Save", lambda: self.rename(it, self.name.value()), "check", field=self.name)

    def rename(self, it, name):
        if not name or name == it.name:
            return
        try:
            it = self.lib.rename(it, name)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't change the name: {e}.", "err")
        self.load()
        self.again()
        self.say(f"It's called \u201c{it.name}\u201d now, in the game too.", "ok")

    def ask_delete(self, it):
        self.sheet(f"Delete \u201c{it.name}\u201d?", "It's gone from the game's menu too. You can't undo this.", "Delete", lambda: self.delete(it), "trash", True, no="Keep It")

    def delete(self, it):
        try:
            self.lib.delete(it)
        except OSError as e:
            return self.say(f"Couldn't delete it: {e}.", "err")
        self.load()
        if self.page == "look":
            self.back()
        else:
            self.again()
        self.say(f"Deleted \u201c{it.name}\u201d.", "ok")

    def files_folder(self):
        """Where the file windows open: the folder used last."""
        last = self.cfg.get("files_folder", "")
        return last if os.path.isdir(last) else None

    def export(self, items):
        """A look as a .json file, or several into a folder."""
        one = len(items) == 1
        if one:
            to = filedialog.asksaveasfilename(parent=self, title=self.st.say_it("Export File"), initialdir=self.files_folder(), initialfile=file_name(items[0].name),
                                              defaultextension=".json", filetypes=[(self.st.say_it("Saved look"), "*.json")])
        else:
            to = filedialog.askdirectory(parent=self, title=self.st.say_it(f"Where to put the {len(items)} files"), initialdir=self.files_folder())
        if not to:
            return
        try:
            self.lib.export_file(items[0], to) if one else self.lib.export_files(items, to)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't export: {e}.", "err")
        self.remember(files_folder=os.path.dirname(to) if one else to)
        what = f"\u201c{items[0].name}\u201d as {os.path.basename(to)}" if one else f"{len(items)} looks to {os.path.basename(to) or to}"
        self.say(f"Exported {what}. Anyone can add {'it' if one else 'them'} with Import File in the app.", "ok")

    def export_all(self):
        if self.need_lib():
            items = [i for k in (OUTFITS, BOTH, BODIES) for i in self.saves[k]]
            self.export(items) if items else self.say("You have no saved looks yet.", "warn")

    def import_files(self):
        if not self.need_lib():
            return
        paths = filedialog.askopenfilenames(parent=self, title=self.st.say_it("Import File"), initialdir=self.files_folder(), filetypes=[(self.st.say_it("Saved look"), "*.json")])
        if not paths:
            return
        self.remember(files_folder=os.path.dirname(paths[0]))
        added, had, bad = [], [], []
        for p in paths:
            try:
                item, new = self.lib.import_file(p)
                (added if new else had).append(item)
            except (CodeError, OSError) as e:
                bad.append(f"{os.path.basename(p)}: {e}")
        self.load()
        if added or had:
            self.open_look((added or had)[-1])
        if len(paths) == 1:
            return self.say(f"Added \u201c{added[0].name}\u201d. It's in your game right away." if added else f"You already have this one, as \u201c{had[0].name}\u201d. Nothing was added twice." if had else
                            f"Couldn't add {bad[0]}.", "ok" if added else "warn" if had else "err")
        self.say(f"{many(len(added), 'look')} added" + (f", {len(had)} you already had" if had else "") + (". They're in your game right away." if added else "."), "ok" if added else "warn")
        if bad:
            self.sheet(f"{many(len(bad), 'file')} not added", ". ".join(bad[:4]) + (f". And {len(bad) - 4} more" if len(bad) > 4 else "") + ".", "OK", lambda: None, no=None)

    def combine(self):
        if not self.need_lib():
            return
        if not self.saves[OUTFITS] or not (self.saves[BODIES] or self.saves[BOTH]):
            return self.say("Save at least one outfit and one character or body first.", "warn")
        self.go("pick", None)

    def p_pick(self, st, outfit):
        """Put an outfit on a character: first the outfit, then who wears it."""
        x, w = self.x, self.w
        self.head(st, "Who wears it?" if outfit else "Pick an outfit", "Back")
        self.bar(st, "Step 2 of 2. Their face and body, with your outfit on." if outfit else "Step 1 of 2. The outfit decides if it's Jason's or Lucia's.")
        items = self.saves[BOTH] + self.saves[BODIES] if outfit else self.saves[OUTFITS]
        top = EDGE + 62 + GAP

        def draw(i, y):
            it = items[i]
            c = st.control(("pick", it.kind, it.file), x, y + 2, w, 56, (lambda: self.name_combined(outfit, it)) if outfit else (lambda: self.go("pick", it)))
            st.icon(ICON[it.kind], x + 34, y + 30, 26)
            st.text(x + 64, y + 30, Said(it.name), 17, INK, SEMI, most=w * 0.5)
            c.subs = [st.text(x + w * 0.6, y + 30, (it.who.capitalize() if it.who else "Anyone") + (", body" if it.kind == BODIES else ""), 15, SUB)]
            st.icon("right", x + w - 28, y + 30, 16)
        st.open_area(top, top + self.room(st, top) + GAP - 4, (len(items), 66, draw))

    def name_combined(self, outfit, body):
        self.name.set(outfit.name)
        self.sheet("Name your new character", f"{body.name}'s face and body, wearing {outfit.name}.", "Save", lambda: self.save_combined(outfit, body, self.name.value() or outfit.name),
                   "check", field=self.name)

    def save_combined(self, outfit, body, name):
        shape = dict(body.shape)
        if outfit.fit is not None:  # 2.0.1: the clothes sit as they do in the outfit; the shoulders and arms are the body's
            shape["fit"] = {**{k: v for k, v in shape.get("fit", {}).items() if k in ("shoulder_w", "arm_len")}, **outfit.fit}
        item = Item(kind=BOTH, name=name, who=outfit.who, outfit=outfit.outfit, shape=shape)
        same = self.lib.find_same(item)
        if same:
            self.home_to(("looks", BOTH), ("look", (BOTH, same.file)))
            return self.say(f"You already have this one, as \u201c{same.name}\u201d.", "warn")
        try:
            item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}.", "err")
        self.load()
        self.home_to(("looks", BOTH), ("look", (BOTH, item.file)))
        self.say(f"Saved \u201c{item.name}\u201d. It's in the game now, under Characters.", "ok")

    def copy_all(self):
        """Every outfit, body and character in one code, to paste in the menu on a VI:MP server or in this app on another PC."""
        if not self.need_lib():
            return
        items = [i for k in (OUTFITS, BODIES, BOTH) for i in self.saves[k]]
        if not items:
            return self.say("You have no saved looks yet.", "warn")
        try:
            code = encode_all(items)
        except CodeError as e:
            return self.say(f"Can't make a code: {e}.", "err")
        self.copy(code)
        self.say(f"Copied {'your look' if len(items) == 1 else f'all {len(items)} looks'} as one code. Add it in this app on your other PC, or in My Looks on a VI:MP server.", "ok")

    # ---- Add a Code ----
    def p_code(self, st, _):
        x, w = self.x, self.w
        self.head(st, "Add a Code", "Home" if len(self.trail) == 2 else "Back")
        self.bar(st, "Works for outfits, characters, bodies, poses, scenes and themes.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        st.pane(x, y, w, 150, r=18)
        st.text(x + 24, y + 31, "Paste your friend's code", 20, INK, BOLD)
        st.text(x + 24, y + 60, "It starts with a word like OUTFIT1 or BOTH1.", 15, SUB)
        st.field("box", x + 20, y + 82, w - 40 - 150 - GAP, 52, self.code, "Click here, then paste.")
        st.button("paste", x + w - 170, y + 82, 150, 52, "Paste", self.paste, "paste", "go" if not self.read else "quiet", 17, "Puts in the code you copied.")
        y += 150 + GAP
        if self.read:
            y = self.code_card(st, x, y, w) + GAP
        half = (w - GAP) / 2
        for i, (key, icon, title, words, label, do, help_) in enumerate((
                ("file", "import", "Got a file instead?", "A look someone sent you as a .json file.", "Import File", self.import_files, "Pick one or more files. It checks each one first."),
                ("discord", "chat", "No code yet?", "Other players post theirs on our Discord.", "Open Our Discord", self.open_discord, "Looks from other players, help, and news first."))):
            hx = x + i * (half + GAP)
            st.pane(hx, y, half, 142, r=18)
            st.icon(icon, hx + 42, y + 42, 32)
            st.text(hx + 74, y + 30, title, 17, INK, SEMI, most=half - 90)
            st.text(hx + 74, y + 56, words, 14.5, SUB, most=half - 90)
            st.button(key, hx + 20, y + 80, half - 40, 46, label, do, None, "quiet", 16, help_)
        st.close_area(y + 142 + 10)

    def code_card(self, st, x, y, w):
        """What the code in the box is, and the button that adds it. -> where it ends."""
        got, wrong = self.read
        h = 176
        if wrong:
            st.pane(x, y, w, 96, "warn", 18)
            st.icon("warn", x + 42, y + 48, 32, WARN)
            st.text(x + 78, y + 32, "This code doesn't work", 18, INK, BOLD)
            st.text(x + 78, y + 62, Said(self.first_big(st.say_it(wrong)) + "."), 15, "#ffe6c0", most=w - 100)
            return y + 96
        st.pane(x, y, w, h, r=18)
        st.icon("check", x + 38, y + 34, 26, GOOD)
        if isinstance(got, list):
            new = [i for i in got if not self.lib or not self.lib.find_same(i)]
            st.text(x + 62, y + 34, "This code works", 17, GOOD, BOLD)
            big, small = many(len(got), "look") + " in one code", f"You already have {len(got) - len(new)} of them." if len(new) < len(got) else "You don't have any of them yet."
            icon, label, do = "copy", "Add Them All" if len(got) == len(new) else "Add the New Ones" if new else "Nothing New", self.add_code
        else:
            same = self.lib.find_same(got) if self.lib else None
            st.text(x + 62, y + 34, "You already have this one" if same else "This code works", 17, GOOD, BOLD)
            big, small, icon = Said((same or got).name), in_short(got) + ".", ICON[got.kind]
            label, do = ("Open It", lambda: self.open_look(same)) if same else ("Add It", self.add_code)
        bw = min(300, w * 0.36)
        st.icon(icon, x + 58, y + 100, 50)
        st.text(x + 104, y + 86, big, 26, INK, BOLD, most=w - bw - 150)
        st.text(x + 104, y + 118, small, 15.5, SUB, most=w - bw - 150)
        st.text(x + 24, y + h - 24, "It's in your game right away, even while you play.", 14, SUB)
        st.button("add", x + w - bw - 24, y + 66, bw, 70, label, do, None if label in ("Open It", "Nothing New") else "plus", "go", 20, "Adds it to My Looks, here and in the game.", 20)
        return y + h

    def paste(self):
        try:
            text = self.clipboard_get().strip()
        except tk.TclError:
            text = ""
        if not text:
            return self.say("You haven't copied anything yet. Copy your friend's code first.", "warn")
        self.code.set(text[:200000])
        self.read_code(text)

    def paste_anywhere(self, _):
        """Ctrl+V outside a text box: it's a code."""
        if self.st.layer == 0 and not isinstance(self.focus_get(), tk.Entry):
            if self.page != "code":
                self.go("code")
            self.paste()

    def read_code(self, text):
        """Shows what the code in the box holds, as soon as it's there."""
        was = self.read
        self.read = self.decoded(text)
        if self.offer and self.offer["code"] == (text or "").strip():
            self.offer = None  # it's being looked at right here
        if self.page == "code" and (self.read or was):
            self.st.show(self.draw_page, hot="add" if self.read and not self.read[1] else "paste")
            if self.read and not self.read[1]:
                self.st.set_hot(next((c for c in self.st.controls if c.key == "add"), None))

    def decoded(self, text):
        text = (text or "").strip()
        if not text:
            return None
        try:
            return (decode_all(text)[0] if is_all_code(text) else decode(text)), ""
        except CodeError as e:
            return None, str(e)

    def add_code(self):
        self.import_code(self.code.value())

    def open_look(self, it):
        self.home_to(("looks", it.kind) if it.kind in (OUTFITS, BOTH) else ("list", it.kind), ("look", (it.kind, it.file)))

    def import_code(self, raw):
        """Adds what a code holds. -> the new item, when it was one."""
        raw = (raw or "").strip()
        if not raw:
            return self.say("Paste a code first.", "warn")
        if not self.need_lib():
            return
        try:
            if is_all_code(raw):
                return self.import_all(raw)
            item = decode(raw)
        except CodeError as e:
            return self.say(f"That code doesn't work: {e}.", "err")
        self.code.set("")
        self.read = None
        same = self.lib.find_same(item)
        if same:
            self.open_look(same)
            return self.say(f"You already have this one, as \u201c{same.name}\u201d. Nothing was added twice.", "warn")
        try:
            item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}.", "err")
        self.load()
        self.open_look(item)
        self.say(f"Added \u201c{item.name}\u201d. It's in your game right away.", "ok")
        return item

    def import_all(self, raw):
        """A code with every look in it (from the menu on a VI:MP server, or this app on another PC): the ones you don't have yet."""
        items, bad = decode_all(raw)
        added = had = 0
        for item in items:
            if self.lib.find_same(item):
                had += 1
                continue
            try:
                self.lib.add(item)
                added += 1
            except (CodeError, OSError):
                bad += 1
        self.code.set("")
        self.read = None
        self.load()
        self.home_to(("looks", OUTFITS))
        text = f"{many(added, 'look')} added"
        if had:
            text += f", {had} you already had"
        if bad:
            text += f", {bad} couldn't be read"
        self.say(text + ".", "ok" if added or had else "warn")

    # ---- a code you copied ----
    def look_at_clipboard(self):
        """When you come back to the app with a code copied, it offers to add it. Nothing else on the clipboard is looked at."""
        if self.cfg.get("notice_codes") is False or not self.lib:
            return
        try:
            text = self.clipboard_get().strip()
        except tk.TclError:
            return
        if text == self.clip:
            return
        self.clip = text
        if not text.upper().startswith(CODE_START):
            return
        got = self.decoded(text)
        if not got or got[1]:
            return
        got = got[0]
        if isinstance(got, list):
            new = [i for i in got if not self.lib.find_same(i)]
            words = many(len(new), "new look") if new else ""
        else:
            words = "" if self.lib.find_same(got) else f"{got.name}, {THING[got.kind]}."
        if not words:
            return
        if self.page == "code" and not self.code.value():
            self.code.set(text)
            return self.read_code(text)
        self.offer = {"code": text, "words": words}
        self.again()

    def take_offer(self):
        code, self.offer = self.offer["code"], None
        self.import_code(code)

    def no_offer(self):
        self.offer = None
        self.again()

    # ---- Updates & Fixes ----
    def find_trouble(self):
        """What stops the menu from working in the game, or None: {"what", "short", "button", "fix", "help"}."""
        if not self.game.found():
            return {"what": "folder", "short": "First, pick your game folder", "button": "Pick Folder", "fix": self.pick_folder, "help": "The folder your game runs from, with the mods folder in it."}
        s = self.game.status()
        if not s["vicehook"]:
            return {"what": "vicehook", "short": "The menu can't open: ViceHook is missing", "button": "Fix It", "fix": self.run_install, "help": "Puts ViceHook in your game. It asks you first."}
        if not s["menu"]:
            return {"what": "menu", "short": "The menu isn't in your game yet", "button": "Fix It", "fix": self.run_install, "help": "Puts the menu in your game."}
        if self.menu_current() is False:  # an install that couldn't replace it
            return {"what": "old", "short": "Your game has another version of the menu than this app", "button": "Fix It", "fix": self.renew_menu,
                    "help": "Puts this app's menu in your game. Start the game again after."}
        return None

    def p_fixes(self, st, _):
        x, w = self.x, self.w
        self.head(st, "Updates & Fixes", "Home")
        self.bar(st, "If something here is orange, press the button next to it.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        st.open_area(top - 6, top + room + GAP - 4)
        y, u = 6, self.update_info
        st.pane(x, y, w, 118 if u else 82, r=18)
        if u:
            st.icon("update", x + 50, y + 59, 46)
            st.text(x + 96, y + 32, f"Version {u['version']} is out", 22, INK, BOLD)
            st.text(x + 96, y + 62, f"You have {VERSION}. Your saved looks stay.", 15.5, SUB, most=w - 380)
            if u.get("url"):
                st.control("news", x + 96, y + 78, st.wide("What's new in it", 15, SEMI) + 40, 32, lambda: webbrowser.open(u["url"]), "Opens the list of changes.", ("quiet", "on"), 14)
                st.text(x + 114, y + 94, "What's new in it", 15, INK, SEMI)
            st.button("update", x + w - 254, y + 26, 230, 66, "Update Now", self.run_update, None, "go", 20, "Gets the new version and puts it in your game.", 20)
        else:
            say = {"off": ("You turned off news about updates", "You have version " + VERSION + ". Turn it on again in Settings."), "looking": ("Looking for a newer version...", "You have version " + VERSION + "."),
                   "failed": ("Couldn't look for a newer version", "Are you online? You have version " + VERSION + ".")}.get(self.update_state, ("You have the newest version", "Version " + VERSION + "."))
            st.icon({"failed": "warn", "ok": "check"}.get(self.update_state, "update"), x + 44, y + 41, 34, GOOD if self.update_state == "ok" else INK)
            st.text(x + 84, y + 28, say[0], 18, INK, BOLD)
            st.text(x + 84, y + 55, say[1], 15, SUB, most=w - 280)
            if self.update_state in ("failed", "off"):
                st.button("look", x + w - 172, y + 17, 150, 48, "Look Now", lambda: self.check_update(asked=True), None, "quiet", 15)
        y += (118 if u else 82) + 34
        st.text(x + 6, y - 14, "Is everything working?", 19, INK, BOLD)
        y += 8
        bad = self.trouble["what"] if self.trouble else None
        found = self.game.found()
        checks = [("folder", "Your game folder", Said(self.game.mods.parent) if found else "I can't find it by myself"),
                  ("vicehook", "ViceHook, the program that loads mods", "It's there" if bad not in ("folder", "vicehook") else "It's not in your game"),
                  ("menu", "The SolaceVI menu in your game", "It's there" if bad is None else "It's another version than this app's" if bad == "old" else "It's not in your game" if bad == "menu" else "Comes after the step above")]
        for what, name, words in checks:
            wrong = bad == what or (bad == "old" and what == "menu")
            waits = bad and not wrong and (bad == "folder" or (bad == "vicehook" and what == "menu"))
            h = 84 if wrong else 64
            st.pane(x, y, w, h, "warn" if wrong else "glass")
            st.icon("warn" if wrong else "list" if waits else "check", x + 38, y + h / 2, 28, WARN if wrong else SUB if waits else GOOD)
            most = w - (300 if wrong else 100)
            st.text(x + 72, y + h / 2 - 12, name, 16.5, INK, SEMI, most=most)
            st.text(x + 72, y + h / 2 + 13, "Comes after the step above" if waits else words, 14.5, "#ffe6c0" if wrong else SUB, most=most)
            if wrong:
                st.button("fix", x + w - 214, y + 15, 196, 54, self.trouble["button"], self.trouble["fix"], None, "go", 18, self.trouble["help"])
            y += h + GAP
        st.pane(x, y, w, 62, "quiet")
        st.text(x + 24, y + 31, "Still stuck?", 16.5, INK, SEMI)
        st.text(x + 36 + st.wide("Still stuck?", 16.5, SEMI), y + 31, "Someone on our Discord can help.", 15, SUB)
        st.button("discord", x + w - 212, y + 9, 200, 44, "Open Our Discord", self.open_discord, None, "quiet", 15)
        st.close_area(y + 62 + 10)

    def menu_current(self):
        """GameDir.menu_is_current for the menu next to this app, worked out again only when either file changes."""
        ours = scripts_dir() / "SolaceVI.asi"
        key = []
        for p in (ours, (self.game.mods or Path(".")) / "SolaceVI.asi"):
            try:
                st = p.stat()
                key.append((str(p), st.st_size, st.st_mtime_ns))
            except OSError:
                key.append((str(p), None))
        if getattr(self, "_menu_key", None) != key:
            self._menu_key, self._menu_now = key, self.game.menu_is_current(ours)
        return self._menu_now

    def renew_menu(self):
        why = self.game.install_menu(scripts_dir() / "SolaceVI.asi")
        self.trouble = self.find_trouble()
        self.again()
        if why:
            return self.say(f"Couldn't put the menu in: {why}.", "err")
        self.say(f"Your game has menu {VERSION} now. Start the game again to use it.", "ok")

    def run_install(self):
        path = scripts_dir() / "install.bat"  # it offers to download and install ViceHook too
        if not path.is_file():
            return self.sheet("The installer isn't here", "install.bat should be next to this app. Download SolaceVI again and open the app from that folder.", "Open the Page",
                              lambda: webbrowser.open(f"https://github.com/{release_repo()}/releases/latest"))
        try:
            run_script(path)
        except OSError as e:
            return self.say(f"Couldn't start it: {e}.", "err")
        self.say("It's running in its own window. Follow the steps there, and this page updates by itself.", "ok")

    def check_update(self, fetch=None, asked=False):
        """Asks GitHub for the newest release on a worker thread. fetch() -> the release as a dict (tests pass their own)."""
        if self.cfg.get("update_check") is False and not asked:
            return
        box = {}
        self.update_state = "looking"
        if self.page == "fixes":
            self.again()

        def get():
            req = urllib.request.Request(RELEASES_API.format(repo=release_repo()),
                                         headers={"User-Agent": "SolaceVI-app", "Accept": "application/vnd.github+json"})
            with urllib.request.urlopen(req, timeout=8) as r:
                return json.loads(r.read().decode("utf-8"))

        def work():
            try:
                box["v"] = update_offer((fetch or get)(), VERSION)
                box["state"] = "ok"
            except Exception:  # offline or GitHub busy: it looks again next time the app starts
                box["v"], box["state"] = None, "failed"

        def wait():  # the window is only touched from this thread
            if "state" not in box:
                return self.after(150, wait)
            self.update_info, self.update_state = box["v"], box["state"]
            if self.page in ("home", "fixes"):
                self.again()
        threading.Thread(target=work, daemon=True).start()
        self.after(150, wait)

    def not_now(self):
        self.later = True
        self.again()

    def run_update(self):
        path = scripts_dir() / "update.bat"
        if not path.is_file():
            if self.update_info and self.update_info.get("url"):
                webbrowser.open(self.update_info["url"])
            return self.say("I opened the download page, because update.bat isn't next to this app.", "warn")
        try:
            run_script(path)
        except OSError as e:
            return self.say(f"Couldn't start the update: {e}.", "err")
        self.say("The update runs in its own window. Close this app now, so it can be replaced.", "ok")

    # ---- Settings ----
    def p_settings(self, st, _):
        x, w = self.x, self.w
        self.head(st, "Settings", "Home")
        self.bar(st, "Everything here is safe to try.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        folder = Said(self.game.mods.parent) if self.game.found() else "Not picked yet"
        self.titled(st, x, y, w, 74, "Game Folder", folder, "folder", w - 360)
        st.button("folder", x + w - 132, y + 14, 118, 46, "Change", self.pick_folder, None, "go" if not self.game.found() else "quiet", 15, "Pick the folder your game runs from.")
        if self.game.found():
            st.button("open", x + w - 262, y + 14, 118, 46, "Open", self.open_folder, None, "quiet", 15, "Opens the folder on your PC.")
        y += 74 + GAP
        c = st.control("language", x, y, w, 74, lambda: self.go("language", None, self.langs.now), "The language of this app and of the menu in the game.")
        st.icon("globe", x + 42, y + 37, 34)
        st.text(x + 78, y + 24, "Language", 17, INK, SEMI, most=w - 140)
        c.subs = [st.text(x + 78, y + 50, Said(self.langs.names[self.langs.now]), 14.5, SUB)]
        st.icon("right", x + w - 32, y + 37, 18)
        y += 74 + GAP
        for key, cfg, name, words, icon in (("news", "update_check", "Tell Me About Updates", "Looks for a new version when the app starts.", "update"),
                                            ("notice", "notice_codes", "Notice Codes I Copy", "Copy a code anywhere, and the app offers to add it.", "paste")):
            on = self.cfg.get(cfg) is not False
            c = st.control(key, x, y, w, 74, lambda k=key, f=cfg: self.toggle(k, f), "Press to turn it on or off.")
            st.icon(icon, x + 42, y + 37, 34)
            st.text(x + 78, y + 24, name, 17, INK, SEMI, most=w - 230)
            c.subs = [st.text(x + 78, y + 50, words, 14.5, SUB, most=w - 230)]
            st.switch(c, x + w - 78, y + 22, on)
            y += 74 + GAP
        for key, name, words, icon, do in (("how", "How It Works", "Three things to know.", "book", lambda: self.go("how")),
                                           ("about", "About and Credits", f"Version {VERSION}", "info", lambda: self.go("about"))):
            c = st.control(key, x, y, w, 74, do)
            st.icon(icon, x + 42, y + 37, 34)
            st.text(x + 78, y + 24, name, 17, INK, SEMI, most=w - 140)
            c.subs = [st.text(x + 78, y + 50, words, 14.5, SUB, most=w - 140)]
            st.icon("right", x + w - 32, y + 37, 18)
            y += 74 + GAP
        st.close_area(y - GAP + 10)

    # ---- add-ons (addons.py) ----
    def addons(self):
        """The ones in the game."""
        found = Addons(self.game.mods).installed(self.offers) if self.game.found() else []
        self.addon_names = {a.name for a in found} | {o.name for o in self.offers}
        return found

    def addon_updates(self):
        return [a.update for a in self.addons() if a.update] if self.offers else []

    def show_addons(self):
        """What's new on the pages that show it, once no question lies on top."""
        if self.st.layer:
            self.after(200, self.show_addons)
        elif self.page in ("home", "addons"):
            self.again()

    def look_for_addons(self, first=False):
        """The list of add-ons to get, on a worker thread. first: the app has just started, and only somebody who has add-ons wants to know."""
        if self.market == "looking" or not self.game.found():
            return
        box, mods = {}, self.game.mods
        self.market, self.market_time = "looking", time.time()

        def work():
            try:
                box["v"] = "later" if first and not Addons(mods).installed() else get_list(release_repo(), mods)
            except Exception:  # offline, or GitHub is busy: it asks again the next time the page is opened
                box["v"] = None

        def wait():
            if "v" not in box:
                return self.after(150, wait)
            if box["v"] == "later":
                self.market, self.market_time = "", 0
                return
            self.market = "failed" if box["v"] is None else "ok"
            if box["v"] is not None:
                self.offers = box["v"]
            self.show_addons()
        threading.Thread(target=work, daemon=True).start()
        self.after(150, wait)

    def switch_addon(self, key):
        try:
            on = Addons(self.game.mods).switch(key)
        except OSError:
            return self.say("Windows didn't let me change it. Try again.", "err")
        c = next((c for c in self.st.controls if c.key == "a-" + key), None)
        if c and on is not None:
            self.st.flip(c, on)

    def get_addons(self, offers):
        """Downloads them one after the other and puts each into the game."""
        start = not self.getting
        self.getting += [o for o in offers if o.id not in [g.id for g in self.getting]]
        self.next_addon([], []) if start else self.show_addons()

    def next_addon(self, done, bad):
        self.show_addons()
        if not self.getting:
            if bad:
                return self.say(bad[0], "err")
            return self.say((f"\u201c{done[0]}\u201d is" if len(done) == 1 else f"{len(done)} add-ons are") + " ready the next time you start the game.", "ok")
        offer, mods, box = self.getting[0], self.game.mods, {}

        def work():
            try:
                Addons(mods).put(offer, download(offer, mods))
                box["why"] = ""
            except AddonError as e:
                box["why"] = str(e)
            except Exception as e:  # anything else: said, and never a page that waits for ever
                box["why"] = f"It didn't work: {e}."

        def wait():
            if "why" not in box:
                return self.after(100, wait)
            self.getting.pop(0)
            (bad.append(box["why"]) if box["why"] else done.append(offer.name))
            self.next_addon(done, bad)
        threading.Thread(target=work, daemon=True).start()
        self.after(100, wait)

    def ask_take_out(self, a):
        if len(a.files) > 1:
            words = "Its files and its settings are deleted. Your saved looks and your other mods stay."
        else:
            words = f"This deletes {a.asi} from your mods folder. If it came with a folder, that one stays there."
        self.sheet(f"Uninstall \u201c{a.name}\u201d?", words, "Uninstall", lambda: self.take_out(a), "trash", True, no="Keep It")

    def take_out(self, a):
        try:
            left = Addons(self.game.mods).take_out(a)
        except AddonError as e:
            return self.say(str(e), "err")
        self.again()
        self.say(f"\u201c{a.name}\u201d is out of your game." + (f" Files that aren't its own are still in its folder, {left}." if left else ""), "ok")

    def p_addons(self, st, tab):
        """tab: "mine", the ones in the game, or "more", the ones to get."""
        x, w = self.x, self.w
        if self.market != "looking" and time.time() - self.market_time > 600:
            self.look_for_addons()
        mine = self.addons()
        have = {a.id for a in mine if a.asi}
        to_get = [o for o in self.offers if o.id not in have or o.id in [g.id for g in self.getting]]
        updates = [a.update for a in mine if a.update]
        both = tab == "mine" and len(updates) > 1
        self.head(st, "Add-ons", "Home", 180 if both else 0)
        if both and not self.getting:
            st.button("all", x + w - 166, EDGE + 9, 157, 44, "Update All", lambda: self.get_addons(updates), "update", "go", 15, "Gets the newest version of each.")
        y = EDGE + 62 + GAP
        tw = (w - GAP) / 2
        for i, (key, name, icon, n, words) in enumerate((("mine", "My Add-ons", "puzzle", len(mine), "The ones in your game."),
                                                         ("more", "Get More", "plus", len(to_get), "The ones you don't have yet."))):
            bx = x + i * (tw + GAP)
            st.control("tab-" + key, bx, y, tw, 54, lambda k=key: self.tab(k, ("mine", "more")), words, ("on", "lit") if key == tab else ("glass", "on"))
            st.icon(icon, bx + 32, y + 27, 26)
            st.text(bx + 54, y + 27, name, 18, INK, SEMI, most=tw - 120)
            if n:
                st.text(bx + tw - 22, y + 27, str(n), 18, INK, BOLD, anchor="e")
        y += 54 + GAP
        self.bar(st, "Switch one off, update it, or take it out of your game." if tab == "mine" else "One press, and it's in your game the next time you start it.")
        if not self.game.found():
            self.titled(st, x, y, w, 74, "Pick your game folder first", "It's the one with the mods folder in it.", "folder", w - 260)
            return st.button("pick", x + w - 172, y + 14, 158, 46, "Pick Folder", self.pick_folder, None, "go", 15)
        st.open_area(y - 6, y + self.room(st, y) + GAP - 4)
        y = self.my_addons(st, 6, mine) if tab == "mine" else self.more_addons(st, 6, to_get)
        st.close_area(y - GAP + 10)

    def addon_button(self, st, x, y, w, offer, label, c=None):
        """Gets it, or its newer version; or says that it's on its way, or what has to come first."""
        if offer.id in [o.id for o in self.getting]:
            return st.text(x + w / 2, y + 23, "Getting it..." if self.getting[0].id == offer.id else "Waiting...", 15, SUB, SEMI, anchor="center", most=w)
        kw = {"also": c} if c else {}
        if _vtuple(offer.needs) > (_vtuple(VERSION) or (0,)):
            return st.button("get-" + offer.id, x, y, w, 46, "Update SolaceVI", lambda: self.go("fixes"), None, "quiet", 14, f"It needs SolaceVI {offer.needs} or newer.", **kw)
        st.button("get-" + offer.id, x, y, w, 46, label, lambda: self.get_addons([offer]), "get" if label == "Get" else "update", "go", 15,
                  f"Gets {offer.name} {offer.version} and puts it in your game.", **kw)

    def my_addons(self, st, y, mine):
        x, w = self.x, self.w
        if not mine:
            self.titled(st, x, y, w, 74, "No Add-ons Yet", "They add new things to the menu in the game. Get one here.", "puzzle", w - 260)
            st.button("none", x + w - 172, y + 14, 158, 46, "Get More", lambda: self.tab("more", ("mine", "more")), "plus", "go", 15)
            return y + 74 + GAP
        play = Addons(self.game.mods).running()
        n = sum(bool(a.asi and (a.on and a.ran if play else a.on is not False)) for a in mine)
        st.pane(x, y, w, 56)
        st.image(st.g.dot(11, ui.rgb(GOOD if play and n else SUB)), x + 28, y + 28, "center")
        st.text(x + 46, y + 28, (many(n, "add-on is running in your game.", "add-ons are running in your game.") if play else
                                 "Your game isn't open. " + many(n, "add-on starts with it.", "add-ons start with it.")), 16, INK, SEMI, most=w - 66)
        y += 56 + GAP
        for a in mine:
            c, right = None, x + w - 14
            if a.on is None:
                st.pane(x, y, w, 74)
            else:
                c = st.control("a-" + a.id, x, y, w, 74, lambda k=a.id: self.switch_addon(k), "Off: it stays in your mods folder and does nothing.")
                st.switch(c, x + w - 78, y + 22, a.on)
                right = x + w - 94
            kw = {"also": c} if c else {}
            if a.asi:
                right -= 136
                st.button("out-" + (a.id or a.asi), right, y + 14, 136, 46, "Uninstall", lambda a=a: self.ask_take_out(a), "trash", "inrow", 15, f"Takes {a.name} out of your game. It asks first.", **kw)
                if a.update:
                    right -= 136 + 10
                    self.addon_button(st, right, y + 14, 136, a.update, "Update", c)
            st.icon("puzzle", x + 42, y + 37, 34)
            most = right - x - 78 - 16
            st.text(x + 78, y + 24, Said(a.name), 17, INK, SEMI, most=most)
            if not a.asi:
                words = "I can't find its file. It leaves this list the next time you play."
            elif a.update:
                words = ("An older version." if not a.version else f"Version {a.version}.") + (f" {a.update.version} is out." if a.version != a.update.version else " A newer build of it is out.")
            elif not a.version:
                words = "Its name and version show once you've played with it."
            elif a.on is None:
                words = f"Version {a.version}. It's ready the next time you start the game."
            else:
                words = f"Version {a.version}, by {a.author}."
                if not a.on:
                    words += " Switched off."
                elif play:
                    words += " Running now." if a.ran else " Not running. Start the game again to load it."
                elif not a.ran:
                    words += " It wasn't running the last time you played."
            sub = st.text(x + 78, y + 50, words, 14.5, WARN if a.update else SUB, most=most)
            if c and not a.update:
                c.subs = [sub]
            y += 74 + GAP
        return y

    def more_addons(self, st, y, to_get):
        x, w = self.x, self.w
        if not to_get:
            say = {"failed": ("Couldn't get the list", "Are you online? The add-ons you have still work.", "warn"),
                   "ok": ("You have them all" if self.offers else "Nothing here yet", "New add-ons show up here when they come out.", "check" if self.offers else "puzzle")}.get(self.market, ("Looking for add-ons...", "One moment.", "update"))
            self.titled(st, x, y, w, 74, *say, w - 260)
            if self.market == "failed":
                st.button("retry", x + w - 172, y + 14, 158, 46, "Try Again", lambda: (self.look_for_addons(), self.again()), None, "go", 15)
            y += 74 + GAP
        for o in to_get:
            about = Said(o.about.get(self.langs.now) or o.about["en"])
            n = len(st.lines(about, 15, MEDIUM, w - 270, 2))
            h = 82 + n * 21
            if o.page:
                st.control("page-" + o.id, x, y, w, h, lambda u=o.page: webbrowser.open(u), f"Opens the page of {o.name}, with pictures and what's new.")
            else:
                st.pane(x, y, w, h)
            st.icon("puzzle", x + 42, y + h / 2, 34)
            st.text(x + 78, y + 26, Said(o.name), 18, INK, SEMI, most=w - 270)
            st.words(x + 78, y + 53, about, 15, "#d9cdf2", MEDIUM, w - 270, 21 / 15, 2)
            st.text(x + 78, y + h - 24, f"Version {o.version}, by {o.author}, {o.size / 1048576:.1f} MB", 13.5, SUB, most=w - 270)
            self.addon_button(st, x + w - 172, y + h / 2 - 23, 158, o, "Get")
            y += h + GAP
        self.titled(st, x, y, w, 74, "On Our Discord", "Ideas, help, and add-ons that people are working on.", "chat", w - 260)
        st.button("discord", x + w - 172, y + 14, 158, 46, "Our Discord", self.open_discord, None, "quiet", 15, "Opens our Discord.")
        y += 74 + GAP
        words = ("This is a list of your own, from the folder addons-to-try in your mods folder. Delete that folder to see the real one again." if try_folder(self.game.mods) else
                 "Only the SolaceVI team can put an add-on on this list, and the app checks that you get exactly that file. Get other ones only from people you trust: each add-on is a mod that runs in your game.")
        n = len(st.lines(words, 15, MEDIUM, w - 100))
        st.pane(x, y, w, 40 + n * 22, r=18)
        st.icon("info", x + 42, y + 20 + n * 11, 28)
        st.words(x + 78, y + 30, words, 15, SUB, MEDIUM, w - 100, 22 / 15)
        return y + 40 + n * 22 + GAP

    def toggle(self, key, cfg):
        on = self.cfg.get(cfg) is False
        self.remember(**{cfg: on})
        c = next((c for c in self.st.controls if c.key == key), None)
        if c:
            self.st.flip(c, on)
        if cfg == "update_check":
            if on:
                self.check_update()
            else:
                self.update_info, self.update_state = None, "off"

    def p_language(self, st, _):
        x, w = self.x, self.w
        self.head(st, "Language", "Settings")
        self.bar(st, "Pick one. The menu in the game changes with it.")
        top = EDGE + 62 + GAP
        codes = list(self.langs.names)

        def pick(code):
            self.speak(code)
            self.again()

        def draw(i, y):
            code = codes[i]
            c = st.control(code, x, y + 2, w, 56, lambda: pick(code))
            name = Said(self.langs.names[code])
            st.text(x + 28, y + 30, name, 17, INK, SEMI)
            if code in self.langs.unchecked:
                at = x + 28 + st.wide(name, 17, SEMI) + 24
                c.subs = [st.text(at, y + 30, "New, and still being checked by people who speak it", 14, SUB, most=x + w - 60 - at)]
            if code == self.langs.now:
                st.icon("check", x + w - 34, y + 30, 24, GOOD)
        st.open_area(top, top + self.room(st, top) + GAP - 4, (len(codes), 66, draw))

    def p_how(self, st, _):
        x, w = self.x, self.w
        first = len(self.trail) == 2
        self.head(st, "How It Works", "Home" if first else "Settings")
        self.bar(st, "That's all. You can read this again in Settings.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        have = self.game.found()
        for n, (title, words, button) in enumerate((
                ("Your game folder" if have else "Pick your game folder", "It's already filled in for you. You only change it if you move your game." if have else
                 "The folder your game runs from, with the mods folder in it. You do this once.", None if have else ("Pick Folder", self.pick_folder, "folder")),
                ("Save a look in the game", "Hold R3 and press d-pad Left, or press F3. In My Looks, save what you're wearing. It shows up here by itself.", None),
                ("Share it, or add one", "Press Share on a look and paste the code to a friend. Got a code? Add it here, and it's in your game right away.", ("Our Discord", self.open_discord, "chat")))):
            st.pane(x, y, w, 118, r=18)
            st.image(st.g.dot(44, (112, 58, 240)), x + 48, y + 59, "center")
            st.text(x + 48, y + 59, str(n + 1), 21, INK, BOLD, anchor="center")
            most = w - 110 - (220 if button else 0)
            st.text(x + 92, y + 33, title, 19, INK, BOLD, most=most)
            st.words(x + 92, y + 64, words, 15, SUB, MEDIUM, most, limit=2)
            if button:
                st.button(f"how{n}", x + w - 212, y + 34, 192, 50, button[0], button[1], button[2], "go" if n == 0 else "quiet", 16)
            y += 118 + GAP
        st.button("done", x + w - 240, y, 240, 54, "Got It", self.back, "check", "go", 18)
        st.close_area(y + 54 + 10)

    def p_about(self, st, _):
        x, w = self.x, self.w
        self.head(st, "About and Credits", "Settings")
        self.bar(st, "Thank you to everyone on this page.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        st.pane(x, y, w, 88, r=18)
        for i, (what, who) in enumerate(MADE_BY):
            st.text(x + 24, y + 28 + i * 32, what, 16, SUB, MEDIUM)
            st.text(x + w - 24, y + 28 + i * 32, Said(who), 18, INK, BOLD, anchor="e")
        y += 88 + GAP
        for title, words in (
                (Said(f"{NAME} {VERSION}"), "Save, wear and share outfits and characters for Jason and Lucia. In the game it's a menu of its own: hold R3 and press d-pad Left, or press F3."),
                ("Where your looks are", Said(self.lib.root) if self.lib else "Pick your game folder first."),
                ("Credits", "The wardrobe, body shape and weather engine by ACDevkit and contributors (MIT License). Body Shape and Face Shape research by Modmee, KLVS and Z-ROX. "
                 "Snow on the Ground research from Dynamic Weather & Seasons by lagman-kgierek. ViceHook by Ethan Aldrich (MIT License). The Sora font by The Sora Project Authors and the Onest font by The Onest Project Authors "
                 "(SIL Open Font License). The licences are in the licenses folder.")):
            n = len(st.lines(words, 15, MEDIUM, w - 48))
            h = 62 + n * 22
            st.pane(x, y, w, h, r=18)
            st.text(x + 24, y + 28, title, 18, INK, BOLD)
            st.words(x + 24, y + 58, words, 15, SUB, MEDIUM, w - 48, 22 / 15)
            y += h + GAP
        st.close_area(y - GAP + 10)

    # ---- the theme maker ----
    COLOURS = (("panel", "Background", False), ("text", "Words", False), ("accent", "Accent", False), ("accent2", "Second accent", True), ("header", "Header", True),
               ("subtext", "Descriptions", True), ("select", "Selected row", True), ("select_text", "Selected words", True), ("outline_color", "Edge", True))
    STYLES = (("select_style", "Selected row", SELECT_STYLES), ("header_style", "Header", HEADER_STYLES), ("icons", "Icons", ICON_STYLES),
              ("font", "Lettering", FONTS), ("top_line", "Top line", ("Off", "On")))
    SIZES = (("opacity", "How solid"), ("round", "Corners"), ("text_size", "Text size"), ("outline", "Edge"), ("glow", "Header light"))

    def make_theme(self, item=None):
        """A new theme, or a saved one to change (saved over it)."""
        if not self.need_lib():
            return
        self.theme = {"item": item, "vals": dict(item.data) if item else dict(READY_THEMES[0][1]), "ready": 0 if not item else -1}
        self.theme_name.set(item.name if item else "")
        self.go("maker")

    def p_maker(self, st, _):
        x, w, t = self.x, self.w, self.theme
        self.head(st, "Change the Theme" if t["item"] else "Make a Theme", "Cancel", 170)
        st.button("save", x + w - 156, EDGE + 9, 146, 44, "Save", self.save_theme, "check", "go", 16, "Saves it, here and in the game.")
        self.bar(st, "The picture on the right shows how the menu will look.")
        top = EDGE + 62 + GAP
        room = self.room(st, top)
        pw = min(372, w * 0.4)
        lw = w - pw - GAP
        px = x + lw + GAP
        st.pane(px, top, pw, room, r=18)
        k = min((pw - 44) / 332, (room - 44) / 408)
        self.show_theme = lambda: st.part("prev", lambda: self.preview(st, t["vals"], px + (pw - 332 * k) / 2, top + (room - 400 * k) / 2, k))
        self.show_theme()
        st.open_area(top - 6, top + room + GAP - 4)
        y = 6
        st.pane(x, y, lw, 60)
        st.text(x + 20, y + 30, "Name", 15.5, INK, SEMI)
        st.field("theme-name", x + 150, y + 8, lw - 160, 44, self.theme_name)
        y += 60 + 8
        names = [n for n, _ in READY_THEMES] + ["Standard look"]
        self.stepper(st, x, y, lw, "Start from", "ready", lambda: names[t["ready"]] if t["ready"] >= 0 else "Your theme", lambda d: self.use_ready((t["ready"] + d) % len(names)),
                     "Ready-made themes. Left and right go through them.")
        y += 54 + 8
        cw = (lw - 2 * 8) / 3
        for i, (key, name, free) in enumerate(self.COLOURS):
            cx, cy = x + (i % 3) * (cw + 8), y + (i // 3) * 66
            c = st.control("colour-" + key, cx, cy, cw, 58, lambda k=key, n=name: self.pick_colour(k, n), "Press to pick a color." + (" Delete puts it back to automatic." if free else ""),
                           more={"Delete": lambda k=key: self.reset_colour(k)} if free else None)
            c.subs = [0]  # its second line, drawn below

            def draw(key=key, name=name, cx=cx, cy=cy, c=c, free=free):
                have = t["vals"].get(key)
                col = have or theme_look(t["vals"]).get("edge" if key == "outline_color" else key, "#888888")
                st.image(st.g.dot(26, ui.rgb(col)), cx + 26, cy + 29, "center")
                st.text(cx + 48, cy + 19, name, 13.5, INK, SEMI, most=cw - 54)
                c.subs = [st.text(cx + 48, cy + 40, col.upper() if have or not free else "Automatic", 13, SUB)]
            st.part("c-" + key, draw, True)
        y += 3 * 66
        for key, name, opts in self.STYLES:
            self.stepper(st, x, y, lw, name, key, lambda k=key, o=opts: o[theme_look(t["vals"])[k]],
                         lambda d, k=key, o=opts: self.set_theme(k, (theme_look(t["vals"])[k] + d) % len(o)))
            y += 54 + 8
        for key, name in self.SIZES:
            self.slider(st, x, y, lw, name, key)
            y += 54 + 8
        st.close_area(y + 4)

    def stepper(self, st, x, y, w, name, key, value, turn, help_="Left and right change it."):
        """A row with a value between two arrows."""
        tag = "v-" + key

        def draw():
            st.text(x + w - 44 - 95, y + 27, value(), 15, INK, SEMI, anchor="center", most=180)

        def move(d):
            turn(d)
            st.part(tag, draw, True)
        c = st.control("turn-" + key, x, y, w, 54, lambda: move(1), help_, more={"turn": move})
        st.text(x + 20, y + 27, name, 15.5, INK, SEMI)
        st.button("less-" + key, x + w - 48 - 190 - 38, y + 8, 38, 38, "", lambda: move(-1), None, "inrow", also=c)
        st.icon("back", x + w - 48 - 190 - 20, y + 27, 17)
        st.button("next-" + key, x + w - 46, y + 8, 38, 38, "", lambda: move(1), None, "inrow", also=c)
        st.icon("right", x + w - 26, y + 27, 17)
        st.part(tag, draw, True)

    def slider(self, st, x, y, w, name, key):
        lo, hi, _ = THEME_NUMBERS[key]
        a, b = x + 170, x + w - 86

        def draw():
            v = theme_look(self.theme["vals"])[key]
            at = a + (b - a) * (v - lo) / (hi - lo)
            self.line(st, a, b, y + 27, "#1c0d3e")
            self.line(st, a, at, y + 27, "#a77bff")
            st.image(st.g.dot(20, (255, 255, 255)), at, y + 27, "center")
            st.text(x + w - 20, y + 27, f"{v}%", 14.5, INK, SEMI, anchor="e")

        def put(v):
            self.set_theme(key, int(max(lo, min(hi, v))))
            st.part("v-" + key, draw, True)
        st.control("size-" + key, x, y, w, 54, None, "Drag it, or use left and right.",
                   more={"drag": lambda at: put(round(lo + (hi - lo) * (at - a) / (b - a))), "turn": lambda d: put(theme_look(self.theme["vals"])[key] + 2 * d)})
        st.text(x + 20, y + 27, name, 15.5, INK, SEMI)
        st.part("v-" + key, draw, True)

    def set_theme(self, key, v):
        self.theme["vals"][key] = v
        self.show_theme()

    def use_ready(self, n):
        self.theme["ready"] = n
        self.theme["vals"] = dict(READY_THEMES[n][1] if n < len(READY_THEMES) else STANDARD_THEME)
        self.again()

    def pick_colour(self, key, name):
        v = self.theme["vals"]
        now = v.get(key) or theme_look(v).get("edge" if key == "outline_color" else key, "#888888")
        got = colorchooser.askcolor(color=now, parent=self, title=self.st.say_it(name))
        if got and got[1]:
            v[key] = got[1].upper()
            self.again()

    def reset_colour(self, key):
        if self.theme["vals"].pop(key, None):
            self.again()

    def save_theme(self):
        t = self.theme
        old = t["item"]
        data = {"v": 1, **{k: v for k, v in t["vals"].items() if k != "v" and v not in (None, "")}}
        try:
            item = Item(kind=THEMES, name=self.theme_name.value() or "My Theme", data=data)
            if old:
                item.file, item.created, item.pinned, item.saved_by = old.file, old.created, old.pinned, old.saved_by
                if item.name.lower() != old.name.lower() and item.name.lower() in self.lib.names(THEMES):
                    item.name = self.lib.unique_name(THEMES, item.name)
                item = self.lib.write(item)
            else:
                item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}.", "err")
        self.load()
        self.home_to(("looks", "more"), ("list", THEMES), ("look", (THEMES, item.file)))
        self.say(f"Saved \u201c{item.name}\u201d. " + ("Put it on again in the game to see the change." if old else "In the game it's in Settings, under Themes."), "ok")

    # ---- the library and the game folder ----
    def load(self):
        """Reads the saves again."""
        self.stamp = self.lib.stamp() if self.lib else None
        self.saves = {k: self.lib.items(k) if self.lib else [] for k in KIND_TITLE}
        self.names.clear()
        self.names.update(i.name for items in self.saves.values() for i in items)

    def open_library(self, first=False):
        self.lib = None
        if self.game.found():
            brought, left = self.game.bring_over()
            if left:
                self.after(800, lambda: self.say(f"{left} of your old saves and settings couldn't be copied yet. Restart the app to try again.", "warn"))
            elif brought:
                self.after(800, lambda: self.say(f"Brought {brought} of your saves and settings over. The old folder stays as a backup.", "ok"))
            try:
                self.lib = Library(self.game.library_root())
            except OSError as e:
                self.after(300, lambda e=e: self.say(f"Can't use that folder: {e}.", "err"))
            if self.lib and not self.cfg.get("migrated"):
                n = migrate_old_library(old_app_dir() / "outfits", self.lib)
                self.remember(migrated=True)
                if n:
                    self.after(800, lambda: self.say(f"Brought {many(n, 'outfit')} over from the old app.", "ok"))
        self.langs = lang.Languages(self.game.data, lambda t: t in self.names or t in self.addon_names)
        if self.cfg.get("language"):  # picked before the game folder was
            self.speak(self.cfg["language"])
        else:
            self.speak()
        self.load()
        self.trouble = self.find_trouble()
        if not first:
            self.again()

    def speak(self, code=None):
        """The app in another language, picked here (code), or by the menu or Windows (None)."""
        if code in self.langs.names:
            self.langs.choose(code)
            self.remember(language="" if self.game.found() else code)  # the game folder keeps it, for the menu too
        self.st.speak(self.langs.tr, self.langs.other_letters())
        for f in (self.find, self.code, self.name, self.theme_name):
            f.retell()

    def need_lib(self):
        if not self.lib:
            self.say("Pick your game folder first. It's in Settings.", "warn")
        return bool(self.lib)

    def set_folder(self, text):
        g = GameDir(text)
        if not g.found():
            return self.say("There's no mods folder in that one. Pick the folder your game runs from.", "warn")
        self.game = g
        self.market_time = 0
        self.remember(game_folder=str(g.mods.parent))
        self.open_library()
        self.say("That's the one. Your looks are here now.", "ok")

    def pick_folder(self):
        d = filedialog.askdirectory(parent=self, title=self.st.say_it(PICK_TITLE))
        if d:
            self.set_folder(d)

    def open_folder(self):
        open_path(self.game.mods.parent)

    def open_discord(self):
        webbrowser.open(DISCORD_INVITE)

    def poll(self):
        """The game saves into the same folder: anything new, changed or gone shows up within a second."""
        changed = False
        if self.lib and self.lib.stamp() != self.stamp:
            self.load()
            changed = self.page in ("home", "looks", "list", "look", "parts", "pick")
        self.tell_vimp()
        t = self.find_trouble()
        if (t or {}).get("what") != (self.trouble or {}).get("what"):
            changed = changed or self.page in ("home", "fixes", "settings", "how")
        self.trouble = t
        if self.langs.refresh():  # picked in the menu
            self.speak()
            changed = True
        if self.page == "addons" and self.game.found() and not self.st.layer:  # one put in or taken out by hand, the game started or closed
            now = Addons(self.game.mods).stamp()
            changed = changed or now != self.addon_stamp
            self.addon_stamp = now
        if changed:
            self.again()
        self.after(1000, self.poll)

    def tell_vimp(self):
        """Our menu on a VI:MP server on this PC shows these saves too, to clone from: it gets copies when they change."""
        now = self.stamp if self.lib else None
        if now is None or now == getattr(self, "_vimp_stamp", None):
            return
        self._vimp_stamp = now
        try:
            mods = [self.game.mods]
            for folder in GameDir.recorded():
                m = GameDir(folder).mods
                if m and m not in mods:
                    mods.append(m)
            story_to_vimp(mods)
        except OSError:
            pass  # that folder can't be written just now: the next change tries again


def main():
    App().mainloop()


if __name__ == "__main__":
    main()
