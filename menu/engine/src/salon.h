// Outfit & Body Manager 2.0.0 beta - Solace Hair Salon and Solace Tattoo Parlor: hair, makeup and tattoos on the game's own store page, where you
// stand (Nate, 28 Dec: "can we get the har and tattoo parts now too", "for hair it just spawns the chair we sit on where we are like in the store
// same with tattoos the bed/chair aswell").
//
// A visit is the studio's own (studio.cpp): the same page, the same held saves, the same way back, for Jason, Lucia and a ped of your own. Three
// things are different:
//   what's on the shelves   every hairstyle, color, beard, makeup and tattoo of our own Hair and Tattoos pages. The page only knows clothes, so
//                           each has a stand-in there: a piece made from a hat of the shops (studio_pieces.h), with the real one's name and tile.
//   who's in the picture    yourself (the page's copy is out of sight), and what's highlighted goes on you with the code of our own pages. The
//                           button that picks is kept from the game: nothing is bought there.
//   (2.0.0 beta 24: this is the second way. The first is the game's own salon and parlor pages, below: these three are for a ped of your own, and
//   for when that page doesn't come)
//   the chair               a salon chair, a tattoo chair, or the treatment table for your back. All of it goes when you leave.
//
// Credits: where each tattoo sits on the body and how it's best seen, how a clip is played on a ped and how a camera is kept over a store's menu
// are from the engine this menu is built on (MIT licence, see menu/engine/LICENSE), its pull request #446 by D-E-N-U. The rest is our own.
//
// 2.0.0 beta 24 (Nate, 29 Dec: "the way the wardrobe, hair and tattoo studios load need to be the same as the other mod"): as Jason or Lucia it's the
// game's own salon page or parlor page, with the real chair, where you stand and with no dark before it. All of ours are on its shelves
// (studio_shops.h). Looking is the page's own business. What you press goes on you from here, as before, and then on the page's picture of you; the
// button never gets to the game, so nothing is bought.
#pragma once
#include "obm_engine.h"
#include "studio_store.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace studio {
namespace salon {
enum class Kind { None, Hair, Ink };

// ---- the logic, tested without the game --------------------------------------------------------------------------------------------
// A chair looked down on: how high it is, on a grid round its middle. The seat is the biggest even part at the height of a seat; it faces away
// from what's higher (the back). A table is the biggest even part of all, along its longer side.
struct Cell { float x = 0, y = 0, z = 0; bool hit = false; };       // z: over the floor
struct Seat { bool ok = false; float x = 0, y = 0, z = 0, facing = 0; int cells = 0; };  // facing: like a heading of the game, 0 along +y, in radians
constexpr float kStep = 0.08f;
constexpr int kHalf = 8, kSide = kHalf * 2 + 1;                      // cells: row by row, y first
Seat seatOf(const std::vector<Cell>& grid);
Seat tableOf(const std::vector<Cell>& grid);
// Where the chair goes so that its seat is at AT and faces HEADING.
struct Stand { float x = 0, y = 0, heading = 0; };
Stand standFor(const Seat& s, float x, float y, float heading);

// The body's own directions, from where its bones are, so a view of the back is one of the back lying down too.
struct Frame { Vector3 up{}, front{}, left{}; bool ok = false; };
Frame frameOf(Vector3 pelvis, Vector3 neck, Vector3 thighLeft, Vector3 thighRight);
// A view: between two bones, from which side (0 the front, 90 the left, 180 behind), how far.
struct View { int from = 0, to = 0; float at = 0, side = 0, tilt = 0, far_ = 1; };
View viewOf(const std::string& place);                               // of a tattoo's place: "armlwrltinn" (the engine's pull request #446)
std::string placeOf(uint32_t slot);                                  // the name of a slot; "": not known
View viewOfGroup(const std::string& group);                          // by the name of our list ("Left Leg"), when the slot isn't known
bool lying(const std::string& place, const std::string& group);      // best done lying on your front
struct Shot { Vector3 pos{}, target{}; bool ok = false; };
Shot shotOf(const View& v, Vector3 a, Vector3 b, const Frame& f, float turn, float far_);

// ---- what's on the shelves ---------------------------------------------------------------------------------------------------------
struct Good {
    uint32_t key = 0, id = 0, pack = 0;                              // the stand-in's number; the real one
    uint32_t name = 0, colour = 0, abgr = 0;
    std::string label, section, group;
};
constexpr uint32_t keyFor(uint32_t id) { return (id * 0x9E3779B1u) ^ 0x50A1CE5Au; }  // (one to one: no two real ones share a stand-in)
struct Shelves { std::vector<Good> goods; store::Lists lists; };
Shelves shelvesOf(const std::vector<wardrobe::SalonPiece>& pieces, bool male, bool ink);
uint32_t colourOf(const std::string& name);                          // a tile for a color that has none, by its name; 0: none in it

// ---- a visit's part ----------------------------------------------------------------------------------------------------------------
Kind kind();
void start(Kind k);                                                  // from here to the end the visit is one of these
void done();
bool left();                                                         // the menu was reloaded in the middle of one: something may still stand there
void leftover();                                                     // worker: it goes
const char* title(Kind k);
bool real();                                                         // it's on the game's own page
bool stockReal(bool male, size_t* n, std::string* why);              // worker: all of ours on that page's shelves
bool seatReal(const Ped& p, float heading, int pins[2], std::string* why);  // worker: the chair it's to be done in, and the parlor's stool
void notReal();                                                      // worker: it didn't come: ready for the second way
bool shelf(uint32_t key);                                            // a piece, not a section: the button isn't the game's there
bool nothingBought(const Ped& p, int lead, std::string* why);        // worker, back: the game's save has of them what it had
bool allRight(const Ped& p);                                         // looked at later: it is so by now (their last save was loaded)
bool stock(bool male, size_t* n, std::string* why);                  // worker: the stand-ins and our store of them are in the game's lists
const Good* good(uint32_t key);
const char* text(uint32_t key);                                      // a name of ours, also asked for by the game's own threads
uint32_t titleKey();
void seat(const Ped& p, float heading);                              // worker, in the dark: ready for the picture, then into the chair
bool seated();                                                       // they're in the picture the way they'll stay
void step(double now, uint32_t highlighted, std::vector<uint32_t>* pressed);  // worker, every frame the page is up
void frame(double now, bool up);                                     // UI fiber, every frame: the pose, the camera, the button
void stand();                                                        // worker, in the dark: the chair is gone, only what's picked is on
int keep(const Ped& p, const std::vector<metaped::Worn>& came);      // worker, back where you were: dressed again, and the picks for good. How many
bool taken();                                                        // something is picked
void clear();                                                        // whatever is left of it, goes (also when the menu is reloaded)
#ifdef OBM_TEST
struct World {                                                       // the game's side in the tests
    std::function<bool(uint64_t model, Vector3 at, Object* out)> make;
    std::function<bool(Vector3 from, Vector3 to, Vector3* at)> hit;
    std::function<void(const Object&, Vector3 at, float heading, bool seen)> put;
    std::function<void(const Object&)> gone;
    std::function<Vector3(const Ped&, int bone)> bone;
    std::function<bool(const Ped&, const std::string& dict)> play;
    std::function<bool(uint32_t id)> on;                             // goes on?
};
extern World world;
extern int blocked;                                                  // frames the button was kept from the game
#endif
}  // namespace salon
}  // namespace studio
