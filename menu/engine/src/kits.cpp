// Engine - what a catalog piece is made of (1.3.2): a wardrobe piece is a kit, and put into an outfit it becomes one or
// more of the game's own pieces (a beard with its stubble parts, makeup with its layers). The game's key builder knows
// only those pieces, so a kit whose parts aren't the piece itself has "no such piece for this body" (Nate as Jason: every
// beard; makeup on Lucia). Here the kit is put into a scratch outfit nobody wears and read back, the way the game's own
// outfit code expands it; its parts then go on one by one by their own keys.
//
// From the research published with the Modmee Character Editor (GPL-3.0; written here from those facts, none of its code
// is used), which credits VISE / vise-menu (MIT) and Z-ROX for the natives and reads:
//   REQUEST_OUTFIT_COLLECTION        0xF3C87E2F9F2FF6B1 () -> u32 (low 16 bits 0xFFFF: none free)
//   INSERT_OUTFIT_COLLECTION_ITEM    0x702229C7017811F7 (u32, u64 (variant << 32) | item) -> bool
//   RELEASE_OUTFIT_COLLECTION        0x8D7FC24751107432 (u32)
//   the outfit pool: base + 0x02772490 looks a collection up (u32 -> entry), under the lock at base + 0x07895AB8
//   (enter base + 0x00004B40, leave base + 0x04D9DAB0); entry +76 the item count, +80 the items (u32 item, u32 variant).
// Game build 1.0.2.1 only: the build stamp, the image size and the first bytes of the three routines are checked first;
// the pool read is under SEH and a fault switches this off for the session. Nothing of the game's is written.
#include "obm_engine.h"

#include <cstring>

