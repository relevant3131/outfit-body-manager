// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: one visit from the start to the end.
//
// The whole visit is one job on the worker fiber, so everything else of the menu that would change the character waits, as it
// does during any job. In order: what you have and wear is written down, the game's saves are held, the game's clothing commands are
// taken over (if that can't be, nothing else is done), you're put in the studio, and while it loads a piece is booked and taken out
// again (if that doesn't work nothing more is booked) and the shelves are filled; then the screen opens.
// When you leave it: what you're wearing is noted, and while the place you came from loads the worn marks go back and what you picked
// goes on you, over everything you came in with that it doesn't take the place of (wardrobe::studioWear). Then you're back. What was
// booked is taken out of the wardrobe after that, a piece at a time while you play on (tidyTick): it's compared with how it was, and
// only then may the game save. If it can't be made as it was, the saves stay held and you're told to load your last one.
//
// As a ped of your own (neither Jason nor Lucia; beta 8): the game has a wardrobe, and a list of clothes, for those two only: any other
// ped has no inventory, so the screen has nothing to open for one. So the lead of your ped's sex has control meanwhile (game::lend),
// never seen, and your ped, the very same one, stands on that spot and wears what's put on in the screen (Double below). The lead's
// worn marks show what your ped wears for the visit. After it the marks, the clothes and the place of the lead are what they were,
// piece by piece, and your ped keeps what was picked. No slider, look or save of the lead is touched, and nobody is built again.
//
// What still takes its time, and why: 600 ms after pieces are booked (closer together the game fell over), 200 ms between two taken
// out (nobody knows that it can go faster; the log says how many there were), 2.5 s from the move to the screen, most of which the
// room takes anyway (one opened right after a move can close by itself). Each stage's time is in the log.
#include "studio.h"
#include "posecopy.h"
#include "studio_page.h"
#include "studio_store.h"
#include "salon.h"
#include "engine.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace studio {
const char* const kName = "Solace Clothing Studio";
bool (*swapped)() = nullptr;
const char* const kSalon = "Solace Hair Salon";
const char* const kParlor = "Solace Tattoo Parlor";
namespace {
constexpr size_t kShortList = 600;
constexpr double kReadWait = 25.0;   // s: the clothes no shop has, when they're still being read from the game's files
constexpr int kAddWait = 600;        // ms after booking: closer together the game fell over (the engine's notes)
constexpr int kTakeWait = 200;       // ms between two pieces taken out
constexpr size_t kRoomForMore = 5100;  // pieces the wardrobes may hold before a visit: past about 5,600 they vanish without a word
const wchar_t* const kFile = L"studio_visit.txt";
const wchar_t* const kAskedFile = L"studio_opening.txt";  // while the game's store menu comes up: still there after a start of the game, it never came
const wchar_t* const kProvedFile = L"studio_taken_out.txt";  // 2.0.0 beta 24: what's tried on could be taken out again, with this copy of the game
const wchar_t* const kLentFile = L"studio_lent.txt";  // while control is lent: your ped, its model, the run of the game

int g_size = 0;                      // 0 our store with every piece, 1 the wardrobe screen with them, 2 that with a short list of the shops' (opens fastest)
int g_count[2] = {0, 0};             // how many pieces the last visit had on show, of Lucia and of Jason
std::string g_only;                  // why it was only the shops' clothes this time
bool g_on = false;                   // a visit's job runs
bool g_watch = false;                // the game's screen is open: the button that picks is looked for every frame
bool g_stuck = false;                // it couldn't be made as it was: the saves stay held
bool g_bought = false;               // and it's something outside the wardrobe: only another save makes that good
bool g_tidy = false;                 // you're back, and what was booked is still being taken out
int g_provedLead = -1;               // bit 0 Lucia, bit 1 Jason: taking out worked here before; -1: not looked yet
float g_dark = 0, g_darkTo = 0;      // the curtain
std::string g_say;                   // on it
Ledger g_ledger;
int g_leftover = 0;                  // the file of a visit that was cut short: 0 not looked at, 1 looked at
double g_leadSince = -1;
bool g_real = false;                   // this visit to the salon or the parlor is to be on the game's own page
double g_leaveAt = -1e9;               // asked to leave from the menu, once; twice: at once
bool g_leave = false;
bool g_opening = false;                // the dark before the game's screen: Back or Escape leaves (Nate, 28 Dec: two minutes of "One more try")
double g_tickAt = 0;                   // the menu's script came by last
bool g_failed = false;                 // something of the visit broke off in the menu's script
int g_doubt = -1;                      // the store menu ended the game, or broke off in it, the last time it was asked for: 1; not looked yet: -1
salon::Kind g_kind = salon::Kind::None; // what this visit is to
// 2.0.0 beta 24: as Jason or Lucia, on the very spot you stand on, there's nothing to hide: no curtain, going in or coming out. It falls the moment
// somebody has to be moved, or somebody else is in the picture.
bool g_light = false;
int g_pins[2] = {0, 0};                // the parlor's chair and stool, as the game knows them
constexpr const char* kLeft = "you left before it opened";
// 2.0.0 beta 26 (Hanna, 29 Dec: "the studios down load", "dont"): a menu of the game's that doesn't come isn't the end of it. The clothes open the old
// way then, which asks nothing of that menu, and hair, tattoos and whatever is left open on this menu's own pages.
constexpr const char* kNoTurn = "the game never got to its store menu this time";
enum class Next { Nothing, OldWay, Pages };
bool g_asked = false;                  // this visit got as far as asking for the game's screen
int g_pages = 0;                       // to be opened by the menu's script: 1 clothes, 2 hair, 3 tattoos

// The log's times: each stage by itself, and all of it at the end.
struct Clock {
    double from = 0, last = 0;
    std::string all;
    void start() { from = last = util::now(), all.clear(); }
    void lap(const char* what) {
        const double now = util::now();
        all += util::fmt("%s%s %.0f", all.empty() ? "" : ", ", what, (now - last) * 1000);
        last = now;
    }
    std::string text() const { return util::fmt("%.1f s: ms: ", util::now() - from) + all; }
} g_clock;
// Waits, and the room goes on loading.
void pause(int ms) {
    const double from = util::now();
    do { roomStep(game::me()); WAIT(0); } while (util::now() - from < ms / 1000.0);
}

// The way it opens: the game's store page with our store on it, or its wardrobe screen, as before 2.0.0 beta 13. Everything else of a visit is the
// same: held saves, the room, whose clothes they are, and what goes again after it.
enum Size { kStore = 0, kShelves = 1, kQuick = 2 };
// (Nathan, 28 Dec: "whats causing nate to crash".) Where the store menu ended the game once, the row opens the old way first, until All is chosen
// again: nobody has to find that out twice.
bool doubt() {
    if (g_doubt < 0) {
        g_doubt = util::fileExists(util::dataDir() + kAskedFile) ? 1 : 0;
        if (g_doubt) g_size = kShelves, util::log("studio: the last time the game's store menu was asked for it never came, or broke off: The old way is chosen on the row until All is picked again");
    }
    return g_doubt == 1;
}
bool salonOn() { return salon::kind() != salon::Kind::None; }           // 2.0.0 beta 20: this visit is to the salon or the parlor
bool storeWay() { return g_size == kStore || salonOn(); }
bool ownPage() { return salonOn() && salon::real(); }                   // 2.0.0 beta 24: on the game's own salon or parlor page
const char* here() { return salon::title(salon::kind()); }                // what to call it
bool pageShown() { return storeWay() ? page::at() == page::At::Up : screenShown(); }
bool pageOn() { return storeWay() ? page::at() == page::At::Up : screenOn(); }
bool pageWaits() { return storeWay() ? page::at() == page::At::Coming : screenWaits(); }
void pageBack() {
    if (storeWay()) page::off(), store::out();
    else scriptBack();
}
Open pageOpen(const Ped& me, bool male, std::string* why) {
    if (!storeWay()) return screenOpen(me, male, why);
    const Vector3 at = game::coords(me);
    page::Where w{at.x, at.y, at.z, game::heading(me), male, game::lent(), salon::titleKey()};
    if (ownPage()) w.shop = salon::kind() == salon::Kind::Ink ? page::Shop::Parlor : page::Shop::Salon, w.pins[0] = g_pins[0], w.pins[1] = g_pins[1];
    return page::open(w, why) ? Open::Started : Open::Unsupported;
}

std::vector<Rec> recs(const wardrobe::Contents& c) {
    std::vector<Rec> v;
    v.reserve(c.items.size());
    for (const wardrobe::Owned& o : c.items) v.push_back({o.item, o.slot, o.worn, {o.guid[0], o.guid[1]}});
    return v;
}
bool readWardrobe(int lead, wardrobe::Contents* c, std::string* why) {
    for (int i = 0; i < 5; ++i) {  // mid-change it can be unreadable for a moment
        if (wardrobe::load(game::me(), c, why, lead) && !c->items.empty() && c->male == lead) return true;
        pause(200);
    }
    if (why->empty()) *why = "it isn't there";
    return false;
}
std::string session() {
    std::string s = util::gameSessionId();
    std::replace(s.begin(), s.end(), ' ', '_');
    return s.empty() ? "-" : s;
}
void remember() { util::writeFile(util::dataDir() + kFile, g_ledger.text(session())); }
void forget() { DeleteFileW((util::dataDir() + kFile).c_str()); }
void curtain(bool on, const std::string& say = "") {
    if (on && g_light) return void(g_say = say);
    g_darkTo = on ? 1.f : 0.f;
    g_say = say;
    for (const double from = util::now(); std::fabs(g_dark - g_darkTo) > 0.01f && util::now() - from < 2.0;) WAIT(0);
}
std::string blocked() {
    if (const char* b = game::npcSwitchBlocked()) return i18n::tr(b);
    if (session::on()) return "It's for story mode";
    if (session::story()) {
        if (!wearlook::grownBody(game::modelOf(game::me()))) return "It works for grown men and women. Go back to Jason or Lucia first";
    } else if (game::lead() < 0 || game::transformed()) return "Go back to Jason or Lucia first";
    if (weatherfix::missionNow() == 1) return "Not during a mission or an activity";
    if (engine::world::wantedLevel() > 0) return "Lose the police first";
    if (failsafe::saveGoing() || failsafe::saveRuns()) return "The game is saving. Try again in a moment";
    if (ENTITY::IS_ENTITY_IN_AIR(game::me())) return "Stand still first";
    return "";
}
// Everything of the visit out of the wardrobe again, the worn marks as they were. True: the wardrobe is as it was.
bool putRight(int lead, bool* hadPicks, std::string* why) {
    bool flags = hadPicks && *hadPicks;
    for (int round = 0; round < 4; ++round) {
        wardrobe::Contents c;
        if (!readWardrobe(lead, &c, why)) return false;
        for (const uint32_t id : shelvesBooked()) g_ledger.booked(id);
        g_ledger.seen(recs(c));
        const Ledger::Plan p = g_ledger.plan(recs(c));
        if (p.otherSave) return util::log("studio: another save was loaded meanwhile: nothing of it is touched"), true;
        if (!p.picks.empty()) flags = true;
        if (!round) {
            for (const Rec& r : p.strangers) util::log("studio: %08X is new in the wardrobe and wasn't put there here: left alone", r.item);
            util::log("studio: putting right: %zu pieces to take out (%zu of them worn), %zu worn marks to put back", p.remove.size(), p.picks.size(), p.flags.size());
        }
        if (hadPicks) *hadPicks = *hadPicks || flags;
        std::string w;
        if (g_ledger.clean(recs(c), flags, &w)) return true;
        *why = w;
        if (flags) {
            for (const Flag& f : g_ledger.plan(recs(c), true).flags) wardrobe::equip(c.inv, f.rec.g, f.on);
            pause(400);
        }
        for (const Rec& r : p.remove) {
            const int res = wallet::removeItemAt(game::me(), r.item, r.g, round > 0);
            if (res != 0) util::log("studio: %08X: taking it out answered %d", r.item, res);
            pause(kTakeWait);
        }
        for (int i = 0; i < 10; ++i) {  // it's done on the game's own time
            pause(200);
            if (readWardrobe(lead, &c, why) && g_ledger.clean(recs(c), flags, &w)) return true;
        }
        *why = w;
        util::log("studio: round %d: not as it was yet: %s", round + 1, w.c_str());
    }
    return false;
}
// The first half of it, before you're shown again: the worn marks as they were. PICKS: something of the visit was worn.
bool marksRight(int lead, bool* picks, std::string* why) {
    for (int round = 0; round < 3; ++round) {
        wardrobe::Contents c;
        if (!readWardrobe(lead, &c, why)) return false;
        for (const uint32_t id : shelvesBooked()) g_ledger.booked(id);
        g_ledger.seen(recs(c));
        const Ledger::Plan p = g_ledger.plan(recs(c));
        if (p.otherSave) return true;
        *picks = *picks || !p.picks.empty();
        if (!round) util::log("studio: %zu pieces to take out (%zu of them worn), %zu worn marks to put back", p.remove.size(), p.picks.size(), p.flags.size());
        if (!*picks) return true;
        const std::vector<Flag> flags = g_ledger.plan(recs(c), true).flags;
        if (flags.empty()) return true;
        for (const Flag& f : flags) wardrobe::equip(c.inv, f.rec.g, f.on);
        pause(300);
    }
    *why = "the worn marks don't stay";
    return false;
}
// 2.0.0 beta 24 (Nate, 29 Dec: "need to be the same as the other mod"): the test piece took a second of every first visit. What it shows stays true
// for a copy of the game, so it's asked once for each of the two and written down. A visit whose pieces came out again shows the same. One that
// didn't, and the next one is tested again.
int proved() {
    if (g_provedLead < 0) {
        g_provedLead = 0;
        const auto lines = util::readLines(util::dataDir() + kProvedFile);
        unsigned long long game = 0;
        int leads = 0;
        if (!lines.empty() && sscanf(lines[0].c_str(), "%llu %d", &game, &leads) == 2 && game == (unsigned long long)getGameVersion()) g_provedLead = leads & 3;
    }
    return g_provedLead;
}
void provedNow(int lead, bool yes) {
    const int is = yes ? proved() | (1 << lead) : 0;
    if (is == proved()) return;
    g_provedLead = is;
    if (is) util::writeFile(util::dataDir() + kProvedFile, util::fmt("%llu %d\n", (unsigned long long)getGameVersion(), is));
    else DeleteFileW((util::dataDir() + kProvedFile).c_str());
}
// The other half, while you play on: nothing in here waits (UI fiber).
struct Tidy {
    int lead = -1, round = 0, looks = 0;
    double next = 0, from = 0;
    std::vector<Rec> left;
    size_t taken = 0, before = 0;  // before: records that aren't of the visit
} g_tidying;
void tidyStart(int lead) {
    g_tidying = Tidy{};
    g_tidying.lead = lead;
    g_tidying.from = util::now();
    g_tidy = true;
}
void tidyEnd(bool ok, const std::string& why) {
    g_tidy = false;
    if (ok) {
        util::log("studio: %zu pieces taken out in %.1f s, all %zu there before are still there: the wardrobe is as it was: the game may save again", g_tidying.taken, util::now() - g_tidying.from, g_tidying.before);
        if (g_tidying.taken) provedNow(g_tidying.lead, true);
        return forget();
    }
    g_stuck = true;
    provedNow(g_tidying.lead, false);
    util::log("studio: NOT as it was: %s. The game's saves stay held", why.c_str());
    util::notify("%s: something tried on couldn't be taken out of your wardrobe. The game won't save by itself now: load your last save, and don't save by hand", kName);
}
void tidyTick(double now) {
    Tidy& t = g_tidying;
    if (now < t.next) return;
    t.next = now + kTakeWait / 1000.0;
    if (!t.left.empty()) {
        const Rec r = t.left.back();
        t.left.pop_back();
        const int res = wallet::removeItemAt(game::keeper(), r.item, r.g, t.round > 1);
        if (res != 0) util::log("studio: %08X: taking it out answered %d", r.item, res);
        else ++t.taken;
        if (t.left.empty()) t.next = now + 0.4;  // it's done on the game's own time
        return;
    }
    wardrobe::Contents c;
    std::string why;
    if (!wardrobe::load(game::keeper(), &c, &why, t.lead) || c.items.empty() || c.male != t.lead) {
        t.next = now + 0.5;
        if (++t.looks > 120) tidyEnd(false, why.empty() ? "the wardrobe isn't there" : why);
        return;
    }
    g_ledger.seen(recs(c));
    const Ledger::Plan p = g_ledger.plan(recs(c));
    t.before = c.items.size() - p.remove.size() - p.strangers.size();
    if (p.otherSave) return util::log("studio: another save was loaded meanwhile: nothing of it is touched"), tidyEnd(true, "");
    if (g_ledger.clean(recs(c), false, &why)) {  // (the marks were put right before you were shown again: from then on they're yours to change)
        for (const Rec& r : p.strangers) util::log("studio: %08X is new in the wardrobe and wasn't put there here: left alone", r.item);
        return tidyEnd(true, "");
    }
    if (t.round && ++t.looks % 5) return void(t.next = now + 0.4);  // a moment for the game before they're asked for again
    if (++t.round > 4) return tidyEnd(false, why);
    t.left = p.remove;
}
// Before anything is put on: one piece booked and taken out again. If the game doesn't let go of it, nothing more is booked.
// One it has no place for says nothing about the rest: a few are tried.
bool provesOut(int lead, const std::set<uint32_t>& may, std::string* why) {
    if (proved() & (1 << lead)) return true;
    const std::vector<uint32_t> all(may.begin(), may.end());
    int fresh = 0;
    for (size_t i = 0; i < 5 && !fresh; ++i) {
        const uint32_t item = all[i * all.size() / 5];
        if (i && item == all[(i - 1) * all.size() / 5]) continue;
        g_ledger.booked(item);
        remember();
        int kept = 0, refused = 0;
        const int r = wallet::addItems(game::me(), &item, 1, &kept, &refused, true);
        pause(kAddWait);
        wardrobe::Contents c;
        if (!readWardrobe(lead, &c, why)) return false;
        fresh = g_ledger.seen(recs(c));
        remember();
        util::log("studio: a test piece %08X: booked %d (%d kept, %d without a slot), in the wardrobe %d", item, r, kept, refused, fresh);
    }
    if (!fresh) return *why = "the game doesn't take the pieces", false;
    if (!putRight(lead, nullptr, why)) return false;
    why->clear();  // (what a look in between said)
    util::log("studio: the test piece is out again: what's tried on can be taken back");
    provedNow(lead, true);
    return true;
}

// A new piece that's worn and that nobody here booked: another mod put its own piece on in the game's screen (Wardrobe Studio's are on
// the same shelves). It was tried on in here like the others, so it goes with them.
// On the store page the game itself books what's picked, so there everything new is of the visit.
bool adopt(const wardrobe::Contents& c) {
    const std::vector<Rec> now = recs(c);
    bool any = false;
    for (const Rec& r : g_ledger.plan(now).strangers)
        if (r.worn || storeWay())
            g_ledger.booked(r.item), any = true,
                storeWay() ? util::log("studio: picked: %08X (%s)", r.item, wardrobe::itemLabel(r.item).c_str()) : util::log("studio: %08X was put on by another mod's shelf: it goes with the rest", r.item);
    return any && g_ledger.seen(now) > 0;
}

struct Visit {
    Ped me;
    int lead = -1;
    uint32_t held = 0;                       // the outfit the game holds for them
    bool look = false;                       // a ped's look is on them
    bool someone = false;                    // that, or a face or a body that isn't theirs
    std::vector<metaped::Worn> wore, wears;  // on the body before and after
    std::vector<uint32_t> listedBefore;
    std::string where;
    bool own = false;                        // for a ped of your own: ME is the lead who has control meanwhile
    std::vector<metaped::Worn> ownWore;      // what that ped came in with
    std::vector<uint32_t> leadListed;        // and what the lead's wardrobe had marked, before it was made to show what the ped wears
    std::vector<metaped::Worn> keyed;        // what the screen showed on its copy, by the keys it wore them with
    std::vector<uint32_t> mine, pressed;     // the store page: what was picked and stays, by what it went on as; every piece that was picked or put back
};
bool wears(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); }
// The button that picks, pressed on a piece of the store page: noted every frame, as dressing somebody takes a moment.
std::vector<uint32_t> g_picks;
bool isPiece(uint32_t key) { return ownPage() ? salon::shelf(key) : key && !store::text(key) && (piece(key) || wardrobe::studioBookable(key)); }
bool pickDown(bool mouse);
void pressTick(double now) {
    static bool was = true, mouseWas = true;
    static double mouseAt = 0;
    static uint32_t mouseOn = 0;
    const uint32_t at = page::highlighted();
    const bool down = pickDown(false), mouse = pickDown(true) && !down;
    if (down && !was && isPiece(at)) g_picks.push_back(at);
    if (mouse && !mouseWas) mouseAt = now, mouseOn = at;  // held, it's the zoom: only a click picks
    if (!mouse && mouseWas && mouseOn == at && now - mouseAt < 0.3 && isPiece(at)) g_picks.push_back(at);
    was = down, mouseWas = mouse;
}
// A ped of your own on the store page (Nate, 28 Dec, on beta 14: "none of the clothing loads", "it seems to work for story characters tho").
// The page dresses the copy it made of the lead, and your ped was given the same pieces by the copy's keys, without their kits: his log has
// 142 of them as on, and he saw none. So your ped is dressed from here and not after the copy: by what's highlighted on the page and what you
// press, with the same code as a pick in the Wardrobe, which has their kits first and finds the version for this body.
struct Mine {
    std::map<uint32_t, std::vector<metaped::Worn>> as;  // what a piece went on as; empty: it didn't
    std::vector<uint32_t> picks;             // in the order they were picked, by the piece on the page
    std::set<uint32_t> bare, handled;        // what they came in with and took off; every piece the button was pressed on
    uint32_t at = 0, shown = 0, not_ = 0;    // highlighted now; the one on for a look; the one just taken off: not shown again until you're elsewhere
    double since = 0;
    std::map<uint32_t, double> pressedAt;
    std::set<uint32_t> leftSince;            // picked, and something else was highlighted after it
    int looked = 0, failed = 0, passed = 0, again = 0;
    int timed = 0;
    bool unsure = false;                     // something was picked since it was last seen that all of it is on
    double all = 0, most = 0;                // s from the highlight to the piece on them, for the log
    std::vector<uint32_t> ahead;             // the rows next to this one
    bool picked(uint32_t it) const { return std::find(picks.begin(), picks.end(), it) != picks.end(); }
    static std::string label(uint32_t it) { return util::fmt("%08X (%s%s)", it, wardrobe::itemLabel(it).c_str(), wardrobe::studioBookable(it) ? "" : ", no shop has it"); }
    std::vector<metaped::Worn> wore(const Visit& v) const {
        std::vector<metaped::Worn> w;
        for (const metaped::Worn& x : v.ownWore) if (!bare.count(x.item)) w.push_back(x);
        return w;
    }
    bool room(uint32_t pick, uint32_t was) const {
        const auto p = as.find(pick), w = as.find(was);
        return p != as.end() && w != as.end() && std::any_of(w->second.begin(), w->second.end(), [&](const metaped::Worn& x) { return wardrobe::studioRoom(p->second, x); });
    }
    // pressed: it's wanted, wherever the highlight goes meanwhile
    bool tryOn(uint32_t it, bool pressed) {
        const auto known = as.find(it);
        if (known != as.end() && !known->second.empty()) return true;
        const double from = util::now();
        const auto left = [it, pressed] { const uint32_t is = page::highlighted(); return !pressed && is != it && is && g_picks.empty(); };
        const auto got = wardrobe::studioTry(game::lentPed(), it, nullptr, left);
        if (got.empty() && left()) return ++passed, false;  // scrolled on: the newest first
        as[it] = got;
        std::string how;
        for (const metaped::Worn& x : got) how += util::fmt(" %08X:%s", x.item, metaped::name(x.cat).c_str());
        util::log("studio: %s: asked for, %s your ped after %.1f s%s%s", label(it).c_str(), got.empty() ? "NOT on" : "on", util::now() - from, got.empty() ? "" : ", as", how.c_str());
        got.empty() ? ++failed : ++looked;
        return !got.empty();
    }
    // Your ped in what they came in with, what was picked and LOOK, the one that's only looked at
    void dress(Visit& v, uint32_t look) {
        if (look && !tryOn(look, false)) {
            if (page::highlighted() != look && !as.count(look)) return void(shown = 0xFFFFFFFFu);  // scrolled on: as it is until the next one
            look = 0;
        }
        const Ped ped = game::lentPed();
        std::vector<metaped::Worn> with;
        std::vector<uint32_t> on;
        auto add = [&](uint32_t it) { for (const metaped::Worn& x : as[it]) with.push_back(x), on.push_back(x.item); };
        for (const uint32_t it : picks) if (it != look && !(look && room(look, it))) add(it);
        if (look) add(look);
        const std::vector<metaped::Worn> came = wore(v);
        const int left = wardrobe::studioWear(ped, came, with, {}, on, true);
        if (!left || !game::exists(ped)) return;
        std::vector<metaped::Worn> is;  // one of their own without a key: as the Wardrobe would put it on
        metaped::worn(ped, &is, nullptr);
        const auto c = wardrobe::studioChange(came, with, {}, on);
        std::string off;
        for (const metaped::Worn& x : c.stays) if (!wears(is, x.item) && wardrobe::studioTry(ped, x.item, &x).empty()) off += util::fmt(" %08X", x.item);
        // (his log: 36 of 36 were pieces that had been on before. They get the same second way as their own)
        for (const metaped::Worn& x : c.picks) if (!wears(is, x.item) && (++again, wardrobe::studioTry(ped, x.item, &x).empty())) off += util::fmt(" %08X", x.item);
        if (!off.empty()) util::log("studio: not on your ped now:%s", off.c_str());
    }
    bool press(Visit& v, uint32_t it, double now) {
        handled.insert(it);
        const bool again = pressedAt.count(it) && !leftSince.count(it) && now - pressedAt[it] < 3.0;  // the same press twice, or a question answered
        const bool own = wears(v.ownWore, it) && !bare.count(it) && std::none_of(picks.begin(), picks.end(), [&](uint32_t p) { return std::any_of(v.ownWore.begin(), v.ownWore.end(), [&](const metaped::Worn& x) { return x.item == it && wardrobe::studioRoom(as[p], x); }); });
        if (again) return false;
        pressedAt[it] = now, leftSince.erase(it);
        if (picked(it) || own) {
            picks.erase(std::remove(picks.begin(), picks.end(), it), picks.end());
            if (own) bare.insert(it);
            not_ = it;
            util::log("studio: put back: %s", label(it).c_str());
            return true;
        }
        if (!tryOn(it, true)) return util::log("studio: picked, but it didn't go on: %s", label(it).c_str()), false;
        picks.erase(std::remove_if(picks.begin(), picks.end(), [&](uint32_t p) { return room(it, p); }), picks.end());
        bare.erase(it);
        if (!wears(v.ownWore, it)) picks.push_back(it);
        util::log("studio: picked: %s, %zu in all", label(it).c_str(), picks.size());
        return true;
    }
    void step(Visit& v) {
        const double now = util::now();
        bool changed = false;
        std::vector<uint32_t> p;
        p.swap(g_picks);
        for (const uint32_t it : p) changed = press(v, it, now) || changed;
        const uint32_t is = page::highlighted();
        if (is != at) {
            at = is, since = now;
            for (const uint32_t it : handled) if (it != is) leftSince.insert(it);
            if (not_ && is != not_) not_ = 0;
        }
        const uint32_t look = isPiece(at) && at != not_ ? at : 0;
        if (!changed && look == shown) {  // nothing to do: the rows next to it, so they're in when you get there
            if (unsure) sure(look);
            if (look && now - since > 0.1) {
                if (ahead.empty()) ahead = store::beside(store::lists(), v.lead == 1 ? 1 : 2, look, 3);
                wardrobe::studioAhead(game::lentPed(), ahead);
            }
            return;
        }
        if (!changed && now - since < 0.06) return;  // passing by
        shown = look, ahead.clear(), unsure = unsure || changed;
        dress(v, look);
        if (look && at == look && as.count(look) && !as[look].empty()) all += util::now() - since, most = std::max(most, util::now() - since), ++timed;
    }
    // What's picked is on them, or it isn't picked: looked at once they've stopped on a row
    void sure(uint32_t look) {
        std::string gone;
        const std::vector<metaped::Worn> is = worn();
        unsure = false;
        for (size_t i = picks.size(); i-- > 0;) {
            const uint32_t it = picks[i];
            if (look && it != look && room(look, it)) { unsure = true; continue; }  // (made room for the one looked at)
            if (std::any_of(as[it].begin(), as[it].end(), [&](const metaped::Worn& x) { return wears(is, x.item); })) continue;
            gone += " " + label(it), picks.erase(picks.begin() + long(i));
        }
        if (!gone.empty()) util::log("studio: not on them, so not picked:%s", gone.c_str());
    }
    static std::vector<metaped::Worn> worn() { std::vector<metaped::Worn> w; metaped::worn(game::lentPed(), &w, nullptr); return w; }
    void end(Visit& v) const {
        for (const uint32_t it : picks) for (const metaped::Worn& x : as.at(it)) v.mine.push_back(x.item), v.keyed.push_back(x);
        v.pressed.assign(handled.begin(), handled.end());
        v.ownWore = wore(v);
        util::log("studio: your ped: %d pieces shown on them, %d didn't go on, %zu picked and kept, %zu of their own taken off; %.2f s from a row to the piece on them, %.2f at most, %d passed by, %d put on a second way", looked, failed, picks.size(), bare.size(),
                  timed ? all / timed : 0.0, most, passed, again);
    }
};
bool byKey(const Ped& p, const metaped::Worn& x) {  // on, by the very key it's worn with
    if (x.keyAt < 0 || !x.key.lo || !wardrobe::askPiece(x.key)) return false;  // (one the game doesn't know yet isn't asked for: it would never come)
    for (int i = 0; i < 20 && game::exists(p) && metaped::pieceLoaded(x.key) == 0; ++i) WAIT(100);
    return game::exists(p) && metaped::wearPiece(p, x.key);
}
// Your ped in the place of the lead while the game's screen is open. Nate, 28 Dec, on beta 10: "lucia spawned too", "make sure clothing
// applies to the custom ped its applying to lcucia". The screen hides whoever opened it, makes a copy of them and dresses that (as the
// engine this menu is built on found for the game's shops, its pull request #446 by D-E-N-U). So the copy is found as it comes and kept
// out of sight, your ped stands where it stands, and what it's given to wear goes on your ped.
struct Double {
    std::vector<Ped> known;                 // the peds there were before the screen was asked for
    Ped copy;
    double at = 0, readAt = 0, markedAt = -1e9, lookAt = 0, scriptAt = -1e9, since = 0, toldAt = 0;
    uint32_t puts = 0;
    int tries = 0, looked = 0, copies = 0;
    std::vector<uint32_t> marks, shown, base;
    bool ready() const { return !(copy == Ped{}); }
    // Who could be it: the copies of people the game's script keeps for its screens, and the peds near you. Never every ped in the world:
    // asking for that ends the game under VISE's bridge (menu/src/cost.cpp, worldLine).
    std::vector<Ped> around() {
        const double now = util::now();
        const bool look = now - scriptAt >= (game::exists(copy) ? 2.0 : 0.1);  // the script's memory gone through: some ms, so now and then
        if (look) scriptAt = now;
        std::vector<Ped> all = screenCopies(look);
        for (const Ped& p : game::nearbyPeds(20.f, 64)) if (std::find(all.begin(), all.end(), p) == all.end()) all.push_back(p);
        return all;
    }
    void begin() { known = around(); }
    void find(const Visit& v, bool open) {  // every frame until it's there, then ten times a second: the screen may make another
        const double now = util::now();
        if (game::exists(copy) && now - lookAt < 0.1) return;
        lookAt = now;
        const Vector3 me = game::coords(v.me);
        const uint64_t model = uint64_t(game::modelOf(v.me));
        for (const Ped& p : around()) {
            if (p == v.me || p == game::lentPed() || p == copy) continue;
            const bool old = std::find(known.begin(), known.end(), p) != known.end(), like = uint64_t(game::modelOf(p)) == model;
            const float d = game::dist(game::coords(p), me);
            // the lead's body, new or here and seen; or somebody new right where the lead stands, whatever the game calls the body
            if (like ? old && !(open && ENTITY::IS_ENTITY_VISIBLE(p) && d < 5.f) : old || d > 1.2f) continue;
            if (!old) known.push_back(p);
            game::lentCopy(p);
            copy = p;
            util::log("studio: the screen's copy of %s, no. %d: %016llX:%llX, %.2f m from where you stand: your ped takes its place", v.lead ? "Jason" : "Lucia", ++copies, (unsigned long long)p.a,
                      (unsigned long long)p.b, game::dist(game::coords(p), me));
        }
    }
    void say(const Visit& v) {
        const double now = util::now();
        if (now - toldAt > 10.0) {
            toldAt = now, util::log("studio: in the picture: %s", game::lentState().c_str());
            if (!ready()) for (const Ped& p : around())
                if (const float d = game::dist(game::coords(p), game::coords(v.me)); d < 6.f && !(p == v.me) && !(p == game::lentPed()))
                    util::log("studio: no copy found, but %016llX:%llX (model 0x%016llX) is %.2f m off, seen %d", (unsigned long long)p.a, (unsigned long long)p.b, (unsigned long long)game::modelOf(p), d, ENTITY::IS_ENTITY_VISIBLE(p) ? 1 : 0);
        }
    }
    void step(Visit& v) {
        const double now = util::now();
        if (now - at < 0.15) return;
        at = now;
        const Ped from = game::exists(copy) ? copy : v.me;
        say(v);
        const uint32_t n = shelvesPutCount();
        if (n != puts || now - readAt >= 1.0) {
            puts = n, readAt = now;
            wardrobe::Contents c;
            std::string why;
            if (!wardrobe::load(v.me, &c, &why, v.lead)) return;
            std::vector<uint32_t> is;
            for (const wardrobe::Owned& o : c.items) if (o.worn) is.push_back(o.item);
            std::sort(is.begin(), is.end());
            if (is != marks) marks = is, markedAt = now;
        }
        std::vector<metaped::Worn> on;
        if (!metaped::worn(from, &on, nullptr) || on.empty()) return;
        // What it wears as it comes is the lead's own or the wardrobe's, nothing anybody looked at. It's dressed over the first moments.
        if (since == 0) since = now;
        const bool early = now - since < 1.5;
        auto has = [](const std::vector<uint32_t>& l, uint32_t it) { return std::find(l.begin(), l.end(), it) != l.end(); };
        for (const metaped::Worn& x : on) if (x.item && !has(base, x.item) && (early || has(v.listedBefore, x.item))) base.push_back(x.item);
        std::vector<uint32_t> show;
        for (const uint32_t it : marks)  // picked before and now covered by the one looked at: not both. It's dressed a moment after the mark.
            if (wears(on, it) || now - markedAt < 1.5 || has(v.listedBefore, it)) show.push_back(it);
        for (const metaped::Worn& x : on) {
            if (!x.item || !wardrobe::clothing(x.item, x.cat)) continue;
            if (x.key.lo && !wears(v.keyed, x.item)) v.keyed.push_back(x);  // how the game wears it: the pick goes on by that afterwards
            if (!has(base, x.item) && !has(show, x.item)) show.push_back(x.item), looked += !has(shown, x.item);
        }
        std::sort(show.begin(), show.end());
        if (show != shown) shown = show, tries = 8;
        if (!tries) return;
        const Ped ped = game::lentPed();
        const int left = wardrobe::studioWear(ped, v.ownWore, on, v.listedBefore, show, true);
        if (!left) { tries = 0; return; }
        if (--tries) return;
        std::string off;
        std::vector<metaped::Worn> is;
        for (const metaped::Worn& x : on)  // one that's on as its parts: those
            if (x.item && wardrobe::clothing(x.item, x.cat) && !has(base, x.item)) byKey(ped, x);
        metaped::worn(ped, &is, nullptr);
        for (const uint32_t it : show) if (!has(v.listedBefore, it) && !wears(is, it)) off += util::fmt(" %08X (%s)", it, wardrobe::itemLabel(it).c_str());
        if (!off.empty()) util::log("studio: didn't show on your ped:%s", off.c_str());
    }
    void over() { copy = Ped{}, game::lentCopiesGone(); }  // its last moment: the game takes the copy away now
    void end(const Visit& v) const {
        util::log("studio: %d cop%s of %s, %d pieces looked at or picked shown on your ped; at the end %s", copies, copies == 1 ? "y" : "ies", v.lead ? "Jason" : "Lucia", looked, game::lentState().c_str());
    }
};
// 2.0.0 beta 24: Jason or Lucia with a ped's look on. The game's page makes its picture of them itself; body and all, it has to be the look that's on
// and not the lead under it. Seen to as it comes, and again after every new one.
struct Likeness {
    Ped copy;
    double next = 0;
    int fixes = 0, told = 0;
    void step(const Visit& v, double now) {
        if (now < next) return;
        next = now + 0.5;
        Ped is = page::copy();
        if (!game::exists(is) && v.someone && !(game::exists(copy) && now < scanAt)) {  // (the store page's: among the copies the script keeps)
            scanAt = now + 3.0;
            for (const Ped& p : screenCopies(true)) if (game::exists(p) && !(p == v.me) && game::dist(game::coords(p), game::coords(v.me)) < 1.5f) { is = p; break; }
        } else if (!game::exists(is)) is = copy;
        if (!game::exists(is) || is == v.me) return;
        const bool fresh = !(is == copy);
        copy = is;
        if (!v.someone && !fresh) return;
        std::vector<metaped::Worn> mine, on;
        if (!metaped::worn(v.me, &mine, nullptr) || !metaped::worn(is, &on, nullptr) || on.empty()) return;
        std::string less;
        std::vector<metaped::Worn> want;
        for (const metaped::Worn& x : mine) if (x.item && metaped::buildPart(x.cat) && !wears(on, x.item)) want.push_back(x), less += util::fmt(" %08X:%s", x.item, metaped::name(x.cat).c_str());
        if ((fresh || !want.empty()) && told < 12) ++told, util::log("studio: the page's picture of %s%s: %zu pieces, %zu on them; of their body %zu aren't on it%s", v.lead ? "Jason" : "Lucia", v.someone ? " with a ped's look on" : "", on.size(), mine.size(), want.size(), less.c_str());
        if (!v.someone || want.empty() || fixes >= 12) return;
        ++fixes;
        const bool whole = wearlook::onPicture(is);  // (a head and a body only come with a whole look)
        on.clear();
        if (!game::exists(is) || !metaped::worn(is, &on, nullptr)) return;
        int n = 0, less_ = 0;
        for (const metaped::Worn& x : mine) if (x.item && !wears(on, x.item)) ++less_, n += byKey(is, x);
        util::log("studio: the look was put on the page's picture%s; %d of the %d pieces it still lacked", whole ? "" : ", piece by piece", n, less_);
    }
private:
    double scanAt = 0;
};
uint32_t personOf(int lead) { return lead == 1 ? 0x072B3FF4u : 0xD058819Fu; }

