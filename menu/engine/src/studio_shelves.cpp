// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: what's on the shelves of the game's wardrobe screen.
//
// The screen walks fixed lists of pieces and shows the ones the character owns. During a visit a shop piece that isn't owned
// counts as owned: the screen asks for its record in the inventory and gets a stand-in that carries the piece, and reading that
// gives the record of an owned piece that isn't worn. Only when it's put on is it really booked, without a price or a message
// (purchase.cpp), and from then on the stand-in leads to the real record. When the visit ends the game's own answers are back.
//
// Credits: the shelves' layout, the stand-ins and how "put it on" is told from "look at it" are from the engine this menu is
// built on (MIT licence, see menu/engine/LICENSE), its pull request #446 by D-E-N-U; so are the script commands that are answered
// for. Carried here with what this menu needs of it.
//
// Game build 1.0.2.1 only. The commands are taken over at the very start of a visit, before anything else is done, and on top of
// another mod's own change when there is one (studio_hooks.h). When that can't be, the visit doesn't start.
#include "studio.h"
#include "studio_hooks.h"

#include <algorithm>
#include <map>

namespace studio {
std::vector<int> shelfOf(const std::vector<std::vector<uint32_t>>& shelves, const std::vector<kitread::Piece>& npcs, const std::function<int(uint32_t)>& kindOf, int last) {
    std::map<uint32_t, int> at;
    for (size_t s = 0; s < shelves.size(); ++s) for (const uint32_t id : shelves[s]) at.emplace(id, int(s));
    std::vector<int> v;
    v.reserve(npcs.size());
    for (const kitread::Piece& p : npcs) {
        auto x = at.find(p.twin);
        if (x == at.end()) x = at.emplace(p.twin, kindOf(p.twin)).first;
        v.push_back(x->second >= 0 ? x->second : last);
    }
    return v;
}
}  // namespace studio

#if defined(_WIN32) && defined(_MSC_VER)
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <malloc.h>

namespace studio {
namespace {
constexpr uintptr_t kShopCatalogue = 0xABB8E50;
constexpr uint32_t kMenuJason = 0x584369CB, kMenuLucia = 0xD1F7F979;
constexpr uint16_t kMostItems = 8192;
bool memGet(uintptr_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) && got == n;
}
bool memPut(uintptr_t at, const void* from, size_t n) { return at >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, n, nullptr) != 0; }
template <typename T> bool get(uintptr_t at, T& v) { return memGet(at, &v, sizeof v); }

// The catalogue: +0x10 its menus (0x28 bytes each: id, +8 nodes, +0x10 how many), +0x18 how many. A node: +0 key, +0x18 / +0x20 its
// nodes, +0x28 / +0x30 its items (0x18 bytes each, the piece first).
using Entry = std::array<uint32_t, 6>;
struct Shelf { uintptr_t node = 0; uint32_t key = 0; std::vector<Entry> items; };
bool walk(uintptr_t node, int depth, std::vector<Shelf>& out) {
    uintptr_t kids = 0, items = 0;
    uint16_t nk = 0, ni = 0;
    if (depth > 8 || out.size() > 4096 || !get(node + 0x18, kids) || !get(node + 0x20, nk) || !get(node + 0x28, items) || !get(node + 0x30, ni) || nk > 512 ||
        ni > kMostItems)
        return false;
    if (ni) {
        Shelf s;
        s.node = node;
        s.items.resize(ni);
        if (!get(node, s.key) || !memGet(items, s.items.data(), ni * sizeof(Entry))) return false;
        out.push_back(std::move(s));
    }
    for (int i = 0; i < nk; ++i) {
        uintptr_t kid = 0;
        if (!get(kids + 8ull * i, kid) || !walk(kid, depth + 1, out)) return false;
    }
    return true;
}
bool readShelves(bool male, std::vector<Shelf>& out) {
    out.clear();
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    uintptr_t cat = 0, menus = 0;
    uint16_t n = 0;
    if (!base || !get(base + kShopCatalogue, cat) || !get(cat + 0x10, menus) || !get(cat + 0x18, n) || n > 256) return false;
    for (int i = 0; i < n; ++i) {
        const uintptr_t menu = menus + 0x28ull * i;
        uint32_t id = 0;
        uintptr_t nodes = 0;
        uint16_t count = 0;
        if (!get(menu, id)) return false;
        if (id != (male ? kMenuJason : kMenuLucia)) continue;
        if (!get(menu + 8, nodes) || !get(menu + 0x10, count) || count > 256) return false;
        for (int k = 0; k < count; ++k) {
            uintptr_t node = 0;
            if (!get(nodes + 8ull * k, node) || !walk(node, 0, out)) return false;
        }
        return !out.empty();
    }
    return false;
}
struct Changed { uintptr_t node = 0, list = 0, ours = 0; uint32_t count = 0; };  // a longer list of ours in a shelf, and what was there
std::vector<Changed> g_changed;

