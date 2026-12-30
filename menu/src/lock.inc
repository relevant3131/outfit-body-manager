// Outfit & Body Manager 2.0.0 beta 4 - Lock Controls (Nate: "a toggle button at the bottom that is always shown that locks and unlocks
// the controls ... the only controls that I want to work when the controls are locked is looking around and walking").
//
// Part of omui.cpp (included there, inside its namespace). Only while the menu is open: the menu's own buttons and keys work as ever,
// and the game gets the two sticks, W A S D and the mouse's moves. With the menu closed the game has all of its controls, and the next
// time the menu opens it's locked again, after a restart too, until it's switched off (2.0.0 beta 34, Nate: "if someone turns it on it
// should remember until they want to turn it back off"). Its button (R3, C) counts when it's
// pressed and let go with no other one down in between, since R3 with the D-pad opens this menu and is Undo; the sticks and
// W A S D may be in use. Both are kept from the game while the menu is open (there they look behind you).

struct Lone { bool down = false, alone = false; } g_lonePad, g_loneKey;  // the button while it's down: nothing else pressed with it yet?

bool lockHere() { return ui::g_open && g_look.newMenu; }
void setLocked(bool on) {
    if (g_look.locked == on) return;
    g_look.locked = on, saveSettings();
    static bool said = false;
    if (!said) said = true, util::log("menu: controls locked for the first time");
}
void lockPad() {  // with the menu's combos (openPressed)
    if (!lockHere() || !g_keys.lockPad) return;
    G.hide |= uint32_t(g_keys.lockPad), G.tap &= ~uint32_t(g_keys.lockPad), tapsOff(uint32_t(g_keys.lockPad));
}
bool walkKey(int vk) { return vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D'; }
// A key the game doesn't get while locked. Left alone: walking, larp's I J K L for looking, F keys (the runner's and other menus'),
// the Windows keys, Print Screen and the sound keys.
bool lockedKey(int vk) {
    return vk >= 0x08 && vk < 0xFF && !walkKey(vk) && !(vk >= 'I' && vk <= 'L') && !(vk >= VK_F1 && vk <= VK_F24) && vk != 0x5B && vk != 0x5C && vk != 0x2C && !(vk >= 0xA6 && vk <= 0xB7);
}
void lockTick(bool justOpened) {
    if (!lockHere()) {
        g_lonePad = g_loneKey = Lone{};
        return;
    }
    const bool may = g_modal == Modal::None && !justOpened;
    // ---- its button
    const int b = g_keys.lockPad;
    const bool down = g_havePad && b && (g_pad.buttons & b), was = g_havePad && b && (g_padPrev.buttons & b);
    const bool others = (g_pad.buttons & ~b) || g_pad.leftTrigger > 60 || g_pad.rightTrigger > 60;
    if (down && !was) g_lonePad = {true, may && !others};
    if (g_lonePad.down && (others || !may)) g_lonePad.alone = false;
    if (g_lonePad.down && !down) {
        if (g_lonePad.alone) setLocked(!g_look.locked), sfx(skin::S_SELECT);
        g_lonePad = Lone{};
    }
    // ---- its key
    const int k = g_keys.lockKey;
    if (k > 0) {
        bool other = false;
        for (const KeyEvent& e : g_keyEvents) other = other || (e.vk != k && !walkKey(e.vk));
        if (keyEvent(k)) {
            // held already: only what was pressed lately (a key let go in another window never says so)
            for (int vk = 8; vk < 255; ++vk) other = other || (vk != k && !walkKey(vk) && g_keyDown[vk] && g_now - g_keyAt[vk] < 2.0);
            g_loneKey = {true, may && !other};
        }
        if (g_loneKey.down && (other || !may)) g_loneKey.alone = false;
        if (g_loneKey.down && !ui::keyDown(k)) {
            if (g_loneKey.alone) setLocked(!g_look.locked), sfx(skin::S_SELECT);
            g_loneKey = Lone{};
        }
        pads::blockKey(k);
    }
    if (!g_look.locked) return;
    pads::keepWalkPad();
    blockGameInput(VH_BLOCK_MOUSE);  // clicks and the wheel; moving it still looks around
    for (int vk = 1; vk < 0xFF; ++vk) if (vk < 7 ? vk != 3 : lockedKey(vk)) pads::blockKey(vk);  // 1 to 6: the mouse's buttons, its side ones too
}

// The bar under the keys' line, on every page of the new menu.
void lockDraw(float x, float y, float w, float h, float side, float s, float alpha) {
    const float cy = y + h / 2;
    float at = x + side;
    const int i = lockButtonIndex();
    const std::string key = g_usingPad ? (!g_keys.lockPad ? "" : i >= 0 ? lockButtons()[size_t(i)].name : "Pad") : g_keys.lockKey ? keyName(g_keys.lockKey) : "";
    if (!key.empty()) at = solKey(at, cy, pads::connectedFamily() == 1 && key == "View" ? "Create" : key, "", s, alpha) + 6 * s;
    solIcon(g_look.locked ? "lock" : "unlock", at + 12 * s, cy, 24 * s, withAlpha(K.ink, alpha), 1.7f), at += 32 * s;
    const float bw = 52 * s, bh = 26 * s, bx = x + w - side - bw;  // the same switch as a row's
    if (g_look.locked) rect(bx, cy - bh / 2, bw, bh, withAlpha(K.acc, alpha)), rect(bx + bw - 23 * s, cy - 9 * s, 19 * s, 18 * s, withAlpha(K.on, alpha));
    else solBox(bx, cy - bh / 2, bw, bh, 2 * s, withAlpha(K.soft, alpha)), rect(bx + 5 * s, cy - 8 * s, 18 * s, 16 * s, withAlpha(K.soft, alpha));
    text(g_look.locked ? "On" : "Off", bx - 10 * s, cy, 17.f * s, withAlpha(K.soft, alpha), 2);
    const std::string name = "Lock Controls", note = g_look.locked ? "Only walk and look" : "";
    text(name, at, cy, 21.f * s, withAlpha(K.ink, alpha), 0, F_HEAD), at += textW(name, 21.f * s, F_HEAD) + 14 * s;
    if (!note.empty()) text(fit(note, bx - 52 * s - at, 17.f * s), at, cy, 17.f * s, withAlpha(K.soft, alpha));
}
