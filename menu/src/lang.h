// SolaceVI 2.0.0 - the menu's languages (lang.cpp).
//
// The whole menu is written in English, and stays English on the inside: a row's key, what a page looks a row up by, what's saved,
// shared or written to ViceHook.log never changes with the language. A text is translated in one place only, the moment it's drawn
// (omui.cpp: text, textW, fit, wrap). So nothing here may be used for anything but drawing.
//
// The languages are the files in languages/ (one each, built into the menu and the desktop app). languages/README.md says how a line
// is fixed or a language added. A text that isn't in the file shows in English.
#pragma once
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace lang {
struct Language {
    std::string code, name;  // "de", "Deutsch" (its own name)
    bool checked = false;    // false: nobody who speaks it has read it yet
};
void init();                                 // script thread, once: the languages there are, and the one picked
const std::vector<Language>& all();          // English first
int current();                               // its place in all()
void choose(int index);                      // from now on, and kept (the desktop app goes by the same choice)
void menuOpened();                           // the app may have changed it meanwhile
std::string shown(const std::string& english);
bool ownName(const std::string& text);       // the player gave something this name (setOwnNames)
bool otherLetters(const std::string& text);  // Russian ones, or the whole menu is in a language that has them: skin::font's second lettering
void setOwnNames(std::function<bool(const std::string&)> isOwn);  // what the player named themself is never translated inside a sentence
#ifdef OBM_TEST
std::set<std::string>& simAsked();                               // every English text that was drawn
void simUse(const std::string& code, const std::string& file);  // a language file's text put in use (English again: "")
bool simKnows(const std::string& english);                       // found as a whole
#endif
}  // namespace lang
