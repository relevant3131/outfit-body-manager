"""The app's languages: the same files as the in-game menu's (languages/*.po), read and looked up the same way.

menu/src/lang_text.h is the menu's side of this; tests/languages/cases.json holds both to the same answers. The app is written in
English and stays so on the inside: tr() is only for what's shown.
"""
import locale
import re
import sys
from pathlib import Path

CHOICE = "language.txt"  # in the menu's folder in mods: the language picked, in the menu or here
_MARK = re.compile(r"%(?:(?P<which>\d+)\$)?[-+ #0]*[\d.]*[lzh]*(?P<kind>[scdiufgxX])|%%|%")


class Bad(ValueError):
    pass


def cut(s):
    """"%d of %s" -> its pieces: words, or (kind, which)."""
    out, words, at, n = [], "", 0, 0
    for m in _MARK.finditer(s):
        words += s[at:m.start()]
        at = m.end()
        if m.group(0) == "%%":
            words += "%"
            continue
        if not m.group("kind"):
            raise Bad("a % that is no mark (a plain one is written %%)")
        if words:
            out.append(words)
        kind = {"c": "s", "i": "d", "u": "d", "g": "f", "X": "x"}.get(m.group("kind"), m.group("kind"))
        out.append((kind, int(m.group("which")) - 1 if m.group("which") else n))
        words, n = "", n + 1
    words += s[at:]
    if words:
        out.append(words)
    return out


def fits(english, other):
    """"" when the translation's marks can be filled from the English one's, else what's wrong."""
    try:
        a = cut(english)
    except Bad:
        return "the English has a mark that can't be used"
    try:
        b = cut(other)
    except Bad as e:
        return str(e)
    kinds, glued = [], []
    for i, p in enumerate(a):
        if isinstance(p, tuple):
            kinds.append(p[0])  # a %s stuck to a word is the English plural's s: it may be left out
            glued.append(p[0] == "s" and i > 0 and isinstance(a[i - 1], str) and a[i - 1][-1].isascii() and a[i - 1][-1].isalpha())
    used = set()
    for p in b:
        if isinstance(p, str):
            continue
        if not 0 <= p[1] < len(kinds):
            return "a mark too many"
        if p[0] != kinds[p[1]]:
            return "the marks aren't the English one's, in its order (use %1$s, %2$s for another order)"
        if p[1] in used:
            return "the same mark twice"
        used.add(p[1])
    return "" if all(i in used or glued[i] for i in range(len(kinds))) else "a mark is missing"


def plural_rule(line):
    """"nplurals=3; plural=(n%10==1 ? 0 : 1);" -> (3, function), or None when it can't be read."""
    m = re.search(r"nplurals=(\d+);\s*plural=([^;\n]+)", line)
    if not m or not re.fullmatch(r"[n0-9 ()?:!=<>&|%]+", m.group(2)):
        return None
    words = re.findall(r"\d+|n|&&|\|\||[=!<>]=|[?:()<>%!]", m.group(2)) + [""]
    at = [0]

    def take(*ops):
        if words[at[0]] in ops:
            at[0] += 1
            return words[at[0] - 1]
        return ""

    def one():
        if take("("):
            v = choice()
            if not take(")"):
                raise Bad
            return v
        if take("!"):
            v = one()
            return lambda n: int(not v(n))
        w = words[at[0]]
        at[0] += 1
        if w == "n":
            return lambda n: n
        if not w.isdigit():
            raise Bad
        return lambda n: int(w)

    def chain(under, ops, once=False):
        v = under()
        while True:
            op = take(*ops)
            if not op:
                return v
            v = {"%": lambda a, b: lambda n: a(n) % b(n), "==": lambda a, b: lambda n: int(a(n) == b(n)), "!=": lambda a, b: lambda n: int(a(n) != b(n)),
                 "<": lambda a, b: lambda n: int(a(n) < b(n)), ">": lambda a, b: lambda n: int(a(n) > b(n)), "<=": lambda a, b: lambda n: int(a(n) <= b(n)),
                 ">=": lambda a, b: lambda n: int(a(n) >= b(n)), "&&": lambda a, b: lambda n: int(bool(a(n)) and bool(b(n))),
                 "||": lambda a, b: lambda n: int(bool(a(n)) or bool(b(n)))}[op](v, under())
            if once:
                return v

    def choice():
        v = chain(lambda: chain(lambda: chain(lambda: chain(one, ("%",)), ("==", "!=", "<=", ">=", "<", ">"), True), ("&&",)), ("||",))
        if not take("?"):
            return v
        x = choice()
        if not take(":"):
            raise Bad
        y = choice()
        return lambda n: x(n) if v(n) else y(n)

    forms = int(m.group(1))
    try:
        rule = choice()
        if words[at[0]] or not 0 < forms <= 6 or not all(0 <= rule(n) < forms for n in range(200)):
            return None
    except (Bad, IndexError, ZeroDivisionError):
        return None
    return forms, rule


