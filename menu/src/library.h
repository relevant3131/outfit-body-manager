// Outfit & Body Manager - My Outfits, My Body Types and My Outfit + Body (library.cpp).
#pragma once
#include <cstddef>
#include <string>
#include <utility>
#include <vector>
namespace metaped { struct Worn; }
namespace library {
void init();          // once, at the start: the folders and the first read
void buildPages();    // the three pages and their item pages (once)
int outfitsPage();
int bodiesPage();
int bothPage();
int count(bool outfits);
int countBoth();
void tick(double now);
// 1.2.0: Undo for any change to the character you play (clothes, hair, body shape, face and body swaps): the look before
// the last change back on. Up to 30 steps for each of Jason and Lucia.
void undoLast();
void noteSwap(int w, bool withClothes, const std::vector<metaped::Worn>& hair);  // a face or body swap was made on lead w: one Undo step (faces.cpp)
size_t undoSteps();
// 1.3.7 (mission outfits in the game's wardrobe): an outfit is saved only when every one of its mission pieces is owned
// (missionMaySave); otherwise the player is told why and nothing is saved (missionRefusal).
bool missionMaySave(int have, int total);
// 1.3.8 (Keep It On): how many clothing pieces of a saved outfit's 1:1 list aren't in `on` (hair and body aren't counted).
int keepMissing(const std::string& list, const std::vector<metaped::Worn>& on);
std::string missionRefusal(int have, int total);
// 1.3.2, the Director: every saved outfit (and outfit + body set) as {name, its outfit list}.
std::vector<std::pair<std::string, std::string>> outfitList();
}  // namespace library
