"""
announce_discord.py - posts a GitHub release in the project's Discord updates channel, with its link and notes.

It pings one role at most: DISCORD_PING_ROLE names it (Nate, 1.3.2: "ping @updates", the reaction role he uses for updates);
the bot finds it by name in the channel's server, and allowed_mentions lets only that role through, never @everyone,
@here, another role or a user, even if the notes contain one. When the role isn't found, nothing is posted (the log says
so). DISCORD_PREFER_CHANNEL: a word in a channel's name ("changelog"); when exactly one text channel of that server has
it, the post goes there, otherwise to DISCORD_CHANNEL_ID.
1.4.0: a release with a post of its own, docs/discord/<tag>.md, gets that instead: its parts (split at "<!-- next message -->")
as plain messages in order, headings at Discord's own sizes. The role is pinged once, in the first. A part the bot has up in
the channel's last 50 messages already isn't posted again, so running it a second time posts only what's missing. A person in
POST_NAMES is tagged when the server has exactly that user name, and nobody else is.
The bot token comes from the DISCORD_BOT_TOKEN environment variable (a GitHub Actions secret); without it this does
nothing and says so. The bot needs View Channel, Send Messages and Embed Links in that channel.

  python scripts/announce_discord.py v1.0.0          (GITHUB_REPOSITORY, GH_TOKEN, DISCORD_CHANNEL_ID from the environment)
  python scripts/announce_discord.py --test          (checks the message it builds; no network)
  python scripts/announce_discord.py v1.0.0 --check  (looks up the channel, the role and the names, and posts nothing)
"""
import contextlib
import io
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

API = "https://discord.com/api/v10"
DEFAULT_CHANNEL = "1583828011495456849"
COLOR = 0x5B8CFF
POSTS = Path(__file__).resolve().parent.parent / "docs" / "discord"
NEXT = "<!-- next message -->"
POST_NAMES = ("hannamalviafx",)  # who a post may tag, by their Discord user name
LIMIT = 2000                     # Discord's own, a message


def post_parts(tag, folder=POSTS):
    """The release's own post, a list of messages, or [] when it has none."""
    f = Path(folder) / f"{tag}.md"
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag) or not f.is_file():
        return []
    return [p.strip() for p in f.read_text(encoding="utf-8").replace("\r", "").split(NEXT) if p.strip()]


def pick_user(members, name):
    """The id of the one person whose user name is `name` (a nickname can be anybody's, so it doesn't count), or None."""
    hits = {str(m["user"]["id"]) for m in members
            if isinstance(m.get("user"), dict) and m["user"].get("username") == name and not m["user"].get("bot")}
    return hits.pop() if len(hits) == 1 else None


def post_messages(parts, role_id=None, users=None):
    """The messages to send for a post, in order. users: {name: id} of those to tag."""
    out = []
    for i, text in enumerate(parts):
        allowed = {"parse": []}
        for name, uid in (users or {}).items():
            tagged = re.sub(rf"@{re.escape(name)}(?![\w.])", f"<@{uid}>", text)
            if tagged != text:
                text = tagged
                allowed.setdefault("users", []).append(str(uid))
        if i == 0 and role_id:
            text = f"<@&{role_id}>\n{text}"
            allowed["roles"] = [str(role_id)]
        if len(text) > LIMIT:
            raise ValueError(f"message {i + 1} is {len(text)} characters: Discord takes {LIMIT}")
        out.append({"content": text, "allowed_mentions": allowed})
    return out


def plain(text, users=None):
    """A message without its tags, to tell whether it's up already."""
    text = re.sub(r"^<@&\d+>\s*", "", (text or "").replace("\r", "").strip())
    for name, uid in (users or {}).items():
        text = re.sub(rf"<@!?{uid}>", f"@{name}", text)
    return text.strip()


