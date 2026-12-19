OUTFIT & BODY MANAGER
=====================

Save, wear and share outfits and body types for Jason and Lucia, in game and on PC.


YOU NEED VICEHOOK
-----------------
The in-game menu is a ViceHook plugin. ViceHook is the free script hook that loads mods into the game:
  https://github.com/0x000NULL/vicehook/releases/latest
Unzip it and run its install.bat. When it asks which menu you want, pick "none" (this is your menu).
You don't need Kerosene or any other menu.


INSTALL (1 minute)
------------------
1. Close the game.
2. Double-click install.bat.
   It finds your mods folder (the one with ViceHook.dll in it) and puts the menu there. If Kerosene or the old Kerosene
   add-on (OutfitManager.asi) is there, it moves them to an OutfitBodyManager-backup folder next to the mods folder (it asks
   about Kerosene first): this menu doesn't use them, and Kerosene would change your character at the same time.
   Then the app gets a shortcut (it asks about the Desktop one).
3. Start the game: hold R3 (press the right stick in) and press d-pad Left, or press F3.

No ViceHook yet? install.bat says so, opens its download page if you want, and stops. Install ViceHook, then run
install.bat again.

Rather do it yourself? Copy OutfitBodyManager.asi from this folder into your mods folder (the one with ViceHook.dll).

Used the old Kerosene add-on? Your outfits and body types are brought over by themselves the first time the menu or the app starts.


IN GAME
-------
Open and close: R3 + d-pad Left on a controller, F3 on the keyboard. Change either in Settings > Controls.

  Up / Down, d-pad, left stick ....... move
  Enter, A ........................... select (wear an outfit, apply a body type, open a page)
  Backspace, Esc, B .................. back (on the first page: close)
  Left / Right ....................... change a value; on a saved outfit or body type, Right opens its options
  LB / RB, Page Up / Page Down ....... a page up or down the list
  The mouse works too: click a row to select it, click again to use it, right-click to go back.

  My Outfits ......... save what you're wearing (an automatic name, or Save As... with a name you type), wear any of
                       them, and with Right: rename, replace with what you have on, delete (it asks first)
  My Body Types ...... the same for your body shape
  Wardrobe ........... every clothing piece, hairstyle, tattoo and accessory; Wearing Now, Take Off Everything, Body
                       Layers, Character Looks, the saved outfit slots, Restore Story Outfit
  Body Shape ......... fat and muscle per body part, chest, hips, size, face, clothes fit, bounce
  Restore Character .. Jason or Lucia back to the restore point taken this session
  Settings ........... controls, accent colour, which side, size, blur, warnings

An outfit belongs to the character who wore it: play as Lucia to wear Lucia's. Body types go on whoever you play.


ON PC
-----
The "Outfit and Body Manager" shortcut opens the app. It shows the same outfits and body types as the game, and
updates within a second when you save something in game.

  Share ....... select one, press Share, then Copy code. Paste it in Discord.
  Import ...... paste a code (OUTFIT1-... or BODY1-...) and press Import. It's in the game's menu straight away.
  Rename, Delete: here or in game, both see it.
  "+ Add the outfits saved in the Wardrobe's slots" brings in the Wardrobe > Outfits slots.


UPDATE
------
Double-click update.bat. It downloads the newest release, checks it against the release's SHA-256 list, updates this
folder, then the in-game menu in every install. Your outfits and body types are kept. (ViceHook is updated by its own
installer.)


UNINSTALL
---------
uninstall.bat takes the in-game menu out of your game. ViceHook stays. Anything install.bat moved out (Kerosene, for
one) is in the OutfitBodyManager-backup folder next to the mods folder. Your outfits and body types stay in
mods\OutfitBodyManager\library (a reinstall finds them again).


IF SOMETHING DOESN'T WORK
-------------------------
- Nothing opens: is ViceHook.dll in the same mods folder as OutfitBodyManager.asi? ViceHook.log there says which
  plugins it loaded. OutfitBodyManager.asi needs ViceHook 0.20.0 or newer.
- F3 does nothing: your emulator or another mod uses F3. Pick another key in Settings > Controls (open the menu with
  R3 + d-pad Left).
- "Kerosene is running too": Kerosene is still in the mods folder. Run install.bat again and let it move Kerosene out.
- "Couldn't read what you're wearing": you're playing someone other than Jason or Lucia. Change back, then save.
- "It's Lucia's outfit, and you're playing Jason": outfits are per character. Switch to Lucia.

Shared outfits, body types and creations from the community: https://discord.gg/kd5SGZCt8M


The wardrobe and body shape engine is Kerosene's (ACDevkit and the Kerosene contributors, MIT License).
ViceHook is by Ethan Aldrich (MIT License). See the licenses folder.
Story mode only. It never touches online play.
