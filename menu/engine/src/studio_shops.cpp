// Outfit & Body Manager 2.0.0 beta - Solace Hair Salon and Solace Tattoo Parlor on the game's own pages: what's on their shelves. See studio_shops.h.
#include "studio_shops.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace studio {
namespace shops {
namespace {
constexpr size_t kNode = 56, kEntry = 24, kKind = 40;
template <typename T> T at(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }
template <typename T> void set(uint8_t* p, T v) { memcpy(p, &v, sizeof v); }
}  // namespace
uint32_t Node::key() const { return at<uint32_t>(raw.data()); }
uint32_t Node::shows() const { return at<uint32_t>(raw.data() + 4); }

Tree read(const std::vector<uint8_t>& kinds, uint32_t kind, const store::Reader& mem) {
    Tree t;
    const uint8_t* row = nullptr;
    for (size_t i = 0; i + kKind <= kinds.size() && !row; i += kKind) if (at<uint32_t>(kinds.data() + i) == kind) row = kinds.data() + i;
    if (!row) return t;
    bool ok = true;
    const auto refs = [&](uint64_t from, uint16_t n) { std::vector<uint64_t> v(n); if (n && !mem(from, v.data(), n * 8u)) ok = false, v.clear(); return v; };
    const std::function<int(uint64_t, int, int)> take = [&](uint64_t from, int parent, int deep) -> int {
        Node n;
        if (!ok || deep > 8 || t.nodes.size() > 4000 || !mem(from, n.raw.data(), kNode)) return ok = false, -1;
        n.parent = parent;
        const uint16_t items = at<uint16_t>(n.raw.data() + 0x30);
        n.items.resize(items);
        if (items && !mem(at<uint64_t>(n.raw.data() + 0x28), n.items.data(), items * kEntry)) return ok = false, -1;
        const auto kids = refs(at<uint64_t>(n.raw.data() + 0x18), at<uint16_t>(n.raw.data() + 0x20));
        const int me = int(t.nodes.size());
        t.nodes.push_back(std::move(n));
        for (const uint64_t k : kids) if (const int kid = take(k, me, deep + 1); kid >= 0) t.nodes[size_t(me)].kids.push_back(kid);
        return me;
    };
    for (const uint64_t r : refs(at<uint64_t>(row + 8), at<uint16_t>(row + 16))) if (const int n = take(r, -1, 0); n >= 0) t.top.push_back(n);
    return ok ? t : Tree{};
}

namespace {
struct Spot { int node = -1; size_t entry = 0; };
struct Index {
    std::map<uint32_t, Spot> of, slot;                                // by piece; by where it's worn: on the longest shelf that has one
    void add(const Tree& t, int n, const std::function<uint32_t(uint32_t)>& slotOf) {
        const auto& items = t.nodes[size_t(n)].items;
        for (size_t i = 0; i < items.size(); ++i) {
            const uint32_t id = at<uint32_t>(items[i].data());
            of.emplace(id, Spot{n, i});
            const uint32_t s = slotOf(id);
            if (!s) continue;
            const auto had = slot.emplace(s, Spot{n, i});
            if (!had.second && t.nodes[size_t(had.first->second.node)].items.size() < items.size()) had.first->second = {n, i};
        }
    }
};
int shelf(const Tree& t, int n) { while (n >= 0 && t.nodes[size_t(n)].shows() == kTile && t.nodes[size_t(n)].parent >= 0) n = t.nodes[size_t(n)].parent; return n; }  // (behind a tile there's no room of its own)
}  // namespace

Put put(const Tree& game, const std::vector<Tree>& others, const std::vector<Want>& wants, const std::vector<Section>& sections, const std::function<uint32_t(uint32_t)>& slotOf) {
    Put p;
    p.tree = game;
    if (!game.ok()) return p;
    Tree& t = p.tree;
    Index is;
    for (size_t i = 0; i < t.nodes.size(); ++i) is.add(t, int(i), slotOf);
    const size_t goods = is.of.size();
    for (const auto& [id, at_] : is.of) p.known += slotOf(id) != 0;
    std::vector<Index> of(others.size());
    for (size_t k = 0; k < others.size(); ++k) for (size_t i = 0; i < others[k].nodes.size(); ++i) of[k].add(others[k], int(i), slotOf);
    std::set<uint32_t> wanted, done;
    for (const Want& w : wants) wanted.insert(w.item);
    std::map<std::pair<size_t, int>, int> lent;                       // another tree's node: ours now
    // A section of another tree with what's under it, and of its goods the wanted ones. Under the same section as the rest.
    const std::function<int(size_t, int, int)> bring = [&](size_t k, int n, int parent) -> int {
        const Node& from = others[k].nodes[size_t(n)];
        Node to;
        to.raw = from.raw, to.parent = parent, to.lent = true;
        for (const auto& e : from.items) if (wanted.count(at<uint32_t>(e.data())) && !is.of.count(at<uint32_t>(e.data()))) to.items.push_back(e);
        const int me = int(t.nodes.size());
        t.nodes.push_back(std::move(to));
        lent[{k, n}] = me;
        if (parent >= 0) t.nodes[size_t(parent)].kids.push_back(me);
        else t.top.push_back(me);
        for (const int kid : from.kids) bring(k, kid, me);
        return me;
    };
    const auto borrow = [&](size_t k, int n) {                        // the node N of tree K, with the section it's in
        if (!lent.count({k, n})) {
            int top = n;
            const auto& from = others[k].nodes;
            while (from[size_t(top)].parent >= 0 && (from[size_t(from[size_t(top)].parent)].parent >= 0 || from[size_t(top)].shows() == kTab || from[size_t(top)].shows() == kTile)) top = from[size_t(top)].parent;
            const size_t before = t.nodes.size();
            bring(k, top, t.top.size() == 1 && t.nodes[size_t(t.top[0])].items.empty() ? t.top[0] : -1);
            for (size_t i = before; i < t.nodes.size(); ++i) is.add(t, int(i), [](uint32_t) { return 0u; });
        }
        return lent.at({k, n});
    };
    struct Beside { int node = -1; std::array<uint8_t, 24> entry{}; uint32_t twin = 0; };
    std::map<uint32_t, Beside> bySlot;
    std::map<int, Beside> byKind;
    std::map<int, Beside> byList;                                     // for one whose place the game has no goods for: beside the others of its list
    std::map<std::pair<int, int>, int> tabs;                          // section, where: the tab made for it
    std::vector<std::pair<Want, bool>> late;
    const auto beside = [&](const Want& w, Beside* b) {
        const uint32_t s = slotOf(w.item);
        if (!s) return false;
        if (const auto had = bySlot.find(s); had != bySlot.end()) return *b = had->second, true;
        const auto from = [&](const Tree& tree, const Spot& at_, int node) { *b = {node, tree.nodes[size_t(at_.node)].items[at_.entry], at<uint32_t>(tree.nodes[size_t(at_.node)].items[at_.entry].data())}; bySlot[s] = *b; return true; };
        if (const auto own = is.slot.find(s); own != is.slot.end()) return from(t, own->second, own->second.node);
        for (size_t k = 0; k < others.size(); ++k)
            if (const auto o = of[k].slot.find(s); o != of[k].slot.end()) return from(others[k], o->second, borrow(k, o->second.node));
        return false;
    };
    const auto place = [&](const Want& w, const Beside& b, bool tab = false) {
        const Section& s = sections[size_t(w.section)];
        int to = shelf(t, b.node);
        if ((s.own || tab) && s.key && t.nodes[size_t(to)].parent >= 0) {
            const int up = t.nodes[size_t(to)].parent;
            const auto had = tabs.find({w.section, up});
            if (had != tabs.end()) to = had->second;
            else {
                Node n;
                set<uint32_t>(n.raw.data(), s.key), set<uint32_t>(n.raw.data() + 4, t.nodes[size_t(to)].shows());
                n.parent = up;
                to = tabs[{w.section, up}] = int(t.nodes.size());
                t.nodes.push_back(std::move(n));
                t.nodes[size_t(up)].kids.push_back(to);
            }
        }
        std::array<uint8_t, 24> e = b.entry;
        set<uint32_t>(e.data(), w.item);
        t.nodes[size_t(to)].items.push_back(e);
        ++p.added, p.made.push_back({w.item, b.twin});
    };
    for (const Want& w : wants) {
        if (!w.item || !done.insert(w.item).second) continue;
        const Section& s = sections[size_t(w.section)];
        const auto there = [&] {                                      // the others of its list may go beside it
            const auto had = is.of.find(w.item);
            if (had == is.of.end()) return false;
            const Beside b{had->second.node, t.nodes[size_t(had->second.node)].items[had->second.entry], w.item};
            byList.emplace(s.list, b);
            if (s.kind >= 0) byKind.emplace(s.kind, b);
            return ++p.there, true;
        };
        if (there()) continue;
        if (w.shop) for (size_t k = 0; k < others.size(); ++k) if (const auto o = of[k].of.find(w.item); o != of[k].of.end()) { borrow(k, o->second.node); break; }
        if (there()) continue;
        Beside b;
        const bool found = beside(w, &b);
        if (there()) continue;                                        // (it came with a section that was lent)
        if (!found) { late.push_back({w, false}); continue; }
        byList.insert_or_assign(s.list, b);                           // (one known to be worn there is the better one to stand beside)
        if (s.kind >= 0) byKind.emplace(s.kind, b);
        place(w, b);
    }
    // One no kit is there for can't be put on: only of the shops' own the game may not have said it yet, as of those it has on the shelf itself
    const bool silent = p.known * 2 < goods;
    for (const auto& [w, x] : late) {
        const Section& s = sections[size_t(w.section)];
        const auto b = byList.find(s.list);
        const auto k = byKind.find(s.kind);
        const bool listed = b != byList.end(), kind = !listed && s.kind >= 0 && s.key && k != byKind.end();
        if ((!slotOf(w.item) && !(w.shop && silent)) || !(listed || kind)) { ++p.without; continue; }
        place(w, listed ? b->second : k->second, kind), ++p.placed;
    }
    // What was lent and stayed empty isn't there
    const std::function<bool(int)> keep = [&](int n) {
        Node& x = t.nodes[size_t(n)];
        std::vector<int> kids;
        for (const int k : x.kids) if (keep(k)) kids.push_back(k);
        x.kids = std::move(kids);
        return !x.lent || !x.items.empty() || !x.kids.empty();
    };
    std::vector<int> top;
    for (const int n : t.top) if (keep(n)) top.push_back(n);
    t.top = std::move(top);
    return p;
}

store::Laid lay(const Tree& t, const std::vector<std::pair<uint32_t, uint32_t>>& stock, uint64_t base) {
    store::Laid out;
    std::vector<int> order;                                           // those that can be got to
    std::vector<int> place(t.nodes.size(), -1);
    const std::function<void(int)> walk = [&](int n) { place[size_t(n)] = int(order.size()), order.push_back(n); for (const int k : t.nodes[size_t(n)].kids) walk(k); };
    for (const int n : t.top) walk(n);
    if (order.empty()) return out;
    std::vector<std::pair<uint32_t, uint32_t>> all = stock;
    std::set<uint32_t> has;
    for (const auto& s : stock) has.insert(s.first);
    size_t kids = t.top.size(), items = 0;
    for (const int n : order) {
        const Node& x = t.nodes[size_t(n)];
        if (x.items.size() > 0xFFFF || x.kids.size() > 0xFFFF) return out;
        kids += x.kids.size(), items += x.items.size();
        for (const auto& e : x.items) if (const uint32_t id = at<uint32_t>(e.data()); has.insert(id).second) all.push_back({id, x.key()});
    }
    if (all.size() > store::kMostStock) return out;
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const size_t refs = order.size() * kNode, entries = refs + kids * 8;
    out.stock = entries + items * kEntry;
    out.bytes.resize(out.stock + all.size() * 8);
    uint8_t* const b = out.bytes.data();
    size_t ref = refs, entry = entries;
    const auto list = [&](uint8_t* field, size_t where, size_t n) { set<uint64_t>(field, n ? base + where : 0), set<uint16_t>(field + 8, uint16_t(n)), set<uint16_t>(field + 10, uint16_t(n)); };
    for (size_t i = 0; i < order.size(); ++i) {
        const Node& x = t.nodes[size_t(order[i])];
        uint8_t* const me = b + i * kNode;
        memcpy(me, x.raw.data(), kNode);
        list(me + 0x18, ref, x.kids.size()), list(me + 0x28, entry, x.items.size());
        for (const int k : x.kids) set<uint64_t>(b + ref, base + size_t(place[size_t(k)]) * kNode), ref += 8;
        for (const auto& e : x.items) memcpy(b + entry, e.data(), kEntry), entry += kEntry;
    }
    out.roots = ref, out.rootCount = uint16_t(t.top.size());
    for (const int n : t.top) set<uint64_t>(b + ref, base + size_t(place[size_t(n)]) * kNode), ref += 8;
    out.stockCount = uint16_t(all.size());
    for (size_t i = 0; i < all.size(); ++i) set<uint32_t>(b + out.stock + i * 8, all[i].first), set<uint32_t>(b + out.stock + i * 8 + 4, all[i].second);
    return out;
}
}  // namespace shops
}  // namespace studio