def missing(messages, recent, me, users=None):
    """Those of the messages the bot itself (id `me`) hasn't got among the channel's recent ones."""
    up = {plain(m.get("content"), users) for m in recent if str((m.get("author") or {}).get("id")) == str(me)}
    return [m for m in messages if plain(m["content"], users) not in up]


def clean_notes(body, limit=3800):
    """GitHub's release notes as Discord shows them: headings to bold, no HTML comments, cut to fit an embed."""
    body = (body or "").split("<!-- discord-end -->")[0]  # 1.3.5: the post stops here (older versions' notes stay on GitHub)
    text = re.sub(r"<!--.*?-->", "", body, flags=re.S)
    lines = []
    for line in text.replace("\r", "").split("\n"):
        m = re.match(r"^#{1,6}\s+(.*)", line)
        lines.append(f"**{m.group(1).strip()}**" if m else line.rstrip())
    text = re.sub(r"\n{3,}", "\n\n", "\n".join(lines)).strip()
    if len(text) > limit:
        text = text[:limit].rsplit("\n", 1)[0].rstrip() + "\n\u2026"
    return text


def build_message(release, repo, role_id=None):
    """The Discord message for a release (GitHub's API JSON)."""
    tag = release.get("tag_name", "")
    version = tag[1:] if tag.startswith("v") else tag
    url = release.get("html_url") or f"https://github.com/{repo}/releases/tag/{tag}"
    files = [a.get("name", "") for a in release.get("assets") or []]
    setup = next((n for n in files if n.endswith("-Setup.exe")), "")
    embed = {
        "title": f"Outfit & Body Manager {version} is out",
        "url": url,
        "description": clean_notes(release.get("body", "")),
        "color": COLOR,
        "footer": {"text": f"Download {setup} from the release page" if setup else "Download it from the release page"},
    }
    if release.get("published_at"):
        embed["timestamp"] = release["published_at"]
    content = f"**Outfit & Body Manager {version}** is out: {url}"
    allowed = {"parse": []}  # nobody but the one role below
    if role_id:
        content = f"<@&{role_id}> " + content
        allowed["roles"] = [str(role_id)]
    return {"content": content, "embeds": [embed], "allowed_mentions": allowed}


def pick_role(roles, name):
    """The role called `name` (case and a leading @ ignored), or None."""
    want = name.strip().lstrip("@").strip().lower()
    hits = [r for r in roles if str(r.get("name", "")).strip().lstrip("@").strip().lower() == want]
    return hits[0] if len(hits) == 1 else None


def pick_channel(channels, word):
    """The one text or announcement channel whose name has `word`, or None."""
    hits = [c for c in channels if c.get("type") in (0, 5) and word.lower() in str(c.get("name", "")).lower()]
    return hits[0] if len(hits) == 1 else None


def http(method, url, headers, data=None):
    req = urllib.request.Request(url, method=method, headers=headers,
                                 data=json.dumps(data).encode("utf-8") if data is not None else None)
    with urllib.request.urlopen(req, timeout=20) as r:
        return json.loads(r.read().decode("utf-8") or "{}")


def send(channel, headers, msg):
    """One message; waits once when Discord asks to slow down."""
    try:
        return http("POST", f"{API}/channels/{channel}/messages", headers, msg)
    except urllib.error.HTTPError as e:
        if e.code != 429:
            raise
        time.sleep(min(30.0, float(json.loads(e.read().decode("utf-8") or "{}").get("retry_after", 5)) + 0.5))
        return http("POST", f"{API}/channels/{channel}/messages", headers, msg)


