// Outfit & Body Manager - the Director (director.cpp, 1.3.2): put people in a scene, dress, place and animate them.
#pragma once
namespace director {
int page();      // Home > Director (made once)
void shutdown();
void tick(double now);  // 1.3.2: live posing and moving (script thread, every frame)
}  // namespace director