def read(text):
    """A .po file: its entries as (line number, English, English for more than one, [translations]), and what can't be read."""
    entries, wrong, cur, into = [], [], None, None
    for no, l in enumerate(text.lstrip("\ufeff").split("\n"), 1):
        l = l.strip(" \t\r")
        if not l or l[0] == "#":
            continue
        q = l.find('"')
        word = l if q < 0 else l[:q]
        if word.startswith("msgid_plural") and cur:
            into = (cur, "many")
        elif word.startswith("msgid") and not word.startswith("msgid_plural"):
            cur = {"at": no, "english": "", "many": "", "to": []}
            entries.append(cur)
            into = (cur, "english")
        elif word.startswith("msgstr") and cur:
            m = re.match(r"msgstr\[(\d+)", word)
            k = min(5, int(m.group(1))) if m else 0
            cur["to"] += [""] * (k + 1 - len(cur["to"]))
            into = (cur["to"], k)
        elif word or not into:
            wrong.append((no, "not a line of a language file"))
            continue
        if q < 0 or len(l) < q + 2 or l[-1] != '"':
            wrong.append((no, 'the text has to stand between two "'))
            continue
        body = l[q + 1:-1]
        if re.search(r'(?<!\\)(?:\\\\)*"', body):
            wrong.append((no, 'a " inside the text is written \\"'))
        into[0][into[1]] += re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), body)
    return [(e["at"], e["english"], e["many"], e["to"]) for e in entries], wrong


def head(entries, key):
    for _, english, _, to in entries:
        if not english and to:
            m = re.search(rf"^{re.escape(key)}:[ ]*(.*?)[ \r]*$", to[0], re.M)
            return m.group(1) if m else ""
    return ""


_NUMBER = {"d": re.compile(r" {0,4}[-+]?\d+"), "f": re.compile(r" {0,4}[-+]?[\d.]+"), "x": re.compile(r" {0,4}[0-9A-Fa-f]+")}


def _match(p, k, s, at, got):
    if k == len(p):
        return at == len(s)
    x = p[k]
    if isinstance(x, str):
        return s.startswith(x, at) and _match(p, k + 1, s, at + len(x), got)
    slot = len(got)
    if x[0] != "s":
        m = _NUMBER[x[0]].match(s, at)
        if not m:
            return False
        got.append(m.group(0))
        if _match(p, k + 1, s, m.end(), got):
            return True
        del got[slot:]
        return False
    e = at
    while e <= len(s):  # as short as it goes
        if k + 1 < len(p) and isinstance(p[k + 1], str):
            e = s.find(p[k + 1], e)
            if e < 0:
                return False
        elif k + 1 == len(p):
            e = len(s)
        if ". " in s[at:e]:
            return False  # that's another sentence, to be looked up by itself
        got.append(s[at:e])
        if _match(p, k + 1, s, e, got):
            return True
        del got[slot:]
        e += 1
    return False


