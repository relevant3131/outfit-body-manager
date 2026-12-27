// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: what a visit put in the wardrobe, and what has to go again. No game
// calls in here: tests/menu/studio_test.cpp runs all of it.
#include "studio.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace studio {
namespace {
bool same(const uint64_t a[2], const uint64_t b[2]) { return a[0] == b[0] && a[1] == b[1]; }
const Rec* find(const std::vector<Rec>& v, const uint64_t g[2]) {
    for (const Rec& r : v)
        if (same(r.g, g)) return &r;
    return nullptr;
}
bool less(const Rec& a, const Rec& b) { return a.g[0] != b.g[0] ? a.g[0] < b.g[0] : a.g[1] < b.g[1]; }
}  // namespace

void Ledger::begin(int lead, const std::vector<Rec>& was) {
    m_lead = lead;
    m_before = was;
    std::sort(m_before.begin(), m_before.end(), less);
    m_ours.clear();
    m_waiting.clear();
}
const Rec* Ledger::before(const uint64_t g[2]) const {
    Rec k;
    k.g[0] = g[0], k.g[1] = g[1];
    const auto it = std::lower_bound(m_before.begin(), m_before.end(), k, less);
    return it != m_before.end() && same(it->g, g) ? &*it : nullptr;
}
void Ledger::booked(uint32_t item) { m_waiting.push_back(item); }
bool Ledger::ours(const uint64_t g[2]) const { return find(m_ours, g) != nullptr; }
int Ledger::seen(const std::vector<Rec>& now) {
    int fresh = 0;
    for (const Rec& r : now) {
        if (m_waiting.empty()) break;
        const auto w = std::find(m_waiting.begin(), m_waiting.end(), r.item);
        if (w == m_waiting.end() || before(r.g) || ours(r.g)) continue;
        m_ours.push_back(r);
        m_waiting.erase(w);
        ++fresh;
    }
    return fresh;
}
// Each record of now with the one it was before: by its id, else (the game can give a piece a new id) by its piece, one for one.
std::vector<const Rec*> Ledger::match(const std::vector<Rec>& now, size_t* lost, size_t* byId) const {
    std::vector<const Rec*> was(now.size(), nullptr);
    std::vector<char> used(m_before.size(), 0);
    *byId = 0;
    for (size_t i = 0; i < now.size(); ++i)
        if (const Rec* b = before(now[i].g); b && !ours(now[i].g)) was[i] = b, used[size_t(b - m_before.data())] = 1, ++*byId;
    std::multimap<uint32_t, size_t> left;
    for (size_t k = 0; k < m_before.size(); ++k) if (!used[k]) left.emplace(m_before[k].item, k);
    for (size_t i = 0; i < now.size() && !left.empty(); ++i) {
        if (was[i] || ours(now[i].g)) continue;
        const auto it = left.find(now[i].item);
        if (it == left.end()) continue;
        was[i] = &m_before[it->second];
        left.erase(it);
    }
    *lost = left.size();
    return was;
}
Ledger::Plan Ledger::plan(const std::vector<Rec>& now, bool flagsToo) const {
    Plan p;
    size_t byId = 0;
    const std::vector<const Rec*> was = match(now, &p.lost, &byId);
    // Another save loaded meanwhile has its own records: ours went with the old one
    if (!m_before.empty() && byId * 2 < m_before.size() && p.lost * 2 > m_before.size()) return p.otherSave = true, p;
    for (size_t i = 0; i < now.size(); ++i) {
        if (ours(now[i].g)) {
            p.remove.push_back(now[i]);
            if (now[i].worn) p.picks.push_back(now[i].item);
        } else if (!was[i]) {
            p.strangers.push_back(now[i]);
        }
    }
    if (p.picks.empty() && !flagsToo) return p;  // only their own clothes changed, as at home: that stays
    for (size_t i = 0; i < now.size(); ++i)  // what was worn goes on first, so there's no moment with nothing on
        if (was[i] && was[i]->worn && !now[i].worn) p.flags.push_back({now[i], true});
    for (size_t i = 0; i < now.size(); ++i)
        if (now[i].worn && (ours(now[i].g) || (was[i] && !was[i]->worn))) p.flags.push_back({now[i], false});
    return p;
}
bool Ledger::clean(const std::vector<Rec>& now, bool flagsToo, std::string* why) const {
    const Plan p = plan(now, flagsToo);
    if (p.otherSave) return true;
    if (!p.remove.empty()) return *why = util::fmt("%zu piece(s) of the studio still there, first %08X", p.remove.size(), p.remove.front().item), false;
    for (const uint32_t item : m_waiting)
        for (const Rec& r : p.strangers)
            if (r.item == item) return *why = util::fmt("%08X was booked and isn't known by its record", item), false;
    if (p.lost) return *why = util::fmt("%zu piece(s) from before are gone", p.lost), false;
    if (flagsToo && !p.flags.empty()) return *why = util::fmt("%08X is %s", p.flags.front().rec.item, p.flags.front().on ? "not worn and was" : "worn and wasn't"), false;
    return true;
}
std::string Ledger::text(const std::string& session) const {
    std::string s = util::fmt("lead %d\n", m_lead) + "session " + session + "\n";
    auto put = [&s](const char* k, const Rec& r) {
        s += util::fmt("%s %016llX %016llX %08X %08X %d\n", k, (unsigned long long)r.g[0], (unsigned long long)r.g[1], r.item, r.slot, r.worn ? 1 : 0);
    };
    for (const Rec& r : m_before) put("had", r);
    for (const Rec& r : m_ours) put("ours", r);
    for (const uint32_t i : m_waiting) s += util::fmt("asked %08X\n", i);
    return s + "end\n";
}
bool Ledger::parse(const std::vector<std::string>& lines, const std::string& session, Ledger* out) {
    Ledger l;
    bool end = false, same = false;
    for (const std::string& raw : lines) {
        const std::vector<std::string> w = util::split(util::trim(raw), ' ');
        if (w.empty() || w[0].empty()) continue;
        if (w[0] == "end") { end = true; continue; }
        if (w[0] == "lead" && w.size() == 2) { l.m_lead = atoi(w[1].c_str()); continue; }
        if (w[0] == "session") { same = w.size() == 2 && w[1] == session; continue; }
        if (w[0] == "asked" && w.size() == 2) { l.m_waiting.push_back(uint32_t(strtoul(w[1].c_str(), nullptr, 16))); continue; }
        if (w.size() != 6 || (w[0] != "had" && w[0] != "ours")) return false;
        Rec r;
        r.g[0] = strtoull(w[1].c_str(), nullptr, 16), r.g[1] = strtoull(w[2].c_str(), nullptr, 16);
        r.item = uint32_t(strtoul(w[3].c_str(), nullptr, 16)), r.slot = uint32_t(strtoul(w[4].c_str(), nullptr, 16));
        r.worn = w[5] == "1";
        (w[0] == "had" ? l.m_before : l.m_ours).push_back(r);
    }
    if (!end || (l.m_lead != 0 && l.m_lead != 1)) return false;  // cut short: nothing is done from half a list
    if (!same) l.m_waiting.clear();  // another start of the game: a piece bought since may be the same one
    std::sort(l.m_before.begin(), l.m_before.end(), less);
    *out = l;
    return true;
}

