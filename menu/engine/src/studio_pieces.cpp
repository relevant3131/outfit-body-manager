// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the clothes no shop has, as pieces the game's wardrobe knows.
//
// The game's people wear some 28,000 garments and accessories that its shops don't sell and its item tables don't list, so nothing can
// own or show them. Their definitions are read from the player's own game files (studio_kits.cpp) on a thread, while the game goes on.
// At the first visit to the studio
//   the game's look-up of a definition answers for them too, so any of them loads and can be put on, a saved one as well,
//   each gets a copy of its twin's entries in the item tables under its own key (memory only: nothing is written to a file or a save),
//   the screen gets their names, and a tile in their colour.
// One the game can't be given (no definition, no twin) is left out and counted in the log.
//
// Credits: the tables, what's asked for a piece where, and the ways it's answered are from the engine this menu is built on (MIT
// licence, see menu/engine/LICENSE), its pull request #446 by D-E-N-U. Carried here with what this menu needs of it: clothes only, one
// lead at a time, more pieces, and hooks ViceHook puts in.
//
// Game build 1.0.2.1 only. Before anything is changed the look-up is asked for pieces the shops have: it has to know them.
#include "studio_pieces.h"
#include "studio_store.h"

#include "obm_engine.h"
#include "studio.h"
#include "studio_hooks.h"

#include <algorithm>
#include <iterator>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#include "studio_vm.h"
#endif

namespace studio {
// ---- The logic ------------------------------------------------------------------------------------------------------------------
std::vector<uint8_t> grown(const uint8_t* table, size_t n, size_t entry, const std::vector<Added>& add, size_t most, std::vector<uint32_t>* put) {
    put->clear();
    std::map<uint32_t, std::pair<const uint8_t*, bool>> all;  // key: the entry to copy, is it a twin's
    uint32_t last = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t key = 0;
        memcpy(&key, table + i * entry, 4);
        if (i && key <= last) return {};
        last = key;
        all.emplace_hint(all.end(), key, std::make_pair(table + i * entry, false));
    }
    std::vector<std::pair<uint32_t, const uint8_t*>> fresh;
    std::set<uint32_t> seen;
    for (const Added& a : add) {
        if (all.count(a.item)) { put->push_back(a.item); continue; }
        const auto twin = all.find(a.twin);
        if (twin == all.end() || all.size() + fresh.size() >= most || !seen.insert(a.item).second) continue;
        fresh.push_back({a.item, twin->second.first});
        put->push_back(a.item);
    }
    for (const auto& f : fresh) all.emplace(f.first, std::make_pair(f.second, true));
    std::vector<uint8_t> out(all.size() * entry);
    uint8_t* at = out.data();
    for (const auto& [key, e] : all) {
        memcpy(at, e.first, entry);
        if (e.second) {
            uint32_t twin = 0;
            memcpy(&twin, e.first, 4);
            for (size_t o = 0; o + 4 <= entry; o += 4)
                if (!memcmp(at + o, &twin, 4)) memcpy(at + o, &key, 4);
        }
        at += entry;
    }
    std::sort(put->begin(), put->end());
    return out;
}
// {groups (a power of two), how many, the groups}; a group: 16 control bytes (0x80 free, else the key's low 7 bits), then 16 entries of 40
// bytes, the key first. The key is its own hash: its group is (key >> 7) & (groups - 1), then the next ones until one has a free place.
namespace {
bool tilePut(uint8_t* t, uint32_t groups, const uint8_t* entry) {
    uint32_t key;
    memcpy(&key, entry, 4);
    for (uint32_t i = 0, g = (key >> 7) & (groups - 1); i < groups; ++i, g = (g + 1) & (groups - 1))
        for (int k = 0; k < 16; ++k) {
            uint8_t* p = t + g * kTileGroup;
            if (!(p[k] & 0x80)) continue;
            p[k] = uint8_t(key & 0x7F);
            memcpy(p + 16 + k * kTile, entry, kTile);
            return true;
        }
    return false;
}
}  // namespace
std::vector<uint8_t> grownTiles(const std::vector<uint8_t>& table, uint32_t* groups, uint32_t* count, const std::vector<kitread::Piece>& add, int* added) {
    std::map<uint32_t, const uint8_t*> have;
    for (uint32_t g = 0; g < *groups; ++g)
        for (int k = 0; k < 16; ++k) {
            const uint8_t* p = table.data() + g * kTileGroup;
            uint32_t key;
            memcpy(&key, p + 16 + k * kTile, 4);
            if (p[k] & 0x80) continue;
            if (p[k] != (key & 0x7F)) return {};
            have.emplace(key, p + 16 + k * kTile);
        }
    if (have.size() != *count) return {};
    uint32_t to = *groups;
    while (uint64_t(to) * 11 < have.size() + add.size()) to *= 2;
    std::vector<uint8_t> out(to * kTileGroup);
    for (uint32_t g = 0; g < to; ++g) memset(out.data() + g * kTileGroup, 0x80, 16);
    for (const auto& e : have) tilePut(out.data(), to, e.second);
    const auto find = [&](uint32_t key) { const auto i = have.find(key); return i == have.end() ? nullptr : i->second; };
    *added = 0;
    std::set<uint32_t> done;
    for (const kitread::Piece& p : add) {
        if (find(p.item) || !done.insert(p.item).second) continue;
        const uint8_t* like = p.tile ? find(p.tile) : nullptr;
        if (!like && !p.abgr) like = find(p.twin);
        uint8_t entry[kTile] = {};  // no pattern in it: the tile is its colour
        if (like) memcpy(entry, like, kTile);
        else if (p.abgr) memcpy(entry + 8, &p.abgr, 4);
        else continue;
        memcpy(entry, &p.item, 4);
        *added += tilePut(out.data(), to, entry);
    }
    *groups = to;
    *count += uint32_t(*added);
    return out;
}
bool settle(const kitread::Definitions& d, uint8_t* blob, const uint64_t tables[7]) {
    const size_t size = d.blob.size();
    memcpy(blob, d.blob.data(), size);
    for (const uint32_t at : d.pointers) {
        uint64_t to = 0;
        if (uint64_t(at) + 8 > size) return false;
        memcpy(&to, blob + at, 8);
        if (to >= size) return false;
        to += reinterpret_cast<uint64_t>(blob);
        memcpy(blob + at, &to, 8);
    }
    for (const uint32_t at : d.typed) {
        uint64_t type = 0;
        if (uint64_t(at) + 8 > size) return false;
        memcpy(&type, blob + at, 8);
        if (type < 1 || type > 7) return false;
        memcpy(blob + at, &tables[type - 1], 8);
    }
    for (const uint32_t at : d.at) if (uint64_t(at) + 88 > size) return false;
    return d.items.size() == d.at.size();
}