bool prepare(Visit& v, std::string* why) {
    v.me = game::me();
    v.lead = game::lead();
    if (!failsafe::studioHold()) return *why = "The game's saves can't be held on this setup, so it stays shut: nothing tried on may end up in your save", false;
    for (int i = 0; i < 80 && failsafe::saveRuns(); ++i) WAIT(100);
    if (failsafe::saveRuns()) return *why = "The game is saving. Try again in a moment", false;
    wardrobe::Contents c;
    if (!readWardrobe(v.lead, &c, why)) return *why = "Your wardrobe can't be read now (" + *why + ")", false;
    wardrobe::Contents other;
    std::string none;
    const size_t both = c.items.size() + (wardrobe::load(v.me, &other, &none, 1 - v.lead) && other.male == 1 - v.lead ? other.items.size() : 0);
    if (both > kRoomForMore) return *why = "Your wardrobe is too full to add anything to it", false;
    g_ledger.begin(v.lead, recs(c));
    for (const wardrobe::Owned& o : c.items) if (o.worn) v.listedBefore.push_back(o.item);
    v.leadListed = v.listedBefore;
    v.held = wardrobe::heldOutfitOf(personOf(v.lead));
    metaped::worn(v.me, &v.wore, nullptr);
    v.look = wearlook::lookOn(v.me);
#ifdef OBM_TEST
    v.look = v.look || sim.look;
#endif
    v.someone = v.look || (swapped && swapped());
    util::log("studio: %s: %zu pieces in the wardrobe (%zu in both), %zu worn there, %zu on the body, held outfit %08X, look on %d", v.lead ? "Jason" : "Lucia", c.items.size(), both,
              v.listedBefore.size(), v.wore.size(), v.held, wearlook::lookOn(v.me) ? 1 : 0);
    if (storeWay()) return page::can(why);
    if (!shelvesReady(why)) return false;
    return shelvesTakeOver(why);  // before anything is moved or booked
}
// The lead's wardrobe marked with what your ped wears, for the visit: so the screen shows theirs as worn and not the lead's, and what's
// picked is told from it. What a ped wears that no wardrobe knows has no mark; it's on them all the same.
bool markAsOwn(Visit& v, std::string* why) {
    wardrobe::Contents c;
    if (!readWardrobe(v.lead, &c, why)) return false;
    std::set<uint32_t> owned, want;
    for (const wardrobe::Owned& o : c.items) owned.insert(o.item);
    auto known = [](uint32_t id) { return wardrobe::studioBookable(id) || piece(id); };
    std::vector<uint32_t> book;
    for (const metaped::Worn& x : v.ownWore)
        if (x.item && wardrobe::clothing(x.item, x.cat) && known(x.item) && want.insert(x.item).second && !owned.count(x.item) && book.size() < 25) book.push_back(x.item);
    if (!book.empty()) {
        for (const uint32_t id : book) g_ledger.booked(id);
        remember();
        int kept = 0, refused = 0;
        wallet::addItems(v.me, book.data(), int(book.size()), &kept, &refused, true);
        pause(kAddWait);
        if (!readWardrobe(v.lead, &c, why)) return false;
        g_ledger.seen(recs(c));
        remember();
    }
    int off = 0, on = 0;
    for (const wardrobe::Owned& o : c.items) if (o.worn && known(o.item) && !want.count(o.item)) wardrobe::equip(c.inv, o.guid, false), ++off;
    std::set<uint32_t> done;
    for (const wardrobe::Owned& o : c.items) if (want.count(o.item) && done.insert(o.item).second && !o.worn) wardrobe::equip(c.inv, o.guid, true), ++on;
    pause(300);
    if (!readWardrobe(v.lead, &c, why)) return false;
    v.listedBefore.clear();
    for (const wardrobe::Owned& o : c.items) if (o.worn) v.listedBefore.push_back(o.item);
    util::log("studio: the wardrobe shows what your ped wears: %zu of %zu pieces known to it (%zu borrowed), %d marked, %d of the lead's not for now", want.size(), v.ownWore.size(), book.size(), on, off);
    return true;
}
void lookBack(const Visit& v) {
    const Ped me = game::me();
    if (wearlook::lookOn(me)) {  // the ped you wear: their look first, if the game built the lead over it
        std::vector<metaped::Worn> on;
        metaped::worn(me, &on, nullptr);
        bool there = true;
        for (const metaped::Worn& x : v.wore)
            if (metaped::buildPart(x.cat) && std::none_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) there = false;
        if (!there) util::log("studio: the look went: on again: %d", wearlook::putOnAgain() ? 1 : 0);
    }
}
// The lead as they were before the visit, piece by piece. How many differ after it.
int leadAsBefore(const Visit& v) {
    if (game::me() == v.me) lookBack(v);
    std::vector<metaped::Worn> is;
    auto differ = [&] {
        is.clear();
        metaped::worn(v.me, &is, nullptr);
        return int(std::count_if(v.wore.begin(), v.wore.end(), [&](const metaped::Worn& x) { return x.item && !wears(is, x.item); }) +
                   std::count_if(is.begin(), is.end(), [&](const metaped::Worn& x) { return x.item && !wears(v.wore, x.item); }));
    };
    int n = 0;
    for (int round = 0; round < 3 && game::exists(v.me) && (n = differ()) > 0; ++round) {
        wardrobe::studioWear(v.me, v.wore, is, v.leadListed, v.leadListed);
        differ();
        for (const metaped::Worn& x : v.wore) if (x.item && !wears(is, x.item)) byKey(v.me, x);
        pause(200);
    }
    std::string list;
    for (const metaped::Worn& x : v.wore) if (n && x.item && !wears(is, x.item)) list += util::fmt(" -%08X", x.item);
    for (const metaped::Worn& x : is) if (n && x.item && !wears(v.wore, x.item)) list += util::fmt(" +%08X", x.item);
    util::log("studio: %s %s: %zu pieces, %d differ%s", v.lead ? "Jason" : "Lucia", n ? "is NOT quite as before" : "is as before the visit", v.wore.size(), n, list.c_str());
    return n;
}
// The game dresses a lead a while after their worn marks changed, also one that's out of sight by then: looked at for some time after a
// visit, so whoever you switch to has on what they had.
struct Behind { Visit v; double until = 0, next = 0; int fixed = 0; } g_behind;
void behindTick(double now) {
    Behind& b = g_behind;
    if (now >= b.until || now < b.next) return;
    b.next = now + 1.0;
    if (!game::exists(b.v.me) || game::me() == b.v.me || game::lead() >= 0) return void(b.until = 0);  // (parked, or you're them: theirs from here on)
    std::vector<metaped::Worn> is;
    if (jobs::busy() || !metaped::worn(b.v.me, &is, nullptr) || is.empty()) return;
    const auto less = [](const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& c) { return std::any_of(a.begin(), a.end(), [&](const metaped::Worn& x) { return x.item && !wears(c, x.item); }); };
    if (!less(b.v.wore, is) && !less(is, b.v.wore)) return;
    if (++b.fixed > 5) return void(b.until = 0);
    util::log("studio: the game dressed %s again after the visit: put right", b.v.lead ? "Jason" : "Lucia");
    jobs::post(kName, [] { if (game::exists(g_behind.v.me) && !(game::me() == g_behind.v.me)) leadAsBefore(g_behind.v); });
}
// Every piece of clothing in the game, read and put where the game can find it. When that can't be: only the shops' own, and G_ONLY says why.
void readPieces(bool male) {
    std::string w;
    piecesWarm();
    for (const double from = util::now(); piecesHave(&w) == Have::Reading && util::now() - from < kReadWait && !g_leave;) g_say = "Reading every piece of clothing in your game", pause(100);
    g_say = "Opening the studio";
    if (piecesHave(&w) == Have::Reading) w = "they're still being read from your game: try again in a minute";
    else if (piecesIn(male, &w)) w.clear();
    if (!w.empty()) g_only = w, util::log("studio: only the shops' clothes: %s", w.c_str());
    g_clock.lap("pieces");
}
std::string grouped(int n) { return n < 1000 ? util::fmt("%d", n) : util::fmt("%d,%03d", n / 1000, n % 1000); }
size_t listedFor(bool male) {  // what our store has for them when everything is in
    return size_t(std::count_if(store::lists().stock.begin(), store::lists().stock.end(), [male](const auto& s) { return store::lists().sections[s.first].tree == (male ? 1u : 2u); }));
}
// Our store, for the store page.
bool stockStore(Visit& v, std::string* why) {
    const bool male = v.lead == 1;
    readPieces(male);
    std::set<uint32_t> shops;
    for (const auto& s : store::lists().stock) if (wardrobe::studioBookable(s.second)) shops.insert(s.second);
    wardrobe::Contents c;
    if (!readWardrobe(v.lead, &c, why)) return false;
    for (const wardrobe::Owned& o : c.items) shops.erase(o.item);  // one that isn't there, to see that it can be taken out again
    if (!shops.empty() && !provesOut(v.lead, shops, why)) return false;
    if (v.own && !markAsOwn(v, why)) return false;
    size_t n = 0;
    if (!store::in(male, [](uint32_t id) { return piece(id) || wardrobe::studioBookable(id); }, &n, why)) return false;
    g_count[male] = int(n);
    return true;
}
// 2.0.0 beta 24: the salon and the parlor open on the game's own page. What went wrong there is no reason to have none: from here on this visit is the
// one of beta 20, in the dark until it's there.
void secondWay() {
    g_real = false;
    salon::notReal(), store::out(), page::off();
    g_pins[0] = g_pins[1] = 0;
    g_light = false;
    curtain(true, util::fmt("Opening %s", here()));
}
// The salon's: nothing is ever booked by us there, but a click of the mouse can still make the page buy a stand-in. So here too: only when one
// piece can be put in and taken out again.
bool stockSalon(Visit& v, std::string* why) {
    std::set<uint32_t> shops;
    for (const wardrobe::StudioItem& x : wardrobe::studioItems(v.lead == 1)) if (!x.found && wardrobe::studioBookable(x.id)) shops.insert(x.id);
    wardrobe::Contents c;
    if (!readWardrobe(v.lead, &c, why)) return false;
    for (const wardrobe::Owned& o : c.items) shops.erase(o.item);
    if (!shops.empty() && !provesOut(v.lead, shops, why)) return false;
    size_t n = 0;
    if (g_real && !v.own) {
        std::string w;
        g_say = util::fmt("Opening %s", here());
        if (salon::stockReal(v.lead == 1, &n, &w)) return true;
        util::log("salon: not on the game's own page this time: %s: the way before that", w.c_str());
        secondWay();
    }
    if (g_leave) return *why = kLeft, false;
    return salon::stock(v.lead == 1, &n, why);
}
bool stock(Visit& v, std::string* why) {
    g_only.clear();
    if (salonOn()) return stockSalon(v, why);
    if (storeWay()) return stockStore(v, why);
    const bool male = v.lead == 1;
    std::vector<std::vector<uint32_t>> shelves;
    if (g_size == kShelves) {
        readPieces(male);
        shelvesFill(male, wardrobe::studioItems(male), piecesOf(male));
    }
    if (!shelvesRead(male, &shelves)) return *why = "the game's list of clothes can't be read", false;
    wardrobe::Contents c;
    if (!readWardrobe(v.lead, &c, why)) return false;
    std::set<uint32_t> owned, may, shops;  // may: ours to offer; shops: of those, the shops' own
    for (const wardrobe::Owned& o : c.items) owned.insert(o.item);
    size_t listed = 0, mine = 0, others = 0;
    std::vector<uint32_t> shut;
    std::set<uint32_t> all;
    for (const auto& s : shelves) all.insert(s.begin(), s.end());
    for (const uint32_t id : all) {
        ++listed;
        if (owned.count(id)) {
            ++mine;
            if (!UNLOCK::UNLOCK_IS_VISIBLE(id, 0) || !UNLOCK::UNLOCK_IS_UNLOCKED(id, 0)) shut.push_back(id);
        } else if (wardrobe::studioBookable(id)) may.insert(id), shops.insert(id);
        else if (g_size == kShelves && piece(id)) may.insert(id);
        else ++others;
    }
    if (may.empty()) return *why = "there's nothing to add: every piece is yours already", false;
    if (!provesOut(v.lead, shops.empty() ? may : shops, why)) return false;
    if (v.own && !markAsOwn(v, why)) return false;
    const std::vector<uint32_t> pieces = offer(shelves, owned, may, g_size == kShelves ? 0 : kShortList);
    std::vector<uint32_t> first;  // a shop's piece opens a shelf where there is one
    {
        std::vector<uint32_t> sold;
        std::set_intersection(pieces.begin(), pieces.end(), shops.begin(), shops.end(), std::back_inserter(sold));
        std::vector<std::vector<uint32_t>> own;  // another mod's shelves needn't open: what they have is on the shops' own too
        if (!shelvesRead(male, &own, true)) own = shelves;
        first = openers(own, owned, sold);
        std::set<uint32_t> shown = owned;
        shown.insert(first.begin(), first.end());
        const std::vector<uint32_t> rest = openers(own, shown, pieces);
        first.insert(first.end(), rest.begin(), rest.end());
    }
    util::log("studio: %zu shelves list %zu pieces, %zu yours; %zu more on offer (%zu no shop has); %zu of another mod's lists only; %zu shelves are empty and get one", shelves.size(), listed,
              mine, pieces.size(), size_t(std::count_if(pieces.begin(), pieces.end(), [&](uint32_t id) { return !shops.count(id); })), others, first.size());
    for (size_t at = 0; at < first.size(); at += 25) {
        const int n = int(std::min<size_t>(25, first.size() - at));
        for (int i = 0; i < n; ++i) g_ledger.booked(first[at + size_t(i)]);
        remember();
        int kept = 0, refused = 0;
        wallet::addItems(v.me, first.data() + at, n, &kept, &refused, true);
        g_say = util::fmt("Filling the shelves: %zu of %zu", at + size_t(n), first.size());
        pause(kAddWait);
    }
    if (!first.empty()) {
        if (!readWardrobe(v.lead, &c, why)) return false;
        const int fresh = g_ledger.seen(recs(c));
        util::log("studio: %d of %zu are in the wardrobe", fresh, first.size());
        remember();
    }
    return shelvesOpen(v.me, pieces, shut, why);
}
// The button that puts a piece on in the game's screen: A or cross, Enter, Space or the mouse.
// Back or Escape, pressed while it's still dark. The game doesn't get Escape meanwhile: its pause menu would come up behind the curtain.
bool backDown() {
#ifdef OBM_TEST
    if (sim.back) return true;
#endif
    util::Pad pad{};
    uint32_t layer = 0;
    if (util::padState(&pad) && (pad.buttons & 0x2000)) return true;
    if (pads::layerButtons(&layer) && (layer & 0x2000)) return true;
#if defined(_WIN32) && defined(_MSC_VER)
    if (pads::inFront()) for (const int vk : {VK_ESCAPE, VK_BACK}) if (GetAsyncKeyState(vk) & 0x8000) return true;
#endif
    return false;
}
void backTick() {
    static bool was = true;
    if (!g_opening) return void(was = true);  // (one that's still down from the menu doesn't count)
    pads::blockKey(VK_ESCAPE);
    const bool down = backDown();
    if (down && !was && !g_leave) g_leave = true, g_say = "Leaving", util::log("studio: Back or Escape was pressed before it opened");
    was = down;
}
bool pickDown(bool mouse) {
#ifdef OBM_TEST
    if (!mouse && sim.button) return true;
#endif
#if defined(_WIN32) && defined(_MSC_VER)
    if (mouse) return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
#else
    if (mouse) return false;
#endif
    util::Pad pad{};
    uint32_t layer = 0;
    if (util::padState(&pad) && (pad.buttons & 0x1000)) return true;
    if (pads::layerButtons(&layer) && (layer & 0x1000)) return true;
#if defined(_WIN32) && defined(_MSC_VER)
    for (const int vk : {VK_RETURN, VK_SPACE}) if (GetAsyncKeyState(vk) & 0x8000) return true;
#endif
    return false;
}
// What's marked as worn after a visit, without what was only looked at: marked, but the last time it went on no button was pressed.
std::vector<uint32_t> selected(const wardrobe::Contents& c, const std::vector<uint32_t>& before) {
    std::vector<uint32_t> v;
    const std::vector<Put> puts = shelvesPuts();
    for (const wardrobe::Owned& o : c.items) {
        if (!o.worn) continue;
        const auto last = std::find_if(puts.rbegin(), puts.rend(), [&o](const Put& p) { return p.on && p.g[0] == o.guid[0] && p.g[1] == o.guid[1]; });
        if (last != puts.rend() && !last->pressed && std::find(before.begin(), before.end(), o.item) == before.end()) {
            util::log("studio: %08X (%s) was only looked at: not kept", o.item, wardrobe::itemLabel(o.item).c_str());
            continue;
        }
        v.push_back(o.item);
    }
    return v;
}
// The store menu broke off in the game's script. The script is put right again where the call was made (studio_vm.h); what the game had made for
// the menu by then goes from here: the picture is the player's own again, and the copy of the lead that would be left standing is gone.
void broken(Visit& v) {
    g_light = false;
    curtain(true, "Putting everything back");
    if (game::lent() || salonOn()) game::lentCopiesGone();
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    int gone = 0;
    for (Ped p : screenCopies(true))
        if (game::exists(p) && !(p == v.me) && !(p == game::me()) && !(p == game::lentPed()) && game::modelOf(p) == game::modelOf(v.me) && game::dist(game::coords(p), game::coords(v.me)) < 1.5f) gone += game::deleteEntity(p);
    util::log("studio: the store menu broke off: the picture is given back, %d cop%s of %s taken away", gone, gone == 1 ? "y" : "ies", v.lead ? "Jason" : "Lucia");
}
// The screen from asking for it until it's closed. False: it never came.
bool show(Visit& v, std::string* why) {
    struct Watch { Watch() { g_watch = true; } ~Watch() { g_watch = false; } } watching;
    Double twin;
    Mine mine;
    struct End { Visit& v; Double& d; Mine& m; ~End() { if (v.own || (salonOn() && !salon::real())) d.end(v); if (v.own && storeWay() && !salonOn()) m.end(v); } } end{v, twin, mine};
    g_picks.clear();
    const bool other = v.own || (salonOn() && !salon::real());  // who's in the picture isn't the screen's copy
    const double most = ownPage() ? 35.0 : 20.0;  // (inside a building the salon's waits up to 10 s for a chair of that building's)
    Likeness like;
    if (other) twin.begin();
    struct Asked {
        bool on = storeWay();
        Asked() { if (on) util::writeFile(util::dataDir() + kAskedFile, "asked for\n"); }
        void done() { if (on) on = false, DeleteFileW((util::dataDir() + kAskedFile).c_str()); }
        ~Asked() { if (on && page::broke()) util::writeFile(util::dataDir() + kAskedFile, "broke off\n"); else done(); }
    } asked;
    g_asked = true;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const Open o = pageOpen(v.me, v.lead == 1, why);
        if (o == Open::Busy && attempt == 0) {  // a load or a scene still ending
            util::log("studio: not yet: %s", why->c_str());
            for (int i = 0; i < 100 && !g_leave; ++i) WAIT(100);
            if (g_leave) return *why = kLeft, false;
            continue;
        }
        if (o != Open::Started) return false;
        if (g_leave) return page::leave(), *why = kLeft, false;
        util::log("studio: the screen was asked for (try %d)", attempt + 1);
        const double from = util::now();
        double shownAt = 0, readAt = 0;
        bool lit = false, closing = false;
        size_t worn = 0;
        int stopped = 0;
        for (;;) {
            const double now = util::now();
            if (g_failed) throw std::runtime_error("the menu's part of it broke off");
            stopped = now - g_tickAt > 4.0 ? stopped + 1 : 0;
            if (stopped > 5) throw std::runtime_error("the menu itself has stopped");
            const bool shown = pageShown(), on = shown || pageOn();
            if (!shownAt && shown) {
                shownAt = now, g_opening = false;
                g_clock.lap("the game's screen");
                util::log("studio: the screen is open after %.1f s; since you pressed Enter %s", now - from, g_clock.text().c_str());
            }
            if (shownAt && shown && now - shownAt > 3.0) asked.done();  // it came, and it stays
            if (shownAt && !closing && ((storeWay() && page::closing()) || !shown)) {
                closing = true, util::log("studio: closing: it's off the screen after %.1f s", now - shownAt);
                if (other) twin.over(), game::lentShow(false), g_darkTo = 1.f;
            }
            if (other && !closing) twin.find(v, shownAt > 0);
            // With a ped of your own the curtain waits for the screen's copy, so that nobody sees it
            if (shownAt && !lit && (!other || twin.ready() || now - shownAt > 1.5) && (!salonOn() || salon::seated() || now - shownAt > 5.0)) {
                lit = true;
                if (v.own) game::lentShow(true);
                g_darkTo = 0.f, g_say.clear();
            }
            if (!storeWay()) shelvesFrame(game::me(), !shownAt || now - shownAt < 1.0);
            if (salonOn()) { if (shownAt && shown && !closing) { if (other) twin.say(v); salon::step(now, page::highlighted(), &g_picks); } }
            else if (v.own && shownAt && shown && !closing && storeWay()) twin.say(v), mine.step(v);
            else if (v.own && shownAt && shown && !closing) twin.step(v);
            if (other && lit && !shown) game::lentShow(false), g_darkTo = 1.f;  // closing: the game shows the lead again now
            if (!on && !pageWaits() && (shownAt || now - from > 6.0 || storeWay())) break;
            // (the store page is there in 2 s, or never; the wardrobe screen has long lists to read)
            if (!v.own && shownAt && shown && !closing) like.step(v, now);
            if (!shownAt && now - from > (storeWay() ? most : 65.0)) break;
            if (!shownAt && storeWay() && page::turnless()) return page::leave(), *why = kNoTurn, false;
            if (g_leave) {
                page::leave(), util::log("studio: left %s", shownAt ? "from the menu" : "before it opened");
                if (!shownAt) *why = kLeft;
                return shownAt > 0;
            }
            if (now - readAt > 1.0) {  // what was put on meanwhile: known by its record, so it can go again whatever happens
                readAt = now;
                bool fresh = false;
                for (const uint32_t id : shelvesBooked()) g_ledger.booked(id), fresh = true, ++worn, util::log("studio: put on: %08X (%s), no. %zu", id, wardrobe::itemLabel(id).c_str(), worn);
                wardrobe::Contents c;
                std::string w;
                if (shownAt && wardrobe::load(game::me(), &c, &w, v.lead)) fresh = g_ledger.seen(recs(c)) > 0 || fresh, fresh = adopt(c) || fresh;
                if (fresh) remember();
            }
            if (!game::exists(game::me()) || ENTITY::IS_ENTITY_DEAD(game::me())) { util::log("studio: the character is gone"); break; }
            WAIT(0);
        }
        if (shownAt && util::now() - shownAt > 2.0) return util::log("studio: the screen was closed after %.0f s, %zu pieces put on", util::now() - shownAt, worn), true;
        util::log("studio: the screen %s", shownAt ? "closed by itself" : "didn't come");
        if (ownPage()) return *why = page::why().empty() ? std::string("the game's own page didn't come") : page::why(), page::broke() ? broken(v), false : (page::leave(), false);  // (there's a second way: visitThere)
        const bool slow = util::now() - from > 15.0;  // it isn't waited for twice as long
        const std::string whyNot = page::why();
        if (storeWay() && page::broke()) return broken(v), *why = whyNot, false;
        if (storeWay()) page::leave();
        g_light = false;
        curtain(true, "One more try"), g_opening = true;
        if (storeWay()) {
            util::log("studio: the store page: %s", whyNot.c_str());
            if (attempt || slow) return *why = (whyNot.empty() ? std::string("the game's store menu didn't come") : whyNot), false;
        } else scriptBack();
        for (int i = 0; i < 20 && !g_leave; ++i) WAIT(100);
        if (g_leave) return *why = kLeft, false;
    }
    return *why = "the game didn't open its wardrobe", false;
}
// What was picked goes on the way a pick in the Wardrobe does, and nothing of it is kept until it's saved.
void wearPicks(Visit& v, const std::vector<uint32_t>& listedAfter) {
    const Ped me = game::me();
    if (!game::exists(me) || game::lead() != v.lead) return;
    lookBack(v);
    const int left = wardrobe::studioWear(game::me(), v.wore, v.wears, v.listedBefore, listedAfter);
    if (left) util::log("studio: %d didn't go on", left);
}
// Our page is ended before anything is put back. Still on its way: it gives up at its next turn, with what the game had loaded for it given back.
// BROKE: it can be on the screen; only the player closes it properly, so it's waited for.
void pageEnd(bool broke) {
    if (broke && game::lent()) game::lentCopiesGone();
    if (!storeWay()) return;
    page::leave();
    const double from = util::now();
    bool said = false;
    g_watch = true;
    for (;;) {
        const double t = util::now() - from;
        const page::At at = page::at();
        // (the game gives the salon's its turn itself: one that's asked to go is waited for, or it would still come up later)
        if (ownPage() && (at == page::At::Coming || at == page::At::Up) && !page::turnless() && t < 18.0) { if (util::now() - g_tickAt > 3.0) page::frame(); WAIT(0); continue; }
        if (at == page::At::Coming ? page::turnless() || t > 1.0 : at != page::At::Up || !broke || t > 600.0) break;
        if (at == page::At::Up && !said) {
            said = true, g_darkTo = 0.f, g_say.clear();
            util::log("studio: its menu is still open: waiting until it's closed");
            util::notify("%s: something went wrong. Leave its menu with Back and everything is put back", kName);
        }
        if (util::now() - g_tickAt > 3.0) page::frame();
        WAIT(0);
    }
    g_watch = false;
}
std::string pedText(const Ped& p) { return util::fmt("%016llX %016llX %016llX %s\n", (unsigned long long)p.a, (unsigned long long)p.b, (unsigned long long)game::modelOf(p), session().c_str()); }
struct Trip {
    Visit v;
    std::string why;
    bool held = false, came = false, fallback = false, lost = false;  // held: from here on there's something to put back
    bool returned = false;  // your own ped has control again
};
// The chair, then the page. On the game's own first, and where that one doesn't come, the way before it, in the same visit.
constexpr double kOwnCloses = 18.0;  // s: the salon's and the parlor's page is asked three times, 5 s apart (page::Run)
bool seatAndShow(Trip& t) {
    Visit& v = t.v;
    if (ownPage()) {
        g_pins[0] = g_pins[1] = 0;
        std::string w;
        const bool sits = salon::seatReal(v.me, game::heading(v.me), g_pins, &w);
        g_clock.lap("the chair");
        if (sits && show(v, &w)) return true;
        if (page::broke() || g_leave || w == kNoTurn) return t.why = g_leave ? kLeft : w, false;  // (the second way would have to wait for the same)
        util::log("salon: the game's own page: %s: the way before that", w.c_str());
        const auto still = [] { return page::at() == page::At::Coming || page::at() == page::At::Up; };
        for (const double from = util::now(); still() && util::now() - from < kOwnCloses;) WAIT(0);
        if (still()) return t.why = "the game's own menu didn't close again. Leave it with Back if it's on your screen", false;
        secondWay();
        size_t n = 0;
        if (!salon::stock(v.lead == 1, &n, &t.why)) return false;
        g_opening = true;
    }
    if (salonOn()) salon::seat(v.own ? game::lentPed() : v.me, game::heading(v.me)), g_clock.lap("the chair");
    return show(v, &t.why);
}
void visitThere(Trip& t) {
    Visit& v = t.v;
    std::string& why = t.why;
    bool &came = t.came, &fallback = t.fallback;
    if (session::story()) {  // a ped of your own
        const Ped ped = game::me();
        v.own = true;
        metaped::worn(ped, &v.ownWore, nullptr);
        util::writeFile(util::dataDir() + kLentFile, pedText(ped));
        if (g_light) g_light = false, curtain(true, "Opening the studio");
        if (!game::lend(PED::IS_PED_MALE(ped) ? 1 : 0, &why)) v.own = false, why = "it needs Jason or Lucia for a moment, and " + why;
        g_clock.lap("control lent");
    }
    if (!why.empty() || !prepare(v, &why)) return;
    t.held = true;
    remember();
    g_clock.lap("saves held, checks");
    if (g_light && !roomWillStay(v.me)) g_light = false, curtain(true, "Opening the studio");
    roomStart(v.me);
    bool full = stock(v, &why);  // the room loads meanwhile
    g_clock.lap("shelves");
    if (full && g_leave) full = false, why = kLeft;
    if (full) {
        const bool there = roomReady(v.me, &v.where, &fallback);
        g_clock.lap("rest of the room");
        if (!there) why = g_leave ? kLeft : "There's no room for the camera here. Try again where there's more space around you";
        g_say = fallback ? std::string("No room for the camera here: opening in a room of the game") : salonOn() ? util::fmt("Opening %s", here()) : std::string("Opening the studio");
        if (there && g_leave) why = kLeft;
        else if (there && !roomStand(v.me)) why = "the floor there didn't hold";
        else if (there) g_clock.lap("standing still"), came = seatAndShow(t);
    }
}
void visitBack(Trip& t) {
    Visit& v = t.v;
    const bool came = t.came;
    bool& lost = t.lost;
    // The end, whatever happened before it
    g_opening = false;
    g_clock.start();
    curtain(true, "Putting everything back");
    game::lentShow(false);
    if (!g_light) WAIT(300);  // the game's own end of its screen
    if (salonOn()) salon::stand();  // off the chair, and it's gone
    std::string bought;
    if (ownPage() && !salon::nothingBought(game::me(), v.lead, &bought)) {
        g_stuck = g_bought = true;
        util::log("salon: NOT as it was: %s. The game's saves stay held", bought.c_str());
        util::notify("%s: something of it stayed in the game's own save. The game won't save by itself now: load your last save, and don't save by hand", here());
    }
    metaped::worn(game::me(), &v.wears, nullptr);
    for (const metaped::Worn& x : v.keyed) if (!wears(v.wears, x.item)) v.wears.push_back(x);
    std::vector<uint32_t> after;
    bool byHand = false;
    std::string w;
    wardrobe::Contents c;
    if (readWardrobe(v.lead, &c, &w)) {
        if (adopt(c)) remember();
        after = selected(c, v.listedBefore);
    }
    if (salonOn()) after = v.listedBefore;  // clothes aren't what this was about: they're put on again as they were
    else if (v.own && storeWay()) {  // what your ped was given here comes first; the page's own marks only for what wasn't pressed here
        std::vector<metaped::Worn> kept;
        for (const metaped::Worn& x : v.keyed) if (std::find(v.mine.begin(), v.mine.end(), x.item) != v.mine.end()) kept.push_back(x);
        std::vector<uint32_t> all = v.mine;
        for (const uint32_t it : after) {
            metaped::Worn x;
            x.item = it;
            const auto in = [it](const std::vector<uint32_t>& l) { return std::find(l.begin(), l.end(), it) != l.end(); };
            if (in(all) || in(v.pressed) || in(v.listedBefore) || wardrobe::studioRoom(kept, x)) continue;
            all.push_back(it), util::log("studio: the store page has %08X (%s) as picked too", it, wardrobe::itemLabel(it).c_str());
        }
        after = all;
    } else if (storeWay() && !g_picks.empty()) {  // as Jason or Lucia the page puts a pick on itself and the wardrobe marks it: only if it marked nothing at all
        std::vector<uint32_t> odd;
        std::string what;
        for (const uint32_t it : g_picks) {
            what += util::fmt(" %08X (%s)", it, wardrobe::itemLabel(it).c_str());
            if (const auto had = std::find(odd.begin(), odd.end(), it); had != odd.end()) odd.erase(had);
            else odd.push_back(it);
        }
        const bool kept = std::any_of(after.begin(), after.end(), [&v](uint32_t it) { return std::find(v.listedBefore.begin(), v.listedBefore.end(), it) == v.listedBefore.end(); }) || after.size() != v.listedBefore.size();
        util::log("studio: the button was pressed on %zu pieces:%s; the game %s", g_picks.size(), what.c_str(), kept ? "marked what's picked itself" : "marked none of it: put on from here");
        if (!kept) for (const uint32_t it : odd) if (!wears(v.wore, it)) after.push_back(it), byHand = true;
    }
    util::log("studio: closing: what's on is written down (%zu pieces); taking our clothes out of the game's lists", v.wears.size());
    if (!storeWay()) shelvesClose();
    pageBack();
    if (!storeWay()) shelvesBack();
    g_clock.lap("closing");
    util::log("studio: closing: the game's lists are its own again; on the way back");
    roomHome(game::me());  // it loads while everything is put right
    bool picks = v.own || byHand;  // (the marks were made another's: back in any case)
    const uint32_t heldNow = wardrobe::heldOutfitOf(personOf(v.lead));
    marksRight(v.lead, &picks, &w);
    g_clock.lap("worn marks");
    util::log("studio: closing: the wardrobe's marks are looked after");
    if (picks && heldNow != v.held) wardrobe::setHeldOutfitOf(personOf(v.lead), v.held), util::log("studio: the outfit the game holds put back: %08X, was %08X", v.held, heldNow);
    // As themselves and with nothing of the visit on, the game's own wardrobe has the last word, as at home
    if (v.own) {
        if (game::me() == v.me) leadAsBefore(v), marksRight(v.lead, &picks, &w);
        g_clock.lap("the lead as before");
    } else if (!salonOn() && (picks || (came && v.look))) {
        wearPicks(v, after);
        g_clock.lap("your clothes");
        if (picks && !marksRight(v.lead, &picks, &w)) util::log("studio: %s", w.c_str());  // once more: dressing can touch them
    }
    roomLeave(game::me());
    g_clock.lap("the way back");
    if (v.own && game::me() == v.me) leadAsBefore(v);
    if (v.own) util::log("studio: closing: giving control back to your ped");
    if (v.own && (t.returned = t.returned || game::lentBack(&w))) {
        g_behind = Behind{v, util::now() + 40.0, 0, 0};
        const int left = salonOn() ? 0 : wardrobe::studioWear(game::me(), v.ownWore, v.wears, v.listedBefore, after);
        if (left) util::log("studio: %d didn't go on", left);
        g_clock.lap("your ped");
    } else if (v.own) lost = true;
    if (salonOn() && !lost && (!v.own || t.returned)) {
        if (!v.own) lookBack(v);
        salon::keep(game::me(), v.own ? v.ownWore : v.wore);
        g_clock.lap("what you picked");
        if (!v.own && picks && !marksRight(v.lead, &picks, &w)) util::log("studio: %s", w.c_str());
    }
    util::log("studio: closed in %s", g_clock.text().c_str());
    remember();
    tidyStart(v.lead);  // the rest while you play on; it says so itself when it can't
}
// When putting things back breaks off itself: one by one what must not stay as it is.
void visitLeast(Trip& t) {
    const std::pair<const char*, std::function<void()>> all[] = {
        {"the chair", [] { if (salonOn()) salon::stand(); }},
        {"the store page", [] { pageBack(); }},
        {"the worn marks", [&t] { std::string w; bool picks = true; marksRight(t.v.lead, &picks, &w); }},
        {"the way back", [] { if (roomAway()) roomHome(game::me()), roomLeave(game::me()); }},
        {"your ped", [&t] { std::string w; game::lentCopiesGone(); if (game::lent() && !game::lentBack(&w)) t.lost = true; }},
        {"their clothes", [&t] { if (salonOn() && !t.lost) salon::keep(game::me(), t.v.own ? t.v.ownWore : t.v.wore); }},
        {"the wardrobe", [&t] { remember(), tidyStart(t.v.lead); }},
    };
    for (const auto& [what, f] : all) {
        std::string how;
        if (!util::guarded(f, &how)) util::log("studio: %s: broke off: %s", what, how.c_str());
    }
}
// (Nate, 28 Dec, beta 16: both our scripts were stopped in the middle of a visit, and nobody ended it.) Whatever breaks off in it, a visit is
// ended the same way: its page closed, everybody back where and how they were, the saves let go.
Next visit() {
    Trip t;
    Visit& v = t.v;
    std::string& why = t.why;
    std::string how;
    g_clock.start();
    g_opening = true, g_failed = g_asked = false, g_tickAt = util::now();
    struct Shut { ~Shut() { g_opening = g_light = false, salon::done(); } } shut;
    salon::start(g_kind);
    g_real = salonOn() && !session::story();
    g_light = storeWay() && (!salonOn() || g_real);
    curtain(true, salonOn() ? util::fmt("Opening %s", here()) : std::string("Opening the studio"));
    if (!g_light) g_clock.lap("curtain");
    const bool broke = !util::guarded([&t] { visitThere(t); }, &how);
    if (broke) {
        util::log("studio: the visit broke off: %s", how.c_str());
        g_light = false;
        t.came = false, g_watch = false, g_opening = false, g_failed = false;
        why = "something went wrong in it, so it was closed and everything put back";
    }
    if (t.held) {
        if (!util::guarded([broke] { pageEnd(broke); }, &how)) util::log("studio: closing its menu broke off: %s", how.c_str());
        g_watch = false;
        bool back = false;
        for (int i = 0; i < 2 && !back; ++i) if (!(back = util::guarded([&t] { visitBack(t); }, &how))) util::log("studio: putting everything back broke off: %s", how.c_str());
        if (!back) visitLeast(t);
    }
    if (game::lent() && !game::lentBack(&why)) t.lost = true;
    if (storeWay() && page::broke()) {
        t.came = false;
        if (salonOn()) why = "the game's store menu broke off, so it was closed and you look as you did before. It stays shut until you start the game again. Everything in it is on this menu's own pages too";
        else g_size = kShelves, why = "the game's store menu broke off, so it was closed and you look as you did before. Press it again: it opens The old way now";
        why += ". If you can't move, load your last save";
    }
    if (util::now() - g_tickAt > 3.0) for (int i = 0; i < 1200 && g_tidy; ++i) tidyTick(util::now()), WAIT(50);  // the menu's script does it otherwise
    DeleteFileW((util::dataDir() + kLentFile).c_str());
    curtain(false);
    // It was asked for and didn't come, and all is as before: what opens in its place
    Next next = Next::Nothing;
    if (!t.came && g_asked && !broke && !t.lost && !g_leave && !g_stuck && !(storeWay() && page::broke())) next = salonOn() || g_size != kStore ? Next::Pages : Next::OldWay;
    if (next == Next::OldWay) util::notify("%s: the game's store menu didn't open this time, so it opens the old way now. One moment", kName);
    else if (next == Next::Pages) util::notify("%s: the game's own menu didn't open this time. %s", here(), g_kind == salon::Kind::Hair ? "All of its hair and makeup is on this page too" : g_kind == salon::Kind::Ink ? "All of its tattoos are on this page too" : "All of its clothes are in this menu too");
    else if (t.lost) util::notify("%s: the game didn't give you your own ped back, so you're %s. The character switch or Home has them, as they were before the studio", here(), game::lead() == 1 ? "Jason" : "Lucia");
    else if (!t.came) util::notify("%s: %s", here(), why.c_str());
    else if (!g_only.empty()) util::notify("%s: %s of %s clothes this time, only what the shops sell: %s. What you have on is only worn: to keep it, save it in My Outfits or My Characters", kName,
                                           grouped(g_count[v.lead == 1]).c_str(), grouped(int(listedFor(v.lead == 1))).c_str(), g_only.c_str());
    else if (t.fallback) util::notify("%s: there was no room for the camera where you stood, so it opened in a room of the game. What you have on is only worn: to keep it, save it in My Outfits or My Characters", here());
    else if (salonOn() && !salon::taken()) util::toast("Nothing was picked, so you look as you did before");
    else util::toast("What you have on is only worn. To keep it, save it in My Outfits or My Characters");
    if (!why.empty()) util::log("studio: %s", why.c_str());
    util::log("studio: the visit is over%s", next == Next::OldWay ? ": the old way opens in its place" : next == Next::Pages ? ": this menu's own page opens in its place" : "");
    return next;
}
// What's asked for from the menu: a visit, and where the game's menu doesn't come, what stands in for it.
void visits() {
    Next next = visit();
    if (next == Next::OldWay) {
        g_on = false;                                   // (the last of it is put away meanwhile)
        std::string why;
        for (const double from = util::now(); util::now() - from < 20.0; WAIT(0)) if (why = g_stuck ? "it isn't as it was" : g_tidy ? "the last visit's pieces are still being put away" : blocked(); why.empty() || g_stuck) break;
        g_on = true;
        if (!why.empty()) util::log("studio: the old way isn't opened: %s", why.c_str()), next = Next::Pages;
        else {
            struct Way { const int was = std::exchange(g_size, int(kShelves)); ~Way() { g_size = was; } } way;
            next = visit();
        }
    }
    if (next == Next::Pages) g_pages = g_kind == salon::Kind::Hair ? 2 : g_kind == salon::Kind::Ink ? 3 : 1;
}
void pagesTick() {  // the menu is as it was left: on the page the studio's row is on, with our own lists on it
    static const char* const kRows[3][3] = {{"Clothing", "Wardrobe", "Tops"}, {"Hairstyles", "Hair & Body", "Wardrobe"}, {"Tattoos", "Hair & Body", "Wardrobe"}};
    const auto& rows = kRows[std::exchange(g_pages, 0) - 1];
    ui::open();
    if (ui::currentMenu() < 0) return;
    const auto& items = ui::get(ui::currentMenu()).items;
    for (const char* row : rows)
        for (size_t i = 0; i < items.size(); ++i) if (items[i].key == row) return ui::select(int(i));
}
void open(salon::Kind kind = salon::Kind::None) {
    if (g_on) {  // the way out when the game's screen is gone and that wasn't noticed
        if (util::now() - g_leaveAt < 10.0) g_leave = true, ui::close();
        else g_leaveAt = util::now(), util::notify("%s is open: leave it with Back in the game's own menu. If it isn't on your screen any more, press this again", here());
        return;
    }
    if (page::broke() && (kind != salon::Kind::None || g_size == kStore))
        return util::notify("%s: the game's store menu broke off earlier. Start the game again to open it another time%s", salon::title(kind), kind != salon::Kind::None ? ". Everything in it is on this menu's own pages too" : ", or pick The old way on this row");
    if (doubt() && kind != salon::Kind::None) return g_doubt = 0, util::notify("%s: the game's store menu stopped your game the last time. Press this again to try it anyway. Everything in it is on this menu's own pages too", salon::title(kind));
    if (kind == salon::Kind::None && g_size == kStore) g_doubt = 0;  // chosen again
    if (g_stuck) return util::notify("%s: load your last save first", kName);
    if (g_tidy) return util::notify("%s: the last visit's pieces are still being put away. Try again in a moment", kName);
    if (jobs::busy()) return util::notify("One moment, something is still being put on");
    std::string why = blocked();
    if (why.empty() && scriptReady(&why) && !wallet::removes()) why = "this copy of the game isn't one it knows";
    if (!why.empty()) return util::notify("%s: %s", salon::title(kind), why.c_str());
    util::log("studio: opened from the menu, %s", kind != salon::Kind::None ? salon::title(kind) : g_size == kStore ? "our store" : g_size == kShelves ? "the wardrobe screen" : "the short list");
    if (!jobs::post(salon::title(kind), [kind] {
            g_on = true, g_kind = kind;
            g_leave = false;
            visits();
            g_on = false;
        })) return;
    g_on = true;  // from this frame on
    ui::close();
}
// A visit that was cut short (the plugin reloaded, the game closed): the saves were held, so after a new start there's nothing of it
// left. After a reload there can be: taken out by the ids written down, never by what a piece is.
void lentLeftover() {  // the plugin was reloaded while control was lent: whoever has it now is seen again, and the ped left standing goes
    const auto lines = util::readLines(util::dataDir() + kLentFile);
    DeleteFileW((util::dataDir() + kLentFile).c_str());
    unsigned long long a = 0, b = 0, model = 0;
    char run[128] = {};
    if (lines.empty() || sscanf(lines[0].c_str(), "%llx %llx %llx %127s", &a, &b, &model, run) != 4 || session() != run) return;
    const Ped me = game::me();
    Ped left;
    left.a = a, left.b = b;
    if (left == me) {  // it hadn't come to that, or it was over
    } else if (game::exists(left) && game::modelOf(left) == model) util::log("studio: the ped left from a visit cut short goes: %d", game::deleteEntity(left) ? 1 : 0);
    ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    ENTITY::SET_ENTITY_COLLISION(me, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
    if (!(left == me)) util::notify("%s was cut short, so you're %s. The character switch or Home has your own ped, as they were before the studio", kName, game::lead() == 1 ? "Jason" : "Lucia");
}
void leftovers() {
    salon::leftover();
    Ledger l;
    const auto lines = util::readLines(util::dataDir() + kFile);
    if (lines.empty()) return;
    if (!Ledger::parse(lines, session(), &l)) return util::log("studio: the last visit's file can't be read: nothing done"), forget();
    g_ledger = l;
    std::string why;
    const bool ok = putRight(l.lead(), nullptr, &why);
    util::log("studio: the last visit was cut short: %s", ok ? "nothing of it is left" : why.c_str());
    if (ok) forget();
    else g_stuck = true;
}
}  // namespace

