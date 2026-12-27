// Outfit & Body Manager 1.4.3 - which copy of the game is in memory, and whether its code is where the menu knows it.
//
// Every address the menu uses is 1.0.2.1's. Until 1.4.3 the game's number and its exact size were asked for, nothing else counted.
// larp-more-better 0.9 can run the game as a Windows program of its own: the same number, the game's code and data at the same
// places, and more of the runner's added behind them, so a larger size. A few hundred of the game's routines begin with a jump there
// (E9 rel32, over the first five bytes) to an import stub (FF 25, then ten INT3s) that leads to the runner's own version of
// the routine; the rest of the routine stays as it was, and the game's own callers go the same way.
//
// So a larger copy counts as the known one only when every place in kPlaces (gameimage.cpp) holds what 1.0.2.1 has there. One that
// differs, and nothing is called by its address, as before. Each part of the menu still checks its own routines after this.
// How larp 0.9 is laid out was described by the VISE project (MIT licence), issue 535; none of its code is here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace gameimage {
constexpr uint32_t kBuild = 1794606036u;    // game_scarlett_master.exe 1.0.2.1's PE timestamp
constexpr uint32_t kSize = 0x0B06D000u;     // and its size in memory

// How memory is looked at: the game's own (game()), or a test's.
struct View {
    uint64_t base = 0;
    uint32_t size = 0;                            // of the whole copy in memory
    bool (*read)(uint64_t at, void* out, size_t n) = nullptr;
    bool (*runs)(uint64_t at) = nullptr;          // can what's there be run?
};
View game();

// The runner's jump at a routine's start: where it leads in the end (0: there's none, or not of that kind).
uint64_t relay(const View& v, uint32_t rva);
// What's at RVA is SIG, or the runner's jump over its first five bytes and the rest as in SIG. For routines the menu calls:
// not for one it writes a hook over.
bool same(const View& v, uint32_t rva, const uint8_t* sig, size_t n);
bool same(uint64_t rva, const uint8_t* sig, size_t n);  // in the game
// The copy with this number and size is 1.0.2.1 with everything where the menu knows it. WHY: what didn't fit.
bool known(const View& v, uint32_t build, uint32_t size, std::string* why);
bool known(uint32_t build, uint32_t size);              // in the game: looked at once, then remembered
std::string text(uint32_t build, uint32_t size);        // for the log
#ifdef OBM_TEST
struct TestPlace { uint32_t rva; size_t n; const uint8_t* b; bool start; };
size_t testPlaces(const TestPlace** out);
#endif
}  // namespace gameimage