std::vector<uint32_t> offer(const std::vector<std::vector<uint32_t>>& shelves, const std::set<uint32_t>& owned, const std::set<uint32_t>& may, size_t most,
                            size_t each) {
    std::set<uint32_t> out;
    if (!most) {
        for (const auto& s : shelves)
            for (const uint32_t id : s)
                if (may.count(id)) out.insert(id);
        return {out.begin(), out.end()};
    }
    // The short list: shelves that show already come first (nothing has to be booked for those, so it opens and closes at once), then,
    // when those are only a few, the fullest ones
    struct Row { size_t at, n; bool shows; };
    std::vector<Row> order;
    for (size_t i = 0; i < shelves.size(); ++i) {
        Row r{i, 0, false};
        for (const uint32_t id : shelves[i]) r.n += may.count(id), r.shows = r.shows || owned.count(id);
        if (r.n) order.push_back(r);
    }
    std::stable_sort(order.begin(), order.end(), [](const Row& a, const Row& b) { return a.shows != b.shows ? a.shows : a.n > b.n; });
    const size_t showing = size_t(std::count_if(order.begin(), order.end(), [](const Row& r) { return r.shows; }));
    for (const Row& r : order) {
        if (!r.shows && showing >= kEnoughShelves) break;
        size_t put = 0;
        for (const uint32_t id : shelves[r.at]) {
            if (out.size() >= most || put >= each) break;
            if (may.count(id) && out.insert(id).second) ++put;
        }
        if (out.size() >= most) break;
    }
    return {out.begin(), out.end()};
}
std::vector<uint32_t> openers(const std::vector<std::vector<uint32_t>>& shelves, const std::set<uint32_t>& owned, const std::vector<uint32_t>& offered) {
    std::set<uint32_t> first;
    for (const auto& s : shelves) {
        uint32_t pick = 0;
        bool shown = false;
        for (const uint32_t id : s) {
            if (owned.count(id) || first.count(id)) { shown = true; break; }
            if (!pick && std::binary_search(offered.begin(), offered.end(), id)) pick = id;
        }
        if (!shown && pick) first.insert(pick);
    }
    return {first.begin(), first.end()};
}
float spotScore(float front, float back, float left, float right) {
    constexpr float kFront = 3.4f;  // the screen's camera stands 3.2 m before you
    if (front < kFront || back < 0.6f || left < 0.6f || right < 0.6f) return -1.f;
    float s = std::min(front, 6.f) * 0.5f;                             // some air behind the camera
    s += 3.f - std::min(3.f, std::fabs(back - 1.8f));                  // a wall (a backdrop) close behind, not at your back
    s += std::min(left, 2.f) * 0.5f + std::min(right, 2.f) * 0.5f;     // not in a corner
    return s;
}
}  // namespace studio
