// Outfit & Body Manager 2.0.0 beta - Solace Hair Salon and Solace Tattoo Parlor on the game's own salon and parlor pages (2.0.0 beta 24; Nate, 29 Dec:
// "the way the wardrobe, hair and tattoo studios load need to be the same as the other mod").
//
// Those pages show what their kind of store has: a tree of sections in the game's catalogue. For a visit ours is in its place: the game's own tree,
// copied, with every hairstyle, color, makeup and tattoo of our own Hair and Tattoos pages in it as well. A piece goes where the game has the
// ones that are worn at the same place: hair and makeup on tabs of their own beside those, a tattoo on the same shelf. What the game's tree has
// no place for (nails, makeup for a man) gets the section another of its trees has for it. Nothing of the game's own is changed.
//
// What the catalogue looks like, and that people's styles can stand on a barber's shelves: the engine's pull request #446 by D-E-N-U (MIT licence, see
// menu/engine/LICENSE). The rest is our own. Plain logic, tested without the game.
#pragma once
#include "studio_store.h"

#include <array>
#include <functional>
#include <utility>
#include <vector>

namespace studio {
namespace shops {
constexpr uint32_t kBarber[2] = {0x1546FB62u, 0x50D3744Eu}, kParlor[2] = {0x3C360116u, 0x5552F91Cu}, kNails = 0x817A7937u;  // the game's kinds of store: for Lucia, for Jason
constexpr uint32_t kTab = 0x70734FA0u, kTile = 0x2587FED1u;           // how a section shows: a tab; one tile with several looks behind it
constexpr uint32_t kStore[2][2] = {{0x50A1CE03u, 0x50A1CE04u}, {0x50A1CE05u, 0x50A1CE06u}};  // our own store of each: [parlor][Jason]

struct Node {
    std::array<uint8_t, 56> raw{};                                    // as the game has it; where its lists are is written anew
    int parent = -1;
    bool lent = false;                                                // from another of the game's trees
    std::vector<int> kids;
    std::vector<std::array<uint8_t, 24>> items;
    uint32_t key() const;
    uint32_t shows() const;
};
struct Tree {
    std::vector<Node> nodes;
    std::vector<int> top;
    bool ok() const { return !top.empty(); }
};
Tree read(const std::vector<uint8_t>& kinds, uint32_t kind, const store::Reader& mem);

struct Want { uint32_t item = 0; int section = 0; bool shop = false; };  // in the order they show. shop: the shops' own, the game knows it by itself
// own: on a tab of its own; else on the shelf of its like. list: which go together. kind: which lists are of one kind (-1: none), so that one with
// nothing of its own on the game's shelves gets a tab (key) beside another of its kind.
struct Section { uint32_t key = 0; int list = 0; bool own = false; int kind = -1; };
struct Made { uint32_t item = 0, twin = 0; };                         // twin: whom of the game's own it stands beside
struct Put {
    Tree tree;
    std::vector<Made> made;
    size_t there = 0, added = 0, without = 0;                         // the game had it already; put in; no place for it
    size_t known = 0, placed = 0;                                     // of the game's own goods: how many the game says the place of; ours: beside their list only
};
// SLOTOF: where a piece is worn (0: not known. 2.0.0 beta 26: the game doesn't say it of its own hair and tattoos before that page is open, so a piece
// is also found by its number on another of the game's trees, and else goes beside what the game has of its list). OTHERS: trees to lend a section from.
Put put(const Tree& game, const std::vector<Tree>& others, const std::vector<Want>& wants, const std::vector<Section>& sections, const std::function<uint32_t(uint32_t)>& slotOf);
// For memory at AT, with the stock: STOCK as the game has it (piece, section; sorted), and whatever is on a shelf besides.
store::Laid lay(const Tree& t, const std::vector<std::pair<uint32_t, uint32_t>>& stock, uint64_t at);
}  // namespace shops
}  // namespace studio
