// SolaceVI - one running copy per game (1.3.9).
//
// Nate's log of Dec 23, 22:09 to 22:45: the launcher and ViceHook both loaded the mods folder, so the game held two
// copies of this menu. Each had its own memory, and both drew the menu, took every key and pad press, held their own body
// sliders and kept their own list of what Lucia wears. Each took the other's picks for the game's own wardrobe, and put
// the look (with the clothes of the ped it came from) on again over what was just picked.
//
// So the copies of one game process share a small board (a named piece of memory with the process's id in its name).
// The copy whose id is on it runs; any other waits before it does anything at all: no menu, no keys, no files, nothing
// on the character. It takes over when the running copy is unloaded, or stops for good.
#include "svi_engine.h"

namespace instance {
namespace {
// The board's layout stays as it is for good: copies of different versions read it.
struct Board {
    volatile LONG64 owner;  // the running copy's id (0: none)
    volatile LONG64 beat;   // counts up each frame the running copy ran
};
static_assert(sizeof(Board) == 16, "the board's layout is shared between versions");

Board* g_board = nullptr;
Board g_alone{};       // no shared memory to be had: this copy runs, as before
char g_here = 0;       // its address is this copy's id: each loaded copy has its own
constexpr double kFreeFor = 3.0;     // the running copy went: this long for a hot reload's new one to take its place
constexpr double kDeadFor = 20.0;    // it stands still this long, over this many of our own frames: it isn't coming back
constexpr int kDeadFrames = 600;

LONG64 me() { return LONG64(reinterpret_cast<intptr_t>(&g_here)); }
Board* board() {
    if (g_board) return g_board;
    wchar_t name[64];  // the name the first of them gave it: versions from before the mod's new name look here too
    swprintf(name, 64, L"Local\\OutfitBodyManager.running.%lu", static_cast<unsigned long>(GetCurrentProcessId()));
    const HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Board), name);  // zeroed when new
    if (map) g_board = static_cast<Board*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Board)));
    if (!g_board) g_board = &g_alone;
    return g_board;
}
LONG64 ownerNow() { return InterlockedCompareExchange64(&board()->owner, 0, 0); }
}  // namespace

// Any thread, DllMain included: this copy runs from now on, when no other does.
bool claim() {
    const LONG64 was = InterlockedCompareExchange64(&board()->owner, me(), 0);
    return was == 0 || was == me();
}
bool owner() { return ownerNow() == me(); }
bool otherCopyOwns() {
    const LONG64 o = ownerNow();
    return o != 0 && o != me();
}
bool heartbeat(double) {
    if (!owner()) return false;
    InterlockedIncrement64(&board()->beat);
    return true;
}
bool waitForTurn() {
    if (claim()) return heartbeat(0), true;
    util::log("loaded twice: another copy of SolaceVI already runs in this game, so this one waits and does nothing");
    LONG64 beat = -1, was = 0;
    double since = 0;
    int frames = 0;
    for (;;) {
        WAIT(0);
        const double now = util::now();
        const LONG64 o = ownerNow(), b = InterlockedCompareExchange64(&board()->beat, 0, 0);
        if (o == me()) return true;
        if (o != was || b != beat) { was = o, beat = b, since = now, frames = 0; continue; }
        ++frames;
        if (o == 0 ? now - since < kFreeFor : (now - since < kDeadFor || frames < kDeadFrames)) continue;
        if (InterlockedCompareExchange64(&board()->owner, me(), o) != o) continue;
        util::log("the other copy of SolaceVI %s: this one runs from now on", o == 0 ? "is gone" : "stopped");
        heartbeat(now);
        return false;
    }
}
// The board itself stays mapped: the pad reader's thread may still be reading it, and it's gone with the game.
void release() {
    if (g_board) InterlockedCompareExchange64(&g_board->owner, 0, me());
}
}  // namespace instance
