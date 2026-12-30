"""
post_faq.py - posts the SolaceVI FAQ in the Discord FAQ channel: one message with a box for each part (PARTS), each with its own
picture (media/faq, made by tools/faq). It pings nobody.

The bot token comes from the DISCORD_BOT_TOKEN environment variable (a GitHub Actions secret). With FAQ_MESSAGE_ID set,
it edits that message instead of posting a new one, so the FAQ can be corrected in place. The FAQ of Dec 20, 2026 is message
1584068176252117053.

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
COLOR = 0x8B3DFF  # the menu's purple
LINK = "https://github.com/relevant3131/outfit-body-manager"
RELEASES = LINK + "/releases/latest"
VICEHOOK = "https://github.com/0x000NULL/vicehook/releases/latest"

TITLE = "SolaceVI: FAQ"
DESCRIPTION = (
    "Find your question below. Click a picture to make it bigger.\n"
    f"[Download]({RELEASES})  \u00b7  [Everything it can do]({LINK})  \u00b7  [What's new]({LINK}/blob/main/CHANGELOG.md)"
)

# One part = one box in Discord: its title, its picture (media/faq) and its questions. What people ask most comes first.
PARTS = [
    ("Getting started", "1-install.jpg", [
        ("How do I install it?",
         f"1. Close the game.\n"
         f"2. Download the file ending in **Setup.exe** from [the latest release]({RELEASES}) and open it.\n"
         "3. Pick the **mods folder** your runner loads mods from. Already filled in? Leave it.\n"
         "4. Go through the pages and press **Install**.\n"
         "5. If it asks to install ViceHook, press **Y**. If you use VISE, press **N**, because VISE brings its own."),
        ("How do I open the menu?",
         "Load into story mode and press **F3**. On a controller, hold **R3** (push the right stick in) and press **D-pad Left**."),
        ("Is this Outfit & Body Manager?",
         "Yes! It's the same mod with a new name and a new menu. Your old saves and codes still work."),
        ("How do I update? Do I lose my saves?",
         "Press **Update Now** in the Windows app, or run the new Setup. You keep all your saves."),
        ("Do I have to turn off my other mods?",
         "No, they can stay. You only need ViceHook or VISE to load the menu."),
        ("Does it work on Linux or Steam Deck?",
         "Yes, if your runner runs the game with Wine or Proton. Get the **portable zip** and follow **LINUX.txt** in it. "
         "It's still new, so tell us if something's off."),
    ]),
    ("Something's not working", "2-fix.jpg", [
        ("The menu doesn't open",
         f"1. Wait until you're in story mode, then try **F3** and **R3 + D-pad Left**.\n"
         f"2. Update [ViceHook]({VICEHOOK}) or VISE, whichever you have. An old one can stop the menu from opening.\n"
         "3. Run Setup again and check that you picked the mods folder your runner really uses.\n"
         "Only F3 does nothing? Another program may be using it. Pick a new key in **Settings > Open (Keyboard)**."),
        ("My game crashes when it starts",
         "Do you have VISE and ViceHook? Two ViceHooks can crash the game. Run Setup again. If it asks whether your game "
         "crashes as it starts, press **Y**."),
        ("My saves are gone!",
         "They're most likely in another mods folder, which happens when you switch runners. Run Setup again and pick the "
         "folder you use now. It brings over the saves it finds. By hand: copy the **library** folder from the old "
         "**SolaceVI** (or **OutfitBodyManager**) folder into the new **SolaceVI** folder."),
        ("Arms or legs are missing, or I look wrong",
         "**Undo & Fix > Fix Missing Body Parts**. You keep everything you have on. For your own face and body, use "
         "**Reset to Original Lucia** (or **Jason**) on the same page."),
        ("Why won't some clothes go on?",
         "Not every piece fits every body, above all the ones in **Extra Pieces**. Try another one."),
        ("Clothes from another mod didn't stay",
         "They're only on for now. Save an outfit or a character in our menu and they're kept."),
        ("I found a bug. What do you need?",
         "Your log, which runner you use, and what you did right before. **ViceHook.log** is in your mods folder. With VISE, "
         "send **vise.log**, it's next to your runner's .exe. Grab it before you start the game again, or it's overwritten."),
    ]),
    ("Saving and sharing", "3-share.jpg", [
        ("How do I save my look?",
         "Open **My Looks** in the menu. **LB** and **RB** (or **Tab**) switch between the two sides.\n"
         "**Save My Outfit:** what you're wearing, with your hair, makeup and tattoos.\n"
         "**Save My Character:** all of you, so face, body, hair and clothes."),
        ("Can I put an outfit in the game's own wardrobe?",
         "**My Looks > Saving Options > Save as a New Outfit**. The game doesn't take story or NPC clothes. For those, press "
         "**Right** on your saved outfit and pick **Keep It On**, so it comes back after you load or sleep."),
        ("How do I share a look?",
         "Open the **SolaceVI app** on your PC, go to **My Looks** and press **Share** next to it. Then paste the code to a friend or in our outfit sharing channel."),
        ("How do I use someone's code?",
         "Copy the whole code. In the app, open **Add a Code**, press **Paste**, then **Add It**. It's in your game right away, "
         "even while you play."),
        ("The code doesn't work",
         "Copy all of it, from the first letter to the last. It starts with a word like **OUTFIT1** or **BOTH1**. Codes never "
         "expire, so if it still fails, update the app."),
        ("It says the look is Lucia's (or Jason's)",
         "Switch to that character in the game, then pick it again."),
    ]),
    ("Playing with it", "4-swap.jpg", [
        ("How do I turn into someone else?",
         "Open **Swap** and pick a person, or stand next to someone and pick **Nearest Person**. Tick **Everything**, then "
         "**Put On Everything**. It's still in testing, so save your game first."),
        ("How do I get my own Lucia or Jason back?",
         "**My Looks > Characters > Lucia > My Lucia**, or the same for Jason. Your own look is always kept."),
        ("My buttons do things in the game too",
         "Turn on **Lock Controls**: press **R3** (or **C**) in the menu. Then the game only gets walking and looking."),
        ("How do I bring a friend along?",
         "**Director > Friend**. It's an early beta, so some things will still go wrong."),
        ("Can I change the language?",
         "**Settings > Language**. There's English, German, Finnish, Spanish, French and Russian."),
        ("Can I use it online?",
         "No, it's made for story mode."),
    ]),
]
FAQ = [q for _, _, questions in PARTS for q in questions]
PICTURES = [p for _, p, _ in PARTS]
FOOTER = "SolaceVI  \u00b7  free, for GTA VI story mode"


def build_message():
    """The message: a box for each part, with its questions and its picture under them."""
    embeds = [{
        "title": title,
        "color": COLOR,
        "fields": [{"name": q, "value": a, "inline": False} for q, a in questions],
        "image": {"url": f"attachment://{picture}"},
    } for title, picture, questions in PARTS]
    embeds.insert(0, {"title": TITLE, "url": LINK, "description": DESCRIPTION, "color": COLOR})
    embeds[-1]["footer"] = {"text": FOOTER}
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
    lines = [f"# {TITLE}", DESCRIPTION, ""]
    for title, _, questions in PARTS:
        lines += [f"## {title}", ""]
        for q, a in questions:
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
    # what Discord says the message holds now, against what was sent
    got = sent.get("embeds", [])
    same = [(e.get("title"), [(q["name"], q["value"]) for q in e.get("fields", [])]) for e in got] == \
           [(e.get("title"), [(q["name"], q["value"]) for q in e.get("fields", [])]) for e in msg["embeds"]]
    print(f"Discord has {len(got)} boxes, {sum(len(e.get('fields', [])) for e in got)} questions, "
          f"{sum(1 for e in got if (e.get('image') or {}).get('width'))} pictures; the words are {'as sent' if same else 'NOT as sent'}")
    print(f"::notice::FAQ message id {sent.get('id')} (set FAQ_MESSAGE_ID to it to edit it later)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
