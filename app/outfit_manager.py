"""
outfit_manager.py - Outfit & Body Manager (the desktop app).

The same library as the in-game menu (R3 + d-pad Left, or F3): save an outfit or a body type in game and it's here;
import a code here and it's in the menu's My Outfits or My Body Types. Share codes copy to the clipboard for Discord.

Needs omcore.py next to it.   Run:  python outfit_manager.py
"""
import json
import os
import sys
import time
import tkinter as tk
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

import community_ui
from community_ui import CommunityWindow, PublishDialog, Session
from omcore import (APP_NAME, BODIES, BOTH, COMMUNITY_URL, DISCORD_INVITE, VICEHOOK_URL, OUTFITS, CodeError, GameDir, Item, Library, decode, encode,
                    migrate_old_library)

# ---------------------------------------------------------------------------------------------------------------------
# Edit this to change the example shown in the emulator folder box and the quick start. It's only a hint.
# ---------------------------------------------------------------------------------------------------------------------
PLACEHOLDER_FOLDER = r"C:\Users\you\AppData\Local\AmericasLauncher\sources\vodka\target\release"
PLACEHOLDER_HINT = f"The folder your emulator runs from, with the mods folder in it, e.g.  {PLACEHOLDER_FOLDER}"

try:
    from version import VERSION
except ImportError:
    VERSION = "1.0.0"
DISCORD_PITCH = "Find shared outfits, body types and creations from the community in our Discord."

BG, HEADER, SURFACE, SURFACE2, FIELD = "#0f1115", "#0a0c10", "#161a21", "#1d222b", "#10131a"
BORDER, SELECT = "#272d38", "#2a3550"
TEXT, TEXT2, MUTED = "#e8ebf2", "#b4bbcb", "#7d869b"
ACCENT, ACCENT_HI = "#5b8cff", "#7aa2ff"
SUCCESS, WARN, DANGER, DISCORD = "#3ecf8e", "#f5a524", "#ef5b5b", "#5865f2"
FONT, MONO = "Segoe UI", "Consolas"
KIND_TITLE = {OUTFITS: "Outfits", BODIES: "Body Types", BOTH: "Outfit + Body"}
THING = {OUTFITS: "outfit", BODIES: "body type", BOTH: "outfit + body"}
MENU_PAGE = {OUTFITS: "My Outfits", BODIES: "My Body Types", BOTH: "My Outfit + Body"}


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


# ---------------------------------------------------------------------------------------------------------------------
# widgets
# ---------------------------------------------------------------------------------------------------------------------

def _mix(a, b, t):
    ra = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    rb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#%02x%02x%02x" % tuple(round(ra[k] + (rb[k] - ra[k]) * t) for k in range(3))


class Btn(tk.Button):
    KINDS = {"primary": (ACCENT, "#ffffff"), "secondary": (SURFACE2, TEXT), "ghost": (SURFACE, TEXT2),
             "danger": (SURFACE2, DANGER), "discord": (DISCORD, "#ffffff"), "warn": (WARN, "#1a1405")}

    def __init__(self, parent, text, command, kind="secondary", bg=None, **kw):
        self.base, self.fg = self.KINDS[kind]
        if kind == "ghost" and bg:
            self.base = bg
        self.hover = _mix(self.base, "#ffffff", 0.10)
        self.on, self.cmd = True, command
        kw.setdefault("padx", 16)
        kw.setdefault("pady", 7)
        bold = kind in ("primary", "discord", "warn")
        super().__init__(parent, text=text, command=self._run, bg=self.base, fg=self.fg, relief="flat", borderwidth=0,
                         font=(FONT, 10, "bold" if bold else "normal"), cursor="hand2", activebackground=self.hover,
                         activeforeground=self.fg, highlightthickness=0 if bold else 1, highlightbackground=BORDER,
                         highlightcolor=BORDER, **kw)
        self.bind("<Enter>", lambda e: self.on and self.configure(bg=self.hover))
        self.bind("<Leave>", lambda e: self.on and self.configure(bg=self.base))

    def _run(self):
        if self.on and self.cmd:
            self.cmd()

    def enable(self, flag=True):
        self.on = flag
        self.configure(bg=self.base if flag else SURFACE2, fg=self.fg if flag else MUTED, cursor="hand2" if flag else "arrow")


class HintEntry(tk.Entry):
    def __init__(self, parent, hint, **kw):
        kw.setdefault("font", (FONT, 10))
        super().__init__(parent, bg=FIELD, fg=TEXT, insertbackground=TEXT, relief="flat", highlightthickness=1,
                         highlightbackground=BORDER, highlightcolor=ACCENT, **kw)
        self.hint, self.has_hint = hint, False
        self.bind("<FocusIn>", self._in)
        self.bind("<FocusOut>", lambda e: self._show_hint())
        self._show_hint()

    def _show_hint(self):
        if not tk.Entry.get(self):
            self.insert(0, self.hint)
            self.configure(fg=MUTED)
            self.has_hint = True

    def _in(self, _):
        if self.has_hint:
            self.delete(0, "end")
            self.configure(fg=TEXT)
            self.has_hint = False

    def value(self):
        return "" if self.has_hint else tk.Entry.get(self).strip()

    def set(self, text):
        self.delete(0, "end")
        self.has_hint = False
        self.configure(fg=TEXT)
        self.insert(0, text)
        if not text and self.focus_get() is not self:
            self._show_hint()


