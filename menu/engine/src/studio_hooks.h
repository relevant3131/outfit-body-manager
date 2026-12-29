// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: our answer in front of one of the game's script commands.
//
// The game's command starts with a jump of five bytes to a gate of ours, a few bytes in memory near the game. The gate leads to our
// code while a visit is on, and else straight on to what was there before. Another mod (or the runner) may have its own jump at that
// place already: then that jump is what "before" means. It isn't changed and nothing of it is copied, so both work, ours first.
//
// Taking it out again: the bytes are put back only when they're still ours. When something else was written over them since, that one
// may lead to our gate, so the gate stays and only passes through. Gates are never freed, so a jump that leads to one never leads
// nowhere, not even after a reload of the plugin.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace gatehook {
// What a place starts with.
enum class Start {
    Own,      // the game's own first instructions
    Jump,     // a jump that's there already: another mod's or the runner's
    Unknown,  // neither: left alone
};
struct Look {
    Start start = Start::Unknown;
    int moved = 0;      // Own: how many bytes of whole instructions make room for ours
    int branch = 0;     // Own: where in those a short "je" is, that has to be written anew in its new place; 0: none
    bool plain = false; // Own: no script command but a function of the game that any of its threads may call
    int rip = 0;        // Own: where in those a distance to something of the game is (four bytes, the instruction ends with them), written anew too; 0: none
    bool one = false;   // Own: all of it is one instruction, so no thread can stand in the middle of what's written over
    uint64_t to = 0;    // Jump: where it leads
};
// B: at least 24 bytes read at AT. slot: reads the 8 bytes a jump names its goal by; 0: it can't be read.
Look look(const uint8_t* b, uint64_t at, uint64_t (*slot)(uint64_t at));

struct Hook {
    uint32_t rva;
    void (*ours)(void*);          // the answer of a visit
    void (**before)(void*);       // what our answer asks first: the game's, or the other mod's in front of it
    const char* what;             // for the log
    uint64_t at = 0;
    uint8_t* gate = nullptr;
    bool in = false;
    bool over = false;            // over another jump
    uint8_t was[8] = {}, now[8] = {};
    std::string* notes = nullptr; // what would go in the log goes here: for one put in before the log may be written to
};
// Puts the gate in, leading straight on: nothing changes for the game yet. Logs what the place starts with, and whose jump it is.
// False: left alone, WHY for the player.
bool put(Hook& h, uint64_t base, std::string* why);
void on(Hook& h, bool yes);       // our answer, or straight on
bool still(const Hook& h);        // are our bytes still there?
void takeOut(Hook& h);            // the bytes as they were, or, when something else is there now, only straight on
std::string hex(const uint8_t* b, size_t n);
// The menu's test and, on Windows, tests/hookchain: the four functions that aren't script commands, as the game has them, in MEM (a page that
// can be written and run, zeros): put in, on, off and out, called all the while. False: OUT says what isn't right.
bool plainTest(uint8_t* mem, std::string* out);
bool snowTest(uint8_t* mem, std::string* out);  // the same for the snow's (weather.cpp): MEM is kSnowTest long
constexpr size_t kSnowTest = 0x39E3000;
}  // namespace gatehook