def main(argv):
    if "--test" in argv:
        return self_test()
    check = "--check" in argv
    argv = [a for a in argv if a != "--check"]
    token = os.environ.get("DISCORD_BOT_TOKEN", "").strip()
    if not token:
        print("::notice::DISCORD_BOT_TOKEN isn't set, so the release wasn't posted in Discord.")
        return 0
    tag = argv[1] if len(argv) > 1 else ""
    repo = os.environ["GITHUB_REPOSITORY"]
    channel = os.environ.get("DISCORD_CHANNEL_ID", "").strip() or DEFAULT_CHANNEL
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag) or not re.fullmatch(r"\d{15,22}", channel):
        print(f"::error::Bad tag or channel id: {tag!r} {channel!r}")
        return 1
    gh = {"Accept": "application/vnd.github+json", "User-Agent": "outfit-body-manager-release"}
    if os.environ.get("GH_TOKEN"):
        gh["Authorization"] = "Bearer " + os.environ["GH_TOKEN"]
    parts = post_parts(tag)
    release = {}
    if not check:
        release = http("GET", f"https://api.github.com/repos/{repo}/releases/tags/{tag}", gh)
        if release.get("draft") or release.get("prerelease"):
            print(f"{tag} is a draft or pre-release: not posted.")
            return 0
    headers = {"Authorization": "Bot " + token, "Content-Type": "application/json",
               "User-Agent": f"DiscordBot (https://github.com/{repo}, 1.0)"}
    role_name = os.environ.get("DISCORD_PING_ROLE", "").strip()
    prefer = os.environ.get("DISCORD_PREFER_CHANNEL", "").strip()
    role_id = guild = None
    if role_name or prefer or parts:
        try:
            ch = http("GET", f"{API}/channels/{channel}", headers)
            guild = ch.get("guild_id")
            print(f"Default channel: #{ch.get('name')} ({channel}) in server {guild}")
            if prefer and guild:
                found = pick_channel(http("GET", f"{API}/guilds/{guild}/channels", headers), prefer)
                if found:
                    channel = str(found["id"])
                    print(f"Posting in #{found.get('name')} ({channel}), the channel named for {prefer!r}")
                else:
                    print(f"No single channel named for {prefer!r}: posting in #{ch.get('name')}")
            if role_name:
                role = pick_role(http("GET", f"{API}/guilds/{guild}/roles", headers) if guild else [], role_name)
                if not role:
                    print(f"::error::No role called {role_name!r} in the server: nothing posted. Post again with Run workflow once it's there.")
                    return 1
                role_id = str(role["id"])
                print(f"Pinging @{role.get('name')} ({role_id}); mentionable by everyone: {role.get('mentionable')} "
                      "(if not, the bot needs Mention All Roles for the ping to reach people)")
        except urllib.error.HTTPError as e:
            print(f"::error::Discord said {e.code} looking up the server: {e.read().decode('utf-8', 'replace')[:300]}: nothing posted")
            return 1
    if parts or check:
        return post(tag, parts, channel, guild, role_id, headers, check)
    msg = build_message(release, repo, role_id)
    try:
        sent = http("POST", f"{API}/channels/{channel}/messages", headers, msg)
    except urllib.error.HTTPError as e:
        detail = e.read().decode("utf-8", "replace")[:300]
        print(f"::error::Discord said {e.code}: {detail}  (the bot needs View Channel, Send Messages and Embed Links "
              f"in channel {channel})")
        return 1
    print(f"Posted {tag} in Discord channel {channel} (message {sent.get('id')}).")
    return 0


def post(tag, parts, channel, guild, role_id, headers, check):
    """The release's own post: what isn't up yet, in order. check: only says what it would do."""
    users = {}
    for name in POST_NAMES:
        if guild and any(f"@{name}" in p for p in parts):
            try:
                found = http("GET", f"{API}/guilds/{guild}/members/search?limit=20&query={urllib.parse.quote(name)}", headers)
                uid = pick_user(found if isinstance(found, list) else [], name)
            except urllib.error.HTTPError as e:
                print(f"Discord said {e.code} looking up @{name}")
                uid = None
            if uid:
                users[name] = uid
            print(f"@{name}: {'tagged' if uid else 'not found, so it stays plain text'}")
    todo = messages = post_messages(parts, role_id, users)
    try:
        # read first: without it a second run could put everything up twice
        me = http("GET", f"{API}/users/@me", headers)["id"]
        todo = missing(messages, http("GET", f"{API}/channels/{channel}/messages?limit=50", headers), me, users)
        print(f"{tag}: {len(messages)} messages, {len(messages) - len(todo)} up already, {len(todo)} to post")
        if check:
            print("Only a check: nothing posted.")
            return 0
        for i, msg in enumerate(todo):
            if i:
                time.sleep(1.5)
            sent = send(channel, headers, msg)
            print(f"Posted message {messages.index(msg) + 1} of {len(messages)} ({sent.get('id')}).")
    except urllib.error.HTTPError as e:
        print(f"::error::Discord said {e.code}: {e.read().decode('utf-8', 'replace')[:300]}  (the bot needs View Channel, Read "
              "Message History and Send Messages there. Run it again: what's up already isn't posted twice)")
        return 1
    return 0