bool active() { return g_on; }
bool leaving() { return g_on && g_leave; }
bool holdsSaves() { return g_on || g_stuck || g_tidy; }
// How many pieces All has for them: as counted at the last visit, before the first one as our lists have them.
int onShow(bool male) {
    if (g_count[male]) return g_count[male];
    static int s_lists[2] = {0, 0};
    std::string why;
    const bool also = piecesHave(&why) != Have::Failed;
    if (!s_lists[male]) {
        const std::set<uint32_t> shops = [] {
            std::set<uint32_t> v;
            for (const auto& s : store::lists().stock) if (wardrobe::studioBookable(s.second)) v.insert(s.second);
            return v;
        }();
        size_t n = 0;
        for (const auto& s : store::lists().stock) n += store::lists().sections[s.first].tree == (male ? 1u : 2u) && (also || shops.count(s.second));
        s_lists[male] = int(n);
    }
    return s_lists[male];
}
void row(ui::Menu& m) {
    std::string why;
    const bool ok = scriptReady(&why), old = doubt();
    const std::string all = util::fmt("All %s", grouped(onShow(game::lead() >= 0 ? game::lead() == 1 : PED::IS_PED_MALE(game::me()) != 0)).c_str());
    m.list(kName, &g_size, {all, "The old way", util::fmt("Quick %zu", kShortList)},
           ok ? (old ? std::string("The store menu stopped your game the last time, so this opens The old way. Pick All to try it again. ") : std::string()) + (g_only.empty() ? std::string() : "Fewer clothes the last time, only what the shops sell: " + g_only + ". ") + "A store of our own in the game's own store menu, from anywhere on foot. All: every piece of clothing, also what only people on the street wear and what no shop "
                "sells, in sections. The old way: the wardrobe screen, as before. Quick: a few from each shelf. It's free, and nothing is kept until you save it here. Opens as whoever "
                "you are, and changes nobody else."
              : "Not available now: " + why + ". Everything else in the menu works as before.")
        .onEnter([] { open(); })
        .noSave()
        .testing();
}
// 2.0.0 beta 20 (Nate, 28 Dec: "can we get the har and tattoo parts now too").
void salonRow(ui::Menu& m, bool ink) {
    std::string why;
    const bool ok = scriptReady(&why);
    const std::string say = ink ? "Sit in a tattoo chair right where you are, or lie down for your back. Pick tattoos, piercings and grillz in the game's own store menu."
                                : "Sit in a salon chair right where you are. Pick hair, hair color, beards, brows, makeup and nails in the game's own store menu.";
    m.action(ink ? kParlor : kSalon, ok ? say + " It's free, for whoever you are now. To keep it, save it here afterwards." : "Not available now: " + why + ". Everything else in the menu works as before.",
             [ink] { open(ink ? salon::Kind::Ink : salon::Kind::Hair); })
        .testing();
}
// 2.0.0 beta 19 (Nate, 28 Dec: "for stuff that goes on the wrist [...] the arm needs to come out like the store where it shows the arm"). The page
// raises the arm of its copy, and the camera goes there. As Jason or Lucia the copy is who you see. With a ped of your own it's out of sight, so
// your ped takes over its pose from the waist up while an arm of it is up, and stands so that its hand is where the copy's is.
struct Arm {
    bool up = false, glass = false, told = false;
    float weight = 0;
    Vector3 off{};
    double wristSince = 0, last = 0;
    unsigned seenAt = 0;
    std::string kind;
    static bool wrist(uint32_t it, std::string* kind) {
        wardrobe::StudioItem s;
        const kitread::Piece* p = isPiece(it) ? piece(it) : nullptr;
        if (!isPiece(it) || !(wardrobe::studioItem(it, &s) || (p && wardrobe::studioItem(p->twin, &s)))) return false;
        *kind = s.kind;
        return s.kind == "Watches" || s.kind == "Bracelets" || s.kind == "Rings" || s.kind == "Gloves";
    }
    void stop() {
        if (last > 0) bodyshape::borrowOver(), game::lentStand(Vector3{}, false);
        *this = Arm{};
    }
    void step(double now) {
        const Ped copy = game::lentStandsFor(), ped = game::lentPed();
        if (!game::exists(copy) || !game::exists(ped)) return stop();
        const float dt = last > 0 ? std::min(0.1f, float(now - last)) : 0.f;
        last = now;
        const bool hand = wrist(page::highlighted(), &kind);
        if (!hand) wristSince = 0, told = false;
        else if (wristSince == 0) wristSince = now;
        bodyshape::Borrowed b;
        const bool ok = bodyshape::borrowPose(copy, ped, weight, up || hand, &b);
        if (ok) up = posecopy::armUp(b.theirs.hip, b.theirs.left.z, b.theirs.right.z, up);
        else up = false;
        weight = posecopy::towards(weight, up ? 1.f : 0.f, dt * 5.f);
        const bool left = b.theirs.left.z > b.theirs.right.z;
        const Vector3 to = left ? b.theirs.left : b.theirs.right, is = left ? b.yours.left : b.yours.right;
        const float k = up && weight > 0.9f ? std::min(1.f, dt * 6.f) : 0.f;
        off = up ? game::vec(off.x + (to.x - is.x) * k, off.y + (to.y - is.y) * k, off.z + (to.z - is.z) * k) : game::vec(off.x * (1 - dt * 6.f), off.y * (1 - dt * 6.f), off.z * (1 - dt * 6.f));
        if (const float m = std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z); m > 0.25f) off = game::vec(off.x * 0.25f / m, off.y * 0.25f / m, off.z * 0.25f / m);
        // One that's out of sight may not be posed at all: it's there then, but see-through
        if (hand && ok && !up && !glass && now - wristSince > 1.0) glass = true, util::log("studio: the arm: the copy's isn't up after a second (posed %u times): it's see-through now instead of hidden", b.seen);
        if (!hand && !up) glass = false;
        game::lentStand(off, glass);
        if (hand && !told && now - wristSince > 2.5) {
            told = true;
            util::log("studio: the arm: %s: %s; the copy's hands %.2f and %.2f over its hip, your ped's %.2f and %.2f; %.2f m apart; posed %u times, your ped with it %u%s%s", kind.c_str(), up ? "up" : "NOT up",
                      b.theirs.left.z - b.theirs.hip, b.theirs.right.z - b.theirs.hip, b.yours.left.z - b.yours.hip, b.yours.right.z - b.yours.hip, game::dist(to, is), b.seen, b.done,
                      b.faults ? util::fmt(", broke off %d times", b.faults).c_str() : "", b.why.empty() ? "" : (": " + b.why).c_str());
        }
    }
} g_arm;
void tickNow(double now) {
#ifdef OBM_TEST
    if (sim.tickBreaks) sim.tickBreaks();
#endif
    backTick();
    if (g_watch && (pickDown(false) || pickDown(true))) shelvesPress();
    if (g_watch) roomLight();
    if (salonOn()) salon::frame(now, g_watch && page::at() == page::At::Up && !page::closing());
    if (g_watch && storeWay() && !salonOn() && game::lent() && page::at() == page::At::Up && !page::closing()) g_arm.step(now);
    else g_arm.stop();
    if (g_watch && storeWay()) {
        page::frame();  // here and not in the visit's own loop: that one stands still while a piece goes on, and the page would with it
        pressTick(now);
        if (page::closing()) game::lentCopiesGone();
    }
    static double look = 0;
    if (!g_on && !g_stuck && !g_tidy && now >= look && ui::isOpen()) {  // its row is chosen: the room loads while you're still in the menu
        look = now + 0.25;
        const int at = ui::selected();
        std::string why;
        if (at >= 0 && ui::currentMenu() >= 0 && size_t(at) < ui::get(ui::currentMenu()).items.size() && ui::get(ui::currentMenu()).items[size_t(at)].key.rfind("Solace ", 0) == 0 && scriptReady(&why) && blocked().empty()) roomWarm();
        if (g_size != kQuick && (game::lead() >= 0 || session::story()) && scriptReady(&why)) piecesWarm();  // from the first time the menu is open: ready when they're wanted
    }
    if (holdsSaves()) failsafe::holdPauseSaves(g_tidy ? "Not saved: the studio's pieces are still being put away. Try again in a moment" : salonOn() ? "Not saved: leave the salon first" : "Not saved: leave Solace Clothing Studio first");
    static double last = 0;
    const float dt = std::min(0.1f, float(now - last));
    last = now;
    if (g_dark != g_darkTo) g_dark = g_darkTo > g_dark ? std::min(g_darkTo, g_dark + dt * 3.f) : std::max(g_darkTo, g_dark - dt * 3.f);
    if (g_dark > 0.f) {
        drawRect(0.f, 0.f, 1.f, 1.f, 0x00000000u | uint32_t(g_dark * 255.f + 0.5f));
        if (g_dark > 0.9f && !g_say.empty()) {
            drawText(here(), 0.5f, 0.46f, 0.034f, 0xFFFFFFFFu, 1);
            drawText(g_say.c_str(), 0.5f, 0.51f, 0.022f, 0xBEBEBEFFu, 1);
            if (g_opening && !g_leave) drawText("Press Back or Escape to leave", 0.5f, 0.56f, 0.018f, 0x8C8C8CFFu, 1);
        }
    } else if (g_light && g_opening && now - g_clock.from > 0.4) {  // nothing is hidden: a line at the bottom until it's there
        drawText(g_leave ? "Leaving" : util::fmt("Opening %s. Back or Escape leaves", here()).c_str(), 0.5f, 0.92f, 0.020f, 0xE6E6E6FFu, 1);
    }
    if (!g_on) behindTick(now);
    if (g_tidy && !g_on) return tidyTick(now);
    if (g_pages && !g_on && !jobs::busy()) pagesTick();
    if (g_on || jobs::busy()) return;
    const int lead = game::lead();
    if (lead < 0 || CAM::IS_SCREEN_FADED_OUT()) { g_leadSince = -1; return; }
    if (g_leadSince < 0) g_leadSince = now;
    if (g_stuck) {  // another save was loaded: its wardrobe isn't the one of the visit
        static double next = 0;
        if (now < next || now - g_leadSince < 5.0) return;
        next = now + 5.0;
        wardrobe::Contents c;
        std::string why;
        const int whose = g_ledger.lead();  // (played or not: both wardrobes are in one inventory)
        if (wardrobe::load(game::me(), &c, &why, whose) && c.male == whose && (g_bought ? g_ledger.plan(recs(c)).otherSave || salon::allRight(game::me()) : g_ledger.clean(recs(c), true, &why))) {
            g_stuck = g_bought = false;
            forget();
            util::log("studio: the wardrobe is all right now: the game may save again");
        }
        return;
    }
    if (g_leftover == 0 && now - g_leadSince > 12.0) {
        g_leftover = 1;
        if (util::fileExists(util::dataDir() + kFile) || util::fileExists(util::dataDir() + kLentFile) || salon::left()) jobs::post(kName, [] { if (util::fileExists(util::dataDir() + kLentFile)) lentLeftover(); leftovers(); });
    }
}
void tick(double now) {
    static int bad = 0;                                // times in a row
    g_tickAt = util::now();
    if (bad > 300 && !g_on) return;
    std::string how;
    if (util::guarded([now] { tickNow(now); }, &how)) return void(bad = 0);
    if (++bad == 1 || bad == 300) util::log("studio: the menu's part broke off: %s (%d in a row)", how.c_str(), bad);
    if (g_on) g_failed = true;                         // the visit is ended
    else if (bad == 300 && (g_tidy || g_stuck)) {
        g_tidy = g_stuck = false;
        util::notify("%s: some pieces tried on may still be in your wardrobe. Load your last save to be sure", kName);
    }
}
#ifdef OBM_TEST
void testWay(int size) { g_size = size; }
void testReset() {
    g_on = g_stuck = g_bought = g_leave = g_tidy = g_opening = false;
    g_pages = 0;
    g_provedLead = -1, g_leftover = 0, g_leadSince = -1, g_leaveAt = -1e9, g_doubt = -1;
    g_dark = g_darkTo = 0;
    g_ledger = Ledger{};
}
#endif
}  // namespace studio
