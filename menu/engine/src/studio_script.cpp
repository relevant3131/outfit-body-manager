// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own wardrobe screen, started where you stand.
//
// Credits: the way in is from the engine this menu is built on (MIT licence, see menu/engine/LICENSE): its pull requests #206
// by Solilord and #446 by D-E-N-U found the story script's wardrobe controller, the call that starts a session, the numbers
// that decide how long its lists may load, and the lock small pastimes put on it. Carried here with what this menu needs of it.
// Where the script keeps the copy a screen dresses is known from Leonida Outfitters by SirReborn (asked, and fine with it); the code here is
// our own.
//
// Game build 1.0.2.1 only: the types are looked up by their hashes, the routine's first bytes and the numbers in the script
// are checked before anything is touched, the call is under SEH, and after one that didn't come back as it should there is none
// until the game is started again.
#include "studio.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <array>
#include <cstring>
#include <intrin.h>

namespace studio {
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint64_t kTypeMask = 0x00FFFFFFFFFFFFFFull;
constexpr uint32_t kShared = 0x08D17348, kSharedStory = 0xC3607FD5;
constexpr uint32_t kScriptCall = 0x3DE1F10;
constexpr uint8_t kCallBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x89, 0xCE};
constexpr uint32_t kStart = 0x167C57, kPrepare = 0x65CCB5;      // functions of the shared script
constexpr uintptr_t kProvider = 0x128, kScreen = 0x68, kSession = 0x130;  // of the controller
constexpr uint32_t kCtlIndex = 0x1BFF;
constexpr uint64_t kCtlHash = 0x3EDA3A7ABD0045D0ull;

bool readTo(uintptr_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) && got == n;
}
template <typename T> T rd(uintptr_t at) {
    T v{};
    if (!readTo(at, &v, sizeof v)) return T{};
    return v;
}
uintptr_t image() { return reinterpret_cast<uintptr_t>(getGameBase()); }

struct Story { uintptr_t thread = 0, shared = 0, root = 0; };
struct FunctionRef { uint32_t offset, padding; uintptr_t program; };
bool g_uncertain = false;  // a call didn't come back as it should: none any more until the game is restarted

