// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own store page. See studio_page.h.
#include "studio_page.h"

#include "studio.h"
#include "studio_hooks.h"
#include "studio_shops.h"
#include "studio_store.h"
#include "studio_vm.h"

namespace studio {
namespace page {
// ---- The order of things -----------------------------------------------------------------------------------------------------------
namespace { constexpr const char* kBroke = "the game's store menu broke off"; }
void Run::ask() {
    *this = Run{};
    m_at = At::Coming, m_step = Step::Find;
}
void Run::end(Game& g, At at, const char* why) {
    if (m_held) m_held = false, g.putAway();
    m_at = at, m_step = Step::None;
    if (why) m_why = why;
}
// What it had loaded stays: the half of it that's there may still use it, and nobody knows which half.
void Run::brokeOff() {
    m_broke = true, m_held = false;
    m_at = m_seen ? At::Over : At::Failed, m_step = Step::None;
    m_why = kBroke;
}
void Run::step(Game& g) {
    if (m_step == Step::None) return;
    if (m_leave && m_step != Step::Turns) return end(g, At::Failed, "it was left before it opened");
    bool yes = false;
    switch (m_step) {
    case Step::Find: {
        bool later = false;
        if (!g.find(&yes, &later, &m_why)) return brokeOff();
        if (later && ++m_tries < kTries) return;
        if (!yes) return end(g, At::Failed, m_why.empty() ? "the game's store page couldn't be made ready" : nullptr);
        if (!g.resting(&yes)) return brokeOff();
        if (!yes) return end(g, At::Failed, "the game's store page is busy");
        m_step = Step::Load;
        return;
    }
    case Step::Load:
        m_held = true;
        if (!g.load()) return brokeOff();
        m_step = Step::Wait, m_frames = 0;
        return;
    case Step::Wait:
        if (!g.loaded(&yes)) return brokeOff();
        if (yes) m_step = Step::Open;
        else if (++m_frames >= kLoadFrames) end(g, At::Failed, "the game didn't get its store page loaded");
        return;
    case Step::Open:
        if (!g.open()) return brokeOff();
        m_step = Step::Turns;
        return;
    case Step::Turns: {
        Turn t;
        ++m_turns;
        if (m_leave && m_shut < kShutTries && --m_shutFor <= 0) {
            m_shutFor = kShutFrames;
            if (!g.shut(m_shut++)) return brokeOff();
        }
        if (!g.turn(&t)) return brokeOff();
        if (!m_seen && (t.stage >= 2 || t.drawn)) m_seen = true, m_at = At::Up;
        // At rest for a while: closed by the player, or it never came
        m_rest = t.answer == kAtRest && t.stage == 0 ? m_rest + 1 : 0;
        if (m_rest >= kRestFrames) end(g, m_seen ? At::Over : At::Failed, m_seen ? nullptr : "the game kept its store page shut");
        return;
    }
    case Step::None: return;
    }
}
int ownStack(const uint64_t* words, size_t n, const Starts& s) {   // words: from the lowest address up to the base
    int at = -1;
    for (size_t i = 0; i < n; ++i) {
        const uint64_t v = words[i];
        if (s.fiber && v >= s.fiber && v < s.fiber + 0x80) return -1;
        if (s.thread && v >= s.thread && v < s.thread + 0x80) at = int((n - i) * 8);
    }
    return at;
}
On standsOn(const Stand& s) {
    if (s.kept == s.top) return On::Kept;
    if (s.own >= 0) return s.kept ? On::Lent : On::Own;
    return s.game && s.room >= kRoom ? On::Job : On::Not;
}
Doors::Now Doors::look(double now) {
    if (m_turned) return Now::Wait;
    ++m_looks;
    if (now - m_from >= kGiveUp && m_looks >= kLooks) return Now::GiveUp;
    if (m_both || now - m_from < kSecond) return Now::Wait;
    return m_both = true, Now::Second;
}
}  // namespace page
}  // namespace studio

#if defined(_WIN32) && defined(_MSC_VER)
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace studio {
namespace page {
using namespace vm;
namespace {
// Functions of the shared script. All but the first and the last are in the game's own lists of the page's functions, at kPlaces: said in the
// log, from the player's own copy of the game (lists(), below).
constexpr uint32_t kMake = 0x78AAA7, kLoad = 0x65F0D0, kLoaded = 0x16C142, kOpen = 0x16C08E, kTurn = 0x05B0F7, kPutAway = 0x16C11B, kBackKey = 0x68D984;
constexpr uint32_t kListAdd = 0x022111;           // of the base script
constexpr uint32_t kBase = 0xE435BF6C, kStoryRoot = 0x5B5EEFFE;
struct Kind { uint32_t index; uint64_t hash; };
constexpr Kind kPage{0x1C4B, 0x3F8F10A2FE2014E0ull}, kWardrobe{0x1BFF, 0x3EDA3A7ABD0045D0ull}, kBarber{0x2B93, 0x621F871517D46182ull};
struct Place { const Kind* kind; uint32_t at, function; const char* what; };
constexpr Place kPlaces[] = {{&kPage, 22, kTurn, "turn"}, {&kPage, 36, kOpen, "open"}, {&kPage, 37, kLoad, "load"}, {&kPage, 38, kPutAway, "put away"}, {&kPage, 39, kLoaded, "loaded"},
                             {&kWardrobe, 22, kTurn, "the wardrobe's turn"}, {&kWardrobe, 36, 0x167C57, "the wardrobe's start"}};
constexpr Kind kList{0x187, 0x2BCF501C40424374ull}, kHolder{0x47, 0x072624EBA9FDCFA2ull};  // of the base script
// What the wardrobe's object has and a page is made with, in the order it's asked for (0: nothing), and where the page keeps it
constexpr uint32_t kGiven[13] = {0, 0xA0, 0xA8, 0xB0, 0xB8, 0, 0xD0, 0xC8, 0x150, 0, 0, 0, 0x98};
constexpr uint32_t kKept[13] = {0, 0x98, 0xA0, 0xB0, 0xB8, 0, 0xC8, 0x160, 0xD0, 0xD8, 0, 0xC0, 0xA8};
// The store page's own words: which menu, its title, what the camera looks at
constexpr uint32_t kMenuNode = store::kFirstSection, kTitle = 0x69294698, kView = 0x3CC94B50;
constexpr uint32_t kViewFile = 0x63D7AA03;        // the file with the cameras of wardrobe and stores
constexpr float kFloor = 1.0325f;                 // the middle of the body is that far over the floor

// A section can have a camera of its own in the view file. For one without, the script goes on with a setting that isn't there. No section of
// ours has one, so for a visit it goes on past that, and the camera stays as it is until a piece asks for its own. One byte of the script in
// memory: how far it jumps then. (Where it is and how far to go was seen in Leonida Outfitters.)
struct NoView {
    static constexpr uint32_t kAt = 0x792334, kCodeSize = 0x9D2547;
    static constexpr uint8_t kGame[4] = {0x5D, 0x2A, 0x30, 0x94}, kOurs[4] = {0x5D, 0x2A, 0x17, 0x94};
    bool on = false;
    static uintptr_t place(uintptr_t shared) { return shared && rd<uint32_t>(shared + 0x10) == kShared && rd<uint32_t>(shared + 0xF8) == kCodeSize ? rd<uintptr_t>(shared + 0xE8) + kAt : 0; }
    static bool is(uintptr_t at, const uint8_t* b) { uint8_t v[4] = {}; return at && readTo(at, v, 4) && !memcmp(v, b, 4); }
    static bool put(uintptr_t at, uint8_t v) { return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at + 2), &v, 1, nullptr) != 0; }
    void in(uintptr_t shared) {
        const uintptr_t at = place(shared);
        if (is(at, kOurs)) return void(util::log("studio: a section without a camera: %s", on ? "seen to" : "another mod sees to it already"));
        on = is(at, kGame) && put(at, kOurs[2]) && is(at, kOurs);
        util::log("studio: a section without a camera: %s", on ? "seen to" : "NOT seen to, the script isn't as expected");
    }
    void out(uintptr_t shared) {
        if (!on) return;
        const uintptr_t at = place(shared);
        on = false;
        if (is(at, kOurs)) put(at, kGame[2]);
    }
} g_noView;

// The salon's page leaves its makeup section out unless a story flag is set: one comparison in the script. For a visit it asks for a section there
// isn't, so makeup shows (the engine's pull request #446 by D-E-N-U).
struct Makeup {
    static constexpr uint32_t kAt = 0xA69DC, kSection = 0x114C7BD5, kNone = 1;
    bool on = false;
    static uint32_t operand(uint32_t v) {          // how a number stands in the script's code
        uint32_t e = 0;
        for (int i = 0; i < 4; ++i) e |= uint32_t(uint8_t(uint8_t(v >> (8 * i)) * 0x65) ^ uint8_t(0xB6A79485u >> (8 * i))) << (8 * i);
        return e;
    }
    static uintptr_t place(uintptr_t shared) { return NoView::place(shared) ? NoView::place(shared) - NoView::kAt + kAt : 0; }
    static bool change(uintptr_t at, uint32_t was, uint32_t to) {
        const uint32_t from = operand(was), now = operand(to);
        uint32_t is = 0;
        return at && readTo(at, &is, 4) && is == from && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &now, 4, nullptr);
    }
    void in(uintptr_t shared) { on = change(place(shared), kSection, kNone); util::log("studio: the salon's makeup section: %s", on ? "shows" : "as the game has it (the script isn't as expected, or another mod sees to it)"); }
    void out(uintptr_t shared) { if (std::exchange(on, false)) change(place(shared), kNone, kSection); }
} g_makeup;

