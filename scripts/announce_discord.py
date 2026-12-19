"""
announce_discord.py - posts a GitHub release in the project's Discord updates channel, with its link and notes.

It pings nobody: allowed_mentions lets no @everyone, @here, role or user mention through, even if the notes contain one.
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
    text = re.sub(r"<!--.*?-->", "", body or "", flags=re.S)
    lines = []
    for line in text.replace("\r", "").split("\n"):
        m = re.match(r"^#{1,6}\s+(.*)", line)
        lines.append(f"**{m.group(1).strip()}**" if m else line.rstrip())
    text = re.sub(r"\n{3,}", "\n\n", "\n".join(lines)).strip()
    if len(text) > limit:
        text = text[:limit].rsplit("\n", 1)[0].rstrip() + "\n\u2026"
    return text


def build_message(release, repo):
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
    return {
        "content": f"**Outfit & Body Manager {version}** is out: {url}",
        "embeds": [embed],
        "allowed_mentions": {"parse": []},  # never pings anyone
    }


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
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag) or not re.fullmatch(r"\d{15,22}", channel):
        print(f"::error::Bad tag or channel id: {tag!r} {channel!r}")
        return 1
    gh = {"Accept": "application/vnd.github+json", "User-Agent": "outfit-body-manager-release"}
    if os.environ.get("GH_TOKEN"):
        gh["Authorization"] = "Bearer " + os.environ["GH_TOKEN"]
    release = http("GET", f"https://api.github.com/repos/{repo}/releases/tags/{tag}", gh)
    if release.get("draft") or release.get("prerelease"):
        print(f"{tag} is a draft or pre-release: not posted.")
        return 0
    msg = build_message(release, repo)
    headers = {"Authorization": "Bot " + token, "Content-Type": "application/json",
               "User-Agent": f"DiscordBot (https://github.com/{repo}, 1.0)"}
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
    m2 = build_message({"tag_name": "v2.0.0", "body": ""}, "o/r")
    assert m2["embeds"][0]["url"] == "https://github.com/o/r/releases/tag/v2.0.0" and m2["embeds"][0]["description"] == ""
    print("announce tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
