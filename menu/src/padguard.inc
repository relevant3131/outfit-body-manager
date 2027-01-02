// SolaceVI 2.0.0 beta 28 - which of the pad's buttons the game doesn't get, and what is handed on to it (Hanna, 29 Dec: "my
// RB doesnt register in the wardrobe and some other areas unless i mash it", "check all controlls").
//
// Part of omui.cpp (included there, inside its namespace). A button that may be the start of something of ours is kept from the game
// until that's known. The rules, for every one of them:
//   - it's kept before it's pressed too: the game reads the pad on its own time, and got the first frame of about half the presses
//   - let go and nothing of ours: the game gets a press of its own for it, long enough to be read, and one for each tap
//   - used by us: the game doesn't get it until it's up again
//   - nothing kept this frame: the game gets the pad as it is, at once
//   - both sticks pushed in together are never ours: the game gets them together (2.0.2, bothSticks)
//   - our frames stood still (a pause, a load, a page of the game's own): what's down by now is the game's
// The keys: those that were down as the menu closed stay ours until they're up; all others are the game's again at once.

constexpr double kComboWait = 0.15;  // the hold button is the game's after this long alone
constexpr double kTapFor = 0.10, kTapGap = 0.06;  // a handed on press, and the least between two of one button
constexpr double kStoodStill = 0.24; // a frame this long: our frames weren't running (what is kept lapses by itself after 0.25 s)
constexpr uint32_t kDpad = XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
constexpr uint32_t kMenuPad = kDpad | XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;  // the open menu's own

struct Tap { double until = -1, next = -1; int frames = 0, more = 0; bool on = false; };
struct PadGuard {
    Tap taps[16];
    uint32_t hide = 0, tap = 0;  // this frame's: not for the game; let go and not ours after all
    uint32_t ours = 0;           // used by us and still down
    uint32_t left = 0;           // down since before our frames went on again: the game's
    uint32_t layer = 0, layerWas = 0;  // what the runner's own pad has down
    double last = -1;
    bool menu = false, off = true;
    std::vector<int> keys;       // down as the menu closed
    double keysUntil = 0;
} G;

void tapsOff(uint32_t bits) { for (int i = 0; i < 16; ++i) if (bits >> i & 1) G.taps[i] = Tap{}; }
bool tapBusy(uint32_t bits) {  // a press of it is still being handed on: what's down now comes after it
    for (int i = 0; i < 16; ++i) if ((bits >> i & 1) && (G.taps[i].on || G.taps[i].more || (G.taps[i].next >= 0 && g_now < G.taps[i].next))) return true;
    return false;
}
uint32_t tapsNow(uint32_t add) {
    uint32_t on = 0;
    for (int i = 0; i < 16; ++i) {
        Tap& t = G.taps[i];
        if (add >> i & 1) t.more = std::min(t.more + 1, 4);
        if (t.on && g_now >= t.until && t.frames >= 2) t.on = false, t.frames = 0, t.next = g_now + kTapGap;
        else if (!t.on && t.more && g_now >= t.next) t.on = true, t.frames = 0, t.until = g_now + kTapFor, --t.more;
        if (t.on) ++t.frames, on |= 1u << i;
    }
    return on;
}

// 2.0.2 (ZetrocAD: Focus mode, which is both sticks pushed in, came on only after a quick second try). R3 is the hold button of both combos
// as they come, so the game got it a moment after L3. True when `hold` is one of the sticks and the other one went in with it.
constexpr double kSticksApart = 0.25;
constexpr uint32_t kSticks = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
double g_leftIn = -1, g_rightIn = -1;  // when each went in
bool bothSticks(uint32_t hold) {
    if (ui::g_open || !(hold & kSticks) || (g_pad.buttons & kSticks) != kSticks || (g_pad.buttons & kDpad)) return false;
    if (kSticks & ~hold & uint32_t(g_keys.padPress | g_keys.undoPadPress)) return false;  // the other one is the second button of a combo
    return std::fabs(g_leftIn - g_rightIn) <= kSticksApart;
}

