// SolaceVI - the Director (director.cpp, 1.3.2): put people in a scene, dress, place and animate them.
#pragma once
#include <cstdint>
#include <string>
#include "types.h"  // Ped
namespace director {
int page();      // Home > Director (made once)
void shutdown();
int weatherPage();  // 1.3.3: Weather (also on Home)
int sizesPage();  // 1.3.3: Body Part Sizes (on who Who picks)
void pickMe();    // 1.3.3: Who: you (Face & Body > Body Part Sizes)
std::string leadSizesText();                   // 1.3.4: the played lead's Body Part Sizes as text ("" none), for body types
void putLeadSizes(const std::string& text);   // 1.3.4: those sizes on the played lead (a body type that has them)
void giveSizes(const Ped& p, const std::string& text);  // 2.0.0 beta 29: a save's sizes on a friend
void dropSizes(const Ped& p);
int friendAnims();            // and its Animation and Pose pages for the Friend page: they work on the friend once pickFriend() was called,
int friendPose();             // until a page of the scene's own opens
void pickFriend();
int friendPeople();           // 2.0.1: Add a Person's groups, search and lists, to pick who comes along once pickPeople() was called
void pickPeople();
bool workingOn(Ped* ped, std::string* name);  // 2.0.1: the one person of the scene who's picked; false: you, or everyone
void leaveScene(const Ped& p);  // 2.0.1: somebody of the scene is your friend from now on: off its list, and free to move
void playOnFriend(uint32_t hash, const char* what);  // 2.0.0 beta 33: Friend > Give; what: how it's called
void dropPose(const Ped& p);  // 2.0.0 beta 32: every turned part of theirs back
// 2.0.0 beta 4, the emote wheel (emotes.cpp, wheel.inc): always on you, whoever Working On is.
bool animation(uint32_t hash, int* group, std::string* name);  // one of the lists' animations
void playOnMe(uint32_t hash);
void stopMe();
char mySex();                                 // 'm' or 'f', 0 not known
bool live();                                  // live posing or moving has the pad and the keys
void tick(double now);  // 1.3.2: live posing and moving (script thread, every frame)
}  // namespace director
