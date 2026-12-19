"""
End-to-end test of the community library: the real server code (server/src, through server/test/serve.mjs, with a
test database and a fake Discord) and this app's client (community.py) and codes (omcore.py).
Needs Node 22. Run: python app/test_community.py
"""
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from community import Community, CommunityError  # noqa: E402
from omcore import BODIES, BOTH, OUTFITS, Item, Library, decode, encode  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):
        return None


def location(url):
    opener = urllib.request.build_opener(NoRedirect)
    try:
        opener.open(url)
    except urllib.error.HTTPError as e:
        if e.code in (301, 302, 303, 307):
            return e.headers["Location"]
        raise
    raise AssertionError(f"no redirect from {url}")


def browser_for(base, discord_user):
    """Plays the browser and Discord: login -> Discord (approve as discord_user) -> callback -> the app's listener."""
    def open_url(url):
        auth = location(url)
        assert auth.startswith("https://discord.com/oauth2/authorize?"), auth
        state = urllib.parse.parse_qs(urllib.parse.urlparse(auth).query)["state"][0]
        back = location(f"{base}/auth/callback?code=code-{discord_user}&state={state}")
        assert back.startswith("http://127.0.0.1:"), back
        try:
            urllib.request.urlopen(back).read()
        except urllib.error.HTTPError:
            pass  # an error page: the app has the error
    return open_url


def main():
    srv = subprocess.Popen(["node", "--no-warnings", str(ROOT / "server" / "test" / "serve.mjs")], stdout=subprocess.PIPE, text=True)
    try:
        line = srv.stdout.readline().split()
        assert line and line[0] == "listening", line
        base = f"http://127.0.0.1:{line[1]}"

        c = Community(base)
        try:
            c.publish("x")
            raise AssertionError("published without signing in")
        except CommunityError as e:
            assert e.code == "sign_in"
        try:
            Community(base).sign_in(open_url=browser_for(base, "50005"), timeout=10)
            raise AssertionError("an outsider signed in")
        except CommunityError as e:
            assert e.code == "not_member" and "Discord server" in str(e)
        token = c.sign_in(open_url=browser_for(base, "20002"), timeout=10)
        assert len(token) == 64 and c.me()["name"] == "Sam"

        outfit = Item(kind=OUTFITS, name="Beach Day", who="lucia", outfit="12510F45,live:5FBE6413")
        body = Item(kind=BODIES, name="Athletic", who="lucia", shape={"body": {"hip_width": -40}, "size": 105})
        both = Item(kind=BOTH, name="Beach Look", who="lucia", outfit="12510F45", shape={"body": {"belly": 20}, "size": 100})
        posted = [c.publish(encode(i), "made in the app") for i in (outfit, body, both)]
        assert [p["kind"] for p in posted] == ["outfits", "bodies", "both"]
        try:
            c.publish(encode(Item(kind=OUTFITS, name="Copy", who="lucia", outfit="live:5FBE6413,12510F45")))
            raise AssertionError("the same outfit was published twice")
        except CommunityError as e:
            assert e.status == 409 and "Beach Day" in str(e)

        anyone = Community(base)
        listed = anyone.browse()
        assert [p["name"] for p in listed["posts"]] == ["Beach Look", "Athletic", "Beach Day"], listed
        assert [p["name"] for p in anyone.browse(kind="both")["posts"]] == ["Beach Look"]
        got = anyone.get(posted[2]["id"])
        item = decode(got["code"])
        assert item.kind == BOTH and item.shape["body"]["belly"] == 20
        with tempfile.TemporaryDirectory() as tmp:
            lib = Library(Path(tmp))
            lib.add(item)
            assert [i.name for i in lib.items(BOTH)] == ["Beach Look"]

        nate = Community(base)
        nate.sign_in(open_url=browser_for(base, "10001"), timeout=10)
        nate.report(posted[0]["id"], "test report")
        c.delete(posted[0]["id"])
        assert [p["name"] for p in c.my_posts()] == ["Beach Look", "Athletic"]
        c.sign_out()
        try:
            c.me()
            raise AssertionError("still signed in")
        except CommunityError as e:
            assert e.code == "sign_in"
        print("community: all tests passed")
    finally:
        srv.terminate()
        srv.wait(5)


if __name__ == "__main__":
    main()
