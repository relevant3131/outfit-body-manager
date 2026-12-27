// Outfit & Body Manager 2.0.0 beta 2 - the new menu's pages (newmenu.cpp): what's where, and what it's called.
#pragma once
#include <functional>
#include <string>

namespace ui { struct Menu; }
namespace newmenu {
struct Old {  // the old menu's pages: the new ones show the same rows, so what a row does is the same code
    int home, wardrobe, faceBody, failsafe, settings, controls, look, about;
    std::function<void(ui::Menu&)> wardrobeRows;  // every row of the Wardrobe's first page and its More Options
};
int build(const Old& old);     // made once; the new Home
bool arrange(ui::Menu& m);     // a page this menu orders its own way: its rows in place (false: the old order, groups.cpp)
std::string said(std::string text);  // words made for the old menu, with this one's page names (messages and help lines)
}  // namespace newmenu
