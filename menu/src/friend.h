// Outfit & Body Manager 2.0.0 beta 29 - a friend: one of your saved peds at your side in free roam (friend.cpp).
#pragma once
#include <string>
namespace pal {
int page();              // Director > Who's in the scene > Friend (made once; on Home in beta 29)
void tick(double now);   // UI fiber, every frame
void shutdown();         // the plugin is being unloaded: they leave with it
std::string who();       // the friend's name, "" nobody
std::string says();      // how they're doing, in a few words
#ifdef OBM_TEST
void testReset();        // a new session
struct Peek { bool out = false; unsigned long long ped = 0; int stage = 0; };
Peek peek();
#endif
}  // namespace pal
