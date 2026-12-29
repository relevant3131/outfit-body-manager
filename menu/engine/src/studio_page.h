// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own store page, opened where you stand, with our store on it
// (studio_store.h).
//
// The page is a piece of the game's story script: an object of its own, that has to be made, loaded, opened and then given its turn every
// frame until it's closed. All of that is done here, on the game's own stack, in the middle of a command the story script calls every frame.
//
// The page's kind and what makes it: VISE's notes on the game's store menu (MIT licence, see THIRD-PARTY.txt). The functions it's loaded,
// opened, given its turn and put away with are in the game's own list of that kind's functions, where the wardrobe's are in its own. That one
// can be opened where you stand was seen in Leonida Outfitters. The code is our own.
#pragma once
#include "obm_engine.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

namespace studio {
namespace page {
// ---- the order of things (plain logic, tested without the game) --------------------------------------------------------------------
enum class At {
    Off,      // nothing asked for
    Coming,   // being made, loaded, opened
    Up,       // on the screen
    Over,     // closed again, put away
    Failed,   // it didn't come
};
struct Turn { int answer = 0, stage = 0; bool drawn = false; };  // of a frame: what the page answered, where it is in itself (0 at rest), is it drawn
constexpr int kAtRest = -1;                                      // its answer when it's done
class Game {  // the game's side. Each: false when the script didn't come back as it should
public:
    virtual ~Game() = default;
    virtual bool find(bool* there, bool* later, std::string* why) = 0;  // our page's object, made when there's none. LATER: another frame
    virtual bool resting(bool* yes) = 0;                                // it's at nothing
    virtual bool load() = 0;
    virtual bool loaded(bool* yes) = 0;
    virtual bool open() = 0;
    virtual bool turn(Turn* t) = 0;
    virtual void putAway() = 0;                                         // what load() took is given back
    virtual bool shut(int) { return true; }                             // asked to go while it's up: how, by how often it was asked. The store page is closed by the player
};
class Run {
public:
    void ask();
    void leave() { m_leave = true; }                                    // before it's up: it isn't opened; up: the player closes it
    void step(Game& g);                                                 // once a frame
    At at() const { return m_at; }
    const std::string& why() const { return m_why; }
    bool broke() const { return m_broke; }                              // the script didn't come back as it should: nothing more is asked of it
    unsigned turns() const { return m_turns; }
    bool left() const { return m_leave; }
    bool closing() const { return m_seen && m_rest > 0; }               // it was there and is at rest: gone from the screen, not put away yet
    static constexpr int kLoadFrames = 900, kRestFrames = 30, kTries = 60, kShutFrames = 300, kShutTries = 3;
private:
    enum class Step { None, Find, Load, Wait, Open, Turns } m_step = Step::None;
    At m_at = At::Off;
    std::string m_why;
    bool m_leave = false, m_held = false, m_seen = false, m_broke = false;
    int m_frames = 0, m_rest = 0, m_tries = 0, m_shut = 0, m_shutFor = 0;
    unsigned m_turns = 0;
    void end(Game& g, At at, const char* why);
    void brokeOff();
};

// ---- whose call is it (plain logic too) -------------------------------------------------------------------------------------------------
// Our page's turn is taken inside a command the story script calls. Only on the stack Windows gave that thread: the script's memory is tidied by
// looking through the stack from its base down, and a mod's fiber has another one. A thread's own stack has the address it was started at near
// its base, but not at one place: Windows begins up to half a page further down, anew for every thread. (Beta 15 looked through the first 512
// bytes only. Nate, 28 Dec: "stuck on [...] one more try screen": in that start of the game it was further down in the story's thread.)
constexpr size_t kStackWords = 512;                                 // a page
struct Starts { uint64_t thread = 0, fiber = 0; };                  // where Windows starts a thread, and a fiber
int ownStack(const uint64_t* words, size_t n, const Starts& s);     // how far under the base the thread's start is, in bytes; -1: not a thread's own
// 2.0.0 beta 26 (Hanna, 29 Dec: "the studios down load", "dont"): the game's scripts run as jobs, and in that start of the game each job had a fiber
// of the game's own, that went from thread to thread. No thread's start is on those, so the story's own calls were all turned away. What tells
// them from a mod's: the command was called from the game's own code (a mod calls it from its own), so it's the story's script itself that asks,
// on the stack it always has. As it is there is as the game wants it: nothing is lent then.
struct Stand {
    uint64_t kept = 0, top = 0;                                     // the base the game keeps for this thread; this stack's
    int own = -1;                                                   // ownStack
    bool game = false;                                              // called from the game's own code
    uint64_t room = 0;                                              // bytes left on this stack
};
enum class On { Kept, Own, Lent, Job, Not };                        // what the turn is taken on; Lent: with the right base for as long as it lasts
constexpr uint64_t kRoom = 48 * 1024;
On standsOn(const Stand& s);
// The commands our page has its turn in, and how long it's waited for. The second one is answered for too when the first brings nothing.
class Doors {
public:
    static constexpr double kSecond = 0.7, kGiveUp = 3.0;            // seconds without a turn (beta 26: 2 and 10 before. It's there in half a second or never)
    static constexpr int kLooks = 40;                                // and so many frames: the game may stand still for a while
    enum class Now { Wait, Second, GiveUp };
    void ask(double now) { m_from = now, m_turned = false, m_looks = 0; }         // (that the second one is needed is kept: it's the same for the next visit)
    void turned() { m_turned = true; }
    bool hasTurned() const { return m_turned; }
    bool both() const { return m_both; }
    Now look(double now);                                            // every frame until the first turn
private:
    double m_from = 0;
    int m_looks = 0;
    bool m_turned = false, m_both = false;
};

// ---- who works when (plain logic too) ----------------------------------------------------------------------------------------------------
// The page's turn, ViceHook's scripts (ours with them) and the story's script are all on one thread, one inside the other. ViceHook runs the
// scripts in the first PLAYER_PED_ID of a frame. The page asks for that too: when its turn was the first of the frame, our scripts ran in the
// middle of it, asked after the page, and that was locked by the turn. Windows' C++ library throws then, and both our scripts were stopped
// (beta 16, Nate's PC, 28 Dec 08:22 UTC: 0xE06D7363 twice in the same millisecond). So: ViceHook has its turn first, nothing is locked while
// the game works, and scripts that come by in the middle of a turn all the same wait for the next frame.
template <class Mutex> class Desk {
public:
    // The scripts' side
    void ask(double now) {
        std::lock_guard<Mutex> l(m_lock);
        ++m_visit, m_run.ask(), m_doors.ask(now), m_first.clear();
    }
    void leave() { std::lock_guard<Mutex> l(m_lock); m_run.leave(); }
    At at() { std::lock_guard<Mutex> l(m_lock); return m_run.at(); }
    bool closing() { std::lock_guard<Mutex> l(m_lock); return m_run.closing(); }
    bool broke() { std::lock_guard<Mutex> l(m_lock); return m_run.broke(); }
    std::string why() { std::lock_guard<Mutex> l(m_lock); return m_run.why(); }
    bool both() { std::lock_guard<Mutex> l(m_lock); return m_doors.both(); }
    Doors::Now look(double now, std::string* first) {  // FIRST: how the first turn of the visit came about, once
        std::lock_guard<Mutex> l(m_lock);
        first->clear(), first->swap(m_first);
        return m_doors.look(now);
    }
    void frame() { ++m_frame; }                                      // another frame: one more turn is due
    // The game's side
    bool due() const { return m_frame.load() != m_stepped.load(); }
    // One turn. FIRST(): how it came about. False: not now.
    template <class First> bool step(Game& g, double now, First first) {
        Run run;
        unsigned visit = 0;
        {
            std::unique_lock<Mutex> l(m_lock, std::defer_lock);
            if (m_by.load() || !l.try_lock()) return false;
            m_by = here(), m_since = now, m_stepped = m_frame.load();
            run = m_run, visit = m_visit;
            if (!m_doors.hasTurned()) m_doors.turned(), m_first = first();
        }
        struct Over { std::atomic<const void*>& by; ~Over() { by = nullptr; } } over{m_by};
        run.step(g);
        std::lock_guard<Mutex> l(m_lock);
        if (visit != m_visit) return true;                             // asked for anew meanwhile: that one counts
        if (m_run.left()) run.leave();
        m_run = std::move(run);
        return true;
    }
    bool inside(double now) const { return m_by.load() == here() && now - m_since.load() < 20.0; }  // a turn is on, on this thread, and we're in it
private:
    static const void* here() { static thread_local char me; return &me; }
    Mutex m_lock;                                                      // the run and the doors; never while the game works
    Run m_run;
    Doors m_doors;
    std::string m_first;
    unsigned m_visit = 0;
    std::atomic<int32_t> m_frame{0}, m_stepped{-1};
    std::atomic<const void*> m_by{nullptr};
    std::atomic<double> m_since{0};
};
// What our answer to the story's command does. VICEHOOK(): the command as it was, with ViceHook's own turn of the frame in it; STEP(): the
// page's turn, true when it had one. The page asks the same command: INSIDE says it's that. AGAIN(): the answer, once more after a turn.
template <class V, class D, class S, class A> void turnFirstAfterTheirs(bool* inside, V vicehook, D due, S step, A again) {
    if (*inside) return vicehook();
    struct In { bool* in; explicit In(bool* i) : in(i) { *in = true; } ~In() { *in = false; } };
    bool had = false;
    {
        In in(inside);
        vicehook();
        had = due() && step();
    }
    if (had) again();
}

// ---- in the game -----------------------------------------------------------------------------------------------------------------
// 2.0.0 beta 24: which page. The store page with our clothes; the game's own salon page; the parlor's.
enum class Shop { Store, Salon, Parlor };
struct Where { float x = 0, y = 0, z = 0, heading = 0; bool male = true, own = false; uint32_t title = 0; Shop shop = Shop::Store; int pins[2] = {0, 0}; };  // z: the middle of the body; own: for a ped of your own; pins: the parlor's chair and stool
bool can(std::string* why);                          // this copy of the game, and the command can be answered for
bool open(const Where& w, std::string* why);         // asked for: it comes over the next frames
At at();
uint32_t highlighted();                              // what's highlighted on it now: a piece or a section; 0: nothing, or it isn't up
bool closing();                                      // off the screen already, a moment before it's Over
std::string why();                                   // why it failed
bool broke();                                        // it broke off in the game's script, now or earlier since the game started: it isn't opened again
bool midTurn();                                      // the page is having its turn right now, and we're inside it: nothing of ours is done meanwhile
bool turnless();                                     // it had no turn at all for so long that it can't come: given up
void frame();                                        // worker, every frame of a visit: what a page needs from outside
Ped copy();                                          // the salon's and the parlor's own picture of them, once it's there
bool sat();                                          // the salon's and the parlor's: whoever it's for is in the chair
void anew();                                         // and what they have on changed: the page's copy is made of that from now on
void leave();
int selfTest(std::string* out);                      // tests/hookchain, on Windows
void off();                                          // the game's command is its own again
}  // namespace page
}  // namespace studio