def self_test():
    assert clean_notes("New\n<!-- discord-end -->\nOld") == "New"
    rel = {"tag_name": "v1.2.3", "html_url": "https://github.com/o/r/releases/tag/v1.2.3", "published_at": "2026-12-19T12:00:00Z",
           "body": "<!-- hidden -->\n## What's new\n- @everyone look\n\n\n\n- <@&123> fixed\n" + "x" * 5000,
           "assets": [{"name": "OutfitBodyManager-1.2.3-Setup.exe"}]}
    m = build_message(rel, "o/r")
    assert m["allowed_mentions"] == {"parse": []}
    e = m["embeds"][0]
    assert e["title"] == "Outfit & Body Manager 1.2.3 is out" and e["url"] == rel["html_url"]
    assert "hidden" not in e["description"] and e["description"].startswith("**What's new**")
    assert "\n\n\n" not in e["description"] and len(e["description"]) <= 3802
    assert "OutfitBodyManager-1.2.3-Setup.exe" in e["footer"]["text"]
    assert rel["html_url"] in m["content"] and len(m["content"]) < 2000
    m3 = build_message(rel, "o/r", "555")
    assert m3["content"].startswith("<@&555> ") and m3["allowed_mentions"] == {"parse": [], "roles": ["555"]}
    assert pick_role([{"id": 1, "name": "Updates"}, {"id": 2, "name": "news"}], "@updates")["id"] == 1
    assert pick_role([{"id": 1, "name": "x"}], "updates") is None
    assert pick_channel([{"id": 9, "type": 0, "name": "📜changelog"}, {"id": 8, "type": 2, "name": "changelog-voice"}], "changelog")["id"] == 9
    assert pick_channel([{"id": 9, "type": 0, "name": "general"}], "changelog") is None
    m2 = build_message({"tag_name": "v2.0.0", "body": ""}, "o/r")
    assert m2["embeds"][0]["url"] == "https://github.com/o/r/releases/tag/v2.0.0" and m2["embeds"][0]["description"] == ""
    for f in sorted(POSTS.glob("v*.md")):  # every post kept here fits, and pings nobody it shouldn't
        own = post_parts(f.stem)
        built = post_messages(own, "9" * 20, {n: "8" * 20 for n in POST_NAMES})
        assert own and len(built) == len(own), f.name
        assert [m["allowed_mentions"].get("roles") for m in built] == [["9" * 20]] + [None] * (len(own) - 1), f.name
        assert all(m["allowed_mentions"]["parse"] == [] and "@everyone" not in m["content"] and "@here" not in m["content"] for m in built)
        assert not any(m["content"].startswith("<!--") or NEXT in m["content"] for m in built)
    own = post_parts("v1.4.0")
    assert len(own) == 4 and own[3].split("\n")[-3].startswith("# ") and own[3].split("\n")[-2].startswith("## ")
    people = [{"user": {"id": "71", "username": "hannamalviafx"}}, {"nick": "hannamalviafx", "user": {"id": "72", "username": "someone"}},
              {"user": {"id": "73", "username": "hannamalviafx2"}}]
    assert pick_user(people, "hannamalviafx") == "71" and pick_user(people[1:], "hannamalviafx") is None
    ms = post_messages(own, "555", {"hannamalviafx": "71"})
    assert ms[0]["content"].startswith("<@&555>\n**Outfit") and "I, <@71>, have" in ms[0]["content"]
    assert ms[0]["allowed_mentions"] == {"parse": [], "users": ["71"], "roles": ["555"]}
    assert all(m["allowed_mentions"] == {"parse": []} for m in ms[1:])
    assert "I, @hannamalviafx, have" in post_messages(own)[0]["content"]  # not found: plain text
    up = [{"author": {"id": "1"}, "content": m["content"]} for m in ms]
    tag = {"hannamalviafx": "71"}
    assert missing(ms, [], "1", tag) == ms and missing(ms, up, "1", tag) == [] and missing(ms, up[:2], "1", tag) == ms[2:]
    assert missing(ms, up, "2", tag) == ms  # somebody else's copy doesn't count
    assert missing(post_messages(own, "555"), up, "1", tag) == []
    try:
        post_messages(["x" * 1995], "555")
        raise SystemExit("too long and not noticed")
    except ValueError:
        pass
    assert post_parts("v0.0.1") == [] and post_parts("../v1.4.0") == []
    with contextlib.redirect_stdout(io.StringIO()):  # its lines read like a real run's in the log
        fake_run()
    print("announce tests passed")
    return 0


