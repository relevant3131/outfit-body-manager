"""
stage.py - the app's one drawing surface: glass, words and icons on a canvas, and everything that moves or can be pressed.

  Stage          a page at a time: panes, texts and Controls placed in the app's own units (pixels at 100 % scaling), a
                 part that scrolls, one question on top (a sheet), short messages, and quick slides between pages.
  Control        something to press: it lights up under the mouse and under the keyboard the same way, as in the game's menu.
  Field          a text box.

The mouse and the keyboard share one "you are here" (hot): Tab and the arrows move it, Enter or Space presses, Esc goes back.
"""
import os
import sys
import tempfile
import tkinter as tk
import tkinter.font as tkfont

from PIL import ImageTk

from glass import ASSETS, FIELD_BG, PAD, Glass

INK, SUB, SUB_LIT = "#ffffff", "#d3c3f6", "#f3ebff"
GOOD, WARN, BAD = "#7df0bd", "#ffcb7a", "#ffa9c0"
MEDIUM, SEMI, BOLD = "Sora Medium", "Sora SemiBold", "Sora"
OTHER = {MEDIUM: "Onest Medium", SEMI: "Onest", BOLD: "Onest"}  # letters Sora doesn't have (Russian)
STEP_MS = 15


def rgb(c):
    return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))


def ease(t):
    return 1 - (1 - t) ** 3


def load_fonts():
    """Sora, and Onest for Russian, for this program only: nothing is installed on the PC. Call it before the window is made."""
    menus = ASSETS.parent.parent / "menu" / "assets"  # the menu's own; in the built app they're all in ASSETS
    files = [f for d in (ASSETS, menus) for f in sorted(d.glob("*.ttf"))]
    if sys.platform == "win32":
        import ctypes
        for f in files:
            ctypes.windll.gdi32.AddFontResourceExW(str(f), 0x10, 0)  # FR_PRIVATE
    elif "FONTCONFIG_FILE" not in os.environ:  # run from its source on Linux
        conf = os.path.join(tempfile.mkdtemp(), "fonts.conf")
        with open(conf, "w", encoding="utf-8") as f:
            f.write(f'<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd"><fontconfig><dir>{ASSETS}</dir><dir>{menus}</dir>'
                    "<include ignore_missing=\"yes\">/etc/fonts/fonts.conf</include></fontconfig>")
        os.environ["FONTCONFIG_FILE"] = conf


def other_letters(text):
    return any("\u0400" <= c <= "\u04ff" for c in text)


class Said(str):
    """Words that are shown as they are: translated already, or a name, a code or a folder. Every other text the stage gets is
    English, and it's translated where it's drawn (Stage.tr)."""


class Control:
    def __init__(self, key, box, press, help_="", also=None, field=None, area=False, layer=0, more=None):
        self.key, self.box, self.press, self.help = key, box, press, help_
        self.also = also    # a row this button is in: it stays lit with it
        self.field, self.area, self.layer = field, area, layer
        self.more = more or {}  # other keys on it: {"Delete": fn}
        self.frames, self.item, self.at, self.to = None, None, 0, 0
        self.subs = []      # quieter words on it, brighter while it's lit
        self.knob = None    # a switch: [track item, knob item, x, y, on]


class Field:
    """A text box that lives as long as the window; pages only place it."""

    def __init__(self, stage, hint, size=15):
        self.stage, self.hint, self.empty = stage, hint, True
        self.changed = self.enter = None
        self.entry = tk.Entry(stage, bg=FIELD_BG, fg=SUB, insertbackground=INK, relief="flat", bd=0, highlightthickness=0,
                              selectbackground="#6433ea", selectforeground=INK, font=stage.font(MEDIUM, size))
        self.size = size
        self.entry.insert(0, hint)
        e = self.entry
        e.bind("<FocusIn>", self._in)
        e.bind("<FocusOut>", self._out)
        e.bind("<KeyRelease>", self._key)
        for paste in ("<<Paste>>", "<<Cut>>"):
            e.bind(paste, lambda ev: stage.after(1, self._tell), add="+")

    def _in(self, _=None):
        if self.empty:
            self.entry.delete(0, "end")
            self.entry.configure(fg=INK)
            self.empty = False
        self.stage.lit_field(self)

    def _out(self, _=None):
        if not self.entry.get():
            self.empty = True
            self.entry.insert(0, self.stage.say_it(self.hint))
            self.entry.configure(fg=SUB)

    def _key(self, e):
        if e.keysym not in ("Return", "Tab", "Escape", "Up", "Down"):
            self._tell()

    def _tell(self):
        if self.changed:
            self.changed(self.value())

    def retell(self):
        """Its hint and its lettering, in the language there is now."""
        self.entry.configure(font=self.stage.font(MEDIUM, self.size))
        if self.empty:
            self.entry.delete(0, "end")
            self.entry.insert(0, self.stage.say_it(self.hint))

    def value(self):
        return "" if self.empty else self.entry.get().strip()

    def set(self, text):
        self.entry.delete(0, "end")
        self.empty = False
        self.entry.configure(fg=INK)
        self.entry.insert(0, text)
        if not text and self.stage.focus_get() is not self.entry:
            self._out()


