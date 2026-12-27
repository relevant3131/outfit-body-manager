// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the clothes no shop has, read from the player's own copy of the game.
//
// The game knows every garment somebody in it wears, but defines it only in the kit files of the people who wear it (packs.rpf, some
// 2,700 of them), and has a kit in memory only while one of those people is around. The studio takes the definitions of all the clothes
// on our list (menu/assets/studio_pieces.bin, made by tools/research/studio_list.py: numbers, and names of our own) out of those files
// at once. Nothing of the game is in this mod, and nothing of the game's files is changed.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kitread {
struct Bytes : std::vector<uint8_t> { using std::vector<uint8_t>::vector; };
bool inflate(const uint8_t* from, size_t n, uint8_t* to, size_t size);  // zlib

// ---- the list ----------------------------------------------------------------------------------------------------------------
// twin: the wardrobe piece it's most like, whose place in the game's item tables it takes (0: by where the game says it goes).
// lead: 1 Jason, 2 Lucia. name, colour: text keys (0: the twin's). abgr: its colour. tile: a piece of the shops with the same cloth.
struct Piece { uint32_t item, twin, lead, name, colour, abgr, tile; };
struct Place { uint32_t category, lead, twin; };  // who stands in for a piece that goes there
struct Text { uint32_t key; const char* text; };
struct List {
    std::vector<Piece> pieces;                    // in the order they go on a shelf
    std::vector<uint32_t> wanted;                 // whose definitions are read, sorted: theirs, and of the pieces they're versions of
    std::vector<Place> places;
    std::vector<Text> texts;                      // sorted by key; into blob
    std::vector<char> blob;
};
bool readList(const uint8_t* file, size_t size, List* out, std::string* why);

// ---- the definitions -----------------------------------------------------------------------------------------------------------
struct Definitions {
    std::vector<uint32_t> items, at;              // sorted by item; where each is in blob
    Bytes blob;                                   // as the game holds them in memory, but for:
    std::vector<uint32_t> pointers;               // offsets of 8-byte offsets into blob, to be made addresses
    std::vector<uint32_t> typed;                  // offsets of values the game knows by a table of functions: 1 to 7 there, which one
    int files = 0, bad = 0;                       // kit files read; that couldn't be
};
// Every wanted definition FILE (a kit file, unpacked) has and no file before it had. taken: as many as wanted.
void takeFrom(const Bytes& file, const std::vector<uint32_t>& wanted, std::vector<std::atomic<uint8_t>>& taken, Definitions* out);  // throws std::runtime_error
void append(Definitions* all, Definitions&& one);  // not sorted after it: sortUp
void sortUp(Definitions* all);
// All of them out of GAME\packs.rpf, on a few threads. image: where the game's own program is in memory (its keys and its AES are used
// from there; none is in here). False: WHY.
bool readAll(const std::wstring& game, uintptr_t image, const std::vector<uint32_t>& wanted, const std::atomic<bool>& stop, Definitions* out, std::string* why);
std::wstring gameFolder();                        // where packs.rpf is; "": not found. Not on a game thread: it can take a moment
}  // namespace kitread
