"""Saves and settings from under the mod's old name (carry.py), the same cases as the in-game menu's tests/menu/carry_tests.inc, and the
app and the menu taking turns. Run: python app/test_carry.py"""
import os
import shutil
import tempfile
from pathlib import Path

import carry

fails = 0


def check(what, ok):
    global fails
    print(("  ok    " if ok else "  FAIL  ") + what)
    fails += not ok


def put(p, s):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(s, "utf-8")


def everything(d):
    return {p.relative_to(d).as_posix(): p.read_text("utf-8") for p in sorted(d.rglob("*")) if p.is_file()}


def main():
    root = Path(tempfile.mkdtemp())
    old, new = root / carry.OLD, root / carry.NEW
    check("no old folder: nothing is made", carry.folder(old, new) == (0, 0) and not new.exists())
    put(old / "outfits.ini", "lucia_1=12510F45\n")
    put(old / "settings.ini", "menu_side=1\n")
    put(old / "zexm/state.ini", "x\n")
    put(old / "library/outfits/beach \u2600.json", "beach")
    put(old / "library/both/lucia-1.json", "L1")
    put(old / "library/bodies/tall.json", "tall")
    put(old / "library/outfits/half.json.tmp", "ha")
    put(old / "snow_feet.starting", "")
    was = everything(old)
    # the installer made the empty folders, and a run stopped halfway brought one file and half of another
    put(new / "outfits.ini", "lucia_1=12510F45\n")
    put(new / "library/outfits/beach \u2600.json.carry.tmp", "be")
    check("the rest comes over after a run that was stopped halfway", carry.folder(old, new) == (5, 0))
    got = everything(new)
    check("every save and setting, whole, and no leftovers", {k: v for k, v in got.items() if k != carry.LIST} == {k: v for k, v in was.items() if not k.endswith((".tmp", ".starting"))})
    check("the old folder is as it was: the backup", everything(old) == was)
    check("again: nothing twice", carry.folder(old, new) == (0, 0) and everything(new) == got)
    put(new / "settings.ini", "menu_side=0\n")
    (new / "library/bodies/tall.json").unlink()
    check("what was changed or deleted since stays that way", carry.folder(old, new) == (0, 0) and (new / "settings.ini").read_text() == "menu_side=0\n" and not (new / "library/bodies/tall.json").exists())
    put(old / "library/outfits/night.json", "night")
    put(old / "library/both/lucia-2.json", "from the old one")
    put(new / "library/both/lucia-2.json", "from the new one")
    put(old / "faces.ini", "later\n")
    check("saves made with the older version since come over, and none is written over", carry.folder(old, new) == (2, 0) and (new / "library/both/lucia-2.json").read_text() == "from the new one"
          and (new / "library/both/lucia-2-2.json").read_text() == "from the old one" and (new / "library/outfits/night.json").is_file() and not (new / "faces.ini").exists())
    shutil.rmtree(new)
    (new / "settings.ini.carry.tmp").mkdir(parents=True)  # nothing can be written there
    check("one that can't be copied: the others come over", carry.folder(old, new)[1] == 1 and (new / "library/outfits/night.json").is_file() and not (new / "settings.ini").exists())
    (new / "library/outfits/night.json").unlink()
    (new / "settings.ini.carry.tmp").rmdir()
    check("it comes over the next time, and a save deleted meanwhile stays deleted", carry.folder(old, new) == (1, 0) and not (new / "library/outfits/night.json").exists())
    # the menu's own list (it writes backslashes): the app takes it as it is, and the other way round it writes the same
    text = (new / carry.LIST).read_text("utf-8")
    check("one list for the menu, the app and the installer", "library\\both\\lucia-1.json" in text and "/" not in text.split("# done\n")[1])
    os.environ["APPDATA"], os.environ["LOCALAPPDATA"] = str(root / "r"), str(root / "l")
    put(root / "r" / carry.OLD / "config.json", '{"tutorial_seen": true}')
    put(root / "l" / carry.OLD / "installs.txt", "C:\\mods\n")
    carry.own_folders()
    check("the app's settings and the installer's notes", (root / "r" / carry.NEW / "config.json").is_file() and (root / "l" / carry.NEW / "installs.txt").is_file())
    mods = root / "mods"
    put(mods / (carry.OLD + ".asi"), "old")
    check("the old menu is set aside", carry.set_old_menu_aside(mods) and not carry.old_menu(mods) and len(list(mods.glob("SolaceVI-old-*.bak"))) == 1 and carry.set_old_menu_aside(mods))
    shutil.rmtree(root)
    print(f"{fails} check(s) failed" if fails else "all carry checks passed")
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())
