"""
outfit_manager.py - Outfit & Body Manager (the desktop app).

The same library as the in-game menu (R3 + d-pad Left, or F3): save an outfit, a body type or both in game and it's
here; import a code here and it's in the menu straight away. Share codes copy to the clipboard for Discord. When a newer
version is out, a banner at the top offers to update.

Needs omcore.py next to it.   Run:  python outfit_manager.py
"""
import json
import os
import sys
import threading
import time
import tkinter as tk
import tkinter.font as tkfont
import urllib.request
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from omcore import (APP_NAME, BODIES, BODY_CONTROLS, BODY_GROUPS, BOTH, BOUNCE_CONTROLS, DISCORD_INVITE, FACE_CONTROLS,
                    FACE_SECTIONS, FIT_CONTROLS, OUTFITS, RELEASES_API, REPO, SIZE_RANGE, CodeError, GameDir, Item, Library,
                    LiveLink, blank_shape, decode, encode, migrate_old_library, person_name, tidy_shape, update_offer)

# ---------------------------------------------------------------------------------------------------------------------
# Edit this to change the example shown in the game folder box and the quick start. It's only a hint.
# ---------------------------------------------------------------------------------------------------------------------
PLACEHOLDER_FOLDER = r"C:\Users\you\AppData\Local\AmericasLauncher\sources\vodka\target\release"
PLACEHOLDER_HINT = "The folder your emulator runs from (the one with the mods folder in it)"

try:
    from version import VERSION
except ImportError:
    VERSION = "1.2.0"

# ---- look -----------------------------------------------------------------------------------------------------------
BG = "#0b0d12"         # the window
HEADER = "#0e1117"
CARD = "#141821"       # cards
CARD2 = "#1a1f2b"      # raised things on cards: fields, chips, secondary buttons
CARD3 = "#222838"      # hover
LINE = "#252b38"       # hairlines
SELECT = "#253252"
TEXT, TEXT2, MUTED, FAINT = "#eef1f7", "#b7bfd0", "#7e879b", "#565e70"
ACCENT, ACCENT_HI, ACCENT_LO = "#5b8cff", "#7ba3ff", "#4a76e0"
VIOLET = "#8b6cff"
SUCCESS, WARN, DANGER = "#3ecf8e", "#f5b02e", "#ef5b5b"
DISCORD, DISCORD_HI = "#5865f2", "#6d78f5"
FONT, FONT_SEMI, MONO = "Segoe UI", "Segoe UI Semibold", "Consolas"

KIND_TITLE = {OUTFITS: "Outfits", BODIES: "Body Types", BOTH: "Outfit + Body"}
KIND_ONE = {OUTFITS: "Outfit", BODIES: "Body type", BOTH: "Outfit + Body"}
THING = {OUTFITS: "outfit", BODIES: "body type", BOTH: "outfit + body"}
MENU_PAGE = {OUTFITS: "My Outfits", BODIES: "My Body Types", BOTH: "My Outfit + Body"}
DISCORD_PERKS = ("Outfits, body types and full looks from other players",
                 "Show off yours and see what people think",
                 "Setup help, and update news first")


def pick_fonts(root):
    """Segoe UI on Windows; on other systems the closest font there is (the look stays the same)."""
    global FONT, FONT_SEMI, MONO
    fams = set(tkfont.families(root))
    for f in ("Segoe UI", "Inter", "Helvetica Neue", "DejaVu Sans"):
        if f in fams:
            FONT = f
            break
    FONT_SEMI = "Segoe UI Semibold" if "Segoe UI Semibold" in fams else FONT
    for f in ("Consolas", "Cascadia Mono", "DejaVu Sans Mono"):
        if f in fams:
            MONO = f
            break


def semi(size):
    """A semibold font: Segoe UI Semibold where there is one, else bold."""
    return (FONT_SEMI, size) if FONT_SEMI != FONT else (FONT, size, "bold")


def semi_font(size):
    return tkfont.Font(family=FONT_SEMI, size=size) if FONT_SEMI != FONT else tkfont.Font(family=FONT, size=size, weight="bold")


# ---------------------------------------------------------------------------------------------------------------------
# settings
# ---------------------------------------------------------------------------------------------------------------------

def app_dir():
    base = os.environ.get("APPDATA") or str(Path.home() / ".local" / "share")
    return Path(base) / "OutfitBodyManager"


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


def pretty(key):
    return key.replace("_", " ").capitalize()


def describe(tok):
    if tok.startswith("live:"):
        return "Live piece", tok[5:], ""
    if tok.startswith("="):
        parts = tok[1:].split(":")
        return "Worn piece", parts[0], " / ".join(parts[1:])
    if tok.startswith("wear:"):
        return "Character look", tok[5:].split(":")[0], "look " + tok.rsplit(":", 1)[-1]
    if tok.startswith("look:"):
        return "Character look", "", "look " + tok[5:]
    return "Wardrobe item", tok, ""


# ---------------------------------------------------------------------------------------------------------------------
# widgets
# ---------------------------------------------------------------------------------------------------------------------

def mix(a, b, t):
    ra = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    rb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(x + (y - x) * t):02x}" for x, y in zip(ra, rb))


def round_rect(c, x1, y1, x2, y2, r, **kw):
    r = max(0, min(r, (x2 - x1) / 2, (y2 - y1) / 2))
    pts = [x1 + r, y1, x2 - r, y1, x2, y1, x2, y1 + r, x2, y2 - r, x2, y2, x2 - r, y2, x1 + r, y2, x1, y2, x1, y2 - r,
           x1, y1 + r, x1, y1]
    return c.create_polygon(pts, smooth=True, splinesteps=24, **kw)


def ease(t):
    return 1 - (1 - t) ** 3


class Tween:
    """A colour that moves smoothly to a new value (about 120 ms), calling paint(colour) on each step."""

    def __init__(self, widget, color, paint, steps=8, ms=15):
        self.w, self.cur, self.paint, self.steps, self.ms = widget, color, paint, steps, ms
        self.job = None

    def _stop(self):
        if self.job:
            try:
                self.w.after_cancel(self.job)
            except tk.TclError:
                pass
            self.job = None

    def to(self, color):
        self._stop()
        start, n = self.cur, [0]

        def step():
            n[0] += 1
            self.cur = mix(start, color, ease(n[0] / self.steps)) if n[0] < self.steps else color
            self.paint(self.cur)
            self.job = self.w.after(self.ms, step) if n[0] < self.steps else None
        step()

    def set(self, color):
        self._stop()
        self.cur = color
        self.paint(color)


class Button(tk.Canvas):
    """A rounded "pill" button: it lights up under the mouse, sinks a little when pressed, and works from the keyboard
    (Tab to it, then Enter or Space)."""
    STYLES = {  # fill, hover, pressed, text   (None = the background it sits on)
        "primary": (ACCENT, ACCENT_HI, ACCENT_LO, "#ffffff"),
        "secondary": (CARD2, CARD3, "#1c2230", TEXT),
        "ghost": (None, CARD2, CARD3, TEXT2),
        "danger": (CARD2, "#3a1f24", "#2d181c", "#ff8a8a"),
        "discord": (DISCORD, DISCORD_HI, "#4752c4", "#ffffff"),
        "warn": (WARN, "#ffc451", "#d9951c", "#1a1405"),
        "light": ("#ffffff", "#e8ecff", "#d6dcf5", "#1c2a52"),
    }
    SIZES = {"sm": (30, 14, 9), "md": (38, 20, 10), "lg": (46, 26, 11)}  # height, side padding, text size

    def __init__(self, parent, text, command, style="secondary", size="md", width=None, icon=None):
        self.bgc = parent.cget("bg")
        super().__init__(parent, bg=self.bgc, highlightthickness=0, bd=0, cursor="hand2", takefocus=1)
        self.command, self.style, self.icon = command, style, icon
        self.h, self.padx, fsize = self.SIZES[size]
        self.font = semi_font(fsize)
        self.fixed_w = width
        self.enabled, self.inside, self.down, self.focused = True, False, False, False
        self.tw = Tween(self, self._rest(), self._fill)
        self.set_text(text)
        for ev, fn in (("<Enter>", self._enter), ("<Leave>", self._leave), ("<ButtonPress-1>", self._press),
                       ("<ButtonRelease-1>", self._release), ("<KeyPress-Return>", self._key), ("<KeyPress-space>", self._key),
                       ("<FocusIn>", lambda e: self._ring(True)), ("<FocusOut>", lambda e: self._ring(False))):
            self.bind(ev, fn)

    def _rest(self):
        return self.STYLES[self.style][0] or self.bgc

    def set_text(self, text):
        self.text = text
        label = f"{self.icon}  {text}" if self.icon else text
        self.w = self.fixed_w or self.font.measure(label) + 2 * self.padx
        self.configure(width=self.w, height=self.h + 4)
        self._draw()

    def _draw(self, offset=0):
        self.delete("all")
        fg = self.STYLES[self.style][3]
        cur = self.tw.cur if self.enabled else mix(self.tw.cur, self.bgc, 0.55)
        self.ring_id = round_rect(self, 1, 1, self.w - 1, self.h + 3, (self.h + 2) / 2, fill="",
                                  outline=ACCENT_HI if self.focused and self.enabled else "", width=2)
        self.body = round_rect(self, 2, 2 + offset, self.w - 2, self.h + 2 + offset, self.h / 2, fill=cur, outline="")
        label = f"{self.icon}  {self.text}" if self.icon else self.text
        self.create_text(self.w / 2, self.h / 2 + 2 + offset, text=label, font=self.font,
                         fill=fg if self.enabled else mix(fg, self.bgc, 0.5))

    def _fill(self, color):
        if hasattr(self, "body"):
            self.itemconfigure(self.body, fill=color if self.enabled else mix(color, self.bgc, 0.55))

    def _ring(self, on):
        self.focused = on
        self.itemconfigure(self.ring_id, outline=ACCENT_HI if on and self.enabled else "")

    def _enter(self, _):
        self.inside = True
        if self.enabled:
            self.tw.to(self.STYLES[self.style][1])

    def _leave(self, _):
        self.inside = False
        if self.down:
            self.down = False
            self._draw()
        if self.enabled:
            self.tw.to(self._rest())

    def _press(self, _):
        if not self.enabled:
            return
        self.down = True
        self.tw.set(self.STYLES[self.style][2])
        self._draw(offset=1)

    def _release(self, _):
        if not self.down:
            return
        self.down = False
        self._draw()
        self.tw.to(self.STYLES[self.style][1] if self.inside else self._rest())
        if self.inside and self.enabled:
            self.after(10, self.command)

    def _key(self, _):
        if self.enabled:
            self.tw.set(self.STYLES[self.style][2])
            self.after(90, lambda: self.tw.to(self._rest()))
            self.command()

    def invoke(self):
        if self.enabled:
            self.command()

    def enable(self, flag=True):
        self.enabled = flag
        self.configure(cursor="hand2" if flag else "arrow")
        self._draw()


class Card(tk.Canvas):
    """A panel with rounded corners. Put widgets in .inner."""

    def __init__(self, parent, pad=18, radius=16, fill=CARD, auto=False, **kw):
        """auto: the card is as tall as what's in it (else it fills the height it's given)."""
        super().__init__(parent, bg=parent.cget("bg"), highlightthickness=0, bd=0, **kw)
        self.pad, self.radius, self.fill, self.auto = pad, radius, fill, auto
        self.inner = tk.Frame(self, bg=fill)
        self.win = self.create_window(pad, pad, window=self.inner, anchor="nw")
        self.bind("<Configure>", self._resize)
        if auto:
            self.configure(height=1)
            self.inner.bind("<Configure>", self._fit)
            self.after_idle(self._fit)  # also when the window isn't shown yet (dialogs size themselves before they appear)

    def _fit(self, _=None):
        if not self.winfo_exists():
            return
        want = self.inner.winfo_reqheight() + 2 * self.pad
        if int(self.cget("height")) != want:
            self.configure(height=want)

    def _resize(self, e):
        self.delete("bgshape")
        round_rect(self, 0, 0, e.width - 1, e.height - 1, self.radius, fill=self.fill, outline=LINE, tags="bgshape")
        self.tag_lower("bgshape")
        self.itemconfigure(self.win, width=max(e.width - 2 * self.pad, 1))
        if not self.auto:
            self.itemconfigure(self.win, height=max(e.height - 2 * self.pad, 1))


def fit_cards(w):
    for c in w.winfo_children():
        fit_cards(c)
    if isinstance(w, Card) and w.auto:
        w._fit()


