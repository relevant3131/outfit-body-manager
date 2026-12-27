// Outfit & Body Manager - My Outfits, My Characters and its Bodies page (library.cpp).
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>
namespace metaped { struct Worn; }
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
void undoHair(bool self);  // the hair on now (self: tattoos, makeup and the like too) goes into the next clothes step
void undoAlso(std::function<void()> worker);  // 2.0.0: the next step's Undo does this too, after the rest (worker fiber); nullptr: forget it
// 1.3.8 (Keep It On): how many clothing pieces of a saved outfit's 1:1 list aren't in `on` (hair and body aren't counted).
int keepMissing(const std::string& list, const std::vector<metaped::Worn>& on, bool versions = false);
// 1.3.2, the Director: every saved outfit (and outfit + body set) as {name, its outfit list}.
std::vector<std::pair<std::string, std::string>> outfitList();
}  // namespace library
