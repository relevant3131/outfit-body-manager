"""
community_ui.py - Outfit & Body Manager: the community library window and the publish dialog (tkinter).

Every call to the server runs on a worker thread; its answer comes back to the window through after(), so the window
never freezes while the network is slow.
"""
import threading
import time
import tkinter as tk
from tkinter import messagebox, ttk

from community import Community, CommunityError
from omcore import BODIES, BOTH, OUTFITS, CodeError, Item, decode, encode

# The main window's module (colours, fonts, Btn, HintEntry, ask_text). outfit_manager.py sets it before opening anything
# here, so this file never imports the program that runs it.
theme = None

KIND_NAME = {"outfits": "Outfit", "bodies": "Body type", "both": "Outfit + Body"}
FILTERS = (("All", None), ("Outfits", OUTFITS), ("Body Types", BODIES), ("Outfit + Body", BOTH))


def in_background(widget, work, done, failed):
    """work() on a thread; done(result) or failed(CommunityError) back on the window's thread. The thread never touches
    tkinter: the window looks for the answer every 50 ms (tkinter may only be used from the thread that runs it)."""
    box = {}

    def run():
        try:
            box["out"] = work()
        except CommunityError as e:
            box["err"] = e
        except Exception as e:  # never leave the window waiting
            box["err"] = CommunityError(f"Something went wrong: {e}")
        box["done"] = True

    def check():
        try:
            if not widget.winfo_exists():
                return  # the window was closed meanwhile: the answer isn't wanted
        except tk.TclError:
            return
        if not box.get("done"):
            return widget.after(50, check)
        if "err" in box:
            failed(box["err"])
        else:
            done(box.get("out"))

    threading.Thread(target=run, daemon=True).start()
    widget.after(50, check)


class Session:
    """The app's one connection to the server, with the sign-in kept in config.json."""

    def __init__(self, url, token, save_token):
        self.api = Community(url, token)
        self.save_token = save_token
        self.user = None

    @property
    def configured(self):
        return self.api.configured

    @property
    def signed_in(self):
        return bool(self.api.token)

    def sign_in(self, widget, done, failed):
        def work():
            self.api.sign_in()
            return self.api.me()

        def ok(user):
            self.user = user
            self.save_token(self.api.token)
            done(user)
        in_background(widget, work, ok, failed)

    def check(self, widget, done):
        """Who the saved sign-in is (None when there isn't one or it ran out)."""
        if not self.api.token:
            return done(None)

        def ok(user):
            self.user = user
            done(user)

        def bad(e):
            if e.status == 401:
                self.save_token("")
            self.user = None
            done(None)
        in_background(widget, self.api.me, ok, bad)

    def sign_out(self, widget, done):
        def work():
            self.api.sign_out()
        in_background(widget, work, lambda _: (self.save_token(""), setattr(self, "user", None), done()), lambda e: done())


