"""
SolaceVI - where the runners load mods from (1.3.5).

Reads installer/runners.json, the one list that install.bat (choose_mods.ps1 reads the same file), update.bat, the app
and the Linux installer share, and finds the mods folders on this computer: the runners' own folders under
%LOCALAPPDATA% (on Linux, under each Wine or Proton prefix's AppData/Local), the folders their environment variables
and launcher settings name, and the mods folder beside each runner program it finds.

Only folders that exist are offered. A runner's own folder picked by hand (the one with its program in it, or in its
bin folder) means its mods folder: mods_for_runner_folder() says which, made if it isn't there yet.

Standard library only: the Linux installer runs it with the system's python3 (python3 runners.py --help).
"""
import fnmatch
import json
import os
import re
import shutil
import string
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent


def spec_path():
    """runners.json: beside this file (the package), else the repo's installer folder."""
    for p in (HERE / "runners.json", HERE.parent / "installer" / "runners.json"):
        if p.is_file():
            return p
    return HERE / "runners.json"


def load(path=None):
    try:
        return json.loads(Path(path or spec_path()).read_text("utf-8"))
    except (OSError, ValueError):
        return {"runners": [], "find_in": [], "skip": [], "most_folders": 0}


def expand(template, env):
    """%NAME% replaced from env; None when one isn't set. Backslashes become this system's separator."""
    missing = []

    def rep(m):
        v = env.get(m.group(1))
        if not v:
            missing.append(m.group(1))
            return ""
        return v

    out = re.sub(r"%([A-Za-z0-9_()]+)%", rep, template)
    if missing or not out:
        return None
    return Path(out.replace("\\", os.sep)) if os.sep != "\\" else Path(out)


def _sub(base, rel):
    return Path(base, *[p for p in re.split(r"[\\/]", rel) if p]) if rel else Path(base)


def _is_dir(p):
    try:
        return p.is_dir()
    except OSError:
        return False


def _matches(name, patterns):
    n = name.lower()
    return any(fnmatch.fnmatchcase(n, pat.lower()) for pat in patterns)


def runner_of_exe(spec, name):
    """The first runner whose program this file name is, or None."""
    for r in spec.get("runners", []):
        if _matches(name, r.get("exes", [])):
            return r
    return None


def beside(exe_dir):
    """The mods folders a runner program in exe_dir loads, in its order: beside its bin folder first, then its own."""
    d = Path(exe_dir)
    out = []
    if d.name.lower() == "bin":
        out.append(d.parent / "mods")
    out.append(d / "mods")
    return out


def _label(spec, runner, exe_dir):
    """A runner's name, or a more exact one when its folder carries another runner's mark (lmb.toml)."""
    root = Path(exe_dir).parent if Path(exe_dir).name.lower() == "bin" else Path(exe_dir)
    for r in spec.get("runners", []):
        for m in r.get("marks", []):
            if (root / m).exists():
                return r["name"]
    return runner["name"]


def walk_for_exes(spec, roots, most=None):
    """Breadth-first under each (root, depth), skipping spec's skip names and links. -> [(exe Path, runner)]."""
    skip = {s.lower() for s in spec.get("skip", [])}
    most = most or spec.get("most_folders") or 40000
    seen, found, count = set(), [], 0
    queue = [(Path(r), 0, d) for r, d in roots if r is not None and _is_dir(Path(r))]
    while queue and count < most:
        d, depth, limit = queue.pop(0)
        key = str(d).lower()
        if key in seen:
            continue
        seen.add(key)
        count += 1
        try:
            entries = list(os.scandir(d))
        except OSError:
            continue
        for e in entries:
            try:
                if e.is_file():
                    r = runner_of_exe(spec, e.name)
                    if r:
                        found.append((Path(e.path), r))
                elif (e.is_dir(follow_symlinks=False) and depth < limit and e.name.lower() not in skip
                      and not e.name.startswith(".")):
                    queue.append((Path(e.path), depth + 1, limit))
            except OSError:
                continue
    return found


def _drives():
    if os.name != "nt":
        return []
    out = []
    for letter in string.ascii_uppercase:
        root = f"{letter}:\\"
        try:
            import ctypes  # GetDriveTypeW: 3 is a fixed drive
            if ctypes.windll.kernel32.GetDriveTypeW(root) == 3:
                out.append(Path(root))
        except (OSError, AttributeError):
            if os.path.isdir(root):
                out.append(Path(root))
    return out


def _json_key(path, dotted):
    try:
        v = json.loads(Path(path).read_text("utf-8-sig"))
        for k in dotted.split("."):
            v = v[k]
        return v if isinstance(v, str) and v else None
    except (OSError, ValueError, KeyError, TypeError):
        return None