def card(parent, title=None, **grid):
    outer = tk.Frame(parent, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
    if grid:
        outer.grid(**grid)
    if title:
        tk.Label(outer, text=title.upper(), bg=SURFACE, fg=MUTED, anchor="w", font=(FONT, 8, "bold")).pack(fill="x", padx=16, pady=(14, 0))
    inner = tk.Frame(outer, bg=SURFACE)
    inner.pack(fill="both", expand=True, padx=16, pady=(8, 16))
    return outer, inner


def scripts_dir():
    """The folder the scripts ship in: next to the exe, or the repo's installer folder when run from source."""
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent.parent / "installer"


def open_path(p):
    p = Path(p)
    if hasattr(os, "startfile"):
        os.startfile(str(p))
    else:
        webbrowser.open(p.as_uri())


class Dialog(tk.Toplevel):
    def __init__(self, parent, title, width):
        super().__init__(parent, bg=BG)
        self.withdraw()
        self.title(title)
        self.transient(parent)
        self.resizable(False, False)
        self.width = width
        tk.Frame(self, bg=ACCENT, height=3).pack(fill="x")
        self.bind("<Escape>", lambda e: self.destroy())

    def present(self):
        self.update_idletasks()
        p = self.master
        w, h = max(self.width, self.winfo_reqwidth()), self.winfo_reqheight()
        x = p.winfo_rootx() + (p.winfo_width() - w) // 2
        y = p.winfo_rooty() + max((p.winfo_height() - h) // 3, 20)
        self.geometry(f"{w}x{h}+{max(x, 0)}+{max(y, 0)}")
        self.deiconify()
        self.grab_set()
        self.focus_set()


def ask_text(parent, title, label, initial=""):
    d = Dialog(parent, title, 440)
    box = tk.Frame(d, bg=BG)
    box.pack(fill="both", expand=True, padx=24, pady=(20, 22))
    tk.Label(box, text=label, bg=BG, fg=TEXT, font=(FONT, 11, "bold"), anchor="w").pack(fill="x")
    e = HintEntry(box, "")
    e.set(initial)
    e.pack(fill="x", ipady=7, pady=(10, 18))
    out = {}

    def ok(_=None):
        out["v"] = e.value()
        d.destroy()

    row = tk.Frame(box, bg=BG)
    row.pack(fill="x")
    Btn(row, "Save", ok, "primary", padx=22).pack(side="right")
    Btn(row, "Cancel", d.destroy, "ghost", bg=BG).pack(side="right", padx=(0, 8))
    e.bind("<Return>", ok)
    d.present()
    e.focus_set()
    e.select_range(0, "end")
    d.wait_window()
    return out.get("v") or None


def ask_combine(parent, lib):
    """An outfit and a body type picked from the library, saved together as one outfit + body. -> Item or None."""
    outfits, bodies = lib.items(OUTFITS), lib.items(BODIES)
    d = Dialog(parent, "Combine an outfit and a body type", 520)
    box = tk.Frame(d, bg=BG)
    box.pack(fill="both", expand=True, padx=24, pady=(20, 22))
    tk.Label(box, text="Put an outfit and a body type together", bg=BG, fg=TEXT, font=(FONT, 12, "bold"), anchor="w").pack(fill="x")
    tk.Label(box, text="In game, My Outfit + Body puts both on at once. The outfit decides whose it is (Jason or Lucia).",
             bg=BG, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=470).pack(fill="x", pady=(4, 14))
    vals = {}
    for label, items in (("Outfit", outfits), ("Body type", bodies)):
        tk.Label(box, text=label.upper(), bg=BG, fg=MUTED, font=(FONT, 8, "bold"), anchor="w").pack(fill="x")
        names = [f"{i.name}  ({i.who.capitalize()})" if i.who else i.name for i in items]
        cb = ttk.Combobox(box, values=names, state="readonly", font=(FONT, 10))
        if names:
            cb.current(0)
        cb.pack(fill="x", pady=(4, 12), ipady=4)
        vals[label] = (cb, items)
    name_e = HintEntry(box, "Name (empty: the outfit's name)")
    name_e.pack(fill="x", ipady=7, pady=(2, 18))
    out = {}

    def ok(_=None):
        (ocb, oitems), (bcb, bitems) = vals["Outfit"], vals["Body type"]
        if ocb.current() < 0 or bcb.current() < 0:
            return
        o, b = oitems[ocb.current()], bitems[bcb.current()]
        out["v"] = Item(kind=BOTH, name=name_e.value() or o.name, who=o.who, outfit=o.outfit, shape=dict(b.shape))
        d.destroy()

    row = tk.Frame(box, bg=BG)
    row.pack(fill="x")
    Btn(row, "Save", ok, "primary", padx=22).pack(side="right")
    Btn(row, "Cancel", d.destroy, "ghost", bg=BG).pack(side="right", padx=(0, 8))
    d.present()
    d.wait_window()
    return out.get("v")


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
# dialogs
# ---------------------------------------------------------------------------------------------------------------------

class QuickStart(Dialog):
    def __init__(self, app):
        super().__init__(app, f"{APP_NAME} - Quick start", 660)
        self.app = app
        tk.Label(self, text="Quick start", bg=BG, fg=TEXT, font=(FONT, 20, "bold"), anchor="w").pack(fill="x", padx=32, pady=(20, 0))
        body = tk.Frame(self, bg=BG)
        body.pack(fill="both", expand=True, padx=32, pady=(14, 0))

        one = self.step(body, 1, "Select your emulator folder")
        tk.Label(one, text="Select the folder your emulator runs from, the one with the mods folder in it:", bg=SURFACE, fg=TEXT2,
                 font=(FONT, 10), anchor="w").pack(fill="x")
        tree = tk.Frame(one, bg=FIELD, highlightthickness=1, highlightbackground=BORDER)
        tree.pack(fill="x", pady=(8, 8))
        name = PLACEHOLDER_FOLDER.rstrip("\\/").replace("/", "\\").split("\\")[-1]
        row = tk.Frame(tree, bg=FIELD)
        row.pack(fill="x", padx=14, pady=(10, 0))
        tk.Label(row, text=f"{name}\\", bg=FIELD, fg=TEXT, font=(MONO, 10, "bold")).pack(side="left")
        tk.Label(row, text="   \u2190 select this folder", bg=FIELD, fg=SUCCESS, font=(MONO, 10, "bold")).pack(side="left")
        for i, f in enumerate(("mods\\", "    OutfitBodyManager\\", "    ViceHook.dll", "    OutfitBodyManager.asi")):
            tk.Label(tree, text=("    \u2514\u2500 " if i == 0 else "      \u251c\u2500 " if i < 3 else "      \u2514\u2500 ") + f.strip(),
                     bg=FIELD, fg=TEXT2, font=(MONO, 10), anchor="w").pack(fill="x", padx=14, pady=(0, 10 if i == 3 else 0))
        tk.Label(one, text=f"For example:  {PLACEHOLDER_FOLDER}\nUsually it's filled in for you: install.bat notes where it put the menu.",
                 bg=SURFACE, fg=MUTED, font=(FONT, 9), anchor="w", justify="left", wraplength=500).pack(fill="x", pady=(0, 10))
        Btn(one, "Select folder now", self.pick, "primary").pack(anchor="w")

        two = self.step(body, 2, "In game: R3 + d-pad Left, or F3")
        tk.Label(two, text="On a controller, hold R3 (press the right stick in) and press d-pad Left; on the keyboard, press F3. "
                           "My Outfits and My Body Types: save what you're wearing or your body shape, then wear or apply any "
                           "of them whenever you like. Rename, replace and delete there too.", bg=SURFACE, fg=TEXT2, font=(FONT, 10), anchor="w",
                 justify="left", wraplength=500).pack(fill="x")
        tk.Label(two, text="The menu also has the whole Wardrobe and Body Shape. Change the keys in the menu's Settings > Controls.",
                 bg=SURFACE, fg=MUTED, font=(FONT, 9), anchor="w", justify="left", wraplength=500).pack(fill="x", pady=(6, 0))

        three = self.step(body, 3, "Share and import")
        tk.Label(three, text="Select something here and press Share to copy its code. Paste someone's code and press Import: "
                             "it's in your game's menu straight away, even while you play.", bg=SURFACE, fg=TEXT2,
                 font=(FONT, 10), anchor="w", justify="left", wraplength=500).pack(fill="x")

        comm = tk.Frame(self, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        comm.pack(fill="x", padx=32)
        tk.Frame(comm, bg=DISCORD, width=4).pack(side="left", fill="y")
        cin = tk.Frame(comm, bg=SURFACE)
        cin.pack(side="left", fill="x", expand=True, padx=16, pady=12)
        tk.Label(cin, text="Looking for outfits?", bg=SURFACE, fg=TEXT, font=(FONT, 10, "bold"), anchor="w").pack(fill="x")
        tk.Label(cin, text=DISCORD_PITCH, bg=SURFACE, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left",
                 wraplength=360).pack(fill="x")
        Btn(comm, "Join the Discord", app.open_discord, "discord").pack(side="right", padx=16)
        foot = tk.Frame(self, bg=BG)
        foot.pack(fill="x", padx=32, pady=(16, 22))
        Btn(foot, "Got it", self.destroy, "secondary", padx=22).pack(side="right")
        self.present()

    def step(self, parent, n, title):
        outer = tk.Frame(parent, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        outer.pack(fill="x", pady=(0, 12))
        row = tk.Frame(outer, bg=SURFACE)
        row.pack(fill="x", padx=18, pady=14)
        badge = tk.Canvas(row, width=30, height=30, bg=SURFACE, highlightthickness=0)
        badge.pack(side="left", anchor="n", padx=(0, 14))
        badge.create_oval(1, 1, 29, 29, fill=ACCENT, outline="")
        badge.create_text(15, 15, text=str(n), fill="white", font=(FONT, 11, "bold"))
        col = tk.Frame(row, bg=SURFACE)
        col.pack(side="left", fill="x", expand=True)
        tk.Label(col, text=title, bg=SURFACE, fg=TEXT, font=(FONT, 12, "bold"), anchor="w").pack(fill="x", pady=(4, 6))
        return col

    def pick(self):
        self.grab_release()
        self.app.pick_folder()
        self.lift()
        self.grab_set()


class ShareDialog(Dialog):
    def __init__(self, app, item: Item):
        super().__init__(app, "Share", 620)
        self.app, self.item = app, item
        box = tk.Frame(self, bg=BG)
        box.pack(fill="both", expand=True, padx=26, pady=(20, 0))
        tk.Label(box, text=f"Share \u201c{item.name}\u201d", bg=BG, fg=TEXT, font=(FONT, 17, "bold"), anchor="w").pack(fill="x")
        tk.Label(box, text=f"A code for this {THING[item.kind]}. Anyone with this app can import it.", bg=BG, fg=MUTED,
                 font=(FONT, 10), anchor="w").pack(fill="x", pady=(2, 12))
        self.code = encode(item)
        t = tk.Text(box, height=5, wrap="char", bg=FIELD, fg=TEXT2, relief="flat", font=(MONO, 9), highlightthickness=1,
                    highlightbackground=BORDER, padx=10, pady=8)
        t.insert("1.0", self.code)
        t.configure(state="disabled")
        t.pack(fill="x")
        acts = tk.Frame(box, bg=BG)
        acts.pack(fill="x", pady=(12, 0))
        Btn(acts, "Copy code", self.copy, "primary", padx=22).pack(side="left")
        self.msg = tk.Label(acts, text="", bg=BG, fg=SUCCESS, font=(FONT, 9, "bold"))
        self.msg.pack(side="left", padx=12)
        tk.Label(acts, text=f"{len(self.code)} characters", bg=BG, fg=MUTED, font=(FONT, 9)).pack(side="right")
        comm = tk.Frame(self, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        comm.pack(fill="x", padx=26, pady=(18, 0))
        tk.Frame(comm, bg=DISCORD, width=4).pack(side="left", fill="y")
        tk.Label(comm, text="Post it in our Discord so other players can find it.", bg=SURFACE, fg=TEXT2, font=(FONT, 9),
                 anchor="w").pack(side="left", padx=14, pady=12)
        Btn(comm, "Open Discord", app.open_discord, "discord").pack(side="right", padx=14)
        foot = tk.Frame(self, bg=BG)
        foot.pack(fill="x", padx=26, pady=18)
        Btn(foot, "Done", self.destroy, "secondary", padx=22).pack(side="right")
        self.present()

    def copy(self):
        self.clipboard_clear()
        self.clipboard_append(self.code)
        self.msg.configure(text="Copied. Paste it in Discord.")
        self.app.say(f"Code for \u201c{self.item.name}\u201d copied.", "ok")


# ---------------------------------------------------------------------------------------------------------------------
# main window
# ---------------------------------------------------------------------------------------------------------------------

class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.cfg = load_config()
        self.game = GameDir(self.cfg.get("game_folder"))
        if not self.game.found():
            auto = GameDir.recorded() or find_game_folders()  # where install.bat put the menu, else a search
            if auto:
                self.game = GameDir(auto[0])
                update_config(game_folder=str(auto[0]))
        self.lib = None
        community_ui.theme = sys.modules[__name__]
        self.session = Session(self.cfg.get("community_url") or COMMUNITY_URL, self.cfg.get("community_token", ""),
                               lambda token: update_config(community_token=token))
        self.community_win = None
        self.kind = OUTFITS
        self.cur = None           # the selected Item
        self._stamp = None
        self.title(APP_NAME)
        self.geometry("1140x840")
        self.minsize(1040, 760)
        self.configure(bg=BG)
        self.styles()
        self.columnconfigure(0, weight=1)
        self.rowconfigure(2, weight=1)
        self.build_header()
        self.build_folder_bar()
        self.build_main()
        self.build_bottom()
        self.build_status()
        self.open_library(first=True)
        if not self.cfg.get("tutorial_seen"):
            update_config(tutorial_seen=True)
            self.after(500, lambda: QuickStart(self))
        self.after(1000, self.poll)

    # ---- look ----
    def styles(self):
        st = ttk.Style(self)
        st.theme_use("clam")
        for name, h in (("List.Treeview", 44), ("Flock.Treeview", 30)):
            st.layout(name, [("Treeview.treearea", {"sticky": "nswe"})])
            st.configure(name, background=SURFACE, fieldbackground=SURFACE, foreground=TEXT, rowheight=h, borderwidth=0, font=(FONT, 10))
            st.map(name, background=[("selected", SELECT)], foreground=[("selected", "#ffffff")])
            st.configure(name + ".Heading", background=SURFACE, foreground=MUTED, relief="flat", borderwidth=0,
                         font=(FONT, 8, "bold"), padding=(8, 6))
            st.map(name + ".Heading", background=[("active", SURFACE)])
        for name in ("Flock.Vertical.TScrollbar", "Vertical.TScrollbar"):
            st.configure(name, background=SURFACE2, troughcolor=SURFACE, bordercolor=SURFACE, lightcolor=SURFACE2,
                         darkcolor=SURFACE2, arrowcolor=MUTED, gripcount=0, relief="flat", arrowsize=12)
            st.map(name, background=[("active", "#2d3547"), ("!active", SURFACE2)], arrowcolor=[("active", TEXT)])

    def build_header(self):
        bar = tk.Frame(self, bg=HEADER)
        bar.grid(row=0, column=0, sticky="ew")
        tk.Frame(bar, bg=ACCENT, width=4).pack(side="left", fill="y")
        title = tk.Frame(bar, bg=HEADER)
        title.pack(side="left", padx=18, pady=14)
        tk.Label(title, text="Outfit & Body Manager", bg=HEADER, fg=TEXT, font=(FONT, 15, "bold")).pack(side="left")
        right = tk.Frame(bar, bg=HEADER)
        right.pack(side="right", padx=18)
        self.pill = tk.Label(right, bg=SURFACE2, fg=TEXT2, font=(FONT, 9, "bold"), padx=12, pady=6)
        self.pill.pack(side="left")
        self.fix_btn = Btn(right, "", self.run_fix, "warn", padx=12, pady=5)
        self.fix_script = None
        tk.Frame(right, bg=HEADER, width=14).pack(side="left")
        Btn(right, "Community", self.open_community, "discord").pack(side="left", padx=(0, 8))
        Btn(right, "Quick start", lambda: QuickStart(self), "primary").pack(side="left", padx=(0, 8))
        Btn(right, "About", self.show_about, "ghost", bg=HEADER).pack(side="left")

    def build_folder_bar(self):
        row = tk.Frame(self, bg=BG)
        row.grid(row=1, column=0, sticky="ew", padx=20, pady=(18, 14))
        row.columnconfigure(1, weight=1)
        tk.Label(row, text="EMULATOR FOLDER", bg=BG, fg=MUTED, font=(FONT, 8, "bold")).grid(row=0, column=0, padx=(0, 12))
        self.folder_entry = HintEntry(row, PLACEHOLDER_HINT)
        self.folder_entry.grid(row=0, column=1, sticky="ew", ipady=7)
        self.folder_entry.bind("<Return>", lambda e: self.set_folder(self.folder_entry.value()))
        if self.game.found():
            self.folder_entry.set(str(self.game.mods.parent))
        Btn(row, "Browse", self.pick_folder, "secondary").grid(row=0, column=2, padx=(8, 0))
        Btn(row, "Open", self.open_folder, "ghost", bg=BG).grid(row=0, column=3, padx=(8, 0))

    def build_main(self):
        main = tk.Frame(self, bg=BG)
        main.grid(row=2, column=0, sticky="nsew", padx=20)
        main.columnconfigure(1, weight=1)
        main.rowconfigure(0, weight=1)

        lib_outer, lib = card(main, None, row=0, column=0, sticky="ns", padx=(0, 14))
        lib_outer.configure(width=390)
        lib_outer.grid_propagate(False)
        lib_outer.pack_propagate(False)
        tabs = tk.Frame(lib, bg=SURFACE)
        tabs.pack(fill="x", pady=(0, 10))
        self.tab_btns = {}
        for k in (OUTFITS, BODIES, BOTH):
            b = tk.Label(tabs, bg=SURFACE, font=(FONT, 10, "bold"), padx=14, pady=7, cursor="hand2")
            b.pack(side="left", padx=(0, 6))
            b.bind("<Button-1>", lambda e, k=k: self.set_kind(k))
            self.tab_btns[k] = b
        foot = tk.Frame(lib, bg=SURFACE)
        foot.pack(side="bottom", fill="x", pady=(10, 0))
        more = tk.Label(foot, text="", bg=SURFACE, fg=ACCENT_HI, font=(FONT, 9, "bold"), cursor="hand2", anchor="w")
        more.pack(side="left")
        more.bind("<Button-1>", lambda e: self.more_action())
        self.more_link = more
        holder = tk.Frame(lib, bg=SURFACE)
        holder.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(holder, style="List.Treeview", columns=("who", "by"), show="tree", selectmode="browse")
        self.tree.column("#0", width=210, anchor="w")
        self.tree.column("who", width=62, anchor="w", stretch=False)
        self.tree.column("by", width=70, anchor="e", stretch=False)
        sb = ttk.Scrollbar(holder, orient="vertical", command=self.tree.yview, style="Flock.Vertical.TScrollbar")
        self.tree.configure(yscrollcommand=sb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.on_select())
        self.tree.bind("<Delete>", lambda e: self.delete())
        self.tree.bind("<F2>", lambda e: self.rename())
        self.empty_lib = tk.Label(lib, bg=SURFACE, fg=MUTED, font=(FONT, 10), justify="center")

        _, pv = card(main, None, row=0, column=1, sticky="nsew")
        self.empty = tk.Label(pv, text="Select something on the left.", bg=SURFACE, fg=MUTED, font=(FONT, 11))
        self.detail = tk.Frame(pv, bg=SURFACE)
        head = tk.Frame(self.detail, bg=SURFACE)
        head.pack(fill="x")
        acts = tk.Frame(head, bg=SURFACE)  # packed first: a long name or line never pushes the buttons out
        acts.pack(side="right", anchor="n", padx=(12, 0))
        Btn(acts, "Share", self.share, "primary", padx=22).pack(side="left")
        Btn(acts, "Publish", self.publish, "discord").pack(side="left", padx=(8, 0))
        Btn(acts, "Rename", self.rename, "secondary").pack(side="left", padx=(8, 0))
        Btn(acts, "Delete", self.delete, "danger").pack(side="left", padx=(8, 0))
        left = tk.Frame(head, bg=SURFACE)
        left.pack(side="left", fill="x", expand=True)
        self.pv_name = tk.Label(left, bg=SURFACE, fg=TEXT, font=(FONT, 20, "bold"), anchor="w")
        self.pv_name.pack(fill="x")
        self.pv_meta = tk.Label(left, bg=SURFACE, fg=MUTED, font=(FONT, 10), anchor="w", justify="left", wraplength=340)
        self.pv_meta.pack(fill="x", pady=(4, 0))
        self.hint = tk.Label(self.detail, bg=SURFACE2, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", padx=12, pady=8)
        self.hint.pack(fill="x", pady=(14, 12))
        tk.Frame(self.detail, bg=BORDER, height=1).pack(fill="x")
        self.area = tk.Frame(self.detail, bg=SURFACE)
        self.area.pack(fill="both", expand=True, pady=(10, 0))
        self.pieces = ttk.Treeview(self.area, style="Flock.Treeview", columns=("n", "type", "item", "more"), show="headings", selectmode="none")
        for c, t, w, a in (("n", "#", 44, "e"), ("type", "PIECE", 130, "w"), ("item", "ID", 170, "w"), ("more", "DETAIL", 180, "w")):
            self.pieces.heading(c, text=t, anchor=a)
            self.pieces.column(c, width=w, anchor=a, stretch=(c == "more"))
        self.pieces_sb = ttk.Scrollbar(self.area, orient="vertical", command=self.pieces.yview, style="Flock.Vertical.TScrollbar")
        self.pieces.configure(yscrollcommand=self.pieces_sb.set)
        self.bars = tk.Canvas(self.area, bg=SURFACE, highlightthickness=0)
        self.bars.bind("<Configure>", lambda e: self.draw_bars())

    def build_bottom(self):
        row = tk.Frame(self, bg=BG)
        row.grid(row=3, column=0, sticky="ew", padx=20, pady=14)
        row.columnconfigure(0, weight=3, uniform="b")
        row.columnconfigure(1, weight=2, uniform="b")
        _, imp = card(row, "Import a code", row=0, column=0, sticky="nsew", padx=(0, 7))
        imp.columnconfigure(0, weight=1)
        self.code_entry = HintEntry(imp, "Paste an OUTFIT1-, BODY1- or BOTH1- code")
        self.code_entry.grid(row=0, column=0, sticky="ew", ipady=7)
        self.code_entry.bind("<Return>", lambda e: self.import_code())
        Btn(imp, "Paste", self.paste, "secondary").grid(row=0, column=1, padx=(8, 0))
        Btn(imp, "Import", self.import_code, "primary", padx=24).grid(row=0, column=2, padx=(8, 0))
        tk.Label(imp, text="Imports show up in the game's menu (My Outfits, My Body Types, My Outfit + Body) right away.", bg=SURFACE,
                 fg=MUTED, font=(FONT, 9), anchor="w").grid(row=1, column=0, columnspan=3, sticky="w", pady=(10, 0))

        comm = tk.Frame(row, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        comm.grid(row=0, column=1, sticky="nsew", padx=(7, 0))
        tk.Frame(comm, bg=DISCORD, width=4).pack(side="left", fill="y")
        cin = tk.Frame(comm, bg=SURFACE)
        cin.pack(side="left", fill="both", expand=True, padx=16, pady=14)
        tk.Label(cin, text="COMMUNITY", bg=SURFACE, fg=MUTED, font=(FONT, 8, "bold"), anchor="w").pack(fill="x")
        tk.Label(cin, text="Looking for outfits?", bg=SURFACE, fg=TEXT, font=(FONT, 12, "bold"), anchor="w").pack(fill="x", pady=(6, 2))
        tk.Label(cin, text=DISCORD_PITCH, bg=SURFACE, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=320).pack(fill="x")
        Btn(cin, "Join the Discord", self.open_discord, "discord").pack(anchor="w", pady=(10, 0))

    def build_status(self):
        bar = tk.Frame(self, bg=HEADER)
        bar.grid(row=4, column=0, sticky="ew")
        self.status = tk.Label(bar, text="Ready.", bg=HEADER, fg=TEXT2, anchor="w", font=(FONT, 9), padx=20, pady=8)
        self.status.pack(side="left", fill="x", expand=True)
        tk.Label(bar, text=f"v{VERSION}", bg=HEADER, fg=MUTED, font=(FONT, 9), padx=20).pack(side="right")

    def say(self, text, kind="info"):
        self.status.configure(text=text, fg={"info": TEXT2, "ok": SUCCESS, "warn": WARN, "err": DANGER}[kind])

    # ---- the game and the library ----
    def update_pill(self):
        script = None
        if not self.game.found():
            self.pill.configure(text="Emulator folder not set", bg=SURFACE2, fg=TEXT2)
        else:
            s = self.game.status()
            if not s["vicehook"]:
                self.pill.configure(text="ViceHook not installed", bg="#3a2c12", fg=WARN)
                script = "ViceHook"
            elif not s["menu"]:
                self.pill.configure(text="In-game menu not installed", bg="#3a2c12", fg=WARN)
                script = "install.bat"
            else:
                self.pill.configure(text="\u25cf  Ready in game (R3 + Left, F3)", bg="#143328", fg=SUCCESS)
        if script == self.fix_script:
            return
        self.fix_script = script
        if script:
            self.fix_btn.configure(text="Install ViceHook" if script == "ViceHook" else f"Run {script}")
            self.fix_btn.pack(side="left", padx=(8, 0), after=self.pill)
        else:
            self.fix_btn.pack_forget()

    def run_fix(self):
        script = self.fix_script
        if not script:
            return
        if script == "ViceHook":
            script = "install.bat"  # it offers to download and install ViceHook, then puts the menu in
        path = scripts_dir() / script
        if not path.is_file():
            messagebox.showerror(APP_NAME, f"{script} wasn't found next to the app:\n{path}\n\n"
                                 "Download the latest release and run it from that folder.", parent=self)
            return
        try:
            if os.name == "nt":
                import subprocess
                subprocess.Popen(["cmd.exe", "/c", str(path)], cwd=str(path.parent),
                                 creationflags=subprocess.CREATE_NEW_CONSOLE)
            else:
                open_path(path)
        except OSError as e:
            messagebox.showerror(APP_NAME, f"Couldn't start {script}:\n{e}", parent=self)
            return
        self.say(f"Started {script}. Follow the window it opened; this app picks up the result by itself.", "info")

    def open_library(self, first=False):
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
                    self.say(f"Moved {n} outfit(s) from the old app into your library.", "ok")
        else:
            self.lib = None
        self._stamp = None
        self.update_pill()
        self.refresh()

    def set_folder(self, text):
        text = text.strip().strip('"')
        g = GameDir(text)
        if not text:
            return
        if not Path(text).is_dir():
            return self.say("That folder doesn't exist. Check the address for typos.", "err")
        if not g.found():
            return self.say("The in-game menu isn't in that folder. Select the folder your emulator runs from (the one with "
                            "the mods folder in it), or run install.bat first.", "warn")
        self.game = g
        update_config(game_folder=str(g.mods.parent))
        self.folder_entry.set(str(g.mods.parent))
        self.open_library()
        self.say("Emulator folder set.", "ok")

    def pick_folder(self):
        start = self.folder_entry.value() or None
        folder = filedialog.askdirectory(parent=self, title="Select the folder your emulator runs from (the one with the mods folder in it)",
                                         initialdir=start if start and Path(start).is_dir() else None)
        if folder:
            self.set_folder(os.path.normpath(folder))

    def open_folder(self):
        if self.game.found():
            open_path(self.game.mods.parent)
        else:
            self.say("Set the emulator folder first.", "warn")

    def poll(self):
        """The game saves into the same folder: anything new, changed or gone shows up within a second."""
        if self.lib and self.lib.stamp() != self._stamp:
            self.refresh()
        self.after(1000, self.poll)

    # ---- list and detail ----
    def set_kind(self, k):
        self.kind = k
        self.cur = None
        self.refresh()

    def refresh(self, select_file=None):
        keep = select_file or (self.cur.file if self.cur and self.cur.kind == self.kind else None)
        self._stamp = self.lib.stamp() if self.lib else None  # what this list shows (poll compares against it)
        self.tree.delete(*self.tree.get_children())
        items = self.lib.items(self.kind) if self.lib else []
        counts = {k: (len(self.lib.items(k)) if self.lib else 0) for k in (OUTFITS, BODIES, BOTH)}
        for k, b in self.tab_btns.items():
            sel = k == self.kind
            b.configure(text=f"{KIND_TITLE[k]}  {counts[k]}", bg=SELECT if sel else SURFACE2, fg=TEXT if sel else MUTED)
        more = {OUTFITS: "+ Add the outfits saved in the Wardrobe's slots (Wardrobe > Outfits)",
                BOTH: "+ Combine an outfit and a body type you have"}.get(self.kind, "")
        self.more_link.configure(text=more if self.lib else "")
        self.items = {i.file: i for i in items}
        for i in items:
            self.tree.insert("", "end", iid=i.file, text="   " + i.name,
                             values=(i.who.capitalize() if i.who else "Anyone", "in game" if i.saved_by == "game" else "app"))
        if items:
            self.empty_lib.place_forget()
        else:
            msg = ("Select your emulator's folder above." if not self.lib else
                   f"No {KIND_TITLE[self.kind].lower()} yet.\nIn game, open the menu (R3 + Left, or F3) and save one,\nor import a code below.")
            self.empty_lib.configure(text=msg)
            self.empty_lib.place(relx=0.5, rely=0.5, anchor="center")
        if keep and keep in self.items:
            self.tree.selection_set(keep)
            self.tree.see(keep)
            self.show(self.items[keep])
        else:
            self.show(None)

    def on_select(self):
        sel = self.tree.selection()
        self.show(self.items.get(sel[0]) if sel else None)

    def show(self, item):
        self.cur = item
        if not item:
            self.detail.pack_forget()
            self.empty.place(relx=0.5, rely=0.5, anchor="center")
            return
        self.empty.place_forget()
        self.detail.pack(fill="both", expand=True)
        self.pv_name.configure(text=item.name)
        when = time.strftime("%b %d, %Y", time.localtime(item.created)) if item.created else ""
        who = item.who.capitalize() if item.who else "Anyone"
        if item.kind == OUTFITS:
            meta = [f"{who}'s outfit", f"{len(item.pieces())} pieces"]
            hint = ("In game: the menu \u25b8 My Outfits \u25b8 select it \u25b8 A / Enter to wear it. "
                    f"It's {who}'s, so play as {who} to wear it.")
        elif item.kind == BOTH:
            set_n = sum(len(item.shape.get(g, {})) for g in ("body", "face", "fit"))
            meta = [f"{who}'s outfit + body", f"{len(item.pieces())} pieces", f"{set_n} sliders set"]
            hint = ("In game: the menu \u25b8 My Outfit + Body \u25b8 select it \u25b8 A / Enter to put on the outfit and the body. "
                    f"Play as {who} to wear it.")
        else:
            set_n = sum(len(item.shape.get(g, {})) for g in ("body", "face", "fit"))
            meta = ["Body type" + (f" made on {who}" if item.who else ""), f"{set_n} sliders set", f"size {item.shape.get('size', 100):.0f}%"]
            hint = "In game: the menu \u25b8 My Body Types \u25b8 select it \u25b8 A / Enter to apply it to whoever you're playing."
        if when:
            meta.append(f"saved {when}" + (" in game" if item.saved_by == "game" else ""))
        self.pv_meta.configure(text="   \u2022   ".join(meta))
        self.hint.configure(text=hint)
        for w in (self.pieces, self.pieces_sb, self.bars):
            w.pack_forget()
        if item.kind != BODIES:
            self.pieces.delete(*self.pieces.get_children())
            for n, t in enumerate(item.pieces(), 1):
                self.pieces.insert("", "end", values=(n, *describe(t)))
        if item.kind == BOTH:
            self.bars.configure(height=190)
            self.bars.pack(side="bottom", fill="x", pady=(10, 0))
            self.after(10, self.draw_bars)
        if item.kind != BODIES:
            self.pieces_sb.pack(side="right", fill="y")
            self.pieces.pack(side="left", fill="both", expand=True)
        else:
            self.bars.pack(fill="both", expand=True)
            self.after(10, self.draw_bars)

    def draw_bars(self):
        c = self.bars
        c.delete("all")
        item = self.cur
        if not item or item.kind == OUTFITS:
            return
        rows = [(f"{pretty(k)}", v, g) for g in ("body", "face", "fit") for k, v in sorted(item.shape.get(g, {}).items())]
        if not rows:
            return c.create_text(c.winfo_width() / 2, 50, text="Nothing set: this is the character's own body.", fill=MUTED, font=(FONT, 11))
        w = max(c.winfo_width(), 400)
        colw = (w - 20) / 2
        per = -(-len(rows) // 2)
        for idx, (label, v, g) in enumerate(rows):
            col, r = divmod(idx, per)
            x0, y = 6 + col * colw, 6 + r * 28
            c.create_text(x0, y + 10, anchor="w", fill=TEXT2, font=(FONT, 9), text=label + ("" if g == "body" else f" ({g})"))
            tx0, tx1 = x0 + 150, x0 + colw - 56
            mid, half = (tx0 + tx1) / 2, (tx1 - tx0) / 2
            c.create_rectangle(tx0, y + 7, tx1, y + 13, fill=SURFACE2, outline="")
            span = 10.0 if g == "fit" else 100.0
            end = mid + half * max(-1.0, min(1.0, v / span))
            c.create_rectangle(min(mid, end), y + 7, max(mid, end), y + 13, outline="", fill=ACCENT if v >= 0 else WARN)
            c.create_line(mid, y + 3, mid, y + 17, fill=MUTED)
            c.create_text(x0 + colw - 12, y + 10, anchor="e", fill=TEXT, font=(FONT, 9, "bold"), text=f"{v:+g}")

    # ---- actions ----
    def need_lib(self):
        if not self.lib:
            self.say("Select your emulator's folder first (the box at the top).", "warn")
            return False
        return True

    def share(self):
        if self.cur:
            try:
                ShareDialog(self, self.cur)
            except CodeError as e:
                self.say(f"Can't make a code: {e}", "err")

    def publish(self):
        if not self.cur:
            return
        if not self.session.configured:
            return self.say("The community library isn't set up in this version of the app yet. Share a code instead.", "warn")
        PublishDialog(self, self.session, self.cur)

    def open_community(self):
        if self.community_win is not None and self.community_win.winfo_exists():
            self.community_win.lift()
            return self.community_win.focus_set()
        self.community_win = CommunityWindow(self, self.session)

    def rename(self):
        if not self.cur or not self.need_lib():
            return
        new = ask_text(self, "Rename", "New name", self.cur.name)
        if not new or new == self.cur.name:
            return
        try:
            item = self.lib.rename(self.cur, new)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't rename: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Renamed to \u201c{item.name}\u201d. The game shows the new name too.", "ok")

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
            self.code_entry.set(self.clipboard_get().strip())
        except tk.TclError:
            self.say("Your clipboard is empty.", "warn")

    def import_code(self):
        raw = self.code_entry.value()
        if not raw:
            return self.say("Paste a code first.", "warn")
        if not self.need_lib():
            return
        try:
            item = decode(raw)
        except CodeError as e:
            return self.say(f"That code doesn't work: {e}", "err")
        same = self.lib.find_same(item)
        self.code_entry.set("")
        self.kind = item.kind
        if same:
            self.refresh(select_file=same.file)
            return self.say(f"You already have this as \u201c{same.name}\u201d. Nothing was added twice.", "warn")
        try:
            item = self.lib.add(item)
        except (CodeError, OSError) as e:
            return self.say(f"Couldn't save it: {e}", "err")
        self.refresh(select_file=item.file)
        self.say(f"Imported \u201c{item.name}\u201d. It's in your game's menu straight away.", "ok")

    def more_action(self):
        if self.kind == BOTH:
            self.combine()
        else:
            self.import_slots()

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

    def import_slots(self):
        if not self.need_lib():
            return
        found = self.game.saved_slots()
        added = 0
        for label, who, outfit in found:
            item = Item(kind=OUTFITS, name=label, who=who, outfit=outfit)
            if not self.lib.find_same(item):
                self.lib.add(item)
                added += 1
        self.kind = OUTFITS
        self.refresh()
        if not found:
            self.say("The Wardrobe has no saved outfit slots (Wardrobe > Outfits) to import.", "warn")
        else:
            self.say(f"Imported {added} of the Wardrobe's {len(found)} saved outfits" + (" (the rest were already here)." if added < len(found) else "."), "ok")

    def show_about(self):
        messagebox.showinfo(
            f"About {APP_NAME}",
            f"{APP_NAME}  v{VERSION}\n\n"
            "Save, wear and share outfits and body types for Jason and Lucia.\n\n"
            "In game it's its own menu (OutfitBodyManager.asi, a ViceHook plugin): hold R3 and press d-pad Left, or F3.\n"
            "This app and the game share one library:\n"
            f"{self.lib.root if self.lib else '(set the emulator folder)'}\n\n"
            "Credits: the wardrobe and body shape engine by ACDevkit and contributors (MIT License); Body Shape method by\n"
            "Modmee, KLVS and Z-ROX; ViceHook by Ethan Aldrich (MIT License). Licences are in the licenses folder.\n\n"
            + DISCORD_PITCH, parent=self)

    def open_discord(self):
        webbrowser.open(DISCORD_INVITE)


def main():
    if os.name == "nt":
        try:
            import ctypes
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except Exception:
            pass
    App().mainloop()


if __name__ == "__main__":
    main()
