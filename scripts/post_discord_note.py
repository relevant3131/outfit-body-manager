"""
Outfit & Body Manager - posts one plain note (no release, no embed, no pings) in the Discord changelog channel with the
mod's bot. Run by hand only (Actions > Post a note in Discord > Run workflow), with the note's exact text.

Env: DISCORD_BOT_TOKEN, DISCORD_CHANNEL_ID (a channel in the server), DISCORD_PREFER_CHANNEL (a word in the channel's
name, "changelog"), NOTE_TEXT. Nothing is posted when the same text is already among the channel's last 50 messages.
After posting, the message is read back and its id printed.
"""
import os
import sys
import urllib.error

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from announce_discord import API, http, pick_channel  # noqa: E402


def main():
    token = os.environ.get("DISCORD_BOT_TOKEN", "").strip()
    text = os.environ.get("NOTE_TEXT", "").replace("\r\n", "\n").strip()
    if not token or not text or len(text) > 2000:
        print("::error::No bot token, or the note is empty or over 2000 characters: nothing posted.")
        return 1
    repo = os.environ.get("GITHUB_REPOSITORY", "relevant3131/outfit-body-manager")
    headers = {"Authorization": "Bot " + token, "Content-Type": "application/json",
               "User-Agent": f"DiscordBot (https://github.com/{repo}, 1.0)"}
    channel = os.environ["DISCORD_CHANNEL_ID"].strip()
    prefer = os.environ.get("DISCORD_PREFER_CHANNEL", "").strip()
    try:
        ch = http("GET", f"{API}/channels/{channel}", headers)
        if prefer and ch.get("guild_id"):
            found = pick_channel(http("GET", f"{API}/guilds/{ch['guild_id']}/channels", headers), prefer)
            if found:
                channel = str(found["id"])
        recent = http("GET", f"{API}/channels/{channel}/messages?limit=50", headers)
        for m in recent:
            if (m.get("content") or "").strip() == text:
                print(f"Already posted in channel {channel} (message {m.get('id')}): not posted again.")
                return 0
        sent = http("POST", f"{API}/channels/{channel}/messages", headers, {"content": text, "allowed_mentions": {"parse": []}})
        back = http("GET", f"{API}/channels/{channel}/messages/{sent['id']}", headers)
    except urllib.error.HTTPError as e:
        print(f"::error::Discord said {e.code}: {e.read().decode('utf-8', 'replace')[:300]}")
        return 1
    same = (back.get("content") or "").strip() == text
    print(f"Posted in channel {channel} (message {sent['id']}); read back: {'the same text' if same else 'DIFFERENT text'}.")
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main())