class Segmented(tk.Canvas):
    """Tabs as one rounded bar; the highlight slides to the one you pick."""

    def __init__(self, parent, items, command, show_counts=True):
        super().__init__(parent, bg=parent.cget("bg"), highlightthickness=0, bd=0, height=42, cursor="hand2")
        self.items, self.command, self.show_counts = items, command, show_counts  # [(key, label)]
        self.counts = {k: 0 for k, _ in items}
        self.sel = items[0][0]
        self.x = None
        self.hover = None
        self.job = None
        self.font = semi_font(9)
        self.small = tkfont.Font(family=FONT, size=8)
        self.bind("<Configure>", lambda e: self._place_now())
        self.bind("<Button-1>", self._click)
        self.bind("<Motion>", self._motion)
        self.bind("<Leave>", lambda e: self._set_hover(None))

    def _slots(self):
        w = max(self.winfo_width(), 60)
        sw = (w - 8) / len(self.items)
        return [(4 + i * sw, 4 + (i + 1) * sw) for i in range(len(self.items))]

    def _index(self, k):
        return [x for x, _ in self.items].index(k)

    def _place_now(self):
        self.x = self._slots()[self._index(self.sel)][0]
        self._draw()

    def _draw(self):
        self.delete("all")
        w = max(self.winfo_width(), 60)
        round_rect(self, 0, 0, w - 1, 41, 21, fill=CARD2, outline="")
        slots = self._slots()
        sw = slots[0][1] - slots[0][0]
        if self.hover is not None and self.hover != self.sel:
            a, b = slots[self._index(self.hover)]
            round_rect(self, a, 4, b, 37, 17, fill=CARD3, outline="")
        if self.x is None:
            self.x = slots[self._index(self.sel)][0]
        round_rect(self, self.x, 4, self.x + sw, 37, 17, fill=ACCENT, outline="")
        for (k, label), (a, b) in zip(self.items, slots):
            on = k == self.sel
            n = self.counts.get(k, 0)
            tw = self.font.measure(label)
            if not self.show_counts:  # 1.2.0: tabs without a count (the Character Editor's)
                self.create_text((a + b) / 2, 21, text=label, font=self.font, fill="#ffffff" if on else TEXT2)
                continue
            cw = self.small.measure(str(n)) + 12
            x0 = (a + b) / 2 - (tw + 6 + cw) / 2
            self.create_text(x0, 21, text=label, font=self.font, anchor="w", fill="#ffffff" if on else TEXT2)
            round_rect(self, x0 + tw + 6, 13, x0 + tw + 6 + cw, 29, 8, fill=mix(ACCENT, "#ffffff", 0.22) if on else CARD3, outline="")
            self.create_text(x0 + tw + 6 + cw / 2, 21, text=str(n), font=self.small, fill="#ffffff" if on else MUTED)

    def _which(self, x):
        for (k, _), (a, b) in zip(self.items, self._slots()):
            if a <= x <= b:
                return k
        return None

    def _motion(self, e):
        self._set_hover(self._which(e.x))

    def _set_hover(self, k):
        if k != self.hover:
            self.hover = k
            self._draw()

    def _click(self, e):
        k = self._which(e.x)
        if k and k != self.sel:
            self.command(k)

    def select(self, k, animate=True):
        if self.job:
            self.after_cancel(self.job)
            self.job = None
        self.sel = k
        target = self._slots()[self._index(k)][0]
        if not animate or self.x is None:
            self.x = target
            return self._draw()
        start, n = self.x, [0]

        def step():
            n[0] += 1
            self.x = start + (target - start) * ease(n[0] / 12)
            self._draw()
            self.job = self.after(14, step) if n[0] < 12 else None
        step()

    def set_counts(self, counts):
        if counts != self.counts:
            self.counts = dict(counts)
            self._draw()


class Field(tk.Frame):
    """A text box with a hint and a soft border that turns blue while you type in it."""

    def __init__(self, parent, hint, mono=False, icon=None):
        super().__init__(parent, bg=CARD2, highlightthickness=1, highlightbackground=LINE, highlightcolor=LINE)
        self.hint = hint
        if icon:
            tk.Label(self, text=icon, bg=CARD2, fg=MUTED, font=(FONT, 10)).pack(side="left", padx=(12, 0))
        self.entry = tk.Entry(self, bg=CARD2, fg=FAINT, insertbackground=TEXT, relief="flat", bd=0, highlightthickness=0,
                              font=(MONO if mono else FONT, 10), disabledbackground=CARD2)
        self.entry.pack(fill="both", expand=True, padx=12, ipady=9)
        self.empty = True
        self._show_hint()
        self.entry.bind("<FocusIn>", self._in)
        self.entry.bind("<FocusOut>", self._out)

    def _show_hint(self):
        self.entry.delete(0, "end")
        self.entry.insert(0, self.hint)
        self.entry.configure(fg=FAINT)
        self.empty = True

    def _in(self, _):
        self.configure(highlightbackground=ACCENT, highlightcolor=ACCENT)
        if self.empty:
            self.entry.delete(0, "end")
            self.entry.configure(fg=TEXT)
            self.empty = False

    def _out(self, _):
        self.configure(highlightbackground=LINE, highlightcolor=LINE)
        if not self.entry.get():
            self._show_hint()

    def value(self):
        return "" if self.empty else self.entry.get().strip()

    def set(self, text):
        self.entry.delete(0, "end")
        if text:
            self.entry.insert(0, text)
            self.entry.configure(fg=TEXT)
            self.empty = False
        elif self.focus_get() is self.entry:
            self.empty = False
        else:
            self._show_hint()

    def bind_entry(self, ev, fn):
        self.entry.bind(ev, fn, add="+")


def chip(parent, text, fg=TEXT2, bg=CARD2):
    return tk.Label(parent, text=text, bg=bg, fg=fg, font=(FONT, 9), padx=10, pady=3)


def logo(parent, size=38):
    """The app's mark: a rounded tile in the accent colours with OB on it."""
    c = tk.Canvas(parent, width=size, height=size, bg=parent.cget("bg"), highlightthickness=0)
    steps = 12
    for i in range(steps):  # a soft diagonal gradient, drawn as rounded tiles shrinking towards one corner
        t = i / (steps - 1)
        inset = i * 0.6
        round_rect(c, inset, inset, size - 1 - inset * 0.2, size - 1 - inset * 0.2, size * 0.3 - inset * 0.3,
                   fill=mix(VIOLET, ACCENT, t), outline="")
    c.create_text(size / 2, size / 2 + 1, text="OB", fill="#ffffff", font=(FONT, int(size * 0.3), "bold"))
    return c


def gradient_line(parent, height=2):
    line = tk.Canvas(parent, height=height, bg=parent.cget("bg"), highlightthickness=0)

    def paint(e):
        line.delete("all")
        for x in range(0, e.width, 3):
            line.create_line(x, height / 2, x + 3, height / 2, fill=mix(ACCENT, VIOLET, x / max(e.width, 1)), width=height)
    line.bind("<Configure>", paint)
    return line


class Toast:
    """A short message that slides up from the bottom of the window and goes away by itself."""
    COLORS = {"ok": SUCCESS, "warn": WARN, "err": DANGER, "info": ACCENT}

    def __init__(self, root):
        self.root = root
        self.frame = tk.Frame(root, bg="#1d2330", highlightthickness=1, highlightbackground="#323a4c")
        self.dot = tk.Canvas(self.frame, width=10, height=10, bg="#1d2330", highlightthickness=0)
        self.dot.pack(side="left", padx=(16, 0))
        self.label = tk.Label(self.frame, bg="#1d2330", fg=TEXT, font=(FONT, 10), padx=12, pady=11, wraplength=640,
                              justify="left")
        self.label.pack(side="left", padx=(0, 6))
        self.jobs = []
        self.y = 90
        self.text = ""

    def _cancel(self):
        for j in self.jobs:
            try:
                self.root.after_cancel(j)
            except tk.TclError:
                pass
        self.jobs = []

    def show(self, text, kind="info"):
        self._cancel()
        self.text = text
        self.dot.delete("all")
        self.dot.create_oval(1, 1, 9, 9, fill=self.COLORS.get(kind, ACCENT), outline="")
        self.label.configure(text=text)
        self.frame.lift()
        self._slide(self.y, -24, lambda: self.jobs.append(self.root.after(6500 if kind == "err" else 4200, self.hide)))

    def hide(self):
        self._cancel()
        self._slide(self.y, 90, None)

    def _slide(self, a, b, then):
        n = [0]

        def step():
            n[0] += 1
            self.y = a + (b - a) * ease(n[0] / 12)
            self.frame.place(relx=0.5, rely=1.0, y=self.y, anchor="s")
            if n[0] < 12:
                self.jobs.append(self.root.after(14, step))
            elif then:
                then()
        step()


# ---------------------------------------------------------------------------------------------------------------------
# dialogs
# ---------------------------------------------------------------------------------------------------------------------

