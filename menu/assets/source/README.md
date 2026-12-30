What the new menu brings along (menu/src/skin.cpp, SolaceVI.rc).

- `banner.jpg`: Hanna's own picture, made smaller (1120 x 630). The whole of it is behind Home's two lines of words; the other pages
  show a strip from under its lettering (solace.inc, solBanner).
- `sounds/*.wav`: made from scratch by `sounds.py`, no samples ("Feather"). They are 4.32 times as loud as the script makes them, all
  alike, so the menu's volume has room above: at 50 they play exactly as the script made them (skin.cpp, play). Another set: the same ten file
  names in `sounds`, 48 kHz mono WAV, made louder by the same amount.
- `Sora-Medium.ttf`, `Sora-Bold.ttf`: Sora, SIL Open Font License 1.1 (`Sora-OFL.txt`). Weights 500 and 700 made from the variable
  font at https://github.com/google/fonts/tree/main/ofl/sora with fontTools (`varLib.instancer`), with the height that Windows reads
  (usWinAscent, usWinDescent) set to the font's own ascent and descent.
- `Onest-*.ttf`: Onest at weights 500 and 700, Latin and Cyrillic letters only, SIL Open Font License 1.1 (`Onest-OFL.txt`). For Russian (languages/).
  Its usWinAscent and usWinDescent are set the same way.
