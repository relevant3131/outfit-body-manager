// SolaceVI 2.0.0 beta 27 - what's on only for now.
//
// Nate, 25 Dec, on what another mod puts on: "it onyl temporary saves when you exit their menu. unless of course you save it as an out fit
// or character in our menu". And 29 Dec: their picks "would apply when you leave but not save until you click save in our menu".
//
// The menu writes some things down by itself, so they're there after a restart: the two looks of Jason and Lucia (two_looks.json), what goes
// with a look (wear_look.ini) and what they wore last (faces.ini). While you play all of those hold what's really on, whoever put it on, so it
// stays through the game's saves, a flip and a switch. In the files a piece somebody else put on is left out and the one it took the place of
// stays in, until you save an outfit or a character here: then it's yours.
//
// How it's told: what's on is looked at twice a second. What comes or goes while something you pressed here is at work is a change of yours.
// What comes or goes without is only for now, but for a piece that comes back.
#pragma once
#include "svi_engine.h"

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fornow {
using metaped::Worn;
struct Marks {
    bool ready = false;
    bool fresh = false;                // the start of a session: the files know of pieces the look that was read doesn't
    std::map<uint32_t, Worn> known;    // on, and yours
    std::map<uint32_t, Worn> loose;    // on, put on by somebody else and not saved
    std::map<uint32_t, Worn> away;     // yours, but not on: taken off, or another one in its place, by somebody else
    std::map<uint32_t, Worn> missing;  // 2.0.1: the save's, from a mod this PC doesn't have: kept until you put something else in its place
    std::set<uint32_t> instead;        // what was in those places once the save was on: not picked in place of them
    bool landing = false;              // a look is going on: that isn't known yet
    std::vector<Worn> save;            // 2.0.2: that's a save of yours, with these: other clothes that came on with it aren't yours
};
bool tracked(const Worn& x);           // clothes, accessories, hair and its color, makeup, tattoos, nails, brows: not the face and the body
Marks& of(int w);                      // of the look that's on lead W (0 Lucia, 1 Jason)
void start(Marks* m, const std::vector<Worn>& pieces, bool fresh = false);  // these are what's kept of it
bool seen(Marks* m, const std::vector<Worn>& on, bool yours, const std::function<bool(const Worn&)>& known = nullptr);  // true: what's only for now changed
void onlyThese(Marks* m, const std::vector<Worn>& pieces);  // the look going on is a save with these
void another(Marks* m, const std::vector<Worn>& on);  // the look is somebody new: all of it is yours but what was only for now and still is on
void saved(Marks* m, bool clothes, bool hair, bool self);  // saved here: yours from now on, and what they replaced is gone
void putOn(Marks* m, const std::vector<Worn>& pieces, const std::vector<Worn>& missing, bool clothes, bool hair, bool self);  // a save of yours is going on (missing: of a mod that isn't here)
// Of what's missing: what a save of what's ON holds all the same (nothing is in its place). OVER: the save that has it is written over:
// also with something INSTEAD of it on. BY: what's in the place of those, which isn't part of the save then.
std::vector<Worn> stillIn(const Marks& m, const std::vector<Worn>& on, const std::function<bool(const Worn&)>& over, std::set<uint32_t>* by);
void savedWithout(Marks* m, const std::vector<Worn>& in, bool clothes, bool hair, bool self);  // the rest of what's missing isn't yours any more
bool isLoose(const Marks& m, const Worn& x);
bool isAway(const Marks& m, const Worn& x);
bool colour(const Marks& m);           // the hair's color is one of those
// For a file: NOW without what's only for now, and of BEFORE (what the file had) the pieces that are yours but not on
std::vector<Worn> kept(const Marks& m, const std::vector<Worn>& now, const std::vector<Worn>& before);
std::string kept(const Marks& m, const std::string& now, const std::string& before);  // the same for an outfit as it's saved
std::vector<Worn> pieces(const std::string& outfit);  // those it holds piece by piece
}  // namespace fornow
