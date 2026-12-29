// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: a store of our own for the game's store page. See studio_store.h.
//
// The catalogue (game build 1.0.2.1): +0x10 the kinds of stores (40 bytes each, sorted: key, +8 its sections, +0x10 how many), +0x20 what each
// stocks (24 bytes, sorted: key, +8 pairs of piece and section, sorted by piece, +0x10 how many). A section: 56 bytes, +0 the key of its name,
// +4 what it shows as, +0x18 / +0x20 the sections in it, +0x28 / +0x30 its pieces (24 bytes each: piece, 0xD3B360C4).
// +0x30 the stores (40 bytes each, sorted: number, +4 its kind, then what it has beside or without the kind's stock). A store page begins at one
// section by name, so there has to be one with that name, with all others in it.
#include "studio_store.h"

#include "obm_engine.h"
#include "salon.h"
#include "studio.h"
#include "studio_kits.h"
#include "studio_shops.h"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <set>

namespace studio {
namespace store {
namespace {
constexpr uint32_t kMagic = 0x43455353, kGrid = 0x89BA4F9A, kMenu = 0xB9FDE434, kItem = 0xD3B360C4;
constexpr size_t kNode = 56, kEntry = 24;
template <typename T> void set(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof v); }
template <typename T> T get(const std::vector<uint8_t>& b, size_t at) { T v; memcpy(&v, b.data() + at, sizeof v); return v; }
}  // namespace

bool read(const uint8_t* file, size_t size, Lists* out, std::string* why) {
    auto no = [&] { *out = Lists{}, *why = "the studio's list of sections can't be read"; return false; };
    uint32_t n = 0;
    if (size < 4) return no();
    memcpy(&n, file, 4);
    if (n < 20 || n > 64u << 20) return no();
    std::vector<uint8_t> raw(n);
    if (!kitread::inflate(file + 4, size - 4, raw.data(), n)) return no();
    uint32_t head[5];
    memcpy(head, raw.data(), 20);
    if (head[0] != kMagic || uint64_t(20) + 16ull * head[1] + 8ull * head[2] + 12ull * head[3] + head[4] != n || !head[4]) return no();
    size_t at = 20;
    auto rows = [&](uint32_t count, size_t cells) {  // the first bytes of all, then the second ones, and so on
        const size_t w = cells * 4;
        std::vector<uint32_t> v(count * cells);
        auto* to = reinterpret_cast<uint8_t*>(v.data());
        for (size_t k = 0; k < w; ++k) for (size_t i = 0; i < count; ++i) to[i * w + k] = raw[at++];
        return v;
    };
    const auto s = rows(head[1], 4), p = rows(head[2], 2), l = rows(head[3], 3);
    out->blob.assign(raw.begin() + long(at), raw.end());
    if (out->blob.back()) return no();
    for (size_t i = 0; i < head[1]; ++i) {
        if (s[i * 4 + 3] >= out->blob.size() || (s[i * 4 + 1] != ~0u && s[i * 4 + 1] >= i)) return no();
        out->sections.push_back({s[i * 4], s[i * 4 + 1], s[i * 4 + 2], out->blob.data() + s[i * 4 + 3]});
    }
    for (size_t i = 0; i < head[2]; ++i) {
        if (p[i * 2] >= head[1]) return no();
        out->stock.push_back({p[i * 2], p[i * 2 + 1]});
    }
    for (size_t i = 0; i < head[3]; ++i) out->lent.push_back({l[i * 3], l[i * 3 + 1], l[i * 3 + 2]});
    return true;
}

Tree tree(const Lists& l, uint32_t lead, const std::function<bool(uint32_t)>& has) {
    std::vector<std::vector<uint32_t>> in(l.sections.size());
    for (const auto& s : l.stock) if (l.sections[s.first].tree == lead && has(s.second)) in[s.first].push_back(s.second);
    std::vector<bool> used(l.sections.size());
    for (size_t i = l.sections.size(); i-- > 0;) {  // a section comes after the one it's in
        if (!in[i].empty()) used[i] = true;
        if (used[i] && l.sections[i].parent != ~0u) used[l.sections[i].parent] = true;
    }
    Tree t;
    std::vector<int> at(l.sections.size(), -1);
    for (size_t i = 0; i < l.sections.size(); ++i) {
        if (!used[i]) continue;
        at[i] = int(t.nodes.size());
        t.nodes.push_back({l.sections[i].key, {}, std::move(in[i])});
        t.pieces += t.nodes.back().items.size();
        if (l.sections[i].parent == ~0u) t.top.push_back(at[i]);
        else t.nodes[size_t(at[l.sections[i].parent])].kids.push_back(at[i]);
    }
    std::vector<bool> colours(t.nodes.size(), true);
    for (size_t i = 0; i < l.sections.size(); ++i) if (at[i] >= 0) colours[size_t(at[i])] = colour(l.sections[i].name);
    for (size_t i = 0, n = t.nodes.size(); i < n; ++i) {
        const std::vector<int> kids = t.nodes[i].kids;
        if (kids.size() < 2 || !std::all_of(kids.begin(), kids.end(), [&](int k) { return colours[size_t(k)] && t.nodes[size_t(k)].kids.empty(); })) continue;
        Node all{allKey(t.nodes[i].key), {}, {}, true};
        for (const int k : kids) all.items.insert(all.items.end(), t.nodes[size_t(k)].items.begin(), t.nodes[size_t(k)].items.end());
        t.again += all.items.size();
        t.nodes[i].kids.insert(t.nodes[i].kids.begin(), int(t.nodes.size()));
        t.nodes.push_back(std::move(all));
    }
    return t;
}
bool colour(const char* name) {
    std::string s = name ? name : "";
    while (!s.empty() && (s.back() == ' ' || (s.back() >= '0' && s.back() <= '9'))) s.pop_back();
    for (const char* c : {"Black & Gray", "White & Cream", "Blue", "Green", "Pink & Red", "Orange & Yellow", "Brown & Beige", "Purple", "More Colors"}) if (s == c) return true;
    return false;
}

std::vector<uint32_t> beside(const Lists& l, uint32_t lead, uint32_t piece, int n) {
    std::vector<uint32_t> v;
    const auto it = std::find_if(l.stock.begin(), l.stock.end(), [&](const auto& s) { return s.second == piece && l.sections[s.first].tree == lead; });
    if (it == l.stock.end()) return v;
    const long at = it - l.stock.begin(), size = long(l.stock.size());
    auto add = [&](long i) {
        if (i >= 0 && i < size && l.sections[l.stock[size_t(i)].first].tree == lead && l.sections[l.stock[size_t(i)].first].parent == l.sections[it->first].parent) v.push_back(l.stock[size_t(i)].second);
    };
    for (long d = 1; d <= n; ++d) { add(at + d); if (d == 1) add(at - 1); }
    return v;
}
Laid lay(const Tree& t, uint64_t at) {
    Laid out;
    if (t.pieces > kMostStock || t.top.size() > 0xFFFF) return out;
    const size_t first = t.nodes.size() * kNode;   // the section all others are in, after them
    size_t kids = t.top.size() + 1, size = first + kNode;
    for (const Node& n : t.nodes) kids += n.kids.size();
    const size_t refs = size;
    size += kids * 8;
    const size_t entries = size;
    size += (t.pieces + t.again) * kEntry;
    out.stock = size;
    size += t.pieces * 8;
    std::vector<uint8_t>& b = out.bytes;
    b.resize(size);
    size_t ref = refs, entry = entries;
    std::vector<std::pair<uint32_t, uint32_t>> stock;
    auto list = [&](size_t field, size_t where, size_t n) {
        if (!n) return;
        set<uint64_t>(b, field, at + where), set<uint16_t>(b, field + 8, uint16_t(n)), set<uint16_t>(b, field + 10, uint16_t(n));
    };
    for (size_t i = 0; i < t.nodes.size(); ++i) {
        const Node& n = t.nodes[i];
        const size_t me = i * kNode;
        set<uint32_t>(b, me, n.key), set<uint32_t>(b, me + 4, n.kids.empty() ? kGrid : kMenu);
        list(me + 0x18, ref, n.kids.size()), list(me + 0x28, entry, n.items.size());
        for (const int k : n.kids) set<uint64_t>(b, ref, at + size_t(k) * kNode), ref += 8;
        for (const uint32_t it : n.items) {
            set<uint32_t>(b, entry, it), set<uint32_t>(b, entry + 4, kItem), entry += kEntry;
            if (!n.all) stock.push_back({it, n.key});  // the store has it once, in its color
        }
    }
    set<uint32_t>(b, first, kFirstSection), set<uint32_t>(b, first + 4, kMenu), list(first + 0x18, ref, t.top.size());
    for (const int k : t.top) set<uint64_t>(b, ref, at + size_t(k) * kNode), ref += 8;
    out.roots = ref, out.rootCount = 1;
    set<uint64_t>(b, ref, at + first);
    std::sort(stock.begin(), stock.end());
    out.stockCount = uint16_t(stock.size());
    for (size_t i = 0; i < stock.size(); ++i) set<uint32_t>(b, out.stock + i * 8, stock[i].first), set<uint32_t>(b, out.stock + i * 8 + 4, stock[i].second);
    return out;
}

Found look(const std::vector<uint8_t>& kinds, uint32_t kind, uint32_t first, const Reader& mem) {
    Found f;
    struct List { uint64_t at = 0; uint16_t n = 0; };
    size_t a = 0, z = kinds.size() / 40;
    while (a < z) { const size_t m = (a + z) / 2; if (get<uint32_t>(kinds, m * 40) < kind) a = m + 1; else z = m; }
    if (a * 40 >= kinds.size() || get<uint32_t>(kinds, a * 40) != kind) return f;
    f.kind = true;
    auto below = [&](const List& l) { std::vector<uint64_t> v(l.n); if (l.n && !mem(l.at, v.data(), l.n * 8u)) v.clear(); return v; };
    auto part = [](const std::vector<uint8_t>& b, size_t at) { return List{get<uint64_t>(b, at), get<uint16_t>(b, at + 8)}; };
    int left = 20000;                              // sections looked at, at most
    std::function<uint64_t(uint64_t)> find = [&](uint64_t node) -> uint64_t {
        std::vector<uint8_t> b(kNode);
        if (--left < 0 || !mem(node, b.data(), kNode)) return 0;
        if (get<uint32_t>(b, 0) == first) return node;
        for (const uint64_t k : below(part(b, 0x18))) if (const uint64_t in = find(k)) return in;
        return 0;
    };
    std::function<void(uint64_t)> count = [&](uint64_t node) {
        std::vector<uint8_t> b(kNode);
        if (--left < 0 || !mem(node, b.data(), kNode)) return;
        const auto kids = below(part(b, 0x18));
        const int own = part(b, 0x28).n;
        f.pieces += own, f.lists += own > 0, f.empty += !own && kids.empty();
        for (const uint64_t k : kids) count(k);
    };
    const auto roots = below({get<uint64_t>(kinds, a * 40 + 8), get<uint16_t>(kinds, a * 40 + 16)});
    f.roots = int(roots.size());
    if (!roots.empty()) mem(roots[0], &f.root, 4);
    uint64_t at = 0;
    for (const uint64_t r : roots) if (!at) at = find(r);
    std::vector<uint8_t> b(kNode);
    if (!at || !mem(at, b.data(), kNode)) return f;
    f.first = true, f.shows = get<uint32_t>(b, 4), f.sections = part(b, 0x18).n;
    left = 20000, count(at);
    return f;
}

std::vector<uint8_t> with(const std::vector<uint8_t>& table, size_t size, const std::vector<uint8_t>& row) {
    std::vector<uint8_t> v = table;
    const uint32_t key = get<uint32_t>(row, 0);
    size_t i = 0;
    while (i * size < v.size() && get<uint32_t>(v, i * size) < key) ++i;
    const auto to = v.begin() + long(i * size);
    if (i * size < v.size() && get<uint32_t>(v, i * size) == key) std::copy(row.begin(), row.end(), to);
    else v.insert(to, row.begin(), row.end());
    return v;
}

namespace {
// TABLE with ROWS (each beginning with its key, in order) put in; one that's there already with that key is replaced.
std::vector<uint8_t> merged(const std::vector<uint8_t>& table, size_t size, const std::vector<std::vector<uint8_t>>& rows) {
    std::vector<uint8_t> v;
    v.reserve(table.size() + rows.size() * size);
    size_t i = 0;
    for (const auto& r : rows) {
        const uint32_t key = get<uint32_t>(r, 0);
        const size_t from = i;
        while (i < table.size() && get<uint32_t>(table, i) < key) i += size;
        v.insert(v.end(), table.begin() + long(from), table.begin() + long(i));
        if (i < table.size() && get<uint32_t>(table, i) == key) i += size;
        v.insert(v.end(), r.begin(), r.end());
    }
    v.insert(v.end(), table.begin() + long(i), table.end());
    return v;
}
bool holds(const std::vector<uint8_t>& table, size_t size, uint32_t key) {
    size_t a = 0, z = table.size() / size;
    while (a < z) { const size_t m = (a + z) / 2; if (get<uint32_t>(table, m * size) < key) a = m + 1; else z = m; }
    return a * size < table.size() && get<uint32_t>(table, a * size) == key;
}
}  // namespace
Prices prices(const std::vector<uint8_t>& bundles, const std::vector<uint8_t>& costs, std::vector<uint32_t> pieces, const std::function<bool(uint32_t)>& made, uint64_t at, size_t most) {
    constexpr size_t kBundle = 64, kCost = 40, kOne = 48;
    constexpr uint32_t kFree = 0x3B79583B, kAPrice = 0x537EE473, kPlain = 0xE4DF46D5;
    Prices out;
    std::sort(pieces.begin(), pieces.end());
    pieces.erase(std::unique(pieces.begin(), pieces.end()), pieces.end());
    out.more.resize(16 + kOne);  // a word, then the price of nothing
    set<uint32_t>(out.more, 0, kPlain), set<uint32_t>(out.more, 16, kFree), set<uint32_t>(out.more, 20, 1u), set<uint32_t>(out.more, 24, kAPrice);
    auto list = [](std::vector<uint8_t>& r, size_t field, uint64_t to) { set<uint64_t>(r, field, to), set<uint16_t>(r, field + 8, uint16_t(1)), set<uint16_t>(r, field + 10, uint16_t(1)); };
    size_t nb = bundles.size() / kBundle, nc = costs.size() / kCost;
    std::vector<std::vector<uint8_t>> b, c;
    for (const uint32_t it : pieces) {
        const bool hasBundle = holds(bundles, kBundle, it), hasCost = holds(costs, kCost, it);
        if ((!hasBundle && nb >= most) || (!hasCost && nc >= most)) { ++out.left; continue; }
        if (!hasBundle || made(it)) {
            const size_t e = out.more.size();
            out.more.resize(e + kOne);
            set<uint32_t>(out.more, e, it), out.more[e + 4] = 1, set<uint16_t>(out.more, e + 6, uint16_t(1));  // itself, put on, one of it
            std::vector<uint8_t> r(kBundle);
            set<uint32_t>(r, 0, it), set<uint32_t>(r, 8, it), list(r, 0x20, at + e), list(r, 0x30, at);
            b.push_back(std::move(r)), nb += !hasBundle, ++out.made;
        }
        std::vector<uint8_t> r(kCost);
        set<uint32_t>(r, 0, it), set<uint32_t>(r, 0x10, it), list(r, 0x18, at + 16);
        c.push_back(std::move(r)), nc += !hasCost, ++out.free;
    }
    out.bundles = merged(bundles, kBundle, b), out.costs = merged(costs, kCost, c);
    return out;
}

// ---- the list ------------------------------------------------------------------------------------------------------------------
namespace {
Lists g_lists;
std::string g_listsWhy;
std::vector<std::pair<uint32_t, const char*>> g_texts;  // sorted
void texts() {
    std::set<uint32_t> split;
    for (const Section& s : g_lists.sections) {
        g_texts.push_back({s.key, s.name});
        if (s.parent != ~0u && colour(s.name) && split.insert(s.parent).second) g_texts.push_back({allKey(g_lists.sections[s.parent].key), "All"});
    }
}
}  // namespace
}  // namespace store
}  // namespace studio