// ---- The list ---------------------------------------------------------------------------------------------------------------------
namespace {
kitread::List g_list;
std::string g_listWhy;
const kitread::List& list() {
    static std::once_flag once;
    std::call_once(once, [] {
#if defined(_WIN32) && defined(_MSC_VER)
        HMODULE me = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&piecesWarm), &me);
        const HRSRC r = me ? FindResourceW(me, MAKEINTRESOURCEW(404), MAKEINTRESOURCEW(10)) : nullptr;  // OutfitBodyManager.rc
        const HGLOBAL mem = r ? LoadResource(me, r) : nullptr;
        const void* at = mem ? LockResource(mem) : nullptr;
        if (!at) g_listWhy = "this build has no list of them";
        else kitread::readList(static_cast<const uint8_t*>(at), SizeofResource(me, r), &g_list, &g_listWhy);
#elif defined(OBM_TEST)
        if (!sim.list.empty()) kitread::readList(reinterpret_cast<const uint8_t*>(sim.list.data()), sim.list.size(), &g_list, &g_listWhy);
#endif
        if (!g_listWhy.empty()) util::log("studio: %s", g_listWhy.c_str());
    });
    return g_list;
}
std::vector<kitread::Piece> g_in[2];      // of Lucia, of Jason: in the tables
std::vector<kitread::Piece> g_lentIn[2];  // and pieces of the other's list: only the store has those
std::vector<kitread::Piece> g_stands[2];  // the salon's stand-ins
std::vector<kitread::Piece> g_byItem;     // all of them, sorted
void nowIn(bool male, std::vector<kitread::Piece>&& v, std::vector<kitread::Piece>&& lent) {
    g_in[male] = std::move(v), g_lentIn[male] = std::move(lent);
    std::vector<kitread::Piece> all;
    for (const auto* from : {&g_in[0], &g_in[1], &g_lentIn[0], &g_lentIn[1], &g_stands[0], &g_stands[1]}) all.insert(all.end(), from->begin(), from->end());
    std::stable_sort(all.begin(), all.end(), [](const kitread::Piece& a, const kitread::Piece& b) { return a.item < b.item; });
    all.erase(std::unique(all.begin(), all.end(), [](const kitread::Piece& a, const kitread::Piece& b) { return a.item == b.item; }), all.end());  // in its own list first
    g_byItem.swap(all);
}
void standsNow(bool male, std::vector<kitread::Piece>&& v) {
    g_stands[male] = std::move(v);
    nowIn(male, std::vector<kitread::Piece>(g_in[male]), std::vector<kitread::Piece>(g_lentIn[male]));
}
uint32_t hatOf(bool male) {  // who stands in for them all: any hat of the shops
    for (const wardrobe::StudioItem& x : wardrobe::studioItems(male)) if (x.kind == "Hats & Caps" && !x.found && wardrobe::studioBookable(x.id)) return x.id;
    return 0;
}
}  // namespace
bool standIn(uint32_t item) {
    for (const auto& v : g_stands) if (std::any_of(v.begin(), v.end(), [item](const kitread::Piece& p) { return p.item == item; })) return true;
    return false;
}
std::string pieceLabel(uint32_t item) {
    static const std::map<uint32_t, const kitread::Piece*> s_by = [] {
        std::map<uint32_t, const kitread::Piece*> m;
        for (const kitread::Piece& p : list().pieces) m.emplace(p.item, &p);
        return m;
    }();
    const auto at = s_by.find(item);
    if (at == s_by.end()) return "";
    const char* const name = pieceText(at->second->name);
    const char* const which = pieceText(at->second->colour);
    if (!name || !*name) return "";
    return which && *which ? util::fmt("%s (%s)", name, which) : std::string(name);
}
size_t piecesListed(bool male) {
    static size_t n[2] = {0, 0};
    if (!n[0] && !n[1]) for (const kitread::Piece& p : list().pieces) ++n[p.lead == 1];
    return n[male];
}
const kitread::Piece* piece(uint32_t item) {
    const auto at = std::lower_bound(g_byItem.begin(), g_byItem.end(), item, [](const kitread::Piece& a, uint32_t b) { return a.item < b; });
    return at != g_byItem.end() && at->item == item ? &*at : nullptr;
}
std::vector<kitread::Piece> piecesOf(bool male) { return g_in[male]; }
const char* pieceText(uint32_t key) {
    const auto& t = list().texts;
    const auto at = std::lower_bound(t.begin(), t.end(), key, [](const kitread::Text& a, uint32_t b) { return a.key < b; });
    return at != t.end() && at->key == key ? at->text : nullptr;
}

