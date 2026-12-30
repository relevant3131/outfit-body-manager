# Changelog

Versions follow MAJOR.MINOR.PATCH. To release: change `VERSION`, add an entry here, push to main (the release workflow builds and publishes `v<version>`).

## 2.0.0 beta 39 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **The tile, row or tab you're on is see-through glass now**: its own look stays visible under the highlight. The emote wheel too.
- **Menu Size goes from 10% to 150%** (it stopped at 70%). 10% is as small as the letters can get: about 40% of the normal size on a 1080p screen, less on
  a bigger one. From 70% up every size is what it was.
- **New: Menu Length**, right under Menu Size. A small menu showed more rows and got long; now you say how long. 100% is as before, 10% shows about five
  rows. Pages with tiles don't change.
- "EST 2026" and "Designed by HannaMalviaFX" on the banner are smaller, in the menu and in the app.
- The credits, in the menu (Settings > About) and in the app, start with who made it: designed by HannaMalviaFX, founded by relevant3131. All the others are
  still under it.

## 2.0.0 beta 38 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **SolaceVI in your language: English, German, Spanish, Finnish, French and Russian.** Pick it in the menu under Settings > Language, or in the app under
  Settings > Language. It changes at once, and the menu and the app always use the same one. The first time it's the language of your Windows.
- **Your saves, share codes and names stay exactly as they are**, whatever language you pick. Friends with another language can use your codes.
- Names of clothes, hairstyles, animations and people stay in English for now. Search finds them by their English names.
- **The translations are new**, and people who speak the languages still have to look over them. A line that sounds wrong is quick to fix: how is in
  languages/README.md. A new language is one new file.
- Russian has its own lettering, Onest, because Sora has no Russian letters.
- The help and the installer name the right place for the menu's button: Settings > Open (Controller) and Open (Keyboard).

## 2.0.0 beta 37 (a very early test build, not a release)

- **SolaceVI's desktop app has the menu's look.** The same purple glass, rounded corners, switches and lettering (Sora), with the banner on its first page.
  One thing per page, in big plain words: My Looks, Add a Code, Updates & Fixes, Our Discord, Settings.
- **Everything the old window did is still there.** Combine is My Looks > More > Put an Outfit on a Character. Bodies, poses, scenes and menu themes are under
  More too, with one code or a folder of files for every look at once. Pin, rename, duplicate, Export File and Delete are on a look's own page.
  Quick start is How It Works, in Settings.
- **Add a Code tells you what's in a code before you add it**, and says so when it's broken or you have it already. Copy a code anywhere and the app offers to
  add it when you come back (Settings turns that off).
- Updates & Fixes says what's missing in the game, and one button puts it right.
- The whole app works with the keyboard, fits small laptop screens, and stays sharp at Windows' 125 % and 150 %. Hundreds of saves scroll smoothly.
- **Setup matches the app**: dark purple, white words, the same lettering. Its steps and what it installs are the same.

## 2.0.0 beta 36 (a very early test build, not a release)

- **It's SolaceVI everywhere now.** The mod's old name, Outfit & Body Manager, is gone from the menu, the app, the installer, the files and the help. In your
  mods folder the menu is `SolaceVI.asi`, and your saves are in the `SolaceVI` folder.
- **Your saves and settings come with you.** Outfits, bodies, characters, poses, scenes, themes and settings are copied from the old folder the first time you
  start the menu, the app or the installer. The old folder stays as it is, as a backup. Codes you shared before still work.
- **Never two menus at once.** The installer takes the old menu file out. If you put the new file in by hand and the old one is still there, the menu tells you
  which one to delete and waits.
- Updating from 1.4.3 works from its own Update button and update.bat, and with Setup.exe. The app moves to a folder with the new name the next time you run
  Setup.exe. Uninstalling removes files of both names, and never your saves.
- The install windows and Setup.exe have SolaceVI's look.
- **SolaceVI's desktop app: Export File and Import File.** Save a look as a .json file anywhere you like, and add one a friend sent you. Hold Ctrl to pick
  several and export them together. A file is checked before anything is added, a name you already have gets a number, and nothing is ever replaced. Files
  straight from the menu's library folder work too, from every version. A file has the look and its name in it, not your own folders or pins.
- Share codes keep which of someone's looks a swapped face or body was read in. Before, their first one came out.
- Two outfits that differ only in hair or makeup aren't taken for the same one any more when you import.

## 2.0.0 beta 35 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass. No feature is changed: everything is where it was in beta 34, and does the same.

- **A new look: rounder, and like glass.** Every pane, tile, row, card and message, the search, the letters to type with, the emote wheel. Your
  own theme's colors and see-through work as before.
- **The new banner**, whole and not stretched, with "EST 2026" over it and "Designed by HannaMalviaFX" under it.
- **Switches are round and slide** between off and on, Lock Controls too.
- **Pages slide in**, from the right going deeper and from the left going back, and the menu slides in and out too. It takes about 0.15 seconds, and a
  press in the middle of it counts at once.
- **New lettering, Sora**, in the menu and the app. Long names get a bit smaller before anything is cut.
- **The new icon** for the app, its windows and the installer.
- The menu takes fewer drawing steps than before.

## 2.0.0 beta 34 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Preview While Browsing works again.** It was switched off whenever you had somebody's look on, and forgotten at every start. Now it works as Lucia,
  as Jason and as either one's ped, in the lists of clothes, hair, hair colors, makeup, nails and tattoos, in Extra Pieces and in the search. Rest on a
  piece and it goes on, move on and it comes off, leave and you're exactly as you were. Nothing of it is saved, by you or by the game: an autosave
  waits for it to be off. Stay on a piece a moment longer and the body under it, or the hair's color, is drawn right too.
- The switch is on top of each list. It's still off until you turn it on, and now it's remembered after a restart.
- Costumes aren't previewed, and neither is a piece another mod has to build you again for.
- **Lock Controls stays on until you turn it off**, after closing the menu and after a restart too. With the menu closed the game has all of its controls.
- **Hair & Makeup is shorter.** The sliders for a hair and beard color of your own are out, and so is the Beard and brows group. Eyebrows and Brow Gel are
  under Hair now. Jason has Facial Hair and Facial Hair Color there too. A look you saved with a color of its own still loads in that color.
- **The ZexM rows are out of story mode for now**: copying your looks to ZexM, and Looks for ZexM. The looks you saved for it are kept, and in ZexM itself the
  menu is as it was.
- Stand Straight has no beta mark anymore.

## 2.0.0 beta 33 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Hold Hands: you lead.** In beta 32 your friend picked the way and the pace, and the hold slipped. Now they follow you, at your side: slow, normal or
  fast, and they stop when you stop. When you run they let go and run with you, and take your hand again when you walk. It goes for any two adults.
- **Hold Hands starts with one press** and stays on until you let go, get in a car, swim or get in a fight. When the hands slip apart they're asked to
  join again. The two other ways beta 32 tried are gone.
- The log says how long the hands were really together, and how well the two speeds matched.
- **Sitting and lying animations no longer float.** They started at the middle of your body, about a metre up. Ground ones now start on the ground. The
  ones for a chair, stool, bench, sofa, step, curb or ledge go on the one right next to you (behind, in front or beside), or on the edge you stand on,
  and face the right way. The same for people in the scene, a friend, the emote wheel, and the ones that sit with a drink or a phone.
- **Nothing to sit on?** Then it's the same kind of animation on the ground, and the menu says so.
- To lie on a bed, a sofa or a lounger, get on it first. Else it's the ground.
- **After sitting, the next animation starts where you stood**, not on the seat.
- Play Where They Stand puts a chair animation at a chair's height right where they are, ready to be moved onto one. Moving people and saved scenes are as before.
- **New, an early beta: Friend > Give.** Take out a drink, a snack or a cigarette, stand next to your friend and pick What You're Holding: it's handed over
  with the game's own call, the one Jason and Lucia use for each other. The thing itself goes to them, so it's gone from your hand. The game's story only
  ever does this between the two of them, so whether anybody else takes it is what this build is for. The log says what the game answered and who held it.
- **Give, with nothing in your hand:** a drink, a sandwich or a cigarette they get out themselves. They come along again after a while. Nothing of yours is used up.

## 2.0.0 beta 32 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Everything for a friend is on the Friend page** (Director, Friend): who comes along and going home on top, then what they wear and what they do.
- **All your saved characters can come along**, not only the peds: Your Saved Looks has the same lists as My Looks, with Jason, Lucia, Peds and your
  own folders, and LB and RB flip between Characters and Outfits. A saved Jason or Lucia comes as a separate person; the real ones aren't touched.
- **New: a saved outfit on your friend.** Pick one in Outfits. Its hair, makeup and tattoos go on too when it has them, else theirs stay. They keep it on
  after a mission. Their Own Clothes puts back what they came in. An outfit saved on a man goes on men and one saved on a woman on women; the
  others say so.
- **New: animations and poses on your friend**, or an animation on both of you at once. They stay put for it, and come along again when you stop it, walk
  off, get in a car or get attacked. They're never part of a saved scene, and Remove Everyone leaves them alone.
