// Outfit & Body Manager - the Director (director.cpp, 1.3.2): put people in a scene, dress, place and animate them.
#pragma once
#include <string>
namespace director {
int page();      // Home > Director (made once)
void shutdown();
int weatherPage();  // 1.3.3: Weather (also on Home)
int sizesPage();  // 1.3.3: Body Part Sizes (on who Who picks)
void pickMe();    // 1.3.3: Who: you (Face & Body > Body Part Sizes)
std::string leadSizesText();                   // 1.3.4: the played lead's Body Part Sizes as text ("" none), for body types
void putLeadSizes(const std::string& text);   // 1.3.4: those sizes on the played lead (a body type that has them)
void tick(double now);  // 1.3.2: live posing and moving (script thread, every frame)
}  // namespace director