def fake_run():
    """main() against a stand-in Discord: a check posts nothing; a release posts all four in order; a run cut short is finished
    by the next; one more posts nothing; a draft never."""
    global http
    real, sleep, env = http, time.sleep, dict(os.environ)
    wall, calls, state = [], [], {"draft": False, "break_at": None}

    def stand_in(method, url, headers, data=None):
        calls.append((method, url))
        if "api.github.com" in url:
            return {"tag_name": "v1.4.0", "draft": state["draft"]}
        if url.endswith("/users/@me"):
            return {"id": "1"}
        if "/members/search" in url:
            return [{"user": {"id": "71", "username": "hannamalviafx"}}]
        if url.endswith("/roles"):
            return [{"id": "555", "name": "updates"}]
        if url.endswith("/guilds/2/channels"):
            return [{"id": "3" * 18, "type": 0, "name": "changelog"}]
        if method == "GET" and "/messages" in url:
            return list(reversed(wall))
        if method == "POST":
            assert url.endswith("/channels/" + "3" * 18 + "/messages")
            if len(wall) == state["break_at"]:
                raise urllib.error.HTTPError(url, 500, "down", None, io.BytesIO(b"down"))
            wall.append({"id": str(len(wall)), "author": {"id": "1"}, "content": data["content"], "to": data["allowed_mentions"]})
            return wall[-1]
        return {"guild_id": "2", "name": "updates"}
    try:
        http, time.sleep = stand_in, lambda s: None
        os.environ.update(DISCORD_BOT_TOKEN="t", GITHUB_REPOSITORY="o/r", DISCORD_CHANNEL_ID="1" * 18, DISCORD_PING_ROLE="updates",
                          DISCORD_PREFER_CHANNEL="changelog")
        assert main(["x", "v1.4.0", "--check"]) == 0 and not wall and all(m == "GET" for m, _ in calls)
        state["draft"] = True
        assert main(["x", "v1.4.0"]) == 0 and not wall
        state.update(draft=False, break_at=2)
        assert main(["x", "v1.4.0"]) == 1 and len(wall) == 2
        state["break_at"] = None
        assert main(["x", "v1.4.0"]) == 0 and main(["x", "v1.4.0"]) == 0
        assert [plain(m["content"], {"hannamalviafx": "71"}) for m in wall] == post_parts("v1.4.0")
        assert sum("roles" in m["to"] for m in wall) == 1 and "roles" in wall[0]["to"]
    finally:
        http, time.sleep = real, sleep
        os.environ.clear()
        os.environ.update(env)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