Where g_where;                                    // of the next visit: written while nothing is on
// What the page shows, for the log: which kind of store, which list, what's highlighted in it, and how far down it is.
struct Seen {
    uint32_t kind = 0, list = 0, tab = 0, at = 0;
    int depth = -1;
    bool operator==(const Seen& o) const { return kind == o.kind && list == o.list && tab == o.tab && at == o.at && depth == o.depth; }
};

std::atomic<uint32_t> g_at{0};                     // what's highlighted, for the worker

struct Row { uintptr_t list = 0, array = 0; uint32_t count = 0, size = 0; uintptr_t at(uint32_t i) const { return rd<uintptr_t>(array + 0x28 + uint64_t(size) * i); } };

class InGame : public Game {
public:
    Where where;
    uintptr_t thread = 0;
    Story s;
    uintptr_t base = 0, tPage = 0, tWardrobe = 0, tBarber = 0, tList = 0, tHolder = 0;
    uintptr_t holder = 0;                         // the list of what the story gives a turn: ours is in it, so it's kept
    int place[2] = {-1, -1};                      // where in it, for Lucia and Jason
    int depth = -1;
    std::string shape;                            // for the log, when it changes
    Seen seen;
    double busyFrom = 0;                          // the page buys or puts on since
    uint32_t busy = 0;
    int looks = 0, quiet = 0, slow = 0, partless = 0;           // lines of the log, frames with nothing highlighted, slow turns
    bool saidEmpty = false;

