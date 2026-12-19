"""
community.py - Outfit & Body Manager: the client for the community library (server/ in this repository).

Browse what other players published, take a copy into your own library, and publish your own. Publishing, reporting
and deleting need a Discord sign-in; only members of the project's Discord server can sign in.

Sign-in: a one-off listener on 127.0.0.1 (a free port), and the browser opens the server's /auth/login with that port
and a random nonce. After Discord, the server sends the browser back to http://127.0.0.1:<port>/callback with the same
nonce and a token. The token is kept in the app's config.json and sent as "Authorization: Bearer <token>".

Standard library only. No GUI code in here.
"""
import http.server
import json
import secrets
import threading
import urllib.error
import urllib.parse
import urllib.request
import webbrowser

USER_AGENT = "OutfitBodyManager-app"
KIND_PARAM = {"outfits": "outfits", "bodies": "bodies", "both": "both"}
SIGN_IN_ERRORS = {
    "not_member": "Only members of our Discord server can publish. Join it, then sign in again.",
    "banned": "This Discord account can't publish here any more.",
    "cancelled": "Sign-in was cancelled.",
    "discord": "Discord didn't answer the sign-in. Try again in a minute.",
}


class CommunityError(Exception):
    def __init__(self, message, status=0, code=""):
        super().__init__(message)
        self.status, self.code = status, code


class Community:
    def __init__(self, base_url, token="", timeout=15):
        self.base = (base_url or "").strip().rstrip("/")
        self.token = token or ""
        self.timeout = timeout

    @property
    def configured(self):
        return self.base.startswith("https://") or self.base.startswith("http://127.0.0.1")

    # ---- requests ----
    def _call(self, method, path, params=None, body=None, auth=False):
        if not self.configured:
            raise CommunityError("The community library isn't set up in this version of the app yet.")
        url = self.base + path + ("?" + urllib.parse.urlencode({k: v for k, v in (params or {}).items() if v not in (None, "")}) if params else "")
        data = json.dumps(body).encode("utf-8") if body is not None else None
        req = urllib.request.Request(url, data=data, method=method, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
        if data is not None:
            req.add_header("Content-Type", "application/json")
        if self.token:
            req.add_header("Authorization", f"Bearer {self.token}")
        elif auth:
            raise CommunityError("Sign in with Discord first.", 401, "sign_in")
        try:
            with urllib.request.urlopen(req, timeout=self.timeout) as r:
                return json.loads(r.read().decode("utf-8") or "{}")
        except urllib.error.HTTPError as e:
            try:
                d = json.loads(e.read().decode("utf-8"))
            except (ValueError, OSError):
                d = {}
            if e.code == 401 and self.token:
                self.token = ""  # expired or signed out on the server
            raise CommunityError(d.get("message") or f"The server said no ({e.code}).", e.code, d.get("error", ""))
        except (urllib.error.URLError, OSError, ValueError) as e:
            raise CommunityError(f"Couldn't reach the community library: {getattr(e, 'reason', e)}")

    def browse(self, kind=None, who=None, q="", sort="new", page=1):
        """-> {"posts": [...], "more": bool, "page": n}. Each post: id, kind, name, who, description, pieces, created,
        downloads, author {id, name, avatar}, mine."""
        return self._call("GET", "/api/posts", {"kind": KIND_PARAM.get(kind), "who": who, "q": q.strip(), "sort": sort, "page": page})

    def get(self, post_id):
        """-> the post with its share code ("code")."""
        return self._call("GET", f"/api/posts/{post_id}")

    def publish(self, code, description="", name=None):
        body = {"code": code, "description": description}
        if name:
            body["name"] = name
        return self._call("POST", "/api/posts", body=body, auth=True)

    def delete(self, post_id):
        return self._call("DELETE", f"/api/posts/{post_id}", auth=True)

    def report(self, post_id, reason=""):
        return self._call("POST", f"/api/posts/{post_id}/report", body={"reason": reason}, auth=True)

    def me(self):
        return self._call("GET", "/api/me", auth=True)["user"]

    def my_posts(self):
        return self._call("GET", "/api/me/posts", auth=True)["posts"]

    def admin_reports(self):
        return self._call("GET", "/api/admin/reports", auth=True)["posts"]

    def admin_restore(self, post_id):
        return self._call("POST", f"/api/admin/posts/{post_id}/restore", body={}, auth=True)

    def admin_ban(self, user_id, banned=True):
        return self._call("POST", f"/api/admin/users/{user_id}/ban", body={"banned": banned}, auth=True)

    def sign_out(self):
        if self.token:
            try:
                self._call("POST", "/auth/logout", body={})
            except CommunityError:
                pass
        self.token = ""

    # ---- sign-in ----
    def sign_in(self, open_url=webbrowser.open, timeout=180):
        """Opens Discord's sign-in in the browser and waits for it. -> the token (also kept in self.token)."""
        if not self.configured:
            raise CommunityError("The community library isn't set up in this version of the app yet.")
        nonce = secrets.token_hex(16)
        got = {}
        done = threading.Event()

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                u = urllib.parse.urlparse(self.path)
                q = urllib.parse.parse_qs(u.query)
                ok = u.path == "/callback" and q.get("nonce", [""])[0] == nonce
                if ok:
                    got["token"] = q.get("token", [""])[0]
                    got["error"] = q.get("error", [""])[0]
                    done.set()
                text = ("You're signed in. You can close this tab and go back to Outfit & Body Manager."
                        if ok and got.get("token") else
                        SIGN_IN_ERRORS.get(got.get("error", ""), "Sign-in didn't finish. Go back to the app and try again."))
                page = (f"<!doctype html><meta charset='utf-8'><title>Outfit &amp; Body Manager</title><body style='font-family:Segoe UI,"
                        f"sans-serif;background:#0f1115;color:#e8ebf2;display:grid;place-items:center;height:90vh'><p>{text}</p>").encode()
                self.send_response(200 if ok else 400)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(page)))
                self.end_headers()
                self.wfile.write(page)

            def log_message(self, *a):
                pass

        srv = http.server.HTTPServer(("127.0.0.1", 0), Handler)
        port = srv.server_address[1]
        t = threading.Thread(target=srv.serve_forever, daemon=True)
        t.start()
        try:
            open_url(f"{self.base}/auth/login?{urllib.parse.urlencode({'port': port, 'nonce': nonce})}")
            if not done.wait(timeout):
                raise CommunityError("Sign-in timed out. Try again.")
        finally:
            srv.shutdown()
            srv.server_close()
        if got.get("error") or not got.get("token"):
            raise CommunityError(SIGN_IN_ERRORS.get(got.get("error", ""), "Sign-in didn't finish."), 0, got.get("error", ""))
        self.token = got["token"]
        return self.token
