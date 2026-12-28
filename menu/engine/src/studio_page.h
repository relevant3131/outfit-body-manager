// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the game's own store page, opened where you stand, with our store on it
// (studio_store.h).
//
// The page is a piece of the game's story script: an object of its own, that has to be made, loaded, opened and then given its turn every
// frame until it's closed. All of that is done here, on the game's own stack, in the middle of a command the story script calls every frame.
//
// That it can be opened this way, by which of the script's functions and in which order, is known from Leonida Outfitters by SirReborn (asked,
// and fine with it). The code is our own.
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

// ---- in the game -----------------------------------------------------------------------------------------------------------------
struct Where { float x = 0, y = 0, z = 0, heading = 0; bool male = true, own = false; };  // z: the middle of the body; own: for a ped of your own
bool can(std::string* why);                          // this copy of the game, and the command can be answered for
bool open(const Where& w, std::string* why);         // asked for: it comes over the next frames
At at();
uint32_t highlighted();                              // what's highlighted on it now: a piece or a section; 0: nothing, or it isn't up
bool closing();                                      // off the screen already, a moment before it's Over
std::string why();                                   // why it failed
void frame();                                        // worker, every frame of a visit: what a page needs from outside
void leave();
void off();                                          // the game's command is its own again
}  // namespace page
}  // namespace studio