def candidates(spec=None, env=None, search=True, drives=None, local=None):
    """The mods folders on this computer: [(Path, runner name)], existing folders only, no repeats, in the list's order
    (the runners' fixed folders first, then what the search found). local: the AppData/Local folder to use in place of
    %LOCALAPPDATA% (a Wine prefix's)."""
    spec = spec or load()
    env = dict(os.environ if env is None else env)
    if local is not None:
        env["LOCALAPPDATA"] = str(local)
    out, seen = [], set()

    def add(p, name):
        if p is None:
            return
        p = Path(p)
        k = os.path.normcase(os.path.abspath(str(p)))
        if k in seen or not _is_dir(p):
            return
        seen.add(k)
        out.append((p, name))

    la = env.get("LOCALAPPDATA")
    for r in spec.get("runners", []):
        for rel in r.get("appdata", []):
            if la:
                add(_sub(la, rel), r["name"])
        for var, rel in r.get("env", []):
            if env.get(var):
                add(_sub(env[var], rel), r["name"])
        for cfg, key in r.get("config", []):
            f = expand(cfg, env)
            v = _json_key(f, key) if f else None
            if v:
                add(Path(v), r["name"])
    if search:
        roots = []
        for f in spec.get("find_in", []):
            if f.get("dir") == "drives":
                for d in (_drives() if drives is None else drives):
                    roots.append((d, f.get("depth", 3)))
            else:
                p = expand(f.get("dir", ""), env)
                if p is not None:
                    roots.append((p, f.get("depth", 3)))
        for exe, r in walk_for_exes(spec, roots):
            for m in beside(exe.parent):
                add(m, _label(spec, r, exe.parent))
    return out


def mods_for_runner_folder(folder, spec=None):
    """A runner's own folder picked by hand (its program in it, or in its bin folder): (the mods folder it loads first,
    runner name), or None. The folder may not exist yet: the runner loads it once it's made."""
    spec = spec or load()
    f = Path(folder)
    for d in (f, f / "bin", f / "target" / "release"):
        try:
            names = [e.name for e in os.scandir(d) if e.is_file()]
        except OSError:
            continue
        for n in names:
            r = runner_of_exe(spec, n)
            if r:
                return beside(d)[0], _label(spec, r, d)
    return None


# ---- Linux: Wine and Proton prefixes ------------------------------------------------------------------------------

def prefixes(home=None, env=None):
    """Wine and Proton prefixes (folders with drive_c) a runner may run in."""
    env = os.environ if env is None else env
    home = Path(home or env.get("HOME") or Path.home())
    cands = []
    if env.get("WINEPREFIX"):
        cands.append(Path(env["WINEPREFIX"]))
    cands.append(home / ".wine")
    for steam in (home / ".steam/steam", home / ".local/share/Steam", home / ".var/app/com.valvesoftware.Steam/data/Steam"):
        cd = steam / "steamapps/compatdata"
        if _is_dir(cd):
            cands += [p / "pfx" for p in sorted(cd.iterdir())]
    for parent in (home / "Games", home / "Games/Heroic/Prefixes", home / ".local/share/bottles/bottles", home / ".local/share/lutris/prefixes"):
        if _is_dir(parent):
            for p in sorted(parent.iterdir()):
                cands += [p, p / "prefix", p / "pfx"]
    out, seen = [], set()
    for p in cands:
        if _is_dir(p / "drive_c") and str(p.resolve()) not in seen:
            seen.add(str(p.resolve()))
            out.append(p)
    return out


def linux_candidates(spec=None, home=None, env=None):
    """[(mods folder, where)] on Linux: each prefix's runner folders, then runner programs under the home folder, then
    VISE's plugins folders (beside vise_core.dll). Also [(program, why)] for runners that can't load it."""
    spec = spec or load()
    env = dict(os.environ if env is None else env)
    home = Path(home or env.get("HOME") or Path.home())
    out, seen, cant = [], set(), []

    def add(p, what):
        k = str(Path(p).resolve())
        if k not in seen and _is_dir(Path(p)):
            seen.add(k)
            out.append((Path(p), what))

    for pfx in prefixes(home, env):
        users = pfx / "drive_c/users"
        try:
            names = sorted(u.name for u in users.iterdir())
        except OSError:
            continue
        for u in names:
            local = users / u / "AppData/Local"
            if _is_dir(local):
                for m, name in candidates(spec, env={}, search=False, local=local):
                    add(m, f"{name} (Wine prefix {pfx})")
    roots = [(home, 6)]  # ~/Games/PengVIn/target/x86_64-pc-windows-msvc/release/victory.exe is 5 deep
    for exe, r in walk_for_exes(spec, roots):
        for m in beside(exe.parent):
            add(m, _label(spec, r, exe.parent))
    native = [n for r in spec.get("runners", []) for n in r.get("native_linux", [])]
    for dirpath, dirs, files in _walk_limited(home, 6, spec):
        if "vise_core.dll" in files:
            add(Path(dirpath) / "plugins", "VISE's plugins folder")
        for n in files:
            if n in native:
                cant.append((Path(dirpath) / n, "a Linux program: it can only load Linux plugins, not this Windows menu"))
    return out, cant


