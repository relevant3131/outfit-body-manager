// SolaceVI 2.0.0 beta 27 - what's on only for now (see fornow.h).
#include "fornow.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace fornow {
namespace {
bool hairKind(const Worn& x) { return wardrobe::headHair(x.item, x.cat) || metaped::name(x.cat) == "haircolor"; }
bool selfKind(const Worn& x) { return !hairKind(x) && wardrobe::selfPiece(x.item, x.cat); }
bool samePlace(const Worn& a, const Worn& b) {
    if (a.cat == b.cat) return true;
    if (hairKind(a) || hairKind(b) || selfKind(a) || selfKind(b)) return false;
    return (wardrobe::covers(a.item, a.cat) & wardrobe::covers(b.item, b.cat)) != 0;
}
// 2.0.1: closer than samePlace: a tank top on isn't in the place of a missing jacket, a skirt is in the place of missing pants.
bool takesPlace(const Worn& a, const Worn& b) {
    const auto place = [](const Worn& x) {
        std::string n = metaped::name(x.cat);
        for (const char* pre : {"proxy", "alt"}) if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
        return n;
    };
    const auto part = [](const std::string& n) {  // 1 legs, 2 a top, 4 over it
        static const std::map<std::string, int> kPart = {{"pants", 1}, {"shorts", 1}, {"skirts", 1}, {"dress", 3}, {"costume", 3}, {"cycling", 3},
                                                         {"tshirts", 2}, {"shirts", 2}, {"tanktops", 2}, {"jackets", 4}, {"coats", 4}};
        const auto it = kPart.find(n);
        return it == kPart.end() ? 0 : it->second;
    };
    const std::string p = place(a), q = place(b);
    return p == q || (part(p) & part(q)) != 0;
}
bool otherVersion(const Worn& a, const Worn& b) { return a.key.lo && b.key.lo && a.key.lo != b.key.lo; }
bool in(const std::map<uint32_t, Worn>& v, const Worn& x) { return v.count(x.item) || (x.key.lo && v.count(uint32_t(x.key.lo))); }
// What a token of an outfit is about: "=item:place:key", "under:item:place:key", "picked:item" or the item alone. 0: none of those.
uint32_t itemOf(const std::string& t, std::string* kind) {
    size_t at = 0;
    *kind = "";
    for (const char* k : {"=", "under:", "picked:"}) if (t.rfind(k, 0) == 0) *kind = k, at = strlen(k);
    const std::string s = t.substr(at, 8);
    if (s.size() != 8 || s.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) return 0;
    if (t.size() > at + 8 && (t[at + 8] != ':' || kind->empty())) return 0;
    return uint32_t(strtoul(s.c_str(), nullptr, 16));
}
std::vector<std::string> tokens(const std::string& outfit) {
    std::vector<std::string> v;
    for (const std::string& raw : util::split(outfit, ',')) if (std::string t = util::trim(raw); !t.empty()) v.push_back(t);
    return v;
}
// 2.0.2 (Hanna, 1 Jan: "make sure the outfit we have saved already only remembers what was on that outfit"): clothes that came on while a save
// went on and aren't in it. Not what the game files with the body, which older saves say nothing of, and not where a piece of the save is
// missing: it can have gone on as another item.
bool cameAlong(const Marks& m, const std::map<uint32_t, Worn>& on, const Worn& x) {
    if (m.save.empty() || hairKind(x) || selfKind(x) || wardrobe::baseClothes(x.item, x.cat) || wardrobe::putOnLately(x.item, 60.0)) return false;
    return std::none_of(m.save.begin(), m.save.end(), [&](const Worn& y) { return y.item == x.item || uint32_t(y.key.lo) == x.item || (!on.count(y.item) && samePlace(x, y)); });
}
}  // namespace

