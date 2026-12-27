// Outfit & Body Manager 2.0.0 beta 5 - a third pick in the game's character switch (Nate: "can we add a third switch option in the
// bottom right for our custom ped?", "so third slot is just the most recent ped you were using that isnt lucia or jason. nothing
// too special").
//
// Part of omui.cpp (included there, inside its namespace). The game's own switch is its own: hold D-pad Right, its two pictures
// come up in the bottom right corner, RB goes from Jason to Lucia and back. Nothing of that is touched. While D-pad Right is held a
// third square is drawn beside them, with LB: that's you as the last person you were (real_ped.inc). LB isn't the game's
// meanwhile. As that person RB goes back to the Jason or Lucia you left; the game doesn't get that RB, since its switch is
// between those two. With nobody to be, on a mission, in ZexM, or with the setting off, none of this is there.

constexpr double kSlotAfter = 0.16;  // held this long: a tap of D-pad Right is the game's, whatever it does with it
struct Slot {
    double downAt = -1;
    bool on = false, lbHeld = false;  // lbHeld: LB was down before, so it's still the weapon wheel's
    uint32_t swallow = 0;             // pressed for us: not the game's until it's up again
    uint32_t was = 0;
    float show = 0;
    std::string name, lead;
    bool ped = false;
} T;

bool slotMay() {
    if (!g_keys.switchSlot || ui::g_open || g_modal != Modal::None || W.on || typing() || session::on() || director::live() || studio::active()) return false;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return false;
    return weatherfix::missionNow() != 1 && (session::story() || (faces::realNow() && !faces::lastPedName().empty()));
}
// Each frame, with the menu's combos (openPressed): what the game doesn't get.
void slotPad(uint32_t* hide) {
    uint32_t b = g_havePad ? uint32_t(g_pad.buttons) : 0, layer = 0;
    if (pads::layerButtons(&layer)) b |= layer;  // the pad the runner makes of the keyboard too
    const uint32_t was = T.was, R = XINPUT_GAMEPAD_DPAD_RIGHT, LB = XINPUT_GAMEPAD_LEFT_SHOULDER, RB = XINPUT_GAMEPAD_RIGHT_SHOULDER;
    T.was = b;
    T.swallow &= b;
    *hide |= T.swallow;
    auto away = [] { T.downAt = -1, T.on = false; };
    if (!(b & R)) return away();
    if (!(was & R)) {
        T.downAt = -1, T.on = false;
        // held together with one of ours it's that combo's
        const uint32_t held = uint32_t(g_keys.padHold | g_keys.undoPadHold);
        if ((b & held & ~LB & ~RB) || !slotMay()) return;
        T.downAt = g_now, T.lbHeld = (b & LB) != 0;
        T.ped = session::story(), T.name = faces::lastPedName(), T.lead = faces::leadBehind();
    }
    if (T.downAt < 0) return;
    if (ui::g_open || W.on || g_modal != Modal::None) return away();
    if (!(b & LB)) T.lbHeld = false;
    if (g_now - T.downAt >= kSlotAfter) T.on = true;
    const uint32_t mine = T.ped ? (T.lbHeld ? RB : LB | RB) : T.lbHeld ? 0 : LB;
    *hide |= b & mine;
    const uint32_t press = b & ~was & mine;
    if (!press) return;
    T.swallow |= press, T.downAt = -1, T.on = false;
    util::log("switcher: %s", press == RB ? ("back to " + T.lead).c_str() : T.ped ? "you're them already" : ("to " + T.name).c_str());
    if (T.ped) { if (press & RB) faces::backToLead(); }
    else faces::bePedAgain();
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
    if (T.ped) rect(x, y, box, box, withAlpha((K.acc & 0xFFFFFF00u) | 0x59, alpha));
    std::vector<std::string> l = wheelWrap(T.name, box - 10 * s, 16.f * s);  // on one line or two
    if (l.size() > 2) l.resize(2), l.back() += " ...";
    const float lh = 17.f * s, band = lh * float(l.size()) + 10 * s;
    solIcon("person", x + box / 2, y + (box - band) / 2 + 2 * s, (l.size() > 1 ? 38 : 46) * s, withAlpha(K.ink, alpha), 1.6f);
    rect(x, y + box - band, box, band, withAlpha((K.tint & 0xFFFFFF00u) | 0xD9, alpha));
    for (size_t i = 0; i < l.size(); ++i) text(fit(l[i], box - 10 * s, 16.f * s, F_HEAD), x + box / 2, y + box - band + 5 * s + lh * (float(i) + 0.5f), 16.f * s, withAlpha(K.ink, alpha), 1, F_HEAD);
    solBox(x, y, box, box, (T.ped ? 4 : 1.5f) * s, withAlpha(T.ped ? 0xFFFFFFFF : K.line, alpha));  // the one you are has the white frame, as the game's have
    const std::string key = T.ped ? (ps ? "R1" : "RB") : ps ? "L1" : "LB";
    if (T.ped) {  // what RB does now, over the square
        const std::string say = "Back to " + T.lead;
        const float w = std::max(28 * s, textW(key, 16.f * s, F_HEAD) + 14 * s) + 6 * s + textW(say, 18.f * s) + 24 * s, h = 40 * s, bx = x + box - w, by = y - h - 8 * s;
        solGlass(bx, by, w, h, alpha);
        solKey(bx + 10 * s, by + h / 2, key, say, s, alpha, 18.f);
    } else {
        const float w = std::max(28 * s, textW(key, 16.f * s, F_HEAD) + 14 * s);
        const float cx = x - w - 26 * s, cy = y + box / 2;
        rect(cx - 6 * s, cy - 20 * s, w + 12 * s, 40 * s, withAlpha((K.tint & 0xFFFFFF00u) | 0xD9, alpha));
        solKey(cx, cy, key, "", s, alpha);
    }
    g_l.s = ls;
}
