"""Tests for runners.py (1.3.5): every runner layout found in players' logs and in the runners' own sources, on a stand-in
computer in a temporary folder. Run: python app/test_runners.py"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import runners  # noqa: E402

fails = 0


def check(what, ok):
    global fails
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        fails += 1


def touch(p, text="x"):
    p = Path(p)
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)
    return p


def main():
    spec = runners.load(Path(__file__).resolve().parent.parent / "installer" / "runners.json")
    check("runners.json loads, with at least the ten runners", len(spec["runners"]) >= 10)
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        local, roaming, home, d, f = t / "Local", t / "Roaming", t / "user", t / "D", t / "F"
        for p in (local, roaming, home, d, f):
            p.mkdir()
        env = {"LOCALAPPDATA": str(local), "APPDATA": str(roaming), "USERPROFILE": str(home)}
        # Layouts from players' logs
        touch(local / "AmericasLauncher/sources/vodka/target/release/vodka.exe")
        al = local / "AmericasLauncher/sources/vodka/target/release/mods"
        al.mkdir()
        touch(d / "ViceLauncher/ports/vodka/app/vodka.exe")
        vl = d / "ViceLauncher/ports/vodka/app/mods"
        vl.mkdir()
        touch(f / "VODKA/vodka.exe")
        fv = f / "VODKA/mods"
        fv.mkdir()
        (local / "VODKA/mods").mkdir(parents=True)
        lmb = d / "GTA VI/LarpMoreBetter-0.8.0"
        touch(lmb / "larp-launcher.exe")
        touch(lmb / "bin/larp.exe")
        touch(lmb / "lmb.toml")
        (lmb / "mods").mkdir()
        # Layouts from the runners' own sources and docs
        (local / "larp/mods").mkdir(parents=True)
        (local / "victory/mods").mkdir(parents=True)
        bog = local / "VIctoryBogdy/launcher/versions/2.7.0"
        touch(bog / "victory-amd.exe")
        (bog / "mods").mkdir()
        (local / "VictoryX/mods").mkdir(parents=True)
        touch(local / "Programs/ReVIve/revive.exe")
        (local / "Programs/ReVIve/mods").mkdir()
        (local / "Kelvaroq/mods").mkdir(parents=True)
        cl = home / "Games/Clancy"
        touch(cl / "Clancy Launcher.exe")
        touch(cl / "bin/clancy.exe")
        (cl / "mods").mkdir()
        (local / "clancy/mods").mkdir(parents=True)
        extra = t / "VodkaExtra"
        extra.mkdir()
        touch(roaming / "app.skuza.vodka/launcher-config.json", json.dumps({"paths": {"modsDir": str(extra)}}))
        lmd = t / "LarpModsDir"
        lmd.mkdir()
        env["LARP_MODS_DIR"] = str(lmd)
        # A copy of a runner with no mods folder (a backup): not offered
        touch(d / "Backups/old/vodka.exe")
        # 2.0.1: Vodka Continued, in its usual folder and in one of its own
        touch(local / "vodka-continued/vodka-continued.exe")
        (local / "vodka-continued/mods").mkdir()
        vc = f / "Launcher/vodka-continued-win64"
        touch(vc / "vodka-continued.exe")
        (vc / "mods").mkdir()
        got = runners.candidates(spec, env=env, drives=[d, f])
        where = {str(p): n for p, n in got}

        def has(p, name):
            return where.get(str(p)) == name

        check("Vodka from AmericasLauncher's sources (target\\release\\mods)", has(al, "VODKA"))
        check("Vodka from ViceLauncher (ports\\vodka\\app\\mods)", has(vl, "VODKA"))
        check("Vodka in its own folder on another drive (F:\\VODKA\\mods)", has(fv, "VODKA"))
        check("Vodka's folder in AppData", has(local / "VODKA/mods", "VODKA"))
        check("Vodka's launcher's extra mods folder", has(extra, "VODKA"))
        check("LARP_MODS_DIR", str(lmd) in where)
        check("Vodka Continued's usual folder in AppData", has(local / "vodka-continued/mods", "Vodka Continued"))
        check("Vodka Continued in its own folder on another drive", has(vc / "mods", "Vodka Continued"))
        r = runners.mods_for_runner_folder(vc, spec)
        check("Vodka Continued's own folder picked: its mods folder", r == (vc / "mods", "Vodka Continued"))
        check("larp-more-better: the mods folder beside its bin folder (D:\\GTA VI\\LarpMoreBetter-0.8.0\\mods)",
              has(lmb / "mods", "larp-more-better"))
        check("larp's folder in AppData (larp-more-better loads it too)", has(local / "larp/mods", "larp"))
        check("VIctory's folder in AppData (its forks)", has(local / "victory/mods", "VIctory"))
        check("victory-bogdy: the mods folder beside its runtime", has(bog / "mods", "victory-bogdy"))
        check("ReVive's folder in AppData", has(local / "VictoryX/mods", "ReVive"))
        check("ReVive's install in Programs", has(local / "Programs/ReVIve/mods", "ReVive"))
        check("Kelvaroq's folder in AppData", has(local / "Kelvaroq/mods", "Kelvaroq"))
        check("clancy-larp: beside its bin folder", has(cl / "mods", "clancy-larp"))
        check("clancy-larp's folder in AppData", has(local / "clancy/mods", "clancy-larp"))
        check("a runner copy with no mods folder isn't offered", not any("Backups" in k for k in where))
        check("no folder twice", len(where) == len(got))
        # A runner's own folder picked by hand
        fresh = t / "Fresh/LarpMoreBetter-0.8.1"
        touch(fresh / "larp-launcher.exe")
        touch(fresh / "bin/larp.exe")
        touch(fresh / "lmb.toml")
        r = runners.mods_for_runner_folder(fresh, spec)
        check("larp-more-better's folder picked: its mods folder (made if missing)", r == (fresh / "mods", "larp-more-better"))
        r = runners.mods_for_runner_folder(cl, spec)
        check("clancy-larp's folder picked: the mods folder beside bin", r is not None and r[0] == cl / "mods")
        r = runners.mods_for_runner_folder(local / "AmericasLauncher/sources/vodka", spec)
        check("Vodka built from source picked (target\\release)", r is not None and r[0] == al)
        check("a folder with no runner in it: nothing", runners.mods_for_runner_folder(t / "Roaming", spec) is None)
        # Linux: Wine/Proton prefixes, PengVIn, VISE
        lh = t / "linuxhome"
        pv = lh / ".wine/drive_c/users/me/AppData/Local/victory/mods"
        pv.mkdir(parents=True)
        steam = lh / ".local/share/Steam/steamapps/compatdata/1234/pfx/drive_c/users/steamuser/AppData/Local/larp/mods"
        steam.mkdir(parents=True)
        pw = lh / "Games/PengVIn/target/x86_64-pc-windows-msvc/release"
        touch(pw / "victory.exe")
        (pw / "mods").mkdir()
        touch(lh / "Games/PengVIn/pengvin")
        touch(lh / "Games/PengVIn/vise_core.dll")
        (lh / "Games/PengVIn/plugins").mkdir()
        found, cant = runners.linux_candidates(spec, home=lh, env={"HOME": str(lh)})
        fw = {str(p): w for p, w in found}
        check("Linux: VIctory's folder in the Wine prefix", str(pv) in fw)
        check("Linux: larp's folder in a Proton prefix", str(steam) in fw)
        check("Linux: PengVIn's Windows runtime (run.sh) mods folder", str(pw / "mods") in fw)
        check("Linux: VISE's plugins folder", str(lh / "Games/PengVIn/plugins") in fw)
        check("Linux: PengVIn's native Linux program named as one that can't load it",
              any(p.name == "pengvin" for p, _ in cant))
        # The Linux installer for real
        pkg = t / "pkg"
        pkg.mkdir()
        for n in ("runners.py",):
            (pkg / n).write_text((Path(__file__).resolve().parent / n).read_text())
        (pkg / "runners.json").write_text((Path(__file__).resolve().parent.parent / "installer/runners.json").read_text())
        touch(pkg / "SolaceVI.asi", "menu")
        touch(pkg / "vicehook/ViceHook.dll", "vh")
        touch(pv / "OutfitBodyManager.asi", "old menu")
        out = subprocess.run([sys.executable, str(pkg / "runners.py"), "--home", str(lh), "--mods-folder", str(pv), "--vicehook"],
                             capture_output=True, text=True)
        check("Linux installer: the menu went into the folder named", (pv / "SolaceVI.asi").read_text() == "menu")
        check("Linux installer: the menu under its old name is set aside", not (pv / "OutfitBodyManager.asi").exists() and len(list(pv.glob("SolaceVI-old-*.bak"))) == 1)
        check("Linux installer: ViceHook put in with --vicehook", (pv / "ViceHook.dll").read_text() == "vh")
        check("Linux installer: the menu's library folders made", (pv / "SolaceVI/library/outfits").is_dir())
        out = subprocess.run([sys.executable, str(pkg / "runners.py"), "--home", str(lh)], input="2\n", capture_output=True, text=True)
        check("Linux installer: a number from the list", out.returncode == 0 and "Done." in out.stdout)
        out = subprocess.run([sys.executable, str(pkg / "runners.py"), "--home", str(lh), "--mods-folder",
                              str(lh / "Games/PengVIn/plugins"), "--vicehook"], capture_output=True, text=True)
        check("Linux installer: no second ViceHook in VISE's plugins folder",
              not (lh / "Games/PengVIn/plugins/ViceHook.dll").exists() and (lh / "Games/PengVIn/plugins/SolaceVI.asi").exists())
        vv = lh / "Games/Vodka"  # 1.4.4: VISE beside the program, the mods folder beside it too
        for n in ("vodka.exe", "vise_core.dll", "mods/other.asi"):
            touch(vv / n)
        cmd = [sys.executable, str(pkg / "runners.py"), "--home", str(lh), "--mods-folder", str(vv / "mods"), "--vicehook"]
        touch(vv / "ViceHook.dll", "vise's")
        out = subprocess.run(cmd, capture_output=True, text=True)
        check("Linux installer: no second ViceHook in the mods folder beside VISE", not (vv / "mods/ViceHook.dll").exists()
              and (vv / "mods/SolaceVI.asi").exists() and "brings its own ViceHook" in out.stdout)
        (vv / "ViceHook.dll").unlink()
        subprocess.run(cmd, capture_output=True, text=True)
        check("Linux installer: a VISE with no ViceHook of its own: ours goes in", (vv / "mods/ViceHook.dll").read_text() == "vh")
    if fails:
        print(f"{fails} check(s) failed")
        return 1
    print("all runner checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
