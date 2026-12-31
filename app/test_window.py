"""
A test of the desktop app's window (needs a display: on Linux CI, xvfb-run, and Pillow). It opens the real window on a test
library and goes through it as a player would, with the mouse's presses and with the keyboard: looks, codes, files, names,
pins, themes, updates, what's missing in the game, and first starts. On every page, at several window sizes, it checks that
no words run into each other or out of the window.
Run: xvfb-run python app/test_window.py            (add --shots DIR to save pictures with ImageMagick's import,
                                               --language de for all of it in another language)
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "app"))
SHOTS = Path(sys.argv[sys.argv.index("--shots") + 1]) if "--shots" in sys.argv else None
LANGUAGE = sys.argv[sys.argv.index("--language") + 1] if "--language" in sys.argv else ""  # as if Windows were in it: de, es, ...
LONG = "Valentina's Very Long Weekend Downtown Look W W"


def pump(app, seconds=0.1, until=None):
    end = time.time() + seconds
    while time.time() < end:
        app.update()
        if until and until():
            return True
        time.sleep(0.01)
    app.st.settle()
    return bool(until and until())


def tidy(app, name):
    """No words over other words, none past the window's sides, and a picture of the page when they're asked for."""
    pump(app)
    st = app.st
    top, bottom = (st.area.top * st.s, st.area.bottom * st.s) if st.area else (0, 0)
    boxes = []
    for i in st.find_all():
        if st.type(i) != "text" or not st.itemcget(i, "text") or st.itemcget(i, "state") == "hidden":
            continue
        tags = st.gettags(i)
        if "prev" in tags or (st.question and "md" not in tags):
            continue
        x0, y0, x1, y1 = st.bbox(i)
        if "sc" in tags and (y1 < top or y0 > bottom):
            continue
        if "msg" not in tags and app.st.message and y1 > st.size[1] - 80 * st.s:
            continue  # the message lies over these
        text = st.itemcget(i, "text")
        assert x0 >= 0 and x1 <= st.size[0], (name, "runs out of the window", text)
        edge = (y1 - y0) * 0.2  # a line's box is taller than its letters
        for a, b, c, d, other in boxes:
            assert x1 <= a + 1 or c <= x0 + 1 or y1 - edge <= b + edge or d - edge <= y0 + edge, (name, "on top of each other", text, other)
        boxes.append((x0, y0, x1, y1, text))
    if SHOTS:
        SHOTS.mkdir(parents=True, exist_ok=True)
        subprocess.run(["import", "-window", "root", "-crop", f"{st.size[0]}x{st.size[1]}+{app.winfo_rootx()}+{app.winfo_rooty()}", "+repage", str(SHOTS / f"{name}.png")], check=False)


def release(version, zip_asset=True):
    assets = [{"name": f"SolaceVI-{version}-portable.zip", "browser_download_url": "https://example.invalid/x.zip"}] if zip_asset else []
    return {"tag_name": "v" + version, "html_url": "https://github.com/x/y/releases/tag/v" + version, "draft": False,
            "prerelease": False, "body": "Fixes", "assets": assets}


def main():
    tmp = tempfile.mkdtemp()
    os.environ["APPDATA"] = os.path.join(tmp, "roaming")
    os.environ["LOCALAPPDATA"] = os.path.join(tmp, "local")
    game = Path(tmp) / "game"
    mods = game / "mods"
    mods.mkdir(parents=True)
    (mods / "ViceHook.dll").write_bytes(b"MZ")
    (mods / "SolaceVI.asi").write_bytes(b"MZ")

    import omcore
    import solacevi_app
    from omcore import BODIES, BOTH, OUTFITS, POSES, SCENES, THEMES, Item, Library, encode
    if LANGUAGE:
        solacevi_app.lang.system_language = lambda: LANGUAGE
    shown, say_it = set(), solacevi_app.ui.Stage.say_it
    solacevi_app.ui.Stage.say_it = lambda st, text: (None if isinstance(text, solacevi_app.Said) else shown.add(text)) or say_it(st, text)
    config = Path(os.environ["APPDATA"]) / "SolaceVI" / "config.json"
    opened, scripts = [], []
    solacevi_app.webbrowser.open = opened.append
    solacevi_app.run_script = scripts.append
    solacevi_app.find_game_folders = lambda: []

    # the very first start: no game folder, so it says what to do first
    app = solacevi_app.App(check_updates=False)
    app.geometry("1000x780+0+0")
    assert app.page == "how" and app.trouble["what"] == "folder"
    tidy(app, "first-start")
    app.back()
    tidy(app, "home-no-folder")
    app.go("looks", OUTFITS)
    tidy(app, "looks-no-folder")
    app.go("fixes")
    tidy(app, "fixes-no-folder")
    solacevi_app.filedialog.askdirectory = lambda **k: tmp
    app.pick_folder()
    assert "no mods folder" in app.st.message[0] and not app.lib
    solacevi_app.filedialog.askdirectory = lambda **k: str(game)
    app.pick_folder()
    pump(app)
    assert app.lib and app.trouble is None and json.loads(config.read_text("utf-8"))["game_folder"] == str(game)
    tidy(app, "fixes-fine")
    app.home_to()
    app.go("looks", BOTH)
    tidy(app, "looks-empty")
    app.destroy()

    # the mod had another name up to 1.4.4: the settings and the saves from then come over the first time
    app_dir = config.parent
    app_dir.rename(app_dir.with_name("OutfitBodyManager"))
    old = Library(mods / "OutfitBodyManager" / "library")
    kept = old.add(Item(kind=OUTFITS, name="From Before", who="lucia", outfit="12510F45", created=1))
    app = solacevi_app.App(check_updates=False)
    app.geometry("1000x780+0+0")
    assert pump(app, 3, until=lambda: app.st.message) and app.st.message[0].startswith("Brought "), app.st.message
    assert app.page == "home" and [i.name for i in app.saves[OUTFITS]] == ["From Before"] and config.is_file() and (old.root / OUTFITS / kept.file).is_file()
    tidy(app, "brought-over")
    app.lib.delete(app.saves[OUTFITS][0])
    app.destroy()

    lib = Library(mods / "SolaceVI" / "library")
    pieces = "12510F45,live:5FBE6413,=8806044F:2:1,wear:ABCD1234:3"
    beach = lib.add(Item(kind=OUTFITS, name="Beach Day", who="lucia", outfit=pieces))
    lib.add(Item(kind=OUTFITS, name="Night Out", who="jason", outfit="8806044F,12510F45"))
    lib.add(Item(kind=OUTFITS, name=LONG, who="lucia", outfit="8806044F"))
    lib.add(Item(kind=BODIES, name="Athletic", who="lucia", shape={"body": {"hip_width": -40, "shoulders": 25, "belly": -15}, "face": {"jaw": 10}, "size": 105}))
    lib.add(Item(kind=BOTH, name="Beach Look", who="lucia", outfit="12510F45,live:5FBE6413", shape={"body": {"belly": 20, "hip_width": 30}, "size": 100, "face_of": "cs_valentina"}))
    codes = {POSES: "POSE1-AXjaq1ZKSSxJVLKqVirIL05VslLySU0rUQjJyEzPsNK1MNAz0IFia7CEd15qqpWFKUJYSUepTMnKsFZHKS8xF6Q_OLOkJDMvXSGxRKEkI1XBKbFIqRYAvdwc8UeDXps",
             SCENES: "SCENE1-AXjaPY7NasMwEIRfReypAUVIll2nusVxS--BXkopSyywqSwZWemf8bt3ZUIPyy4z3zC7QIcJwSww2TA5C-Z1AfTDCAbUsWj0qWyBb8q7x5F8OA-J3TUY2TmF4Hbk9mC0UCWHMXTWESJVocvqvj48HJtT-_hEzC38gs76NHgkaQpzlp4tdkZJIfltyJotJtuBSfFqOXyDUaLg8ANGiorDb95yfSNuCik_32eiqjd0r6SuMkb4vqj1FqWI0uKwcviki8MXFfQ2Uv3FWYyw_n_YxsF_zAwTI4A12fsDGaBRVNFlDwo",
             THEMES: "THEME1-AXjaLcuxCoMwFEbhV5HfNUO0WCRbh5vZyf0S7xBqr1JSUYLv3giu5-NkTJwYLoNDEE1wqL1_0KuDwbJyiOmA6zuDlVXmixuyvn0W_i4_neCa1hok2e-XLFHBrcBpoPyR0scYpBqivnH-AUzwIDpDfXFV"}

    def names(kind):
        return sorted(i.name for i in Library(lib.root).items(kind))

    app = solacevi_app.App(check_updates=False)
    app.geometry("1000x780+0+0")
    app.update_state = "ok"
    pump(app, 0.3)
    assert app.page == "home" and app.trouble is None and {k: len(v) for k, v in app.saves.items() if v} == {OUTFITS: 3, BODIES: 1, BOTH: 1}

    def said():
        return app.st.message[0] if app.st.message else ""

    def press(key):
        """What a click on it does. It has to be on the page."""
        c = next((c for c in app.st.controls if c.key == key and c.layer == app.st.layer), None)
        assert c, (key, [c.key for c in app.st.controls])
        app.st.press(c)
        pump(app)

    def key(*keys):
        for k in keys:
            app.st.focus_force() if not isinstance(app.focus_get(), solacevi_app.tk.Entry) else None
            app.focus_get().event_generate(k)
            pump(app, 0.03)

    def look(kind, name):
        app.home_to(("looks", kind) if kind in (OUTFITS, BOTH) else ("list", kind), ("look", (kind, next(i.file for i in app.saves[kind] if i.name == name))))
        pump(app)

    # every page, at the smallest window, a tall one and a wide one, with a long name on it
    for size in ("860x560", "1000x780", "1500x900"):
        app.geometry(size + "+0+0")
        pump(app, 0.3)
        for trail in ((), (("looks", OUTFITS),), (("looks", BOTH),), (("looks", "more"),), (("list", BODIES),), (("list", THEMES),), (("code", None),), (("fixes", None),),
                      (("settings", None),), (("settings", None), ("how", None)), (("settings", None), ("about", None))):
            app.home_to(*trail)
            tidy(app, size + "-" + "-".join(str(p) + (f"-{a}" if a else "") for p, a in trail or [("home", None)]))
        for kind, name in ((OUTFITS, LONG), (BODIES, "Athletic"), (BOTH, "Beach Look")):
            look(kind, name)
            tidy(app, f"{size}-look-{kind}")
            press("parts")
            tidy(app, f"{size}-parts-{kind}")
    app.geometry("1000x780+0+0")
    pump(app, 0.3)

    # the keyboard alone: into My Looks, down the list, Share, open one, and back out to Home
    app.home_to()
    pump(app)
    key("<Return>")
    assert app.page == "looks" and app.about == OUTFITS, (app.page, app.st.hot and app.st.hot.key, app.focus_get())
    key("<Down>", "<Down>")
    first = app.st.hot.key
    key("<Down>", "<Right>")
    assert first[0] == "row" and app.st.hot.key[0] == "share" and app.st.hot.also.key != first
    key("<space>")
    assert "Copied the code" in said() and app.clipboard_get().startswith("OUTFIT1-")
    key("<Left>", "<Return>")
    assert app.page == "look"
    key("<Escape>")
    assert app.page == "looks" and app.st.hot.key[0] == "row"
    key("<Control-f>")
    assert app.focus_get() is app.find.entry
    app.find.entry.insert("end", "night")
    app.find.entry.event_generate("<KeyRelease-t>")
    pump(app)
    assert [c.key for c in app.st.controls if c.key[0] == "row"] == [("row", "night-out.json")] and app.focus_get() is app.find.entry
    key("<Down>", "<Down>")
    assert app.st.hot.key == ("row", "night-out.json"), app.st.hot.key
    app.find.set("nothing like it")
    app.search("")
    tidy(app, "nothing-found")
    press("do0")
    assert app.find.value() == "" and sum(c.key[0] == "row" for c in app.st.controls) == 3
    for n in range(40):  # Tab goes round the whole page and never gets lost
        key("<Tab>")
        assert app.st.hot in app.st.controls
    key("<BackSpace>") if not isinstance(app.focus_get(), solacevi_app.tk.Entry) else key("<Escape>")
    assert app.page == "home"

    key("<Control-f>")  # and from there to the search box in one go
    assert app.page == "looks" and app.focus_get() is app.find.entry

    # pin, duplicate, a new name, delete (it asks, and Keep It keeps it)
    look(OUTFITS, "Night Out")
    press("pin")
    assert Library(lib.root).items(OUTFITS)[0].name == "Night Out" and app.saves[OUTFITS][0].pinned
    press("twice")
    assert app.item(app.about).name == "Night Out (2)" and names(OUTFITS).count("Night Out (2)") == 1
    press("name")
    tidy(app, "sheet-name")
    app.name.set("Heist")
    key("<Return>")
    assert app.item(app.about).name == "Heist" and "Heist" in names(OUTFITS) and "Night Out (2)" not in names(OUTFITS)
    press("delete")
    tidy(app, "sheet-delete")
    key("<Escape>")
    assert "Heist" in names(OUTFITS) and app.page == "look"
    press("delete")
    press("sheet-yes")
    assert "Heist" not in names(OUTFITS) and app.page == "looks"

    # a code: seen for what it is, added, and not added twice
    tall = encode(Item(kind=BODIES, name="Tall", who="", shape={"size": 115}))
    app.home_to(("code", None))
    app.clipboard_clear()
    app.clipboard_append(tall)
    press("paste")
    assert app.read[0].name == "Tall" and names(BODIES) == ["Athletic"]
    tidy(app, "code-works")
    press("add")
    assert app.page == "look" and app.item(app.about).name == "Tall" and names(BODIES) == ["Athletic", "Tall"]
    app.home_to(("code", None))
    press("paste")
    tidy(app, "code-have-it")
    app.import_code(tall)
    assert "already have" in said() and names(BODIES) == ["Athletic", "Tall"]
    app.home_to(("code", None))
    app.code.set("OUTFIT1-nope")
    app.read_code("OUTFIT1-nope")
    tidy(app, "code-broken")
    app.import_code("OUTFIT1-nope")
    assert "doesn't work" in said()
    app.code.set("")
    app.read_code("")
    for kind, code in codes.items():
        it = app.import_code(code)
        assert it and it.kind == kind and app.about == (kind, it.file) and len(names(kind)) == 1
        tidy(app, f"look-{kind}")
        press("parts")
        tidy(app, f"parts-{kind}")

    # every look in one code: copied from here, and the ones that aren't here come back from it
    app.home_to(("looks", "more"))
    press("all")
    everything = app.clipboard_get()
    assert everything.startswith("ALL1-") and "all 6 looks" in said(), said()
    lib.delete(beach)
    app.home_to(("code", None))
    press("paste")
    tidy(app, "code-many")
    press("add")
    assert said().startswith("1 look added, 5 you already had") and "Beach Day" in names(OUTFITS), said()

    # a code copied somewhere else is offered when you come back; your own, one you have and anything else isn't
    def came_back(text):
        app.clipboard_clear()
        app.clipboard_append(text)
        app.look_at_clipboard()
        pump(app)
        return app.offer is not None
    app.home_to()
    app.share(app.saves[OUTFITS][0])
    app.look_at_clipboard()
    assert app.offer is None and not came_back("hello") and not came_back(tall)
    disco = encode(Item(kind=OUTFITS, name="Disco", who="lucia", outfit="AAAA0001"))
    assert came_back(disco) and "Disco" not in names(OUTFITS)
    tidy(app, "offer")
    press("offer-no")
    app.look_at_clipboard()
    assert app.offer is None  # asked once
    app.clip = None
    app.look_at_clipboard()
    pump(app)
    key("<Control-v>")  # pasted by hand instead: one question is enough
    assert app.page == "code" and app.read[0].name == "Disco" and app.offer is None
    app.home_to()
    app.clip = None
    app.look_at_clipboard()
    pump(app)
    press("offer-yes")
    assert "Disco" in names(OUTFITS) and app.page == "look"
    app.home_to(("settings", None))
    press("notice")
    pump(app, 0.3)
    assert json.loads(config.read_text("utf-8"))["notice_codes"] is False and not came_back(encode(Item(kind=OUTFITS, name="Later", who="lucia", outfit="AAAA0002")))
    press("notice")
    pump(app, 0.3)
    assert json.loads(config.read_text("utf-8"))["notice_codes"] is True

    # a look as a file: out, gone, and in again; all of them into a folder; and a file that isn't one changes nothing
    away = Path(tmp) / "away"
    away.mkdir()
    asked = {}
    solacevi_app.filedialog.asksaveasfilename = lambda **k: asked.update(k) or str(away / k["initialfile"])
    solacevi_app.filedialog.askdirectory = lambda **k: asked.update(k) or str(away)

    def bring_in(*files):
        solacevi_app.filedialog.askopenfilenames = lambda **k: asked.update(k) or tuple(str(away / n) for n in files)
        app.home_to(("code", None))
        press("file")
    look(OUTFITS, "Beach Day")
    press("file")
    assert (away / "Beach Day.json").is_file() and asked["initialfile"] == "Beach Day.json" and "Exported" in said(), said()
    app.delete(app.item(app.about))
    bring_in("Beach Day.json")
    assert app.item(app.about).name == "Beach Day" and asked["initialdir"] == str(away) and "Added" in said(), said()
    bring_in("Beach Day.json")
    assert "already have" in said() and names(OUTFITS).count("Beach Day") == 1, said()
    app.home_to(("looks", "more"))
    press("files")
    assert "Exported 7 looks" in said() and {"Beach Day.json", "Beach Day (2).json", "Night Out.json", "Tall.json"} <= {p.name for p in away.iterdir()}, said()
    (away / "broken.json").write_text("{", "utf-8")
    bring_in("broken.json")
    assert "broken.json" in said() and "damaged" in said(), said()
    app.lib.delete(next(i for i in app.saves[OUTFITS] if i.name == "Night Out"))
    bring_in("broken.json", "Night Out.json", "Beach Day.json")
    assert said().startswith("1 look added, 1 you already had") and app.st.layer == 1, said()
    tidy(app, "files-not-added")
    press("sheet-yes")

    # an outfit on someone's face and body, saved as a new character
    app.home_to(("looks", "more"))
    press("join")
    tidy(app, "pick-outfit")
    press(("pick", OUTFITS, next(i.file for i in app.saves[OUTFITS] if i.name == "Night Out")))
    press(("pick", BOTH, app.saves[BOTH][0].file))
    app.name.set("Night Look")
    key("<Return>")
    made = app.item(app.about)
    assert made.name == "Night Look" and made.who == "jason" and made.outfit == "8806044F,12510F45" and made.shape["face_of"] == "cs_valentina"

    # the theme maker: a ready-made start, every style, a colour picked and put back, saved; then changed again
    app.home_to(("looks", "more"), ("list", THEMES))
    press("make")
    tidy(app, "theme-maker")
    drawn = len(app.st.find_withtag("prev"))
    press("next-ready")
    assert drawn > 40 and app.theme["vals"]["accent"] == "#FF7A59"
    for k, n in (("select_style", 2), ("header_style", 1), ("icons", 1), ("font", 2), ("top_line", 1)):
        for _ in range(n):
            press("next-" + k)
    solacevi_app.colorchooser.askcolor = lambda **k: ((1, 2, 3), "#c9b8a0")
    press("colour-subtext")
    press("colour-header")
    app.reset_colour("header")
    size = next(c for c in app.st.controls if c.key == "size-text_size")
    for _ in range(4):
        size.more["turn"](1)
    app.theme_name.set("Mine")
    press("save")
    mine = next(i for i in Library(lib.root).items(THEMES) if i.name == "Mine")
    want = {"select_style": 3, "header_style": 0, "icons": 1, "font": 2, "top_line": 0, "text_size": 108, "subtext": "#C9B8A0", "accent": "#FF7A59"}
    assert {k: mine.data.get(k) for k in want} == want and "header" not in mine.data and omcore.decode(encode(mine)).data == mine.data, mine.data
    press("edit")
    app.theme_name.set("Mine 2")
    press("save")
    assert names(THEMES).count("Mine 2") == 1 and "Mine" not in names(THEMES) and app.item(app.about).file == mine.file

    # saved in the game while it's open: it's here within a second
    app.home_to(("looks", OUTFITS))
    lib.add(Item(kind=OUTFITS, name="AAA From the Game", who="lucia", outfit="BBBB0001"))
    assert pump(app, 3, until=lambda: any(c.key == ("row", "aaa-from-the-game.json") for c in app.st.controls)), "a new save didn't show up"

    # updates: not for the same version, not for one without the app's files, not when offline; yes for a newer one
    app.home_to()

    def check(fetch):
        app.check_update(fetch=fetch)
        assert pump(app, 3, until=lambda: app.update_state != "looking")
        return app.update_info
    assert check(lambda: release(solacevi_app.VERSION)) is None and check(lambda: release("9.9.9", zip_asset=False)) is None and app.update_state == "ok"
    assert check(lambda: (_ for _ in ()).throw(OSError("offline"))) is None and app.update_state == "failed"
    app.home_to(("fixes", None))
    tidy(app, "fixes-offline")
    app.home_to()
    assert check(lambda: release("9.9.9"))["version"] == "9.9.9"
    tidy(app, "home-update")
    press("strip")
    assert scripts.pop().name == "update.bat"
    press("later")
    assert not any(c.key == "strip" for c in app.st.controls)
    press("fixes")
    tidy(app, "fixes-update")
    press("news")
    assert opened.pop().endswith("v9.9.9")
    app.home_to(("settings", None))
    press("news")
    assert app.update_info is None and json.loads(config.read_text("utf-8"))["update_check"] is False
    pump(app, 0.3)

    # what's missing in the game, one thing at a time
    app.home_to()
    (mods / "ViceHook.dll").rename(mods / "x.dll")
    assert pump(app, 3, until=lambda: app.trouble and app.trouble["what"] == "vicehook")
    tidy(app, "home-no-vicehook")
    press("strip")
    assert scripts.pop().name == "install.bat"
    press("fixes")
    tidy(app, "fixes-no-vicehook")
    (mods / "x.dll").rename(mods / "ViceHook.dll")
    app.scripts, ours = None, Path(tmp) / "ours"
    ours.mkdir()
    (ours / "SolaceVI.asi").write_bytes(b"MZ newer")
    solacevi_app.scripts_dir = lambda: ours
    assert pump(app, 3, until=lambda: app.trouble and app.trouble["what"] == "old")
    tidy(app, "fixes-old-menu")
    press("fix")
    assert app.trouble is None and (mods / "SolaceVI.asi").read_bytes() == b"MZ newer", said()

    # hundreds of saves: only the rows in sight are drawn, and it's quick from end to end
    for n in range(300):
        lib.write(Item(kind=OUTFITS, name=f"Outfit {n:03}", who="lucia", outfit=f"{n:08X}", created=1))
    app.load()
    began = time.time()
    app.home_to(("looks", OUTFITS))
    app.update()
    took = time.time() - began
    pump(app)
    rows = sum(c.key[0] == "row" for c in app.st.controls)
    key("<End>")
    app.st.settle(4)
    assert rows < 25 and took < 1.5 and app.st.area.off == round(app.st.area.most() * app.s), (rows, took)
    tidy(app, "many-end")
    # 2.0.1: an outfit's clothes fit goes along when it's put together with somebody's body, whose shoulders stay
    fitted = lib.add(Item(kind=OUTFITS, name="Fitted", who="lucia", outfit="12510F45,8806044F", fit={"hips": 2}))
    wide = lib.add(Item(kind=BODIES, name="Wide", who="lucia", shape={"fit": {"hips": 5, "waist": 1, "shoulder_w": 3}, "size": 100}))
    app.save_combined(fitted, wide, "Fitted And Wide")
    assert next(i for i in lib.items(BOTH) if i.name == "Fitted And Wide").shape["fit"] == {"shoulder_w": 3.0, "hips": 2.0}
    app.destroy()

    # another language: at once, in Russian letters too, shared with the menu in the game, and what's saved stays as it was
    app = solacevi_app.App(check_updates=False)
    app.geometry("1000x780+0+0")
    choice, words = mods / "SolaceVI" / "language.txt", lambda: [app.st.itemcget(i, "text") for i in app.st.find_all() if app.st.type(i) == "text"]
    names = {i.name for items in app.saves.values() for i in items}
    app.go("settings")
    app.go("language")
    tidy(app, "language")
    assert "\u0420\u0443\u0441\u0441\u043a\u0438\u0439" in words() and "English" in words()
    app.st.press(next(c for c in app.st.controls if c.key == "ru"))
    assert choice.read_text("utf-8") == "ru\n" and "\u042f\u0437\u044b\u043a" in words() and app.st.font(solacevi_app.BOLD, 20).actual("family") == "Onest", words()
    app.home_to(("looks", OUTFITS))
    assert {i.name for items in app.saves.values() for i in items} == names and "Outfit 003" in words()
    choice.write_text("de\n", "utf-8")  # picked in the menu
    pump(app, 3, lambda: "Suchen" in words() or "Start" in words())
    assert app.langs.now == "de" and "Start" in words(), words()
    app.speak("en")
    app.again()
    assert "Home" in words() and app.st.font(solacevi_app.BOLD, 20).actual("family") == "Sora"
    app.destroy()

    # add-ons (2.0.1): the ones in the game, the ones to get, and getting, updating and taking them out for real (what's in addons.py itself: test_addons.py)
    import test_addons
    made = lambda id_, version, name, more: test_addons.made(Path(tmp), id_, version, {f"{name}.asi": test_addons.asi(id_, version), f"{name}/settings.ini": b"a = 1\n", **more}, name=name)
    skirts, skirts_zip, _ = made("skirts", "1.1.0", "Short Skirts", {})
    maker, maker_zip, _ = made("maker", "1.2.0", "Outfit Maker", {"Outfit Maker/names.txt": b"x"})
    later, _, _ = made("later", "3.0.0", "From Tomorrow", {})
    skirts.about = {"en": "Makes the Pleated Mini Skirt as short as you like, in small steps, and shows the size the game has right now, for all nine colors at once."}
    maker.about, maker.page, later.needs = {"en": "Type a vibe or paste a page, and get a whole outfit."}, "", "99.0.0"
    zips, online, calls = {"skirts": skirts_zip, "maker": maker_zip}, [], []

    def listed(*_):
        calls.append(1)
        if online and online[0] is None:
            raise OSError("offline")
        return list(online)
    solacevi_app.get_list, solacevi_app.download = listed, lambda o, _: zips[o.id]
    solacevi_app.VERSION, was = "2.0.1", solacevi_app.VERSION
    ini = mods / "SolaceVI" / "addons.ini"
    choice.write_text((LANGUAGE or "en") + "\n", "utf-8")
    app = solacevi_app.App(check_updates=False)
    app.clipboard_clear(), app.clipboard_append("nothing of ours")
    app.geometry("1000x780+0+0")
    app.look_for_addons(True)
    assert pump(app, 3, lambda: app.market == "") and not calls, "no add-ons: nobody is asked when the app starts"
    app.home_to()
    press("addons")
    assert app.page == "addons" and pump(app, 3, lambda: app.market == "ok")
    tidy(app, "add-ons-none")
    press("none")
    tidy(app, "add-ons-more-empty")
    online[:], app.market_time = [None], 0
    app.back(), app.go("addons", "more")
    assert pump(app, 3, lambda: app.market == "failed")
    tidy(app, "add-ons-more-offline")
    online[:] = [later, maker, skirts]
    press("retry")
    assert pump(app, 3, lambda: app.market == "ok")
    tidy(app, "add-ons-more")
    press("page-skirts")
    assert opened.pop() == "https://github.com/x/y"
    app.get_addons([maker, skirts])
    tidy(app, "add-ons-getting")
    assert pump(app, 5, lambda: not app.getting and app.st.message) and said() == "2 add-ons are ready the next time you start the game." and (mods / "Outfit Maker.asi").is_file(), said()
    app.st.message = None
    pump(app, 1.3)
    assert not [c for c in app.st.controls if c.key in ("get-skirts", "get-maker", "page-skirts")], "what's in the game isn't offered any more"
    tidy(app, "add-ons-more-one-left")
    online[:] = [maker, skirts]
    app.market_time = 0
    app.again()
    assert pump(app, 3, lambda: len(app.offers) == 2)
    tidy(app, "add-ons-more-have-all")
    online[:], app.market_time = [later, maker, skirts], 0
    app.again()
    assert pump(app, 3, lambda: len(app.offers) == 3)
    press("get-later")
    assert app.page == "fixes"
    app.back()
    app.tab("mine", ("mine", "more"))
    tidy(app, "add-ons-new")
    # they've played: the menu knows them, one of them is an older one put in by hand, one is somebody else's, one has lost its file
    old = test_addons.asi("skirts", "1.0.0")
    (mods / "Short Skirts.asi").write_bytes(old), (mods / "Strange.asi").write_bytes(test_addons.asi("strange")), (mods / "Never Played.asi").write_bytes(test_addons.asi("never"))
    ini.write_text("# a line of words\nskirts=1|Short Skirts|1.0.0|Somebody|1\nmaker=1|Outfit Maker|1.2.0|Somebody|1\nstrange=0|Strange One|1.0|Someone Else|1\nlost=1|Lost One|1.0|Somebody|1\nold-one=0|Old One|1.0|Somebody|0\n", "utf-8")
    assert pump(app, 3, lambda: any(c.key == "a-strange" for c in app.st.controls)), "put in by hand while the page was open: it's there within a second"
    tidy(app, "add-ons-mine")
    running = solacevi_app.Addons.running
    solacevi_app.Addons.running = lambda _: True
    lines = ini.read_text("utf-8")
    ini.write_text(lines.replace("strange=0|Strange One|1.0|Someone Else|1", "strange=1|Strange One|1.0|Someone Else|0"), "utf-8")
    pump(app, 1.3)
    tidy(app, "add-ons-game-open")
    solacevi_app.Addons.running = running
    pump(app, 1.3)
    tidy(app, "add-ons-game-closed")
    ini.write_text(lines, "utf-8")
    pump(app, 1.3)
    app.switch_addon("skirts")
    assert ini.read_text("utf-8").splitlines()[1:3] == ["skirts=0|Short Skirts|1.0.0|Somebody|1", "maker=1|Outfit Maker|1.2.0|Somebody|1"], "only that one is changed"
    app.go("settings")
    assert not [c for c in app.st.controls if c.key == "addons"], "nothing of it in Settings"
    app.home_to()
    tidy(app, "home-add-on-update")
    for size in ("860x560", "1240x900"):
        app.geometry(size + "+0+0")
        pump(app, 0.3)
        tidy(app, "home-add-ons-" + size)
    app.geometry("1000x780+0+0")
    pump(app, 0.3)
    app.go("addons", "mine")
    press("get-skirts")
    assert pump(app, 5, lambda: not app.getting and app.st.message) and "Short Skirts" in said() and (mods / "Short Skirts.asi").read_bytes() == test_addons.asi("skirts", "1.1.0"), said()
    press("out-strange")
    tidy(app, "add-ons-ask-one-file")
    press("sheet-no")
    assert (mods / "Strange.asi").is_file()
    press("out-maker")
    tidy(app, "add-ons-ask")
    press("sheet-yes")
    assert not (mods / "Outfit Maker.asi").exists() and not (mods / "Outfit Maker").exists() and "is out of your game" in said() and "maker=" not in ini.read_text("utf-8"), said()
    asked = len(calls)
    app.market = app.market_time = 0
    app.look_for_addons(True)
    assert pump(app, 3, lambda: app.market == "ok") and len(calls) == asked + 1, "at the start of the app: there are add-ons, so it looks for updates"
    zips["maker"] = skirts_zip  # not the file on the list
    app.tab("more", ("mine", "more"))
    press("get-maker")
    assert pump(app, 5, lambda: not app.getting and "isn't the file" in said()) and not (mods / "Outfit Maker.asi").exists(), said()
    (mods / "SolaceVI" / "addons-to-try").mkdir()
    (mods / "SolaceVI" / "addons-to-try" / "list.json").write_text("{}", "utf-8")
    app.again()
    tidy(app, "add-ons-list-to-try")
    app.destroy()
    solacevi_app.VERSION = was

    # 150 % scaling, and a screen too small for the window: smaller, never cut off
    for scale, most in ((1.5, 1.5), (4, 1.6)):
        app = solacevi_app.App(check_updates=False, scale=scale)
        app.geometry("+0+0")
        pump(app, 0.2)
        assert app.s <= most and app.st.w >= 859 and app.st.h >= 559 and app.winfo_height() <= app.winfo_screenheight(), (app.s, app.st.w, app.st.h)
        tidy(app, f"scale-{scale}-home")
        app.home_to(("looks", OUTFITS))
        tidy(app, f"scale-{scale}-looks")
        app.destroy()

    # every text that was on screen can be translated: it's in languages/en.pot, or made of ones that are
    entries, _ = solacevi_app.lang.read((ROOT / "languages" / "en.pot").read_text("utf-8"))
    mark = lambda t: re.sub(r"(%[sdcfxXu]|%0?\d+X)|[A-Za-z]", lambda m: m[1] or "\u00a7", t)
    book = solacevi_app.lang.Book()
    book.add([(0, "", "", ["Plural-Forms: nplurals=2; plural=(n != 1);"])] + [(0, e, m, [mark(e), mark(m)] if m else [mark(e)]) for _, e, m, _ in entries if e])
    new = sorted(t for t in shown if re.search("[a-z]{3}", t) and "\u00a7" not in book.find(t))
    assert not new, ("not in languages/en.pot", new)
    print("window test passed")


if __name__ == "__main__":
    main()