class Book:
    """The texts of one language, and a text looked up in them."""

    def __init__(self, own=None):
        self.own = own or (lambda s: False)  # a name the player gave: never translated inside a sentence
        self.exact, self.shapes, self.plural = {}, {}, (2, lambda n: int(n != 1))

    def add(self, entries):
        """Later files win over earlier ones, line by line. Returns the lines that don't fit the English (they stay English)."""
        bad = []
        rule = head(entries, "Plural-Forms")
        if rule:
            got = plural_rule(rule)
            if got:
                self.plural = got
            else:
                bad.append((0, "the Plural-Forms line can't be read"))
        for at, english, many, to in entries:
            if not english or not to or not all(to):
                continue
            why = "" if len(to) == (self.plural[0] if many else 1) else "not as many forms as the language has"
            for t in to:
                why = why or fits(many or english, t)
            if why:
                bad.append((at, why))
                continue
            for e in (english, many):
                if e:
                    self._put(e, to)
        return bad

    def _put(self, english, to):
        p = cut(english)
        if not any(isinstance(x, tuple) for x in p):
            self.exact["".join(p)] = "".join(cut(to[0]))
            return
        weight = sum(len(x.encode()) for x in p if isinstance(x, str))
        if weight:
            self.shapes[english] = (weight, p, [cut(t) for t in to])

    def find(self, s):
        if not (self.exact or self.shapes) or not re.search("[A-Za-z]", s):
            return s
        if s in self.exact:
            return self.exact[s]
        best, args = None, None
        for sh in self.shapes.values():
            if best and sh[0] <= best[0] or isinstance(sh[1][0], str) and not s.startswith(sh[1][0]):
                continue
            got = []
            if _match(sh[1], 0, s, 0, got):
                best, args = sh, got
        if best:
            form = 0
            if len(best[2]) > 1:
                kinds = [p[0] for p in best[1] if isinstance(p, tuple)]
                if "d" in kinds:
                    form = min(len(best[2]) - 1, self.plural[1](abs(int(args[kinds.index("d")]))))
            return "".join(p if isinstance(p, str) else self._inside(args[p[1]]) if p[0] == "s" else args[p[1]] for p in best[2][form])
        # not there as a whole: as many of its first sentences as are there together, then line by line, sentence by sentence, then what
        # stands before and after a colon, then a list, then without the mark at its end
        marked = len(s) > 1 and s[-1] in ".!?:"
        if marked and s[:-1] in self.exact:
            return self.exact[s[:-1]] + s[-1]
        at = s.rfind(" ")
        while at > 1:
            if s[at - 1] in ".!?" and s[:at] in self.exact:
                return self.exact[s[:at]] + " " + self._inside(s[at + 1:])
            at = s.rfind(" ", 0, at)
        at = s.rfind(" (")
        if at > 0 and s[-1] == ")" and "a" <= s[at + 2] <= "z":
            aside = s[at + 2:-1]  # a reason after a name; "(Black)" is the name's own
            said = self._inside(aside)
            if said != aside:
                return self._inside(s[:at]) + " (" + said + ")"
        for sep in ("\n", ". ", "! ", "? ", ": ", ", "):
            at = s.find(sep)
            if at < 0 or at + len(sep) >= len(s):
                continue
            ends = sep[0] in ".!?"
            return self._inside(s[:at + ends]) + (" " if ends else sep) + self._inside(s[at + len(sep):])
        return self._inside(s[:-1]) + s[-1] if marked else s

    def _inside(self, s):
        return s if self.own(s) else self.find(s)


# ---- The app's own: which languages there are, the one picked -----------------------------------------------------------------------
def _files(mods_folder):
    """The language files: the ones that come with the app, then the player's own in the menu's folder (their lines win)."""
    here = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent.parent)) / "languages"
    for d in (here, mods_folder / "languages" if mods_folder else None):
        for p in sorted(d.glob("*.po")) if d else []:
            try:
                entries, _ = read(p.read_text(encoding="utf-8"))
            except (OSError, UnicodeDecodeError):
                continue
            code = head(entries, "Language").lower()
            if code and code != "en":
                yield code, entries


class Languages:
    def __init__(self, mods_folder=None, own=None):
        self.folder, self.names, self.unchecked = mods_folder, {"en": "English"}, set()
        self._entries = {}
        for code, entries in _files(mods_folder):
            if code not in self.names:
                self.names[code] = head(entries, "X-Name") or code
                if head(entries, "X-Checked") != "yes":
                    self.unchecked.add(code)
            self._entries.setdefault(code, []).append(entries)
        self._own = own
        self.now = ""
        self.refresh()

    def refresh(self):
        """The one picked, here or in the menu; until then Windows' own. True when it's another one than before."""
        code = ""
        try:
            code = (self.folder / CHOICE).read_text(encoding="utf-8").strip().lower() if self.folder else ""
        except (OSError, UnicodeDecodeError):
            pass
        if code not in self.names:
            code = system_language().lower().replace("_", "-")
            code = code if code in self.names else code.split("-")[0]
        return self._use(code if code in self.names else "en")

    def _use(self, code):
        if code == self.now:
            return False
        self.now, self._seen, self._book = code, {}, Book(self._own)
        for entries in self._entries.get(code, []):
            self._book.add(entries)
        return True

    def choose(self, code):
        if self.folder and code in self.names:
            self.folder.mkdir(parents=True, exist_ok=True)
            (self.folder / CHOICE).write_text(code + "\n", encoding="utf-8")
        self._use(code)

    def other_letters(self):
        """Does the language picked have its own lettering (X-Font)? Russian does."""
        return any(head(e, "X-Font") for e in self._entries.get(self.now, []))

    def tr(self, english):
        if english not in self._seen:
            self._seen[english] = self._book.find(english)
        return self._seen[english]


def system_language():
    if sys.platform == "win32":
        import ctypes
        return locale.windows_locale.get(ctypes.windll.kernel32.GetUserDefaultUILanguage(), "en")
    return locale.getlocale()[0] or "en"
