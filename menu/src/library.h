// Outfit & Body Manager - My Outfits, My Body Types and My Outfit + Body (library.cpp).
#pragma once
#include <cstddef>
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
}  // namespace library
