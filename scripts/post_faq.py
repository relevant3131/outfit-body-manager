"""
post_faq.py - posts the Outfit & Body Manager FAQ in the Discord FAQ channel: one embed with the questions, and the
four step pictures (media/faq) shown in it as a gallery (Discord shows up to four pictures in one embed when the
message's embeds share one link). It pings nobody.

The bot token comes from the DISCORD_BOT_TOKEN environment variable (a GitHub Actions secret). With FAQ_MESSAGE_ID set,
it edits that message instead of posting a new one, so the FAQ can be corrected in place.

  python scripts/post_faq.py            (DISCORD_BOT_TOKEN, FAQ_CHANNEL_ID and FAQ_MESSAGE_ID from the environment)
  python scripts/post_faq.py --test     (checks the message against Discord's limits; no network)
  python scripts/post_faq.py --print    (prints the FAQ as text)
"""
import json
import os
import re
import sys
import urllib.error
import urllib.request
import uuid
from pathlib import Path

API = "https://discord.com/api/v10"
ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CHANNEL = "1584066082556092477"
COLOR = 0xFF4FA0
LINK = "https://github.com/relevant3131/outfit-body-manager"
RELEASES = LINK + "/releases/latest"
PICTURES = ["1-save.jpg", "2-share.jpg", "3-import.jpg", "4-done.jpg"]

DESCRIPTION = (
    "Answers to what people ask most. The pictures show how to share and import a look, step by step.\n"
    f"**Links:** [Download the latest release]({RELEASES})  \u00b7  [GitHub page]({LINK})  \u00b7  "
    f"[What's new]({LINK}/blob/main/CHANGELOG.md)"
)

FAQ = [
    ("How do I install it?",
     f"Download the **Setup.exe** from the [latest release]({RELEASES}), close the game and run it. "
     "Its first page asks for your **mods folder**: pick the one your runner loads mods from. No ViceHook yet? It "
     "offers to download and install it into that folder for you."),
    ("Does it work on Linux or Steam Deck?",
     "It runs where your runner runs the game under Wine or Proton, like PengVIn started with its run.sh. Download "
     "the **portable zip**, extract it and run `bash install.sh` in it (LINUX.txt has the steps). PengVIn's native "
     "Linux program can't load Windows plugins, so use its run.sh way for mods. Linux is new for us: if something's "
     "off, send your ViceHook.log here."),
    ("How do I open the menu?",
     "Hold **R3** and press **d-pad Left**, or press **F3** on the keyboard. You can change both in **Settings > Controls**."),
    ("How do I save an outfit or a body?",
     "In the menu: **My Characters > Save My Character** for your whole look (face, body, hair and clothes), or "
     "**My Outfits > Save My Outfit** for just the outfit. For only the face and body: **My Characters > Bodies > Save My Body**. "
     "**Save As...** lets you type a name."),
    ("How do I export (share) a look?",
     "1. Save it in game (picture 1).\n"
     "2. Open the **Outfit & Body Manager** app on your PC, pick it in **Your library** and press **Share**.\n"
     "3. Press **Copy code** and paste it here or send it to a friend (picture 2)."),
    ("How do I import a look?",
     "1. Copy the whole code. It starts with **OUTFIT1-**, **BODY1-** or **BOTH1-**.\n"
     "2. In the app, paste it in **Import a code** and press **Import** (picture 3).\n"
     "3. It's in the game's menu straight away, even while you play (picture 4): **My Characters** or **My Outfits**. A body's "
     "code (BODY1-) lands in **My Characters > Bodies**."),
    ("What's the difference between a character, an outfit and a body?",
     "**Character:** your whole look, face, body, hair and clothes together (it used to be called Outfit + Body). "
     "**Outfit:** just the clothes and accessories, put on whichever character you have. **Body:** the face, "
     "body, skin and hair without the clothes (it used to be called a body type): yours stay on."),
    ("How do I swap faces or bodies?",
     "**Body Shape > Face Swap** or **Body Swap**. Pick anyone in the game, or walk up to someone and choose **Nearest "
     "Person**. **Undo** and **Back to My Own** put yours back."),
    ("My code won't import. What's wrong?",
     "Copy all of it, with nothing cut off or added. Codes never expire: codes from every version still work. If it "
     f"still fails, update to the [newest version]({RELEASES}) and try again."),
    ("It says the look is Lucia's (or Jason's).",
     "Each look is saved for one character. Play as that character to put it on."),
    ("Why did some pieces not go on?",
     "Some clothes only exist for one body. A piece the game has no version of for your body is left out, and "
     "ViceHook.log names it."),
    ("How do I get my character back to normal?",
     "**My Characters > Default Lucia** or **Default Jason** puts the game's own face and body back. **Restore "
     "Character** goes back to this session's restore point."),
    ("How do I update? Do I lose my saves?",
     "Press **Update now** in the app, run **update.bat**, or download the "
     f"[latest release]({RELEASES}). Your outfits and body types are kept through every update."),
    ("Do I have to turn off my other mods?",
     "No. It runs beside them, and nothing has to be switched off or moved."),
]
FOOTER = "Outfit & Body Manager  \u00b7  free, for GTA VI story mode"


