// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own store page. See studio_page.h.
#include "studio_page.h"

#include "studio.h"
#include "studio_hooks.h"
#include "studio_store.h"
#include "studio_vm.h"

namespace studio {
namespace page {
// ---- The order of things -----------------------------------------------------------------------------------------------------------
void Run::ask() {
    *this = Run{};
    m_at = At::Coming, m_step = Step::Find;
}
void Run::end(Game& g, At at, const char* why) {
    if (m_held) m_held = false, g.putAway();
    m_at = at, m_step = Step::None;
    if (why) m_why = why;
}
void Run::step(Game& g) {
    constexpr const char* kBroke = "the game's script didn't answer: start the game again before another try";
    if (m_step == Step::None) return;
    if (m_leave && m_step != Step::Turns) return end(g, At::Failed, "it was left before it opened");
    bool yes = false;
    switch (m_step) {
    case Step::Find: {
        bool later = false;
        if (!g.find(&yes, &later, &m_why)) return end(g, At::Failed, kBroke);
        if (later && ++m_tries < kTries) return;
        if (!yes) return end(g, At::Failed, m_why.empty() ? "the game's store page couldn't be made ready" : nullptr);
        if (!g.resting(&yes)) return end(g, At::Failed, kBroke);
        if (!yes) return end(g, At::Failed, "the game's store page is busy");
        m_step = Step::Load;
        return;
    }
    case Step::Load:
        m_held = true;
        if (!g.load()) return end(g, At::Failed, kBroke);
        m_step = Step::Wait, m_frames = 0;
        return;
    case Step::Wait:
        if (!g.loaded(&yes)) return end(g, At::Failed, kBroke);
        if (yes) m_step = Step::Open;
        else if (++m_frames >= kLoadFrames) end(g, At::Failed, "the game didn't get its store page loaded");
        return;
    case Step::Open:
        if (!g.open()) return end(g, At::Failed, kBroke);
        m_step = Step::Turns;
        return;
    case Step::Turns: {
        Turn t;
        ++m_turns;
        if (!g.turn(&t)) return end(g, m_seen ? At::Over : At::Failed, kBroke);
        if (!m_seen && (t.stage >= 2 || t.drawn)) m_seen = true, m_at = At::Up;
        // At rest for a while: closed by the player, or it never came
        m_rest = t.answer == kAtRest && t.stage == 0 ? m_rest + 1 : 0;
        if (m_rest >= kRestFrames) end(g, m_seen ? At::Over : At::Failed, m_seen ? nullptr : "the game kept its store page shut");
        return;
    }
    case Step::None: return;
    }
}
}  // namespace page
}  // namespace studio

#if defined(_WIN32) && defined(_MSC_VER)
#include <atomic>
#include <mutex>