- **New, an early beta: Hold Hands.** It tries up to three ways while you walk slowly, stays with the one that works, and lets go by itself for cars,
  fights, water and missions. Nothing of it runs until you pick it. (Beta 30 waited for the game to start it, which it never did; that's out.)
- **Body Size starts at 100% for whoever you have on.** With a taller or shorter ped's body it started at 103% or 92%, because it counted from Jason's or
  Lucia's own size. Every height stays what it was, and older saves are read the same.
- **The menu's weather is as in beta 30.** Beta 31's change to it is out.
- **Still not on a friend:** face sliders, Body Size, Clothes Fit and Bounce.

## 2.0.0 beta 31 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **The switch between My Lucia and Lucia's Ped is off Home.** It's in Characters: My Lucia (or My Jason) is the first row in their folder and the
  ped is the first row in Peds, with a check mark on the one that's on. Both still save by themselves.
- The weather change this build came with is out again (beta 32).

## 2.0.0 beta 30 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **A friend's hair is the hair you saved.** Some saves name a hairstyle and a color first and hold the ones that were really on after them, and a
  friend got the first kind. They're dressed the same way as you are now, and built once as a whole, which is when the game chooses the color hair is
  drawn in. Hair colors mixed with the sliders show on a friend too.
- **New: Make Nearest Person a Friend.** The person next to you in the street, just as they are, no save needed. Send them home and they walk off,
  back to their own day. Bring Back brings them back looking the same, also after a mission or a restart. It skips people in cars or in a fight,
  police on duty, and anyone a mission or another mod needs.
- **Friend is in Director now**, under Who's in the scene. It's off Home.

## 2.0.0 beta 29 (a very early test build, not a release)

Tried in the game: walking, riding and fists work. A friend's hair could have the wrong style and color (fixed in beta 30).

- **New, an early beta: Friend.** One of your saved peds comes along in free roam. On Home, **Friend**, pick one: they come as you saved them, walk with
  you, get in the car with you when there's a seat, and help when you're attacked, with fists against fists and a gun against guns. Men and women, in
  any mix, whoever you play. One friend at a time.
- **They step away by themselves** for missions, activities and cutscenes, and come back when you're on foot in peace. Left far behind, or without a
  seat, they catch up when you get out. If they go down, Friend brings them back.
- **Nothing of yours is touched by it:** not your look, your saves, your Undo steps or the game's save. After the game is started again nobody
  comes by themselves; one press brings the last one back.
- **Not in it yet:** holding hands, hugs and kisses. On a friend the face sliders, Body Size, Clothes Fit, Bounce and hair colors mixed with the
  red, green and blue sliders don't show.

## 2.0.0 beta 28 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **A saved outfit or character stays on your own Jason or Lucia when it shares a piece with their ped**, hair above all. The check that keeps a
  ped's look from coming back by itself took it for the ped's and put back what was on before. It still catches the ped's look when that does come back.
- **A hat or glasses that come off while an outfit's hair goes on are put on again.**
- **Default Jason and Default Lucia, picked while you're the ped, count as your own pick**, so that hair is what's kept as theirs, and no color from
  the look before goes on it.
- **Quick presses of RB are no longer lost.** While this menu looked for RB + d-pad Down, a quick press never reached the game. The same went for
  LB, R3, L3, View and the d-pad button of the emote wheel, whichever you picked. Each press now counts once, also two or more in a row. RB with
  d-pad Right held, the game's character switch, isn't held back at all.
- **Buttons this menu uses stay out of the game:** LB, RB and X while it's open, both buttons of a combo until you let go, and the B that closes the
  menu or the wheel. Everything else is the game's again at once when the menu, the wheel or Lock Controls ends, not a moment later.
- **The extra LB choice in the game's character switch is out**, with its picture and its setting. The switch is the game's own again. Home still
  switches between your own look and your ped, and both stay saved.
- **SP Outfits has Jason, Lucia and Peds too**, by who each outfit was saved on. An older one that doesn't say it was a ped is under who it's for.
- **Your own folders are inside Jason, Lucia or Peds, not beside them.** A folder with a mix shows in each, with only that one's saves.
- **Keep It Under**, on every saved outfit's and character's options, moves it to Jason, Lucia or Peds by hand. Only its place in your list changes.
  No file is changed until you move something.

## 2.0.0 beta 27 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio, Solace Hair Salon and Solace Tattoo Parlor are out**, with everything that ran behind them in the game. This menu's own
  lists of clothes, hair, makeup and tattoos stay as they are, with every piece. Beta 26 still has the three.
- **What you pick in another mod's clothing menu goes on whoever you are** (Jason, Lucia, or the ped on either) and stays on through autosaves,
  switching looks and switching between Jason and Lucia. **This menu doesn't keep it until you save an outfit or a character here.** Then it's yours,
  as that exact piece. The two looks used to keep such picks by themselves.
- **After a restart without saving here, a ped has the clothes, hair, makeup and tattoos from before.** Jason and Lucia as themselves have on what the
  game's own save has, which can be a piece from a store or from another mod.
- **Nothing you had is lost to such a pick:** the clothes and hair it took the place of are kept, so nobody comes back without pants.

## 2.0.0 beta 26 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **The clothing studio, the hair salon and the tattoo parlor should open again where they never got past the wait.** In some starts of the game
  its story runs in a different place in memory than in others, and this menu turned that away. It takes its turn there as well now. Where they
  opened before, nothing about that changed.
- **Something always opens, after about 3 seconds instead of 10.** If the game's store menu doesn't come, the clothes open the old way by
  themselves, and for hair and tattoos this menu opens again on its own page for them. You don't have to start the game again for it.
- **The styles only people in the game wear are on the salon's and the parlor's shelves.** They were all left out: the game was asked where they
  go before it knew them.
- **The chair is really gone after a visit**, also when the game takes a moment over it.
- **If a menu still doesn't come, ViceHook.log says why** in enough detail to fix it.

## 2.0.0 beta 25 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Switching to a ped no longer fights with another mod that watches Jason or Lucia for looks worn there.** Such a mod builds them as themselves again when it
  sees one of those pieces. This menu now stays out of its way until it's done, and then puts the ped on once more, whole. If they're turned
  back after that too, you get your own Jason or Lucia, all of them, with their own sliders, instead of something in between. The ped stays kept:
  switch on Home to try again.
- **The ped's own hair color, brows and lashes stay.** They were swapped for near ones when the other mod had really meant the body.
- **A ped saved up to beta 22 gets their own body.** It was read off another look of the same person, who can be built differently. A ped that beta 23
  or 24 had filled in that way is put right at the next switch. The file from before is kept as two_looks.beta24.json.
- **One way the game could stand still while a ped's body went on is gone.** A log can't show where a game stops, so this may not be the one that
  happened. If the game ever stands still for 5 seconds now, ViceHook.log says where.
- **Characters saved with somebody's look now hold which face and body that was.** Until now such a save only had the number of the look, so on a
  VI:MP server the game picked one of that person's faces at random. Save a character again to have it in there. Nothing in this menu changes.

## 2.0.0 beta 24 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio opens right where you stand, without the dark screen and without the waits.** The game's store menu comes up as soon as
  the game has it, and you're back at once when you leave. The test piece that took a second of every first visit is asked for once now, and
  again only after the game was updated. It still goes dark when you have to be moved a few steps, or to a room of the game.
- **Solace Hair Salon and Solace Tattoo Parlor open the game's own barber and tattoo menus now**, with the real chair, where you stand. All our
  hairstyles, colors, makeup and tattoos are on their shelves: hair people in the game wear on tabs of its own, each tattoo with the others for that
  place on the body. The camera, the tiles and trying on are the game's own.
- **Only what you pick goes on you, and nothing is bought.** The button never gets to the game while a piece is highlighted. If the game sells
  one all the same, it's taken out of your save again before the game may save.
- **When the game's own menu doesn't come, the salon and the parlor of before open instead**, in the same visit.
- **With a ped's look on, the picture in all three menus is given that look**, and what you pick goes on the look.
- **In the app: your saves show in the menu on your own VI:MP server.** That menu has a Story Mode folder. While the app is open it copies the saved outfits,
  characters and bodies there, for the person who runs the server only. The saves themselves are only read.

## 2.0.0 beta 23 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Jason and Lucia have two looks each: their own, and a ped's.** The first row on Home says which one is on and switches to the other: My
  Lucia, or Lucia's Ped. Each saves by itself as you change it, so nothing you do to one shows on the other, and both are still there after a
  restart and after switching between Jason and Lucia. With a controller: hold D-pad Right, then LB (Settings: Look Switch on D-pad Right).
- **It replaces being a third person.** You're always Jason or Lucia to the game, so missions, the map, shops and saving work as they always do.
  Take Everything from someone in Swap and that's the ped. Women go on Lucia, men on Jason, so the height can be a little off. The last person
  you were in the betas before this one is there already as Jason's or Lucia's ped.
- **My Characters is in three folders: Jason, Lucia and Peds.** The saves you have are sorted by themselves, and each ped says who it goes on.
  One of Lucia's goes on as your own Lucia, a ped goes in the ped's place. Saved characters only change when you save or replace them.
- **Undo works for each look by itself**, and switching looks takes no steps.
- **Characters saved as a ped since beta 5 keep their shape** on Jason and Lucia: how that person is built is read off them where the save
  doesn't say it.
- **Undo after Face, Back to mine gives that person's face back.** With their body on, your own face stayed.
- **Clothes of a saved look never go on the other one** when you switch between Jason and Lucia while they're going on.
- Gone, since nothing needs them any more: Really Become Them, the third pick in the character switch, and Hide Mission Icons as a Ped.
- **In the app: one code for every look you've saved**, to move them to and from the menu on a VI:MP server.

## 2.0.0 beta 22 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Snow at Your Feet works on VISE before 1.1 too.** The ViceHook that comes with those versions turns down what it asks for, so the menu does
  that part itself there. Nothing changes with ViceHook or a newer VISE, and it still turns itself off when the game closes while starting.

## 2.0.0 beta 21 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **When the game's store menu breaks off as it opens, the game should go on.** On one PC the store of Solace Clothing Studio broke off while the
  game was building it, and the game closed a moment later. The game's own script had been left in the middle of that call. It's put back as it
  was now, and the visit ends like any other: you're where you stood, dressed as before, and the game may save again.
- **After that the row opens The old way by itself, and says so.** Also after a new start, until All is picked again. Solace Hair Salon and
  Solace Tattoo Parlor use the same store menu: they stay shut until the game is started again, and then ask once more before they open.
- **The log names what broke off**: the error, where in the game, who called it, and the last piece or name that was asked for.
- **The store menu asking who you are no longer lets other mods' scripts start in the middle of its turn.**

## 2.0.0 beta 20 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Hair Salon and Solace Tattoo Parlor are new, next to Solace Clothing Studio.** Each opens the game's own store menu right where you
  stand, for Jason, Lucia or a ped of your own. The salon has every hairstyle, hair color, beard, brow, lash, makeup and nail piece of the
  menu's own pages, the parlor every tattoo, piercing and grill, sorted by where on the body they go.
- **You sit down for it.** A salon chair or a tattoo chair is put where you are and you sit in it; for your back and the back of your legs you
  lie down on a table. The camera goes to the spot each piece is for; the right stick turns it and the triggers zoom. All of it is gone when you
  leave. When there's no chair to be had, you stand.
- **What you highlight shows on you, and only what you pick stays.** Pick a piece again to take it off. Hats, masks and glasses come off
  meanwhile, and in the parlor your clothes do, with underwear on. You're dressed again after it. Nothing is bought, and it's kept once you save
  it in this menu.

## 2.0.0 beta 19 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio opens right where you stand.** You're turned to the side with room for the camera, or taken a few steps aside when
  there's none or you're on a road, and after it you're on the exact spot you came from. In the dark, two soft lights stand before you.
- **When there's no room where you are, it goes to the white photo studio.** The room it used until now was never entered: the game called it
  ready while you stood in the yard before its door. A room counts only when the game says you're inside it now, and when none works you stay
  where you are and it says so.
- **The arm comes up for watches, bracelets and the rest of the wrist with a ped of your own too.** The store raises the arm of its own copy of
  Jason or Lucia, which is out of sight then. Your ped takes over that pose from the waist up while the arm is up.
- **2,374 plain black pieces are out of the studio.** They were no clothes but the bare shapes the game makes its pieces from, without a fabric or
  a color. Every one of them is there in its real colors. The 1,601 of them in Extra Pieces and Search are gone too. An outfit saved with
  one keeps it.

## 2.0.0 beta 18 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Every piece of clothing is in Solace Clothing Studio beside VISE too.** With VISE 0.9.10 it had 4,830 pieces instead of 33,032. For the
  clothes no shop has, the menu answers three of the game's questions about a piece, and the ViceHook that comes with that VISE refuses every
  such request (VISE allows them since 1.1.0). The menu's own way in, used wherever ViceHook can't help, only knew how the game's script
  commands start; it knows these three as well now, and the game's texts. Nothing of VISE's is changed, and with ViceHook, or a VISE that can do it, everything goes as before.
- **The studio's sections always have their names.** They only went in together with the clothes no shop has, so without those the store's
  menus were blank.
- **The installer doesn't talk you out of the real ViceHook.** With VISE and the real ViceHook both there, it asked "Set it aside?", also where
  both ran fine, and the menu lost what only the real one can do. Now it asks whether the game crashes as it starts, and changes nothing if not.
- **Body Part Sizes tells you the right thing on an older VISE:** it needs VISE 1.0.0 or newer. It said to run our update.bat, which can't help.
- **When there are fewer clothes, the menu says so in plain words:** how many of how many, and why, after the visit and on the studio's row.

## 2.0.0 beta 17 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio no longer stops the menu as the store opens.** On one PC both of the menu's scripts were stopped the moment the
  game's store menu came up, and the game stayed in the dark. The store menu had its turn before ViceHook had run the menu's scripts in that
  frame, so they ran in the middle of it and got in each other's way. ViceHook has its turn first now, nothing is locked while the game
  works, and should the menu's scripts still come by in the middle of a turn, they wait for the next frame. It's a matter of timing, so it
  could have happened on any PC and with any ViceHook.
- **Whatever goes wrong in the studio, the visit is ended properly:** its menu closed, you back where and how you were, borrowed pieces out of
  your wardrobe, and the game free to save. Before, a fault in it left everything as it was at that moment.
- **Leaving while the store is still opening** gives back what the game had loaded for it.

## 2.0.0 beta 16 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio no longer gets stuck on "One more try".** The game's store menu only gets its turn on the game's own thread, and
  the menu looked for the mark of one in too small a place: Windows puts it further down in some starts of the game, and then every turn was
  turned down. The whole first page is looked through now, a mod's own is still never used, and when one of the game's commands brings no
  turn in 2 seconds a second one is asked as well.
- **It never keeps you in the dark.** With no turn at all it gives up after 10 seconds, once, puts everything back and says so.
- **Back or Escape leaves while it's still opening**, and the dark screen says so.
- **Clothes come on faster on a ped of your own.** Most of the 0.7 seconds a piece took was the menu waiting after it was on already. That
  wait is gone, the pieces in the rows next to yours load ahead, and one you've scrolled past is dropped for the one you're on.
- **A piece shows every time you come back to it.** On your own ped it only went on the first time: looked at again, or picked again after
  you had put it back, it didn't. A pick that isn't on your ped is never counted as picked.
- **Sections have clearer names of their own**, such as Suit Jackets, Cat Eyes, Round Frames and Gym Shorts. Skirts are with the dresses.
  Every piece is still there.
- **The log says more** when the store menu gets no turn: which threads asked, and why each was turned down.

## 2.0.0 beta 15 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Clothes load on a ped of your own in Solace Clothing Studio**, a woman or a man. In beta 14 your ped was given each piece the way the
  menu's copy of Jason or Lucia wears it, without waiting for its files, so it counted as on and never showed. Your ped now gets what's
  highlighted, and what you pick, the way the Wardrobe puts a piece on. Pick a piece again to take it off.
- **Jason and Lucia are never left invisible.** After your own ped had used the studio, whoever was borrowed for it stayed hidden, and the
  game could show them to you like that at the next switch, next to the studio. They're put back seen, and where they had been. Jason or
  Lucia hidden for no reason is shown again after a few seconds, unless Invisible is on.
- **All** is the first row wherever a list is split by color, with everything of that list in it.
- **217 more pieces** of the game's own clothes: other versions of hats, glasses, tops and more that we have already. That's 33,207 in the
  studio. They have names wherever a piece is named; the menu's own lists are as they were.
- **A pick of Jason's or Lucia's is kept** even if the store menu itself noted none of what you picked.
- **The log says more**: each piece tried on your ped and whether it went on, what's picked, what the store menu is busy with, where a
  borrowed Jason or Lucia was, and which listed pieces this copy of the game doesn't have.

## 2.0.0 beta 14 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Solace Clothing Studio lists its clothes.** In beta 13 the game's store menu came up with nothing in it, so nothing could be picked. The
  menu begins at one main section, and our store had its 14 sections beside each other without that one. They're in it now, and our store
  is in the game's list of stores too. The studio looks at its own store the way the menu does before it opens, and says so when it's empty.
- **A section without a camera view of its own is fine.** The game's script counts on one, and none of ours has one.
- **Leaving it is safer.** The game takes its copy of Jason or Lucia away as the menu closes, and the studio still looked at that copy for a
  moment. It lets go of it first now, and the screen goes dark right then.
- **The log says what the menu shows**: which section, what's highlighted, how long a slow frame took, and every step of closing.

## 2.0.0 beta 13 (a very early test build, not a release)

Solace Clothing Studio, rebuilt. Not tried in the game yet; the checks outside it pass.

- **It opens the game's own store menu** now, with a store of ours in it, instead of the wardrobe screen. Every piece of clothing we know is
  there for Jason, for Lucia and for a ped of your own: 32,990 of them, all free.
- **14 sections** to begin with, from Tops to Loose Pieces, and one with the other gender's clothes. A long list is split by color, so none
  is over 240 pieces. The names are the ones the rest of the menu uses, so search, saves and favorites are as they were.
- **The old way** is still there: left or right on the row. The wardrobe screen opens as before, and so does Quick.
- As before: only what you pick stays on, nothing is bought or kept in your save, and Jason and Lucia are left as they were when you're a
  ped of your own.
- **Your saves are safe with it.** Outfits, characters and bodies saved with 1.4.3 and betas 7 to 10 were loaded with this one and with the
  version that made them: the same pieces on, and no file changed. The one difference is wanted: since beta 10 an outfit's tattoos and
  makeup go on a ped of your own too.
- Beta 12 is in, and the studio brings a piece's files in before it asks for the piece too.
- Not in it yet: the salon and the tattoo parlor, and a room of its own.

## 2.0.0 beta 12 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Hair and other pieces on a saved character load** when that character is the first thing you put on. The game only knows many pieces of its
  own people once the kit they come from is in. The menu asked for them before that, and the game then refuses them until a restart. The kits
  come first now, for every piece on a character, an outfit or Undo, not only hair.
- **A piece that didn't load isn't given up on until a restart.** Pick it again after 20 seconds and it's waited for again. When something else
  already spoiled it, the menu asks for it in a second way.
- "The game didn't load" is said once, not at every pick.

## 2.0.0 beta 11 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **Hair colors show at once**, on every hairstyle. As a ped of your own, colors from the shops' part of the list were worn but not drawn until
  something else redrew the ped, like another hairstyle or Take Off Everything. The game only draws a hair color when it builds the ped as a
  whole, so every hair color, hairstyle, beard and beard color you pick does that now, and so do a saved outfit's own hair and Undo. Beta 10
  guessed the nearest color instead, which was often wrong. That's gone, and what it had written down isn't used.
- Pick a few colors quickly and only the last one is built.
- **Solace Clothing Studio as a ped of your own**: Lucia (or Jason) stood beside your ped, and the clothes went on her. The game's wardrobe
  screen dresses a copy it makes of them. That copy is out of sight now, your ped stands in its place, and what you look at and pick goes on
  your ped.
- No more "removed from your inventory" messages for the clothes the studio borrows.
- **Every piece is on the studio's shelves**, also when another mod lists it. About 11,700 of Lucia's were left out next to such a mod, so
  sections like Bikini Tops looked short. The log counts each shelf.

## 2.0.0 beta 10 (a very early test build, not a release)

Hair, tattoos and the first walking styles. Not tried in the game yet; the checks outside it pass.

- **Tattoos on a saved outfit** were gone when it went on a ped of your own. An outfit's tattoos, makeup, beard, nails and grillz go on them
  with its clothes now, as they do on Jason and Lucia. Undo puts back the ones from before, and a piece the game refuses is said. Lipstick
  on a saved ped stays on too.
- **Hair colors on every hairstyle.** Hair of the game's own people, like Andy's pigtails, kept its own color whatever you picked from the
  list, and the menu said it was on. The color is drawn on it now, and stays with that hair. Hairstyles from the shops are left as they were.
- **Put Clothes Back** on a ped of your own is about clothes: it no longer brings back the hair, makeup and tattoos from before.
- **Hair Color** is right under Hairstyles as a ped too.
- **Walking Styles**, on Characters under Bodies: walk like one of 21 people from the story or 12 kinds of people, and More Walks has every
  other one in the game. Jason, Lucia and each ped of your own keep their own pick. Your own walk comes back by itself with a weapon out, in
  a fight, in water, in a car and on missions.
- **Back to Lucia (or Jason)** is off Home and at the top of Characters. The character switch still has it.
- Lucia's own hair color from the sliders was forgotten after a restart. It's kept now.
- Betas 8 and 9 are in, and in the studio a piece you only look at shows on a ped of your own.

## 2.0.0 beta 9 (a very early test build, not a release)

Not tried in the game yet; the checks outside it pass.

- **No mission icons as a ped**: while you're somebody else, the story's missions are off the map and the minimap. They're back the moment
  you're Jason or Lucia. Only the icons: nothing of the story changes. Shops, safehouses, activities and your waypoint stay. Settings has a
  switch for it.
- It can't cost you a mission's icon: they're all back the moment a mission starts, objectives and drop-offs are never touched, and it tries
  one icon first to see that it comes back.
- **Restoring Jason leaves Lucia's look on, and the other way round.** It came off both, so the other was built again at the next switch.
- The last person you were is in the switch after a restart too, as you left them (it was so before; now it's tested).
- Beta 8 is in.

## 2.0.0 beta 8 (a very early test build, not a release)

Solace Clothing Studio opens as whoever you are, also as a ped of your own (the third pick in the character switch). Not tried in the game
yet; the checks outside it pass.

- **As a ped of your own**, man or woman: you stand in the studio as them, and what you put on in the game's screen goes on them at once. What
  you select stays on them; what you only look at doesn't.
- The game has a wardrobe for Jason and Lucia only. So one of the two opens it for you, out of sight, and gets everything back: the clothes
  they had on, their wardrobe and where they stood. Nothing you pick for your ped lands on them, and nothing of theirs on your ped.
- A piece you only look at shows on your ped while you look, then it's gone.
- **Switching to Jason or Lucia** after it shows them with your last edits, and nobody is made or built again for it.
- If something cuts the studio short (a death, another save), you're Jason or Lucia as they were, and your ped is in the character switch.
- Beta 7 is in.

## 2.0.0 beta 7 (a very early test build, not a release)

The first fixes from beta 5 in the game. These are not tried in the game yet; the checks outside it pass.

- **Chest and butt twice as big** on a saved character that makes you a ped: the save holds that person's shape as it was put on Jason or
  Lucia, and it went on top of a ped who has it already. It's the same body as when you saved it now, also when it's put on again and again.
  Saves made in beta 5 with the bigger body come out right by themselves.
- **The minus side of the body sliders** on a ped takes from what they have before it goes below that. Where the game has no less for a part,
  the slider stops at none and says so.
- A person saved by their pieces, face and body, makes you a ped of theirs too, where Jason or Lucia could be refused some of them.
- Loading a character whose body hadn't fully gone on no longer shows its shape on you for a moment.
- Beta 6 is in: every piece of clothing in the studio, and leaving it changes only what you picked.

## 2.0.0 beta 6 (a very early test build, not a release)

Every piece of clothing in Solace Clothing Studio, and leaving it changes only what you picked. Not tried in the game yet; the checks
outside it pass.

- **All the clothes**: 16,747 pieces for Jason and 16,256 for Lucia, where beta 4 had about 2,500. The shops' clothes, 787 found ones (picked
  up, rewards, story pieces and ones no shop sells), and some 28,000 only the game's people wear. Each is on the shelf of the shop piece it's
  most like; belts, bags and badges are with the necklaces.
- The row says how many there are: **All** is the default now, **Quick 600** opens fastest. The menu reads them from your own game files the
  first time you open it, in the background. When it can't, the studio opens with the shops' clothes and says so.
- It needs no other clothing mod, and works beside one.
- **Leaving it** took off everything but the piece that was changed, on a ped you look like. Everything you came in with stays on now, but
  for what a pick takes the place of; what a onesie covered comes back when it's swapped away.
- **Looking at a piece** is only a look: one counts when you press the button for it.
- **Leaving is faster**: you're back first, and what the studio borrowed is put away while you play. The game's saves wait until that's done.
- While you're somebody else for real (beta 5) the studio stays shut and says why: it's Jason's and Lucia's own wardrobe.
- Beta 5 and beta 4.1 are in.

## 2.0.0 beta 5 (a very early test build, not a release)

Be somebody else for real: neither Jason nor Lucia, and a man or a woman whoever you were before. Not tried in the game yet; the checks
outside it pass.

- **Everything** (Swap), the person near you and a saved character with somebody else's body now make you a ped of theirs in free roam.
  Jason and Lucia wait untouched, with all their edits, and nothing you change on the ped lands on them.
- **Back to Jason / Back to Lucia** is the first thing on Home while you're somebody else. Undo steps back there too.
- Clothes, hair, makeup, tattoos, body and face sliders, longer or shorter parts, saved outfits and Save My Character work on the ped. The
  nose, lips and brow sliders, a face or body by itself, the game's own wardrobe and Solace Clothing Studio stay Jason's and Lucia's.
- **Missions** need Jason or Lucia, so you're them again by yourself when one starts, and after a death or a game load. Taking everything
  from someone during a mission only changes how Jason or Lucia looks, as before. **Really Become Them** (Swap > On You) switched off makes
  that story safe way the only one.
- **Saving**: autosaves wait while you're somebody else, and with ViceHook 0.32 or newer the pause menu's Save too. With an older one, go back
  to Jason or Lucia before you save.
- **A third pick in the character switch**: hold D-pad Right, and the last person you were is beside Jason and Lucia, on LB. As them, RB
  brings you back. The game's own switch between the two is untouched. Settings can switch it off.
- **ZexM**: what the test build for ZexM had is in this menu too (your own server only; its looks are under My Looks there, and under My
  Looks > Saving Options in story mode). Picking somebody of the other gender says what to do, and they go on by themselves once ZexM has
  made you one. tools/zexm/obm_ped is a small script for your own server that does that with one command.
- The installer sees VISE (from 1.4.4).
- Beta 4.1's fix is in too: a saved piece comes back as exactly the piece it was.

## 2.0.0 beta 4.1 (a very early test build, not a release)

Beta 4 with one fix: a saved piece comes back as exactly the piece it was, whatever put it on. Not tried in the game yet; the checks
outside it pass, with every version of every piece in our other lists and 3,000 in none of them.

- A camo hat put on with another mod and saved here came back as another cap, then as no hat at all, by turns, with "the game has no
  version of it for this body". The save had the right hat: the menu put on a stand-in, a similar piece that 30 hats share. 3,136
  pieces have one.
- **Saving** writes down the item and the version the game itself holds for each piece of clothing, also when our lists don't have that
  piece or that version of it, and for a shop's piece worn in a version the shop doesn't sell.
- **Loading** puts on that item in that version and nothing else. A similar piece never goes on in its place. The same item on in another
  version is changed for the right one, and "is it on" goes by both.
- **When one can't go on**, the notice says why: the game didn't load it, refused it, or has no version of it for this body.
- **Picking one of those pieces in our own lists** puts on the piece itself. Only when the game can't, a similar one goes on, and the
  menu says so.
- A piece no list of ours has shows as "Hat (not in our lists)" instead of a number.
- An older save that holds a piece without its version gets the piece back in the version our lists have. When there are several, the menu
  says it may be another one: put the right one on and save again.

## 2.0.0 beta 4 (a very early test build, not a release)

An emote wheel, and a lock for the game's controls. Neither has been tried in the game yet; the checks outside it pass.

- **Emote wheel**: hold D-pad Left (Y on a keyboard), point with the right stick or the mouse, let go to play it on yourself. The X in the
  middle does nothing, Stop at the bottom ends an animation. Seven to a wheel so the names stay readable, and as many wheels as you fill:
  LB and RB (Q and E) turn to the next.
- **Favorites**: in Director > Animation, press Right on any animation (or click its star). They're kept in a file of their own,
  emote_wheel.txt, and Director > Animation > Emote Wheel lists them.
- With something on the wheel, holding D-pad Left on foot opens it in place of the game's radio menu. A tap still does what it did, and in
  a car, while aiming or with the phone out the button is all the game's.
- **Lock Controls**, always at the bottom of the menu: click the right stick, or press C. While it's on, only walking and looking around
  reach the game; the menu's own buttons keep working. It switches only when that button is pressed by itself, and ends when the menu closes.
- Settings has the buttons for both.

## 2.0.0 beta 3 (a very early test build, not a release)

The new menu looks like its drawings now. Not tried in the game yet; the checks outside it pass.

- **Real glass**: every pane has a bright edge, a fine line inside it, a slanted shine and a fade from lighter plum to deep purple.
- **My Looks** says what's on you: the outfit and the character by name, a tick and "On" beside them in the lists, and how many you have
  on each tab and on Home. An outfit has the tick only while exactly its clothes are on you. A character has it while your face, body,
  hair, makeup and tattoos are as they were when you put it on or saved it, whatever clothes you wear.
- **Blur the Game** (Settings) makes the menu frosted glass. The blur is ViceHook's and is off in its settings, so the row asks first, then
  switches it on for you (one line in ViceHook.ini, in_frame=1); start the game again to see it. Switching it off puts the line back.
- Bigger names, arrows and numbers, and lighter lists: a line between groups where a title said nothing new.

## 2.0.0 beta 2 (a very early test build, not a release)

A whole new menu, designed by Hanna (malviafx). Nothing of the old one is gone, and saves are the same files. It hasn't been tried in the
game yet; the checks outside it pass.

- **The look**: squared panes of see-through purple over the live game, a picture on top, tiles on Home, plain lists everywhere else, one
  short help line for each row, and lettering of its own.
- **Home** has nine tiles: My Looks, Swap, Clothes, Hair & Makeup, Body & Face, Director, Weather, Undo & Fix, Settings. Everything is at
  most four presses away, most things two.
- **My Looks**: outfits and characters side by side, LB and RB (Tab on a keyboard) flip between them. How saving works, and saving to the
  game's own wardrobe, are on one page, Saving Options.
- **Swap** is one page for what used to be Face Swap, Body Swap, Full Swap, Makeup From Someone, Body Hair From Someone, Ready-Made
  Outfits and Copy Someone's Outfit: pick a person (or whoever is near you), tick what you want from them, Put On. Several at once are one
  step for Undo. LB and RB go to the next person with the same squares ticked. The other tab says what's on you and puts it back.
- **Clothes** has every list on one page, jewelry with it. Solace Clothing Studio is the third row. **Hair & Makeup** and **Body & Face**
  are one page each, tattoos and skin with the body. **Weather** has every kind on its page. **Undo & Fix** has Undo and every way back.
- **Sounds**: soft keyboard clicks for moving, opening, selecting, going back, saving, and what can't be done, made for this menu.
  Settings > Menu Sounds has how loud, and off.
- **Settings** is one page: buttons, color, how see-through, side, size, sounds. A theme of your own can color this menu too.
- Holding a direction down in a long list goes faster and faster.
- **The old menu is still there**: Settings > Use the Old Menu, and back again with Use the New Menu in its Settings.

## 2.0.0 beta 1 (a very early test build, not a release)

Solace Clothing Studio didn't open in its first try in the game: something had already changed one of the game's own clothing commands,
and 1.9.0 left a changed one alone. This one hasn't been tried in the game yet; the checks outside it pass.

- The five commands it answers for are taken over at the very start, before you're moved and before anything is booked, on top of another
  mod's change when there is one: both work, the studio first. When that can't be, it says so at once, and names the mod when that's known.
  The log has what each of the five starts with, and whose jump is there.
- It opens and closes faster. The room is asked for as soon as the row is chosen, the shelves are filled while it loads, the spot in it is
  known instead of searched for, and you're on the way back while everything is put right. Short list has up to 600 pieces and only shelves
  that show already, so nothing has to be booked for it and taken out again. The log has the time of each step.
- The room stays in the game's memory once it was used: the second time in a row it didn't load again. After 8 seconds instead of 20 the
  studio opens where you stand, and says so.
- Your car comes along out of sight and is put back where it was: the game had taken it away meanwhile. If it's gone anyway, one of the
  same model is put in its place, and you're told.
- A piece put on from another mod's own shelf in there goes out of the wardrobe again with the rest.
- Betas: called "2.0.0 beta 1" in the menu, the app and the log. The app and update.bat offer the real 2.0.0 to a beta, and never send it
  back to an older version.

## 1.9.0 (a very early test build for 2.0.0, not a release)

On top of 1.4.3, one new row on Home. Untried in the game.

- **Solace Clothing Studio**, in testing: the game's own wardrobe screen from anywhere on foot, in the game's own photo studio (Jet Set
  Photography; its car showroom, then where you stand, when that can't be used), with the shops' clothes on its shelves. Short list opens
  with up to 400 pieces, Everything with all of them (about 2,300 for Jason, 2,500 for Lucia).
- What isn't owned is only shown as owned. It's booked, free and without a message, when it's put on; one piece for each shelf that would
  be empty is booked to begin with, since the game leaves those out.
- Nothing of it is meant to end up in a save. The game's saves wait from before the first piece until the wardrobe has been compared,
  record by record, with how it was. The first piece of a session is taken out again before anything else is booked, and if the game doesn't
  let go of it the studio doesn't open. When it can't be made as it was, the saves stay held until the last save is loaded.
- What's on when you leave stays on the character you wear, as any pick of the Wardrobe, and is kept only once it's saved in this menu.
- You're put back on the same spot, facing the same way. Not in a vehicle, on a mission, while wanted, or as a full-swap ped.
- Everything it relies on in the game is checked first; when something differs the row says so and nothing else changes.
## 1.4.4

An installer fix. The in-game menu is the same as in 1.4.3. Not confirmed on a player's PC yet; the installer's checks on Windows pass.

- **The installer sees VISE when the mods folder isn't beside the runner's program.** VISE brings its own ViceHook, and two in one game
  can crash it, so no second one goes in (since 1.3.5). It only looked right above the mods folder. Vodka's can be in AppData, with VISE
  beside vodka.exe somewhere else: there a second ViceHook was offered. Now it looks beside the program Vodka's launcher starts, or else
  beside the runner's programs on the PC, and asks when some have VISE and some don't. With no VISE nothing changes.
- **A ViceHook.dll that's there besides VISE's**: the installer asks, and on a yes sets it aside under another name in the same folder
  (ViceHook.dll.off). Never deleted, never without the yes. Before, it only said to take one out by hand.
- **Where VISE's installer moved the menu into VISE's plugins folder**, the new menu goes there, not into the mods folder as a second copy.
- A VISE with no ViceHook of its own no longer counts as having one: ViceHook is offered then.
- The app no longer says "ViceHook not installed" when VISE's is in use. The Linux installer leaves ViceHook out beside VISE as well.

## 1.4.3

A crash fix. Not confirmed in the game yet; the checks outside it pass.

- **The game no longer closes about a minute in** (a report on Vodka 0.9.2 with VISE: "the game crashes after a few minutes", and 1.3.8
  is fine there). The log stops inside the menu's own lines about speed, new in 1.4.0, which are written 60 seconds after the start: the
  next one asked ViceHook for every person, vehicle and object in the world, only to count them. VISE's stand-in for ViceHook answers
  that by having the game make a script handle for every one that has none. That it stopped there is what the log shows; that the
  handles are why is what the code says, not seen happen. The count is gone, a build that has it again fails its check, and the speed
  lines only read Windows' own counters now. A report of 1.4.0 closing the game after a minute fits this too.
- **larp-more-better 0.9's own copy of the game is known** (a report: "needs game build 1.0.2.1", no clothes went on). It has the same
  number, the runner's own part behind the game's, so a larger size, and a jump at the start of some routines. The menu asked for the
  exact size. A larger copy counts now when all 38 places the menu goes by hold what 1.0.2.1 has there, or that jump with the rest of
  the routine after it; one byte that differs and everything that goes by address stays off, as before. The log says which it was, and
  what differs. The plain copy is checked as it always was.

## 1.4.2

A small fix right after 1.4.1 (1.4.1 part 2). None of it has been confirmed in the game yet; the checks outside it pass.

- **Tattoos bought with somebody else on Jason or Lucia stay on** (a report: a tattoo from another mod's page "shows in our menu but
  not on her body"). Buying one starts a save of the game's, and the tattoo goes on while that save is written. The look at your
  character after a save took it for something the game had put on by itself, and took it off again. The same went for nails, makeup,
  brows, hair, its color, jewelry and clothes picked in those few seconds, in the game's own shops too. Now what the game's wardrobe
  newly lists as worn, and what can't come from the outfit the game holds for them, counts as picked: it stays, in place of what it
  replaced, and what you took off there stays off. What the game fills in by itself still comes off again. For Jason and Lucia, with a man's or a
  woman's body on. In 1.4.0 and before as well.
  A second test build adds what the first one missed (a log of it: four tattoos bought, one stayed): the piece is listed as worn just
  before the save starts, so the list of a few seconds earlier is what counts; one bought while the look is being built isn't taken
  off at the end of that build; and one bought after another no longer takes that one off. They stay with the look like one put on
  with this menu, until taken off here or there. The log says of each how it was seen.
- **Buying a tattoo or a hairstyle leaves the clothes alone**: with somebody else on, clothes the game's wardrobe didn't list came off
  with it (shades, a top, shoes and shorts in that log), and a hoodie of Lucia's own that the game put on by itself stayed on.
- **A garment from another mod that you had worn before is sharp too**: worn once only for now, then put on again another day, it was on
  the list of what stays off, so it was left out when the clothes go on again in full detail, and stayed blurry until it was saved. New in 1.4.1.
- **Wearing Now over somebody's look lists only what's on them**, not a tattoo or piece that only the game's wardrobe says is worn.

## 1.4.1

None of this has been confirmed in the game yet; the checks outside it pass.

- **ZexM, the multiplayer** (beta 0.4.2): the menu knows when ZexM runs the game. It works on a server you host yourself, on the same
  PC, and stays off on any other, where ZexM gives the owner no way to allow it yet. On your own server nothing goes back on by
  itself, because the server dresses you when you join: pick your outfit again after that. Your story mode looks and restore points
  are kept apart, so neither lands on the other. Nothing changes in story mode. Not tried in the game yet.
- **Your ZexM character gets the clothes** (Nate: a shirt "went on lucia" and never showed): in ZexM you're neither Jason nor Lucia, and
  the Wardrobe dressed the game's own Lucia, who is still there out of sight. The Wardrobe, its search, Copy Someone's Outfit,
  Ready-Made Outfits and your saved outfits now work on the character you control. The sliders and Restore Character still only work
  on Jason or Lucia, and say so.
  The menu looks again 3 and 12 seconds later and tells you if a pick didn't stay on; ViceHook.log has both. Not tried in the game yet.
- **Be anyone in ZexM** (Nate: "outfits are loading but the body is still the previous spawned ped"): a ped you choose, someone near
  you or a saved character goes on your ZexM character whole: face, body, skin, hair and clothes. It's the game's own look put on the
  character ZexM made, which is never swapped for another. So your height and body sliders stay as ZexM has them, and a man's look
  needs a man there (a woman's, a woman): change that in ZexM's own character screen. Not tried in the game yet.
- **Nothing of ours runs while ZexM loads you** (Nate: "i cant load in now"): on your own server the menu now waits until ZexM is done.
  Walk around for about 15 seconds after you join and it's ready. It waits again after each join and each change of person. Back to My
  ZexM Character is always there now, and the menu tells you once not to press Save in ZexM's own character screen (/perso) with a look
  from this menu on: ZexM would keep that look and may not be able to load it. On a server that has you as Jason or Lucia the same pages
  work on them too, and nothing of the story's own way of switching them runs there. Not tried in the game yet.
- **SP Characters, SP Outfits, MP Characters and MP Outfits**: My Characters and My Outfits are the SP ones now, with a one-person
  icon and every save still in them. The MP ones, with a three-people icon, are lists of their own for ZexM. What you save in ZexM goes
  there. In story mode you can save into them too, and they say that they go on in ZexM.
- **Convert to MP and Convert to SP**, on each save, and Convert All on each list: a copy in the other list, with the original as it
  is and no doubles when you do it again. An old character save that doesn't say whose face and body it has is named, and needs one
  step first: put it on in story mode, then Save My Character in MP Characters.
- **Search All Clothing**, at the top of Wardrobe > Clothing: one search over every list there and Extra Pieces, in a field that finds
  with every letter you type. A name, a color or a kind of clothing, or several words (black jacket). The shops' clothes come first,
  then the extra ones under "Extra pieces - may not work", each with the list it's from, and a result goes on or comes off right there.
  It lists what fits who you're dressing (all of it with Both Genders on), the first 60 of each and more with Show More. A slip still
  finds it (leapord), and so do words the game doesn't use (trousers, purse). The last six searches are there to pick again. Most extra
  pieces only have numbered names, so a color finds few of them: Preview While Browsing shows them on you from the results.
- **Typing with a controller**: letters to pick beside the menu, for the search and wherever a name is typed.
- **Clothes stay sharp after a load** (a leopard coat went on sharp and turned to low quality a few seconds later): with someone
  else's face or body on, the character is built once more as a whole after the clothes are on, and that build asks for them in
  fewer levels of detail. They go on once more over it in every level, all at once, with nothing taken off: the shops' clothes, the
  ones only in the menu's other lists (the coat is one: the first test build of this left it out), and any other the game tells
  the exact version of. The log says which levels of each piece are loaded before and after, and 1, 3, 10 and 30 seconds later.
  When the game builds the character again by itself (after a wardrobe page, for one), they go on once more too, six times in ten
  minutes at most.
- **Clothes another mod put on** are saved with their exact version as the game holds it, whichever mod it was, also the ones in no
  list of the menu's; one the game can't put back is named when you save, over someone else's look too. They're only on
  for now, until you save them as an outfit or a character: with someone else's face or body on, the outfit the game holds for
  Jason or Lucia could bring one back later. What they had taken the place of, pants too, is back once they're gone. Nothing of the other mod's is
  read, only what's on your character. ViceHook.log has a line for each piece that lands without this menu: item, place, variant
  and the list it's in.
- **When the game stops taking clothes over a saved character** (every top picked was refused, and so was what she had on): a refused
  pick now checks that with a garment that's on, and if nothing is taken any more the character is built again in the same look, with
  everything they wear, and the pick has another go. One piece that's refused by itself changes nothing. Not in a mission, and not
  again for two minutes if it didn't help.
- **Safer on a runner's own copy of the game** (a new Tequila makes the menu say "needs game build 1.0.2.1"): making a
  character or an object checked only the game's number, and then called code by its place in the game. It checks the size too now, as
  every other part of the menu did, and goes by ViceHook's own calls when the copy is another one. Body sliders and saved pieces by
  their key still need the classic version. The log says which game is in memory.
- **The video memory is no longer asked for in a release** (one report says 1.4.0 closes the game about a minute in). It was new in
  1.4.0, only for the log, and first ran 60 seconds in. Not known to be the cause: there's no log yet.
- **A Body Shape slider back at 0 gives Jason's or Lucia's own body back** (a report: "Setting the sliders to 0 doesn't bring back
  Jason's own size"; the same for every body slider). Four ways it could go wrong: the game built them again
  with the slider's value still on, and the menu had forgotten it was its own; the slider was set to 0 while that part wasn't on the
  body (under clothes); their own value was read while they had somebody else's look on, and kept as theirs for good; and an own
  value further out than the sliders go was cut off. Their own values are also read again when the first slider moves on a body
  nothing is set on, so a wrong one kept by an older version mends itself after a restart of the game with every slider at 0. The two
  testicle sliders have matching names now, Left and Right Testicle Size.
- **25,669 more pieces**, in Wardrobe > Extra Pieces and Hair & Body: the other colors and versions of the clothes, shoes, hats, jewelry,
  makeup, nails and tattoos the game's people wear. Clothes stand beside the versions already there (Sneakers 17, style 9). No piece is
  listed twice, and none is there whose body isn't known, or that's made for a child or another body. The game knows most of
  them only while somebody who wears one is loaded, and who that is isn't known for the new ones: the menu looks among the people who
  wear the piece's other versions and its model, for up to 12 seconds, goes on where it stopped the next time you pick it, and
  remembers who it was (who_wears.txt). Going back, closing the menu, picking something else or saving ends that at once, and what
  you wear isn't touched before the piece is there. A saved outfit or character gets 5 seconds for all such pieces together, and
  Preview While Browsing doesn't look for them. They may not work for now. A test build's Clothing Scan finds out who wears them first.
- **Clothing Scan, in test builds only** (Settings; for finding the clothes the menu doesn't list yet: thousands of colors and versions
  the game's people wear). It goes through the looks of every grown person in the game, a few at a time on a hidden person, and adds
  each piece it sees to clothes_scan.txt: what it is, who wears it and whether the menu has it. Nothing goes on Jason or Lucia and
  nothing is saved. Stop it and carry on whenever you like, after a restart too; it waits during missions, loading screens and driving,
  and lets anything you pick go first. A release branch's build doesn't have it. tools/research/scan_rows.py makes the menu's rows from
  the file: no piece twice, the colors of one piece together, each in its own list.

## 1.4.0

- **Less work in the background**: after an autosave that changed nothing on your character, they aren't built again (about 2
  seconds each time, up to three times in 10 minutes). The hidden person kept for a look you wear is moved along only when you've
  gone somewhere, not every 5 seconds, and is made once when the game loads, not twice. Over a swap only the wardrobe of the one
  you play is read. With the nose, lips or brows sliders set and someone else's face on, the search for your own head comes less and
  less often, not every 20 seconds for as long as you play. A hidden person the game was too late with is removed.
- **What the menu costs is in ViceHook.log**: a few lines a minute after the start, then every 5 minutes: frames a second, this
  mod's own time and what it holds, every plugin's time as ViceHook counts it, and how full the PC is. The first line names the
  test build it came from.
- **Every hairstyle the game's own people wear**: 419 that no shop sells, for men and women, the story characters' too, behind
  one new row on the Hairstyles page, More Hairstyles, sorted into groups (Bobs, Braids & Cornrows, Dreadlocks, Ponytails...).
  The same row on Facial Hair, Facial Hair Color, Makeup and Tattoos, and More Hair Colors on Hair & Body: 99 beards, 337
  hair and beard colors, 291 makeup and 1,504 tattoos, sorted by kind or by where on the body they go. Preview While Browsing,
  Search and Both Genders work there too. They're saved in outfits, characters and share codes like any other piece, and one
  you take off stays off. The lists themselves are as they were.
- **Brows, lashes, body hair and skin details** the game's people wear, 763 of them: Eyebrows and Lashes on Hair & Body; Body Hair
  (chest, body, legs, armpits...) and Skin Details (freckles, moles, acne, tan lines, sunburn, scars, bruises, dirt, body paint...)
  on Face & Body, with their colors, in groups. Take one off and your own comes back. Characters and their codes hold all of
  them, outfits the brows and lashes. The game's own change of clothes doesn't take these, or tattoos and makeup, off for good.
- **The men's pieces of these lists go on**: chest hair, body hair, beards, men's hairstyles, tattoos and the rest, 1,867 in all,
  were asked for in a way the game has nothing for, so picking one took 8 to 12 seconds and ended in "didn't load". One that
  still doesn't come in by itself is fetched with somebody who wears it, and one the game can't load says so in a few seconds.
- **Messages name who you look like**: with someone else's face or body on, a message about a piece says their name, not Jason or
  Lucia.
- **Lipstick, eyeliner and eye shadow a person came with can be taken off** in Wearing Now (they were put straight back as part
  of the face), and tattoos and makeup of the game's people have names there.
- **Saved characters and outfits load much faster**: a load goes straight to the save you picked. The clothes and hair you had
  on aren't put back first, changing from one saved person to another no longer goes by way of your own Jason or Lucia, all
  the clothes load together, and the character is built once at the end, not two to four times.
- **Dressed when the game loads**: with someone else's body on, the clothes you had on over it went on after a load one piece at a
  time, behind the skin details, body hair and tattoos, so you could stand there undressed for ten seconds and more. All the files
  are asked for together now, the clothes go on first, and what the look came in stays on until yours are ready. A piece the game
  refuses no longer holds up the rest: it's tried again at the end.
- **Feet flat on the ground on a shorter body**: when the game keeps standing you as tall as before, it tips the feet to reach for
  the ground. The whole sole lies on it again, heel to toe and side to side, on slopes too, pointing where the game has it, and
  stays so after a load, a switch to the other lead or a change of clothes. A height stopped at 97% or 100% by an older version is
  put right with the first load.
- **Straight legs on a taller body**: the hips weren't raised far enough, so the knees bent more the taller you made someone,
  by about 5 degrees at 3% and 10 at 10%. They stand as they do at their own height now, up to the top of Body Size, and still
  do after a switch to the other lead and back, where this menu's size could be taken for the game's.
- **Cloning someone near you is quicker**: their look goes on and stays, where your own hair and clothes went back over it
  first and theirs then took their place one at a time. Their looks are read off one hidden person, not one each. Only what
  they wear otherwise than their look is put on after, all together, with one build at the end, or none when they wear the
  look as it is. From one clone to the next no longer goes by way of your own Jason or Lucia. Shoes and jewellery the game has
  no key for come along, someone with no hair stays so, and Undo brings back everything you had on. ViceHook.log has a line on
  how long each part of a clone took.
- **A swap makes you as tall as they are**: Full Swap, Someone Near You and Body Swap, for men and women. Before, a shorter
  person's height was only taken down to 97% of your own and a taller one's not at all. With somebody's whole look on, the game
  already has you at their size with your feet on the ground, so nothing of the pose is changed. Only a body of another size than
  that (their body on your own, or Body Size moved by hand) has its hips moved, so the feet stay on the ground with the legs
  straight. Saved characters and bodies keep their height; one saved before, at 97% or 100%, takes the height of the person it is,
  as a few percent more bent the knees. ViceHook.log has the size, the height and the knees a few seconds after ("standing").
- **No turning back and forth without end**: an outfit put on while the game was autosaving could have your old clothes put back
  over it, and then another mod turned Jason back every 9 seconds while this one put the outfit on again. The outfit you pick stays,
  the piece that set it off is never on for longer than a moment, a hair color an outfit was saved without no longer throws a whole
  build away, and when another mod turns you back twice, this one stops and says so once. Clothes that were interrupted
  are no longer said to have no version for your body. The first change of height takes a third of a second once, not nearly one.
- **Full swaps go straight to the person you picked, men too**: another mod that looks after Jason or Lucia could take a swapped
  person for a look you'd once worn, for a lash style or a hair and brow color a good part of the game's people share, and turn
  you back while this one put the swap on again, piece by piece, over and over. For those few pieces the nearest one goes on
  instead (Dark Brown 2 for Dark Brown 1), so there's nothing to turn back. If it does happen, this mod waits until that's done
  and puts the swap on once, whole. Nothing in the other mod is changed, and Undo has no extra steps from it. All the looks near
  you are searched for the one someone wears, not the first 12, each only as far as the head.
- **Restore Original Character after several swaps** brings back your own Jason or Lucia: what was remembered as them could be
  someone they'd been swapped with.
- **No rebuild in the middle of a drive**: after an autosave only the pieces that changed go back on. A whole build, when a garment
  or a part of the body did change, waits until you're on foot, off missions and not in the air. The eyes or brow color of the
  person you were before the last swap no longer stay on, or throw a build away. ViceHook.log says what an autosave changed.
- **Full Swap keeps their clothes only**: the clothes you had on went back over theirs.
- **Loading no longer goes through a person's looks for clothes that are on already**: that alone took about 14 seconds. When a
  piece really needs one, a single hidden ped is used for all of them, and what was read is kept until you close the game.
- **Shoes, socks and jewellery that only come with a person's look stay on**: putting a saved person on over other clothes used
  to lose the pieces the game gives no way to put on by themselves.
- **Picking another save while one is loading** goes to the last one you picked.
- **My Characters is for whole characters** (on trial): My Body Types is off the first page. Saving just a body is on **Bodies**, a
  page inside My Characters: Save My Body, Save As... under a name, folders, and your clothes stay on when you put one on. Every body
  type you saved is there with its name, folder, pin and date, and nothing is moved or converted on disk, so an older version
  still finds them all. Body codes, old and new, land there. Default Lucia and Default Jason are at the end of My Characters.
  The desktop app has the same three tabs, and Combine takes the face and body of any body or character.
- **Another outfit for someone you've saved**: Put On and Change Clothes, in a character's options, puts them on and opens
  the Wardrobe; Save My Character then keeps it as a new one.
- **Title bars in the menu** (on trial): the rows of each page stand in groups under a small bar that says what they're
  for, like "Your saved looks" and "Undo and fix". The bars can't be picked and moving, scrolling, the mouse and search
  work as before; on a long page the group's bar stays at the top. No row is gone, some have moved to be with their group.
- **The options hint shows the d-pad** with Right lit, the button that opens them, in place of the triangle that looked
  like a play or pause button. Rows you change show Left and Right lit.
- **Characters from a code keep their clothes and their body's shape**: clothes made for the person whose body or face a
  character carries (a swimsuit model's underwear, bra, bracelet) get their keys from that person's own looks, and a body
  matched on your own gets its sizes again (they were left off by mistake).
- **The way back says what differs** when it can't finish, so a log shows which piece holds it up.
- **Body Swap keeps your own head**: when the game won't put your own head back over the other person's look, the swap is
  taken back at once (it left their head with your eyes and brows for about 40 seconds), then tried again as their shape
  and skin tone on your own body.
- **Saves wait until a change is really finished**: an autosave could go through while the way back built a character
  afresh. Saves now wait while the menu changes or builds anyone.
- **Faster, steadier way back and looks**: a look the game refuses three times goes straight to a fresh build (it waited
  10 seconds), and a look built again no longer counts clothes the game filled in by itself as lost.
- **Hair colour sliders**: each step moves to the game's next hair colour with more or less of that colour, so every step
  changes it (most of each slider used to land on the same colour). The colour drawn again after a build is no longer
  refused.
- **Tattoos and other pieces from a swapped or cloned person** show what they are on Wearing Now and can be tried off on
  Jason and Lucia. A piece that turns out to be part of the skin goes straight back on and says so. One taken off stays
  off through repairs and builds, and saving the character again saves it without.
- **Tattoos have names on Wearing Now**: a cloned or swapped person's tattoo says where it is, like "Tattoo: upper left arm",
  instead of a code, and so do makeup, moles, freckles, tan lines and body hair. This covers the game's people in general,
  about 100 tattoo places. A few rare pieces still say "Unnamed piece", and the log lists them so they can be named later.
- **The shape of a body is no longer offered as pieces to take off**: settings like the weight of someone's thighs were
  listed between the tattoos as if they came off like clothes.
- **Picking a piece while another one is still going on**: a clothes row that still said Wearing now puts that piece on, instead
  of trying to take off something that was already gone and saying the game keeps it on. Picking a row twice is over at once.
- **Body sliders hold beside another mod's body sliders**: when both set the same parts of the body, ours gave up after about
  two seconds and stayed off until you moved a slider, even once the other one had stopped. They're now tried again on
  their own, without making the body twitch, and the log names the sliders and what they were set back to.
- **Director > Dress Them** shows Who and whose clothes change; with You picked, Clothing says it's your own Wardrobe.
- **Full Swap** on Face & Body, beside Face Swap and Body Swap: anyone from the list (Choose Someone) or the person near you
  becomes you, face, body, skin, hair and clothes, to customize from there. Undo puts you back. It takes the place of Clone
  Someone Near You, which is its Someone Near You row now.
- **A character built again keeps exactly what it wore**: clothes the game filled in from the outfit it keeps for them
  during the build come off again (makeup or a repair could bring back an old outfit's jacket or undies).
- **Choose a Face / Body**: people with the same name are numbered. Hairstyles like Soft E-Girl no longer try the kit's
  own name as a part.
- **Body edits are saved with a swapped body**: breast size, muscle, thighs and the rest, changed after Body Swap or Full
  Swap, used to be left out of the save. They're in it now, and in its share code. A save made before this version holds
  no such edits: set them once more and save it again.
- **Saved peds keep their own breasts and butt**: putting one on set some of Jason's or Lucia's own body values back over
  that person's shape a moment later. Older saves and codes come back right too, without saving them again.
- **Body edits stay when a swap goes back on by itself** (after a load, a face change or a rebuild), and Undo brings them back.
- **Pants on saved peds**: a ped's own pants are found in the look they were saved in (only a person's first 16 looks were
  read, and people in the street have 40 or more), go on by the key they were saved with when the game's wardrobe has none
  for this body, and when the game still refuses them, what you had on your legs stays instead of nothing. Pieces taken off
  for one the game then refused are put back now (they never were). The log says what covers the legs.
- **Headbands on hairstyles**: Straight Lob & Wide Headband (Black, Cedar, Taupe) and the like bring their headband. The game
  takes a headband off when the hair goes on, so the hair goes on first now, and a headband, pin or clip that came off goes
  back on. They're kept in saves and codes and through loads too.
- **Hair colour and hairstyles show at once**: a colour or hairstyle picked from the Wardrobe's list over someone's look, or
  over a swapped face or body, only showed after something else rebuilt the character, like Take Off Everything. The
  character is now built again right after the pick. The colour sliders work as before.
- **An older hairstyle no longer comes back over the one you just picked** when the game's own wardrobe catches up late.
- **Torsos in hoodies**: when the build for a hoodie or jacket left out one small thing (a hair colour, a top under it), the
  whole build was thrown away and the clothes were laid over a body made for the old ones, with parts missing. The build is
  kept now and what it left out goes back on. Clothes picked over a swapped body are built with it too.
- **Hair, beards, makeup, brows and nails "not for this body"**: a piece the game only lists for the other body is tried by
  that body's key, on you and on people in the Director. One with no way on is greyed out in its list, mostly before you
  pick it, instead of a notice each time. The log counts how many of a list can go on, and names the ones that can't.
- **An outfit is everything the Wardrobe has on you**: clothes, accessories, hairstyle and colour (from the lists or the
  sliders), facial hair, brow gel, makeup, nails, tattoos, chest hair and grillz, exactly as worn when you press Save, in
  its code too. Switching outfits changes all of it, and what the next one doesn't have comes off. Undo brings it back.
  Clothes Only on My Outfits is off now (it was on, and left all but the clothes out) and stays how you set it; with it on,
  Save Hair says whether the hair goes along. Older outfits and codes work as they did: what isn't in them stays as it is.
  Replace With What I Have On fills one up.
- **A body type is exactly the body it was saved from**: facial hair, body hair, makeup and tattoos it doesn't have come off
  (the last person's stayed on), and one saved with no Body Part Sizes puts them back. Older ones only add, as before.
- **Grillz, anklets, body chains, some glasses and towels** go on with an outfit over a swapped face or body (they were
  saved and left out when it went on), and an outfit over a swap no longer takes your tattoos off.
- **Save waits for a change that's still going on**, so it never holds half an outfit.
- **The menu running twice**: a launcher that loads the mods folder itself, next to ViceHook, put two copies of the menu in
  one game. They drew over each other, both took every press (so headphones changed while you picked a top), held different
  body sliders, and each took the other's picks for the game's own wardrobe. One copy runs now, and any other waits and does
  nothing. Nothing to remove or move. A log says "loaded twice" when it happened.
- **The clothes a copied person came in no longer come back** over your own outfit when you pick hair or clothes, or after an
  autosave: when their look goes on again, only what you were wearing just before stays on.
- **An outfit over someone's look goes on whole** when the game won't build the look with it in one go: its hair, tattoos and
  makeup were skipped then, and so was taking off the jewellery it doesn't have.
- **Saves hold what you see on the character, nothing else**: an outfit or character keeps exactly the clothes that are on when
  you press save. Clothes the game's own lists still call worn after you took them off no longer slip in, and when a piece
  can't be saved the menu names it.
- **Tight shorts, racerback tops and some bodysuits are saved**: the game files those with the body, so every outfit and
  character saved without them and came back with bare legs or no top. Take Off Everything and Wearing Now know them too.
- **Older outfits don't leave the legs bare**: when an outfit from before this version still names shorts it couldn't hold,
  they go on. When it says nothing about the legs, the bottoms you have on stay. One saved with bare legs from now on
  stays that way.
- **The hair color you saw is the one that's saved**: a color picked from the list can be worn without the game drawing it
  yet, and the save took the list's word for it.
- **A tattoo you take off stays off**: a tattoo or makeup that came with a person you play as could return after the next
  saved outfit, hair pick, autosave or game start.
- **A character holds everything you can see on it**: Body Layers you switched off are saved with it and come back off, and
  ones that were on come back on. Outfits don't touch them, characters from before leave them as they are, and Undo puts
  them back. Every character is checked against what's on when it's saved.
- **A person's own tight shorts, tights and one-pieces are saved with an outfit**: they're in no Wardrobe list and the game
  files them with the body, so outfits left them out without a word.
- **Jewellery you take off a person stays off after autosaves, loads and sleeps**: the game could put a necklace, piercing,
  watch, ring or bracelet of theirs back on by itself while it wrote a save or behind a black screen, and nothing took it
  off again, or it was taken for one you had picked. What you took off comes off again after those, clothes, tattoos and
  makeup too. Put it on again, in the menu or in a shop, and it stays on.

## 1.3.8 - 2026-12-23

- **Works with ViceHook alone again: pieces made for other bodies get their keys**: ready-made outfits, a face or body
  from someone, and their hair were refused ("no key: the game has no such piece for this body") on a setup with no other
  mod. Our own unlock (switching on the piece's content tag) only ran after the key was asked for, so it never ran for
  those pieces, and another mod had been doing it on the setups where this worked. It now runs before every key, also
  after the game refills its list. The log says at startup whether it's ready.
- **Hair colour is back to how it worked in 1.3.2**: the colour is written on the hair and nothing is built after a pick
  (the build added in 1.3.4 put the list's colour back over the sliders, so only the red slider seemed to do anything and
  the Hair Color Picker didn't change the hair). A colour from the Wardrobe's list lets go of a slider colour, so the last
  choice is the one drawn. The log names the colour set each slider position picks. The Red, Green and Blue sliders still
  only reach a few colours: each picks the nearest of the game's ready colour sets.
- **Makeup, hairstyles and colours from the Wardrobe keep your clothes**: they go on the wardrobe's way, which dressed you
  again in the outfit the game keeps (clothes you'd taken off came back). Now only the new piece's place changes: anything
  that came back comes off, anything dropped goes back on.
- **Saves wait while the menu is changing your character** (an autosave went through in the middle of a way back). One
  can still slip through while a character is being changed back.
- **Shorter messages** where they were cut off (saving to the game's wardrobe), and the way back no longer blames a
  mission when that wasn't the cause.
- **Hairstyle From Someone is gone** from Face & Body. Saves and codes with a hairstyle taken that way still load.
- **Take Off Everything**: clothes the game kept putting back come off the wardrobe's way, piece by piece, once.
- **Ready-made outfits**: when most of its pieces won't go on, your clothes are put back as they were and it says so; a
  partly refused one says how many pieces didn't go on. No more green tick when it didn't work.
- **Looks, swaps and Restore Character with ViceHook alone**: on a setup with no other mod, the game takes a piece put on
  Jason or Lucia as the whole outfit it holds for them, and then refuses every other piece and every look (a face swap
  left her own body refused, a restore turned her into a mix of two people). A held outfit that's just the piece put on
  is let go at once, every look call lets go of the held outfit first (the call that changes a person in a split second
  in Character Looks), and over a look your own pieces go on with it let go, then the whole look is written once.
- **A swap that didn't happen is taken back**: when the face or body asked for isn't on (its head, its body layers), you're
  put back as you were at once and it says so. A few small pieces refused (a lash, a nail) leave a swap that worked as it
  is, and a character loading from a code or My Characters is judged only once the whole load is done.
- **Ready-made outfits over a swap keep everything you set**: a fresh build in the look no longer resets you to the plain
  person you copied (hair colour, makeup and the rest go back on after it), and the message counts what's really on.
- **Clothes that didn't go on are named**: over a swap, a piece the game has no version of for your body (boots, say) is
  said by name instead of "0 didn't go on". Hairstyles made of several parts (Soft E-Girl) go on by their parts.
- **Restore Character never says to save a broken character**: when the game refuses pieces, it says the restore didn't
  fully work, to load an earlier save, writes nothing for the game to keep, and the game's saves wait until a restore works
  or a save is loaded. Swaps no longer show a tick saying the rest stayed when pieces were refused.
- **Face Swap keeps your hair**: before a face's look goes on, every piece of your hair must have a way back on (the game
  keys it now if it had no key kept); if one has none, nothing changes and it says so. If the game still refuses your hair
  afterwards, the last hairstyle you picked goes back on the wardrobe's way, so you're never left with no hair.
- **Body Swap over a Face Swap** from the same person: their body comes with the look already on for their face, as the
  game built it, instead of body pieces put on one by one over it (which the game refused).
- **Body Swap**: their sizes go on only with their body; the log says what Apply Their Skin Tone did; a body that didn't
  fully go on is said, not only logged.
- **Save to the Game's Wardrobe**: the saved outfits are read before anything is added to your inventory, and when this
  copy of the game's saved-outfit code isn't one the menu knows, Wardrobe Slots says so plainly instead of offering
  Read Again. The log shows the bytes it found.
- **Body hair from someone stays on under a clothes-only outfit**: putting on Pool Boy (clothes only) took it off for good,
  because chest, body, arm and leg hair weren't counted as the person's own, like hair and tattoos are. Now they are, so
  clothes-only outfits, Keep It On and Character Looks' Keep My Facial Hair leave them on. The log also says when the
  clothes change and the body hair is still on.
- **Story and Mission Outfits (Try) is gone**: in a player's log the game refused every Pool Boy piece, the hat too (it
  has no place for them in the character's inventory), so the row could only fail. Saving such an outfit to the game's
  wardrobe now says so, and points to Keep It On.
- **Keep It On**, on a saved outfit's or character's page: puts it on, and puts it back on after sleeping, a load or a
  respawn, never during a mission (once the mission is over). For outfits the game's own wardrobe can't keep, like
  story and mission outfits (Pool Boy and the like): their pieces are in none of the clothing lists the game lets a
  character own, so a load takes them off. One per character, kept through a restart; putting on anything else from the
  menu ends it.

- **Known problems**: Body Swap can leave the other person's head on for a while before it undoes itself. An autosave
  can still go through while a character is being changed back, so keep a manual save from before a swap. Some character
  codes don't load whole. The hair colour sliders only reach a few colours. Face features stay marked TESTING.

## 1.3.7 - 2026-12-23

- **Body hair from someone stays on when the game changes your clothes**: it used to go back on only after a fade (sleep,
  a load, a respawn). Now it goes back on whenever it's found off and nothing in the menu took it off (an outfit, Undo,
  the Wardrobe or Back to My Own still take it off for good), at most 20 times a session for each lead.
- **Story and Mission Outfits (Try)**, on Save to the Game's Wardrobe: for an outfit with pieces from a story mission
  (Pool Boy and the like), which no shop, award or unlock gives. It looks at the pieces first (what the game answers for
  each is in ViceHook.log) and asks before anything changes. If you go on, the game is asked to let the character own
  them, and the outfit is saved as a new one only when every piece is owned; otherwise nothing is saved, no outfit is
  emptied and no slot is taken. Pieces the game keeps stay in the inventory for good, and missions that use the outfit
  might act oddly: the question says so.

## 1.3.6 - 2026-12-23

- **Outfit + Body is now My Characters**, first on Home and in the app: your whole look (face, body, hair and clothes)
  saved together. **My Outfits** is just the clothes, put on whichever character you have, and **My Body Types** just
  the body. Only the names changed: every saved outfit, body type and character is still there, and every share code
  (OUTFIT1-, BODY1-, BOTH1-) still imports.
- **An outfit from My Outfits over a face or body swap** now gets the same finish as a character: accessories it doesn't
  have come off and the character is built again once, so skin under clothes and hair show right. The face, body, hair,
  makeup, tattoos and body sizes stay as they are. Before, putting on the character first and then the outfit looked
  better than the outfit alone.
- **Clothes-only outfits no longer report a piece "the game wouldn't change"** for the character's own beard or brow
  colour (a facial hair colour place the hair colour list knew and the clothes-only outfit didn't),
  and a piece an outfit never takes off isn't counted as a difference.
- Save as a New Outfit (the game's wardrobe) looks at every piece before it changes anything: an outfit it can't save
  no longer adds its other pieces to the inventory first (two were booked as purchases before the refusal).
- Its message says what kind of piece stops it: a story or mission piece (like Pool Boy's from the Gil Reynolds mission),
  one made for the other lead, or one the game didn't take, and that My Outfits keeps the outfit as it is.

## 1.3.5 - 2026-12-23

- **Snow at Your Feet is on by default** (it worked in game on 1.3.4): when you turn snow on, it reaches your feet with
  no test setting and no restart. Snow itself stays off until you turn it on. A safety: if the game ever closes while
  starting with it on, it turns itself off and the menu says so once. Turned off by hand, it stays off. It's left out
  where the game's code isn't the one it was made for.
- **The installer finds many more runners**, from one list that the installer, update.bat, the app and the Linux
  installer share (installer/runners.json): larp-more-better (the mods folder beside its bin folder), Vodka built from
  source, in a launcher's ports folder or on another drive, vodka-rdna, victory-bogdy, ReVive, LarpCity, Kelvaroq and
  clancy-larp, besides the folders it found before. A runner's own folder picked by hand means the mods folder it loads,
  made if it isn't there yet. Players' logs showed four of five real layouts weren't found before (the menu still ran
  where players put it by hand).
- **VISE**: where VISE is installed for the runner, no second ViceHook is put in (two in one runner crash the game);
  the menu runs on VISE's.
- **Linux and Steam Deck** (new, not yet tried in game there): `bash install.sh` in the portable zip finds the mods
  folders in Wine and Proton prefixes and beside runner programs (PengVIn's run.sh way, victory-bogdy and others), and
  LINUX.txt has the steps. PengVIn's native Linux program can't load Windows plugins, and the installer says so.
- The installer's folder question and the app's example folder name no runner (a placeholder: your runner's folder).

## 1.3.4 - 2026-12-23 (a test release)

- Body Swap with the person near you puts on just their body again, by its pieces, as in 1.3.1. Since 1.3.2 it put on their
  whole look, which brought their face along and read up to 12 of their looks first (slow).
- Face Swap, Clone Someone Near You and Face Shape are marked TESTING in the menu: still being tested, not promised to work.
- A body type, or a whole look, put on during a mission is built again as a whole with your clothes (a shirt with no torso or
  arms under it). The log shows that "Boa" went on Jason in a mission with his shorts and shirt refused and no
  rebuild; that the body stayed hidden where the look's own clothes were is our reading of it, not yet seen in game.
- Undo or Restore for the lead you play no longer switches off the other lead's Wear Their Look.
- A save held during a mission says it waits for the mission to end, not for "a head and body again".
- Any Hair Colour draws the new colour right away (it only showed after Take Off Everything).
- Wearing Now on a person: their own tattoos and other pieces outside the lists can be tried off.
- Restore Character starts with **Fix Missing Body Parts**: builds your character again where you stand, everything kept
  (swap, look, outfit, hair, tattoos, body shape). For a torso or arms not showing, or hair in the wrong colour.
- Building a character again as a whole (after an outfit + body, a hair colour, a look swap) puts back the pieces the build
  dropped, tattoos and makeup among them.
- Jason's and Lucia's Body Part Sizes are kept through loads, restores, respawns and restarts.
- After a save with a look on, when the game made its own outfit while the save was written, the look is built again once
  with everything kept (at most 3 times in 10 minutes) and the log checks that the head and body are really on.
- Settings > About shows ViceHook's version as 0.28.1 (it showed 001C01), and Posing names the ViceHook it needs (0.20.0
  or newer) and yours, as Body Part Sizes does (0.28.1).
- Body types and outfit + body sets keep Body Part Sizes, and their share codes carry them. Old files and codes, which have
  none, leave the sizes you have as they are.

## 1.3.3 - 2026-12-22
- **Hanna's list**: folders for saved outfits, bodies and outfit + body looks (Right on one > Move to Folder; kept as
  "folder" in the file, so older versions and the app still list them all); pieces the game had no version of for the
  body marked **Not for This Body** in the Wardrobe lists; **Hairstyle From Someone** on Face & Body (anyone's hairstyle
  and its colour). Not in this release: the headband missing from Straight Lob & Wide Headband, and torsos not showing
  in some sweaters (both need a log of it happening).
- **Body hair from someone comes back after sleeping** (Jamie Cross; no log, a best guess): after a fade that took it off
  (sleep, a load, a respawn) it's put back on, at most five times a session. An Undo doesn't bring it back.
- **Snow at Your Feet (Test)**, off by default: from the next start, the game's snow buffers are made a second time,
  the game's own way, with the fade starting at your feet (a hook on 0x5782540, the bytes there checked first); Fill In
  uses them. The bare circle around you is otherwise still there.
- **Share codes pasted in Discord** (Nate's BOTH1 code wouldn't import): Discord turns _text_ before a '-' into
  italics, and copying it back loses both underscores. The app now puts them back (checked by the code's own CRC, so
  a wrong guess is never taken), and codes made from now on never have that pattern, so Discord can't break them.
- **Swaps and looks come back after you die** (Nate: "when i died and came back my body reset"): the game redressing
  you through a death and respawn no longer pauses Body Swap, Face Swap or Wear Their Look.
- **Clone and Body Swap a little closer to the real person** (Nate: "a bit exaggerated"): a matched body takes 85% of
  the difference, and a smaller person's size (up to 3% smaller than your own).
- **Director > Pose** (Nate: bend a person's legs and arms to sit them in a chair, "no posing mods ... we do it first"):
  turn any of 21 parts (head, neck, back, hips, shoulders, arms, hands, thighs, knees, feet) on top of what they're
  doing. **Pose Live** closes the menu and you pose with the pad or keyboard: pick a part with Left / Right, bend it with
  the left stick (W A S D), twist it with LB / RB (Q / E), put it back with X (R), mirror it to the other side with View
  (M). **Move Live** walks them into place the same way (and up onto a stool), **Bring to My Spot** puts them exactly
  where you stand, Copy This Pose to Everyone, and a row per part for exact numbers. Uses ViceHook's bone turning
  (a ViceHook that has it).
- **Poses stay** (Nate: "set the pose and work from there ... instead of the pose resetting once tampered with"): moving
  someone (Move Live, the Move rows, Bring to My Spot) no longer ends their animation, so you can sit them, then slide and
  bend them into place. They also don't rise and drop with each step any more. Pose's info no longer tells you to stop
  the animation first. The Neck and back parts use GTA VI's own bones (the old Neck one wasn't on its skeleton).
- **Speed** (Nate: "allow the player to adjust the sensitivity of the movement"): Pose Speed on the Pose page and Move
  Speed on Place Them, and live with LT / RT while posing, d-pad Left / Right while moving, or - / = on the keyboard. Kept for next time.
- **Easier Director**: Animation, Pose, Place Them, Body Part Sizes at the top; the step-by-step Move rows moved to
  **Place Them** behind Move Live. The live card shows which part (5 of 21), its numbers and the speed, in short lines that fit the card. Rows are named
  Bend, Twist and Tilt. **Save This Pose** and **My Poses** put a saved pose on anyone (Right deletes one).
- **Body Part Sizes** (Director, and Face & Body for you): length and thickness of the head (a little), neck, chest,
  belly, shoulders, upper arms, forearms, hands, thighs, lower legs and feet, both sides or one, on anyone. Each part on
  its own (a longer upper arm doesn't stretch the hand). Needs ViceHook 0.28.1 or newer. Not saved in body types yet.
- **Icons on every option** (Nate: "give everything an icon except for clothes and bulk stuff"): play, stop, move,
  turn, save, delete, add, search, lock, switch, slider, list, pose and more. Long lists (clothes, people, animations, saved
  entries) keep their entries plain; only the option rows on them have icons.
- **Nose, Lips & Mouth, Brows** (NYZADAYZ, Nate: "specific stuff like the nose"): new Face Shape pages: Nose Width,
  Nose Length, Nose Tip Height, Nose Bridge, Bridge Width, Lip Fullness, Mouth Width, Mouth Height, Brow Height and
  Brow Ridge. These parts have no bones, so they reshape Jason's and Lucia's own head model in the game's memory (a few
  millimetres at most), put back as they were when the slider returns to 0, on another character and before a reload.
  On their own face only (not over a face swap). Saved in My Body Types and codes. On LarpCity they show at once; on
  other ports the new shape may show only once the game loads the head again (to be tried).
- **Scenes** (Nate: "4 people drinking at a bar ... import the code and load the scene"): Director > My Scenes > Save This
  Scene keeps everyone in it (who, where, outfit, animation, pose, sizes) and the weather. A saved scene loads **Here**
  (in front of you, as it was around whoever saved it) or **Go There** (takes you where it was made, everyone exactly
  where they were). The desktop app shares it as a `SCENE1-` code.
- **Poses as codes**: Save This Pose and My Poses now keep poses in the library, so the app shares them as `POSE1-` codes.
- **Themes** (Nate: "theme share codes"): Settings > Appearance > Theme: background, text and accent colours, see-through
  and corners; Save This Theme, My Themes, Back to the Standard Look. The app makes themes in any colour and shares them
  as `THEME1-` codes.
- **The desktop app has six kinds**: Outfits, Bodies, Both, and a second row of tabs for Poses, Scenes and Themes, each
  with its own code. Codes made by every earlier version still import.
- **Weather** (Home > Weather, and Director > Weather; Nate: "weather should also be a tab outside of director tab"):
  every weather type the game has (classic, seasonal and mission ones), kept as long as you like, rain, wind, falling
  snow, Snow Day, White Christmas and lightning. Saved with scenes.
- **Snow on the Ground** (Nate: "i was expecting snow on the ground"): the game's own snow cover on the ground, roofs and
  cars, with the falling snow (With the Snow), on any weather (Always) or Never. **Snow Builds Up** (Nate: "make it an
  option"): Gradually (about a minute, with a notice) or Instantly. **Snow Around You**: Fill In (snow up to your
  feet: it also pulls the cover's fade distances in to you) or the Game's Way. **Snow Cover**: Even or Thick Far Away.
  **Falling Snow**: White Flakes or the Game's Snowfall (its own particles). These are on Weather > Snow Settings. Going past Never or Off on the way to another pick no longer clears what settled. Facts from
  Dynamic Weather & Seasons by lagman-kgierek; our own code.
- **Menu header**: the two blurry glow spots at its right are gone; a theme's header light is a faint even tint.
- **Pose Live moves a part the way you push the stick** (Nate: "it was rotating in weird directions"): push right and the
  part goes right on screen, up and it goes up, the same for every part and both sides of the body; LB / RB twist it.
  The rows for one part (Bend, Twist, Tilt, Reset, Mirror) moved to Pose > Step by Step, so the Pose page is shorter.
- **Themes for every part of the menu** (Nate: "players can redo the entire look of the menu"): Settings > Appearance >
  Theme has nine ready-made themes, a Colours page (background, words, accent, second accent, header, descriptions,
  selected row and its words, edge) and a Style page (how the selected row and the header look, header light, top line,
  icons as tiles, plain or none, edge strength, see-through, corners, text size, lettering). All of it goes in theme codes;
  older theme codes still import.
- **The app's theme maker** (Nate: "WAY better ... give them a test menu to look at as it updates", "make it look less
  ai slop"): one plain page: name and a ready-made theme to start from, the nine colours as swatches, each style as a
  row of options, the sizes as sliders, and the menu drawn live beside it on a plain background (no glow). **Change**
  opens a saved theme in it.
- **Save as a New Outfit fixed** (Jamie Cross: it didn't show and the game said the wardrobe was out of space): the game
  drops a saved outfit holding someone else's pieces and keeps its slot taken. Now only the character's own clothes go
  in (pieces that can be owned are added to the wardrobe first), and **Wardrobe Slots** (on Save to the Game's Wardrobe)
  lists the game's eleven saved-outfit slots and gives back the ones its wardrobe can't show. Outfits it shows, and the
  one you wear, are never touched.
- **Anatomy** (Jamie Cross): the sliders are named Shaft Length, Shaft Girth, Shaft Lean, Glans Size, Scrotum Size,
  Scrotum Length, Left Testicle Size and Right Testicle Height, and Reset puts each fully back. Director > Dress Them has
  **His Anatomy (Try)** for an undressed grown man the game made.
- **After a load nothing is taken off any more** (Jamie Cross's log: chest hair and seven other pieces taken off at a
  load): pieces missing since before the load are put back, and nothing is removed.
- **Nose Width and the other face sliders work with ViceHook's bone poses** (Nate saw a message naming the game version
  while changing the nose): both hook the same game routine, and ours now goes in front of ViceHook's, changing only
  ViceHook's own jump (an earlier test build wrote over more and crashed the game when the nose was edited after Pose).
  A test on Windows runs the two hooks together, in both orders, on every build. On Vodka the new shape shows at once.
- **Outfit + Body over a face or body swap** (Hanna): jewellery, piercings, hats, glasses and masks it doesn't have come
  off; the look is built again as a whole afterwards, so the hair shows its colour and the body shows under sweaters
  without Take Off Everything; and its own hair colour goes on, not one picked in Any Hair Colour.
- **Restore Lucia / Jason (First Good Point) asks first** (Nate: "it fucking reset my shit for NO reason"): the row sits
  last on every main page, so a press that wrapped around from the top reset everything at once. It asks before
  anything changes now, and the log says which page it was pressed on.
- **Undo over a character's look** puts back pieces of the look (piercings, bracelets) by the key they were worn with,
  where before the game said "no such piece for this body".
- **Outfit + Body: no missing pants** (Hanna; a guess, her log never came): where the game refuses a piece of the
  outfit on this body, what was there before stays, so no place is left empty.
- **Outfit + Body keeps its Body Shape** (Hanna; a guess): a body swap puts the swapped body's own shape on the sliders,
  which undid the saved ones. They go on again once the swap is done.
- **Makeup on people in the Director** (Hanna): the Makeup pieces are made for Lucia's and Jason's faces. Dress Them >
  Makeup From Someone puts another person's makeup on them, made for their face, and the Makeup pieces say so when they
  can't go on.
- **Notices stay up longer** (long ones up to 20 seconds), so they can be read.
- **ViceHook comes with the download**: the install puts in the newest official ViceHook from the package (checked when
  the package was built), and install.bat and update.bat offer it in place of a ViceHook older than 0.28.1 (Body Part
  Sizes needs 0.28.1). A ViceHook the running game holds is renamed aside and replaced for the next start.
- **Tidier Director**: Dress Them (Clothing, a saved outfit, Next Look) is one row; Stop Animation and Play Where They
  Stand moved to the Animation page; the first page fits without scrolling.
- **Checked through before the test build**: a scene of 12 people in full outfits makes a code the app takes (longer
  codes allowed, outfits in scenes checked like outfit codes); a theme can't make the menu unreadable (words too close
  to the panel's colour turn white or near-black); a person the game cleared away no longer moves Who onto someone else;
  a loaded scene puts poses and sizes on again a moment later, for anyone whose bones weren't ready; the library's poses,
  scenes and themes folders are made at install; credits name the weather engine and the Face Shape research.
- **Face & Body > Face Shape**: the face sliders (head, jaw and chin, cheeks, eyes with iris and pupil, ears, neck)
  were three pages down in Body Shape; now they have their own row on Face & Body. Saved in My Body Types and codes.

## 1.3.2 - 2026-12-22
- **Face Swap and Clone with a person in the street** (HannahMalviaFX): their face was put on Lucia's head by key and
  came out as Lucia's face reshaped to look a bit like them, with the eyes popping out on some faces. The look of their
  model they wear is found now (the one with their head) and their face goes on with it, the way a story character's
  face does: their real face. Codes keep which look it was. A person whose look can't be found still goes on by key.
- **Body Swap and Clone with a person in the street** (HannahMalviaFX: shirts and pants with "no torso underneath or
  broken textures"): their body went on in pieces by key and clothes over it lost the torso. It goes on in the look they
  wear now; when that look can't be found, their body is matched on yours (shape and skin) instead.
- **Hair colour shows the moment you pick it** (Hannah: "hair color also does not change", and makeup changing the hair
  to the colour picked before; Abu: the colour preview didn't work). The colour was on but the hair was drawn with the
  old one until something else on the head changed. Over a swap, a hair or colour you pick is no longer put back to the
  old one a second later.
- **Makeup list no longer drops the game to 2 fps**: a makeup the game has no piece for on your body was looked for in
  all 629 of the game's packs in one frame, and Preview While Browsing asked again every second. The answer is kept now,
  the search lets frames through, and the preview doesn't try a piece again while you stay on it.
- **Clothes, hair, hair colour and makeup come back after loading a save** (Abu: "i saved the game and load back. now the
  clothes and the hair color changed"): what Jason and Lucia wore is kept and put back when a load brings them in
  something else (Settings > Keep My Swaps on Load; off, they load as the save has them). Not during missions.
- **Hair Color Picker** (Jamie Cross: a hair colour changer): Wardrobe > Hair & Body steps through every hair colour of
  the game's in colour order with Left and Right; select one to put it on, or stay on it for a second and a half (Nate: it
  put colours on too often while stepping). The same for facial hair and brow colour. It replaces the Wardrobe's old Hair
  Color page (Nate: it didn't work).
- **Character Looks: Keep My Hair, Keep My Facial Hair, Keep My Tattoos, Keep My Makeup** (Jamie: a look changed Jason's
  haircut): switches on the page; on, a look leaves those as they are.
- **My Outfits save clothes only** (Jamie: "save outfits as garment-only"; Nate: "the outfit saving should save just
  garment"): an outfit is saved without hairstyle, beard, colours, makeup or tattoos, and putting it on leaves those as
  they are. The Clothes Only switch on My Outfits turns it off. Outfit + Body sets still keep the hair.
- **Add Its Pieces to the Game's Wardrobe** (Jamie: "Export to In-Game-Wardrobe"): on a saved outfit's page, puts its
  clothes in the character's own wardrobe in the game, so they can be picked at a safehouse. Pieces the game's give
  drops (Nate: 3 of 5 went in) are booked the way a shop books a purchase, so the game keeps them. Hairstyles and hair
  colours stay out: the game's wardrobe has no place for them. Saving it as one of the wardrobe's own outfits comes next.
- **Hair colour after a load and after every change**: the colour a look's changes put back went on before the hair, and
  the hair took it away (Nate's log after a load). Colours go on last now, and after any build of the character (a
  Wardrobe pick, a look built again) the colour is put on again so the hair is drawn with it. Without a swap, a colour
  picked in the Wardrobe went into a build and came out "didn't go on" every time: it goes straight on the character now.
  (A colour still only shows on the Wardrobe's own hairstyles, not on Lucia's or Jason's story hair.)
- **Save as an Outfit in the Game's Wardrobe** (Nate: a separate button for it): on a saved outfit's page, and My Outfits >
  Save What I'm Wearing to the Game's Wardrobe. Save as a New Outfit puts it in the first free one of the character's ten
  saved outfits, named "Outfit" and numbered the way the game names its own (the Modmee Character Editor's research
  found the game's calls that name one; ours went in unnamed before, and the game lists only named outfits, which is why
  Nate's stayed empty). Replace the Saved Outfit I'm Wearing saves over one you have on. Each write is read back.
- **Any Hair Colour** (Nate, players: free hair colour, and colour on the characters' own hair): Wardrobe > Hair & Body has
  every colour the game has for hair, on any hairstyle, Lucia's and Jason's own story hair included, and Red, Green and
  Blue sliders that put on the game's colour nearest to the one you mix, as the eye sees it (Nate: Blue did nothing at
  first). A colour goes on when you select the row, or after a second and a half. The same for the beard, brows and chest hair.
  Kept through clothes changes and loads; The Game's Own puts theirs back.
- **An icon on every row that opens a page** (Nate: Director had none): pages without one of their own get one by what
  they hold. **Body Hair From Someone** is on Face & Body now, under Body Swap (Nate: nobody would see it at the bottom of
  Body Shape).
- **Director** (Jamie Cross: "a Director menu" to set up scenes): Home > Director adds anyone in the game to a scene in
  front of you, dresses them in any of your saved outfits or their own next look, moves them a step at a time (forward,
  back, left, right, up, down), turns them, brings them in front of you, turns them to face you or the way you face,
  freezes them in place, and plays any of the game's animation sets on them or on you (sit, lean, drink, smoke, dance,
  work, phone...). An animation that doesn't start is tried two other ways, and if it still won't, you're told why it
  likely didn't (one made for the other body, or one that needs a seat, a wall, a bar or a prop where they stand), and
  the log says so. The Director has its own icon (a clapperboard). Who has Everyone in the Scene and Everyone and Me
  (Nate: "add all"), so an animation, a move, a turn or an outfit goes on all of them at once. Clothing puts any of the
  Wardrobe's pieces on the one person picked (Nate: one at a time, not everyone).
- **Body Hair From Someone** (Jamie Cross: Kenton's, Naked John's, Nate Bozer's, Vinny Capsik's body hair): Body Shape >
  Body Hair From Someone puts anyone's body hair on you. Undo takes it off. Up to six of a person's looks are read for it
  (Nate: it said nobody had body hair; only their first look was read). Body hair has places of its own besides chest
  hair, body hair and leg hair with their colours (found from Nate's log of Nate Bozer's and Moses Watkins' pieces), and
  those are read now too.
- **Beards and makeup that had "no such piece for this body"** (Nate as Jason: every beard): a wardrobe piece is a kit,
  and a beard's kit is the beard and its stubble parts, pieces with other names than the catalog's (the Modmee Character
  Editor's research, which also credits KLVS and Z-ROX). The kit is now expanded the game's own way, in a scratch outfit
  nobody wears, and its parts go on one by one. **Remove My Makeup** on Face & Body > Makeup takes every makeup piece
  off (Nate). Any Facial Hair & Brow Colour now also colours eyebrows and chest hair (their places were missing).
- **Clothes made for other bodies stay allowed**: a piece let on once is checked again every time, because the game
  refills its list of allowed pieces from the played body.
- **Saved outfits the game keeps for special uses are left alone for Jason too**: only the everyday outfit (9D26590D,
  the same for both in every log) is written when a look is kept.
- **Sit and lie-down animations sit where they stand**: the Director asks the game for a seated animation right there,
  instead of one that looks for a seat.
- **Clothes made for other bodies go on** (Nanex: the Audacity outfit left him in only its gloves, mask and helmet): the
  game takes a piece only when the content tag it names is switched on, and it switches on only the tags of your own
  body's pieces. The engine switches on the tag each piece it puts on needs (off again when it unloads).
- **The game's sports, sleep and underwear outfits are left alone** (Asgar06: they disappeared from the wardrobe and
  stayed gone): keeping a look in the save also wrote it over whatever outfit the character had on, so a look kept while
  in sleepwear or sportswear replaced that outfit, and the game can empty an outfit it rejects at the next load. Only the
  everyday outfit is written now, never a special or saved one. (Ones already emptied come back when the game gives them
  again, or from a save made before.)
- **Makeup works** (Nate: "the makeup doesnt work and never has worked"): the game had none of its makeup for Lucia's or
  Jason's body by key, and refused to give it. A makeup or nail pick is now booked into the wardrobe as a purchase and
  put on by the game's own dressing from the wardrobe, the way a safehouse wardrobe does it. The Makeup list is back in
  Hair & Body and Face & Body. Makeup From Someone counts a story character's makeup (Vicki's).
- **A face swap no longer brings the person's body** (Nate: the Baddie Zipped Hoodie showed no belly over Valentina's
  face): a story character's face goes on with their whole look, and your own body is put back over it. Your own body
  couldn't be read off the game (no keys), so the look's body stayed, and clothes over it showed through. It's read from
  your model's own look now. This also makes Apply Their Skin Tone (off) put your own skin tone back.
- **Body Shape > Anatomy** (Nate): Jason's anatomy size and seven shape sliders, on a body that has them. Never set by
  Random Body.
- **Settings > Record the Game's Natives (Research)**: for finding how the game does something (saving an outfit into a
  wardrobe slot): what its own scripts call while it's on goes into ViceHook.log. It never watches the families of
  natives the game calls every frame, and stops adding more the moment the game gets slower (the first test build
  watched all of them and the game fell to a frame every other second).
- update.bat, install.bat and uninstall.bat work from a PowerShell 7 window too (update.bat said a good download didn't
  match its SHA-256 there and changed nothing).

## 1.3.1 - 2026-12-21
- **Codes over some characters' faces** (Mandy on Lucia, Dwnply on Jason): the game refused every piece put on over those
  faces, even Lucia's and Jason's own clothes, while over others (Valentina, Raymond) everything went on. Two causes, both
  fixed. The hidden copy of the person whose face it is, which loads that face's files, was deleted as the face went on,
  and the face could stay half-built; it now stays (invisible, under you) for as long as you wear the face. And a face
  put on during play wasn't built the way a save load builds it: when the game refuses a piece, Lucia or Jason is now
  built afresh with the face, as a load does, and the rest goes on. The Nastydimez Baelux outfit + body code goes on in
  full.
- **A refused piece doesn't stop the rest**: everything else in the code goes on, and the refused pieces are tried once
  more a second later. If the game refuses a code's clothes, what you have on stays on (you were left with nothing).
- **Hair colour** from a code goes on after its hair (the hair took the colour away). **Glasses** that go on as the other
  item of the same pair are no longer taken off again.
- **A code's jeans and underwear no longer come off about 30 seconds later**: the game's wardrobe listing the new
  clothes as worn was taken for a change made at a safehouse.
- **After loading a save** with someone's face on Jason or Lucia, they're no longer invisible (only clothes, eyes and
  mouth), bald, or empty in the game's character pictures: that face's files are loaded for each of them, played or not.
  Repair Automatically no longer misses a lead who loaded with no head or body.
- **After the game saves**, what you wear over a face is written again as the outfit the game keeps, so pieces put on
  after a save aren't refused.
- **The app is packed as a folder** (the exe beside an _internal folder), not one exe that unpacks itself: Windows
  Defender took the 1.3.1 test build's Setup.exe for a trojan. Nothing else in the installer changed.
- **No "Revert it first"**: Character Looks puts a look's clothes on over a swapped face, and Body Layers work over a look
  too. Undo takes either back.
- **Clothes over a face that brings a whole look are never taken off again** with "these clothes can't be built into this
  look" (Valentina's face with a Camila Fuentes outfit).
- **Jason's safehouse wardrobe over a story face**: an outfit picked there is the whole outfit.
- **The outfit revert**: after an outfit from the menu went on, the game's wardrobe showed the old clothes as taken off,
  and that was taken for a safehouse change; the rebuild lost the look's head. Only a change that puts something new on
  counts now.
- **Makeup From Someone** on Face & Body > Makeup: anyone's makeup on you. The game won't give its own makeup list to
  Lucia or Jason, so that list still can't put those on.

## 1.3.0 - 2026-12-21

- **Ready-Made Outfits** in the Wardrobe, after Copy Someone's Outfit: every outfit of everyone in the game (uniforms,
  costumes, workwear, the story characters' clothes). Pick a group and a person, then As They Come or one of their
  outfits: only the clothes and accessories go on, your face, body and hair stay. Search by name; Show Everyone's
  Outfits lists the other body's outfits too. Undo and Put My Outfit Back take it off again.
  Switches on top of each of its pages choose what comes with an outfit: hairstyle and hair colour (off at first),
  jewellery, hats, glasses and masks, shoes, and bags and gear.
- **Makeup** on Face & Body: makeup, brows, facial hair and their colours, each the Wardrobe's own page.
- **More groups in Extra Pieces**: Crop Tops, Towels, Belts & Holsters, and Badges & Patches, found across every category.
- **Jason's safehouse wardrobe over a story face works straight away**, with no save and load first: the clothes the
  game's wardrobe took off came back with the look (Twizz's log).
- **Makeup, brow gel, nails and tattoos over a face or body swap**: one the game had "no such piece for this body" for
  is looked for in every pack the game's pieces come in, then goes on the Wardrobe's own way, and the swap goes back on
  over it.

## 1.2.1 - 2026-12-21

- **The game's own wardrobe works over a face from someone's whole look**: Jason's story faces (Pooch, Dwnplay, Raymond
  and the like) come with that person's whole look, which the game holds as Jason's outfit, so an outfit picked at a
  safehouse wardrobe was put straight back to the look's clothes. A change made there now goes onto the look and stays.

## 1.2.0 - 2026-12-21

- **A new look for the in-game menu**: an icon for every section, a header with the logo and a soft light in your
  accent colour, a highlight that slides to the row you pick, value pills, switches that slide, a description panel
  with an info mark, and the controls drawn as keys or pad buttons (A, B or Cross, Circle). Notifications are cards
  with a tick, or a ! for a warning.
- **The menu is laid out the way you'd look for things**: a new **Face & Body** page holds everything about the person:
  Face Swap, Body Swap, Clone Someone Near You, Body Shape, Undo Last Change and Reset to Original Lucia / Jason. Body
  Shape is only its sliders now, and the clone isn't repeated on three pages any more. Restore Character starts with
  Reset to Original.
- **Reset to Original Lucia / Jason** really gets them back: their own face, body, skin and hair by the game's own
  keys, and every piece of someone else's face or body taken off, in any place (a clone's eyes were left on, and Default
  Lucia didn't clear them), every Body Shape slider at its start, and the swap forgotten, so it doesn't come back on
  load.
- **No limits**: try anything on anyone. Any face or body on Jason or Lucia, any piece on any body. Nothing refuses,
  nothing says "didn't fit" or "made for another body", and nothing is put back by itself: trying on clothes over a
  swapped body no longer puts the swap back over them (that wrecked the character), and Repair Automatically leaves a
  swapped character alone. When something looks wrong, Undo. The first time the menu opens it says so.
- **Undo, everywhere, one step at a time**: a face or body swap (a clone with its clothes), the clothes, or the body
  shape, each undone the way it was done, up to 30 steps for each of Jason and Lucia. Clothes come back piece by piece,
  and what's new only comes off once all of them are back, so Undo never leaves anyone undressed. Undo is **Ctrl+Z** and
  **R3 + d-pad Down** anywhere, menu open or not, **X (Square)** in the menu, and a row on every main page. Settings >
  Controls changes the keys.
- **When the game says no to a piece but puts it on anyway** (it does on a swapped body), it's on, and nothing is said.
  A piece that really doesn't go on puts back what it took off.
- **Body Swap > Apply Their Skin Tone**: on (as before), the body brings its skin tone; off, the skin follows your face,
  for when your neck and body don't match. A second skin tone left over from a swap is taken off.
- **The Wardrobe puts things on again**: Preview While Browsing took the piece you'd just selected off again when you
  moved to another row (it counted it as the preview). A piece you have on is never previewed or taken off by it now.
- **A face swap no longer breaks the character or the Wardrobe**: a piece of the face the game refused (Valentina's) was
  put on again every few seconds, so the swap went on over and over and every Wardrobe change waited behind it. Only
  what went on is kept on now. And a Wardrobe pick over a face or body swap goes on the character as they are, the way an
  outfit from My Outfits does: a build of their look from the wardrobe gave Lucia her own head back over the swap.
  Repair Automatically still looks after a face swap (only a swapped body is left alone).
- **No more repair loops over a swap**: after a body from someone near you, the game's guard for a look's leftovers took
  the body for leftovers and built Lucia again (she dropped from a few feet in another outfit, over and over, and "The
  game keeps dressing Lucia" came up). It leaves a swapped character alone now.
- **Back to My Own Face / Body** puts that part back exactly as the game makes it: every eye, tooth and lash of someone
  else's off, and your own skin tone back.
- **Face swaps are quicker and look right at once**: the face went on in its lowest detail and only took the person's
  real shape about 30 seconds later; it's asked for in full detail now, and read ahead while you rest on a name in the
  list. No wait for clothes when only the face changes either.
- **Take Off Everything works as anyone**: with Vicki's, Mandy's or Valentina's face or body on (their whole look),
  it took off only the accessories. The clothes come off too now, and the look is built again once so no part of the
  body goes missing.
- **Put Clothes Back puts back exactly what Take Off Everything took off**, also as Vicki, Mandy or Valentina and over
  any swap, piece by piece. It used to put the person's own default clothes on (their look's), or rebuild the character.
- **Face Swap > Nearest Person takes a person in the street's own face properly**: their head, eyes and teeth were keyed
  for their body, so on Lucia the eyes sat out of her head. They're keyed for your body now, like a story character's.
  Back to My Own Face also swaps a piece of the same name back to your own version.
- **Works next to mods that hook the game's dressing code**: with such a mod, the Wardrobe said "the game's dressing
  routines aren't where 1.0.2.1 has them" and nothing went on. A hooked routine is accepted now (the game goes through
  the hook too), so nobody has to turn the other mod off.
- **Copy Someone's Outfit takes all their jewellery**, also pieces in categories the menu has no name for.
- **A code with someone's face and body goes on over a character look too**: the look is taken off first, where the
  swap used to refuse ("take off the character look first") and only the clothes went on.
- **Hair stays as you set it**: a hair you pick right after a swap isn't put back to the old one any more, and Undo of a
  swap, a clone or a code puts the hair from before back. Going back to your own face keeps the make-up and brows you
  picked.
- **Preview While Browsing is off until you turn it on** (the switch at the top of each Wardrobe list).
- **Restore Lucia / Jason (First Good Point)** is on every main page now (home, the three libraries, the Wardrobe, Face &
  Body, Body Shape), with Undo. A restore forgets a face or body swap, so the swap isn't put back over it.
- **Face Swap > Apply Their Skin Tone is off by default**: the face's skin tone didn't match the body.
- **The app has a side bar** with the library, the Discord, Quick start and About.

- **Nearest Person takes the person in front of you, exactly as they are**: the one you look at (within about 15 m),
  not just the nearest one, who could be behind you. Their own face and body are read off them, keyed by the game for
  their body when the game keeps no key; before, the swap could take a fresh ped of their model instead, which gave a
  random face or build. When their own face or body can't be read, it now says so and changes nothing.
- **Clone Someone Near You** (Face & Body): the person in front of you, all of them, on you: face, body, skin tone, body
  shape, hair and its colour, and their clothes. Something to work from: Undo puts all of it back.
- **Preview While Browsing** (Wardrobe): rest on a piece in a list for a moment and it goes on the character, and the
  camera turns to show it from the front, framed on where it's worn (the head for hats and glasses, the feet for shoes),
  as a clothing store does. Move on and it comes off, leave the list and what they wore is back and the camera with it;
  select a piece to keep it. A switch at the top of each list turns it off.
- **The Wardrobe says "Wearing" only for what's on the character now**, read off them. It used to go by the game's
  wardrobe record, which a swap, a look or an outfit put on piece by piece leaves behind: clothes and hair showed as worn
  when they weren't.
- **Body Shape no longer grows a body part as you walk**: clothes fit, bounce, face shape and standing height took the
  value they had written for the game's own when the game handed it back a hair different, and added their change on
  top again, frame after frame (a player's thighs kept growing while walking). Their own values are now told apart
  within a margin, and kept near the bone's resting place.

## 1.1.3 - 2026-12-20

- **The install asks for your mods folder first**: Setup's first page, before anything is installed, asks for the mods
  folder your runner loads mods from, and checks it (ViceHook.dll or your other mods in it, or the runner's own mods
  folder). The menu, its OutfitBodyManager folder and ViceHook (if you need it) all go into that folder, and nowhere
  else. Before, the installer put the menu (and ViceHook) into the folders it guessed before you picked one, so when your
  runner loads mods from another folder the game never loaded the menu.
- **Put right for players it happened to**: installing or updating moves the menu into the folder you pick, brings over
  outfits and body types saved in the wrong folder, offers to take the stray copy out, and says plainly (in the
  installer, once in the app and once in game) that it was a bug and it's fixed.
- **Default Lucia and Default Jason are Lucia and Jason again**: they put back the face, body, skin and hair the game
  gives them (read from the game itself), and take off any look from someone else. Some players got Mandy or Valentina
  from them, because an older version kept someone else's face as "their own"; those players are told once that it
  was a bug and it's fixed.
- Updates go to the folder the game really loaded the menu from; when that isn't known, you're asked.

## 1.1.2 - 2026-12-19

- **The hair and its colour come with the face and body**: an outfit + body puts on the hair it was saved with, and its
  hair colour, along with the face and body (before, the clothes went on over the swap and your hair stayed). A code
  from the 1.0.0 app, which holds no hair, brings the hair of the person whose face it is. The skin tone comes with the
  face as before (Face Swap > Apply Their Skin Tone).

## 1.1.1 - 2026-12-19

- **Share codes carry the whole look**: a body type or outfit + body code now holds the swapped face and body
  themselves (the exact pieces, skin tone and body controls), not just whose they were. The person importing it gets
  that same face and body without their game having to make the person first. Before, a code named the person: a face
  or body from Nearest Person who isn't in the game's list came over as nobody, and anyone else had to be made again
  in the other game, which could fail or come out different, so only the clothes went on.
- **Every code keeps working**: codes from 1.0.0 and 1.1.0 import with everything they hold, and new codes still import
  in 1.1.0. One part of a code that's off (a hair piece, a face name) is left out and the rest still goes on, instead
  of the whole code being refused. Codes never expire: the format stays the same and new things are only added to it
  (tests lock this with real codes from 1.0.0 and 1.1.0).
- **A body type always puts its face and body on**: when the menu's own record already named the same person (from an
  earlier swap the game had since undone, or one paused after the game kept undoing it), 1.1.0 did nothing at all and
  only an outfit + body's clothes went on. Now the face and body go on again every time. A body type put on while
  another swap is still going on waits its turn instead of being refused. Every step is written to ViceHook.log.
- **Older outfit + body saves and codes put the face and body on too**: one saved before the swapped face and body were
  recorded (or saved while wearing someone's look) still holds that person's face and body pieces in its clothes list.
  They now go on as the face and body, and the clothes go on over them. Before, the wardrobe tried to put those pieces
  on as clothes and said "except 22 pieces the game wouldn't change", and the face stayed Lucia's.
- **Codes made by the 1.0.0 app put the face and body on too**: that app left the face, body, hair and make-up out of
  every code it made (only the clothes and sliders got in). A body or outfit + body the menu named after who you looked
  like ("Valentina Look 1", "Valentina Body 1") now puts that person's face on from its name, on the character's own body
  (nothing in those codes says the body was swapped, and their clothes were saved on the character's own body). The hair and
  make-up those codes never held can't come back: share the look again from 1.1.1 for those.
- A body type that uses someone this game doesn't have still puts on the rest (body, hair, make-up), with a notice.
- Outfit codes keep whose face and body the outfit was saved on (for the heads-up when it may not fit).
- **Updates always reach the game**: installing or updating while the game is running no longer leaves the old in-game
  menu in place. The old file is moved aside and the new one goes in for the next start, and every install checks the
  game really has the new menu, saying plainly when it doesn't. The installer also looks in the game folder the app is
  pointed at. The app shows "In-game menu is out of date" when the game has another version than the app, with a button
  that updates it. The menu notes where the game loaded it from, so every later install and update replaces that very
  file, wherever the game keeps it.

## 1.1.0 - 2026-12-19

- **Face Swap** and **Body Swap**, together at the top of Body Shape: another character's face, or body,
  on Jason or Lucia, picked from every person in the game's list, by group or by name (Valentina, Vicki...). Only what
  you pick changes: a face swap keeps your body, hair and clothes; a body swap keeps your face, hair and clothes. Undo
  and Back to My Own Face / Body. Where the game keeps no separate keys for a person's face or body (many story
  characters), their look goes on and everything else of yours goes straight back over it in the same pass. A person
  is read once and remembered, so picking them again is quick, and every piece loads at once. My Body Types, My
  Outfit + Body and share codes keep the swapped face and body ("face_of" / "body_of"), and putting one on swaps them
  too (body types saved before keep whatever face and body you have). Only adults of your character's sex are listed.
- **Nearest Person** on both swap pages: the person you aim at, else the one nearest you (25 m), exactly as they are,
  so you can walk around the map and take a face or body from anyone you see.
- **A body swap takes their shape too**: their body controls (chest, hips, belly, legs, arms, back) are read off them
  and set as Body Shape's values, so a body from Nearest Person or anyone else really changes. Their size and hip
  height aren't taken (they bent the knees). Your own sliders come back with your own body.
- **Any face with any body**: when a body only comes with someone's whole look and that can't be (a face from someone
  else, or your own face can't go back over their look), it's matched on your own body: their shape and skin tone.
- **A face swap brings their skin tone**, unless you also swapped the body (then the body's skin wins). Face Swap >
  Apply Their Skin Tone turns that off. Undo sits right under it on both swap pages, always there.
- **Body types keep everything but clothes**: hair, its colour, beard, brows, lashes, make-up, nails and tattoos are
  saved with the face, body and sliders, and put back on when you apply it (pieces made for the other body are left
  out).
- **Hair colour stays**: your hair, its colour and strands are kept by key, put back after every swap, and held for
  20 seconds after it in case the game builds them again.
- **Outfits keep your swaps**: with a swapped face or body, an outfit (or an outfit + body) from the library goes on
  over it: only the clothes and accessories change, with no fresh build of the character, so the swap stays exactly as
  it is. An outfit saved while swapped holds only the clothes (not the person's look, face or body pieces).
- **Default Lucia and Default Jason** in My Body Types: always there and can't be deleted. Each puts that character's
  own face and body back, with every Body Shape slider at its start.
- **A heads-up before a body swap that may not fit your clothes**: when someone's body only comes with their whole
  outfit, the first select says the clothes you're wearing may not fit it, and the row reads "Select again to go
  ahead". A face swap never touches your clothes, so it never asks. After a swap to another body you're told how many
  pieces of your clothes didn't fit it (Undo puts them back); nothing is said when the body stayed the same.
- **A heads-up before an outfit that may not fit**: an outfit remembers whose body you had when you saved it. Putting
  it on with another body (say, Lucia's outfit on Vicki's body) asks you to select it again first; the same body never
  asks, whatever face you have.
- **Saves named after who you look like**: saved with Valentina's face or body, a new save is "Valentina Outfit 1",
  "Valentina Body 1" and so on (rename it whenever you like).
- **Copy Someone's Outfit** (Wardrobe): walk up to anyone, or aim at them, and wear what they're wearing (clothes and
  accessories; your face, body and hair stay). Put My Outfit Back undoes it.
- **A simpler menu**: the Wardrobe is clothes only (Clothing, Hair & Body, Copy Someone's Outfit, Wearing Now, Take
  Off Everything, Put Clothes Back, Character Looks, Restore Story Outfit); its switches (Stay Undressed, Body Layers,
  which items are listed) moved to More Options. Face Swap and Body Swap sit together in Body Shape.
- **Jason and Lucia stay separate**: each one's face and body swaps, Body Shape sliders and looks only ever go on that
  character. When the game hands both the same ped (after a load or a switch), the ped's own model now decides who it
  is; before, Lucia's changes could load onto Jason.
- **Your swaps come back after loading**: Jason's and Lucia's last face and body go back on as soon as the game
  loads (or you switch to them), and stay until you change them. Settings > Keep My Swaps on Load turns that off, so
  they load as themselves.
- **Quicker, and it says what it's doing**: a card with a spinner shows the swap and its step ("This takes a few
  seconds. It isn't stuck."); pieces go on the frame they're loaded; the person under the selection is read ahead
  while you look at the list, so picking them is quick.
- **Walk while the menu is open**: the d-pad moves through the menu and the left stick walks; before, walking also
  scrolled the menu.
- **A slimmer menu, on the left**: narrower, thinner rows, shorter description and controls; it opens on the left
  (once for everyone; Settings > Appearance still moves it).
- **One outfits list**: the Wardrobe's own Outfits page is gone, and the outfits saved in its slots moved into My
  Outfits (once; one already there isn't added twice). The Wardrobe page also lost its copies of Body Shape and
  Restore Character (they're on the home page) and its info rows.
- **Pin to Top and Duplicate**, in game and in the app: a pinned outfit, body type or outfit + body is listed first
  in both; Duplicate makes a copy under the next free name ("Beach Day (2)").
- The app's "Add the Wardrobe's saved outfits" button is gone (the game moves them itself).

## 1.0.0 - 2026-12-19

The first release: Outfit & Body Manager's own in-game menu, a ViceHook plugin, and the desktop app.

- **Opens with R3 + d-pad Left** on a controller (hold R3, press Left) **or F3** on the keyboard. Both can be changed
  in the menu (Settings > Controls); the pad combo has six choices.
- **The menu** (`OutfitBodyManager.asi`): a dark glass panel with an accent colour, switches, sliders and value
  pickers, a description of the selected row, the controls at the bottom in your pad's labels, a name box, a yes / no
  card before anything is deleted, and its own notifications. Keyboard, mouse, Xbox and PlayStation pads. Settings:
  accent colour (7), left or right side, size (70 to 150%), blur behind the menu, warnings.
- **Wardrobe, Body Shape and Restore Character built in**: every clothing piece, hairstyle, tattoo and accessory,
  Wearing Now, Take Off Everything, Body Layers, Character Looks, saved outfit slots, Restore Story Outfit.
- **My Outfits, My Body Types and My Outfit + Body**: save what you're wearing, your body shape, or both together (an
  automatic name or one you type), put it on, rename, replace with what you have on, delete. The same library as the
  desktop app, in `mods\OutfitBodyManager\library`.
- **Runs beside your other mods.** Nothing has to be switched off or moved: the menu's pad and keyboard filters wrap
  another mod's instead of taking them over, and Body Shape's hooks go in front of another mod's hook on the same game
  routine, so both work. The installer puts back mods an early test build moved to `OutfitBodyManager-backup`.
- **ViceHook installed for you.** No ViceHook? install.bat (and Setup's "Install into my game now") offers to download
  the newest official ViceHook, checks it against its published SHA-256 and installs it with ViceHook's own installer.
  The app's "Install ViceHook" button runs it.
- **The desktop app**: a new look with rounded, animated buttons; your library with Outfits, Bodies and Both tabs and
  a search box; every piece of an outfit and every slider of a body type; share codes (`OUTFIT1-`, `BODY1-`,
  `BOTH1-`) to paste in Discord; import a code and it's in the game's menu straight away; combine an outfit and a body
  type into one outfit + body; bring in the Wardrobe's saved outfit slots.
- **Update banner**: when a new version is out, a bar at the top of the app says so, with Update now (runs
  update.bat, which checks the download's SHA-256 and keeps your library), What's new and Later.
- **Discord**: new releases are posted in the Discord updates channel. The app shows what the Discord is for:
  outfits, body types and full looks other players made, ready to import.
- **Tests**: the menu runs on Linux against a stand-in game in CI, it's built with Visual Studio on every push, the
  install scripts run on Windows, and the app's windows are opened on a virtual screen. Not yet run in the real game.
- Credits and licences are in NOTICE.md and the release's `licenses` folder.
