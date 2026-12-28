// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's script machine, as far as the studio needs it: its programs, the kinds of
// its objects, everything in its memory, and a call of one of its functions.
//
// Credits: from the engine this menu is built on (MIT licence, see menu/engine/LICENSE), its pull requests #206 by Solilord and #446 by D-E-N-U.
// What the game puts back after a call and how its commands' lock is counted: ViceHook by Ethan Aldrich (MIT licence, see THIRD-PARTY.txt).
// Game build 1.0.2.1 only.
#pragma once
#include "obm_engine.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstring>
#include <intrin.h>
#include <malloc.h>
#include <vector>

namespace studio {
namespace vm {
constexpr uint64_t kTypeMask = 0x00FFFFFFFFFFFFFFull;
constexpr uint32_t kShared = 0x08D17348;       // the script the game's shops, wardrobes and salons are in
constexpr uint32_t kScriptCall = 0x3DE1F10;
constexpr uint8_t kCallBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x89, 0xCE};

inline bool readTo(uintptr_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) && got == n;
}
template <typename T> T rd(uintptr_t at) {
    T v{};
    if (!readTo(at, &v, sizeof v)) return T{};
    return v;
}
inline uintptr_t image() { return reinterpret_cast<uintptr_t>(getGameBase()); }

struct Story { uintptr_t thread = 0, shared = 0, root = 0; };
struct FunctionRef { uint32_t offset, padding; uintptr_t program; };
inline bool uncertain = false;  // a call didn't come back as it should: none any more until the game is restarted

