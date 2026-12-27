// Outfit & Body Manager 2.0.0 beta 2 - what the new menu brings along (skin.cpp): its lettering, the banner picture and the
// keyboard sounds, all inside OutfitBodyManager.asi (menu/assets, OutfitBodyManager.rc).
#pragma once
#include <string>
namespace skin {
// Script thread, once: the files put where ViceHook reads them from (<mods>\OutfitBodyManager\look), and the lettering, the
// picture and the sound calls looked up. Whatever this ViceHook hasn't got is left out: the menu works without all of it.
void init();
int font(bool bold);                       // a font number for drawTextFont, -1: none, the standard lettering then
bool bannerSize(float* w, float* h);       // false: no picture
void drawBanner(float sx, float sy, float sw, float sh, float x, float y, float w, float h, float alpha);  // a part of it, in 0..1 of the window

// ---- Sounds: one for each press (when a press does two things, the one that says most) ----
enum Sound { S_NONE, S_MOVE, S_BACK, S_CLICK, S_SELECT, S_OPEN, S_NOPE, S_SAVED };  // the later one wins a press
void play(Sound s, int volume, bool held);  // volume 0..100 (50: as they were made); held: a direction held down
}  // namespace skin