struct Call { uint64_t* args; uint64_t* out; };
using Handler = void (*)(void*);

// ---- The answers of a visit --------------------------------------------------------------------------------------------------
constexpr uint64_t kStandIn = 0x534F4C4100000000ull, kStandInHi = 0x4345535400000000ull;  // no record of the game's looks like that
constexpr uint32_t kMaskSlot = 0x31EF8D0C;
std::vector<uint32_t> g_offered, g_shut;    // sorted; set before the hooks go in, not changed while they're in
std::atomic<bool> g_filling{true};          // a shelf being filled asks as if a piece was put on
std::atomic<uint32_t> g_othersAnswer{0};    // times something else said a piece on offer is there already
std::atomic<uint32_t> g_bookedCount{0};
std::atomic<uint32_t> g_bookedItems[512];
uint32_t g_bookedRead = 0;
// Looking at a piece is no pick: it counts only when the button for it was pressed just before. (That a tile is asked for again isn't
// enough: coming back to the same one does it too.) A visit where no press was seen at all, a pad nobody can read, goes without.
std::atomic<double> g_pressedAt{-1e9};
std::atomic<bool> g_pressSeen{false};
std::atomic<uint32_t> g_asksNoPress{0};       // asked to put on, but no button was pressed: not booked
constexpr double kPressed = 1.0;             // s from the press to the game's own question
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool pressed() { return !g_pressSeen || clockNow() - g_pressedAt < kPressed; }
constexpr uint32_t kPuts = 1024;             // what the game's screen put on and took off, the newest last
Put g_puts[kPuts];
std::atomic<uint32_t> g_putCount{0};
alignas(16) Ped g_who{};                     // the player as of this frame: natives can't be called from inside a script's own call
alignas(16) uint64_t g_parent[2] = {};       // the wardrobe a shelf was filled from
Handler g_isUnlocked = nullptr, g_isVisible = nullptr, g_getItem = nullptr, g_equipItem = nullptr, g_guidFromItem = nullptr;
bool offered(uint32_t id) { return std::binary_search(g_offered.begin(), g_offered.end(), id); }

void openAnswer(void* p, Handler original) {
    auto* c = static_cast<Call*>(p);
    const uint32_t id = uint32_t(c->args[0]);
    original(p);
    if (!(c->out[0] & 0xFF) && (offered(id) || std::binary_search(g_shut.begin(), g_shut.end(), id))) c->out[0] = 1;
}
void isUnlockedStub(void* p) { openAnswer(p, g_isUnlocked); }
void isVisibleStub(void* p) { openAnswer(p, g_isVisible); }

