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
constexpr uint32_t kImageSize = 0x0B06D000u;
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
bool same(uint64_t rva, const uint8_t* sig, size_t n) { return readable(g_base + rva, n) && memcmp(reinterpret_cast<const void*>(g_base + rva), sig, n) == 0; }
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
    if (stamp != OBM_GAME_BUILD || size != kImageSize) return util::log("kits: off: not game build 1.0.2.1"), false;
    if (!same(kLookupRva, kLookupSig, sizeof kLookupSig) || !same(kEnterRva, kEnterSig, sizeof kEnterSig) || !same(kLeaveRva, kLeaveSig, sizeof kLeaveSig))
        return util::log("kits: off: the game's outfit pool code isn't the expected one"), false;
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

std::vector<std::pair<uint32_t, uint32_t>> expand(uint32_t item, uint32_t variant) {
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
    util::log("kits: %08X is made of %zu piece(s):%s%s", item, v.size(), parts.c_str(), in ? "" : " (the game's outfit code refused it)");
    return v;
}
int itemCount(uint32_t c) {
    if ((c & 0xFFFF) == 0xFFFF) return 0;
    if (!check()) return -1;
    Pair got[256];
    return guardedItems(c, got, 256);
}
#else
std::vector<std::pair<uint32_t, uint32_t>> expand(uint32_t, uint32_t) { return {}; }
int itemCount(uint32_t) { return -1; }
#endif

}  // namespace kits