class Area:
    """The part of a page that scrolls. n rows of the same height are drawn only while they're in sight."""

    def __init__(self, top, bottom):
        self.top, self.bottom = top, bottom
        self.height = 0.0
        self.off = self.goal = 0
        self.rows = None    # (how many, row height, draw(i, y))
        self.drawn = {}     # row -> (canvas items, controls)

    def most(self):
        return max(0, self.height - (self.bottom - self.top))


class Stage(tk.Canvas):
    def __init__(self, parent, scale=1.0):
        super().__init__(parent, highlightthickness=0, bd=0, bg="#12032a", takefocus=1)
        self.s = scale
        self.g = Glass(scale)
        self.photos, self.fonts, self.widths = {}, {}, {}
        self.tr, self.other = None, False  # what translates (None: English), and whether its letters aren't in Sora
        self.controls, self.hot, self.layer = [], None, 0
        self.area = None
        self.build = None       # draws the page: build(stage)
        self.on_back = None
        self.default_help = ""
        self.help_items = None
        self.message = None     # (text, colour, until job)
        self.moving, self.job = {}, None
        self.slide, self.slide_job, self.scroll_job = 0, None, None
        self.tags_now, self.rec = ("pg",), None
        self.size = (0, 0)
        self.question = None
        self.bind("<Motion>", self._motion)
        self.bind("<Leave>", lambda e: self.set_hot(None) if self.by_mouse else None)
        self.bind("<Button-1>", self._down)
        self.bind("<B1-Motion>", self._drag)
        self.bind("<ButtonRelease-1>", self._up)
        self.by_mouse = False
        self.pressed = self.grab = None
        root = self.winfo_toplevel()
        root.bind("<MouseWheel>", lambda e: self.scroll(-e.delta / 120 * 96))
        root.bind("<Button-4>", lambda e: self.scroll(-96))
        root.bind("<Button-5>", lambda e: self.scroll(96))
        root.bind("<Key>", self._keys)
        root.bind("<Tab>", lambda e: self.step(1) or "break")
        root.bind("<Shift-Tab>", lambda e: self.step(-1) or "break")
        try:
            root.bind("<ISO_Left_Tab>", lambda e: self.step(-1) or "break")
        except tk.TclError:
            pass  # only X11 has that key

    # ---- sizes, pictures, words ----
    @property
    def w(self):
        return self.size[0] / self.s

    @property
    def h(self):
        return self.size[1] / self.s

    def photo(self, im):
        have = self.photos.get(id(im))
        if not have:
            have = self.photos[id(im)] = (im, ImageTk.PhotoImage(im))
        return have[1]

    def speak(self, tr, other):
        """Another language from the next page on."""
        self.tr, self.other = tr, other
        self.widths.clear()

    def say_it(self, text):
        return text if isinstance(text, Said) else Said(self.tr(text) if self.tr else text)

    def font(self, family, size, text=""):
        if self.other or other_letters(text):
            family = OTHER[family]
        k = (family, size)
        if k not in self.fonts:
            self.fonts[k] = tkfont.Font(root=self, family=family, size=-max(1, round(size * self.s)), weight="bold" if family in (BOLD, OTHER[BOLD]) else "normal")
        return self.fonts[k]

    def wide(self, text, size, family=MEDIUM):
        text = self.say_it(text)
        k = (text, size, family)
        if k not in self.widths:
            if len(self.widths) > 4000:
                self.widths.clear()
            self.widths[k] = self.font(family, size, text).measure(text) / self.s
        return self.widths[k]

    def small(self, text, size, family, most, least=0.72):
        """The size for a text of one line: another language's words get smaller before they're cut."""
        said = self.say_it(text)
        if said != text:
            full = size
            while size > full * least and self.wide(said, size, family) > most:
                size -= 0.5
        return size

    def cut(self, text, size, family, most):
        """The text, or as much of it as fits with an ellipsis."""
        text = self.say_it(text)
        if self.wide(text, size, family) <= most:
            return text
        lo, hi = 0, len(text)
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.wide(Said(text[:mid].rstrip() + "\u2026"), size, family) <= most:
                lo = mid
            else:
                hi = mid - 1
        return Said(text[:lo].rstrip() + "\u2026")

    def lines(self, text, size, family, most, limit=9):
        out, line = [], ""
        for word in self.say_it(text).split():
            t = Said((line + " " + word).strip())
            if line and self.wide(t, size, family) > most:
                out.append(line)
                t = Said(word)
            line = t
        out.append(line)
        if len(out) > limit:
            out = out[:limit - 1] + [Said(" ".join(out[limit - 1:]))]
        return [self.cut(x, size, family, most) for x in out]

    def block(self, text, size, family, most, limit):
        """-> (size, lines): another language's words get smaller until they fit in the lines there are."""
        said = self.say_it(text)
        least = size * 0.72 if said != text else size
        while size > least and (len(self.lines(said, size, family, most)) > limit or any(self.wide(w, size, family) > most for w in map(Said, said.split()))):
            size -= 0.5
        return size, self.lines(said, size, family, most, limit)

    # ---- drawing (in units; inside the scrolling part y counts from its own top) ----
    def _y(self, y):
        a = self.area
        return y + a.top - a.off / self.s if a and "sc" in self.tags_now else y

    def _made(self, item):
        if self.rec is not None:
            self.rec[0].append(item)
        return item

    def image(self, im, x, y, anchor="nw"):
        return self._made(self.create_image(round(x * self.s) + self.slide, round(self._y(y) * self.s), image=self.photo(im), anchor=anchor, tags=self.tags_now))

    def pane(self, x, y, w, h, kind="glass", r=16):
        return self.image(self.g.pane(w, h, kind, r), x - PAD, y - PAD)

    def icon(self, name, x, y, size, colour=INK):
        return self.image(self.g.icon(name, size, rgb(colour)), x, y, "center")

    def text(self, x, y, text, size=16, colour=INK, family=MEDIUM, anchor="w", most=None):
        if most is not None:
            size = self.small(text, size, family, most)
            text = self.cut(text, size, family, most)
        text = self.say_it(text)
        return self._made(self.create_text(round(x * self.s) + self.slide, round(self._y(y) * self.s), text=text, fill=colour, font=self.font(family, size, text),
                                           anchor=anchor, tags=self.tags_now))

    def words(self, x, y, text, size=16, colour=SUB, family=MEDIUM, most=400, lead=1.45, limit=9):
        """Text over as many lines as it needs. -> how many."""
        step = size * lead
        size, ls = self.block(text, size, family, most, limit)
        for i, line in enumerate(ls):
            self.text(x, y + i * step, line, size, colour, family)
        return len(ls)

    def control(self, key, x, y, w, h, press, help_="", glass=("glass", "on"), r=16, **kw):
        """A piece of glass to press."""
        c = Control(key, (x, y, w, h), press, help_, area="sc" in self.tags_now, layer=self.layer, **kw)
        if glass:
            c.frames = self.g.steps(w, h, glass[0], glass[1], r)
            c.item = self.image(c.frames[0], x - PAD, y - PAD)
        self.controls.append(c)
        if self.rec is not None:
            self.rec[1].append(c)
        return c

    def button(self, key, x, y, w, h, label, press, icon=None, kind="quiet", size=15, help_="", r=None, colour=INK, **kw):
        c = self.control(key, x, y, w, h, press, help_, {"quiet": ("quiet", "on"), "go": ("on", "lit"), "red": ("red", "red_on"),
                                                         "inrow": ("quiet", "lit")}[kind], r or min(h / 2, 22), **kw)
        side = size * 1.35 + 8 if icon else 0
        size = self.small(label, size, SEMI, w - 24 - side)
        label = self.cut(label, size, SEMI, w - 24 - side)
        x0 = x + (w - self.wide(label, size, SEMI) - side) / 2
        if icon:
            self.icon(icon, x0 + size * 0.67, y + h / 2, size * 1.35, colour)
        self.text(x0 + side, y + h / 2, label, size, colour, SEMI)
        return c

    def switch(self, c, x, y, on):
        """An on/off switch drawn on control c; flip(c, on) slides it."""
        track = self.image(self.g.switch(1.0 if on else 0.0), x, y)
        knob = self.image(self.g.dot(21, (255, 255, 255) if on else (203, 182, 242)), x + (28.5 if on else 4.5), y + 4.5)
        c.knob = [track, knob, x, y, on]

    def flip(self, c, on):
        track, knob, x, y, _ = c.knob
        c.knob[4] = on
        n = [0]

        def step():
            n[0] += 1
            t = ease(n[0] / 9)
            t = t if on else 1 - t
            try:
                self.itemconfigure(track, image=self.photo(self.g.switch(round(t, 1) if n[0] < 9 else float(on))))
                self.itemconfigure(knob, image=self.photo(self.g.dot(21, (255, 255, 255) if t > 0.5 else (203, 182, 242))))
                px = round((x + 4.5 + 24 * t) * self.s) + self.slide
                self.coords(knob, px, self.coords(track)[1] + 4.5 * self.s)
            except (tk.TclError, IndexError):
                return  # another page is up
            if n[0] < 9:
                self.after(STEP_MS, step)
        step()

    def field(self, key, x, y, w, h, field, help_="", r=16, pad=18):
        c = self.control(key, x, y, w, h, lambda: field.entry.focus_set(), help_, ("field", "field_on"), r, field=field)
        self._made(self.create_window(round((x + pad) * self.s) + self.slide, round((self._y(y) + h / 2) * self.s), window=field.entry, anchor="w",
                                      width=round((w - pad - 14) * self.s), height=round(min(h - 8, 30) * self.s), tags=self.tags_now + ("win",)))
        return c

    def lit_field(self, field):
        for c in self.controls:
            if c.field is field:
                self.set_hot(c)

    # ---- the scrolling part ----
    def open_area(self, top, bottom, rows=None):
        """What's drawn until close_area() scrolls between top and bottom. rows: (how many, height, draw(i, y))."""
        self.area = Area(top, bottom)
        self.area.rows = rows
        self.tags_now = ("pg", "sc")
        if rows:
            self.area.height = rows[0] * rows[1]
            self.close_area()

    def close_area(self, height=None):
        self.tags_now = ("pg",)
        if height is not None:
            self.area.height = height

    def new_rows(self, n, draw):
        """Other rows in the same place (a search), the rest of the page as it is."""
        a = self.area
        for items, controls in a.drawn.values():
            self.delete(*items)
            for c in controls:
                self.controls.remove(c)
                self.moving.pop(c, None)
                self.hot = None if self.hot is c else self.hot
        a.drawn, a.rows, a.height, a.off, a.goal = {}, (n, a.rows[1], draw), n * a.rows[1], 0, 0
        self.delete("cover", "bar")
        self._fill_rows()
        self._covers()
        self.tag_raise("fixed")
        self.tag_raise("msg")

    def part(self, tag, draw, scrolls=False):
        """A small part of the page that changes by itself (a value, a preview): draws it, in place of how it was."""
        self.delete(tag)
        was, self.tags_now = self.tags_now, ("pg", "sc", tag) if scrolls else ("pg", tag)
        draw()
        self.tags_now = was
        if scrolls and self.find_withtag("cover"):
            self.tag_lower(tag, "cover")

    def _covers(self):
        """The window's background again, above and below the part that scrolls, so its rows end there."""
        a = self.area
        if not a or a.most() <= 0:
            return
        bg = self.g.background(*self.size)
        top, bottom = round(a.top * self.s), round(a.bottom * self.s)
        for y0, y1 in ((0, top), (bottom, self.size[1])):
            im = self.g._keep(("cover", self.size, y0, y1), lambda: bg.crop((0, y0, self.size[0], y1)))
            self.create_image(0, y0, image=self.photo(im), anchor="nw", tags=("cover",))
        self.tag_raise("sc", "bg")
        self.tag_raise("cover", "sc")
        self.create_image(0, 0, image=self._bar(), anchor="n", tags=("bar",))
        self._place_bar()

    def _bar(self):
        a = self.area
        room = a.bottom - a.top
        n = max(36, room * room / max(a.height, 1))
        a.bar = n
        im = self.g._keep(("bar", round(n)), lambda: self._bar_picture(n))
        return self.photo(im)

    def _bar_picture(self, n):
        from PIL import Image
        from glass import _round_mask
        w, h = self.g.px(6), self.g.px(n)
        im = Image.new("RGBA", (w, h), (196, 168, 255, 0))
        im.putalpha(_round_mask(w, h, w / 2).point(lambda v: v * 190 // 255))
        return im

    def _place_bar(self):
        a = self.area
        if a.most() > 0:
            y = a.top + (a.bottom - a.top - a.bar) * a.off / self.s / a.most()
            self.coords("bar", self.size[0] - round(10 * self.s), round(y * self.s))

    def _fill_rows(self):
        a = self.area
        if not a or not a.rows:
            return
        n, rh, draw = a.rows
        first = max(0, int(a.off / self.s / rh) - 2)
        last = min(n, int((a.off / self.s + a.bottom - a.top) / rh) + 3)
        for i in [i for i in a.drawn if not first <= i < last]:
            items, controls = a.drawn.pop(i)
            self.delete(*items)
            for c in controls:
                self.controls.remove(c)
                self.moving.pop(c, None)
                if self.hot is c:
                    self.hot = None
        for i in range(first, last):
            if i not in a.drawn:
                self.rec, self.tags_now, layer, self.layer = ([], []), ("pg", "sc"), self.layer, 0
                draw(i, i * rh)
                a.drawn[i] = self.rec
                self.rec, self.tags_now, self.layer = None, ("pg",), layer
        if self.find_withtag("cover"):
            self.tag_lower("sc", "cover")
        self.tag_raise("sc", "bg")

    def scroll(self, by, animate=True):
        if self.area and self.layer == 0:
            self.scroll_to(self.area.goal / self.s + by, animate)

    def scroll_to(self, y, animate=True):
        a = self.area
        a.goal = round(max(0, min(a.most(), y)) * self.s)
        if self.scroll_job:
            self.after_cancel(self.scroll_job)
            self.scroll_job = None

        def step():
            self.scroll_job = None
            if a is not self.area:
                return
            left = a.goal - a.off
            d = left if not animate or abs(left) < 3 else int(left * 0.38) or (1 if left > 0 else -1)
            if d:
                a.off += d
                self.move("sc", 0, -d)
                self._fill_rows()
                self._place_bar()
                self._hide_boxes()
            if a.off != a.goal:
                self.scroll_job = self.after(STEP_MS, step)
        step()

    def _hide_boxes(self):
        """Text boxes are drawn over everything, so one that's scrolled away or under a question goes."""
        a = self.area
        for w in self.find_withtag("win"):
            tags = self.gettags(w)
            show = "md" in tags or not self.question
            if show and "sc" in tags and a:
                y = self.coords(w)[1] / self.s
                show = a.top + 16 <= y <= a.bottom - 16
            self.itemconfigure(w, state="normal" if show else "hidden")

    def show_control(self, c):
        a = self.area
        if c.area and a:
            y, h = c.box[1], c.box[3]
            if y < a.goal / self.s + 4:
                self.scroll_to(y - 10)
            elif y + h > a.goal / self.s + a.bottom - a.top - 4:
                self.scroll_to(y + h - (a.bottom - a.top) + 10)

    # ---- a page ----
    def show(self, build, way=0, hot=None, off=0, size=None):
        """Draws a page. way: 1 it slides in from the right (deeper), -1 from the left (back), 0 it's the same page again:
        what you're on and how far it's scrolled stay. hot, off: where it starts otherwise."""
        keep_hot = self.hot.key if self.hot and way == 0 else hot
        keep_off = self.area.goal / self.s if self.area and way == 0 else off
        self.build = build
        if size and size != self.size:
            self.size = size
            self.g.made.clear()
            self.photos.clear()
        for j in ("slide_job", "scroll_job", "job"):
            if getattr(self, j):
                self.after_cancel(getattr(self, j))
                setattr(self, j, None)
        self.delete("all")
        self.controls, self.hot, self.area, self.moving = [], None, None, {}
        self.layer, self.question, self.help_items = 0, None, None
        self.slide = round(70 * self.s) * way
        self.create_image(0, 0, image=self.photo(self.g.background(*self.size)), anchor="nw", tags=("bg",))
        build(self)
        for f in self.winfo_children():  # a box that isn't on this page keeps no keyboard
            if self.focus_get() is f and not any(c.field and c.field.entry is f for c in self.controls):
                self.focus_set()
        if self.area:
            if keep_off:
                self.scroll_to(keep_off, False)
            self._fill_rows()
            self._covers()
        self._hide_boxes()
        self._draw_message()
        found = next((c for c in self.controls if c.key == keep_hot), None)
        if found:
            self.set_hot(found, quick=True)
        self._help()
        if way:
            self._slide_in()

    def _slide_in(self):
        start, n = self.slide, [0]

        def step():
            n[0] += 1
            x = round(start * (1 - ease(n[0] / 10))) if n[0] < 10 else 0
            self.move("pg", x - self.slide, 0)
            self.slide = x
            self.slide_job = self.after(STEP_MS, step) if n[0] < 10 else None
        self.slide_job = self.after(STEP_MS, step)

    def _slide_done(self):
        if self.slide_job:
            self.after_cancel(self.slide_job)
            self.slide_job = None
        self.move("pg", -self.slide, 0)
        self.slide = 0

    def help_bar(self, x, y, w, h, default):
        self.default_help = default
        self.pane(x, y, w, h, "quiet")
        self.help_items = (self.text(x + w / 2, y + h / 2, "", 15, INK, anchor="center"), w - 40, (x, y, w, h))

    def _help(self):
        if self.help_items:
            item, most, _ = self.help_items
            t = (self.hot.help if self.hot and self.hot.layer == 0 else "") or self.default_help
            size = self.small(t, 15, MEDIUM, most)
            t = self.cut(t, size, MEDIUM, most)
            self.itemconfigure(item, text=t, font=self.font(MEDIUM, size, t))

    # ---- short messages, where the help line is ----
    def say(self, text, kind="info"):
        if self.message and self.message[2]:
            self.after_cancel(self.message[2])
        self.message = (text, {"ok": GOOD, "warn": WARN, "err": BAD}.get(kind, SUB),
                        self.after(7500 if kind in ("err", "warn") else 4500, self._unsay))
        self._draw_message(True)

    def _unsay(self):
        self.message = None
        self.delete("msg")

    def _draw_message(self, slide=False):
        self.delete("msg")
        if not self.message:
            return
        text, colour, _ = self.message
        w = min(self.w - 56, 944)
        x, h, y = (self.w - w) / 2, 58, self.h - 20 - 58
        was, self.tags_now, sl, self.slide = self.tags_now, ("msg",), self.slide, 0
        self.pane(x, y, w, h, "sheet", 18)
        self.image(self.g.dot(11, rgb(colour)), x + 26, y + h / 2, "center")
        size, ls = self.block(text, 14.5, SEMI, w - 76, 2)
        for i, line in enumerate(ls):
            self.text(x + 48, y + h / 2 + (i - (len(ls) - 1) / 2) * 20, line, size, INK, SEMI)
        self.tags_now, self.slide = was, sl
        if slide:
            left = [round(24 * self.s)]
            self.move("msg", 0, left[0])

            def step():
                d = max(1, round(left[0] * 0.4)) if left[0] else 0
                left[0] -= d
                self.move("msg", 0, -d)
                if left[0]:
                    self.after(STEP_MS, step)
            step()

    # ---- a question on top of the page ----
    def ask(self, w, h, draw, back=None):
        """A sheet of glass over the page. draw(x, y) puts what's on it; close() takes it away. back: what Esc does."""
        self.close()
        self._slide_done()
        self.layer = 1
        self.question = back or self.close
        self.tags_now = ("md",)
        self.create_image(0, 0, image=self.photo(self.g.veil(*self.size)), anchor="nw", tags=("md", "veil"))
        x, y = (self.w - w) / 2, max(16, (self.h - h) * 0.42)
        self.pane(x, y, w, h, "sheet", 24)
        self._hide_boxes()
        self.hot = None
        draw(x, y)
        self.tags_now = ("pg",)
        first = next((c for c in self.controls if c.layer == 1 and c.field), None) or next((c for c in self.controls if c.layer == 1), None)
        if first:
            self.set_hot(first, quick=True)
            if first.field:
                first.field.entry.focus_set()
                first.field.entry.select_range(0, "end")
            else:
                self.focus_set()
        left = [round(30 * self.s)]
        moving = [i for i in self.find_withtag("md") if "veil" not in self.gettags(i)]
        for i in moving:
            self.move(i, 0, left[0])

        def step():
            d = max(1, round(left[0] * 0.4)) if left[0] else 0
            left[0] -= d
            for i in moving:
                self.move(i, 0, -d)
            if left[0] and self.layer == 1:
                self.after(STEP_MS, step)
        step()

    def close(self):
        if self.layer:
            self.delete("md")
            self.controls = [c for c in self.controls if c.layer == 0]
            self.layer, self.question, self.hot = 0, None, None
            self._hide_boxes()
            self.focus_set()
            self._help()

    # ---- what you're on ----
    def set_hot(self, c, quick=False):
        if c is self.hot:
            return
        old = self.hot
        self.hot = c
        lit = {c, c.also} if c else set()
        for o in {old, old.also if old else None} - lit - {None}:
            self._light(o, 0, quick)
        for n in lit - {None}:
            self._light(n, 3, quick)
        self._help()

    def _light(self, c, to, quick):
        if not c.frames:
            return
        c.to = to
        if quick:
            c.at = to
            self._paint(c)
        else:
            self.moving[c] = True
            if not self.job:
                self._tick()

    def _paint(self, c):
        try:
            self.itemconfigure(c.item, image=self.photo(c.frames[c.at]))
            for t in c.subs:
                self.itemconfigure(t, fill=SUB_LIT if c.at > 1 else SUB)
        except tk.TclError:
            pass

    def _tick(self):
        for c in list(self.moving):
            c.at += 1 if c.to > c.at else -1 if c.to < c.at else 0
            self._paint(c)
            if c.at == c.to:
                del self.moving[c]
        self.job = self.after(STEP_MS + 5, self._tick) if self.moving else None

    def _here(self):
        return [c for c in self.controls if c.layer == self.layer]

    def under(self, x, y):
        a = self.area
        for c in reversed(self._here()):
            cy = y
            if c.area:
                if not a.top <= y <= a.bottom:
                    continue
                cy = y - a.top + a.off / self.s
            bx, by, bw, bh = c.box
            if bx <= x <= bx + bw and by <= cy <= by + bh:
                return c
        return None

    def _motion(self, e):
        self.by_mouse = True
        c = self.under(e.x / self.s, e.y / self.s)
        self.configure(cursor="hand2" if c else "")
        typing = self.hot and self.hot.field and self.focus_get() is self.hot.field.entry
        if c or not typing:
            self.set_hot(c)

    def _down(self, e):
        x, y = e.x / self.s, e.y / self.s
        a = self.area
        self.grab = None
        if a and a.most() > 0 and self.layer == 0 and x > self.w - 22 and a.top <= y <= a.bottom:
            self.grab = True
            return self._drag(e)
        self.pressed = self.under(x, y)
        if not (self.pressed and self.pressed.field):
            self.focus_set()

    def _drag(self, e):
        if self.grab:
            a = self.area
            self.scroll_to((e.y / self.s - a.top - a.bar / 2) / max(1, a.bottom - a.top - a.bar) * a.most(), False)
        elif self.pressed and self.pressed.more.get("drag"):
            self.pressed.more["drag"](e.x / self.s)

    def _up(self, e):
        c, self.pressed = self.pressed, None
        if self.grab:
            self.grab = None
        elif c and c in self.controls and c is self.under(e.x / self.s, e.y / self.s):
            if c.more.get("drag"):
                c.more["drag"](e.x / self.s)
            else:
                self.press(c)

    def press(self, c=None):
        c = c or self.hot
        if c and c.press:
            c.press()

    # ---- the keyboard ----
    def go(self, c):
        """The keyboard is on c now."""
        if not c:
            return
        self.by_mouse = False
        self.show_control(c)
        self.set_hot(c)
        if c.field:
            c.field.entry.focus_set()
        else:
            self.focus_set()

    def _order(self):
        """Top to bottom, left to right, as you'd read the page."""
        a = self.area
        return sorted(self._here(), key=lambda c: (round((c.box[1] + (a.top - a.off / self.s if c.area else 0)) / 12), c.box[0]))

    def step(self, d):
        cs = self._order()
        if not cs:
            return
        if self.hot in cs:
            self.go(cs[(cs.index(self.hot) + d) % len(cs)])
        else:
            self.go(cs[0 if d > 0 else -1])

    def toward(self, dx, dy):
        """The nearest thing in that direction."""
        cs = self._here()
        if self.hot not in cs:
            cs = self._order()  # nothing's lit yet: the first thing on the page itself, not the way back
            return self.go(next((c for c in cs if c.area), next((c for c in cs if c.key != "back"), None)))
        a = self.area

        def box(c):
            x, y, w, h = c.box
            return x, y + (a.top - a.off / self.s if c.area else 0), w, h
        x, y, w, h = box(self.hot)
        best = None
        for c in cs:
            if c is self.hot or (dy and (c is self.hot.also or (c.also and not self.hot.also))):
                continue  # up and down go from row to row, or from one row's button to the next row's
            cx, cy, cw, ch = box(c)
            if c is self.hot.also:  # from a row's button back to the row
                far, aside = (1, 0) if dx < 0 else (None, 0)
            elif c.also is self.hot:
                far, aside = (1, 0) if dx > 0 else (None, 0)
            elif dx:
                far = (cx - x - w if dx > 0 else x - cx - cw)
                aside = max(0, cy - y - h, y - cy - ch)
                far = None if far < -4 or aside > 0 else far
            else:
                far = (cy - y - h if dy > 0 else y - cy - ch)
                aside = max(0, cx - x - w, x - cx - cw) + (abs(cx - x) * 0.05)
                far = None if far < -4 else far
            if far is not None and (best is None or far + aside * 2 < best[0]):
                best = (far + aside * 2, c)
        if best:
            self.go(best[1])

    def _keys(self, e):
        box = isinstance(self.focus_get(), tk.Entry)
        k = e.keysym
        if e.state & 0x4:  # Ctrl: the page's own keys (App binds them)
            return None
        if k == "Escape":
            if self.question:
                self.question()
            elif self.on_back:
                self.on_back()
        elif k == "Return" or k == "KP_Enter":
            if box and self.hot and self.hot.field and self.hot.field.enter:
                self.hot.field.enter()
            elif not box:
                self.press()
        elif k in ("Up", "Down"):
            self.toward(0, 1 if k == "Down" else -1)
        elif box:
            return None
        elif k in ("Left", "Right"):
            turn = self.hot and self.hot.more.get("turn")
            if turn:
                turn(1 if k == "Right" else -1)
            else:
                self.toward(1 if k == "Right" else -1, 0)
        elif k == "space":
            self.press()
        elif k == "BackSpace" and self.on_back and not self.question:
            self.on_back()
        elif self.area and k in ("Prior", "Next"):
            self.scroll((self.area.bottom - self.area.top - 60) * (1 if k == "Next" else -1))
        elif self.area and k in ("Home", "End"):
            self.scroll_to(0 if k == "Home" else self.area.most())
        elif self.hot and k in self.hot.more:
            self.hot.more[k]()
        return None

    def settle(self, seconds=2.0):
        """Waits until nothing moves (tests, pictures)."""
        import time
        end = time.time() + seconds
        while time.time() < end:
            self.update()
            if not (self.job or self.slide_job or self.scroll_job):
                break
            time.sleep(0.005)
        self.update()
