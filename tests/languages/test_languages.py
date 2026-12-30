"""The language files' reader in the app (app/lang.py) against tests/languages/cases.json, and the choice it shares with the menu."""
import json
import os
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "app"))
import lang  # noqa: E402

cases = json.loads((ROOT / "tests/languages/cases.json").read_text(encoding="utf-8"))
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    if not ok:
        print("  FAIL ", what)


text = "\n".join(cases["file"])
entries, wrong = lang.read(text)
book = lang.Book(lambda s: s in cases["own"])
bad = book.add(entries)
check(not wrong, wrong)
check(len(bad) == cases["bad"], bad)
for english, want in cases["shown"]:
    check(book.find(english) == want, f"{english!r}: {book.find(english)!r}, not {want!r}")
check(lang.plural_rule("nplurals=2; plural=(n%0);") is None and lang.plural_rule("nplurals=2; plural=__import__;") is None and lang.plural_rule("nplurals=1; plural=n;") is None, "a plural line that can't be used is refused")

with tempfile.TemporaryDirectory() as d:
    mods = Path(d) / "menu"
    lang.system_language = lambda: "ru_RU"
    (mods / "languages").mkdir(parents=True)
    (mods / "languages" / "my.po").write_text(text, encoding="utf-8")
    l = lang.Languages(mods)
    check(l.now == "ru" and l.names["ru"] == "Русский" and l.tr("Hair") == "Волосы", "nothing picked: Windows' own language")
    check(not (mods / lang.CHOICE).exists(), "and nothing is written for it")
    l.choose("en")
    check(l.tr("Hair") == "Hair" and lang.Languages(mods).now == "en", "a language picked stays")
    (mods / lang.CHOICE).write_text("ru\n", encoding="utf-8")  # as the menu writes it
    check(l.refresh() and l.tr("Hair") == "Волосы" and not l.refresh(), "one picked in the menu is taken over")
    (mods / lang.CHOICE).write_text("xx\n", encoding="utf-8")
    lang.system_language = lambda: "ja_JP"
    l.refresh()
    check(l.now == "en", "a language that isn't there: English")
print("languages: the app's reader", "FAILED" if failed else "ok")
sys.exit(1 if failed else 0)
