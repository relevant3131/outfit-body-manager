# TEMPORARY: the marketplace over the real internet, on Windows, with the public Shorter Skirts 1.0.0 as the add-on. Taken out again.
import hashlib, io, json, os, sys, tempfile, time, urllib.request, zipfile
from pathlib import Path
if not getattr(sys, "frozen", False): sys.path.insert(0, "app")
import addons
BRANCH = "addons-public-2.0.1-beta5"
addons.LIST_URL = addons.LIST_URL.replace("/main/", f"/{BRANCH}/")
REPO = "relevant3131/outfit-body-manager"
get = lambda u: urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "SolaceVI-app"}), timeout=30).read()
if sys.argv[1] == "entry":
    for r in json.loads(get("https://api.github.com/repos/relevant3131/shorter-skirts/releases")):
        for a in r["assets"]:
            data = get(a["browser_download_url"])
            z = zipfile.ZipFile(io.BytesIO(data))
            files = {i.filename: hashlib.sha256(z.read(i)).hexdigest() for i in z.infolist() if not i.is_dir()}
            print("ENTRY", json.dumps({"id": "shorter-skirts", "name": "Shorter Skirts", "author": "relevant3131", "version": "1.0.0", "about": {"en": "A test entry."}, "needs": "2.0.0", "page": "https://github.com/relevant3131/shorter-skirts",
                  "download": a["browser_download_url"], "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "files": files, "makes": []}))
    for u in ("https://github.com/relevant3131/solacevi-outfit-generator",):
        try: get(u); print("generator repo: public")
        except Exception as e: print("generator repo without a login:", e)
    sys.exit()
tmp = Path(tempfile.mkdtemp()); mods = tmp / "game" / "mods"; (mods / "SolaceVI" / "library").mkdir(parents=True)
for n in ("ViceHook.dll", "SolaceVI.asi", "Another Mod.asi"): (mods / n).write_bytes(b"MZ " + n.encode())
everything = lambda: {p.relative_to(mods).as_posix(): p.read_bytes() for p in mods.rglob("*") if p.is_file() and not p.name.startswith("addon")}
before = everything()
if sys.argv[1] == "frozen":
    A = addons.Addons(mods); t = time.time(); offers = addons.get_list(REPO, mods); print("list", [(o.id, o.version) for o in offers], round(time.time() - t, 2), "s")
    A.put(offers[0], addons.download(offers[0], mods)); assert {k: hashlib.sha256(v).hexdigest() for k, v in everything().items() if k not in before} == offers[0].files
    A.take_out(A.installed(offers)[0]); assert everything() == before; print("FROZEN OK"); sys.exit()
os.environ["APPDATA"], os.environ["LOCALAPPDATA"] = str(tmp / "r"), str(tmp / "l")
(tmp / "r" / "SolaceVI").mkdir(parents=True); (tmp / "r" / "SolaceVI" / "config.json").write_text(json.dumps({"tutorial_seen": True, "game_folder": str(mods.parent)}))
import solacevi_app
app = solacevi_app.App(check_updates=False)
def wait(what, s=60):
    end = time.time() + s
    while time.time() < end:
        app.update(); time.sleep(0.01)
        if what(): app.st.settle(); return
    raise SystemExit(f"waited in vain: {app.market} {app.getting} {app.st.message}")
def press(k):
    c = [c for c in app.st.controls if c.key == k and c.layer == app.st.layer]; assert c, (k, [c.key for c in app.st.controls]); app.st.press(c[0])
said = lambda: app.st.message[0] if app.st.message else ""
keys = lambda: [c.key for c in app.st.controls]
press("addons"); wait(lambda: app.market == "ok"); offer = app.offers[0]; app.tab("more", ("mine", "more")); app.st.settle()
assert "get-shorter-skirts" in keys(); press("get-shorter-skirts"); wait(lambda: not app.getting and "ready" in said()); print("GET:", said())
new = {k: hashlib.sha256(v).hexdigest() for k, v in everything().items() if k not in before}; assert new == offer.files; wait(lambda: "get-shorter-skirts" not in keys(), 5); print("gone from Get More")
# an older one by hand, never played
asi = mods / offer.asi; good = asi.read_bytes(); asi.write_bytes(good + b"old"); (mods / "SolaceVI" / "addon-files.json").unlink()
app.tab("mine", ("mine", "more")); app.st.settle(); wait(lambda: "get-shorter-skirts" in keys(), 5); app.st.message = None
press("get-shorter-skirts"); wait(lambda: not app.getting and "ready" in said()); assert asi.read_bytes() == good; print("UPDATE:", said())
app.st.settle(); wait(lambda: "out-shorter-skirts" in keys(), 5); press("out-shorter-skirts"); app.st.settle(); press("sheet-yes"); print("UNINSTALL:", said()); assert everything() == before
app.tab("more", ("mine", "more")); wait(lambda: "get-shorter-skirts" in keys(), 5); print("back in Get More"); print("WINDOW OK")
app.destroy()