// One pad combo's state (1.2.0: the menu's and Undo's; they can share the hold button).
struct Combo { double start = -1; bool used = false, given = false, before = false; };
Combo g_openCombo, g_undoCombo;
// True when it was pressed.
bool comboCheck(Combo& c, int hold, int press) {
    if (!hold || !press || !g_havePad) return c = Combo{}, false;
    const uint32_t b = g_pad.buttons, was = g_padPrev.buttons, h = uint32_t(hold), p = uint32_t(press);
    if (!(b & h)) {
        if (c.start >= 0 && !c.used && !c.given && !(G.ours & h)) G.tap |= h;  // let go before it was known: the game's
        c = Combo{};
        if (!(b & kDpad)) G.hide |= h;  // the D-pad first is never a combo (RB with D-pad Right is the game's character switch)
        return false;
    }
    if (!(was & h)) {
        c = Combo{};
        c.start = g_now, c.given = (was & b & kDpad) || (G.left & h), c.before = (was & b & p) != 0;
    }
    if (!(b & p)) c.before = false;
    if (!c.used && !c.given && bothSticks(h)) c.given = true, G.tap |= kSticks;  // (handed on as well: a quick push is over before the game looks)
    if (!c.used && !c.given) {
        if ((c.start >= 0 && g_now - c.start < kComboWait) || tapBusy(h)) G.hide |= h;
        else c.given = true;
    }
    if (!c.before) G.hide |= p;  // while the hold button is down the game doesn't get the second one
    if (!padPressed(press)) return false;
    c.used = true, G.ours |= h | p;
    return true;
}

void padBegin() {  // each frame, before the combos
    if (G.last >= 0 && g_now - G.last > kStoodStill) {
        G.left = g_pad.buttons & ~G.ours, tapsOff(~0u);
        g_openCombo = g_undoCombo = Combo{};
    }
    G.last = g_now;
    G.hide = G.tap = 0;
    if (g_pad.buttons & ~g_padPrev.buttons & XINPUT_GAMEPAD_LEFT_THUMB) g_leftIn = g_now;
    if (g_pad.buttons & ~g_padPrev.buttons & XINPUT_GAMEPAD_RIGHT_THUMB) g_rightIn = g_now;
    G.ours &= g_pad.buttons, G.left &= g_pad.buttons;
    G.layerWas = G.layer;
    if (!pads::layerButtons(&G.layer)) G.layer = 0;
}
void padEnd() {
    const bool menu = ui::g_open;
    // the menu's own while it's open: LB and RB turn its pages and X is Undo there, and she took cover or swapped weapons with it
    if (menu) G.hide |= kMenuPad, tapsOff(kMenuPad), G.tap &= ~kMenuPad;
    if (omui::wheelOpen() || omui::controlsLocked() || director::live()) tapsOff(~0u), G.tap = 0;  // the game gets no buttons at all then
    if (omui::wheelOpen()) G.hide |= XINPUT_GAMEPAD_B;  // it closes the wheel
    G.hide |= G.ours;
    const uint32_t pass = tapsNow(G.tap);
    // the pad the runner makes of the keyboard isn't in our reading: nothing of it is a combo. Two frames: a button just let go is still in it
    const uint32_t keyboards = G.layer & G.layerWas & ~uint32_t(g_pad.buttons | g_padPrev.buttons);
    const uint32_t hide = G.hide & ~keyboards & ~(menu ? 0u : G.left);
    if (!hide && !pass && G.off) return;
    G.off = !hide && !pass;
    pads::guardPad(hide & ~pass, pass, pass ? uint32_t(std::max(100.0, std::min(240.0, double(g_dt) * 2500.0))) : 0u);
}
// After the menu's own tick: what's down as it closes isn't a press in the game.
void keysAfterMenu() {
    if (G.menu && !ui::g_open) {
        G.ours |= g_pad.buttons & kMenuPad;
        G.keys.clear(), G.keysUntil = g_now + 3.0;  // a key let go in another window never says so
        for (int vk = 8; vk < 256; ++vk) if (g_keyDown[vk] && !(vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D')) G.keys.push_back(vk);
    }
    G.menu = ui::g_open;
    if (G.menu || g_now > G.keysUntil) return G.keys.clear();
    G.keys.erase(std::remove_if(G.keys.begin(), G.keys.end(), [](int vk) { return !g_keyDown[vk]; }), G.keys.end());
    for (int vk : G.keys) pads::blockKey(vk);
}