    bool programs(std::string* why) {
        const Story now = story();
        if (!now.shared) return *why = "the story isn't running", false;
        uintptr_t b = importProgram(now.root, kBase);
        if (!b) b = importProgram(now.shared, kBase);
        if (!b) return *why = "a script of the game isn't there", false;
        if (now.shared != s.shared || b != base) {
            place[0] = place[1] = -1, holder = 0;
            tPage = typeRecord(now.shared, kPage.index, kPage.hash), tWardrobe = typeRecord(now.shared, kWardrobe.index, kWardrobe.hash);
            tBarber = typeRecord(now.shared, kBarber.index, kBarber.hash), tList = typeRecord(b, kList.index, kList.hash), tHolder = typeRecord(b, kHolder.index, kHolder.hash);
            lists();
            if (!tPage || !tWardrobe || !tBarber || !tList || !tHolder) return *why = "the game's store page isn't as expected", false;
        }
        s = now, base = b;
        return true;
    }
    // A kind's record has the list of its functions: +58h where, +7Eh how many, eight bytes each with the function's place in the script first.
    void lists() const {
        static bool said = false;
        if (said || !tPage || !tWardrobe) return;
        said = true;
        std::string s;
        int right = 0;
        for (const Place& p : kPlaces) {
            const uintptr_t kind = p.kind == &kPage ? tPage : tWardrobe, list = rd<uintptr_t>(kind + 0x58);
            const uint16_t count = rd<uint16_t>(kind + 0x7E);
            const uint32_t is = list && p.at < count ? rd<uint32_t>(list + 8ull * p.at) : 0;
            right += is == p.function;
            s += util::fmt("%s %s %u %X%s", s.empty() ? "" : ",", p.what, p.at, is, is == p.function ? "" : util::fmt(" (not %X)", p.function).c_str());
        }
        util::log("studio: the store page's functions in the game's own list: %d of %zu where they're expected:%s", right, std::size(kPlaces), s.c_str());
    }
    bool rowOf(uintptr_t of, Row* r) const {
        if (!isOfType(of, tHolder)) return false;
        r->list = rd<uintptr_t>(of + 8);
        if (!isOfType(r->list, tList)) return false;
        r->array = rd<uintptr_t>(r->list + 8), r->count = rd<uint32_t>(r->list + 0x10), r->size = rd<uint32_t>(r->array + 0x10);
        return r->array && r->count <= 65536 && r->size >= 8 && r->size <= 64 && !(r->size & 7);
    }
    uintptr_t page() const {                      // where it is now: the script's memory moves things
        Row r;
        const int i = place[where.male];
        if (i < 0 || !rowOf(holder, &r) || uint32_t(i) >= r.count) return 0;
        const uintptr_t p = r.at(uint32_t(i));
        return isOfType(p, tPage) ? p : 0;
    }
    uint64_t cleanups() const {                   // how often the script's memory was tidied: things may have moved since
        const auto slots = __readgsqword(0x58);
        for (unsigned i = 0; slots && i < 128; ++i) {
            const auto block = rd<uintptr_t>(slots + i * 8);
            if (block && rd<uintptr_t>(block + 0x1478) == s.thread) return rd<uint64_t>(rd<uintptr_t>(block + 0x1470) + 0x3978);
        }
        return 0;
    }
    // The list the story gives a turn: the one with one wardrobe in it, and the hairdresser. The wardrobe's object, 0: not now
    uintptr_t wardrobeIn(std::string* why) {
        std::vector<uintptr_t> holders;
        unsigned failures = 0;
        walkHeaps([&](uintptr_t t, uintptr_t o) { if (t == tHolder && holders.size() < 4096) holders.push_back(o); }, &failures);
        holder = 0;
        uintptr_t wardrobe = 0;
        int fits = 0;
        for (const uintptr_t h : holders) {
            Row r;
            if (!rowOf(h, &r) || !r.count) continue;
            uintptr_t w = 0;
            int barbers = 0, wardrobes = 0;
            for (uint32_t i = 0; i < r.count; ++i) {
                const uintptr_t o = r.at(i);
                if (isOfType(o, tWardrobe)) ++wardrobes, w = o;
                else if (isOfType(o, tBarber)) ++barbers;
            }
            if (wardrobes == 1 && barbers && h != holder) ++fits, holder = h, wardrobe = w;
        }
        if (fits != 1) return holder = 0, *why = "the game's wardrobe isn't ready", 0;
        return wardrobe;
    }
    bool find(bool* there, bool* later, std::string* why) override {
        if (!programs(why)) return true;
        const uintptr_t wardrobe = wardrobeIn(why);
        if (!wardrobe) return *later = true;
        if (uintptr_t p = page()) {               // made at an earlier visit, still with what it was made with
            bool same = true;
            for (int i = 1; i < 13; ++i) if (kGiven[i] && rd<uint64_t>(p + kKept[i]) != rd<uint64_t>(wardrobe + kGiven[i])) same = false;
            if (same) return *there = true;
        }
        place[where.male] = -1;
        uint64_t args[13] = {holder};
        for (int i = 1; i < 13; ++i) args[i] = kGiven[i] ? rd<uint64_t>(wardrobe + kGiven[i]) : 0;
        for (const int i : {1, 3, 4, 6, 7, 8, 12}) if (!args[i]) return *why = "the game's wardrobe isn't as expected", true;
        const uint64_t before = cleanups();
        uint64_t made[4] = {};
        if (!call(thread, s.shared, kMake, args, 13, 1, made)) return false;
        const uintptr_t p = uintptr_t(made[0]);
        if (cleanups() != before) return *later = true;  // it isn't kept by anything yet: the next one then
        if (!isOfType(p, tPage)) return *why = "the game's store page wasn't made", true;
        for (int i = 1; i < 13; ++i) if (kKept[i] && rd<uint64_t>(p + kKept[i]) != args[i]) return *why = "the game's store page isn't made as expected", true;
        Row r;
        if (!rowOf(holder, &r)) return *why = "the story's list can't be read", true;
        const uint64_t add[2] = {r.list, p};
        uint64_t at[4] = {};
        if (!call(thread, base, kListAdd, add, 2, 1, at)) return false;
        place[where.male] = int(uint32_t(at[0]));
        *there = page() != 0;
        util::log("studio: the game's store page made for %s: no. %d of the story's list (%u before) %s", where.male ? "Jason" : "Lucia", place[where.male], r.count, *there ? "" : "ISN'T there");
        return true;
    }
    bool resting(bool* yes) override {
        const uintptr_t p = page();
        const uintptr_t in = rd<uintptr_t>(p + 0x18);
        const uint8_t stage = in ? rd<uint8_t>(in + 0x28) : 0;
        *yes = p && rd<int32_t>(p + 0x40) == kAtRest && (stage == 0 || stage == 0xFF) && !rd<uintptr_t>(p + 0x68) && !rd<uintptr_t>(p + 0x118);
        return true;
    }
    bool one(uint32_t function, uint32_t returns, uint64_t* out) {  // a function that takes the page
        const uint64_t args[1] = {page()};
        return args[0] && call(thread, s.shared, function, args, 1, returns, out);
    }
    bool load() override {
        uint64_t r[4] = {};
        return one(kLoad, 1, r);
    }
    bool loaded(bool* yes) override {
        uint64_t r[4] = {};
        if (!one(kLoaded, 1, r)) return false;
        *yes = (r[0] & 0xFF) == 1;
        return true;
    }
    bool open() override {
        const uint32_t store[8] = {where.male ? store::kStoreJason : store::kStoreLucia, kMenuNode, where.title ? where.title : kTitle, store::kKindJason, store::kKindLucia, 0, 0, kView};
        const float stand[5] = {where.x, where.y, where.z - kFloor, 0, where.heading};
        uint32_t who[12] = {};
        memcpy(who, stand, sizeof stand);
        who[5] = 1, who[6] = where.male ? 0x072B3FF4u : 0xD058819Fu;
        uint64_t args[11] = {page()};
        memcpy(args + 1, store, sizeof store), memcpy(args + 5, who, sizeof who);
        uint64_t r[4] = {};
        depth = -1, seen = Seen{}, looks = quiet = slow = partless = 0, saidEmpty = false, busy = 0, shape.clear();
        return args[0] && call(thread, s.shared, kOpen, args, 11, 1, r);
    }
    static std::string named(uint32_t key) {
        const char* const s = store::text(key);
        return s ? util::fmt("%08X %s", key, s) : util::fmt("%08X", key);
    }
    void tell(uintptr_t sheet, uintptr_t model) {
        const uintptr_t scene = rd<uintptr_t>(sheet + 0xB0);
        const Seen now{rd<uint32_t>(model + 0x10), rd<uint32_t>(sheet + 0x50), rd<uint32_t>(sheet + 0x54), scene ? rd<uint32_t>(scene + 0x8C) : 0, depth};
        g_at = now.at;
        quiet = now.at ? 0 : quiet + 1;
        // Buying (2) or putting on (1): it takes no other press meanwhile. With a ped of your own its copy is out of sight and may never be
        // done with it, so it's let go after a while.
        const uint32_t state = rd<uint32_t>(sheet + 0x48), does = state & 3;
        const double t = util::now();
        if (does != busy) util::log("studio: the store page: %s", does == 0 ? util::fmt("done after %.1f s", t - busyFrom).c_str() : util::fmt("%s%s%s, highlighted %s", does & 2 ? "buys" : "", does == 3 ? " and " : "", does & 1 ? "puts on" : "", named(now.at).c_str()).c_str()), busy = does, busyFrom = t;
        if ((where.own || where.title) && does && !rd<uint32_t>(sheet + 0x84) && t - busyFrom > (does & 2 ? 8.0 : 4.0)) {
            const uint32_t freed = state & ~7u;
            const bool ok = WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(sheet + 0x48), &freed, sizeof freed, nullptr) != 0;
            util::log("studio: the store page never got done with that: %s", ok ? "let go of it" : "and can't be let go");
            busyFrom = t;
        }
        if (quiet == 90 && !saidEmpty) saidEmpty = true, util::log("studio: the store page has NOTHING highlighted for %d frames: it's likely empty (kind %08X, list %s)", quiet, now.kind, named(now.list).c_str());
        if (now == seen) return;
        const bool where = now.list != seen.list || now.tab != seen.tab || now.kind != seen.kind || now.depth != seen.depth;
        seen = now;
        if (++looks > (where ? 400 : 150)) return;
        util::log("studio: the store page shows: list %s, %s, highlighted %s, %d down (store %08X)", named(now.list).c_str(), named(now.tab).c_str(), named(now.at).c_str(), now.depth, now.kind);
    }
    bool turn(Turn* t) override {
        uint64_t r[4] = {};
        const double from = util::now();
        if (!one(kTurn, 1, r)) return util::log("studio: the store page's turn broke off after %.0f ms (%s; it showed %s, highlighted %s)", (util::now() - from) * 1000.0, shape.empty() ? "its first" : shape.c_str(), named(seen.list).c_str(), named(seen.at).c_str()), false;
        const double took = util::now() - from;
        if (took > 0.1 && ++slow <= 40) util::log("studio: the store page took %.0f ms for one frame (it showed %s)", took * 1000.0, named(seen.list).c_str());
        const uintptr_t p = page();
        const uintptr_t in = rd<uintptr_t>(p + 0x18);
        const uint8_t stage = in ? rd<uint8_t>(in + 0x28) : 0;
        if (!in || rd<uint8_t>(in + 0x28) != 3) g_at = 0;
        t->answer = int32_t(uint32_t(r[0])), t->stage = stage == 0xFF ? 0 : stage, t->drawn = rd<uintptr_t>(p + 0x68) != 0;
        const uintptr_t menu = rd<uintptr_t>(p + 0x78), model = rd<uintptr_t>(p + 0x70), sheet = menu ? rd<uintptr_t>(menu + 0x48) : 0, keys = sheet ? rd<uintptr_t>(sheet + 0xC8) : 0;
        if (t->answer == -2 && t->stage == 3 && keys && model && rd<uintptr_t>(sheet + 0xB8) == model) {
            // One press of Back goes up a section; out of the store it's held, so nobody falls out of it
            const uintptr_t way = rd<uintptr_t>(model + 0x28);
            const int now = way ? rd<int32_t>(way + 0x10) : -1;
            if (now != depth) {
                depth = now;
                const uint64_t yes = 0x200000001ull, args[4] = {keys, model, yes, yes};
                if (!call(thread, s.shared, kBackKey, args, 4, 0, r)) return false;
            }
            tell(sheet, model);
            partless = 0;
        } else if (t->answer == -2 && t->stage == 3 && ++partless == 90) {
            util::log("studio: the store page is up, but not all of it: menu %d, sheet %d, keys %d, model %d, the sheet's own %d", menu ? 1 : 0, sheet ? 1 : 0, keys ? 1 : 0, model ? 1 : 0, sheet && rd<uintptr_t>(sheet + 0xB8) == model ? 1 : 0);
        }
        const std::string is = util::fmt("answer %d, stage %d, %s, menu %d, scene %d", t->answer, t->stage, t->drawn ? "drawn" : "not drawn", menu ? 1 : 0, rd<uintptr_t>(p + 0x148) ? 1 : 0);
        if (is != shape) shape = is, util::log("studio: the store page: %s", is.c_str());
        return true;
    }
    void putAway() override {
        uint64_t r[4] = {};
        util::log("studio: closing: the store page is at rest, giving back what it had loaded");
        const bool ok = one(kPutAway, 0, r);
        util::log("studio: closing: %s", ok ? "given back" : "that did NOT work");
    }
};

