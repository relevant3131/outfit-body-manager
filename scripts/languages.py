"""The language files (languages/*.po): what's in them checked, new texts found, and how a language fits the menu.

    python scripts/languages.py check                    every file: marks, plurals, letters the lettering lacks; what's missing
    python scripts/languages.py texts <drawn> [...]      the texts of the menu and the app that languages/en.pot doesn't have. <drawn>:
                                                         what the menu's test drew (OBM_TEST_TEXTS=<drawn> tests/menu/run.sh)
    python scripts/languages.py update                   every language file in en.pot's order, new texts added empty
    python scripts/languages.py fit <menu_test> [code]   each language's texts on every page of the menu, beside the English: what's cut or
                                                         runs into something (<menu_test>: the test's program, build/menu-test/menu_test)
    python scripts/languages.py pseudo <drawn> <out>     made-up languages with every text 40 % longer, to see what won't fit: out/*.po
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "app"))
import lang  # noqa: E402

FOLDER = ROOT / "languages"
POT = FOLDER / "en.pot"
NOT_SHOWN = FOLDER / "not-shown.txt"  # texts in the code that look like the menu's and are never on screen, one JSON string a line
# What a row, a page, a message or a question is made with: whatever stands in one of these is on screen
SHOWN = {"action", "info", "link", "toggle", "list", "integer", "real", "section", "notify", "toast", "confirm", "askText", "textInput", "working", "hint", "create"}
FONTS = {"": ("FamiljenGrotesk-Medium.ttf", "FamiljenGrotesk-Bold.ttf"), "Onest": ("Onest-Medium.ttf", "Onest-Bold.ttf")}


def quote(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t") + '"'


def files():
    for p in sorted(FOLDER.glob("*.po")):
        yield p, *lang.read(p.read_text(encoding="utf-8"))


def pot():
    return lang.read(POT.read_text(encoding="utf-8"))[0] if POT.exists() else []


# ---- The texts in the code ----------------------------------------------------------------------------------------------------------
def strings(source):
    """Every text in C++ code as (line, text, what it's given to), texts side by side joined as the compiler does."""
    out, stack, last, joined, i, line = [], [], "", None, 0, 1
    word = re.compile(r"[A-Za-z_]\w*")
    while i < len(source):
        c = source[i]
        if c == "\n":
            line, i = line + 1, i + 1
        elif c in " \t\r":
            i += 1
        elif source.startswith("//", i):
            i = source.find("\n", i) if "\n" in source[i:] else len(source)
        elif source.startswith("/*", i):
            e = source.index("*/", i) + 2
            line, i = line + source.count("\n", i, e), e
        elif c == "#":
            while i < len(source):
                e = source.find("\n", i)
                e = len(source) if e < 0 else e
                more, i = source[e - 1] == "\\", e
                if not more:
                    break
                line, i = line + 1, e + 1
            joined = None
        elif c == "'":
            e = i + 1
            while source[e] != "'":
                e += 2 if source[e] == "\\" else 1
            i, joined, last = e + 1, None, ""
        elif c == '"' or source.startswith('R"', i):
            if c == "R":
                m = re.compile(r'R"([^(]*)\(').match(source, i)
                e = source.index(")" + m.group(1) + '"', i)
                t = source[m.end():e]
                line, i = line + t.count("\n"), e + len(m.group(1)) + 2
            else:
                e = i + 1
                while source[e] != '"':
                    e += 2 if source[e] == "\\" else 1
                t, i = plain(source[i + 1:e]), e + 1
            if joined is None:
                joined = len(out)
                out.append([line, t, next((x for x in reversed(stack) if x), ""), last == "L"])
            else:
                out[joined][1] += t
        else:
            joined = None
            m = word.match(source, i)
            if m:
                last, i = m.group(0), m.end()
                continue
            if c in "([{":
                stack.append(last if c == "(" else "")
            elif c in ")]}" and stack:
                stack.pop()
            last, i = "", i + 1
    return [(a, b, c) for a, b, c, wide in out if not wide]


def plain(t):
    out, i = bytearray(), 0
    while i < len(t):
        if t[i] != "\\":
            out += t[i].encode()
            i += 1
            continue
        m = re.compile(r"x([0-9A-Fa-f]{1,2})").match(t, i + 1)
        if m:
            out.append(int(m.group(1), 16))
            i = m.end()
        else:
            out += {"n": "\n", "t": "\t", "r": "\r", "0": "\0"}.get(t[i + 1], t[i + 1]).encode()
            i += 2
    return out.decode("utf-8", "replace")


def in_code():
    """The menu's texts by what they're given to: {text: "file:line"}."""
    out = {}
    for p in sorted([*ROOT.glob("menu/src/*.cpp"), *ROOT.glob("menu/src/*.inc"), *ROOT.glob("menu/engine/src/*.cpp")]):
        for line, t, call in strings(p.read_text(encoding="utf-8")):
            if call in SHOWN and re.search("[A-Za-z]{2}", t) and not re.fullmatch(r"[a-z0-9_]+", t):
                out.setdefault(t, f"{p.relative_to(ROOT)}:{line}")
    return out


def drawn(path):
    return [json.loads(l) for l in Path(path).read_text(encoding="utf-8").splitlines()]


# ---- The commands -------------------------------------------------------------------------------------------------------------------
def check():
    have = {(e, m) for _, e, m, _ in pot() if e}
    failed = 0
    for path, entries, wrong in files():
        said = list(wrong)
        if lang.head(entries, "Language").lower() != path.stem.lower():
            said.append((1, f"Language: has to be {path.stem}, as the file is called"))
        for key in ("X-Name", "Plural-Forms"):
            if not lang.head(entries, key):
                said.append((1, f"no {key} line at the top"))
        said += lang.Book().add(entries)
        font = lang.head(entries, "X-Font")
        if font not in FONTS:
            said.append((1, f"X-Font: {font}: no such lettering"))
        said += missing_letters(entries, FONTS.get(font, FONTS[""]))
        seen = {}
        for at, english, many, to in entries:
            if english in seen and english:
                said.append((at, f"the same text as on line {seen[english]}"))
            seen[english] = at
            if have and english and (english, many) not in have:
                said.append((at, "not a text of the menu or the app any more"))
        done = {(e, m) for _, e, m, to in entries if e and to and all(to)}
        for at, why in sorted(said):
            print(f"{path.relative_to(ROOT)}:{at}: {why}")
        print(f"{path.stem}: {len(done & have)} of {len(have)} texts" + ("" if said else ", nothing wrong"))
        failed += bool(said)
    if have:
        new = [(t, where) for t, where in in_code().items() if not known(t, have)]
        for t, where in new:
            print(f"{where}: not in en.pot: {quote(t)}")
        failed += bool(new)
    print("languages:", "FAILED" if failed else "ok")
    return 1 if failed else 0


def known(t, have):
    names = {x for pair in have for x in pair} | {json.loads(l) for l in NOT_SHOWN.read_text(encoding="utf-8").splitlines() if l} if NOT_SHOWN.exists() else {x for pair in have for x in pair}
    return t in names or t.replace("%", "%%") in names or re.sub(r"(?<=\w)%s", "", t) in names


def missing_letters(entries, fonts):
    from fontTools.ttLib import TTFont
    has = set.intersection(*(set(TTFont(ROOT / "menu/assets" / f).getBestCmap()) for f in fonts))
    return [(at, "the lettering has no " + " ".join(sorted(lacks))) for at, english, _, to in entries if english
            for lacks in [{c for t in to for c in t if c not in "\n\t" and ord(c) not in has}] if lacks]


def texts(paths):
    have = {(e, m) for _, e, m, _ in pot() if e}
    book = lang.Book()
    book.add([(0, "", "", ["Plural-Forms: nplurals=2; plural=(n != 1);"])] + [(0, e, m, [e, m] if m else [e]) for e, m in have])
    book.find("x")
    code = {t: w for t, w in in_code().items() if not known(t, have)}
    seen = {t for p in paths for t in drawn(p)}
    whole = [t for t in sorted(seen) if re.search("[A-Za-z]{2}", t) and t not in book.exact and not any(lang._match(s[1], 0, t, 0, []) for s in book.shapes.values())]
    for t, where in code.items():
        print(json.dumps({"code": where, "text": t}, ensure_ascii=False))
    for t in whole:
        print(json.dumps({"drawn": True, "text": t}, ensure_ascii=False))
    print(f"{len(code)} in the code and {len(whole)} drawn that en.pot doesn't have", file=sys.stderr)


def update():
    base = POT.read_text(encoding="utf-8")
    for path, entries, _ in files():
        to = {(e, m): t for _, e, m, t in entries}
        forms = (lang.plural_rule(lang.head(entries, "Plural-Forms")) or (2,))[0]
        head_text = path.read_text(encoding="utf-8")
        out = [head_text[:re.search(r'\n\n(?=(#.*\n)*msgid ")', head_text[head_text.index("msgstr"):]).start() + head_text.index("msgstr")].rstrip() + "\n"]
        for block in re.split(r"\n\n+", base)[1:]:
            got = lang.read(block)[0]
            if not got:
                out.append(block.strip() + "\n")
                continue
            _, e, m, _ = got[0]
            old = to.get((e, m), [""] * (forms if m else 1))
            lines = [l for l in block.strip().split("\n") if not l.startswith("msgstr")]
            lines += [f"msgstr[{i}] {quote(t)}" for i, t in enumerate(old)] if m else [f"msgstr {quote(old[0])}"]
            out.append("\n".join(lines) + "\n")
        path.write_text("\n".join(out), encoding="utf-8", newline="\n")
        print(path.name, "written")


def fit(program, codes):
    runs = []
    for path, _, _ in files():
        if codes and path.stem not in codes:
            continue
        root = tempfile.mkdtemp()
        (Path(root) / "mods").mkdir()
        runs.append((path.stem, subprocess.Popen([program], stdout=subprocess.PIPE, env={**os.environ, "OBM_LANG_FIT": str(path), "OBM_TEST_ROOT": root + "/"})))
    for code, run in runs:
        out = run.communicate()[0].decode("utf-8", "replace")
        print("====", code, out[out.index("== start"):] if "== start" in out else out)


def pseudo(source, out):
    """Two made-up languages: long words with accents, and long words in Russian letters."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    accents = str.maketrans("aeiouyAEIOU", "äéîöüÿÄÉÎÖÜ")
    russian = dict(zip("abcdefghijklmnopqrstuvwxyz", ["а", "б", "ц", "д", "е", "ф", "г", "х", "и", "й", "к", "л", "м", "н", "о", "п", "щ", "р", "с", "т", "у", "в", "ш", "ж", "ы", "з"]))

    def longer(w):
        n = max(1, round(len(w) * 0.4)) if len(w) > 2 else 0
        return w + ("en" * n)[:n]

    for code, name, font, turn in (("xl", "Long", "", lambda w: longer(w).translate(accents)),
                                   ("xr", "Длинный", "Onest", lambda w: "".join(russian.get(c, russian.get(c.lower(), c).upper()) for c in longer(w)))):
        lines = ['msgid ""', 'msgstr ""', f'"Language: {code}\\n"', f'"X-Name: {name}\\n"', *([f'"X-Font: {font}\\n"'] if font else []), '"Plural-Forms: nplurals=2; plural=(n != 1);\\n"', ""]
        for t in drawn(source):
            if re.search("[A-Za-z]{2}", t):
                to = re.sub(r"[A-Za-z]+", lambda m: turn(m.group(0)), t)
                lines += [f"msgid {quote(t.replace('%', '%%'))}", f"msgstr {quote(to.replace('%', '%%'))}", ""]
        (out / f"{code}.po").write_text("\n".join(lines), encoding="utf-8")
        print(out / f"{code}.po")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["check"]:
        sys.exit(check())
    elif a[:1] == ["texts"] and a[1:]:
        texts(a[1:])
    elif a == ["update"]:
        update()
    elif a[:1] == ["fit"] and a[1:]:
        fit(a[1], a[2:])
    elif a[:1] == ["pseudo"] and len(a) == 3:
        pseudo(a[1], a[2])
    else:
        sys.exit(__doc__)