#if defined(_WIN32) && defined(_MSC_VER)
namespace studio {
namespace store {
const Lists& lists() {
    static std::once_flag once;
    std::call_once(once, [] {
        HMODULE me = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&g_lists), &me);
        const HRSRC r = me ? FindResourceW(me, MAKEINTRESOURCEW(405), MAKEINTRESOURCEW(10)) : nullptr;  // OutfitBodyManager.rc
        const HGLOBAL mem = r ? LoadResource(me, r) : nullptr;
        const void* at = mem ? LockResource(mem) : nullptr;
        if (!at) g_listsWhy = "this build has no list of sections";
        else read(static_cast<const uint8_t*>(at), SizeofResource(me, r), &g_lists, &g_listsWhy);
        texts();
        std::sort(g_texts.begin(), g_texts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (!g_listsWhy.empty()) util::log("studio: %s", g_listsWhy.c_str());
    });
    return g_lists;
}
const char* text(uint32_t key) {
    const auto at = std::lower_bound(g_texts.begin(), g_texts.end(), key, [](const auto& a, uint32_t b) { return a.first < b; });
    return at != g_texts.end() && at->first == key ? at->second : salon::text(key);
}

namespace {
constexpr uintptr_t kCatalogue = 0xABB8E50, kPrices = 0xABB9AA8;
bool mem(uintptr_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) && got == n;
}
bool put(uintptr_t at, const void* from, size_t n) { return at >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, n, nullptr) != 0; }
// A visit's memory stays for the next visit too, in case something of the game still looks at it, and goes with the one after.
std::vector<void*> g_rooms, g_roomsBefore;
uint8_t* room(size_t n) {
    void* const p = VirtualAlloc(nullptr, n ? n : 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (p) g_rooms.push_back(p);
    return static_cast<uint8_t*>(p);
}
// One of the game's tables, ours in its place for a visit. The game's own is never written to.
struct Swap {
    const char* what;
    uintptr_t object, field;
    size_t entry;
    uint64_t at = 0, was = 0, ours = 0;
    uint16_t wasCount = 0;
    bool open(std::vector<uint8_t>* table) {
        uint64_t root = 0;
        if (!mem(reinterpret_cast<uintptr_t>(getGameBase()) + object, &root, 8) || !mem(root + field, &was, 8) || !mem(root + field + 8, &wasCount, 2) || !wasCount) return false;
        at = root + field;
        table->resize(size_t(wasCount) * entry);
        if (!mem(was, table->data(), table->size())) return false;
        for (size_t i = 1; i < wasCount; ++i) if (get<uint32_t>(*table, i * entry) <= get<uint32_t>(*table, (i - 1) * entry)) return false;  // not the table this knows
        return true;
    }
    bool swap(const std::vector<uint8_t>& table) {
        uint8_t* const own = room(table.size());
        const auto n = uint16_t(table.size() / entry);
        if (!own || table.size() / entry > 0xFFFF) return false;
        memcpy(own, table.data(), table.size());
        ours = reinterpret_cast<uint64_t>(own);
        // The longer one first, then its length: a search in between misses at worst
        return put(at, &ours, 8) && put(at + 8, &n, 2);
    }
    void back() {
        uint64_t now = 0;
        if (!ours) return;
        if (mem(at, &now, 8) && now == ours) put(at + 8, &wasCount, 2), put(at, &was, 8);
        else util::log("studio: the game's %s aren't ours any more: left as they are", what);
        ours = 0;  // (its memory stays: something may still be reading it)
    }
};
Swap g_kinds{"kinds of stores", kCatalogue, 0x10, 40}, g_stocks{"stores' stock", kCatalogue, 0x20, 24}, g_stores{"stores", kCatalogue, 0x30, 40}, g_bundles{"pieces for sale", kPrices, 0x18, 64}, g_costs{"prices", kPrices, 0x30, 40};
}  // namespace