namespace studio {
namespace page {
using namespace vm;
namespace {
// Functions of the shared script
constexpr uint32_t kMake = 0x78AAA7, kLoad = 0x65F0D0, kLoaded = 0x16C142, kOpen = 0x16C08E, kTurn = 0x05B0F7, kPutAway = 0x16C11B, kBackKey = 0x68D984;
constexpr uint32_t kListAdd = 0x022111;           // of the base script
constexpr uint32_t kBase = 0xE435BF6C, kStoryRoot = 0x5B5EEFFE;
struct Kind { uint32_t index; uint64_t hash; };
constexpr Kind kPage{0x1C4B, 0x3F8F10A2FE2014E0ull}, kWardrobe{0x1BFF, 0x3EDA3A7ABD0045D0ull}, kBarber{0x2B93, 0x621F871517D46182ull};
constexpr Kind kList{0x187, 0x2BCF501C40424374ull}, kHolder{0x47, 0x072624EBA9FDCFA2ull};  // of the base script
// What the wardrobe's object has and a page is made with, in the order it's asked for (0: nothing), and where the page keeps it
constexpr uint32_t kGiven[13] = {0, 0xA0, 0xA8, 0xB0, 0xB8, 0, 0xD0, 0xC8, 0x150, 0, 0, 0, 0x98};
constexpr uint32_t kKept[13] = {0, 0x98, 0xA0, 0xB0, 0xB8, 0, 0xC8, 0x160, 0xD0, 0xD8, 0, 0xC0, 0xA8};
// The store page's own words: which menu, its title, what the camera looks at
constexpr uint32_t kMenuNode = 0x8B4AFEEF, kTitle = 0x69294698, kView = 0x3CC94B50;
constexpr uint32_t kStoreJason = 0x50A1CE01, kStoreLucia = 0x50A1CE02;  // a store by our own number: it stocks what its kind does
constexpr uint32_t kViewFile = 0x63D7AA03;        // the file with the cameras of wardrobe and stores
constexpr float kFloor = 1.0325f;                 // the middle of the body is that far over the floor

struct Row { uintptr_t list = 0, array = 0; uint32_t count = 0, size = 0; uintptr_t at(uint32_t i) const { return rd<uintptr_t>(array + 0x28 + uint64_t(size) * i); } };

class InGame final : public Game {
public:
    Where where;
    uintptr_t thread = 0;
    Story s;
    uintptr_t base = 0, tPage = 0, tWardrobe = 0, tBarber = 0, tList = 0, tHolder = 0;
    uintptr_t holder = 0;                         // the list of what the story gives a turn: ours is in it, so it's kept
    int place[2] = {-1, -1};                      // where in it, for Lucia and Jason
    int depth = -1;
    std::string shape;                            // for the log, when it changes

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
            if (!tPage || !tWardrobe || !tBarber || !tList || !tHolder) return *why = "the game's store page isn't as expected", false;
        }
        s = now, base = b;
        return true;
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
    bool find(bool* there, bool* later, std::string* why) override {
        if (!programs(why)) return true;
        // The list the wardrobe is in, and the hairdresser with it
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
        if (fits != 1) return holder = 0, *later = true, *why = "the game's wardrobe isn't ready", true;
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
        const uint32_t store[8] = {where.male ? kStoreJason : kStoreLucia, kMenuNode, kTitle, store::kKindJason, store::kKindLucia, 0, 0, kView};
        const float stand[5] = {where.x, where.y, where.z - kFloor, 0, where.heading};
        uint32_t who[12] = {};
        memcpy(who, stand, sizeof stand);
        who[5] = 1, who[6] = where.male ? 0x072B3FF4u : 0xD058819Fu;
        uint64_t args[11] = {page()};
        memcpy(args + 1, store, sizeof store), memcpy(args + 5, who, sizeof who);
        uint64_t r[4] = {};
        depth = -1;
        return args[0] && call(thread, s.shared, kOpen, args, 11, 1, r);
    }
    bool turn(Turn* t) override {
        uint64_t r[4] = {};
        if (!one(kTurn, 1, r)) return false;
        const uintptr_t p = page();
        const uintptr_t in = rd<uintptr_t>(p + 0x18);
        const uint8_t stage = in ? rd<uint8_t>(in + 0x28) : 0;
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
        }
        const std::string is = util::fmt("answer %d, stage %d, %s, menu %d, scene %d", t->answer, t->stage, t->drawn ? "drawn" : "not drawn", menu ? 1 : 0, rd<uintptr_t>(p + 0x148) ? 1 : 0);
        if (is != shape) shape = is, util::log("studio: the store page: %s", is.c_str());
        return true;
    }
    void putAway() override {
        uint64_t r[4] = {};
        one(kPutAway, 0, r);
    }
};
InGame g_game;
Run g_run;
std::mutex g_lock;                                // the run: stepped on the game's stack, asked and read by the worker
std::atomic<bool> g_on{false};
std::atomic<int32_t> g_frame{0};                  // the worker's count, so there's one step a frame
int32_t g_stepped = -1;
std::atomic<uint32_t> g_calls{0}, g_elsewhere{0}, g_foreign{0};
double g_stepAt = 0, g_askedAt = 0, g_saidAt = 0;

// Whose stack is this? The script's memory is tidied by looking through the stack from its base down: on a mod's fiber that's another one.
// A thread's own begins in the same place of Windows always.
bool threadsOwnStack(uint64_t top) {
    static const auto start = reinterpret_cast<uint64_t>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlUserThreadStart"));
    uint64_t v[64] = {};
    if (!start || !readTo(top - sizeof v, v, sizeof v)) return false;
    for (const uint64_t x : v) if (x >= start && x < start + 0x80) return true;
    return false;
}
struct StackBase {                                // the base the game keeps for this thread: right for as long as our step lasts
    uint64_t* at = nullptr;
    uint64_t was[2] = {};
    bool right(uintptr_t block) {
        const uint64_t top = __readgsqword(0x08), low = __readgsqword(0x10);
        const uint64_t kept = rd<uint64_t>(block + 0xF68);
        if (kept == top) return true;
        if (!threadsOwnStack(top)) return false;
        if (!kept) return true;
        at = reinterpret_cast<uint64_t*>(block + 0xF68);
        was[0] = at[0], was[1] = at[1];
        at[0] = top, at[1] = low;
        return true;
    }
    ~StackBase() { if (at) at[0] = was[0], at[1] = was[1]; }
};
void stepHere() {
    const auto slots = __readgsqword(0x58);
    for (unsigned i = 0; slots && i < 128; ++i) {
        const auto block = rd<uintptr_t>(slots + i * 8);
        const auto thread = block ? rd<uintptr_t>(block + 0x1478) : 0;
        if (!thread || rd<uint32_t>(rd<uintptr_t>(thread + 0x20) + 0x10) != kStoryRoot) continue;
        StackBase base;
        if (!base.right(block)) { ++g_foreign; return; }
        std::unique_lock<std::mutex> l(g_lock, std::try_to_lock);
        if (!l.owns_lock()) return;
        g_stepped = g_frame.load(), g_stepAt = util::now();
        g_game.thread = thread;
        g_run.step(g_game);
        return;
    }
    ++g_elsewhere;
}
// Who the player is: the story script asks every frame. The page has its turn first, then the game answers as ever.
void turnOfOurs() {
    static thread_local bool inside = false;      // the page's own turn calls the command too
    if (!inside && g_on.load(std::memory_order_relaxed)) {
        inside = true;
        ++g_calls;
        if (g_stepped != g_frame.load()) stepHere();
        inside = false;
    }
}
void (*g_playerPed)(void*) = nullptr;
void (*g_exists)(void*) = nullptr;
void playerPedOurs(void* call) { turnOfOurs(), g_playerPed(call); }
void existsOurs(void* call) {                     // its question is kept: our turn may write over it
    struct Call { uint64_t* args; uint64_t* out; };
    auto* c = static_cast<Call*>(call);
    const uint64_t a[2] = {c->args[0], c->args[1]};
    turnOfOurs();
    c->args[0] = a[0], c->args[1] = a[1];
    g_exists(call);
}
// Either will do; both are asked all the time. The first that can be answered for.
gatehook::Hook g_hooks[] = {{0x4504480, playerPedOurs, &g_playerPed, "who the player is"}, {0x3C07510, existsOurs, &g_exists, "is somebody there"}};
gatehook::Hook* g_hook = nullptr;
bool g_front = false;                             // ViceHook's own hook instead
int g_goal = 0;                                   // no phone call in a store
void unloaded() {
    g_on = false;
    for (gatehook::Hook& h : g_hooks) gatehook::takeOut(h);
}
}  // namespace

