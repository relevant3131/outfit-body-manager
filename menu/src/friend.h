// SolaceVI 2.0.0 beta 29 - a friend: one of your saved peds at your side in free roam (friend.cpp).
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "types.h"  // Ped
namespace library { struct PedSave; }
namespace pal {
int page();              // Director > Who's in the scene > Friend (made once; on Home in beta 29)
void tick(double now);   // UI fiber, every frame
void shutdown();         // the plugin is being unloaded: they leave with it
// 2.0.0 beta 32: the friend's own pages of My Looks (library.cpp): who comes, and what they wear
void pick(const library::PedSave& s);
void pickPerson(uint64_t model, const std::string& called);  // 2.0.1: anyone in the lists
bool isWith(const std::string& file);
void wearOutfit(const std::string& file, const std::string& outfit, const std::string& who, const std::string& list, bool hair);  // hair: its own goes on too
bool withHair(const std::string& save);            // 2.0.3: whether that saved outfit goes on a friend with its hair (yes until you say no)
void setWithHair(const std::string& save, bool on);
void ownClothes();                             // as they came
bool wears(const std::string& file);           // "": their own clothes
const char* wontFit(const std::string& who);   // an outfit saved as "jason" or "lucia": "" it fits whoever is with you, else why not
std::vector<std::pair<const char*, std::string>> strip();  // icon and words: what they wear, who they are
// and the Director's poses and animations on them (Friend > Animation, Pose)
Ped out();               // the friend, when they're at your side
bool stay();             // they stand still and nothing else is asked of them until comeAlong(), or you walk off, drive or fight. false: not now
void comeAlong();
std::string who();       // the friend's name, "" nobody
std::string says();      // how they're doing, in a few words
#ifdef SVI_TEST
void testReset();        // a new session
void testForgetSaid();   // what the log says once is said again
struct Peek { bool out = false; unsigned long long ped = 0; int stage = 0; };
Peek peek();
#endif
}  // namespace pal
