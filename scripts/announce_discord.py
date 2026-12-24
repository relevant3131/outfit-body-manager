"""
announce_discord.py - posts a GitHub release in the project's Discord updates channel, with its link and notes.

It pings one role at most: DISCORD_PING_ROLE names it (Nate, 1.3.2: "ping @updates", the reaction role he uses for updates);
the bot finds it by name in the channel's server, and allowed_mentions lets only that role through, never @everyone,
@here, another role or a user, even if the notes contain one. When the role isn't found, nothing is posted (the log says
so). DISCORD_PREFER_CHANNEL: a word in a channel's name ("changelog"); when exactly one text channel of that server has
it, the post goes there, otherwise to DISCORD_CHANNEL_ID.
The bot token comes from the DISCORD_BOT_TOKEN environment variable (a GitHub Actions secret); without it this does
nothing and says so. The bot needs View Channel, Send Messages and Embed Links in that channel.

  python scripts/announce_discord.py v1.0.0          (GITHUB_REPOSITORY, GH_TOKEN, DISCORD_CHANNEL_ID from the environment)
  python scripts/announce_discord.py --test          (checks the message it builds; no network)
"""
import json
import os
import re
import sys
import urllib.error
import urllib.request

API = "https://discord.com/api/v10"
DEFAULT_CHANNEL = "1583828011495456849"
COLOR = 0x5B8CFF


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


def build_message(release, repo, role_id=None, stable=""):
    """The Discord message for a release (GitHub's API JSON). stable: the stable version's tag, when this isn't it."""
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
    other = stable[1:] if stable.startswith("v") and stable != tag else ""
    if other:
        embed["title"] = f"Outfit & Body Manager {version} is out (newer, unstable)"
        embed["footer"]["text"] += f". The stable, recommended version is {other}"
    if release.get("published_at"):
        embed["timestamp"] = release["published_at"]
    content = f"**Outfit & Body Manager {version}** is out: {url}"
    if other:
        content = f"**Outfit & Body Manager {version}** (newer, unstable) is out: {url}\nThe stable, recommended version is still **{other}**."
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


def main(argv):
    if "--test" in argv:
        return self_test()
    token = os.environ.get("DISCORD_BOT_TOKEN", "").strip()
    if not token:
        print("::notice::DISCORD_BOT_TOKEN isn't set, so the release wasn't posted in Discord.")
        return 0
    tag = argv[1] if len(argv) > 1 else ""
    repo = os.environ["GITHUB_REPOSITORY"]
    channel = os.environ.get("DISCORD_CHANNEL_ID", "").strip() or DEFAULT_CHANNEL
    if not re.fullmatch(r"v\d+(\.\d+){2,3}", tag) or not re.fullmatch(r"\d{15,22}", channel):
        print(f"::error::Bad tag or channel id: {tag!r} {channel!r}")
        return 1
    gh = {"Accept": "application/vnd.github+json", "User-Agent": "outfit-body-manager-release"}
    if os.environ.get("GH_TOKEN"):
        gh["Authorization"] = "Bearer " + os.environ["GH_TOKEN"]
    release = http("GET", f"https://api.github.com/repos/{repo}/releases/tags/{tag}", gh)
    if release.get("draft") or release.get("prerelease"):
        print(f"{tag} is a draft or pre-release: not posted.")
        return 0
    headers = {"Authorization": "Bot " + token, "Content-Type": "application/json",
               "User-Agent": f"DiscordBot (https://github.com/{repo}, 1.0)"}
    role_name = os.environ.get("DISCORD_PING_ROLE", "").strip()
    prefer = os.environ.get("DISCORD_PREFER_CHANNEL", "").strip()
    role_id = None
    if role_name or prefer:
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
    try:
        stable = http("GET", f"https://api.github.com/repos/{repo}/releases/latest", gh).get("tag_name", "")
    except (urllib.error.URLError, ValueError) as e:
        print(f"::error::Couldn't ask GitHub which version is stable ({e}): nothing posted. Post again with Run workflow.")
        return 1
    msg = build_message(release, repo, role_id, stable)
    try:
        sent = http("POST", f"{API}/channels/{channel}/messages", headers, msg)
    except urllib.error.HTTPError as e:
        detail = e.read().decode("utf-8", "replace")[:300]
        print(f"::error::Discord said {e.code}: {detail}  (the bot needs View Channel, Send Messages and Embed Links "
              f"in channel {channel})")
        return 1
    print(f"Posted {tag} in Discord channel {channel} (message {sent.get('id')}).")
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
    n = build_message(rel, "o/r", "555", "v1.2.0")
    assert "(newer, unstable)" in n["embeds"][0]["title"] and "still **1.2.0**" in n["content"] and n["content"].startswith("<@&555> ")
    assert "1.2.0" in n["embeds"][0]["footer"]["text"] and build_message(rel, "o/r", None, "v1.2.3") == m
    m2 = build_message({"tag_name": "v2.0.0", "body": ""}, "o/r")
    assert m2["embeds"][0]["url"] == "https://github.com/o/r/releases/tag/v2.0.0" and m2["embeds"][0]["description"] == ""
    print("announce tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