bool can(std::string* why) {
    static const bool unload = util::onPluginUnload(&unloaded);
    if (!unload) return *why = "this ViceHook is too old for it", false;
    if (!scriptReady(why)) return false;
    if (g_front || (g_hook && gatehook::still(*g_hook))) return true;
    for (gatehook::Hook& h : g_hooks) if (gatehook::put(h, reinterpret_cast<uint64_t>(getGameBase()), why)) return g_hook = &h, true;
    return g_front = frontPut(g_hooks[0].rva, reinterpret_cast<void*>(&playerPedOurs), reinterpret_cast<void**>(&g_playerPed), g_hooks[0].what);
}
bool open(const Where& w, std::string* why) {
    if (!can(why)) return false;
    {
        std::lock_guard<std::mutex> l(g_lock);
        g_game.where = w;
        g_run.ask();
    }
    g_askedAt = g_stepAt = util::now(), g_saidAt = 0, g_calls = g_elsewhere = g_foreign = 0;
    if (!g_goal) g_goal = vh::invoke<int>(0xA2BD4F18E965537Bull, 0x8F48BEEDu);
    g_on = true;
    if (g_hook) gatehook::on(*g_hook, true);
    return true;
}
At at() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_run.at();
}
std::string why() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_run.why();
}
void frame() {
    if (!g_on) return;
    ++g_frame;
    if (at() == At::Coming) vh::invoke<void>(0xA0EA9D0D2682726Full, kViewFile);  // the wardrobe at home gives it back meanwhile
    const double now = util::now();
    if (now - g_stepAt > 2.0 && now - g_saidAt > 10.0)
        g_saidAt = now, util::log("studio: the store page had no turn for %.1f s: the command was called %u times, %u not by the story, %u on another stack", now - g_stepAt, g_calls.load(), g_elsewhere.load(),
                                  g_foreign.load());
}
void leave() {
    std::lock_guard<std::mutex> l(g_lock);
    g_run.leave();
}
void off() {
    g_on = false;
    if (g_hook) gatehook::on(*g_hook, false);
    if (g_goal) vh::invoke<void>(0xEB6E2CA502645108ull, g_goal), g_goal = 0;
}
}  // namespace page
}  // namespace studio
#else
namespace studio {
namespace page {
#ifdef OBM_TEST
bool can(std::string* why) { return scriptReady(why); }
bool open(const Where&, std::string*) {
    ++sim.opens;
    sim.openedAt = sim.opens <= sim.drops ? -1 : util::now() + 1.0;
    return true;
}
At at() {
    if (sim.openedAt < 0) return At::Failed;
    return util::now() < sim.openedAt ? At::Coming : util::now() < sim.openedAt + sim.openFor ? At::Up : At::Over;
}
std::string why() { return "the game kept its store page shut"; }
#else
bool can(std::string* why) { return *why = "not in this build", false; }
bool open(const Where&, std::string* why) { return can(why); }
At at() { return At::Off; }
std::string why() { return ""; }
#endif
void frame() {}
void leave() {}
void off() {}
}  // namespace page
}  // namespace studio
#endif
