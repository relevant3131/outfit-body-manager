// Outfit & Body Manager - Clothing Scan (test builds only; Nate: "are we able to ... add all the clothing ... to our menu
// without duplicating"): which clothes the game's own people wear, read from the game itself into one file he can send.
//
// Every grown person model in the ped list, look by look, on a hidden ped (25 m under you, invisible, frozen, deleted again;
// wearlook::eachLook, the way the menu learns someone's looks everywhere else). Nothing goes on Jason or Lucia, nothing is
// saved, and no other mod's files are read. Children are left out: only models the game's ped data (ped_bodies.inc) lists
// with a grown body are looked at.
//
// The file (clothes_scan.txt) is only ever added to, tab separated, so stopping, quitting or a crash loses a few looks at most:
//   N  which run            (a definition's address is only comparable within one run)
//   B  person, first look   (about to be read: one that ends the game twice at the same look is left out)
//   P  person, body, looks, looks read so far; or, with X after them, why the rest were left out
//   C  item, variant, place, its name, listed (2 in our lists, 1 the item in another variant, 0 not at all), a garment (0 / 1),
//      body, person, look, the definition's address and bytes, the record's bytes
//   F  person, look         (the game didn't put it on)
//   K  person, item...      (first of all: which pieces of our lists nobody was known to wear the game knows while they're loaded;
//      none for most. Also kept in who_wears.txt, so those pieces go on from then on)
//   W  item, variant, person, look   (up to three more people with it: the game knows such a piece while one of them is loaded)
// tools/research/scan_rows.py makes the menu's rows out of it.
#include "obm_engine.h"

#if OBM_CLOTHES_SCAN
#include <algorithm>
#include <cstring>
#include <set>

