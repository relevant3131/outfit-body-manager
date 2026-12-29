// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: a store of our own for the game's store page, with every piece of clothing in
// sections of our own (menu/assets/studio_sections.bin, made by tools/research/studio_sections.py).
//
// The game's catalogue in memory knows kinds of stores: each has a tree of sections and a list of what it stocks. The studio puts a kind
// of its own beside them for as long as a visit lasts, with everything in it free, and takes it out again after. No file is changed.
//
// What the catalogue looks like: the engine's pull request #446 by D-E-N-U and VISE's notes on the store menu (both MIT licence, see
// THIRD-PARTY.txt). The sections, their names and order, and the code are our own.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace studio {
namespace shops { struct Want; struct Section; struct Made; struct Tree; }
namespace store {
// ---- the logic -----------------------------------------------------------------------------------------------------------------
struct Section { uint32_t tree, parent, key; const char* name; };  // tree: 1 Jason's, 2 Lucia's; parent: a place in the list, ~0u: none
struct Lent { uint32_t item, lead, twin; };                        // a piece of the other's list: who stands in for it with this lead
struct Lists {
    std::vector<Section> sections;
    std::vector<std::pair<uint32_t, uint32_t>> stock;              // section, piece: in the order they show
    std::vector<Lent> lent;
    std::vector<char> blob;
};
bool read(const uint8_t* file, size_t size, Lists* out, std::string* why);
struct Node { uint32_t key = 0; std::vector<int> kids; std::vector<uint32_t> items; bool all = false; };  // all: its pieces are in the lists next to it
struct Tree { std::vector<Node> nodes; std::vector<int> top; size_t pieces = 0, again = 0; };  // again: how many are there a second time, in an All
// Where a list is split by color, All comes first, with every piece of that list (Nate, 28 Dec: "can we get an all option", "where the
// colors are not EVERY category"). Its name's key goes by the list's.
bool colour(const char* name);                       // "Blue", "Blue 2", "More Colors"
constexpr uint32_t allKey(uint32_t list) { return list ^ 0xA11C0105u; }
// The sections of LEAD (1 Jason, 2 Lucia) with the pieces HAS says yes to. One with nothing in it isn't there.
Tree tree(const Lists& l, uint32_t lead, const std::function<bool(uint32_t)>& has);
// The pieces next to PIECE in its list, N after it and one before, nearest first. (An All has its lists' pieces in the same order.)
std::vector<uint32_t> beside(const Lists& l, uint32_t lead, uint32_t piece, int n);
// As the game keeps it in memory: put at AT, all of it in one go. Where the parts are in it.
// All of it is in one section with the name a store page begins at: without that one the page has nothing to list.
constexpr uint32_t kFirstSection = 0x8B4AFEEFu;  // "menu_wardrobe"
struct Laid { std::vector<uint8_t> bytes; size_t roots = 0, stock = 0; uint16_t rootCount = 0, stockCount = 0; };
constexpr size_t kMostStock = 0xFFFF;
Laid lay(const Tree& t, uint64_t at);  // bytes empty: more pieces than a list there can say
// What a store page finds when it asks for section FIRST of KIND: gone through in memory the way the game does, so ours is looked at with the
// same eyes as the game's own. KINDS: the table of kinds (40 bytes each), READ: bytes of memory.
struct Found { bool kind = false, first = false; int roots = 0, sections = 0, lists = 0, pieces = 0, empty = 0; uint32_t root = 0, shows = 0; };
using Reader = std::function<bool(uint64_t at, void* to, size_t n)>;
Found look(const std::vector<uint8_t>& kinds, uint32_t kind, uint32_t first, const Reader& mem);
// A sorted table of records with one more: ROW (its first four bytes are its key) goes where its key belongs, in place of one with that key.
std::vector<uint8_t> with(const std::vector<uint8_t>& table, size_t size, const std::vector<uint8_t>& row);
// What the pieces cost and what you get for it: two tables, sorted by piece. Bundles (64 bytes a row): +0 and +8 the piece, +0x20 what's in it
// (48 bytes each), +0x30 a word. Costs (40 bytes a row): +0 and +0x10 the piece, +0x18 its prices (48 bytes each).
// Every one of PIECES gets a row where it's free; one MADE by us (or with no row yet) also gets a bundle with itself in it. AT: where MORE, what
// the new rows point to, is put.
struct Prices { std::vector<uint8_t> bundles, costs, more; int free = 0, made = 0, left = 0; };  // left: no room in the tables
constexpr size_t kMostRows = 0xFFF0;
Prices prices(const std::vector<uint8_t>& bundles, const std::vector<uint8_t>& costs, std::vector<uint32_t> pieces, const std::function<bool(uint32_t)>& made, uint64_t at,
              size_t most = kMostRows);

// ---- the game ------------------------------------------------------------------------------------------------------------------
constexpr uint32_t kKindJason = 0x1B6B9E0Du, kKindLucia = 0x9A0F5C31u;  // our kinds of store: no names of the game's (checked in the tests)
constexpr uint32_t kStoreJason = 0x50A1CE01u, kStoreLucia = 0x50A1CE02u;  // the stores themselves: one of ours for each
const Lists& lists();                                   // read from this mod's file, once; empty when that can't be
const char* text(uint32_t key);                         // the name of a section of ours; nullptr: not ours
bool in(bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string* why);  // the store is there now
// 2.0.0 beta 20: the same with lists of the caller's (the salon's); they have to stay while the store is open.
bool inLists(const Lists& l, bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string* why);
// 2.0.0 beta 24: one of the game's own kinds of store (studio_shops.h) with ours on its shelves too, and a store of ours of that kind. IN: puts the pieces
// no shop has into the game's tables beside their likes, and says which are in.
bool shopIn(bool male, bool ink, const std::vector<shops::Want>& wants, const std::vector<shops::Section>& sections, const std::function<uint32_t(uint32_t)>& slotOf,
            const std::function<bool(const std::vector<shops::Made>&, std::vector<uint32_t>* in, std::string* why)>& in, size_t* pieces, shops::Tree* has, std::string* why);
void out();                                             // and gone: the catalogue and the prices as they were
}  // namespace store
}  // namespace studio
