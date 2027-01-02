// SolaceVI - Face Swap and Body Swap (faces.cpp): another character's face, or body, on Jason or Lucia.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>

namespace json { struct Value; }
namespace ui { struct Menu; }
namespace metaped { struct Worn; }
#include <vector>
#include "types.h"  // Ped (1.3.3: anatomyOn)

namespace bodyshape { struct PedBody; }
namespace faces {
void init();                 // once: what was set last time (faces.ini)
int facePage();              // Wardrobe > Face Swap (made once)
int bodyPage();              // Body Shape > Body Swap (made once)
std::string faceSummary();   // the row's value: "Vicki", "" when it's their own
std::string bodySummary();
// Body types and share codes: "face_of" / "body_of" (the person's model name, "" for the character's own) in the shape.
void toShape(json::Value* shape);
void layersFrom(const json::Value& shape, const std::string& name);  // 1.3.9: a character's Body Layers as saved, after everything else of it
std::vector<std::string> notHeld();  // 1.3.9: tattoos, makeup and the like on them that toShape couldn't put in, by name (once)
bool partsFromOutfit(const std::string& list, json::Value* shape);  // an outfit + body with no swap: the face and body in its clothes list
bool namedAfterPed(const std::string& name);  // a save called after somebody who isn't Jason or Lucia
bool partsFromName(const std::string& name, json::Value* shape);  // no face or body at all: whose they were, by the save's name
json::Value shapeBefore(const json::Value& shape);  // 1.3.9: a save's shape with your own sliders from before its body swap
float wornSize(int lead);    // 2.0.0 beta 32: the size of the person whose body lead (1 Jason, 0 Lucia) has on; 0: their own, or not known
bool sizeFromSwap(const json::Value& shape);  // 1.3.9: saved before heights were matched: the size its body has now stays
bool slidersGoOnAfter(const json::Value& shape, bool swappedBodyNow);  // 1.3.9: its sliders go on again after its body
void fromShape(const json::Value& shape, const std::string* clothes = nullptr);  // no such keys (a body type saved before 1.1.0): the face and body stay as they are; clothes (1.3.9): the list wearOutfitOver puts on next
void loadDone();  // 1.3.9: posted after the last job of a save
void tick(double now);       // UI fiber, every frame: puts a face or body back when the game builds the character again
bool* keepOnLoad();          // Settings: the last swaps come back after the game loads (default on)
void saveSettings();
void keepAfterOutfit();      // an outfit went on from the library: the swapped face and body go back on over it
void backToDefault();        // Default Jason / Lucia: own face and body, Body Shape at its start
int outfitPage();            // Wardrobe > Copy Someone's Outfit (made once)
std::string personLabel(const std::string& model);  // 1.3.2: a model's name as people read it
std::string groupLabel(const std::string& category);  // 2.0.1: and a group of them
bool listedPerson(uint64_t model, std::string* who, std::string* shape);  // 2.0.1: a grown person of the lists as a save holds one: their model's first look
int hairStylePeoplePage();  // 1.3.3: Face & Body > Hairstyle From Someone (made once)
int bodyHairPeoplePage();   // 1.3.2: Body Shape > Body Hair From Someone (made once)
int anatomyOn(const Ped& p, const std::string& who, std::string* why);  // 1.3.3: a try at a spawned man's anatomy (Director); layers put on, -1 none
int makeupPeoplePage();      // 1.3.1: Face & Body > Makeup > Makeup From Someone (made once)
int makeupPageFor(const Ped& p, const std::string& name, int sex);  // 1.3.3: the same for someone in the scene (sex 0 male, 1 female)
void makeupForMe();          // 1.3.3: back to you
int readyPage();             // 1.3.0: Wardrobe > Ready-Made Outfits: everyone's looks, clothes only, on you (made once)
void swapIds(std::string* face, std::string* body);  // whose face and body the character you play has now ("" their own)
std::string personNow();     // who they look like now ("Valentina": the body's person, else the face's; "" themselves)
std::string nameOfId(const std::string& id);  // "cs_valentina" -> "Valentina"
bool bodySwappedNow();       // 1.2.0: the character you play has someone else's body
bool swappedNow();           // the character you play has a swapped face or body
std::string cleanOutfit(const std::string& list);  // a saved outfit without the person in it (a swap's look, face and body pieces)
bool giveHair(const Ped& me, const std::vector<metaped::Worn>& saved, const std::string& name);  // 1.3.9, worker: an outfit's hair in place of the hair on now
int giveSelf(const Ped& me, const std::vector<metaped::Worn>& saved, const std::string& name);  // 1.3.9, worker: an outfit's tattoos, makeup, beard... exactly: those on, any other off
bool wearOutfitOver(const std::string& list, const std::string& name, bool withHair = false);  // its clothes (and with withHair its hair) over the swap, no fresh build (false: no 1:1 list)
bool listHasHair(const std::string& list);
void cloneRow(ui::Menu& m);   // 1.2.0, Face & Body: Clone Someone Near You
void undoRow(ui::Menu& m);    // Undo Last Change (a swap or a clone)
void fixRow(ui::Menu& m);     // 1.3.4, Restore Character: Fix Missing Body Parts (built again, everything kept)
void undoSwap(const std::vector<metaped::Worn>& clothes, const std::vector<metaped::Worn>& hair);
void stopHairWatch();        // 1.2.0: the player changed something: the hair held after a swap isn't put back over it  // 1.2.0: Undo's swap step (library.cpp): the swap before, and these clothes when not empty
void saveStarts();            // 1.3.9: a save goes on: its jobs are posted between these two
void saveEnds(std::function<void()> again);  // and how it goes on again, should another mod build the lead afresh over it
void forgetSwaps(int w);      // 1.2.0: lead w's swap forgotten as it is (a restore put their own back): not put back
void resetRow(ui::Menu& m);   // Reset to Original Jason / Lucia (Face & Body, Restore Character)  // an outfit's 1:1 list names the hair it was saved with
// ---- 2.0.0 beta 2, the new menu's Swap (swap_new.inc): pick someone, then tick what to take ----
int swapPage();              // Pick Someone
int swapMinePage();          // On You: whose face and body, and the way back
int personPage();            // one person: Everything, or face, body, skin tone, makeup, body hair, outfit; then Put On
bool personNext(int dir);    // the one before or after them in the list they came from; false: there's none
void swapFor(const char* part);  // before Pick Someone opens from another page: this part ticked ("outfit", "makeup", "bodyhair")
std::vector<std::pair<const char*, std::string>> swapStrip();  // icon and words: whose face and body are on you
// 1.4.1: as the ped a ZexM server gave you
bool ownToShape(json::Value* shape);  // for a save of the whole character (false: can't be read)
void storyBody(json::Value* shape, const bodyshape::PedBody& body, int lead);  // beta 5.1: and that person's body, matched on Jason (1) or Lucia (0)
bool storyShape(json::Value* shape);  // an MP character's shape as a story one's (false: its exact face isn't in it)
void ownFromShape(const json::Value& shape, const std::string& who, const std::string& name, std::function<int()> dress);  // dress: its clothes, on the worker; how many didn't go on ({}: none)
void ownRows(ui::Menu& m);            // MP Characters: Choose a Ped, Someone Near You, Back to My ZexM Character
std::string ownName();                // who you are there by us ("" the one ZexM gave you); in story mode the ped of your own
// 2.0.0 beta 5: a ped of your own in story mode (real_ped.inc)
bool realNow();                       // all of somebody makes you really them, here and now: switched on, no mission, not ZexM
bool* realOn();
bool wholePerson(const json::Value& shape);  // a save that is somebody else's body, or a ped of your own
std::string pedName();                // who you are, neither Jason nor Lucia ("" you're one of them)
std::string leadBehind();             // "Jason" or "Lucia": who you go back to
void backToLead(std::function<void()> then = nullptr);  // then: on the menu's own fiber, once you're them again
// 2.0.0 beta 23: Jason's and Lucia's two looks (library.cpp, two_looks.inc)
int fullPage();                       // the old menu's Full Swap: all of somebody
bool someoneElse(int w);              // lead w has neither their own face nor their own body
bool lookHolds(int w);                // the swap they have is really on, whole
double pressedAt();                   // when a menu row was pressed last
bool dressedHas(int w, uint32_t item);  // 2.0.0 beta 27: what lead W wore last, as it's put back after a load
void writeAgain();                      // and faces.ini anew, as what's only for now changed (fornow.h)
void undoSlot(int w, int slot);       // Undo's swaps are those of this look (0 their own, 1 the ped's)
void ownPerson();                     // their own face and body back, no own look being kept
bool pedIncomplete(const json::Value& shape);  // saved as a ped of your own, without that person's body
void pedComplete(const json::Value& shape, int lead, const std::string& name, std::function<void(const json::Value&)> then);
void realTick(double now);
// 2.0.0 beta 29, a friend (friend_look.inc)
uint64_t friendModel(const json::Value& saved, const std::string& who);  // whose model a save's person has (grown up); 0: it doesn't say. beta 32: Jason's or Lucia's own too
struct FriendLook { std::map<uint32_t, float> body; uint32_t hair = 0; };  // what's held on them: body sliders, the set their hair is drawn in (0: as the game has it)
int dressFriend(const Ped& p, const json::Value& saved, const std::string& who, const std::string& name, const std::string& list, FriendLook* out,
                const std::function<void(const char*)>& say);  // worker
// 2.0.0 beta 32, worker: a saved outfit on them. saved, savedList: who they are, for what the outfit says nothing of. How many pieces didn't go on; -1 they're gone, -2 there's nothing in it
int outfitFriend(const Ped& p, const json::Value& saved, const std::string& who, const std::string& name, const std::string& savedList, const std::string& outfit, const std::string& called, FriendLook* out,
                 const std::function<void(const char*)>& say);
// beta 30: somebody in the street as they are, in a save's own words (worker; false: they can't be read)
std::string clothesList(const Ped& p);  // 2.0.2: what they wear, as a save has it ("" nothing)
bool readPerson(const Ped& p, std::string* who, std::string* list, std::string* shape);
}  // namespace faces