uint32_t standIn(const uint64_t* g) { return g && (g[0] & 0xFFFFFFFF00000000ull) == kStandIn && (g[1] & 0xFFFFFFFF00000000ull) == kStandInHi ? uint32_t(g[0]) : 0; }
// Is this question "put it on"? A tile that comes into focus is asked for twice in a row; when it's put on, it's asked for again,
// alone and later. A mask is chosen for the weapon wheel and asked for four times in a row then. About once a second the game asks
// for something that's no piece of the shelf: not counted.
bool wearAsked(uint32_t id, uint32_t slot) {
    static uint32_t last = 0, lastSlot = 0, focus = 0, row = 0;
    static double lastAt = 0, focusAt = 0;
    if (slot != lastSlot && !offered(id)) return false;
    lastSlot = slot;
    const double t = clockNow();
    row = id == last && t - lastAt < 0.03 ? row + 1 : 1;
    const bool wear = slot == kMaskSlot ? row == 3 : id == focus && t - lastAt > 0.03 && t - focusAt > 0.03;
    if (id == last && t - lastAt < 0.03) focus = id, focusAt = t;
    last = id;
    lastAt = t;
    return wear;
}
void guidFromItemStub(void* p) {
    auto* c = static_cast<Call*>(p);
    const uint64_t* parent = reinterpret_cast<const uint64_t*>(c->args[1]);
    const uint32_t id = uint32_t(c->args[2]), slot = uint32_t(c->args[3]);
    uint64_t* to = reinterpret_cast<uint64_t*>(c->args[4]);
    const bool wear = wearAsked(id, slot) && !g_filling;
    g_guidFromItem(p);
    if (c->out[0] & 0xFF) {
        if (offered(id)) g_othersAnswer.fetch_add(1);
        return;
    }
    if (!parent || !to || !offered(id)) return;
    if (wear && !pressed()) g_asksNoPress.fetch_add(1);
    if (wear && pressed() && g_bookedCount.load() < 500) {
        // Known as ours before it's asked for: a piece the ledger doesn't know of would stay
        g_bookedItems[g_bookedCount.load()].store(id);
        g_bookedCount.fetch_add(1);
        wallet::addItems(g_who, &id, 1, nullptr, nullptr, true);
        g_guidFromItem(p);
        if (c->out[0] & 0xFF) return;
    }
    g_parent[0] = parent[0];
    g_parent[1] = parent[1];
    to[0] = kStandIn | id;
    to[1] = kStandInHi | slot;
    c->out[0] = 1;
}
bool realGuid(uint64_t inv, const uint64_t* g, uint64_t* real) {  // the record behind a stand-in; false: not booked (yet)
    alignas(16) uint64_t parent[4] = {g_parent[0], g_parent[1], 0, 0};
    alignas(16) uint64_t got[4] = {};
    uint64_t args[8] = {inv, reinterpret_cast<uint64_t>(parent), uint32_t(g[0]), uint32_t(g[1]), reinterpret_cast<uint64_t>(got)};
    uint64_t out[4] = {};
    // as the game's own calls are laid out, with room behind it: another mod's code may be asked before the game's
    struct { uint64_t* args; uint64_t* out; int32_t count, results; uint64_t none[6]; } ctx{args, out, 5, 1, {}};
    g_guidFromItem(&ctx);
    real[0] = got[0];
    real[1] = got[1];
    return (out[0] & 0xFF) != 0;
}
void getItemStub(void* p) {
    auto* c = static_cast<Call*>(p);
    const uint64_t asked = c->args[1];
    const uint64_t* g = reinterpret_cast<const uint64_t*>(asked);
    const uint32_t id = standIn(g);
    if (!id) return g_getItem(p);
    alignas(16) uint64_t real[4] = {};
    if (realGuid(c->args[0], g, real)) {
        c->args[1] = reinterpret_cast<uint64_t>(real);
        g_getItem(p);
        c->args[1] = asked;
        return;
    }
    uint8_t* o = reinterpret_cast<uint8_t*>(c->args[2]);
    if (o) {  // the record of an owned piece that isn't worn
        const uint32_t slot = uint32_t(g[1]), one = 1, none = 0;
        const uint64_t self[2] = {g[0], g[1]};
        memcpy(o, self, 16);
        memcpy(o + 0x10, &id, 4);
        memcpy(o + 0x14, g_parent, 16);
        memcpy(o + 0x24, &slot, 4);
        memcpy(o + 0x28, &none, 4);
        memcpy(o + 0x30, &one, 4);
        memcpy(o + 0x38, &none, 4);
    }
    c->out[0] = o != nullptr;
}
void equipItemStub(void* p) {
    auto* c = static_cast<Call*>(p);
    const uint64_t asked = c->args[1];
    alignas(16) uint64_t real[4] = {};
    const uint64_t* g = reinterpret_cast<const uint64_t*>(asked);
    const bool booked = standIn(g) && realGuid(c->args[0], g, real);
    if (booked) c->args[1] = reinterpret_cast<uint64_t>(real);
    if (g) {
        const uint32_t at = g_putCount.load();
        const uint64_t* const is = booked ? real : g;
        g_puts[at % kPuts] = {{is[0], is[1]}, (c->args[2] & 0xFF) != 0, pressed(), standIn(g) && !booked};
        g_putCount.store(at + 1);
    }
    g_equipItem(p);
    c->args[1] = asked;
}
// The record first, then what can hand out a stand-in: a stand-in is never out while nothing answers for it. Off the other way.
gatehook::Hook g_hooks[] = {
    {0x3E8A4B0, getItemStub, &g_getItem, "the inventory's record"},
    {0x3E89DC0, equipItemStub, &g_equipItem, "putting a piece on"},
    {0x44CB870, isUnlockedStub, &g_isUnlocked, "is it unlocked"},
    {0x44CB930, isVisibleStub, &g_isVisible, "is it shown"},
    {0x3E8A200, guidFromItemStub, &g_guidFromItem, "a piece's record id"},
};
constexpr int kHooks = int(sizeof(g_hooks) / sizeof(g_hooks[0]));
bool g_answering = false;
int g_putAgain = 0;
void answers(bool yes) {
    g_answering = yes;
    if (yes) for (int i = 0; i < kHooks; ++i) gatehook::on(g_hooks[i], true);
    else for (int i = kHooks - 1; i >= 0; --i) gatehook::on(g_hooks[i], false);
}
void hooksOut() {
    answers(false);
    for (int i = kHooks - 1; i >= 0; --i) gatehook::takeOut(g_hooks[i]);
}
}  // namespace

