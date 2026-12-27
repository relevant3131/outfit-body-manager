**Download `OutfitBodyManager-<version>-Setup.exe`**, close the game and run it. Its first page asks for the mods folder
your runner loads mods from: everything goes in there. If you don't have [ViceHook](https://github.com/0x000NULL/vicehook)
yet, it offers to download it and put it in that folder for you. In game hold **R3** and press **d-pad Left** (or press **F3**).
(Portable: the `-portable.zip`, then `install.bat`. Already installed? Run `update.bat`. Linux and Steam Deck: the
`-portable.zip`, then `bash install.sh`.)

## New in 1.4.4: an installer fix for VISE

A small one, and only the installer and the Windows app changed. The in-game menu is the same as in 1.4.3.

- **Fixed: the installer could add a second ViceHook when you use VISE.** VISE comes with its own, and two of them can crash the game. On Vodka the mods folder can be in a different place than Vodka itself, so the installer didn't notice VISE there. It does now
- **Already ended up with two?** The installer finds the extra one and asks if it should set it aside. It only gets renamed, never deleted, and it stays where it is if you say no
- **VISE moved our menu into its "plugins" folder?** The installer updates it right there now, so you don't get a second copy in "mods"
- The Windows app doesn't say "ViceHook not installed" anymore when you're using VISE's

If you don't use VISE, nothing changes for you.

If your game still crashes with VISE, send us your **vise.log** and tell us which runner and version you're on.
<!-- discord-end -->

## Older versions

### New in 1.4.3: a crash fix

A quick one, because the menu could close your game. Everything from 1.4.2 is in it too.

- **Fixed: the game could close about a minute in.** It was reported on Vodka 0.9.2, and it was our bug. Once a minute had passed, the menu counted everything around you just for a line in the log, and with VISE installed that count could take the game down. It came with 1.4.0, and it's gone now. If 1.4.0, 1.4.1 or 1.4.2 crashed on you, try this one
- **Clothes and body sliders on larp-more-better 0.9.1.** larp 0.9 can make its own copy of the game, and the menu didn't recognize it, so it said "needs game build 1.0.2.1". It checks that copy properly now and works if everything is where it should be. If it isn't, those parts stay off so nothing breaks, and the log says what's different
- Everything else is the same as 1.4.2, and your saves and codes still work

If larp 0.9.1 doesn't load any of your mods, that's something on larp's side and not from our menu.

If something still breaks, send us your **ViceHook.log** (or vise.log if you use VISE) and tell us which runner and version you're on.

### New in 1.4.2: a small fix after 1.4.1

This is a small one, think of it as 1.4.1 part 2. Everything new from 1.4.1 is in it too.

- **Tattoos stay on now.** With a swapped ped on Jason or Lucia, a tattoo you picked in Wardrobe Studio's or the game's own parlor showed in our menu but not on the body. That was our bug: picking one starts an autosave, and our check after it took the tattoo off again. You can buy several in a row and they all stay
- Buying a tattoo or a hairstyle doesn't take your ped's clothes off anymore, or put Lucia's own hoodie on
- The same could happen to nails, makeup, brows, hair, jewelry and clothes picked right as the game was saving. Those stay on now too
- It works for male and female peds, on Jason and on Lucia
- Clothes from another mod that you'd tried on before could stay blurry until you saved them. They're sharp now
- With a swapped ped on, Wearing Now only lists what's really on them

Already picked a tattoo in 1.4.1 and it's not on you? Take it off in the parlor once and pick it again.

Clothes you pick in another mod still only stay for good if you save them as an outfit or a character in our menu.

