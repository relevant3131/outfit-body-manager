#pragma once
// Outfit & Body Manager - the stable version and newer, unstable ones: what the menu says about which one is running.
#include <string>
namespace ui { struct Menu; }
namespace channel {
void tick();                    // script thread, every frame: the one question, the first time the menu opens
void row(ui::Menu& m);          // Settings > About: the version running, and the way back to the stable one
int compare(const std::string& a, const std::string& b);  // "1.3.8" against "1.3.8.1": -1, 0 or 1; 0 when either isn't a version
void testStart();               // the tests: as if the game started again
}