namespace clothesscan {
namespace {
constexpr double kSlice = 6.0;       // seconds of reading in one job: what you pick meanwhile waits no longer than a look
constexpr int kMoreWearers = 3;
const wchar_t* const kFile = L"clothes_scan.txt";

struct Person { std::string name; uint64_t key; char body; int looks = -1, next = 0, tries = 0, triedAt = -1; bool left = false, kit = false; };
std::vector<Person> g_people;
std::map<std::pair<uint32_t, uint32_t>, std::vector<std::string>> g_seen;  // (item, variant) -> who has it on
std::set<uint32_t> g_nobodys;  // our pieces nobody is known to wear yet
size_t g_nobodysWere = 0;
bool g_knownOut = false;
int g_kits = 0;         // people whose kit was looked at
int g_new = 0;          // garments in none of our lists
int g_read = 0, g_readNow = 0;  // looks read; in this run
double g_kitSpent = 0;
double g_spent = 0;     // seconds of reading in this run
bool g_loaded = false, g_on = false, g_counted = false, g_told = false;
std::string g_now, g_out;  // who is being read; lines not in the file yet

std::wstring path() { return util::dataDir() + kFile; }
bool flush() {
    if (g_out.empty()) return true;
    FILE* f = _wfopen(path().c_str(), L"ab");
    const bool ok = f && fwrite(g_out.data(), 1, g_out.size(), f) == g_out.size();
    if (f && fclose(f) != 0) return false;
    if (ok) g_out.clear();
    return ok;
}
bool done(const Person& p) { return p.left || (p.looks >= 0 && p.next >= std::max(1, p.looks)); }
bool isNew(uint32_t item, uint32_t pack, bool garment) { return garment && wardrobe::listed(item, pack) == 0; }

// The people, and what the file has already. Worker.
void load() {
    if (g_loaded) return;
    g_loaded = true;
    std::set<uint64_t> had;
    for (const models::Model& m : models::list(models::PEDS)) {
        const char b = wearlook::grownBody(m.key);
        if (!b || m.state < 0 || !had.insert(m.key).second) continue;
        g_people.push_back({m.name, m.key, b});
    }
    // the street first: most people there have up to 40 looks, and the clothes missing so far were theirs
    std::stable_sort(g_people.begin(), g_people.end(), [](const Person& a, const Person& b) { return (a.name.rfind("a_", 0) == 0) > (b.name.rfind("a_", 0) == 0); });
    std::map<std::string, Person*> byName;
    for (Person& p : g_people) byName[p.name] = &p;
    int runs = 0;
    for (const std::string& l : util::readLines(path())) {
        const std::vector<std::string> v = util::split(l, '\t');
        if (v[0] == "N") ++runs;
        else if (v[0] == "B" && v.size() == 3) {
            const auto it = byName.find(v[1]);
            if (it == byName.end()) continue;
            const int at = atoi(v[2].c_str());
            it->second->tries = it->second->triedAt == at ? it->second->tries + 1 : 1;
            it->second->triedAt = at;
        } else if (v[0] == "P" && v.size() >= 5) {
            const auto it = byName.find(v[1]);
            if (it == byName.end()) continue;
            Person& p = *it->second;
            p.looks = atoi(v[3].c_str()), p.next = atoi(v[4].c_str()), p.left = v.size() > 5 && v[5] == "X", p.tries = 0, p.triedAt = -1;
        } else if (v[0] == "K" && v.size() >= 2) {
            const auto it = byName.find(v[1]);
            if (it != byName.end() && !it->second->kit) it->second->kit = true, ++g_kits;
        } else if (v[0] == "C" && v.size() >= 13) {
            const uint32_t item = uint32_t(strtoul(v[1].c_str(), nullptr, 16)), pack = uint32_t(strtoul(v[2].c_str(), nullptr, 16));
            auto& who = g_seen[{item, pack}];
            if (who.empty() && isNew(item, pack, v[6] == "1")) ++g_new;
            who.push_back(v[8]);
        } else if (v[0] == "W" && v.size() >= 5) {
            g_seen[{uint32_t(strtoul(v[1].c_str(), nullptr, 16)), uint32_t(strtoul(v[2].c_str(), nullptr, 16))}].push_back(v[3]);
        }
    }
    for (const Person& p : g_people) g_read += p.next;
    if (!runs) g_out += "# Outfit & Body Manager clothing scan, format 1, game build " + util::fmt("%u", unsigned(OBM_GAME_BUILD)) + "\n";
    g_out += util::fmt("N\t%d\n", runs + 1);
    g_nobodys = wardrobe::nobodys();
    g_nobodysWere = g_nobodys.size();
    util::log("clothes scan: %zu pieces nobody is known to wear, %d people asked for them", g_nobodysWere, g_kits);
    util::log("clothes scan: %zu grown people, %d looks and %zu pieces known from the file, run %d", g_people.size(), g_read, g_seen.size(), runs + 1);
}

std::string hex(const uint8_t* b, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += util::fmt("%02X", b[i]);
    return s;
}
// What one look has on. h: the hidden ped that wears it.
void take(const Person& who, int look, const Ped& h, const std::vector<metaped::Worn>& on) {
    std::map<uint32_t, uint32_t> variants;
    for (const auto& x : kits::wornBy(h)) variants.emplace(x.first, x.second ? x.second : 0x44E21C90u);
    std::vector<metaped::RawPiece> raw;
    bool haveRaw = false;
    for (const metaped::Worn& x : on) {
        const int kind = wardrobe::scanKind(x);
        if (kind < 0) continue;  // the body, hair, colours, makeup, tattoos, skin
        const auto v = variants.find(x.item);
        const uint32_t pack = x.keyAt >= 0 && x.key.lo ? uint32_t(x.key.lo >> 32) : v != variants.end() ? v->second : 0;  // 0: the game doesn't say
        auto& people = g_seen[{x.item, pack}];
        if (std::find(people.begin(), people.end(), who.name) != people.end()) continue;
        if (!people.empty()) {
            if (int(people.size()) <= kMoreWearers) {
                people.push_back(who.name);
                g_out += util::fmt("W\t%08X\t%08X\t%s\t%d\n", x.item, pack, who.name.c_str(), look);
            }
            continue;
        }
        people.push_back(who.name);
        if (isNew(x.item, pack, kind == 1)) ++g_new;
        if (!haveRaw) haveRaw = true, metaped::rawPieces(h, &raw, nullptr);
        const metaped::RawPiece* r = nullptr;
        for (const metaped::RawPiece& y : raw) if (y.item == x.item) { r = &y; break; }
        g_out += util::fmt("C\t%08X\t%08X\t%08X\t%s\t%d\t%d\t%c\t%s\t%d\t%016llX\t", x.item, pack, x.cat, metaped::name(x.cat).c_str(), wardrobe::listed(x.item, pack), kind,
                           who.body, who.name.c_str(), look, (unsigned long long)x.def) +
                 (r && r->haveDef ? hex(r->definition, sizeof r->definition) : "-") + "\t" + (r && r->haveRecord ? hex(r->record, sizeof r->record) : "-") + "\n";
    }
}

const char* waits() {  // why not now; null: now
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return "Waiting for your character";
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return "Waiting for the loading screen";
    if (weatherfix::missionNow() == 1) return "Waiting for the mission to end";
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return "Waiting for you to get out of the vehicle";
    if (game::changing() || wearlook::applying()) return "Waiting for a change of yours";
    return nullptr;
}
void stop(const char* why) {
    g_on = false, g_now.clear();
    util::log("clothes scan: stopped (%s): %d looks read, %d new clothes, %.0f s of reading this run", why, g_read, g_new, g_spent);
}
void leave(Person& p, const char* why) {
    p.left = true;
    g_out += util::fmt("P\t%s\t%c\t%d\t%d\tX\t%s\n", p.name.c_str(), p.body, p.looks, p.next, why);
    util::log("clothes scan: %s left out at look %d: %s", p.name.c_str(), p.next, why);
}
// Worker: who wears what, a few people at a time: only their kits are brought in, nobody is made. False when it's through.
bool kitSlice() {
    if (g_nobodys.empty() || g_kits >= int(g_people.size())) return false;
    if (!g_knownOut) {  // what the game knows with nobody asked for goes on as it is: it's no one person's
        g_knownOut = true;
        int n = 0;
        for (auto it = g_nobodys.begin(); it != g_nobodys.end();) {
            if (++n % 1000 == 0) WAIT(0);  // 25,000 of them: not in one frame
            it = metaped::itemFits(*it, 0) == 1 || metaped::itemFits(*it, 1) == 1 ? g_nobodys.erase(it) : std::next(it);
        }
        util::log("clothes scan: %zu of them the game knows already", g_nobodysWere - g_nobodys.size());
    }
    const double t0 = util::now();
    for (Person& p : g_people) {
        if (p.kit) continue;
        if (!g_on || jobs::queued() || waits() || util::now() - t0 >= kSlice) break;
        g_now = models::prettyName(p.name);
        std::vector<uint32_t> found;
        wardrobe::whoWears(p.key, &g_nobodys, &found);
        p.kit = true, ++g_kits;
        g_out += "K\t" + p.name;
        for (uint32_t i : found) g_out += util::fmt("\t%08X", i);
        g_out += "\n";
    }
    g_kitSpent += util::now() - t0;
    flush();
    if (g_kits >= int(g_people.size())) util::log("clothes scan: everyone's kit looked at: %zu of %zu pieces nobody was known to wear are still nobody's", g_nobodys.size(), g_nobodysWere);
    return true;
}
// Worker: a few looks of the next person who isn't through.
void slice() {
    load();
    if (g_on && !waits() && kitSlice()) return;
    if (!g_counted) {  // how many looks there are in all, once a run
        int n = 0;
        for (Person& p : g_people) {
            if (p.looks < 0) p.looks = std::max(0, looks::countOf(game::me(), p.key));
            if (++n % 25 == 0) WAIT(0);
        }
        g_counted = true;
        ui::refresh();
    }
    if (!g_on || waits()) return;
    const auto it = std::find_if(g_people.begin(), g_people.end(), [](const Person& p) { return !done(p); });
    if (it == g_people.end()) {
        stop("everyone read");
        if (!flush()) util::notify("The clothing scan is done, but its file couldn't be written");
        else util::notify("The clothing scan is done. Send mods\\OutfitBodyManager\\clothes_scan.txt");
        ui::refresh();
        return;
    }
    Person& p = *it;
    if (p.tries >= 2 && p.triedAt == p.next) return leave(p, "the game ended twice while it was read"), void(flush());
    g_now = models::prettyName(p.name);
    g_out += util::fmt("B\t%s\t%d\n", p.name.c_str(), p.next);
    if (!flush()) {
        stop("the file can't be written");
        util::notify("The clothing scan stopped: its file couldn't be written");
        return;
    }
    const double t0 = util::now();
    std::string why;
    const int next = wearlook::eachLook(p.key, p.next, p.looks, [&](int look, const Ped& h, const std::vector<metaped::Worn>& on) {
        if (!on.empty()) take(p, look, h, on);
        else g_out += util::fmt("F\t%s\t%d\n", p.name.c_str(), look);
        ++g_read, ++g_readNow;
        return g_on && !jobs::queued() && !waits() && util::now() - t0 < kSlice;
    }, &why);
    g_spent += util::now() - t0;
    if (next == -2) {  // the game's look routines faulted: they're off until a restart
        stop(why.c_str());
        util::notify("The clothing scan stopped: restart the game, then carry on");
    } else if (next <= p.next && ++p.tries >= 3) {
        leave(p, "no hidden ped of them could be made");
    }
    if (next > p.next) p.next = next, p.tries = 0;
    p.triedAt = -1;
    if (!p.left) g_out += util::fmt("P\t%s\t%c\t%d\t%d\n", p.name.c_str(), p.body, p.looks, p.next);
    flush();
}
int total() { int n = 0; for (const Person& p : g_people) n += p.left ? p.next : std::max(1, p.looks); return n; }
std::string timeLeft() {
    if (!g_on || g_readNow < 30) return "-";
    const int m = int((total() - g_read) * (g_spent / g_readNow) / 60.0) + 1;
    return m >= 60 ? util::fmt("About %d h %d min", m / 60, m % 60) : util::fmt("About %d min", m);
}
}  // namespace

bool on() { return g_on; }
void set(bool want) {
    if (want == g_on) return;
    if (!want) return stop("switched off");
    std::string why;
    if (!metaped::canWear(&why)) return util::notify(why.c_str());
    g_on = true, g_told = false;
    util::log("clothes scan: started");
}
// UI fiber, every frame: the next few looks, when nothing else of the menu's runs.
void tick(double now) {
    static double looked = 0;
    if (!g_on || jobs::busy() || now - looked < 0.25) return;
    looked = now;
    if (const char* w = waits()) {
        g_now = w;
        if (!g_told) g_told = true, util::log("clothes scan: %s", w);
        return;
    }
    g_told = false;
    jobs::post("Clothing scan", slice);
}
int page() {
    static int id = -1;
    if (id >= 0) return id;
    id = ui::create("Clothing Scan", "settings_clothes_scan");
    ui::get(id).remember = false;
    ui::get(id).rebuild = [](ui::Menu& m) {
        m.section("Scan");
        m.action(g_on ? "Stop the Scan" : g_read ? "Carry On With the Scan" : "Start the Scan",
                 "Finds clothes adults in the game wear that this menu doesn't have. Your look and saves aren't touched. Stop anytime: it carries on "
                 "where it was, also after a restart.",
                 [] { set(!g_on); ui::refresh(); });
        m.info("Looks Read", "It waits by itself during missions, loading screens and driving.",
               [] { return g_counted ? util::fmt("%d of %d", g_read, total()) : g_on ? std::string("Counting") : std::string("-"); });
        m.info("People Checked", "First it finds out who wears the pieces under Extra Pieces that may not work yet. From then on those go on right away.",
               [] { return g_people.empty() ? std::string("-") : util::fmt("%d of %zu", g_kits, g_people.size()); });
        m.info("Reading Now", "Who is being looked at, or what the scan waits for.", [] { return !g_on ? std::string("Stopped") : g_now.empty() ? std::string("Starting") : g_now; });
        m.info("New Clothes Found", "Clothes in none of this menu's lists yet.", [] { return util::fmt("%d", g_new); });
        m.info("Time Left", "Worked out from how fast it has gone since you started it.", timeLeft);
        m.section("When it's done");
        m.info("The File", "Send mods\\OutfitBodyManager\\clothes_scan.txt, before the scan is done too if you like. It only holds what the game's people wear.", [] { return std::string("clothes_scan.txt"); });
    };
    return id;
}
#ifdef OBM_TEST
void testReset() {  // the simulator: as after a restart
    g_kits = 0, g_knownOut = false, g_nobodys.clear(), g_people.clear(), g_seen.clear(), g_out.clear(), g_now.clear();
    g_new = g_read = g_readNow = 0, g_spent = 0, g_loaded = g_on = g_counted = false;
}
void testOnly(const std::set<uint64_t>& models) {
    load();
    g_people.erase(std::remove_if(g_people.begin(), g_people.end(), [&](const Person& p) { return !models.count(p.key); }), g_people.end());
    g_read = g_kits = 0;
    for (const Person& p : g_people) g_read += p.next, g_kits += p.kit;
}
size_t testNobodys() { return g_nobodys.size(); }
int testKits() { return g_kits; }
size_t testPeople() { return g_people.size(); }
int testNew() { return g_new; }
int testRead() { return g_read; }
#endif
}  // namespace clothesscan
#endif
