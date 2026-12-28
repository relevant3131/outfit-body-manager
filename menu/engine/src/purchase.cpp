// Engine - pieces booked into a story character's wardrobe the way a shop books a purchase (1.3.2), so the game keeps
// them: the wardrobe's give (VI_GIVE_ITEM_TO_PED_ASYNC) answers "status 5" and then drops a piece the game sells in no
// shop (Nate's Add to Wardrobe, 21 Dec: 3 of 5 pieces kept), and refuses makeup outright.
//
// Credits: the method and every address here are from the Kerosene project's wallet (MIT licence, see LICENSE and
// CREDITS): its transaction builder, from ReSerendipity's pull request #223 and Storm's #125 call details, with the
// game's ped and inventory look-ups found by woxa99 (#20). This file carries only that one part: a transaction with
// the items as its changes and no cash change, committed once.
//
// 2.0.0: a piece taken out again by its record (removeItemAt) and a booking without a message are from the same project's wallet: its
// pull request #446 by D-E-N-U, and Maxello1's #122 for the inventory's manager and lock. MIT too.
//
// Game build 1.0.2.1 only: the build stamp, the image size and the first bytes of every routine are checked first;
// every call is under SEH and a fault switches it off for the session. Worker fiber.
#include "obm_engine.h"
#include "studio.h"

#include <cstddef>
#include <cstring>

