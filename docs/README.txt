SOLACEVI
=====================

Save, wear and share outfits and body types for Jason and Lucia, in game and on PC.


YOU NEED VICEHOOK
-----------------
The in-game menu is a ViceHook plugin. ViceHook is the free script hook that loads mods into the game:
  https://github.com/0x000NULL/vicehook/releases/latest
Don't have it? install.bat offers to download it, check it and install it for you.
Your other mods can stay: this menu runs beside them.


INSTALL (1 minute)
------------------
1. Close the game.
2. Double-click install.bat.
   It finds your mods folder (the one with ViceHook.dll in it) and puts the menu there. Your other mods stay where
   they are. Then the app gets a shortcut (it asks about the Desktop one).
3. Start the game: hold R3 (press the right stick in) and press d-pad Left, or press F3.

No ViceHook yet, or an older one than the menu needs (0.28.1, for Body Part Sizes)? install.bat offers to put in the
official ViceHook that comes in this folder (checked against its published SHA-256 when this release was made, with no
menu of its own), then puts this menu in. Say no and it tells you where to get it.

Rather do it yourself? Copy SolaceVI.asi from this folder into your mods folder (the one with ViceHook.dll).

Coming from 1.4.4 or older? The mod had another name then. Your saves and settings are copied into the SolaceVI folder by
themselves, and the old folder stays in your mods folder as a backup. install.bat takes the old menu file out. If you copy
SolaceVI.asi in by hand, delete the old .asi, so you don't have two menus.


IN GAME
-------
Open and close: R3 + d-pad Left on a controller, F3 on the keyboard. Change either in Settings: Open (Controller)
and Open (Keyboard).

  Up / Down on the d-pad ............. move (the left stick still walks while the menu is open)
  Enter, A ........................... select (wear an outfit, put on a character, open a page)
  Backspace, Esc, B .................. back (on the first page: close)
  Left / Right ....................... change a value; on a saved outfit, character or body, Right opens its options
  LB / RB, Page Up / Page Down ....... a page up or down the list
  The mouse works too: click a row to select it, click again to use it, right-click to go back.

Emote wheel, with the menu closed: hold d-pad Left, or Y on the keyboard. Point with the right stick or the mouse and let
go to play it on yourself; the X in the middle does nothing. To put an animation on it: Director > Animation, then Right.
Lock Controls, at the bottom of the menu: click the right stick, or press C. Only walking and looking around reach the
game until you press it again or close the menu. All of these can be changed in Settings.

Two looks each: Jason and Lucia both have their own look and a ped's, and each saves by itself. Being somebody else: Swap,
pick a person, Everything. That's Jason's Ped (or Lucia's Ped) then; men go on Jason, women on Lucia. To switch, each as you
left it: My Looks > Characters, then My Jason in the Jason folder, or Jason's Ped in Peds. You're
still Jason or Lucia to the game, so missions, shops and saving work as always.

  My Looks ........... your saved outfits and characters, two pages (LB / RB, or Tab). Each is sorted into Jason, Lucia and
                       Peds. An outfit is the clothes, hair, makeup and tattoos. A character is all of you: face, body,
                       hair and clothes. Save under the name it gets by itself, or type one with Save With a Name. Right
                       on one: rename, duplicate, pin to top, replace with what you have on, delete. Walking Styles and
                       Bodies (face, body, skin and hair without the clothes) are on the Characters page
  Swap ............... pick anyone in the game or the person nearest you, tick what you want from them (face, body, skin
                       tone, makeup, body hair, outfit, or everything), then Put On. The On You page puts it back
  Clothes ............ every clothing piece and accessory, Search All Clothing, Preview While Browsing, Wearing Now
  Hair & Makeup ...... hairstyles, colors, brows, beards, makeup and nails
  Body & Face ........ fat and muscle per body part, chest, hips, size, face shape, tattoos
  Director ........... people, poses, animations, the emote wheel, scenes, and Friend (early beta)
  Weather ............ any weather, rain, wind and snow
  Add-ons ............ the pages of other mods made for this menu. It's there once you have one
  Undo & Fix ......... Undo Last Change, Fix Missing Body Parts, Reset to Original Lucia (or Jason)
  Settings ........... buttons, language, color, see-through, side, size and length of the menu, blur, sounds, the old menu

An outfit belongs to the character who wore it: play as Lucia to wear Lucia's. A saved body goes on whoever you play.


ON PC
-----
The "SolaceVI" shortcut opens the app. It looks like the menu and has the same saves, and it updates within a
second when you save something in game. When a new version is out, a bar on its first page says so: press "Update Now".

  My Looks ........... your outfits and characters; click one to open it. Under More: bodies, poses, scenes and menu themes (and
                       your own theme), Put an Outfit on a Character, one code or a folder of files with every look
  Share .............. copies a look's code. Paste it in Discord or to a friend
  Add a Code ......... press Paste and it says what's in the code, then Add It. It's in the game's menu straight away. Import
                       File is here too
  On a look's page ... Pin, Change the Name, Duplicate, Export File, What's in It, Delete: here or in game, both see it
  Add-ons ............ other mods that have a page in the menu: which ones are in your game and running, with Update and
                       Uninstall, and the ones you can get
  Updates & Fixes .... what's installed, what's missing, and a button that puts it right
  Settings ........... the game folder, update notices, How It Works, credits

The keyboard works everywhere: arrows or Tab, Enter, Esc to go back, Ctrl+F to find a look.


UPDATE
------
Double-click update.bat. It downloads the newest release, checks it against the release's SHA-256 list, updates this
folder, then the in-game menu in every install. Your outfits and body types are kept. A ViceHook older than the menu
needs is offered an update too.


UNINSTALL
---------
uninstall.bat takes the in-game menu out of your game. ViceHook and your other mods stay. Your outfits and body types stay in
mods\SolaceVI\library (a reinstall finds them again).


IF SOMETHING DOESN'T WORK
-------------------------
- Nothing opens: is ViceHook.dll in the same mods folder as SolaceVI.asi? ViceHook.log there says which
  plugins it loaded. An old ViceHook? Run install.bat after its own installer, or update ViceHook.
- F3 does nothing: your emulator or another mod uses F3. Pick another key in Settings > Open (Keyboard) (open the menu
  with R3 + d-pad Left).
- Another mod's menu opens too: it uses the same key. Pick another in Settings > Open (Keyboard) or Open
  (Controller).
- "Couldn't read what you're wearing": you're playing someone other than Jason or Lucia. Change back, then save.
- "It's Lucia's outfit, and you're playing Jason": outfits are per character. Switch to Lucia.

Join our Discord for outfits, body types and full looks other players made (ready to import), to show off your own,
for setup help, and for update news first: https://discord.gg/kd5SGZCt8M


Credits: wardrobe, body shape and weather engine by ACDevkit and contributors (MIT License); Body Shape and Face Shape
research by Modmee, KLVS and Z-ROX; Snow on the Ground research from Dynamic Weather & Seasons by lagman-kgierek;
ViceHook by Ethan Aldrich (MIT License). See the licenses folder.
Story mode only. It never touches online play.
