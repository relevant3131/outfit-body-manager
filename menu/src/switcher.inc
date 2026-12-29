// Outfit & Body Manager 2.0.0 beta 23 - the other look, beside the game's character switch (Nate: "can easily switch between them"). It
// was the third pick from beta 5 to 22 ("can we add a third switch option in the bottom right for our custom ped?").
//
// Part of omui.cpp (included there, inside its namespace). The game's own switch is its own: hold D-pad Right, its two pictures
// come up in the bottom right corner, RB goes from Jason to Lucia and back. Nothing of that is touched. While D-pad Right is held one
// more square is drawn beside them, with LB: your own Jason or Lucia, or the ped they have, whichever isn't on (library::flipLook).
// LB isn't the game's meanwhile. With no ped yet, on a mission, in ZexM, or with the setting off, none of this is there.

constexpr double kSlotAfter = 0.16;  // held this long: a tap of D-pad Right is the game's, whatever it does with it
struct Slot {
    double downAt = -1;
    bool on = false, lbHeld = false;  // lbHeld: LB was down before, so it's still the weapon wheel's
    uint32_t swallow = 0;             // pressed for us: not the game's until it's up again
    uint32_t was = 0;
    float show = 0;
    std::string name;
    bool own = false;                 // the square is their own look
} T;

bool slotMay() {
    if (!g_keys.switchSlot || ui::g_open || g_modal != Modal::None || W.on || typing() || session::on() || director::live() || studio::active()) return false;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return false;
    const int w = game::lead();
    return w >= 0 && weatherfix::missionNow() != 1 && (library::lookSlot(w) == 1 || !library::pedLookName(w).empty());
}
// Each frame, with the menu's combos (openPressed): what the game doesn't get.
void slotPad(uint32_t* hide) {
    uint32_t b = g_havePad ? uint32_t(g_pad.buttons) : 0, layer = 0;
    if (pads::layerButtons(&layer)) b |= layer;  // the pad the runner makes of the keyboard too
    const uint32_t was = T.was, R = XINPUT_GAMEPAD_DPAD_RIGHT, LB = XINPUT_GAMEPAD_LEFT_SHOULDER;
    T.was = b;
    T.swallow &= b;
    *hide |= T.swallow;
    auto away = [] { T.downAt = -1, T.on = false; };
    if (!(b & R)) return away();
    if (!(was & R)) {
        T.downAt = -1, T.on = false;
        // held together with one of ours it's that combo's
        const uint32_t held = uint32_t(g_keys.padHold | g_keys.undoPadHold);
        if ((b & held & ~LB & ~uint32_t(XINPUT_GAMEPAD_RIGHT_SHOULDER)) || !slotMay()) return;
        const int w = game::lead();
        T.downAt = g_now, T.lbHeld = (b & LB) != 0;
        T.own = library::lookSlot(w) == 1, T.name = T.own ? w == 1 ? "My Jason" : "My Lucia" : library::pedLookName(w);
    }
    if (T.downAt < 0) return;
    if (ui::g_open || W.on || g_modal != Modal::None) return away();
    if (!(b & LB)) T.lbHeld = false;
    if (g_now - T.downAt >= kSlotAfter) T.on = true;
    if (T.lbHeld) return;
    *hide |= b & LB;
    const uint32_t press = b & ~was & LB;
    if (!press) return;
    T.swallow |= press, T.downAt = -1, T.on = false;
    util::log("switcher: to %s", T.name.c_str());
    library::flipLook();
}
void slotDraw(float dt) {
    T.show = std::max(0.f, std::min(1.f, T.show + (T.on ? dt : -dt) / 0.10f));
    if (T.show <= 0.f || T.name.empty()) return;
    const float alpha = T.show * T.show * (3.f - 2.f * T.show), s = g_winH / 1080.f;
    if (!g_look.newMenu) {  // the old menu's colours
        K.tint = C_PANEL | 0xFF, K.ink = C_TEXT | 0xFF, K.soft = C_DIM | 0xFF, K.acc = accentColour() | 0xFF, K.solid = 0.86f;
        K.on = solOn(K.acc), K.line = (K.ink & 0xFFFFFF00u) | 0x4C;
    }
    const bool ps = pads::connectedFamily() == 1;
    // the game's own: RB at 1672, its two squares from 1719 on, 960 to 1052 down (at 1080p, from the right edge)
    const float box = 92.f * s, x = g_winW - 384.f * s, y = 960.f * s, ls = g_l.s;
    g_l.s = s;
    solGlass(x, y, box, box, alpha);
    std::vector<std::string> l = wheelWrap(T.name, box - 10 * s, 16.f * s);  // on one line or two
    if (l.size() > 2) l.resize(2), l.back() += " ...";
    const float lh = 17.f * s, band = lh * float(l.size()) + 10 * s;
    solIcon(T.own ? "swap" : "person", x + box / 2, y + (box - band) / 2 + 2 * s, (l.size() > 1 ? 38 : 46) * s, withAlpha(K.ink, alpha), 1.6f);
    rect(x, y + box - band, box, band, withAlpha((K.tint & 0xFFFFFF00u) | 0xD9, alpha));
    for (size_t i = 0; i < l.size(); ++i) text(fit(l[i], box - 10 * s, 16.f * s, F_HEAD), x + box / 2, y + box - band + 5 * s + lh * (float(i) + 0.5f), 16.f * s, withAlpha(K.ink, alpha), 1, F_HEAD);
    solBox(x, y, box, box, 1.5f * s, withAlpha(K.line, alpha));
    const std::string key = ps ? "L1" : "LB";
    const float w = std::max(28 * s, textW(key, 16.f * s, F_HEAD) + 14 * s);
    const float cx = x - w - 26 * s, cy = y + box / 2;
    rect(cx - 6 * s, cy - 20 * s, w + 12 * s, 40 * s, withAlpha((K.tint & 0xFFFFFF00u) | 0xD9, alpha));
    solKey(cx, cy, key, "", s, alpha);
    g_l.s = ls;
}