If something still breaks, send us your **ViceHook.log** (it's in your mods folder) and tell us what you did right before.

### New in 1.4.1: bug fix update

Hey everyone! This one is a bug fix update for 1.4.0, with a couple of extras that were ready to go. Thank you to everyone who sent a report!

**Heads up:** most of these fixes are new and have only been through our checks outside the game so far. If something still acts up, tell us.

#### Clothes fixes

- **Works with Wardrobe Studio now (beta):** clothes you put on with SirReborn's Wardrobe Studio, now called Leonida Outfitters, work with our menu. They may not show in Wearing Now yet, but they save no problem. If the game can't put one back, the menu says which one when you save. Get it here: <https://github.com/SirReborn/leonida-outfitters>
- Clothes from another mod only stay if you save them, as an outfit or a character. They don't come back later by themselves anymore
- With a swapped face or body, some clothes went on sharp and turned blurry a few seconds later, like a leopard coat. They're put on once more in full detail now, also when the game rebuilds your character by itself
- Sometimes the game stopped taking any clothes over a saved character. The menu notices that now, builds your character again in the same look and tries your pick once more

#### Body slider fixes

- Putting a slider back to 0 gives you Jason's or Lucia's own body back. Before, some of the old size could stay on
- If an older version remembered the wrong body as theirs, put every slider at 0, restart the game and move a slider. The menu reads their own body again

#### Stability

- We got a report of 1.4.0 closing the game about a minute in. We don't know the cause yet. We took out something that ran at that exact moment, so try this version and send us your log if it still happens
- Safer on runners that make their own copy of the game, like Tequila's native renderer. If your menu says "needs game build 1.0.2.1", body sliders and some saved pieces still need the classic version

#### Search your clothes

- New **Search All Clothing** at the top of Wardrobe > Clothing. It looks through every clothing list and Extra Pieces at once, and finds as you type
- Search a name, a color, a kind of clothing or a few words, like black jacket. Small typos are fine
- Playing with a controller? You can pick letters right beside the menu now, for the search and anywhere you type a name

#### More to wear

- 25,669 more pieces from the game's own people: other colors and versions of clothes, shoes, hats, jewelry, makeup, nails and tattoos
- With these, we think the menu has pretty much every wearable piece of clothing in the game
- That means a lot of separate pieces, not just full clothes. This feature was integrated fully with AI as well... It would take way too long to integrate. You can build really detailed outfits, but it can get messy if you're just looking around
- A lot of them only have a type and a number for a name, like Sneakers 17 (style 9), because we don't have a way to name them yet. We're working on a solution
- They're in Extra Pieces and Hair & Body, next to the versions you already had
- The first time you pick one it can take up to 12 seconds, because the menu has to find someone in the game who wears it. Go back to stop

*~treat these as extras. not every piece will work, and some only look right on certain peds.*

#### Good to know

- Your saves and share codes still work
- Updating from an older version? Run the new Setup, or update.bat
- Keep a manual save before you go wild with swaps

If something still breaks, send us your **ViceHook.log** (it's in your mods folder) and tell us what you did right before.

### New in 1.4.0: the BIG bug fix and stability update

Hello again everyone, and happy holidays! This update is all about bugs and stability. We went through your reports and our own game logs, and worked on everything from saves and swaps to missing clothes and load times. There's a lot of new stuff to wear too, that's further down.

I, hannamalviafx, have done all of these fixes and features for this update, and it's my first proper update since becoming a developer here!

#### Stability

- Autosaves don't rebuild your character for nothing anymore. That used to cost about 2 seconds each time
- Autosaves don't rebuild you in the middle of a drive or a mission. If something really has to be rebuilt, it waits until you're on foot
- Fixed respawning over and over after a swap, or after picking an outfit during an autosave
- Game saves wait until the menu is done changing your character, so a half finished look doesn't get saved
- The menu doesn't open twice on top of itself anymore
- You're dressed right after a load. With a swapped body you could stand there undressed for a while
- Body Swap could leave you with the other person's head. Now it's undone right away and tried another way
- Restore Original Character brings back your real Jason or Lucia, even after a bunch of swaps
- The menu does less work in the background while you play

#### Load times

- Saved characters and outfits load in a few seconds. It was 2 to 5 seconds in our test logs, and it could take around 30 before
- It goes straight to the save you picked, without putting your old look back on first
- Pick another save while one is still loading and you get the last one you picked
- Swapping to someone near you is a lot faster too, around 2 to 4 seconds in our logs

#### Saving

- Outfits and characters save exactly what you see on you, hair, makeup and tattoos included. Clothes you took off don't sneak into the save
- Tight shorts, some tops and bodysuits get saved now. They used to be left out, so you came back with bare legs or no top
- Body edits save with swapped bodies
- The hair color you see is the one that gets saved
- Body Layers you switched off are saved with your character
- If a piece can't be saved, the menu tells you which one

#### Clothes and body fixes

- Missing pants on saved peds
- Missing torsos under hoodies and jackets (still not sure we got all of them)
- Breasts and butt changing after you load a saved ped
- Old outfits coming back while you change hair, makeup or clothes
- Jewelry and tattoos coming back after you took them off
- Shoes, socks and jewelry going missing on saved peds
- Grillz, anklets, body chains and some glasses not going on with an outfit over a swap

#### Hair, makeup and tattoo fixes

- Hair colors and hairstyles show right away
- Every step on the hair color sliders changes the color now
- Headbands missing from hairstyles like Straight Lob & Wide Headband
- An older hairstyle coming back over the one you just picked
- Hair, beards and makeup that said "not for this body" get tried another way. If one really can't go on, it's greyed out
- Tattoos, makeup and moles on almost every ped have names now, like "Tattoo: upper left arm", and you can take them off

#### Swaps

- New **Full Swap**: become someone else from the game, with their face, body, skin, hair and clothes. Pick them from the list (women for Lucia, men for Jason) or swap to someone near you, then customize from there
- You're as tall as the person you swap to. Before, shorter peds came out too tall and taller peds too short
- Feet flat on the ground on shorter peds, and straight knees on taller ones
- Undo takes you back to everything you had on

#### New stuff to wear

- 419 more hairstyles, straight off the game's own people
- 99 beards and 337 hair and beard colors
- 291 makeup options and 1,504 tattoos
- 763 brows, lashes, body hair and skin details like freckles, moles, scars and tan lines
- They have their own rows, like More Hairstyles and Skin Details, sorted into groups. Characters save all of it, outfits save everything but body hair and skin details

*~treat everything in this category as a building tool. not everything just works when you put it on, some pieces only look right on certain peds.*

#### Characters and menu

- My Characters is only for whole characters now. My Body Types moved to a **Bodies** page inside it, for when you only want to save a body. Everything you saved is still there
- New option on a saved character: Put On and Change Clothes, so you can make another outfit for them
- Pages are split up with little title bars, so things are easier to find
- The options hint shows the d-pad button you press, not something that looks like a pause button
- The Windows app has the same tabs as the menu

#### Coming from 1.3.2? You also get

- Swaps and ready-made outfits that work with just ViceHook installed
- Poses, scenes and menu themes you can save and share as codes
- Weather and snow, with snow on the ground
- Body Part Sizes, plus sliders for nose, lips and brows
- Folders for your saves
- Keep It On, which puts an outfit back on after you sleep or load
- Fix Missing Body Parts, a quick repair button under Restore Character
- An installer that finds a lot more mods folders

#### Good to know

- Your old saves and share codes still work
- Saves from before 1.4.0 can be missing body edits or tight shorts, because they were never saved. Set them once more and save again
- My Outfits saves hair, makeup and tattoos too now. If you only want the clothes, turn on Clothes Only
- Full Swap, Face Swap and Face Shape still say TESTING, so expect some weirdness
- A few rare pieces still show up as "Unnamed piece"
- Keep a manual save before you go wild with swaps

New in 1.3.8:

- **Works with ViceHook alone**: ready-made outfits, Face Swap, looks, Take Off Everything and Restore Character no
  longer need another mod loaded. The game used to refuse clothes made for other bodies, and after one piece went on it
  refused everything else.
- **Ready-made outfits over a swap** keep your face, body, hair colour and makeup, and a piece that didn't go on is
  named instead of "0 didn't go on".
- **Makeup, hairstyles and colours from the Wardrobe** shouldn't put back clothes you took off any more (not confirmed
  in game yet).
- **Hair colour** is back to the 1.3.2 way: a colour you pick goes on the hair and nothing resets it. The sliders still
  only reach a few colours (see known problems).
- **A swap that didn't happen is taken back**, and Restore Character never tells you to save a broken character.
- **Saves wait** while the menu is changing your character.
- **Hairstyle From Someone is gone** from Face & Body. Saves and codes that used it still load.
- **Known problems**: Body Swap can leave the other person's head on for a while before it undoes itself. An autosave
  can still go through while a character is being changed back, so keep a manual save from before a swap. Some
  character codes don't load whole. The hair colour sliders only reach a few colours. Face features stay marked TESTING.

Something wrong? Send your **ViceHook.log** (in your mods folder) in the Discord with what you did just before.

New in 1.3.7:

- **Body hair stays on**: body hair you took from someone used to come off when the game changed your clothes by itself
  (a mission, for example) and only came back after sleeping or a load. Now it goes back on whenever the game takes it
  off. If you take it off yourself (an outfit, Undo, the Wardrobe or Back to My Own), it stays off.
- **Story and mission outfits in the game's wardrobe (a try)**: outfits with mission pieces, like Pool Boy, couldn't be
  saved there. Save to the Game's Wardrobe now has **Story and Mission Outfits (Try)**. It asks the game to let your
  character own those pieces, and saves the outfit only if every piece is owned. The game may say no; then nothing is
  saved and no slot is used. Pieces it does keep may stay in your inventory for good, and missions that use that outfit
  might act oddly. Keep a save first. My Outfits always keeps these outfits as they are.
- **Known limits**: Face Swap, Clone Someone Near You and Face Shape are still marked TESTING.

New in 1.3.6:

- **Saving is clearer**: Home now starts with **My Characters**, your whole look (face, body, hair and clothes) saved
  together. It's the old My Outfit + Body with a clearer name. Then **My Outfits** for just the clothes, which go on
  whichever character you have, and **My Body Types** for just the body. The app's tabs match. Every save and share code
  you have is still there and still works: only the names changed.
- **Outfits over a face or body swap** now get the same full finish as a character: accessories the outfit doesn't
  have come off and your character is built again once, so you don't need to put a character on first. Your face, body,
  hair, makeup, tattoos and body sizes stay.
- **Saving to the game's wardrobe** checks every piece before it changes anything, so a save it can't do adds nothing
  to your inventory. When it can't, it says why: story and mission outfits (like Pool Boy) have pieces the game won't
  keep in a saved outfit, and My Outfits keeps those as they are.
- A clothes-only outfit no longer says a piece "wouldn't change" because of your own beard or brow colour.
- **Known limits**: Face Swap, Clone Someone Near You and Face Shape are still marked TESTING.

New in 1.3.5:

- **Snow right up to your feet**: Snow at Your Feet is on from the start now, so when you turn snow on, the ground is
  covered all the way to you, with no bare circle and no restart. If the game ever closes while starting with it on, it
  turns itself off and the menu tells you. Turn it off in Weather > Snow Settings.
- **Finds more runners**: the installer, update.bat and the app find the mods folders of larp-more-better, Vodka (built
  from source, in a launcher's folder or on another drive), vodka-rdna, victory-bogdy, ReVive, LarpCity, Kelvaroq and
  clancy-larp. Pick your runner's own folder and it uses the mods folder that runner loads. Any other runner's mods
  folder can be picked by hand.
- **VISE**: where VISE is installed for your runner, no second ViceHook goes in (two in one runner crash the game).
- **Linux and Steam Deck**: the portable zip has `install.sh` and LINUX.txt. The menu runs where your runner runs the
  game under Wine or Proton, like PengVIn started with its run.sh.
- **Known limits**: Face Swap, Clone Someone Near You and Face Shape are still marked TESTING. PengVIn's native Linux
  program can't load Windows plugins, so use its run.sh way. Linux is new: it hasn't been tried in game there yet.

New in 1.3.4:

- A body type or a whole look put on during a mission is built again with your clothes, so no torso or arms go missing
  under them, and after the game saves while a look is on, your character is checked and built again once.
- **Fix Missing Body Parts**, first on Restore Character: builds your character again where you stand, with your swap,
  look, outfit, hair, tattoos and body shape kept.
- **Body Swap** with the person near you puts on just their body again, as in 1.3.1. **Any Hair Colour** shows the new
  colour straight away. Tattoos and makeup stay on when your character is built again.
- Jason's and Lucia's **Body Part Sizes** stay through loads, restores, respawns and restarts, and body types, outfit +
  body sets and their codes carry them. **Wearing Now** on a person can try off their own tattoos.
- Smaller fixes: Undo or Restore for one lead keeps the other lead's Wear Their Look; a save held during a mission says
  so; Settings > About shows ViceHook's version plainly, and Posing says which ViceHook it needs (0.20.0 or newer).

New in 1.3.3:

- **Director, more of it**: **Pose** any of 21 body parts on anyone, live with the stick (the part moves the way you
  push it), poses that stay while you move people, **Bring to My Spot**, and scenes and poses shared as codes.
- **Weather** on Home: every weather type, plus **snow**. Snow falls and settles on the ground, roofs and cars
  (Weather > Snow Settings: build up gradually or at once, Even or Thick Far Away). Honest note: the game leaves a bare
  circle of ground around you (about 130 to 210 m across). **Snow at Your Feet (Test)** tries to fill it; it's off by
  default, works from the next game start, and hasn't been tried in game yet.
- **Menu themes**: ready-made looks or your own, made in the app with a live preview, shared as THEME1- codes.
- **Face sliders**: nose, lips and brows shapes. **Hairstyle From Someone**: anyone's hairstyle in the game on you.
- **Folders** for saved outfits and bodies (Right on one > Move to Folder). Pieces the game has no version of for your
  body are marked **Not for This Body**.
- **Wardrobe Slots**: see the game's saved-outfit slots and give back ones its wardrobe can't show.
- **Fixes**: a crash when changing your nose after posing; share codes that Discord's formatting broke import again
  (and new codes can't be broken that way); your swap or look comes back after you die; Restore Character asks before
  it resets you; unwanted piercings and jewellery on a saved outfit + body; hair colour on saved looks; Clone and Body
  Swap a little closer to the real person. Missing pants, body edits not saving on some saved looks, and body hair
  from someone coming off after sleeping are best-guess fixes, not yet confirmed.
- **ViceHook** comes with the installer and update.bat.

New in 1.3.2:

- **Director** (Home > Director): add anyone in the game to a scene, move and turn them, play any of the game's animations
  on one person, everyone, or everyone and you, and dress them in your saved outfits or any Wardrobe piece.
- **Save an outfit to the game's wardrobe**: Save as a New Outfit puts it among your character's saved outfits, named
  the way the game names its own, so it's at every safehouse wardrobe. Add Its Pieces to the Game's Wardrobe adds the
  clothes one by one.
- **Any Hair Colour**: every hair colour the game has, on any hairstyle (Lucia's and Jason's own hair too), with Red,
  Green and Blue sliders, plus a Hair Color Picker you step through. Colours go on when you select them.
- **Makeup works**, plus **Remove My Makeup**. Beards and makeup that said "no such piece for this body" go on now.
- **Body Hair From Someone** on Face & Body, and **Anatomy** sliders in Body Shape.
- **My Outfits save clothes only** (switch on My Outfits), and Character Looks can keep your hair, facial hair, tattoos
  and makeup.
- **Street faces and bodies swap properly**: a person's real face and body, no stretched faces or missing torsos.
- **Your look comes back after loading a save**, the makeup list no longer slows the game, clothes made for other bodies
  go on, an icon on every page, and update.bat works from a PowerShell 7 window.

New in 1.3.1:

- **Every outfit + body code goes on in full**, including over faces the game used to refuse clothes on (Mandy on
  Lucia, Dwnply on Jason). Paste it and play: the face, body, hair, hair colour, glasses and clothes all go on.
- **No more invisible or bald characters after loading a save** with a swapped face, and no empty character pictures.
- **Nothing undresses you**: if the game turns down a piece, what you have on stays on, and the rest of the code still
  goes on.
- **Makeup From Someone** on Face & Body > Makeup: anyone's makeup on you.
- **Character Looks and Body Layers work over a swapped face**, and clothes over a face are never taken back off.
- **The app is packed as a folder**, so Windows Defender no longer mistakes the installer for a virus.

New in 1.3.0:

- **Ready-Made Outfits** in the Wardrobe: every outfit of everyone in the game (uniforms, costumes, workwear, the
  story characters' clothes). Pick a person and one of their outfits: only the clothes go on, your face, body and hair
  stay. Switches on top choose whether their hairstyle and hair colour, jewellery, hats and glasses, shoes, and bags
  come with it.
- **Makeup** on Face & Body: makeup, brows, facial hair and their colours in one place.
- **More groups in Extra Pieces**: Crop Tops, Towels, Belts & Holsters, and Badges & Patches.
- **Jason's safehouse wardrobe works straight away** over a story face like Pooch's or Raymond's, with no save and
  load first.
- **Makeup over a face or body swap**: makeup the game had "no such piece for this body" for is tried in every pack,
  then the Wardrobe's own way.

New in 1.2.1:

- **The game's own wardrobe works over Jason's story faces**: a face like Pooch's or Raymond's comes with that person's
  whole outfit, and the game kept putting it back over a change made at a safehouse wardrobe. A change made there now
  stays on.

New in 1.2.0:

- **No limits**: try anything on anyone. Any face or body, any piece on any body, and nothing refuses or puts itself back.
- **Undo, everywhere**: **Ctrl+Z**, **R3 + d-pad Down**, or **X (Square)** in the menu steps back one change at a time:
  a swap, a clone, your clothes or your body shape, up to 30 steps. It's on every main page too.
- **A new in-game menu**: icons, a cleaner layout, and a **Face & Body** page with Face Swap, Body Swap, Clone Someone
  Near You, Body Shape, Undo and Reset to Original Lucia / Jason. **Restore Lucia / Jason (First Good Point)** is on
  every main page.
- **Face swaps look right straight away**, a person in the street's face fits properly, and your skin tone stays yours
  unless you turn on Apply Their Skin Tone.
- **Take Off Everything and Put Clothes Back work as anyone** (Vicki, Mandy, Valentina, any swap), and Put Clothes Back
  puts back exactly what came off.
- **Copy Someone's Outfit takes all their jewellery**, and the Wardrobe works over a face or body swap.
- **Works alongside mods that hook the game's dressing code**: no more "the game's dressing routines aren't where
  1.0.2.1 has them".
- **Codes**: an outfit + body code puts its face and body on even over a character look. Every older code still works.
- The app has a side bar with the library, the Discord, Quick start and About.

New in 1.1.3:

- **The install asks for your mods folder first**, before anything is installed, and checks it. The menu, its folder
  and ViceHook all go there and nowhere else. Earlier installers could put the menu in a folder your runner doesn't load
  mods from, so it never showed up in game. That was a bug, and it's fixed: update or reinstall, pick your mods folder,
  and your saves come along.
- **Default Lucia and Default Jason are Lucia and Jason again**: their own face, body, skin and hair from the game, with
  any look from someone else taken off (some players got Mandy or Valentina).

New in 1.1.2:

- **The hair and hair colour come with the face and body**: an outfit + body puts on the hair it was saved with, and
  codes from older versions bring the hair of the person whose face they bring. Their skin tone comes with the face too.

New in 1.1.1:

- **Share codes carry the whole look**: an outfit + body or body type code now brings the face and body that were
  swapped in, with their skin tone, hair and make-up, so whoever imports it gets exactly what you saved, not just the
  clothes.
- **Every code keeps working**: codes made with 1.0.0 and 1.1.0 still import, and codes from now on keep working after
  every update. Older codes that only had the person's name bring that person's face on your own body.
- **Updates replace the in-game menu every time**, even if the game is still open (it loads the next time you start the
  game), and the app tells you if the in-game menu is out of date and fixes it in one click.

New in 1.1.0:

- **Face Swap and Body Swap** (Body Shape): anyone's face or body on Jason or Lucia, picked from everyone in the game
  or the person nearest you. Only what you pick changes, with their skin tone if you want it, Undo, and Back to My Own.
- **Body types keep everything but clothes**: face, body, sliders, hair, make-up, nails and tattoos. Default Lucia and
  Default Jason are always there to go back to.
- **Copy Someone's Outfit** (Wardrobe): walk up to anyone and wear what they're wearing.

Also in it:

- Its own in-game menu: My Outfits, My Body Types, the whole Wardrobe, Body Shape and Restore Character, with Xbox
  and PlayStation controllers, keyboard and mouse. It runs beside your other mods.
- My Outfit + Body: an outfit and a body shape saved together and put on at once.
- The desktop app shares the same library, live: share and import codes, and it tells you when there's an update.

**Join the Discord** for outfits, body types and full looks other players made, ready to import, and to show off
yours: https://discord.gg/kd5SGZCt8M

See [CHANGELOG.md](https://github.com/relevant3131/outfit-body-manager/blob/main/CHANGELOG.md) for everything.
Check a download: its SHA-256 is in `OutfitBodyManager-<version>-SHA256SUMS.txt`.
