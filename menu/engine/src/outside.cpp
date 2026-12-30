// SolaceVI 1.3.9: another mod that looks after the lead too.
//
// Nate (25 Dec): "the male full swap and full swap with someone near you is sorta broken i see different peds". His log,
// 22:00:47 to 22:01:09 and 22:07:37 to 22:07:43: the swap was on, and a second later another mod built Jason afresh and dressed
// him as himself, because pieces of a look he'd once worn there were on him again. They were no one's in particular: a lash
// style and two colours of lashes and brows that a good part of the game's people share. Our swap went back on in the middle
// of that work, piece by piece, theirs came off again, and so on: three builds, ten times the face, fifteen times the hair.
//
// So two things, for any mod that does this, and nothing of theirs is changed:
//  * those few shared pieces aren't put on a lead another mod watches for them: the nearest one to it in the game's own
//    lists goes on in its place (Dark Brown 2 for Dark Brown 1). Which ones: a mod that keeps the same kind of record of worn
//    looks as this one (wear_look.ini in its folder, read and never written) says so itself; otherwise the ones a swap had on
//    when the lead was built again right after it, and those are remembered.
//  * a lead built again by something that isn't the game's own doing (a load, a switch, a death) or ours is left alone until
//    that's finished, and what was asked for goes on once after it, whole.
//  * once. When the lead is built again after that too, trying the same thing again would only do the same again (his log, 25 Dec
//    23:32:11 to 23:32:42, "why is he spawning constantly": every 9 s). They stay as they are then, it's said once, and it's tried
//    again when something is picked.
#include "svi_engine.h"
#include "carry.h"
#include "core.h"

#include <algorithm>
#include <map>
#include <set>

namespace outside {
namespace {
constexpr double kSoon = 20.0;    // built again this soon after a change of ours: about that change
constexpr double kQuiet = 3.0;    // nothing changed on them for this long: it's finished (its last build comes 2.4 s after the pieces)
constexpr double kLongest = 14.0; // and waited for no longer than this
constexpr double kTried = 90.0;     // built again this soon after what was picked went back on: about that
constexpr int kMostTries = 3;       // and never more often than this in ten minutes, however far apart

struct Watch {
    uint64_t object = 0;           // the ped they are now
    int ours = 0;                  // game::changes() when it was last looked at
    double readAt = -1e9;
    uint64_t sig = 0;
    std::map<uint32_t, std::pair<uint32_t, double>> seen;  // the shared kind of piece on them: item -> (category, last seen)
    std::map<uint32_t, double> since;                      // and since when
    double struckAt = -1e9, startAt = -1e9, movedAt = -1e9, winStart = -1e9;
    int count = 0;                 // in this minute
    bool due = false;              // what was asked for goes on again once it's quiet
    double triedAt = -1e9, triedFrom = -1e9;  // when it last went back on, and first
    int tries = 0;
    bool settled = false, tell = false;
};
Watch g_w[2];
std::set<uint32_t> g_learned[2];   // outside.ini
std::set<uint32_t> g_theirs[2];    // what the other mods' own records say
// 2.0.0 beta 25 (Hanna's log, 29 Dec 00:28:34 to 00:29:35: a ped whose body was among them): a record says exactly what it watches for,
// so nothing is guessed next to it. There the hair colour, brows and lashes of the ped were "learned" for the body's sake, and Lucia's own too.
bool g_record[2] = {false, false}; // there is such a record for this lead
bool g_armed[2] = {false, false};  // and it's looking now (not paused by itself, nothing worn there)
std::set<uint32_t> g_kept[2];      // the lead's own pieces of those kinds: never taken for another mod's reason
double g_readAt = -1e9, g_gameAt = -1e9;
int g_leadWas = -1;
bool g_loaded = false;

std::wstring path() { return util::dataDir() + L"outside.ini"; }
std::vector<uint32_t> itemsIn(const std::string& s) {  // "item,item" or "item:category:key...,..."
    std::vector<uint32_t> v;
    for (const std::string& x : util::split(s, ','))
        if (const uint32_t i = uint32_t(strtoul(util::trim(x).c_str(), nullptr, 16))) v.push_back(i);
    return v;
}
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(path());
    for (int w = 0; w < 2; ++w)
        for (uint32_t i : itemsIn(ini.get(w ? "jason_avoid" : "lucia_avoid"))) g_learned[w].insert(i);
}
void save() {
    util::Ini ini;
    for (int w = 0; w < 2; ++w) {
        std::string s;
        for (uint32_t i : g_learned[w]) s += (s.empty() ? "" : ",") + util::fmt("%08X", i);
        ini.set(w ? "jason_avoid" : "lucia_avoid", s);
    }
    ini.save(path(), "# SolaceVI: small pieces many people share that made another mod turn Jason or Lucia back. A near one goes on instead.\n");
}
bool onLead(int w) { return w == 0 || w == 1; }
}  // namespace

