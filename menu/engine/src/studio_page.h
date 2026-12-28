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
#include <cstdint>
#include <string>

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
};
class Run {
public:
    void ask();
    void leave() { m_leave = true; }                                    // before it's up: it isn't opened; up: the player closes it
    void step(Game& g);                                                 // once a frame
    At at() const { return m_at; }
    const std::string& why() const { return m_why; }
    unsigned turns() const { return m_turns; }
    bool closing() const { return m_seen && m_rest > 0; }               // it was there and is at rest: gone from the screen, not put away yet
    static constexpr int kLoadFrames = 900, kRestFrames = 30, kTries = 60;
private:
    enum class Step { None, Find, Load, Wait, Open, Turns } m_step = Step::None;
    At m_at = At::Off;
    std::string m_why;
    bool m_leave = false, m_held = false, m_seen = false;
    int m_frames = 0, m_rest = 0, m_tries = 0;
    unsigned m_turns = 0;
    void end(Game& g, At at, const char* why);
};

// ---- whose call is it (plain logic too) -------------------------------------------------------------------------------------------------
// Our page's turn is taken inside a command the story script calls. Only on the stack Windows gave that thread: the script's memory is tidied by
// looking through the stack from its base down, and a mod's fiber has another one. A thread's own stack has the address it was started at near
// its base, but not at one place: Windows begins up to half a page further down, anew for every thread. (Beta 15 looked through the first 512
// bytes only. Nate, 28 Dec: "stuck on [...] one more try screen": in that start of the game it was further down in the story's thread.)
constexpr size_t kStackWords = 512;                                 // a page
struct Starts { uint64_t thread = 0, fiber = 0; };                  // where Windows starts a thread, and a fiber
int ownStack(const uint64_t* words, size_t n, const Starts& s);     // how far under the base the thread's start is, in bytes; -1: not a thread's own
// The commands our page has its turn in, and how long it's waited for. The second one is answered for too when the first brings nothing.
class Doors {
public:
    static constexpr double kSecond = 2.0, kGiveUp = 10.0;           // seconds without a turn
    enum class Now { Wait, Second, GiveUp };
    void ask(double now) { m_from = now, m_turned = false; }         // (that the second one is needed is kept: it's the same for the next visit)
    void turned() { m_turned = true; }
    bool hasTurned() const { return m_turned; }
    bool both() const { return m_both; }
    Now look(double now);                                            // every frame until the first turn
private:
    double m_from = 0;
    bool m_turned = false, m_both = false;
};

// ---- in the game -----------------------------------------------------------------------------------------------------------------
struct Where { float x = 0, y = 0, z = 0, heading = 0; bool male = true, own = false; };  // z: the middle of the body; own: for a ped of your own
bool can(std::string* why);                          // this copy of the game, and the command can be answered for
bool open(const Where& w, std::string* why);         // asked for: it comes over the next frames
At at();
uint32_t highlighted();                              // what's highlighted on it now: a piece or a section; 0: nothing, or it isn't up
bool closing();                                      // off the screen already, a moment before it's Over
std::string why();                                   // why it failed
bool turnless();                                     // it had no turn at all for so long that it can't come: given up
void frame();                                        // worker, every frame of a visit: what a page needs from outside
void leave();
void off();                                          // the game's command is its own again
}  // namespace page
}  // namespace studio