bool in(bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string* why) {
    if (lists().sections.empty()) return *why = g_listsWhy, false;
    return inLists(lists(), male, has, pieces, why);
}
bool inLists(const Lists& l_, bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string* why) {
    static const bool unload = util::onPluginUnload(&out);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    out();
    for (void* p : g_roomsBefore) VirtualFree(p, 0, MEM_RELEASE);
    g_roomsBefore.swap(g_rooms), g_rooms.clear();
    const Tree t = tree(l_, male ? 1 : 2, has);
    *pieces = t.pieces;
    const size_t size = lay(t, 0).bytes.size();
    uint8_t* const at = size ? room(size) : nullptr;
    if (!at) return *why = "there are too many pieces for one store", false;
    const Laid l = lay(t, reinterpret_cast<uint64_t>(at));
    memcpy(at, l.bytes.data(), size);
    std::vector<uint8_t> kinds, stocks, bundles, costs;
    if (!g_kinds.open(&kinds) || !g_stocks.open(&stocks) || !g_bundles.open(&bundles) || !g_costs.open(&costs)) return *why = "the game's stores aren't as expected", false;
    std::vector<uint32_t> stock;
    for (const Node& n : t.nodes) if (!n.all) stock.insert(stock.end(), n.items.begin(), n.items.end());
    uint8_t* const more = room(16 + 48 + stock.size() * 48);
    if (!more) return *why = "there's no memory for it", false;
    const Prices p = prices(bundles, costs, stock, [](uint32_t it) { return piece(it) != nullptr; }, reinterpret_cast<uint64_t>(more));
    memcpy(more, p.more.data(), p.more.size());
    const uint32_t kind = male ? kKindJason : kKindLucia;
    std::vector<uint8_t> k(40), s(24), o(40), stores;  // o: the store itself. It has its kind's stock and nothing of its own beside it
    set<uint32_t>(k, 0, kind), set<uint64_t>(k, 8, reinterpret_cast<uint64_t>(at) + l.roots), set<uint16_t>(k, 16, l.rootCount), set<uint16_t>(k, 18, l.rootCount);
    set<uint32_t>(s, 0, kind), set<uint64_t>(s, 8, reinterpret_cast<uint64_t>(at) + l.stock), set<uint16_t>(s, 16, l.stockCount), set<uint16_t>(s, 18, l.stockCount);
    set<uint32_t>(o, 0, male ? kStoreJason : kStoreLucia), set<uint32_t>(o, 4, kind);
    const bool ok = g_bundles.swap(p.bundles) && g_costs.swap(p.costs) && g_stocks.swap(with(stocks, 24, s)) && g_kinds.swap(with(kinds, 40, k)) &&
                    (!g_stores.open(&stores) || g_stores.swap(with(stores, 40, o)));
    util::log("studio: our store for %s: %zu pieces in %zu sections and lists; %d free, %d of them made here, %d without room; the game's %zu kinds of stores, %zu prices", male ? "Jason" : "Lucia", t.pieces,
              t.nodes.size(), p.free, p.made, p.left, kinds.size() / 40, costs.size() / 40);
    if (!ok) return out(), *why = "the game's stores can't be added to on this setup", false;
    // Looked at as the page will: the game's own wardrobe first, to compare
    auto now = [](const Swap& t) { std::vector<uint8_t> v; uint64_t a = 0; uint16_t n = 0; if (mem(t.at, &a, 8) && mem(t.at + 8, &n, 2)) v.resize(size_t(n) * t.entry), mem(a, v.data(), v.size()); return v; };
    const Found own = look(now(g_kinds), male ? 0x584369CBu : 0xD1F7F979u, kFirstSection, mem), is = look(now(g_kinds), kind, kFirstSection, mem);
    for (const auto& [name, f] : {std::pair<const char*, const Found&>{"the wardrobe at home", own}, {"our store", is}})
        util::log("studio: %s, as a page finds it: %s, %d at the top (%08X), its first section %s (shows as %08X): %d sections in it, %d lists, %d pieces, %d empty", name, f.kind ? "there" : "NOT there", f.roots, f.root,
                  f.first ? "there" : "NOT there", f.shows, f.sections, f.lists, f.pieces, f.empty);
    util::log("studio: the game's own stores: %zu, ours is %s", stores.size() / 40, g_stores.ours ? "beside them" : "NOT beside them");
    if (!is.first || !is.sections || size_t(is.pieces) != t.pieces + t.again) return out(), *why = "the store came out empty, so its menu would have nothing in it", false;
    piecesOpen(stock);
    return true;
}
bool shopIn(bool male, bool ink, const std::vector<shops::Want>& wants, const std::vector<shops::Section>& sections, const std::function<uint32_t(uint32_t)>& slotOf,
            const std::function<bool(const std::vector<shops::Made>&, std::vector<uint32_t>* in, std::string* why)>& in, size_t* pieces, shops::Tree* has, std::string* why) {
    static const bool unload = util::onPluginUnload(&out);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    out();
    for (void* p : g_roomsBefore) VirtualFree(p, 0, MEM_RELEASE);
    g_roomsBefore.swap(g_rooms), g_rooms.clear();
    const uint32_t kind = ink ? shops::kParlor[male] : shops::kBarber[male];
    std::vector<uint8_t> kinds, stocks, bundles, costs, stores;
    if (!g_kinds.open(&kinds) || !g_stocks.open(&stocks)) return *why = "the game's stores aren't as expected", false;
    const shops::Tree game = shops::read(kinds, kind, mem);
    if (!game.ok()) return *why = "the game's own list for it isn't as expected", false;
    std::vector<shops::Tree> others;
    for (const uint32_t k : ink ? std::vector<uint32_t>{shops::kParlor[!male]} : std::vector<uint32_t>{shops::kBarber[!male], shops::kNails}) others.push_back(shops::read(kinds, k, mem));
    shops::Put p = shops::put(game, others, wants, sections, slotOf);
    std::vector<uint32_t> is;
    if (!in(p.made, &is, why)) return false;
    std::set<uint32_t> lost;
    for (const shops::Made& m : p.made) if (!std::binary_search(is.begin(), is.end(), m.item)) lost.insert(m.item);
    std::vector<uint32_t> all;
    for (shops::Node& n : p.tree.nodes) {
        if (!lost.empty()) n.items.erase(std::remove_if(n.items.begin(), n.items.end(), [&](const auto& e) { uint32_t id; memcpy(&id, e.data(), 4); return lost.count(id) != 0; }), n.items.end());
        for (const auto& e : n.items) { uint32_t id; memcpy(&id, e.data(), 4); all.push_back(id); }
    }
    std::vector<std::pair<uint32_t, uint32_t>> stock;
    std::vector<uint8_t> k(40), s(24), o(40);
    set<uint32_t>(s, 0, kind);
    for (size_t i = 0; i < stocks.size(); i += 24) {
        if (get<uint32_t>(stocks, i) != kind) continue;
        std::copy(stocks.begin() + long(i), stocks.begin() + long(i) + 24, s.begin());
        stock.resize(get<uint16_t>(stocks, i + 16));
        static_assert(sizeof(stock[0]) == 8, "a piece and its section");
        if (!stock.empty() && !mem(get<uint64_t>(stocks, i + 8), stock.data(), stock.size() * 8)) return *why = "the game's own stock for it can't be read", false;
    }
    for (size_t i = 0; i < kinds.size(); i += 40) if (get<uint32_t>(kinds, i) == kind) std::copy(kinds.begin() + long(i), kinds.begin() + long(i) + 40, k.begin());
    const size_t size = shops::lay(p.tree, stock, 0).bytes.size();
    uint8_t* const at = size ? room(size) : nullptr;
    if (!at) return *why = "there are too many pieces for one store", false;
    const Laid l = shops::lay(p.tree, stock, reinterpret_cast<uint64_t>(at));
    memcpy(at, l.bytes.data(), size);
    set<uint64_t>(k, 8, reinterpret_cast<uint64_t>(at) + l.roots), set<uint16_t>(k, 16, l.rootCount), set<uint16_t>(k, 18, l.rootCount);
    set<uint64_t>(s, 8, reinterpret_cast<uint64_t>(at) + l.stock), set<uint16_t>(s, 16, l.stockCount), set<uint16_t>(s, 18, l.stockCount);
    set<uint32_t>(o, 0, shops::kStore[ink][male]), set<uint32_t>(o, 4, kind);
    if (!g_bundles.open(&bundles) || !g_costs.open(&costs)) return *why = "the game's prices aren't as expected", false;
    for (const auto& x : stock) all.push_back(x.first);
    std::sort(all.begin(), all.end()), all.erase(std::unique(all.begin(), all.end()), all.end());
    uint8_t* const more = room(16 + 48 + all.size() * 48);
    if (!more) return *why = "there's no memory for it", false;
    const Prices pr = prices(bundles, costs, all, [](uint32_t it) { return piece(it) != nullptr; }, reinterpret_cast<uint64_t>(more));
    memcpy(more, pr.more.data(), pr.more.size());
    const bool ok = g_stores.open(&stores) && g_bundles.swap(pr.bundles) && g_costs.swap(pr.costs) && g_stocks.swap(with(stocks, 24, s)) && g_kinds.swap(with(kinds, 40, k)) && g_stores.swap(with(stores, 40, o));
    if (!ok) return out(), *why = "the game's stores can't be added to on this setup", false;
    std::vector<uint8_t> now(size_t(kinds.size() / 40) * 40);
    uint64_t a = 0;
    if (!mem(g_kinds.at, &a, 8) || !mem(a, now.data(), now.size())) now.clear();
    const uint32_t root = p.tree.nodes[size_t(p.tree.top[0])].key();
    const Found own = look(kinds, kind, root, mem), found = look(now, kind, root, mem);
    util::log("salon: the game's own list %08X has %d pieces in %d lists, %d sections at the top; with ours %d in %d, %d at the top: %zu were there, %zu put in, %zu without a place, %zu the game took no more of; %zu in stock, %d free; the game says the place of %zu of its own; %zu of ours are beside their list only", kind, own.pieces, own.lists,
              own.sections, found.pieces, found.lists, found.sections, p.there, p.added - lost.size(), p.without, lost.size(), size_t(l.stockCount), pr.free, p.known, p.placed);
    if (!found.first || found.pieces < own.pieces) return out(), *why = "the store came out empty, so its menu would have nothing in it", false;
    *pieces = size_t(found.pieces);
    *has = std::move(p.tree);
    piecesOpen(all);
    return true;
}
void out() {
    for (Swap* s : {&g_stores, &g_kinds, &g_stocks, &g_costs, &g_bundles}) s->back();
    piecesOpen({});
}
}  // namespace store
}  // namespace studio
#else
namespace studio {
namespace store {
const Lists& lists() {
#ifdef OBM_TEST
    if (g_lists.sections.empty() && !sim.sections.empty()) {
        read(reinterpret_cast<const uint8_t*>(sim.sections.data()), sim.sections.size(), &g_lists, &g_listsWhy);
        texts();
    }
#endif
    return g_lists;
}
const char* text(uint32_t key) {
    for (const auto& t : g_texts) if (t.first == key) return t.second;
    return salon::text(key);
}
#ifdef OBM_TEST
bool in(bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string* why) {
    if (sim.sections.empty()) return *why = "not in this test", false;
    *pieces = tree(lists(), male ? 1 : 2, has).pieces;
    return sim.stocked = true;
}
bool shopIn(bool male, bool ink, const std::vector<shops::Want>& wants, const std::vector<shops::Section>& sections, const std::function<uint32_t(uint32_t)>& slotOf,
            const std::function<bool(const std::vector<shops::Made>&, std::vector<uint32_t>* in, std::string* why)>& in, size_t* pieces, shops::Tree* has, std::string* why) {
    if (!sim.shop) return *why = "not in this test", false;
    shops::Put p = shops::put(sim.shop(ink, male), {}, wants, sections, slotOf);
    std::vector<uint32_t> is;
    if (!in(p.made, &is, why)) return false;
    *has = std::move(p.tree);
    return *pieces = p.there + p.added, sim.stocked = true;
}
bool inLists(const Lists& l, bool male, const std::function<bool(uint32_t)>& has, size_t* pieces, std::string*) { return *pieces = tree(l, male ? 1 : 2, has).pieces, sim.stocked = true; }
void out() { sim.stocked = false; }
#else
bool in(bool, const std::function<bool(uint32_t)>&, size_t*, std::string* why) { return *why = "not in this build", false; }
bool inLists(const Lists&, bool, const std::function<bool(uint32_t)>&, size_t*, std::string* why) { return *why = "not in this build", false; }
bool shopIn(bool, bool, const std::vector<shops::Want>&, const std::vector<shops::Section>&, const std::function<uint32_t(uint32_t)>&,
            const std::function<bool(const std::vector<shops::Made>&, std::vector<uint32_t>*, std::string*)>&, size_t*, shops::Tree*, std::string* why) { return *why = "not in this build", false; }
void out() {}
#endif
}  // namespace store
}  // namespace studio
#endif