inline uintptr_t importProgram(uintptr_t root, uint32_t name) {
    if (!root) return 0;
    if (rd<uint32_t>(root + 0x10) == name) return root;
    const auto table = rd<uintptr_t>(root + 0x148);
    const auto count = rd<uint32_t>(root + 0x144);
    if (!table || count > 512) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        const auto entry = table + 24ull * i;
        if (rd<uint32_t>(entry + 8) != name) continue;
        const auto program = rd<uintptr_t>(entry);
        if (program && rd<uint32_t>(program + 0x10) == name) return program;
    }
    return 0;
}
inline Story story() {
    const auto slots = __readgsqword(0x58);
    if (!slots) return {};
    for (unsigned i = 0; i < 128; ++i) {
        const auto block = rd<uintptr_t>(slots + i * sizeof(uintptr_t));
        const auto thread = block ? rd<uintptr_t>(block + 0x1478) : 0;
        if (!thread) continue;
        const auto root = rd<uintptr_t>(thread + 0x20);
        const auto shared = importProgram(root, kShared);
        if (!shared || rd<uint32_t>(shared + 0x24) != 0x07AF8090 || rd<uint32_t>(shared + 0xF8) != 0x009D2547) continue;
        if (importProgram(root, 0x17CA1D94) && importProgram(root, 0x0E8E47D1)) return {thread, shared, root};
    }
    return {};
}
inline uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash) {
    if (!program) return 0;
    const auto table = rd<uintptr_t>(program + 0x30);
    if (!table || rd<uint32_t>(program + 0x28) <= index) return 0;
    const auto type = table + 0x88ull * index;
    return rd<uint64_t>(type + 0x10) == hash && rd<uint32_t>(type + 0x1C) == index && rd<uintptr_t>(type + 0x50) == program ? type : 0;
}
inline bool isOfType(uintptr_t object, uintptr_t type) { return object && type && (rd<uint64_t>(object) & kTypeMask) == type; }
inline uintptr_t allocation(uintptr_t ptr) {
    MEMORY_BASIC_INFORMATION region{};
    return ptr && VirtualQuery(reinterpret_cast<const void*>(ptr), &region, sizeof(region)) ? reinterpret_cast<uintptr_t>(region.AllocationBase) : 0;
}
// Everything in the script's two heaps, word by word: EACH(what the word would be as an object's type, the object). Read as a copy, nothing
// is asked of the game. False: it couldn't be read to the end.
template <typename Each> bool walkHeaps(Each&& each, unsigned* failures) {
    const auto oldHeap = allocation(rd<uintptr_t>(image() + 0xABCE1E8)), youngHeap = allocation(rd<uintptr_t>(image() + 0xABCE178));
    static std::vector<uint64_t> block(32768);  // (one fiber at a time: nothing in here waits)
    size_t budget = 32 * 1024 * 1024;
    for (const auto heap : {oldHeap, youngHeap == oldHeap ? uintptr_t(0) : youngHeap}) {
        if (!heap) continue;
        MEMORY_BASIC_INFORMATION region{};
        auto cursor = heap;
        while (budget && VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) && reinterpret_cast<uintptr_t>(region.AllocationBase) == heap) {
            const auto end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
            if (end <= cursor) break;
            if (region.State == MEM_COMMIT && region.Protect == PAGE_READWRITE) {
                while (cursor < end && budget) {
                    const size_t amount = (std::min)({size_t(end - cursor), budget, block.size() * sizeof(uint64_t)});
                    SIZE_T copied = 0;
                    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cursor), block.data(), amount, &copied)) {
                        for (size_t i = 0; i < copied / sizeof(uint64_t); ++i) each(uintptr_t(block[i] & kTypeMask), uintptr_t(cursor + i * sizeof(uint64_t)));
                    } else ++*failures;
                    cursor += amount;
                    budget -= amount;
                }
            }
            cursor = end;
        }
    }
    return budget != 0;
}
// ---- A call that breaks off ----------------------------------------------------------------------------------------------------------
// The game's call of a script function moves the script's thread along: where its frame and the top of its stack are, how deep it is, and which
// thread runs. It puts them back at its own normal end only (seen in ViceHook's notes on the same call, src/flow.cpp, MIT licence). When something
// in the middle broke off, we caught it but left all that where it was, and the story's script went on from there: that ended the game a moment
// later (Nathan, 28 Dec, beta 17: "whats causing nate to crash"). So it's written down before a call and put back after one that broke off.
constexpr uint32_t kFrom = 0x40, kWords = 12;                        // of the thread: what's written down, for the log too
constexpr uint32_t kMoves[] = {0x48, 0x50, 0x60, 0x90};              // and of those what the game itself puts back
constexpr uintptr_t kRuns = 0x1478;                                  // of the block the game keeps for this thread of Windows: which script's thread runs
using ScriptCall = void (*)(void*, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
// What broke off: for the log, so that the next one says it by name.
struct Broke {
    unsigned long code = 0;                                          // Windows' number of it; 0: it came back, but not finished
    uintptr_t at = 0, data = 0;
    int write = -1, ways = 0;                                        // an address read (0), written (1) or run (8); -1: none
    uintptr_t way[24] = {};                                          // who called whom, from there up
    uint8_t state = 0;                                               // the thread's, when the call came back
    uint64_t was[kWords] = {}, is[kWords] = {};
    size_t room = 0;                                                 // what's left of the stack of Windows' thread when the call began
    bool mended = false;
    int locks = 0;                                                   // of the commands' lock: given back
};
inline Broke lastBroke;
inline int broke = 0;                                                // calls that broke off since the start of the game
inline const char* volatile lastAsked = "";                          // which answer of ours the game asked for last, and of what
inline volatile uint32_t lastKey = 0;
inline thread_local bool inCall = false;                            // (the game's other threads ask for names too)
inline void asked(const char* what, uint32_t key) { if (inCall) lastAsked = what, lastKey = key; }

// From the place it broke off at up, by Windows' own tables. (SEH: the stack may be what's broken.)
inline int wayUp(const CONTEXT* from, uintptr_t* way, int most) {
    int n = 0;
    __try {
        CONTEXT c = *from;
        while (n < most && c.Rip) {
            way[n++] = uintptr_t(c.Rip);
            DWORD64 base = 0;
            const auto f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
            if (!f) {  // it ran to where there's no function: whoever called is on top of the stack
                c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp), c.Rsp += 8;
                continue;
            }
            void* data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
constexpr bool onlyTold(unsigned long code) { return code == 0x406D1388 || code == 0x40010006 || code == 0x4001000A; }  // a thread's name, a line for a debugger: no error, it goes on
inline long noteBroke(EXCEPTION_POINTERS* e, Broke* b) {
    const EXCEPTION_RECORD* const r = e->ExceptionRecord;
    if (onlyTold(r->ExceptionCode)) return EXCEPTION_CONTINUE_EXECUTION;
    b->code = r->ExceptionCode, b->at = reinterpret_cast<uintptr_t>(r->ExceptionAddress);
    if ((r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) && r->NumberParameters >= 2)
        b->write = int(r->ExceptionInformation[0]), b->data = uintptr_t(r->ExceptionInformation[1]);
    if (r->ExceptionCode != EXCEPTION_STACK_OVERFLOW) b->ways = wayUp(e->ContextRecord, b->way, int(sizeof b->way / sizeof b->way[0]));
    return EXCEPTION_EXECUTE_HANDLER;
}
inline bool wordsOf(uintptr_t thread, uint64_t* w) { return readTo(thread + kFrom, w, sizeof(uint64_t) * kWords); }
inline bool putWord(uintptr_t at, uint64_t v) { return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, sizeof v, nullptr) != 0 && rd<uint64_t>(at) == v; }
inline bool mend(uintptr_t thread, uintptr_t block, const uint64_t* was) {
    bool ok = true;
    for (const uint32_t o : kMoves) ok = putWord(thread + o, was[(o - kFrom) / 8]) && ok;
    return (!block || putWord(block + kRuns, thread)) && ok;
}
// The lock that nearly all of the game's script commands take. One that breaks off while it has the lock never gives it back, and the next command
// of any script would wait for it for ever. (How often a thread has it is counted: ViceHook's src/vehparts.cpp, MIT licence. Where it is, is read
// from two of those commands: one that takes it, one that gives it back.)
struct Lock {
    uintptr_t at = 0;
    void (*give)(uintptr_t) = nullptr;
    uint32_t owner = 0, count = 0;                                   // where a thread's number is in its block, and how often it's taken in the lock
    static Lock find(uintptr_t takes, uintptr_t gives) {
        uint8_t t[0x30] = {}, g[0x48] = {}, f[0x50] = {};
        Lock l;
        if (!readTo(takes, t, sizeof t) || !readTo(gives, g, sizeof g)) return {};
        const auto to = [](uintptr_t end, const uint8_t* rel) { int32_t v; memcpy(&v, rel, 4); return end + intptr_t(v); };
        for (int i = 0; i + 15 <= int(sizeof t) && !l.at; ++i)      // lea rdi, [the lock]; mov rcx, rdi; call
            if (t[i] == 0x48 && t[i + 1] == 0x8D && t[i + 2] == 0x3D && t[i + 7] == 0x48 && t[i + 8] == 0x89 && t[i + 9] == 0xF9 && t[i + 10] == 0xE8) {
                l.at = to(takes + i + 7, t + i + 3);
                if (!readTo(to(takes + i + 15, t + i + 11), f, sizeof f)) return {};
            }
        constexpr uint8_t kEnd[] = {0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xE9};  // add rsp, 30h; three pops; jmp
        for (int i = 0x20; i + 12 <= int(sizeof g); ++i)
            if (!memcmp(g + i, kEnd, sizeof kEnd)) l.give = reinterpret_cast<void (*)(uintptr_t)>(to(gives + i + 12, g + i + 8));
        for (int i = 0; i + 6 <= 0x40 && !l.owner; ++i) if (f[i] == 0x8B && f[i + 1] == 0xB8) memcpy(&l.owner, f + i + 2, 4);  // mov edi, [rax+..]
        for (int i = 0; i + 3 <= int(sizeof f) && !l.count; ++i) if (f[i] == 0xFF && f[i + 1] == 0x46) l.count = f[i + 2];     // inc dword [rsi+..]
        return l.at && l.give && l.owner && l.owner < 0x10000 && l.count ? l : Lock{};
    }
    uint32_t held(uintptr_t block) const {
        const uint32_t me = at && block ? rd<uint32_t>(block + owner) : 0;
        return me && uint32_t(rd<uint64_t>(at) >> 32) == me ? rd<uint32_t>(at + count) : 0;
    }
    int backTo(uintptr_t block, uint32_t was) const {
        int n = 0;
        while (n < 64 && held(block) > was) give(at), ++n;
        return n;
    }
};
inline const Lock& theLock() {
    static const Lock l = Lock::find(image() + 0x3E8CF70, image() + 0x4504480);  // a piece's texts on the screen; who the player is
    return l;
}
// No C++ objects with destructors in here (SEH).
inline bool callGuarded(ScriptCall fn, uintptr_t thread, FunctionRef* f, uint32_t count, const uint64_t* args, uint32_t returns, uint64_t* result, Broke* b) {
    auto* state = reinterpret_cast<uint8_t*>(thread + 0x10);
    volatile uint8_t previous = 0;
    volatile bool saved = false;
    __try {
        previous = *state;
        saved = true;
        *state = 1;
        fn(reinterpret_cast<void*>(thread), f, count, args, result, returns);
        const uint8_t is = *state;
        *state = previous;
        b->state = is;
        return is == 2;
    } __except (noteBroke(GetExceptionInformation(), b)) {
        if (saved) *state = previous;
        if (b->code == EXCEPTION_STACK_OVERFLOW) _resetstkoflw();
        return false;
    }
}
inline bool lockBackGuarded(const Lock& l, uintptr_t block, uint32_t was, int* n) {
    __try {
        *n = l.backTo(block, was);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The block the game keeps for this thread of Windows, while THREAD is the script's thread that runs on it.
inline uintptr_t blockOf(uintptr_t thread) {
    const auto slots = __readgsqword(0x58);
    for (unsigned i = 0; slots && i < 128; ++i) {
        const auto block = rd<uintptr_t>(slots + i * sizeof(uintptr_t));
        if (block && rd<uintptr_t>(block + kRuns) == thread) return block;
    }
    return 0;
}
// The call, with everything put back when it breaks off. True: it came back as it should.
inline bool callKept(ScriptCall fn, uintptr_t thread, uintptr_t block, const Lock& lock, FunctionRef* f, uint32_t count, const uint64_t* args, uint32_t returns, uint64_t* result, Broke* b) {
    const bool written = wordsOf(thread, b->was);
    const uint32_t locks = lock.held(block);
    volatile char here = 0;
    const uint64_t low = __readgsqword(0x1478);                      // the lowest address of this thread's stack
    b->room = low && low < reinterpret_cast<uint64_t>(&here) ? size_t(reinterpret_cast<uint64_t>(&here) - low) : 0;
    if (callGuarded(fn, thread, f, count, args, returns, result, b)) return true;
    wordsOf(thread, b->is);
    b->mended = written && mend(thread, block, b->was);
    if (lock.at && !lockBackGuarded(lock, block, locks, &b->locks)) b->mended = false;
    return false;
}
inline std::string placed(uintptr_t at) {  // "game+0x1234", or the module and how far into it
    HMODULE m = nullptr;
    const uintptr_t game = image();
    if (game && at >= game && at - game < 0x10000000) return util::fmt("game+0x%llX", (unsigned long long)(at - game));
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(at), &m) || !GetModuleFileNameW(m, path, MAX_PATH))
        return util::fmt("%llX", (unsigned long long)at);
    const std::string full = util::toUtf8(path);
    return util::fmt("%s+0x%llX", full.substr(full.find_last_of("\\/") + 1).c_str(), (unsigned long long)(at - reinterpret_cast<uintptr_t>(m)));
}
inline void tellBroke(uint32_t offset, const Broke& b) {
    if (!b.code) util::log("studio: the script call %X came back unfinished (the thread's state is %u, not 2)", offset, b.state);
    else util::log("studio: the script call %X broke off: %08lX at %s%s", offset, b.code, placed(b.at).c_str(),
                   b.write < 0 ? "" : util::fmt(", %s %llX", b.write == 1 ? "writing" : b.write == 8 ? "running" : "reading", (unsigned long long)b.data).c_str());
    std::string way, words;
    for (int i = 1; i < b.ways; ++i) way += (i > 1 ? " < " : "") + placed(b.way[i]);
    if (!way.empty()) util::log("studio: called by: %s", way.c_str());
    for (uint32_t i = 0; i < kWords; ++i) if (b.was[i] != b.is[i]) words += util::fmt(" +%X %llX>%llX", kFrom + i * 8, (unsigned long long)b.was[i], (unsigned long long)b.is[i]);
    util::log("studio: the last thing it asked us for: %s %08X; %zu KB of the stack were free; the thread moved:%s; %s", *lastAsked ? lastAsked : "nothing", uint32_t(lastKey), b.room / 1024, words.empty() ? " no" : words.c_str(),
              b.mended ? util::fmt("put back as it was%s: the game goes on", b.locks ? util::fmt(", and the commands' lock %d times", b.locks).c_str() : theLock().at ? "" : " (the commands' lock isn't known)").c_str() : "it could NOT be put back");
}
inline bool call(uintptr_t thread, uintptr_t program, uint32_t offset, const uint64_t* args, uint32_t count, uint32_t returns, uint64_t* result) {
    if (uncertain) return false;
    FunctionRef f{offset, 0, program};
    uint64_t none[4] = {};
    Broke b;
    inCall = true, asked("", 0);
    const bool ok = callKept(reinterpret_cast<ScriptCall>(image() + kScriptCall), thread, blockOf(thread), theLock(), &f, count, args, returns, result ? result : none, &b);
    inCall = false;
    if (ok) return true;
    lastBroke = b, ++broke;
    // Put back once, the other ways to the clothes may go on. Twice is once too often, and never when it isn't sure.
    if (!b.mended || broke > 1) uncertain = true;
    tellBroke(offset, b);
    if (uncertain) util::log("studio: no script call any more until the game is started again");
    return false;
}
inline bool call(const Story& s, uint32_t offset, const uint64_t* args, uint32_t count, uint32_t returns, uint64_t* result) {
    return call(s.thread, s.shared, offset, args, count, returns, result);
}
}  // namespace vm
}  // namespace studio
#endif