#if defined(_WIN32) && defined(_MSC_VER)
// ---- In the game --------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kFind = 0x65FB0;                                      // (u8 body, u32 item) -> its definition in the kits in use, or null
constexpr uint32_t kListed = 0x15003E0, kFlags = 0x93E950;               // the unlock list: is it on it; its flags (1 new, 2 unlocked, 4 visible, 8 for sale)
constexpr uint32_t kUnlocks = 0xA922F90;
constexpr uint32_t kTextFind = 0x37580D0;                                // (file handle, key, the key is final, a reference to keep) -> its entry, or null
constexpr uint32_t kUiData = 0x3E8CF70, kKitTags = 0x3E856A0;            // two of the game's script commands
constexpr uint32_t kSwatches = 0x8D479F8;
constexpr uint64_t kTypes[7] = {0x655B780, 0x655B7A0, 0x655B740, 0x655B820, 0x655B840, 0x655B7E0, 0x655B800};
struct Table { const char* name; uint32_t object, array, entry; bool needed; };
constexpr Table kTables[] = {{"items", 0xABB9AA8, 0x18, 64, true}, {"extras", 0xABB9AA8, 0x30, 40, false}, {"definitions", 0xABB75A0, 0x58, 0x68, true}};

std::atomic<int> g_state{0};              // 0 not asked for, 1 reading, 2 read, -1 couldn't be
std::atomic<bool> g_stop{false};
std::string g_why;                        // set before g_state is
kitread::Definitions g_read;              // the reader's, until they're put in
std::thread g_reader;

template <typename T> bool peek(uint64_t at, T& v) { SIZE_T got = 0; return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), &v, sizeof v, &got) && got == sizeof v; }
uint64_t base() { return reinterpret_cast<uint64_t>(getGameBase()); }
void* forGood(size_t n) { return VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }  // the game reads it as long as it runs

