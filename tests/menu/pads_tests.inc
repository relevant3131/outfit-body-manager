namespace pads { extern uint32_t g_simGuardPass, g_simGuardPassMs, g_simLayerButtons; extern int g_simGuardCalls; extern bool g_simLayerPad; }
// ---- 2.0.0 beta 28: every pad button the menu keeps from the game or hands to it (padguard.inc). The game here reads the pad as the real one
// does: on its own time, a while after our frame, so a press can reach it before our frame has seen it.
namespace padtest {
using namespace std::string_literals;
constexpr WORD Up = 1, Down = 2, Left = 4, Right = 8, L3 = 0x40, R3 = 0x80, LB = 0x100, RB = 0x200, A = 0x1000, B = 0x2000, X = 0x4000;
struct Game {  // what it got: the presses of each button, and how long after the thumb's
    WORD was = 0;
    std::map<WORD, int> presses;
    std::map<WORD, double> down;
    int sticks = 0;  // times it saw both sticks in
} g;
double lastGuard = 0, guardMs = 0;
void gameReads() {
    uint32_t b = g_padNow.buttons | (pads::g_simLayerPad ? pads::g_simLayerButtons : 0u);
    if (g_simTime - lastGuard < 0.25) b &= ~pads::g_simGuardHide;
    if (g_simTime - lastGuard < pads::g_simGuardPassMs / 1000.0) b |= pads::g_simGuardPass;
    for (int i = 0; i < 16; ++i) {
        const WORD bit = WORD(1u << i);
        if ((b & bit) && !(g.was & bit)) ++g.presses[bit], g.down[bit] = g_simTime;
    }
    if ((b & (L3 | R3)) == (L3 | R3) && (g.was & (L3 | R3)) != (L3 | R3)) ++g.sticks;
    g.was = WORD(b);
}
double g_step = 1.0 / 30;
// secs of play with those buttons down, the game reading at a third and two thirds of each of our frames; the thumb moves at `at` of a frame
void hold(WORD b, double secs, double at = 0.5, bool ours = true) {
    const int n = std::max(1, int(std::lround(secs / g_step)));
    for (int i = 0; i < n; ++i) {
        const double t0 = g_simTime;
        for (double part : {0.33, 0.66}) {
            if (part >= at || i) g_padNow.buttons = b;
            g_simTime = t0 + g_step * part, gameReads();
        }
        g_padNow.buttons = b, g_simTime = t0 + g_step;
        if (ours) pads::g_simGuardCalls = 0, g_texts.clear(), omui::tick(g_simTime, float(g_step)), lastGuard = pads::g_simGuardCalls ? g_simTime : lastGuard;
    }
}
void clean() { hold(0, 0.6), g = Game{}; }
int got(WORD b) { return g.presses[b]; }
}  // namespace padtest
static void padsTests() {
    using namespace padtest;
    printf("== every pad button we keep or hand on (2.0.0 beta 28)\n");
    const auto keysWas = omui::keys();
    while (ui::isOpen()) key(VK_F3);
    const bool gameWas = g_fakeGame, meWas = g_fakeMe;
    static int undone;
    undone = 0;
    omui::setUndo([] { ++undone; });
    const std::string emote = "Stand Dance Hiphop High (Female, Male) #1";
    const bool hadNone = emotes::all().empty();
    omui::keys().wheelPad = Left, omui::keys().wheelPadHold = 0;
    struct Hold { const char* name; WORD hold, press; };
    for (const Hold& h : {Hold{"RB", RB, Down}, Hold{"LB", LB, Down}, Hold{"R3", R3, Left}, Hold{"L3", L3, Left}, Hold{"View", 0x20, Left}}) {
        omui::keys().padHold = h.hold, omui::keys().padPress = h.press;
        omui::keys().undoPadHold = R3, omui::keys().undoPadPress = Down;
        for (double step : {1.0 / 60, 1.0 / 30, 1.0 / 12}) for (double at : {0.1, 0.5, 0.9}) {
            g_step = step;
            const auto ok = [&](bool all, const char* what) {
                if (!all) CHECK(false, "%s at %.0f frames a second, pressed %.1f into one: %s (%d presses)", h.name, 1 / step, at, what, got(h.hold));
                return all;
            };
            bool all = true;
            clean(), hold(h.hold, 0.07, at), hold(0, 0.6, at);
            all &= ok(got(h.hold) == 1 && !g.was, "a quick tap is one press in the game");
            clean(), hold(h.hold, 0.09, at), hold(0, 0.09, at), hold(h.hold, 0.09, at), hold(0, 0.9, at);
            all &= ok(got(h.hold) == 2 && !g.was, "a double tap is two");
            clean();
            for (int i = 0; i < 4; ++i) hold(h.hold, 0.1, at), hold(0, 0.1, at);
            hold(0, 1.0, at);
            all &= ok(got(h.hold) == 4 && !g.was, "four in a row are four");
            clean();
            const double t0 = g_simTime;
            hold(h.hold, 0.8, at);
            all &= ok(got(h.hold) == 1 && (g.was & h.hold) && g.down[h.hold] - t0 < 0.15 + 2 * step + 0.03, "held: the game has it, held");
            hold(0, 2 * step, at);
            all &= ok(!g.was, "and let go when it's let go");
            clean(), hold(h.hold, 0.1, at), hold(h.hold | h.press, 0.1, at);
            all &= ok(ui::isOpen(), "the combo opens the menu");
            hold(h.hold, 0.5, at), hold(0, 0.5, at);
            all &= ok(!got(h.hold) && !got(h.press), "and the game got neither button");
            hold(h.hold, 0.1, at), hold(h.hold | h.press, 0.1, at);
            all &= ok(!ui::isOpen(), "the combo closes it");
            hold(h.hold | h.press, 0.6, at), hold(h.press, 0.3, at), hold(0, 0.4, at);
            all &= ok(!got(h.press) && !got(h.hold), "with both still down for a while: nothing of it in the game");
            if (all) CHECK(true, "%s at %.0f frames a second, %.1f into one: taps, double taps, holds and the combo", h.name, 1 / step, at);
        }
    }
    g_step = 1.0 / 30;
    omui::keys().padHold = RB, omui::keys().padPress = Down;
    clean(), undone = 0, hold(R3, 0.1), hold(R3 | Down, 0.1), hold(Down, 0.3), hold(0, 0.3);
    CHECK(undone == 1 && !got(R3) && !got(Down), "Undo from the pad: once, and the game got neither button, whichever is let go first");
    clean(), hold(R3, 0.08), hold(0, 0.4);
    CHECK(got(R3) == 1 && undone == 1, "R3 by itself is the game's");
    clean(), hold(Down, 0.3), hold(Down | RB, 0.1), hold(Down, 0.3), hold(0, 0.3);
    CHECK(got(Down) == 1 && got(RB) == 1 && !ui::isOpen(), "D-pad Down first, then RB: both the game's, each once");
    clean(), hold(Right, 0.4);
    const double t0 = g_simTime;
    hold(Right | RB, 0.1), hold(Right, 0.2), hold(0, 0.3);
    CHECK(got(Right) == 1 && got(RB) == 1 && g.down[RB] - t0 < 0.04, "RB with D-pad Right held (the game's character switch): the game's at once");

    // 2.0.2 (ZetrocAD: Focus mode needed a quick second try): both sticks pushed in reach the game together, and everything else of the combos is as it was
    omui::keys().padHold = R3, omui::keys().padPress = Left;
    for (double step : {1.0 / 60, 1.0 / 30, 1.0 / 12}) for (double at : {0.1, 0.5, 0.9}) {
        g_step = step;
        const auto apart = [] { return std::fabs(g.down[L3] - g.down[R3]); };
        const double frame1 = step + 0.01;
        clean(), hold(L3 | R3, 0.4, at);
        const bool same = g.sticks == 1 && got(L3) == 1 && got(R3) == 1 && apart() < frame1;
        hold(0, 0.5, at);
        CHECK(same && got(R3) == 1 && !g.was, "both sticks at once, %.0f frames a second, %.1f into one: together in the game (%.3f s apart), once", 1 / step, at, apart());
        clean(), hold(L3 | R3, 0.09, at), hold(0, 0.5, at);
        CHECK(g.sticks == 1 && got(L3) == 1 && got(R3) == 1, "a quick push of both: together, once (%d, %d %d)", g.sticks, got(L3), got(R3));
        for (WORD one : {L3, R3}) {
            clean(), hold(one, 0.06, at);
            const double t1 = g_simTime;
            hold(L3 | R3, 0.4, at);
            const double late = std::max(g.down[L3], g.down[R3]) - t1;
            hold(0, 0.5, at);
            CHECK(g.sticks == 1 && late < 2 * step + 0.01 && got(L3) == 1 && got(R3) == 1, "%s a little before the other: both in %.3f s after the second", one == L3 ? "L3" : "R3", late);
        }
        clean(), hold(L3, 0.6, at), hold(L3 | R3, 0.1, at), hold(L3 | R3 | Left, 0.1, at);
        CHECK(ui::isOpen() && !got(R3) && !got(Left), "L3 held for a while (running), then R3 with D-pad Left: the menu opens, and the game gets neither");
        hold(0, 0.3, at);
        while (ui::isOpen()) key(VK_F3);
        undone = 0, clean(), hold(L3, 0.6, at), hold(L3 | R3, 0.1, at), hold(L3 | R3 | Down, 0.1, at), hold(0, 0.3, at);
        CHECK(undone == 1 && !got(R3) && !got(Down), "and Undo the same");
    }
    g_step = 1.0 / 30;
    {   // the other stick as a combo's own second button
        const int was = omui::keys().undoPadPress;
        omui::keys().undoPadPress = L3, undone = 0;
        clean(), hold(R3, 0.1), hold(R3 | L3, 0.1), hold(0, 0.4);
        CHECK(undone == 1 && !got(R3) && !got(L3), "R3 with L3 set as Undo: Undo, and the game gets neither");
        omui::keys().undoPadPress = was;
    }
    omui::keys().padHold = RB, omui::keys().padPress = Down;

    for (WORD b : {LB, Right}) {  // neither is ours by itself: straight through, however quick
        for (double step : {1.0 / 60, 1.0 / 30, 1.0 / 12}) {
            g_step = step, clean();
            for (int i = 0; i < 5; ++i) hold(b, 0.09), hold(0, 0.09);
            CHECK(got(b) == 5 && !(pads::g_simGuardHide & b), "%s, five quick presses at %.0f frames a second: five (%d)", b == LB ? "LB" : "D-pad Right", 1 / step, got(b));
        }
        g_step = 1.0 / 30;
    }
    clean(), hold(Right, 0.4), hold(Right | LB, 0.1), hold(Right, 0.2), hold(Right | LB, 0.1), hold(Right, 0.1), hold(0, 0.3);
    CHECK(got(Right) == 1 && got(LB) == 2, "LB twice with D-pad Right held: the game's, twice (%d)", got(LB));

    // the menu open: its own buttons stay out of the game; what closes it too, until it's let go; the rest at once
    clean(), key(VK_F3);
    CHECK(ui::isOpen(), "the menu is open");
    for (WORD b : {RB, LB, X, RB}) hold(b, 0.1), hold(0, 0.3);
    CHECK(!got(RB) && !got(LB) && !got(X), "LB, RB and X in the menu are the menu's (%d %d %d)", got(RB), got(LB), got(X));
    for (int i = 0; i < 8 && ui::isOpen(); ++i) hold(B, 0.1), hold(ui::isOpen() ? 0 : B, 0.1);
    CHECK(!ui::isOpen(), "B closes it");
    hold(B, 0.8);
    CHECK(pads::g_simGuardHide & B, "and that B isn't one in the game, however long it's held");
    hold(0, 0.07), hold(B, 0.1);
    CHECK(!(pads::g_simGuardHide & (A | B | X | LB | Up)), "the next one is, at once");
    clean();

    // our frames stand still: the pause menu, the game's wardrobe, another mod's page
    hold(0, 0.3), hold(0, 0.4, 0.5, false), hold(RB, 0.1, 0.5, false), hold(0, 0.1, 0.5, false), hold(RB, 0.1, 0.5, false), hold(0, 0.1, 0.5, false);
    CHECK(got(RB) == 2, "with our frames standing still the game has every press (%d)", got(RB));
    hold(0, 0.6);
    CHECK(got(RB) == 2, "and none again after it (%d)", got(RB));
    clean(), hold(0, 0.4, 0.5, false), hold(RB, 0.3, 0.5, false), hold(RB, 0.5), hold(0, 0.4);
    CHECK(got(RB) == 1, "held on past the end of it: one press, not two (%d)", got(RB));
    clean(), hold(RB, 0.1), hold(RB, 0.6, 0.5, false), hold(0, 0.3, 0.5, false), hold(0, 0.6);
    CHECK(got(RB) == 1 && !g.was, "pressed just before it: one press (%d)", got(RB));

    // the emote wheel's button
    if (hadNone) emotes::toggle(1, 0, emote);
    g_padNow = SimPad{}, g_fakeGame = g_fakeMe = true, g_playerNow = 0x1234, g_inCar = g_fadedOut = false;
    clean(), hold(Left, 0.1), hold(0, 0.6);
    CHECK(got(Left) == 1 && !omui::wheelOpen(), "D-pad Left, a tap: one press in the game (%d)", got(Left));
    g_log.clear(), clean(), hold(Left, 0.5);
    CHECK(omui::wheelOpen() && !got(Left), "held: the wheel, and nothing in the game (%d %d)", int(omui::wheelOpen()), got(Left));
    hold(Left | B, 0.1), hold(Left | B, 0.7), hold(0, 0.4);
    CHECK(!omui::wheelOpen() && !got(Left) && !got(B), "closed with B: neither button in the game, until both are up (%d %d %d)", int(omui::wheelOpen()), got(Left), got(B));
    hold(RB, 0.1), hold(0, 0.5);
    CHECK(got(RB) == 1, "RB right after it: the game's");

    // the pad a runner makes of the keyboard (a key of its own for RB): never held back, never a combo
    clean(), pads::g_simLayerPad = true, hold(0, 0.3), g = Game{};
    pads::g_simLayerButtons = RB, hold(0, 0.12), pads::g_simLayerButtons = 0, hold(0, 0.6);
    CHECK(got(RB) == 1, "a key that is RB in the game: one press (%d)", got(RB));
    pads::g_simLayerPad = false;

    // Lock Controls: its button, and nothing handed on
    clean(), key(VK_F3), hold(R3, 0.1), hold(0, 0.2);
    CHECK(omui::controlsLocked() && !got(R3), "Lock Controls: R3 locks, and isn't the game's");
    hold(RB, 0.1), hold(L3, 0.1), hold(0, 0.4);
    CHECK(!pads::g_simGuardPass, "locked: nothing handed on");
    key(VK_F3), clean(), hold(RB, 0.1), hold(0, 0.4);
    CHECK(!omui::controlsLocked() && got(RB) == 1, "closed: nothing held, and RB is the game's");
    omui::look().locked = false, omui::saveSettings();
    if (hadNone) emotes::toggle(1, 0, emote);
    g_fakeGame = gameWas, g_fakeMe = meWas;
    omui::setUndo(nullptr), omui::keys() = keysWas, clean();
    while (ui::isOpen()) key(VK_F3);
}