namespace kits {

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint32_t kImageSize = gameimage::kSize;  // the game's own part of the copy in memory
constexpr uint64_t kLookupRva = 0x02772490, kEnterRva = 0x00004B40, kLeaveRva = 0x04D9DAB0, kLockRva = 0x07895AB8;
constexpr uint32_t kCountOff = 76, kItemsOff = 80, kMaxItems = 255;
const uint8_t kLookupSig[] = {0x0f, 0xb7, 0xc1, 0x3b, 0x05, 0x3b, 0x10, 0x13, 0x05, 0x73, 0x21, 0xc1, 0xe0, 0x07, 0x48, 0x8d};
const uint8_t kEnterSig[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x28, 0x8b, 0x69, 0x1c, 0x48};
const uint8_t kLeaveSig[] = {0x48, 0x8b, 0x01, 0xff, 0x49, 0x10, 0x75, 0x2a, 0x49, 0xb8, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff};
uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 ready, -1 off
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
bool same(uint64_t rva, const uint8_t* sig, size_t n) { return gameimage::same(rva, sig, n); }  // 1.4.3: or behind the runner's own jump (larp 0.9)
// 1.3.8 (Nate's log, ViceHook 0.30.0 on larp: "the game's outfit pool code isn't the expected one", the same game image as
// on the setups where it reads): the routine as expected, or hooked by another module in one of the known forms: a jump
// written over its first whole instructions (E9 rel32; FF 25 with its address; mov rax, imm64 / jmp rax), any NOPs or
// INT3s after it, the rest of the routine byte for byte as expected from the first instruction boundary past the jump,
// and the jump going out of the game's image to memory that runs. The game's own callers go through that hook, and a call
// from here does the same. Anything else stays off, and its first 16 bytes go in the log. `cuts`: the routine's
// instruction boundaries within the signature.
bool g_hookedAny = false;
bool sameOrHooked(const char* what, uint64_t rva, const uint8_t* sig, size_t n, std::initializer_list<size_t> cuts) {
    if (same(rva, sig, n)) return true;
    const uint64_t at = g_base + rva;
    if (!readable(at, n + 16)) return util::log("kits: %s at game+%llX can't be read", what, (unsigned long long)rva), false;
    const uint8_t* b = reinterpret_cast<const uint8_t*>(at);
    std::string hex;
    for (size_t i = 0; i < 16; ++i) hex += util::fmt("%02x ", b[i]);
    size_t len = 0;
    uint64_t to = 0;
    if (b[0] == 0xE9) {
        int32_t rel = 0;
        memcpy(&rel, b + 1, 4);
        len = 5, to = at + 5 + int64_t(rel);
    } else if (b[0] == 0xFF && b[1] == 0x25) {
        int32_t rel = 0;
        memcpy(&rel, b + 2, 4);
        const uint64_t slot = rel ? at + 6 + int64_t(rel) : at + 6;
        if (readable(slot, 8)) memcpy(&to, reinterpret_cast<const void*>(slot), 8);
        len = rel ? 6 : 14;
    } else if (b[0] == 0x48 && b[1] == 0xB8 && b[10] == 0xFF && b[11] == 0xE0) {
        memcpy(&to, b + 2, 8);
        len = 12;
    }
    if (len) {
        while (len < n && (b[len] == 0x90 || b[len] == 0xCC)) ++len;  // NOPs or INT3s over the rest of what the jump replaced
        size_t from = n;  // the first instruction boundary at or past the jump and its padding
        for (size_t c : cuts)
            if (c >= len && c < from) from = c;
        MEMORY_BASIC_INFORMATION mi;
        const bool runs = to && VirtualQuery(reinterpret_cast<void*>(to), &mi, sizeof(mi)) && mi.State == MEM_COMMIT &&
                          (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
        const bool outside = to < g_base || to >= g_base + kImageSize;
        if (runs && outside && memcmp(b + from, sig + from, n - from) == 0) {
            g_hookedAny = true;
            util::log("kits: %s is hooked by another module (%s, a jump to %llX over its first %zu bytes, the rest as expected): "
                      "read through it; changes wait for a proven read", what, hex.c_str(), (unsigned long long)to, from);
            return true;
        }
    }
    util::log("kits: %s at game+%llX isn't the expected code: %s", what, (unsigned long long)rva, hex.c_str());
    return false;
}
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !readable(g_base + 0x3C, 4)) return false;
    memcpy(&pe, reinterpret_cast<const void*>(g_base + 0x3C), 4);
    if (pe < 0x40 || pe > 0x1000 || !readable(g_base + pe, 0x60)) return false;
    memcpy(&stamp, reinterpret_cast<const void*>(g_base + pe + 8), 4);
    memcpy(&size, reinterpret_cast<const void*>(g_base + pe + 0x18 + 0x38), 4);
    if (!gameimage::known(stamp, size)) return util::log("kits: off: not game build 1.0.2.1"), false;
    // each is looked at (and logged), not only up to the first that differs; whole instructions: lookup 3+6, enter 2+2+1, leave 3+3
    const bool lookup = sameOrHooked("the outfit pool lookup", kLookupRva, kLookupSig, sizeof kLookupSig, {3, 9, 11, 14});
    const bool enter = sameOrHooked("the pool lock's enter", kEnterRva, kEnterSig, sizeof kEnterSig, {2, 4, 5, 6, 7, 8, 12, 15});
    const bool leave = sameOrHooked("the pool lock's leave", kLeaveRva, kLeaveSig, sizeof kLeaveSig, {3, 6, 8});
    if (!lookup || !enter || !leave) return util::log("kits: off: the game's outfit pool code isn't the expected one"), false;
    g_state = 1;
    return true;
}
struct Pair { uint32_t item, variant; };
// The collection's items (no C++ objects with destructors in here: SEH). -1 a fault, else how many.
int guardedItems(uint32_t c, Pair* out, int max) {
    using Lock = void (*)(uint64_t);
    using Lookup = uint64_t (*)(uint32_t);
    const uint64_t lock = g_base + kLockRva;
    int n = 0;
    __try {
        reinterpret_cast<Lock>(g_base + kEnterRva)(lock);
        __try {
            const uint64_t e = reinterpret_cast<Lookup>(g_base + kLookupRva)(c);
            if (e >= 0x10000) {
                const uint32_t cnt = *reinterpret_cast<const uint32_t*>(e + kCountOff);
                const uint64_t p = *reinterpret_cast<const uint64_t*>(e + kItemsOff);
                if (p >= 0x10000 && cnt && cnt <= kMaxItems)
                    for (uint32_t i = 0; i < cnt && n < max; ++i) out[n++] = reinterpret_cast<const Pair*>(p)[i];
            }
        } __finally {
            reinterpret_cast<Lock>(g_base + kLeaveRva)(lock);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
}  // namespace

std::vector<std::pair<uint32_t, uint32_t>> expand(uint32_t item, uint32_t variant, bool say) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    if (!item || !check()) return v;
    if (!variant) variant = 0x44E21C90u;  // a catalog piece's base variant
    const uint32_t c = uint32_t(vh::invoke<int>(0xF3C87E2F9F2FF6B1ull));
    if ((c & 0xFFFF) == 0xFFFF) return v;
    metaped::allowPiece(item, variant);  // the outfit code refuses a piece whose content tag is off
    bool in = vh::invoke<BOOL>(0x702229C7017811F7ull, c, (uint64_t(variant) << 32) | item) != FALSE;
    if (!in) in = vh::invoke<BOOL>(0x702229C7017811F7ull, c, uint64_t(item)) != FALSE;
    if (in) {
        Pair got[64];
        const int n = guardedItems(c, got, 64);
        if (n < 0) {
            g_state = -1;
            util::log("kits: the outfit pool read faulted: off for this session");
        }
        for (int i = 0; i < n; ++i)
            if (got[i].item) v.emplace_back(got[i].item, got[i].variant);
    }
    vh::invoke<void>(0x8D7FC24751107432ull, c);
    std::string parts;
    for (const auto& x : v) parts += util::fmt(" %08X:%08X", x.first, x.second);
    if (say) util::log("kits: %08X is made of %zu piece(s):%s%s", item, v.size(), parts.c_str(), in ? "" : " (the game's outfit code refused it)");
    return v;
}
// 1.4.1: everything a ped wears as the game itself holds it, item and variant, whoever put it on: the game's own copy of the ped
// into a scratch outfit nobody wears (as a whole build starts, metaped.cpp), read back as above.
std::vector<std::pair<uint32_t, uint32_t>> wornBy(const Ped& p) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    if (!check() || !game::exists(p)) return v;
    const uint32_t c = uint32_t(vh::invoke<int>(0xF3C87E2F9F2FF6B1ull));
    if ((c & 0xFFFF) == 0xFFFF || !c) return v;
    if (vh::invoke<BOOL>(0x01905CE10F8F2159ull, p, int(c))) {
        static Pair got[kMaxItems];
        const int n = guardedItems(c, got, int(kMaxItems));
        if (n < 0) {
            g_state = -1;
            util::log("kits: the outfit pool read faulted: off for this session");
        }
        for (int i = 0; i < n; ++i)
            if (got[i].item) v.emplace_back(got[i].item, got[i].variant);
    }
    vh::invoke<void>(0x8D7FC24751107432ull, int(c));
    return v;
}
bool usable() { return check(); }
bool hooked() { return check() && g_hookedAny; }
int itemCount(uint32_t c) {
    if ((c & 0xFFFF) == 0xFFFF) return 0;
    if (!check()) return -1;
    Pair got[256];
    return guardedItems(c, got, 256);
}
#else
std::map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> simKits;  // the simulator: what a catalog piece is made of
std::vector<std::pair<uint32_t, uint32_t>> expand(uint32_t item, uint32_t, bool) { const auto it = simKits.find(item); return it == simKits.end() ? std::vector<std::pair<uint32_t, uint32_t>>{} : it->second; }
std::map<uint32_t, uint32_t> simWorn;  // 1.4.1, the simulator: the variant of a worn piece as the game holds it
std::vector<std::pair<uint32_t, uint32_t>> wornBy(const Ped&) { return {simWorn.begin(), simWorn.end()}; }
int itemCount(uint32_t) { return -1; }
bool usable() { return false; }
bool hooked() { return false; }
#endif

}  // namespace kits
