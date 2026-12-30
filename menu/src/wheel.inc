// SolaceVI 2.0.0 beta 4 - the emote wheel (Nate: "left on the D-pad, like holding it, will open the menu and you can use
// your right stick to move around, and whatever one you're highlighted over, it'll do ... make sure you have like an X ... so if
// someone accidentally clicks it open or something, they can just hover over the X and it just won't do anything").
//
// Part of omui.cpp (included there, after solace.inc, inside its namespace): an eight-sided wheel of glass panes in the menu's look,
// drawn over the live game while a button or key is held, with the menu closed. Seven favorites (emotes.cpp) to a wheel, Stop at the
// bottom, the X in the middle. Letting go plays what's highlighted; on the X, or on an empty pane, nothing happens.
//
// The game has D-pad Left too: a tap is its own thing, and holding it opens the radio on foot and the car's menu in a car. So the
// button is kept from the game while it isn't known which it is (kHoldFor), a tap is handed on to it, and it's left to the game
// altogether where the wheel has no business: in a car, aiming, with the phone out, or with nothing on the wheel yet.

constexpr double kHoldFor = 0.22;    // held this long: the wheel
constexpr double kStickKeeps = 0.25; // the stick springs back when it's let go: what it pointed at stays this long, so letting go of both at once plays it
constexpr int kStopAt = 4;           // the pane at the bottom
constexpr float kWheelOut = 415.f, kWheelIn = 142.f, kWheelGap = 9.f, kWheelHub = 126.f;  // from the middle to a pane's far and near side, at 1080p
struct Wheel {
    bool on = false, byKey = false;
    bool swallow = false;            // closed with B while the button is still down: it isn't the game's either until it's up
    bool left = false;               // this press is the game's
    double downAt = -1, pointedAt = -1, openedAt = 0, lastAt = 0;
    int page = 0, sel = -1;          // sel: 0 at the top and on clockwise, -1 the X
    bool byStick = false, mouseWas = false;
    float mx = 0, my = 0;            // the mouse since it opened, from the middle, in pixels
    float show = 0;
    char sex = 0;
} W;

int wheelPages() { return std::max(1, (int(emotes::all().size()) + kWheelSlots - 1) / kWheelSlots); }
const emotes::Fav* wheelAt(int pane) {  // the favorite on that pane, nullptr: none
    if (pane < 0 || pane == kStopAt) return nullptr;
    const size_t i = size_t(W.page * kWheelSlots + (pane > kStopAt ? pane - 1 : pane));
    return i < emotes::all().size() ? &emotes::all()[i] : nullptr;
}
bool wheelFits(const emotes::Fav& f) { const char m = emotes::madeFor(f.name); return !m || !W.sex || m == W.sex; }

// Why it doesn't open now, "" when it may.
std::string wheelNot(bool byPad) {
    if (ui::g_open || g_modal != Modal::None) return "this menu is open";
    if (director::live()) return "live posing";
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return "no character";
    if (CAM::IS_SCREEN_FADED_OUT()) return "the screen is black";
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return "in a vehicle";
    if (byPad) {
        if (g_pad.leftTrigger > 60 || g_pad.rightTrigger > 60) return "aiming";
        if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) return "the phone is out";
        if (emotes::all().empty()) return "nothing on the wheel";
    }
    return "";
}
void wheelSay(const std::string& why) {  // each reason once a session: a wheel that never opens can be told from the log
    static std::vector<std::string> said;
    if (std::find(said.begin(), said.end(), why) != said.end()) return;
    said.push_back(why);
    util::log("wheel: %s", why.c_str());
}
void wheelOpen(bool byKey) {
    W.on = true, W.byKey = byKey, W.swallow = false, W.sel = -1, W.pointedAt = -1, W.mx = W.my = 0, W.byStick = false;
    W.openedAt = W.lastAt = g_now, W.mouseWas = g_haveMouse;
    W.page = std::min(W.page, wheelPages() - 1);
    W.sex = director::mySex();
    g_usingPad = !byKey;
    sfx(skin::S_OPEN);
    wheelSay(util::fmt("opened with the %s (%zu on it)", byKey ? "keyboard" : "controller", emotes::all().size()));
}

