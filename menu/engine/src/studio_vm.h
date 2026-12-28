// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's script machine, as far as the studio needs it: its programs, the kinds of
// its objects, everything in its memory, and a call of one of its functions.
//
// Credits: from the engine this menu is built on (MIT licence, see menu/engine/LICENSE), its pull requests #206 by Solilord and #446 by D-E-N-U.
// Game build 1.0.2.1 only.
#pragma once
#include "obm_engine.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstring>
#include <intrin.h>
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
// No C++ objects with destructors in here (SEH).
inline bool callGuarded(uintptr_t thread, FunctionRef* f, uint32_t count, const uint64_t* args, uint32_t returns, uint64_t* result) {
    auto* state = reinterpret_cast<uint8_t*>(thread + 0x10);
    volatile uint8_t previous = 0;
    volatile bool saved = false;
    __try {
        previous = *state;
        saved = true;
        *state = 1;
        using Call = void (*)(void*, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
        reinterpret_cast<Call>(image() + kScriptCall)(reinterpret_cast<void*>(thread), f, count, args, result, returns);
        const bool returned = *state == 2;
        *state = previous;
        return returned;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (saved) *state = previous;
        return false;
    }
}
inline bool call(uintptr_t thread, uintptr_t program, uint32_t offset, const uint64_t* args, uint32_t count, uint32_t returns, uint64_t* result) {
    if (uncertain) return false;
    FunctionRef f{offset, 0, program};
    uint64_t none[4] = {};
    const bool ok = callGuarded(thread, &f, count, args, returns, result ? result : none);
    if (!ok) {
        uncertain = true;
        util::log("studio: the script call %X didn't come back as it should: off until the game is started again", offset);
    }
    return ok;
}
inline bool call(const Story& s, uint32_t offset, const uint64_t* args, uint32_t count, uint32_t returns, uint64_t* result) {
    return call(s.thread, s.shared, offset, args, count, returns, result);
}
}  // namespace vm
}  // namespace studio
#endif