uintptr_t importProgram(uintptr_t root, uint32_t name) {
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
Story story() {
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
uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash) {
    if (!program) return 0;
    const auto table = rd<uintptr_t>(program + 0x30);
    if (!table || rd<uint32_t>(program + 0x28) <= index) return 0;
    const auto type = table + 0x88ull * index;
    return rd<uint64_t>(type + 0x10) == hash && rd<uint32_t>(type + 0x1C) == index && rd<uintptr_t>(type + 0x50) == program ? type : 0;
}
bool isOfType(uintptr_t object, uintptr_t type) { return object && type && (rd<uint64_t>(object) & kTypeMask) == type; }
uintptr_t allocation(uintptr_t ptr) {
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
// The controller of the wardrobe, in the script's two heaps: the one the story keeps, else the only one there is.
struct Found { uintptr_t ctl = 0; bool storys = false; };
Found findController(const Story& s) {
    const auto type = typeRecord(s.shared, kCtlIndex, kCtlHash);
    if (!type) return {};
    const auto ownerType = typeRecord(importProgram(s.root, kSharedStory), 0x41A, 0xE9B5D96A49B84556ull);
    uintptr_t any = 0, storys = 0;
    unsigned anyCount = 0, storyCount = 0, failures = 0;
    const bool whole = walkHeaps([&](uintptr_t t, uintptr_t object) {
        if (t == type) {
            ++anyCount, any = object;
        } else if (ownerType && t == ownerType) {
            const auto owned = rd<uintptr_t>(object + 0x88);
            if (isOfType(owned, type)) ++storyCount, storys = owned;
        }
    }, &failures);
    const auto chosen = storyCount == 1 ? storys : anyCount == 1 ? any : 0;
    util::log("studio: the wardrobe's controller: %u found, %u the story's, ready %d%s%s", anyCount, storyCount, chosen && rd<uintptr_t>(chosen + kProvider) ? 1 : 0,
              whole ? "" : ", the search was cut short", failures ? ", some memory couldn't be read" : "");
    if (!whole || failures || storyCount > 1) return {};
    return {chosen, storyCount == 1};
}
// No C++ objects with destructors in here (SEH).
bool callGuarded(uintptr_t thread, FunctionRef* f, uint32_t count, const uint64_t* args, uint32_t returns, uint64_t* result) {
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
bool call(const Story& s, uint32_t offset, const uint64_t* args, uint32_t count, uint32_t returns, uint64_t* result) {
    if (g_uncertain) return false;
    FunctionRef f{offset, 0, s.shared};
    uint64_t none[2] = {};
    const bool ok = callGuarded(s.thread, &f, count, args, returns, result ? result : none);
    if (!ok) {
        g_uncertain = true;
        util::log("studio: the script call %X didn't come back as it should: off until the game is started again", offset);
    }
    return ok;
}

// ---- How long the screen's lists may load. The script gives them 7 s, and a small piece of work a frame: with the shops'
// clothes in them that isn't enough. Three numbers in the script's code, ours while the screen is open.
struct Number { uint32_t at, theirs, ours; };
constexpr Number kNumbers[] = {{0x5A877, 7000, 60000}, {0x6B1BE9, 400, 4000}, {0x5E9E75, 400, 4000}};
uintptr_t g_code = 0;  // the code they were changed in, 0: they're the game's
uint32_t encoded(uint32_t v) {  // a number as the script machine keeps it: each byte times 0x65, then a key
    static const uint8_t key[4] = {0x85, 0x94, 0xA7, 0xB6};
    uint32_t e = 0;
    for (int k = 0; k < 4; ++k) e |= uint32_t(uint8_t(uint8_t(v >> (8 * k)) * 0x65) ^ key[k]) << (8 * k);
    return e;
}
bool codePut(uintptr_t at, uint32_t was, uint32_t now) {
    if (rd<uint32_t>(at) != encoded(was)) return false;
    const uint32_t v = encoded(now);
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 4, PAGE_READWRITE, &old)) return false;
    memcpy(reinterpret_cast<void*>(at), &v, 4);
    VirtualProtect(reinterpret_cast<void*>(at), 4, old, &tmp);
    return true;
}
void numbersBack() {
    if (!g_code) return;
    int left = 0;
    for (const Number& n : kNumbers) left += codePut(g_code + n.at, n.ours, n.theirs) ? 0 : 1;
    g_code = 0;
    util::log("studio: the lists' load limits are the game's own again%s", left ? " (NOT all)" : "");
}
bool numbersOn(uintptr_t shared) {
    static const bool unload = util::onPluginUnload(&numbersBack);
    if (g_code) return true;
    const auto code = unload && shared ? rd<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return false;
    for (const Number& n : kNumbers)
        if (rd<uint32_t>(code + n.at) != encoded(n.theirs)) return util::log("studio: the lists' load limits aren't where they were: left alone"), false;
    g_code = code;
    for (const Number& n : kNumbers)
        if (!codePut(code + n.at, n.theirs, n.ours)) return numbersBack(), false;
    util::log("studio: the lists may load for a minute");
    return true;
}

// ---- The game's own lock. The controller drops a start without a word while something else holds its key: a mission or a load
// (then it stays shut), or one of the small pastimes at home, which has no end while you only stand there. A pastime alone
// doesn't keep the studio out: the start is taken under a key of our own.
constexpr uint64_t kKeyHeld = 0x5BCEDE49ECAADB25ull, kAddLocked = 0xB08642659114809Dull, kDropLocked = 0x98681D8AAD9781C2ull;
constexpr uint32_t kHolders[] = {0x95D37E3Du, 0x4E3759DBu, 0xE7E965D1u, 0xB1F0ADAAu, 0x61C1B6BFu, 0x0C89E461u, 0x3C747756u, 0x92157EA2u};
constexpr uint32_t kProbe = 0x4F424D50u, kOurKey = 0x4F424D4Bu;  // no keys of the game
constexpr uint32_t kConditionIndex = 0x51AF;
constexpr uint64_t kConditionHash = 0xB726B229B2A7A1F3ull;
uintptr_t g_condition = 0;
uint32_t g_conditionWas = 0;
bool held(uint32_t key) { return vh::invoke<BOOL>(kKeyHeld, key) != 0; }
bool heldForGood() {
    for (const uint32_t h : kHolders) vh::invoke<void>(kAddLocked, h, kProbe, 0);
    const bool yes = held(kProbe);
    for (const uint32_t h : kHolders) vh::invoke<void>(kDropLocked, h, kProbe);
    return yes;
}
bool setKey(uintptr_t condition, uint32_t key) {
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(condition + 0x10), &key, sizeof key, nullptr) != 0;
}
uintptr_t conditionOf(const Story& s, uintptr_t ctl) {
    const auto type = typeRecord(s.shared, kConditionIndex, kConditionHash);
    const auto list = rd<uintptr_t>(rd<uintptr_t>(ctl + 0x10) + 8), items = rd<uintptr_t>(list + 8);
    if (!type || !list || !items) return 0;
    for (int o = 8; o < 0x100; o += 8)
        if (const auto c = rd<uintptr_t>(items + o); c > 0x10000 && !(c & 7) && isOfType(c, type)) return c;
    return 0;
}
void lockBack() {
    if (!g_condition) return;
    if (const Story s = story(); isOfType(g_condition, typeRecord(s.shared, kConditionIndex, kConditionHash)) && rd<uint32_t>(g_condition + 0x10) == kOurKey)
        setKey(g_condition, g_conditionWas);
    g_condition = 0;
}