// Its pad button, each frame, with the menu's combos (openPressed): what the game doesn't get, and what's handed on to it.
void wheelPad() {
    const int press = g_keys.wheelPad, with = g_keys.wheelPadHold;
    const bool down = g_havePad && press && (g_pad.buttons & press), was = g_padPrev.buttons & press;
    if (!down) {
        if (W.downAt >= 0 && !W.on && press) G.tap |= uint32_t(press);  // a tap: the game's
        W.downAt = -1, W.swallow = W.left = false;
        // beta 28: kept before it's pressed too, where it may open the wheel
        if (g_havePad && press && !W.on && !emotes::all().empty() && (!with || (g_pad.buttons & with)) && wheelNot(true).empty()) G.hide |= uint32_t(press);
        return;
    }
    if ((W.on && !W.byKey) || W.swallow) return void(G.hide |= uint32_t(press));
    if (W.on || W.left) return;
    if (!was) {
        // held together with another button of ours it's that combo's (R3 + D-pad Left opens the menu)
        const int combos = (g_keys.padPress == press ? g_keys.padHold : 0) | (g_keys.undoPadPress == press ? g_keys.undoPadHold : 0);
        std::string why = g_pad.buttons & combos ? "another button of this menu" : with && !(g_pad.buttons & with) ? "on its own" : wheelNot(true);
        if (!why.empty()) {
            W.left = true;
            if (why != "on its own" && why[0] != 'a' && why != "this menu is open") wheelSay("the pad's button is left to the game: " + why);
            return;
        }
        W.downAt = g_now;
    }
    if (W.downAt < 0) return;
    if (ui::g_open) {
        W.downAt = -1, W.swallow = true;
        return;
    }
    G.hide |= uint32_t(press);
    if (with || g_now - W.downAt >= kHoldFor) W.downAt = -1, wheelOpen(false);
}

void wheelClose(bool play) {
    W.on = false;
    const emotes::Fav* f = play ? wheelAt(W.sel) : nullptr;
    if (play && W.sel == kStopAt) return sfx(skin::S_SELECT), director::stopMe();
    if (!f) return sfx(skin::S_BACK);
    if (!wheelFits(*f)) {
        sfx(skin::S_NOPE);
        return util::toast("%s is only made for a %s", emotes::shortName(f->name).c_str(), emotes::madeFor(f->name) == 'f' ? "woman" : "man");
    }
    sfx(skin::S_SELECT);
    director::playOnMe(f->hash);
}

