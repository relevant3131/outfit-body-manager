// SolaceVI - the menu (our own; omui.cpp).
//
// The engine's pages (the engine's wardrobe, Body Shape and Restore Character code) build their rows through the engine's
// ui:: page API, declared in engine/src/core.h. omui.cpp is this tool's own implementation of that API: its own look,
// its own input, its own open key and pad combo, its own notifications. Nothing of the engine's menu is in it.
//
// What the rest of the tool needs from the menu beyond that API is here.
#pragma once
#include <cstdint>
#include <string>
#include <functional>
#include <utility>
#include <vector>
#include "skin.h"

namespace ui { struct Menu; }
namespace omui {
// ---- Settings (SolaceVI\settings.ini) ------------------------------------------------------------------------
struct Look {
    int accent = 0;        // index into accentNames()
    int side = 0;          // 0 left (the default since 1.1.0), 1 right
    int scale = 100;       // Menu Size, % (10 .. 150): of its size at 1080p from 70 up (omui.cpp, menuScale)
    int length = 100;      // Menu Length, % (10 .. 100): how much of the room down the screen a long list takes
    bool blur = true;      // the game blurred behind the menu (ViceHook 0.21 and newer; else a darker panel)
    bool warnings = true;  // warnings and errors as notifications too (always in ViceHook.log)
    // 2.0.0 beta 2, the new menu (solace.inc, newmenu.cpp). The old one keeps its own settings above.
    bool newMenu = true;   // false: the old menu
    int solAccent = 0;     // 0: SolaceVI purple, else accentNames()[n - 1]
    int clear = 50;        // how see-through the glass is, 0..100
    bool solBlur = false;  // the game blurred behind it: only with ViceHook's in-frame overlay on, which is off as it comes
    bool blurOurs = false; // ViceHook's in_frame was switched on by Blur the Game, so switching that off switches it off
    bool myTheme = false;  // your own theme's colours in place of the purple
    bool sounds = true;    // soft keyboard sounds in the menu
    int soundVol = 50;     // 0..100; 50: as they were made
    bool locked = false;   // Lock Controls (lock.inc): on until it's switched off; the game is only held while the menu is open
};
Look& look();
// 1.3.3: a theme (Settings > Appearance > Theme; shared as THEME1- codes by the desktop app). Colours 0xRRGGBBFF.
struct Theme {
    bool custom = false;        // off: the standard look
    std::string name;
    uint32_t accent = 0x3D8BFFFF, panel = 0x0A0E16FF, header = 0, text = 0xEEF1F7FF;  // header 0: a shade lighter than the panel
    int opacity = 91;           // % (40 .. 100)
    int round = 100;            // % of the standard corners (0 .. 150)
    // 1.3.3 (Nate: "players can redo the entire look of the menu"): every other part of the look. A colour of 0 is the
    // standard one worked out from the colours above; the numbers' defaults are the standard look.
    uint32_t accent2 = 0;       // the second colour of the gradients (glow, top line, sliders)
    uint32_t subtext = 0;       // descriptions, values and the path
    uint32_t select = 0;        // the selected row's highlight
    uint32_t selText = 0;       // the selected row's words
    uint32_t outlineCol = 0;    // the panel's edge
    int outline = 50;           // how strong the edge is (0 .. 100)
    int glow = 100;             // the header's light (0 .. 100)
    int selStyle = 0;           // 0 soft, 1 solid, 2 outline, 3 bar only
    int headerStyle = 0;        // 0 glow, 1 flat, 2 band (a gradient across the header)
    int iconStyle = 0;          // 0 tiles, 1 plain icons, 2 no icons
    int topLine = 1;            // the gradient line along the top
    int textSize = 100;         // % (90 .. 115)
    int font = 0;               // 0 standard, 1 light, 2 bold
};
// The standard theme as a whole, the ones that come with the menu, and the look on screen as a theme (to save it).
const std::vector<std::pair<std::string, Theme>>& readyThemes();
Theme& theme();
void applyTheme();  // after a change to theme()
void saveTheme();
std::vector<std::string> accentNames();
uint32_t accentColour();

// The open key and pad combo. Pad combo: XInput button bits; the second one pressed while the first is held.
struct Keys {
    int key = 0x72;            // F3 (VK_F3); 0: no keyboard key
    int padHold = 0x0080;      // R3 (XINPUT_GAMEPAD_RIGHT_THUMB)
    int padPress = 0x0004;     // d-pad Left (XINPUT_GAMEPAD_DPAD_LEFT)
    // 1.2.0: Undo, anywhere: Ctrl + this key (0: none), and a pad combo (with the menu open, X / Square too)
    int undoKey = 'Z';
    int undoPadHold = 0x0080;  // R3
    int undoPadPress = 0x0002; // d-pad Down (XINPUT_GAMEPAD_DPAD_DOWN)
    // 2.0.0 beta 4: the emote wheel, open while these are held. wheelPadHold: a button held first (0: only wheelPad, held a moment)
    int wheelKey = 'Y';        // free in the game's keys on every runner we read up on
    int wheelPadHold = 0;
    int wheelPad = 0x0004;     // d-pad Left; 0: no pad button
    // 2.0.0 beta 4: Lock Controls, with the menu open, each pressed on its own
    int lockKey = 'C';
    int lockPad = 0x0080;      // R3
};
Keys& keys();
struct PadCombo { const char* name; int hold, press; };
const std::vector<PadCombo>& padCombos();  // the combos Settings offers; index 0 is the default (R3 + d-pad Left)
int padComboIndex();                       // keys() as an index into padCombos(), -1 if it's another
std::string keyName(int vk);               // "F3", "Insert"; "None" for 0
std::string openKeysText();                // "R3 + d-pad Left, or F3" (for messages)
const std::vector<PadCombo>& undoCombos(); // 1.2.0: the Undo combos Settings offers; index 0 is the default (R3 + d-pad Down)
int undoComboIndex();
std::string undoKeysText();                // "Ctrl+Z, R3 + d-pad Down, or X in the menu"
constexpr int kWheelSlots = 7;             // the emote wheel (wheel.inc): this many to a wheel, and Stop
const std::vector<PadCombo>& wheelButtons();  // what Settings offers for it; hold 0: press itself is held
int wheelButtonIndex();
std::string wheelKeysText();               // "D-pad Left held, or Y held"; "" for none
bool wheelOpen();
const std::vector<PadCombo>& lockButtons();  // Lock Controls' (lock.inc); press isn't used
int lockButtonIndex();
bool controlsLocked();
void setUndo(void (*undo)());              // what the Undo key and combo do
double slidAt();  // 2.0.1: when a slider was moved last
void setOnAction(void (*onAction)());      // 1.2.0: called whenever a row is selected or Undo pressed (the player acts)

void loadSettings();
void saveSettings();

// ---- 2.0.0 beta 2: the new menu beside the old one (newmenu.cpp has its pages, solace.inc its look) ------------------------
bool newMenu();
void useNewMenu(bool on);                  // the other one, from its Home (kept in settings.ini)
void setHomes(int oldHome, int newHome);
void setAlias(int from, int to);           // in the new menu, whatever opens page `from` opens `to`
struct TabSet {                            // pages side by side under one name, LB / RB (Tab) between them
    std::string title;
    std::vector<std::pair<int, std::string>> pages;
    std::function<std::vector<std::pair<const char*, std::string>>()> strip;  // "On you": icon and words, always in view
    std::function<int(int)> count;           // how many are behind each tab
    const char* on = "On you";               // what the strip's words are about
};
void addTabs(TabSet t);
struct Sides { int page; std::function<bool(int dir)> go; std::string hint; };  // LB / RB on a page: the one before or after
void addSides(Sides s);
void sfx(skin::Sound s, bool held = false);  // this frame's press did this (one sound a frame, the one that says most)

// ---- The menu --------------------------------------------------------------------------------------------------------
void setHome(int menuId);
bool backTo(int page);                    // to that page, when it's one you came through (an add-on's own pages); false: it isn't
void toHome();                            // 1.4.1: from whatever page back to Home, open or not                  // the page the menu opens on
void setTitle(const std::string& brand);   // the brand line at the top of the panel
void captureKey(void (*done)(int vk));     // the next key pressed goes to done (Esc: 0), not to the menu
bool padInUse();                           // the last input was on a pad (for the prompts)
// Typing a name: a text box over the menu. Enter (A) gives the text to done; Esc (B) cancels.
void askText(const std::string& prompt, const std::string& initial, void (*done)(const std::string&, void*), void* ctx);
// The same for an add-on (addon.cpp): up to `most` letters, and text pasted into it that has several lines or doesn't fit goes to done whole.
void askLong(const std::string& prompt, const std::string& initial, int most, std::function<void(const std::string& text, bool whole)> done);
// A yes / no card over the menu (the dangerous answer last, the safe one selected first).
void confirm(const std::string& question, const std::string& yes, void (*done)(void*), void* ctx);

// A "working" card for a change that takes a few seconds (Face and Body Swap): what's going on and the step it's on, with
// a spinner, so a wait never looks like the game hung. Any fiber; an empty title takes it away.
void working(const std::string& title, const std::string& step = "");
bool workingShown();  // the card is up (the simulator's tests)
bool confirmShown();  // 1.3.7: a yes-or-no question is up (the simulator's tests)
// 1.3.2: a hint card (title and lines) where the notifications go, until called with an empty title (live posing).
void hint(const std::string& title, const std::vector<std::string>& lines = {});

void groupRows(ui::Menu& m);  // groups.cpp: the page's rows in groups under title bars, for the pages it knows (after each rebuild)

// Script thread, every frame: input, the open key, the menu and the notifications drawn.
void tick(double now, float dt);
bool drewThisFrame();  // the menu or a notification was drawn this frame (wine::frame)
// 1.2.0: the part of the screen, across, the open menu and its picture card take (0..1); false when it's closed.
bool screenUsed(float* x0, float* x1);
void windowSize(float* w, float* h);  // the game window's size in pixels
}  // namespace omui