def _walk_limited(root, depth, spec):
    skip = {s.lower() for s in spec.get("skip", [])}
    root = Path(root)
    base = len(root.parts)
    for dirpath, dirs, files in os.walk(root):
        if len(Path(dirpath).parts) - base >= depth:
            dirs[:] = []
        dirs[:] = [d for d in dirs if d.lower() not in skip and not d.startswith(".") and not os.path.islink(os.path.join(dirpath, d))]
        yield dirpath, dirs, files


def install_into(mods, package, with_vicehook=False):
    """SolaceVI.asi (and the menu's folders) into mods; ViceHook.dll too when asked and there's none.
    -> [what was done]."""
    mods, package = Path(mods), Path(package)
    mods.mkdir(parents=True, exist_ok=True)
    done = []
    shutil.copyfile(package / "SolaceVI.asi", mods / "SolaceVI.asi")
    done.append(f"SolaceVI.asi -> {mods}")
    # 2.0.0: the menu under its old file name would run beside it. Its saves come over by themselves when the game first loads the new one.
    old = mods / "OutfitBodyManager.asi"
    if old.is_file():
        old.rename(mods / f"SolaceVI-old-{time.time_ns()}.bak")
        done.append("your old menu file was set aside (your saves come over when you start the game)")
    for d in ("outfits", "bodies", "both", "poses", "scenes", "themes"):
        (mods / "SolaceVI" / "library" / d).mkdir(parents=True, exist_ok=True)
    vh = package / "vicehook" / "ViceHook.dll"
    if with_vicehook and vh.is_file() and not (mods / "ViceHook.dll").exists():
        shutil.copyfile(vh, mods / "ViceHook.dll")
        done.append(f"ViceHook.dll -> {mods}")
    return done


def vise_beside(mods):
    """1.4.4: VISE's folder when VISE, with its own ViceHook.dll, is beside this mods (or plugins) folder, or None."""
    up = Path(mods).parent
    for d in (up, up / "bin"):
        if (d / "vise_core.dll").exists() and ((d / "ViceHook.dll").exists() or (d / "plugins" / "ViceHook.dll").exists()):
            return d
    return None


def _ask(q):
    try:
        return input(q)
    except EOFError:
        return ""


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog="install.sh", description="SolaceVI for runners on Linux (Wine or "
                                 "Proton). Finds the mods folders and puts the in-game menu in the one you pick.")
    ap.add_argument("--mods-folder", help="put it in this folder, with no questions")
    ap.add_argument("--list", action="store_true", help="only list the mods folders found")
    ap.add_argument("--vicehook", action="store_true", help="also put in the ViceHook that comes with this download, "
                    "where there's none (not where VISE is installed: VISE has its own)")
    ap.add_argument("--home", help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    package = HERE
    if not (package / "SolaceVI.asi").is_file():
        print("SolaceVI.asi isn't beside this script. Extract the whole zip, then run ./install.sh again.")
        return 1
    found, cant = linux_candidates(home=a.home)
    for exe, why in cant:
        print(f"  {exe}: {why}.")
    if a.list:
        for i, (m, what) in enumerate(found, 1):
            print(f"  {i}. {m}  ({what})")
        return 0
    if a.mods_folder:
        pick = Path(a.mods_folder).expanduser()
        if not _is_dir(pick):
            r = mods_for_runner_folder(pick)
            if not r:
                print(f"  {pick} doesn't exist.")
                return 1
            pick = r[0]
    else:
        if not found:
            print("  No mods folder found. Run the game under your runner once, or name the folder: ./install.sh "
                  "--mods-folder <folder>")
            return 1
        print("  Mods folders found:")
        for i, (m, what) in enumerate(found, 1):
            print(f"   {i}. {m}  ({what})")
        raw = _ask("  Type a number (or paste a folder): ").strip()
        if raw.isdigit() and 1 <= int(raw) <= len(found):
            pick = found[int(raw) - 1][0]
        elif raw:
            pick = Path(raw).expanduser()
        else:
            print("  Nothing picked: nothing was installed.")
            return 1
    plugins = (pick.name.lower() == "plugins" and (pick.parent / "vise_core.dll").exists()) or vise_beside(pick)
    if plugins and a.vicehook:
        print("  VISE is installed for this runner. It brings its own ViceHook, so no second one goes in (two in one game "
              "crash it).")
    for line in install_into(pick, package, with_vicehook=a.vicehook and not plugins):
        print("  " + line)
    if not (pick / "ViceHook.dll").exists() and not plugins:
        print("  There's no ViceHook.dll in that folder: the menu loads once there is (./install.sh --vicehook puts in "
              "the one that comes with this download).")
    print("  Done. In game: hold R3 and press d-pad Left, or press F3.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