bool tracked(const Worn& x) {
    return x.item && x.cat && !metaped::buildPart(x.cat) && (wardrobe::clothing(x.item, x.cat) || wardrobe::loosePiece(x.item, x.cat) || hairKind(x) || selfKind(x));
}
Marks& of(int w) {
    static Marks m[2];
    return m[w == 1];
}
void start(Marks* m, const std::vector<Worn>& pieces, bool fresh) {
    *m = Marks{};
    m->ready = m->landing = true, m->fresh = fresh;
    for (const Worn& x : pieces) if (tracked(x)) (wardrobe::notHere(x) ? m->missing : m->known).emplace(x.item, x);
}
bool seen(Marks* m, const std::vector<Worn>& all, bool yours, const std::function<bool(const Worn&)>& known) {
    std::map<uint32_t, Worn> on;
    for (const Worn& x : all) if (tracked(x)) on.emplace(x.item, x);
    if (!m->ready) {
        m->ready = true, m->known = on;
        return false;
    }
    const bool fresh = m->fresh;
    m->fresh = false;
    bool changed = false;
    std::vector<Worn> moved;  // what came or went by a change of yours: what was kept for its place is over
    for (auto it = m->loose.begin(); it != m->loose.end();) {
        if (on.count(it->first)) { ++it; continue; }
        if (yours) moved.push_back(it->second);
        it = m->loose.erase(it), changed = true;
    }
    for (auto it = m->known.begin(); it != m->known.end();) {
        if (on.count(it->first)) { ++it; continue; }
        if (wardrobe::notHere(it->second)) m->missing[it->first] = it->second, changed = true;  // (the game couldn't be asked when the session began)
        else if (yours) moved.push_back(it->second);
        else m->away[it->first] = it->second, changed = true;
        it = m->known.erase(it);
    }
    for (const auto& [item, x] : on) {
        if (m->loose.count(item)) continue;
        const auto k = m->known.find(item);
        if (k != m->known.end()) {
            if (!otherVersion(k->second, x)) { if (!k->second.key.lo) k->second = x; continue; }
            if (yours) { k->second = x; continue; }
            m->away[item] = k->second, m->loose[item] = x, m->known.erase(k), changed = true;  // the same piece in another version
            continue;
        }
        if (yours && !(m->landing && cameAlong(*m, on, x))) { m->known[item] = x, moved.push_back(x); continue; }
        const auto a = m->away.find(item);
        if (a != m->away.end() && !otherVersion(a->second, x)) { m->known[item] = x, m->away.erase(a), changed = true; continue; }  // back again
        if ((wardrobe::putOnLately(item, 60.0) && !wardrobe::followed(item)) || (fresh && known && known(x))) { m->known[item] = x; continue; }
        m->loose[item] = x, changed = true;
    }
    const auto drop = [&](const std::function<bool(const Worn&)>& is) {
        for (auto it = m->away.begin(); it != m->away.end();) if (is(it->second)) it = m->away.erase(it), changed = true; else ++it;
    };
    for (auto it = m->missing.begin(); it != m->missing.end();) if (on.count(it->first)) it = m->missing.erase(it), changed = true; else ++it;
    if (!m->missing.empty() && !m->landing) {
        for (auto it = m->instead.begin(); it != m->instead.end();) if (on.count(*it)) ++it; else it = m->instead.erase(it);
        const bool none = yours && std::none_of(on.begin(), on.end(), [](const auto& x) { return wardrobe::clothing(x.second.item, x.second.cat); }) &&
                          std::any_of(moved.begin(), moved.end(), [](const Worn& x) { return wardrobe::clothing(x.item, x.cat); });  // everything taken off here
        for (auto it = m->missing.begin(); it != m->missing.end();) {
            const Worn& x = it->second;
            const bool over = std::any_of(m->known.begin(), m->known.end(), [&](const auto& y) { return !m->instead.count(y.first) && takesPlace(x, y.second); });
            if (over || (none && !hairKind(x) && !selfKind(x))) it = m->missing.erase(it), changed = true; else ++it;
        }
    }
    if (m->landing) {
        m->instead.clear(), m->landing = false, m->save.clear();
        for (const auto& x : m->missing) for (const auto& y : on) if (takesPlace(x.second, y.second)) m->instead.insert(y.first);
    }
    if (!moved.empty() && !m->away.empty()) {
        drop([&](const Worn& x) { return std::any_of(moved.begin(), moved.end(), [&](const Worn& y) { return samePlace(x, y); }); });
        const auto cloth = [](const Worn& x) { return wardrobe::clothing(x.item, x.cat); };
        const bool dressed = std::any_of(on.begin(), on.end(), [&](const auto& x) { return cloth(x.second); });
        if (!dressed && std::any_of(moved.begin(), moved.end(), cloth)) drop([](const Worn& x) { return !hairKind(x) && !selfKind(x); });  // everything taken off here
    }
    if (changed && !yours) {
        std::string l, a;
        for (const auto& x : m->loose) l += util::fmt(" %08X", x.first);
        for (const auto& x : m->away) a += util::fmt(" %08X", x.first);
        static std::string last;
        if (l + "|" + a != last) last = l + "|" + a, util::log("for now: put on by the game or another mod and not saved:%s; yours and not on:%s", l.empty() ? " none" : l.c_str(), a.empty() ? " none" : a.c_str());
    }
    return changed;
}
void onlyThese(Marks* m, const std::vector<Worn>& pieces) { m->save = pieces; }
void another(Marks* m, const std::vector<Worn>& all) {
    std::map<uint32_t, Worn> loose;
    loose.swap(m->loose);
    start(m, all);
    for (const auto& x : loose) if (m->known.erase(x.first)) m->loose.insert(x);
}
void saved(Marks* m, bool clothes, bool hair, bool self) {
    const auto is = [&](const Worn& x) { return hairKind(x) ? hair : selfKind(x) ? self : clothes; };
    for (auto it = m->loose.begin(); it != m->loose.end();) if (is(it->second)) m->known.insert(*it), it = m->loose.erase(it); else ++it;
    for (auto it = m->away.begin(); it != m->away.end();) if (is(it->second)) it = m->away.erase(it); else ++it;
}
void putOn(Marks* m, const std::vector<Worn>& pieces, const std::vector<Worn>& missing, bool clothes, bool hair, bool self) {
    for (const Worn& x : pieces) if (const auto it = m->loose.find(x.item); it != m->loose.end()) m->known.insert(*it), m->loose.erase(it);
    std::map<uint32_t, Worn> loose;
    loose.swap(m->loose);
    saved(m, clothes, hair, self);
    loose.swap(m->loose);
    savedWithout(m, {}, clothes, hair, self);
    for (const Worn& x : missing) if (tracked(x)) m->missing.emplace(x.item, x);
    m->instead.clear(), m->landing = true;
    if (clothes) onlyThese(m, pieces); else m->save.clear();
}
std::vector<Worn> stillIn(const Marks& m, const std::vector<Worn>& on, const std::function<bool(const Worn&)>& over, std::set<uint32_t>* by) {
    std::vector<Worn> v;
    for (const auto& x : m.missing) {
        std::vector<uint32_t> there;
        for (const Worn& y : on) if (tracked(y) && takesPlace(x.second, y)) there.push_back(y.item);
        if (!there.empty() && (!over(x.second) || !std::all_of(there.begin(), there.end(), [&m](uint32_t i) { return m.instead.count(i) != 0; }))) continue;
        v.push_back(x.second);
        by->insert(there.begin(), there.end());
    }
    return v;
}
void savedWithout(Marks* m, const std::vector<Worn>& in, bool clothes, bool hair, bool self) {
    for (auto it = m->missing.begin(); it != m->missing.end();) {
        const Worn& x = it->second;
        const bool kind = hairKind(x) ? hair : selfKind(x) ? self : clothes;
        if (kind && std::none_of(in.begin(), in.end(), [&x](const Worn& y) { return y.item == x.item; })) it = m->missing.erase(it); else ++it;
    }
}
bool isLoose(const Marks& m, const Worn& x) { return in(m.loose, x); }
bool isAway(const Marks& m, const Worn& x) { return in(m.away, x); }
bool colour(const Marks& m) {
    const auto is = [](const auto& x) { return metaped::name(x.second.cat) == "haircolor"; };
    return std::any_of(m.loose.begin(), m.loose.end(), is) || std::any_of(m.away.begin(), m.away.end(), is);
}
std::vector<Worn> kept(const Marks& m, const std::vector<Worn>& now, const std::vector<Worn>& before) {
    if (!m.ready) return now;
    std::vector<Worn> v;
    for (const Worn& x : now) if (!isLoose(m, x)) v.push_back(x);
    for (const Worn& y : before)
        if (isAway(m, y) && std::none_of(v.begin(), v.end(), [&](const Worn& x) { return x.item == y.item; })) v.push_back(y);
    return v;
}
std::string kept(const Marks& m, const std::string& now, const std::string& before) {
    if (!m.ready || (m.loose.empty() && m.away.empty())) return now;
    const std::vector<std::string> old = tokens(before);
    std::vector<std::string> v;
    std::string kind;
    const auto any = [](const std::map<uint32_t, Worn>& of, uint32_t it) {
        if (of.count(it)) return true;
        const std::vector<uint32_t> parts = wardrobe::kitParts(it);
        return std::any_of(parts.begin(), parts.end(), [&](uint32_t p) { return of.count(p) != 0; });
    };
    const bool color = colour(m);
    for (const std::string& t : tokens(now)) {
        const uint32_t it = itemOf(t, &kind);
        if (color && t.rfind("hairdrawn:", 0) == 0) continue;
        if (!it) { v.push_back(t); continue; }
        if (any(m.loose, it)) continue;
        // an item of the game's list of what's worn that isn't seen on them piece by piece: only one that was kept, or picked here
        if (kind.empty() && !m.loose.empty() && !m.known.count(it) && wardrobe::kitParts(it).empty() && !wardrobe::putOnLately(it, 60.0) && std::find(old.begin(), old.end(), t) == old.end()) continue;
        v.push_back(t);
    }
    const auto has = [&](uint32_t item, const std::string& k) {
        std::string is;
        return std::any_of(v.begin(), v.end(), [&](const std::string& t) { return itemOf(t, &is) == item && is == k; });
    };
    for (const std::string& t : old) {
        if (color && t.rfind("hairdrawn:", 0) == 0) { v.push_back(t); continue; }
        const uint32_t it = itemOf(t, &kind);
        if (!it || !any(m.away, it) || has(it, kind)) continue;
        // where it belongs: the clothes the game files with the body stand between two marks of their own
        const auto at = std::find(v.begin(), v.end(), kind == "under:" ? "under:all" : "under:worn");
        v.insert(kind == "=" || kind == "under:" ? at : kind.empty() ? v.begin() : v.end(), t);
    }
    if (old.empty())  // nothing was kept of the look yet when somebody else changed it: what was on before that is known all the same
        for (const auto& [item, x] : m.away)
            if (x.key.lo && !has(item, "=")) v.insert(std::find(v.begin(), v.end(), "under:worn"), util::fmt("=%08X:%08X:%016llX:%08X:%d", item, x.cat, (unsigned long long)x.key.lo, x.key.hi, x.key.gender));
    std::string out;
    for (const std::string& t : v) out += (out.empty() ? "" : ",") + t;
    return out;
}
std::vector<Worn> pieces(const std::string& outfit) {
    std::vector<Worn> v;
    for (const std::string& t : tokens(outfit)) {
        if (t[0] == '=') wardrobe::savedPiece(t, &v);
        else if (std::string kind; itemOf(t, &kind) && kind == "under:") wardrobe::savedPiece("=" + t.substr(6), &v);
    }
    return v;
}
}  // namespace fornow
