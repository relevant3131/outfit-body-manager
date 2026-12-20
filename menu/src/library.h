// Outfit & Body Manager - My Outfits, My Body Types and My Outfit + Body (library.cpp).
#pragma once
namespace library {
void init();          // once, at the start: the folders and the first read
void buildPages();    // the three pages and their item pages (once)
int outfitsPage();
int bodiesPage();
int bothPage();
int count(bool outfits);
int countBoth();
void tick(double now);
}  // namespace library
