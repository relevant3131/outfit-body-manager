SolaceVI for VI:MP (test version)
=================================

The Outfit & Body Manager menu for your own VI:MP server. Only you put it in. Everyone who joins gets it by itself.
It has not been tried in the game yet.

PUT IT IN
1. Press the Windows key and R, paste  %APPDATA%\ViMP\server\resources  and press Enter.
   (No such folder? Open VI:MP, go to Host server, press Save & start once, then stop it.)
2. Open this zip and drag the  solacevi  folder in there.
3. In VI:MP go to Host server. Under Resources, click  solacevi  so it moves to the list that starts.
4. Set "Who can join" to  Network and internet.  Press  Save & start.
5. Press  Play on it.  In the game, press  F4.  Or type  /solace  in the chat. On a controller, press the right stick and D-pad
   down together.

UPDATING FROM AN OLDER TEST
Put the new  solacevi  folder over the old one and press  Save & restart.  Saved looks stay.

CLOTHES WON'T CHANGE?
The menu says VI:MP has switched clothes off on your PC. VI:MP checks parts of the game first, and larp-more-better changes
one of them (the game's lock) to run faster. Turn that one speed setting off:
1. Close the game and VI:MP.
2. Press the Windows key and R, paste  cmd /c setx LARP_TTAS_SPINFIX 0  and press Enter.
3. Open VI:MP and join again.
Everyone who plays on larp-more-better has to do this on their own PC. It counts for story mode too and may cost a few fps.
To undo it, do the same with  cmd /c reg delete HKCU\Environment /v LARP_TTAS_SPINFIX /f
Still off? Look for "outfit: off" in  %APPDATA%\ViMP\client\vimp.log  and send us that file.

DO FRIENDS SEE ALL OF YOU?
Stand next to each other. In the menu: Undo & Fix, What Others See. It names what their screens miss.

DO FRIENDS SEE YOUR HAIR COLOR?
Undo & Fix, Hair Color Test. It has two ways to make it show. Try each one and tell us which works, 1, 2 or none.
On your own: press Put a Test Color On, then Way 1 on Me, then Way 2 on Me, and see which one changes your hair.

FRIENDS CAN'T JOIN?
Keep VI:MP open on your PC: the server stops when you close it. Let vimp-server through when Windows asks, and open
port 7788 (UDP and TCP) on your router.

BRING YOUR SAVES
- One save: Share in the Outfit & Body Manager app gives you a code. Here: My Looks, Paste a Code.
- Back to story mode: a look's options here, Copy Code. In the app: Import a code.
- All saves at once: My Looks, Copy All My Looks. The app needs its next update for that one.

GOING BACK
Click  solacevi  out of the list on Host server and press Save & start. Looks saved on the server stay there.

SETTINGS
Open  config.lua  in Notepad: another key, parts of the menu to switch off, who may change the weather.

SOMETHING WRONG?
Send a picture of the menu and the file  %APPDATA%\ViMP\server\server.log
