// Outfit & Body Manager - My Outfits, My Characters and its Bodies page (library.cpp).
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>
namespace metaped { struct Worn; }
namespace ui { struct Menu; }
namespace library {
void init();          // once, at the start: the folders and the first read
void buildPages();    // the three pages and their item pages (once)
int outfitsPage();
int bothPage();
int bodiesPage();       // Bodies, opened from My Characters
int count(bool outfits);  // true: outfits; false: bodies
int mpOutfitsPage();    // 1.4.1: the lists for ZexM
int mpBothPage();
int countMp(bool outfits);  // true: its outfits; false: its characters
const char* outfitsName();  // the outfits list that is used now: "SP Outfits", or in ZexM "MP Outfits"
int countBoth();          // characters
std::vector<std::pair<const char*, std::string>> onYou();  // 2.0.0: icon and words: the saved outfit and character on you now
void tick(double now);
// 1.2.0: Undo for any change to the character you play (clothes, hair, body shape, face and body swaps): the look before
// the last change back on. Up to 30 steps for each of Jason and Lucia.
void undoLast();
void noteSwap(int w, bool withClothes, const std::vector<metaped::Worn>& hair);  // a face or body swap was made on lead w: one Undo step (faces.cpp)
void notePed(std::function<void()> back);  // 2.0.0 beta 5: you became a ped of your own: Undo is going back to who you were (the menu's own fiber)
size_t undoSteps();
// ---- 2.0.0 beta 23: Jason and Lucia each have two looks, their own and a ped's, and both keep what you change (two_looks.inc)
int lookSlot(int w);                   // the one lead w has on: 0 their own, 1 the ped's
void flipLook();                       // the other one goes on
bool pedTurnedBack(int w);             // beta 25: another mod keeps taking the ped off lead w: back in their own look (false: the ped isn't on)
void ownLookThen(std::function<void()> then);  // their own on (the ped is kept), then this
void lookRow(ui::Menu& m);             // Swap > On You: which one is on, and the switch
std::string pedLookName(int w);        // who their ped is ("" nobody yet)
bool flippingNow();                    // one of them is going on: no steps, nothing noted
void lookBefore(int w);                // before a swap: the look that's on is kept
bool lookMoved(int w, bool someoneElse, bool any, bool person);  // worker, after a swap: did it become the other look?
void undoHair(bool self);  // the hair on now (self: tattoos, makeup and the like too) goes into the next clothes step
void undoAlso(std::function<void()> worker);  // 2.0.0: the next step's Undo does this too, after the rest (worker fiber); nullptr: forget it
// 1.3.8 (Keep It On): how many clothing pieces of a saved outfit's 1:1 list aren't in `on` (hair and body aren't counted).
int keepMissing(const std::string& list, const std::vector<metaped::Worn>& on, bool versions = false);
// 1.3.2, the Director: every saved outfit (and outfit + body set) as {name, its outfit list}.
std::vector<std::pair<std::string, std::string>> outfitList();
// 2.0.0 beta 29, a friend (friend.cpp): a saved character, read only (false: it's gone, or doesn't say whose face and body it has).
struct PedSave { std::string file, name, who, list, shape; };
bool friendSave(const std::string& file, PedSave* out);
int friendOutfits();      // beta 32: SP Outfits and SP Characters once more, side by side, for the friend: the same lists and folders
int friendCharacters();
}  // namespace library
