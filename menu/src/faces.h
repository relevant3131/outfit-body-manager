// Outfit & Body Manager - Face & Skin (faces.cpp): another character's face, skin tone or both on Jason or Lucia.
#pragma once
#include <string>

namespace faces {
void init();             // once: what was set last time (faces.ini)
int page();              // the Face & Skin page (made once; My Body Types links it)
std::string summary();   // "Valentina", "Valentina + skin", "" for the row's value
void tick(double now);   // UI fiber, every frame: puts a face or skin back when the game builds the character again
}  // namespace faces