bool sharedKind(uint32_t cat) {
    static const char* const kinds[] = {"lashes", "lashescolor", "brows", "browscolor", "haircolor"};
    const std::string n = metaped::name(cat);
    return std::any_of(std::begin(kinds), std::end(kinds), [&n](const char* k) { return n == k; });
}

// Any fiber: what the other mods' records of worn looks say they take off a lead (the same rule as wearlook.cpp's own guard:
// the pieces of the look they wore there, less the lead's own, chosen ones and the ones it has given up on).
void read(bool now) {
    load();
    if (!now && util::now() - g_readAt < 5.0) return;
    g_readAt = util::now();
    std::set<uint32_t> found[2];
    const std::wstring mine = util::dataDir();
    const size_t cut = mine.find_last_of(L"\\/", mine.size() > 1 ? mine.size() - 2 : 0);
    if (cut == std::wstring::npos) return;
    const std::wstring mods = mine.substr(0, cut + 1), own = mine.substr(cut + 1, mine.size() - cut - 2);
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((mods + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    bool record[2] = {false, false}, armed[2] = {false, false};
    do {
        const std::wstring n = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || n == L"." || n == L".." || n == own || carry::isOld(n)) continue;  // (our own saves under the old name are a backup)
        util::Ini ini;
        if (!ini.load(mods + n + L"\\wear_look.ini")) continue;
        for (int w = 0; w < 2; ++w) {
            const std::string k = w ? "jason" : "lucia";
            record[w] = record[w] || (ini.geti(k + "_guard", 0) && !itemsIn(ini.get(k + "_donor")).empty());
            if (!ini.geti(k + "_guard", 0) || ini.geti(k + "_paused", 0) || ini.geti(k + "_on", 0)) continue;
            const std::vector<uint32_t> look = itemsIn(ini.get(k + "_donor"));
            std::set<uint32_t> fine;
            for (const char* f : {"_base", "_before", "_chosen", "_settled"})
                for (uint32_t i : itemsIn(ini.get(k + f))) fine.insert(i);
            for (uint32_t i : look) if (!fine.count(i)) found[w].insert(i);
            armed[w] = armed[w] || !look.empty();
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    for (int w = 0; w < 2; ++w) {
        if (record[w] && armed[w] != g_armed[w])
            util::log("outside: the other mod's record of a look worn there: %s", armed[w] ? util::fmt("%s is watched for it", w ? "Jason" : "Lucia").c_str()
                                                                                           : util::fmt("%s isn't watched for it now", w ? "Jason" : "Lucia").c_str());
        g_record[w] = record[w], g_armed[w] = armed[w];
        if (found[w] != g_theirs[w]) {
            g_theirs[w] = found[w];
            util::log("outside: another mod takes %zu pieces of a look worn there off %s", found[w].size(), w ? "Jason" : "Lucia");
        }
    }
}
bool watched(int w) { return onLead(w) && (read(true), g_record[w] ? g_armed[w] : true); }

bool minds(int w, uint32_t item, uint32_t cat) {
    if (!onLead(w) || !item) return false;
    load();
    return sharedKind(cat) && !g_kept[w].count(item) && (g_theirs[w].count(item) || (!g_record[w] && g_learned[w].count(item)));
}

// The lead's own pieces of these kinds, with their keys: they stand in where the lists have nothing near that's loaded.
static std::vector<metaped::Worn> g_own[2];
struct Late { metaped::Worn x; uint32_t now; };  // a near piece whose file wasn't in yet, and what's on in its place (0 nothing)
static std::vector<Late> g_late[2];
static double g_lateFrom[2] = {-1e9, -1e9};
void ownPieces(int w, const std::vector<metaped::Worn>& own) {
    if (!onLead(w)) return;
    std::vector<metaped::Worn> v;
    for (const metaped::Worn& x : own)
        if (x.item && sharedKind(x.cat) && x.keyAt >= 0 && x.key.lo) v.push_back(x);
    if (v.empty()) return;
    g_own[w] = v;
    g_kept[w].clear();
    for (const metaped::Worn& x : v) g_kept[w].insert(x.item);
}

// Worker: for the pieces about to go on lead w (ped me): what goes on instead of each one another mod would turn them back
// for. An empty one (item 0): nothing near is loaded, it's left off. A hair colour with nothing near stays as it is.
std::vector<Instead> instead(int w, const Ped& me, const std::vector<metaped::Worn>& pieces) {
    std::vector<Instead> out;
    if (!onLead(w)) return out;
    struct Try { size_t at; metaped::Worn x; bool own; };
    std::vector<Try> tries;
    for (const metaped::Worn& x : pieces) {
        if (!minds(w, x.item, x.cat) || std::any_of(out.begin(), out.end(), [&x](const Instead& i) { return i.item == x.item; })) continue;
        out.push_back({x.item, x.cat, {}});
        for (uint32_t like : wardrobe::nearPieces(x.item, metaped::bodyGender(me))) {
            metaped::Worn y;
            y.item = like, y.cat = x.cat;
            if (minds(w, like, x.cat) || !metaped::pieceKey(me, like, &y.key, nullptr)) continue;
            y.keyAt = 0;
            metaped::requestPiece(y.key, nullptr);
            tries.push_back({out.size() - 1, y, false});
        }
        for (const metaped::Worn& y : g_own[w])
            if (y.cat == x.cat && x.cat != 0x83BC550Au) metaped::requestPiece(y.key, nullptr), tries.push_back({out.size() - 1, y, true});
    }
    // the first of each that's in; a second at most, and only for the ones that aren't yet. The lead's own only after that
    for (const double from = util::now();;) {
        const bool last = util::now() - from >= 1.0;
        bool all = true;
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i].with.item) continue;
            for (const Try& t : tries) {
                if (t.at != i || (t.own && !last)) continue;
                if (metaped::pieceLoaded(t.x.key) == 1) { out[i].with = t.x; break; }
                metaped::requestPiece(t.x.key, nullptr);
            }
            all = all && out[i].with.item;
        }
        if (all || last) break;
        WAIT(50);
    }
    // none in, or the lead's own on for now: the near one goes on when its file is there (tick)
    g_late[w].clear();
    for (size_t i = 0; i < out.size(); ++i) {
        const bool own = std::any_of(g_own[w].begin(), g_own[w].end(), [&](const metaped::Worn& y) { return y.item == out[i].with.item; });
        if (out[i].with.item && !own) continue;
        for (const Try& t : tries)
            if (t.at == i && !t.own) { g_late[w].push_back({t.x, out[i].with.item}); break; }
    }
    g_lateFrom[w] = util::now();
    std::string said;
    for (const Instead& i : out)
        said += util::fmt(" %08X(%s) -> %s", i.item, metaped::name(i.cat).c_str(), i.with.item ? util::fmt("%08X", i.with.item).c_str() : i.cat == 0x83BC550Au ? "itself" : "none");
    out.erase(std::remove_if(out.begin(), out.end(), [](const Instead& i) { return !i.with.item && i.cat == 0x83BC550Au; }), out.end());
    if (!said.empty()) util::log("outside: %s: shared pieces another mod turns them back for, a near one instead:%s", w ? "Jason" : "Lucia", said.c_str());
    return out;
}
void replace(const std::vector<Instead>& with, std::vector<metaped::Worn>* pieces) {
    for (const Instead& i : with) {
        const bool has = std::any_of(pieces->begin(), pieces->end(), [&i](const metaped::Worn& x) { return x.item == i.with.item; });
        for (size_t k = pieces->size(); k-- > 0;)
            if ((*pieces)[k].item == i.item) {
                if (i.with.item && !has) (*pieces)[k] = i.with;
                else pieces->erase(pieces->begin() + long(k));
            }
    }
}
// Worker: on the ped itself, right after a look went on (the other mod looks once a second). True when none is left on.
bool replaceOn(const Ped& p, const std::vector<Instead>& with) {
    if (with.empty()) return true;
    std::vector<metaped::Worn> on;
    if (!metaped::worn(p, &on, nullptr)) return false;
    bool all = true;
    for (const Instead& i : with) {
        if (std::none_of(on.begin(), on.end(), [&i](const metaped::Worn& x) { return x.item == i.item; })) continue;
        if (i.with.item) metaped::wearPiece(p, i.with.key);
        if (!metaped::removeItem(p, i.item, nullptr)) all = false;
    }
    return all;
}