bool shelvesTakeOver(std::string* why) {
    static const bool unload = util::onPluginUnload(&hooksOut);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    const auto base = reinterpret_cast<uint64_t>(getGameBase());
    g_answering = false, g_putAgain = 0;
    bool all = true;
    for (gatehook::Hook& h : g_hooks) {  // every one is looked at and logged, not only up to the first that can't be
        std::string w;
        if (!gatehook::put(h, base, &w)) all = false, *why = why->empty() ? w : *why;
    }
    if (!all) hooksOut();
    return all;
}
bool shelvesReady(std::string* why) {
    std::vector<Shelf> s;
    if (!readShelves(true, s) || !readShelves(false, s)) return *why = "the game's list of clothes can't be read", false;
    return true;
}
bool shelvesRead(bool male, std::vector<std::vector<uint32_t>>* out) {
    std::vector<Shelf> s;
    if (!readShelves(male, s)) return false;
    out->clear();
    for (const Shelf& x : s) {
        std::vector<uint32_t> ids;
        for (const Entry& e : x.items) ids.push_back(e[0]);
        out->push_back(std::move(ids));
    }
    return true;
}
int shelvesFill(bool male, const std::vector<wardrobe::StudioItem>& more, const std::vector<kitread::Piece>& npcs) {
    std::vector<Shelf> shelves;
    if ((more.empty() && npcs.empty()) || !g_changed.empty() || !readShelves(male, shelves)) return 0;
    static const bool unload = util::onPluginUnload(&shelvesBack);
    if (!unload) return 0;  // nothing would put them back before a reload
    std::map<std::string, size_t> kindShelf;
    std::map<std::string, int> kindMost;
    std::map<std::pair<uint16_t, uint16_t>, size_t> nameShelf;
    std::set<uint32_t> listed;
    for (size_t s = 0; s < shelves.size(); ++s) {
        std::map<std::string, int> kinds;
        for (const Entry& e : shelves[s].items) {
            listed.insert(e[0]);
            wardrobe::StudioItem it;
            if (!wardrobe::studioItem(e[0], &it)) continue;
            ++kinds[it.kind];
            nameShelf.emplace(std::make_pair(it.cat, it.name), s);
        }
        for (const auto& [k, n] : kinds)
            if (n > kindMost[k]) kindMost[k] = n, kindShelf[k] = s;
    }
    // kinds with no shelf of their own: a short one, so they're found
    static const struct { const char* kind; uint32_t shelf; } kPlace[] = {{"Helmets", 0xE1D25163}, {"Body Armor", 0x88600F15}, {"Body Armor", 0xDC7148AC},
                                                                          {"Bags", 0x88600F15}, {"Bags", 0xDC7148AC}, {"Gloves", 0x782BEA8C}};
    for (const auto& p : kPlace)
        for (size_t s = 0; s < shelves.size() && !kindShelf.count(p.kind); ++s)
            if (shelves[s].key == p.shelf) kindShelf[p.kind] = s;
    const size_t last = kindShelf.count("Necklaces & Chains") ? kindShelf["Necklaces & Chains"] : 0;
    std::map<size_t, std::vector<uint32_t>> add;
    std::map<std::string, int> odd;
    int found = 0;
    for (const wardrobe::StudioItem& it : more) {
        if (listed.count(it.id)) continue;
        const auto byName = nameShelf.find({it.cat, it.name});
        const auto byKind = kindShelf.find(it.kind);
        found += it.found;
        if (byName == nameShelf.end() && byKind == kindShelf.end()) ++odd[it.kind];
        add[byName != nameShelf.end() ? byName->second : byKind != kindShelf.end() ? byKind->second : last].push_back(it.id);
        listed.insert(it.id);
    }
    const size_t own = listed.size();
    {   // the clothes no shop has, after those
        std::vector<std::vector<uint32_t>> ids;
        for (const Shelf& s : shelves) {
            ids.emplace_back();
            for (const Entry& e : s.items) ids.back().push_back(e[0]);
        }
        const std::vector<int> at = shelfOf(ids, npcs, [&](uint32_t twin) {
            wardrobe::StudioItem it;
            if (!wardrobe::studioItem(twin, &it)) return -1;
            const auto byKind = kindShelf.find(it.kind);
            return byKind == kindShelf.end() ? -1 : int(byKind->second);
        }, int(last));
        for (size_t i = 0; i < npcs.size(); ++i) if (at[i] >= 0 && listed.insert(npcs[i].item).second) add[size_t(at[i])].push_back(npcs[i].item);
    }
    std::string odds;
    for (const auto& [k, n] : odd) odds += util::fmt("%s%s %d", odds.empty() ? "" : ", ", k.c_str(), n);
    if (!odds.empty()) util::log("studio: no shelf of their kind, on the one with the necklaces: %s", odds.c_str());
    int put = 0, over = 0;
    size_t most = 0;
    for (const auto& [s, ids] : add) {
        std::vector<Entry> list = shelves[s].items;
        for (const uint32_t id : ids) {
            if (list.size() >= kMostItems) { ++over; continue; }
            Entry e = list.front();
            e[0] = id;
            list.push_back(e);
        }
        most = std::max(most, list.size());
        void* own = _aligned_malloc(list.size() * sizeof(Entry), 16);  // never freed: the game may read it as long as it runs
        if (!own) break;
        memcpy(own, list.data(), list.size() * sizeof(Entry));
        Changed c;
        c.node = shelves[s].node;
        c.ours = reinterpret_cast<uintptr_t>(own);
        if (!get(c.node + 0x28, c.list) || !get(c.node + 0x30, c.count)) break;
        const uint16_t n[2] = {uint16_t(list.size()), uint16_t(list.size())};
        g_changed.push_back(c);  // the longer list first, then its length
        if (memPut(c.node + 0x28, &own, sizeof own) && memPut(c.node + 0x30, n, sizeof n)) put += int(list.size() - shelves[s].items.size());
    }
    util::log("studio: %d pieces no shelf had put on %zu shelves (%d of them found or never sold, %zu no shop has); the longest has %zu; %d didn't fit", put, add.size(), found, listed.size() - own, most, over);
    return put;
}
void shelvesBack() {
    if (g_changed.empty()) return;
    int left = 0;
    for (const Changed& c : g_changed) {  // its length first, then the shorter list
        uintptr_t now = 0;
        if (!get(c.node + 0x28, now) || now != c.ours) { ++left; continue; }  // the game read its catalogue again
        if (!memPut(c.node + 0x30, &c.count, sizeof c.count) || !memPut(c.node + 0x28, &c.list, sizeof c.list)) ++left;
    }
    util::log("studio: %zu shelves are the game's own again%s", g_changed.size(), left ? util::fmt(" (%d of them it had made anew itself)", left).c_str() : "");
    g_changed.clear();
}
bool shelvesOpen(const Ped& me, const std::vector<uint32_t>& pieces, const std::vector<uint32_t>& shut, std::string* why) {
    answers(false);
    g_who = me;
    g_filling = true;
    g_offered = pieces;
    g_shut = shut;
    std::sort(g_offered.begin(), g_offered.end());
    std::sort(g_shut.begin(), g_shut.end());
    g_bookedCount = 0;
    g_bookedRead = 0;
    g_othersAnswer = 0;
    g_asksNoPress = 0;
    g_putCount = 0, g_pressSeen = false, g_pressedAt = -1e9;
    for (gatehook::Hook& h : g_hooks)
        if (!gatehook::still(h)) return hooksOut(), *why = "another mod changed the game's code meanwhile", false;
    answers(true);
    util::log("studio: %zu pieces on offer, %zu owned ones the game hides shown too", g_offered.size(), g_shut.size());
    return true;
}
void shelvesFrame(const Ped& me, bool filling) {
    g_who = me;
    g_filling = filling;
    static double next = 0;
    if (!g_answering || util::now() < next) return;
    next = util::now() + 0.5;
    for (gatehook::Hook& h : g_hooks) {  // another mod put its own back over ours: in front of it again, a few times at most
        if (gatehook::still(h) || g_putAgain >= 5) continue;
        std::string w;
        const bool ok = gatehook::put(h, reinterpret_cast<uint64_t>(getGameBase()), &w);
        if (ok) gatehook::on(h, true);
        ++g_putAgain;
        util::log("studio: %s was taken from us meanwhile: %s", h.what, ok ? "taken back" : w.c_str());
    }
}
std::vector<uint32_t> shelvesBooked() {
    std::vector<uint32_t> v;
    for (const uint32_t n = g_bookedCount.load(); g_bookedRead < n && g_bookedRead < 512; ++g_bookedRead) v.push_back(g_bookedItems[g_bookedRead].load());
    return v;
}
void shelvesPress() { g_pressedAt = clockNow(), g_pressSeen = true; }
uint32_t shelvesPutCount() { return g_putCount.load(); }
std::vector<Put> shelvesPuts() {
    std::vector<Put> v;
    const uint32_t n = g_putCount.load();
    for (uint32_t i = n > kPuts ? n - kPuts : 0; i < n; ++i) v.push_back(g_puts[i % kPuts]);
    return v;
}
void shelvesClose() {
    int by = 0, look = 0, none = 0;
    for (const Put& p : shelvesPuts()) by += p.on && p.pressed, look += p.on && !p.pressed, none += p.none;
    util::log("studio: the game's screen put something on %d times after a press and %d times without one (%d of all with no piece behind it); presses %s", by, look, none,
              g_pressSeen ? "seen" : "never seen");
    util::log("studio: %u pieces on offer booked, %u times one was asked for as if put on with no button pressed", g_bookedCount.load(), g_asksNoPress.load());
    if (g_othersAnswer) util::log("studio: %u times another mod said a piece on offer was there already", g_othersAnswer.load());
    hooksOut();
}
}  // namespace studio
#elif defined(OBM_TEST)
namespace studio {
bool shelvesReady(std::string* why) { return !sim.shelves.empty() || (*why = "the game's list of clothes can't be read", false); }
bool shelvesRead(bool, std::vector<std::vector<uint32_t>>* out) { return *out = sim.shelves, !out->empty(); }
int shelvesFill(bool, const std::vector<wardrobe::StudioItem>& more, const std::vector<kitread::Piece>& npcs) {
    std::set<uint32_t> has;
    for (const auto& s : sim.shelves) has.insert(s.begin(), s.end());
    const std::vector<int> at = shelfOf(sim.shelves, npcs, [](uint32_t) { return -1; }, 0);
    sim.filled.clear();
    for (const wardrobe::StudioItem& it : more) if (has.insert(it.id).second) sim.shelves[0].push_back(it.id), sim.filled.push_back(it.id);
    for (size_t i = 0; i < npcs.size(); ++i) if (has.insert(npcs[i].item).second) sim.shelves[size_t(at[i])].push_back(npcs[i].item), sim.filled.push_back(npcs[i].item);
    return int(sim.filled.size());
}
void shelvesBack() {
    for (auto& s : sim.shelves) s.erase(std::remove_if(s.begin(), s.end(), [](uint32_t id) { return std::find(sim.filled.begin(), sim.filled.end(), id) != sim.filled.end(); }), s.end());
    sim.filled.clear();
}
bool shelvesTakeOver(std::string* why) { return sim.takesOver || (*why = "SomeMod.asi is in the way", false); }
bool shelvesOpen(const Ped&, const std::vector<uint32_t>& offered, const std::vector<uint32_t>& shut, std::string*) { return sim.offered = offered, sim.shut = shut, sim.hooks = true; }
void shelvesFrame(const Ped&, bool filling) { sim.filling = filling; }
std::vector<uint32_t> shelvesBooked() { std::vector<uint32_t> v; v.swap(sim.booked); return v; }
void shelvesClose() { sim.hooks = false; }
void shelvesPress() {}
std::vector<Put> shelvesPuts() { return sim.puts; }
uint32_t shelvesPutCount() { return uint32_t(sim.puts.size()); }
}  // namespace studio
#else
namespace studio {
bool shelvesReady(std::string* why) { return *why = "the game's list of clothes can't be read", false; }
bool shelvesRead(bool, std::vector<std::vector<uint32_t>>*) { return false; }
int shelvesFill(bool, const std::vector<wardrobe::StudioItem>&, const std::vector<kitread::Piece>&) { return 0; }
void shelvesBack() {}
bool shelvesTakeOver(std::string*) { return false; }
bool shelvesOpen(const Ped&, const std::vector<uint32_t>&, const std::vector<uint32_t>&, std::string*) { return false; }
void shelvesFrame(const Ped&, bool) {}
std::vector<uint32_t> shelvesBooked() { return {}; }
void shelvesClose() {}
void shelvesPress() {}
std::vector<Put> shelvesPuts() { return {}; }
uint32_t shelvesPutCount() { return 0; }
}  // namespace studio
#endif