// A function of the game answered for: by ViceHook's hook, or in front of the jump another mod has there already.
struct Front {
    uint32_t rva;
    void* ours;
    void** before;
    const char* what;
    int id = 0;
    gatehook::Hook gate{};
};
bool putFront(Front& f) {
    if (f.id || f.gate.in) return true;
    using InstallFn = int (*)(HMODULE, void*, void*, void**, const void*, int);
    static const auto install = reinterpret_cast<InstallFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "hookInstall")));
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&piecesWarm), &me);
    uint8_t b[16] = {};
    SIZE_T got = 0;
    ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(base() + f.rva), b, sizeof b, &got);
    const char* how = "ViceHook";
    if (install) f.id = install(me, reinterpret_cast<void*>(base() + f.rva), f.ours, f.before, nullptr, 0);
    if (!f.id) {
        std::string why;
        f.gate.rva = f.rva, f.gate.ours = reinterpret_cast<void (*)(void*)>(f.ours), f.gate.before = reinterpret_cast<void (**)(void*)>(f.before), f.gate.what = f.what;
        if (gatehook::put(f.gate, base(), &why)) gatehook::on(f.gate, true), how = "a gate";
        else how = "no";
    }
    const bool ok = f.id || f.gate.in;
    util::log("studio: %s (game+0x%X, starts with %s): %s", f.what, f.rva, gatehook::hex(b, sizeof b).c_str(), ok ? how : "can't be answered for");
    return ok;
}

}  // namespace
bool frontPut(uint32_t rva, void* ours, void** before, const char* what) {
    static std::map<uint32_t, Front> s_more;
    Front& f = s_more.try_emplace(rva, Front{rva, ours, before, what}).first->second;
    return putFront(f);
}
namespace {
// The definitions
uint8_t* g_blob = nullptr;
struct Entry { uint32_t item; const void* definition; };
std::atomic<const Entry*> g_entries{nullptr};
size_t g_entryCount = 0;
const Entry* g_lookEntries = nullptr;     // hair, makeup and tattoos of people: answered for only while the salon's or the parlor's own page is open
size_t g_lookCount = 0;
std::atomic<const Entry*> g_looks{nullptr};
std::atomic<uint32_t> g_answered{0};
uint64_t (*g_find)(uint64_t, uint64_t) = nullptr;
// The stand-ins: their twin's, for as long as the game runs (a page may still ask for one it has just closed over)
struct Stands { uint32_t count; uint32_t rows[2]; };  // {item, twin}, sorted
std::atomic<const Stands*> g_standing{nullptr};
uint32_t twinOf(uint32_t item) {
    const Stands* const s = g_standing.load(std::memory_order_acquire);
    if (!s) return 0;
    uint32_t a = 0, z = s->count;
    while (a < z) { const uint32_t m = (a + z) / 2; if (s->rows[m * 2] < item) a = m + 1; else z = m; }
    return a < s->count && s->rows[a * 2] == item ? s->rows[a * 2 + 1] : 0;
}
uint64_t findOurs(uint64_t body, uint64_t item) {
    vm::asked("a piece's definition", uint32_t(item));
    const uint64_t own = g_find(body, item);
    if (own || uint8_t(body) != 0) return own;
    const uint32_t id = uint32_t(item);
    if (const uint32_t twin = twinOf(id)) return g_find(body, twin);
    const auto from = [id](const Entry* e, size_t n) -> uint64_t {
        if (!e) return 0;
        const Entry* const end = e + n;
        const Entry* const at = std::lower_bound(e, end, id, [](const Entry& a, uint32_t b) { return a.item < b; });
        if (at == end || at->item != id) return 0;
        g_answered.fetch_add(1, std::memory_order_relaxed);
        return reinterpret_cast<uint64_t>(at->definition);
    };
    if (const uint64_t d = from(g_entries.load(std::memory_order_acquire), g_entryCount)) return d;
    return from(g_looks.load(std::memory_order_acquire), g_lookCount);
}
// The unlock list. It's saved with the game, so nothing is put in it: only answered for.
std::atomic<const uint32_t*> g_ids{nullptr};  // every piece that's in, sorted
std::atomic<uint32_t> g_idCount{0};
struct ForSale { uint32_t count; uint32_t ids[1]; };
std::atomic<const ForSale*> g_open{nullptr};     // what the store has, for as long as it's open: also what the story hasn't unlocked yet
bool ours(const void* unlocks, uint32_t item) {
    const uint32_t n = g_idCount.load(std::memory_order_acquire);
    const uint32_t* const p = g_ids.load(std::memory_order_acquire);
    if (!item || unlocks != *reinterpret_cast<void* const*>(base() + kUnlocks)) return false;
    if (p && std::binary_search(p, p + n, item)) return true;
    const ForSale* const o = g_open.load(std::memory_order_acquire);
    return o && std::binary_search(o->ids, o->ids + o->count, item);
}
uint8_t (*g_listed)(void*, uint32_t, uint8_t) = nullptr;
uint8_t listedOurs(void* unlocks, uint32_t item, uint8_t any) {
    vm::asked("if it's unlocked", item);
    const uint8_t own = g_listed(unlocks, item, any);
    return own ? own : uint8_t(ours(unlocks, item));
}
uint8_t* (*g_flags)(void*, uint32_t) = nullptr;
uint8_t* flagsOurs(void* unlocks, uint32_t item) {
    vm::asked("its flags", item);
    static thread_local uint8_t s_flags[8];
    uint8_t* const own = g_flags(unlocks, item);
    if (!ours(unlocks, item)) return own;
    s_flags[0] = uint8_t((own ? *own : 0) | 2 | 4 | 8);
    return s_flags;
}
// Names. An entry of the game's texts is a table of functions and the text; ours borrow a text's of the game, and the file it's in, which
// is the one kept in use for ours: without that a page's title stays empty.
struct TextEntry { const void* functions; const char* text; };
TextEntry* g_textEntries = nullptr;
uint64_t (*g_textFind)(uint64_t*, uint32_t, uint8_t, void*) = nullptr;
uint64_t textOurs(uint64_t* file, uint32_t key, uint8_t final_, void* ref) {
    vm::asked("a text", key);
    const uint64_t asked = file ? *file : 0;
    const uint64_t own = g_textFind(file, key, final_, ref);
    if (own || !g_textEntries) return own;
    const auto& t = g_list.texts;
    const auto at = std::lower_bound(t.begin(), t.end(), key, [](const kitread::Text& a, uint32_t b) { return a.key < b; });
    const char* const section = at == t.end() || at->key != key ? store::text(key) : nullptr;
    if (!section && (at == t.end() || at->key != key)) return own;
    constexpr uint32_t kSample = 0x71FCF300;
    uint64_t any = 0xFFFFFFFF00000000ull;
    const auto* sample = reinterpret_cast<const TextEntry*>(g_textFind(&any, kSample, uint8_t(1), ref));
    if (!sample || !sample->text) {
        if (file) *file = asked;
        return own;
    }
    static std::map<uint32_t, TextEntry> s_sections;  // the store's own (one lock: they're few, and asked for once each)
    static std::mutex s_lock;
    TextEntry* e = nullptr;
    if (section) {
        std::lock_guard<std::mutex> l(s_lock);
        e = &s_sections[key];
        e->functions = sample->functions, e->text = section;
    } else e = g_textEntries + (at - t.begin()), e->functions = sample->functions;
    if (file) *file = any;
    return reinterpret_cast<uint64_t>(e);
}
// The screen asks for a piece's texts (piece, out, ...): it gets its twin's, with its own name and colour put in. out + 16 holds a list the
// call makes: its length at +8, the size of one at +16, the first at +0x28, each {text key, which label}.
struct Call { uint64_t* args; uint64_t* out; };
constexpr uint32_t kLabelColour = 0x73186832, kLabelName = 0x1E32A1BB, kLabelNameToo = 0x00DCA6E6;
void (*g_uiData)(void*) = nullptr;
void uiDataOurs(void* p) {
    auto* c = static_cast<Call*>(p);
    const uint64_t asked = c->args[0];
    vm::asked("a piece's texts", uint32_t(asked));
    const kitread::Piece* const x = piece(uint32_t(asked));
    if (!x) return g_uiData(p);
    const uint64_t out = c->args[1];
    c->args[0] = x->twin;
    g_uiData(p);
    c->args[0] = asked;
    if (!(c->out[0] & 0xFF) || !out) return;
    auto* labels = *reinterpret_cast<uint8_t**>(out + 16);
    if (!labels) return;
    const uint32_t n = *reinterpret_cast<uint32_t*>(labels + 8), size = *reinterpret_cast<uint32_t*>(labels + 16);
    if (n > 16 || size < 8 || size > 64) return;
    for (uint32_t i = 0; i < n; ++i) {
        auto* e = reinterpret_cast<uint32_t*>(labels + 0x28 + i * size);
        if (e[1] == kLabelColour && x->colour) e[0] = x->colour;
        if ((e[1] == kLabelName || e[1] == kLabelNameToo) && x->name) e[0] = x->name;
    }
}
// Many of them have no list of tags in the game's data. Every mask, hat and pair of glasses of the shops has one, and the game's scripts
// count it without asking whether it's there: such a piece answers with its twin's.
void (*g_kitTags)(void*) = nullptr;
void kitTagsOurs(void* p) {
    auto* c = static_cast<Call*>(p);
    const uint64_t asked = c->args[1];
    vm::asked("a piece's tags", uint32_t(asked));
    const kitread::Piece* const x = piece(uint32_t(asked));
    // (where the salon's and the parlor's page look at a piece from is one of its tags, and people's have none: always the twin's there)
    if (!x || !(x->lead & kLike)) {
        g_kitTags(p);
        if (c->out[0] || !x) return;
    }
    c->args[1] = x->twin;
    g_kitTags(p);
    c->args[1] = asked;
}
Front g_findFront{kFind, reinterpret_cast<void*>(&findOurs), reinterpret_cast<void**>(&g_find), "a piece's definition"};
Front g_listedFront{kListed, reinterpret_cast<void*>(&listedOurs), reinterpret_cast<void**>(&g_listed), "is it on the unlock list"};
Front g_flagsFront{kFlags, reinterpret_cast<void*>(&flagsOurs), reinterpret_cast<void**>(&g_flags), "its flags there"};
Front g_textFront{kTextFind, reinterpret_cast<void*>(&textOurs), reinterpret_cast<void**>(&g_textFind), "the game's texts"};
gatehook::Hook g_uiHook{kUiData, uiDataOurs, &g_uiData, "a piece's texts on the screen"};
gatehook::Hook g_tagsHook{kKitTags, kitTagsOurs, &g_kitTags, "a piece's tags"};
void allOut() {  // before a reload: ViceHook takes its own hooks out
    g_stop = true;
    g_entries = nullptr, g_looks = nullptr, g_idCount = 0, g_open = nullptr, g_standing = nullptr;
    for (gatehook::Hook* h : {&g_uiHook, &g_tagsHook}) gatehook::takeOut(*h);
    for (Front* f : {&g_findFront, &g_listedFront, &g_flagsFront, &g_textFront}) if (f->gate.in) gatehook::takeOut(f->gate);
    if (g_reader.joinable()) g_reader.join();
}
std::vector<uint32_t> g_wanted;           // set before the reader starts: the clothes on our list, and the salon's and the parlor's of people
void reader() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const DWORD t0 = GetTickCount();
    std::string why;
    bool ok = false;
    for (int i = 0; i < 20 && !ok && !g_stop; ++i) {  // the game may hold the file for a moment, or not have its files open yet
        if (i) Sleep(500);
        const std::wstring game = kitread::gameFolder();
        if (game.empty()) { why = "the game's packs.rpf wasn't found (settings.ini game_folder= can name its folder)"; continue; }
        const DWORD t1 = GetTickCount();
        ok = kitread::readAll(game, uintptr_t(base()), g_wanted, g_stop, &g_read, &why);
        if (ok) util::log("studio: the clothes no shop has: %zu of %zu definitions read from %d of the game's files in %u ms (looked for the folder %u ms), %zu KB", g_read.items.size(),
                          g_wanted.size(), g_read.files, GetTickCount() - t1, t1 - t0, g_read.blob.size() / 1024);
    }
    if (!ok) g_why = why, util::log("studio: the clothes no shop has couldn't be read: %s", why.c_str());
    g_state = ok ? 2 : -1;
}
// No objects with destructors in here (SEH).
uint32_t firstOf(uint64_t definition) { __try { return definition ? *reinterpret_cast<const uint32_t*>(definition) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
uint32_t placeOf(uint64_t definition) { __try { return definition ? *reinterpret_cast<const uint32_t*>(definition + 0x54) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
uint64_t findGuarded(uint32_t item) { __try { return reinterpret_cast<uint64_t (*)(uint64_t, uint64_t)>(base() + kFind)(0, item); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }

bool extend(const Table& t, const std::vector<Added>& add, std::vector<uint32_t>* put) {
    uint64_t object = 0, data = 0;
    uint16_t n = 0;
    if (!peek(base() + t.object, object) || !peek(object + t.array, data) || !peek(object + t.array + 8, n) || !n) return false;
    std::vector<uint8_t> old(size_t(n) * t.entry);
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(data), old.data(), old.size(), &got) || got != old.size()) return false;
    const std::vector<uint8_t> now = grown(old.data(), n, t.entry, add, 0xFFF0, put);
    if (now.empty()) return false;
    const uint16_t count = uint16_t(now.size() / t.entry);
    if (count == n) return true;
    void* own = forGood(now.size());
    if (!own) return false;
    memcpy(own, now.data(), now.size());
    // the longer one first, then its length: a search in between misses at worst
    if (!WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(object + t.array), &own, 8, nullptr) ||
        !WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(object + t.array + 8), &count, 2, nullptr)) return false;
    util::log("studio: the game's %s: %u entries, %u now", t.name, n, count);
    return true;
}
struct alignas(16) TileMap { uint32_t groups, count; uint64_t at; };
int tiles(const std::vector<kitread::Piece>& add) {
    uint64_t root = 0;
    TileMap m{};
    if (!peek(base() + kSwatches, root) || (root & 15) || !peek(root, m) || !m.at || m.groups < 16 || m.groups > 0x4000 || (m.groups & (m.groups - 1)) || m.count > m.groups * 16) return -1;
    std::vector<uint8_t> old(m.groups * kTileGroup);
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(m.at), old.data(), old.size(), &got) || got != old.size()) return -1;
    TileMap to = m;
    int added = 0;
    const std::vector<uint8_t> now = grownTiles(old, &to.groups, &to.count, add, &added);
    if (now.empty()) return -1;
    if (!added) return 0;
    void* own = forGood(now.size());
    if (!own) return -1;
    memcpy(own, now.data(), now.size());
    to.at = reinterpret_cast<uint64_t>(own);
    alignas(16) int64_t was[2], next[2];
    memcpy(was, &m, 16);
    memcpy(next, &to, 16);
    return _InterlockedCompareExchange128(reinterpret_cast<volatile int64_t*>(root), next[1], next[0], was) ? added : -1;
}
}  // namespace