// ---- 2.0.0 beta 24: the game's own salon page and parlor page ----------------------------------------------------------------------------------
// The salon's is one the story keeps: it's loaded and started like for a customer, with a place, a chair that stands there, and nobody behind it. The
// story gives it its turn itself. The parlor's is made the way the store page is, from what the wardrobe has, and gets its turn from here.
// Which functions do what, and in what order: the engine's pull request #446 by D-E-N-U for the salon's (MIT licence, see menu/engine/LICENSE); that a
// real chair can stand there and that the parlor has a page of its own was seen in Leonida Outfitters. The code is our own.
constexpr Kind kParlorPage{0x5680, 0xC19206478235119Cull};
constexpr uint64_t kGoodsPage = 0xBAA9445A745EAA01ull, kSalonScene = 0xEA6BA1171ED1D9DDull, kParlorScene = 0x88EACB4B30C9799Full, kCopy = 0x79607531A2CA289Cull, kAhead = 0xFCEB10D8DA21AB24ull;
constexpr uint32_t kSalonLoad = 0x697C01, kSalonLoaded = 0x21E702, kSalonOpen = 0x8C1CD9, kSalonPutAway = 0x21E6DB, kSalonBack = 0x21E8D0, kShut = 0x1F07EC, kForget = 0x74E14F, kGoodsAgain = 0x78567D;
constexpr uint32_t kParlorMake = 0x7AE724, kParlorLoad = 0x4657AE, kParlorLoaded = 0x465912, kParlorOpen = 0x4656E4, kParlorPutAway = 0x4658EB, kParlorBack = 0x465A42, kParlorEnd = 0x97AF5F, kAheadGone = 0x5E2A81;
constexpr uint32_t kNobody = 16;                   // who's behind the chair
std::atomic<bool> g_anew{false}, g_sat{false};
std::atomic<uint64_t> g_copy[2];                   // who the page shows
class InShop : public InGame {
protected:
    int spot = -1;                                // where in the story's list
    uint32_t aim = 0;                             // the kind of it, for page()
    uintptr_t tKind = 0;
    static uint64_t hashOf(uintptr_t o) { const uintptr_t t = o ? uintptr_t(rd<uint64_t>(o) & kTypeMask) : 0; return t > 0x10000 && !(t & 7) ? rd<uint64_t>(t + 0x10) : 0; }
    uintptr_t it() const {
        Row r;
        if (spot < 0 || !rowOf(holder, &r) || uint32_t(spot) >= r.count) return 0;
        const uintptr_t p = r.at(uint32_t(spot));
        return isOfType(p, tKind) ? p : 0;
    }
    bool with(uint32_t function, uint32_t returns, uint64_t* out) {
        const uint64_t args[1] = {it()};
        return args[0] && call(thread, s.shared, function, args, 1, returns, out);
    }
    static int32_t runs(uintptr_t p) { return rd<int32_t>(p + 0x40); }
    static uint8_t stageOf(uintptr_t p) { const uintptr_t in = rd<uintptr_t>(p + 0x18); return in ? rd<uint8_t>(in + 0x28) : 0; }
    static uintptr_t goods(uintptr_t p) {         // the page of tiles
        const uintptr_t menu = rd<uintptr_t>(p + 0x78), o = menu ? rd<uintptr_t>(menu + 0x48) : 0;
        return hashOf(o) == kGoodsPage ? o : 0;
    }
    static void shows(uintptr_t body) {
        const bool is = hashOf(body) == kCopy;
        for (int i = 0; i < 2; ++i) g_copy[i] = is ? rd<uint64_t>(body + 0x50 + uint64_t(i) * 8) : 0;
    }
    int told = 0, busyFor = 0;
    void say(const std::string& is) { if (is != shape && ++told <= 300) util::log("studio: %s page: %s", where.shop == Shop::Salon ? "the salon's" : "the parlor's", is.c_str()); shape = is; }
    // What they have on is another now: the looks the page made ahead for its tiles go, and the tiles are made of that. Not while it's at something.
    virtual bool forget(uintptr_t p) = 0;
    bool renew(uintptr_t p, bool stands) {
        const uintptr_t g = goods(p);
        if (!g_anew || !stands) return true;
        if (g && (rd<uint32_t>(g + 0xAC) & 7) && ++busyFor < 120) return true;
        g_anew = false, busyFor = 0;
        if (!forget(p)) return false;
        const uintptr_t now = goods(it()), list = now ? rd<uintptr_t>(now + 0x48) : 0;
        if (!list) return util::log("studio: the tiles aren't known: they stay as they are"), true;
        const uint64_t args[2] = {list, 0};
        return call(thread, s.shared, kGoodsAgain, args, 2, 0, nullptr);
    }
public:
    void begin() { shape.clear(), told = busyFor = 0, g_anew = g_sat = false, g_at = 0, shows(0); }
};
class InSalon final : public InShop {
    bool ours = false, wasUp = false;             // what's loaded is for us
    bool forget(uintptr_t p) override {
        const uintptr_t scene = rd<uintptr_t>(p + 0x108);
        if (hashOf(scene) != kSalonScene) return true;
        const uint64_t args[2] = {scene, 0};
        return call(thread, s.shared, kForget, args, 2, 0, nullptr);
    }
public:
    bool find(bool* there, bool* later, std::string* why) override {
        if (!programs(why)) return true;
        tKind = tBarber;
        if (!it()) {
            spot = -1;
            if (!wardrobeIn(why)) return *later = true;
            Row r;
            if (!rowOf(holder, &r)) return *why = "the story's list can't be read", true;
            int n = 0;
            for (uint32_t i = 0; i < r.count; ++i) if (isOfType(r.at(i), tBarber)) { if (!n++ || runs(it()) != kAtRest) spot = int(i); }
            util::log("studio: %d salon page%s in the story's list, no. %d is taken", n, n == 1 ? "" : "s", spot);
        }
        return *there = it() != 0, true;
    }
    bool resting(bool* yes) override { const uintptr_t p = it(); return *yes = p && runs(p) == kAtRest, true; }
    bool load() override {
        const uintptr_t p = it();
        ours = p && !rd<uint64_t>(p + 0x168), wasUp = false;
        const uint64_t args[4] = {p, 0, 0, 0};
        uint64_t r[4] = {};
        return p && call(thread, s.shared, kSalonLoad, args, 4, 1, r);
    }
    bool loaded(bool* yes) override { uint64_t r[4] = {}; if (!with(kSalonLoaded, 1, r)) return false; return *yes = (r[0] & 0xFF) != 0, true; }
    bool open() override {
        begin();
        uint32_t v[26] = {};                      // after the page itself: the store and its title, then the place
        v[0] = shops::kStore[0][where.male], v[1] = kTitle;
        const float at[3] = {where.x, where.y, where.z - kFloor};
        memcpy(v + 4, &where.heading, 4), memcpy(v + 8, at, 12);
        v[16] = where.male ? 0x072B3FF4u : 0xD058819Fu, v[18] = kNobody;
        uint64_t args[14] = {it()}, r[4] = {};
        static_assert(sizeof v == 13 * 8, "what the salon's page is started with");
        memcpy(args + 1, v, sizeof v);
        return args[0] && call(thread, s.shared, kSalonOpen, args, 14, 1, r);
    }
    bool turn(Turn* t) override {
        const uintptr_t p = it(), scene = p ? rd<uintptr_t>(p + 0x108) : 0;
        if (!p) return t->answer = kAtRest, true;  // (its place in the list was given to another: it's over)
        const bool menu = rd<uintptr_t>(p + 0x78) != 0, on = runs(p) == -2;
        const uint32_t bits = scene ? rd<uint32_t>(scene + 0x80) : 0;
        const bool stands = on && menu && stageOf(p) == 3 && !(bits & 32);
        if (bits & 9) g_sat = true;
        wasUp = wasUp || (on && menu);
        t->answer = runs(p), t->stage = on && menu ? 3 : on ? 1 : 0;
        g_at = stands && hashOf(scene) == kSalonScene ? rd<uint32_t>(scene + 0xAC) : 0;
        shows(stands && hashOf(scene) == kSalonScene ? rd<uintptr_t>(scene + 0xF8) : 0);
        say(util::fmt("%s, stage %d, menu %d, scene %d (%X), copy %d", on ? "on" : runs(p) == kAtRest ? "at rest" : "?", stageOf(p), menu ? 1 : 0, scene ? 1 : 0, bits, scene && hashOf(rd<uintptr_t>(scene + 0xF8)) == kCopy ? 1 : 0));
        return renew(p, stands);
    }
    bool shut(int n) override { util::log("studio: the salon's page is asked to close (%d)", n + 1); uint64_t r[4] = {}; return !it() || with(n ? kSalonBack : kShut, 0, r); }
    void putAway() override { uint64_t r[4] = {}; if (ours && it()) util::log("studio: closing: what the salon's page had loaded is given back: %d", with(kSalonPutAway, 0, r) ? 1 : 0); ours = false; }
};
class InParlor final : public InShop {
    int spots[2] = {-1, -1}, idle = 0;            // one for each of them, and it's kept: the story's list only ever gets two
    bool given = false, held = false;
    static uintptr_t sceneOf(uintptr_t p) { const uintptr_t o = p ? rd<uintptr_t>(p + 0x128) : 0; return hashOf(o) == kParlorScene ? o : 0; }
    bool forget(uintptr_t p) override {
        const uintptr_t scene = sceneOf(p), copy = scene ? rd<uintptr_t>(scene + 0xD8) : 0, ahead = hashOf(copy) == kCopy ? rd<uintptr_t>(copy + 0x48) : 0;
        if (hashOf(ahead) != kAhead) return true;
        const uint64_t args[3] = {ahead, 0, 0xFFFFFFFFull};
        return call(thread, s.shared, kAheadGone, args, 3, 0, nullptr);
    }
public:
    bool find(bool* there, bool* later, std::string* why) override {
        if (!programs(why)) return true;
        tKind = typeRecord(s.shared, kParlorPage.index, kParlorPage.hash);
        if (!tKind) return *why = "the game's parlor page isn't as expected", true;
        const uintptr_t wardrobe = wardrobeIn(why);
        if (!wardrobe) return *later = true;
        spot = spots[where.male];
        if (const uintptr_t p = it(); p && runs(p) == kAtRest && !rd<uint64_t>(p + 0x118) && !rd<uint64_t>(p + 0x128)) return *there = true;
        spot = -1;
        constexpr uint32_t kFrom[13] = {0, 0xA0, 0xA8, 0xB0, 0xB8, 0, 0xD0, 0, 0xC8, 0x150, 0, 0, 0x98}, kTo[13] = {0, 0xA0, 0xA8, 0xB0, 0xB8, 0xC0, 0x140, 0xD0, 0x148, 0xC8, 0, 0, 0x98};
        uint64_t args[13] = {holder};
        for (int i = 1; i < 13; ++i) args[i] = kFrom[i] ? rd<uint64_t>(wardrobe + kFrom[i]) : 0;
        for (const int i : {1, 3, 4, 6, 8, 9, 12}) if (!args[i]) return *why = "the game's wardrobe isn't as expected", true;
        Row r;
        if (!rowOf(holder, &r) || !(r.count & 0xFF)) return *later = true, *why = "the story's list can't take it now", true;
        const uint64_t before = cleanups();
        uint64_t made[4] = {};
        if (!call(thread, s.shared, kParlorMake, args, 13, 1, made)) return false;
        const uintptr_t p = uintptr_t(made[0]);
        if (cleanups() != before) return *later = true;
        if (!isOfType(p, tKind)) return *why = "the game's parlor page wasn't made", true;
        for (int i = 1; i < 13; ++i) if (kTo[i] && rd<uint64_t>(p + kTo[i]) != args[i]) return *why = "the game's parlor page isn't made as expected", true;
        if (runs(p) != kAtRest || rd<uint64_t>(p + 0x118) || rd<uint64_t>(p + 0x128)) return *why = "the game's parlor page isn't made as expected", true;
        if (!rowOf(holder, &r)) return *why = "the story's list can't be read", true;
        const uint64_t add[2] = {r.list, p};
        uint64_t at[4] = {};
        if (!call(thread, base, kListAdd, add, 2, 1, at)) return false;
        spot = spots[where.male] = int(uint32_t(at[0])), *there = it() != 0;
        util::log("studio: the game's parlor page made for %s: no. %d of the story's list (%u before) %s", where.male ? "Jason" : "Lucia", spot, r.count, *there ? "" : "ISN'T there");
        return true;
    }
    bool resting(bool* yes) override { const uintptr_t p = it(); return *yes = p && runs(p) == kAtRest, true; }
    bool load() override { uint64_t r[4] = {}; held = true; return with(kParlorLoad, 1, r); }
    bool loaded(bool* yes) override { uint64_t r[4] = {}; if (!with(kParlorLoaded, 1, r)) return false; return *yes = (r[0] & 0xFF) != 0, true; }
    bool open() override {
        begin(), given = false, idle = 0;
        constexpr uint32_t kPlace = 0x524FDB02u;
        uint32_t v[18] = {kPlace, shops::kStore[1][1], shops::kStore[1][0], kPlace};
        const float at[3] = {where.x, where.y, where.z - kFloor};
        memcpy(v + 4, at, 12), memcpy(v + 8, &where.heading, 4);
        v[13] = kNobody, v[14] = where.male ? 0x072B3FF4u : 0xD058819Fu;
        uint64_t args[10] = {it()}, r[4] = {};
        static_assert(sizeof v == 9 * 8, "what the parlor's page is started with");
        memcpy(args + 1, v, sizeof v);
        return args[0] && call(thread, s.shared, kParlorOpen, args, 10, 1, r);
    }
    bool turn(Turn* t) override {
        uint64_t r[4] = {};
        if (!it()) return t->answer = kAtRest, true;
        if (!with(kTurn, 1, r)) return false;
        const uintptr_t p = it(), scene = sceneOf(p);
        if (!p) return t->answer = kAtRest, true;
        const bool menu = rd<uintptr_t>(p + 0x78) != 0, on = runs(p) == -2;
        uint32_t bits = scene ? rd<uint32_t>(scene + 0x60) : 0;
        if (scene && !given) {                    // the chair and the stool are the scene's before it begins
            given = true;
            const uint32_t has[2] = {rd<uint32_t>(scene + 0x140), rd<uint32_t>(scene + 0x144)}, now[2] = {uint32_t(where.pins[0]), uint32_t(where.pins[1])};
            const bool ok = !has[0] && !has[1] && !(bits & 8) && now[0] && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(scene + 0x140), now, sizeof now, nullptr);
            util::log("studio: the parlor's scene %s", ok ? "has our chair and stool" : has[0] || has[1] ? "has a chair of its own" : bits & 8 ? "had begun already: without our chair" : "has NO chair");
        }
        if (bits & 9) g_sat = true;
        const bool stands = on && menu && stageOf(p) == 3 && !(bits & 32);
        idle = !on && runs(p) == kAtRest ? idle + 1 : 0;
        t->answer = scene && idle && idle < 270 ? -2 : runs(p), t->stage = on && menu ? 3 : t->answer == kAtRest ? 0 : 1;
        g_at = stands && scene ? rd<uint32_t>(scene + 0x8C) : 0;
        shows(stands && scene ? rd<uintptr_t>(scene + 0xD8) : 0);
        say(util::fmt("%s, stage %d, menu %d, scene %d (%X)", on ? "on" : runs(p) == kAtRest ? "at rest" : "?", stageOf(p), menu ? 1 : 0, scene ? 1 : 0, bits));
        return renew(p, stands);
    }
    bool shut(int n) override {
        util::log("studio: the parlor's page is asked to close (%d)", n + 1);
        uint64_t r[4] = {};
        const uintptr_t scene = sceneOf(it());
        if (n < 2 || !scene) return !it() || with(n ? kParlorBack : kShut, 0, r);
        const uint64_t args[1] = {scene};
        return call(thread, s.shared, kParlorEnd, args, 1, 0, r);
    }
    void putAway() override { uint64_t r[4] = {}; if (held && it()) util::log("studio: closing: what the parlor's page had loaded is given back: %d", with(kParlorPutAway, 0, r) ? 1 : 0); held = false; }
};
InGame g_store;
InSalon g_salon;
InParlor g_parlor;
InGame& game() { return g_where.shop == Shop::Salon ? static_cast<InGame&>(g_salon) : g_where.shop == Shop::Parlor ? static_cast<InGame&>(g_parlor) : g_store; }
Desk<std::mutex> g_desk;                          // the run: stepped on the game's stack, asked and read by our scripts
std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_calls{0}, g_elsewhere{0}, g_foreign{0};
std::atomic<double> g_stepAt{0};
double g_askedAt = 0, g_saidAt = 0;

