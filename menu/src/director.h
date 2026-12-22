// Outfit & Body Manager - the Director (director.cpp, 1.3.2): put people in a scene, dress, place and animate them.
#pragma once
namespace director {
int page();      // Home > Director (made once)
void shutdown();
int weatherPage();  // 1.3.3: Weather (also on Home)
int sizesPage();  // 1.3.3: Body Part Sizes (on who Who picks)
void pickMe();    // 1.3.3: Who: you (Face & Body > Body Part Sizes)
void tick(double now);  // 1.3.2: live posing and moving (script thread, every frame)
}  // namespace director
