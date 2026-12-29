// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the clothes no shop has, as pieces the game's wardrobe knows (see
// studio_pieces.cpp). The plain logic of it is in here too, so it's tested without the game.
#pragma once
#include "studio_kits.h"

namespace studio {
void piecesWarm();                                     // reads them out of the game's files, once, on a thread of its own
enum class Have { Not, Reading, Read, Failed };
Have piecesHave(std::string* why);
bool piecesIn(bool male, std::string* why);            // worker: into the game's tables for this lead, once. False: WHY, nothing of theirs is on offer
void piecesOpen(const std::vector<uint32_t>& all);     // for sale for as long as our store is open, whatever the story has unlocked; none: over
const kitread::Piece* piece(uint32_t item);            // one of those that are in
std::vector<kitread::Piece> piecesOf(bool male);       // those that are in, in the order they go on a shelf
std::string pieceLabel(uint32_t item);                 // "Bag Strap (Black 2)": what we call one of them; empty: not in our list
size_t piecesListed(bool male);                        // how many our list has for this lead
const char* pieceText(uint32_t key);                   // a name of ours; nullptr: the game's own text
bool frontPut(uint32_t rva, void* ours, void** before, const char* what);  // a function of the game answered for by ViceHook, or by a gate
// 2.0.0 beta 20, the salon: pieces that stand for a hairstyle or a tattoo on the store page. TWIN is filled in here: a hat of the shops. Nothing
// else of the game knows them, and none can be put on. pieceSlot: where the game says a piece goes (0: not known, or not in this copy).
// 2.0.0 beta 24, on the game's own salon and parlor pages: the real ones, those no shop has beside a TWIN of the game's own. looks(true): their
// definitions are there for whoever asks, for as long as that page is open.
constexpr uint32_t kLike = 0x100u;                     // of a piece's lead: one of people's, its tags are its twin's
bool looksKnown(std::string* why);                     // read from the game's files, and the look-up can be answered for
void looks(bool on);
bool looksIn(bool male, std::vector<kitread::Piece> v, std::vector<uint32_t>* in, std::string* why);
bool standInsIn(bool male, std::vector<kitread::Piece> v, std::string* why);
bool standIn(uint32_t item);
uint32_t pieceSlot(uint32_t item);
bool definitionsIn();                                  // a piece's definition is there for whoever puts it on, a saved one too. False: not read (yet)

// ---- the logic ---------------------------------------------------------------------------------------------------------------
struct Added { uint32_t item, twin; };
// One of the game's item tables (N entries of ENTRY bytes, sorted by the key they begin with) with a copy of each twin's entry under the
// new piece's key. Empty: it isn't the table this knows. PUT: which are in it now (new or there before); at most MOST entries in all.
std::vector<uint8_t> grown(const uint8_t* table, size_t n, size_t entry, const std::vector<Added>& add, size_t most, std::vector<uint32_t>* put);
// The colour tiles of the shops: a hash table by piece (see studio_pieces.cpp). GROUPS becomes how many it has now. Empty: not the table this knows.
constexpr size_t kTile = 40, kTileGroup = 16 + 16 * kTile;
std::vector<uint8_t> grownTiles(const std::vector<uint8_t>& table, uint32_t* groups, uint32_t* count, const std::vector<kitread::Piece>& add, int* added);
bool settle(const kitread::Definitions& d, uint8_t* blob, const uint64_t tables[7]);  // a copy of d.blob: its offsets made addresses in it
}  // namespace studio
