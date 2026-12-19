OUTFIT & BODY MANAGER
=====================

Save, wear and share outfits and body types for Jason and Lucia, in game and on PC.


INSTALL (1 minute)
------------------
1. Close the game.
2. Double-click install.bat.
   It asks which emulator you play on, then Kerosene's own installer finds your mods folder, installs or updates
   Kerosene, and backs up anything it replaces (in a Kerosene-backup folder next to the mods folder). An old copy of
   Kerosene under another name (like flock.asi) is moved out so nothing runs twice. Then the in-game menu goes in,
   and the app gets a shortcut (it asks about the Desktop one).
3. Start the game and press F3.

The app's header says "In-game add-on not installed"? Press "Run install.bat" right next to it.

Rather do it yourself? Copy OutfitManager.asi and Kerosene.asi from this folder into your mods folder (the one that
already has Kerosene.asi in it), replacing Kerosene.asi.


IN GAME
-------
F3, or hold RB and press d-pad Down: the quick menu.

  Up / Down, d-pad, left stick ....... move
  Enter, A ........................... wear the outfit / apply the body type / save (on the + row)
  Tab, Left / Right, LB / RB ......... Outfits or Body Types
  N, X ............................... save what you have on as a new one
  F2 ................................. rename (type the name)
  Y, right-click ..................... options: wear, rename, replace with what you have on, delete
  Delete ............................. delete (asks first)
  Esc, B, F3 ......................... close
  The mouse works too: click a row to select it, click again to wear or apply it.

It's also in Kerosene's menu: Addons > Outfit & Body Manager (save with a name you type, wear, rename, replace,
delete). Change F3 or the controller combo in Kerosene: Settings > Hotkeys > Addon Hotkeys.

An outfit belongs to the character who wore it: play as Lucia to wear Lucia's. Body types go on whoever you play.


ON PC
-----
The "Outfit and Body Manager" shortcut opens the app. It shows the same outfits and body types as the game, and
updates within a second when you save something in game.

  Share ....... select one, press Share, then Copy code. Paste it in Discord.
  Import ...... paste a code (OUTFIT1-... or BODY1-...) and press Import. It's in the game's quick menu straight away.
  Rename, Delete: here or in game, both see it.
  "+ Add the outfits Kerosene saved" brings in Kerosene's own Wardrobe > Outfits slots.


UPDATE
------
Double-click update.bat. It downloads the newest release, checks it against the release's SHA-256 list, updates this
folder, then Kerosene and the in-game menu in every install. Your outfits and body types are kept.


UNINSTALL
---------
uninstall.bat takes the in-game menu out of your game and puts Kerosene's own build back. Your outfits and body types
stay in mods\Kerosene\addons\flock.outfit-body-manager\library (a reinstall finds them again).


IF SOMETHING DOESN'T WORK
-------------------------
- The quick menu says "This needs the Kerosene build that comes with Outfit & Body Manager": Kerosene's own updater
  replaced it with an official build. Run update.bat here.
- F3 does nothing: another mod uses F3. Pick another key in Kerosene: Settings > Hotkeys > Addon Hotkeys.
- "Couldn't read what you're wearing": you're playing someone other than Jason or Lucia (a model from the Model
  Changer). Change back, then save.
- "It's Lucia's outfit, and you're playing Jason": outfits are per character. Switch to Lucia.

Shared outfits, body types and creations from the community: https://discord.gg/kd5SGZCt8M


Kerosene is by ACDevkit and the Kerosene contributors (MIT License). See the licenses folder.
Story mode only. It never touches online play.