// Whose stack is this? The first few that aren't the story's own are in the log.
Starts starts() {
    static const Starts s = [] {
        const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        return Starts{reinterpret_cast<uint64_t>(GetProcAddress(nt, "RtlUserThreadStart")), reinterpret_cast<uint64_t>(GetProcAddress(nt, "RtlUserFiberStart"))};
    }();
    return s;
}
int threadsOwnStack(uint64_t top) {
    uint64_t v[kStackWords] = {};
    if (!readTo(top - sizeof v, v, sizeof v)) return -1;
    return ownStack(v, kStackWords, starts());
}
// Where a call came from. ADDRESS: the one it goes back to.
bool inRunner(uint64_t address) {                  // the program the game was started with (larp and the like answers for some commands itself)
    static const std::pair<uint64_t, uint64_t> s = [] {
        const auto b = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + uint64_t(reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew));
        return std::make_pair(b, b + nt->OptionalHeader.SizeOfImage);
    }();
    return address >= s.first && address < s.second;
}
bool inGame(uint64_t address) { const uint64_t b = reinterpret_cast<uint64_t>(getGameBase()); return b && address >= b && address < b + gameimage::kSize; }
std::string codeOf(uint64_t address) {
    if (inGame(address)) return util::fmt("game+0x%llX", (unsigned long long)(address - reinterpret_cast<uint64_t>(getGameBase())));
    HMODULE m = nullptr;
    char path[MAX_PATH] = {};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(address), &m) || !m || !GetModuleFileNameA(m, path, MAX_PATH - 1)) return "code of no file";
    const char* const slash = strrchr(path, '\\');
    return util::fmt("%s+0x%llX", slash ? slash + 1 : path, (unsigned long long)(address - reinterpret_cast<uint64_t>(m)));
}
struct Tried { DWORD thread = 0; Stand on; uint64_t from = 0; bool fiber = false; unsigned times = 1; };
std::mutex g_triedLock;
std::vector<Tried> g_tried;                        // stacks a turn wasn't taken on: which, whose, and from where
void tried(const Stand& on, uint64_t from) {
    std::unique_lock<std::mutex> l(g_triedLock, std::try_to_lock);
    if (!l.owns_lock()) return;
    for (Tried& t : g_tried) if (t.on.top == on.top && t.on.game == on.game) return void(++t.times);
    if (g_tried.size() < 12) g_tried.push_back({GetCurrentThreadId(), on, from, IsThreadAFiber() != FALSE});
}
struct StackBase {                                // the base the game keeps for this thread: right for as long as our step lasts
    uint64_t* at = nullptr;
    uint64_t was[2] = {}, lent[2] = {};
    Stand on;
    On how = On::Not;                             // for the log
    bool fiber = false;
    bool right(uintptr_t block, uint64_t from) {
        const uint64_t low = __readgsqword(0x10), end = __readgsqword(0x1478), here = reinterpret_cast<uint64_t>(_AddressOfReturnAddress());  // (1478h: where this stack was made to end)
        on.top = __readgsqword(0x08), on.kept = rd<uint64_t>(block + 0xF68);
        on.own = on.kept == on.top ? 0 : threadsOwnStack(on.top);
        on.game = inGame(from) || inRunner(from), on.room = here > end && here < on.top && end ? here - end : 0;
        how = standsOn(on), fiber = IsThreadAFiber() != FALSE;
        if (how == On::Not) return tried(on, from), false;
        if (how != On::Lent) return true;
        at = reinterpret_cast<uint64_t*>(block + 0xF68);
        was[0] = at[0], was[1] = at[1];
        at[0] = lent[0] = on.top, at[1] = lent[1] = low;
        return true;
    }
    ~StackBase() { if (at && at[0] == lent[0] && at[1] == lent[1]) at[0] = was[0], at[1] = was[1]; }
    std::string text() const {
        const std::string which = how == On::Kept ? "the base the game keeps" : how == On::Job ? util::fmt("a job of the game's own (it keeps %llX)", (unsigned long long)on.kept)
                                                                                              : util::fmt("its own stack, begun %d bytes under the base%s", on.own, how == On::Lent ? "" : ", none kept");
        return util::fmt("%s%s, %llu KB free", which.c_str(), fiber ? ", on a fiber" : "", (unsigned long long)(on.room / 1024));
    }
};
bool stepHere(const char* what, uint64_t from) {
    const auto slots = __readgsqword(0x58);
    for (unsigned i = 0; slots && i < 128; ++i) {
        const auto block = rd<uintptr_t>(slots + i * 8);
        const auto thread = block ? rd<uintptr_t>(block + 0x1478) : 0;
        if (!thread || rd<uint32_t>(rd<uintptr_t>(thread + 0x20) + 0x10) != kStoryRoot) continue;
        StackBase base;
        if (!base.right(block, from)) { ++g_foreign; return false; }
        const double now = util::now();
        g_stepAt = now;
        InGame& g = game();
        g.thread = thread, g.where = g_where;
        return g_desk.step(g, now, [&] {
            return util::fmt("%s, thread %lu, %s", what, GetCurrentThreadId(), base.text().c_str());
        });
    }
    ++g_elsewhere;
    return false;
}
// Who the player is: the story script asks every frame. ViceHook's scripts have their turn first, then the page, then the game answers as ever.
thread_local bool g_inside = false;               // ViceHook's scripts and the page's own turn call the commands too
bool dueNow() { return g_on.load(std::memory_order_relaxed) && g_desk.due(); }
void (*g_playerPed)(void*) = nullptr;
void (*g_exists)(void*) = nullptr;
struct Call { uint64_t* args; uint64_t* out; int32_t count, returns; };
// While the page has its turn it gets the answer from right before it: the same, and no other mod's scripts start in the middle of the turn.
// A job of the game's can go on on another thread in the middle of it, so it's known by its stack too, and what's set here is put back where it
// was set.
thread_local bool g_turning = false;
thread_local uint64_t g_who[2] = {};
std::atomic<uint64_t> g_turnOn{0};                // the stack the turn is on
uint64_t g_turnWho[2] = {};                       // (one turn at a time: the desk's)
bool turning() { return g_turning || (g_turnOn.load(std::memory_order_relaxed) && g_turnOn.load(std::memory_order_relaxed) == __readgsqword(0x08)); }
struct InTurn {
    bool* const on = &g_turning;
    uint64_t none = 0;
    const bool first = g_turnOn.compare_exchange_strong(none, __readgsqword(0x08));
    InTurn() { *on = true; if (first) g_turnWho[0] = g_who[0], g_turnWho[1] = g_who[1]; }
    ~InTurn() { *on = false; if (first) g_turnOn = 0; }
};
bool turnHere(const char* what, uint64_t from) {
    InTurn in;
    return in.first && stepHere(what, from);
}
void playerPedOurs(void* call) {
    const auto from = reinterpret_cast<uint64_t>(_ReturnAddress());  // (everybody in front of this jumps here: it's who asked)
    auto* c = static_cast<Call*>(call);
    if (!g_on.load(std::memory_order_relaxed) || c->count < 0) return g_playerPed(call);  // (below 0: which command it is, not who)
    ++g_calls;
    if (turning() && c->out) return void(memcpy(c->out, g_turnWho, sizeof g_turnWho));
    const auto game = [call] { g_playerPed(call); };
    turnFirstAfterTheirs(&g_inside, [&] { game(); if (c->out) memcpy(g_who, c->out, sizeof g_who); }, dueNow, [from] { return turnHere("who the player is", from); }, game);
}
void existsOurs(void* call) {                     // its question is kept: our turn may write over it
    const auto from = reinterpret_cast<uint64_t>(_ReturnAddress());
    auto* c = static_cast<Call*>(call);
    if (g_inside || turning() || !dueNow()) return g_exists(call);
    ++g_calls;
    const uint64_t a[2] = {c->args[0], c->args[1]};
    turnFirstAfterTheirs(&g_inside, [] {           // ViceHook's turn is in the other command
        uint64_t out[4] = {};
        Call who{nullptr, out, 0, 1};
        reinterpret_cast<void (*)(void*)>(reinterpret_cast<uint64_t>(getGameBase()) + 0x4504480)(&who);
        memcpy(g_who, out, sizeof g_who);
    }, dueNow, [from] { return turnHere("is somebody there", from); }, [] {});
    c->args[0] = a[0], c->args[1] = a[1];
    g_exists(call);
}
// Either will do; both are asked all the time. The first that can be answered for, and the other one too when that brings no turn.
gatehook::Hook g_hooks[] = {{0x4504480, playerPedOurs, &g_playerPed, "who the player is"}, {0x3C07510, existsOurs, &g_exists, "is somebody there"}};
gatehook::Hook* g_hook = nullptr;
gatehook::Hook* g_second = nullptr;
bool g_front = false;                             // ViceHook's own hook instead
bool g_gaveUp = false;                            // this time: no turn at all
bool g_broke = false;                             // since the game started
std::atomic<uint32_t> g_midway{0};                // our scripts came by in the middle of its turn
void secondDoor() {
    std::string why;
    for (gatehook::Hook& h : g_hooks) {
        if (&h == g_hook || (g_front && &h == &g_hooks[0])) continue;
        if (gatehook::put(h, reinterpret_cast<uint64_t>(getGameBase()), &why)) gatehook::on(h, true), g_second = &h;
        util::log("studio: no turn for the store page in \"%s\": \"%s\" is answered for as well%s", g_hook ? g_hook->what : g_hooks[0].what, h.what, g_second == &h ? "" : util::fmt(": that can't be: %s", why.c_str()).c_str());
    }
}
bool g_longer = false;                            // the lists' limits are ours
int g_goal = 0;                                   // no phone call in a store
void unloaded() {
    g_on = false;
    if (g_noView.on) g_noView.out(story().shared);
    if (g_makeup.on) g_makeup.out(story().shared);
    for (gatehook::Hook& h : g_hooks) gatehook::takeOut(h);
}
}  // namespace