namespace wallet {

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint64_t kPedEntityRva = 0x0526E340;         // entity* (const 16-byte ped reference*)
constexpr uint64_t kEntityFromHandleRva = 0x050AB0D0;  // inventory* (uint32 handle)
constexpr uint64_t kPedHandleOff = 0x9C, kQueryOff = 0x198;
constexpr uint64_t kReadyRva = 0x00129270;            // uint32 (uint32 id, uint64 storage): the inventory is usable
constexpr uint64_t kNoTransactionRva = 0x0AB3CD80;    // uint32: the transaction id the game uses for "none"
constexpr uint64_t kNewTransactionRva = 0x02EC2410;   // tx* (query*, uint32 reason, uint8 flags, uint32 0)
constexpr uint64_t kFindSlotsRva = 0x008F8C70;        // uint8 (query*, item, int64 amount, SlotList*, definition*, null)
constexpr uint64_t kMakeChangeRva = 0x02EBA520;       // void (change*, item, amount, slot*, slot id, uint8, reason, id[16], uint64, uint8)
constexpr uint64_t kAddChangeRva = 0x015A4F20;        // void (tx*, change*, uint8)
constexpr uint64_t kFreeChangeRva = 0x00BFE920;       // void (change*)
constexpr uint64_t kCommitRva = 0x00DAABA0;           // void (query*, uint32* transaction, tx**)
constexpr uint64_t kFreeRva = 0x04D9C130;             // void (void*)
constexpr uint64_t kNoItemIdRva = 0x0ABB6900;         // 16 bytes: the instance id for "a new one"
constexpr uint64_t kTxChangesOff = 0x16C;             // tx -> uint32 how many changes it holds
constexpr uint32_t kReason = 0xBC9403C8u;             // the reason the game files a credit under
constexpr uint32_t kQuietReason = 0xE4DF46D5u;        // one the game shows no "+ piece" for
constexpr uint32_t kSlotSize = 0x38;

struct Sig { uint32_t rva; uint8_t b[12]; };
const Sig kSigs[] = {
    {uint32_t(kPedEntityRva), {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}},
    {uint32_t(kEntityFromHandleRva), {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
    {uint32_t(kReadyRva), {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {uint32_t(kNewTransactionRva), {0x48, 0x83, 0xEC, 0x28, 0x89, 0xD0, 0x48, 0x8D, 0x54, 0x24, 0x27, 0x44}},
    {uint32_t(kFindSlotsRva), {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81}},
    {uint32_t(kMakeChangeRva), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48}},
    {uint32_t(kAddChangeRva), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},
    {uint32_t(kFreeChangeRva), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48}},
    {uint32_t(kCommitRva), {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xD6, 0x49, 0x8B}},
    {uint32_t(kFreeRva), {0xE9, 0x1B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
};
struct alignas(16) SlotList {
    uint32_t capacity, count;
    uint8_t* data;
    uint8_t own[4 * kSlotSize];
};
static_assert(offsetof(SlotList, data) == 0x08 && offsetof(SlotList, own) == 0x10, "slot list layout");
struct Purse { uint64_t inventory = 0, storage = 0, query = 0; uint32_t id = 0; };
using PedEntityFn = uint64_t(__fastcall*)(const Ped* ref);
using EntityFn = uint64_t(__fastcall*)(uint32_t handle);
using ReadyFn = uint32_t(__fastcall*)(uint32_t id, uint64_t storage);
using NewTransactionFn = uint64_t(__fastcall*)(uint64_t query, uint32_t reason, uint8_t flags, uint32_t zero);
using FindSlotsFn = uint8_t(__fastcall*)(uint64_t query, uint32_t item, int64_t amount, SlotList* out, void* definition, void* snapshot);
using MakeChangeFn = void(__fastcall*)(void* change, uint32_t item, int64_t amount, const uint8_t* slot, uint32_t slotId, uint8_t,
                                       uint32_t reason, const uint8_t* id, uint64_t, uint8_t);
using AddChangeFn = void(__fastcall*)(uint64_t tx, void* change, uint8_t flags);
using FreeChangeFn = void(__fastcall*)(void* change);
using CommitFn = void(__fastcall*)(uint64_t query, uint32_t* transaction, uint64_t* tx);
using FreeFn = void(__fastcall*)(void* p);
using DeleteTransactionFn = void(__fastcall*)(uint64_t tx, uint32_t freeIt);

uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 usable, -1 not
bool g_faulted = false;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
bool peek(uint64_t p, void* out, size_t n) {
    if (!readable(p, n)) return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4))
        return false;
    if (!gameimage::known(stamp, size)) {
        util::log("purchase: off: game build %08X is not 1.0.2.1", stamp);
        return false;
    }
    for (const Sig& s : kSigs) {
        if (!gameimage::same(s.rva, s.b, 12)) {
            util::log("purchase: off: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    }
    g_state = 1;
    return true;
}
bool guardedPurse(const Ped& who, Purse* out) {
    *out = Purse{};
    alignas(16) const Ped ref = who;
    __try {
        const uint64_t entity = reinterpret_cast<PedEntityFn>(g_base + kPedEntityRva)(&ref);
        if (!entity) return true;
        const uint32_t handle = *reinterpret_cast<const uint32_t*>(entity + kPedHandleOff);
        if (!handle) return true;
        const uint64_t inv = reinterpret_cast<EntityFn>(g_base + kEntityFromHandleRva)(handle);
        if (!inv) return true;
        out->inventory = inv;
        out->id = *reinterpret_cast<const uint32_t*>(inv + 0x0C);
        out->storage = *reinterpret_cast<const uint64_t*>(inv + 0x10);
        out->query = *reinterpret_cast<const uint64_t*>(inv + kQueryOff);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = Purse{};
        return false;
    }
}
// No C++ objects with destructors in here (SEH).
int guardedAdd(const Purse& p, const uint32_t* items, int count, int* kept, int* refused, uint32_t reason) {
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return 1;
        const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint32_t transaction = none;
        uint64_t tx = reinterpret_cast<NewTransactionFn>(g_base + kNewTransactionRva)(p.query, reason, 0, 0);
        if (!tx) return 2;
        int added = 0, missed = 0;
        for (int i = 0; i < count; ++i) {
            const uint32_t item = items[i];
            SlotList slots;
            slots.capacity = 4;
            slots.count = 0;
            slots.data = slots.own;
            const bool found = reinterpret_cast<FindSlotsFn>(g_base + kFindSlotsRva)(p.query, item, 1, &slots, nullptr, nullptr) != 0;
            alignas(16) uint8_t slotCopy[kSlotSize] = {};
            uint32_t slotId = 0;
            for (uint32_t k = 0; found && slots.data && k < slots.count && k < 8; ++k) {
                const uint8_t* slot = slots.data + k * kSlotSize;
                const uint32_t id = *reinterpret_cast<const uint32_t*>(slot + 0x30);
                if (!id || !*reinterpret_cast<const uint64_t*>(slot) || !*reinterpret_cast<const uint64_t*>(slot + 8)) continue;
                memcpy(slotCopy, slot, kSlotSize);
                slotId = id;
                break;
            }
            if (slots.data && slots.data != slots.own) reinterpret_cast<FreeFn>(g_base + kFreeRva)(slots.data);
            if (!slotId) {
                ++missed;
                continue;
            }
            alignas(16) uint8_t change[0x200] = {};
            alignas(16) uint8_t id[16];
            memcpy(id, reinterpret_cast<const void*>(g_base + kNoItemIdRva), 16);
            reinterpret_cast<MakeChangeFn>(g_base + kMakeChangeRva)(change, item, 1, slotCopy, slotId, 0, reason, id, 0, 1);
            reinterpret_cast<AddChangeFn>(g_base + kAddChangeRva)(tx, change, 0);
            reinterpret_cast<FreeChangeFn>(g_base + kFreeChangeRva)(change);
            ++added;
        }
        if (*reinterpret_cast<const uint32_t*>(tx + kTxChangesOff))
            reinterpret_cast<CommitFn>(g_base + kCommitRva)(p.query, &transaction, &tx);
        else
            (*reinterpret_cast<DeleteTransactionFn**>(tx))[3](tx, 1);
        *kept = added;
        *refused = missed;
        return transaction != none ? 0 : 3;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}
}  // namespace

int addItems(const Ped& who, const uint32_t* items, int count, int* kept, int* refused, bool quiet) {
    int k = 0, r = 0;
    if (kept) *kept = 0;
    if (refused) *refused = 0;
    if (g_faulted || !check()) return -1;
    Purse p;
    if (!guardedPurse(who, &p)) {
        g_faulted = true;
        util::log("purchase: finding the inventory faulted: off for this session");
        return -1;
    }
    if (!p.query || !readable(p.query, 8)) return -2;
    const int res = guardedAdd(p, items, count, &k, &r, quiet ? kQuietReason : kReason);
    if (res == 4) {
        g_faulted = true;
        util::log("purchase: the transaction faulted: off for this session");
    }
    if (kept) *kept = k;
    if (refused) *refused = r;
    util::log("purchase: %d item(s): %d booked, %d with no slot: %s", count, k, r,
              res == 0 ? "committed" : res == 1 ? "inventory not ready" : res == 2 ? "no transaction" : res == 3 ? "not committed" : "fault");
    return res;
}

// ---- A piece taken out again by its record (2.0.0, the studio) ---------------------------------------------------------------
// game+114A4C0(inventory, uint32* change id, id*, amount, reason) looks the record up and commits the change, as the game's own swap
// does; the id is the engine's kind, made from a script's by game+10FF7B0. The inventory's lock is held around it, as the game does.
namespace {
constexpr uint64_t kManager = 0x0A922BD8, kMutex = 0x0AAD44E0, kLock = 0x00004B40, kUnlock = 0x04D9DAB0;
constexpr uint64_t kFindInventory = 0x00B44D50, kThread = 0x055DB994, kTakeOut = 0x0114A4C0, kIdOf = 0x010FF7B0;
// Why it goes: "USED", as the game's own swap says, has the game tell the player about every one ("i also get spammed messages of clothes
// removed from my inventory", 28 Dec). "DEFAULT" is the one a booking goes in with, and those come without a message. If the game doesn't
// take a piece out for that, the old one.
constexpr uint32_t kTakeReason = 0x518E5C1Cu, kTakeQuietly = kQuietReason;
const Sig kTakeSigs[] = {
    {uint32_t(kFindInventory), {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0xB1, 0x00, 0x78}},
    {uint32_t(kThread), {0x45, 0x33, 0xC0, 0x33, 0xC9, 0x41, 0x8D, 0x50, 0x02, 0xE9, 0x52, 0x1B}},
    {uint32_t(kTakeOut), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCF}},
    {uint32_t(kIdOf), {0x44, 0x8B, 0x01, 0x48, 0x89, 0xD0, 0x8B, 0x51, 0x04, 0x44, 0x8B, 0x49}},
    {0x04AA146A, {0x48, 0x8B, 0x0D, 0x67, 0x17, 0xE8, 0x05, 0xE8, 0xDA, 0x38, 0x0A, 0xFC}},  // where the game itself uses kManager
    {0x03C04879, {0x48, 0x8D, 0x0D, 0x60, 0xFC, 0xEC, 0x06, 0x48, 0x83, 0xC4, 0x30, 0x5E}},  // and kMutex
};
const Sig kLockSigs[] = {
    {uint32_t(kLock), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}},
    {uint32_t(kUnlock), {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00}},
};
int guardedTakeOut(int invId, const uint64_t guid[2], uint32_t reason) {
    __try {
        void* const mutex = reinterpret_cast<void*>(g_base + kMutex);
        reinterpret_cast<void (*)(void*)>(g_base + kLock)(mutex);
        int r = -1;
        __try {
            void* const manager = *reinterpret_cast<void* const*>(g_base + kManager);
            void* const inventory = manager ? reinterpret_cast<void* (*)(void*, int)>(g_base + kFindInventory)(manager, invId) : nullptr;
            if (inventory) {
                alignas(16) uint64_t of[2] = {guid[0], guid[1]}, id[2] = {};
                reinterpret_cast<void (*)(const void*, void*)>(g_base + kIdOf)(of, id);
                reinterpret_cast<void (*)()>(g_base + kThread)();
                const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
                uint32_t change = none;
                reinterpret_cast<void (*)(void*, uint32_t*, const void*, int64_t, uint32_t)>(g_base + kTakeOut)(inventory, &change, id, 1, reason);
                r = change == none ? 1 : 0;
            }
        } __finally {
            reinterpret_cast<void (*)(void*)>(g_base + kUnlock)(mutex);
        }
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}
}  // namespace
bool removes() {
    static int s_ok = 0;
    if (s_ok) return s_ok > 0 && !g_faulted;
    if (!check()) return false;
    s_ok = -1;
    for (const Sig& s : kTakeSigs)
        if (!gameimage::same(s.rva, s.b, 12)) return util::log("purchase: taking out is off: the bytes at RVA %08X don't match", s.rva), false;
    for (const Sig& s : kLockSigs) {
        uint8_t now[12] = {};
        if (gameimage::same(s.rva, s.b, 12)) continue;
        if (peek(g_base + s.rva, now, 12) && (now[0] == 0xE9 || (now[0] == 0xFF && now[1] == 0x25))) continue;  // the runner's own, faster lock
        return util::log("purchase: taking out is off: the bytes at RVA %08X don't match", s.rva), false;
    }
    s_ok = 1;
    return true;
}
int removeItemAt(const Ped& who, uint32_t item, const uint64_t guid[2], bool loud) {
    if (!removes()) return -1;
    const int inv = wardrobe::inventoryOf(who);
    if (inv == 0 || inv == -1) return -2;
    static bool s_loud = false;  // the quiet way didn't work here
    if (loud && !s_loud) s_loud = true, util::log("purchase: %08X is still there: taken out the way the game says so from now on", item);
    int r = guardedTakeOut(inv, guid, s_loud ? kTakeReason : kTakeQuietly);
    if (r == 1 && !s_loud) s_loud = true, util::log("purchase: %08X taken out quietly: refused: with the game's message from now on", item), r = guardedTakeOut(inv, guid, kTakeReason);
    if (r == 4) g_faulted = true;
    if (r != 0) util::log("purchase: %08X taken out: %s", item, r == 1 ? "refused" : r == 4 ? "fault: off for this session" : "no inventory");
    return r;
}
#else
// The simulator: no game inventory, but the one a test hands the studio.
#ifdef OBM_TEST
bool removes() { return studio::sim.on; }
int removeItemAt(const Ped&, uint32_t item, const uint64_t guid[2], bool loud) { return studio::sim.loud += loud, studio::sim.on && studio::sim.take ? studio::sim.take(item, guid[0]) : -3; }
#else
bool removes() { return false; }
int removeItemAt(const Ped&, uint32_t, const uint64_t[2], bool) { return -3; }
#endif
int addItems(const Ped&, const uint32_t* items, int count, int* kept, int* refused, bool) {
    if (kept) *kept = 0;
    if (refused) *refused = 0;
#ifdef OBM_TEST
    if (studio::sim.on && studio::sim.add) {
        for (int i = 0; i < count; ++i) {
            const bool ok = studio::sim.add(items[i]) == 0;
            if (kept) *kept += ok;
            if (refused) *refused += !ok;
        }
        return 0;
    }
#endif
    (void)items, (void)count;
    return -3;
}
#endif

}  // namespace wallet