// UI fiber: the near pieces that were still loading, once they're in (looked at twice a second, for 20 s).
static void lateTick(double now, int w, const Ped& me, bool swapOn) {
    static double next = 0;
    if (g_late[w].empty() || now < next) return;
    next = now + 0.5;
    if (!swapOn || now - g_lateFrom[w] > 20.0) return g_late[w].clear();
    std::vector<metaped::Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    for (size_t i = g_late[w].size(); i-- > 0;) {
        const Late l = g_late[w][i];
        const auto it = std::find_if(on.begin(), on.end(), [&l](const metaped::Worn& x) { return x.cat == l.x.cat; });
        if (it != on.end() && it->item != l.now) { g_late[w].erase(g_late[w].begin() + long(i)); continue; }  // another one was picked since
        if (metaped::pieceLoaded(l.x.key) != 1) { metaped::requestPiece(l.x.key, nullptr); continue; }
        const bool ok = metaped::wearPiece(me, l.x.key);
        if (ok && l.now) metaped::removeItem(me, l.now, nullptr);
        util::log("outside: %s: %08X (%s) is in now: %s", w ? "Jason" : "Lucia", l.x.item, metaped::name(l.x.cat).c_str(), ok ? "on" : "it didn't go on");
        g_late[w].erase(g_late[w].begin() + long(i));
    }
}