bool can(std::string* why) {
    static const bool unload = util::onPluginUnload(&unloaded);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    if (!scriptReady(why)) return false;
    if (broke()) return *why = "the game's store menu broke off earlier. Start the game again before you open it another time", false;
    if (g_front || (g_hook && gatehook::still(*g_hook))) return true;
    for (gatehook::Hook& h : g_hooks) if (gatehook::put(h, reinterpret_cast<uint64_t>(getGameBase()), why)) return g_hook = &h, true;
    return g_front = frontPut(g_hooks[0].rva, reinterpret_cast<void*>(&playerPedOurs), reinterpret_cast<void**>(&g_playerPed), g_hooks[0].what);
}
bool open(const Where& w, std::string* why) {
    if (!can(why)) return false;
    g_where = w;
    g_desk.ask(util::now());
    const bool both = g_desk.both();
    { std::lock_guard<std::mutex> l(g_triedLock); g_tried.clear(); }
    g_gaveUp = false;
    g_noView.in(story().shared);
    if (w.shop == Shop::Salon) g_makeup.in(story().shared);
    if (w.shop != Shop::Store) listsLoad(true), g_longer = true;  // (hundreds on one tab: the game's own have a few dozen)
    g_askedAt = g_stepAt = util::now(), g_saidAt = 0, g_calls = g_elsewhere = g_foreign = 0;
    if (!g_goal) g_goal = vh::invoke<int>(0xA2BD4F18E965537Bull, 0x8F48BEEDu);
    g_on = true;
    if (g_hook) gatehook::on(*g_hook, true);
    if (both) secondDoor();
    return true;
}
At at() { return g_desk.at(); }
uint32_t highlighted() { return g_on ? g_at.load() : 0; }
bool sat() { return g_on && g_sat; }
Ped copy() { Ped p; if (g_on) p.a = g_copy[0], p.b = g_copy[1]; return p; }
void anew() { g_anew = true; }
bool closing() { return g_desk.closing(); }
std::string why() { return g_desk.why(); }
bool broke() { return g_broke = g_broke || g_desk.broke(); }
bool midTurn() {
    const bool is = g_desk.inside(util::now());
    if (is) ++g_midway;
    return is;
}
bool turnless() { return g_gaveUp; }
void frame() {
    if (!g_on) return;
    g_desk.frame();
    std::string first;
    const Doors::Now is = g_desk.look(util::now(), &first);
    if (!first.empty()) util::log("studio: the store page has its turn in %s, after %.2f s", first.c_str(), util::now() - g_askedAt);
    if (is == Doors::Now::Second) secondDoor();
    if (is == Doors::Now::GiveUp && !g_gaveUp) {
        g_gaveUp = true;
        std::string on;
        {
            std::lock_guard<std::mutex> l(g_triedLock);
            for (const Tried& t : g_tried)
                on += util::fmt("; %u from %s on thread %lu%s: base %llX, the game keeps %llX, a thread's start %s, %llu KB free", t.times, codeOf(t.from).c_str(), t.thread, t.fiber ? " (a fiber)" : "", (unsigned long long)t.on.top,
                                (unsigned long long)t.on.kept, t.on.own < 0 ? "isn't there" : util::fmt("%d under it", t.on.own).c_str(), (unsigned long long)(t.on.room / 1024));
        }
        util::log("studio: the store page had no turn at all in %.0f s: given up (called %u times, %u not by the story, %u on another stack%s)", util::now() - g_askedAt, g_calls.load(), g_elsewhere.load(), g_foreign.load(), on.c_str());
    }
    if (at() == At::Coming) vh::invoke<void>(0xA0EA9D0D2682726Full, kViewFile);  // the wardrobe at home gives it back meanwhile
    const double now = util::now();
    if (now - g_stepAt > 2.0 && now - g_saidAt > 10.0)
        g_saidAt = now, util::log("studio: the store page had no turn for %.1f s: the command was called %u times, %u not by the story, %u on another stack", now - g_stepAt, g_calls.load(), g_elsewhere.load(),
                                  g_foreign.load());
}
void leave() { g_desk.leave(); }
void off() {
    if (g_on && g_midway) util::log("studio: our scripts came by %u times in the middle of the page's turn and waited", g_midway.exchange(0));
    g_on = false, g_at = 0;
    if (g_noView.on) g_noView.out(story().shared);
    if (g_makeup.on) g_makeup.out(story().shared);
    if (std::exchange(g_longer, false)) listsLoad(false);
    if (g_hook) gatehook::on(*g_hook, false);
    if (g_second) gatehook::on(*g_second, false);
    if (g_goal) vh::invoke<void>(0xEB6E2CA502645108ull, g_goal), g_goal = 0;
}
// tests/hookchain (CI on Windows): what only Windows' own compiler and library can show. 0: all of it as it should be.
namespace {
struct Asks final : Game {  // our scripts' questions in the middle of a turn, as on Nate's PC on 28 Dec
    Desk<std::mutex>* desk = nullptr;
    int asked = 0;
    bool ask() { std::string first; desk->frame(), desk->look(0, &first), desk->at(), desk->closing(), desk->why(), ++asked; return true; }
    bool find(bool* t, bool*, std::string*) override { return *t = true, ask(); }
    bool resting(bool* y) override { return *y = true, ask(); }
    bool load() override { return ask(); }
    bool loaded(bool* y) override { return *y = true, ask(); }
    bool open() override { return ask(); }
    bool turn(Turn* t) override { return t->answer = -2, t->stage = 3, t->drawn = true, ask(); }
    void putAway() override { ask(); }
};
}  // namespace
int selfTest(std::string* out) {
    int bad = 0;
    std::string how;
    const auto say = [&](bool ok, const char* what) { bad += !ok, *out += std::string(ok ? "ok: " : "FAIL: ") + what + (how.empty() ? "" : " (" + how + ")") + "\n", how.clear(); };
    bool ran = false;
    say(util::guarded([&] { ran = true; }, &how) && ran, "guarded: work that goes well");
    say(!util::guarded([] { throw std::runtime_error("made up"); }, &how) && how.find("made up") != std::string::npos, "guarded: a C++ error is caught");
    say(!util::guarded([] { *reinterpret_cast<volatile int*>(uintptr_t(8)) = 1; }, &how) && how.find("C0000005") != std::string::npos, "guarded: a fault is caught");
    std::mutex m;  // beta 16's way: asked for again by the thread that has it
    const bool threw = !util::guarded([&] { m.lock(); m.lock(); }, &how);
    say(true, threw ? "(a mutex asked for twice by one thread throws here: what stopped the scripts)" : "(a mutex asked for twice by one thread doesn't throw here)");
    if (!threw) m.unlock();
    m.unlock();
    Desk<std::mutex> desk;
    Asks a;
    a.desk = &desk;
    desk.ask(0);
    bool inside = false;
    const bool well = util::guarded([&] { for (int i = 0; i < 20; ++i) desk.frame(), turnFirstAfterTheirs(&inside, [] {}, [&] { return desk.due(); }, [&] { return desk.step(a, 0, [] { return std::string(); }); }, [] {}); }, &how);
    say(well && desk.at() == At::Up && a.asked >= 20, "the page's turn with our scripts' questions in the middle of it");
    // A script call that breaks off in the middle: everything it moved is as before, whichever way it ends (Nathan's PC, 28 Dec, beta 17)
    {
        alignas(16) static uint8_t thread[0x200], block[0x1500], lock[0x40];
        static const auto word = [](uint8_t* at) -> uint64_t& { return *reinterpret_cast<uint64_t*>(at); };
        static const auto moved = [](void* t) {
            for (const uint32_t o : kMoves) word(static_cast<uint8_t*>(t) + o) += 0x1000 + o;
            word(block + kRuns) = 0x1234, word(lock) = 0x7700000001ull, *reinterpret_cast<uint32_t*>(lock + 0x20) = 3;
        };
        Lock l;
        l.at = reinterpret_cast<uintptr_t>(lock), l.owner = 0x10, l.count = 0x20;
        l.give = [](uintptr_t at) { if (!--*reinterpret_cast<uint32_t*>(at + 0x20)) *reinterpret_cast<uint64_t*>(at) = 0; };
        struct Way { const char* what; unsigned long code; bool fine; ScriptCall fn; };
        static const Way kAll[] = {
            {"one that comes back", 0, true, [](void* t, FunctionRef*, uint32_t, const uint64_t*, uint64_t* r, uint32_t) { *r = 7, static_cast<uint8_t*>(t)[0x10] = 2; }},
            {"one in which a thread is only named", 0, true, [](void* t, FunctionRef*, uint32_t, const uint64_t*, uint64_t* r, uint32_t) { RaiseException(0x406D1388, 0, 0, nullptr); *r = 7, static_cast<uint8_t*>(t)[0x10] = 2; }},
            {"one that faults", 0xC0000005, false, [](void* t, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t) { moved(t), *reinterpret_cast<volatile int*>(uintptr_t(24)) = 1; }},
            {"one with a C++ error", 0xE06D7363, false, [](void* t, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t) { moved(t); throw std::runtime_error("made up"); }},
            {"one that comes back unfinished", 0, false, [](void* t, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t) { moved(t), static_cast<uint8_t*>(t)[0x10] = 0; }},
        };
        for (const Way& w : kAll) {
            memset(thread, 0, sizeof thread), memset(block, 0, sizeof block), memset(lock, 0, sizeof lock);
            for (uint32_t i = 0; i < 0x200; i += 8) word(thread + i) = 0x5000 + i;
            thread[0x10] = 1, word(block + kRuns) = reinterpret_cast<uint64_t>(thread), *reinterpret_cast<uint32_t*>(block + 0x10) = 0x77;
            uint8_t before[sizeof thread], then[sizeof block];
            memcpy(before, thread, sizeof thread), memcpy(then, block, sizeof block);
            FunctionRef f{1, 0, 0};
            uint64_t r = 0;
            Broke b;
            const bool back = callKept(w.fn, reinterpret_cast<uintptr_t>(thread), reinterpret_cast<uintptr_t>(block), l, &f, 0, nullptr, 1, &r, &b);
            const bool same = !memcmp(before, thread, sizeof thread) && !memcmp(then, block, sizeof block) && !*reinterpret_cast<uint32_t*>(lock + 0x20) && !word(lock);
            how = util::fmt("%08lX, %d callers known, %zu KB free, lock given back %d times", b.code, b.ways, b.room / 1024, b.locks);
            const bool all = back == w.fine && same && b.code == w.code && b.room > 0x1000 && (w.fine ? r == 7 : b.mended && b.locks == 3) && (w.code != 0xC0000005 || (b.write == 1 && b.data == 24 && b.ways > 2));
            say(all, util::fmt("a script call: %s", w.what).c_str());
        }
    }
    // Whose stack a turn is taken on (Hanna's PC, 29 Dec): the thread's own, a job of the game's own, and never a mod's fiber
    {
        alignas(16) static uint8_t block[0x1000];
        static const auto kept = [](int i) -> uint64_t& { return *reinterpret_cast<uint64_t*>(block + 0xF68 + i * 8); };
        static const uint64_t program = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr)) + 0x1000, mod = reinterpret_cast<uint64_t>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlUserThreadStart"));
        static std::string saw;
        static const auto see = [](uint64_t keeps, uint64_t from) {
            kept(0) = keeps, kept(1) = keeps ? 0x77 : 0;
            {
                StackBase b;
                const bool ok = b.right(reinterpret_cast<uintptr_t>(block), from);
                saw += ok ? b.how == On::Kept ? "K" : b.how == On::Own ? "O" : b.how == On::Lent ? kept(0) == __readgsqword(0x08) && kept(1) == __readgsqword(0x10) ? "L" : "?" : b.fiber && b.on.room > kRoom ? "J" : "?" : "-";
            }
            saw += kept(0) == keeps && kept(1) == (keeps ? 0x77 : 0) ? "" : "!";
        };
        saw.clear();
        std::thread([] { see(0, mod), see(0x1230000, mod), see(__readgsqword(0x08), mod), see(0, program); }).join();
        how = saw;
        say(saw == "OLKO", "a thread's own stack: the turn is taken there, whoever asks, and what was lent is given back");
        saw.clear();
        static void* back = nullptr;
        static const auto onFiber = [](void (*f)(void*)) {
            std::thread([f] {
                back = ConvertThreadToFiber(nullptr);
                if (void* const x = CreateFiber(1 << 20, f, nullptr)) SwitchToFiber(x), DeleteFiber(x);
                ConvertFiberToThread();
            }).join();
        };
        onFiber([](void*) { see(0, program), see(0x1230000, program), see(0, mod), see(0x1230000, mod), see(__readgsqword(0x08), mod), SwitchToFiber(back); });
        how = saw;
        say(saw == "JJ--K", "a fiber: only when it's the game itself that asks");
        // and one that goes on on another thread in the middle of a turn: nothing is left behind on either
        static void* job = nullptr;
        static std::atomic<int> at{0};
        static bool left[4] = {};
        job = CreateFiber(1 << 20, [](void*) { { InTurn in; left[0] = turning(), at = 1, SwitchToFiber(back); left[1] = turning(); } left[2] = turning(), SwitchToFiber(back); }, nullptr);
        std::thread one([] { back = ConvertThreadToFiber(nullptr), SwitchToFiber(job), at = 2; while (at < 3) Sleep(1); left[3] = turning(), ConvertFiberToThread(); });
        while (at < 2) Sleep(1);
        std::thread([] { back = ConvertThreadToFiber(nullptr), SwitchToFiber(job), ConvertFiberToThread(); }).join();
        at = 3, one.join(), DeleteFiber(job);
        how = util::fmt("%d %d %d %d", left[0], left[1], left[2], left[3]);
        say(left[0] && left[1] && !left[2] && !left[3] && !g_turnOn, "a turn that goes on on another thread is known there, and over on both when it's over");
    }
    auto* const mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    std::atomic<bool> stop{false};
    std::atomic<int> wrong{0}, calls{0};
    std::thread other;
    bool in = false;
    const bool fine = util::guarded([&] {
        std::string w;
        in = gatehook::plainTest(mem, &w);
        if (!in) return void(how = w);
        // and while another thread of the game calls one of them without a pause: always the one answer or the other
        static uint64_t (*before)(uint64_t, uint64_t, uint64_t) = nullptr;
        const auto ours = +[](uint64_t x, uint64_t y, uint64_t z) -> uint64_t { return before(x, y, z) + 1000; };
        other = std::thread([&] { while (!stop) { const uint64_t r = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t)>(reinterpret_cast<void*>(mem))(1, 70, 0); wrong += r != 123 && r != 1123, ++calls; } });
        while (!calls) Sleep(1);
        for (int i = 0; i < 15 && in; ++i) {
            gatehook::Hook h{0, reinterpret_cast<void (*)(void*)>(ours), reinterpret_cast<void (**)(void*)>(&before), "a stand-in"};
            in = gatehook::put(h, reinterpret_cast<uint64_t>(mem), &w);
            gatehook::on(h, true), Sleep(2), gatehook::takeOut(h);
        }
        how = in ? util::fmt("%d calls meanwhile, %d wrong", calls.load(), wrong.load()) : w;
    }, &how);
    stop = true;
    if (other.joinable()) other.join();
    say(fine && in && !wrong, "in front of the game's own functions, also those with no script command's start");
    // Snow at Your Feet's: a place in the middle of the game's code that reads something far on, called by another thread all the while
    auto* const snow = static_cast<uint8_t*>(VirtualAlloc(nullptr, gatehook::kSnowTest, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    how.clear();
    bool snowy = false;
    const bool snowFine = snow && util::guarded([&] { snowy = gatehook::snowTest(snow, &how); }, &how);
    say(snowFine && snowy, "in front of the function that packs the snow's distances");
    if (snow) VirtualFree(snow, 0, MEM_RELEASE);
    return bad;
}
}  // namespace page
}  // namespace studio
#else
namespace studio {
namespace page {
#ifdef OBM_TEST
namespace { Doors g_simDoors; }
bool can(std::string* why) { return !sim.broke ? scriptReady(why) : (*why = "the game's store menu broke off earlier. Start the game again before you open it another time", false); }
bool open(const Where& w, std::string*) {
    ++sim.opens;
    sim.shopKind = int(w.shop);
    if (w.shop != Shop::Store && sim.shopDrops) return --sim.shopDrops, sim.openedAt = -1, true;
    g_simDoors.ask(util::now());
    if (sim.turnless) return sim.openedAt = 1e18, true;
    g_simDoors.turned();
    sim.openedAt = sim.opens <= sim.drops ? -1 : util::now() + 1.0;
    if (sim.breaks) sim.broke = true, sim.breaks = false, sim.openedAt = -1;
    return true;
}
bool broke() { return sim.broke; }
At at() {
    if (sim.openedAt < 0) return At::Failed;
    return util::now() < sim.openedAt ? At::Coming : util::now() < sim.openedAt + sim.openFor ? At::Up : At::Over;
}
uint32_t highlighted() { return at() == At::Up && !closing() ? sim.highlighted : 0; }
bool sat() { return at() == At::Up; }
Ped copy() { return sim.copyOf && at() == At::Up ? sim.copyOf() : Ped{}; }
void anew() { ++sim.again; }
bool closing() { return sim.openedAt >= 0 && util::now() >= sim.openedAt + sim.openFor - sim.restFor; }
std::string why() { return sim.broke ? "the game's store menu broke off" : "the game kept its store page shut"; }
bool midTurn() { return false; }
bool turnless() { return g_simDoors.look(util::now()) == Doors::Now::GiveUp; }
#else
bool can(std::string* why) { return *why = "not in this build", false; }
bool open(const Where&, std::string* why) { return can(why); }
At at() { return At::Off; }
uint32_t highlighted() { return 0; }
bool sat() { return false; }
Ped copy() { return {}; }
void anew() {}
bool closing() { return false; }
std::string why() { return ""; }
bool broke() { return false; }
bool midTurn() { return false; }
bool turnless() { return false; }
#endif
void frame() {}
void leave() {
#ifdef OBM_TEST
    if (at() == At::Coming) sim.openedAt = -1;
#endif
}
void off() {}
}  // namespace page
}  // namespace studio
#endif
