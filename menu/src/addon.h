// SolaceVI - add-ons: other mods' pages in this menu (addon.cpp; what they see of it is solacevi_addon.h).
#pragma once
#include <functional>
#include <string>
namespace ui { struct Menu; }
namespace addon {
int page();                 // the Add-ons page
int count();                // how many have joined
void tick(double now);      // script thread, every frame, before the menu's own
void shutdown();            // this copy of the menu goes: nobody may call it any more
void switches();            // what's switched off, read again (the desktop app writes it too)
#ifdef SVI_TEST
extern std::function<bool(std::string*)> simClipboard;
void testUp();
#endif
}  // namespace addon