// UI fiber, every frame. swapOn: the lead you play has a swap or a look of ours on. working: a job of ours is running.
void tick(double now, bool swapOn, bool working) {
    load();
    const Ped me = game::me();
    const int w = game::leadOfPed(me);
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || (game::exists(me) && ENTITY::IS_ENTITY_DEAD(me))) g_gameAt = now;
    if (!onLead(w)) return;  // between two peds: looked at again once they're back
    Watch& o = g_w[w];
    if (w != g_leadWas) { g_leadWas = w, g_gameAt = now, o.object = 0, o.due = false, o.startAt = -1e9, picked(w); return; }
    const uint64_t object = metaped::pedObject(me);
    const int ours = game::changes();
    const bool another = object && o.object && object != o.object;
    const bool foreign = another && ours == o.ours && !game::changing() && now - g_gameAt > 8.0 && swapOn && weatherfix::missionNow() != 1;
    if (object) o.object = object;
    if (!game::changing()) o.ours = ours;
    const bool waiting = o.startAt > -1e8;
    if (!waiting && !working && !another) lateTick(now, w, me, swapOn);
    if (another && now - g_gameAt < 8.0) picked(w);  // a load or a death: all of it goes on anew
    if (now - o.readAt > (working || waiting ? 0.4 : 2.0) || foreign) {
        o.readAt = now;
        std::vector<metaped::Worn> on;
        if (!foreign && metaped::worn(me, &on, nullptr) && !on.empty()) {
            uint64_t sig = 1;
            for (const metaped::Worn& x : on) {
                sig += (uint64_t(x.item) + 0x9E3779B97F4A7C15ull) * 0xBF58476D1CE4E5B9ull;
                if (!x.item || !sharedKind(x.cat) || waiting) continue;
                const auto it = o.seen.find(x.item);
                if (it == o.seen.end() || now - it->second.second > 6.0) o.since[x.item] = now;
                o.seen[x.item] = {x.cat, now};
            }
            if (waiting && sig != o.sig) o.movedAt = now;
            o.sig = sig;
        }
    }
    if (foreign) {
        if (now - o.winStart > 60.0) o.winStart = now, o.count = 0;
        ++o.count;
        read(true);
        bool known = false;
        std::vector<uint32_t> fresh;
        for (const auto& s : o.seen) {
            if (now - s.second.second > 6.0) continue;
            known = known || (g_theirs[w].count(s.first) && !g_kept[w].count(s.first));
            if (now - o.since[s.first] < kSoon && !g_kept[w].count(s.first)) fresh.push_back(s.first);
        }
        std::string learnt;
        if (!known && !g_record[w] && o.startAt < -1e8)
            for (uint32_t i : fresh)
                if (g_learned[w].insert(i).second) learnt += util::fmt(" %08X(%s)", i, metaped::name(o.seen[i].first).c_str());
        if (!learnt.empty()) {
            if (g_learned[w].size() > 200) g_learned[w].clear();
            save();
            for (uint32_t i : fresh)  // asked for now, so they're in when it's our turn
                for (uint32_t like : wardrobe::nearPieces(i, metaped::bodyGender(me))) {
                    metaped::PieceKey k;
                    if (metaped::pieceKey(me, like, &k, nullptr)) metaped::requestPiece(k, nullptr);
                }
        }
        util::log("outside: %s was built again by another mod (%d in a minute)%s%s", w ? "Jason" : "Lucia", o.count,
                  learnt.empty() ? "" : ": from now on a near piece goes on instead of", learnt.c_str());
        o.struckAt = now;
        o.startAt = now;  // beta 25: from its last build, not its first: ours went on in the middle of the second one
        o.movedAt = now;
        if (!o.settled && (now - o.triedAt < kTried || (o.tries >= kMostTries && now - o.triedFrom < 600.0))) {
            o.settled = o.tell = true;
            util::log("outside: %s was built again after what was picked went back on, too: not tried a third time", w ? "Jason" : "Lucia");
        }
        o.due = !o.settled;
        o.seen.clear(), o.since.clear();
        return;
    }
    if (waiting && working) o.movedAt = std::max(o.movedAt, now - 1.0);
    if (waiting && !working && (now - o.movedAt > kQuiet || now - o.startAt > kLongest)) {
        util::log("outside: it's done with %s after %.1f s: %s", w ? "Jason" : "Lucia", now - o.startAt, o.settled ? "they stay as they are" : "what you picked goes back on");
        o.startAt = -1e9;
    }
}
bool waiting(int w) { return onLead(w) && g_w[w].startAt > -1e8; }
double struck(int w) { return onLead(w) ? g_w[w].struckAt : -1e9; }
bool due(int w) {
    if (!onLead(w) || waiting(w) || !g_w[w].due) return false;
    g_w[w].due = false;
    Watch& o = g_w[w];
    o.triedAt = util::now();
    if (o.triedAt - o.triedFrom > 600.0) o.triedFrom = o.triedAt, o.tries = 0;
    ++o.tries;
    return true;
}
bool settled(int w) { return onLead(w) && g_w[w].settled; }
bool settledNow(int w) {
    if (!settled(w) || waiting(w) || !g_w[w].tell) return false;
    g_w[w].tell = false;
    return true;
}
void picked(int w) {
    if (onLead(w)) g_w[w].settled = g_w[w].tell = false, g_w[w].triedAt = g_w[w].triedFrom = -1e9, g_w[w].tries = 0;
}
#ifdef SVI_TEST
void testReset() {
    for (int w = 0; w < 2; ++w) g_w[w] = Watch{}, g_learned[w].clear(), g_theirs[w].clear(), g_kept[w].clear(), g_record[w] = g_armed[w] = false, g_own[w].clear(), g_late[w].clear();
    g_readAt = g_gameAt = -1e9, g_leadWas = -1, g_loaded = true;
}
size_t testLearned(int w) { return g_learned[w].size(); }
#endif
}  // namespace outside
