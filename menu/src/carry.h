// SolaceVI 2.0.0 beta 36 - from the name the mod had before (carry.cpp): its saves and settings, and an old menu file still loaded.
#pragma once
#include <string>

namespace carry {
void everything();                 // UI fiber, before anything reads the menu's folder: what the old folders have, copied over
bool waiting();                    // the old folder is there and hasn't been carried over yet
std::wstring oldDir();             // <mods>\<the old name>\ (never written to)
bool isOld(const std::wstring& folder);  // a folder's name beside ours: the old one, kept as a backup
bool oldMenuLoaded();              // the menu under its old file name runs in this game too
void waitForOldMenu();             // UI fiber: says so and does nothing for as long as it does
struct Did { int copied = 0, failed = 0; bool first = false; };
Did folder(const std::wstring& from, const std::wstring& to);  // both end in a backslash
}  // namespace carry