class PublishDialog(tk.Toplevel):
    """Publish one of your items to the community library (sign-in first if needed)."""

    def __init__(self, app, session, item: Item):
        t = theme
        BG, BORDER, FIELD, FONT, MUTED, SUCCESS, TEXT, TEXT2 = t.BG, t.BORDER, t.FIELD, t.FONT, t.MUTED, t.SUCCESS, t.TEXT, t.TEXT2
        THING, Btn, DANGER, ACCENT = t.THING, t.Btn, t.DANGER, t.ACCENT
        super().__init__(app, bg=BG)
        self.app, self.session, self.item = app, session, item
        self.title("Publish")
        self.transient(app)
        self.resizable(False, False)
        tk.Frame(self, bg=ACCENT, height=3).pack(fill="x")
        box = tk.Frame(self, bg=BG)
        box.pack(fill="both", expand=True, padx=26, pady=(20, 22))
        tk.Label(box, text=f"Publish \u201c{item.name}\u201d", bg=BG, fg=TEXT, font=(FONT, 16, "bold"), anchor="w").pack(fill="x")
        tk.Label(box, text=f"Anyone can find this {THING[item.kind]} in the community library and add it to their own. "
                 "Your Discord name is shown with it. You can delete it any time.",
                 bg=BG, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=480).pack(fill="x", pady=(4, 12))
        tk.Label(box, text="DESCRIPTION (OPTIONAL, NO LINKS)", bg=BG, fg=MUTED, font=(FONT, 8, "bold"), anchor="w").pack(fill="x")
        self.desc = tk.Text(box, height=4, width=60, wrap="word", bg=FIELD, fg=TEXT, insertbackground=TEXT, relief="flat",
                            font=(FONT, 10), highlightthickness=1, highlightbackground=BORDER, padx=8, pady=6)
        self.desc.pack(fill="x", pady=(4, 12))
        self.msg = tk.Label(box, text="", bg=BG, fg=TEXT2, font=(FONT, 9), anchor="w", justify="left", wraplength=480)
        self.msg.pack(fill="x")
        self.colors = {"ok": SUCCESS, "err": DANGER, "info": TEXT2}
        row = tk.Frame(box, bg=BG)
        row.pack(fill="x", pady=(12, 0))
        self.go = Btn(row, "Publish" if session.signed_in else "Sign in with Discord and publish", self.publish, "discord", padx=20)
        self.go.pack(side="right")
        Btn(row, "Cancel", self.destroy, "ghost", bg=BG).pack(side="right", padx=(0, 8))
        self.bind("<Escape>", lambda e: self.destroy())
        self.update_idletasks()
        x = app.winfo_rootx() + (app.winfo_width() - self.winfo_reqwidth()) // 2
        y = app.winfo_rooty() + max((app.winfo_height() - self.winfo_reqheight()) // 3, 20)
        self.geometry(f"+{max(x, 0)}+{max(y, 0)}")
        self.grab_set()
        self.desc.focus_set()

    def say(self, text, kind="info"):
        self.msg.configure(text=text, fg=self.colors[kind])

    def publish(self):
        self.go.enable(False)
        if not self.session.signed_in:
            self.say("Finish signing in with Discord in your browser...")
            return self.session.sign_in(self, lambda user: self.publish(), self.failed)
        try:
            code = encode(self.item)
        except CodeError as e:
            return self.failed(CommunityError(f"Can't make a code: {e}"))
        desc = self.desc.get("1.0", "end").strip()
        self.say("Publishing...")
        in_background(self, lambda: self.session.api.publish(code, desc), self.published, self.failed)

    def published(self, post):
        self.app.say(f"Published \u201c{post['name']}\u201d to the community library.", "ok")
        self.destroy()

    def failed(self, e):
        if not self.winfo_exists():
            return
        self.say(str(e), "err")
        self.go.enable(True)


class CommunityWindow(tk.Toplevel):
    def __init__(self, app, session):
        t = theme
        BG, BORDER, FONT, HEADER, MUTED, SELECT = t.BG, t.BORDER, t.FONT, t.HEADER, t.MUTED, t.SELECT
        SURFACE, SURFACE2, TEXT, TEXT2, Btn, HintEntry = t.SURFACE, t.SURFACE2, t.TEXT, t.TEXT2, t.Btn, t.HintEntry
        DANGER, SUCCESS, WARN, DISCORD = t.DANGER, t.SUCCESS, t.WARN, t.DISCORD
        super().__init__(app, bg=BG)
        self.app, self.session = app, session
        self.C = dict(BG=BG, SURFACE=SURFACE, SURFACE2=SURFACE2, SELECT=SELECT, TEXT=TEXT, TEXT2=TEXT2, MUTED=MUTED, FONT=FONT,
                      DANGER=DANGER, SUCCESS=SUCCESS, WARN=WARN)
        self.title("Community library - Outfit & Body Manager")
        self.geometry("1060x700")
        self.minsize(900, 560)
        self.kind = None
        self.mode = "browse"  # browse, mine, reports
        self.page = 1
        self.posts = {}
        self.cur = None
        self.busy = False

        bar = tk.Frame(self, bg=HEADER)
        bar.pack(fill="x")
        tk.Frame(bar, bg=DISCORD, width=4).pack(side="left", fill="y")
        tk.Label(bar, text="Community library", bg=HEADER, fg=TEXT, font=(FONT, 14, "bold")).pack(side="left", padx=16, pady=12)
        self.who_label = tk.Label(bar, text="", bg=HEADER, fg=TEXT2, font=(FONT, 9))
        self.sign_btn = Btn(bar, "Sign in with Discord", self.sign_toggle, "discord", padx=14)
        self.sign_btn.pack(side="right", padx=16)
        self.who_label.pack(side="right")

        filt = tk.Frame(self, bg=BG)
        filt.pack(fill="x", padx=18, pady=(14, 8))
        self.kind_btns = {}
        for label, k in FILTERS:
            b = tk.Label(filt, text=label, bg=SURFACE2, fg=MUTED, font=(FONT, 9, "bold"), padx=12, pady=6, cursor="hand2")
            b.pack(side="left", padx=(0, 6))
            b.bind("<Button-1>", lambda e, k=k: self.set_kind(k))
            self.kind_btns[k] = b
        self.who = ttk.Combobox(filt, values=["Anyone", "Jason", "Lucia"], state="readonly", width=9, font=(FONT, 9))
        self.who.current(0)
        self.who.pack(side="left", padx=(8, 0))
        self.who.bind("<<ComboboxSelected>>", lambda e: self.reload())
        self.sort = ttk.Combobox(filt, values=["Newest", "Popular"], state="readonly", width=9, font=(FONT, 9))
        self.sort.current(0)
        self.sort.pack(side="left", padx=(8, 0))
        self.sort.bind("<<ComboboxSelected>>", lambda e: self.reload())
        self.search = HintEntry(filt, "Search names, descriptions and people")
        self.search.pack(side="left", fill="x", expand=True, padx=(8, 0), ipady=5)
        self.search.bind("<Return>", lambda e: self.reload())
        Btn(filt, "Search", self.reload, "secondary").pack(side="left", padx=(8, 0))
        self.mine_btn = Btn(filt, "My posts", lambda: self.set_mode("mine" if self.mode != "mine" else "browse"), "ghost", bg=BG)
        self.mine_btn.pack(side="left", padx=(8, 0))
        self.reports_btn = Btn(filt, "Reports", lambda: self.set_mode("reports" if self.mode != "reports" else "browse"), "warn")

        main = tk.Frame(self, bg=BG)
        main.pack(fill="both", expand=True, padx=18, pady=(0, 8))
        main.columnconfigure(0, weight=3)
        main.columnconfigure(1, weight=2)
        main.rowconfigure(0, weight=1)
        left = tk.Frame(main, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 12))
        self.tree = ttk.Treeview(left, style="Flock.Treeview", columns=("kind", "who", "by", "dl"), show="tree headings", selectmode="browse")
        self.tree.heading("#0", text="NAME", anchor="w")
        self.tree.column("#0", width=240, anchor="w")
        for c, t, w, a in (("kind", "TYPE", 110, "w"), ("who", "FOR", 70, "w"), ("by", "BY", 130, "w"), ("dl", "ADDED", 70, "e")):
            self.tree.heading(c, text=t, anchor=a)
            self.tree.column(c, width=w, anchor=a, stretch=False)
        sb = ttk.Scrollbar(left, orient="vertical", command=self.tree.yview, style="Flock.Vertical.TScrollbar")
        self.tree.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.on_select())
        self.empty = tk.Label(left, text="", bg=SURFACE, fg=MUTED, font=(FONT, 10), justify="center")

        right = tk.Frame(main, bg=SURFACE, highlightthickness=1, highlightbackground=BORDER)
        right.grid(row=0, column=1, sticky="nsew")
        inner = tk.Frame(right, bg=SURFACE)
        inner.pack(fill="both", expand=True, padx=18, pady=16)
        self.d_name = tk.Label(inner, text="Select something on the left.", bg=SURFACE, fg=TEXT, font=(FONT, 15, "bold"), anchor="w",
                               justify="left", wraplength=360)
        self.d_name.pack(fill="x")
        self.d_meta = tk.Label(inner, text="", bg=SURFACE, fg=MUTED, font=(FONT, 9), anchor="w", justify="left", wraplength=360)
        self.d_meta.pack(fill="x", pady=(4, 10))
        self.d_desc = tk.Label(inner, text="", bg=SURFACE, fg=TEXT2, font=(FONT, 10), anchor="nw", justify="left", wraplength=360)
        self.d_desc.pack(fill="x")
        acts = tk.Frame(inner, bg=SURFACE)
        acts.pack(side="bottom", fill="x")
        self.add_btn = Btn(acts, "Add to my library", self.add_to_library, "primary", padx=18)
        self.report_btn = Btn(acts, "Report", self.report, "secondary")
        self.delete_btn = Btn(acts, "Delete", self.delete, "danger")
        self.restore_btn = Btn(acts, "Restore", self.restore, "secondary")
        self.ban_btn = Btn(acts, "Ban the author", self.ban, "danger")

        foot = tk.Frame(self, bg=HEADER)
        foot.pack(fill="x")
        self.status = tk.Label(foot, text="", bg=HEADER, fg=TEXT2, font=(FONT, 9), anchor="w", padx=18, pady=8)
        self.status.pack(side="left", fill="x", expand=True)
        self.more_btn = Btn(foot, "Load more", self.load_more, "ghost", bg=HEADER)

        self.bind("<Escape>", lambda e: self.destroy())
        self.paint_kind()
        self.show(None)
        if not session.configured:
            self.say("The community library isn't set up in this version of the app yet.", "WARN")
            self.sign_btn.enable(False)
            return
        session.check(self, self.signed)
        self.reload()

    # ---- state ----
    def say(self, text, color="TEXT2"):
        if self.winfo_exists():
            self.status.configure(text=text, fg=self.C[color])

    def signed(self, user):
        if not self.winfo_exists():
            return
        if user:
            self.who_label.configure(text=f"Signed in as {user['name']}" + ("  (admin)" if user.get("admin") else ""))
            self.sign_btn.configure(text="Sign out")
            if user.get("admin"):
                self.reports_btn.pack(side="left", padx=(8, 0))
        else:
            self.who_label.configure(text="Browse freely. Sign in to publish.")
            self.sign_btn.configure(text="Sign in with Discord")
            self.reports_btn.pack_forget()
            if self.mode != "browse":
                self.set_mode("browse")
        self.sign_btn.enable(True)

    def sign_toggle(self):
        self.sign_btn.enable(False)
        if self.session.signed_in:
            return self.session.sign_out(self, lambda: (self.signed(None), self.say("Signed out.")))
        self.say("Finish signing in with Discord in your browser...")
        self.session.sign_in(self, lambda u: (self.signed(u), self.say(f"Signed in as {u['name']}.", "SUCCESS")),
                             lambda e: (self.signed(None), self.say(str(e), "DANGER")))

    def paint_kind(self):
        for k, b in self.kind_btns.items():
            sel = k == self.kind
            b.configure(bg=self.C["SELECT"] if sel else self.C["SURFACE2"], fg=self.C["TEXT"] if sel else self.C["MUTED"])

    def set_kind(self, k):
        self.kind = k
        self.paint_kind()
        self.reload()

    def set_mode(self, mode):
        self.mode = mode
        self.mine_btn.configure(text="All posts" if mode == "mine" else "My posts")
        self.reports_btn.configure(text="All posts" if mode == "reports" else "Reports")
        self.reload()

    # ---- the list ----
    def reload(self):
        self.page = 1
        self.fetch(replace=True)

    def load_more(self):
        self.page += 1
        self.fetch(replace=False)

    def fetch(self, replace):
        if self.busy or not self.session.configured:
            return
        self.busy = True
        self.say("Loading...")
        who = {"Jason": "jason", "Lucia": "lucia"}.get(self.who.get())
        sort = "popular" if self.sort.get() == "Popular" else "new"
        api, mode, kind, q, page = self.session.api, self.mode, self.kind, self.search.value(), self.page

        def work():
            if mode == "mine":
                return {"posts": [p for p in api.my_posts() if not kind or p["kind"] == kind], "more": False}
            if mode == "reports":
                return {"posts": api.admin_reports(), "more": False}
            return api.browse(kind=kind, who=who, q=q, sort=sort, page=page)

        def done(out):
            self.busy = False
            self.fill(out["posts"], replace)
            if out.get("more"):
                self.more_btn.pack(side="right", padx=12)
            else:
                self.more_btn.pack_forget()
            n = len(self.posts)
            self.say({"mine": f"Your posts: {n}.", "reports": f"Reported posts: {n}."}.get(mode, f"{n} shown."))

        def failed(e):
            self.busy = False
            self.say(str(e), "DANGER")
            if e.status == 401:
                self.signed(None)
        in_background(self, work, done, failed)

    def fill(self, posts, replace):
        if replace:
            self.tree.delete(*self.tree.get_children())
            self.posts = {}
        for p in posts:
            self.posts[p["id"]] = p
            tag = " (hidden)" if p.get("hidden") else ""
            extra = f"  \u2691 {p['reports']}" if "reports" in p else ""
            self.tree.insert("", "end", iid=p["id"], text="   " + p["name"] + tag + extra,
                             values=(KIND_NAME.get(p["kind"], p["kind"]), p["who"].capitalize() if p["who"] else "Anyone",
                                     p["author"]["name"], p["downloads"]))
        if self.posts:
            self.empty.place_forget()
        else:
            self.empty.configure(text={"mine": "You haven't published anything yet.\nIn the main window, select something and press Publish.",
                                       "reports": "No reports."}.get(self.mode, "Nothing here yet."))
            self.empty.place(relx=0.5, rely=0.5, anchor="center")
        if replace:
            self.show(None)

    def on_select(self):
        sel = self.tree.selection()
        self.show(self.posts.get(sel[0]) if sel else None)

    def show(self, p):
        self.cur = p
        for b in (self.add_btn, self.report_btn, self.delete_btn, self.restore_btn, self.ban_btn):
            b.pack_forget()
        if not p:
            self.d_name.configure(text="Select something on the left.")
            self.d_meta.configure(text="")
            self.d_desc.configure(text="")
            return
        when = time.strftime("%b %d, %Y", time.localtime(p["created"])) if p.get("created") else ""
        meta = [KIND_NAME.get(p["kind"], p["kind"]), p["who"].capitalize() if p["who"] else "for anyone", f"by {p['author']['name']}"]
        if p.get("pieces"):
            meta.append(f"{p['pieces']} pieces")
        if when:
            meta.append(when)
        meta.append(f"added {p['downloads']} times")
        if "reports" in p:
            meta.append(f"{p['reports']} report(s): {p.get('reasons') or 'no reason given'}")
        self.d_name.configure(text=p["name"])
        self.d_meta.configure(text="   \u2022   ".join(meta))
        self.d_desc.configure(text=p.get("description") or "")
        user = self.session.user
        self.add_btn.pack(side="left")
        if user and not p.get("mine"):
            self.report_btn.pack(side="left", padx=(8, 0))
        if user and (p.get("mine") or user.get("admin")):
            self.delete_btn.pack(side="left", padx=(8, 0))
        if user and user.get("admin") and self.mode == "reports":
            self.restore_btn.pack(side="left", padx=(8, 0))
            self.ban_btn.pack(side="left", padx=(8, 0))

    # ---- actions ----
    def add_to_library(self):
        p = self.cur
        if not p or not self.app.need_lib():
            return
        self.say(f"Getting \u201c{p['name']}\u201d...")

        def done(full):
            try:
                item = decode(full["code"])
            except CodeError as e:
                return self.say(f"That one can't be added: {e}", "DANGER")
            same = self.app.lib.find_same(item)
            if same:
                return self.say(f"You already have this as \u201c{same.name}\u201d.", "WARN")
            try:
                item = self.app.lib.add(item)
            except (CodeError, OSError) as e:
                return self.say(f"Couldn't save it: {e}", "DANGER")
            self.app.kind = item.kind
            self.app.refresh(select_file=item.file)
            self.say(f"Added \u201c{item.name}\u201d to your library. It's in the game's menu straight away.", "SUCCESS")
        in_background(self, lambda: self.session.api.get(p["id"]), done, lambda e: self.say(str(e), "DANGER"))

    def report(self):
        ask_text = theme.ask_text
        p = self.cur
        if not p:
            return
        reason = ask_text(self, "Report", f"What's wrong with \u201c{p['name']}\u201d? (no links)")
        if reason is None:
            return
        in_background(self, lambda: self.session.api.report(p["id"], reason),
                      lambda _: self.say("Reported. Thanks: admins look at every report.", "SUCCESS"), lambda e: self.say(str(e), "DANGER"))

    def delete(self):
        p = self.cur
        if not p or not messagebox.askyesno("Delete", f"Delete \u201c{p['name']}\u201d from the community library?\n\n"
                                            "Copies people already added stay in their libraries.", parent=self):
            return
        in_background(self, lambda: self.session.api.delete(p["id"]), lambda _: (self.reload(), self.say("Deleted.", "SUCCESS")),
                      lambda e: self.say(str(e), "DANGER"))

    def restore(self):
        p = self.cur
        if p:
            in_background(self, lambda: self.session.api.admin_restore(p["id"]),
                          lambda _: (self.reload(), self.say("Restored: it's listed again and its reports are cleared.", "SUCCESS")),
                          lambda e: self.say(str(e), "DANGER"))

    def ban(self):
        p = self.cur
        if not p or not messagebox.askyesno("Ban", f"Ban {p['author']['name']}?\n\nThey're signed out, can't sign in again, and "
                                             "none of their posts are listed.", parent=self):
            return
        in_background(self, lambda: self.session.api.admin_ban(p["author"]["id"]),
                      lambda _: (self.reload(), self.say(f"{p['author']['name']} is banned.", "SUCCESS")), lambda e: self.say(str(e), "DANGER"))
