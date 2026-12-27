// Outfit & Body Manager 2.0.0 beta 4 - the emote wheel's favorites (emotes.cpp): which animations are on it, in what order, and
// their file. The wheel on screen is wheel.inc; playing them is the Director's code (director.h).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ui { struct Menu; }
namespace emotes {
struct Fav { uint32_t hash; int group; std::string name; };  // name: as the animation lists have it
const std::vector<Fav>& all();             // in the order they were added
bool has(uint32_t hash);
bool toggle(uint32_t hash, int group, std::string name);  // on the wheel or off it; true: it's on now
int page();                                // Director > Animation > Emote Wheel (made once)
void starRow(ui::Menu& m, uint32_t hash, int group, const std::string& name);  // the row just added: a star, and Right adds or removes it
std::string shortName(const std::string& name);  // as the wheel says it: "Stand Dance Twerk (Female)" is "Dance Twerk"
char madeFor(const std::string& name);     // 'm' or 'f': made for that body only, 0: for both, or not known
#ifdef OBM_TEST
void testReload();                         // read the file again, as the next start would
#endif
}  // namespace emotes
