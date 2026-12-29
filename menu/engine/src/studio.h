// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own wardrobe screen, opened from anywhere, in a
// photo studio, with the shops' clothes on its shelves. One row on Home opens it; F3's own pages stay as they are.
//   studio.cpp          one visit from the start to the end: the saves held, there, the screen, back, everything put right
//   studio_ledger.cpp   what the visit put in the wardrobe and what has to go again (plain logic, tested without the game)
//   studio_room.cpp     where: the game's own photo studio, a spot in it with room for the camera, and the way back
//   studio_script.cpp   the game's script machine: its wardrobe screen started where you stand
//   studio_kits.cpp     the clothes no shop has, read from the player's own game files
//   studio_pieces.cpp   and made pieces the game's wardrobe knows
//   studio_shelves.cpp  the screen's shelves: pieces you don't own shown as if you did, booked only when they're put on
// Rules (Nate): nothing tried on stays in the save; what's on when you leave stays on you, and is kept only once it's saved
// with this menu. Game build 1.0.2.1 only; every place is checked first, and when one doesn't fit the row says so.
#pragma once
#include "obm_engine.h"
#include "studio_pieces.h"
#include "studio_shops.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace studio {
extern const char* const kName;  // "Solace Clothing Studio"
void row(ui::Menu& m);           // the row on Home
void salonRow(ui::Menu& m, bool ink);  // 2.0.0 beta 20: Solace Hair Salon, or Solace Tattoo Parlor
extern const char* const kSalon;
extern const char* const kParlor;
void tick(double now);           // UI fiber, every frame
bool active();                   // a visit is on (or its end isn't sure yet)
bool leaving();                                       // left while it's still opening: nothing more is waited for
bool holdsSaves();               // the game's saves wait for it (failsafe.cpp)

// ---- studio_ledger.cpp ------------------------------------------------------------------------------------------------
struct Rec { uint32_t item = 0, slot = 0; bool worn = false; uint64_t g[2] = {}; };
struct Flag { Rec rec; bool on = false; };
class Ledger {
public:
    void begin(int lead, const std::vector<Rec>& before);
    void booked(uint32_t item);                       // the game was asked for one of this item
    int seen(const std::vector<Rec>& now);            // the wardrobe as it is: new records of booked items are ours; how many are new
    bool ours(const uint64_t g[2]) const;
    struct Plan {
        bool otherSave = false;                       // most of what was there before is gone: another save, nothing of it is ours to touch
        std::vector<uint32_t> picks;                  // our pieces that are worn
        std::vector<Flag> flags;                      // worn marks to put back as they were (when there are picks, or asked for)
        std::vector<Rec> remove;                      // our records still there
        std::vector<Rec> strangers;                   // new, and nobody asked for them here: left alone, said in the log
        size_t lost = 0;                              // there before, gone now
    };
    Plan plan(const std::vector<Rec>& now, bool flagsToo = false) const;
    bool clean(const std::vector<Rec>& now, bool flagsToo, std::string* why) const;  // nothing of ours left, the marks as before
    bool any() const { return !m_ours.empty() || !m_waiting.empty(); }
    int lead() const { return m_lead; }
    size_t oursCount() const { return m_ours.size(); }
    std::string text(const std::string& session) const;  // for the file kept while a visit is on
    static bool parse(const std::vector<std::string>& lines, const std::string& session, Ledger* out);
private:
    int m_lead = -1;
    std::vector<Rec> m_before;                        // by record id
    std::vector<Rec> m_ours;
    std::vector<uint32_t> m_waiting;                  // booked, not seen yet
    const Rec* before(const uint64_t g[2]) const;
    std::vector<const Rec*> match(const std::vector<Rec>& now, size_t* lost, size_t* byId) const;
};
// Which shop pieces a visit offers. shelves: each shelf's items in order; may: not owned and bookable; most: 0 all, else so many
// at most, up to `each` of a shelf. Sorted.
constexpr size_t kEnoughShelves = 12;  // so many that show already: a short list takes only those
std::vector<uint32_t> offer(const std::vector<std::vector<uint32_t>>& shelves, const std::set<uint32_t>& owned, const std::set<uint32_t>& may, size_t most,
                            size_t each = 40);
