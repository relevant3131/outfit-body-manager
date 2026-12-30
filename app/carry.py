"""
carry.py - SolaceVI was called something else before 2.0.0, and so were its files. This brings over what the old folders hold (saves,
settings) and sets an old in-game menu aside.

The old folders are only read: they stay as they are, as a backup. The in-game menu (menu/src/carry.cpp, which says why each step is
as it is) and the installer (installer/carry_over.ps1) do the same in the same way, so whichever runs first does it, and it can be stopped
or run again.
"""
import filecmp
import os
import shutil
import time
from pathlib import Path

OLD = "OutfitBodyManager"
NEW = "SolaceVI"
LIST = "carried_over.txt"
PART = ".carry.tmp"
HEAD = ("# SolaceVI: what was brought over from the folder the mod had under its old name. That folder is your backup.\n"
        "# Leave this file here: without it, saves you deleted since would come back.\n")


def _files(root):
    out = []
    for d, _dirs, names in os.walk(root):
        for n in names:
            if not n.endswith(".tmp") and n not in ("snow_feet.starting", LIST):
                out.append(Path(d, n).relative_to(root).as_posix())
    return sorted(out)


def _copy(src, dest):
    part = dest.with_name(dest.name + PART)
    try:
        shutil.copyfile(src, part)
        shutil.copystat(src, part)
        if not dest.exists():
            os.rename(part, dest)
            return True
    except OSError:
        pass
    try:
        part.unlink()
    except OSError:
        pass
    try:
        return dest.is_file() and filecmp.cmp(src, dest, shallow=False)  # the game was quicker
    except OSError:
        return False


def folder(old, new):
    """What's in `old` and not brought over yet, copied into `new`. -> (how many files were copied, how many couldn't be)."""
    old, new = Path(old), Path(new)
    if not old.is_dir():
        return 0, 0
    try:
        lines = (new / LIST).read_text("utf-8-sig", errors="replace").splitlines()
    except OSError:
        lines = []
    done = "# done" in lines
    had = {ln.replace("\\", "/") for ln in lines if ln and not ln.startswith("#")}
    before, copied, failed = len(had), 0, 0
    for rel in _files(old):
        save = rel.startswith("library/")
        if rel in had or (done and not save):
            continue
        src, dest, n = old / rel, new / rel, 2
        try:
            dest.parent.mkdir(parents=True, exist_ok=True)
            while save and dest.is_file() and not filecmp.cmp(src, dest, shallow=False):
                dest = (new / rel).with_name(f"{Path(rel).stem}-{n}{Path(rel).suffix}")
                n += 1
        except OSError:
            failed += 1
            continue
        if not dest.is_file():
            if not _copy(src, dest):
                failed += 1
                continue
            copied += 1
        had.add(rel)
    if done and len(had) == before:
        return 0, failed
    text = HEAD + ("# done\n" if done or not failed else "") + "".join(h.replace("/", "\\") + "\n" for h in sorted(had))
    try:
        new.mkdir(parents=True, exist_ok=True)
        tmp = new / (LIST + ".tmp")
        tmp.write_text(text, encoding="utf-8", newline="\n")
        os.replace(tmp, new / LIST)
    except OSError:
        failed += 1
    return copied, failed


def own_folders():
    """This PC's two of ours outside the game: the app's settings and what the installer wrote down."""
    for name in ("APPDATA", "LOCALAPPDATA"):
        if os.environ.get(name):
            folder(Path(os.environ[name]) / OLD, Path(os.environ[name]) / NEW)


def old_menu(mods):
    """The in-game menu under its old file name in this mods folder, or None."""
    p = Path(mods) / (OLD + ".asi")
    return p if p.is_file() else None


def set_old_menu_aside(mods):
    """Two menus at once would both take every press, so the old one is renamed to something no game loads (also while a running
    game has it open). The next install clears it away. -> False when it's still there."""
    p = old_menu(mods)
    if not p:
        return True
    try:
        p.rename(p.with_name(f"{NEW}-old-{time.time_ns()}.bak"))
    except OSError:
        return False
    return True