void wheelTick(float dt) {
    if (!W.on) {
        if (g_keys.wheelKey > 0 && !ui::g_open && !typing() && g_modal == Modal::None && keyEvent(g_keys.wheelKey) && !ui::keyDown(VK_CONTROL) && !ui::keyDown(VK_MENU)) {
            const std::string why = wheelNot(false);
            if (why.empty()) wheelOpen(true);
            else wheelSay("the key did nothing: " + why);
            if (why == "in a vehicle" && !emotes::all().empty()) util::toast("Get out first: emotes only play on foot");
        }
    } else {
        const int pages = wheelPages(), was = W.sel, wasPage = W.page;
        // the game: no buttons, sticks, clicks or camera meanwhile, and none of the keys that point
        pads::keepCameraPad(true);
        pads::block(VH_BLOCK_PAD_NAV | pads::kBlockMenuKeys);
        if (W.byKey) {
            blockGameInput(VH_BLOCK_MOUSE | VH_BLOCK_MOUSE_POINTER);
            for (int vk : {int('1'), int('2'), int('3'), int('4'), int('5'), int('6'), int('7'), int('Q'), int('E'), int(VK_ESCAPE), g_keys.wheelKey}) pads::blockKey(vk);
        }
        const bool gone = ui::g_open || g_now - W.lastAt > 0.6 || (W.byKey && W.mouseWas && !g_haveMouse);  // the menu opened, the game stood still (a pause, a load), another window
        W.lastAt = g_now;
        const bool held = W.byKey ? ui::keyDown(g_keys.wheelKey) : g_havePad && (g_pad.buttons & g_keys.wheelPad);
        if (gone || keyEvent(VK_ESCAPE) || padPressed(XINPUT_GAMEPAD_B) || (W.byKey && (g_mouse.buttons & 2) && !(g_mousePrev.buttons & 2))) {
            W.swallow = !W.byKey && held;
            G.ours |= g_pad.buttons & XINPUT_GAMEPAD_B;  // beta 28: nor is the B that closed it a press in the game
            wheelClose(false);
        } else {
            auto side = [](float x, float y) { return int(std::lround(std::atan2(x, -y) / 0.78539816f) + 8) % 8; };  // y down
            // the stick: where it's pushed; let go, the X again a moment later
            const float rx = float(g_pad.rx) / 32767.f, ry = float(g_pad.ry) / 32767.f, push = std::sqrt(rx * rx + ry * ry);
            if (g_havePad && push > 0.5f) W.sel = side(rx, -ry), W.pointedAt = g_now, W.byStick = true;
            else if (W.byStick && g_now - W.pointedAt > kStickKeeps) W.sel = -1, W.byStick = false;
            // the mouse: moved from the middle toward one. A frame or two first: ViceHook's own pointer starts then
            const float s = g_winH / 1080.f, reach = 300.f * s;
            if (W.byKey && g_haveMouse && g_now - W.openedAt > 0.06) {
                const float dx = (g_mouse.x - g_mousePrev.x) * g_winW, dy = (g_mouse.y - g_mousePrev.y) * g_winH;
                if (dx != 0 || dy != 0) {
                    W.mx += dx, W.my += dy;
                    const float d = std::sqrt(W.mx * W.mx + W.my * W.my);
                    if (d > reach) W.mx *= reach / d, W.my *= reach / d;
                    W.sel = d > 70.f * s ? side(W.mx, W.my) : -1, W.byStick = false;
                }
            }
            // the keys: 1 to 7, or round with the arrows
            for (int k = 0; k < kWheelSlots; ++k) if (keyEvent('1' + k)) W.sel = k >= kStopAt ? k + 1 : k, W.byStick = false;
            const int turn = int(keyEvent(VK_RIGHT, true)) - int(keyEvent(VK_LEFT, true));
            if (turn) W.sel = W.sel < 0 ? 0 : (W.sel + turn + 8) % 8, W.byStick = false;
            if (keyEvent(VK_UP)) W.sel = 0, W.byStick = false;
            if (keyEvent(VK_DOWN)) W.sel = kStopAt, W.byStick = false;
            const int notch = W.byKey ? (g_mouse.wheel - g_mousePrev.wheel) / 120 : 0;
            const int flip = int(padPressed(XINPUT_GAMEPAD_RIGHT_SHOULDER) || keyEvent('E') || notch < 0) - int(padPressed(XINPUT_GAMEPAD_LEFT_SHOULDER) || keyEvent('Q') || notch > 0);
            if (flip && pages > 1) W.page = (W.page + flip + pages) % pages;
            if (W.page != wasPage) sfx(skin::S_CLICK);
            else if (W.sel != was) sfx(skin::S_MOVE);
            if (!held) wheelClose(true);
        }
    }
    W.show = std::max(0.f, std::min(1.f, W.show + (W.on ? dt : -dt) / 0.10f));
}