void piecesWarm() {
    int none = 0;
    if (g_state != 0) return;  // (asked for only where the studio knows this copy of the game: studio.cpp)
    static const bool unload = util::onPluginUnload(&allOut);
    if (!unload || !g_state.compare_exchange_strong(none, 1)) return;
    if (list().pieces.empty()) { g_why = g_listWhy, g_state = -1; return; }
    g_wanted = wardrobe::salonPacked();
    g_wanted.insert(g_wanted.end(), list().wanted.begin(), list().wanted.end());
    std::sort(g_wanted.begin(), g_wanted.end()), g_wanted.erase(std::unique(g_wanted.begin(), g_wanted.end()), g_wanted.end());
    g_reader = std::thread(reader);
}
Have piecesHave(std::string* why) {
    const int s = g_state;
    if (s < 0 && why) *why = g_why;
    return s < 0 ? Have::Failed : s == 0 ? Have::Not : s == 1 ? Have::Reading : Have::Read;
}
bool definitionsIn() {
    static int s_done = 0;
    if (s_done) return s_done > 0;
    if (g_state != 2) return false;
    s_done = -1;
    int asked = 0, known = 0;  // the look-up has to know what the shops have, and by the right name
    for (const kitread::Place& p : list().places) {
        ++asked;
        known += firstOf(findGuarded(p.twin)) == p.twin;
    }
    if (asked < 20 || known * 10 < asked * 8) return util::log("studio: the game's look-up of a piece isn't as expected (%d of %d known): the clothes no shop has stay out", known, asked), false;
    g_blob = static_cast<uint8_t*>(forGood(g_read.blob.size() + 16));
    uint64_t types[7];
    for (int i = 0; i < 7; ++i) types[i] = base() + kTypes[i];
    auto* e = static_cast<Entry*>(forGood((g_read.items.size() + 1) * sizeof(Entry)));
    if (!g_blob || !e || !settle(g_read, g_blob, types)) return util::log("studio: the definitions that were read don't fit together: they stay out"), false;
    size_t n = 0, last = g_read.items.size();
    for (size_t i = 0; i < g_read.items.size(); ++i) if (std::binary_search(list().wanted.begin(), list().wanted.end(), g_read.items[i])) e[n++] = {g_read.items[i], g_blob + g_read.at[i]};
    g_entryCount = n;
    for (size_t i = 0; i < g_read.items.size(); ++i) if (!std::binary_search(list().wanted.begin(), list().wanted.end(), g_read.items[i])) e[n++] = {g_read.items[i], g_blob + g_read.at[i]};
    g_lookEntries = e + g_entryCount, g_lookCount = last - g_entryCount;
    g_read = {};
    if (!putFront(g_findFront)) return false;
    g_entries.store(e, std::memory_order_release);
    s_done = 1;
    return true;
}
// The names of our store's sections and of the pieces no shop has. On its own: a store with the shops' clothes only needs its sections' names too
// (Hanna, 28 Dec: "menus have no names").
void namesIn() {
    if (g_textEntries || list().texts.empty()) return;
    auto* e = static_cast<TextEntry*>(forGood(list().texts.size() * sizeof(TextEntry)));
    auto* say = static_cast<char*>(forGood(list().blob.size() + 1));  // the screen may still show one after a reload of the plugin
    if (!e || !say) return;
    memcpy(say, list().blob.data(), list().blob.size());
    for (size_t i = 0; i < list().texts.size(); ++i) e[i].text = say + (list().texts[i].text - list().blob.data());
    g_textEntries = e;
    if (!putFront(g_textFront)) g_textEntries = nullptr;
}
bool piecesIn(bool male, std::string* why) {
    static bool s_tried[2] = {false, false};
    if (!g_in[male].empty()) {  // another mod may have put a table of its own in the place of ours since
        std::vector<Added> add;
        for (const auto* from : {&g_in[male], &g_lentIn[male]}) for (const kitread::Piece& p : *from) add.push_back({p.item, p.twin});
        std::vector<uint32_t> in;
        for (const Table& t : kTables) if (!extend(t, add, &in) && t.needed) return *why = "another mod changed the game's list of clothes", false;
        tiles(g_in[male]);
        for (gatehook::Hook* h : {&g_uiHook, &g_tagsHook}) {
            if (!gatehook::put(*h, base(), why)) return false;
            gatehook::on(*h, true);
        }
        return true;
    }
    if (s_tried[male]) return *why = "something else in your game keeps the rest out", false;
    if (piecesHave(why) != Have::Read) return false;
    s_tried[male] = true;
    if (!definitionsIn()) return *why = "something else in your game keeps the rest out", false;
    std::string w;
    const bool texts = gatehook::put(g_uiHook, base(), &w);
    const bool tags = gatehook::put(g_tagsHook, base(), &w);
    if (!texts || !tags) return *why = w, false;  // without the first they'd have no names, without the second a script can fall over one
    std::map<uint32_t, uint32_t> stands;          // where a piece goes: who stands in
    for (const kitread::Place& p : list().places) if ((p.lead == 1) == male) stands[p.category] = p.twin;
    const uint32_t odd = stands.count(util::joaat("necklaces")) ? stands[util::joaat("necklaces")] : 0;
    std::vector<kitread::Piece> have;
    std::vector<Added> add;
    size_t none = 0, body = 0;
    std::string without;  // (2.0.0 beta 15: which ones, so the lists can be put right)
    for (kitread::Piece p : list().pieces) {
        if ((p.lead == 1) != male) continue;
        const uint64_t d = findGuarded(p.item);
        if (firstOf(d) != p.item) {
            if (++none <= 220) without += util::fmt(" %08X", p.item);
            continue;
        }
        if (!p.twin) {  // one no list says the place of: the game does
            const uint32_t cat = placeOf(d);
            if (metaped::bodyPart(cat) || metaped::hair(cat)) { ++body; continue; }
            const auto s = stands.find(cat);
            p.twin = s != stands.end() ? s->second : odd;
            if (!p.twin) { ++none; continue; }
        }
        have.push_back(p);
        add.push_back({p.item, p.twin});
    }
    // The other's list, for the store: after this one's own, so those have the room
    std::vector<kitread::Piece> lent;
    {
        std::map<uint32_t, const kitread::Piece*> of;
        for (const kitread::Piece& p : list().pieces) if ((p.lead == 1) != male) of.emplace(p.item, &p);
        for (const store::Lent& l : store::lists().lent) {
            const auto p = of.find(l.item);
            if ((l.lead == 1) != male || p == of.end() || firstOf(findGuarded(l.item)) != l.item) continue;
            lent.push_back(*p->second);
            lent.back().twin = l.twin;
            add.push_back({l.item, l.twin});
        }
    }
    std::vector<uint32_t> in[3];
    for (int i = 0; i < 3; ++i)
        if (!extend(kTables[i], add, &in[i]) && kTables[i].needed) return util::log("studio: the game's %s aren't as expected", kTables[i].name), *why = "another mod changed the game's list of clothes", false;
    const auto isIn = [](const std::vector<uint32_t>& v, uint32_t it) { return std::binary_search(v.begin(), v.end(), it); };
    const size_t could = have.size();
    have.erase(std::remove_if(have.begin(), have.end(), [&](const kitread::Piece& p) { return !isIn(in[0], p.item) || !isIn(in[2], p.item); }), have.end());
    lent.erase(std::remove_if(lent.begin(), lent.end(), [&](const kitread::Piece& p) { return !isIn(in[0], p.item) || !isIn(in[2], p.item); }), lent.end());
    int coloured = tiles(have);
    if (const int more = tiles(lent); more > 0 && coloured >= 0) coloured += more;
    nowIn(male, std::move(have), std::move(lent));
    // asked for by the game's own threads: a new list each time, the longer one first
    auto* ids = static_cast<uint32_t*>(forGood((g_byItem.size() + 1) * 4));
    if (ids) {
        for (size_t i = 0; i < g_byItem.size(); ++i) ids[i] = g_byItem[i].item;
        g_ids.store(ids, std::memory_order_release);
        g_idCount.store(uint32_t(g_byItem.size()), std::memory_order_release);
        putFront(g_listedFront), putFront(g_flagsFront);
    }
    namesIn();
    if (!g_textEntries)  // a name of ours would show as its key: the twin's then
        for (auto* v : {&g_in[male], &g_byItem})
            for (kitread::Piece& p : *v) p.name = pieceText(p.name) ? 0 : p.name, p.colour = pieceText(p.colour) ? 0 : p.colour;
    gatehook::on(g_uiHook, true), gatehook::on(g_tagsHook, true);
    util::log("studio: %zu clothes no shop has are in for %s: %zu listed, %zu without a definition, %zu of the body, %zu without room; %d tiles; %zu of the other's list", g_in[male].size(),
              male ? "Jason" : "Lucia", piecesListed(male), none, body, could - g_in[male].size(), coloured, g_lentIn[male].size());
    if (!without.empty()) util::log("studio: listed for %s, but not in this copy of the game:%s", male ? "Jason" : "Lucia", without.c_str());
    if (g_in[male].empty()) return *why = "the game has none of them", false;
    return true;
}
uint32_t pieceSlot(uint32_t item) { return placeOf(findGuarded(item)); }
bool looksKnown(std::string* why) {
    for (const double from = util::now(); piecesHave(why) == Have::Reading && util::now() - from < 25.0 && !leaving();) WAIT(100);
    if (piecesHave(why) == Have::Reading) return *why = "they're still being read from your game", false;
    if (piecesHave(why) != Have::Read) return false;
    if (!definitionsIn()) return *why = "something else in your game keeps the rest out", false;
    return true;
}
void looks(bool on) { g_looks.store(on ? g_lookEntries : nullptr, std::memory_order_release); }
bool looksIn(bool male, std::vector<kitread::Piece> v, std::vector<uint32_t>* in, std::string* why) {
    static const bool unload = util::onPluginUnload(&allOut);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    std::vector<Added> add;
    for (const kitread::Piece& p : v) add.push_back({p.item, p.twin});
    std::vector<uint32_t> is[3];
    for (int i = 0; i < 3; ++i)
        if (!extend(kTables[i], add, &is[i]) && kTables[i].needed) return util::log("salon: the game's %s aren't as expected", kTables[i].name), *why = "another mod changed the game's list of clothes", false;
    std::set_intersection(is[0].begin(), is[0].end(), is[2].begin(), is[2].end(), std::back_inserter(*in));
    const size_t asked = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const kitread::Piece& p) { return !std::binary_search(in->begin(), in->end(), p.item) || !(p.lead & kLike); }), v.end());
    const int coloured = tiles(v);
    std::string w;
    for (gatehook::Hook* h : {&g_uiHook, &g_tagsHook}) {
        if (!gatehook::put(*h, base(), &w)) return *why = w, false;
        gatehook::on(*h, true);
    }
    namesIn();
    util::log("salon: %zu of %zu no shop's page here has are in the game's lists for %s, %zu of them people's; %d new tiles; %s", in->size(), asked, male ? "Jason" : "Lucia", v.size(), coloured, g_textEntries ? "with names" : "WITHOUT names");
    standsNow(male, std::move(v));
    return true;
}
bool standInsIn(bool male, std::vector<kitread::Piece> v, std::string* why) {
    static const bool unload = util::onPluginUnload(&allOut);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    const uint32_t hat = hatOf(male);
    if (!hat || firstOf(findGuarded(hat)) != hat) return *why = "the game's lists aren't as expected", false;
    if (!putFront(g_findFront)) return *why = "something else in your game keeps it out", false;
    std::vector<Added> add;
    std::set<uint32_t> known;  // (a number that's a piece of the game's already is left alone)
    for (const kitread::Piece& p : g_in[male]) known.insert(p.item);
    v.erase(std::remove_if(v.begin(), v.end(), [&](const kitread::Piece& p) { return known.count(p.item) || (!twinOf(p.item) && findGuarded(p.item)); }), v.end());
    for (kitread::Piece& p : v) p.twin = hat, add.push_back({p.item, hat});
    std::vector<uint32_t> in[3];
    for (int i = 0; i < 3; ++i)
        if (!extend(kTables[i], add, &in[i]) && kTables[i].needed) return util::log("salon: the game's %s aren't as expected", kTables[i].name), *why = "another mod changed the game's list of clothes", false;
    const size_t asked = v.size();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const kitread::Piece& p) { return !std::binary_search(in[0].begin(), in[0].end(), p.item) || !std::binary_search(in[2].begin(), in[2].end(), p.item); }), v.end());
    if (v.empty()) return *why = "there's no room for it in the game's lists", false;
    const int coloured = tiles(v);
    std::map<uint32_t, uint32_t> all;
    for (const auto* from : {&v, &g_stands[!male]}) for (const kitread::Piece& p : *from) all[p.item] = p.twin;
    auto* const s = static_cast<Stands*>(forGood(sizeof(Stands) + all.size() * 8));
    if (!s) return *why = "there's no memory for it", false;
    for (const auto& [item, twin] : all) s->rows[s->count * 2] = item, s->rows[s->count * 2 + 1] = twin, ++s->count;
    g_standing.store(s, std::memory_order_release);
    std::string w;
    for (gatehook::Hook* h : {&g_uiHook, &g_tagsHook}) {
        if (!gatehook::put(*h, base(), &w)) return *why = w, false;
        gatehook::on(*h, true);
    }
    namesIn();
    util::log("salon: %zu of %zu stand-ins are in for %s, after the hat %08X; %d new tiles; %s", v.size(), asked, male ? "Jason" : "Lucia", hat, coloured, g_textEntries ? "with names" : "WITHOUT names");
    standsNow(male, std::move(v));
    return true;
}
void piecesOpen(const std::vector<uint32_t>& all) {
    if (all.empty()) return g_open.store(nullptr);
    namesIn();
    auto* const o = static_cast<ForSale*>(forGood(sizeof(ForSale) + all.size() * 4));
    if (!o) return;
    std::vector<uint32_t> v = all;
    std::sort(v.begin(), v.end());
    o->count = uint32_t(v.size()), memcpy(o->ids, v.data(), v.size() * 4);
    putFront(g_listedFront), putFront(g_flagsFront);
    g_open.store(o, std::memory_order_release);
}
#elif defined(OBM_TEST)
void piecesWarm() { sim.piecesAsked = true; }
Have piecesHave(std::string* why) { return sim.pieces.empty() ? (*why = "not in this test", Have::Failed) : sim.piecesReadIn > 0 && util::now() - sim.movedAt < sim.piecesReadIn ? Have::Reading : Have::Read; }
bool definitionsIn() { return false; }
bool piecesIn(bool male, std::string* why) {
    if (sim.pieces.empty()) return *why = "not in this test", nowIn(male, {}, {}), false;
    std::vector<kitread::Piece> v;
    for (const kitread::Piece& p : sim.pieces) if ((p.lead == 1) == male) v.push_back(p);
    nowIn(male, std::move(v), {});
    return true;
}
void piecesOpen(const std::vector<uint32_t>&) {}
bool standInsIn(bool male, std::vector<kitread::Piece> v, std::string* why) {
    const uint32_t hat = hatOf(male);
    if (!hat) return *why = "no hat", false;
    for (kitread::Piece& p : v) p.twin = hat;
    return standsNow(male, std::move(v)), true;
}
uint32_t pieceSlot(uint32_t item) { return sim.slotOf ? sim.slotOf(item) : 0; }
bool looksKnown(std::string* why) { return sim.shop ? true : (*why = "not in this test", false); }
void looks(bool on) { sim.looks_ = on; }
bool looksIn(bool male, std::vector<kitread::Piece> v, std::vector<uint32_t>* in, std::string*) {
    for (const kitread::Piece& p : v) in->push_back(p.item);
    std::sort(in->begin(), in->end());
    v.erase(std::remove_if(v.begin(), v.end(), [](const kitread::Piece& p) { return !(p.lead & kLike); }), v.end());
    return standsNow(male, std::move(v)), true;
}
#else
void piecesWarm() {}
Have piecesHave(std::string* why) { return *why = "not in this build", Have::Failed; }
bool definitionsIn() { return false; }
bool piecesIn(bool, std::string* why) { return *why = "not in this build", false; }
void piecesOpen(const std::vector<uint32_t>&) {}
bool standInsIn(bool, std::vector<kitread::Piece>, std::string* why) { return *why = "not in this build", false; }
bool looksKnown(std::string* why) { return *why = "not in this build", false; }
void looks(bool) {}
bool looksIn(bool, std::vector<kitread::Piece>, std::vector<uint32_t>*, std::string* why) { return *why = "not in this build", false; }
uint32_t pieceSlot(uint32_t) { return 0; }
#endif
}  // namespace studio
