// SolaceVI 2.0.0 beta 2 - what the new menu brings along (skin.cpp): its lettering, the banner picture and the
// keyboard sounds, all inside SolaceVI.asi (menu/assets, SolaceVI.rc).
#pragma once
#include <cstdint>
#include <string>
namespace skin {
// Script thread, once: the files put where ViceHook reads them from (<mods>\SolaceVI\look), and the lettering, the
// picture and the sound calls looked up. Whatever this ViceHook hasn't got is left out: the menu works without all of it.
void init();
int font(bool bold, bool other);           // a font number for drawTextFont, -1: none, the standard lettering then. other: the one with the
                                           // Russian letters, loaded when it's first needed
bool bannerSize(float* w, float* h);       // false: no picture
void drawBanner(float sx, float sy, float sw, float sh, float x, float y, float w, float h, float alpha);  // a part of it, in 0..1 of the window

// ---- Sounds: one for each press (when a press does two things, the one that says most) ----
enum Sound { S_NONE, S_MOVE, S_BACK, S_CLICK, S_SELECT, S_OPEN, S_NOPE, S_SAVED };  // the later one wins a press
void play(Sound s, int volume, bool held);  // volume 0..100 (50: as they were made); held: a direction held down
// A fade from one see-through colour to another (ViceHook 0.24.0's drawGradient), its corners rounded by radius; line over 0: only
// its outline, that wide (both in 0..1 of the window's height). fades(): this ViceHook has it.
bool fades();
void fade(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float radius, float line);

// The game blurred behind the panes. ViceHook can do it (drawBlur, 0.21.0) only while it draws in the game's own picture: a line in
// its ViceHook.ini ([overlay] in_frame=1), off as it comes and read once, when the game starts. The menu changes that line only when
// the player asks for the blur in Settings (or switches it off again), and nothing else in the file.
enum Blur { BLUR_NONE, BLUR_OFF, BLUR_RESTART, BLUR_ON };  // can't here; that line is off; it's on from the next start; it works now
Blur blurState();
void blur(float x, float y, float w, float h, float strength);  // nothing unless BLUR_ON
bool setInFrame(bool on, std::string* why);                     // that line, on or off
std::string iniWith(const std::string& text, const char* section, const char* key, const char* value, bool* ok);  // an ini file's text with one value changed
#ifdef SVI_TEST
void simStart(int inFrame, bool fades);  // as if the game had started with that line, with or without drawGradient
#endif
}  // namespace skin