// The screen leaves out a shelf nothing is owned of: one piece for each of those, from what's offered.
std::vector<uint32_t> openers(const std::vector<std::vector<uint32_t>>& shelves, const std::set<uint32_t>& owned, const std::vector<uint32_t>& offered);
// A spot in the room: how far the view goes before you, how close the wall behind you is, the headroom. Below 0: not usable.
float spotScore(float front, float back, float left, float right);

// ---- studio_room.cpp (worker fiber) -------------------------------------------------------------------------------------
struct Place { Vector3 pos{}; float heading = 0; };
#ifdef OBM_TEST
struct RoomWorld { std::function<bool(Vector3, Vector3, Vector3*)> hit; std::function<bool(Vector3)> road, inside; std::function<bool(Vector3, float, uint64_t, Vector3*)> object; };  // walls and floors of the tests
bool roomTestNear(const RoomWorld& w, Vector3 pos, float heading, Place* at);
bool roomTestWhite(const RoomWorld& w, Vector3 door, Place* at);
bool roomTestInside(const RoomWorld& w, Vector3 door, Place* at);
#endif
void roomLight();                                     // every frame while the screen is on
void roomWarm();                                      // a room loads while you're still in the menu, when there's none for the camera here (any fiber)
void roomStart(const Ped& me);                        // where you stand; else off to a room, held there while it loads (waits for the looking)
void roomStep(const Ped& me);                         // every frame while something else of the visit is done
bool roomReady(const Ped& me, std::string* where, bool* fallback);  // waits for it; fallback: a room of the game, as there's no place near you. False: nowhere
bool roomStand(const Ped& me);                        // let go there; false: you fell
void roomHome(const Ped& me);                         // on the way back: held there while it loads
void roomLeave(const Ped& me);                        // waits for it: the exact spot, facing the same way, the car as it was
bool roomAway();                                      // you're away from where you were
bool roomWillStay(const Ped& me);                      // 2.0.0 beta 24: it can open right here, without a step
bool roomStill();                                     // 2.0.0 beta 24: it opens on the very spot you stand on

// ---- studio_script.cpp ---------------------------------------------------------------------------------------------------
enum class Open { Started, Busy, NotReady, Unsupported, Failed };
bool scriptReady(std::string* why);                   // this build, the story runs, the routine is where it should be
Open screenOpen(const Ped& me, bool male, std::string* why);
bool screenOn();                                      // its session is on
bool screenShown();                                   // and it's on the screen
bool screenWaits();                                   // asked for, neither taken nor dropped yet
std::vector<Ped> screenCopies(bool look);             // the copies of people the game's script keeps for its screens; look: looked up again
void scriptBack();                                    // the numbers changed in the game's script are its own again
void listsLoad(bool on);                              // 2.0.0 beta 24, the salon's and the parlor's page: its lists may load for longer, and more of them a frame

// ---- studio_shelves.cpp --------------------------------------------------------------------------------------------------
bool shelvesReady(std::string* why);                  // the game's shop catalogue can be read
bool shelvesRead(bool male, std::vector<std::vector<uint32_t>>* out, bool shopsOnly = false);  // each shelf's items; shopsOnly: without another mod's shelves
bool shelvesTakeOver(std::string* why);               // the game's answers can be changed: tried before anything else is done
// Pieces no shelf has, put on the one with their like: how many. MORE: of the game's own lists; NPCS: those no shop has. None is left off
// for want of a shelf of its kind.
int shelvesFill(bool male, const std::vector<wardrobe::StudioItem>& more, const std::vector<kitread::Piece>& npcs);
// Which of the shelves are the shops' own, as the game comes: they begin with what a shop sells (SOLD). Another mod may add shelves of its
// own with thousands of pieces; the screen doesn't show those where a person looks (Nate, 28 Dec: 112 bikini tops, where there should be 500).
std::vector<bool> shopShelves(const std::vector<std::vector<uint32_t>>& shelves, const std::function<bool(uint32_t)>& sold);
// Which shelves each of NPCS goes on: every one of the shops' own that has its twin (three at most), else one with the twin's kind (KINDOF:
// shelf by item, -1 none), else LAST. Not where it is already. On another mod's shelf doesn't count. (plain logic)
std::vector<std::vector<int>> shelvesOf(const std::vector<std::vector<uint32_t>>& shelves, const std::vector<bool>& shops, const std::vector<kitread::Piece>& npcs,
                                        const std::function<int(uint32_t)>& kindOf, int last);