def build_message():
    """The message: one embed with the questions, then three that only carry pictures (shown inside the first)."""
    first = {
        "title": "Outfit & Body Manager: FAQ",
        "url": LINK,
        "description": DESCRIPTION,
        "color": COLOR,
        "fields": [{"name": q, "value": a, "inline": False} for q, a in FAQ],
        "image": {"url": f"attachment://{PICTURES[0]}"},
        "footer": {"text": FOOTER},
    }
    embeds = [first] + [{"url": LINK, "image": {"url": f"attachment://{p}"}} for p in PICTURES[1:]]
    return {
        "embeds": embeds,
        "allowed_mentions": {"parse": []},  # never pings anyone
        "attachments": [{"id": i, "filename": p} for i, p in enumerate(PICTURES)],
    }


def embed_chars(e):
    n = len(e.get("title", "")) + len(e.get("description", "")) + len((e.get("footer") or {}).get("text", ""))
    return n + sum(len(f["name"]) + len(f["value"]) for f in e.get("fields", []))


def check(msg):
    """Problems with the message by Discord's limits (empty: none)."""
    out = []
    embeds = msg["embeds"]
    if len(embeds) > 10:
        out.append("more than 10 embeds")
    total = sum(embed_chars(e) for e in embeds)
    if total > 6000:
        out.append(f"{total} characters in all (limit 6000)")
    for e in embeds:
        if len(e.get("title", "")) > 256 or len(e.get("description", "")) > 4096:
            out.append("a title or description too long")
        if len(e.get("fields", [])) > 25:
            out.append("more than 25 fields")
        for f in e.get("fields", []):
            if len(f["name"]) > 256 or len(f["value"]) > 1024 or not f["value"].strip():
                out.append(f"field too long or empty: {f['name']}")
    for p in PICTURES:
        f = ROOT / "media" / "faq" / p
        if not f.is_file():
            out.append(f"missing picture {f}")
        elif f.stat().st_size > 8 * 1024 * 1024:
            out.append(f"picture too big: {p}")
    if "@everyone" in json.dumps(msg) or "@here" in json.dumps(msg):
        out.append("a mass mention")
    return out


def as_text():
    lines = ["Outfit & Body Manager: FAQ", "", DESCRIPTION, ""]
    for q, a in FAQ:
        lines += [f"**{q}**", a, ""]
    lines.append(FOOTER)
    return "\n".join(lines)


def multipart(msg):
    boundary = uuid.uuid4().hex
    parts = [(f'--{boundary}\r\nContent-Disposition: form-data; name="payload_json"\r\nContent-Type: application/json\r\n\r\n'
              + json.dumps(msg) + "\r\n").encode("utf-8")]
    for i, p in enumerate(PICTURES):
        data = (ROOT / "media" / "faq" / p).read_bytes()
        parts.append((f'--{boundary}\r\nContent-Disposition: form-data; name="files[{i}]"; filename="{p}"\r\n'
                      "Content-Type: image/jpeg\r\n\r\n").encode("utf-8") + data + b"\r\n")
    parts.append(f"--{boundary}--\r\n".encode("utf-8"))
    return b"".join(parts), f"multipart/form-data; boundary={boundary}"


def main(argv):
    msg = build_message()
    problems = check(msg)
    if "--print" in argv:
        print(as_text())
        return 0
    if "--test" in argv:
        print(f"{len(FAQ)} questions, {sum(embed_chars(e) for e in msg['embeds'])} characters, {len(PICTURES)} pictures")
        for p in problems:
            print("PROBLEM:", p)
        return 1 if problems else 0
    if problems:
        print("::error::" + "; ".join(problems))
        return 1
    token = os.environ.get("DISCORD_BOT_TOKEN", "").strip()
    if not token:
        print("::error::DISCORD_BOT_TOKEN isn't set.")
        return 1
    channel = os.environ.get("FAQ_CHANNEL_ID", "").strip() or DEFAULT_CHANNEL
    edit = os.environ.get("FAQ_MESSAGE_ID", "").strip()
    if not re.fullmatch(r"\d{15,22}", channel) or (edit and not re.fullmatch(r"\d{15,22}", edit)):
        print(f"::error::Bad channel or message id: {channel!r} {edit!r}")
        return 1
    body, ctype = multipart(msg)
    url = f"{API}/channels/{channel}/messages" + (f"/{edit}" if edit else "")
    req = urllib.request.Request(url, data=body, method="PATCH" if edit else "POST", headers={
        "Authorization": f"Bot {token}", "Content-Type": ctype,
        "User-Agent": "DiscordBot (https://github.com/relevant3131/outfit-body-manager, 1.0)"})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            sent = json.loads(r.read().decode("utf-8") or "{}")
    except urllib.error.HTTPError as e:
        print(f"::error::Discord said {e.code}: {e.read().decode('utf-8', 'replace')[:400]}")
        return 1
    print(f"FAQ {'edited' if edit else 'posted'}: message {sent.get('id')} in channel {channel}")
    print(f"::notice::FAQ message id {sent.get('id')} (set FAQ_MESSAGE_ID to it to edit it later)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