class Dialog(tk.Toplevel):
    def __init__(self, parent, title, width):
        super().__init__(parent, bg=BG)
        self.withdraw()
        self.title(title)
        self.transient(parent)
        self.resizable(False, False)
        self.width = width
        gradient_line(self, 3).pack(fill="x")
        self.bind("<Escape>", lambda e: self.destroy())

    def present(self):
        self.update_idletasks()
        fit_cards(self)
        self.update_idletasks()
        p = self.master
        w, h = max(self.width, self.winfo_reqwidth()), self.winfo_reqheight()
        x = p.winfo_rootx() + (p.winfo_width() - w) // 2
        y = p.winfo_rooty() + max((p.winfo_height() - h) // 3, 20)
        self.geometry(f"{w}x{h}+{max(x, 0)}+{max(y, 0)}")
        self.deiconify()
        try:
            self.grab_set()
        except tk.TclError:
            pass
        self.focus_set()

    def heading(self, parent, title, sub=""):
        tk.Label(parent, text=title, bg=BG, fg=TEXT, font=semi(16), anchor="w", justify="left",
                 wraplength=self.width - 60).pack(fill="x")
        if sub:
            tk.Label(parent, text=sub, bg=BG, fg=TEXT2, font=(FONT, 10), anchor="w", justify="left",
                     wraplength=self.width - 60).pack(fill="x", pady=(4, 0))


def ask_text(parent, title, label, initial=""):
    d = Dialog(parent, title, 460)
    box = tk.Frame(d, bg=BG)
    box.pack(fill="both", expand=True, padx=26, pady=(22, 24))
    d.heading(box, label)
    f = Field(box, "")
    f.set(initial)
    f.pack(fill="x", pady=(14, 20))
    out = {}

    def ok(_=None):
        out["v"] = f.value()
        d.destroy()

    row = tk.Frame(box, bg=BG)
    row.pack(fill="x")
    Button(row, "Save", ok, "primary").pack(side="right")
    Button(row, "Cancel", d.destroy, "ghost").pack(side="right", padx=(0, 6))
    f.bind_entry("<Return>", ok)
    d.present()
    f.entry.focus_set()
    f.entry.select_range(0, "end")
    d.wait_window()
    return out.get("v") or None


def ask_combine(parent, lib):
    """An outfit and a body type from the library, saved together as one outfit + body. -> Item or None."""
    outfits, bodies = lib.items(OUTFITS), lib.items(BODIES)
    d = Dialog(parent, "Combine", 540)
    box = tk.Frame(d, bg=BG)
    box.pack(fill="both", expand=True, padx=26, pady=(22, 24))
    d.heading(box, "Put an outfit and a body type together",
              "In game, My Outfit + Body puts both on at once. The outfit decides whose it is (Jason or Lucia).")
    vals = {}
    for label, items in (("OUTFIT", outfits), ("BODY TYPE", bodies)):
        tk.Label(box, text=label, bg=BG, fg=MUTED, font=semi(8), anchor="w").pack(fill="x", pady=(16, 6))
        names = [f"{i.name}  ({i.who.capitalize()})" if i.who else i.name for i in items]
        cb = ttk.Combobox(box, values=names, state="readonly", font=(FONT, 10), style="App.TCombobox")
        if names:
            cb.current(0)
        cb.pack(fill="x", ipady=5)
        vals[label] = (cb, items)
    tk.Label(box, text="NAME", bg=BG, fg=MUTED, font=semi(8), anchor="w").pack(fill="x", pady=(16, 6))
    name_f = Field(box, "Leave empty to use the outfit's name")
    name_f.pack(fill="x", pady=(0, 20))
    out = {}

    def ok(_=None):
        (ocb, oitems), (bcb, bitems) = vals["OUTFIT"], vals["BODY TYPE"]
        if ocb.current() < 0 or bcb.current() < 0:
            return
        o, b = oitems[ocb.current()], bitems[bcb.current()]
        out["v"] = Item(kind=BOTH, name=name_f.value() or o.name, who=o.who, outfit=o.outfit, shape=dict(b.shape))
        d.destroy()

    row = tk.Frame(box, bg=BG)
    row.pack(fill="x")
    Button(row, "Save", ok, "primary").pack(side="right")
    Button(row, "Cancel", d.destroy, "ghost").pack(side="right", padx=(0, 6))
    d.present()
    d.wait_window()
    return out.get("v")


def discord_card(parent, app, compact=False):
    """Why the Discord is worth joining, and the button. Plain facts, no prizes."""
    fill = "#171a35"
    card = Card(parent, pad=18, fill=fill, auto=True)
    inner = card.inner
    tk.Label(inner, text="JOIN THE COMMUNITY", bg=fill, fg="#9aa3ff", font=semi(8), anchor="w").pack(fill="x")
    tk.Label(inner, text="Find your next look on our Discord", bg=fill, fg=TEXT, font=semi(13), anchor="w").pack(fill="x", pady=(4, 8))
    for p in (DISCORD_PERKS[:2] if compact else DISCORD_PERKS):
        r = tk.Frame(inner, bg=fill)
        r.pack(fill="x", pady=1)
        tk.Label(r, text="\u2713", bg=fill, fg=SUCCESS, font=semi(9)).pack(side="left")
        tk.Label(r, text=p, bg=fill, fg=TEXT2, font=(FONT, 9), anchor="w").pack(side="left", padx=(8, 0))
    Button(inner, "Join the Discord", app.open_discord, "discord", size="sm" if compact else "md").pack(anchor="w", pady=(12, 0))
    return card


class QuickStart(Dialog):
    def __init__(self, app):
        super().__init__(app, f"{APP_NAME} - Quick start", 680)
        self.app = app
        box = tk.Frame(self, bg=BG)
        box.pack(fill="both", expand=True, padx=28, pady=(22, 0))
        self.heading(box, "Welcome to Outfit & Body Manager", "Three things to know, and you're set.")
        steps = (
            ("Pick your game folder",
             "The folder your emulator runs from, the one with the mods folder in it. Usually it's filled in for you: "
             f"install.bat notes where it put the menu. For example:\n{PLACEHOLDER_FOLDER}", ("Pick folder", self.pick)),
            ("In game: R3 + d-pad Left, or F3",
             "Hold R3 (press the right stick in) and press d-pad Left, or press F3. Save what you're wearing, your body "
             "shape, or both, and put any of them on whenever you like. The menu also has the whole Wardrobe and Body Shape.",
             None),
            ("Share and import",
             "Select something here and press Share to copy its code. Paste someone's code below and press Import: it's in "
             "your game's menu straight away, even while you play.", None),
        )
        for n, (title, text, action) in enumerate(steps, 1):
            card = Card(box, pad=16, auto=True)
            card.pack(fill="x", pady=(16 if n == 1 else 10, 0))
            row = tk.Frame(card.inner, bg=CARD)
            row.pack(fill="both", expand=True)
            badge = tk.Canvas(row, width=30, height=30, bg=CARD, highlightthickness=0)
            badge.pack(side="left", anchor="n", padx=(0, 14))
            badge.create_oval(1, 1, 29, 29, fill=ACCENT, outline="")
            badge.create_text(15, 15, text=str(n), fill="white", font=semi(11))
            col = tk.Frame(row, bg=CARD)
            col.pack(side="left", fill="both", expand=True)
            head = tk.Frame(col, bg=CARD)
            head.pack(fill="x")
            tk.Label(head, text=title, bg=CARD, fg=TEXT, font=semi(11), anchor="w").pack(side="left")
            if action:
                Button(head, action[0], action[1], "primary", size="sm").pack(side="right")
            tk.Label(col, text=text, bg=CARD, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=520).pack(fill="x", pady=(4, 0))
        discord_card(box, app, compact=True).pack(fill="x", pady=(10, 0))
        foot = tk.Frame(self, bg=BG)
        foot.pack(fill="x", padx=28, pady=(16, 22))
        Button(foot, "Let's go", self.destroy, "primary").pack(side="right")
        self.present()

    def pick(self):
        self.grab_release()
        self.app.pick_folder()
        self.lift()
        try:
            self.grab_set()
        except tk.TclError:
            pass


class ShareDialog(Dialog):
    def __init__(self, app, item: Item):
        super().__init__(app, "Share", 640)
        self.app, self.item = app, item
        box = tk.Frame(self, bg=BG)
        box.pack(fill="both", expand=True, padx=26, pady=(22, 0))
        self.heading(box, f"Share \u201c{item.name}\u201d", f"A code for this {THING[item.kind]}. Anyone with the app can import it.")
        self.code = encode(item)
        t = tk.Text(box, height=5, wrap="char", bg=CARD2, fg=TEXT2, relief="flat", font=(MONO, 9), highlightthickness=1,
                    highlightbackground=LINE, padx=12, pady=10)
        t.insert("1.0", self.code)
        t.configure(state="disabled")
        t.pack(fill="x", pady=(16, 0))
        acts = tk.Frame(box, bg=BG)
        acts.pack(fill="x", pady=(12, 0))
        self.copy_btn = Button(acts, "Copy code", self.copy, "primary")
        self.copy_btn.pack(side="left")
        self.msg = tk.Label(acts, text="", bg=BG, fg=SUCCESS, font=semi(9))
        self.msg.pack(side="left", padx=12)
        tk.Label(acts, text=f"{len(self.code)} characters", bg=BG, fg=MUTED, font=(FONT, 9)).pack(side="right")
        card = Card(box, pad=14, fill="#171a35", auto=True)
        card.pack(fill="x", pady=(18, 0))
        tk.Label(card.inner, text="Post it in our Discord so other players can wear it too.", bg=card.fill, fg=TEXT2,
                 font=(FONT, 10), anchor="w").pack(side="left")
        Button(card.inner, "Open Discord", app.open_discord, "discord", size="sm").pack(side="right")
        foot = tk.Frame(self, bg=BG)
        foot.pack(fill="x", padx=26, pady=18)
        Button(foot, "Done", self.destroy, "secondary").pack(side="right")
        self.present()

    def copy(self):
        self.clipboard_clear()
        self.clipboard_append(self.code)
        self.copy_btn.set_text("Copied")
        self.msg.configure(text="Paste it in Discord or send it to a friend.")
        self.app.say(f"Code for \u201c{self.item.name}\u201d copied.", "ok")


# ---------------------------------------------------------------------------------------------------------------------
# main window
# ---------------------------------------------------------------------------------------------------------------------

class App(tk.Tk):
    def __init__(self, check_updates=True):
        super().__init__()
        pick_fonts(self)
        self.cfg = load_config()
        self.game = GameDir(self.cfg.get("game_folder"))
        if not self.game.found():
            auto = GameDir.recorded() or find_game_folders()  # where install.bat put the menu, else a search
            if auto:
                self.game = GameDir(auto[0])
                update_config(game_folder=str(auto[0]))
        self.lib = None
        self.kind = OUTFITS
        self.cur = None           # the selected Item
        self.items = {}
        self._stamp = None
        self.update_info = None
        self.banner_card = None
        self.fix_script = "?"
        self.title(APP_NAME)
        self.geometry("1400x900")
        self.minsize(1260, 820)
        self.configure(bg=BG)
        self.styles()
        self.columnconfigure(0, weight=1)
        self.rowconfigure(2, weight=1)
        self.build_header()
        # 1.2.0: a side bar with the app's sections; the library is one, the Character Editor another
        body = tk.Frame(self, bg=BG)
        body.grid(row=2, column=0, sticky="nsew")
        body.columnconfigure(1, weight=1)
        body.rowconfigure(0, weight=1)
        self.side = Sidebar(body, [("library", "Library", "library"), ("editor", "Character Editor", "editor"),
                                   ("import", "Import a Code", "import")],
                            self.show_view, extras=[("Join the Discord", "discord", self.open_discord),
                                                    ("Quick start", "help", lambda: QuickStart(self)),
                                                    ("About", "about", self.show_about)])
        self.side.grid(row=0, column=0, sticky="nsw")
        self.views = tk.Frame(body, bg=BG)
        self.views.grid(row=0, column=1, sticky="nsew")
        self.views.columnconfigure(0, weight=1)
        self.views.rowconfigure(0, weight=1)
        self.lib_view = tk.Frame(self.views, bg=BG)
        self.lib_view.grid(row=0, column=0, sticky="nsew")
        self.lib_view.columnconfigure(0, weight=1)
        self.lib_view.rowconfigure(2, weight=1)
        self.build_banner()
        self.build_folder_bar()
        self.build_main()
        self.build_bottom()
        self.editor = EditorView(self.views, self)
        self.editor.grid(row=0, column=0, sticky="nsew", padx=24)
        self.view = "library"
        self.lib_view.tkraise()
        self.toast = Toast(self)
        self.open_library(first=True)
        if not self.cfg.get("tutorial_seen"):
            update_config(tutorial_seen=True)
            self.after(500, lambda: QuickStart(self))
        if self.cfg.get("install_fixed_note"):
            # 1.1.3: install.bat moved the menu into the mods folder the player picked, after an earlier installer had put
            # it where the game never loaded it. Told once, in 1.1.x only.
            update_config(install_fixed_note=False)
            if VERSION.startswith(("1.1.", "1.2.")):
                self.after(900, lambda: messagebox.showinfo(
                    APP_NAME, "Outfit & Body Manager is in the right mods folder now.\n\nAn installer bug had put the in-game "
                    "menu in a folder the game didn't load it from, so it never showed up. That's fixed, and any outfits "
                    "saved there were brought over. Sorry about that!"))
        self.after(1000, self.poll)
        if check_updates:
            self.after(1500, self.check_update)

    # ---- look ----
    def styles(self):
        st = ttk.Style(self)
        st.theme_use("clam")
        for name, h in (("List.Treeview", 48), ("Pieces.Treeview", 32)):
            st.layout(name, [("Treeview.treearea", {"sticky": "nswe"})])
            st.configure(name, background=CARD, fieldbackground=CARD, foreground=TEXT, rowheight=h, borderwidth=0,
                         font=(FONT, 10))
            st.map(name, background=[("selected", SELECT)], foreground=[("selected", "#ffffff")])
            st.configure(name + ".Heading", background=CARD, foreground=MUTED, relief="flat", borderwidth=0,
                         font=semi(8), padding=(10, 8))
            st.map(name + ".Heading", background=[("active", CARD)])
        st.configure("App.Vertical.TScrollbar", background=CARD2, troughcolor=CARD, bordercolor=CARD, lightcolor=CARD2,
                     darkcolor=CARD2, arrowcolor=CARD, gripcount=0, relief="flat", arrowsize=0, width=8)
        st.map("App.Vertical.TScrollbar", background=[("active", CARD3), ("!active", CARD2)])
        st.configure("App.TCombobox", fieldbackground=CARD2, background=CARD2, foreground=TEXT, arrowcolor=TEXT2,
                     bordercolor=LINE, lightcolor=CARD2, darkcolor=CARD2, padding=6)
        st.map("App.TCombobox", fieldbackground=[("readonly", CARD2)], foreground=[("readonly", TEXT)],
               selectbackground=[("readonly", CARD2)], selectforeground=[("readonly", TEXT)])
        self.option_add("*TCombobox*Listbox.background", CARD2)
        self.option_add("*TCombobox*Listbox.foreground", TEXT)
        self.option_add("*TCombobox*Listbox.selectBackground", SELECT)
        self.option_add("*TCombobox*Listbox.font", (FONT, 10))

    def build_header(self):
        bar = tk.Frame(self, bg=HEADER)
        bar.grid(row=0, column=0, sticky="ew")
        left = tk.Frame(bar, bg=HEADER)
        left.pack(side="left", padx=(24, 0), pady=16)
        logo(left).pack(side="left")
        titles = tk.Frame(left, bg=HEADER)
        titles.pack(side="left", padx=(14, 0))
        top = tk.Frame(titles, bg=HEADER)
        top.pack(anchor="w")
        tk.Label(top, text="Outfit & Body Manager", bg=HEADER, fg=TEXT, font=semi(15)).pack(side="left")
        tk.Label(top, text=f"v{VERSION}", bg=CARD2, fg=TEXT2, font=(FONT, 8), padx=8, pady=1).pack(side="left", padx=(10, 0))
        tk.Label(titles, text="Save, wear and share looks for Jason and Lucia", bg=HEADER, fg=MUTED,
                 font=(FONT, 9)).pack(anchor="w", pady=(2, 0))
        right = tk.Frame(bar, bg=HEADER)
        right.pack(side="right", padx=24)
        self.status_box = tk.Frame(right, bg=HEADER)
        self.status_box.pack(side="left")
        self.pill = tk.Label(self.status_box, bg=CARD2, fg=TEXT2, font=semi(9), padx=12, pady=6)
        self.pill.pack(side="left")
        self.fix_btn = Button(self.status_box, "Run install.bat", self.run_fix, "warn", size="sm")
        gradient_line(self, 2).grid(row=1, column=0, sticky="ew")

    def build_banner(self):
        """The update banner: hidden until a newer version is out."""
        self.banner = tk.Frame(self.lib_view, bg=BG)
        self.banner.grid(row=0, column=0, sticky="ew", padx=24)

    def show_banner(self, info):
        if self.banner_card is not None:
            return
        fill = "#16264a"
        card = Card(self.banner, pad=12, fill=fill, height=1)
        card.pack(fill="x", pady=(16, 0))
        self.banner_card = card
        row = card.inner
        dot = tk.Canvas(row, width=12, height=12, bg=fill, highlightthickness=0)
        dot.create_oval(1, 1, 11, 11, fill=SUCCESS, outline="")
        dot.pack(side="left", padx=(8, 10))
        tk.Label(row, text=f"Version {info['version']} is out", bg=fill, fg=TEXT, font=semi(11)).pack(side="left")
        tk.Label(row, text="   You're on " + VERSION + ". Updating keeps your outfits and body types.", bg=fill,
                 fg=TEXT2, font=(FONT, 10)).pack(side="left")
        Button(row, "Later", self.hide_banner, "ghost", size="sm").pack(side="right")
        if info.get("url"):
            Button(row, "What's new", lambda: webbrowser.open(info["url"]), "secondary", size="sm").pack(side="right", padx=(0, 6))
        self.update_btn = Button(row, "Update now", self.run_update, "light", size="sm")
        self.update_btn.pack(side="right", padx=(0, 6))
        n = [0]

        def grow():  # slides open
            n[0] += 1
            if self.banner_card is not card:
                return
            card.configure(height=max(1, int(60 * ease(n[0] / 12))))
            if n[0] < 12:
                self.after(16, grow)
        grow()

    def hide_banner(self):
        if self.banner_card is not None:
            self.banner_card.destroy()
            self.banner_card = None

    def build_folder_bar(self):
        row = tk.Frame(self.lib_view, bg=BG)
        row.grid(row=1, column=0, sticky="ew", padx=24, pady=(18, 16))
        row.columnconfigure(1, weight=1)
        tk.Label(row, text="GAME FOLDER", bg=BG, fg=MUTED, font=semi(8)).grid(row=0, column=0, padx=(2, 14))
        self.folder_field = Field(row, PLACEHOLDER_HINT)
        self.folder_field.grid(row=0, column=1, sticky="ew")
        self.folder_field.bind_entry("<Return>", lambda e: self.set_folder(self.folder_field.value()))
        if self.game.found():
            self.folder_field.set(str(self.game.mods.parent))
        Button(row, "Browse", self.pick_folder, "secondary").grid(row=0, column=2, padx=(10, 0))
        Button(row, "Open folder", self.open_folder, "ghost").grid(row=0, column=3, padx=(4, 0))

    def build_main(self):
        main = tk.Frame(self.lib_view, bg=BG)
        main.grid(row=2, column=0, sticky="nsew", padx=24)
        main.columnconfigure(1, weight=1)
        main.rowconfigure(0, weight=1)

        lib = Card(main, pad=18, width=390)
        lib.grid(row=0, column=0, sticky="nsw", padx=(0, 16))
        li = lib.inner
        head = tk.Frame(li, bg=CARD)
        head.pack(fill="x")
        tk.Label(head, text="Your library", bg=CARD, fg=TEXT, font=semi(13)).pack(side="left")
        self.lib_count = tk.Label(head, text="", bg=CARD, fg=MUTED, font=(FONT, 9))
        self.lib_count.pack(side="right")
        self.seg = Segmented(li, [(OUTFITS, "Outfits"), (BODIES, "Bodies"), (BOTH, "Both")], self.set_kind)
        self.seg.pack(fill="x", pady=(14, 12))
        self.search = Field(li, "Search your library")
        self.search.pack(fill="x", pady=(0, 12))
        self.search.bind_entry("<KeyRelease>", lambda e: self.refresh())
        foot = tk.Frame(li, bg=CARD)
        foot.pack(side="bottom", fill="x", pady=(12, 0))
        self.more_btn = Button(foot, "Combine an outfit and a body type", self.more_action, "secondary", size="sm", icon="+")
        self.more_btn.pack(side="left")
        holder = tk.Frame(li, bg=CARD)
        holder.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(holder, style="List.Treeview", columns=("who", "by"), show="tree", selectmode="browse")
        self.tree.column("#0", width=240, anchor="w")
        self.tree.column("who", width=70, anchor="w", stretch=False)
        self.tree.column("by", width=74, anchor="e", stretch=False)
        self.tree.tag_configure("odd", background="#161a24")
        sb = ttk.Scrollbar(holder, orient="vertical", command=self.tree.yview, style="App.Vertical.TScrollbar")
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.on_select())
        self.tree.bind("<Delete>", lambda e: self.delete())
        self.tree.bind("<F2>", lambda e: self.rename())
        self.empty_lib = tk.Label(holder, bg=CARD, fg=MUTED, font=(FONT, 10), justify="center")

        pv = Card(main, pad=24)
        pv.grid(row=0, column=1, sticky="nsew")
        self.pv = pv.inner
        self.empty = tk.Frame(self.pv, bg=CARD)
        mark = tk.Canvas(self.empty, width=64, height=64, bg=CARD, highlightthickness=0)
        round_rect(mark, 0, 0, 63, 63, 20, fill=CARD2, outline="")
        mark.create_text(32, 33, text="\u2726", fill=ACCENT_HI, font=(FONT, 22))
        mark.pack()
        tk.Label(self.empty, text="Pick something from your library", bg=CARD, fg=TEXT, font=semi(13)).pack(pady=(14, 0))
        tk.Label(self.empty, text="Its pieces or body sliders show here, ready to share.", bg=CARD, fg=MUTED,
                 font=(FONT, 10)).pack(pady=(4, 0))
        self.detail = tk.Frame(self.pv, bg=CARD)
        head = tk.Frame(self.detail, bg=CARD)
        head.pack(fill="x")
        acts = tk.Frame(head, bg=CARD)  # packed first: a long name never pushes the buttons out
        acts.pack(side="right", anchor="n", padx=(12, 0))
        self.edit_btn = Button(acts, "Edit body", self.edit_body, "secondary", size="sm", icon="\u270e")
        Button(acts, "Share", self.share, "primary", size="sm").pack(side="left")
        self.pin_btn = Button(acts, "Pin", self.toggle_pin, "secondary", size="sm")
        self.pin_btn.pack(side="left", padx=(6, 0))
        Button(acts, "Duplicate", self.duplicate, "secondary", size="sm").pack(side="left", padx=(6, 0))
        Button(acts, "Rename", self.rename, "secondary", size="sm").pack(side="left", padx=(6, 0))
        Button(acts, "Delete", self.delete, "danger", size="sm").pack(side="left", padx=(6, 0))
        left = tk.Frame(head, bg=CARD)
        left.pack(side="left", fill="x", expand=True)
        self.pv_name = tk.Label(left, bg=CARD, fg=TEXT, font=semi(20), anchor="w")
        self.pv_name.pack(fill="x")
        self.chips = tk.Frame(self.detail, bg=CARD)
        self.chips.pack(fill="x", pady=(10, 0))
        self.hint = tk.Label(self.detail, bg="#161d2e", fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", padx=14, pady=11)
        self.hint.pack(fill="x", pady=(18, 16))
        self.area = tk.Frame(self.detail, bg=CARD)
        self.area.pack(fill="both", expand=True)
        self.pieces_box = tk.Frame(self.area, bg=CARD)
        self.pieces = ttk.Treeview(self.pieces_box, style="Pieces.Treeview", columns=("n", "type", "item", "more"), show="headings",
                                   selectmode="none")
        for c, t, w, a in (("n", "#", 44, "e"), ("type", "PIECE", 130, "w"), ("item", "ID", 170, "w"), ("more", "DETAIL", 180, "w")):
            self.pieces.heading(c, text=t, anchor=a)
            self.pieces.column(c, width=w, anchor=a, stretch=(c == "more"))
        self.pieces.tag_configure("odd", background="#161a24")
        psb = ttk.Scrollbar(self.pieces_box, orient="vertical", command=self.pieces.yview, style="App.Vertical.TScrollbar")
        self.pieces.configure(yscrollcommand=psb.set)
        psb.pack(side="right", fill="y")
        self.pieces.pack(side="left", fill="both", expand=True)
        self.bars = tk.Canvas(self.area, bg=CARD, highlightthickness=0)
        self.bars.bind("<Configure>", lambda e: self.draw_bars())

    def build_bottom(self):
        row = tk.Frame(self.lib_view, bg=BG)
        row.grid(row=3, column=0, sticky="ew", padx=24, pady=(16, 24))
        self.bottom_row = row
        row.columnconfigure(0, weight=3, uniform="b")
        row.columnconfigure(1, weight=2, uniform="b")
        imp = Card(row, pad=18, height=200)
        imp.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        ii = imp.inner
        tk.Label(ii, text="Import a code", bg=CARD, fg=TEXT, font=semi(13), anchor="w").pack(fill="x")
        tk.Label(ii, text="Paste an OUTFIT1-, BODY1- or BOTH1- code from a friend or the Discord.", bg=CARD, fg=MUTED,
                 font=(FONT, 9), anchor="w").pack(fill="x", pady=(4, 14))
        line = tk.Frame(ii, bg=CARD)
        line.pack(fill="x")
        self.code_field = Field(line, "Paste a code here", mono=True)
        self.code_field.pack(side="left", fill="x", expand=True)
        self.code_field.bind_entry("<Return>", lambda e: self.import_code())
        Button(line, "Paste", self.paste, "secondary").pack(side="left", padx=(8, 0))
        Button(line, "Import", self.import_code, "primary").pack(side="left", padx=(6, 0))
        tk.Label(ii, text="It shows up in the game's menu right away, even while you play.", bg=CARD, fg=FAINT, font=(FONT, 9),
                 anchor="w").pack(fill="x", pady=(14, 0))
        discord_card(row, self).grid(row=0, column=1, sticky="nsew", padx=(8, 0))

    def edit_body(self):
        """1.2.0: the selected body type's sliders in the Character Editor (and in the game, with Live in game on)."""
        if not self.cur or self.cur.kind == OUTFITS:
            return
        self.show_view("editor")
        self.editor.tab = "body"
        self.editor.tabs.select("body")
        self.editor.apply_shape(self.cur.shape, self.cur.who or None)
        self.editor.queue_send()
        self.say(f"\u201c{self.cur.name}\u201d is in the Character Editor. Save keeps your changes as a new body type.", "info")

    def show_view(self, name):
        """The side bar: Library, Character Editor, or Import a Code (the library, with the code box ready)."""
        self.side.select(name)
        if name == "editor":
            self.editor.tkraise()
        else:
            self.lib_view.tkraise()
        if name == "import":
            self.code_field.entry.focus_set()
            self.code_field.entry.event_generate("<FocusIn>")
        self.view = name

    def say(self, text, kind="info"):
        self.toast.show(text, kind)

    def update_pill(self):
        script = None
        if not self.game.found():
            self.pill.configure(text="Game folder not set", bg=CARD2, fg=TEXT2)
        else:
            s = self.game.status()
            if not s["vicehook"]:
                self.pill.configure(text="\u25cf  ViceHook not installed", bg="#3a2c12", fg=WARN)
                script = "vicehook"
            elif not s["menu"]:
                self.pill.configure(text="\u25cf  In-game menu not installed", bg="#3a2c12", fg=WARN)
                script = "menu"
            elif self.menu_current() is False:
                # the game still has another version of the menu than this app (an install that couldn't replace it)
                self.pill.configure(text="\u25cf  In-game menu is out of date", bg="#3a2c12", fg=WARN)
                script = "outdated"
            else:
                self.pill.configure(text="\u25cf  Ready in game", bg="#12301f", fg=SUCCESS)
        if script == self.fix_script:
            return
        self.fix_script = script
        if script:
            self.fix_btn.set_text({"vicehook": "Install ViceHook", "outdated": "Update in-game menu"}.get(script, "Run install.bat"))
            self.fix_btn.pack(side="left", padx=(8, 0))
        else:
            self.fix_btn.pack_forget()

    def menu_current(self):
        """GameDir.menu_is_current for the menu next to this app, worked out again only when either file changes."""
        ours = scripts_dir() / "OutfitBodyManager.asi"
        key = []
        for p in (ours, (self.game.mods or Path(".")) / "OutfitBodyManager.asi"):
            try:
                st = p.stat()
                key.append((str(p), st.st_size, st.st_mtime_ns))
            except OSError:
                key.append((str(p), None))
        if getattr(self, "_menu_key", None) != key:
            self._menu_key, self._menu_now = key, self.game.menu_is_current(ours)
        return self._menu_now

    def run_fix(self):
        if not self.fix_script:
            return
        if self.fix_script == "outdated":
            why = self.game.install_menu(scripts_dir() / "OutfitBodyManager.asi")
            self.fix_script = "?"  # the pill is worked out again
            self.update_pill()
            if why:
                return self.say(f"Couldn't update the in-game menu: {why}.", "err")
            return self.say(f"The in-game menu is now {VERSION}. Start (or restart) the game to use it.", "ok")
        path = scripts_dir() / "install.bat"  # it offers to download and install ViceHook too
        if not path.is_file():
            messagebox.showerror(APP_NAME, f"install.bat wasn't found next to the app:\n{path}\n\n"
                                 "Download the latest release and run it from that folder.", parent=self)
            return
        try:
            run_script(path)
        except OSError as e:
            return self.say(f"Couldn't run install.bat: {e}", "err")
        self.say("install.bat is running in its own window. This app updates when it's done.", "info")

    # ---- updates ----
    def check_update(self, fetch=None):
        """Asks GitHub for the newest release on a worker thread; the banner shows when there's another version.
        fetch() -> the release as a dict (tests pass their own)."""
        if self.cfg.get("update_check") is False:
            return
        box = {}

        def get():
            req = urllib.request.Request(RELEASES_API.format(repo=release_repo()),
                                         headers={"User-Agent": "OutfitBodyManager-app", "Accept": "application/vnd.github+json"})
            with urllib.request.urlopen(req, timeout=8) as r:
                return json.loads(r.read().decode("utf-8"))

        def work():
            try:
                box["v"] = update_offer((fetch or get)(), VERSION)
            except Exception:
                box["v"] = None  # offline or GitHub busy: it looks again next time the app starts
            box["done"] = True

        def wait():  # tkinter only from this thread
            if not box.get("done"):
                return self.after(150, wait)
            if box.get("v"):
                self.update_info = box["v"]
                self.show_banner(box["v"])
        threading.Thread(target=work, daemon=True).start()
        self.after(150, wait)

    def run_update(self):
        path = scripts_dir() / "update.bat"
        if not path.is_file():
            if self.update_info and self.update_info.get("url"):
                webbrowser.open(self.update_info["url"])
            return self.say("update.bat isn't next to the app, so the download page is open instead.", "warn")
        try:
            run_script(path)
        except OSError as e:
            return self.say(f"Couldn't start the update: {e}", "err")
        self.say("The update is running in its own window. Close this app so it can replace it.", "info")

    # ---- the library ----
    def open_library(self, first=False):
        self.lib = None
        if self.game.found():
            try:
                self.lib = Library(self.game.library_root())
            except OSError as e:
                self.lib = None
                self.say(f"Can't use that folder: {e}", "err")
            if self.lib and not self.cfg.get("migrated"):
                n = migrate_old_library(old_app_dir() / "outfits", self.lib)
                update_config(migrated=True)
                if n:
                    self.after(800, lambda: self.say(f"Brought {n} outfit(s) over from the old app.", "ok"))
        elif not first:
            self.say("That folder has no mods folder. Pick the folder your emulator runs from.", "warn")
        self.update_pill()
        self.refresh()

    def set_folder(self, text):
        if not text:
            return
        g = GameDir(text)
        if not g.found():
            return self.say("That folder has no mods folder. Pick the folder your emulator runs from (the one with mods in it).", "warn")
        self.game = g
        update_config(game_folder=str(g.mods.parent))
        self.folder_field.set(str(g.mods.parent))
        self.open_library()
        self.say("Game folder set.", "ok")

    def pick_folder(self):
        d = filedialog.askdirectory(parent=self, title="The folder your emulator runs from (with the mods folder in it)")
        if d:
            self.set_folder(d)

    def open_folder(self):
        if not self.game.found():
            return self.say("Pick your game folder first.", "warn")
        open_path(self.game.mods.parent)

    def poll(self):
        """The game saves into the same folder: anything new, changed or gone shows up within a second."""
        if self.lib and self.lib.stamp() != self._stamp:
            self.refresh()
        self.update_pill()
        self.after(1000, self.poll)

    def set_kind(self, k):
        self.kind = k
        self.cur = None
        self.seg.select(k)
        self.refresh()

    def refresh(self, select_file=None):
        keep = select_file or (self.cur.file if self.cur and self.cur.kind == self.kind else None)
        self._stamp = self.lib.stamp() if self.lib else None
        self.tree.delete(*self.tree.get_children())
        every = self.lib.items(self.kind) if self.lib else []
        q = self.search.value().lower()
        items = [i for i in every if q in i.name.lower()] if q else every
        counts = {k: (len(self.lib.items(k)) if self.lib else 0) for k in (OUTFITS, BODIES, BOTH)}
        self.seg.set_counts(counts)
        if self.seg.sel != self.kind:
            self.seg.select(self.kind, animate=False)
        total = sum(counts.values())
        self.lib_count.configure(text=f"{total} saved" if self.lib else "")
        if self.lib and self.kind == BOTH:
            self.more_btn.set_text("Combine an outfit and a body type")
            self.more_btn.pack(side="left")
        else:
            self.more_btn.pack_forget()
        self.items = {i.file: i for i in items}
        for n, i in enumerate(items):
            self.tree.insert("", "end", iid=i.file, text=("  \u2605 " if i.pinned else "   ") + i.name, tags=("odd",) if n % 2 else (),
                             values=(i.who.capitalize() if i.who else "Anyone", "in game" if i.saved_by == "game" else "app"))
        if items:
            self.empty_lib.place_forget()
        else:
            if not self.lib:
                msg = "Pick your game folder above\nto see your library."
            elif q:
                msg = f"Nothing called \u201c{self.search.value()}\u201d."
            else:
                msg = (f"No {KIND_TITLE[self.kind].lower()} saved yet.\n\nIn game, open the menu (R3 + Left, or F3)\n"
                       "and save one, or import a code below.\n\nLooking for ideas? Players share\ntheirs in our Discord.")
            self.empty_lib.configure(text=msg)
            self.empty_lib.place(relx=0.5, rely=0.42, anchor="center")
        if keep and keep in self.items:
            self.tree.selection_set(keep)
            self.tree.see(keep)
            self.show(self.items[keep])
        else:
            self.show(None)

    def on_select(self):
        sel = self.tree.selection()
        item = self.items.get(sel[0]) if sel else None
        if item is not self.cur:
            self.show(item)

    def show(self, item):
        self.cur = item
        if not item:
            self.detail.pack_forget()
            self.empty.place(relx=0.5, rely=0.45, anchor="center")
            return
        self.empty.place_forget()
        self.detail.pack(fill="both", expand=True)
        self.pv_name.configure(text=item.name)
        self.pin_btn.set_text("Unpin" if item.pinned else "Pin")
        if item.kind == OUTFITS:
            self.edit_btn.pack_forget()
        elif not self.edit_btn.winfo_ismapped():
            self.edit_btn.pack(side="left", padx=(0, 6), before=self.edit_btn.master.winfo_children()[1])
        for w in self.chips.winfo_children():
            w.destroy()
        who = item.who.capitalize() if item.who else "Anyone"
        set_n = sum(len(item.shape.get(g, {})) for g in ("body", "face", "fit"))
        chips = [(KIND_ONE[item.kind], "#a9bdff", "#1b2547"), (who, TEXT2, CARD2)]
        if item.kind != BODIES:
            chips.append((f"{len(item.pieces())} pieces", TEXT2, CARD2))
        if item.kind != OUTFITS:
            chips.append((f"{set_n} sliders", TEXT2, CARD2))
            chips.append((f"size {item.shape.get('size', 100):.0f}%", TEXT2, CARD2))
            for key, label in (("face_of", "Face"), ("body_of", "Body")):
                if item.shape.get(key):
                    chips.append((f"{label}: {person_name(item.shape[key])}", "#e3c6ff", "#2a1f45"))
        if item.created:
            when = time.strftime("%b %d, %Y", time.localtime(item.created))
            chips.append(("saved " + when + (" in game" if item.saved_by == "game" else ""), MUTED, CARD2))
        for text, fg, bg in chips:
            chip(self.chips, text, fg, bg).pack(side="left", padx=(0, 6))
        page = MENU_PAGE[item.kind]
        if item.kind == BODIES:
            hint = f"In game: open the menu  \u203a  {page}  \u203a  pick it  \u203a  A / Enter applies it to whoever you're playing."
        else:
            hint = f"In game: open the menu  \u203a  {page}  \u203a  pick it  \u203a  A / Enter puts it on. It's {who}'s, so play as {who}."
        self.hint.configure(text=hint)
        self.pieces_box.pack_forget()
        self.bars.pack_forget()
        if item.kind != BODIES:
            self.pieces.delete(*self.pieces.get_children())
            for n, t in enumerate(item.pieces(), 1):
                self.pieces.insert("", "end", values=(n, *describe(t)), tags=("odd",) if n % 2 == 0 else ())
        if item.kind == BOTH:
            n = sum(len(item.shape.get(g, {})) for g in ("body", "face", "fit"))
            self.bars.configure(height=max(60, -(-n // 2) * 30 + 16))
            self.bars.pack(side="bottom", fill="x", pady=(14, 0))
        if item.kind != BODIES:
            self.pieces_box.pack(side="top", fill="both", expand=True)
        else:
            self.bars.pack(fill="both", expand=True)
        self.after(10, self.draw_bars)

    def draw_bars(self):
        c = self.bars
        c.delete("all")
        item = self.cur
        if not item or item.kind == OUTFITS:
            return
        rows = [(pretty(k), v, g) for g in ("body", "face", "fit") for k, v in sorted(item.shape.get(g, {}).items())]
        if not rows:
            return c.create_text(c.winfo_width() / 2, 40, text="Nothing set: this is the character's own body.", fill=MUTED, font=(FONT, 11))
        w = max(c.winfo_width(), 400)
        colw = (w - 20) / 2
        per = -(-len(rows) // 2)
        for idx, (label, v, g) in enumerate(rows):
            col, r = divmod(idx, per)
            x0, y = 6 + col * colw, 8 + r * 30
            c.create_text(x0, y + 10, anchor="w", fill=TEXT2, font=(FONT, 9), text=label + ("" if g == "body" else f" ({g})"))
            tx0, tx1 = x0 + 150, x0 + colw - 58
            mid, half = (tx0 + tx1) / 2, (tx1 - tx0) / 2
            round_rect(c, tx0, y + 6, tx1, y + 14, 4, fill=CARD2, outline="")
            span = 10.0 if g == "fit" else 100.0
            end = mid + half * max(-1.0, min(1.0, v / span))
            if abs(end - mid) >= 2:
                round_rect(c, min(mid, end), y + 6, max(mid, end), y + 14, 4, outline="", fill=ACCENT if v >= 0 else WARN)
            c.create_line(mid, y + 3, mid, y + 17, fill=FAINT)
            c.create_text(x0 + colw - 12, y + 10, anchor="e", fill=TEXT, font=semi(9), text=f"{v:+g}")

    # ---- actions ----
    def need_lib(self):
        if not self.lib:
            self.say("Pick your game folder first (the box at the top).", "warn")
            return False
        return True

    def share(self):
        if self.cur:
            try:
                return ShareDialog(self, self.cur)
            except CodeError as e:
                self.say(f"Can't make a code: {e}", "err")

    def rename(self):
        if not self.cur or not self.need_lib():
            return
        new = ask_text(self, "Rename", "A new name", self.cur.name)
        if not new or new == self.cur.name:
            return
        try:
            item = self.lib.rename(self.cur, new)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't rename: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Renamed to \u201c{item.name}\u201d. The game shows the new name too.", "ok")

    def toggle_pin(self):
        if not self.cur or not self.need_lib():
            return
        try:
            item = self.lib.set_pinned(self.cur, not self.cur.pinned)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't change it: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"\u201c{item.name}\u201d " + ("is pinned to the top, here and in game." if item.pinned else "is back in its place."), "ok")

    def duplicate(self):
        if not self.cur or not self.need_lib():
            return
        try:
            item = self.lib.duplicate(self.cur)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't copy it: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Made a copy: \u201c{item.name}\u201d. It's in the game's menu too.", "ok")

    def delete(self):
        if not self.cur or not self.need_lib():
            return
        if messagebox.askyesno("Delete", f"Delete \u201c{self.cur.name}\u201d?\n\nIt's gone from the game's menu too.", parent=self):
            name = self.cur.name
            self.lib.delete(self.cur)
            self.cur = None
            self.refresh()
            self.say(f"Deleted \u201c{name}\u201d.")

    def paste(self):
        try:
            self.code_field.set(self.clipboard_get().strip())
        except tk.TclError:
            self.say("Your clipboard is empty.", "warn")

    def import_code(self, raw=None):
        raw = (raw if raw is not None else self.code_field.value()).strip()
        if not raw:
            return self.say("Paste a code first.", "warn")
        if not self.need_lib():
            return
        try:
            item = decode(raw)
        except CodeError as e:
            return self.say(f"That code doesn't work: {e}", "err")
        same = self.lib.find_same(item)
        self.code_field.set("")
        self.kind = item.kind
        self.seg.select(item.kind)
        if same:
            self.refresh(select_file=same.file)
            return self.say(f"You already have this as \u201c{same.name}\u201d. Nothing was added twice.", "warn")
        try:
            item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Imported \u201c{item.name}\u201d. It's in your game's menu straight away.", "ok")
        return item

    def more_action(self):
        if self.kind == BOTH:
            self.combine()


    def combine(self):
        if not self.need_lib():
            return
        if not self.lib.items(OUTFITS) or not self.lib.items(BODIES):
            return self.say("Save at least one outfit and one body type first, then combine them here.", "warn")
        item = ask_combine(self, self.lib)
        if not item:
            return
        same = self.lib.find_same(item)
        if same:
            self.refresh(select_file=same.file)
            return self.say(f"You already have this as \u201c{same.name}\u201d.", "warn")
        try:
            item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Saved \u201c{item.name}\u201d. In game it's under My Outfit + Body.", "ok")

    def show_about(self):
        messagebox.showinfo(
            f"About {APP_NAME}",
            f"{APP_NAME}  {VERSION}\n\n"
            "Save, wear and share outfits and body types for Jason and Lucia.\n\n"
            "In game it's its own menu (OutfitBodyManager.asi, a ViceHook plugin): hold R3 and press d-pad Left, or F3.\n"
            "This app and the game share one library:\n"
            f"{self.lib.root if self.lib else '(pick your game folder)'}\n\n"
            "Credits: the wardrobe and body shape engine by ACDevkit and contributors (MIT License); Body Shape method by "
            "Modmee, KLVS and Z-ROX; ViceHook by Ethan Aldrich (MIT License). The licences are in the licenses folder.\n\n"
            "Outfits, body types and full looks from other players are in our Discord.", parent=self)

    def open_discord(self):
        webbrowser.open(DISCORD_INVITE)


# ---------------------------------------------------------------------------------------------------------------------
# 1.2.0: the side bar, and the Character Editor (the body and face sliders of the in-game Body Shape, with a preview,
# live in the game as they move)
# ---------------------------------------------------------------------------------------------------------------------
def draw_icon(c, name, cx, cy, s, color, bg):
    """Small line icons for the side bar, drawn on a canvas (s: the box's size)."""
    w = max(1.5, s * 0.09)
    if name == "library":
        for i, dx in enumerate((-0.3, -0.05, 0.2)):
            c.create_rectangle(cx + dx * s, cy - 0.38 * s + (0.06 * s if i == 2 else 0), cx + (dx + 0.16) * s, cy + 0.38 * s,
                               outline=color, width=w)
    elif name == "editor":
        c.create_oval(cx - 0.14 * s, cy - 0.46 * s, cx + 0.14 * s, cy - 0.18 * s, outline=color, width=w)
        c.create_line(cx - 0.3 * s, cy + 0.44 * s, cx - 0.3 * s, cy + 0.02 * s, cx, cy - 0.12 * s, cx + 0.3 * s, cy + 0.02 * s,
                      cx + 0.3 * s, cy + 0.44 * s, fill=color, width=w, smooth=True)
        c.create_line(cx - 0.42 * s, cy + 0.2 * s, cx + 0.42 * s, cy + 0.2 * s, fill=color, width=w)
        c.create_oval(cx + 0.06 * s, cy + 0.13 * s, cx + 0.2 * s, cy + 0.27 * s, fill=color, outline="")
    elif name == "import":
        c.create_line(cx, cy - 0.42 * s, cx, cy + 0.12 * s, fill=color, width=w)
        c.create_line(cx - 0.2 * s, cy - 0.08 * s, cx, cy + 0.14 * s, cx + 0.2 * s, cy - 0.08 * s, fill=color, width=w)
        c.create_line(cx - 0.4 * s, cy + 0.12 * s, cx - 0.4 * s, cy + 0.4 * s, cx + 0.4 * s, cy + 0.4 * s, cx + 0.4 * s,
                      cy + 0.12 * s, fill=color, width=w)
    elif name == "discord":
        round_rect(c, cx - 0.44 * s, cy - 0.3 * s, cx + 0.44 * s, cy + 0.32 * s, 0.22 * s, fill=color, outline="")
        c.create_oval(cx - 0.22 * s, cy - 0.04 * s, cx - 0.08 * s, cy + 0.1 * s, fill=bg, outline="")
        c.create_oval(cx + 0.08 * s, cy - 0.04 * s, cx + 0.22 * s, cy + 0.1 * s, fill=bg, outline="")
    elif name == "help":
        c.create_oval(cx - 0.42 * s, cy - 0.42 * s, cx + 0.42 * s, cy + 0.42 * s, outline=color, width=w)
        c.create_text(cx, cy + 1, text="?", fill=color, font=(FONT, max(7, int(s * 0.42)), "bold"))
    elif name == "about":
        c.create_oval(cx - 0.42 * s, cy - 0.42 * s, cx + 0.42 * s, cy + 0.42 * s, outline=color, width=w)
        c.create_line(cx, cy - 0.04 * s, cx, cy + 0.24 * s, fill=color, width=w)
        c.create_oval(cx - 0.05 * s, cy - 0.24 * s, cx + 0.05 * s, cy - 0.14 * s, fill=color, outline="")


class Sidebar(tk.Canvas):
    """The app's sections down the left: the one you're in lit, a light that slides to the one you pick."""
    W, ROW = 212, 46

    def __init__(self, parent, items, command, extras=()):
        super().__init__(parent, bg=HEADER, highlightthickness=0, bd=0, width=self.W, cursor="hand2")
        self.items, self.extras, self.command = items, extras, command  # [(key, label, icon)], [(label, icon, fn)]
        self.sel = items[0][0]
        self.hover = None
        self.y = None
        self.job = None
        self.font, self.small = semi_font(10), tkfont.Font(family=FONT, size=8)
        self.badges = {}
        self.bind("<Configure>", lambda e: self._draw())
        self.bind("<Motion>", self._motion)
        self.bind("<Leave>", lambda e: self._set_hover(None))
        self.bind("<Button-1>", self._click)

    def _row_y(self, i):
        return 70 + i * self.ROW

    def _extra_y(self, i):
        return self.winfo_height() - 22 - (len(self.extras) - i) * 40

    def _draw(self):
        self.delete("all")
        h = self.winfo_height()
        self.create_line(self.W - 1, 0, self.W - 1, h, fill=LINE)
        self.create_text(24, 40, text="MENU", anchor="w", fill=FAINT, font=semi(8))
        if self.y is None:
            self.y = self._row_y([k for k, _, _ in self.items].index(self.sel))
        round_rect(self, 12, self.y, self.W - 14, self.y + self.ROW - 6, 12, fill=SELECT, outline="")
        self.create_rectangle(12, self.y + 11, 15, self.y + self.ROW - 17, fill=ACCENT, outline="")
        for i, (k, label, icon) in enumerate(self.items):
            y = self._row_y(i)
            on = k == self.sel
            if self.hover == ("item", i) and not on:
                round_rect(self, 12, y, self.W - 14, y + self.ROW - 6, 12, fill=CARD2, outline="")
            draw_icon(self, icon, 40, y + (self.ROW - 6) / 2, 18, ACCENT_HI if on else TEXT2, SELECT if on else HEADER)
            self.create_text(62, y + (self.ROW - 6) / 2, text=label, anchor="w", fill="#ffffff" if on else TEXT2, font=self.font)
            if self.badges.get(k):
                self.create_text(self.W - 28, y + (self.ROW - 6) / 2, text=self.badges[k], anchor="e", fill=MUTED, font=self.small)
        if self.extras:
            self.create_line(24, self._extra_y(0) - 14, self.W - 24, self._extra_y(0) - 14, fill=LINE)
        for i, (label, icon, _) in enumerate(self.extras):
            y = self._extra_y(i)
            hov = self.hover == ("extra", i)
            if hov:
                round_rect(self, 12, y, self.W - 14, y + 34, 10, fill=CARD2, outline="")
            col = DISCORD_HI if icon == "discord" else TEXT2
            draw_icon(self, icon, 40, y + 17, 16, col if hov or icon == "discord" else MUTED, CARD2 if hov else HEADER)
            self.create_text(62, y + 17, text=label, anchor="w", fill=TEXT if hov else TEXT2, font=(FONT, 9))

    def _which(self, x, y):
        for i in range(len(self.items)):
            if self._row_y(i) <= y < self._row_y(i) + self.ROW - 6:
                return ("item", i)
        for i in range(len(self.extras)):
            if self._extra_y(i) <= y < self._extra_y(i) + 34:
                return ("extra", i)
        return None

    def _set_hover(self, h):
        if h != self.hover:
            self.hover = h
            self._draw()

    def _motion(self, e):
        self._set_hover(self._which(e.x, e.y))

    def _click(self, e):
        w = self._which(e.x, e.y)
        if not w:
            return
        if w[0] == "item":
            self.command(self.items[w[1]][0])
        else:
            self.extras[w[1]][2]()

    def select(self, k, animate=True):
        self.sel = k
        target = self._row_y([key for key, _, _ in self.items].index(k))
        if self.job:
            self.after_cancel(self.job)
            self.job = None
        if not animate or self.y is None:
            self.y = target
            return self._draw()
        start, n = self.y, [0]

        def step():
            n[0] += 1
            self.y = start + (target - start) * ease(min(1.0, n[0] / 10))
            self._draw()
            self.job = self.after(14, step) if n[0] < 10 else None
        step()

    def set_badge(self, k, text):
        if self.badges.get(k) != text:
            self.badges[k] = text
            self._draw()


class Switch(tk.Canvas):
    """An on / off switch whose knob slides."""

    def __init__(self, parent, value, command):
        super().__init__(parent, bg=parent.cget("bg"), highlightthickness=0, bd=0, width=44, height=26, cursor="hand2")
        self.value, self.command, self.k = value, command, 1.0 if value else 0.0
        self.bind("<Button-1>", lambda e: self.set(not self.value, notify=True))
        self._draw()

    def _draw(self):
        self.delete("all")
        round_rect(self, 1, 2, 43, 24, 11, fill=mix(CARD3, ACCENT, self.k), outline="")
        x = 12 + 20 * self.k
        self.create_oval(x - 8, 5, x + 8, 21, fill="#ffffff", outline="")

    def set(self, v, notify=False):
        self.value = bool(v)
        target, start, n = (1.0 if self.value else 0.0), self.k, [0]

        def step():
            n[0] += 1
            self.k = start + (target - start) * ease(min(1.0, n[0] / 8))
            self._draw()
            if n[0] < 8:
                self.after(14, step)
        step()
        if notify:
            self.command(self.value)


class Slider(tk.Canvas):
    """A slider for one value of the shape: drag it, click on the track, or use the arrow keys; double-click puts it
    back at the character's own. The part from the character's own to the value is filled."""

    def __init__(self, parent, label, lo, hi, value, zero, command, unit="%", step=1):
        super().__init__(parent, bg=parent.cget("bg"), highlightthickness=0, bd=0, height=44, cursor="hand2", takefocus=1)
        self.label, self.lo, self.hi, self.zero, self.command, self.unit, self.step = label, lo, hi, zero, command, unit, step
        self.value = value
        self.font, self.vfont = tkfont.Font(family=FONT, size=9), semi_font(9)
        self.drag = False
        self.bind("<Configure>", lambda e: self._draw())
        self.bind("<ButtonPress-1>", self._press)
        self.bind("<B1-Motion>", self._move)
        self.bind("<ButtonRelease-1>", self._release)
        self.bind("<Double-Button-1>", lambda e: self.set(self.zero, notify=True, final=True))
        self.bind("<Left>", lambda e: self.set(self.value - self.step, notify=True, final=True))
        self.bind("<Right>", lambda e: self.set(self.value + self.step, notify=True, final=True))
        self.bind("<FocusIn>", lambda e: self._draw())
        self.bind("<FocusOut>", lambda e: self._draw())

    def _track(self):
        w = self.winfo_width()
        return 16, max(40, w - 70)

    def _x(self, v):
        x0, x1 = self._track()
        return x0 + (x1 - x0) * (v - self.lo) / (self.hi - self.lo)

    def _draw(self):
        self.delete("all")
        x0, x1 = self._track()
        changed = abs(self.value - self.zero) > 1e-6
        self.create_text(x0 - 2, 12, text=self.label, anchor="w", fill=TEXT if changed else TEXT2, font=self.font)
        sign = "+" if self.value > self.zero and self.unit == "%" and self.zero == 0 else ""
        num = f"{self.value:.1f}".rstrip("0").rstrip(".") if self.step < 1 else f"{self.value:.0f}"
        self.create_text(self.winfo_width() - 8, 31, text=f"{sign}{num}{' cm' if self.unit == 'cm' else self.unit}", anchor="e",
                         fill=ACCENT_HI if changed else MUTED, font=self.vfont)
        y = 31
        round_rect(self, x0, y - 3, x1, y + 3, 3, fill=CARD3, outline="")
        a, b = sorted((self._x(self.zero), self._x(self.value)))
        if b - a > 1:
            self.create_rectangle(a, y - 3, b, y + 3, fill=ACCENT if self.value >= self.zero else VIOLET, outline="")
        zx = self._x(self.zero)
        self.create_line(zx, y - 7, zx, y + 7, fill=FAINT, width=1)
        kx = self._x(self.value)
        if self.focus_get() is self or self.drag:
            self.create_oval(kx - 11, y - 11, kx + 11, y + 11, fill=mix(CARD, ACCENT, 0.3), outline="")
        self.create_oval(kx - 7, y - 7, kx + 7, y + 7, fill="#ffffff", outline="")

    def _val_at(self, x):
        x0, x1 = self._track()
        t = min(1.0, max(0.0, (x - x0) / max(1, x1 - x0)))
        v = self.lo + t * (self.hi - self.lo)
        return round(v / self.step) * self.step

    def _press(self, e):
        self.focus_set()
        self.drag = True
        self.set(self._val_at(e.x), notify=True)

    def _move(self, e):
        if self.drag:
            self.set(self._val_at(e.x), notify=True)

    def _release(self, e):
        if self.drag:
            self.drag = False
            self.set(self._val_at(e.x), notify=True, final=True)

    def set(self, v, notify=False, final=False):
        v = min(self.hi, max(self.lo, v))
        moved = v != self.value
        self.value = v
        self._draw()
        if notify and (moved or final):
            self.command(v, final)


class ScrollArea(tk.Frame):
    """A column that scrolls with the mouse wheel; put rows in .body."""

    def __init__(self, parent, bg=CARD):
        super().__init__(parent, bg=bg)
        self.canvas = tk.Canvas(self, bg=bg, highlightthickness=0, bd=0)
        self.bar = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview, style="App.Vertical.TScrollbar")
        self.body = tk.Frame(self.canvas, bg=bg)
        self.win = self.canvas.create_window(0, 0, window=self.body, anchor="nw")
        self.canvas.configure(yscrollcommand=self.bar.set)
        self.canvas.pack(side="left", fill="both", expand=True)
        self.bar.pack(side="right", fill="y")
        self.body.bind("<Configure>", lambda e: self.canvas.configure(scrollregion=self.canvas.bbox("all")))
        self.canvas.bind("<Configure>", lambda e: self.canvas.itemconfigure(self.win, width=e.width))
        for w in (self.canvas, self.body):
            w.bind("<Enter>", lambda e: self.bind_all("<MouseWheel>", self._wheel))
            w.bind("<Leave>", lambda e: self.unbind_all("<MouseWheel>"))

    def _wheel(self, e):
        self.canvas.yview_scroll(int(-e.delta / 120) or (-1 if e.delta > 0 else 1), "units")

    def top(self):
        self.canvas.yview_moveto(0)


class Figure(tk.Canvas):
    """The preview: the character drawn from the front and the side, its shape following the sliders. An outline to
    see what each slider does; the game shows the real thing as you move them (Live in game)."""

    def __init__(self, parent):
        super().__init__(parent, bg="#0d1018", highlightthickness=0, bd=0)
        self.shape, self.female = {}, True
        self.bind("<Configure>", lambda e: self.draw())

    def show(self, shape, female):
        self.shape, self.female = shape, female
        self.draw()

    def v(self, g, k, scale=1.0):
        return float((self.shape.get(g) or {}).get(k, 0)) / 100.0 * scale

    def draw(self):
        self.delete("all")
        W, H = self.winfo_width(), self.winfo_height()
        if W < 50 or H < 50:
            return
        # a studio floor: a soft spot of light, a grid fading out, and the labels
        for i in range(14, 0, -1):
            r = i / 14
            self.create_oval(W / 2 - W * 0.48 * r, H * 0.94 - 22 * r, W / 2 + W * 0.48 * r, H * 0.94 + 22 * r,
                             fill=mix("#0d1018", "#1d2850", 1 - r), outline="")
        for gx in range(0, W, 28):
            self.create_line(gx, 0, gx, H, fill="#111523")
        for gy in range(0, H, 28):
            self.create_line(0, gy, W, gy, fill="#111523")
        b = lambda k, s=1.0: self.v("body", k, s)  # noqa: E731
        f = lambda k, s=1.0: self.v("face", k, s)  # noqa: E731
        size = float(self.shape.get("size", 100)) / 100.0
        tall = H * 0.8 * (0.92 + 0.4 * (size - 1.0))
        top = H * 0.93 - tall
        fem = self.female
        fat = lambda *ks: sum(b(k) for k in ks) / len(ks)  # noqa: E731
        sh = 0.125 * (1 + 0.16 * fat("shoulder_fat") + 0.2 * fat("shoulder_muscle") + 0.06 * fat("back_muscle")) * (0.92 if fem else 1.04)
        sh += 0.012 * float((self.shape.get("fit") or {}).get("shoulder_w", 0)) / 10
        chest = 0.105 * (1 + 0.18 * fat("chest_fat") + 0.14 * fat("chest_muscle") + 0.08 * fat("back_fat")) * (0.94 if fem else 1.03)
        waist = (0.072 if fem else 0.086) * (1 + 0.3 * fat("belly_fat") + 0.28 * fat("love_handles") + 0.06 * fat("belly_muscle"))
        hips = (0.118 if fem else 0.1) * (1 + 0.24 * b("hip_width") + 0.18 * fat("hip_fat") + 0.1 * b("butt_size") + 0.08 * fat("butt_fat"))
        thigh = 0.05 * (1 + 0.3 * fat("thigh_fat") + 0.25 * fat("thigh_muscle"))
        calf = 0.033 * (1 + 0.3 * fat("calf_fat") + 0.3 * fat("calf_muscle"))
        arm = 0.028 * (1 + 0.3 * fat("upper_arm_fat") + 0.22 * fat("upper_arm_muscle") + 0.2 * b("biceps") + 0.12 * b("triceps"))
        fore = 0.022 * (1 + 0.3 * fat("forearm_fat") + 0.3 * fat("forearm_muscle"))
        neck = 0.03 * (1 + 0.3 * fat("neck_fat") + 0.3 * fat("neck_muscle") + 0.15 * f("neck_w"))
        headw = 0.055 * (1 + 0.15 * f("head_w") + 0.08 * f("jaw_w"))
        headh = 0.07 * (1 + 0.15 * f("head_h"))
        hipy = 0.5 + 0.02 * b("hip_height")
        chesty = 0.28 + 0.02 * b("chest_height")

        def front(cx):
            X = lambda u: cx + u * tall  # noqa: E731
            Y = lambda u: top + u * tall  # noqa: E731
            fill, line = "#24324f", ACCENT_HI
            # arms behind the body
            for s in (-1, 1):
                ax = sh + 0.012  # the arm hangs beside the body, a little out from the waist
                pts = [X(s * (sh - 0.02)), Y(0.19), X(s * (ax + arm)), Y(0.23), X(s * (ax + arm * 0.9)), Y(0.34),
                       X(s * (ax + 0.004 + fore)), Y(0.44), X(s * (ax + 0.006 + fore * 0.7)), Y(0.52), X(s * (ax + 0.006 - fore * 0.7)), Y(0.53),
                       X(s * (ax - fore * 0.8)), Y(0.43), X(s * (ax - arm * 0.6)), Y(0.31), X(s * (chest * 0.98)), Y(0.25)]
                self.create_polygon(pts, smooth=True, fill=fill, outline=line, width=1.5)
            # legs
            for s in (-1, 1):
                pts = [X(s * 0.01), Y(hipy + 0.03), X(s * (hips * 0.98)), Y(hipy), X(s * (thigh + 0.045)), Y(0.62),
                       X(s * 0.065), Y(0.72), X(s * (0.03 + calf)), Y(0.8), X(s * 0.045), Y(0.94), X(s * 0.06), Y(1.0),
                       X(s * 0.02), Y(1.0), X(s * 0.022), Y(0.94), X(s * 0.02), Y(0.8), X(s * 0.024), Y(0.72),
                       X(s * 0.012), Y(0.62)]
                self.create_polygon(pts, smooth=True, fill=fill, outline=line, width=1.5)
            # the body
            r = [(neck, 0.14), (neck * 1.1, 0.17), (sh, 0.2), (chest * 1.02, chesty - 0.03), (chest, chesty),
                 ((chest + waist) / 2, 0.35), (waist, 0.41), (hips * 0.95, hipy - 0.03), (hips, hipy), (hips * 0.7, hipy + 0.04)]
            pts = []
            for w, yy in r:
                pts += [X(w), Y(yy)]
            for w, yy in reversed(r):
                pts += [X(-w), Y(yy)]
            self.create_polygon(pts, smooth=True, fill=fill, outline=line, width=1.5)
            if fem:  # the bust
                bs = 0.034 * (1 + 0.45 * b("breast_size") + 0.15 * fat("chest_fat"))
                by = chesty + 0.025 + 0.015 * b("breast_height") * -1
                bx = 0.042 * (1 + 0.25 * b("breast_spacing") - 0.15 * b("cleavage"))
                for s in (-1, 1):
                    self.create_oval(X(s * bx) - bs * tall, Y(by) - bs * tall * (0.9 + 0.1 * b("breast_round")),
                                     X(s * bx) + bs * tall, Y(by) + bs * tall * (0.9 + 0.1 * b("breast_round")),
                                     fill="#2b3b5e", outline=line, width=1.2)
            # the head
            self.create_oval(X(-headw), Y(0.07) - headh * tall, X(headw), Y(0.07) + headh * tall, fill=fill, outline=line, width=1.5)
            jw = headw * (0.75 + 0.2 * f("jaw_w") + 0.1 * f("jaw_s"))
            self.create_line(X(-headw * 0.95), Y(0.08), X(-jw), Y(0.115 + 0.01 * f("chin_s")), X(jw), Y(0.115 + 0.01 * f("chin_s")),
                             X(headw * 0.95), Y(0.08), fill=line, width=1.2, smooth=True)

        def side(cx):
            X = lambda u: cx + u * tall  # noqa: E731
            Y = lambda u: top + u * tall  # noqa: E731
            fill, line = "#24324f", VIOLET
            belly = 0.055 * (1 + 0.55 * fat("belly_fat") + 0.25 * b("belly_round"))
            butt = 0.065 * (1 + 0.5 * b("butt_size") + 0.35 * fat("butt_fat") + 0.2 * b("butt_muscle"))
            bust = (0.075 * (1 + 0.5 * b("breast_size")) if fem else 0.06 * (1 + 0.3 * fat("chest_muscle"))) + 0.01 * fat("chest_fat")
            back = 0.05 * (1 + 0.3 * fat("back_fat") + 0.2 * fat("back_muscle"))
            pts = [X(0.025), Y(0.14), X(0.045), Y(0.2), X(bust), Y(chesty + 0.02), X(0.055), Y(chesty + 0.06), X(belly), Y(0.42),
                   X(0.055), Y(hipy), X(0.05), Y(0.6), X(0.035), Y(0.72), X(0.03), Y(0.86), X(0.025), Y(0.95), X(0.085), Y(1.0),
                   X(-0.03), Y(1.0), X(-0.03), Y(0.94), X(-0.02 - calf), Y(0.82), X(-0.03), Y(0.72), X(-0.045), Y(0.6),
                   X(-butt), Y(hipy + 0.02), X(-0.04), Y(0.42), X(-back), Y(0.28), X(-0.03), Y(0.17), X(-0.02), Y(0.14)]
            self.create_polygon(pts, smooth=True, fill=fill, outline=line, width=1.5)
            arm_pts = [X(0.01), Y(0.2), X(0.01 + arm), Y(0.3), X(0.0 + fore), Y(0.45), X(0.0), Y(0.52), X(-fore), Y(0.45),
                       X(-arm), Y(0.3), X(-0.01), Y(0.2)]
            self.create_polygon(arm_pts, smooth=True, fill="#2b3b5e", outline=line, width=1.2)
            hd = 0.065 * (1 + 0.15 * f("head_d"))
            self.create_oval(X(-hd), Y(0.07) - headh * tall, X(hd * 0.9), Y(0.07) + headh * tall, fill=fill, outline=line, width=1.5)

        front(W * 0.3)
        side(W * 0.74)
        self.create_text(W * 0.3, 18, text="FRONT", fill=FAINT, font=semi(8))
        self.create_text(W * 0.74, 18, text="SIDE", fill=FAINT, font=semi(8))


class EditorView(tk.Frame):
    """The Character Editor: every slider of the in-game Body Shape, for Jason or Lucia, with the preview. Live in game
    sends each change to the game as you move (the menu's Settings > Live Edits From the App); Save keeps it in My Body
    Types."""
    TABS = (("body", "Body"), ("face", "Face"), ("fit", "Clothes Fit"))

    def __init__(self, parent, app):
        super().__init__(parent, bg=BG)
        self.app = app
        self.who = "lucia"
        self.shape = blank_shape()
        self.tab = "body"
        self.live = bool(app.cfg.get("editor_live", True))
        self.sliders = {}
        self.send_job = None
        self.sent_seq = 0
        self.sent_at = 0
        self.handled = 0
        self.link = None
        self.columnconfigure(1, weight=1)
        self.rowconfigure(1, weight=1)
        # the bar: who, live, and what to do with it
        bar = tk.Frame(self, bg=BG)
        bar.grid(row=0, column=0, columnspan=2, sticky="ew", pady=(18, 14))
        right = tk.Frame(bar, bg=BG)
        right.pack(side="right", anchor="s")
        titles = tk.Frame(bar, bg=BG)
        titles.pack(side="left", fill="x", expand=True)
        tk.Label(titles, text="Character Editor", bg=BG, fg=TEXT, font=semi(18)).pack(anchor="w")
        tk.Label(titles, text="Body and face, live in your game as you move the sliders.", bg=BG, fg=MUTED,
                 font=(FONT, 9)).pack(anchor="w", pady=(2, 0))
        Button(right, "Save as body type", self.save, "primary").pack(side="right")
        Button(right, "Open a body type", self.open_body, "secondary").pack(side="right", padx=(0, 6))
        Button(right, "Load from game", self.load_from_game, "secondary").pack(side="right", padx=(0, 6))
        Button(right, "Reset", self.reset, "ghost").pack(side="right", padx=(0, 6))
        # the sliders
        left = Card(self, pad=16, width=470)
        left.grid(row=1, column=0, sticky="nsw", padx=(0, 16), pady=(0, 24))
        li = left.inner
        self.who_seg = Segmented(li, [("lucia", "Lucia"), ("jason", "Jason")], self.set_who, show_counts=False)
        self.who_seg.pack(fill="x")
        self.tabs = Segmented(li, list(self.TABS), self.set_tab, show_counts=False)
        self.tabs.pack(fill="x", pady=(10, 10))
        self.scroll = ScrollArea(li)
        self.scroll.pack(fill="both", expand=True)
        # the preview and the live line
        rightc = Card(self, pad=16)
        rightc.grid(row=1, column=1, sticky="nsew", pady=(0, 24))
        ri = rightc.inner
        head = tk.Frame(ri, bg=CARD)
        head.pack(fill="x")
        tk.Label(head, text="Preview", bg=CARD, fg=TEXT, font=semi(13)).pack(side="left")
        lv = tk.Frame(head, bg=CARD)
        lv.pack(side="right")
        tk.Label(lv, text="Live in game", bg=CARD, fg=TEXT2, font=semi(9)).pack(side="left", padx=(0, 8))
        self.live_switch = Switch(lv, self.live, self.set_live)
        self.live_switch.pack(side="left")
        self.figure = Figure(ri)
        self.figure.pack(fill="both", expand=True, pady=(12, 12))
        st = tk.Frame(ri, bg="#161d2e")
        st.pack(fill="x")
        self.dot = tk.Canvas(st, width=12, height=12, bg="#161d2e", highlightthickness=0)
        self.dot.pack(side="left", padx=(14, 8), pady=12)
        self.status = tk.Label(st, text="", bg="#161d2e", fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=520)
        self.status.pack(side="left", fill="x", expand=True)
        self.build_rows()
        self.after(400, self.poll)

    # ---- the sliders ----
    def rows_for(self, tab):
        if tab == "body":
            yield "Size", [("size", "", "Body Size", SIZE_RANGE[0], SIZE_RANGE[1], 100, "%", 1)]
            for gi, g in enumerate(BODY_GROUPS):
                yield g, [("body", k, l, lo, 150, 0, "%", 5) for k, l, grp, lo in BODY_CONTROLS if grp == gi]
            yield "Bounce", [("bounce", k, l, 0, hi, d, "%", 5) for k, l, hi, d in BOUNCE_CONTROLS]
        elif tab == "face":
            for si, sname in enumerate(FACE_SECTIONS):
                yield sname, [("face", k, l, -100, 100, 0, "%", 5) for k, l, sec in FACE_CONTROLS if sec == si]
        else:
            yield "Clothes Fit", [("fit", k, l, lo, 10, 0, "cm", 0.5) for k, l, lo in FIT_CONTROLS]

    def value_of(self, g, k):
        if g == "size":
            return float(self.shape.get("size", 100))
        return float((self.shape.get(g) or {}).get(k, 0 if g != "bounce" else dict((a, d) for a, _, _, d in BOUNCE_CONTROLS)[k]))

    def build_rows(self):
        for w in self.scroll.body.winfo_children():
            w.destroy()
        self.sliders = {}
        for title, rows in self.rows_for(self.tab):
            if not rows:
                continue
            tk.Label(self.scroll.body, text=title.upper(), bg=CARD, fg=ACCENT_HI, font=semi(8), anchor="w").pack(fill="x", pady=(10, 2), padx=(2, 0))
            for g, k, label, lo, hi, zero, unit, step in rows:
                s = Slider(self.scroll.body, label, lo, hi, self.value_of(g, k), zero,
                           lambda v, final, g=g, k=k: self.changed(g, k, v, final), unit=unit, step=step)
                s.pack(fill="x", padx=(0, 6))
                self.sliders[(g, k)] = s
        self.scroll.top()
        self.figure.show(self.shape, self.who == "lucia")

    def set_tab(self, tab):
        self.tab = tab
        if self.tabs.sel != tab:
            self.tabs.select(tab)
        self.build_rows()

    def set_who(self, who):
        self.who = who
        self.figure.show(self.shape, who == "lucia")
        self.queue_send()

    def changed(self, g, k, v, final):
        if g == "size":
            self.shape["size"] = v
        else:
            self.shape.setdefault(g, {})[k] = v
        self.figure.show(self.shape, self.who == "lucia")
        self.queue_send(fast=not final)

    def apply_shape(self, shape, who=None):
        t = tidy_shape(shape)
        self.shape = {**blank_shape(), **t, "bounce": {**blank_shape()["bounce"], **t.get("bounce", {})}}
        if who in ("jason", "lucia"):
            self.who = who
            self.who_seg.select(who)
        self.build_rows()

    # ---- the game ----
    def ensure_link(self):
        data = self.app.game.data if self.app.game.found() else None
        if not data:
            self.link = None
            return None
        if not self.link or self.link.dir != data / "live":
            self.link = LiveLink(data)
        return self.link

    def queue_send(self, fast=False):
        if not self.live:
            return
        if self.send_job:
            self.after_cancel(self.send_job)
        self.send_job = self.after(120 if fast else 10, self.send_now)

    def send_now(self):
        self.send_job = None
        link = self.ensure_link()
        if not link:
            return self.say_status("Pick your game folder first (Library), then the editor can reach the game.", WARN)
        self.sent_seq, self.sent_at = link.send(self.who, self.shape), time.time() * 1000
        if not self.sent_seq:
            self.say_status("Couldn't write to the game's folder.", DANGER)

    def set_live(self, on):
        self.live = on
        update_config(editor_live=on)
        if on:
            self.queue_send()
        else:
            self.say_status("Live in game is off: the sliders change only the preview. Save keeps them in My Body Types.", MUTED)

    def load_from_game(self):
        link = self.ensure_link()
        if not link:
            return self.app.say("Pick your game folder first (Library).", "warn")
        self.sent_seq, self.sent_at = link.ask(self.who), time.time() * 1000
        self.waiting_get = self.sent_seq
        self.say_status("Asking the game for the body and face on now...", ACCENT)

    def poll(self):
        if not self.winfo_exists():
            return
        link = self.ensure_link()
        r = link.result() if link else None
        if r and self.sent_seq and r.get("seq") == self.sent_seq and self.handled != self.sent_seq:
            self.handled = self.sent_seq
            if r.get("ok"):
                who = (r.get("who") or self.who).capitalize()
                if getattr(self, "waiting_get", None) == self.sent_seq and isinstance(r.get("shape"), dict):
                    self.waiting_get = None
                    self.apply_shape(r["shape"], r.get("who"))
                    self.say_status(f"Loaded {who}'s body and face from the game.", SUCCESS)
                else:
                    self.say_status(f"Live: on {who} in your game now.", SUCCESS)
            else:
                self.say_status(f"The game said: {r.get('why') or 'it could not be done'}.", WARN)
        elif self.sent_seq and link and self.handled != self.sent_seq and time.time() * 1000 - self.sent_at > 4000:
            self.say_status("No answer from the game. Is it running, with Outfit & Body Manager 1.2.0 or newer?", MUTED)
        elif not self.sent_seq and not self.status.cget("text"):
            self.say_status("Move a slider: with Live in game on, Jason or Lucia changes in your game as you do. "
                            "Double-click a slider to put it back.", MUTED)
        self.after(400, self.poll)

    def say_status(self, text, color):
        self.status.configure(text=text)
        self.dot.delete("all")
        self.dot.create_oval(2, 2, 11, 11, fill=color, outline="")

    # ---- the library ----
    def save(self):
        if not self.app.need_lib():
            return
        name = ask_text(self.app, "Save as a body type", "A name for it", "My body")
        if not name:
            return
        shape = {**tidy_shape(self.shape), "who": self.who}
        try:
            item = self.app.lib.add(Item(kind=BODIES, name=name, who=self.who, shape=shape))
        except (CodeError, OSError) as e:
            return self.app.say(f"Couldn't save it: {e}", "err")
        self.app.say(f"Saved \u201c{item.name}\u201d in My Body Types (here and in game).", "ok")
        if self.app.kind == BODIES:
            self.app.refresh()

    def open_body(self):
        if not self.app.need_lib():
            return
        items = self.app.lib.items(BODIES) + self.app.lib.items(BOTH)
        if not items:
            return self.app.say("No body types saved yet.", "warn")
        d = Dialog(self.app, "Open a body type", 460)
        box = tk.Frame(d, bg=BG)
        box.pack(fill="both", expand=True, padx=26, pady=(22, 24))
        d.heading(box, "Open a body type", "Its sliders go into the editor (and into your game, with Live in game on).")
        lst = tk.Listbox(box, bg=CARD2, fg=TEXT, selectbackground=SELECT, font=(FONT, 10), height=min(10, len(items)),
                         highlightthickness=0, bd=0, activestyle="none")
        for it in items:
            lst.insert("end", f"  {it.name}   ({(it.who or 'anyone').capitalize()})")
        lst.pack(fill="x", pady=(12, 12))
        lst.selection_set(0)

        def ok(_=None):
            sel = lst.curselection()
            if sel:
                it = items[sel[0]]
                self.apply_shape(it.shape, it.who or None)
                self.queue_send()
                self.app.say(f"Opened \u201c{it.name}\u201d.", "ok")
            d.destroy()
        lst.bind("<Double-Button-1>", ok)
        Button(box, "Open", ok, "primary").pack(side="right")
        Button(box, "Cancel", d.destroy, "ghost").pack(side="right", padx=(0, 6))
        d.present()

    def reset(self):
        self.apply_shape(blank_shape())
        self.queue_send()


def main():
    App().mainloop()


if __name__ == "__main__":
    main()
