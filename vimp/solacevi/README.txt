SolaceVI for VI:MP (test version)
=================================

The Outfit & Body Manager menu for your own VI:MP server. Only you put it in. Everyone who joins gets it by itself.
It has been tried in the game a little: the menu opens and clothes change. Tell us what goes wrong.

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
one of them (the game's lock) to run faster. That speed setting has to be off while you play VI:MP. It can cost you fps.
Everyone who plays on larp-more-better needs one of these on their own PC:
- Only for VI:MP (story mode stays as it is, and your story mode saves come along): close the game and VI:MP, then open VI:MP with the file
  "VI-MP with clothes on.cmd" from this zip, every time. If it can't find VI:MP, put it in the folder where vimp.exe is.
- For good, in story mode too: close the game and VI:MP, press the Windows key and R, paste
  cmd /c setx LARP_TTAS_SPINFIX 0  and press Enter. Then open VI:MP.
  To undo it, do the same with  cmd /c reg delete HKCU\Environment /v LARP_TTAS_SPINFIX /f
Low fps? Undo it and look again. Then it was this setting, or something VI:MP only does with it off.
In VI:MP, F8 and then  resmon  shows what our menu takes: the line that says solacevi, under This game.
Still off? Look for "outfit: off" in  %APPDATA%\ViMP\client\vimp.log  and send us that file.

DO FRIENDS SEE ALL OF YOU?
Stand next to each other. In the menu: Undo & Fix, What Others See. It names what their screens miss.

DO FRIENDS SEE YOUR HAIR COLOR?
They should, about 20 seconds after you pick one or they come near you. It happens by itself. Ask them what color your hair is.
Wrong color? Undo & Fix, Hair Color Test, Send My Hair Color Again. Tell us if that helped.

TIME, WEATHER, PEOPLE AND TRAFFIC
- Weather & Time in the menu is only for the person whose PC runs the server. Join with  Play on it  on the Host server page:
  that's how it knows it's you.
- VI:MP starts with empty streets. In Host server, stop the server and add these three settings (convars), then Save & start:
    vimp_worldsync  on       everyone sees the same people and cars
    vimp_npc_dense  50       how many people, 0 to 100 (100 is the game's usual number)
    vimp_traffic_dense  50   how many cars, 0 to 100
  More of them costs more fps.

FRIENDS CAN'T JOIN?
Keep VI:MP open on your PC: the server stops when you close it. Let vimp-server through when Windows asks, and open
port 7788 (UDP and TCP) on your router.

YOUR STORY MODE SAVES
My Looks, Story Mode has the outfits and characters you saved in story mode. Select one to clone it into My Looks. Right puts it
on without cloning it. Nothing there changes story mode.
- They get there when you open VI:MP with the file  "VI-MP with clothes on.cmd"  from this zip. Do that every time and new
  saves come along. Close the game and VI:MP first. It takes a moment longer when you have a lot of them.
- A character comes with the body and height it was saved with, sliders too. When a save doesn't have someone's exact face or body
  in it, the menu says so and the game picks one.
- Only you see them: the first person who joins from the PC that runs the server. Join with  Play on it.
- Anyone else, or back to story mode: codes. A look's options here, Copy Code. In the app: Import a code. The other way, Share in the
  app gives you a code, and My Looks, Paste a Code takes it. Copy All My Looks makes one code of them all, for the app's next update.

GOING BACK
Click  solacevi  out of the list on Host server and press Save & start. Looks saved on the server stay there.

SETTINGS
Open  config.lua  in Notepad: another key, parts of the menu to switch off, who may change the weather.

SOMETHING WRONG?
Send a picture of the menu and the file  %APPDATA%\ViMP\server\server.log