uintptr_t g_ctl = 0;  // the controller of the visit
double g_askedAt = -1e9;
double g_findAt = 0;
// The script's heap moves things: when the controller isn't where it was it's looked for again, and now and then while it seems
// to be there, since what's left of a moved one still looks like it.
bool ctlThere() {
    if (!g_ctl) return false;
    const Story s = story();
    if (!s.shared) return false;
    const bool there = isOfType(g_ctl, typeRecord(s.shared, kCtlIndex, kCtlHash));
    const double now = util::now();
    if (now < g_findAt) return there;
    g_findAt = now + (there ? 20.0 : 1.0);
    const Found f = findController(s);
    if (!f.ctl) return there;
    if (f.ctl != g_ctl) util::log("studio: the wardrobe's controller moved in the script's memory"), g_ctl = f.ctl;
    return true;
}

// ---- The copy of the lead the screen dresses. The script keeps a small object for every copy of a person it makes for a screen, with the
// copy's own handle in it. The type's number isn't the same in every script, so it's looked for by its name. (Asking for every ped in the
// world would do too, but that ends the game under VISE's bridge: see worldLine in menu/src/cost.cpp.)
constexpr uint64_t kBodyHash = 0x79607531A2CA289Cull;
constexpr uintptr_t kBodyPed = 0x50;
uintptr_t g_bodyType = 0, g_bodyProgram = 0;
uintptr_t bodyType(const Story& s) {
    if (g_bodyProgram == s.shared && s.shared && (!g_bodyType || rd<uint64_t>(g_bodyType + 0x10) == kBodyHash)) return g_bodyType;
    g_bodyProgram = s.shared, g_bodyType = 0;
    const auto table = s.shared ? rd<uintptr_t>(s.shared + 0x30) : 0;
    const auto count = s.shared ? rd<uint32_t>(s.shared + 0x28) : 0;
    if (!table || count > 0x20000) return 0;
    std::vector<uint8_t> all(size_t(count) * 0x88);
    if (all.empty() || !readTo(table, all.data(), all.size())) return 0;
    for (uint32_t i = 0; i < count && !g_bodyType; ++i) {
        uint64_t hash = 0;
        memcpy(&hash, all.data() + size_t(i) * 0x88 + 0x10, 8);
        if (hash == kBodyHash) g_bodyType = typeRecord(s.shared, i, kBodyHash);
    }
    util::log("studio: the script's kind for the screen's copy %s", g_bodyType ? "is there" : "wasn't found: the peds near you are looked through instead");
    return g_bodyType;
}
std::vector<uintptr_t> g_bodies;  // where such objects were at the last look
}  // namespace

