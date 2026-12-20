// Outfit & Body Manager 1.2.0: clothing pictures. A card beside the menu shows the piece the Wardrobe row stands for,
// cut out on black, as soon as the row is highlighted. The game has no pictures of its clothes, so they are made here,
// on the player's own PC, one at a time and only as they browse: when Preview While Browsing has put a piece on and the
// camera is on it, the part of the frame it's in is copied (clothpics_gpu.cpp) and kept as a small PNG in
// mods\OutfitBodyManager\pictures. Next time, it shows at once. No pictures ship with the mod (they're the game's art).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace clothpics {
void init();                  // settings, the folder, the frame callback; the card for Wardrobe rows
void tick(double now);        // UI fiber, every frame
void shutdown();              // the plugin goes (the character shown again if a picture was being made)
bool* enabled();              // Settings: Clothing Pictures
bool* black();                // Settings: Black Background (off: the picture keeps what's behind the character)
void saveSettings();
int count();                  // pictures made so far (all characters)
void clearAll();              // every picture deleted (they're made again as you browse)
bool busy();                  // a picture is being made: nothing of ours is drawn over the middle of the screen

// The picture from the frames, a pure step (the tests run it): `with` has the character, each of `without` (the
// frames in which it was hidden) may not. A cut-out on black when they differ enough, else the region as it was with
// its edges darkened. 0xAARRGGBB, size x size.
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};
bool makePicture(const Image& with, const std::vector<Image>& without, int size, Image* out, bool* cutOut);
std::string pngBytes(const Image& img);  // a PNG (RGB, 8 bits) of it
}  // namespace clothpics