void shelvesBack();                                   // the shelves as the game had them
bool shelvesOpen(const Ped& me, const std::vector<uint32_t>& offered, const std::vector<uint32_t>& shut, std::string* why);  // the answers changed
void shelvesFrame(const Ped& me, bool filling);       // every frame of a visit
std::vector<uint32_t> shelvesBooked();                // what was booked since the last call
struct Put { uint64_t g[2] = {}; bool on = false, pressed = false, none = false; };  // a record the game's screen put on or took off
std::vector<Put> shelvesPuts();                       // all of them this visit, in order; pressed: right after the button for it
uint32_t shelvesPutCount();                           // how many so far
void shelvesPress();                                  // the button that picks is down (every frame it is)
void shelvesClose();                                  // the game's own answers again

extern bool (*swapped)();                              // 2.0.0 beta 24, from the menu: somebody else's face or body is on whoever you play
#ifdef OBM_TEST
// The menu's test: a stand-in for the game's side of a visit (its screen, its shelves, the inventory's bookings).
struct Sim {
    bool on = false, room = true, holdsFloor = true, away = false, hooks = false, takesOver = true;
    double loadsFor = 0, movedAt = 0;                  // how long the room takes
    bool still = false;                                // it opens on the very spot
    int warmed = 0, loud = 0;                          // pieces taken out a way the game tells the player about
    std::vector<std::vector<uint32_t>> shelves, before;
    bool breaks = false, broke = false;                // the store page breaks off the next time it's asked for; it did
    int opens = 0, drops = 0;                          // times it was asked to open; of those, how many it lets fall
    bool turnless = false, back = false;               // the store page never gets a turn; Back is down
    double openFor = 5, openedAt = -1;                 // how long the player stays; when it opened
    uint32_t highlighted = 0;                          // the store page: what's highlighted on it
    bool button = false;                               // the button that picks is down
    std::function<void()> tickBreaks;                  // something in the menu's script (throws)
    double restFor = 0;                                // the store page: at rest that long before it's over
    std::vector<uint32_t> offered, shut, booked;
    std::string list;                                  // the file with the clothes no shop has
    std::vector<kitread::Piece> pieces;                // those the game took
    bool piecesAsked = false;
    double piecesReadIn = 0;                           // s they're still being read after the move
    std::string sections;                              // the file with the store's sections
    bool stocked = false;                              // our store is in the game's catalogue
    std::function<shops::Tree(bool ink, bool male)> shop;  // what the game's own salon or parlor has; none: that page isn't there
    std::function<uint32_t(uint32_t)> slotOf;          // where the game says a piece goes
    bool looks_ = false;                               // people's definitions are answered for
    bool look = false;                                 // whoever has control has a ped's look on
    std::function<Ped()> copyOf;                       // the picture of the player on that page
    int shopDrops = 0;                                 // times that page doesn't come
    int shopKind = 0;                                  // the page last asked for: 0 the store, 1 the salon's, 2 the parlor's
    int again = 0;                                     // times that page was told to look at them anew
    std::vector<uint32_t> filled;                      // put on the shelves
    std::vector<Put> puts;
    bool filling = true;
    std::function<std::vector<Ped>()> copies;          // the copies of people the script keeps
    int looks = 0;                                     // times it was looked through
    std::function<int(uint32_t item)> add;             // booked: 0 committed
    std::function<int(uint32_t item, uint64_t g)> take;
};
extern Sim sim;
void testWay(int size);                                // the row's choice: 0 our store, 1 the wardrobe screen, 2 its short list
void testReset();                                      // as after a start of the game
#endif
}  // namespace studio