bool scriptReady(std::string* why) {
    if (g_uncertain) return *why = "it stopped halfway earlier: start the game again first", false;
    if (!getGameBase() || !gameimage::same(kScriptCall, kCallBytes, sizeof kCallBytes)) return *why = "this copy of the game isn't one it knows", false;
    if (!story().shared) return *why = "the story isn't running yet", false;
    return true;
}
Open screenOpen(const Ped& me, bool male, std::string* why) {
    if (!scriptReady(why)) return Open::Unsupported;
    const Story s = story();
    Found f = findController(s);
    if (!f.ctl) return *why = "the game's wardrobe isn't ready", Open::NotReady;
    if (rd<uintptr_t>(f.ctl + kScreen) || rd<uintptr_t>(f.ctl + kSession)) return *why = "the game's wardrobe is open already", Open::Busy;
    static const bool unload = util::onPluginUnload(&lockBack);
    (void)unload;
    lockBack();
    const auto condition = conditionOf(s, f.ctl);
    const uint32_t key = condition ? rd<uint32_t>(condition + 0x10) : 0;
    const bool locked = key && held(key);
    if (locked && heldForGood()) return *why = "the game keeps its wardrobe shut right now (a mission or a scene)", Open::Busy;
    if (!rd<uintptr_t>(f.ctl + kProvider)) {
        if (!f.storys) return *why = "the game's wardrobe isn't ready", Open::NotReady;
        const uint64_t args[] = {f.ctl, 1};
        uint64_t ready = 0;
        if (!call(s, kPrepare, args, 2, 1, &ready)) return *why = "the game's script didn't answer: start the game again before another try", Open::Failed;
        util::log("studio: the wardrobe's provider made ready: %d", ready ? 1 : 0);
        f = findController(s);  // making it ready can move things in the script's heap
        if (!ready || !f.storys || !rd<uintptr_t>(f.ctl + kProvider)) return *why = "the game's wardrobe isn't ready", Open::NotReady;
    }
    // It wants the floor, not the middle of the body
    Vector3 at = game::coords(me);
    const float heading = game::heading(me);
    at.z -= 1.027f;
    if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z) || !std::isfinite(heading)) return *why = "where you stand can't be read", Open::NotReady;
    const float location[5] = {at.x, at.y, at.z, at.x, heading};
    uint32_t payload[12] = {0, 0, 0, 0, 0, 0x52, male ? kJason : kLucia, 0xA5B6815E, 0x2E2FE61D, 0x402D9168, 0xBEB3B646, 0};
    memcpy(payload, location, sizeof location);
    uint64_t args[9] = {f.ctl, 2};
    memcpy(args + 2, payload, sizeof payload);  // the last one stays 0
    numbersOn(s.shared);
    if (locked && condition && !held(kOurKey)) {
        g_conditionWas = key;
        if (setKey(condition, kOurKey)) g_condition = condition, util::log("studio: a pastime of the game's holds the wardrobe: started past it");
    }
    g_ctl = f.ctl;
    g_askedAt = util::now();
    g_findAt = g_askedAt + 5.0;
    uint64_t result = 0;
    if (!call(s, kStart, args, 9, 1, &result)) {
        scriptBack();
        return *why = "the game's script didn't answer: start the game again before another try", Open::Failed;
    }
    return Open::Started;
}
bool screenOn() { return ctlThere() && (rd<uintptr_t>(g_ctl + kScreen) || rd<uintptr_t>(g_ctl + kSession)); }
bool screenShown() { return ctlThere() && rd<uintptr_t>(g_ctl + kScreen) != 0; }
bool screenWaits() {
    if (!ctlThere()) return false;
    const bool asked = (rd<uint32_t>(g_ctl + 0x20) & 1) != 0;
    if (!asked) lockBack();  // taken or dropped: the condition has its own key again
    return asked || util::now() - g_askedAt < 1.0;
}
void scriptBack() {
    lockBack();
    numbersBack();
    g_ctl = 0;
    g_bodies.clear();
}
std::vector<Ped> screenCopies(bool look) {
    std::vector<Ped> out;
    const auto type = bodyType(story());
    if (!type) return g_bodies.clear(), out;
    if (look) {
        const double from = util::now();
        unsigned failures = 0;
        g_bodies.clear();
        const bool whole = walkHeaps([&](uintptr_t t, uintptr_t object) { if (t == type && g_bodies.size() < 256) g_bodies.push_back(object); }, &failures);
        static int said = 0;
        if (said < 3) ++said, util::log("studio: %zu of the script's copies of people looked up in %.1f ms%s%s", g_bodies.size(), (util::now() - from) * 1000.0, whole ? "" : ", cut short",
                                        failures ? ", some memory couldn't be read" : "");
    }
    for (const auto o : g_bodies) {
        if (!isOfType(o, type)) continue;
        Ped p{};
        p.a = rd<uint64_t>(o + kBodyPed), p.b = rd<uint64_t>(o + kBodyPed + 8);
        if (!(p == Ped{}) && std::find(out.begin(), out.end(), p) == out.end() && game::exists(p)) out.push_back(p);
    }
    return out;
}
}  // namespace studio
#elif defined(OBM_TEST)
namespace studio {
Sim sim;
bool scriptReady(std::string* why) { return sim.on || (*why = "this copy of the game isn't one it knows", false); }
Open screenOpen(const Ped&, bool, std::string*) {
    ++sim.opens;
    sim.openedAt = sim.opens <= sim.drops ? -1 : util::now() + 1.0;
    return Open::Started;
}
bool screenShown() { return sim.openedAt >= 0 && util::now() >= sim.openedAt && util::now() < sim.openedAt + sim.openFor; }
bool screenOn() { return screenShown(); }
bool screenWaits() { return sim.openedAt >= 0 && util::now() < sim.openedAt; }
void scriptBack() { sim.openedAt = -1; }
std::vector<Ped> screenCopies(bool look) {
    static std::vector<Ped> last;
    if (look) ++sim.looks, last = sim.copies ? sim.copies() : std::vector<Ped>{};
    std::vector<Ped> out;
    for (const Ped& p : last) if (game::exists(p)) out.push_back(p);
    return out;
}
}  // namespace studio
#else
namespace studio {
bool scriptReady(std::string* why) { return *why = "this copy of the game isn't one it knows", false; }
Open screenOpen(const Ped&, bool, std::string*) { return Open::Unsupported; }
bool screenOn() { return false; }
bool screenShown() { return false; }
bool screenWaits() { return false; }
void scriptBack() {}
std::vector<Ped> screenCopies(bool) { return {}; }
}  // namespace studio
#endif