// ---- Drawing --------------------------------------------------------------------------------------------------------------
// Pane i's four corners (near left, near right, far right, far left as it's faced from the middle), grown by `grow` pixels.
void wheelCorners(int i, float cx, float cy, float s, float grow, float out[8]) {
    const float a = float(i) * 0.78539816f, ux = std::sin(a), uy = -std::cos(a), vx = -uy, vy = ux;
    const float r0 = kWheelIn * s - grow, r1 = kWheelOut * s + grow;
    auto half = [&](float r) { return r * 0.41421356f - kWheelGap * s / 2 * 1.0823922f + grow * 1.0823922f; };
    const float at[4][2] = {{r0, -half(r0 + grow) + 0.f}, {r0, half(r0 + grow)}, {r1, half(r1 - grow)}, {r1, -half(r1 - grow)}};
    for (int k = 0; k < 4; ++k) out[k * 2] = cx + ux * at[k][0] + vx * at[k][1], out[k * 2 + 1] = cy + uy * at[k][0] + vy * at[k][1];
}
// The same, clockwise from the far left corner, so the lit side is found the same way on every pane.
void wheelAround(int i, float cx, float cy, float s, float grow, float out[8]) {
    float q[8];
    wheelCorners(i, cx, cy, s, grow, q);
    for (int k = 0; k < 4; ++k) out[k * 2] = q[6 - k * 2], out[k * 2 + 1] = q[7 - k * 2];
}
std::vector<float> wheelRound(const float* p, int n, float r) {  // that outline with round corners
    std::vector<float> out;
    const int steps = n > 4 ? 2 : 4;
    for (int k = 0; k < n; ++k) {
        const float *at = p + k * 2, *was = p + (k + n - 1) % n * 2, *next = p + (k + 1) % n * 2;
        auto toward = [&](const float* q, int i) { const float d = std::max(0.01f, std::hypot(q[0] - at[0], q[1] - at[1])); return at[i] + (q[i] - at[i]) * std::min(0.5f, r / d); };
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i) / float(steps), u = 1 - t;
            for (int c = 0; c < 2; ++c) out.push_back(u * u * toward(was, c) + 2 * u * t * at[c] + t * t * toward(next, c));
        }
    }
    return out;
}
void wheelRing(const std::vector<float>& out, const std::vector<float>& in, uint32_t c) {  // the line between two outlines, in one shape
    std::vector<float> p = out;
    p.push_back(out[0]), p.push_back(out[1]), p.push_back(in[0]), p.push_back(in[1]);
    for (size_t i = in.size(); i >= 2; i -= 2) p.push_back(in[i - 2]), p.push_back(in[i - 1]);
    polyP(p, c);
}
void wheelLight(const std::vector<float>& shape, float cx, float cy, float s, float alpha) {  // as on the menu's panes: light falling in from its top, and two slanted bands of shine, across the whole wheel
    float top = shape[1];
    for (size_t k = 1; k < shape.size(); k += 2) top = std::min(top, shape[k]);
    const float deep = 72.f * s;
    for (int k = 0; k < 12; ++k) {  // on whole pixels, so no line shows between them
        const float y0 = std::round(top + deep * float(k) / 12.f), y1 = std::round(top + deep * float(k + 1) / 12.f), q = 1.f - (float(k) + 0.5f) / 12.f;
        polyP(solCut(solCut(shape, 0, 1, y1), 0, -1, -y0), withAlpha(solSee(K.light, 0.08f * q + 0.20f * q * q * q), alpha));
    }
    const float w = 2 * kWheelOut * s, left = cx - w / 2, up = cy - w / 2;  // a band's line: x + lean * (y - up) = left + w * t
    for (const auto& t : {std::pair<float, float>{0.42f, 0.74f}, {0.80f, 0.86f}})
        polyP(solCut(solCut(shape, 1, kSolLean, left + w * t.second + kSolLean * up), -1, -kSolLean, -(left + w * t.first + kSolLean * up)), withAlpha(solSee(K.light, 0.055f), alpha));
}
// A pane's edge, each side as bright as it faces up: two outlines, the outer one clockwise.
void wheelEdge(const std::vector<float>& out, const std::vector<float>& in, uint32_t low, uint32_t high, float alpha) {
    wheelRing(out, in, withAlpha(low, alpha));
    const size_t n = out.size() / 2;
    for (size_t k = 0; k < n; ++k) {
        const size_t j = (k + 1) % n;
        const float dx = out[j * 2] - out[k * 2], dy = out[j * 2 + 1] - out[k * 2 + 1], up = dx / std::max(0.01f, std::hypot(dx, dy));
        if (up > 0.3f) polyP({out[k * 2], out[k * 2 + 1], out[j * 2], out[j * 2 + 1], in[j * 2], in[j * 2 + 1], in[k * 2], in[k * 2 + 1]}, withAlpha(high, alpha * (up - 0.3f) / 0.7f));
    }
}
void wheelPane(const float* p, const float* line, int n, float cx, float cy, float s, float alpha, bool dim, bool lit = false) {
    const std::vector<float> out = wheelRound(p, n, 15 * s), in = wheelRound(line, n, 13 * s);
    polyP(out, withAlpha(solSee(K.tint, K.solid * (dim ? 0.62f : 1.f)), alpha));
    if (lit) polyP(out, withAlpha(solSee(K.acc, (kSolLitTop + kSolLitEnd) / 2), alpha));
    wheelLight(out, cx, cy, s, alpha * (dim ? 0.6f : 1.f));
    wheelEdge(out, in, solSee(lit ? mixRgb(K.acc, 0xFFFFFFFF, 0.72f) : K.rim, dim ? 0.4f : 0.8f), solSee(lit ? 0xFFFFFFFF : K.light, dim ? 0.5f : 0.94f), alpha);
}
const char* wheelIcon(int group) {
    static const char* const kOf[] = {"stand", "sit", "lean", "lie", "dance", "drink", "phone", "weights", "broom", "person", "person", "group", "kneel", "cower", "box", "car", "wave", "paw", "star"};
    return group >= 0 && group < int(sizeof kOf / sizeof kOf[0]) ? kOf[group] : "star";
}
std::vector<Shown> wheelWrap(const std::string& english, float w, float size) {  // bold lines (wrap() measures the plain lettering)
    const std::string t = lang::shown(english);
    std::vector<Shown> v;
    std::string line, word;
    for (size_t i = 0; i <= t.size(); ++i) {
        if (i < t.size() && t[i] != ' ') { word += t[i]; continue; }
        if (word.empty()) continue;
        const std::string both = line.empty() ? word : line + " " + word;
        if (line.empty() || textW(Shown(both), size, F_HEAD) <= w) line = both;
        else v.emplace_back(line), line = word;
        word.clear();
    }
    if (!line.empty()) v.emplace_back(line);
    return v;
}
void wheelDraw() {
    if (W.show <= 0.f) return;
    const float alpha = W.show * W.show * (3.f - 2.f * W.show);
    if (!g_look.newMenu) {  // the old menu's colours
        K.tint = C_PANEL | 0xFF, K.ink = C_TEXT | 0xFF, K.soft = C_DIM | 0xFF, K.acc = accentColour() | 0xFF, K.solid = 0.86f;
        K.on = solOn(K.acc), solLines();
    }
    const bool many = wheelPages() > 1, none = emotes::all().empty();
    const float s = g_winH / 1080.f * (0.96f + 0.04f * alpha), cx = g_winW / 2, cy = g_winH / 2 - 14.f * g_winH / 1080.f;
    auto pane = [&](int i, bool dim) {
        float p[8], line[8];
        wheelAround(i, cx, cy, s, 0, p), wheelAround(i, cx, cy, s, -2.2f * s, line);
        wheelPane(p, line, 4, cx, cy, s, alpha, dim);
    };
    auto words = [&](int i) {
        const bool sel = i == W.sel, stop = i == kStopAt;
        const emotes::Fav* f = wheelAt(i);
        if (!f && !stop) return;
        const bool ok = stop || wheelFits(*f);
        const uint32_t ink = !ok ? mixRgb(K.soft, K.tint, 0.42f) : sel ? K.sel : K.ink, soft = !ok ? ink : sel ? K.sel : K.soft;
        const float a = float(i) * 0.78539816f, r = 288.f * s, x = cx + std::sin(a) * r, y = cy - std::cos(a) * r, wide = (i % 4 == 2 ? 214.f : i % 2 ? 186.f : 192.f) * s;
        float size = 24.f * s;
        std::vector<Shown> l = wheelWrap(stop ? "Stop" : emotes::shortName(f->name), wide, size);
        auto big = [&] { return l.size() > 3 || std::any_of(l.begin(), l.end(), [&](const Shown& t) { return textW(t, size, F_HEAD) > wide; }); };
        while (big() && size > 14.f * s) size -= 1.f * s, l = wheelWrap(stop ? "Stop" : emotes::shortName(f->name), wide, size);
        if (l.size() > 3) l.resize(3), l.back() = fit(Shown(l.back().s + " ........"), wide, size, F_HEAD);
        const std::string note = ok ? "" : emotes::madeFor(f->name) == 'f' ? "Women only" : "Men only";
        const float lh = size * 1.1f, icon = 40.f * s, tall = icon + 9 * s + lh * float(l.size()) + (note.empty() ? 0 : 20 * s);
        float ty = y - tall / 2;
        solIcon(stop ? "stop" : wheelIcon(f->group), x, ty + icon / 2, stop ? icon * 0.85f : icon, withAlpha(ink, alpha), sel ? 1.9f : 1.6f);
        ty += icon + 9 * s + lh / 2;
        for (const Shown& t : l) text(fit(t, wide, size, F_HEAD), x, ty, size, withAlpha(ink, alpha), 1, F_HEAD), ty += lh;
        if (!note.empty()) text(note, x, ty, 17.f * s, withAlpha(soft, alpha), 1);
        if (W.byKey && !stop) {  // its number key, by the X
            const float kr = (kWheelIn + 24.f) * s, kx = cx + std::sin(a) * kr, ky = cy - std::cos(a) * kr;
            text(util::fmt("%d", i > kStopAt ? i : i + 1), kx, ky, 17.f * s, withAlpha(soft, alpha), 1, F_HEAD);
        }
    };
    for (int i = 0; i < 8; ++i) if (i != W.sel) pane(i, i != kStopAt && !wheelAt(i));
    // the X in the middle: lit while nothing is pointed at
    {
        const float r = kWheelHub * s;
        auto ring8 = [&](float d, float* o) { for (int k = 0; k < 8; ++k) { const float a = (float(k) - 0.5f) * 0.78539816f, q = (r + d) * 1.0823922f; o[k * 2] = cx + std::sin(a) * q, o[k * 2 + 1] = cy - std::cos(a) * q; } };
        float p[16], line[16];
        ring8(0, p), ring8(-2.2f * s, line);
        const bool sel = W.sel < 0;
        wheelPane(p, line, 8, cx, cy, s, alpha, false, sel);
        const uint32_t ink = sel ? K.sel : K.soft;
        const float d = 24.f * s, up = 12.f * s;
        lineP(cx - d, cy - up - d, cx + d, cy - up + d, 6 * s, withAlpha(ink, alpha)), lineP(cx - d, cy - up + d, cx + d, cy - up - d, 6 * s, withAlpha(ink, alpha));
        text("Do nothing", cx, cy + 40 * s, 20.f * s, withAlpha(ink, alpha), 1, F_HEAD);
    }
    for (int i = 0; i < 8; ++i) if (i != W.sel) words(i);
    if (W.sel >= 0) {  // last: its glow lies over its neighbours
        float p[8], line[8], glow[8];
        wheelAround(W.sel, cx, cy, s, 0, p), wheelAround(W.sel, cx, cy, s, -2.2f * s, line);
        const bool any = W.sel == kStopAt || (wheelAt(W.sel) && wheelFits(*wheelAt(W.sel)));
        for (int k = 3; k > 0 && any; --k) wheelAround(W.sel, cx, cy, s, float(k) * 1.6f * s, glow), wheelRing(wheelRound(glow, 4, 17 * s), wheelRound(p, 4, 15 * s), withAlpha(solSee(K.acc, 0.12f), alpha));
        wheelPane(p, line, 4, cx, cy, s, alpha, !any, any);
        words(W.sel);
    }
    // under it: what to do, and which wheel this is
    const bool ps = pads::connectedFamily() == 1;
    const float h = 46.f * s, y = cy + (kWheelOut + 16.f) * s, k = 18.f;
    const std::string say = none ? "Nothing here yet. In the menu: Director > Animation, then press Right on one you like." : "Let go to play it";
    auto keyW = [&](const std::string& key, const std::string& what) { return std::max(28 * s, textW(key, 16.f * s, F_HEAD) + 14 * s) + (what.empty() ? 6 * s : 10 * s + textW(what, k * s) + 22 * s); };
    const std::string b1 = W.byKey ? "Q" : ps ? "L1" : "LB", b2 = W.byKey ? "E" : ps ? "R1" : "RB", back = W.byKey ? "Esc" : ps ? "O" : "B", at = util::fmt("Wheel %d of %d", W.page + 1, wheelPages());
    float w = 40 * s + textW(say, k * s, F_HEAD) + 24 * s + keyW(back, "Close") - 22 * s + (many ? 22 * s + keyW(b1, "") + keyW(b2, at) - 22 * s : 0.f);
    float x = cx - w / 2;
    solGlass(x, y, w, h, alpha, s, 0.8f);  // small words over a live game
    x += 20 * s;
    text(say, x, y + h / 2, k * s, withAlpha(K.ink, alpha), 0, F_HEAD), x += textW(say, k * s, F_HEAD) + 24 * s;
    x = solKey(x, y + h / 2, back, "Close", s, alpha, k);
    if (many) x = solKey(x, y + h / 2, b1, "", s, alpha, k), solKey(x, y + h / 2, b2, at, s, alpha, k);
}
