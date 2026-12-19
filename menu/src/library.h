// Outfit & Body Manager - My Outfits and My Body Types (library.cpp).
#pragma once
namespace library {
void init();          // once, at the start: the folders, 1.0's library brought over, the first read
void buildPages();    // the two pages and their item pages (once)
int outfitsPage();
int bodiesPage();
int count(bool outfits);
void tick(double now);
}  // namespace library
